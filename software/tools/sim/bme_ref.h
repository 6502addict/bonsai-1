/* ----------------------------------------------------------------------------
 * bme_ref.h : reference implementations of the BME280 compensation formulas
 *
 *   int32 version : the datasheet (BME280_compensate_T_int32 / _P_int32).
 *   int64 version : the one of the Adafruit driver (Adafruit_BME280.cpp).
 * ------------------------------------------------------------------------- */
#ifndef BME_REF_H
#define BME_REF_H

#include <stdint.h>

/* Calibration of the BME280, in the order of registers 88..9F */
typedef struct {
    int T1, T2, T3, P1, P2, P3, P4, P5, P6, P7, P8, P9;
} bme_calibration;

/* The calibration of the datasheet example */
extern const bme_calibration BME_DATASHEET_CALIBRATION;

/* Temperature in 1/100 degree, and t_fine for the pressure */
int32_t  bme_compensate_t_int32 (int32_t adc_T, const bme_calibration *cal, int32_t *t_fine);
/* Pressure in Pa */
uint32_t bme_compensate_p_int32 (int32_t adc_P, int32_t t_fine, const bme_calibration *cal);
double   bme_compensate_p_int64 (int32_t adc_P, int32_t t_fine, const bme_calibration *cal);

/* Text as the programs print it :  -3.17   and   722.6 */
void bme_format_t (int32_t t, char *out, int size);
void bme_format_p (uint32_t p, char *out, int size);

#endif
