# CST816T touch integration

The supplied P169H002-CTP package identifies the touch controller as
`CST816T`, with a 240 x 280 touch area and a 7-bit I2C address of `0x15`.

The confirmed H723 board mapping from `watch_down_cpt.ioc` is:

| Signal | STM32H723 pin | Role |
|---|---|---|
| TP_SCL | PB10 | I2C clock |
| TP_SDA | PB11 | I2C data |
| TP_RST | PB14 | touch-controller reset, active low |
| TP_IRQ | PB15 | touch event interrupt, active low |

`p4_touch.c` uses open-drain software I2C at about 100 kHz. This is deliberate:
the running firmware retains the known-good 64-MHz HSI clock while the supplied
IOC timing (`0x00D049FB`) was generated for the original 550-MHz clock tree.

## Test interaction

1. Build and program `P4_MAIN_V4.9_TOUCH_ALIGN`.
2. The normal `PULSE` monitor appears first.
3. Tap the panel once: it changes to `ALIGN`, which has an outer frame and a
   center cross at (120, 140). The yellow cross shows the reported touch point.
4. Tap again to return to the monitor page.

If a tap does not enter `ALIGN`, leave the screen connected and report whether
the display remains normal. The LCD and pulse firmware remain independent from
the touch interface, so a touch-bus issue cannot disable the display.
