# Arduino diagnostic bring-up CLI

This PlatformIO/Arduino example demonstrates the cooperative owner contract.
It is diagnostic firmware, not a production bus manager or hardware-validation
claim.

## Build and first checks

Edit the board pins in `examples/common/BoardConfig.h` and
`makeDefaultConfig()` in `main.cpp` for the installed chip, reference clock,
and sensors before flashing. From the repository root on Windows:

```powershell
.\scripts\pio.cmd run -e esp32s3dev
.\scripts\pio.cmd run -e esp32s2dev
```

Build the environment for the board being used; the two commands above check
both maintained targets. `esp32s3_likal_head` is an opt-in bench profile for an
ESP32-S3 with a Likal_coils sensor head: LDC1612 at `0x2A`, main coil on CH0,
reference coil on CH1, both scanned in sequence, and the head's 24 MHz
oscillator on CLKIN. Its drive code and sensor bounds are free-air bench
values, not values for a mounted head. On Linux or macOS, use `pio` in place
of the wrapper.

Both targets request 400 kHz by default. On ESP32-S3 the example's HAL
wrapper targets at least 500 ns SDA hold and 1.35 µs SCL low. Both builds
use `-Wl,--wrap=_i2c_hal_set_bus_timing`. Verify timing on the actual
board. See the [ESP-IDF timing results](../../docs/IDF_PORT.md#esp32-s3-timing-at-400-khz)
for the settings that worked on the bench and their limits.

Building alone does not flash hardware. For a prepared fixture, add
`--target upload --upload-port "<port>"` to the selected build command, then
open its serial monitor at 115200 baud.

Capture `version`, `cfg`, `probe`, `init`, `verify`, and `wake` before collecting
sensor results. All must complete successfully. `init` leaves the chip asleep;
`verify` reads back the persistent configuration; `wake` is a scheduled job
that drains the stale unread flags and starts conversion, or prints
`wake already_active=1` when the chip is already converting. Use
`samplerate 0 10` for a configured channel 0 sensor, or the no-sensor HIL
matrix when no coil is fitted. The [HIL guide](../../docs/HIL_VALIDATION.md)
defines fixture setup, clean firmware identity, and acceptance. A terminal
prompt alone is not a passing result.

## Ownership and diagnostics

The application owns the ESP-IDF new-master bus/device handles, pins,
serialization, the 64-bit monotonic time extension, absolute job deadlines,
transfer budget, and recovery policy. It first calls bus-silent `bind()`,
schedules `startInitialize()`, then advances the active job by at most one I2C
callback per `loop()` pass. Terminal results are consumed through
`takeResult()` exactly once.

The Arduino and native ESP-IDF diagnostics share
`examples/esp32/I2cMasterTransport.*`. A combined register read is one bounded
`i2c_master_transmit_receive()` transaction. Explicit owner recovery removes
the optional discovery handle and primary handle, recreates the bus and
restores the primary device. It does not pulse SCL, line-clear, or use an
address-only probe as evidence that the LDC recovered. The command reports only
controller-resource reconstruction; full `init` identity and replay remains
mandatory. The repository pins pioarduino `55.03.311` (ESP-IDF 5.5.5), where an
ordinary NACK returns the same `ESP_ERR_INVALID_STATE` as a controller fault.
Do not treat `busrecover` as guaranteed recovery, and do not move the pinned
platform without repeating the combined-read and NACK tests on real LDC
hardware. A production shared-bus owner must coordinate and rebuild all of its
registered device handles; this single-device diagnostic cannot supply that
product policy.

The maintained ESP32-S2 PlatformIO profile uses its internal USB CDC upload
path: one automatic bootloader entry, port re-enumeration, no redundant
pre-flash reset, and return to the application. The upload command also
suppresses esptool's Unicode progress bar so Windows console encoding cannot
interrupt the flash. Routine firmware updates must not require operator reset
cycles.

Type `help` for the colored command reference, grouped by purpose. It is
generated from the example's fixed command table. `tools/check_cli_contract.py`
compares that table with the host manifest `tools/ldc161x_cli_contract.py`,
which also records each command's execution class, safety class, fixture
requirement, and stable evidence keys; the native ESP-IDF table is checked
against the same manifest. `color off` emits the same help without ANSI
escapes for logs and parsers; `verbose 1` adds bounded per-step diagnostics
without changing scheduling. `version` reports library and firmware identity
and `bus` reports the owner bus, pins, levels, address, and speed.

The surface covers:

- lifecycle and job control: `bind`, `end`, `init`, `apply`, `resetreapply`,
  `sleep`, `wake`, `cancel`, `job`, `result`, `invalidate`, `busrecover`, and
  `busfreq`;
- readings: `read`, `last`, `watch`, `samplerate`, `ready`, `status`,
  `status_raw`, `intb`, and `initdrive`;
- the complete profile: `mode`, `refclk`, `deglitch`, `activation`, `timeout`,
  RP/auto-amplitude/high-current/INTB behavior, all error routes, and every
  per-channel RCOUNT, SETTLECOUNT, divider, OFFSET, IDRIVE, and sensor bound;
- registers and calculations: `probe`, `discover`, `dump`, `verify`, `reg`,
  `wreg`, `decode`, `freq`, `timing`, and `driveua`; and
- diagnostics: `drv`, `state`, `diag`, `xfer`, `selftest`, `stress`,
  `stress_mix`, `stress_id`, `stress_reset`, `stress_busfreq`, `soak`, and
  optional application-owned shutdown-pin control through `sd`, which reports
  `SKIP` because this build wires no SD pin.

Profile setters only change a fixed-size staged copy and perform no I2C. Use
`profile validate`, put verified hardware to sleep, then run
`profile commit confirm`; the commit changes desired state but still performs
no I2C. `apply` writes the complete profile and leaves the chip asleep; use
`verify` for register readback and `wake` before acquisition. `addr` and
`variant` are intentional build-profile facts: change them with the
`LDC161X_EXAMPLE_I2C_ADDRESS` and `LDC161X_EXAMPLE_CHANNEL_COUNT` build flags
(read in `examples/common/BoardConfig.h`) and review `makeDefaultConfig()` in
`main.cpp`, then end, rebuild, and bind instead of changing the live transport
identity from the CLI.
The accepted `error` fields are `data-under`, `data-over`, `data-watchdog`,
`data-amplitude-high`, `data-amplitude-low`, `status-under`, `status-over`,
`status-watchdog`, `status-amplitude-high`, `status-amplitude-low`,
`status-zero-count`, and `data-ready`; `errors show|all|none` handles the whole
set.

Follow `help` for the literal `confirm` token on commands such as `wreg`,
destructive `reg` reads, `dump all`, `resetreapply` and `busrecover`.
`init`, `apply`, `sleep`, `wake`, `status`, `ready` and `read` need no confirmation.
Reading STATUS or DATA can consume evidence.

After a raw write that may have reached the chip, check `drv`. Use `apply`
for `DIRTY` with retained identity and `init` for `UNKNOWN`, including a
possible `RESET_DEV` write. A confirmed address NACK leaves trust unchanged.
`verify` checks register readback without restoring trust.

Every multi-transfer core job and CLI diagnostic session is cooperative.
`service()` performs at most one physical I2C attempt per Arduino `loop()` pass;
`maxTransfers == 0` is never used to hide work. `cancel` is bus-silent, job
results are correlated by operation ID and consumed once, and fixed session
limits prevent unbounded loops. `watch`, `samplerate`, `stress`, `stress_mix`,
`stress_id`, `stress_reset`, `stress_busfreq`, and `soak` report
requested/completed/failure counts and terminal outcomes.

`samplerate` takes readiness from the acquisition's initial STATUS snapshot:
an extra STATUS read would clear the latched error flags and ERR_CHAN that the
acquisition reports. It waits for the selected channel's unread flag, since
global DRDY only marks the end of a sequential scan. Complete acquisitions with
no new conversion may repeat within one fixed per-sample deadline, with at most
one transfer per service pass. Transport errors terminate the session. It
accepts a sample only when the requested channel is selected, valid, fresh,
fault-free, and within the configured sensor-frequency bounds; its output
retains readiness snapshot and check-count evidence. It never busy-waits.
`newer_pending=1` alone does not reject a sample. The channel was unread
again at STATUS-after. The bit cannot date the conversion relative to
the LSB read or count overwritten results.
Acquisition output explicitly says `SEQUENTIAL_READOUT`, includes both STATUS
snapshots and all masks, and never claims simultaneous samples.

`last` and `last <channel>` retain the most recent complete batch with its
original frequency and bounds verdict, even after a profile commit or a
failed read. `result` shows the latest job and only that job's batch.
These [cached displays](../../docs/VALIDATION_STATUS.md#cached-sample-display)
use no I2C. `end` clears both caches. Use `freq desired` or `freq staged`
to evaluate a count against a different profile.

The serial loop reads at most 32 characters and accepts at most one complete
command per pass. A prompt is printed only after immediate work or a scheduled
operation reaches a terminal result, so pasted commands cannot force multiple
I2C callbacks into one pass.

## Boot output and the USB console

`setup()` schedules `init` at boot. The ESP32-S3 HWCDC path requests
a 4096-byte transmit buffer before `Serial.begin()` to reduce the risk
of blocking boot output when the port is closed.

A late opener may miss boot output. Use `result` to inspect the boot job
before starting another job. The [COM3 comparison](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/README.md#console-startup) used the
ESP32-S3 HWCDC path. It did not cover ESP32-S2 TinyUSB.

## Discovery and placeholders

`discover` (alias `scan`) cooperatively tests only the two legal LDC1612/LDC1614
strap addresses, `0x2A` and `0x2B`. Each candidate must return both expected
identity registers through normal combined reads; an unrelated ACK is never
reported as an LDC device. Address NACK and other transaction failures retain
their raw backend detail but remain generic transaction errors because ESP-IDF
5.5.5 reports an address NACK as the ambiguous `ESP_ERR_INVALID_STATE` value.
Discovery is explicit diagnostic owner policy, never automatic startup behavior
or authority to pulse a shared bus. Use controller-only `busrecover confirm`,
then `init`, when application policy has independent evidence that rebuilding
the controller is appropriate.

The example profile values, internal I2C pull-up setting, GPIO8/GPIO9 pins,
43 MHz internal-clock estimate, sensor-frequency bounds, and drive-current code
are placeholders. Replace and validate them against the exact board, LC tank,
target, and clock plan. Production hardware needs sized external pull-ups.

## Hardware evidence

Arduino runs include the older [F1 no-sensor checks](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/README.md#f1-reset-and-non-reset-checks) and F2
ESP32-S3 boards with the `esp32s3_likal_head` profile. See the
[gate and lifecycle results](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/README.md#extended-gates-and-lifecycle), [reset trials](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/README.md#mcu-resets) and
[two-channel soaks](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/README.md#two-channel-soaks) for the specific images, outcomes and limits.
