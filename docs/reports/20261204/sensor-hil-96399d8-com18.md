# Sensor HIL gate at 400 kHz, COM18 (`96399d8`)

| Item | Value |
| --- | --- |
| Verdict | `PASS`, 82/82 |
| Run end (UTC) | 2026-12-04 18:57:19 |
| Firmware | `96399d8`, clean, library 4.0.0, Arduino example `01_basic_bringup_cli`, environment `esp32s3_likal_head` |
| Platform | ESP32-S3, pioarduino 55.03.311, arduino-esp32 3.3.11, ESP-IDF v5.5.5, `esp-idf-new-master` backend, 400 kHz, 50 ms transfer timeout |
| Fixture | F2 board on COM18: LDC1612 at `0x2A`, CH0 main coil, CH1 reference coil, 24 MHz CLKIN, free air ([fixtures](../README.md#fixtures)) |
| Identity | MANUFACTURER_ID `0x5449`, DEVICE_ID `0x3055` at `0x2A`; NACK at `0x2B` (no device there) |
| Runner | `tools/ldc161x_hil_runner.py` from host checkout `7cc8b84`, clean. Options, reconstructed from the recorded command list and JSON fields: `--profile arduino --port COM18 --channel-count 2 --expected-target esp32s3 --expected-firmware-commit 96399d8 --serial-dtr off --serial-rts off --include-mode-matrix --include-stress --include-reset-stress --include-busfreq-stress` (mode sample count 3, stress count 10, command timeout 4 s) |
| Commands | 82 passed, 0 failed |
| Transfers | 785 attempts, 0 failures at the final `drv` |
| Operator field | `unattended bench session` |

## Coverage

- Boot `init` (identity plus 15-transfer replay), `discover`, `probe`, STATUS,
  sleep/wake, `selftest` (26 pass, 1 skip), `verify` 13/13 registers six times.
- Mode matrix: `mode single 0`, `mode single 1`, `mode seq 2` (CH0+CH1), each
  committed, applied, read back and sampled with 3 fresh, valid, in-bounds
  samples per channel; the compiled profile was then restored and verified.
- CH0 3,313,690-3,313,708 Hz, CH1 3,316,531-3,316,549 Hz. The configured
  bounds are 1.5-5.5 MHz.
- `stress` 10/10, `stress_mix` 10/10, `stress_id` 10/10, CLI `soak` 2 s,
  `stress_reset` 10/10 (RESET_DEV and full replay each time), `stress_busfreq`
  10/10 (restored 400 kHz).

This was the first run after the ESP32-S3 SDA-hold and SCL-low-time
correction in `96399d8`. Earlier runs on this board used 100 kHz.

## Superseded attempts the same day

- `run1`, firmware `8f80bf2` (not on `main`), 100 kHz: `FAIL` at `samplerate 0
  10`, because the CLI rejected a fresh, valid, in-bounds sample with the
  pending-conversion bit set. Fixed in `58e72ee`.
- `run400k`, firmware `96399d8` with the runner at `96399d8`: `FAIL` at
  `stress_mix`, because the runner treated the same bit as a sensor fault.
  Fixed in `7cc8b84`; this report's run is the repeat.
- `run2-base` (base 21/21 at 100 kHz on `8f80bf2`) and `pre400k` (rejected at
  `version` for dirty firmware `a6f4389`) add no evidence.

## What it shows and what it does not

- Shows the complete sensor gate, both LDC1612 channels in single and
  sequential modes, and 10 RESET_DEV cycles on this board at 400 kHz.
- Does not show LDC1614, channels 2-3, rejection of channels 2-3 on hardware,
  `0x2B`, INTB, SD, owner `busrecover`, target movement, measurement accuracy,
  or the native ESP-IDF example.

## Raw files

Not in the repository; kept only in a temporary directory on the bench host.
`run400k-b.json` (75,718 bytes, SHA-256
`568ea015e8b0f2e0eff85a656832daf583c2410c80dc6035e6defe6866b9d879`) and
`run400k-b.serial.txt` (53,510 bytes, SHA-256
`90cf819dfc9196a7672228d2e9ded58d6a49e347832e2782b8131ec935d37498`).
