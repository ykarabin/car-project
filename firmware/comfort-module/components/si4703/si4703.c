#include "si4703.h"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define SI4703_ADDR 0x10U
#define SI4703_DEVICE_ID 0x1242U
#define TIMEOUT_MS 50
#define SEEK_LIMIT_MS 15000U
#define SEEK_POLL_MS 20U
#define STC_POLL_MS 10U

#define REG_DEVICEID 0x00U
#define REG_CHIPID 0x01U
#define REG_POWERCFG 0x02U
#define REG_CHANNEL 0x03U
#define REG_SYSCONFIG1 0x04U
#define REG_SYSCONFIG2 0x05U
#define REG_SYSCONFIG3 0x06U
#define REG_TEST1 0x07U
#define REG_STATUSRSSI 0x0AU
#define REG_READCHAN 0x0BU
#define REG_RDSA 0x0CU

#define PC_DMUTE 0x4000U /* 1 = mute off */
#define PC_SKMODE 0x0400U
#define PC_SEEKUP 0x0200U
#define PC_SEEK 0x0100U
#define PC_ENABLE 0x0001U
#define CH_TUNE 0x8000U
#define SC1_RDSIEN 0x8000U
#define SC1_STCIEN 0x4000U
#define SC1_RDS 0x1000U
#define SC1_DE 0x0800U
#define SC1_GPIO2_MASK 0x000CU
#define SC1_GPIO2_INT 0x0004U
#define ST_RDSR 0x8000U
#define ST_STC 0x4000U
#define ST_SFBL 0x2000U
#define ST_ST 0x0100U
#define XOSC_ENABLE 0x8100U
#define SC2_SEEK 0x1910U /* SEEKTH 0x19, band 87.5-108, 100 kHz spacing */
#define SC3_SEEK 0x0048U /* SKSNR 4, SKCNT 8 (AN284 recommended) */

static const char *const SI4703_TAG = "si4703";

static uint16_t be16(const uint8_t *bytes)
{
    return (uint16_t)(((uint32_t)bytes[0] << 8U) | (uint32_t)bytes[1]);
}

static esp_err_t read_from(si4703_t *chip, uint32_t count)
{
    uint8_t bytes[32];
    const esp_err_t err = i2c_master_receive(chip->dev, bytes, (size_t)count * 2U, TIMEOUT_MS);
    if (err == ESP_OK) {
        for (uint32_t i = 0U; i < count; ++i) {
            chip->reg[(REG_STATUSRSSI + i) & 0x0FU] = be16(&bytes[i * 2U]);
        }
    }
    return err;
}

esp_err_t si4703_read_status(si4703_t *chip)
{
    return read_from(chip, 6U);
}

static esp_err_t write_to(si4703_t *chip, uint32_t last)
{
    uint8_t bytes[12] = {0};
    size_t n = 0U;
    for (uint32_t reg = REG_POWERCFG; (reg <= last) && (reg <= REG_TEST1); ++reg) {
        bytes[n] = (uint8_t)(chip->reg[reg] >> 8U);
        bytes[n + 1U] = (uint8_t)(chip->reg[reg] & 0xFFU);
        n += 2U;
    }
    return i2c_master_transmit(chip->dev, bytes, n, TIMEOUT_MS);
}

static esp_err_t start_bus(si4703_t *chip, const si4703_pins_t *pins)
{
    const i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = pins->sda,
        .scl_io_num = pins->scl,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    const i2c_device_config_t dev_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = SI4703_ADDR,
        .scl_speed_hz = 100000U,
    };
    esp_err_t err = i2c_new_master_bus(&bus_config, &chip->bus);
    if (err == ESP_OK) {
        err = i2c_master_bus_add_device(chip->bus, &dev_config, &chip->dev);
    }
    return err;
}

/* SDIO low while RST rises (SEN high) selects 2-wire mode */
static esp_err_t select_2wire(const si4703_pins_t *pins)
{
    const gpio_config_t out = {
        .pin_bit_mask = (1ULL << (uint32_t)pins->sda) | (1ULL << (uint32_t)pins->rst),
        .mode = GPIO_MODE_OUTPUT,
    };
    esp_err_t err = gpio_config(&out);
    if (err == ESP_OK) {
        err = gpio_set_level(pins->sda, 0U);
    }
    if (err == ESP_OK) {
        err = gpio_set_level(pins->rst, 0U);
    }
    vTaskDelay(pdMS_TO_TICKS(2U));
    if (err == ESP_OK) {
        err = gpio_set_level(pins->rst, 1U);
    }
    vTaskDelay(pdMS_TO_TICKS(2U));
    if (err == ESP_OK) {
        err = gpio_reset_pin(pins->sda);
    }
    return err;
}

