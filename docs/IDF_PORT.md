# Native ESP-IDF integration

`examples/esp_idf/basic` is a native ESP-IDF diagnostic application, not a
production bus manager. It uses `app_main`, `driver/i2c_master.h`, one
application owner task, fixed C input/output buffers, `esp_timer`, FreeRTOS task
APIs, and native GPIO configuration. It contains no Arduino compatibility
facade, `String`, `Serial`, `Wire`, or `TwoWire`.

The example demonstrates the cooperative owner boundary:

- `Config` retains only non-owning I2C callbacks and optional bus-silent INTB
  observation;
- `bind()` validates the explicit address, variant, clock, channel, electrical,
  error, and timing profile with zero I2C;
- initialization and acquisition are scheduled with an operation ID and
  absolute 64-bit deadline;
- the fixed-memory local CLI exposes the same table-driven command, help,
  safety, result, and diagnostic-session contract as the Arduino example;
- the console owner drains only a fixed byte budget and calls `poll(now, 1)`,
  so input cannot starve jobs and one pass performs at most one physical driver
  callback; and
- terminal results are removed from the fixed FIFO exactly once.

The application owns bus creation/destruction, lock policy, callback timeout,
task scheduling, deadline, retry/backoff, device presence, health, SD/reset
GPIOs, shared-bus recovery, and physical validation. If it resets or recovers
the device or bus, it must call `invalidateAppliedState(reason)` with the
owner-observed cause and schedule complete initialization/replay before
acquisition.

Because the diagnostic has one driver-owning task, its transport does not add
a second mutex wait ahead of the native I2C timeout. Multi-task applications
must serialize before invoking the driver and include lock wait in their own
whole-request deadline.

The diagnostic `probe` session performs two identity reads and is not the
normal owner initialization path. Discovery, dump, verify, self-test, watch,
stress, sample-rate, and soak are bounded example-owned sessions rather than
production scheduling policy. The example's internal I2C pull-up setting,
GPIO8/GPIO9 pins, `0x2A` address, internal-clock estimate, and default
single-channel sensor profile are placeholders; the opt-in Likal head profile
fits only the F2 bench fixture. Production hardware needs sized external
pull-ups and a reviewed board profile.

## I2C procedure for the LDC1612/LDC1614 on ESP-IDF

This section is the procedure for driving the chip with the ESP-IDF
new-master driver (`driver/i2c_master.h`). The Arduino diagnostic uses the same
driver and the same shared transport, `examples/esp32/I2cMasterTransport.cpp`,
so everything here applies to both examples. Datasheet references are to TI
SNOSCY9A ([local copy](reference/LDC1614_datasheet.pdf)).

### What the chip requires on the bus

- 7-bit address `0x2A` with ADDR low, `0x2B` with ADDR high.
- Register write: START, address+W, register pointer, data MSB, data LSB,
  STOP (Figure 11). Register read: START, address+W, register pointer,
  repeated START, address+R, MSB, LSB, STOP (Figure 12). The device does not
  stretch the clock (section 7.5.1).
- Do not end a transaction early or put an extra pulse on SDA between START
  and the first address bit; either can corrupt that transaction and the next
  one (section 7.5.2).
- Fast mode up to 400 kHz. The SCL low time must be at least 1.3 us (p. 7).
  TI specifies a minimum data hold time of 0 µs. The SDA hold settings
  below describe one board and controller combination.
- Read `DATAx_MSB` before `DATAx_LSB`. The MSB read latches the matching LSB
  and clears `UNREADCONVx` (pp. 47-48).
- A STATUS read clears the error bits, ERR_CHAN and DRDY and de-asserts INTB.
  It does not clear `UNREADCONVx` (bench check: two back-to-back reads gave
  `0x404C` then `0x000C`).
