#include "usb_device.h"
#include "usbd_core.h"
#include "usbd_desc.h"
#include "usbd_cdc.h"
#include "usbd_cdc_if.h"
#include "main.h"
#include "usb_diag.h"

USBD_HandleTypeDef hUsbDeviceHS;

static void USBD_Clock_Config(void)
{
    RCC_OscInitTypeDef RCC_OscInitStruct = {0};
    RCC_PeriphCLKInitTypeDef PeriphClkInitStruct = {0};
    RCC_CRSInitTypeDef RCC_CRSInitStruct = {0};

    /* Dedicated, exact 48 MHz clock for the embedded Full-Speed PHY. */
    RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI48;
    RCC_OscInitStruct.HSI48State = RCC_HSI48_ON;
    RCC_OscInitStruct.PLL.PLLState = RCC_PLL_NONE;
    if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
    {
        g_usb_diag.error_code = USB_DIAG_ERR_HSI48_START;
        Error_Handler();
    }

    PeriphClkInitStruct.PeriphClockSelection = RCC_PERIPHCLK_USB;
    PeriphClkInitStruct.UsbClockSelection = RCC_USBCLKSOURCE_HSI48;
    if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInitStruct) != HAL_OK)
    {
        g_usb_diag.error_code = USB_DIAG_ERR_USB_CLOCK_SELECT;
        Error_Handler();
    }

    /* Calibrate HSI48 from USB SOF after enumeration starts. */
    __HAL_RCC_CRS_CLK_ENABLE();
    RCC_CRSInitStruct.Prescaler = RCC_CRS_SYNC_DIV1;
    RCC_CRSInitStruct.Source = RCC_CRS_SYNC_SOURCE_USB1;
    RCC_CRSInitStruct.Polarity = RCC_CRS_SYNC_POLARITY_RISING;
    RCC_CRSInitStruct.ReloadValue = RCC_CRS_RELOADVALUE_DEFAULT;
    RCC_CRSInitStruct.ErrorLimitValue = RCC_CRS_ERRORLIMIT_DEFAULT;
    RCC_CRSInitStruct.HSI48CalibrationValue = RCC_CRS_HSI48CALIBRATION_DEFAULT;
    HAL_RCCEx_CRSConfig(&RCC_CRSInitStruct);
}

void MX_USB_DEVICE_Init(void)
{
    USBD_Clock_Config();

    if (USBD_Init(&hUsbDeviceHS, &HS_Desc, DEVICE_HS) != USBD_OK)
    {
        g_usb_diag.error_code = USB_DIAG_ERR_USBD_INIT;
        Error_Handler();
    }

    if (USBD_RegisterClass(&hUsbDeviceHS, &USBD_CDC) != USBD_OK)
    {
        g_usb_diag.error_code = USB_DIAG_ERR_REGISTER_CLASS;
        Error_Handler();
    }

    if (USBD_CDC_RegisterInterface(&hUsbDeviceHS, &USBD_Interface_fops_HS) != USBD_OK)
    {
        g_usb_diag.error_code = USB_DIAG_ERR_REGISTER_INTERFACE;
        Error_Handler();
    }

    /* HAL_PCD_Init has already forced a device disconnect. Keep it visible
       long enough for Windows before enabling the D+ pull-up again. */
    HAL_Delay(250U);

    if (USBD_Start(&hUsbDeviceHS) != USBD_OK)
    {
        g_usb_diag.error_code = USB_DIAG_ERR_USBD_START;
        Error_Handler();
    }
}
