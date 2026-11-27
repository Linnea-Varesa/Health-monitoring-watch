#ifndef P4_PULSE_H
#define P4_PULSE_H

#include <stdint.h>

typedef struct
{
    int32_t dc_q8;
    int32_t lowpass;
    uint16_t noise;
    int16_t prev2;
    int16_t prev1;
    uint32_t last_peak_ms;
    uint16_t last_interval_ms;
    uint32_t interval_sum;
    uint16_t bpm_q8;
    uint8_t consistent_intervals;
    uint8_t bpm_valid;
    uint8_t quality;
    int8_t polarity;
} P4_PulseProcessor;

typedef struct
{
    int16_t signal;
    int16_t filtered;
    uint16_t threshold;
    uint16_t bpm;
    uint8_t bpm_valid;
    uint8_t quality;
    uint8_t peak_detected;
} P4_PulseResult;

void P4_Pulse_Init(P4_PulseProcessor *p);
void P4_Pulse_Reset(P4_PulseProcessor *p);
void P4_Pulse_SetPolarity(P4_PulseProcessor *p, int8_t polarity);
void P4_Pulse_Process(P4_PulseProcessor *p, int16_t pressure_signal,
                      uint32_t now_ms, P4_PulseResult *out);

#endif /* P4_PULSE_H */
