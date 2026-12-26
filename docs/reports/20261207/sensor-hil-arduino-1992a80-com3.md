# Sensor HIL gate, Arduino example, COM3 (`1992a80`)

| Item | Value |
| --- | --- |
| Verdict | `PASS`, 82/82 |
| Run end (UTC) | 2026-12-07 11:22:19 |
| Firmware | `1992a80`, clean, library 4.0.0, Arduino example `01_basic_bringup_cli`, environment `esp32s3_likal_head`; includes the wake drain MSB/LSB pairs from `489bdd2` (`1992a80` itself changes only the native ESP-IDF example) |
| Platform | ESP32-S3, pioarduino 55.03.311, arduino-esp32 3.3.11, ESP-IDF v5.5.5, `esp-idf-new-master` backend, 400 kHz, 50 ms transfer timeout |
| Fixture | F2 board on COM3: LDC1612 at `0x2A`, CH0 main coil, CH1 reference coil, 24 MHz CLKIN, free air ([fixtures](../README.md#fixtures)) |
| Identity | MANUFACTURER_ID `0x5449`, DEVICE_ID `0x3055` at `0x2A`; discovery at `0x2B` failed with detail `259`. The adapter cannot distinguish a NACK from other transaction failures at this SDK version. |
| Runner | `tools/ldc161x_hil_runner.py` from an exported `1992a80` copy outside a Git checkout (host checkout recorded as `unknown`). Same options as the [COM18 run](../20261204/sensor-hil-96399d8-com18.md) with `--port COM3 --expected-firmware-commit 1992a80 --require-run`. No long soak was requested. |
| Commands | 82 passed, 0 failed (same command list as the COM18 run) |
| Core counter | Final `drv` reported 889 attempts and 0 failures. Discovery uses a separate path. |
| Operator field | `unattended bench session` |

## Coverage

- Boot `init` succeeded (15/15 transfers, reported at 110 ms), then `discover`, `init`,
  `probe`, STATUS, sleep/wake, `selftest` (26 pass, 1 skip), five `verify`
  commands with 13/13 matches each. The self-test also checked the 13
  configuration registers.
- Mode matrix with single 0, single 1 and sequential 2. The CLI accepted
  three samples per selected channel in each mode as fresh, valid and
  in bounds. The compiled profile was restored and verified.
- CH0 3,386,258-3,386,279 Hz, CH1 3,371,579-3,371,599 Hz. The configured
  bounds are 1.5-5.5 MHz. No sample reported `newer_pending=1`.
- `stress` 10/10, `stress_mix` 10/10, `stress_id` 10/10, CLI `soak` 2 s,
  `stress_reset` 10/10, `stress_busfreq` 10/10.

The four first `samplerate` rows in the mode matrix were 3,386,279.14 Hz
on CH0 (single 0 and sequential) and 3,371,581.52 Hz on CH1 (single 1
and sequential). At the configured 24 MHz clock, unity dividers and zero
offset these correspond to low words `0xECCB` and `0x6AA5`. The original
transcript check reported no sample implying the zero low word seen
in the [`c52444c` gate](../20261205/sensor-hil-c52444c-com3.md).
See the [wake sequence comparison](wake-lsb-latch-bench-com3.md).
The matrix also issued wake commands without a sample check.

## What it shows and what it does not

- Shows the selected 82-command gate, both LDC1612 channels and 10 RESET_DEV
  cycles with the paired drain. All four first sample rows had nonzero
  low words. This check cannot establish low-word accuracy.
- Does not show a soak on this firmware with the Arduino example, LDC1614,
  channels 2-3, `0x2B`, INTB, SD, owner `busrecover`, target movement, or
  measurement accuracy.

## Raw files

The recorded bench-host location is
`C:\esp\build\hil\ldc161x-arduino-1992a80\`. `hil.json` (82,020 bytes,
SHA-256 `a905a44b799c9e84e42de2d28194342dee19a2097029ce734d339dd3c5552c9c`)
and `hil.serial.txt` (59,571 bytes, SHA-256
`5d962e6995fb24b30e8ecd0e1922ab9b69af0e648271a741687bb57e7d99d5a6`). The
`.md` and `.console.txt` files were renderings of the same run.
