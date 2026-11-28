#include "radio.h"

#include <string.h>

#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"
#include "rds.h"
#include "sdkconfig.h"
#include "si4703.h"
#include "stations.h"

#define DEFAULT_FREQ 10000U
#define DEFAULT_VOLUME 5U
#define LOOP_MS 50U
#define SCAN_RDS_US 2500000
#define SCAN_RDS_POLL_MS 30U
#define SAVE_DELAY_US 3000000
#define STATUS_PERIOD_US 1000000
#define NO_INT_PERIOD_US 250000
#define RDS_SEEN_US 3000000
#define NOTE_INT 1U
#define NOTE_CMD 2U
#define QUEUE_LENGTH 8U
#define MUTE_TOGGLE 2

typedef struct {
    uint8_t cmd;
    int16_t arg;
} command_t;

static const char *const RADIO_TAG = "radio";

static si4703_t s_chip;
static QueueHandle_t s_queue;
static TaskHandle_t s_radio_task;
static SemaphoreHandle_t s_lock;

/* guarded by s_lock */
static comfort_state_t s_state;
static stations_t s_stations;
static uint8_t s_list_version;

static rds_t s_rds;
static int64_t s_rds_seen;
static int64_t s_save_at;
static uint8_t s_volume = DEFAULT_VOLUME;
static bool s_mute;
static bool s_ready;
static bool s_seeking;
static bool s_scanning;

static volatile bool s_abort;
static volatile uint8_t s_car;
static volatile bool s_int_seen;

static void lock(void)
{
    (void)xSemaphoreTake(s_lock, portMAX_DELAY);
}

static void unlock(void)
{
    (void)xSemaphoreGive(s_lock);
}

static void check(esp_err_t err, const char *what)
{
    if (err != ESP_OK) {
        ESP_LOGW(RADIO_TAG, "%s: %s", what, esp_err_to_name(err));
    }
}

static void list_changed(void)
{
    s_list_version = (uint8_t)(s_list_version + 1U);
}

static void load(uint16_t *freq)
{
    nvs_handle_t h;
    if (nvs_open("radio", NVS_READONLY, &h) != ESP_OK) {
        return;
    }
    uint16_t f = 0U;
    uint8_t v = 0U;
    if ((nvs_get_u16(h, "freq", &f) == ESP_OK) && (f >= SI4703_FREQ_MIN) &&
        (f <= SI4703_FREQ_MAX)) {
        *freq = f;
    }
    if ((nvs_get_u8(h, "vol", &v) == ESP_OK) && (v <= COMFORT_VOLUME_MAX)) {
        s_volume = v;
    }
    static station_t saved[STATIONS_MAX];
    size_t bytes = sizeof(saved);
    if (nvs_get_blob(h, "stations", saved, &bytes) == ESP_OK) {
        lock();
        const bool valid = stations_load(&s_stations, saved, bytes);
        list_changed();
        unlock();
        if (!valid) {
            ESP_LOGW(RADIO_TAG, "saved station list is invalid, starting empty");
        }
    }
    nvs_close(h);
}

static void save(void)
{
    s_save_at = 0;
    nvs_handle_t h;
    esp_err_t err = nvs_open("radio", NVS_READWRITE, &h);
    if (err == ESP_OK) {
        lock();
        const stations_t list = s_stations;
        unlock();
        err = nvs_set_u16(h, "freq", si4703_freq(&s_chip));
        if (err == ESP_OK) {
            err = nvs_set_u8(h, "vol", s_volume);
        }
        if (err == ESP_OK) {
            err = nvs_set_blob(h, "stations", list.item, sizeof(station_t) * list.count);
        }
        if (err == ESP_OK) {
            err = nvs_commit(h);
        }
        nvs_close(h);
    }
    check(err, "save");
}

static void save_later(void)
{
    s_save_at = esp_timer_get_time() + SAVE_DELAY_US;
}

