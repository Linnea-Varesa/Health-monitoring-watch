Project4 V4.2 - Keil source path fix

Fixed two source paths that Keil reported as missing:
1) stm32h7xx_ll_usb.c
2) system_stm32h7xx.c

Both files are now duplicated into:
MDK-ARM\LocalSrc\

The Keil project now references local paths without "..\" parent-directory traversal.

IMPORTANT:
1. Delete the old V4/V4.1 extracted folder first.
2. Extract this ZIP completely to a new short English path, for example:
   D:\P4V42\
3. Open:
   MDK-ARM\PROJECT4_MAIN_V4_SYNC_GUI.uvprojx
4. In Keil, use Project -> Clean Targets, then Rebuild all target files.
