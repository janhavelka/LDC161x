# Direct identity read after a rail cycle (diagnostic)

| Item | Value |
| --- | --- |
| Verdict | Diagnostic `FAIL`. No target build identification. |
| Run end (UTC) | 2026-08-04 12:03:57 |
| Firmware | Temporary direct reader. The target reported neither a Git revision nor a source status. |
| Platform | ESP32-S2 on COM8 per fixture record. The runner expected ESP-IDF 5.5.5. Runtime versions were unavailable. |
| Fixture | [F1](../README.md#fixtures), LDC1614 at `0x2A` without sensors. The bench record describes a 10 s power interruption to both rails. |
| Identity | MANUFACTURER_ID `0x5449`, twice |
| Runner | `tools/ldc1614_hil_runner.py`, host checkout `4efeb5e` dirty, `custom_reduced`, 10 s command timeout |
| Commands | `transient_direct` passed the runner command check. Four separate checks lacked evidence for the configured address, channel count, clean firmware revision and runtime stack. |
| Operator field | `Codex` (tooling session) |

## Result

```text
TRANSIENT startup_direct_identity setup_code=0 bus_free=1 address_write_ack=1 register_ack=1 address_read_ack=1 manufacturer_id=0x5449
TRANSIENT direct_identity setup_code=0 bus_free=1 address_write_ack=1 register_ack=1 address_read_ack=1 manufacturer_id=0x5449 close_code=0 reopen_code=0 bind_code=0
```

The startup and command reads both reported all three ACKs and
MANUFACTURER_ID `0x5449`. Neither read supplies a DEVICE_ID or a
firmware revision.

## What it shows and what it does not

The [earlier diagnostic](transient-direct-identity-discriminator.md) reported
no read-address ACK. The [August account](https://github.com/janhavelka/LDC161x/blob/d3b434a57a19354efb781340803e2061a5086fd8/docs/VALIDATION_STATUS.md#L65-L74)
also records a change to preload the output latch in the temporary reader.
The observations show successful reads after the power cycle. They cannot
isolate the effect of cycling the rails or establish a cause for the
earlier failure. This was a diagnostic run only.

## Raw files

Use `git show 695b572:docs/reports/20260804/<filename>` for each file.
The sizes and SHA-256 digests below refer to the archived bytes.
The JSON at `9a86034` replaced the embedded transcript with a reference
to the separate serial file.

| File | Bytes | SHA-256 |
| --- | ---: | --- |
| `cold-start-direct-discriminator.json` | 5,310 | `2f691ec388a724a198fa19a9b20c5355ae6c5927bd07d80713d9463f7e2c5195` |
| `cold-start-direct-discriminator.serial.txt` | 421 | `d27579c4a55d31fbd93618e6fc07886b7789e07e3bfe08145590e4dac01438c7` |