static esp_err_t power_up(si4703_t *chip)
{
    chip->reg[REG_TEST1] = XOSC_ENABLE;
    esp_err_t err = write_to(chip, REG_TEST1);
    vTaskDelay(pdMS_TO_TICKS(500U));
    if (err == ESP_OK) {
        err = read_from(chip, 16U);
    }
    if (err == ESP_OK) {
        chip->reg[REG_POWERCFG] = (uint16_t)(PC_DMUTE | PC_ENABLE);
        err = write_to(chip, REG_POWERCFG);
    }
    vTaskDelay(pdMS_TO_TICKS(110U));
    if (err == ESP_OK) {
        err = read_from(chip, 16U);
    }
    if (err == ESP_OK) {
        chip->reg[REG_SYSCONFIG1] =
            (uint16_t)((chip->reg[REG_SYSCONFIG1] & ~SC1_GPIO2_MASK) | SC1_RDS | SC1_DE |
                       SC1_RDSIEN | SC1_STCIEN | SC1_GPIO2_INT);
        chip->reg[REG_SYSCONFIG2] = (uint16_t)SC2_SEEK;
        chip->reg[REG_SYSCONFIG3] = (uint16_t)((chip->reg[REG_SYSCONFIG3] & 0xFF00U) | SC3_SEEK);
        err = write_to(chip, REG_SYSCONFIG3);
    }
    vTaskDelay(pdMS_TO_TICKS(110U));
    if (err == ESP_OK) {
        err = read_from(chip, 16U);
    }
    return err;
}

esp_err_t si4703_init(si4703_t *chip, const si4703_pins_t *pins)
{
    esp_err_t err = select_2wire(pins);
    if (err == ESP_OK) {
        err = start_bus(chip, pins);
    }
    if (err == ESP_OK) {
        err = read_from(chip, 16U);
    }
    if (err != ESP_OK) {
        return err;
    }
    ESP_LOGI(SI4703_TAG, "device 0x%04x, chip 0x%04x", chip->reg[REG_DEVICEID],
             chip->reg[REG_CHIPID]);
    if (chip->reg[REG_DEVICEID] != SI4703_DEVICE_ID) {
        ESP_LOGW(SI4703_TAG, "unexpected device id");
    }
    return power_up(chip);
}

static esp_err_t wait_stc(si4703_t *chip, bool set, uint32_t timeout_ms)
{
    esp_err_t err = ESP_ERR_TIMEOUT;
    bool done = false;
    for (uint32_t t = 0U; (t < timeout_ms) && !done; t += STC_POLL_MS) {
        const esp_err_t read = si4703_read_status(chip);
        if (read != ESP_OK) {
            err = read;
            done = true;
        } else if (((chip->reg[REG_STATUSRSSI] & ST_STC) != 0U) ? set : !set) {
            err = ESP_OK;
            done = true;
        } else {
            vTaskDelay(pdMS_TO_TICKS(STC_POLL_MS));
        }
    }
    return err;
}

esp_err_t si4703_tune(si4703_t *chip, uint16_t freq)
{
    uint32_t f = freq;
    if (f < SI4703_FREQ_MIN) {
        f = SI4703_FREQ_MIN;
    }
    if (f > SI4703_FREQ_MAX) {
        f = SI4703_FREQ_MAX;
    }
    chip->reg[REG_CHANNEL] = (uint16_t)(CH_TUNE | ((f - SI4703_FREQ_MIN) / SI4703_FREQ_STEP));
    esp_err_t err = write_to(chip, REG_CHANNEL);
    const esp_err_t tuned = (err == ESP_OK) ? wait_stc(chip, true, 200U) : err;
    chip->reg[REG_CHANNEL] = (uint16_t)(chip->reg[REG_CHANNEL] & ~CH_TUNE);
    err = write_to(chip, REG_CHANNEL);
    if (err == ESP_OK) {
        err = wait_stc(chip, false, 100U);
    }
    return (tuned != ESP_OK) ? tuned : err;
}

