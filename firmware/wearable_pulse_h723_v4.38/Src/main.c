#include "main.h"
#include "usb_device.h"
#include "usb_diag.h"
#include "p4_config.h"
#include "p4_peripherals.h"
#include "p4_app.h"
#include "p4_display.h"
#include "p4_touch.h"

static void SystemClock_Config(void);

int main(void)
{
    HAL_Init();
    SystemClock_Config();

    /* Keep a short debugger attach window before configuring board I/O. */
#if (P4_DEBUG_ATTACH_WINDOW_MS > 0U)
    HAL_Delay(P4_DEBUG_ATTACH_WINDOW_MS);
#endif

#if P4_LCD_BACKLIGHT_PROBE_ENABLE
    /*
     * V4.5 hardware probe: do not initialise USB, ADS8685, DAC, timer, or
     * other board peripherals.  This proves that any observed change is from
     * the confirmed PD13/LCD_BL net alone.
     */
    {
        P4_DisplayData probe_data = {0};
        P4_Display_Init();
        while (1)
        {
            P4_Display_Update(&probe_data);
        }
    }
#else
    P4_BoardGPIO_Init();
    P4_DelayUs_Init();
    P4_Bluetooth_Init();

    /* Keep the USB configuration that has already enumerated successfully. */
    HAL_PWREx_EnableUSBVoltageDetector();
    HAL_Delay(250U);
    MX_USB_DEVICE_Init();

    /* Project-four signal-chain peripherals. */
    P4_SPI1_Init();
    P4_SPI2_Init();
    P4_DAC1_Init();
    P4_TIM6_Init();
#if P4_TOUCH_ENABLE
    P4_Touch_Init();
#endif
#if P4_DISPLAY_ENABLE
    P4_Display_Init();
#endif
    P4_App_Init();

    while (1)
    {
        uint8_t ble_rx[32];
        uint16_t ble_rx_count;

        if (hUsbDeviceHS.dev_state == USBD_STATE_CONFIGURED)
        {
            g_usb_diag.configured_once = 1U;
        }

        P4_Bluetooth_Task();
        ble_rx_count = P4_Bluetooth_Read(ble_rx, (uint16_t)sizeof(ble_rx));
        if (ble_rx_count > 0U) P4_App_OnUsbRx(ble_rx, ble_rx_count);
        P4_App_Task();
        CDC_TxTask();
    }
#endif
}

static void SystemClock_Config(void)
{
    RCC_OscInitTypeDef osc = {0};
    RCC_ClkInitTypeDef clk = {0};

    /* Retain the known-good 64-MHz HSI system clock used by the USB test. */
    HAL_PWREx_ConfigSupply(PWR_LDO_SUPPLY);
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE0);
    while (__HAL_PWR_GET_FLAG(PWR_FLAG_VOSRDY) == 0U) { }

    osc.OscillatorType = RCC_OSCILLATORTYPE_HSI;
    osc.HSIState = RCC_HSI_ON;
    osc.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    osc.PLL.PLLState = RCC_PLL_NONE;
    if (HAL_RCC_OscConfig(&osc) != HAL_OK)
    {
        Error_Handler();
    }

    clk.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK |
                    RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2 |
                    RCC_CLOCKTYPE_D3PCLK1 | RCC_CLOCKTYPE_D1PCLK1;
    clk.SYSCLKSource = RCC_SYSCLKSOURCE_HSI;
    clk.SYSCLKDivider = RCC_SYSCLK_DIV1;
    clk.AHBCLKDivider = RCC_HCLK_DIV1;
    clk.APB3CLKDivider = RCC_APB3_DIV1;
    clk.APB1CLKDivider = RCC_APB1_DIV1;
    clk.APB2CLKDivider = RCC_APB2_DIV1;
    clk.APB4CLKDivider = RCC_APB4_DIV1;

    if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_2) != HAL_OK)
    {
        Error_Handler();
    }
}

void Error_Handler(void)
{
    __disable_irq();
    while (1)
    {
        for (volatile uint32_t i = 0U; i < 300000U; ++i) { }
    }
}

#ifdef USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line)
{
    (void)file;
    (void)line;
    Error_Handler();
}
#endif
