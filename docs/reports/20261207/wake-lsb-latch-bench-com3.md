# Post-wake DATA_LSB `0x0000` comparison (COM3)

Manual CLI transcript on the F2 board on COM3 (LDC1612 at `0x2A`, CH0 and CH1
coils, 24 MHz CLKIN, 400 kHz; [fixtures](../README.md#fixtures)), taken on
2026-12-07 with the native ESP-IDF example built from clean `c8ceed1` on
ESP-IDF v6.0.1 (`sdkconfig.defaults.usb_serial_jtag` and
`sdkconfig.defaults.likal_head`). Captured with a temporary host script that
sends one CLI command at a time with about 0.4 s between commands; not runner
output.

## Question

The [`c52444c` gate](../20261205/sensor-hil-c52444c-com3.md) and
[`776a20c` run](../20261205/sensor-soak-12h-776a20c-com3.md) showed
frequencies consistent with DATA_LSB `0x0000` in the first sample
for each channel/mode combination. Both used the pre-wake MSB-only
drain introduced in `dded2b3`. The earlier [`96399d8`
gate](../20261204/sensor-hil-96399d8-com18.md) had no such drain
and did not report this pattern.

## Observations

Each case started asleep after conversion with `UNREADCONV0/1` set.
The first read was a DATA MSB/LSB pair about 0.3 s after wake.
The number of intervening conversions was not measured.

| Before the CONFIG wake write | First read after wake | Next read |
| --- | --- | --- |
| Wake job at `c8ceed1`: `DATA0_MSB`, `DATA1_MSB` only | CH0 `0x0241`/`0x0000`, CH1 `0x023F`/`0x0000` (seen twice) | CH0 `0x0241`/`0xDD0A`, CH1 `0x023F`/`0x5EC6` |
| No DATA reads (raw `wreg 0x1A 0x1681`) | CH0 `0x0241`/`0xDD2D`, CH1 `0x023F`/`0x5F8A` | not taken |
| `DATA0_MSB`, `DATA0_LSB`, `DATA1_MSB`, `DATA1_LSB` (raw `reg` reads) | CH0 `0x0241`/`0xDD3E`, CH1 `0x023F`/`0x5EC6` | not taken |

The [earlier freshness test](../20261205/wake-freshness-bench-com3.md)
also recorded nonzero low words after an immediate stale read.
It did not establish the conversion number seen by each read.

## Conclusion

Only the MSB-only drain produced the repeated zero low words in this
comparison. A pending low word followed by an overwritten conversion
is the model used by the [native fixture](../../../test/support/FakeLdc161xDevice.h).
The observed values support the paired-read sequence. They do not
establish the chip's internal latch state or require an overwrite as
the cause.

The original report cites SNOSCY9A pp. 14, 38 and 48 for read order.
Revision `489bdd2` changed the [wake job](../../../src/LDC161x.cpp) to
read each physical channel's MSB and matching LSB before the CONFIG
write. A full wake takes 5 transfers for LDC1612 and 9 for LDC1614.

## What it shows and what it does not

- This manual comparison covered one LDC1612 and one or two observations
  per sequence. There was no LDC1614 test or nonsleep control.
- On `1992a80`, all four first channel/mode sample rows in each
  [Arduino](sensor-hil-arduino-1992a80-com3.md) and [native
  ESP-IDF](sensor-soak-1h-idf-1992a80-com3.md) gate implied nonzero low
  words. This is separate evidence for the implemented wake job.

## Raw files

The original record provides the values above. It names no transcript file, size or digest.