- Reset the chip with `RESET_DEV` (register `0x1C`, bit 15), never with the
  I2C general call, which reaches every device on a shared bus. The datasheet
  gives no explicit delay here. F2 recorded successful ten-cycle reset
  and replay groups, without a measured write-to-read interval. On F1
  the first identity read after RESET_DEV failed. See
  [validation status](VALIDATION_STATUS.md#open-items), R2.

### Bus and device setup

1. Create one bus owner with `i2c_new_master_bus()`: `I2C_CLK_SRC_DEFAULT`,
   `glitch_ignore_cnt = 7`. Use sized external pull-ups on production
   hardware; the examples enable the internal ones only for bench use.
2. Add the LDC with `i2c_master_bus_add_device()`: 7-bit address and
   `scl_speed_hz` of 400 kHz or less. ESP-IDF reprograms the bus timing from
   this value at the start of every transaction. To change speed, remove the
   device handle and add a new one (the examples' `setFrequency()`).
3. Write a register with one `i2c_master_transmit()` of 3 bytes. Read a
   register with one `i2c_master_transmit_receive()`: 1 byte out, 2 bytes in.
   Give every call a finite timeout (the examples use 50 ms).
4. Identify the chip by reading `MANUFACTURER_ID` (`0x7E`, expect `0x5449`)
   and `DEVICE_ID` (`0x7F`, expect `0x3055`) with combined reads. An address
   probe alone cannot establish identity or a successful register read.
5. Check the synchronous transaction path for the exact SDK in use.
   When the transfer status is not `I2C_STATUS_DONE`, the branch in
   [ESP-IDF 5.5.5](https://github.com/espressif/esp-idf/blob/v5.5.5/components/esp_driver_i2c/i2c_master.c#L680-L687)
   sets `ESP_ERR_INVALID_STATE` (259). The corresponding branch in
   [6.0.1](https://github.com/espressif/esp-idf/blob/v6.0.1/components/esp_driver_i2c/i2c_master.c#L675-L682)
   and [6.0.2](https://github.com/espressif/esp-idf/blob/v6.0.2/components/esp_driver_i2c/i2c_master.c#L675-L682)
   sets `ESP_ERR_INVALID_RESPONSE` (264). Both are consistent with a NACK.
   Neither alone identifies the failing byte or proves a stuck bus.
   The example's `mapTransactionErr` maps both to `I2C_ERROR` and preserves
   the raw detail. Recheck the mapping on SDK changes.

### ESP32-S3 timing at 400 kHz

The example [transport](../examples/esp32/I2cMasterTransport.cpp#L34-L69)
wraps `_i2c_hal_set_bus_timing()`. It calls the SDK first. On ESP32-S3 it
then increases the programmed counts where needed to target at least
500 ns SDA hold and 1.35 µs SCL low. It subtracts extra low cycles from
the wait-high phase subject to a two-cycle minimum. Other targets,
including ESP32-S2, pass through unchanged.

These are programmed settings. With a nominal 50% duty cycle at 400 kHz,
half a period is 1.25 µs, below the specified 1.3 µs minimum low time.
Successful register reads alone cannot establish electrical compliance.
Measure the actual timing at the LDC for each board and clock.

- Every build that compiles the transport must link with
  `-Wl,--wrap=_i2c_hal_set_bus_timing`. `platformio.ini` sets it in the
  common `[env]` build flags. `examples/esp_idf/basic/main/CMakeLists.txt`
  adds it with `target_link_libraries(${COMPONENT_LIB} INTERFACE ...)`.
  Verify the linked image after toolchain or SDK changes. The wrapper
  depends on a private HAL symbol and its signature.
- Check for `__wrap__i2c_hal_set_bus_timing` in the output of
  `xtensa-esp32s3-elf-nm firmware.elf`. Check the call path as well.
- The link option applies across the image. Qualify other devices and
  controllers using the wrapped path.

The following table preserves a 4 December 2026 timing sweep recorded in
this guide for an ESP32-S3, an LDC1612 at `0x2A`, a TMP117 at `0x4B` and an
EEPROM at `0x54`. The sweep used nominal settings derived from a 40 MHz
clock. No independent waveform or per-trial log was available for review.
The peer results are from this sweep only. The dated LDC gates do not
exercise those peers.

| SCL | SDA hold | LDC transactions | TMP117 and EEPROM |
| --- | --- | --- | --- |
| 355 kHz | 300 ns or 325 ns (forced) | 0/20 | all passed |
| 355 kHz | 350 ns (ESP-IDF default) | 20/20 | all passed |
| 360 kHz | 325 ns (ESP-IDF default) | 0/20 | all passed |
| 360 kHz | 350 ns | 20/20 | all passed |
| 400 kHz | 300 ns (ESP-IDF default) | 0/20; 0/50 with the new-master driver | all passed |
| 400 kHz | 350, 400, 500 or 600 ns | 20/20 each; 50/50 at 400 and 500 ns | all passed |
| 400 kHz | 500 ns with SCL low 1.35 us (the correction) | 50/50 | all passed |

The reported settings bracket a change in outcome between 325 and 350 ns
on this fixture. They do not establish a universal 350 ns hold requirement
or a guaranteed 355 kHz speed limit. Recheck your own clock, pull-ups,
loading, SDK and controller.

In the separate F2 Arduino `776a20c` run, `drv` rose from 840 at gate end
to 2,849,714 at soak end. The `02dfa88` two-board soaks reported 2,995,034
attempts with zero recorded failures. Other `ef98803` trials included
eight first-transfer failures following MCU resets and one COM3 `apply`
write error (detail 264). No analyzer capture identifies their causes.
See [validation status](VALIDATION_STATUS.md#reported-hardware-evidence).

### Building the native example

The example adds the repository root as an extra component directory. ESP-IDF
names that component after the directory, and `main` requires `LDC161x`, so
the checkout directory must be named `LDC161x`. In a checkout with any other
name, configuration fails with `Failed to resolve component 'LDC161x'`. A
directory junction does not help, because ESP-IDF resolves the real path.

Give each target its own build directory and `sdkconfig`, so that a build for
one target does not reuse the other target's configuration. Run from
`examples/esp_idf/basic`, so that both relative paths resolve to the same
directory:

```sh
idf.py -B build/idf-s3 -D IDF_TARGET=esp32s3 -D SDKCONFIG=build/idf-s3/sdkconfig build
idf.py -B build/idf-s2 -D IDF_TARGET=esp32s2 -D SDKCONFIG=build/idf-s2/sdkconfig build
```

CI builds ESP32-S2, ESP32-S3 and ESP32-P4 with the ESP-IDF version pinned
in `.github/workflows/ci.yml` (6.0.2). On 2026-12-10 the default profile
also built locally for ESP32, ESP32-C3 and ESP32-C6 with ESP-IDF 6.0.2,
and for ESP32-P4 and the preview target ESP32-S31 with ESP-IDF 6.1
(`idf.py --preview`). The
[example guide](https://github.com/janhavelka/LDC161x/blob/main/examples/esp_idf/basic/README.md) describes the
`sdkconfig.defaults.*` overlays for a USB Serial/JTAG console and the F2
bench profile.

### Bring-up and verification on hardware

1. Flash the board and open its console at 115200 baud without toggling
   DTR or RTS. Some ESP32-S3 boards enter the ROM loader on a USB reset. Flash
   those with `esptool.py --after watchdog_reset` so the application starts
   after flashing.
2. Run `version` and check `firmware_git`, `firmware_status=clean`, `target`,
   `idf_version` and `frequency_hz`. Run `bus` and expect `sda_level=1
   scl_level=1` with the bus idle.
3. Run `probe`, `init`, `verify` (check masked readback), `wake`, `read`
   and `samplerate <channel> 10`. Every command must end with
   `outcome=SUCCESS`.
4. Run `xfer stats` and require `failures=0`.
5. Run the HIL runner on clean firmware. The [HIL guide](HIL_VALIDATION.md)
   defines acceptance. Example for the native example on a two-channel
   ESP32-S3 fixture (use `--profile arduino` without `--expected-idf-version`
   for the Arduino example):

```sh
python tools/ldc161x_hil_runner.py --profile idf --port COMx \
  --channel-count 2 --expected-target esp32s3 --expected-idf-version v6.0.2 \
  --expected-firmware-commit SHA --operator NAME --board BOARD \
  --serial-dtr off --serial-rts off --include-mode-matrix \
  --include-stress --include-reset-stress --include-busfreq-stress \
  --require-run --json-out hil.json --raw-transcript-out hil.serial.txt
```

### If transactions fail at one bus speed

1. Compare complete register transactions to the LDC and other devices
   at the same requested speed. An address-only scan cannot test the
   repeated START or the data phase.
2. Step the LDC device speed (`busfreq` in the CLIs) and find the highest
   speed that passes.
3. After one transaction, read the timing that ESP-IDF actually programmed:
   `I2C0.sda_hold.sda_hold_time`, `I2C0.scl_low_period.scl_low_period` and
   `I2C0.scl_high_period` from `soc/i2c_struct.h`.
4. Change one timing value at a time in a separate test application. The
   bench test used the legacy driver's `i2c_set_data_timing()` for the hold
   time, then confirmed the result through the wrapper above. The legacy
   driver cannot be linked together with the new-master driver.

## Source-boundary checks

Run source-boundary guards after changing the example:

```sh
python tools/check_idf_example_contract.py
python tools/check_core_timing_guard.py
```

The checker parses the ESP-IDF `SRCS` list, scans compiled sources and local
headers, and compares the local command table against the host-only CLI
manifest and Arduino implementation. The IDF build never compiles the Arduino
or common CLI source. The checker does not replace an `idf.py` build.
Maintained CI builds ESP32-S2, ESP32-S3 and ESP32-P4 with the pinned IDF
version recorded in the workflow, and `idf_component.yml` declares the
matching `idf: ">=6.0.0"` component floor. The ESP-IDF component is target-independent by decision (2026-12-10): it
is meant for ESP32-S2, ESP32-S3, ESP32-P4, ESP32-S31 and the other ESP-IDF
targets, and `idf_component.yml` therefore declares no `targets`.
The [native hardware reports](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/README.md) cover only F2 on COM3
(ESP32-S3, LDC1612). ESP-IDF v6.0.1 runs include the `c8ceed1` wake
comparison and the `1992a80` gate and CH0 soak. ESP-IDF v6.0.2 runs
include `ef98803` and `02dfa88` gates, lifecycle checks and selected
reset, cancellation, deadline, channel rejection and soak tests.
The separate F1 ESP32-S2 runs used Arduino. A target build adds no
physical test coverage.
