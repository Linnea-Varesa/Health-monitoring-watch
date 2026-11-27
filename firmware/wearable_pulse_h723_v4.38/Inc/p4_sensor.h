#ifndef P4_SENSOR_H
#define P4_SENSOR_H

#include <stdint.h>
#include "p4_config.h"

typedef enum
{
    P4_SENSOR_CAL_IDLE = 0,
    P4_SENSOR_CAL_ZERO = 1,
    P4_SENSOR_CAL_FULL = 2
} P4_SensorCalState;

/* The state is intentionally simple: it is a safety gate for pulse analysis,
 * not a claim of a medical-quality contact classification. */
typedef enum
{
    P4_WEAR_NO_SENSOR = 0,
    P4_WEAR_NEEDS_ZERO = 1,
    P4_WEAR_CALIBRATING = 2,
    P4_WEAR_STABLE = 3
} P4_WearState;

typedef struct
{
    uint32_t calibration_sum;
    uint32_t rejected_samples;
    int32_t filtered_delta_q8;
    int32_t motion_q8;
    int32_t previous_filtered_delta;
    uint16_t median_history[P4_SENSOR_MEDIAN_WINDOW];
    uint16_t calibration_count;
    uint16_t calibration_settle_count;
    uint16_t zero_carrier;
    uint16_t full_carrier;
    uint16_t selftest_off_carrier;
    uint16_t selftest_on_carrier;
    uint16_t selftest_threshold;
    uint16_t selftest_ratio_permille;
    uint16_t motion;
    uint8_t median_count;
    uint8_t median_index;
    uint8_t zeroed;
    uint8_t full_valid;
    uint8_t selftest_done;
    uint8_t sensor_present;
    P4_SensorCalState cal_state;
} P4_SensorProcessor;

typedef struct
{
    uint16_t carrier;          /* robust median carrier used downstream */
    uint16_t raw_carrier;      /* unfiltered coherent I/Q magnitude */
    uint16_t zero_carrier;
    uint16_t full_carrier;
    uint16_t selftest_off_carrier;
    uint16_t selftest_on_carrier;
    uint16_t selftest_threshold;
    uint16_t selftest_ratio_permille;
    uint16_t motion;
    uint32_t rejected_samples;
    int16_t signed_delta;
    int16_t filtered_delta;
    uint8_t pressure_percent;
    uint8_t percent_valid;
    uint8_t calibrating;
    uint8_t calibration_kind;
    uint8_t sensor_present;
    uint8_t selftest_done;
    uint8_t zeroed;
    uint8_t full_valid;
    uint8_t outlier;           /* diagnostic: robust filter rejected this sample */
    uint8_t stable;            /* valid path + completed zero; no movement gate */
    uint8_t wear_state;
} P4_SensorResult;

void P4_Sensor_Init(P4_SensorProcessor *p);
void P4_Sensor_StartZero(P4_SensorProcessor *p);
void P4_Sensor_StartFull(P4_SensorProcessor *p);
void P4_Sensor_ClearCalibration(P4_SensorProcessor *p);
void P4_Sensor_SetSelfTest(P4_SensorProcessor *p, uint16_t off_carrier, uint16_t on_carrier);
void P4_Sensor_Process(P4_SensorProcessor *p, uint16_t carrier, P4_SensorResult *out);

#endif /* P4_SENSOR_H */
