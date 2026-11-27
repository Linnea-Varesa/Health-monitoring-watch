# DDS_v / Input_v sensor test guide

## Hardware connection

Power off first:

```text
DDS_v ---- two-wire pressure sensor ---- Input_v
```

Do not add a third GND wire to the sensing element unless the sensor manufacturer explicitly requires one.

## Expected behavior

Without pressure after zeroing:

- `SIGNED` should be near 0
- `PRESS` should be near 0
- `PCT` should be near 0

When pressing:

- `RMS` should change
- `SIGNED` may be positive or negative
- `PRESS` should increase because it uses the absolute change
- `PCT` should rise toward 100%

## If the graph does not change

1. Send `SENSOR?`.
2. Check `DDS=1` in `STATUS?`.
3. Measure DDS_v with an oscilloscope. It should contain a roughly 1 kHz waveform centered near mid-supply.
4. Compare `RMS` before and during pressing.
5. If `RMS` never changes, check the sensor, DDS_v connector, Input_v connector and analog front end.
6. If `RMS` changes but BPM stays invalid, first confirm the pressure waveform; BPM parameters can be tuned afterward.

## If the pulse waveform is upside down

Send:

```text
POL=DOWN
```

Use `POL=UP` to restore the default.
