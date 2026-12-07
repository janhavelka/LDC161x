# LDC161x follow-up implementation sequence

Prepared: 2026-12-05. **Status: 01-03 DONE.** These files
are executable engineering instructions. The status table records each
resolution and its separate software and hardware evidence.

They covered the findings left open by the 2026-12-04 datasheet and bench
review of an LDC1612 on a Likal_coils sensor head (ESP32-S3, COM18); all three
are now resolved. That review had already fixed the simple findings on `main`:

- `58e72ee`: `samplerate` in both CLIs accepts a sample whose pending newer
  conversion bit is set (then named overrun, now CLI `newer_pending` and API
  `newerConversionPending`); public header and integration docs state what a
  STATUS read and sleep actually clear.
- `96399d8`: the shared ESP32 transport corrects the ESP32-S3 SDA hold and SCL
  low time so the bus runs at 400 kHz
  ([procedure](../IDF_PORT.md#i2c-procedure-for-the-ldc1612ldc1614-on-esp-idf)).
- `7cc8b84`: the HIL runner reports a pending newer conversion instead of
  failing on it.

## Repository and baseline

- Repository: `C:\Users\Honza\Documents\Projects\LDC1614`, remote
  `https://github.com/janhavelka/LDC161x`, branch `main`.
- Preparation baseline: `main` at `7cc8b84`, synchronized with `origin/main`.
  CI passed all seven jobs on that commit.
- Bench firmware at preparation: `esp32s3_likal_head` built from `96399d8`;
  HIL runner PASS 82/82 at 400 kHz.

At execution, read the whole of `AGENTS.md`, `.github/workflows/ci.yml`, this
index, the selected prompt and the owning sources. Fetch, check `main` against
upstream and continue from the actual latest commit, recording its SHA. The
SHAs above are evidence, not an instruction to reset. Keep unrelated changes;
the lead owns Git mutations when subagents are used.

## Coverage and execution order

| Order | Finding | Requested work | Depends on | Status |
| --- | --- | --- | --- | --- |
| [01](01_wake_freshness.md) | After `wake()`, the first acquisition can mark sleep-cleared zero DATA as FRESH because `UNREADCONVx` survives sleep. | Never report FRESH unless a conversion completed after wake; make the test model match the hardware. | None | DONE in `dded2b3`: `startWake()` job drains stale flags while asleep. Software: 64/64 native tests, runner 87 tests, CI 7/7 on `c52444c`. Hardware (COM3 LDC1612, 2026-12-05): flags survive sleep (`0x000C`), drained to `0x0000` before wake, first read after wake `fresh=0x00`, 0.11 s later `fresh=0x03 valid=0x03`; HIL PASS 82/82 on clean `c52444c`. |
| [02](02_pending_conversion_naming.md) | `SampleQualityFlag::DATA_LOST` and `overrunChannels` name a pending newer conversion as data loss. | Rename to what the bit means in the unreleased 4.0.0, with no deprecated aliases. | 01 | DONE in `776a20c`: `NEWER_CONVERSION_PENDING`, `newerConversionPending`, CLI key `newer_pending=`. Software: 64/64 native tests, runner 87 tests, CI 7/7 on `776a20c`. Hardware (COM3): clean `776a20c` firmware prints the new keys. HIL gate PASS 84/84, then 12 h sensor soak PASS (2026-12-05 to 2026-12-06): 10,346 cycles, 51,730 commands, 103,460 accepted CH0 samples, 10,346 register verifies, 2,849,714 I2C transfers, 0 failures, 0 resets, worst latency 0.11 s ([report](../reports/20261205/sensor-soak-12h-776a20c-com3.md)). Raw files outside the repository: `C:\esp\build\hil\ldc161x-776a20c\soak12h-b.*`. An earlier run at a 1 s cycle delay hit the runner's 128 MiB transcript limit after 4 h with no device failure. |
| [03](03_boot_init_console_timeout.md) | Boot-time `init` in the Arduino example timed out on ESP32-S3 when no host had the USB console open. | Make the boot `init` independent of console blocking without losing logged output. | None | DONE in `c52444c`, note corrected in `9ac4eff`: 4096-byte HWCDC TX buffer. Hardware (COM3): before, no-host boot `init` TIMED_OUT at 4138 ms after 1 transfer (2 runs); after, SUCCESS at 140 ms with 15/15 transfers (2 runs). A host opening the port 8 s after boot receives no boot output. HIL PASS 82/82 on clean `c52444c`. ESP-IDF console unchanged (does not block). |

Run 01 before 02, because both change the acquisition quality evidence and its
tests. Prompt 03 is independent and only touches the examples.

## Verified facts shared by all prompts

Datasheet: TI SNOSCY9A, [local copy](../reference/LDC1614_datasheet.pdf), with
extracts in `docs/reference/extracted-md/`.

- A STATUS read clears the error bits, ERR_CHAN and DRDY and de-asserts INTB
  (pp. 27, 47). It does not clear `UNREADCONVx`. Bench: two back-to-back
  STATUS reads returned `0x404C` then `0x000C`. The older application note
  SNOA959 says the opposite; the datasheet and the bench agree.
- Only a `DATAx_MSB` read clears `UNREADCONVx`, and it latches the matching
  LSB, so MSB-then-LSB is coherent (pp. 47-48).
- Sleep clears the DATA registers and pending interrupts (p. 47). The
  datasheet does not say sleep clears `UNREADCONVx`. On the bench a flag set
  before sleep was still set after wake. The first acquisition after `wake`
  then reported the channel FRESH with raw DATA 0, decoded as UNDER_RANGE, so
  the sample was not VALID but was misclassified as fresh. p. 47 also says the
  first STATUS read after starting conversions should follow INTB assertion.
- The pending-conversion mask (then `overrunChannels`, now
  `newerConversionPending`) and quality bit `0x80` (now
  `NEWER_CONVERSION_PENDING`) are set when STATUS-after shows
  `UNREADCONVx` for a channel the job just read. A newer conversion completed
  after the coherent MSB read; nothing was lost. An unread conversion that was
  overwritten before the read cannot be detected from this bit.

## Bench fixture rules

Use only when the prompt asks for a bench step and the fixture is available.

- Use the board and port the operator names at execution. The bench boards
  are two ESP32-S3 boards of the same design with a Likal_coils head, on COM3
  and COM18 (fixture F2 in the [report index](../reports/README.md#fixtures)).
  The preparation board was on COM18; prompts 01-03 were verified on COM3.
  COM13 and COM15 are other Espressif boards; do not touch them.
- The rules below describe those boards. Confirm them for the board actually
  used.
- The board enters ROM download mode on a USB reset. Flash with
  `esptool.py --chip esp32s3 --port <port> -b 921600 --after watchdog_reset
  write_flash -z 0x0 <firmware.factory.bin>` and open the port with DTR=0 and
  RTS=0.
- Build with `.\scripts\pio.cmd run -e esp32s3_likal_head`: LDC1612 at `0x2A`,
  CH0 main coil, CH1 reference coil, 24 MHz oscillator on CLKIN, INTB not
  connected, SD held low.
- Do not write to the EEPROM at `0x54`. Do not use the I2C general-call reset.
- Run the HIL runner only on clean committed firmware; it rejects a dirty
  build at `version`.

## Implementation rules

Recheck each finding against the execution baseline before editing, and state
the current and the intended observable behavior. Extend the existing owners
(job engine, acquisition builder, fake device, CLI sessions) instead of adding
layers. Keep the cooperative contract from `AGENTS.md`: zero-I2C `bind()`,
budgeted `poll()`, bus-silent cancel, one callback per budget unit, no hidden
waits, retries or allocation. Tests assert public behavior and wire images,
not copies of the implementation. Register every new native test.

## Verification and CI closeout

From the repository root on Windows:

```powershell
python tools/check_core_timing_guard.py
.\scripts\pio.cmd test -e native
python tools/check_cli_contract.py
python tools/check_idf_example_contract.py
python tools/check_readiness_claims.py
python tools/check_repository_hygiene.py
python tools/test_ldc161x_hil_runner.py
python scripts/generate_version.py check
python tools/check_clean_consumer_compile.py
.\scripts\pio.cmd run -e esp32s3dev -e esp32s2dev -e esp32s3_likal_head
git diff --check
```

CI also builds `examples/esp_idf/basic` for ESP32-S2 and ESP32-S3; see the
[local build notes](../IDF_PORT.md#building-the-native-example) (the checkout
directory must be named `LDC161x`). Prompts 01 and 02 change public behavior:
push the finished work and confirm all seven jobs of the CI run for the exact
final commit (`gh run list --commit <sha>`, `gh run view <id>`). Do not change
workflow triggers. Update `CHANGELOG.md` `[Unreleased]`, the public Doxygen
comments, and this table's status with the resolution SHA, the tests and any
hardware evidence. Report hardware NOT RUN unless there are real logs from
matching firmware.

`library.json` exports an allowlist that does not include `docs/prompts`,
`idf_component.yml` excludes it, and the Doxyfile does not list it. These files
stay repository-only.
