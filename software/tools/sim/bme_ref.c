/* ----------------------------------------------------------------------------
 * bme_ref.c : BME280 compensation formulas, see bme_ref.h
 *
 * The 32 bit formulas wrap exactly as the C of the datasheet does : every
 * intermediate result goes through s32() or u32().
 * ------------------------------------------------------------------------- */
#include <stdio.h>

#include "bme_ref.h"

const bme_calibration BME_DATASHEET_CALIBRATION = {
    27504, 26435, -1000, 36477, -10685, 3024, 2855, 140, -7, 15500, -14600, 6000
};

static int64_t s32 (int64_t x) { return (int32_t)(uint32_t)((uint64_t)x & 0xFFFFFFFFu); }
static int64_t u32 (int64_t x) { return (int64_t)((uint64_t)x & 0xFFFFFFFFu); }

int32_t bme_compensate_t_int32 (int32_t adc_T, const bme_calibration *c, int32_t *t_fine)
{
    int64_t var1, var2, delta, fine;

    var1  = s32(s32(((adc_T >> 3) - ((int64_t)c->T1 << 1)) * c->T2) >> 11);
    delta = (adc_T >> 4) - c->T1;
    var2  = s32(s32((s32(delta * delta) >> 12) * c->T3) >> 14);
    fine  = s32(var1 + var2);
    *t_fine = (int32_t)fine;
    return (int32_t)s32(s32(fine * 5 + 128) >> 8);
}

uint32_t bme_compensate_p_int32 (int32_t adc_P, int32_t t_fine, const bme_calibration *c)
{
    int64_t var1, var2, sq, p;

    var1 = ((int64_t)t_fine >> 1) - 64000;
    sq   = s32(s32(var1 >> 2) * s32(var1 >> 2));
    var2 = s32(s32(sq >> 11) * c->P6);
    var2 = s32(var2 + s32(s32(var1 * c->P5) << 1));
    var2 = s32(s32(var2 >> 2) + s32((int64_t)c->P4 << 16));
    var1 = s32(s32(s32(c->P3 * s32(sq >> 13)) >> 3) + s32(s32(c->P2 * var1) >> 1)) >> 18;
    var1 = s32(s32(s32(32768 + var1) * c->P1) >> 15);
    if (var1 == 0) {
        return 0;
    }
    p = u32(u32(1048576 - adc_P) - u32(var2 >> 12)) * 3125;
    p = u32(p);
    if (p < 0x80000000LL) {
        p = u32(p << 1) / u32(var1);
    } else {
        p = (p / u32(var1)) * 2;
    }
    var1 = s32(c->P9 * s32(s32(s32(p >> 3) * s32(p >> 3)) >> 13)) >> 12;
    var2 = s32(s32(p >> 2) * c->P8) >> 13;
    p    = u32(s32(p) + ((var1 + var2 + c->P7) >> 4));
    return (uint32_t)p;
}

double bme_compensate_p_int64 (int32_t adc_P, int32_t t_fine, const bme_calibration *c)
{
    /* Adafruit_BME280.cpp, readPressure() */
    int64_t var1, var2, var3, var4;

    var1 = (int64_t)t_fine - 128000;
    var2 = var1 * var1 * c->P6;
    var2 = var2 + ((var1 * c->P5) * 131072);
    var2 = var2 + ((int64_t)c->P4 * 34359738368LL);
    var1 = ((var1 * var1 * c->P3) >> 8) + ((var1 * c->P2) * 4096);
    var3 = 140737488355328LL;
    var1 = ((var3 + var1) * c->P1) >> 33;
    if (var1 == 0) {
        return 0;
    }
    var4 = 1048576 - adc_P;
    var4 = (((var4 * 2147483648LL) - var2) * 3125) / var1;
    var1 = (c->P9 * (var4 >> 13) * (var4 >> 13)) >> 25;
    var2 = (c->P8 * var4) >> 19;
    var4 = ((var4 + var1 + var2) >> 8) + ((int64_t)c->P7 * 16);
    return (double)var4 / 256.0;
}

void bme_format_t (int32_t t, char *out, int size)
{
    const char *sign = t < 0 ? "-" : "";
    int32_t magnitude = t < 0 ? -t : t;

    snprintf(out, size, "%s%d.%02d", sign, magnitude / 100, magnitude % 100);
}

void bme_format_p (uint32_t p, char *out, int size)
{
    int64_t tenths = ((int64_t)p * 15001 + 100000) / 200000;

    snprintf(out, size, "%d.%d", (int)(tenths / 10), (int)(tenths % 10));
}
