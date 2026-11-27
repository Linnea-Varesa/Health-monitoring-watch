#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32h7xx_hal.h"

/* Confirmed by the supplied U4 schematic. */
#define DIAG_LED_Pin              GPIO_PIN_3
#define DIAG_LED_GPIO_Port        GPIOB

#define ADS_CONVST_Pin            GPIO_PIN_9
#define ADS_CONVST_GPIO_Port      GPIOB

#define ADS_RESET_Pin             GPIO_PIN_2
#define ADS_RESET_GPIO_Port       GPIOE

/* E104-BT5005A, confirmed from the board schematic. */
#define BLU_DATA_Pin              GPIO_PIN_7
#define BLU_DATA_GPIO_Port        GPIOE
#define BLU_MODE_Pin              GPIO_PIN_8
#define BLU_MODE_GPIO_Port        GPIOE
#define BLU_DISC_Pin              GPIO_PIN_11
#define BLU_DISC_GPIO_Port        GPIOE
#define BLU_WKP_Pin               GPIO_PIN_12
#define BLU_WKP_GPIO_Port         GPIOE
#define BLU_RST_Pin               GPIO_PIN_6
#define BLU_RST_GPIO_Port         GPIOD

void Error_Handler(void);

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
