# LDC161x driver library

Framework-neutral, fixed-memory LDC1612/LDC1614 28-bit inductance-to-digital
converter driver for externally owned I2C buses. The API is cooperative:
multi-register procedures execute only when the application calls `poll()` and
never exceed its transfer budget.

The core is a general-purpose C++17 library. Any platform can supply the bounded
I2C callbacks and monotonic time; no particular application, RTOS, or board is
required. The maintained Arduino examples target ESP32-S2/S3, and the native
ESP-IDF component and example are target-independent (CI builds ESP32-S2,
ESP32-S3 and ESP32-P4). Framework dependencies stay outside the library.

The current release is **4.0.1**, a patch release with no code change from
4.0.0: it corrects API comments and documentation, fixes the HIL runner,
adds ESP32-P4 to the CI builds and adds hardware evidence; see the
[4.0.1 changes](CHANGELOG.md#401---2026-12-11). 4.0.0 renamed the package
from `LDC1614` to `LDC161x`, replaced `wake()` with the poll-driven
`startWake()` job, and renamed the pending-conversion evidence; see Migration
from 3.x below and the [4.0.0 changes](CHANGELOG.md#400---2026-12-07). A deployment needs its own
evidence for the exact board, address strap, reference clock, LC sensors,
channel mapping, INTB/SD wiring, fault policy, calibration, cadence, and soak
conditions; see Hardware evidence below.

## Core contract

- The application owns the I2C bus, pins, locking, scheduling, absolute
  operation deadline, per-transfer timeout cap, retries, device presence,
  health policy, backoff, and shared-bus recovery.
- `Config` injects non-owning write and combined write/read callbacks. The core
  includes no Arduino, ESP-IDF, FreeRTOS, logging, global bus, delay, allocation,
  or hidden retry path.
- `bind()` validates and retains an explicit desired profile with zero I2C.
  A default-constructed profile is invalid by design.
- One job may be active. Each `poll(nowMs, maxTransfers)` call invokes no more
  than the supplied number of transport callbacks; zero is bus-silent.
- Each start carries a caller-selected nonzero `OperationId` and absolute
  64-bit deadline. `nowMs` and deadlines share one owner-supplied timeline;
  natural `uint64_t` wrap is safe for deadline horizons shorter than 2^63 ms.
  Extend a wrapping 32-bit clock before use. A terminal
  `OperationResult` retains identity, outcome,
  status, side-effect flags, configuration revision, and fault provenance.
- The fixed two-entry result FIFO delivers each terminal result exactly once
  through `takeResult()`. The owner must drain results; starts fail explicitly
  when result capacity is reserved or full.
- `cancelJob()` is idempotent and bus-silent. It discards partial acquisition
  scratch, retains the previous complete batch, records possible write effects,
  and permits a replacement job while the cancelled result awaits collection.
- Transport counters are non-authoritative diagnostics. Failures never latch
  the library offline or suppress a later owner request.
- Instances are neither internally thread-safe nor ISR-safe. Serialize every
  call. Transport/INTB callbacks must not re-enter the same instance. An ISR
  may notify the owner, but must not call the driver.

## Installation

The package, include directory, and namespace are `LDC161x`. Include
`<LDC161x/LDC161x.h>` and declare the driver as `LDC161x::LDC161x`.

For PlatformIO, pin the release tag:

```ini
lib_deps =
  https://github.com/janhavelka/LDC161x.git#v4.0.1
```

The library needs C++17 or newer. The pioarduino platform pinned in
`platformio.ini` (`55.03.311`: arduino-esp32 3.3.11 on ESP-IDF 5.5.5) already
compiles C++ newer than C++17. On a toolchain that defaults to C++11 or C++14,
add `build_unflags = -std=gnu++11 -std=gnu++14` and
`build_flags = -std=gnu++17`.

The repository root is also an ESP-IDF component for ESP-IDF 6.0 or newer
(`idf_component.yml` declares `idf: ">=6.0.0"`). Add it through
`EXTRA_COMPONENT_DIRS` or component-manager metadata. ESP-IDF names the
component after its directory, so `REQUIRES LDC161x` resolves only when that
directory is named `LDC161x`. The core compiles no ESP-IDF API; the version
floor covers the maintained example and CI. The manifest declares no target
restriction by design ([Native ESP-IDF integration](docs/IDF_PORT.md#source-boundary-checks)).
CI builds the native example for ESP32-S2, ESP32-S3 and ESP32-P4 with the
ESP-IDF version pinned in the workflow; hardware evidence exists only for
ESP32-S3.

For another C++17 build system, compile `src/LDC161x.cpp`, add `include/` to
the public include path, and implement the callbacks in `Config`. For example,
from a checkout or extracted library package:

```sh
c++ -std=c++17 -Iinclude -c src/LDC161x.cpp -o LDC161x.o
```

Link that object with your application. The core requires no framework SDK,
PlatformIO runtime, exceptions, or RTTI. The repository's root CMake file is
the ESP-IDF component entry point, not a requirement for other build systems.

Both ESP32 examples use the ESP-IDF new-master I2C transport in
`examples/esp32/`. A failed synchronous transaction may return
`ESP_ERR_INVALID_STATE` (259 on the pinned Arduino SDK) or
`ESP_ERR_INVALID_RESPONSE` (264 on the tested native SDKs). The examples
map either to `I2C_ERROR` and keep the raw detail. The code alone cannot
identify a NACK phase or a stuck bus. See [I2C owner integration](docs/I2C_INTEGRATION.md)
for the example's `busrecover` policy and device admission checks.

On ESP32-S3 the transport adjusts the programmed SDA hold and SCL low
times. Verify the actual signals for your board, clock and bus owner.
[Native ESP-IDF integration](docs/IDF_PORT.md) gives the SDK source links
and the tested timing settings.

## Device feature coverage

| Device function | API |
| --- | --- |
| LDC1612 (CH0-CH1) and LDC1614 (CH0-CH3) at `0x2A` or `0x2B` | `DeviceVariant` and `I2cAddress` are explicit. Both parts report the same identity values, so the variant is not detected. Raw access rejects CH2/CH3 registers on LDC1612. |
| Identity check and configuration replay | `startInitialize()` reads MANUFACTURER_ID and DEVICE_ID, then replays the complete profile. `startApplyConfig()` replays only. Replay writes every physical channel. `expectedConfigurationRegister()` gives values and masks for readback comparison. |
| Single-channel continuous and multi-channel sequential modes | `OperatingMode`, `activeChannel`, and `RRSequence` (CH0-CH1, CH0-CH2, CH0-CH3). The chip has no arbitrary scan list. |
| Conversion time, settling, input and reference dividers, offset | Per-channel `ChannelConfig`: `rcount`, `settleCount`, `finDivider`, `frefDivider`, `offset`. `validateConfig()` checks them against the clock and sensor-frequency bounds; `calculateSensorFrequencyHz()` and `estimateFrameTiming()` use them. |
| Internal or external reference clock; input deglitch filter | `ReferenceClock` (source, nominal frequency, tolerance) and `Deglitch` (1, 3.3, 10, or 33 MHz). |
| Drive current and sensor activation | `ChannelConfig::driveCurrentCode`, `sensorActivation` (full current or low power), and `nominalDriveCurrentMicroamps()`, a datasheet table value rather than measured current. |
| RP override, automatic amplitude correction, initial drive current | `rpOverrideEnabled`, `autoAmplitudeCorrectionEnabled`, and `readInitDriveCurrent()`. Change them through sleep, profile update, replay, and wake. |
| CH0 high-current drive | `highCurrentDriveEnabled`, single-channel CH0 only. IDRIVE does not set its current, and the nominal current table does not describe it. |
| ERROR_CONFIG routes | `ErrorReporting` covers every route, including data ready; `encodeErrorReporting()` gives the register value. STATUS names one error channel, and zero-count has no DATA route. |
| Data ready and INTB | `readDataReady()` (needs `ErrorReporting::dataReady`), `intbDisabled`, and `readIntb()` with the optional `Config::intbAsserted` observer. Interrupt handling may stay in the application. |
| Coherent 28-bit readout | `startAcquire()`: STATUS before, DATAx_MSB then DATAx_LSB per selected channel, STATUS after. One `SampleBatch` reports fresh, valid, error, and newer-conversion-pending masks. Channels are read in sequence, not sampled simultaneously. |
| Sleep, wake, software reset, shutdown | `sleep()`, `startWake()`, and `startResetAndReapply()`. SD is application-owned; after an SD cycle call `invalidateAppliedState()` and run `startInitialize()`. |
| Raw register diagnostics | `readRegister16()`, `writeRegister16()`, `decodeDeviceStatus()`, and `decodeChannelSample()`. A raw write invalidates the applied state. |

## Explicit profile

The following values are illustrative only. Derive the clock, frequency
bounds, timing counts, dividers, deglitch bandwidth, and drive current from the
actual target.

```cpp
LDC161x::Config makeProfile(void* busContext) {
  LDC161x::Config cfg{};
  cfg.i2cWrite = appI2cWrite;
  cfg.i2cWriteRead = appI2cWriteRead;
  cfg.i2cUser = busContext;
  cfg.i2cTimeoutMs = 20;
  cfg.i2cAddress = LDC161x::I2cAddress::ADDR_GND;

  cfg.variant = LDC161x::DeviceVariant::LDC1614;
  cfg.channels = LDC161x::channelBit(LDC161x::Channel::CH0);
  cfg.referenceClock = {
      LDC161x::RefClkSrc::INTERNAL, 43000000U, 200000U};
  cfg.mode = LDC161x::OperatingMode::SINGLE_CHANNEL;
  cfg.activeChannel = LDC161x::Channel::CH0;
  cfg.deglitch = LDC161x::Deglitch::BW_10MHZ;
  cfg.sensorActivation = LDC161x::SensorActivation::FULL_CURRENT;
  cfg.rpOverrideEnabled = true;
  cfg.autoAmplitudeCorrectionEnabled = false;
  cfg.intbDisabled = true;
  cfg.errorReporting = LDC161x::ErrorReporting::all();

  // Initialization writes every physical variant channel to a known value.
  for (uint8_t channel = 0; channel < 4; ++channel) {
    auto& profile = cfg.channel[channel];
    profile.rcount = 0x04D6;
    profile.settleCount = 0x000A;
    profile.finDivider = 2;
    profile.frefDivider = 2;
    profile.offset = 0;
    profile.driveCurrentCode = 10;
  }
  cfg.channel[0].expectedSensorMinHz = 100000;
  cfg.channel[0].expectedSensorMaxHz = 5000000;
  return cfg;
}
```

`DeviceVariant` is a hardware fact: LDC1612 and LDC1614 expose the same checked
identity values, so software cannot discover the variant. `I2cAddress`, the
selected `ChannelMask` and clock frequency/tolerance are also explicit.
Initialization writes a known register profile for every physical channel of
the selected variant, so those register values must all be supplied; expected
sensor-frequency bounds are required for channels selected for conversion.
Validation uses both reference-clock extrema for fREF limits and the
fIN < fREF/4 rule, and requires deglitch bandwidth to be strictly above the
maximum expected sensor frequency. External-clock extrema come from the
declared nominal frequency and tolerance. Internal-clock limit and timing
checks always use the guaranteed 35 MHz to 55 MHz oscillator range; its nominal
value is used only for sensor-frequency conversion. OFFSET must remain below
the selected channel's worst-case minimum-sensor-frequency ratio so it cannot
mask changing result bits.
Every selected channel requires `RCOUNT >= 9` and `SETTLECOUNT >= 4` in both
operating modes. Its conversion interval must also cover at least one divided
sensor-input period at the declared minimum sensor frequency; meeting these
minimums alone does not establish settling, resolution, or coil suitability.

## Owner loop

```cpp
LDC161x::LDC161x device;

// Startup in the application's I2C-owner context.
LDC161x::Status st = device.bind(makeProfile(&bus));    // zero I2C
if (st.ok()) {
  st = device.startInitialize(1001, nowMs + 2000);      // schedules only
}

// On each owner-task service pass:
if (device.jobProgress().active) {
  st = device.poll(nowMs, 1);                           // at most one transfer
}

LDC161x::OperationResult result;
while (device.resultAvailable()) {
  if (!device.takeResult(result).ok()) {
    break;
  }
  publishToMatchingRequest(result.operationId, result); // exactly once
}
```

The illustrative result-drain loop is bounded by `RESULT_CAPACITY == 2`.
Production code should use its existing fixed request identity and result
reservation rather than inventing a second queue around the driver.

A normal sequence is `startInitialize()`, then `startWake()`, then repeated
`startAcquire()`, each driven by `poll()` and finished by `takeResult()`. Each
start needs a free result slot and an operation ID that is not active or queued.

At or after the absolute deadline, `poll()` completes the job as timed out
without issuing another transfer. Before work starts, the poll divides the
remaining deadline budget across the callbacks it may invoke; every callback
is also capped by `Config::i2cTimeoutMs`, so their worst-case timeout sum cannot
exceed the remaining time observed at that poll boundary. Time does not
advance inside the library and there are no sleeps or yields.

Single-transfer methods such as `sleep()` and `readDeviceStatus()` have no job
deadline. Their callbacks receive `Config::i2cTimeoutMs`. When the application
also has a whole-request deadline, its transport must check the remaining time,
cap the callback timeout, and report a late completion. Include any bus-lock
wait in that limit.

## Operation classes and bounds

Counts are physical transport callbacks.

| Class | API | Maximum callbacks | Scheduling contract |
| --- | --- | ---: | --- |
| Single transfer | `readDeviceStatus`, `readDataReady`, `sleep`, `readInitDriveCurrent`, raw register read/write | 0 or 1 per call | Bounded by the injected callback timeout; no retry. INTB observation may be bus-silent. |
| Wake | `startWake` | 5 for LDC1612; 9 for LDC1614 | A DATAx_MSB/DATAx_LSB read pair per physical channel while asleep, then the CONFIG write. No job when already active. |
| Acquisition | `startAcquire` | `2 + 2N`, up to 10 for four channels | STATUS before, MSB/LSB per selected channel, STATUS after; caller budgets each poll. |
| Configuration apply | `startApplyConfig` | 13 for LDC1612; 23 for LDC1614 | Multi-poll write procedure; failure/cancel may leave partial or indeterminate hardware state. |
| Initialization | `startInitialize` | 15 for LDC1612; 25 for LDC1614 | Two identity reads plus complete configuration replay. |
| Chip reset/reapply | `startResetAndReapply` | 16 for LDC1612; 26 for LDC1614 | One software-reset write plus the complete initialization procedure. |

TI specifies the software-reset command but no software-reset recovery
interval. The core therefore does not invent a delay or retry. An owner that
needs a scheduling boundary may service reset/reapply with transfer budget one;
a confirmed address NACK on the reset write retains the prior applied state
because the device did not accept the transaction. Once reset reached or may
have reached the device, a later failure terminates with the exact transport
status and unknown applied-state evidence.

The driver has no NVM programming or calibration storage procedure.
Commissioning and calibration remain
application work. Raw diagnostic writes are single-transfer advanced
operations and are never retried.

Initialization, apply, and reset/reapply finish in sleep mode. Their successful
writes establish the applied profile; they do not read configuration registers
back. Use the example `verify` command or an external diagnostic with
`expectedConfigurationRegister()` when readback is required, then run `startWake()`
before acquiring samples. A successful acquisition reports protocol completion;
check its masks and quality before using the measurements.

## Acquisition integrity

`startAcquire(mask, id, deadline)` is the production multi-channel read path.
It uses fixed private scratch and publishes a new `SampleBatch` only after the
complete requested protocol terminates successfully. A failed or cancelled job
does not expose a half batch or update the last complete publication.

Every result includes:

- terminal phase, register, channel, completed/maximum transfer counts, and
  requested/completed channel masks in `finalProgress`; and
- immutable operation identity, kind, outcome, full status/effect provenance,
  configuration revision, and the owner timestamp supplied at the terminal
  `poll()` boundary (zero for bus-silent `cancelJob()`).

Successful acquisition results additionally include:

- selected, valid, fresh, error, and newer-conversion-pending channel masks;
- the pre-DATA and post-DATA STATUS snapshots;
- raw 28-bit count, raw register words, and silicon-level quality flags per
  selected channel; and
- the owner-supplied terminal poll-boundary time and the applied configuration
  revision. Timestamp after `poll()` returns if the application needs
  wall-clock completion time.

The device has destructive read behavior:

- reading `DATAx_MSB` latches that channel's LSB shadow, consumes
  `UNREADCONVx`, and may clear the channel's latched STATUS/error/INTB evidence;
- reading STATUS captures then clears DRDY, the latched error bits and
  `ERR_CHAN` and deasserts INTB; it does not clear `UNREADCONVx`; and
- a new conversion can overwrite unread data while a chunked read is active.

For that reason acquisition always reads STATUS before DATA and keeps both
STATUS snapshots. DATAx is read MSB before LSB. When STATUS-after shows
`UNREADCONVx` for a channel the job just read, the batch sets that channel in
`newerConversionPending` and its sample carries `NEWER_CONVERSION_PENDING`.
A result is unread again at STATUS-after. This alone leaves the captured
pair's validity unchanged. The bit cannot say whether the newer conversion
preceded the LSB read or how many results were overwritten.

Fresh under-range zero and over-range `0x0FFFFFFF` are classified even when
the corresponding reporting routes are disabled; a stale zero is not reported
as a range fault. Watchdog, amplitude, and zero-count faults are visible only
through their enabled `ERROR_CONFIG` routes, and they are reported separately
from transport success. `validChannels` means fresh with no decoded
range/silicon error, not proof that every fault route was enabled;
`NEWER_CONVERSION_PENDING` is orthogonal and can coexist. Zero-count can latch
after STATUS-before and then be cleared by the matching DATAx_MSB read.
`errorChannels` and per-channel quality retain every cause the driver can
observe. Configuration trust is reported by `AppliedConfigState`; acquisition
is rejected before I2C unless that state is `APPLIED_ACTIVE`.

LDC multi-channel conversion is sequential. Atomic batch publication means the
software result is committed together; it does not mean channels were sampled
simultaneously or prove a single-instant physical frame.

## Applied configuration and recovery

`AppliedConfigState` distinguishes unknown, applying, applied-sleeping,
applied-active, and dirty state. Normal acquisition is rejected unless the
desired configuration is trusted as applied and active.

After application-observed removal, reset, brownout, SD shutdown, device power
loss, or shared-bus recovery, call:

```cpp
device.invalidateAppliedState(reason);                 // zero I2C
while (device.resultAvailable()) {
  LDC161x::OperationResult abandoned;
  if (!device.takeResult(abandoned).ok()) {
    break;
  }
  publishToMatchingRequest(abandoned.operationId, abandoned);
}
LDC161x::Status st =
    device.startInitialize(newId, absoluteDeadlineMs);  // full identity + replay
if (!st.ok()) {
  reportAdmissionFailure(st);
}
```

The application decides if and when to retry. The driver does not reset the
bus, toggle application GPIOs, apply backoff, or declare a device offline.
Matching identity after return is not treated as proof that configuration
survived; initialization replays the complete desired profile.

Sleep clears DATA, latched error status and INTB assertion. On the F2
LDC1612, unread flags remained set in sleep until the corresponding MSB
reads. `startWake()` reads each physical channel's `DATAx_MSB` and
`DATAx_LSB` while asleep, then writes the waking CONFIG value. This
drains pre-sleep flags before using them to decide freshness. In a small
F2 comparison, an MSB-only drain preceded zero low words on the first
delayed post-wake read. The paired drain did not show that pattern.
The internal cause was not measured.

Do not infer a stuck shared bus from ESP-IDF 5.5.x raw detail 259 or retry only
the failed register. If controller reconstruction and idle-high lines do not
restore complete identity reads, leave the LDC unavailable. A product with
owner-controlled SD or isolated switched power may perform one bounded
device-local reset, wait at least 2 ms after SD is released, and then run full
initialization. Without that hardware, a true LDC rail cycle is the safe
recovery boundary.

Also qualify an MCU-only reset with the LDC powered. On F1 (ESP32-S2,
LDC1614), discovery failed after an upload and reboot. A separate run
after a reported rail cycle passed. Neither the initiating event nor the
rail waveform was captured. Where the hardware permits, qualify holding
SD asserted through MCU boot, waiting the specified interval after release
and running a full initialization.

A configuration write that could have reached hardware records full
`ConfigFault` provenance: original `Status`, job and phase, register, channel,
and confirmed-partial or indeterminate effect flags. `updateDesiredConfig()` is
bus-silent and increments the desired revision; a later apply/reinitialize is
required. Advanced raw writes invalidate the high-level applied-state contract.

## Pure helpers and diagnostics

- `validateConfig()` applies the complete bind/update validation contract with
  zero I2C and without retaining the candidate.
- `expectedConfigurationRegister()` returns the exact replay value plus a
  stable readback mask for each persistent register in the selected variant.
  The mask includes documented mandatory R/W constants and excludes only
  read-only INIT_IDRIVE plus the runtime sleep bit. Readback comparison is
  diagnostic and does not change applied trust state.
- `calculateSensorFrequencyHz()` returns `Status` plus `double`, using the
  explicit reference clock, channel dividers, offset, and raw count.
- `estimateFrameTiming()` returns conservative device timing and acquisition
  transfer count. Multi-channel device time includes the complete configured
  auto-scan sequence even when the requested readout mask is a subset;
  acquisition transfer count follows the requested mask. Application queueing,
  lock wait, I2C callback duration, and processing time remain outside this
  chip estimate. Clock/count rounding is conservative, but channel-switch
  delay is specified only typically; automatic current calibration/correction
  and fault recovery are not bounded by this estimate. Observe readiness and
  qualify actual cadence before setting production deadlines.
- `encodeErrorReporting()`, `nominalDriveCurrentMicroamps()`,
  `decodeDeviceStatus()`, and `decodeChannelSample()` are bus-silent pure
  helpers.
- `readRegister16()` and `writeRegister16()` are advanced diagnostic access.
  Prefer typed jobs/controls for normal use and reconcile any raw mutation by
  invalidation plus replay.
- `readIntb()` reports the application-observed INTB level through the optional
  bus-silent `Config::intbAsserted` callback. It performs no I2C and returns
  `INVALID_CONFIG` when no INTB observer is enabled. Enabling the chip's INTB
  output does not require that callback: the application may own its interrupt
  handling and schedule acquisition from the serialized foreground owner.
- `TransportStats` records attempts, successes, failures, and the last status
  for diagnostics only; it does not own health or admission policy.

## Diagnostic CLI

The maintained Arduino and native ESP-IDF examples expose the same fixed-memory
diagnostic surface through independent framework-local implementations. A
host-only manifest checks their command tables, aligned 32-column ANSI help,
safety confirmations, stable evidence records, and key output fields for exact
parity of the checked fields.

**Known issue in both CLIs.** After a profile commit, `last` can show an
old batch with a frequency or range verdict computed from the new profile.
Save the original result or read a fresh batch after replay. See the
[host reproduction](https://github.com/janhavelka/LDC161x/blob/main/docs/functional-audit-2026-12-25.md).

Commands cover lifecycle/jobs, complete desired configuration, acquisition and
cached batches, STATUS/INTB/SD visibility, every persistent configuration
register, owner bus/speed and transport-counter diagnostics, pure
timing/frequency/current/decoder helpers, and bounded protocol-qualified
discovery, verify, self-test, watch, acquisition/mixed/identity/reset/bus-speed
stress, sample-rate, and soak sessions.
`cfg` prints every global field, every physical-channel register value and
sensor bound, error routing, desired/applied revision, INTB availability, and
configuration-fault provenance.

Configuration editing is deliberately staged. Field commands copy and modify a
fixed candidate with zero I2C; `profile validate` checks the whole candidate and
`profile commit confirm` updates desired state only. The application must then
run the cooperative `apply` job. Address and variant remain physical binding
facts and require `end()` plus a rebuilt/rebound transport profile.

Discovery, multi-register diagnostics, self-test, and stress functions are
finite CLI-owned state machines. Each owner service pass performs at most one
`poll(now, 1)` callback or one direct diagnostic callback. Raw writes,
destructive all-register dumps, reset/reapply, recovery, invalidation,
mixed-stress, and example-owned SD transitions require explicit confirmation.
These tools aid bring-up; protocol stress on a no-sensor board is not evidence
of sensor accuracy, production cadence, coil suitability, or physical INTB/SD
behavior.

## Migration from 3.x

Version 4.0.0 is a breaking release. There are no deprecated aliases.

| 3.x | 4.0.0 |
| --- | --- |
| Package, include directory, namespace, and class `LDC1614`: `<LDC1614/LDC1614.h>`, `LDC1614::LDC1614` | `LDC161x`: `<LDC161x/LDC161x.h>`, `LDC161x::LDC161x` |
| `LDC1614_` macros, for example `LDC1614_VERSION_STRING` | `LDC161X_` prefix, for example `LDC161X_VERSION_STRING` |
| `wake()`, one CONFIG write | `startWake(id, deadline)`, then `poll()` and `takeResult()`; returns `OK` without a job or result when already active |
| `SampleQualityFlag::DATA_LOST` | `SampleQualityFlag::NEWER_CONVERSION_PENDING` (same bit) |
| `SampleBatch::overrunChannels` | `SampleBatch::newerConversionPending` |
| CLI `overrun=` and `DATA_LOST` | CLI `newer_pending=` and `NEWER_CONVERSION_PENDING` |

For 2.x code, apply the breaking changes in the 3.0.0 entry of the
[changelog](CHANGELOG.md) first; the README at tag `v3.2.0` has a 2.x-to-3.x
API table.

## Examples and documentation

- [Arduino diagnostic CLI](https://github.com/janhavelka/LDC161x/blob/main/examples/01_basic_bringup_cli/README.md): cooperative
  bring-up firmware with colored comprehensive help and a one-transfer owner
  service budget.
- [Native ESP-IDF diagnostic CLI](https://github.com/janhavelka/LDC161x/blob/main/examples/esp_idf/basic/README.md): fixed-buffer
  parity-checked example using the native I2C master driver.
- [I2C owner integration](docs/I2C_INTEGRATION.md): ownership, deadlines,
  results, side effects, and recovery.
- [Hardware integration](docs/HARDWARE_INTEGRATION.md): board, sensor, timing,
  and physical-evidence checklist.
- [Native ESP-IDF integration](docs/IDF_PORT.md): component use, the ESP-IDF
  I2C procedure for this chip, and local builds of the native example.
- [HIL validation](docs/HIL_VALIDATION.md): target procedure and evidence rules.
- [Validation status](docs/VALIDATION_STATUS.md): repeatable release checks,
  retained evidence boundaries, and remaining physical gates.
- [Release procedure](https://github.com/janhavelka/LDC161x/blob/main/docs/RELEASING.md): exact maintainer
  validation, commit, annotated-tag, and GitHub publication sequence.
- [Documentation index](https://github.com/janhavelka/LDC161x/blob/main/docs/README.md): maintained guides, references, and
  evidence boundaries.

Generate the public API and maintained-guide site locally with:

```sh
doxygen Doxyfile
```

Open `docs/doxygen/html/index.html` after generation. The output directory is
ignored; edit the source Markdown or public headers, never generated HTML.

## Hardware evidence

The [report index](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/README.md) covers 20 runs and bench records.
Six August records were checked against raw files in Git history.
December figures come from the retained reports. Their bench files
were unavailable for independent replay.

- **F2, ESP32-S3 with two LDC1612 coils.** At `02dfa88` the native example
  on COM3 and Arduino on COM18 completed 12-hour soaks with 218 cycles,
  62,700 fresh two-channel paced batches and no recorded transfer failures
  in 2,995,034 attempts. Unpaced stress reads included stale or invalid
  results. Both stacks passed the final sensor and lifecycle gates.
  Separate checks reported 2,200 rejections involving unavailable channels
  or modes. At `ef98803` eight of 80 reset trials needed another `init`.
  Of 175 cancellation and deadline trials, 123 cancelled or timed out,
  51 succeeded and one write failed.
- **F1, ESP32-S2 with an unpopulated LDC1614 sensor interface.** On library
  3.1.0, `e4d0436` passed a reduced 187-command matrix and a 2,926-cycle
  soak without RESET_DEV. The read failure after RESET_DEV at `5e3199e`
  and failed discovery following an MCU upload remain unexplained.

No report identifies a release commit as its tested firmware. Coverage
still excludes LDC1614 sensor readings, an installed device at `0x2B`,
INTB and SD operation, controlled bus faults and measured coil tuning.
See [HIL validation](docs/HIL_VALIDATION.md) and
[validation status](docs/VALIDATION_STATUS.md) for deployment checks.
