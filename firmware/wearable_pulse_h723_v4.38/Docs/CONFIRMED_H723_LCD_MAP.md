# Confirmed H723 LCD wiring

Source: `watch_down_cpt - 副本.ioc`, the supplied STM32CubeMX reference for
the STM32H723VGT6 board. This replaces all earlier P169/F411 assumptions.

| LCD net | STM32H723VGT6 pin | Firmware role |
| --- | --- | --- |
| `LCD_RST` | PD12 | Reset, active low |
| `LCD_DC` | PD8 | Command/data select |
| `LCD_SPI2_CS` | PB12 | Chip select, active low |
| `SPI2_SCK` | PD3 | Serial clock |
| `SPI2_MOSI` | PC1 | Serial data from MCU to LCD |
| `LCD_BL` | PD13 | Backlight control |

`Src/p4_display.c` uses this wiring with the STM32 SPI2 hardware in mode 0.
It intentionally does not use the sensor SPI1 bus, which remains PA5
(`SPI1_SCK`), PA6 (`SPI1_MISO`), PA7 (`SPI1_MOSI`), PB9 (`CONVSTAB`), and PE2
(`AD_RESET`).

The CubeMX reference identifies the panel as a 240x280, RGB565, 4-wire SPI
ST7789T3 panel with a 20-pixel Y offset. V4.6 applies those settings. If the
backlight comes on but the image is absent or corrupt, retain this confirmed
pin map and adjust only the LCD-controller initialisation and geometry.

The assembled panel is correctly oriented with ST7789 `MADCTL=0x00`.
