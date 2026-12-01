#ifndef DISPLAY_UNIT_BME280_H
#define DISPLAY_UNIT_BME280_H

#include <stdbool.h>
#include <stdint.h>

/* BME280 registers and compensation (Bosch datasheet, the floating-point formulas), without
 * ESP-IDF. */
#define BME280_REG_CALIB_TP 0x88U /* 26 bytes: T1..T3, P1..P9, (0xA0), H1 */
#define BME280_REG_ID 0xD0U
#define BME280_REG_CALIB_H 0xE1U /* 7 bytes: H2..H6 */
#define BME280_REG_CTRL_HUM 0xF2U
#define BME280_REG_STATUS 0xF3U
#define BME280_REG_CTRL_MEAS 0xF4U
#define BME280_REG_DATA 0xF7U /* 8 bytes: pressure, temperature, humidity */
#define BME280_ID 0x60U
#define BME280_CALIB_TP_LEN 26U
#define BME280_CALIB_H_LEN 7U
#define BME280_DATA_LEN 8U
#define BME280_HUM_X1 0x01U
#define BME280_FORCED_X1 0x25U /* temperature x1, pressure x1, forced mode */
#define BME280_STATUS_MEASURING 0x08U

typedef struct {
    uint16_t t1;
    int16_t t2;
    int16_t t3;
    uint16_t p1;
    int16_t p[8]; /* P2..P9 */
    uint8_t h1;
    int16_t h2;
    uint8_t h3;
    int16_t h4;
    int16_t h5;
    int8_t h6;
} bme280_calib_t;

typedef struct {
    float temp_c;
    float humidity; /* % RH */
    float pressure_hpa;
} bme280_reading_t;

void bme280_parse_calib(const uint8_t tp[BME280_CALIB_TP_LEN], const uint8_t h[BME280_CALIB_H_LEN],
                        bme280_calib_t *c);
/* false when the burst holds a skipped measurement */
bool bme280_compensate(const bme280_calib_t *c, const uint8_t data[BME280_DATA_LEN],
                       bme280_reading_t *out);

#endif
