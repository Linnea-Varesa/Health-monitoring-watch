#ifndef __USB_DIAG_H
#define __USB_DIAG_H

#include <stdint.h>

typedef struct
{
    volatile uint32_t irq_count;
    volatile uint32_t reset_count;
    volatile uint32_t setup_count;
    volatile uint32_t connect_count;
    volatile uint32_t disconnect_count;
    volatile uint32_t rx_packet_count;
    volatile uint32_t rx_byte_count;
    volatile uint32_t tx_ok_count;
    volatile uint32_t tx_busy_count;
    volatile uint32_t tx_packet_count;
    volatile uint32_t tx_fail_count;
    volatile uint32_t tx_drop_count;
    volatile uint32_t configured_once;
    volatile uint32_t error_code;
} usb_diag_t;

extern usb_diag_t g_usb_diag;

/* Error code values used by this project. */
#define USB_DIAG_ERR_NONE                 0U
#define USB_DIAG_ERR_HSI48_START          1U
#define USB_DIAG_ERR_USB_CLOCK_SELECT     2U
#define USB_DIAG_ERR_USBD_INIT            3U
#define USB_DIAG_ERR_REGISTER_CLASS       4U
#define USB_DIAG_ERR_REGISTER_INTERFACE   5U
#define USB_DIAG_ERR_USBD_START           6U
#define USB_DIAG_ERR_PCD_INIT             7U

#endif /* __USB_DIAG_H */
