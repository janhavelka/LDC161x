# Sensor HIL gate, COM3 (`c52444c`)

| Item | Value |
| --- | --- |
| Verdict | `PASS`, 82/82 |
| Run end (UTC) | 2026-12-05 16:31:05 |
| Firmware | `c52444c`, clean, library 4.0.0, Arduino example `01_basic_bringup_cli`, environment `esp32s3_likal_head`; includes the pre-wake flag drain from `dded2b3` and the boot console fix from `c52444c` |
| Platform | ESP32-S3, pioarduino 55.03.311, arduino-esp32 3.3.11, ESP-IDF v5.5.5, `esp-idf-new-master` backend, 400 kHz, 50 ms transfer timeout |
| Fixture | F2 board on COM3: LDC1612 at `0x2A`, CH0 main coil, CH1 reference coil, 24 MHz CLKIN, free air ([fixtures](../README.md#fixtures)) |
| Identity | MANUFACTURER_ID `0x5449`, DEVICE_ID `0x3055` at `0x2A`; discovery did not identify a device at `0x2B`. The failure phase is unknown. |
| Runner | `tools/ldc161x_hil_runner.py` run from an exported copy outside a Git checkout (host checkout recorded as `unknown`). Same options as the [COM18 run](../20261204/sensor-hil-96399d8-com18.md) with `--port COM3 --expected-firmware-commit c52444c` |
| Commands | 82 passed, 0 failed (same command list as the COM18 run) |
| Core counter | Final `drv` reported 853 attempts and 0 failures. Discovery uses a separate path. |
| Operator field | `unattended bench session` |

## Coverage

- Boot `init` succeeded (15/15 transfers, reported at 110 ms). The gate
  included `discover`, an explicit `init`, `probe`, STATUS, sleep/wake,
  `selftest` (26 pass, 1 skip) and five `verify` commands with 13/13
  matches each. The self-test also checked the 13 configuration registers.
- The CLI accepted three samples per selected channel in single 0, single 1
  and sequential 2. All met its freshness, validity and frequency checks.
  The compiled profile was restored and verified.
- CH0 3,380,859-3,385,584 Hz, CH1 3,369,141-3,371,148 Hz. The configured
  bounds are 1.5-5.5 MHz.
- `stress` 10/10, `stress_mix` 10/10, `stress_id` 10/10, CLI `soak` 2 s,
  `stress_reset` 10/10, `stress_busfreq` 10/10.

The first `samplerate` row for each of the four sampled channel/mode
combinations implied DATA_LSB `0x0000`. These were CH0 and CH1 in their
respective single modes, then CH0 and CH1 in sequential mode. The reported
values were 3,380,859.375 Hz for CH0 and 3,369,140.625 Hz for CH1, about
4.7 and 2.0 kHz below later samples. Both were inside the acceptance
bounds. The runner did not verify low-word integrity. Several other
`wake` commands in the matrix had no sample check.

The [COM18 gate](../20261204/sensor-hil-96399d8-com18.md) predates the
MSB-only drain and did not report this pattern. The [controlled COM3
comparison](../20261207/wake-lsb-latch-bench-com3.md) associated it with
an MSB-only drain while asleep. The paired drain was added in `489bdd2`.

## What it shows and what it does not

- Shows the selected 82-command gate, both LDC1612 channels and 10
  RESET_DEV cycles on a second board. The zero-LSB observation stands
  alongside the runner pass.
- Does not show LDC1614, channels 2-3, `0x2B`, INTB, SD, owner `busrecover`,
  target movement, measurement accuracy, or the native ESP-IDF example.

## Raw files

The original record names temporary bench-host files outside this checkout.
`hil_c52444c.json` (81,302 bytes, SHA-256
`e942de5ec04d0e814b974ec62a30d6ddfdb8e70220c544380ed7c0bbbfa3b41f`) and
`hil_c52444c.serial.txt` (59,048 bytes, SHA-256
`d13c371aa24498e55b4aa39d1865635e9c5a5cf224b63a0c8c611efbc0981563`).
