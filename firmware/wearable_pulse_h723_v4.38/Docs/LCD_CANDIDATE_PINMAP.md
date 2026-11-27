# LCD candidate pin map and first point-screen test

Project4 originally had no LCD code, so a black screen after downloading the
original firmware is expected.  The `V4.1_LCD_CANDIDATE` revision adds an
ST7789-compatible 240 x 280 RGB565 user interface.

## Candidate map used by this revision

| LCD net | STM32H723 candidate pin | Function |
|---|---:|---|
| `LCD_EN` | PB15 | display power enable |
| `LCD_BLK` | PB0 | backlight enable |
| `LCD_CS` | PB2 | SPI chip select |
| `LCD_SCL` | PB3 / SPI1_SCK | serial clock |
| `LCD_SDA` | PB5 / SPI1_MOSI | serial data |
| `LCD_RS` | PB10 | command/data select |
| `LCD_RESET` | PB7 | display reset |

The map is a controlled compatibility test: the board is H723 but no H723
schematic has been supplied.  It is based on the matching 18-pin P169-style
screen connection, and it leaves the Project4 sensor signals unchanged:
`PA4`, `PA5`, `PA6`, `PA7`, `PB9`, and `PE2`.

PB3 was previously toggled as a diagnostic LED.  It is now reserved for the
LCD clock; toggling it would corrupt the display SPI stream.

## Expected first result

After `Rebuild` and `Download`, wait one second.  A working candidate map will
show a navy title bar labelled `PULSE`, a `WAIT` area, two level meters, and a
bottom status strip.  `WAIT` is normal until the self-test, zero calibration,
and three consistent pulse intervals have completed.

If the backlight is on but the image is scrambled, blank, or inverted, do not
alter the sensor wiring.  Report which of those cases occurs and provide a
front-on photo; the next revision can correct controller orientation, RAM
offset, or the candidate pin map.
