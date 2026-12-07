# Non-reset no-sensor matrix, 187/187 (`e4d0436`)

| Item | Value |
| --- | --- |
| Verdict | `PASS` |
| Run end (UTC) | 2026-08-04 16:53:46 |
| Firmware | `e4d0436`, clean, library 3.1.0, Arduino example `01_basic_bringup_cli` |
| Platform | ESP32-S2, pioarduino 55.03.311, arduino-esp32 3.3.11, ESP-IDF v5.5.5, `esp-idf-new-master` backend, 400 kHz, 50 ms transfer timeout |
| Fixture | F1: COM8, LDC1614 at `0x2A`, no coils, after a rail cycle ([fixtures](../README.md#fixtures)) |
| Identity | MANUFACTURER_ID `0x5449`, DEVICE_ID `0x3055` at `0x2A` (`discover`, `probe`, every `init`); NACK at `0x2B` (no device there) |
| Runner | `tools/ldc1614_hil_runner.py`, host checkout `e4d0436` dirty; `--profile arduino --fixture no-sensor --skip-default-commands` with an explicit 187-command list (scope `custom_reduced`), stress count 100, command timeout 4 s |
| Commands | 187 passed, 0 failed |
| Transfers | 3,961 attempts, 0 failures at the final `drv` (counter after the `xfer reset` at command 141) |
| Operator field | `OpenAI Codex` (tooling session) |

## Coverage

- Lifecycle and identity: discover, init, apply, wake/sleep, probe, STATUS,
  ready, job/result snapshots, invalidate then init, end/bind/init, idle
  `cancel`, `busrecover confirm` then `state` (applied `UNKNOWN`) and init.
- Configuration: complete replay, `dump all confirm`, `verify`, the confirmed
  CONFIG write followed by replay, and the staged legal enum values plus the
  RCOUNT, SETTLECOUNT, FIN/FREF divider and OFFSET limits for channels 0-3
  (cache-only, then reset and discard).
- Invalid input: 35 rejected commands, including an unconfirmed `resetreapply`
  and `mode single 4`, then `xfer assert 0 0 0 0` proved no I2C transfer.
- Stress: `stress` 100/100 (746 Hz), `stress_mix` 100/100, `stress_id`
  100/100 (2,041 Hz), CLI `soak` 2 s, and `stress_busfreq` 100/100
  (100/400 kHz switch, invalidate, re-initialize; restored 400 kHz; worst
  iteration 16 ms).

Without a coil every acquisition carried error flags and failed the frequency
bounds; the no-sensor classifier accepts that only with successful transport
status.

## What it shows and what it does not

- Shows identity, full replay/readback, four-channel configuration limits,
  invalid-input fences, protocol stress and 100/400 kHz re-admission on this
  no-sensor fixture.
- Does not show RESET_DEV (deliberately excluded), sensor data, conversion
  timing, or current firmware: `e4d0436` is library 3.1.0 and later releases
  changed driver behavior.

## Raw files

Removed from the tree after `695b572`. Recover with
`git show 695b572:docs/reports/20260804/nonreset-exhaustive-post-rail-v2-e4d0436.json`
(120,081 bytes) and `...serial.txt` (70,598 bytes, SHA-256
`f28b766a10cc3409921859fd1f46afb89bbdac338a82d6ece2afef0226466a71`). Both were
added in `d3b434a`; the JSON was last rewritten in `9a86034`.
