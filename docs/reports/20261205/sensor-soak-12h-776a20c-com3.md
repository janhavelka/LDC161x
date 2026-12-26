# Sensor gate and 12-hour soak, COM3 (`776a20c`)

| Item | Value |
| --- | --- |
| Verdict | `PASS`: gate 84/84, then the 43,200 s soak |
| Run (UTC) | 2026-12-05 about 20:48 to 2026-12-06 08:48:59 |
| Firmware | `776a20c`, clean, library 4.0.0, Arduino example `01_basic_bringup_cli`, environment `esp32s3_likal_head`. Library and example sources are unchanged from `776a20c` to `695b572` |
| Platform | ESP32-S3, pioarduino 55.03.311, arduino-esp32 3.3.11, ESP-IDF v5.5.5, `esp-idf-new-master` backend, 400 kHz, 50 ms transfer timeout |
| Fixture | F2 board on COM3: LDC1612 at `0x2A`, CH0 main coil, CH1 reference coil, 24 MHz CLKIN, free air ([fixtures](../README.md#fixtures)) |
| Identity | MANUFACTURER_ID `0x5449`, DEVICE_ID `0x3055` in the gate and in every cycle's `probe` |
| Runner | `tools/ldc161x_hil_runner.py` from an exported `776a20c` copy outside a Git checkout (host checkout recorded as `unknown`). Gate options as in the [COM18 run](../20261204/sensor-hil-96399d8-com18.md) with `--port COM3 --expected-firmware-commit 776a20c`, plus `--include-long-soak --soak-duration-s 43200 --soak-cycle-delay-s 4 --soak-sample-count 10 --sample-rate-channel 0` |
| Gate | 84/84: the 82-command sensor gate plus the soak's `wake` and `drv`; `stress_reset` 10/10, `stress_busfreq` 10/10, five `verify` commands with 13/13 matches each plus the 13-register check in `selftest` |
| Soak | 43,200.0 s, 10,346 complete cycles, 51,730 commands, 0 failures, 0 unknown, 0 startup banners detected, no incomplete cycle, worst command latency 0.11 s |
| Samples | 103,460 accepted CH0 samples (10 per cycle, reported fresh, valid, error-free and in bounds); `newer_pending=1` on 659 of them |
| Register verifies | 10,346, each 13/13 matched with no read failure |
| Core counter | `drv` reported 840 attempts at gate end and 2,849,714 at soak end, an increase of 2,848,874 with 0 failures. Discovery uses a separate path. |
| Operator field | `unattended bench session` |

Each cycle: `version`, `probe`, `verify`, `samplerate 0 10`, `drv` (must
report `APPLIED_ACTIVE`), then a 4 s delay. The device ran the compiled
sequential CH0/CH1 profile; the soak sampled CH0 only.

Of 103,460 CH0 frequency rows, 103,459 were between 3,385,511 and
3,385,744 Hz. The first sample of cycle 1 after the gate's final `wake`
was 3,380,859.375 Hz, implying DATA_LSB `0x0000` at the configured clock
and dividers. All values passed the 1.5–5.5 MHz check. The first sample
for each of the four channel/mode combinations in the gate showed the
same low-word pattern as [`c52444c`](sensor-hil-c52444c-com3.md).
The [paired drain](../20261207/wake-lsb-latch-bench-com3.md) came later.

The original report records a separate transcript check
(command counts, `SampleRate result` totals, every sample row, every `verify
complete` line, and the last `drv` counter). It found no failed result,
startup banner or error status.

## What it shows and what it does not

- Shows 12 hours of identity checks, register readback and CLI-accepted
  CH0 acquisitions on one LDC1612 board at 400 kHz. The core reported
  no transfer failures. The runner's reset count detects startup banners
  in received output. It cannot exclude an unobserved reset.
- Does not show CH1 or sequential-scan cadence under soak, LDC1614, target
  movement, temperature variation, a production scheduler or shared-bus
  peers, INTB, SD, `0x2B`, or the native ESP-IDF example. The diagnostic CLI
  is not a production bus owner.

## Raw files

The recorded bench-host location is
`C:\esp\build\hil\ldc161x-776a20c\`. `soak12h-b.json` (83,361 bytes, SHA-256
`b3fb989735cc2a742fc9b0b2301f6dff7f19eb20feffed6a36d61ddf87eb7314`) and
`soak12h-b.serial.txt` (112,203,936 bytes, SHA-256
`9019cd24312abf1fafecbe833d7eafce7af34ba653c4afd9bfbe615d872d0246`). The
`.md` and `.console.txt` files were renderings of the same run.
