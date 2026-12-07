# Non-reset matrix after an MCU-only upload (`e4d0436`)

| Item | Value |
| --- | --- |
| Verdict | `FAIL` (stopped at the first failed command) |
| Run end (UTC) | 2026-08-04 13:44:30 |
| Firmware | `e4d0436`, clean, library 3.1.0, Arduino example `01_basic_bringup_cli` |
| Platform | ESP32-S2, pioarduino 55.03.311, arduino-esp32 3.3.11, ESP-IDF v5.5.5, `esp-idf-new-master` backend, 400 kHz, 50 ms transfer timeout |
| Fixture | F1: COM8, LDC1614 at `0x2A`, no coils ([fixtures](../README.md#fixtures)) |
| Identity | Not obtained: no combined read succeeded |
| Runner | `tools/ldc1614_hil_runner.py`, host checkout `e4d0436` dirty; `--profile arduino --fixture no-sensor --skip-default-commands` with an explicit 187-command non-reset list (scope `custom_reduced`), stress count 100, command timeout 4 s |
| Commands | 11 passed (help, version, bus, diag and counters), `discover` failed, 175 not sent |
| Transfers | 1 attempt, 1 failure before `discover` (the boot init's first combined read) |
| Operator field | `OpenAI Codex` (tooling session) |

## Result

The new firmware was flashed while the LDC1614 stayed powered. After the
upload/reboot, the boot initialization's first combined read failed
(`last_code=14`), and `discover` failed at both addresses:

```text
discover address=0x2A ... manufacturer_id=unavailable ... code=14 detail=259
discover tested=2 responding=0 matched=0 failed=2 code=9
```

The LDC had answered before the upload. A full rail cycle restored reads; the
run after it is [`nonreset-exhaustive-post-rail-v2-e4d0436`](nonreset-exhaustive-post-rail-v2-e4d0436.md).

## What it shows and what it does not

- Shows: on this fixture, an ESP32-S2 upload/reboot with the LDC rail powered
  left the LDC refusing combined reads until a rail cycle.
- Does not show: the electrical edge or cause (SDA/SCL/VDD/SD/ADDR were not
  captured), or how often it recurs.

## Raw files

Removed from the tree after `695b572`. Recover with
`git show 695b572:docs/reports/20260804/nonreset-exhaustive-e4d0436.json`
(67,192 bytes) and `...serial.txt` (15,277 bytes, SHA-256
`ddfc8aa01e995c22354671064b1b6081e695db7ba0f65e339f0bcba470953d8a`). Both were
added in `d3b434a`; the JSON was last rewritten in `9a86034`.
