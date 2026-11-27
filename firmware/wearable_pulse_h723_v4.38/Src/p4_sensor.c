#include "p4_sensor.h"
#include <string.h>

static int16_t clamp_i16(int32_t value)
{
    if (value > 32767) return 32767;
    if (value < -32768) return -32768;
    return (int16_t)value;
}

static uint16_t abs_diff_u16(uint16_t a, uint16_t b)
{
    return (a >= b) ? (uint16_t)(a - b) : (uint16_t)(b - a);
}

static int32_t abs_i32(int32_t value)
{
    return (value < 0) ? -value : value;
}

static uint16_t median_u16(const uint16_t *values, uint8_t count)
{
    uint16_t sorted[P4_SENSOR_MEDIAN_WINDOW];
    uint8_t i;
    uint8_t j;

    if ((values == NULL) || (count == 0U)) return 0U;
    for (i = 0U; i < count; ++i) sorted[i] = values[i];
    for (i = 1U; i < count; ++i)
    {
        uint16_t key = sorted[i];
        j = i;
        while ((j > 0U) && (sorted[j - 1U] > key))
        {
            sorted[j] = sorted[j - 1U];
            --j;
        }
        sorted[j] = key;
    }
    return sorted[count / 2U];
}

/* Returns the local median and flags only isolated points. A sustained change
 * naturally becomes the new median within the five-sample (100 ms) window. */
static uint16_t robust_carrier(P4_SensorProcessor *p, uint16_t raw, uint8_t *outlier)
{
    uint16_t median;
    uint16_t deviations[P4_SENSOR_MEDIAN_WINDOW];
    uint16_t mad;
    uint32_t threshold;
    uint8_t i;

    p->median_history[p->median_index] = raw;
    p->median_index = (uint8_t)((p->median_index + 1U) % P4_SENSOR_MEDIAN_WINDOW);
    if (p->median_count < P4_SENSOR_MEDIAN_WINDOW) p->median_count++;

    median = median_u16(p->median_history, p->median_count);
    *outlier = 0U;
    if (p->median_count >= 3U)
    {
        for (i = 0U; i < p->median_count; ++i)
        {
            deviations[i] = abs_diff_u16(p->median_history[i], median);
        }
        mad = median_u16(deviations, p->median_count);
        threshold = (uint32_t)P4_SENSOR_OUTLIER_MIN_COUNTS +
                    (uint32_t)mad * P4_SENSOR_OUTLIER_MAD_FACTOR;
        if (threshold > 65535U) threshold = 65535U;
        if (abs_diff_u16(raw, median) > (uint16_t)threshold)
        {
            *outlier = 1U;
            p->rejected_samples++;
        }
    }
    return median;
}

static uint8_t wear_state(const P4_SensorProcessor *p, uint8_t outlier)
{
    if (p->sensor_present == 0U) return P4_WEAR_NO_SENSOR;
    if (p->cal_state != P4_SENSOR_CAL_IDLE) return P4_WEAR_CALIBRATING;
    (void)outlier;
    if (p->zeroed == 0U) return P4_WEAR_NEEDS_ZERO;
    /* Motion remains available in SENSOR? diagnostics, but never blocks use. */
    return P4_WEAR_STABLE;
}

void P4_Sensor_Init(P4_SensorProcessor *p)
{
    if (p == NULL) return;
    memset(p, 0, sizeof(*p));
}

void P4_Sensor_StartZero(P4_SensorProcessor *p)
{
    if ((p == NULL) || !p->sensor_present) return;
    p->calibration_sum = 0U;
    p->calibration_count = 0U;
    p->calibration_settle_count = 0U;
    p->cal_state = P4_SENSOR_CAL_ZERO;
}

void P4_Sensor_StartFull(P4_SensorProcessor *p)
{
    if ((p == NULL) || !p->zeroed || !p->sensor_present) return;
    p->calibration_sum = 0U;
    p->calibration_count = 0U;
    p->calibration_settle_count = 0U;
    p->cal_state = P4_SENSOR_CAL_FULL;
}

void P4_Sensor_ClearCalibration(P4_SensorProcessor *p)
{
    uint16_t off_carrier;
    uint16_t on_carrier;
    uint16_t threshold;
    uint16_t ratio;
    uint8_t selftest_done;
    uint8_t sensor_present;

    if (p == NULL) return;
    off_carrier = p->selftest_off_carrier;
    on_carrier = p->selftest_on_carrier;
    threshold = p->selftest_threshold;
    ratio = p->selftest_ratio_permille;
    selftest_done = p->selftest_done;
    sensor_present = p->sensor_present;
    P4_Sensor_Init(p);
    p->selftest_off_carrier = off_carrier;
    p->selftest_on_carrier = on_carrier;
    p->selftest_threshold = threshold;
    p->selftest_ratio_permille = ratio;
    p->selftest_done = selftest_done;
    p->sensor_present = sensor_present;
}

