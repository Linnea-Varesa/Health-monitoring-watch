#ifndef P4_EXCITATION_H
#define P4_EXCITATION_H

#include "stm32h7xx_hal.h"

HAL_StatusTypeDef P4_Excitation_Start(void);
HAL_StatusTypeDef P4_Excitation_Mute(void);
void P4_Excitation_Stop(void);
uint8_t P4_Excitation_IsRunning(void);
uint8_t P4_Excitation_IsMuted(void);
uint8_t P4_Excitation_GetPhaseIndex(void);
void P4_Excitation_TimerIRQ(void);

#endif /* P4_EXCITATION_H */
