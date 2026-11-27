# V2 changes

- Kept the verified USB CDC stack unchanged.
- Defined the physical sensor chain as `DDS_v -> two-wire sensor -> Input_v`.
- Kept DDS_v on PA4 DAC at approximately 1 kHz.
- Added AC RMS calculation for the ADS8685 Input_v burst.
- Added automatic sensor zeroing over the first 2 seconds.
- Added signed RMS change, absolute relative pressure, low-pass pressure and relative 0-100% output.
- Added `ZERO`, `SENSOR?`, `SPAN=`, `POL=UP`, `POL=DOWN`, and `DDS=` commands.
- Changed pulse extraction input from simple peak-to-peak value to Input_v AC RMS.
- Added configurable pulse polarity.
- Updated the Python monitor and CSV format.
