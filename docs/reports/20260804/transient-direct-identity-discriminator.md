# Direct identity read in the failed-read state (diagnostic)

| Item | Value |
| --- | --- |
| Verdict | Diagnostic `FAIL`; not acceptance evidence |
| Run end (UTC) | 2026-08-04 11:15:04 |
| Firmware | Temporary instrumentation built from a dirty `4efeb5e` tree; the target did not report a Git revision |
| Platform | ESP32-S2, pioarduino 55.03.311 / ESP-IDF 5.5.5 (expected; not reported by this build) |
| Fixture | F1: COM8, LDC1614 at `0x2A`, no coils, in the persistent failed-read state ([fixtures](../README.md#fixtures)) |
| Runner | `tools/ldc1614_hil_runner.py`, host checkout `4efeb5e` dirty; one custom command `transient_direct` |
| Commands | 1 command; identity, address, channel-count and runtime checks failed because the build reports none of them |
| Operator field | `Codex` (tooling session) |

## Result

The instrumentation drove one MANUFACTURER_ID read with direct open-drain
control:

```text
TRANSIENT direct_identity bus_free=1 address_write_ack=1 register_ack=1 address_read_ack=0 manufacturer_id=0x0000
```

Both lines were idle high. The write address and the register pointer were
acknowledged; the repeated-start read address was not.

## What it shows and what it does not

- Shows where the transaction stops in the failed-read state: at the
  repeated-start read address, not at the write address.
- Does not show the cause of the state. The build is dirty and lacks release
  identity, so it cannot support any acceptance claim. The rail-cycled
  counterpart is [`cold-start-direct-discriminator`](cold-start-direct-discriminator.md).

## Raw files

Removed from the tree after `695b572`. Recover with
`git show 695b572:docs/reports/20260804/transient-direct-identity-discriminator.json`
(5,117 bytes) and `...serial.txt` (260 bytes, SHA-256
`5a077407dcea18561204b5670d12b3749eccdee693ff3649fc1a4680d5f67672`). Both were
added in `5e3199e`; the JSON was last rewritten in `9a86034`.
