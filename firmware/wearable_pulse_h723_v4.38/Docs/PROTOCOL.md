# USB CDC protocol V2

Baud display setting: 115200, 8 data bits, no parity, 1 stop bit.
USB CDC itself is not baud-rate dependent, but use the same setting in XCOM.

## Boot

```text
P4_BOOT,FW=P4_MAIN_V2.0_SENSOR,SENSOR=DDS_v-to-Input_v
```

## Telemetry

```text
DATA,ms,adc_latest,adc_mean,adc_pp,adc_rms,signed_delta,pressure_filtered,pressure_percent,pulse_filtered,threshold,bpm,valid,quality,flags
```

Field definitions:

| Field | Meaning |
|---|---|
| ms | HAL tick in milliseconds |
| adc_latest | Latest ADS8685 code |
| adc_mean | Mean code in the current 64-sample burst |
| adc_pp | Peak-to-peak code in the burst |
| adc_rms | AC RMS code at Input_v after removing DC mean |
| signed_delta | adc_rms - zero_rms |
| pressure_filtered | Low-pass filtered absolute pressure change |
| pressure_percent | Relative pressure 0~100% |
| pulse_filtered | Pulse-filter output |
| threshold | Adaptive pulse peak threshold |
| bpm | Heart rate |
| valid | BPM validity, 0 or 1 |
| quality | Signal quality 0~100 |
| flags | Status bit mask |

## Commands

```text
START
STOP
ZERO
CAL
SENSOR?
STATUS?
ADCINIT
RATE=1..100
RANGE=0..4 or 8..11
DDS=0
DDS=1
SPAN=0..65535
POL=UP
POL=DOWN
HELP
```

`SPAN=0` uses automatic relative scaling. A nonzero value fixes the raw pressure delta corresponding to 100%.
