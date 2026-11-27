#ifndef P4_PERIPHERALS_H
#define P4_PERIPHERALS_H

#include "stm32h7xx_hal.h"

extern SPI_HandleTypeDef hspi1;
extern SPI_HandleTypeDef hspi2;
extern DAC_HandleTypeDef hdac1;
extern TIM_HandleTypeDef htim6;

void P4_BoardGPIO_Init(void);
void P4_SPI1_Init(void);
void P4_SPI2_Init(void);
void P4_DAC1_Init(void);
void P4_TIM6_Init(void);
void P4_DelayUs_Init(void);
void P4_DelayUs(uint32_t us);
void P4_Bluetooth_Init(void);
void P4_Bluetooth_Task(void);
void P4_Bluetooth_IRQHandler(void);
uint16_t P4_Bluetooth_Read(uint8_t *data, uint16_t capacity);
uint8_t P4_Bluetooth_Send(const uint8_t *data, uint16_t length);
uint8_t P4_Bluetooth_IsReady(void);

#endif /* P4_PERIPHERALS_H */
