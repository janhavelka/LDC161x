# LDC161x validation status

This page separates repeatable software checks from retained physical evidence.
It is not a release certificate, and a build or host test is never presented as
hardware validation.

## Release state

`library.json` is the version source of truth. The latest published release is
`4.0.0`, the annotated tag `v4.0.0`. It renames the family API, adds the
poll-driven `startWake()` job, renames the pending-conversion evidence, and
includes the fixes listed under `4.0.0` in `CHANGELOG.md`. The previous
release `3.2.0` is the annotated tag `v3.2.0` on commit `eacd0ae`.
The historical annotated tag `v3.1.0` remains at
the pre-audit commit `9a86034`. For the next publication, confirm the staged version via
`scripts/generate_version.py` plus a new annotated tag on a reviewed commit that
passes the required software checks and CI; `docs/RELEASING.md` holds the
procedure. Never move or reinterpret an existing tag.

No reported run used firmware built from the exact `v4.0.0` commit. The
release commit changes only documentation after `1992a80`, so its library and
example code match the `1992a80` runs below.
The strongest ESP32-S2/LDC1614 no-sensor (F1) result used clean firmware commit
`e4d0436` (library 3.1.0). Later repository changes include behavior-changing
fixes to clock validation and timing, identity trust, configuration replay,
acquisition validity, wake, and diagnostic outcomes, so the F1 runs do not
validate current driver behavior. Bench runs on ESP32-S3 boards with an LDC1612
sensor head (F2) passed the sensor HIL gate with the Arduino example on clean
`96399d8`, `c52444c`, `776a20c`, and `1992a80` and a 12-hour sensor soak on
clean `776a20c`. With the native ESP-IDF example on ESP-IDF v6.0.1, clean
`1992a80` passed the sensor gate and a one-hour sensor soak. Their short
reports are in the repository-only
[`docs/reports/20261204/`](https://github.com/janhavelka/LDC161x/tree/main/docs/reports/20261204),
[`docs/reports/20261205/`](https://github.com/janhavelka/LDC161x/tree/main/docs/reports/20261205)
and [`docs/reports/20261207/`](https://github.com/janhavelka/LDC161x/tree/main/docs/reports/20261207)
directories, indexed in
[HIL evidence reports](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/README.md).
That firmware is 4.0.0 development firmware; `1992a80` has the release's
library and example code. Repeat HIL on the exact firmware of a product
before making a hardware claim for it.

## Required software checks

The 2026-10-03 audit and its corrections are recorded in
[Code audit resolution](https://github.com/janhavelka/LDC161x/blob/main/docs/CODE_AUDIT_RESOLUTION.md#datasheet-and-portability-review-2026-10-03).
They were released in `4.0.0` on top of `3.2.0` and are not physical evidence.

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

## Reported hardware evidence

Each run below has a short report in the repository-only
[HIL evidence reports](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/README.md)
index, which also describes fixtures F1 and F2. The raw runner JSON and serial
transcripts are kept outside the repository tree; each report gives their
names and sizes and the transcript's SHA-256 digest.

| Boundary | Result | Meaning |
| --- | --- | --- |
| Non-reset matrix | F1, clean `e4d0436`: 187/187 commands passed after a rail cycle | Supports identity, complete replay/readback, four-channel configuration boundaries, invalid-input fences, protocol stress, and 100/400 kHz re-admission on the named no-sensor fixture. |
| No-reset soak | F1, clean `e4d0436`: 3,600.0 seconds, 2,926 cycles, 32,186 commands, zero failures/unknowns/resets, 32 ms worst latency | Supports bounded controller reconstruction, applied-state invalidation, full initialization/replay, identity, STATUS, and sleep/wake behavior. It is not a sensor-cadence or software-reset test. |
| Sensor HIL gate | F2, Arduino example, clean `96399d8` (COM18), `c52444c`, `776a20c`, and `1992a80` (COM3): 82/82, 82/82, 84/84, and 82/82 commands passed at 400 kHz. Native ESP-IDF example on ESP-IDF v6.0.1, clean `1992a80` (COM3): 84/84 | Supports identity, complete replay and 13-register readback, CH0/CH1 single and sequential modes with fresh, valid, in-bounds samples, and bounded protocol, reset, and bus-frequency stress on the named ESP32-S3/LDC1612 boards. On `1992a80` the first sample after every mode-matrix wake is normal with both examples. It does not cover LDC1614, channels 2-3, `0x2B`, INTB, SD, owner `busrecover`, or measurement accuracy. |
| Sensor soak | F2, clean `776a20c` (COM3), Arduino example: 43,200 seconds, 10,346 cycles, 51,730 commands, 103,460 accepted CH0 samples, zero failures/unknowns/resets, 0.11 s worst latency. Clean `1992a80` (COM3), native ESP-IDF example: 3,601 seconds, 1,479 cycles, 7,395 commands, 14,790 accepted CH0 samples, zero failures/unknowns/resets, 1.109 s worst latency | Supports continued identity, register readback, and fresh CH0 acquisition on one board with each example. Every native ESP-IDF sample reports `newer_pending=1` because that example advances one transfer per FreeRTOS tick. Neither is a CH1, sequential-cadence, production-scheduler, or shared-bus test. |
| Software reset | F2: `stress_reset` 10/10 (RESET_DEV plus full replay) in each sensor gate on `96399d8`, `c52444c`, `776a20c`, and `1992a80` (Arduino and native ESP-IDF examples). F1, clean `5e3199e`: reset write succeeded; the following MANUFACTURER_ID combined read failed with raw detail `259` | Positive on the F2 LDC1612 boards. The F1 LDC1614 failure is unresolved and has not been re-run; it retained partial-write and dirty applied-state provenance. |
| MCU-only upload/reboot | F1, clean `e4d0436`: a previously readable energized LDC refused the first combined read after the upload/reboot interval; a true rail cycle restored it | Qualify MCU-only reset and defined SD/power behavior on every product. The initiating electrical edge was not captured. |
| Wire-level discriminator | F1: temporary direct reader observed ACK for `0x2A` write and pointer `0x7E`, then NACK for the repeated-start read address; all ACKs and `0x5449` returned after a rail cycle | Narrows the persistent condition but does not identify its initiating cause or provide release acceptance. |

Except for the `1992a80` native ESP-IDF gate and soak, every run in the table
above used firmware built on the Arduino platform pinned in `platformio.ini`
(pioarduino `55.03.311`, ESP-IDF 5.5.5); all of those except the temporary
wire-level discriminator ran the Arduino example. That platform reports every
synchronous transaction that does not reach its internal `DONE` state as
`ESP_ERR_INVALID_STATE` (`259`), including an ordinary NACK. Raw detail `259`
therefore does not prove a stuck shared bus. The native ESP-IDF run used
ESP-IDF v6.0.1 (CI builds 6.0.2), whose transaction error codes differ: there
the NACK at the unpopulated `0x2B` in `discover` returned
`ESP_ERR_INVALID_RESPONSE` (`264`). That run had no other transport failure,
so re-qualify other raw details before relying on them on ESP-IDF 6.x.
Controller reconstruction is not device admission; complete identity plus
replay remains required.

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
