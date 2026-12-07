# Sensor HIL gate, COM3 (`c52444c`)

| Item | Value |
| --- | --- |
| Verdict | `PASS`, 82/82 |
| Run end (UTC) | 2026-12-05 16:31:05 |
| Firmware | `c52444c`, clean, library 4.0.0, Arduino example `01_basic_bringup_cli`, environment `esp32s3_likal_head`; includes the pre-wake flag drain from `dded2b3` and the boot console fix from `c52444c` |
| Platform | ESP32-S3, pioarduino 55.03.311, arduino-esp32 3.3.11, ESP-IDF v5.5.5, `esp-idf-new-master` backend, 400 kHz, 50 ms transfer timeout |
| Fixture | F2 board on COM3: LDC1612 at `0x2A`, CH0 main coil, CH1 reference coil, 24 MHz CLKIN, free air ([fixtures](../README.md#fixtures)) |
| Identity | MANUFACTURER_ID `0x5449`, DEVICE_ID `0x3055` at `0x2A`; NACK at `0x2B` (no device there) |
| Runner | `tools/ldc161x_hil_runner.py` run from an exported copy outside a Git checkout (host checkout recorded as `unknown`). Same options as the [COM18 run](../20261204/sensor-hil-96399d8-com18.md) with `--port COM3 --expected-firmware-commit c52444c` |
| Commands | 82 passed, 0 failed (same command list as the COM18 run) |
| Transfers | 853 attempts, 0 failures at the final `drv` |
| Operator field | `unattended bench session` |

## Coverage

- Boot `init` succeeded (15/15 transfers, 110 ms), then `discover`, `probe`,
  STATUS, sleep/wake, `selftest` (26 pass, 1 skip), `verify` 13/13 registers
  six times.
- Mode matrix single 0, single 1 and sequential 2 with 3 fresh, valid,
  in-bounds samples per channel; compiled profile restored and verified.
- CH0 3,380,859-3,385,584 Hz, CH1 3,369,141-3,371,148 Hz. The configured
  bounds are 1.5-5.5 MHz.
- `stress` 10/10, `stress_mix` 10/10, `stress_id` 10/10, CLI `soak` 2 s,
  `stress_reset` 10/10, `stress_busfreq` 10/10.

Observation: the first sample after each of the four mode-matrix wakes had
DATA_LSB `0x0000` (CH0 3,380,859.375 Hz, about 4.7 kHz below the next
samples; CH1 3,369,140.625 Hz, about 2.0 kHz below). It was inside the bounds
and was accepted as fresh and valid. The COM18 run on `96399d8`, which predates `dded2b3`, does not show
this. Cause, found on 2026-12-07 (see the [wake LSB latch bench report](../20261207/wake-lsb-latch-bench-com3.md)): the wake job read only `DATAx_MSB` while the chip was asleep. An MSB read without its `DATAx_LSB` read left the channel's low word pending, and the first post-wake sample read after a later conversion returned DATA_LSB `0x0000`. The wake job now reads each MSB/LSB pair.

## What it shows and what it does not

- Shows the complete sensor gate, both LDC1612 channels and 10 RESET_DEV
  cycles on a second board of the same design, on firmware that contains the
  wake and boot-console fixes.
- Does not show LDC1614, channels 2-3, `0x2B`, INTB, SD, owner `busrecover`,
  target movement, measurement accuracy, or the native ESP-IDF example.

## Raw files

Not in the repository; kept only in a temporary directory on the bench host.
`hil_c52444c.json` (81,302 bytes, SHA-256
`e942de5ec04d0e814b974ec62a30d6ddfdb8e70220c544380ed7c0bbbfa3b41f`) and
`hil_c52444c.serial.txt` (59,048 bytes, SHA-256
`d13c371aa24498e55b4aa39d1865635e9c5a5cf224b63a0c8c611efbc0981563`).
