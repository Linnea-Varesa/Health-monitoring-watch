# STM32H723 wearable board bring-up

This guide is for the photographed STM32H723 core board and its docking/programming board.

The supplied `.ioc` names the package as `STM32H723VGHx`, while the project
brief names `STM32H723VGT6`.  Do not change the Keil target or Flash size until
the actual BGA ordering code has been confirmed; this project is currently
configured for the 1-MiB `STM32H72x-73x` Flash algorithm.

## 1. Connections

The four SWD signals are printed on both the core-board rear pads and the docking-board header:

| PTD01 DAP debugger | Docking board | Purpose |
|---|---|---|
| `GND` | `GND` | common ground |
| `CLK` | `CLK` | SWCLK |
| `DIO` | `SWIO` | SWDIO |
| `3V3` | `+3.3V` | target 3.3-V supply / target reference |

Do **not** connect the PTD01 `TX` and `RX` pins for SWD download.  The magnetic connector is intended for the normal charging/data path, not for SWD.

For the first programming attempt, power the target from one source only.  Use the DAP `3V3` output *or* the magnetic/data cable; do not power both paths until the board has been checked.  If the magnetic cable is used after programming, remove the DAP `3V3` wire but leave `GND`, `CLK`, and `DIO` connected if debugging is still required.

## 2. Keil download

1. Open `MDK-ARM/PROJECT4_MAIN_V4_SYNC_GUI.uvprojx`.
2. Keep the STM32H723 target.  Do not change the project to STM32F4 or STM32F7.
3. In *Options for Target -> Debug*, select the PTD01/CMSIS-DAP SWD driver supplied with the debugger.
4. Build the project.  The required result is `0 Error`.
5. Download over SWD.  The project default is 1 MHz; if Keil cannot connect,
   lower the SWD clock to 100 kHz. Use *Connect under Reset* only when the
   debugger and board have a real `NRST` connection.

## 3. Confirm the sensor path before adding the display

The core-board rear silkscreen identifies the two sensor terminals:

```text
DDS-V  ---- single-channel sensor ----  INPUT-V
```

This matches the existing firmware:

- `PA4/DAC1` creates the 1-kHz excitation at `DDS-V`.
- The analog front end feeds `INPUT-V` to ADS8685.
- The firmware performs self-test, zero calibration, low-pass filtering, adaptive thresholding, and BPM estimation.

After a successful download, attach the magnetic data cable and run `Tools/run_upper.bat`.  The USB virtual COM port should emit a `P4_BOOT` line.  In the upper-computer command area send:

```text
STATUS?
SENSOR?
```

For a connected sensor, run `ZERO` with no pressure and then apply a steady reference pressure and run `FULL`.  Only attempt BPM after the signal curve changes consistently when pressure is applied.

## 4. Current display and touch support

The current source includes the ST7789T3 display driver and CST816T touch
driver. The confirmed LCD map is PD12 reset, PD8 DC, PB12 CS, PD3 SPI2 clock,
PC1 SPI2 MOSI, and PD13 backlight; see `CONFIRMED_H723_LCD_MAP.md`. It uses
240x280 RGB565 and the panel's 20-pixel Y offset.

The display and touch buses remain separate from SWD and the sensor SPI1 bus.
Do not use the obsolete PB15/PB0 power-probe build or jumper unknown FPC lines
to SWD, USB, `DDS-V`, or `INPUT-V`.