void P4_Sensor_SetSelfTest(P4_SensorProcessor *p, uint16_t off_carrier, uint16_t on_carrier)
{
    uint16_t adaptive_guard;
    uint32_t threshold;
    uint32_t ratio;

    if (p == NULL) return;
    adaptive_guard = (uint16_t)(off_carrier / P4_SENSOR_PRESENT_GUARD_DIV);
    if (adaptive_guard < P4_SENSOR_PRESENT_MARGIN) adaptive_guard = P4_SENSOR_PRESENT_MARGIN;
    threshold = (uint32_t)off_carrier + adaptive_guard;
    if (threshold > 65535U) threshold = 65535U;
    ratio = ((uint32_t)on_carrier * 1000U) / ((off_carrier == 0U) ? 1U : off_carrier);
    if (ratio > 65535U) ratio = 65535U;

    p->selftest_off_carrier = off_carrier;
    p->selftest_on_carrier = on_carrier;
    p->selftest_threshold = (uint16_t)threshold;
    p->selftest_ratio_permille = (uint16_t)ratio;
    p->selftest_done = 1U;
    p->sensor_present = ((on_carrier >= p->selftest_threshold) &&
                         (ratio >= P4_SENSOR_PRESENT_RATIO_PM)) ? 1U : 0U;
}

void P4_Sensor_Process(P4_SensorProcessor *p, uint16_t raw_carrier, P4_SensorResult *out)
{
    int32_t signed_delta = 0;
    int32_t filtered_delta = 0;
    int32_t change;
    int32_t numerator;
    int32_t denominator;
    int32_t percent;
    uint16_t required_samples;
    uint16_t carrier;
    uint8_t outlier;
    uint8_t state;

    if ((p == NULL) || (out == NULL)) return;
    memset(out, 0, sizeof(*out));
    carrier = robust_carrier(p, raw_carrier, &outlier);

    if (p->cal_state != P4_SENSOR_CAL_IDLE)
    {
        required_samples = (p->cal_state == P4_SENSOR_CAL_ZERO) ?
                           P4_SENSOR_ZERO_SAMPLES : P4_SENSOR_FULL_SAMPLES;
        if ((p->cal_state == P4_SENSOR_CAL_ZERO) &&
            (p->calibration_settle_count < P4_SENSOR_ZERO_SETTLE_SAMPLES))
        {
            p->calibration_settle_count++;
        }
        else
        {
            p->calibration_sum += carrier;
            if (p->calibration_count < required_samples) p->calibration_count++;
        }
        if (p->calibration_count >= required_samples)
        {
            uint16_t average = (uint16_t)(p->calibration_sum / p->calibration_count);
            if (p->cal_state == P4_SENSOR_CAL_ZERO)
            {
                p->zero_carrier = average;
                p->zeroed = 1U;
                p->full_valid = 0U;
                p->full_carrier = 0U;
                p->filtered_delta_q8 = 0;
                p->previous_filtered_delta = 0;
                p->motion_q8 = 0;
                p->motion = 0U;
            }
            else
            {
                p->full_carrier = average;
                p->full_valid = (abs_diff_u16(p->full_carrier, p->zero_carrier) >=
                                 P4_SENSOR_MIN_CAL_SPAN) ? 1U : 0U;
            }
            p->cal_state = P4_SENSOR_CAL_IDLE;
            p->calibration_sum = 0U;
            p->calibration_count = 0U;
            p->calibration_settle_count = 0U;
        }
    }

    if (p->zeroed)
    {
        signed_delta = (int32_t)carrier - (int32_t)p->zero_carrier;
        p->filtered_delta_q8 += ((((int32_t)signed_delta << 8) - p->filtered_delta_q8) >>
                                 P4_SENSOR_FILTER_SHIFT);
        filtered_delta = p->filtered_delta_q8 >> 8;
        change = abs_i32(filtered_delta - p->previous_filtered_delta);
        p->previous_filtered_delta = filtered_delta;
        p->motion_q8 += (((change << 8) - p->motion_q8) >> P4_SENSOR_MOTION_FILTER_SHIFT);
        if (p->motion_q8 < 0) p->motion_q8 = 0;
        p->motion = (p->motion_q8 > (65535L << 8)) ? 65535U :
                    (uint16_t)(p->motion_q8 >> 8);
    }

    state = wear_state(p, outlier);
    out->carrier = carrier;
    out->raw_carrier = raw_carrier;
    out->zero_carrier = p->zero_carrier;
    out->full_carrier = p->full_carrier;
    out->selftest_off_carrier = p->selftest_off_carrier;
    out->selftest_on_carrier = p->selftest_on_carrier;
    out->selftest_threshold = p->selftest_threshold;
    out->selftest_ratio_permille = p->selftest_ratio_permille;
    out->motion = p->motion;
    out->rejected_samples = p->rejected_samples;
    out->signed_delta = clamp_i16(signed_delta);
    out->filtered_delta = clamp_i16(filtered_delta);
    out->sensor_present = p->sensor_present;
    out->selftest_done = p->selftest_done;
    out->zeroed = p->zeroed;
    out->full_valid = p->full_valid;
    out->calibrating = (p->cal_state != P4_SENSOR_CAL_IDLE) ? 1U : 0U;
    out->calibration_kind = (uint8_t)p->cal_state;
    out->outlier = outlier;
    out->wear_state = state;
    out->stable = (state == P4_WEAR_STABLE) ? 1U : 0U;

    if (p->zeroed && p->full_valid)
    {
        numerator = filtered_delta * 100;
        denominator = (int32_t)p->full_carrier - (int32_t)p->zero_carrier;
        if (denominator != 0)
        {
            percent = numerator / denominator;
            if (percent < 0) percent = 0;
            if (percent > 100) percent = 100;
            out->pressure_percent = (uint8_t)percent;
            out->percent_valid = 1U;
        }
    }
}
