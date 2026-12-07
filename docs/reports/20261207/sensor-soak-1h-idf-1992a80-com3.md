# Native ESP-IDF sensor gate and one-hour soak, COM3 (`1992a80`)

| Item | Value |
| --- | --- |
| Verdict | `PASS`: gate 84/84, then the 3,600 s soak |
| Run (UTC) | 2026-12-07 about 10:20 to 11:20:59 |
| Firmware | `1992a80`, clean, library 4.0.0, native ESP-IDF example `examples/esp_idf/basic` (`ldc161x_basic`), built from a clean clone named `LDC161x` with `-D "SDKCONFIG_DEFAULTS=sdkconfig.defaults.usb_serial_jtag;sdkconfig.defaults.likal_head"`, console on the ESP32-S3 USB Serial/JTAG. Includes the wake drain MSB/LSB pairs from `489bdd2` and the prompt flush from `1992a80` |
| Platform | ESP32-S3, ESP-IDF v6.0.1, `esp-idf-new-master` backend, 400 kHz, 50 ms transfer timeout, FreeRTOS tick 100 Hz. CI builds this example with ESP-IDF v6.0.2, which could not be installed on the bench host because the GitHub asset downloads failed |
| Fixture | F2 board on COM3: LDC1612 at `0x2A`, CH0 main coil, CH1 reference coil, 24 MHz CLKIN, free air ([fixtures](../README.md#fixtures)) |
| Identity | MANUFACTURER_ID `0x5449`, DEVICE_ID `0x3055` at `0x2A` in the gate and in every cycle's `probe`; NACK at `0x2B` (no device there), reported as code 14 with raw detail `264` (`ESP_ERR_INVALID_RESPONSE`) |
| Runner | `tools/ldc161x_hil_runner.py` from an exported `1992a80` copy outside a Git checkout (host checkout recorded as `unknown`): `--profile idf --port COM3 --channel-count 2 --expected-target esp32s3 --expected-idf-version v6.0.1 --expected-firmware-commit 1992a80 --serial-dtr off --serial-rts off --include-mode-matrix --include-stress --include-reset-stress --include-busfreq-stress --include-long-soak --soak-duration-s 3600 --soak-cycle-delay-s 1 --require-run` (mode sample count 3, stress count 10, 10 soak samples on CH0, command timeout 4 s, raw transcript streamed to disk) |
| Gate | 84/84: the 82-command sensor gate plus the soak's `wake` and `drv`; `stress_reset` 10/10, `stress_busfreq` 10/10, `verify` 13/13 six times |
| Soak | 3,601.0 s, 1,479 complete cycles, 7,395 commands, 0 failures, 0 unknown, 0 resets, no incomplete cycle, worst command latency 1.109 s |
| Samples | 14,790 accepted CH0 samples (10 per cycle, each fresh, valid, error-free and in bounds); `newer_pending=1` on all of them |
| Register verifies | 1,479, each 13/13 matched with no read failure |
| Transfers | 82,095 attempts, 0 failures at the final `drv` (counter since boot, includes the gate's 750) |
| Operator field | `unattended bench session` |

## Gate

- Boot `init` succeeded (15/15 transfers, 308 ms), then `discover`, `init`,
  `probe`, STATUS, sleep/wake, `selftest` (26 pass, 1 skip), `verify` 13/13
  registers six times.
- Mode matrix single 0, single 1 and sequential 2 with 3 fresh, valid,
  in-bounds samples per channel; compiled profile restored and verified.
- CH0 3,385,902-3,385,923 Hz, CH1 3,371,296-3,371,314 Hz. The configured
  bounds are 1.5-5.5 MHz.
- `stress` 10/10, `stress_mix` 10/10, `stress_id` 10/10, CLI `soak` 2 s,
  `stress_reset` 10/10, `stress_busfreq` 10/10.

The first sample after each mode-matrix wake had a normal DATA_LSB: CH0
3,385,923.21 Hz (single 0), CH1 3,371,311.87 Hz (single 1), CH0
3,385,902.46 Hz and CH1 3,371,296.41 Hz (sequential). The first soak sample,
right after the gate's final `wake`, read 3,385,902.46 Hz. No sample in the
transcript decodes to DATA_LSB `0x0000` (3,380,859.375 Hz on CH0 or
3,369,140.625 Hz on CH1 at these MSBs), which the
[`c52444c` gate](../20261205/sensor-hil-c52444c-com3.md) showed after every
mode-matrix wake ([cause](wake-lsb-latch-bench-com3.md)).

## Soak

Each cycle: `version`, `probe`, `verify`, `samplerate 0 10`, `drv` (must
report `APPLIED_ACTIVE`), then a 1 s delay. The device ran the compiled
sequential CH0/CH1 profile; the soak sampled CH0 only. Every `version`
reported `1992a80`, clean, ESP-IDF v6.0.1.

The example's CLI loop polls the driver with a budget of one transfer and then
waits one FreeRTOS tick, so the `DATA0_MSB` read and STATUS-after are two tick
waits (at least 10 ms) apart, longer than the 8.7 ms sequential frame. Every
sample in the gate and the soak therefore reports `newer_pending=1`: a newer
conversion completed after the coherent read. This is reported evidence, not a
fault. Each sample took 80 ms and each 10-sample `samplerate` 1,011-1,021 ms,
which sets the worst latency. The
[Arduino gate on the same commit](sensor-hil-arduino-1992a80-com3.md) reports
no pending conversion.

CH0 frequency: 14,790 samples between 3,385,814 and 3,386,512 Hz, all inside
the configured 1.5-5.5 MHz bounds. The median of each 150-cycle block was
about 3,385,885 Hz up to cycle 600, about 3,386,420 Hz at its highest
(cycles 901-1,050) and 3,386,276 Hz in the last block. No temperature or
target position was recorded.

The counts were checked against the raw transcript with an independent parser
(command counts, every sample row, every `SampleRate result` and `verify
complete` line, every `drv` counter, and the DATA_LSB decoded from each
frequency); it found no failed result, startup banner or nonzero status code
in the soak.

An earlier attempt on clean `9db4e13`, before the prompt flush, failed at its
first command because the prompt stayed in the USB Serial/JTAG transmit FIFO
(`C:\esp\build\hil\ldc161x-idf-9db4e13\hil1h.json`; runner `FAIL` at `help`).

## What it shows and what it does not

- Shows the complete sensor gate and one hour of identity checks, register
  readback and fresh CH0 acquisition on one LDC1612 board with the native
  ESP-IDF example on ESP-IDF v6.0.1, with no transport failure or device
  reset, and a normal first sample after every mode-matrix wake.
- Does not show ESP-IDF v6.0.2 (the CI version), ESP32-S2, a UART console,
  CH1 or sequential-scan cadence under soak, LDC1614, channels 2-3, `0x2B`,
  INTB, SD, owner `busrecover`, target movement, temperature variation,
  measurement accuracy, a production scheduler or shared-bus peers. The
  diagnostic CLI is not a production bus owner, and its one transfer per tick
  is not a production acquisition cadence.

## Raw files

Not in the repository; kept on the bench host in
`C:\esp\build\hil\ldc161x-idf-1992a80\`. `hil1h.json` (81,952 bytes, SHA-256
`89fcbb78bf68775177d607a4dc378d9496d32395476ddd94a57d3a45e3a178d5`) and
`hil1h.serial.txt` (7,502,191 bytes, SHA-256
`6c07dc1d80cb75260b2a426909a15041a42d3a6a407d0d77d369265e170bf57e`); the
`.md` and `.console.txt` files there are renderings of the same run.
