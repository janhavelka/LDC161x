# Direct identity read in the failed-read state (diagnostic)

| Item | Value |
| --- | --- |
| Verdict | Diagnostic `FAIL`. No target build identification. |
| Run end (UTC) | 2026-08-04 11:15:04 |
| Firmware | Temporary direct reader. The target reported neither a Git revision nor a source status. |
| Platform | ESP32-S2 on COM8 per fixture record. The runner expected ESP-IDF 5.5.5. Runtime versions were unavailable. |
| Fixture | [F1](../README.md#fixtures), LDC1614 at `0x2A` without sensors. |
| Runner | `tools/ldc1614_hil_runner.py`, host checkout `4efeb5e` dirty, `custom_reduced`, 10 s command timeout |
| Commands | `transient_direct` passed the runner command check. Four separate checks lacked evidence for the configured address, channel count, clean firmware revision and runtime stack. |
| Operator field | `Codex` (tooling session) |

## Result

```text
TRANSIENT direct_identity bus_free=1 address_write_ack=1 register_ack=1 address_read_ack=0 manufacturer_id=0x0000 close_code=0 reopen_code=0 bind_code=0
```

The direct reader reported a free bus and ACKs on the write address and
register pointer. It saw no ACK on the repeated-start read address.
`0x0000` therefore supplies no valid manufacturer ID. The runner accepted
the successful `end` status in the output despite the missing read ACK.

## What it shows and what it does not

The [August account](https://github.com/janhavelka/LDC161x/blob/d3b434a57a19354efb781340803e2061a5086fd8/docs/VALIDATION_STATUS.md#L65-L74)
identifies this as a direct open-drain read of `0x7E` at `0x2A`.
A [separate five-command transcript](https://github.com/janhavelka/LDC161x/blob/d3b434a57a19354efb781340803e2061a5086fd8/docs/reports/20260804/transient-direct-identity-5x.serial.txt)
records the same ACK pattern on each try. These are software observations
without an independent wire capture. The
[post-cycle diagnostic](cold-start-direct-discriminator.md) used revised
instrumentation. The cause remains unknown.

## Raw files

Use `git show 695b572:docs/reports/20260804/<filename>` for each file.
The sizes and SHA-256 digests below refer to the archived bytes.
The JSON at `9a86034` replaced the embedded transcript with a reference
to the separate serial file.

| File | Bytes | SHA-256 |
| --- | ---: | --- |
| `transient-direct-identity-discriminator.json` | 5,117 | `eeb1eb2d21816e6b36a3b1d5344c5ca0239e29e851bf1b1797bfda4fecf3f31d` |
| `transient-direct-identity-discriminator.serial.txt` | 260 | `5a077407dcea18561204b5670d12b3749eccdee693ff3649fc1a4680d5f67672` |
