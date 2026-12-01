#undef NDEBUG
#include <assert.h>
#include <math.h>

#include "bme280.h"

static void put16(uint8_t *b, int v)
{
    const unsigned int u = (unsigned int)v & 0xFFFFU;
    b[0] = (uint8_t)(u & 0xFFU);
    b[1] = (uint8_t)(u >> 8U);
}

/* the compensation example of the Bosch datasheet (BMP280 3.12, the same formulas) and typical
 * humidity trimming */
static void calib(bme280_calib_t *c)
{
    static const int P[8] = {-10685, 3024, 2855, 140, -7, 15500, -14600, 6000};
    uint8_t tp[BME280_CALIB_TP_LEN] = {0U};
    put16(&tp[0], 27504);
    put16(&tp[2], 26435);
    put16(&tp[4], -1000);
    put16(&tp[6], 36477);
    for (int i = 0; i < 8; i++) {
        put16(&tp[8 + (2 * i)], P[i]);
    }
    tp[25] = 75U;                                                                       /* H1 */
    const uint8_t h[BME280_CALIB_H_LEN] = {0x6AU, 0x01U, 0U, 0x13U, 0x29U, 0x03U, 30U}; /* H2..H6 */
    bme280_parse_calib(tp, h, c);
}

static void data(uint8_t d[BME280_DATA_LEN], unsigned int adc_p, unsigned int adc_t,
                 unsigned int adc_h)
{
    d[0] = (uint8_t)(adc_p >> 12U);
    d[1] = (uint8_t)((adc_p >> 4U) & 0xFFU);
    d[2] = (uint8_t)((adc_p & 0x0FU) << 4U);
    d[3] = (uint8_t)(adc_t >> 12U);
    d[4] = (uint8_t)((adc_t >> 4U) & 0xFFU);
    d[5] = (uint8_t)((adc_t & 0x0FU) << 4U);
    d[6] = (uint8_t)(adc_h >> 8U);
    d[7] = (uint8_t)(adc_h & 0xFFU);
}

static void test_calibration_bytes(void)
{
    bme280_calib_t c;
    calib(&c);
    assert(c.t1 == 27504U && c.t2 == 26435 && c.t3 == -1000);
    assert(c.p1 == 36477U && c.p[0] == -10685 && c.p[7] == 6000);
    assert(c.h1 == 75U && c.h2 == 362 && c.h3 == 0U && c.h4 == 313 && c.h5 == 50 && c.h6 == 30);

    const uint8_t tp[BME280_CALIB_TP_LEN] = {0U};
    const uint8_t negative[BME280_CALIB_H_LEN] = {0U, 0U, 0U, 0xFFU, 0xF8U, 0xFFU, 0xF6U};
    bme280_parse_calib(tp, negative, &c); /* the 12-bit H4 and H5 are signed */
    assert(c.h4 == -8 && c.h5 == -1 && c.h6 == -10);
}

static void test_datasheet_example(void)
{
    bme280_calib_t c;
    calib(&c);
    uint8_t d[BME280_DATA_LEN];
    data(d, 415148U, 519888U, 0x6A00U);
    bme280_reading_t r;
    assert(bme280_compensate(&c, d, &r));
    assert(fabsf(r.temp_c - 25.08f) < 0.01f);
    assert(fabsf(r.pressure_hpa - 1006.5327f) < 0.02f);
    assert(r.humidity > 0.0f && r.humidity < 100.0f);
}

static void test_humidity_follows_the_reading(void)
{
    bme280_calib_t c;
    calib(&c);
    uint8_t d[BME280_DATA_LEN];
    bme280_reading_t r;
    float last = -1.0f;
    for (unsigned int adc = 0x5000U; adc < 0x8000U; adc += 0x0800U) { /* 0x8000: not measured */
        data(d, 415148U, 519888U, adc);
        assert(bme280_compensate(&c, d, &r));
        assert(r.humidity >= last && r.humidity <= 100.0f);
        last = r.humidity;
    }
    data(d, 415148U, 519888U, 0xFFFFU);
    assert(bme280_compensate(&c, d, &r) && r.humidity == 100.0f); /* clamped */
}

static void test_skipped_measurement(void)
{
    bme280_calib_t c;
    calib(&c);
    uint8_t d[BME280_DATA_LEN];
    bme280_reading_t r;
    data(d, 0x80000U, 519888U, 0x6A00U);
    assert(!bme280_compensate(&c, d, &r));
    data(d, 415148U, 519888U, 0x8000U);
    assert(!bme280_compensate(&c, d, &r));
}

int main(void)
{
    test_calibration_bytes();
    test_datasheet_example();
    test_humidity_follows_the_reading();
    test_skipped_measurement();
    return 0;
}
