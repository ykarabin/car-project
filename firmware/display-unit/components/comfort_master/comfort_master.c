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

#define POLL_MS 100U
#define POLL_FAST_MS 30U
#define OFFLINE_US 1000000
#define TIMEOUT_MS 20
#define ANSWER_DELAY_MS 3U
#define CMD_TRIES 5
#define LIGHT_EVERY 4U /* one poll in four asks for the light state */
#define CMD_NONE ((uint8_t)COMFORT_CMD_NONE)

typedef struct {
    uint8_t cmd;
    int16_t arg;
} cmd_t;

/* the link task's own bookkeeping */
typedef struct {
    uint8_t seq;
    cmd_t pending;
    int tries;
    int fetch; /* the station of the list to fetch next, -1: none */
    uint8_t fetched_version;
    bool have_version;
    int64_t last_ok;
    uint32_t fails;
    uint32_t polls;
} link_t;

static const char *const COMFORT_TAG = "comfort_master";
static i2c_master_dev_handle_t s_comfort_dev;
static QueueHandle_t s_cmds;
static SemaphoreHandle_t s_lock;
static comfort_view_t s_view; /* written by the link task, guarded by s_lock */
static volatile uint32_t s_change;
static volatile uint8_t s_car;
static volatile uint8_t s_speed;
static volatile uint8_t s_ambient;

static void lock(void)
{
    (void)xSemaphoreTake(s_lock, portMAX_DELAY);
}

static void unlock(void)
{
    (void)xSemaphoreGive(s_lock);
}

static bool is_light(uint8_t cmd)
{
    return (cmd >= (uint8_t)COMFORT_CMD_LIGHT_POWER) &&
           (cmd <= (uint8_t)COMFORT_CMD_LIGHT_FEET_SYNC);
}

static bool same_state(const comfort_state_t *a, const comfort_state_t *b)
{
    return (a->ack_seq == b->ack_seq) && (a->flags == b->flags) && (a->freq == b->freq) &&
           (a->rssi == b->rssi) && (a->volume == b->volume) && (a->list_count == b->list_count) &&
           (a->list_version == b->list_version) && (strcmp(a->ps, b->ps) == 0) &&
           (strcmp(a->rt, b->rt) == 0);
}

/* one request and its answer; returns the answer's message type or -1 */
static int exchange(const comfort_request_t *req, uint8_t *rx)
{
    uint8_t tx[COMFORT_FRAME_MAX];
    const int n = comfort_encode_request(tx, sizeof tx, req);
    if (n < 0) {
        return -1;
    }
    if (i2c_master_transmit(s_comfort_dev, tx, (size_t)n, TIMEOUT_MS) != ESP_OK) {
        return -1;
    }
    vTaskDelay(pdMS_TO_TICKS(ANSWER_DELAY_MS));
    if (i2c_master_receive(s_comfort_dev, rx, COMFORT_FRAME_MAX, TIMEOUT_MS) != ESP_OK) {
        return -1;
    }
    return comfort_frame_type(rx, COMFORT_FRAME_MAX);
}

/* a command is done once the module acknowledges its seq, or after CMD_TRIES answers */
static void ack(link_t *l, uint8_t ack_seq)
{
    if (l->pending.cmd != CMD_NONE) {
        bool done = ack_seq == l->seq;
        if (!done) {
            l->tries++;
            done = l->tries >= CMD_TRIES;
        }
        if (done) {
            l->pending.cmd = CMD_NONE;
        }
    }
}

static comfort_request_t next_request(link_t *l)
{
    if ((l->pending.cmd == CMD_NONE) && (xQueueReceive(s_cmds, &l->pending, 0U) == pdTRUE)) {
        l->seq++;
        l->tries = 0;
    }
    comfort_request_t req = {.seq = l->seq,
                             .cmd = l->pending.cmd,
                             .arg = l->pending.arg,
                             .car = s_car,
                             .speed = s_speed,
                             .ambient = s_ambient,
                             .want = (uint8_t)COMFORT_MSG_STATE};
    bool ask_light = is_light(l->pending.cmd);
    if (!ask_light && (l->pending.cmd == CMD_NONE)) {
        l->polls++;
        ask_light = (l->polls % LIGHT_EVERY) == 0U;
    }
    if (ask_light) {
        req.want = (uint8_t)COMFORT_MSG_LIGHT;
    } else if ((l->fetch >= 0) && (l->pending.cmd == CMD_NONE)) {
        req.want = (uint8_t)COMFORT_MSG_STATION;
        req.index = (uint8_t)l->fetch;
    } else {
        /* the radio state */
    }
    return req;
}

static bool on_state(link_t *l, const comfort_state_t *st)
{
    bool changed = false;
    ack(l, st->ack_seq);
    if (!l->have_version || (st->list_version != l->fetched_version)) {
        l->fetched_version = st->list_version;
        l->have_version = true;
        l->fetch = (st->list_count > 0U) ? 0 : -1;
        lock();
        s_view.count = 0;
        unlock();
        changed = true;
    }
    if (!s_view.online || (st->freq != s_view.st.freq) ||
        (st->list_count != s_view.st.list_count)) {
        ESP_LOGI(COMFORT_TAG, "%s%u.%u MHz, volume %u, %u stations%s",
                 s_view.online ? "" : "module online: ", (unsigned int)st->freq / 100U,
                 ((unsigned int)st->freq / 10U) % 10U, (unsigned int)st->volume,
                 (unsigned int)st->list_count,
                 ((st->flags & COMFORT_ST_READY) != 0U) ? "" : " (no tuner)");
    }
    lock();
    if (!s_view.online || !same_state(&s_view.st, st)) {
        changed = true;
    }
    s_view.st = *st;
    s_view.online = true;
    unlock();
    return changed;
}

