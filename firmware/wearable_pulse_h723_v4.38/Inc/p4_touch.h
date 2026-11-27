#ifndef P4_TOUCH_H
#define P4_TOUCH_H

#include <stdint.h>

typedef struct
{
    uint16_t x;
    uint16_t y;
    uint16_t raw_x;
    uint16_t raw_y;
    uint8_t gesture;
} P4_TouchEvent;

/* CST816T capacitive touch panel on the P169H002-CTP display. */
void P4_Touch_Init(void);
uint8_t P4_Touch_Task(P4_TouchEvent *event);
uint8_t P4_Touch_IsPresent(void);

#endif /* P4_TOUCH_H */
