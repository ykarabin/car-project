#include "comfort_slave.h"

#include <string.h>

#include "driver/i2c_slave.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "slave_session.h"

#define EV_RX 1U
#define EV_TX 2U
#define WRITE_TIMEOUT_MS 10
#define FIFO_FIRST 31U
#define LOG_PERIOD_US 10000000
#define BUFFER_DEPTH 256U

static const char *const SLAVE_TAG = "comfort_slave";

static i2c_slave_dev_handle_t s_dev;
static TaskHandle_t s_slave_task;
static comfort_slave_handlers_t s_handlers;
static uint8_t s_rx[COMFORT_FRAME_MAX];
static volatile uint32_t s_rx_len;

/* cppcheck-suppress constParameterCallback */
static bool IRAM_ATTR on_receive(i2c_slave_dev_handle_t dev,
                                 const i2c_slave_rx_done_event_data_t *evt, void *context)
{
    (void)dev;
    (void)context;
    const uint32_t n = (evt->length < COMFORT_FRAME_MAX) ? evt->length : COMFORT_FRAME_MAX;
    for (uint32_t i = 0U; i < n; ++i) {
        s_rx[i] = evt->buffer[i];
    }
    s_rx_len = n;
    BaseType_t woken = pdFALSE;
    (void)xTaskNotifyFromISR(s_slave_task, EV_RX, eSetBits, &woken);
    return woken == pdTRUE;
}

/* cppcheck-suppress constParameterCallback */
static bool IRAM_ATTR on_request(i2c_slave_dev_handle_t dev,
                                 const i2c_slave_request_event_data_t *evt, void *context)
{
    (void)dev;
    (void)evt;
    (void)context;
    BaseType_t woken = pdFALSE;
    (void)xTaskNotifyFromISR(s_slave_task, EV_TX, eSetBits, &woken);
    return woken == pdTRUE;
}

/* ESP-IDF 6.0 i2c_slave_write() fills the 32-byte hardware FIFO only when the whole write fits,
 * otherwise the master reads 0xFF: the first 31 bytes go separately, the FIFO interrupt tops up the
 * rest. */
static void queue_answer(const uint8_t tx[COMFORT_FRAME_MAX], bool fresh)
{
    if (fresh && (i2c_slave_reset_tx_fifo(s_dev) != ESP_OK)) {
        ESP_LOGW(SLAVE_TAG, "tx fifo reset failed");
    }
    uint32_t first = 0U;
    uint32_t rest = 0U;
    const esp_err_t a = i2c_slave_write(s_dev, tx, FIFO_FIRST, &first, WRITE_TIMEOUT_MS);
    const esp_err_t b = i2c_slave_write(s_dev, &tx[FIFO_FIRST], COMFORT_FRAME_MAX - FIFO_FIRST,
                                        &rest, WRITE_TIMEOUT_MS);
    if ((a != ESP_OK) || (b != ESP_OK) || ((first + rest) != COMFORT_FRAME_MAX)) {
        ESP_LOGW(SLAVE_TAG, "answer queued %u of %u bytes", (unsigned)(first + rest),
                 (unsigned)COMFORT_FRAME_MAX);
    }
}

static void slave_task(void *context)
{
    (void)context;
    slave_session_t session;
    (void)memset(&session, 0, sizeof(session));
    int64_t log_at = esp_timer_get_time() + LOG_PERIOD_US;
    uint8_t rx[COMFORT_FRAME_MAX];
    uint8_t tx[COMFORT_FRAME_MAX];

    for (;;) {
        uint32_t ev = 0U;
        (void)xTaskNotifyWait(0U, UINT32_MAX, &ev, pdMS_TO_TICKS(1000U));
        if ((ev & EV_RX) != 0U) {
            const uint32_t n = s_rx_len;
            (void)memcpy(rx, s_rx, n);
            slave_session_answer(&session, &s_handlers, rx, n, tx);
            queue_answer(tx, true);
        } else if ((ev & EV_TX) != 0U) {
            slave_session_answer(&session, &s_handlers, NULL, 0U, tx);
            queue_answer(tx, false);
        } else {
            /* timeout: only the statistics below */
        }
        if (esp_timer_get_time() > log_at) {
            log_at = esp_timer_get_time() + LOG_PERIOD_US;
            ESP_LOGI(SLAVE_TAG, "%u requests, %u bad in 10 s", (unsigned)session.requests,
                     (unsigned)session.bad);
            session.requests = 0U;
            session.bad = 0U;
        }
    }
}

esp_err_t comfort_slave_start(const comfort_slave_handlers_t *handlers)
{
    if ((handlers == NULL) || (handlers->command == NULL) || (handlers->car == NULL) ||
        (handlers->state == NULL) || (handlers->station == NULL) || (handlers->light == NULL) ||
        !GPIO_IS_VALID_GPIO(CONFIG_COMFORT_SLAVE_SDA_GPIO) ||
        !GPIO_IS_VALID_GPIO(CONFIG_COMFORT_SLAVE_SCL_GPIO) ||
        (CONFIG_COMFORT_SLAVE_SDA_GPIO == CONFIG_COMFORT_SLAVE_SCL_GPIO)) {
        return ESP_ERR_INVALID_ARG;
    }
    s_handlers = *handlers;
    if (xTaskCreate(slave_task, "comfort_slave", 4096U, NULL, 6U, &s_slave_task) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    const i2c_slave_config_t config = {
        .i2c_port = I2C_NUM_1,
        .sda_io_num = (gpio_num_t)CONFIG_COMFORT_SLAVE_SDA_GPIO,
        .scl_io_num = (gpio_num_t)CONFIG_COMFORT_SLAVE_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .send_buf_depth = BUFFER_DEPTH,
        .receive_buf_depth = BUFFER_DEPTH,
        .slave_addr = COMFORT_I2C_ADDR,
        .addr_bit_len = I2C_ADDR_BIT_LEN_7,
    };
    esp_err_t err = i2c_new_slave_device(&config, &s_dev);
    if (err == ESP_OK) {
        const i2c_slave_event_callbacks_t callbacks = {.on_receive = on_receive,
                                                       .on_request = on_request};
        err = i2c_slave_register_event_callbacks(s_dev, &callbacks, NULL);
    }
    return err;
}
