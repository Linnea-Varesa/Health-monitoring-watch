#ifndef P4_APP_H
#define P4_APP_H

#include <stdint.h>

void P4_App_Init(void);
void P4_App_Task(void);
void P4_App_OnUsbRx(const uint8_t *data, uint32_t length);
uint8_t P4_App_HasHardwareError(void);

#endif /* P4_APP_H */
