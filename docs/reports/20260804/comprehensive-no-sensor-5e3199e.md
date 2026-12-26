# Default no-sensor matrix, RESET_DEV failure (`5e3199e`)

| Item | Value |
| --- | --- |
| Verdict | `FAIL` (stopped at the first failed command) |
| Run end (UTC) | 2026-08-04 12:09:42 |
| Firmware | `5e3199e`, clean, library 3.1.0, Arduino example `01_basic_bringup_cli` |
| Platform | ESP32-S2, pioarduino 55.03.311, arduino-esp32 3.3.11, ESP-IDF v5.5.5, `esp-idf-new-master` backend, 400 kHz, 50 ms transfer timeout |
| Fixture | [F1](../README.md#fixtures), COM8, LDC1614 at `0x2A` without sensors |
| Identity | `discover` returned MANUFACTURER_ID `0x5449` and DEVICE_ID `0x3055` at `0x2A`. The attempt at `0x2B` returned code 14, detail 259. |
| Runner | `tools/ldc1614_hil_runner.py` (now `ldc161x_hil_runner.py`), host checkout `5e3199e` dirty. `--profile arduino --fixture no-sensor`, default scope, 191 commands, stress count 100, command timeout 60 s, DTR on, RTS off |
| Commands | 14 passed, 1 failed, 176 not sent |
| Transfers | Before discovery, 24 writes and 2 combined reads succeeded. Explicit `init` used 26/26 and `apply` used 24/24. The reset job stopped at transfer 2 of 27. |
| Operator field | `Codex` (tooling session, not the person at the fixture) |

## Result

`discover`, `init` and `apply` passed. Command 15,
`resetreapply confirm`, advanced past the RESET_DEV write. The next combined read
failed. The operation result included these fields.

```text
Operation result: operation=4 kind=RESET_AND_REAPPLY outcome=FAILED effects=0x02 effects_names=PARTIAL_WRITE revision=1 completed_ms=72338 phase=VERIFY_MANUFACTURER reg=0x7E channel=255 transfers=2 maximum=27 code=14 detail=259 msg=I2C write-read failed
```

The [transaction adapter](https://github.com/janhavelka/LDC161x/blob/5e3199eac9dce5700e30d04fbc02888009d12871/examples/esp32/I2cMasterTransport.cpp#L47-L60)
maps `ESP_ERR_INVALID_STATE` (259) to `I2C_ERROR` (14).
The status cannot distinguish an address NACK, a data NACK or a
controller condition. The fault record retained `PARTIAL_WRITE` and
the [reset failure path](https://github.com/janhavelka/LDC161x/blob/5e3199eac9dce5700e30d04fbc02888009d12871/src/LDC1614.cpp#L679-L689)
sets applied state to `DIRTY`.

The runner stopped sending commands. Its extra `expect-invalid-input-state`
and `expect-channel-count` failures reflect absent evidence from the
unrun checks. They do not establish another device failure.

## What it shows and what it does not

The first MANUFACTURER_ID read following the reported reset write
failed on this fixture. The log cannot establish whether the chip
completed the reset, the failing electrical phase or what caused it.
No waveform capture or sensor data is available. The retained
[non-reset matrix](nonreset-exhaustive-post-rail-v2-e4d0436.md)
and [soak](one-hour-nonreset-e4d0436.md) excluded RESET_DEV.

## Raw files

Use `git show 695b572:docs/reports/20260804/<filename>` for each file.
The sizes and SHA-256 digests below refer to the archived bytes.
The JSON at `9a86034` replaced the embedded transcript with a reference
to the separate serial file.

| File | Bytes | SHA-256 |
| --- | ---: | --- |
| `comprehensive-no-sensor-5e3199e.json` | 71,848 | `d1dbccc834a55ccb47e83154caf305a30898e5a8cf7bd0a4556ccfc133463c9e` |
| `comprehensive-no-sensor-5e3199e.serial.txt` | 16,886 | `dad0953f871fb86dfbc811bb6e343eec2141d3eac82de9aec3331d41af7925f7` |
