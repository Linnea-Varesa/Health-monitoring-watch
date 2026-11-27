#include "main.h"
#include "stm32h7xx_it.h"
#include "usb_diag.h"
#include "p4_peripherals.h"
#include "p4_excitation.h"

extern PCD_HandleTypeDef hpcd_USB_OTG_HS;

void NMI_Handler(void) { while (1) { } }
void HardFault_Handler(void) { while (1) { } }
void MemManage_Handler(void) { while (1) { } }
void BusFault_Handler(void) { while (1) { } }
void UsageFault_Handler(void) { while (1) { } }
void SVC_Handler(void) { }
void DebugMon_Handler(void) { }
void PendSV_Handler(void) { }

void SysTick_Handler(void)
{
    HAL_IncTick();
}

void OTG_HS_IRQHandler(void)
{
    g_usb_diag.irq_count++;
    HAL_PCD_IRQHandler(&hpcd_USB_OTG_HS);
}

void USART2_IRQHandler(void)
{
    P4_Bluetooth_IRQHandler();
}

void TIM6_DAC_IRQHandler(void)
{
    if ((__HAL_TIM_GET_FLAG(&htim6, TIM_FLAG_UPDATE) != RESET) &&
        (__HAL_TIM_GET_IT_SOURCE(&htim6, TIM_IT_UPDATE) != RESET))
    {
        __HAL_TIM_CLEAR_IT(&htim6, TIM_IT_UPDATE);
        P4_Excitation_TimerIRQ();
    }
}
