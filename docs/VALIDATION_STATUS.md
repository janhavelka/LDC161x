# LDC161x validation status

This page separates repeatable software checks from retained physical evidence.
It is not a release certificate, and a build or host test is never presented as
hardware validation.

## Release state

`library.json` is the version source of truth. The latest published release is
`3.2.0`, the annotated tag `v3.2.0` on commit `eacd0ae`. Current `main` stages version `4.0.0` for the family API rename,
the poll-driven `startWake()` job, and the renamed pending-conversion evidence,
and includes the fixes listed under `Unreleased` in `CHANGELOG.md`.
The historical annotated tag `v3.1.0` remains at
the pre-audit commit `9a86034`. For the next publication, confirm the staged version via
`scripts/generate_version.py` plus a new annotated tag on a reviewed commit that
passes the required software checks and CI; `docs/RELEASING.md` holds the
procedure. Never move or reinterpret an existing tag.

No retained run qualifies the exact release commit on a sensor-equipped target.
The strongest retained hardware evidence used clean firmware commit `e4d0436`
on an ESP32-S2/LDC1614 no-sensor fixture. Later repository changes include
behavior-changing fixes to clock validation and timing, identity trust,
configuration replay, acquisition validity, wake, and diagnostic outcomes. The
retained run therefore does not validate current driver behavior. Later bench
runs on an ESP32-S3 with an LDC1612 sensor head, including the HIL gate and a
12-hour sensor soak on clean `776a20c`, are recorded in the repository-only
[promptset status table](https://github.com/janhavelka/LDC161x/blob/main/docs/prompts/README.md),
but their artifacts are not retained in this repository and that firmware is
not the release commit. Repeat HIL on the exact release firmware before making
a current hardware claim.

## Required software checks

The 2026-10-03 audit and its corrections are recorded in
[Code audit resolution](https://github.com/janhavelka/LDC161x/blob/main/docs/CODE_AUDIT_RESOLUTION.md#datasheet-and-portability-review-2026-10-03).
They are unreleased changes on top of `3.2.0`, not new physical evidence.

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

CI additionally builds the native ESP-IDF diagnostic for ESP32-S2 and ESP32-S3
with ESP-IDF 6.0.2 and verifies Doxygen with warnings treated as errors. The HIL
runner host suite tests parsing, fail-fast behavior, and no-port classification;
it does not operate hardware unless an explicit serial fixture is supplied.
The clean-consumer check creates and extracts the library package, compiles each
public header on its own under strict C++17 flags, builds and runs a plain C++
consumer, and checks the packaged version and ESP-IDF component inputs. It does
not link Arduino or ESP-IDF into the core.

Use Python 3.11. CI installs the pinned tools in `requirements-dev.txt`. On
Windows, use the existing VS Code-managed PlatformIO installation through
`scripts\pio.cmd`; do not install a second PlatformIO Core. Install only the
pinned `pyserial` dependency into the Python environment used for serial HIL.
Run Doxygen from the repository root; `Doxyfile` treats documentation warnings
as errors. On Linux or macOS, use `pio` in place of the Windows wrapper. Native ESP-IDF
builds require the SDK used by CI; the source-contract checker alone does not
prove that the native example compiles.

## Retained hardware evidence

The canonical JSON/transcript pairs are indexed in the repository-only
[Retained HIL evidence](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/README.md).

| Boundary | Retained result | Meaning |
| --- | --- | --- |
| Non-reset matrix | Clean `e4d0436`: 187/187 commands passed after a rail cycle | Supports identity, complete replay/readback, four-channel configuration boundaries, invalid-input fences, protocol stress, and 100/400 kHz re-admission on the named no-sensor fixture. |
| No-reset soak | Clean `e4d0436`: 3,600.0 seconds, 2,926 cycles, 32,186 commands, zero failures/unknowns/resets, 32 ms worst latency | Supports bounded controller reconstruction, applied-state invalidation, full initialization/replay, identity, STATUS, and sleep/wake behavior. It is not a sensor-cadence or software-reset test. |
| Software reset | Clean `5e3199e`: reset write succeeded; the following MANUFACTURER_ID combined read failed with raw detail `259` | `RESET_DEV` remains unqualified. The failure retained partial-write and dirty applied-state provenance. |
| MCU-only upload/reboot | Clean `e4d0436`: a previously readable energized LDC refused the first combined read after the upload/reboot interval; a true rail cycle restored it | Qualify MCU-only reset and defined SD/power behavior on every product. The initiating electrical edge was not captured. |
| Wire-level discriminator | Temporary direct reader observed ACK for `0x2A` write and pointer `0x7E`, then NACK for the repeated-start read address; all ACKs and `0x5449` returned after a rail cycle | Narrows the persistent condition but does not identify its initiating cause or provide release acceptance. |

Every retained run above used the Arduino platform pinned in `platformio.ini`
(pioarduino `55.03.311`, ESP-IDF 5.5.5), which reports every synchronous
transaction that does not reach its internal `DONE` state as
`ESP_ERR_INVALID_STATE` (`259`), including an ordinary NACK. Raw detail `259`
therefore does not prove a stuck shared bus. No retained run exercises the
natively supported ESP-IDF 6.x generation, whose transaction error codes
differ; re-qualify the raw detail before relying on it there. Controller
reconstruction is not device admission; complete identity plus replay remains
required.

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
- LDC1612 and `0x2B` fixtures when those variants are supported; and
- a bounded soak at the production channel mask, cadence, clock profile, and
  exact application-owned ESP32 backend.

Use [HIL validation](HIL_VALIDATION.md) for collection rules. Without real
hardware plus matching firmware-reported revision and source status, the runner
result is `NOT_RUN`, not a pass.
