# One-hour non-reset no-sensor soak (`e4d0436`)

| Item | Value |
| --- | --- |
| Verdict | `PASS` |
| Run end (UTC) | 2026-08-04 17:54:13 |
| Firmware | `e4d0436`, clean, library 3.1.0, Arduino example `01_basic_bringup_cli` |
| Platform | ESP32-S2, pioarduino 55.03.311, arduino-esp32 3.3.11, ESP-IDF v5.5.5, `esp-idf-new-master` backend, 400 kHz, 50 ms transfer timeout |
| Fixture | [F1](../README.md#fixtures), COM8, LDC1614 at `0x2A` without sensors |
| Identity | The gate returned MANUFACTURER_ID `0x5449` and DEVICE_ID `0x3055`. Both probes in each soak cycle returned those values. |
| Runner | `tools/ldc1614_hil_runner.py`, host checkout `e4d0436` dirty. `--profile arduino --fixture no-sensor --skip-default-commands --allow-reduced-soak-gate --include-long-soak --soak-duration-s 3600 --soak-cycle-delay-s 1`, command timeout 4 s |
| Gate | 11/11 passed. `version`, `cfg`, `discover`, `busrecover confirm`, `state`, `init`, `wake`, `probe`, `drv`, `wake`, `drv` (scope `custom_reduced`) |
| Soak | 3,600.0 s, 2,926 complete cycles, 32,186 commands after the gate. The runner recorded zero failures, unknowns or startup banners during command reads and a maximum command latency of 32 ms. An unobserved reset cannot be excluded. |
| Transfers | The core counter rose from 3,990 at gate end to 103,474 at the last `drv`. The soak added 99,484 attempts, 34 in every cycle, with zero recorded failures. |
| Operator field | `OpenAI Codex` (tooling session) |

## Cycle evidence

Each cycle ran `version`, `probe`, `status`, `sleep`, `wake`,
`busrecover confirm`, `state`, `init`, `wake`, `probe` and `drv`.
The transcript has 2,926 occurrences each of the post-recovery
`UNKNOWN` state, the successful 26-transfer `init` and the final
`APPLIED_ACTIVE` driver report. All 5,852 soak probes matched.
The earlier gate's `discover` matched `0x2A` and returned code 14,
detail 259 at `0x2B`. The latter is outside the soak counter interval.

## What it shows and what it does not

The one-hour runner workload repeatedly exercised controller
reconstruction, applied-state invalidation, full initialization and
sleep/wake on F1. The STATUS observations all reported `0x0208`
(`al=1`). This was a no-sensor run with library 3.1.0.
No RESET_DEV, sensor acquisition cadence, shared peer traffic or
current firmware was tested.

## Raw files

Use `git show 695b572:docs/reports/20260804/<filename>` for each file.
The sizes and SHA-256 digests below refer to the archived bytes.
The JSON at `9a86034` replaced the embedded transcript with a reference
to the separate serial file.

| File | Bytes | SHA-256 |
| --- | ---: | --- |
| `one-hour-nonreset-e4d0436.json` | 13,914 | `9677ee138162ee23b03b9ede1e9d51676661fbfb68b1d234430f0b86043cb6c9` |
| `one-hour-nonreset-e4d0436.serial.txt` | 8,519,028 | `788f9abd86e9f521062a15693d81825aa0d108e1046f4221135b0426b0011e39` |
