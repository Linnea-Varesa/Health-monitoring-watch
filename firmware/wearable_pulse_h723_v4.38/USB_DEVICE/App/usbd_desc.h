#ifndef __USBD_DESC_H
#define __USBD_DESC_H

#ifdef __cplusplus
extern "C" {
#endif

#include "usbd_def.h"

extern USBD_DescriptorsTypeDef HS_Desc;

#define DEVICE_HS 0U
#define DEVICE_ID1 UID_BASE
#define DEVICE_ID2 (UID_BASE + 0x4U)
#define DEVICE_ID3 (UID_BASE + 0x8U)
#define USB_SIZ_STRING_SERIAL 0x1AU

#ifdef __cplusplus
}
#endif

#endif /* __USBD_DESC_H */
