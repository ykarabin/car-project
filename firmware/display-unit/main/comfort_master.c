#include "comfort_master.h"

#include <string.h>

#include "board.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "comfort_master";

#define POLL_MS 100
#define POLL_FAST_MS 30
#define OFFLINE_US 1000000
#define TIMEOUT_MS 20
#define CMD_TRIES 5
#define LIGHT_EVERY 4   /* one poll in four asks for the light state */

typedef struct {
    uint8_t cmd;
    int16_t arg;
} cmd_t;

static i2c_master_dev_handle_t s_dev;
static QueueHandle_t s_cmds;
static SemaphoreHandle_t s_lock;
static comfort_view_t s_view;        /* guarded by s_lock */
static volatile uint32_t s_change;

static void lock(void) { xSemaphoreTake(s_lock, portMAX_DELAY); }
static void unlock(void) { xSemaphoreGive(s_lock); }
static volatile uint8_t s_car, s_speed;

static bool is_light(uint8_t cmd) { return cmd >= COMFORT_CMD_LIGHT_POWER && cmd <= COMFORT_CMD_LIGHT_FEET_SYNC; }

static int exchange(const comfort_request_t *req, uint8_t *rx)
{
    uint8_t tx[COMFORT_FRAME_MAX];
    const int n = comfort_encode_request(tx, sizeof tx, req);
    if (n < 0 || i2c_master_transmit(s_dev, tx, n, TIMEOUT_MS) != ESP_OK) return -1;
    vTaskDelay(pdMS_TO_TICKS(3));
    if (i2c_master_receive(s_dev, rx, COMFORT_FRAME_MAX, TIMEOUT_MS) != ESP_OK) return -1;
    return comfort_frame_type(rx, COMFORT_FRAME_MAX);
}

