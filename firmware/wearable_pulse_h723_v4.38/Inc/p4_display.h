#ifndef P4_DISPLAY_H
#define P4_DISPLAY_H

#include <stdint.h>

typedef enum
{
    P4_DISPLAY_ACTION_NONE = 0,
    P4_DISPLAY_ACTION_TOGGLE_RUN,
    P4_DISPLAY_ACTION_SELFTEST,
    P4_DISPLAY_ACTION_ZERO,
    P4_DISPLAY_ACTION_FULL,
    P4_DISPLAY_ACTION_CLEAR_CAL
} P4_DisplayAction;

/* Display data is a read-only snapshot of the application state. */
typedef struct
{
    uint16_t bpm;
    uint8_t bpm_valid;
    uint8_t quality;
    uint8_t sensor_present;
    uint8_t zeroed;
    uint8_t calibrating;
    uint8_t pressure_percent;
    uint8_t percent_valid;
    uint8_t running;
    uint8_t wear_state;
    uint8_t stable;
    uint8_t outlier;
    int16_t filtered_delta;
} P4_DisplayData;

void P4_Display_Init(void);
void P4_Display_Update(const P4_DisplayData *data);
void P4_Display_OnTouch(uint16_t x, uint16_t y);
P4_DisplayAction P4_Display_TakeAction(void);

#endif /* P4_DISPLAY_H */
