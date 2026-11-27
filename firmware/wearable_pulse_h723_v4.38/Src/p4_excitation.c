#include "p4_excitation.h"
#include "p4_peripherals.h"

/* 1-kHz sine carrier, 16 samples/cycle, centered at DAC mid-scale. */
static const uint16_t g_lut[16] = {
    2048U, 2545U, 2967U, 3249U,
    3348U, 3249U, 2967U, 2545U,
    2048U, 1551U, 1129U,  847U,
     748U,  847U, 1129U, 1551U
};

static volatile uint8_t g_index = 0U;
static volatile uint8_t g_timer_running = 0U;
static volatile uint8_t g_muted = 0U;

static HAL_StatusTypeDef ensure_timer_running(void)
{
    HAL_StatusTypeDef status;

    if (g_timer_running != 0U)
    {
        return HAL_OK;
    }

    status = HAL_TIM_Base_Start_IT(&htim6);
    if (status == HAL_OK)
    {
        g_timer_running = 1U;
    }
    return status;
}

HAL_StatusTypeDef P4_Excitation_Start(void)
{
    HAL_StatusTypeDef status;

    g_index = 0U;
    g_muted = 0U;

    status = HAL_DAC_SetValue(&hdac1, DAC_CHANNEL_1, DAC_ALIGN_12B_R, g_lut[0]);
    if (status != HAL_OK) return status;

    status = HAL_DAC_Start(&hdac1, DAC_CHANNEL_1);
    if (status != HAL_OK) return status;

    return ensure_timer_running();
}

HAL_StatusTypeDef P4_Excitation_Mute(void)
{
    HAL_StatusTypeDef status;

    /*
     * Keep the 16-phase reference clock running while forcing DDS_v to a quiet
     * mid-scale level. This makes the OFF measurement use exactly the same
     * synchronous-demodulation reference as the ON measurement.
     */
    g_muted = 1U;
    status = HAL_DAC_SetValue(&hdac1, DAC_CHANNEL_1, DAC_ALIGN_12B_R, 2048U);
    if (status != HAL_OK) return status;

    status = HAL_DAC_Start(&hdac1, DAC_CHANNEL_1);
    if (status != HAL_OK) return status;

    return ensure_timer_running();
}

void P4_Excitation_Stop(void)
{
    (void)HAL_TIM_Base_Stop_IT(&htim6);
    (void)HAL_DAC_SetValue(&hdac1, DAC_CHANNEL_1, DAC_ALIGN_12B_R, 2048U);
    (void)HAL_DAC_Start(&hdac1, DAC_CHANNEL_1);
    g_timer_running = 0U;
    g_muted = 1U;
}

uint8_t P4_Excitation_IsRunning(void)
{
    return ((g_timer_running != 0U) && (g_muted == 0U)) ? 1U : 0U;
}

uint8_t P4_Excitation_IsMuted(void)
{
    return g_muted;
}

uint8_t P4_Excitation_GetPhaseIndex(void)
{
    return (uint8_t)(g_index & 0x0FU);
}

void P4_Excitation_TimerIRQ(void)
{
    g_index = (uint8_t)((g_index + 1U) & 0x0FU);
    DAC1->DHR12R1 = (g_muted != 0U) ? 2048U : g_lut[g_index];
}
