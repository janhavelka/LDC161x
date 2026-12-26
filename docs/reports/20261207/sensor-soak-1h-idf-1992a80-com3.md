# Native ESP-IDF sensor gate and one-hour soak, COM3 (`1992a80`)

| Item | Value |
| --- | --- |
| Verdict | `PASS`: gate 84/84, then the 3,600 s soak |
| Run (UTC) | 2026-12-07 about 10:20 to 11:20:59 |
| Firmware | `1992a80`, clean, library 4.0.0, native ESP-IDF example `examples/esp_idf/basic` (`ldc161x_basic`), built from a clean clone named `LDC161x` with `-D "SDKCONFIG_DEFAULTS=sdkconfig.defaults.usb_serial_jtag;sdkconfig.defaults.likal_head"`, console on the ESP32-S3 USB Serial/JTAG. Includes the wake drain MSB/LSB pairs from `489bdd2` and the prompt flush from `1992a80` |
| Platform | ESP32-S3, ESP-IDF v6.0.1, `esp-idf-new-master` backend, 400 kHz, 50 ms transfer timeout, FreeRTOS tick 100 Hz. The v6.0.2 asset download failed for this session. The [later gates](../20261208/gates-ef98803-com3-com18.md) used v6.0.2 on different firmware. |
| Fixture | F2 board on COM3: LDC1612 at `0x2A`, CH0 main coil, CH1 reference coil, 24 MHz CLKIN, free air ([fixtures](../README.md#fixtures)) |
| Identity | MANUFACTURER_ID `0x5449`, DEVICE_ID `0x3055` at `0x2A` in the gate and in every cycle's `probe`; the discovery read at `0x2B` returned code 14, detail `264` (`ESP_ERR_INVALID_RESPONSE`), consistent with a NACK. The failing byte was not observed. |
| Runner | `tools/ldc161x_hil_runner.py` from an exported `1992a80` copy outside a Git checkout (host checkout recorded as `unknown`): `--profile idf --port COM3 --channel-count 2 --expected-target esp32s3 --expected-idf-version v6.0.1 --expected-firmware-commit 1992a80 --serial-dtr off --serial-rts off --include-mode-matrix --include-stress --include-reset-stress --include-busfreq-stress --include-long-soak --soak-duration-s 3600 --soak-cycle-delay-s 1 --raw-transcript-out hil1h.serial.txt --require-run` (mode sample count 3, stress count 10, 10 soak samples on CH0, command timeout 4 s, raw transcript streamed to disk) |
| Gate | 84/84: the 82-command sensor gate plus the soak's `wake` and `drv`; `stress_reset` 10/10, `stress_busfreq` 10/10, five `verify` commands with 13/13 matches each plus the 13-register check in `selftest` |
| Soak | 3,601.0 s, 1,479 complete cycles, 7,395 commands, 0 failures, 0 unknown, 0 startup banners detected, no incomplete cycle, worst command latency 1.109 s |
| Samples | 14,790 accepted CH0 samples (10 per cycle, reported fresh, valid, error-free and in bounds); `newer_pending=1` on all of them |
| Register verifies | 1,479, each 13/13 matched with no read failure |
| Core counter | `drv` reported 750 attempts at gate end and 82,095 at soak end, an increase of 81,345 with 0 failures. Discovery uses a separate path. |
| Operator field | `unattended bench session` |

## Gate

- Boot `init` succeeded (15/15 transfers, reported at 308 ms), then `discover`, `init`,
  `probe`, STATUS, sleep/wake, `selftest` (26 pass, 1 skip), five `verify`
  commands with 13/13 matches each. The self-test also checked the 13
  configuration registers.
- Mode matrix with single 0, single 1 and sequential 2. The CLI accepted
  three samples per selected channel in each mode as fresh, valid and
  in bounds. The compiled profile was restored and verified.
- CH0 3,385,902-3,385,923 Hz, CH1 3,371,296-3,371,314 Hz. The configured
  bounds are 1.5-5.5 MHz.
- `stress` 10/10, `stress_mix` 10/10, `stress_id` 10/10, CLI `soak` 2 s,
  `stress_reset` 10/10, `stress_busfreq` 10/10.

First `samplerate` values were 3,385,923.21 Hz on CH0 (single 0),
3,371,311.87 Hz on CH1 (single 1), then 3,385,902.46 Hz on CH0 and
3,371,296.41 Hz on CH1 (sequential). The first CH0 soak sample was
3,385,902.46 Hz. At the configured clock and dividers, none of these
values implies the zero low word seen in the [`c52444c`
gate](../20261205/sensor-hil-c52444c-com3.md). The original transcript
check found no such value in the other sample rows either. Several
matrix wake commands had no associated sample check. See the [wake
sequence comparison](wake-lsb-latch-bench-com3.md).

## Soak

Each cycle: `version`, `probe`, `verify`, `samplerate 0 10`, `drv` (must
report `APPLIED_ACTIVE`), then a 1 s delay. The device ran the compiled
sequential CH0/CH1 profile; the soak sampled CH0 only. Every `version`
reported `1992a80`, clean, ESP-IDF v6.0.1.

The CLI services the driver with a budget of one transfer and calls
`vTaskDelay(1)` between loop passes. At 100 Hz, two tick waits separate
the MSB and STATUS-after passes, with the LSB pass between them. The
[8,675 µs estimate](../20261205/wake-freshness-bench-com3.md) includes
wake, both channels and switching. Neither the scheduler nor the estimate
timestamps the actual conversions.

Every recorded `samplerate` row in the gate and soak had `newer_pending=1`.
The bit means the selected channel was unread again at STATUS-after.
It is consistent with the polling cadence. It cannot place a conversion
relative to the LSB transfer or count overwritten samples. The CLI recorded
80 ms from acquisition start to the terminal poll. This includes polling
latency. Ten-sample `samplerate` results reported
1,011–1,021 ms, separate from the host's maximum command latency of
1.109 s. The [Arduino gate](sensor-hil-arduino-1992a80-com3.md) did
not report that pending bit in its sample rows.

CH0 frequency: 14,790 samples between 3,385,814 and 3,386,512 Hz, all inside
the configured 1.5-5.5 MHz bounds. The median of each 150-cycle block was
about 3,385,885 Hz up to cycle 600, about 3,386,420 Hz at its highest
(cycles 901-1,050) and 3,386,276 Hz in the last block. No temperature or
target position was recorded.

The original report records a separate transcript check
(command counts, every sample row, every `SampleRate result` and `verify
complete` line, every `drv` counter, and the DATA_LSB decoded from each
frequency). It found no failed result, startup banner or nonzero status code
in the soak.

An earlier attempt on clean `9db4e13` failed at `help`
(`C:\esp\build\hil\ldc161x-idf-9db4e13\hil1h.json`). Revision `1992a80`
added an explicit prompt flush for this console. The runner failure
did not measure the USB FIFO state.

## What it shows and what it does not

- Shows the selected gate and one hour of identity checks, register
  readback and CLI-accepted CH0 acquisitions on one LDC1612 board with
  ESP-IDF v6.0.1. The core reported no transfer failures. The runner
  detected no startup banners. An unobserved reset cannot be excluded.
- Does not show ESP-IDF v6.0.2 (the CI version), ESP32-S2, a UART console,
  CH1 or sequential-scan cadence under soak, LDC1614, channels 2-3, `0x2B`,
  INTB, SD, owner `busrecover`, target movement, temperature variation,
  measurement accuracy, a production scheduler or shared-bus peers. The
  diagnostic CLI is not a production bus owner, and its one transfer per tick
  is not a production acquisition cadence.

## Raw files

The recorded bench-host location is
`C:\esp\build\hil\ldc161x-idf-1992a80\`. `hil1h.json` (81,952 bytes, SHA-256
`89fcbb78bf68775177d607a4dc378d9496d32395476ddd94a57d3a45e3a178d5`) and
`hil1h.serial.txt` (7,502,191 bytes, SHA-256
`6c07dc1d80cb75260b2a426909a15041a42d3a6a407d0d77d369265e170bf57e`). The
`.md` and `.console.txt` files were renderings of the same run.
