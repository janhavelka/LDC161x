# One-hour non-reset no-sensor soak (`e4d0436`)

| Item | Value |
| --- | --- |
| Verdict | `PASS` |
| Run end (UTC) | 2026-08-04 17:54:13 |
| Firmware | `e4d0436`, clean, library 3.1.0, Arduino example `01_basic_bringup_cli` |
| Platform | ESP32-S2, pioarduino 55.03.311, arduino-esp32 3.3.11, ESP-IDF v5.5.5, `esp-idf-new-master` backend, 400 kHz, 50 ms transfer timeout |
| Fixture | F1: COM8, LDC1614 at `0x2A`, no coils ([fixtures](../README.md#fixtures)) |
| Identity | MANUFACTURER_ID `0x5449`, DEVICE_ID `0x3055` in the gate and twice in every cycle |
| Runner | `tools/ldc1614_hil_runner.py`, host checkout `e4d0436` dirty; `--profile arduino --fixture no-sensor --skip-default-commands --allow-reduced-soak-gate --include-long-soak --soak-duration-s 3600 --soak-cycle-delay-s 1`, command timeout 4 s |
| Gate | 11/11: `version`, `cfg`, `discover`, `busrecover confirm`, `state`, `init`, `wake`, `probe`, `drv`, `wake`, `drv` (scope `custom_reduced`) |
| Soak | 3,600.0 s, 2,926 complete cycles, 32,186 commands, 0 failures, 0 unknown, 0 resets, worst latency 32 ms |
| Transfers | 103,474 attempts, 0 failures at the final `drv` |
| Operator field | `OpenAI Codex` (tooling session) |

Each cycle: `version`, `probe`, `status`, `sleep`, `wake`, `busrecover confirm`,
`state` (must report applied `UNKNOWN`), `init`, `wake`, `probe`, `drv` (must
report `APPLIED_ACTIVE`).

## What it shows and what it does not

- Shows one hour of repeated controller reconstruction, applied-state
  invalidation, full identity plus replay, STATUS and sleep/wake on this
  no-sensor fixture without a failure.
- Does not show RESET_DEV (the reduced gate omits it), sensor data or cadence,
  shared-bus peers, or current firmware (`e4d0436` is library 3.1.0).

## Raw files

Removed from the tree after `695b572`. Recover with
`git show 695b572:docs/reports/20260804/one-hour-nonreset-e4d0436.json`
(13,914 bytes) and `...serial.txt` (8,519,028 bytes, SHA-256
`788f9abd86e9f521062a15693d81825aa0d108e1046f4221135b0426b0011e39`). Both were
added in `d3b434a`; the JSON was last rewritten in `9a86034`.
