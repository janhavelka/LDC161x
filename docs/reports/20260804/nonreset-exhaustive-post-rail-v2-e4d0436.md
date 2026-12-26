# Non-reset no-sensor matrix, 187/187 (`e4d0436`)

| Item | Value |
| --- | --- |
| Verdict | `PASS` |
| Run end (UTC) | 2026-08-04 16:53:46 |
| Firmware | `e4d0436`, clean, library 3.1.0, Arduino example `01_basic_bringup_cli` |
| Platform | ESP32-S2, pioarduino 55.03.311, arduino-esp32 3.3.11, ESP-IDF v5.5.5, `esp-idf-new-master` backend, 400 kHz, 50 ms transfer timeout |
| Fixture | [F1](../README.md#fixtures), COM8, LDC1614 at `0x2A` without sensors, after a rail cycle |
| Identity | `discover` and `probe` returned MANUFACTURER_ID `0x5449` and DEVICE_ID `0x3055` at `0x2A`. The `0x2B` attempt returned code 14, detail 259. Its electrical cause is unknown. |
| Runner | `tools/ldc1614_hil_runner.py`, host checkout `e4d0436` dirty. `--profile arduino --fixture no-sensor --skip-default-commands` with an explicit 187-command list (scope `custom_reduced`), stress count 100, command timeout 4 s |
| Commands | 187 runner checks passed, including 35 expected refusals. The scope excluded RESET_DEV. |
| Transfers | Final `drv` reported 3,961 core attempts and zero core failures since rebinding at command 54. |
| Operator field | `OpenAI Codex` (tooling session) |

## Coverage

- **Lifecycle.** Identity, full replay, sleep/wake, STATUS, ready,
  job/result, invalidate/init, end/bind/init and idle cancellation.
  After `busrecover confirm`, `state` showed applied `UNKNOWN` before
  another initialization. All five explicit `init` commands succeeded
  with 26 transfers each.
- **Configuration.** `dump all confirm` and `verify` ran before the
  confirmed CONFIG write and later replay. All 23 register comparisons
  passed under their masks. CONFIG read `0x1481` against `0x3481` with
  mask `0xDFFF`. The mode, clock, routing, RCOUNT, SETTLECOUNT, FIN/FREF
  divider and OFFSET edits exercised staging. The channel 0–3 boundary
  values were discarded without applying them.
- **Invalid input.** Commands 142–176 included unconfirmed `resetreapply`
  and `mode single 4`. The owner counters stayed at zero between `xfer reset`
  and `xfer assert 0 0 0 0`. This reset changes the
  [platform baseline](https://github.com/janhavelka/LDC161x/blob/e4d043688fa758faff2e26655e88fe975aef4cae/examples/common/Ldc1614Cli.cpp#L4036-L4056)
  only. The [driver counters](https://github.com/janhavelka/LDC161x/blob/e4d043688fa758faff2e26655e88fe975aef4cae/src/LDC1614.cpp#L359-L390)
  reset at end/bind. The final `drv` value excludes earlier work and
  the separate discovery attempts.
- **Stress.** `stress` 100/100 (746 Hz), `stress_mix` 100/100,
  `stress_id` 100/100 (2,041 Hz), CLI `soak` 2/2 cycles in 2 s and
  `stress_busfreq` 100/100 with 400 kHz restored. The frequency test
  alternated 100/400 kHz. Its 101 latency samples included restoration
  and had a 16 ms maximum.

## What it shows and what it does not

The runner accepted no-sensor operation. The single CH0 read was
out of bounds. Each of the 202 CH0 selections in `stress`, `stress_mix`
and `soak` had an error and failed the bounds check. Self-test counted
37 passes and two skips, INTB observation and sensor quality.
The displayed rates describe command workloads. This run gives no
sensor accuracy, conversion timing or RESET_DEV qualification.
It describes library 3.1.0 on F1.

## Raw files

Use `git show 695b572:docs/reports/20260804/<filename>` for each file.
The sizes and SHA-256 digests below refer to the archived bytes.
The JSON at `9a86034` replaced the embedded transcript with a reference
to the separate serial file.

| File | Bytes | SHA-256 |
| --- | ---: | --- |
| `nonreset-exhaustive-post-rail-v2-e4d0436.json` | 120,081 | `3e1072692038388558df8502a51d3a338865a8ae86957e5a8f84fb352a86ddd2` |
| `nonreset-exhaustive-post-rail-v2-e4d0436.serial.txt` | 70,598 | `f28b766a10cc3409921859fd1f46afb89bbdac338a82d6ece2afef0226466a71` |
