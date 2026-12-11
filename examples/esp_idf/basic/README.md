# Native ESP-IDF diagnostic CLI

This application is the independent native ESP-IDF counterpart of the Arduino
bring-up CLI. It uses `app_main`, `driver/i2c_master.h`, native GPIO/timer/task
APIs, a fixed input buffer, and a fixed-state command engine. It does not
include or compile Arduino or `examples/common/Ldc161xCli.*`; repository
contract checks keep both implementations aligned.

## Build and first checks

Use an ESP-IDF 6.0 or newer development shell; CI builds this example with
ESP-IDF v6.0.2, pinned in `.github/workflows/ci.yml`. The example adds the
repository root as a component, and ESP-IDF names that component after its
directory, so the checkout directory must be named `LDC161x`; otherwise
configuration fails with `Failed to resolve component 'LDC161x'`. Set the pins
and `makeDefaultConfig()` in `main/main.cpp` for the board and sensors. From
this example directory:

```sh
idf.py set-target esp32s3
idf.py build
```

Use `esp32s2` for an ESP32-S2 fixture. `set-target` resets the local build and
configuration for that target, so retain reviewed settings before switching.
Building alone does not flash hardware. With a prepared fixture, run
`idf.py -p "<port>" flash monitor`; the example console uses 115200 baud.

Capture `version`, `cfg`, `probe`, `init`, `verify`, and `wake`, and require a
successful result from each. Initialization and apply leave the chip asleep;
`verify` performs register readback. `wake` is a scheduled job that drains the
stale unread flags and starts conversion, or prints `wake already_active=1`
when the chip is already converting. Use `samplerate 0 10` only with a
characterized channel 0 sensor. The
[HIL guide](../../../docs/HIL_VALIDATION.md) covers the no-sensor procedure and
requires the exact firmware-reported IDF version for the `idf` runner profile.

## Optional settings for a native-USB ESP32-S3 fixture

The default build prints to UART0 and binds a generic LDC1614 placeholder
profile. Two opt-in defaults files adapt it without editing source:

- `sdkconfig.defaults.usb_serial_jtag` makes the ESP32-S3 built-in USB
  Serial/JTAG port the console. Use it when the board has no USB-UART bridge on
  UART0: with the default console that port only mirrors output and cannot
  receive commands. The example then installs the USB Serial/JTAG driver,
  because `select()` on that console needs it.
- `sdkconfig.defaults.likal_head` selects the Likal_coils head profile
  (menuconfig: *LDC161x example > Sensor profile*): LDC1612 at `0x2A`, main
  coil on CH0, reference coil on CH1, 24 MHz oscillator on CLKIN, scanned in
  sequence. It uses the same values as the Arduino `esp32s3_likal_head`
  environment; the drive code and sensor bounds are free-air bench values.

Build both into a separate build folder with its own `sdkconfig`, for example:

```sh
idf.py -B build-likal -D IDF_TARGET=esp32s3 -D SDKCONFIG=build-likal/sdkconfig \
  -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults.usb_serial_jtag;sdkconfig.defaults.likal_head" build
```

