# LDC161x validation status

This page separates repeatable software checks from retained physical evidence.
It is not a release certificate, and a build or host test is never presented as
hardware validation.

## Release state

`library.json` is the version source of truth. The latest release is `4.0.0`:
the annotated tag `v4.0.0` on commit `a158349`, which passed CI, published as
the GitHub release `LDC161x v4.0.0`. `CHANGELOG.md` lists its changes. The
previous release is `v3.2.0` on commit `eacd0ae`. `docs/RELEASING.md` holds the
release procedure. Never move or reinterpret an existing tag.

No reported run used firmware built from the `v4.0.0` commit. That commit
changes only documentation after `1992a80`, so its library and example code
match the `1992a80` runs below. Repeat HIL on the exact firmware of a product
before making a hardware claim for it.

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

Each run below has a short report in the repository-only
[HIL evidence reports](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/README.md)
index, which also describes fixtures F1 and F2. The raw runner JSON and serial
transcripts are kept outside the repository tree; each report gives their
names and sizes and the transcript's SHA-256 digest.

The latest firmware with hardware evidence is `02dfa88`, on both F2 boards
(ESP32-S3 with a Likal_coils LDC1612 head): the native ESP-IDF example on
ESP-IDF v6.0.2 on COM3 and the Arduino example on COM18. `1992a80` has the
`v4.0.0` library and example code; `ef98803` and `02dfa88` differ from it only
in comments. The F1 runs (ESP32-S2, LDC1614 without sensors) used library
3.1.0 firmware. Later changes to clock validation and timing, identity trust,
configuration replay, acquisition validity, wake, and diagnostic outcomes mean
that F1 does not validate current driver behavior; its rows remain because
they define open item R2. The report index also lists earlier F2 runs that no
statement below depends on.

| Boundary | Result | Meaning |
| --- | --- | --- |
| Sensor gate | F2, clean `02dfa88` (after its soaks) and `ef98803`: native ESP-IDF 6.0.2 example on COM3 and Arduino example on COM18, 185/185 each; `ef98803` also passed with the Arduino example on COM3. Two `ef98803` COM3 runs passed on repeat after a runner fault, since fixed. Clean `1992a80`: Arduino example 82/82, native ESP-IDF 6.0.1 example 84/84 | Supports identity, complete replay and 13-register readback, CH0/CH1 single and sequential modes with fresh, valid, in-bounds samples, both-channel configuration limits, invalid inputs, the INIT_DRIVE readout, and bounded protocol, `stress_reset` (RESET_DEV plus full replay) and bus-frequency stress on the named ESP32-S3/LDC1612 boards. From `1992a80` on, the first sample after every mode-matrix wake is normal with both examples. Not LDC1614, `0x2B`, INTB, SD, or measurement accuracy. |
| Sensor soak | F2, clean `02dfa88`, 12-hour CH0+CH1 sequential-batch soaks with zero failures: native ESP-IDF 6.0.2 example on COM3, 75 cycles, 19,800 paced and 150,000 back-to-back batches, 1,019,775 transfers; Arduino example on COM18, 143 cycles, 42,900 paced and 286,000 back-to-back batches, 1,975,259 transfers. Clean `776a20c`, Arduino example, runner-driven 12-hour CH0 soak: 10,346 cycles, 103,460 accepted samples, zero failures/unknowns/resets. Clean `1992a80`, native ESP-IDF 6.0.1 example, one hour: 1,479 cycles, zero failures | Supports continued identity, register readback, and fresh acquisition on both channels with each example. Every paced `02dfa88` batch was valid and fresh on both channels, and every cycle's `verify` passed. The native example advances one transfer per FreeRTOS tick, so its samples report a newer conversion pending. The `02dfa88` soaks used a bench script with per-cycle records instead of the runner. None is a production-scheduler or shared-bus test. |
| Lifecycle matrix | F2, clean `02dfa88` and `ef98803`: native ESP-IDF 6.0.2 example on COM3 and Arduino example on COM18, 97/97 commands of the `no-sensor` fixture matrix plus invalid inputs each | Supports raw-write and explicit invalidation, owner `busrecover` controller rebuild on an idle bus, `end`/`bind`, idle `cancel`, and reset/reapply, each followed by identity plus replay, on the named LDC1612 boards. Not active-job cancellation or recovery from a bus fault. |
| MCU-only reset | F2, clean `ef98803`: 80 ESP32-S3 resets during I2C traffic with the LDC powered (40 per stack) | All 80 ended with identity, wake, samples and readback correct. On Arduino, 8 of 20 resets during back-to-back identity reads made the first boot transfer fail; one plain `init` recovered each. The native example's bus is mostly idle, so its 40 clean boots do not exclude the case. |
| Active cancel and deadline | F2, clean `ef98803`: 175 cancel or deadline cases of initialize, apply, reset/reapply and wake on both stacks | No transfer followed any terminal result (driver attempt counter, not a bus capture), applied state matched the effects that reached the device, and `init` recovered every case. One `apply` write NACK on COM3 (1 in about 6,400 transfers) was reported with exact phase and register and left `DIRTY`. |
| LDC1612 channel 2/3 rejection | F2, clean `02dfa88`, both stacks: 20 rounds of 55 commands naming channel 2 or 3 per board, 2,200 in all | The driver refused channel 2/3 acquisition and timing masks and LDC1614-only register reads and writes, and the example CLI refused channel 2/3 arguments, with zero I2C transfers and no staged change; both channels still verified and sampled afterwards. The driver's configuration validation for this case is covered by native tests only. |
| RESET_DEV on F1 | F1, clean `5e3199e`: the reset write succeeded; the following MANUFACTURER_ID combined read failed with raw detail `259` | Unresolved (R2 below); it retained partial-write and dirty applied-state provenance. F2 passes `stress_reset` in every gate with the stress groups, which does not explain F1. |
| Non-reset matrix | F1, clean `e4d0436`: 187/187 commands passed after a rail cycle | Supports identity, complete replay/readback, four-channel configuration boundaries, invalid-input fences, protocol stress, and 100/400 kHz re-admission on the named no-sensor fixture. |
| No-reset soak | F1, clean `e4d0436`: 3,600.0 seconds, 2,926 cycles, 32,186 commands, zero failures/unknowns/resets, 32 ms worst latency | Supports bounded controller reconstruction, applied-state invalidation, full initialization/replay, identity, STATUS, and sleep/wake behavior. It is not a sensor-cadence or software-reset test. |
| MCU-only upload/reboot | F1, clean `e4d0436`: a previously readable energized LDC refused the first combined read after the upload/reboot interval; a true rail cycle restored it | Qualify MCU-only reset and defined SD/power behavior on every product. The initiating electrical edge was not captured. |
| Wire-level discriminator | F1: temporary direct reader observed ACK for `0x2A` write and pointer `0x7E`, then NACK for the repeated-start read address; all ACKs and `0x5449` returned after a rail cycle | Narrows the persistent condition but does not identify its initiating cause or provide release acceptance. |

