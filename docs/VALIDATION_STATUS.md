# LDC161x findings and validation status

## Open items

The [finding-by-finding review](https://github.com/janhavelka/LDC161x/blob/main/docs/FINDING_REVIEW.md)
explains which earlier claims were fixed, narrowed or rejected. The
[cached sample display](#cached-sample-display) defect is fixed in both
examples. R1 and R2 require separate hardware evidence.

| Item | Status | Next step |
| --- | --- | --- |
| [R2, F1 combined reads](#f1-combined-read-failures) | Two historical failures with unresolved causes | Repeat both sequences on current firmware with bus and rail captures. |
| [R1, product qualification](#hardware-evidence-still-required) | Open for the deployment board and image | Run the [HIL procedure](HIL_VALIDATION.md) with the actual sensors, wiring and backend. |

The [bench evidence](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/README.md) groups all 20 dated records by test.
See [hardware coverage](#reported-hardware-evidence) for the limits of
those results and [software checks](#required-software-checks) for the host
and build procedures.

<a name="f1-combined-read-failures"></a>

### F1 combined-read failures

The [F1 records](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/README.md#f1-reset-and-non-reset-checks) document two
sequences on an ESP32-S2 with an LDC1614 and no sensors, using library
3.1.0 at `0x2A`.

- **After RESET_DEV.** On `5e3199e` the reset write returned success. The
  following MANUFACTURER_ID read failed at `VERIFY_MANUFACTURER` with
  code 14, detail 259 and `PARTIAL_WRITE`.
- **After an MCU upload.** On `e4d0436` combined reads failed while the
  LDC was reportedly powered. A later run after a reported rail cycle
  succeeded. The separate direct-reader tests changed both the power
  conditions and the instrumentation, so they cannot isolate a cause.

The [SDK error mapping](IDF_PORT.md) cannot identify the failing ACK phase
or electrical cause from detail 259 alone. F2 passed separate reset/replay
tests on different hardware. For R2, capture SDA, SCL, VDD and SD across
each event, check the wiring and distinguish controller state from device
state. Demonstrate bounded recovery through identity, replay and readback.
If a software defect is confirmed, add a native regression test, fix it
and repeat the physical test.

<a name="cached-sample-display"></a>

## Cached sample display

**Fixed in both example CLIs.** Each complete acquisition now retains the
checked frequency and inclusive bounds verdict per selected channel.
`last`, `last <channel>` and any `result` containing that batch show the
same values without I2C. A later job replaces `result`. Only a new
complete acquisition replaces `last`, including a stale or faulty batch.
`end` clears both caches. If the acquisition profile is already unavailable
at capture, the row reports `unavailable`, `UNKNOWN` and the error code.

### Reproduction

The following low-severity behavior was reproduced **before the fix**.
Both [Arduino](https://github.com/janhavelka/LDC161x/blob/25ee45751070c3b50281a925aad5df8160663613/examples/common/Ldc161xCli.cpp#L3297-L3304) and
[ESP-IDF](https://github.com/janhavelka/LDC161x/blob/25ee45751070c3b50281a925aad5df8160663613/examples/esp_idf/basic/main/Ldc161xIdfCli.cpp#L3331-L3338)
cached the batch. The [Arduino commit](https://github.com/janhavelka/LDC161x/blob/25ee45751070c3b50281a925aad5df8160663613/examples/common/Ldc161xCli.cpp#L1479-L1492)
and [ESP-IDF commit](https://github.com/janhavelka/LDC161x/blob/25ee45751070c3b50281a925aad5df8160663613/examples/esp_idf/basic/main/Ldc161xIdfCli.cpp#L1513-L1526)
updated the desired configuration. Both renderers used `_device.config()` for
frequency and bounds when printing the cache. See
[Arduino `printBatch`](https://github.com/janhavelka/LDC161x/blob/25ee45751070c3b50281a925aad5df8160663613/examples/common/Ldc161xCli.cpp#L1364-L1405) and
[ESP-IDF `printBatch`](https://github.com/janhavelka/LDC161x/blob/25ee45751070c3b50281a925aad5df8160663613/examples/esp_idf/basic/main/Ldc161xIdfCli.cpp#L1398-L1439).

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

### Audit scope

The [25 December 2026 review](https://github.com/janhavelka/LDC161x/blob/4a86966177b8ea29a9efa0b8b38124122328a456/docs/functional-audit-2026-12-25.md)
of [`4ba038c`](https://github.com/janhavelka/LDC161x/commit/4ba038c389a64cb98ceb7a48be014632b926d10c)
identified **one open defect in both example CLIs**. A host retest on
26 December at [`3dc6dc0`](https://github.com/janhavelka/LDC161x/commit/3dc6dc03677747fafe1234c97772eac1f5d328ae)
reproduced it in the Arduino and native ESP-IDF implementations.

The original review covered core configuration, mode masks, replay bounds,
deadlines, cancellation, acquisition status and quality, diagnostics, helper
arithmetic and CLI batch handling. It exercised the Arduino CLI on the host
and inspected the ESP-IDF path. The retest used g++ in C++17 mode, the
unchanged core and each CLI with the behavioral fake and configuration from
[the CLI tests](https://github.com/janhavelka/LDC161x/blob/25ee45751070c3b50281a925aad5df8160663613/test/test_cli.cpp). The two host runs produced identical
sample output. These checks cover the example display logic. They do not
establish a physical conversion error or exhaust all driver paths.

On 28 December, a C++17 host retest at `0a06ca5` reproduced every row
above in both CLIs with both display commands. After replay and a new
acquisition of the same injected count, both displays correctly showed
revision 2 and its derived values.

### Regression results

At `2d7d349`, `last`, `last 0` and `result` reproduced the table above.
After the fix, `last` kept the revision-1 reading at `3057777.691633` Hz and
`PASS` through staging, discard, commit, apply and wake. The edited values
appeared on the next revision-2 read. An LDC1612 watch followed by
`mode single 0` and commit kept CH1 at `2687500.000000` Hz and `PASS`.
The original CLI printed `unavailable` and code 3 for CH1.

The Unity fixture in `test/test_cli.cpp` ran separately against each CLI
on Windows with MinGW g++ 15.2.0. Six of 27 CLI tests failed against the
original sources. All 27 passed on each corrected implementation. Both
classes grew from 1160 to 1264 bytes on this host ABI (2048-byte limit).
These are host results only.

For this check, temporary copies of `test_cli.cpp` supplied empty
`setUp` and `tearDown` functions and a Unity main calling
`registerLdc161xCliTests()` between `UNITY_BEGIN()` and `UNITY_END()`.
The IDF copy substituted the IDF header, namespace `ldc161x_idf_cli`
and class `Ldc161xIdfCli`. Each main also printed the class size.
The two compilations used the following inputs, with fixed build date
and time definitions for the version test.

```text
g++ -std=c++17 -I. -Iinclude -I.pio/libdeps/native/Unity/src -DLDC161X_BUILD_DATE='"2026-12-28"' -DLDC161X_BUILD_TIME='"12:00:00"' arduino.cpp examples/common/Ldc161xCli.cpp src/LDC161x.cpp .pio/libdeps/native/Unity/src/unity.c -o arduino.exe
g++ -std=c++17 -I. -Iinclude -I.pio/libdeps/native/Unity/src -DLDC161X_BUILD_DATE='"2026-12-28"' -DLDC161X_BUILD_TIME='"12:00:00"' idf.cpp examples/esp_idf/basic/main/Ldc161xIdfCli.cpp src/LDC161x.cpp .pio/libdeps/native/Unity/src/unity.c -o idf.exe
```

<a name="reported-hardware-evidence"></a>

## Reported hardware evidence

The 26 December 2026 review checked all six August JSON and transcript
pairs in Git history. For the 14 reports from December, only the summaries,
source, runner plans and internal totals were available. The [archive
inventory](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/README.md#archive-inventory) records which files have checksums.

| Fixture and test | Result and boundary |
| --- | --- |
| [F1, ESP32-S2 and LDC1614](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/README.md#f1-reset-and-non-reset-checks) | After a rail cycle, `e4d0436` passed the reduced 187-command matrix and a 2,926-cycle non-reset soak. Neither exercised RESET_DEV or populated sensors. |
| [F2, ESP32-S3 and LDC1612](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/README.md#early-sensor-gates) | The two-coil profile at `0x2A` was tested on COM3 and COM18. The [wake comparison](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/README.md#wake-sequences) supports a paired drain. It does not establish an internal cause for zero low words. |
| F2 [gates](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/README.md#extended-gates-and-lifecycle) and [channel rejection](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/README.md#channel-rejection) | `02dfa88` passed the final sensor and lifecycle gates on native ESP-IDF 6.0.2 (COM3) and Arduino (COM18). The channel script reported 2,200 selected rejections with no counted transfers. |
| F2 [two-channel soaks](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/README.md#two-channel-soaks) | `02dfa88` completed 218 cycles with 62,700 fresh, valid paced batches and no reported transport failures in 2,995,034 attempts. Unpaced stress included invalid readings. |
| F2 [MCU resets](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/README.md#mcu-resets) | Of 80 `ef98803` boot attempts, eight needed another `init`. No bus or rail capture establishes what happened at reset. |
| F2 [cancellation and deadlines](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/README.md#cancellation-and-deadlines) | Of 175 `ef98803` trials, 66 cancelled, 57 timed out, 51 succeeded and one `apply` write failed with detail 264. Equal counter samples cannot establish wire-level silence. |

These observations apply to the named fixtures, revisions and commands.
See also the [console comparison](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/README.md#console-startup), [earlier CH0 soaks](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/README.md#single-channel-soaks)
and [ESP32-S3 timing sweep](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/README.md#bus-timing).

## Not covered by hardware evidence

Evidence is still missing for the following cases.

- LDC1614 with sensors, including channels 2 and 3.
- ESP32-S2 with sensors or the native example on ESP32-S2.
- A device strapped to `0x2B`. Discovery attempted reads at that address.
- INTB and SD behavior, coil tuning and measured drive amplitude.
- Controlled fault injection, a stuck bus, unplug/replug and operation of
  a shared peer during recovery.
- Measured rails and bus lines across MCU reset, and wire-level silence after
  cancellation. The F1 restart and F2 workload tests had no such captures.

<a name="hardware-evidence-still-required"></a>

## Hardware evidence still required

Before claiming suitability for a specific deployment, retain evidence for:

- the exact board, release firmware, device variant, address strap, populated
  channels, reference clock, complete production profile, and full identity
  and configuration readback;
- sensor-attached DATA MSB-before-LSB ordering under active conversions,
  STATUS/UNREAD/INTB/error-channel side effects, freshness, delayed-read data
  loss, frequency bounds, under-range, over-range, watchdog, zero-count, and
  amplitude conditions where electrically safe, and physical response on every
  selected channel;
- coil tuning, target range, deglitch choice, drive current, and calibration;
- correlated initialization, apply, acquisition, active cancellation, deadline
  cancellation followed by a clean new operation, invalidation, and
  exactly-once terminal-result behavior;
- controlled NACK/timeout, unplug/replug or power loss, bounded owner recovery,
  full replay, and continued operation of another shared-bus device;
- MCU-only reset, `RESET_DEV` if exposed by the product, INTB, and SD behavior;
- each supported device variant and address strap; and
- a bounded soak at the production channel mask, cadence, clock profile, and
  exact application-owned ESP32 backend.

Use [HIL validation](HIL_VALIDATION.md) for collection rules. Dry runs and
no-port plans are `NOT_RUN`. A run with target output fails the firmware
check if the reported revision is missing or mismatched or the source
status is not clean. Require `PASS` and the expected target evidence.

## Release state

`library.json` records version 4.0.1. The annotated tag `v4.0.1` points
to `d7077f3`. The previous tag `v4.0.0` points to `a158349`. See
`CHANGELOG.md` and the repository's `docs/RELEASING.md`.

None of the retained reports identifies a release commit as the firmware
revision. Comparing the driver, public headers and executable example sources
gives the following limits on reuse.

- `1992a80` matches `v4.0.0` in those sources.
- Changes from `v4.0.0` to `ef98803` in those sources were comments.
  `02dfa88` kept that code and included a host runner fix.
- From `02dfa88` to `v4.0.1` only the version definitions changed in those
  sources. They remained unchanged through review commit `3dc6dc0`.

None of these comparisons establishes binary identity, a matching build
environment or product qualification. Repeat HIL on the exact product image.

The retired review is available with
`git show v4.0.0:docs/RETAINED_BRANCH_AUDIT.md`. Its R3 was closed on
10 December 2026 when the component was kept target-independent. See
[Native ESP-IDF integration](IDF_PORT.md#source-boundary-checks).

<a name="required-software-checks"></a>

## Required software checks

Run these from a clean checkout of the proposed release commit:

```powershell
python tools/check_core_timing_guard.py
python tools/check_cli_contract.py
python tools/check_idf_example_contract.py
python tools/check_readiness_claims.py
python tools/check_repository_hygiene.py
python tools/test_ldc161x_hil_runner.py
python scripts/generate_version.py check
python tools/check_clean_consumer_compile.py
.\scripts\pio.cmd test -e native
.\scripts\pio.cmd run -e esp32s3dev
.\scripts\pio.cmd run -e esp32s2dev
doxygen Doxyfile
git diff --check
```

CI runs all of these except `git diff --check` and also builds the native
ESP-IDF diagnostic for ESP32-S2, ESP32-S3 and ESP32-P4 with ESP-IDF 6.0.2. The HIL runner
host suite tests parsing, fail-fast behavior, and no-port classification
against a simulated serial port; it operates no hardware.
The clean-consumer check creates and extracts the library package, compiles each
public header on its own under strict C++17 flags, builds and runs a plain C++
consumer, and checks the packaged version and ESP-IDF component inputs. It does
not link Arduino or ESP-IDF into the core.

Use Python 3.11. CI installs the pinned tools in `requirements-dev.txt`. On
Windows, use the existing VS Code-managed PlatformIO installation through
`scripts\pio.cmd`; do not install a second PlatformIO Core. Install only the
pinned `pyserial` dependency into the Python environment used for serial HIL.
Run Doxygen from the repository root; `Doxyfile` treats documentation warnings
as errors. On Linux or macOS, use `pio` in place of the Windows wrapper. The
source-contract checker does not prove that the native ESP-IDF example
compiles; [Native ESP-IDF integration](IDF_PORT.md#building-the-native-example)
gives the build commands.