Then run the HIL runner with `--profile idf --channel-count 2
--expected-target esp32s3 --expected-idf-version <version reported by
version>` and the flashed commit, as described in the
[HIL guide](../../../docs/HIL_VALIDATION.md). Build from a clean checkout so
the firmware reports `firmware_status=clean`; see the
[local build notes](../../../docs/IDF_PORT.md#building-the-native-example).

## Command surface

The table-driven command surface covers the full public driver API:

- identity, color, verbosity, owner bus/pin/level snapshot, and complete
  categorized help;
- bind/end, initialize/apply/reset jobs, sleep/wake, cancellation, result
  retention, applied-state invalidation, explicit owner bus recovery, and owner
  bus-speed control;
- acquisition, cached batches, bounded watch/sample-rate sessions, readiness,
  decoded/raw STATUS, optional INTB, and INIT_IDRIVE diagnostics;
- a bus-silent staged profile for mode, clock, deglitch, activation, timeout,
  error routing, and every physical-channel register value and sensor bound;
- identity probe, bounded protocol-qualified address discovery, register dumps,
  replay verification, guarded
  raw register access, STATUS/DATA decoding, frequency/timing helpers, and
  drive-current conversion;
- driver/state inspection, consolidated diagnostic and transport-counter
  snapshots, a multi-phase self-test, acquisition, mixed-I2C, identity, reset,
  and bus-speed stress sessions, timed soak, and optional application-owned SD
  control.

Run `help` for the canonical grammar and aliases. Help is generated from a
fixed command table and matches the Arduino CLI's order, colors, grammar, and
descriptions. Repository contract checks compare its safety gates, fixture
requirements, execution classes, and evidence keys with the host manifest.
`color off` disables ANSI escapes without changing output fields.
Machine-parseable asynchronous output uses `CLI scheduled:`, `CLI preview:`,
and `CLI result:` envelopes.

## Ownership and nonblocking behavior

The example has one application owner task. One owner pass consumes a fixed
32-byte console budget, completes at most one command line, and invokes at most
one physical transport callback. A pass that handles a completed command does
not also service cooperative work. Core jobs advance through `poll(now, 1)`;
multi-step CLI sessions advance one direct transfer or one core poll per pass.
No CLI path retries a physical transfer, allocates heap state, waits for a
device operation, or hides an ambiguous hardware effect.

Each pass ends with `vTaskDelay(1)`, so jobs advance by one transfer per
FreeRTOS tick (10 ms at the default 100 Hz tick). This is diagnostic pacing,
not an acquisition cadence. With the Likal head profile, an acquisition's
STATUS-after read comes more than one 8.7 ms sequential frame after its DATA
read, so its samples report `newer_pending=1`. That flag means a newer
conversion completed after the coherent read; it is not a fault.

Console writes do not wait for a host, so the boot `init` succeeds whether or
not a host has the port open. The default configuration prints to UART0, whose
writes are paced only by the 115200 baud rate. On ESP32-S3, ESP-IDF also copies
output to the USB Serial/JTAG port; when the port's FIFO has accepted no byte
for 50 ms, ESP-IDF discards output until a host reads again. With
`sdkconfig.defaults.usb_serial_jtag`, the installed USB Serial/JTAG driver
likewise waits at most about 50 ms for a host to take each byte before it
drops output, and the example flushes each prompt so that a host waiting for
it does not stall. The Arduino example needs a larger HWCDC transmit buffer
for the same guarantee; see [its README](../../01_basic_bringup_cli/README.md).

One `PromptAction` owns the terminal prompt. Immediate commands print one
prompt on return; asynchronous work defers it until the exact operation ID,
job kind, and command/session owner terminate. Unmatched terminal results are
retained as diagnostics and never complete unrelated work.

The application owns bus handles, serialization, pins, per-transfer timeout,
scheduling, recovery, and device-presence policy. The shared example transport
in `examples/esp32/I2cMasterTransport.*` owns native combined transfers, error
mapping, bounded probe operations, transactional open/rollback, and explicit
bus/device reconstruction. Reconstruction does not line-clear or address-probe
the LDC and does not claim device recovery; complete identity reads and replay
are the admission test. The diagnostic owns only one registered device handle;
a production shared-bus owner must coordinate every handle.
Transport counters are diagnostic facts, not applied-configuration authority.

## Profile and safety model

`bind` is zero-I2C. Initialization reads both identity registers and replays
the complete explicit profile. Profile setters modify only a staged fixed-size
`Config`; `profile validate` uses the same public validator as `bind`, and
`profile commit confirm` atomically updates desired state only after validation.
It never silently applies hardware changes: run `apply` explicitly. `addr` and
`variant` report build-time binding facts because changing either requires an
owner transport/device-handle rebuild and rebind.

Commands that can mutate hardware, perform broad/raw destructive reads, reset
the owner bus, or require special wiring use explicit `confirm` or fixture
gates. Explicit semantic STATUS/readiness/acquisition commands instead retain
their destructive-read evidence without a confirmation prompt. `discover`
(with `scan` retained only as an alias) tests the two supported strap addresses
using complete identity-register reads, treats an address NACK as normal
absence, and stops on timeout/bus failure. After `busrecover confirm`, applied state is
invalid and a complete `init` is required. Reconstructing the diagnostic's bus
is containment, not proof that the device or its next combined read recovered.
Optional INTB and SD commands report `SKIP` when callbacks are not configured.
LDC1612 profiles reject channels 2 and 3 throughout settings, register helpers,
and sessions.

## Scope and evidence

This is diagnostic firmware, not a production bus manager. Internal pull-ups
and the example sensor profile are bring-up conveniences. Firmware prints its
embedded Git revision and dirty/clean status; HIL acceptance must match those
target-reported facts, not only the host checkout.

Hardware records for this example are on fixture F2 (ESP32-S3, LDC1612 at
`0x2A`, coils on CH0 and CH1, both opt-in defaults files). Clean `02dfa88`
built with ESP-IDF v6.0.2 completed a 12-hour CH0+CH1 batch soak (75
cycles, no failure), then passed the 185-command sensor gate and the
lifecycle matrix, and rejected every channel 2/3 command. Clean `ef98803`
built with ESP-IDF v6.0.2 passed the extended 185-command sensor gate and the
lifecycle matrix (including `busrecover`), recovered from 40 MCU-only resets,
and passed active-cancel and deadline cases. Clean `1992a80` built with
ESP-IDF v6.0.1 passed the sensor gate and a one-hour CH0 soak. They do not
cover ESP32-S2, a UART console, LDC1614, `0x2B`, INTB or SD. The 2026-12-07 wake LSB bench record also
used this example. See the
[report index](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/README.md).

Build folders (`build*/`), generated `sdkconfig` files, `managed_components/`
and `dependencies.lock` are ignored repository-wide, so a build does not make
the checkout dirty. Reviewed settings belong in tracked `sdkconfig.defaults*`
files such as the two opt-in files above.
