# Direct identity read after a rail cycle (diagnostic)

| Item | Value |
| --- | --- |
| Verdict | Diagnostic `FAIL` by runner rules; not acceptance evidence |
| Run end (UTC) | 2026-08-04 12:03:57 |
| Firmware | Temporary instrumentation built from a dirty `4efeb5e` tree; the target did not report a Git revision |
| Platform | ESP32-S2, pioarduino 55.03.311 / ESP-IDF 5.5.5 (expected; not reported by this build) |
| Fixture | F1: COM8, LDC1614 at `0x2A`, no coils, after both rails were removed for 10 s ([fixtures](../README.md#fixtures)) |
| Identity | MANUFACTURER_ID `0x5449`, twice |
| Runner | `tools/ldc1614_hil_runner.py`, host checkout `4efeb5e` dirty; one custom command `transient_direct` |
| Commands | 1 command passed; identity, address, channel-count and runtime checks failed because the build reports none of them |
| Operator field | `Codex` (tooling session) |

## Result

```text
TRANSIENT startup_direct_identity setup_code=0 bus_free=1 address_write_ack=1 register_ack=1 address_read_ack=1 manufacturer_id=0x5449
TRANSIENT direct_identity setup_code=0 bus_free=1 address_write_ack=1 register_ack=1 address_read_ack=1 manufacturer_id=0x5449
```

After the rail cycle every phase was acknowledged, including the
repeated-start read address that failed in
[`transient-direct-identity-discriminator`](transient-direct-identity-discriminator.md).

## What it shows and what it does not

- Shows that a full rail cycle cleared the failed-read state on this fixture.
- Does not show the cause of the state, and the dirty build cannot support an
  acceptance claim.

## Raw files

Removed from the tree after `695b572`. Recover with
`git show 695b572:docs/reports/20260804/cold-start-direct-discriminator.json`
(5,310 bytes) and `...serial.txt` (421 bytes, SHA-256
`d27579c4a55d31fbd93618e6fc07886b7789e07e3bfe08145590e4dac01438c7`). Both were
added in `5e3199e`; the JSON was last rewritten in `9a86034`.
