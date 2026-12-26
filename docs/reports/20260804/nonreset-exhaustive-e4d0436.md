# Non-reset matrix after an MCU-only upload (`e4d0436`)

| Item | Value |
| --- | --- |
| Verdict | `FAIL` (stopped at the first failed command) |
| Run end (UTC) | 2026-08-04 13:44:30 |
| Firmware | `e4d0436`, clean, library 3.1.0, Arduino example `01_basic_bringup_cli` |
| Platform | ESP32-S2, pioarduino 55.03.311, arduino-esp32 3.3.11, ESP-IDF v5.5.5, `esp-idf-new-master` backend, 400 kHz, 50 ms transfer timeout |
| Fixture | [F1](../README.md#fixtures), COM8, LDC1614 at `0x2A` without sensors |
| Identity | No successful identity read. Both discovery addresses returned code 14, detail 259. |
| Runner | `tools/ldc1614_hil_runner.py`, host checkout `e4d0436` dirty. `--profile arduino --fixture no-sensor --skip-default-commands` with an explicit 187-command non-reset list (scope `custom_reduced`), stress count 100, command timeout 4 s |
| Commands | 11 passed (help, display settings, version, bus, diag and counters), `discover` failed, 175 not sent |
| Transfers | Before `discover`, one combined read attempted and failed. Discovery then reported two failed addresses. |
| Operator field | `OpenAI Codex` (tooling session) |

## Result

The [bench record](https://github.com/janhavelka/LDC161x/blob/d3b434a57a19354efb781340803e2061a5086fd8/docs/VALIDATION_STATUS.md#L94-L101)
places an MCU upload and reboot between successful reads and this
failure, with the LDC rail powered. After upload, `diag` reported
`applied=UNKNOWN` and `xfer stats` showed one failed combined read.
Command 12 produced these discovery results.

```text
discover address=0x2A strap=ADDR_GND manufacturer_id=unavailable device_id=unavailable match=0 variant=UNKNOWN code=14 detail=259
discover address=0x2B strap=ADDR_VDD manufacturer_id=unavailable device_id=unavailable match=0 variant=UNKNOWN code=14 detail=259
discover tested=2 responding=0 matched=0 mismatched=0 failed=2 variant=UNKNOWN code=9
```

The runner sent no further commands. The additional
`expect-invalid-input-state` and `expect-channel-count` failures reflect
missing state and configuration evidence after the early stop.

## What it shows and what it does not

A [prior run](https://github.com/janhavelka/LDC161x/blob/d3b434a57a19354efb781340803e2061a5086fd8/docs/reports/20260804/nonreset-exhaustive-5e3199e.serial.txt)
showed successful identity reads, then stopped on a runner parsing error
at `reg 0x7E`. After the reported rail cycle, an
[initial rerun](https://github.com/janhavelka/LDC161x/blob/d3b434a57a19354efb781340803e2061a5086fd8/docs/reports/20260804/nonreset-exhaustive-post-rail-e4d0436.serial.txt)
read identity successfully but stopped at the `job` output check. The
[repeated matrix](nonreset-exhaustive-post-rail-v2-e4d0436.md) passed.
These records bracket the observed failure. They cannot identify which
electrical phase failed, isolate the upload as the cause or establish that
a rail cycle was necessary. SDA, SCL, VDD, SD and ADDR were not captured.

## Raw files

Use `git show 695b572:docs/reports/20260804/<filename>` for each file.
The sizes and SHA-256 digests below refer to the archived bytes.
The JSON at `9a86034` replaced the embedded transcript with a reference
to the separate serial file.

| File | Bytes | SHA-256 |
| --- | ---: | --- |
| `nonreset-exhaustive-e4d0436.json` | 67,192 | `14ebc1d52e909867c1214d256a94f0ac7666fcc7fac85818e9a5ecc91c90ce2f` |
| `nonreset-exhaustive-e4d0436.serial.txt` | 15,277 | `ddfc8aa01e995c22354671064b1b6081e695db7ba0f65e339f0bcba470953d8a` |