static void publish(void)
{
    const int64_t now = esp_timer_get_time();
    comfort_state_t st;
    (void)memset(&st, 0, sizeof(st));
    st.freq = si4703_freq(&s_chip);
    st.rssi = si4703_rssi(&s_chip);
    st.volume = s_volume;
    uint32_t flags = 0U;
    flags |= s_ready ? COMFORT_ST_READY : 0U;
    flags |= s_mute ? COMFORT_ST_MUTE : 0U;
    flags |= s_seeking ? COMFORT_ST_SEEKING : 0U;
    flags |= s_scanning ? COMFORT_ST_SCANNING : 0U;
    flags |= (!s_seeking && si4703_stereo(&s_chip)) ? COMFORT_ST_STEREO : 0U;
    flags |= ((s_rds_seen != 0) && ((now - s_rds_seen) < RDS_SEEN_US)) ? COMFORT_ST_RDS : 0U;
    (void)memcpy(st.ps, s_rds.ps, sizeof(st.ps));
    (void)memcpy(st.rt, s_rds.rt, sizeof(st.rt));
    lock();
    const int32_t at = stations_find(&s_stations, st.freq);
    if ((at >= 0) && ((s_stations.item[at].flags & COMFORT_STATION_FAV) != 0U)) {
        flags |= COMFORT_ST_FAV;
    }
    st.flags = (uint8_t)flags;
    st.list_count = (uint8_t)s_stations.count;
    st.list_version = s_list_version;
    s_state = st;
    unlock();
}

static void read_tuner(void)
{
    if (si4703_read_status(&s_chip) != ESP_OK) {
        return;
    }
    uint16_t block[SI4703_RDS_BLOCKS];
    uint8_t errors[SI4703_RDS_BLOCKS];
    if (si4703_rds_group(&s_chip, block, errors) && rds_decode(&s_rds, block, errors)) {
        s_rds_seen = esp_timer_get_time();
    }
}

static void apply_volume(void)
{
    static uint8_t s_applied_volume = 0xFFU;
    uint8_t v = s_volume;
    if (((s_car & COMFORT_CAR_ALERT) != 0U) && (v > (uint8_t)CONFIG_RADIO_DUCK_VOLUME)) {
        v = (uint8_t)CONFIG_RADIO_DUCK_VOLUME;
    }
    if (v != s_applied_volume) {
        check(si4703_set_volume(&s_chip, v), "volume");
        s_applied_volume = v;
    }
}

static void forget_rds(void)
{
    rds_reset(&s_rds);
    s_rds_seen = 0;
}

static void tune(uint16_t freq)
{
    forget_rds();
    check(si4703_tune(&s_chip, freq), "tune");
    publish();
    save_later();
}

static bool seek_poll(uint16_t freq, void *context)
{
    (void)freq;
    (void)context;
    publish();
    command_t queued;
    return s_abort || (!s_scanning && (xQueuePeek(s_queue, &queued, 0U) == pdTRUE));
}

static void seek(int32_t dir)
{
    forget_rds();
    s_seeking = true;
    s_abort = false;
    (void)si4703_seek(&s_chip, dir > 0, true, seek_poll, NULL);
    s_seeking = false;
    publish();
    save_later();
}

static void station_step(int32_t dir)
{
    lock();
    const uint16_t freq = stations_next(&s_stations, si4703_freq(&s_chip), dir);
    unlock();
    if (freq == 0U) {
        seek(dir);
    } else {
        tune(freq);
    }
}

static void toggle_fav(uint16_t freq)
{
    lock();
    if (stations_toggle_fav(&s_stations, freq, si4703_rssi(&s_chip), s_rds.ps)) {
        list_changed();
    }
    unlock();
    save_later();
}

static void collect_ps(void)
{
    const int64_t until = esp_timer_get_time() + SCAN_RDS_US;
    while (!s_abort && (esp_timer_get_time() < until) && (s_rds.ps[0] == '\0')) {
        read_tuner();
        vTaskDelay(pdMS_TO_TICKS(SCAN_RDS_POLL_MS));
    }
}

