# Post-wake DATA_LSB `0x0000`: cause (COM3)

Manual CLI transcript on the F2 board on COM3 (LDC1612 at `0x2A`, CH0 and CH1
coils, 24 MHz CLKIN, 400 kHz; [fixtures](../README.md#fixtures)), taken on
2026-12-07 with the native ESP-IDF example built from clean `c8ceed1` on
ESP-IDF v6.0.1 (`sdkconfig.defaults.usb_serial_jtag` and
`sdkconfig.defaults.likal_head`). Captured with a temporary host script that
sends one CLI command at a time with about 0.4 s between commands; not runner
output.

## Question

The [`c52444c` gate](../20261205/sensor-hil-c52444c-com3.md) and the
[`776a20c` soak](../20261205/sensor-soak-12h-776a20c-com3.md) showed DATA_LSB
`0x0000` on the first sample after each mode-matrix wake. The `96399d8` gate,
from before the wake job existed, did not. At that point the wake job read
`DATAx_MSB` of each channel while asleep, without reading `DATAx_LSB`.

## Observations

Each case starts with the chip asleep after it had been converting, so
`UNREADCONV0/1` were set. "Read" means `DATAx_MSB` then `DATAx_LSB`, about
0.3 s after wake, when several conversions had completed unread.

| Before the CONFIG wake write | First read after wake | Next read |
| --- | --- | --- |
| Wake job at `c8ceed1`: `DATA0_MSB`, `DATA1_MSB` only | CH0 `0x0241`/`0x0000`, CH1 `0x023F`/`0x0000` (seen twice) | CH0 `0x0241`/`0xDD0A`, CH1 `0x023F`/`0x5EC6` |
| No DATA reads (raw `wreg 0x1A 0x1681`) | CH0 `0x0241`/`0xDD2D`, CH1 `0x023F`/`0x5F8A` | not taken |
| `DATA0_MSB`, `DATA0_LSB`, `DATA1_MSB`, `DATA1_LSB` (raw `reg` reads) | CH0 `0x0241`/`0xDD3E`, CH1 `0x023F`/`0x5EC6` | not taken |

Earlier transcripts fit the same rule. A read right after the first post-wake
conversion, before a second conversion overwrote it, kept its LSB (the
`samplerate` runs after wake in the
[wake-freshness bench](../20261205/wake-freshness-bench-com3.md)). A read
before any conversion, which reads MSB and LSB, left later reads intact.

## Conclusion

A `DATAx_MSB` read without its `DATAx_LSB` read leaves the channel's low word
pending. If a later conversion then overwrites an unread result, the next
`DATAx_MSB`/`DATAx_LSB` pair returns DATA_LSB `0x0000` with a valid MSB. The
datasheet (SNOSCY9A pp. 14, 38, 48) describes the MSB-then-LSB order but not
this effect. The wake job therefore reads each MSB/LSB pair while asleep:
5 transfers on LDC1612, 9 on LDC1614. The native device model reproduces the
effect so a test covers it.

## What it shows and what it does not

- Shows the effect and the fix sequence on this LDC1612 with raw register
  reads, three cases, one or two repetitions each.
- Does not itself show that the fixed wake job removes the effect in a full
  HIL gate. The later `1992a80` gates show it removed in the mode matrix on
  both stacks: [Arduino example](sensor-hil-arduino-1992a80-com3.md) and
  [native ESP-IDF example](sensor-soak-1h-idf-1992a80-com3.md).
- Does not establish the internal mechanism or whether it applies to the
  LDC1614 or to reads that are not related to sleep.
