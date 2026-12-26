# Post-wake freshness bench, before and after the fix (COM3)

Manual CLI transcripts on the F2 board on COM3 (LDC1612 at `0x2A`, CH0 and
CH1 coils, 24 MHz CLKIN, 400 kHz; [fixtures](../README.md#fixtures)), taken on
2026-12-05. Captured with a temporary host script that
sends one CLI command at a time; not runner output. The transcripts have no
host timestamps; `completed_ms` records the owner time supplied to the terminal poll.

## Before: clean `3623061` (no pre-wake drain)

Firmware identity from the `version` read after flashing in the same session.
After `init` and `verify` (13/13 matched):

| Step | Observation |
| --- | --- |
| `wake`, two STATUS reads | `0x404C`, then `0x000C`: DRDY and ERR_CHAN were clear on the second read. Both UNREAD bits remained set. |
| `sleep`, two STATUS reads | `0x000C`, `0x000C`: sleep did not clear UNREADCONV0/1 |
| DATA0_MSB read while asleep | `0x0000`; STATUS then `0x0004` |
| DATA1_MSB read while asleep | `0x0000`; STATUS then `0x0000` |
| `wake`, STATUS right after | `0x0000` |
| STATUS on a later read (about 0.2 s, operator note) | `0x404C` |
| DATA0 MSB/LSB, DATA1 MSB/LSB | `0x0241`/`0x0000`, `0x023F`/`0x0000` (both low words read zero after the MSB-only reads while asleep, as in the [wake LSB latch bench report](../20261207/wake-lsb-latch-bench-com3.md)) |

Repeated STATUS reads and sleep left both unread bits set. Each DATA
high word read zero during sleep, and the corresponding unread bit
was then clear. A retained flag could cause an acquisition to classify
sleep-cleared data as fresh.

For the sequential profile, `timing` reported 8,002 µs of conversion time
**across both channels** (4,001 µs each). The conservative 8,675 µs frame
estimate also includes wake, settling and switching. These are driver
estimates from [`estimateFrameTiming`](https://github.com/janhavelka/LDC161x/blob/362306144a872bc658c8e81667768583c130badd/src/LDC161x.cpp#L1589-L1649),
not measured conversion intervals.

## After: clean `c52444c` (wake job drains stale flags while asleep)

| Step | Observation |
| --- | --- |
| `wake`, STATUS | wake job 3/3 transfers; STATUS `0x404C` |
| `sleep`, STATUS | `0x000C`: flags still survive sleep |
| `wake`, then `read 0x03` at once (`completed_ms=60093`) | STATUS-before `0x0000`, `fresh=0x00 valid=0x00`, both samples `STALE` with DATA 0 |
| `read 0x03` again (`completed_ms=60202`, 109 ms later) | STATUS-before `0x404C`, `fresh=0x03 valid=0x03`; CH0 3,385,581.94 Hz, CH1 3,371,147.54 Hz |
| `sleep`, `wake`, `samplerate 0 5` | 5/5 accepted, CH0 3,385,581.94-3,385,601.07 Hz |

In this trial the immediate post-wake read was marked stale. That firmware
predates the `776a20c` rename, so the second read prints the pending-conversion
bit as `DATA_LOST`.

## What it shows and what it does not

- The immediate and later results differ in unread flags and freshness
  on this LDC1612. The 109 ms separates the two terminal poll times.
  The time of the first new conversion was unobserved.
- The MSB-only drain in `c52444c` was later replaced by a paired drain.
  This test does not qualify every first low word, INTB or the LDC1614.

## Raw files

The original record names temporary bench-host files outside this checkout.
`p01_bench_a.txt` (4,311 bytes, SHA-256
`d9f3cfec0c77048c31e3cc39d563ccb52629bc4faa344449904d2ed9d31e30f0`),
`after_flash.txt` (identity of the `3623061` image), and `p01_bench_clean.txt`
(11,059 bytes, SHA-256
`4dd97f86de2c248ce43937c1f6869f0f23a4cfab68d8e51d6f8b89847d1debbc`).
