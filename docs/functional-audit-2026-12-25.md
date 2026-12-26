# LDC161x functional bug audit

The [25 December review](https://github.com/janhavelka/LDC161x/blob/4a86966177b8ea29a9efa0b8b38124122328a456/docs/functional-audit-2026-12-25.md)
of [`4ba038c`](https://github.com/janhavelka/LDC161x/commit/4ba038c389a64cb98ceb7a48be014632b926d10c)
identified **one open defect in both example CLIs**. A host retest on
26 December at [`3dc6dc0`](https://github.com/janhavelka/LDC161x/commit/3dc6dc03677747fafe1234c97772eac1f5d328ae)
reproduced it in the Arduino and native ESP-IDF implementations.

## Scope and evidence

The original review covered core configuration, mode masks, replay bounds,
deadlines, cancellation, acquisition status and quality, diagnostics, helper
arithmetic and CLI batch handling. It exercised the Arduino CLI on the host
and inspected the ESP-IDF path. The retest used g++ in C++17 mode, the
unchanged core and each CLI with the behavioral fake and configuration from
[the CLI tests](../test/test_cli.cpp). The two host runs produced identical
sample output. These checks cover the example display logic. They do not
establish a physical conversion error or exhaust all driver paths.

## 1. Cached measurements are recalculated using a later configuration

**Impact.** After a profile commit, `last` and `last 0` can display a different
frequency or range verdict for an old sample. The batch still shows its
original revision, raw count and quality. Until this is fixed, save the
original reading or acquire a new batch after applying the new profile.

Both [Arduino](../examples/common/Ldc161xCli.cpp#L3297-L3304) and
[ESP-IDF](../examples/esp_idf/basic/main/Ldc161xIdfCli.cpp#L3331-L3338)
cache the batch. The [Arduino commit](../examples/common/Ldc161xCli.cpp#L1479-L1492)
and [ESP-IDF commit](../examples/esp_idf/basic/main/Ldc161xIdfCli.cpp#L1513-L1526)
update the desired configuration. Both renderers use `_device.config()` for
frequency and bounds when printing the cache. See
[Arduino `printBatch`](../examples/common/Ldc161xCli.cpp#L1364-L1405) and
[ESP-IDF `printBatch`](../examples/esp_idf/basic/main/Ldc161xIdfCli.cpp#L1398-L1439).

### Reproduction

1. Start a fresh LDC1614 fixture per edit. Bind `fixtureConfig(&fixture)` with CH0,
   the 43 MHz internal reference, FIN and reference dividers of 2 and a
   100,000–5,000,000 Hz range. Run `init` and `wake`. Service each job to completion.
2. Inject `fixture.fake.injectConversion(0, 0x01234567U)`, run `read 0x01`
   and check `last`. Run `sleep`, stage one edit below and check `last 0`.
3. Run `profile commit confirm`, then `last` and `last 0` without a new read.
   The desired revision becomes 2. The cached revision stays 1, raw data
   stays `0x1234567` and quality stays `FRESH`. Neither display command
   calls the transport.

| Profile state | Displayed frequency (Hz) | Range |
| --- | ---: | --- |
| Original or staged only | 3057777.691633 | `PASS` |
| Committed `findiv 0 3` | 4586666.537449 | `PASS` |
| Committed `findiv 0 4` | 6115555.383265 | `OUT_OF_RANGE` |
| Committed `sensorbounds 0 100000 3000000` | 3057777.691633 | `OUT_OF_RANGE` |

The divider of 3 changes frequency alone. The bounds-only edit isolates the
verdict change without changing frequency.

**Proposed fix and regression coverage.** Cache the original derived values
or the inputs needed to compute them. If that context is missing, mark the
affected fields unavailable. On both CLIs, exercise both display commands
before and after each commit. Assert stable raw data, quality and revision,
and historical or unavailable derived values. Check that the next acquisition
after replay uses the new configuration.
