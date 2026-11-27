#include "p4_pulse.h"
#include "p4_config.h"
#include <string.h>
static uint16_t abs_i16(int16_t value) { return (uint16_t)((value < 0) ? -(int32_t)value : value); }
static uint8_t clamp_u8(int32_t value) { if (value < 0) return 0U; if (value > 100) return 100U; return (uint8_t)value; }
static void update_quality(P4_PulseProcessor *p, uint16_t signal, uint16_t threshold, uint32_t now_ms)
{
    int32_t target; int32_t delta; uint32_t denominator = (uint32_t)threshold * 5U + 1U;
    /* Continuous activity/SNR indication, not just a single accepted peak. */
    target = ((int32_t)signal * 100) / (int32_t)denominator;
    if ((p->last_peak_ms != 0U) && ((uint32_t)(now_ms - p->last_peak_ms) < 2200U)) target += (int32_t)p->consistent_intervals * 8;
    target = clamp_u8(target); delta = target - (int32_t)p->quality;
    p->quality = (uint8_t)((int32_t)p->quality + ((delta >= 0) ? ((delta + 3) >> 2) : ((delta - 7) >> 3)));
}
void P4_Pulse_Init(P4_PulseProcessor *p) { P4_Pulse_Reset(p); }
void P4_Pulse_Reset(P4_PulseProcessor *p) { if (p == NULL) return; memset(p, 0, sizeof(*p)); p->noise = 1U; p->polarity = 1; }
void P4_Pulse_SetPolarity(P4_PulseProcessor *p, int8_t polarity) { if (p != NULL) p->polarity = (polarity < 0) ? -1 : 1; }
void P4_Pulse_Process(P4_PulseProcessor *p, int16_t pressure_signal, uint32_t now_ms, P4_PulseResult *out)
{
    int32_t highpass, filtered; uint16_t abs_filtered, threshold; uint8_t peak = 0U;
    uint32_t min_interval = 60000U / P4_PULSE_MAX_BPM, max_interval = 60000U / P4_PULSE_MIN_BPM;
    if ((p == NULL) || (out == NULL)) return; memset(out, 0, sizeof(*out));
    /* Faster baseline rejects the film sensor's release tail but preserves 1-Hz pulse. */
    p->dc_q8 += ((((int32_t)pressure_signal << 8) - p->dc_q8) >> P4_PULSE_DC_FILTER_SHIFT);
    highpass = (int32_t)pressure_signal - (p->dc_q8 >> 8); if (p->polarity < 0) highpass = -highpass;
    p->lowpass += (highpass - p->lowpass) >> 2; filtered = p->lowpass;
    if (filtered > 32767) filtered = 32767; if (filtered < -32768) filtered = -32768;
    abs_filtered = abs_i16((int16_t)filtered);
    /* Learn only quiet portions: tails and crests cannot inflate the threshold. */
    if (abs_filtered < (uint16_t)(p->noise * 4U + 8U)) { int32_t d = (int32_t)abs_filtered - (int32_t)p->noise; p->noise = (uint16_t)((int32_t)p->noise + (d >> 5)); if (p->noise < 1U) p->noise = 1U; }
    threshold = (uint16_t)(p->noise * P4_PULSE_NOISE_MULTIPLIER + P4_PULSE_MIN_THRESHOLD);
#if (P4_PULSE_MIN_THRESHOLD > 0U)
    if (threshold < P4_PULSE_MIN_THRESHOLD) threshold = P4_PULSE_MIN_THRESHOLD;
#endif
    update_quality(p, abs_filtered, threshold, now_ms);
    if ((p->prev1 > p->prev2) && (p->prev1 >= (int16_t)filtered) && (p->prev1 > (int16_t)threshold) && ((uint32_t)(now_ms - p->last_peak_ms) >= min_interval))
    {
        uint32_t interval = now_ms - p->last_peak_ms; peak = 1U;
        if ((p->last_peak_ms != 0U) && (interval >= min_interval) && (interval <= max_interval))
        {
            uint8_t consistent = 1U; uint16_t interval_error = 0U;
            if (p->last_interval_ms != 0U) { interval_error = (uint16_t)((interval > p->last_interval_ms) ? (interval - p->last_interval_ms) : (p->last_interval_ms - interval)); if ((uint32_t)interval_error * 100U > interval * P4_PULSE_INTERVAL_ERROR_PERCENT) consistent = 0U; }
            if (consistent)
            {
                uint16_t bpm; p->last_interval_ms = (uint16_t)interval; if (p->consistent_intervals < 8U) p->consistent_intervals++; p->interval_sum += interval;
                if (p->consistent_intervals > 4U) { p->interval_sum = interval * 4U; p->consistent_intervals = 4U; }
                bpm = (uint16_t)(60000U / (p->interval_sum / p->consistent_intervals));
                if (p->bpm_q8 == 0U) p->bpm_q8 = (uint16_t)(bpm << 8); else { int32_t target = (int32_t)bpm << 8; p->bpm_q8 = (uint16_t)((int32_t)p->bpm_q8 + ((target - p->bpm_q8) >> 2)); }
                p->bpm_valid = (p->consistent_intervals >= P4_PULSE_VALID_INTERVALS) ? 1U : 0U;
            }
            else { p->consistent_intervals = 0U; p->interval_sum = 0U; p->bpm_valid = 0U; p->last_interval_ms = (uint16_t)interval; }
        }
        p->last_peak_ms = now_ms;
    }
    if ((p->last_peak_ms != 0U) && ((uint32_t)(now_ms - p->last_peak_ms) > 2500U)) { p->bpm_valid = 0U; p->consistent_intervals = 0U; p->interval_sum = 0U; }
    p->prev2 = p->prev1; p->prev1 = (int16_t)filtered;
    out->signal = (int16_t)((highpass > 32767) ? 32767 : ((highpass < -32768) ? -32768 : highpass)); out->filtered = (int16_t)filtered; out->threshold = threshold; out->bpm = (uint16_t)(p->bpm_q8 >> 8); out->bpm_valid = p->bpm_valid; out->quality = p->quality; out->peak_detected = peak;
}
