# V2 test plan

## Test A — USB and application boot

Expected: the board COM remains present and the terminal shows:

```text
P4_BOOT,FW=P4_MAIN_V2.0_SENSOR,SENSOR=DDS_v-to-Input_v
STATUS,...
DATA,...
```

## Test B — ADS8685 configuration

Send `STATUS?`.

Expected:

```text
ADC=1
DDS=1
RB=3
SPIERR=0
```

If `ADC=0`:

1. Send `ADCINIT`.
2. Check PB9 idles high and toggles during sampling.
3. Check PE2 goes low then high during reset.
4. Check PA5 has SPI clock and PA6 returns data.

## Test C — DDS_v output

Measure `DDS_v` with an oscilloscope.

Expected: an approximately 1 kHz stepped sine waveform, centered near mid-supply.

## Test D — two-wire sensor response

1. Power off.
2. Connect: `DDS_v ---- sensor ---- Input_v`.
3. Power on and keep the sensor unloaded for 2 seconds.
4. Send `SENSOR?`.
5. Press and release the sensor.

Expected:

- `RMS` changes.
- `SIGNED` can be positive or negative.
- `PRESS` increases for either direction.
- `PCT` changes between 0 and 100.

## Test E — Python curve

Run:

```powershell
python Tools\pulse_monitor.py --port COM12
```

Expected:

- `relative pressure` changes with pressing.
- `pulse filtered` shows the slow pulse component.
- CSV is saved when the window closes.

## Test F — pulse

Keep stable contact at a pulse point for at least 10 seconds. The first 2 seconds are calibration. If the waveform direction is reversed and BPM stays invalid, send `POL=DOWN` and wait for the pulse calibration to restart.