The Arduino-example runs and the F1 wire-level discriminator used firmware
built on the Arduino platform pinned in `platformio.ini` (pioarduino
`55.03.311`, ESP-IDF 5.5.5). That platform reports every synchronous
transaction that does not reach its internal `DONE` state as
`ESP_ERR_INVALID_STATE` (`259`), including an ordinary NACK, so raw detail
`259` does not prove a stuck shared bus. The native runs used ESP-IDF v6.0.1
(`1992a80`) and v6.0.2 (`ef98803`, `02dfa88`), where a NACK returns
`ESP_ERR_INVALID_RESPONSE` (`264`): the unpopulated `0x2B` in `discover`, and
the one `apply` write NACK on `ef98803`. Re-qualify other raw details before
relying on them on ESP-IDF 6.x. Controller reconstruction is not device
admission; complete identity plus replay remains required.

## Not covered by hardware evidence

No report covers:

- LDC1614 with sensors, including acquisition on channels 2 and 3;
- ESP32-S2 with sensors, and the native ESP-IDF example on ESP32-S2;
- address `0x2B`;
- INTB and SD wiring;
- unplug/replug, a stuck bus, or controlled fault injection;
- drive-current and coil tuning;
- the bus and rail state across an MCU-only reset: F2 recovered from 80
  resets with at most one failed transfer, F1 failed it (R2), and no run
  captured the LDC rail or bus lines;
- bus silence after cancellation at the wire level, owner recovery from a
  real bus fault, or shared-bus peers.

## Open items

R1 and R2 carry over from the retired branch review, which is readable with
`git show v4.0.0:docs/RETAINED_BRANCH_AUDIT.md`.

- **R1, qualify current firmware on real hardware.** Owner: board and
  application integration. Follow [HIL validation](HIL_VALIDATION.md) and the
  list below on the exact product hardware and firmware. The F2 bench runs
  qualify only that bench fixture.
- **R2, read failure after RESET_DEV and after an MCU-only restart
  (unresolved).** On F1, clean `5e3199e`: the RESET_DEV write succeeded and the
  next MANUFACTURER_ID combined read failed (code 14, raw detail `259`). Clean
  `e4d0436`: after an MCU-only upload/reboot with the LDC powered, combined
  reads failed until a rail cycle. F2 passes RESET_DEV, which does not explain
  F1. To close it, reproduce on current firmware with reviewed SD and rail
  wiring, capture SDA, SCL, VDD and SD across the event, tell device state from
  controller state, and show a bounded return to identity plus replay and
  readback. A demonstrated software defect gets a native regression test and a
  fix, then the physical test is repeated.
R3 (ESP-IDF component targets) was decided on 2026-12-10 and is closed: the
component stays target-independent; see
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

Use [HIL validation](HIL_VALIDATION.md) for collection rules. Without real
hardware plus matching firmware-reported revision and source status, the runner
result is `NOT_RUN`, not a pass.