static bool on_station(link_t *l, const comfort_station_t *stn)
{
    bool changed = false;
    lock();
    if (((int)stn->index < COMFORT_LIST_MAX) && ((int)stn->index == s_view.count)) {
        s_view.list[s_view.count] = *stn;
        s_view.count++;
        changed = true;
    }
    const int count = s_view.count;
    const int want = (int)s_view.st.list_count;
    unlock();
    l->fetch = ((count < want) && (count < COMFORT_LIST_MAX)) ? count : -1;
    return changed;
}

static bool on_light(link_t *l, const comfort_light_state_t *lt)
{
    bool changed = false;
    ack(l, lt->ack_seq);
    lock();
    if (!s_view.light_ok || (s_view.light_ready != lt->ready) ||
        !comfort_light_equal(&s_view.light, &lt->light)) {
        changed = true;
    }
    s_view.light = lt->light;
    s_view.light_ok = true;
    s_view.light_ready = lt->ready;
    unlock();
    return changed;
}

/* one answer: true when the view changed */
static bool on_answer(link_t *l, int type, const uint8_t *rx, int64_t now)
{
    comfort_state_t st;
    comfort_station_t stn;
    comfort_light_state_t lt;
    bool changed = false;
    bool ok = true;
    if ((type == (int)COMFORT_MSG_STATE) && comfort_decode_state(rx, COMFORT_FRAME_MAX, &st)) {
        changed = on_state(l, &st);
    } else if ((type == (int)COMFORT_MSG_STATION) &&
               comfort_decode_station(rx, COMFORT_FRAME_MAX, &stn)) {
        changed = on_station(l, &stn);
    } else if ((type == (int)COMFORT_MSG_LIGHT) &&
               comfort_decode_light(rx, COMFORT_FRAME_MAX, &lt)) {
        changed = on_light(l, &lt);
    } else {
        ok = false;
        l->fails++;
        if ((l->fails % 50U) == 1U) {
            ESP_LOGW(COMFORT_TAG, "no answer from the comfort module (%u)", (unsigned int)l->fails);
        }
        if (type == (int)COMFORT_MSG_STATE) {
            l->fetch = -1;
        }
    }
    if (ok) {
        l->last_ok = now;
        l->fails = 0U;
    }
    return changed;
}

static void link_task(void *arg)
{
    (void)arg;
    link_t l = {.fetch = -1};

    for (;;) {
        const comfort_request_t req = next_request(&l);
        uint8_t rx[COMFORT_FRAME_MAX];
        const int type = exchange(&req, rx);
        const int64_t now = esp_timer_get_time();
        bool changed = on_answer(&l, type, rx, now);

        if (s_view.online && ((now - l.last_ok) > OFFLINE_US)) {
            lock();
            s_view.online = false;
            s_view.light_ok = false;
            unlock();
            changed = true;
            l.have_version = false;
            ESP_LOGW(COMFORT_TAG, "module offline");
            l.pending.cmd = CMD_NONE;
            (void)xQueueReset(s_cmds);
        }
        if (changed) {
            lock();
            s_change++;
            s_view.change = s_change;
            unlock();
        }

        const bool busy = (l.pending.cmd != CMD_NONE) || (l.fetch >= 0) ||
                          (uxQueueMessagesWaiting(s_cmds) > 0U) ||
                          ((s_view.st.flags & (COMFORT_ST_SCANNING | COMFORT_ST_SEEKING)) != 0U);
        vTaskDelay(pdMS_TO_TICKS((busy && s_view.online) ? POLL_FAST_MS : POLL_MS));
    }
}

esp_err_t comfort_master_start(void)
{
    const i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = COMFORT_I2C_ADDR,
        .scl_speed_hz = 400000U,
        .scl_wait_us = 5000U,
    };
    const esp_err_t err = i2c_master_bus_add_device(board_i2c_bus(), &cfg, &s_comfort_dev);
    if (err != ESP_OK) {
        return err;
    }
    s_cmds = xQueueCreate(8U, sizeof(cmd_t));
    s_lock = xSemaphoreCreateMutex();
    if ((s_cmds == NULL) || (s_lock == NULL)) {
        return ESP_ERR_NO_MEM;
    }
    return (xTaskCreatePinnedToCore(link_task, "comfort_master", 4096U, NULL, 3U, NULL, 0) ==
            pdPASS) ?
               ESP_OK :
               ESP_ERR_NO_MEM;
}

void comfort_master_get(comfort_view_t *v)
{
    if (s_lock == NULL) {
        (void)memset(v, 0, sizeof *v);
        return;
    }
    lock();
    *v = s_view;
    unlock();
}

uint32_t comfort_master_change(void)
{
    return s_change;
}

void comfort_master_cmd(uint8_t cmd, int16_t arg)
{
    const cmd_t c = {.cmd = cmd, .arg = arg};
    if (s_cmds != NULL) {
        (void)xQueueSend(s_cmds, &c, 0U);
    }
}

void comfort_master_set_car(uint8_t car, uint8_t speed, uint8_t ambient)
{
    s_car = car;
    s_speed = speed;
    s_ambient = ambient;
}