static void scan(void)
{
    ESP_LOGI(RADIO_TAG, "scan");
    const uint16_t before = si4703_freq(&s_chip);
    s_scanning = true;
    s_abort = false;
    check(si4703_set_mute(&s_chip, true), "mute");
    lock();
    stations_keep_favourites(&s_stations);
    list_changed();
    unlock();

    forget_rds();
    check(si4703_tune(&s_chip, SI4703_FREQ_MIN), "tune");
    bool found = true;
    while (!s_abort && found) {
        forget_rds();
        s_seeking = true;
        found = si4703_seek(&s_chip, true, false, seek_poll, NULL);
        s_seeking = false;
        if (found) {
            publish();
            collect_ps();
            lock();
            if (stations_put(&s_stations, si4703_freq(&s_chip), si4703_rssi(&s_chip), s_rds.ps)) {
                list_changed();
            }
            unlock();
            publish();
        }
    }
    s_scanning = false;
    s_abort = false;

    lock();
    const uint16_t back = ((stations_find(&s_stations, before) < 0) && (s_stations.count > 0U)) ?
                              s_stations.item[0].freq :
                              before;
    const uint32_t count = s_stations.count;
    unlock();
    tune(back);
    check(si4703_set_mute(&s_chip, s_mute), "mute");
    save();
    ESP_LOGI(RADIO_TAG, "scan done: %u stations", (unsigned)count);
}

static uint16_t step_freq(int16_t dir)
{
    uint32_t f = si4703_freq(&s_chip);
    if (dir > 0) {
        f = (f >= SI4703_FREQ_MAX) ? SI4703_FREQ_MIN : (f + SI4703_FREQ_STEP);
    } else {
        f = (f <= SI4703_FREQ_MIN) ? SI4703_FREQ_MAX : (f - SI4703_FREQ_STEP);
    }
    return (uint16_t)f;
}

static void set_volume(int16_t volume)
{
    s_volume = (volume < 0) ?
                   0U :
                   ((volume > (int16_t)COMFORT_VOLUME_MAX) ? (uint8_t)COMFORT_VOLUME_MAX :
                                                             (uint8_t)volume);
    if ((s_volume > 0U) && s_mute) {
        s_mute = false;
        check(si4703_set_mute(&s_chip, false), "mute");
    }
    apply_volume();
    save_later();
}

static void run_command(const command_t *c)
{
    switch (c->cmd) {
    case COMFORT_CMD_TUNE: tune((uint16_t)c->arg); break;
    case COMFORT_CMD_STEP: tune(step_freq(c->arg)); break;
    case COMFORT_CMD_SEEK: seek(c->arg); break;
    case COMFORT_CMD_STATION: station_step(c->arg); break;
    case COMFORT_CMD_VOLUME: set_volume(c->arg); break;
    case COMFORT_CMD_MUTE:
        if (c->arg == (int16_t)MUTE_TOGGLE) {
            s_mute = !s_mute;
        } else {
            s_mute = c->arg != (int16_t)0;
        }
        check(si4703_set_mute(&s_chip, s_mute), "mute");
        break;
    case COMFORT_CMD_SCAN:
        if (c->arg != 0) {
            scan();
        }
        break;
    case COMFORT_CMD_FAV: toggle_fav((uint16_t)c->arg); break;
    default: break;
    }
    publish();
}

/* cppcheck-suppress constParameterCallback */
static void IRAM_ATTR on_tuner_int(void *context)
{
    (void)context;
    s_int_seen = true;
    BaseType_t woken = pdFALSE;
    (void)xTaskNotifyFromISR(s_radio_task, NOTE_INT, eSetBits, &woken);
    if (woken == pdTRUE) {
        portYIELD_FROM_ISR();
    }
}

static esp_err_t start_int_pin(void)
{
#if CONFIG_RADIO_TUNER_INT_GPIO >= 0
    const gpio_config_t in = {
        .pin_bit_mask = 1ULL << (uint32_t)CONFIG_RADIO_TUNER_INT_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .intr_type = GPIO_INTR_NEGEDGE,
    };
    esp_err_t err = gpio_config(&in);
    if (err == ESP_OK) {
        err = gpio_install_isr_service(0);
    }
    if (err == ESP_OK) {
        err = gpio_isr_handler_add((gpio_num_t)CONFIG_RADIO_TUNER_INT_GPIO, on_tuner_int, NULL);
    }
    return err;
#else
    return ESP_OK;
#endif
}

static bool status_due(uint32_t note, int64_t now, int64_t last)
{
    return ((note & NOTE_INT) != 0U) || ((now - last) > STATUS_PERIOD_US) ||
           (!s_int_seen && ((now - last) > NO_INT_PERIOD_US));
}

