# LDC161x validation status

This page separates repeatable software checks from retained physical evidence.
It is not a release certificate, and a build or host test is never presented as
hardware validation.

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

## Reported hardware evidence

The [20 dated reports](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/README.md) describe fixtures F1 and F2.
The 26 December review checked all six August JSON and transcript pairs
in Git history. The 14 December reports were checked against the named
sources, runner plans and internal totals. The bench files were unavailable
for independent replay and some manual records lack archive metadata.

### F2, ESP32-S3 with an LDC1612 and two coils

The latest reported firmware, `02dfa88`, ran with native ESP-IDF 6.0.2
on COM3 and Arduino on COM18. Earlier runs also used Arduino on COM3.
All results below refer to the tested profiles at `0x2A`.

| Test | Reported result | Limits |
| --- | --- | --- |
| Sensor gates | `1992a80` passed 82/82 on Arduino and 84/84 with the native soak setup. `ef98803` completed three 185/185 gates and `02dfa88` completed two after the soaks. | Two `ef98803` gates and one lifecycle run needed repeats after truncated prompt reads. The repeats preceded the runner fix at `080aecc`. Readback occurred at scripted checkpoints. |
| Wake | First sampled frequencies on `c52444c` and `776a20c` implied zero low words after MSB-only drains. A small `c8ceed1` comparison found this twice with MSB-only reads. The sampled `1992a80` rows after paired reads lacked that pattern. | Neither an internal latch mechanism nor a general requirement for a nonzero low word follows from these examples. |
| Earlier CH0 soaks | The first `776a20c` run stopped at the transcript limit after 12,428 cycles. A slower 12-hour repeat completed 10,346 cycles with 103,460 accepted samples. Native `1992a80` completed 1,479 cycles and 14,790 samples in one hour. | No device failure was recorded before the cutoff. The `776a20c` soak predates the paired wake drain. |
| Two-channel soaks | `02dfa88` completed two 12-hour runs with no failed cycles. COM3 recorded 75 cycles and 1,019,775 transfer attempts. COM18 recorded 143 cycles and 1,975,259 attempts. All 62,700 paced batches were fresh and valid on both channels. | Of 436,000 unpaced batches, all 150,000 native batches were valid on both channels. Of 286,000 Arduino batches, 38,832 CH0 and 25,373 CH1 readings were valid. Stress completion did not require fresh data on every read. |
| Lifecycle | `ef98803` and `02dfa88` each completed 97/97 commands per stack, including idle `cancel`, invalidation, `busrecover`, rebind and reset/reapply. | The `no-sensor` runner plan ran on populated F2 boards. Controller reconstruction on an idle bus gives no evidence of recovery from a stuck bus. |
| MCU-only reset | `ef98803` recorded 40 resets per stack during workloads. Of 80 boot initializations, 72 succeeded immediately. Eight first transfers failed in 20 Arduino identity-stress trials. A single additional `init` succeeded each time and all 80 passed follow-up checks. | No trace establishes where a reset fell relative to a transfer or what the bus and rails did. |
| Cancellation and deadlines | Of 175 `ef98803` trials, 66 ended in `CANCELLED`, 57 in `TIMED_OUT`, 51 in `SUCCESS` and one in `FAILED`. Driver attempt counts agreed at two checks one second apart. Subsequent `init` succeeded in every case. | Exact mid-job counts and electrical bus activity are unknown. COM3 `apply 45` failed writing RCOUNT0 with detail 264 and left `DIRTY`. A separate 300-cycle sleep/apply run per board recorded no failures. |
| Channel bounds | `02dfa88` passed two 124/124 gates. A script reported 2,200 rejections involving unavailable channels or modes, no counted transfers in those windows and no staged changes. | Selected CLI and driver paths only. Driver configuration rejection also has host tests. |

### F1, ESP32-S2 with an LDC1614 and no sensors

The example runs used library 3.1.0. These records motivate R2. They
cannot validate the current implementation.

| Test | Rechecked observation |
| --- | --- |
| RESET_DEV | At `5e3199e` the reset write returned success. The following MANUFACTURER_ID read failed at `VERIFY_MANUFACTURER` with code 14, detail 259 and `PARTIAL_WRITE`. |
| Upload and restart | At `e4d0436` discovery failed after the MCU upload with the LDC reportedly powered. A later run after a reported rail cycle succeeded. |
| Direct identity tests | Separate instrumentation reported write-address and pointer ACKs, then no read-address ACK. A later capture after a rail cycle showed all ACKs and `0x5449`. The instrumentation also changed. Neither diagnostic identified its firmware and both runner verdicts were `FAIL`. |
| Reduced non-reset matrix | At `e4d0436` 187/187 commands passed after the rail cycle. All 202 CH0 stress selections reported errors and failed the frequency bounds, as expected for this unpopulated fixture. |
| Non-reset soak | At `e4d0436` 2,926 cycles in one hour added 32,186 commands and 99,484 core attempts after the gate. There were no recorded failures, unknowns or startup banners during the soak. Worst command latency was 32 ms. |

The [SDK error mapping](IDF_PORT.md) explains why details 259 and 264
alone cannot establish a failed ACK phase or electrical cause. A controller
rebuild still requires identity checks and full replay.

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

## Open items

- **Cached sample display in both example CLIs.** The
  [functional audit](https://github.com/janhavelka/LDC161x/blob/main/docs/functional-audit-2026-12-25.md) reproduces a frequency or range change on
  `last` after a profile commit. Save original results before changing
  the profile or acquire a new batch after replay.
- **R1, product qualification.** Board and application integrators still need
  to follow [HIL validation](HIL_VALIDATION.md) on the deployment hardware
  and firmware. The F2 runs cover only the named fixtures and profiles.
- **R2, F1 combined-read failures.** The `5e3199e` read failure after
  RESET_DEV and `e4d0436` failure following an MCU upload remain unexplained.
  F2 passed separate reset/replay tests. Reproduce each F1 sequence on
  current firmware, check SD and rail wiring, capture SDA, SCL, VDD and SD
  across the event and distinguish controller state from device state.
  Demonstrate bounded recovery through identity, replay and readback.
  If a software defect is confirmed, add a native regression test, fix it
  and repeat the hardware test.

The retired review is available with
`git show v4.0.0:docs/RETAINED_BRANCH_AUDIT.md`. Its R3 was closed on
10 December 2026 when the component was kept target-independent. See
[Native ESP-IDF integration](IDF_PORT.md#source-boundary-checks).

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
