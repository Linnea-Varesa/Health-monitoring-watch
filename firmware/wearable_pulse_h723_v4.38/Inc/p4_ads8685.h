#ifndef P4_ADS8685_H
#define P4_ADS8685_H

#include "stm32h7xx_hal.h"
#include <stdint.h>

typedef enum
{
    P4_ADS_RANGE_PM_12V288 = 0x0,
    P4_ADS_RANGE_PM_10V24  = 0x1,
    P4_ADS_RANGE_PM_6V144  = 0x2,
    P4_ADS_RANGE_PM_5V12   = 0x3,
    P4_ADS_RANGE_PM_2V56   = 0x4,
    P4_ADS_RANGE_0_12V288  = 0x8,
    P4_ADS_RANGE_0_10V24   = 0x9,
    P4_ADS_RANGE_0_6V144   = 0xA,
    P4_ADS_RANGE_0_5V12    = 0xB
} P4_AdsRange;

typedef struct
{
    uint32_t frames;
    uint32_t spi_errors;
    uint32_t init_attempts;
    uint16_t latest;
    uint16_t minimum;
    uint16_t maximum;
    uint16_t mean;
    uint16_t amplitude;
    uint16_t rms_ac;
    uint16_t sync_magnitude;
    int32_t sync_i;
    int32_t sync_q;
    uint16_t range_readback;
    uint8_t phase_bins;
    uint8_t range_code;
    HAL_StatusTypeDef last_status;
} P4_AdsStats;

HAL_StatusTypeDef P4_Ads8685_Init(P4_AdsRange range);
HAL_StatusTypeDef P4_Ads8685_SetRange(P4_AdsRange range);
HAL_StatusTypeDef P4_Ads8685_ReadRegister(uint16_t address, uint16_t *value);
HAL_StatusTypeDef P4_Ads8685_ReadBurst(uint16_t count, P4_AdsStats *result);
void P4_Ads8685_GetStats(P4_AdsStats *stats);

#endif /* P4_ADS8685_H */