bool si4703_seek(si4703_t *chip, bool up, bool wrap, si4703_seek_poll_t poll, void *context)
{
    uint16_t powercfg = (uint16_t)(chip->reg[REG_POWERCFG] & ~(PC_SEEKUP | PC_SKMODE));
    if (up) {
        powercfg = (uint16_t)(powercfg | PC_SEEKUP);
    }
    if (!wrap) {
        powercfg = (uint16_t)(powercfg | PC_SKMODE);
    }
    chip->reg[REG_POWERCFG] = (uint16_t)(powercfg | PC_SEEK);
    if (write_to(chip, REG_POWERCFG) != ESP_OK) {
        return false;
    }
    bool complete = false;
    bool aborted = false;
    for (uint32_t t = 0U; (t < SEEK_LIMIT_MS) && !complete && !aborted; t += SEEK_POLL_MS) {
        complete =
            (si4703_read_status(chip) == ESP_OK) && ((chip->reg[REG_STATUSRSSI] & ST_STC) != 0U);
        if (!complete) {
            aborted = (poll != NULL) && poll(si4703_freq(chip), context);
            vTaskDelay(pdMS_TO_TICKS(SEEK_POLL_MS));
        }
    }
    const bool found = complete && ((chip->reg[REG_STATUSRSSI] & ST_SFBL) == 0U);
    chip->reg[REG_POWERCFG] = (uint16_t)(chip->reg[REG_POWERCFG] & ~PC_SEEK);
    if ((write_to(chip, REG_POWERCFG) != ESP_OK) || (wait_stc(chip, false, 100U) != ESP_OK)) {
        ESP_LOGW(SI4703_TAG, "seek did not end cleanly");
    }
    return found;
}

esp_err_t si4703_set_volume(si4703_t *chip, uint8_t volume)
{
    uint32_t v = volume;
    if (v > SI4703_VOLUME_MAX) {
        v = SI4703_VOLUME_MAX;
    }
    chip->reg[REG_SYSCONFIG2] = (uint16_t)((chip->reg[REG_SYSCONFIG2] & 0xFFF0U) | v);
    return write_to(chip, REG_SYSCONFIG2);
}

esp_err_t si4703_set_mute(si4703_t *chip, bool mute)
{
    uint16_t powercfg = (uint16_t)(chip->reg[REG_POWERCFG] & ~PC_SEEK);
    powercfg = mute ? (uint16_t)(powercfg & ~PC_DMUTE) : (uint16_t)(powercfg | PC_DMUTE);
    chip->reg[REG_POWERCFG] = powercfg;
    return write_to(chip, REG_POWERCFG);
}

uint16_t si4703_freq(const si4703_t *chip)
{
    return (uint16_t)(SI4703_FREQ_MIN + ((chip->reg[REG_READCHAN] & 0x03FFU) * SI4703_FREQ_STEP));
}

uint8_t si4703_rssi(const si4703_t *chip)
{
    return (uint8_t)(chip->reg[REG_STATUSRSSI] & 0xFFU);
}

bool si4703_stereo(const si4703_t *chip)
{
    return (chip->reg[REG_STATUSRSSI] & ST_ST) != 0U;
}

bool si4703_rds_group(const si4703_t *chip, uint16_t block[SI4703_RDS_BLOCKS],
                      uint8_t errors[SI4703_RDS_BLOCKS])
{
    if ((chip->reg[REG_STATUSRSSI] & ST_RDSR) == 0U) {
        return false;
    }
    for (uint32_t i = 0U; i < SI4703_RDS_BLOCKS; ++i) {
        block[i] = chip->reg[REG_RDSA + i];
    }
    errors[0] = (uint8_t)((chip->reg[REG_STATUSRSSI] >> 9U) & 3U);
    errors[1] = (uint8_t)((chip->reg[REG_READCHAN] >> 14U) & 3U);
    errors[2] = (uint8_t)((chip->reg[REG_READCHAN] >> 12U) & 3U);
    errors[3] = (uint8_t)((chip->reg[REG_READCHAN] >> 10U) & 3U);
    return true;
}
