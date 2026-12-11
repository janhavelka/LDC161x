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
  The datasheet gives a minimum data hold time of 0, but an LDC1612 on the
  2026-12-04 bench board needed about 350 ns (see below).
- Read `DATAx_MSB` before `DATAx_LSB`. The MSB read latches the matching LSB
  and clears `UNREADCONVx` (pp. 47-48).
- A STATUS read clears the error bits, ERR_CHAN and DRDY and de-asserts INTB.
  It does not clear `UNREADCONVx` (bench check: two back-to-back reads gave
  `0x404C` then `0x000C`).
- Reset the chip with `RESET_DEV` (register `0x1C`, bit 15), never with the
  I2C general call, which reaches every device on a shared bus. The datasheet
  gives no wait after `RESET_DEV`. On the F2 LDC1612 bench an identity read
  immediately after the reset write passed 10/10 at 100 kHz and 10/10 at
  400 kHz; on the F1 LDC1614 fixture the first read after `RESET_DEV` failed,
  and that failure is still open
  ([Validation status](VALIDATION_STATUS.md#open-items), R2).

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
   and `DEVICE_ID` (`0x7F`, expect `0x3055`) with normal combined reads. Do not
   use `i2c_master_probe()`: it only checks for an address ACK and always uses
   100 kHz timing, so it proves nothing about the configured speed.
5. ESP-IDF 5.5.x returns `ESP_ERR_INVALID_STATE` for an address or data NACK
   as well as for several controller faults. Treat it as an ambiguous failed
   transaction, not as proof that the bus is broken. ESP-IDF 6.0.x returns
   `ESP_ERR_INVALID_RESPONSE` for a NACK instead; re-check the raw error
   codes whenever the ESP-IDF version changes.

### ESP32-S3 timing at 400 kHz

ESP-IDF derives the timing from the requested SCL frequency, and the driver
API cannot change it:

| Target | SDA hold at 400 kHz | SCL low at 400 kHz | LDC at 400 kHz without correction |
| --- | --- | --- | --- |
| ESP32-S3 | 1/8 of the period: 300 ns | 1.25 us | fails every transaction |
| ESP32-S2 | 1/4 of the period: 625 ns | 1.25 us | works |

On ESP32-S3 the hold time stays at or above 350 ns only up to 355 kHz. The
shared transport therefore corrects the timing. Its wrapper of the ESP-IDF
HAL function `_i2c_hal_set_bus_timing()` lets ESP-IDF program its normal
values. Then, on ESP32-S3 only, it raises the SDA hold to at least 500 ns
and the SCL low time to at least 1.35 us. The extra low cycles come out of
the SCL wait-high phase, so the nominal clock period does not change.

- Every build that compiles the transport must link with
  `-Wl,--wrap=_i2c_hal_set_bus_timing`. `platformio.ini` sets it in the
  common `[env]` build flags. `examples/esp_idf/basic/main/CMakeLists.txt`
  adds it with `target_link_libraries(${COMPONENT_LIB} INTERFACE ...)`.
  Without the flag, or if ESP-IDF renames the function, the link fails.
- The function has the same name and signature in ESP-IDF 5.5.5, 6.0.1,
  6.0.2 (the version CI pins) and 6.1. Recheck the wrapper whenever the
  pinned version changes.
- To confirm the wrapper is in a firmware image, list its symbols:
  `xtensa-esp32s3-elf-nm firmware.elf | grep i2c_hal_set_bus_timing` must show
  `__wrap__i2c_hal_set_bus_timing`.
- The correction applies to every device on that bus. The TMP117 and EEPROM
  on the bench bus worked at every setting tested.
- An application with its own bus owner needs the same correction, or an SCL
  clock of 355 kHz or less on ESP32-S3.

Bench evidence (2026-12-04, ESP32-S3 with a Likal_coils head: LDC1612 at
`0x2A`, TMP117 at `0x4B`, EEPROM at `0x54`). The SDA hold register counts
40 MHz cycles, and the hold time is the register value plus one cycle:

| SCL | SDA hold | LDC transactions | TMP117 and EEPROM |
| --- | --- | --- | --- |
| 355 kHz | 300 ns or 325 ns (forced) | 0/20 | all passed |
| 355 kHz | 350 ns (ESP-IDF default) | 20/20 | all passed |
| 360 kHz | 325 ns (ESP-IDF default) | 0/20 | all passed |
| 360 kHz | 350 ns | 20/20 | all passed |
| 400 kHz | 300 ns (ESP-IDF default) | 0/20; 0/50 with the new-master driver | all passed |
| 400 kHz | 350, 400, 500 or 600 ns | 20/20 each; 50/50 at 400 and 500 ns | all passed |
| 400 kHz | 500 ns with SCL low 1.35 us (the correction) | 50/50 | all passed |

With the correction at 400 kHz, every F2 sensor gate from `96399d8` to
`02dfa88`, the 12-hour soak on `776a20c` (2,849,714 transfers) and the
`02dfa88` 12-hour batch soaks (2,995,034 transfers on two boards) had zero
failed driver transfers with both examples. Apart from expected first
transfers after MCU-only resets, the only failure was one `apply` write NACK
in about 6,400 transfers in the `ef98803` cancel/deadline run, cause unknown,
with no bus capture ([Validation status](VALIDATION_STATUS.md#reported-hardware-evidence)).
This is evidence for two boards of one design with free-air coils, not a
qualification of other boards, cable lengths or pull-up values.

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
3. Run `probe`, `init`, `verify` (every register must match), `wake`, `read`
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

1. Check whether only the LDC fails while other devices on the same bus pass
   at the same speed. Do not use `i2c_master_probe()` or a zero-length scan
   for this: both always run at 100 kHz.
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
A build on a target is not hardware evidence for it; only ESP32-S3 has
hardware runs.

The native example has hardware evidence only on F2 (ESP32-S3): with ESP-IDF
v6.0.2, the `02dfa88` 12-hour two-channel batch soak, extended sensor gate
and lifecycle matrix ([report](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/20261210/batch-soak-12h-02dfa88-com3-com18.md)),
the `02dfa88` channel 2/3 rejection run, and the `ef98803` extended sensor
gate, lifecycle matrix, MCU-only reset and active-cancel/deadline runs
([report](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/20261208/gates-ef98803-com3-com18.md));
with ESP-IDF v6.0.1, the `1992a80` sensor gate and one-hour soak, and a
manual wake bench.
No other hardware behavior is claimed without target logs for the exact
variant, address, clock, sensor, INTB/SD wiring, deadline/fault procedure, and
soak configuration.
