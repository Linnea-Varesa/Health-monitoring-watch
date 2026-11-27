# Confirmed pin map and sensor path

| Function | STM32H723 pin | Schematic net |
|---|---|---|
| USB D- | PA11 | USB_DN |
| USB D+ | PA12 | USB_DP |
| ADS8685 SCLK | PA5 | SPI1_SCK |
| ADS8685 SDO | PA6 | SPI1_MISO |
| ADS8685 SDI | PA7 | SPI1_MOSI |
| ADS8685 CONVST/CS | PB9 | CONVSTAB |
| ADS8685 RESET | PE2 | AD_RESET |
| DDS excitation DAC | PA4 | DAC_32 → DDS_v |
| Sensor return | ADS8685 AIN_P | Input_v → analog front end |
| Diagnostic LED | PB3 | LED_WIFI |

Two-wire sensor connection:

```text
DDS_v ---- pressure sensor ---- Input_v
```

RVS/BUSY is not used because the supplied MCU schematic does not show it connected to an MCU pin.