static void radio_task(void *context)
{
    (void)context;
    uint16_t freq = DEFAULT_FREQ;
    load(&freq);
    const si4703_pins_t pins = {
        .sda = (gpio_num_t)CONFIG_RADIO_TUNER_SDA_GPIO,
        .scl = (gpio_num_t)CONFIG_RADIO_TUNER_SCL_GPIO,
        .rst = (gpio_num_t)CONFIG_RADIO_TUNER_RST_GPIO,
    };
    const esp_err_t err = si4703_init(&s_chip, &pins);
    if (err != ESP_OK) {
        ESP_LOGE(RADIO_TAG, "tuner not found (%s): wiring, SEN to 3V3, I2C pull-ups",
                 esp_err_to_name(err));
        publish();
        vTaskDelete(NULL);
        return;
    }
    check(start_int_pin(), "tuner interrupt");
    s_ready = true;
    apply_volume();
    tune(freq);
    s_save_at = 0;
    const uint32_t mhz = (uint32_t)freq / 100U;
    const uint32_t tenth = ((uint32_t)freq / 10U) % 10U;
    ESP_LOGI(RADIO_TAG, "ready: %u.%u MHz, volume %u, %u stations", (unsigned)mhz, (unsigned)tenth,
             (unsigned)s_volume, (unsigned)s_stations.count);

    /* read on GPIO2 pulses (RDS groups) and once a second: bus traffic is audible */
    int64_t last_read = 0;
    for (;;) {
        uint32_t note = 0U;
        (void)xTaskNotifyWait(0U, UINT32_MAX, &note, pdMS_TO_TICKS(LOOP_MS));
        command_t c;
        while (xQueueReceive(s_queue, &c, 0U) == pdTRUE) {
            run_command(&c);
        }
        const int64_t now = esp_timer_get_time();
        if (status_due(note, now, last_read)) {
            last_read = now;
            read_tuner();
        }
        apply_volume();
        publish();
        if ((s_save_at != 0) && (now > s_save_at)) {
            save();
        }
    }
}

esp_err_t radio_start(void)
{
    const int pins[] = {CONFIG_RADIO_TUNER_SDA_GPIO, CONFIG_RADIO_TUNER_SCL_GPIO,
                        CONFIG_RADIO_TUNER_RST_GPIO};
    for (uint32_t i = 0U; i < 3U; ++i) {
        if (!GPIO_IS_VALID_OUTPUT_GPIO(pins[i]) || (pins[i] == CONFIG_RADIO_TUNER_INT_GPIO)) {
            return ESP_ERR_INVALID_ARG;
        }
    }
    s_queue = xQueueCreate(QUEUE_LENGTH, sizeof(command_t));
    s_lock = xSemaphoreCreateMutex();
    if ((s_queue == NULL) || (s_lock == NULL)) {
        return ESP_ERR_NO_MEM;
    }
    stations_clear(&s_stations);
    forget_rds();
    publish();
    return (xTaskCreate(radio_task, "radio", 4096U, NULL, 5U, &s_radio_task) == pdPASS) ?
               ESP_OK :
               ESP_ERR_NO_MEM;
}

void radio_command(uint8_t cmd, int16_t arg)
{
    if ((cmd == (uint8_t)COMFORT_CMD_SCAN) && (arg == 0)) {
        s_abort = true; /* must reach a running scan */
        return;
    }
    const command_t c = {.cmd = cmd, .arg = arg};
    if (xQueueSend(s_queue, &c, 0U) != pdTRUE) {
        ESP_LOGW(RADIO_TAG, "command queue full");
    } else if (s_radio_task != NULL) {
        (void)xTaskNotify(s_radio_task, NOTE_CMD, eSetBits);
    } else {
        /* the task picks it up once started */
    }
}

void radio_set_car(uint8_t car)
{
    s_car = car;
}

void radio_get_state(comfort_state_t *state)
{
    lock();
    *state = s_state;
    unlock();
}

bool radio_get_station(uint8_t index, comfort_station_t *station)
{
    bool ok = false;
    lock();
    if (index < s_stations.count) {
        const station_t *s = &s_stations.item[index];
        (void)memset(station, 0, sizeof(*station));
        station->index = index;
        station->flags = s->flags;
        station->freq = s->freq;
        station->rssi = s->rssi;
        (void)memcpy(station->ps, s->ps, COMFORT_PS_LEN);
        ok = true;
    }
    unlock();
    return ok;
}
