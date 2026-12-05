# Arduino diagnostic bring-up CLI

This PlatformIO/Arduino example demonstrates the v3 cooperative owner contract.
It is diagnostic firmware, not a production bus manager or hardware-validation
claim.

## Build and first checks

Edit the board pins and `makeDefaultConfig()` for the installed chip, reference
clock, and sensors before flashing. From the repository root on Windows:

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

The bus runs at 400 kHz on both targets. On ESP32-S3, ESP-IDF holds SDA for
only 1/8 of the SCL period after each falling clock edge (300 ns at 400 kHz)
and gives no API to change it. The LDC1612 on the bench board needed about
350 ns and failed every transaction above 355 kHz. The shared transport in
`examples/esp32/I2cMasterTransport.cpp` therefore raises the S3 hold time to
500 ns and the SCL low time to the datasheet's 1.3 us minimum (with margin)
through a linker wrap of an ESP-IDF HAL function. Both builds pass
`-Wl,--wrap=_i2c_hal_set_bus_timing`; without it the link fails. An
application with its own ESP32-S3 bus owner needs the same correction or a
bus clock of 355 kHz or less. The
[ESP-IDF I2C procedure](../../docs/IDF_PORT.md#i2c-procedure-for-the-ldc1612ldc1614-on-esp-idf)
covers bus setup, this correction, bring-up and failure diagnosis.
Building alone does not flash hardware. For a prepared fixture, add
`--target upload --upload-port "<port>"` to the selected build command, then
open its serial monitor at 115200 baud.

Capture `version`, `cfg`, `probe`, `init`, `verify`, and `wake` before collecting
sensor results. All must complete successfully. `init` leaves the chip asleep;
`verify` reads back the persistent configuration. Use `samplerate 0 10` for a
configured channel 0 sensor, or the no-sensor HIL matrix when no coil is fitted.
The [HIL guide](../../docs/HIL_VALIDATION.md) defines fixture setup, clean firmware
identity, and acceptance. A terminal prompt alone is not a passing result.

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
the diagnostic's device handle, deletes/recreates its sole owned bus, and
recreates the device handle. It does not pulse SCL, line-clear, or use an
address-only probe as evidence that the LDC recovered. The command reports only
controller-resource reconstruction; full `init` identity and replay remains
mandatory. The repository pins pioarduino
`55.03.311`; COM8 reproduced the open ESP-IDF post-NACK
`ESP_ERR_INVALID_STATE` failure on this pin. Do not treat `busrecover` as
guaranteed recovery until the complete recovery/replay gate passes, and do not
upgrade without repeating combined-read and post-NACK tests on real LDC
hardware. A production shared-bus owner must coordinate and rebuild all of its
registered device handles; this single-device diagnostic cannot supply that
product policy.

The maintained ESP32-S2 PlatformIO profile uses its internal USB CDC upload
path: one automatic bootloader entry, port re-enumeration, no redundant
pre-flash reset, and return to the application. The upload command also
suppresses esptool's Unicode progress bar so Windows console encoding cannot
interrupt the flash. Routine firmware updates must not require operator reset
cycles.

Type `help` for the canonical, colored command reference. It is generated from
the same fixed command manifest used to check Arduino/ESP-IDF parity and groups
the command surface by purpose. Repository contract checks separately
associate each row with its execution class, safety class, fixture requirement,
and stable evidence keys. `color off` emits the same help without ANSI escapes
for logs and parsers; `verbose 1` adds bounded per-step diagnostics without
changing scheduling. `version` reports library and firmware identity and `bus`
reports the owner bus, pins, levels, address, and speed.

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
  optional application-owned shutdown-pin control through `sd`.

Profile setters only change a fixed-size staged copy and perform no I2C. Use
`profile validate`, put verified hardware to sleep, then run
`profile commit confirm`; the commit changes desired state but still performs
no I2C. `apply` writes the complete profile and leaves the chip asleep; use
`verify` for register readback and `wake` before acquisition. `addr` and
`variant` are intentional build-profile facts: change `makeDefaultConfig()` in
`main.cpp` and the `board::` constants in `examples/common/BoardConfig.h`, end,
rebuild, and bind instead of changing the live transport identity from the CLI.
The accepted `error` fields are `data-under`, `data-over`, `data-watchdog`,
`data-amplitude-high`, `data-amplitude-low`, `status-under`, `status-over`,
`status-watchdog`, `status-amplitude-high`, `status-amplitude-low`,
`status-zero-count`, and `data-ready`; `errors show|all|none` handles the whole
set.

Commands that may mutate hardware, invalidate trust, reconstruct the bus, or
perform broad/raw destructive reads require the literal `confirm` token as
shown in `help`. The explicit semantic `status`, `status_raw`, `ready`, and
acquisition commands do not require confirmation; they retain and print their
destructive STATUS evidence. Raw register writes make the applied configuration
unknown and must be followed by complete `init` before trusted acquisition.
The diagnostic `verify` command does not restore applied-state trust.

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
`newer_pending=1` is reported but does not reject a sample: it means a newer
conversion completed after the coherent DATA MSB/LSB read and nothing was
lost. It cannot detect an unread conversion overwritten before the read.
Acquisition output explicitly says `SEQUENTIAL_READOUT`, includes both STATUS
snapshots and all masks, and never claims simultaneous samples.

The serial loop reads at most 32 characters and accepts at most one complete
command per pass. A prompt is printed only after immediate work or a scheduled
operation reaches a terminal result, so pasted commands cannot force multiple
I2C callbacks into one pass.

`setup()` schedules `init` at boot, and the boot `init` must not depend on a
host reading the console. On ESP32-S3 the console is the USB Serial/JTAG port
(HWCDC). While USB is enumerated but no application has the port open,
arduino-esp32 3.3.x still reports the port as connected. When its transmit
buffer is full, each write waits up to 20 x 100 ms and is then dropped. With
the core's 256-byte default buffer, the boot banner filled it, and the
`CLI scheduled` line of the boot `init` then used the job's whole 2000 ms
deadline: the boot `init` ended `TIMED_OUT` after one transfer.
`board::initSerial()` therefore sets a 4096-byte buffer before
`Serial.begin()`. The boot output up to the `init` result is about 1 KB, so no
boot write waits for a host. A host that opens the port after boot does not
receive that output (on the Windows bench, a port opened 8 s after boot
received nothing); read the boot `init` outcome with `result`. The write timeout keeps
the core default; a zero timeout would drop lines whenever the buffer fills
while a host reads. After boot the CLI prints only in response to commands.
The ESP32-S2 profile's TinyUSB console discards writes while DTR is low instead
of waiting, so it does not stall without a host.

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
