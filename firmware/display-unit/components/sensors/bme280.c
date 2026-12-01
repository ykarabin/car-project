#include "bme280.h"

#define SKIPPED_20 0x80000U /* a temperature or pressure that was not measured */
#define SKIPPED_16 0x8000U

static uint16_t u16le(const uint8_t *b)
{
    return (uint16_t)((uint16_t)b[0] | (uint16_t)((uint16_t)b[1] << 8U));
}

static int16_t s16le(const uint8_t *b)
{
    return (int16_t)u16le(b);
}

/* a signed 12-bit value from its high byte (signed) and low nibble */
static int16_t s12(uint8_t high, uint8_t nibble)
{
    const int8_t top = (int8_t)high;
    const uint8_t low = nibble & 0x0FU;
    const int32_t v = ((int32_t)top * 16) + (int32_t)low;
    return (int16_t)v;
}

void bme280_parse_calib(const uint8_t tp[BME280_CALIB_TP_LEN], const uint8_t h[BME280_CALIB_H_LEN],
                        bme280_calib_t *c)
{
    c->t1 = u16le(&tp[0]);
    c->t2 = s16le(&tp[2]);
    c->t3 = s16le(&tp[4]);
    c->p1 = u16le(&tp[6]);
    for (uint32_t i = 0U; i < 8U; i++) {
        c->p[i] = s16le(&tp[8U + (2U * i)]);
    }
    c->h1 = tp[25];
    c->h2 = s16le(&h[0]);
    c->h3 = h[2];
    c->h4 = s12(h[3], h[4]);
    c->h5 = s12(h[5], (uint8_t)(h[4] >> 4U));
    c->h6 = (int8_t)h[6];
}

static uint32_t raw20(const uint8_t *b)
{
    return ((uint32_t)b[0] << 12U) | ((uint32_t)b[1] << 4U) | ((uint32_t)b[2] >> 4U);
}

/* returns t_fine, the temperature the other two are compensated with */
static double temperature(const bme280_calib_t *c, double adc, double *temp_c)
{
    const double t1 = (double)c->t1;
    const double d1 = (adc / 16384.0) - (t1 / 1024.0);
    const double d2 = (adc / 131072.0) - (t1 / 8192.0);
    const double var1 = d1 * (double)c->t2;
    const double var2 = (d2 * d2) * (double)c->t3;
    *temp_c = (var1 + var2) / 5120.0;
    return var1 + var2;
}

static double pressure_pa(const bme280_calib_t *c, double adc, double t_fine)
{
    double var1 = (t_fine / 2.0) - 64000.0;
    double var2 = ((var1 * var1) * (double)c->p[4]) / 32768.0;                        /* P6 */
    var2 = var2 + ((var1 * (double)c->p[3]) * 2.0);                                   /* P5 */
    var2 = (var2 / 4.0) + ((double)c->p[2] * 65536.0);                                /* P4 */
    var1 = ((((double)c->p[1] * var1) * var1) / 524288.0) + ((double)c->p[0] * var1); /* P3, P2 */
    var1 = var1 / 524288.0;
    var1 = (1.0 + (var1 / 32768.0)) * (double)c->p1;
    if (var1 == 0.0) {
        return 0.0; /* no division by zero on a blank calibration */
    }
    double p = 1048576.0 - adc;
    p = ((p - (var2 / 4096.0)) * 6250.0) / var1;
    var1 = (((double)c->p[7] * p) * p) / 2147483648.0;   /* P9 */
    var2 = (p * (double)c->p[6]) / 32768.0;              /* P8 */
    return p + ((var1 + var2 + (double)c->p[5]) / 16.0); /* P7 */
}

static double humidity(const bme280_calib_t *c, double adc, double t_fine)
{
    double h = t_fine - 76800.0;
    const double offset = ((double)c->h4 * 64.0) + (((double)c->h5 / 16384.0) * h);
    const double gain =
        1.0 + (((double)c->h6 / 67108864.0) * h * (1.0 + (((double)c->h3 / 67108864.0) * h)));
    h = (adc - offset) * (((double)c->h2 / 65536.0) * gain);
    h = h * (1.0 - (((double)c->h1 * h) / 524288.0));
    if (h > 100.0) {
        h = 100.0;
    }
    if (h < 0.0) {
        h = 0.0;
    }
    return h;
}

bool bme280_compensate(const bme280_calib_t *c, const uint8_t data[BME280_DATA_LEN],
                       bme280_reading_t *out)
{
    const uint32_t adc_p = raw20(&data[0]);
    const uint32_t adc_t = raw20(&data[3]);
    const uint32_t adc_h = ((uint32_t)data[6] << 8U) | (uint32_t)data[7];
    if ((adc_t == SKIPPED_20) || (adc_p == SKIPPED_20) || (adc_h == SKIPPED_16)) {
        return false;
    }
    double temp_c = 0.0;
    const double t_fine = temperature(c, (double)adc_t, &temp_c);
    out->temp_c = (float)temp_c;
    out->pressure_hpa = (float)(pressure_pa(c, (double)adc_p, t_fine) / 100.0);
    out->humidity = (float)humidity(c, (double)adc_h, t_fine);
    return true;
}