static void link_task(void *arg)
{
    (void)arg;
    uint8_t seq = 0;
    cmd_t pending = {0};
    int tries = 0;
    int fetch = -1;
    uint8_t fetched_version = 0;
    bool have_version = false;
    int64_t last_ok = 0;
    uint32_t fails = 0;
    unsigned polls = 0;

    for (;;) {
        if (pending.cmd == COMFORT_CMD_NONE && xQueueReceive(s_cmds, &pending, 0) == pdTRUE) {
            seq++;
            tries = 0;
        }
        comfort_request_t req = {.seq = seq, .cmd = pending.cmd, .arg = pending.arg, .car = s_car, .speed = s_speed,
                                 .want = COMFORT_MSG_STATE};
        if (is_light(pending.cmd) || (pending.cmd == COMFORT_CMD_NONE && ++polls % LIGHT_EVERY == 0)) {
            req.want = COMFORT_MSG_LIGHT;
        } else if (fetch >= 0 && pending.cmd == COMFORT_CMD_NONE) {
            req.want = COMFORT_MSG_STATION;
            req.index = (uint8_t)fetch;
        }

        uint8_t rx[COMFORT_FRAME_MAX];
        const int type = exchange(&req, rx);
        const int64_t now = esp_timer_get_time();
        comfort_state_t st;
        comfort_station_t stn;
        comfort_light_state_t lt;
        bool changed = false;

        if (type == COMFORT_MSG_STATE && comfort_decode_state(rx, sizeof rx, &st)) {
            last_ok = now;
            fails = 0;
            if (pending.cmd != COMFORT_CMD_NONE && (st.ack_seq == seq || ++tries >= CMD_TRIES)) pending.cmd = COMFORT_CMD_NONE;
            if (!have_version || st.list_version != fetched_version) {
                fetched_version = st.list_version;
                have_version = true;
                fetch = st.list_count ? 0 : -1;
                lock();
                s_view.count = 0;
                unlock();
                changed = true;
            }
            if (!s_view.online || st.freq != s_view.st.freq || st.list_count != s_view.st.list_count)
                ESP_LOGI(TAG, "%s%u.%u MHz, volume %u, %u stations%s", s_view.online ? "" : "module online: ",
                         st.freq / 100, st.freq / 10 % 10, st.volume, st.list_count,
                         st.flags & COMFORT_ST_READY ? "" : " (no tuner)");
            lock();
            if (!s_view.online || memcmp(&s_view.st, &st, sizeof st) != 0) changed = true;
            s_view.st = st;
            s_view.online = true;
            unlock();
        } else if (type == COMFORT_MSG_STATION && comfort_decode_station(rx, sizeof rx, &stn)) {
            last_ok = now;
            fails = 0;
            lock();
            if (stn.index < COMFORT_LIST_MAX && stn.index == s_view.count) {
                s_view.list[s_view.count++] = stn;
                changed = true;
            }
            const int count = s_view.count, want = s_view.st.list_count;
            unlock();
            fetch = (count < want && count < COMFORT_LIST_MAX) ? count : -1;
        } else if (type == COMFORT_MSG_LIGHT && comfort_decode_light(rx, sizeof rx, &lt)) {
            last_ok = now;
            fails = 0;
            if (pending.cmd != COMFORT_CMD_NONE && (lt.ack_seq == seq || ++tries >= CMD_TRIES)) pending.cmd = COMFORT_CMD_NONE;
            lock();
            if (!s_view.light_ok || s_view.light_ready != lt.ready || memcmp(&s_view.light, &lt.light, sizeof lt.light) != 0)
                changed = true;
            s_view.light = lt.light;
            s_view.light_ok = true;
            s_view.light_ready = lt.ready;
            unlock();
        } else {
            if (++fails % 50 == 1) ESP_LOGW(TAG, "no answer from the comfort module (%u)", (unsigned)fails);
            if (type == COMFORT_MSG_STATE) fetch = -1;
        }
        if (s_view.online && now - last_ok > OFFLINE_US) {
            lock();
            s_view.online = false;
            s_view.light_ok = false;
            unlock();
            changed = true;
            have_version = false;
            ESP_LOGW(TAG, "module offline");
            pending.cmd = COMFORT_CMD_NONE;
            xQueueReset(s_cmds);
        }
        if (changed) {
            lock();
            s_view.change = ++s_change;
            unlock();
        }

        const bool busy = pending.cmd != COMFORT_CMD_NONE || fetch >= 0 || uxQueueMessagesWaiting(s_cmds) ||
                          (s_view.st.flags & (COMFORT_ST_SCANNING | COMFORT_ST_SEEKING));
        vTaskDelay(pdMS_TO_TICKS(busy && s_view.online ? POLL_FAST_MS : POLL_MS));
    }
}

void comfort_master_start(void)
{
    const i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = COMFORT_I2C_ADDR,
        .scl_speed_hz = 400000,
        .scl_wait_us = 5000,
    };
    if (i2c_master_bus_add_device(board_i2c_bus(), &cfg, &s_dev) != ESP_OK) {
        ESP_LOGE(TAG, "cannot add the comfort module to the I2C bus");
        return;
    }
    s_cmds = xQueueCreate(8, sizeof(cmd_t));
    s_lock = xSemaphoreCreateMutex();
    xTaskCreatePinnedToCore(link_task, "comfort_master", 4096, NULL, 3, NULL, 0);
}

void comfort_master_get(comfort_view_t *v)
{
    if (!s_lock) {
        memset(v, 0, sizeof *v);
        return;
    }
    lock();
    *v = s_view;
    unlock();
}

uint32_t comfort_master_change(void) { return s_change; }

void comfort_master_cmd(uint8_t cmd, int16_t arg)
{
    const cmd_t c = {.cmd = cmd, .arg = arg};
    if (s_cmds) xQueueSend(s_cmds, &c, 0);
}

void comfort_master_set_car(uint8_t car, uint8_t speed)
{
    s_car = car;
    s_speed = speed;
}
