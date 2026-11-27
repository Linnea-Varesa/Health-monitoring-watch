# LCD power-polarity probe (V4.2)

This was a **temporary bring-up build** for the undocumented H723 board.  It
tested two candidate power-control pins, PB15 and PB0.

| Visible full-screen colour | LCD_EN (PB15) | LCD_BL (PB0) |
| --- | --- | --- |
| Red | Low | Low |
| Green | Low | High |
| Blue | High | Low |
| White | High | High |

The confirmed HTY159169CG V00(X27)-TY panel remained fully dark through every
state.  Therefore neither PB15 nor PB0 is a usable LCD control pin on this
board, and this probe must **not** be used further.

This document records the V4.2 probe only. The current V4.20 source keeps
`P4_LCD_POWER_PROBE_ENABLE=0` and uses the separately confirmed SPI2 LCD map
for normal display operation. Do not re-enable the PB15/PB0 probe: PB15 is now
the touch interrupt input, and neither pin is part of the confirmed LCD map.
