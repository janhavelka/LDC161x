# Default no-sensor matrix, RESET_DEV failure (`5e3199e`)

| Item | Value |
| --- | --- |
| Verdict | `FAIL` (stopped at the first failed command) |
| Run end (UTC) | 2026-08-04 12:09:42 |
| Firmware | `5e3199e`, clean, library 3.1.0, Arduino example `01_basic_bringup_cli` |
| Platform | ESP32-S2, pioarduino 55.03.311, arduino-esp32 3.3.11, ESP-IDF v5.5.5, `esp-idf-new-master` backend, 400 kHz, 50 ms transfer timeout |
| Fixture | F1: COM8, LDC1614 at `0x2A`, no coils ([fixtures](../README.md#fixtures)) |
| Identity | `discover`: MANUFACTURER_ID `0x5449`, DEVICE_ID `0x3055` at `0x2A`; NACK at `0x2B` (no device there) |
| Runner | `tools/ldc1614_hil_runner.py` (now `ldc161x_hil_runner.py`), host checkout `5e3199e` dirty; `--profile arduino --fixture no-sensor`, default scope, 191 commands, stress count 100, command timeout 60 s, DTR on, RTS off |
| Commands | 14 passed, 1 failed, 176 not sent |
| Transfers | Boot init 26/26, `init` 26/26, `apply` 24/24, then the failing job (2 of 27) |
| Operator field | `Codex` (tooling session, not the person at the fixture) |

## Result

`discover`, `init` and `apply` passed. The next command, `resetreapply
confirm`, wrote RESET_DEV and then failed the MANUFACTURER_ID combined read:

```text
kind=RESET_AND_REAPPLY outcome=FAILED effects_names=PARTIAL_WRITE phase=VERIFY_MANUFACTURER reg=0x7E transfers=2 maximum=27 code=14 detail=259
```

`code=14` is `I2C_ERROR`; raw detail `259` is `ESP_ERR_INVALID_STATE`, which
ESP-IDF 5.5.5 also returns for an ordinary NACK. The fault record kept the
partial-write provenance. The runner sent nothing after the failure.

## What it shows and what it does not

- Shows: on this ESP32-S2/LDC1614 no-sensor fixture, the first combined read
  after a software reset failed, and the driver reported the failed phase,
  register and partial write.
- Does not show: the electrical cause (no logic-analyzer capture), whether the
  device recovers without a rail cycle, or anything about sensor data. It is
  the only default-scope no-sensor run kept; no later run repeated RESET_DEV on
  this fixture.

## Raw files

Removed from the tree after `695b572`. Recover with
`git show 695b572:docs/reports/20260804/comprehensive-no-sensor-5e3199e.json`
(71,848 bytes) and `...serial.txt` (16,886 bytes, SHA-256
`dad0953f871fb86dfbc811bb6e343eec2141d3eac82de9aec3331d41af7925f7`). The
transcript was added in `e4d0436`; the JSON was last rewritten in `9a86034`.
