#include "usbd_cdc_if.h"
#include "usb_device.h"
#include "usb_diag.h"
#include "p4_app.h"
#include <string.h>

#define APP_RX_DATA_SIZE   512U
#define APP_TX_DATA_SIZE   512U
#define APP_TX_QUEUE_SIZE  2048U
#define APP_TX_CHUNK_SIZE  63U

static uint8_t UserRxBufferHS[APP_RX_DATA_SIZE];
static uint8_t UserTxBufferHS[APP_TX_DATA_SIZE];
static uint8_t TxQueue[APP_TX_QUEUE_SIZE];
static volatile uint16_t g_tx_head = 0U;
static volatile uint16_t g_tx_tail = 0U;
static volatile uint16_t g_tx_inflight = 0U;
static volatile uint8_t g_tx_active = 0U;

static USBD_CDC_LineCodingTypeDef LineCoding = {115200U, 0x00U, 0x00U, 0x08U};

static int8_t CDC_Init_HS(void);
static int8_t CDC_DeInit_HS(void);
static int8_t CDC_Control_HS(uint8_t cmd, uint8_t *pbuf, uint16_t length);
static int8_t CDC_Receive_HS(uint8_t *Buf, uint32_t *Len);
static int8_t CDC_TransmitCplt_HS(uint8_t *Buf, uint32_t *Len, uint8_t epnum);
static uint16_t tx_next(uint16_t index) { return (uint16_t)((index + 1U) % APP_TX_QUEUE_SIZE); }

USBD_CDC_ItfTypeDef USBD_Interface_fops_HS =
{
    CDC_Init_HS, CDC_DeInit_HS, CDC_Control_HS, CDC_Receive_HS, CDC_TransmitCplt_HS
};

static int8_t CDC_Init_HS(void)
{
    g_tx_head = 0U; g_tx_tail = 0U; g_tx_inflight = 0U; g_tx_active = 0U;
    USBD_CDC_SetTxBuffer(&hUsbDeviceHS, UserTxBufferHS, 0U);
    USBD_CDC_SetRxBuffer(&hUsbDeviceHS, UserRxBufferHS);
    return (int8_t)USBD_OK;
}

static int8_t CDC_DeInit_HS(void)
{
    g_tx_head = 0U; g_tx_tail = 0U; g_tx_inflight = 0U; g_tx_active = 0U;
    return (int8_t)USBD_OK;
}

static int8_t CDC_Control_HS(uint8_t cmd, uint8_t *pbuf, uint16_t length)
{
    (void)length;
    switch (cmd)
    {
    case CDC_SET_LINE_CODING:
        LineCoding.bitrate = ((uint32_t)pbuf[0]) | ((uint32_t)pbuf[1] << 8) |
                             ((uint32_t)pbuf[2] << 16) | ((uint32_t)pbuf[3] << 24);
        LineCoding.format = pbuf[4]; LineCoding.paritytype = pbuf[5]; LineCoding.datatype = pbuf[6];
        break;
    case CDC_GET_LINE_CODING:
        pbuf[0] = (uint8_t)LineCoding.bitrate; pbuf[1] = (uint8_t)(LineCoding.bitrate >> 8);
        pbuf[2] = (uint8_t)(LineCoding.bitrate >> 16); pbuf[3] = (uint8_t)(LineCoding.bitrate >> 24);
        pbuf[4] = LineCoding.format; pbuf[5] = LineCoding.paritytype; pbuf[6] = LineCoding.datatype;
        break;
    default: break;
    }
    return (int8_t)USBD_OK;
}

static int8_t CDC_Receive_HS(uint8_t *Buf, uint32_t *Len)
{
    uint32_t length = *Len;
    g_usb_diag.rx_packet_count++; g_usb_diag.rx_byte_count += length;
    if (length > 0U) P4_App_OnUsbRx(Buf, length);
    USBD_CDC_SetRxBuffer(&hUsbDeviceHS, UserRxBufferHS);
    (void)USBD_CDC_ReceivePacket(&hUsbDeviceHS);
    return (int8_t)USBD_OK;
}

/* Start at most one short USB packet. Completion advances the ring tail.
 * This avoids the old direct-send behaviour where every TxState collision
 * silently discarded a boot/status/data message. */
void CDC_TxTask(void)
{
    USBD_CDC_HandleTypeDef *hcdc;
    uint16_t index;
    uint16_t count = 0U;
    uint32_t primask;
    uint8_t result;

    if (hUsbDeviceHS.dev_state != USBD_STATE_CONFIGURED) return;
    hcdc = (USBD_CDC_HandleTypeDef *)hUsbDeviceHS.pClassData;
    if ((hcdc == NULL) || (hcdc->TxState != 0U)) return;

    primask = __get_PRIMASK(); __disable_irq();
    if ((g_tx_active != 0U) || (g_tx_tail == g_tx_head))
    {
        if (primask == 0U) __enable_irq();
        return;
    }
    index = g_tx_tail;
    while ((index != g_tx_head) && (count < APP_TX_CHUNK_SIZE))
    {
        UserTxBufferHS[count++] = TxQueue[index];
        index = tx_next(index);
    }
    g_tx_inflight = count;
    g_tx_active = 1U;
    if (primask == 0U) __enable_irq();

    USBD_CDC_SetTxBuffer(&hUsbDeviceHS, UserTxBufferHS, count);
    result = USBD_CDC_TransmitPacket(&hUsbDeviceHS);
    if (result != USBD_OK)
    {
        primask = __get_PRIMASK(); __disable_irq();
        g_tx_active = 0U; g_tx_inflight = 0U;
        if (primask == 0U) __enable_irq();
        g_usb_diag.tx_fail_count++;
    }
}

uint8_t CDC_Transmit_FS(uint8_t *Buf, uint16_t Len)
{
    uint16_t i;
    uint16_t next;
    uint32_t primask;

    if ((Buf == NULL) || (Len == 0U) || (Len > APP_TX_DATA_SIZE)) return USBD_FAIL;
    if (hUsbDeviceHS.dev_state != USBD_STATE_CONFIGURED) return USBD_FAIL;

    primask = __get_PRIMASK(); __disable_irq();
    next = g_tx_head;
    for (i = 0U; i < Len; ++i)
    {
        next = tx_next(next);
        if (next == g_tx_tail)
        {
            if (primask == 0U) __enable_irq();
            g_usb_diag.tx_drop_count++;
            return USBD_BUSY;
        }
    }
    for (i = 0U; i < Len; ++i)
    {
        TxQueue[g_tx_head] = Buf[i];
        g_tx_head = tx_next(g_tx_head);
    }
    if (primask == 0U) __enable_irq();
    CDC_TxTask();
    return USBD_OK;
}

static int8_t CDC_TransmitCplt_HS(uint8_t *Buf, uint32_t *Len, uint8_t epnum)
{
    uint16_t i;
    uint32_t primask;
    (void)Buf; (void)Len; (void)epnum;
    primask = __get_PRIMASK(); __disable_irq();
    for (i = 0U; i < g_tx_inflight; ++i) g_tx_tail = tx_next(g_tx_tail);
    g_tx_inflight = 0U; g_tx_active = 0U;
    if (primask == 0U) __enable_irq();
    g_usb_diag.tx_packet_count++;
    return (int8_t)USBD_OK;
}
