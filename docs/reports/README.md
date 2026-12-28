# LDC161x bench evidence

For open issues and next tests see [findings and validation status](../VALIDATION_STATUS.md#open-items).
The [HIL guide](../HIL_VALIDATION.md) defines the procedure. Use the
[run index](#run-index) to look up a date or firmware revision and the
[archive inventory](#archive-inventory) to find file sizes and SHA-256 digests.

| Topic | Evidence |
| --- | --- |
| ESP32-S2 without sensors | [F1 reset and non-reset checks](#f1-reset-and-non-reset-checks) |
| ESP32-S3 bring-up | [Early sensor gates](#early-sensor-gates), [Console startup](#console-startup), [Wake sequences](#wake-sequences), [Bus timing](#bus-timing) |
| Configuration and recovery | [Extended gates and lifecycle](#extended-gates-and-lifecycle), [MCU resets](#mcu-resets), [Cancellation and deadlines](#cancellation-and-deadlines), [Channel rejection](#channel-rejection) |
| Sustained operation | [Single-channel soaks](#single-channel-soaks), [Two-channel soaks](#two-channel-soaks) |

**Evidence checked on 26 December 2026.** All six August pairs of JSON files and serial
transcripts were recovered from `695b572` and checked against the commands,
outcomes and counters. They cover 227 diagnostic or gate commands plus
32,186 soak commands. The 14 reports from December were checked against
source, runner plans and internal totals. The December bench archives
were unavailable for replay. Those figures remain reported results.

## Fixtures

| ID | Board | Device and sensors | Bus and stack |
| --- | --- | --- | --- |
| F1 | ESP32-S2 on COM8 | LDC1614 at `0x2A` without sensors | Arduino example, library 3.1.0. Two direct identity tests used separate instrumentation. |
| F2 | Two ESP32-S3 boards (QFN56 rev v0.2) on COM3 and COM18 | Likal_coils LDC1612 at `0x2A`, CH0 main and CH1 reference, 16+16-turn 12 mm PCB coils with 300 pF C0G tanks in free air, external 24 MHz CLKIN | Arduino `esp32s3_likal_head` on both boards. Native ESP-IDF only on COM3. |

The examples used the ESP-IDF new-master transport with SDA 8, SCL 9,
a nominal 400 kHz bus and a 50 ms transfer timeout unless a test changed
the settings. Arduino example runs used pioarduino 55.03.311, arduino-esp32
3.3.11 and ESP-IDF v5.5.5. Native F2 runs used ESP-IDF v6.0.1
(`c8ceed1` and `1992a80`) or v6.0.2 (`ef98803` and `02dfa88`).

The F2 gate and soak records identify library 4.0.0. Both `ef98803` and
`02dfa88` have the same driver, public headers and executable example
sources. Only comments in those sources changed between `v4.0.0` and `02dfa88`.

The F2 starting profile selects CH0/CH1 sequential, RCOUNT 6000, SETTLECOUNT
150, dividers 1, drive code 20 and bounds of 1.5–5.5 MHz. The native
build used `sdkconfig.defaults.usb_serial_jtag` and `sdkconfig.defaults.likal_head`.
INTB and SD were unused. The shared TMP117 at `0x4B` and EEPROM at `0x54`
were outside the dated LDC tests. The separate timing sweep included peer checks.

## Run index

The record links open the reviewed originals at `25ee457`. Dates are in
2026. A single time denotes the recorded end in UTC. The targets with known
revisions in this table reported clean source trees. A1 and A2 lack target build information.
F2 covers all December entries. Native means the ESP-IDF example.

| Record | Date and time (UTC) | Board and stack | Firmware | Test | Outcome |
| --- | --- | --- | --- | --- | --- |
| [A1](https://github.com/janhavelka/LDC161x/blob/25ee45751070c3b50281a925aad5df8160663613/docs/reports/20260804/transient-direct-identity-discriminator.md) | 2026-08-04 11:15:04 | F1 COM8 | Unknown | [Direct identity in failure state](#f1-reset-and-non-reset-checks) | `FAIL`, read address not acknowledged |
| [A2](https://github.com/janhavelka/LDC161x/blob/25ee45751070c3b50281a925aad5df8160663613/docs/reports/20260804/cold-start-direct-discriminator.md) | 2026-08-04 12:03:57 | F1 COM8 | Unknown | [Direct identity after power cycle](#f1-reset-and-non-reset-checks) | `FAIL` despite two `0x5449` reads |
| [A3](https://github.com/janhavelka/LDC161x/blob/25ee45751070c3b50281a925aad5df8160663613/docs/reports/20260804/comprehensive-no-sensor-5e3199e.md) | 2026-08-04 12:09:42 | F1 COM8 | `5e3199e` | [Default matrix](#f1-reset-and-non-reset-checks) | `FAIL` at `resetreapply` |
| [A4](https://github.com/janhavelka/LDC161x/blob/25ee45751070c3b50281a925aad5df8160663613/docs/reports/20260804/nonreset-exhaustive-e4d0436.md) | 2026-08-04 13:44:30 | F1 COM8 | `e4d0436` | [Matrix after MCU upload](#f1-reset-and-non-reset-checks) | `FAIL` at `discover` |
| [A5](https://github.com/janhavelka/LDC161x/blob/25ee45751070c3b50281a925aad5df8160663613/docs/reports/20260804/nonreset-exhaustive-post-rail-v2-e4d0436.md) | 2026-08-04 16:53:46 | F1 COM8 | `e4d0436` | [Matrix after rail cycle](#f1-reset-and-non-reset-checks) | `PASS` 187/187 |
| [A6](https://github.com/janhavelka/LDC161x/blob/25ee45751070c3b50281a925aad5df8160663613/docs/reports/20260804/one-hour-nonreset-e4d0436.md) | 2026-08-04 17:54:13 | F1 COM8 | `e4d0436` | [Non-reset soak](#f1-reset-and-non-reset-checks) | `PASS` 2,926 cycles |
| [D1](https://github.com/janhavelka/LDC161x/blob/25ee45751070c3b50281a925aad5df8160663613/docs/reports/20261204/sensor-hil-96399d8-com18.md) | 2026-12-04 18:57:19 | COM18 Arduino | `96399d8` | [First sensor gate](#early-sensor-gates) | `PASS` 82/82 |
| [D2](https://github.com/janhavelka/LDC161x/blob/25ee45751070c3b50281a925aad5df8160663613/docs/reports/20261205/wake-freshness-bench-com3.md) | 2026-12-05 | COM3 Arduino | `3623061`, `c52444c` | [Wake freshness](#wake-sequences) | Manual comparison |
| [D3](https://github.com/janhavelka/LDC161x/blob/25ee45751070c3b50281a925aad5df8160663613/docs/reports/20261205/boot-console-bench-com3.md) | 2026-12-05 | COM3 Arduino | `3623061`, `c52444c` | [Boot console](#console-startup) | Manual comparison |
| [D4](https://github.com/janhavelka/LDC161x/blob/25ee45751070c3b50281a925aad5df8160663613/docs/reports/20261205/sensor-hil-c52444c-com3.md) | 2026-12-05 16:31:05 | COM3 Arduino | `c52444c` | [Sensor gate](#early-sensor-gates) | `PASS` 82/82 |
| [D5](https://github.com/janhavelka/LDC161x/blob/25ee45751070c3b50281a925aad5df8160663613/docs/reports/20261205/sensor-soak-aborted-776a20c-com3.md) | 2026-12-05 20:47:40 | COM3 Arduino | `776a20c` | [Interrupted soak](#single-channel-soaks) | `FAIL` at transcript limit |
| [D6](https://github.com/janhavelka/LDC161x/blob/25ee45751070c3b50281a925aad5df8160663613/docs/reports/20261205/sensor-soak-12h-776a20c-com3.md) | 2026-12-05 about 20:48 to 2026-12-06 08:48:59 | COM3 Arduino | `776a20c` | [CH0 soak](#single-channel-soaks) | `PASS` 10,346 cycles |
| [D7](https://github.com/janhavelka/LDC161x/blob/25ee45751070c3b50281a925aad5df8160663613/docs/reports/20261207/wake-lsb-latch-bench-com3.md) | 2026-12-07 | COM3 native | `c8ceed1` | [Wake low words](#wake-sequences) | Manual comparison |
| [D8](https://github.com/janhavelka/LDC161x/blob/25ee45751070c3b50281a925aad5df8160663613/docs/reports/20261207/sensor-soak-1h-idf-1992a80-com3.md) | 2026-12-07 about 10:20 to 11:20:59 | COM3 native | `1992a80` | [CH0 soak](#single-channel-soaks) | `PASS` 1,479 cycles |
| [D9](https://github.com/janhavelka/LDC161x/blob/25ee45751070c3b50281a925aad5df8160663613/docs/reports/20261207/sensor-hil-arduino-1992a80-com3.md) | 2026-12-07 11:22:19 | COM3 Arduino | `1992a80` | [Sensor gate](#early-sensor-gates) | `PASS` 82/82 |
| [D10](https://github.com/janhavelka/LDC161x/blob/25ee45751070c3b50281a925aad5df8160663613/docs/reports/20261208/gates-ef98803-com3-com18.md) | 2026-12-08 15:45-16:06 | COM3 both, COM18 Arduino | `ef98803` | [Gates and lifecycle](#extended-gates-and-lifecycle) | Five passes, three earlier failures |
| [D11](https://github.com/janhavelka/LDC161x/blob/25ee45751070c3b50281a925aad5df8160663613/docs/reports/20261208/mcu-reset-ef98803-com3-com18.md) | 2026-12-08 15:50-15:59 (COM18) and 16:04-16:21 (COM3) | COM3 native, COM18 Arduino | `ef98803` | [MCU resets](#mcu-resets) | Eight retries in 80 trials |
| [D12](https://github.com/janhavelka/LDC161x/blob/25ee45751070c3b50281a925aad5df8160663613/docs/reports/20261208/cancel-deadline-ef98803-com3-com18.md) | 2026-12-08 15:53-16:04 | COM3 native, COM18 Arduino | `ef98803` | [Cancellation trials](#cancellation-and-deadlines) | One write error in 175 trials |
| [D13](https://github.com/janhavelka/LDC161x/blob/25ee45751070c3b50281a925aad5df8160663613/docs/reports/20261210/channel-reject-02dfa88-com3-com18.md) | 2026-12-10 15:46-15:51 | COM3 native, COM18 Arduino | `02dfa88` | [Channel rejection](#channel-rejection) | 2,200 expected rejections |
| [D14](https://github.com/janhavelka/LDC161x/blob/25ee45751070c3b50281a925aad5df8160663613/docs/reports/20261210/batch-soak-12h-02dfa88-com3-com18.md) | 2026-12-10 15:52 to 2026-12-11 03:58, gates 03:58–03:59 | COM3 native, COM18 Arduino | `02dfa88` | [Two-channel soaks](#two-channel-soaks) | Two soaks and four gates passed |

The host checkout and operator fields are separate from the target identity.

- A1–A2 used a dirty `4efeb5e` host, A3 a dirty `5e3199e` host and
  A4–A6 a dirty `e4d0436` host. The tooling labels were `Codex` for
  A1–A3 and `OpenAI Codex` for A4–A6.
- D1 used a clean `7cc8b84` host runner. D4–D6 and D8–D9 used exported
  copies with host checkout `unknown`. D1, D4, D6, D8 and D9 list
  `unattended bench session`. These tooling labels do not identify
  the person who handled the fixture.
- The `ef98803` and `02dfa88` images came from clean clones to exclude an
  unrelated local `idf_component.yml` edit. The latest reported firmware
  ran on COM3 with native ESP-IDF and on COM18 with Arduino. See the
  [release comparison](../VALIDATION_STATUS.md#release-state).

## F1 reset and non-reset checks

The six runs used `tools/ldc1614_hil_runner.py` with `--profile arduino --fixture no-sensor`.
The direct tests used `custom_reduced` plans with no reported runtime SDK.
Only the default matrix attempted RESET_DEV. Neither passing run qualifies
RESET_DEV, sensor performance or current firmware.

### Direct identity tests

Each diagnostic ran `transient_direct` alone with a 10 s timeout. The first
reported a free bus, ACKs on the write address and register pointer, then no ACK
on the repeated-start read address. The reported `0x0000` supplies no valid ID.
[Five more attempts](https://github.com/janhavelka/LDC161x/blob/d3b434a57a19354efb781340803e2061a5086fd8/docs/reports/20260804/transient-direct-identity-5x.serial.txt)
showed the same pattern. After a reported 10 s interruption to both rails, the
startup and command reads both reported all three ACKs and MANUFACTURER_ID
`0x5449`. The [reader also changed](https://github.com/janhavelka/LDC161x/blob/d3b434a57a19354efb781340803e2061a5086fd8/docs/VALIDATION_STATUS.md#L65-L74)
to preload the output latch. The comparison cannot isolate the effect of power cycling.

The runner accepted both commands, even the first with a successful `end`
status and a failed read. Both runs failed separate checks for the configured
address, channel count, clean target revision and runtime stack. Neither supplied DEVICE_ID or a wire capture.

### Two early stops

The default matrix used a 60 s command timeout, DTR on and RTS off.
The reduced matrices used `--skip-default-commands` and an explicit
187-command list with a 4 s timeout. Both plans used a stress count of 100.

- At `5e3199e` the first 14 commands passed. Discovery returned
  `0x5449` and `0x3055` at `0x2A`. Explicit `init` and `apply` used 26 and 24 transfers.
  Command 15, `resetreapply confirm`, passed the reset write but failed reading
  MANUFACTURER_ID at `0x7E` in `VERIFY_MANUFACTURER` (transfer 2 of 27).
  The result retained `PARTIAL_WRITE`. The [failure path](https://github.com/janhavelka/LDC161x/blob/5e3199eac9dce5700e30d04fbc02888009d12871/src/LDC1614.cpp#L679-L689)
  sets `DIRTY`. Reset completion is unknown. The runner skipped 176 commands.
- At `e4d0436`, after an [MCU upload with the LDC reportedly powered](https://github.com/janhavelka/LDC161x/blob/d3b434a57a19354efb781340803e2061a5086fd8/docs/VALIDATION_STATUS.md#L94-L101),
  `diag` showed `UNKNOWN` and one combined read had already failed. Eleven commands passed.
  Command 12, `discover`, failed at both addresses. The runner skipped 175 commands.
  A [prior run](https://github.com/janhavelka/LDC161x/blob/d3b434a57a19354efb781340803e2061a5086fd8/docs/reports/20260804/nonreset-exhaustive-5e3199e.serial.txt)
  and the [first rerun after a rail cycle](https://github.com/janhavelka/LDC161x/blob/d3b434a57a19354efb781340803e2061a5086fd8/docs/reports/20260804/nonreset-exhaustive-post-rail-e4d0436.serial.txt)
  read identity successfully but stopped at runner checks for `reg 0x7E` and `job`, respectively.

Both stops left invalid-input and channel-count checks without evidence.
The failed reads and discovery attempts at unused `0x2B` returned code 14,
detail 259. The [adapter](https://github.com/janhavelka/LDC161x/blob/5e3199eac9dce5700e30d04fbc02888009d12871/examples/esp32/I2cMasterTransport.cpp#L47-L60)
maps `ESP_ERR_INVALID_STATE` to `I2C_ERROR`. Without bus and rail captures,
the ACK phase, controller state, cause and need for a rail cycle remain uncertain.

### Reduced non-reset runs at `e4d0436`

The repeated matrix passed 187/187 checks after the rail cycle. Five explicit
`init` jobs used 26 transfers each. All 23 masked register comparisons passed,
including CONFIG `0x1481` against `0x3481` under `0xDFFF`. CH0–3 boundary edits
were discarded. The 35 expected refusals (commands 142–176) added no owner
transfers. The final `drv` covered 3,961 core attempts without failure since
rebinding at command 54. Discovery used separate counters.

`stress`, `stress_mix`, `stress_id` and `stress_busfreq` each completed 100/100.
Bus stress alternated 100/400 kHz and restored 400 kHz. The single CH0 read
was out of bounds. All 202 CH0 selections across `stress`, `stress_mix` and the
two-cycle CLI `soak` had errors and failed bounds. Self-test passed 37 checks
and skipped INTB observation and sensor quality.

The one-hour run used a separate 11/11 gate, a 4 s command timeout and
`--skip-default-commands --allow-reduced-soak-gate --include-long-soak --soak-duration-s 3600 --soak-cycle-delay-s 1`.
Each of 2,926 cycles ran `version`, `probe`, `status`, `sleep`, `wake`, `busrecover confirm`,
`state`, `init`, `wake`, `probe` and `drv`. Every controller rebuild left `UNKNOWN`,
followed by a 26-transfer initialization and a final `APPLIED_ACTIVE` state.
All 5,852 probes matched both IDs. STATUS always read `0x0208` (`al=1`).
The 32,186 post-gate commands added 99,484 core attempts (3,990 to 103,474).
Maximum latency was 32 ms. The runner saw no `FAIL` or `UNKNOWN` command results
or startup banners during reads. An unobserved reset remains possible.

## Early sensor gates

The early F2 gates used `tools/ldc161x_hil_runner.py`. Options for
`96399d8` were reconstructed from the command list and JSON fields.
Common settings included
`--channel-count 2 --expected-target esp32s3 --serial-dtr off --serial-rts off`,
`--include-mode-matrix --include-stress --include-reset-stress --include-busfreq-stress`,
a 4 s command timeout, and the listed `--profile`, `--port` and `--expected-firmware-commit`.
Both `1992a80` runs added `--require-run`. The IDF run specified `--expected-idf-version v6.0.1`
after a v6.0.2 asset download failed.

| Firmware | Profile and port | Gate | CH0 range (Hz) | CH1 range (Hz) | Gate-end `drv` attempts |
| --- | --- | --- | ---: | ---: | ---: |
| `96399d8` | arduino COM18 | 82/82 | 3,313,690–3,313,708 | 3,316,531–3,316,549 | 785 |
| `c52444c` | arduino COM3 | 82/82 | 3,380,859–3,385,584 | 3,369,141–3,371,148 | 853 |
| `776a20c` | arduino COM3 | 84/84 on both attempts | Unspecified | Unspecified | 840 on repeat |
| `1992a80` | arduino COM3 | 82/82 | 3,386,258–3,386,279 | 3,371,579–3,371,599 | 889 |
| `1992a80` | idf COM3 | 84/84 | 3,385,902–3,385,923 | 3,371,296–3,371,314 | 750 |

The listed core counters showed zero failures. Discovery uses a separate path.
The gates identified `0x5449` / `0x3055` at `0x2A`. Discovery did not confirm a
device at `0x2B`. On `1992a80`, Arduino detail 259 is ambiguous and IDF code 14
with detail 264 is consistent with a NACK. Neither identifies the failing byte.

- The 82 commands included discovery, `init` (two identity reads and 13 writes), `probe`,
  STATUS, sleep/wake and five explicit `verify` checks with 13/13 matches each.
  `selftest` also checked 13 registers and reported 26 passes and one skip in the
  standalone and IDF gates. Soak gates added `wake` and `drv`.
- The matrix sampled single CH0, single CH1 and sequential CH0+CH1, then restored
  and verified the compiled profile. The CLI accepted three samples per selected
  channel per mode as fresh, valid and within 1.5–5.5 MHz. Only four channel/mode
  combinations supplied first rows. Several `wake` commands had no sample check.
- `stress`, `stress_mix`, `stress_id`, `stress_reset` (RESET_DEV and replay) and
  `stress_busfreq` ran ten iterations each. The CLI also ran a 2 s `soak`.

On December 4, `run1` at 100 kHz failed at `samplerate 0 10` when the CLI rejected a
pending conversion on an otherwise acceptable sample. Revision `58e72ee` corrected
that check. The same recorded firmware ID, `8f80bf2` (unavailable locally), passed
the 21-command base in `run2-base`. The runner rejected dirty `a6f4389` at
`version` in `pre400k`. With the SDA-hold and SCL-low changes in `96399d8`, `run400k`
failed at `stress_mix` because the runner treated the pending bit as a sensor fault.
Runner `7cc8b84` corrected that check and the same firmware passed the repeat.

## Console startup

A COM3 script used esptool `--after watchdog_reset`, opened USB Serial/JTAG with
DTR and RTS off, then sent `color off`, `result` and `state` except when listening only.
`completed_ms` is terminal poll uptime. It does not measure initialization duration.

| Arduino firmware | Console timing | Observations |
| --- | --- | --- |
| `3623061` | Opened after boot, once after flash and once after watchdog reset | Both timed out at 4,138 ms with code 11, 1/15 transfers, `VERIFY_DEVICE` before reading `0x7F`, applied `UNKNOWN` |
| `3623061` | Opened 0.36 s after the reset command returned | 15/15 at 229 ms, `APPLIED_SLEEPING` |
| `c52444c` | Closed during boot | Both runs completed 15/15 at 140 ms, `APPLIED_SLEEPING` |
| `c52444c` | Opened 8 s after reset | Zero bytes during the 3 s listen window |

A blocked write to the 256-byte HWCDC transmit buffer could consume the 2,000 ms
deadline. The test recorded no per-write timing, rail state or bus waveforms.
`c52444c` requested 4,096 bytes before `Serial.begin()`. Boot output can still be lost.
The separate gate boot results were 15/15 at 110 ms on Arduino `c52444c` and
`1992a80`, and 15/15 at 308 ms on IDF `1992a80`. An earlier native IDF run on
clean `9db4e13` failed at `help`. `1992a80` added a prompt flush. The USB FIFO
state was unobserved. These tests cover neither ESP32-S2 TinyUSB nor UART.

## Wake sequences

The COM3 manual tests sent one CLI command at a time. On `3623061`, after
`init` and 13/13 register matches, STATUS after wake went from `0x404C` to
`0x000C`. Both unread flags remained set through sleep and two more STATUS
reads. DATA0_MSB and DATA1_MSB each read zero while asleep, leaving STATUS
`0x0004` then `0x0000`. After wake, STATUS read zero then `0x404C` about 0.2 s
later by operator estimate. CH0 and CH1 read `0241/0000` and `023F/0000` (hex).

`dded2b3` added MSB reads before wake. On `c52444c`, a three-transfer wake
gave STATUS `0x404C`, then sleep left `0x000C`. Immediately after another wake,
`read 0x03` returned STATUS-before zero, both data values zero and both samples
stale. At the next read, STATUS-before was `0x404C`, both fresh and valid masks
were `0x03` and CH0/CH1 were 3,385,581.94 / 3,371,147.54 Hz. The 109 ms
between terminal polls (60,093 and 60,202 ms) cannot date the first conversion.
Before the `776a20c` rename, `c52444c` displayed the pending-conversion
flag as `DATA_LOST`. This label does not establish a lost sample.
A further sleep/wake gave 5/5 CH0 samples at 3,385,581.94–3,385,601.07 Hz.

The IDF `c8ceed1` comparison began each case asleep with both unread flags set.
Commands were about 0.4 s apart. The first DATA pairs were read about 0.3 s
after wake. Each cell below gives CH0 then CH1 in hexadecimal MSB/LSB order.

| Before CONFIG wake write | First read | Next read |
| --- | --- | --- |
| Both MSBs only | `0241/0000`, `023F/0000` twice | `0241/DD0A`, `023F/5EC6` |
| No DATA reads, `wreg 0x1A 0x1681` | `0241/DD2D`, `023F/5F8A` | Unmeasured |
| MSB then LSB per channel via `reg` | `0241/DD3E`, `023F/5EC6` | Unmeasured |

The zero low words recurred only after the MSB-only sequence. One or two trials
per sequence cannot establish the chip's latch state or count intervening conversions.
`489bdd2` changed the [wake job](../../src/LDC161x.cpp) to read both words per
physical channel before CONFIG, five transfers on LDC1612 and nine on LDC1614.

All four initial channel/mode rows on `c52444c` and the completed `776a20c` gate implied
zero low words at 24 MHz, unity dividers and zero offset. On `c52444c`, CH0 and CH1
were 3,380,859.375 and 3,369,140.625 Hz, about 4.7 and 2.0 kHz below later rows.
The earlier `96399d8` gate used no drain and did not report this pattern.
On `1992a80`, the first Arduino rows implied `0xECCB` and `0x6AA5` in both modes.
The IDF first rows were 3,385,923.21 / 3,371,311.87 Hz in single modes and
3,385,902.46 / 3,371,296.41 Hz in sequential mode. Neither transcript review
reported a zero low word. Inferred low words cannot establish accuracy.

## Single-channel soaks

`--include-long-soak` used `--soak-duration-s` and `--soak-cycle-delay-s` as below,
with `--soak-sample-count 10` and `--sample-rate-channel 0` or equivalent defaults.
Each cycle ran `version`, `probe`, `verify`, `samplerate 0 10` and `drv` (required
`APPLIED_ACTIVE`), then delayed. The device used the sequential CH0/CH1 profile.

| Profile | Requested / delay (s) | Complete cycles | 13/13 verifies | Accepted CH0 | Pending rows | Last core attempts |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Arduino `776a20c` interrupted | 43,200 / 1 | 12,428 | 12,429 | 124,280 | 569 | 3,416,392 |
| Arduino `776a20c` repeat | 43,200 / 4 | 10,346 | 10,346 | 103,460 | 659 | 2,849,714 |
| IDF `1992a80` | 3,600 / 1 | 1,479 | 1,479 | 14,790 | 14,790 | 82,095 |

- The failed attempt hit the 128 MiB memory capture limit during cycle 12,429's
  `samplerate` at about 4 h 04 min uptime. The runner reported `serial_failure`
  and left the soak JSON at `NOT_RUN`. Counts come from the transcript tally.
  Accepted samples and the last counter cover complete cycles only. No device
  failure was recorded. Revision `0ae36e8` added streaming with
  `--raw-transcript-out`. The 128 MiB cap still applies without it.
- The repeat ran 43,200.0 s and 51,730 commands, adding 2,848,874 core attempts.
  Worst command latency was 0.11 s. Only the first sample after the gate's final
  wake (3,380,859.375 Hz) fell outside 3,385,511–3,385,744 Hz.
- IDF streamed to `hil1h.serial.txt` over 3,601.0 s and 7,395 commands, adding
  81,345 attempts. Worst command latency was 1.109 s. CH0 ranged from 3,385,814
  to 3,386,512 Hz. 150-cycle block medians rose from about 3,385,885 to 3,386,420 Hz
  in cycles 901–1,050 and ended near 3,386,276 Hz. Temperature and target
  position were unrecorded.

Both completed soaks reported matching identities, zero failed or unknown commands
and no partial cycles. All three had zero core failures and no detected startup
banners. An unseen reset remains possible.

`newer_pending=1` means the channel was unread again at STATUS-after. Every `1992a80` IDF
`samplerate` row had it, versus none in the `1992a80` Arduino gate. IDF
allowed one transfer per pass and delayed one tick at 100 Hz, with two waits
between MSB and STATUS-after. The CLI recorded 80 ms to terminal poll and
1,011–1,021 ms for ten samples. The driver's 8,675 µs frame estimate includes
8,002 µs conversion time across **both** channels plus wake, settling and switching.
These figures cannot time a conversion against LSB or count missed samples.

The soaks sampled CH0 only. These early runs do not qualify scan cadence, target
motion, accuracy, LDC1614, channels 2–3, `0x2B`, INTB, SD, owner `busrecover`,
shared traffic or production scheduling.

## Extended gates and lifecycle

The [runner](../../tools/ldc161x_hil_runner.py) used `--channel-count 2 --address 0x2A --expected-target esp32s3 --serial-dtr off --serial-rts off`.
Successful native gates added `--profile idf --expected-idf-version v6.0.2 --startup-delay-s 8`.

- The **124-command gate** used `--include-config-matrix --include-invalid-inputs --include-drive-tuning --sample-rate-count 20 --require-run`
  to check staged limits, read the drive setting and request 20 samples on CH0.
- The **185-command gate** added `--include-mode-matrix --include-stress --include-reset-stress --include-busfreq-stress`
  with `--sample-rate-channel 0`. It took three samples per selected channel
  in single and sequential modes, then 20 on CH0. All 32 passed freshness, validity
  and frequency checks in each completed gate.
- The **97-command lifecycle matrix** used `--fixture no-sensor --include-invalid-inputs`
  on populated F2 boards. It exercised raw writes, invalidation, `busrecover`,
  reset/reapply, `end`/`bind`, idle `cancel` and `read 0x01`, without a
  `samplerate` series. No stuck bus was induced.

All three plans bracketed 35 invalid inputs with `xfer reset` and `xfer assert 0 0 0 0`, followed by `state`.
Every run in the table passed. Each last `drv` showed zero failures. Sensor snapshots preceded `initdrive 0`.
Lifecycle snapshots count only the new binding after `end`/`bind`.

| Revision and stage | Board and stack | Commands passed | Last `drv` attempts | Sample range or rate |
| --- | --- | --- | --- | --- |
| `ef98803` extended | COM18 Arduino | 185/185 | 1,406 | 3,313,423–3,316,924 Hz |
| `ef98803` extended, repeat | COM3 Arduino | 185/185 | 1,386 | 3,371,005–3,385,798 Hz |
| `ef98803` extended, repeat | COM3 native | 185/185 | 830 | 3,371,007–3,385,798 Hz |
| `ef98803` lifecycle | COM3 native | 97/97 | 20 | — |
| `ef98803` lifecycle, repeat | COM18 Arduino | 97/97 | 20 | — |
| `02dfa88` before rejection | COM3 native | 124/124 | 163 | 9.9 Hz |
| `02dfa88` before rejection | COM18 Arduino | 124/124 | 631 | 124 Hz |
| `02dfa88` after soak | COM3 native | 185/185 | 830 | 3,370,182–3,385,082 Hz |
| `02dfa88` after soak | COM18 Arduino | 185/185 | 1,394 | 3,312,591–3,316,204 Hz |
| `02dfa88` lifecycle after soak | COM3 native | 97/97 | 20 | — |
| `02dfa88` lifecycle after soak | COM18 Arduino | 97/97 | 20 | — |

The `ef98803` gate reported drive code 20 (nominally 297 µA) without current measurement or coil tuning.
Three earlier attempts failed when the host classified an incomplete response.

- COM3 Arduino stopped at command 161, `decode status 0x10000`, ending at `<lsb>`.
- COM18 Arduino lifecycle stopped at command 82, `settle 0 65536`, ending at `<value>` and a newline.
- COM3 native stopped at command 1, `help`, after `stress_busfreq <count>` and a space. The effect of the repeat's 8 s startup delay was not isolated.

The [parser tests](../../tools/test_ldc161x_hil_runner.py) reproduce all three splits.
The old runner could mistake a chunk ending in `>` and optional whitespace for a prompt. All three repeats passed before [080aecc](https://github.com/janhavelka/LDC161x/commit/080aeccea4ef55c34d86ed5acb7ac1d28cb8e2d1)
required a prompt line. The `02dfa88` runner included that fix.

## MCU resets

At `ef98803`, `mcu_reset_test.py` alternated `stress_id 100000` and `soak 30 0x03`.
After a random 0.3–3.0 s it ran `esptool --before default-reset --after watchdog-reset chip-id`
with USB power connected. It reopened the port for `version`, `bus`, `drv`, `probe`, `wake`,
`samplerate 0 3`, `verify` and `drv`. A failed boot led to one explicit `init` before any `busrecover confirm`.

| Board and stack | Boot successes during identity stress | Boot successes during acquisition | Final checks passed |
| --- | --- | --- | --- |
| COM3 native | 20/20 | 20/20 | 40/40 |
| COM18 Arduino | 12/20 | 20/20 | 40/40 |

Of 80 boot initializations, 72 succeeded immediately. Eight stopped at transfer
one with code 14 `I2C_ERROR` and state `UNKNOWN`. One explicit `init` succeeded
in each case without `busrecover`. All 80 passed identity, wake, sampling and
masked 13-register checks. Reopening the native port left transfer counts unchanged.

SDA and SCL read high after all boot attempts. No rail or line capture covered reset. Whether a reset interrupted a transfer is unknown.
Board, port and stack varied together. These results cannot isolate the cause,
set a general retry bound or justify replaying an uncertain write.

## Cancellation and deadlines

At `ef98803`, `cancel_deadline_test.py` requested delayed cancellation of
`init`, `apply`, `resetreapply confirm` and `wake`, or short deadlines on the first
three. After the terminal result it compared driver attempt counts 1 s apart
and ran `init` and `wake`. Both counts agreed and `init` succeeded in every trial.

| Board | Cancel delay | Deadline | Trials | `CANCELLED` | `TIMED_OUT` | `SUCCESS` | `FAILED` | Reported after ≥1 transfer |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| COM3 native | 0–60 ms | 1–8 ms | 70 | 40 | 30 | 0 | 0 | 30 |
| COM3 native | 0–150 ms | 12–70 ms | 35 | 18 | 14 | 2 | 1 | 23 |
| COM18 Arduino | 0–10 ms | 1–8 ms | 70 | 8 | 13 | 49 | 0 | 21 |
| Total | — | — | 175 | 66 | 57 | 51 | 1 | — |

Only 123 trials ended in cancellation or timeout. The last column lacks an outcome breakdown.
On an already active device, `wake` can succeed without scheduling work.
Exact mid-job counts and electrical silence after completion remain unverified.

The [driver](../../src/LDC161x.cpp) retained prior state before a transfer or
partway through `init` identity checks. After a reset write it reported `UNKNOWN`
until both identity checks completed. Completing both checks can change `UNKNOWN`
to `DIRTY`. Interrupted replay left `DIRTY`. Cancellation during the wake drain
retained `APPLIED_SLEEPING`. No readback established device state at each stop.

The COM3 summary estimates about 6,400 transfers. After `sleep`, `apply 45` failed
at transfer two, the RCOUNT0 write (`0x08`). Code 14 `I2C_ERROR` with detail 264
(`ESP_ERR_INVALID_RESPONSE`) is consistent with a NACK. No capture identifies the cause or phase.
The result carried `PARTIAL_WRITE|INDETERMINATE_WRITE` and left `DIRTY`.
`apply_repeat_test.py` then recorded 300 successful `sleep`/`apply` cycles per board.
Each board's 3,900 transfers match 13 writes per replay ending asleep.

## Channel rejection

After reflashing `02dfa88`, both boards first passed the 124-command gates
[above](#extended-gates-and-lifecycle) with IDs `0x5449` and `0x3055`.
With CH0 and CH1 active, `channel_reject_test.py` ran 20 rounds per board.
Each round ran `xfer reset`, checked rejection text and absence of scheduled
work for 55 commands, then checked `profile show` and `xfer assert 0 0 0 0`.

| Inputs involving CH2 or CH3 | Rejection |
| --- | --- |
| `read` masks `0x04`, `0x08`, `0x0C`, `0x07`, `0x0B`, `0x0F` | Driver rejected unconfigured mask, `FAILED code=3` |
| Confirmed DATA2/3 reads (`0x04`–`0x07`), reads and confirmed writes of RCOUNT, OFFSET, SETTLECOUNT, CLOCK_DIVIDERS and DRIVE_CURRENT for CH2/3 | Driver reported register unavailable on LDC1612 |
| `timing` masks `0x04`, `0x08`, `0x0C` | Driver rejected unconfigured mask |
| `watch 0x04 1`, `stress 1 0x08`, `soak 1 0x0C` | CLI rejected session mask |
| `mode single 2`/`3`, `mode seq 3`/`4`, `rcount`, `settle`, `findiv`, `frefdiv`, `offset`, `drive`, `sensorbounds` | CLI refused staging before driver validation |
| `samplerate`, `initdrive`, `freq`, cached `last` | CLI printed usage |

All 2,200 rejections matched expectations, 1,100 per board, with zero counted
writes, combined reads or discovery attempts and no staged change. Both boards
remained `APPLIED_ACTIVE`, passed `verify`, returned fresh valid error-free data
on `read 0x03` and passed 20/20 samples per channel. CH0 and CH1 rates were
116 and 123 Hz on Arduino and 9.9 Hz each on native.

The report groups commands without listing all 55 invocations.
Mask checks also reject unselected physical channels. [Host tests](../../test/test_basic.cpp)
cover driver configuration rejection. No wire capture established bus silence.

## Two-channel soaks

Using the same `02dfa88` images, `batch_soak.py` started cycles for 12 hours
and let the last finish. Each `soak 300 0x03` waited 1 s after each completion
and required fresh, valid data on both channels throughout. Each `stress 2000 0x03`
required at least one valid reading per channel. Both checks rejected errors and
frequencies outside 1.5–5.5 MHz. Each cycle ended with masked `verify` and `drv`.

| Recorded measure | COM3 native | COM18 Arduino |
| --- | --- | --- |
| Cycles with successful 13-register check | 75/75 | 143/143 |
| Paced batches valid and fresh on both channels | 19,800 (264 per 300 s) | 42,900 (300 per 300 s) |
| Unpaced batches and throughput | 150,000 at 7.1 Hz | 286,000 at 757–762 Hz |
| Valid unpaced readings on CH0 / CH1 | 150,000 / 150,000 | 38,832 / 25,373 |
| Driver transfers during soak | 1,019,775 | 1,975,259 |
| CH0 range | 3,385,026–3,385,189 Hz | 3,312,587–3,312,733 Hz |
| CH1 range | 3,370,152–3,370,325 Hz | 3,316,160–3,316,303 Hz |

Both boards reported IDs `0x5449` and `0x3055` at startup and clean `02dfa88` with
`APPLIED_ACTIVE` before and after the soak. No cycle failed or triggered recovery.
Six transfers per batch and 13 per verification reconcile 62,700 paced
and 436,000 unpaced batches across 218 cycles with 2,995,034 driver transfers
and zero reported failures. All four [post-soak runs](#extended-gates-and-lifecycle) passed on the first attempt recorded.
Their counters exclude the soaks.

The [native loop](../../examples/esp_idf/basic/main/main.cpp) delays one tick per pass.
The native run reported pending conversions. Arduino totals cannot establish joint validity for unpaced batches.
[CLI statistics](../../examples/common/Ldc161xCli.cpp)
can include stale frequencies. These free-air runs leave target response, accuracy,
production scheduling, shared-bus load, INTB, SD and LDC1614 untested.

## Bus timing

This separate [4 December 2026 timing sweep](https://github.com/janhavelka/LDC161x/blob/25ee45751070c3b50281a925aad5df8160663613/docs/IDF_PORT.md#L129-L149)
comes from the ESP-IDF guide. It has no separate run report or per-trial
log available for review. The board used an ESP32-S3, an LDC1612 at
`0x2A`, a TMP117 at `0x4B` and an EEPROM at `0x54`. The times are nominal
settings derived from a 40 MHz clock. The peer observations apply to this
sweep alone. No independent waveform was available.

| SCL | SDA hold | LDC transactions | TMP117 and EEPROM |
| --- | --- | --- | --- |
| 355 kHz | 300 ns or 325 ns (forced) | 0/20 | all passed |
| 355 kHz | 350 ns (ESP-IDF default) | 20/20 | all passed |
| 360 kHz | 325 ns (ESP-IDF default) | 0/20 | all passed |
| 360 kHz | 350 ns | 20/20 | all passed |
| 400 kHz | 300 ns (ESP-IDF default) | 0/20 and 0/50 with the new-master driver | all passed |
| 400 kHz | 350, 400, 500 or 600 ns | 20/20 each and 50/50 at 400 and 500 ns | all passed |
| 400 kHz | 500 ns with SCL low 1.35 us (the correction) | 50/50 | all passed |

The reported settings bracket a change in outcome between 325 and 350 ns
on this fixture. They do not establish a universal 350 ns hold requirement
or a guaranteed 355 kHz speed limit. Recheck your own clock, pull-ups,
loading, SDK and controller.
See [the example timing correction](../IDF_PORT.md#esp32-s3-timing-at-400-khz).

## Archive inventory

The record column refers to the [run index](#run-index). Each row binds
a filename to its byte count and SHA-256 digest. The same filename can
occur in different revision directories. Only A1–A6 were independently
rechecked against the bytes.

### August files in Git history

Use `git show 695b572:docs/reports/20260804/<filename>` for the archived
bytes. At `9a86034` the JSON switched from embedded transcripts to separate
file references. The digests below refer to `695b572`. Earlier experiments
and generated files remain available through `d3b434a`.

<details>
<summary>A1–A6 · 12 verified JSON and transcript files</summary>

| Record | File | Bytes | SHA-256 |
| --- | --- | ---: | --- |
| A1 | `transient-direct-identity-discriminator.json` | 5,117 | `eeb1eb2d21816e6b36a3b1d5344c5ca0239e29e851bf1b1797bfda4fecf3f31d` |
| A1 | `transient-direct-identity-discriminator.serial.txt` | 260 | `5a077407dcea18561204b5670d12b3749eccdee693ff3649fc1a4680d5f67672` |
| A2 | `cold-start-direct-discriminator.json` | 5,310 | `2f691ec388a724a198fa19a9b20c5355ae6c5927bd07d80713d9463f7e2c5195` |
| A2 | `cold-start-direct-discriminator.serial.txt` | 421 | `d27579c4a55d31fbd93618e6fc07886b7789e07e3bfe08145590e4dac01438c7` |
| A3 | `comprehensive-no-sensor-5e3199e.json` | 71,848 | `d1dbccc834a55ccb47e83154caf305a30898e5a8cf7bd0a4556ccfc133463c9e` |
| A3 | `comprehensive-no-sensor-5e3199e.serial.txt` | 16,886 | `dad0953f871fb86dfbc811bb6e343eec2141d3eac82de9aec3331d41af7925f7` |
| A4 | `nonreset-exhaustive-e4d0436.json` | 67,192 | `14ebc1d52e909867c1214d256a94f0ac7666fcc7fac85818e9a5ecc91c90ce2f` |
| A4 | `nonreset-exhaustive-e4d0436.serial.txt` | 15,277 | `ddfc8aa01e995c22354671064b1b6081e695db7ba0f65e339f0bcba470953d8a` |
| A5 | `nonreset-exhaustive-post-rail-v2-e4d0436.json` | 120,081 | `3e1072692038388558df8502a51d3a338865a8ae86957e5a8f84fb352a86ddd2` |
| A5 | `nonreset-exhaustive-post-rail-v2-e4d0436.serial.txt` | 70,598 | `f28b766a10cc3409921859fd1f46afb89bbdac338a82d6ece2afef0226466a71` |
| A6 | `one-hour-nonreset-e4d0436.json` | 13,914 | `9677ee138162ee23b03b9ede1e9d51676661fbfb68b1d234430f0b86043cb6c9` |
| A6 | `one-hour-nonreset-e4d0436.serial.txt` | 8,519,028 | `788f9abd86e9f521062a15693d81825aa0d108e1046f4221135b0426b0011e39` |

</details>

### December bench files

The original records list these bench locations and gaps.

- D1–D4 list temporary bench files. D2 has hashes for `p01_bench_a.txt` and
  `p01_bench_clean.txt`. It also names `after_flash.txt` for `3623061`.
  D3 names `after_flash.txt`, `boot_nohost1.txt`, `boot_host1.txt`,
  `p03_nohost_1.txt`, `p03_nohost_2.txt` and `p03_latehost.txt` without
  sizes or hashes. D7 lacks a transcript name, size and digest.
- Under `C:\esp\build\hil` the directories were `ldc161x-776a20c` (D5–D6),
  `ldc161x-idf-1992a80` (D8), `ldc161x-arduino-1992a80` (D9),
  `ldc161x-ef98803` (D10–D12) and `ldc161x-02dfa88` (D13–D14).
- The later host scripts were under `scripts`. D10 names companion
  `.json` files for its `.raw.txt` logs without sizes or hashes.
  D14's `.cycles.jsonl` files contain one record per soak cycle.

<details>
<summary>D1–D9 · 14 files with recorded digests</summary>

| Record | File | Bytes | SHA-256 |
| --- | --- | ---: | --- |
| D1 | `run400k-b.json` | 75,718 | `568ea015e8b0f2e0eff85a656832daf583c2410c80dc6035e6defe6866b9d879` |
| D1 | `run400k-b.serial.txt` | 53,510 | `90cf819dfc9196a7672228d2e9ded58d6a49e347832e2782b8131ec935d37498` |
| D2 | `p01_bench_a.txt` | 4,311 | `d9f3cfec0c77048c31e3cc39d563ccb52629bc4faa344449904d2ed9d31e30f0` |
| D2 | `p01_bench_clean.txt` | 11,059 | `4dd97f86de2c248ce43937c1f6869f0f23a4cfab68d8e51d6f8b89847d1debbc` |
| D4 | `hil_c52444c.json` | 81,302 | `e942de5ec04d0e814b974ec62a30d6ddfdb8e70220c544380ed7c0bbbfa3b41f` |
| D4 | `hil_c52444c.serial.txt` | 59,048 | `d13c371aa24498e55b4aa39d1865635e9c5a5cf224b63a0c8c611efbc0981563` |
| D5 | `soak12h.json` | 83,897 | `9699e12cb16e21f79bbaf40a9f935d1160f1bbab3b80c0164aa3a83e02405b26` |
| D5 | `soak12h.serial.txt` | 134,217,664 | `964c0a7a695e9d0b3b7cdae37e712516a921236e2cb09bdaca909175905aa077` |
| D6 | `soak12h-b.json` | 83,361 | `b3fb989735cc2a742fc9b0b2301f6dff7f19eb20feffed6a36d61ddf87eb7314` |
| D6 | `soak12h-b.serial.txt` | 112,203,936 | `9019cd24312abf1fafecbe833d7eafce7af34ba653c4afd9bfbe615d872d0246` |
| D8 | `hil1h.json` | 81,952 | `89fcbb78bf68775177d607a4dc378d9496d32395476ddd94a57d3a45e3a178d5` |
| D8 | `hil1h.serial.txt` | 7,502,191 | `6c07dc1d80cb75260b2a426909a15041a42d3a6a407d0d77d369265e170bf57e` |
| D9 | `hil.json` | 82,020 | `a905a44b799c9e84e42de2d28194342dee19a2097029ce734d339dd3c5552c9c` |
| D9 | `hil.serial.txt` | 59,571 | `5d962e6995fb24b30e8ecd0e1922ab9b69af0e648271a741687bb57e7d99d5a6` |

</details>

<details>
<summary>D10–D12 · 22 files for ef98803, including the two images and failed attempts</summary>

| Record | File | Bytes | SHA-256 |
| --- | --- | ---: | --- |
| D10 | `arduino-gate-com18.raw.txt` | 95,038 | `439736cbb23e19c4583865793e0034f37f56c7efe9f78a99edd7a6a10b4105bd` |
| D10 | `arduino-gate-com3-r2.raw.txt` | 94,527 | `01998d3f83562b3e35c056f9a928b7d5d3d1cfbc2dda9d19ee6a6223661a3658` |
| D10 | `idf602-gate-com3-r2.raw.txt` | 83,804 | `38b6ed899eaadf43ddec5de728e14e7f6ff27518edeee61de84972425b2d33dc` |
| D10 | `idf602-lifecycle-com3.raw.txt` | 48,759 | `79db66afadc1bbe6080ff473f4d759702c926f16b21f71080cdab981296faffd` |
| D10 | `arduino-lifecycle-com18-r2.raw.txt` | 45,509 | `37e36072b907db35afba22ac190adc844e07a3c59e339c245d24051020a4ee8f` |
| D10 | `arduino-gate-com3.raw.txt` (failed attempt) | 71,201 | `7056ec9d24da0528a9a01fa7258458fc8d9ab95be7c7e43ad9b905a832c6c0c5` |
| D10 | `idf602-gate-com3.raw.txt` (failed attempt) | 10,559 | `fd1008c43459002c644fc786092cb235fc628b007b5d12ce4061a08118bd4762` |
| D10 | `arduino-lifecycle-com18.raw.txt` (failed attempt) | 44,044 | `89ce10e3a1675dca1709311f72282fd70b72ecad34100291e2cace18f3d29567` |
| D10 | `arduino.factory.bin` | 454,128 | `777bc146ef1aa5ccc2a7c74ad03ff158a33b8b1dcde9926cb5e8a741c32fbf76` |
| D10 | `idf602-app.bin` | 280,400 | `1e272ee4095cce34d1cd17a1329b0ef252d8b7a362896c7824bc028aad89ec64` |
| D11 | `mcu-reset-arduino-com18.json` | 18,776 | `8b1e24182c77c23ea2df43dd1d73053911e3e26da0c475d83e87f2b33ad029d0` |
| D11 | `mcu-reset-arduino-com18.raw.txt` | 253,755 | `71682445cb8950afcff3e62d67611b31b03b83835648cd7531e372e141043071` |
| D11 | `mcu-reset-idf-com3.json` | 18,790 | `9bedf9359555b3243e16fb0523d52eaf5fa5ae5121d02d76768118b903adbdb8` |
| D11 | `mcu-reset-idf-com3.raw.txt` | 206,331 | `d694ad80e6ec38b7918b8fe5ea49b96fe78524bef25952e878c27cca93c148b5` |
| D12 | `cancel-deadline-idf-com3.json` | 31,385 | `e43275834722a6038cebd7273aec28191a2bf479f2f868ab130c37af5c42b5e7` |
| D12 | `cancel-deadline-idf-com3.raw.txt` | 248,809 | `7e2d976f3b61067e8b640e1c4ac31a305797a13d19191b6b2b27bcafbe84ff8d` |
| D12 | `cancel-deadline-midjob-idf-com3.json` | 15,655 | `16e98b328fcf1b8dec0ad7702cddbe86653a7413c43ba4f0dcf48d54b33e5942` |
| D12 | `cancel-deadline-midjob-idf-com3.raw.txt` | 129,695 | `e7938de39905a0e8287892b622bb569fc89782dba6d985c71678ebf743fdbf56` |
| D12 | `cancel-deadline-arduino-com18.json` | 31,503 | `e0108a1180d891c30fc4e0fd472e939eca27e3b5e8e3511a144c5f7858182df2` |
| D12 | `cancel-deadline-arduino-com18.raw.txt` | 250,009 | `089742cc7bdb9ab1fe4866bba5716da1621c54ec530b6ce0ef2d9a6e51bb2f5a` |
| D12 | `apply-repeat-idf-com3.raw.txt` | 201,361 | `f137899e19aec5acb1eded72d98639b83dbc3d0670d49adc6a7f1675c4080d3c` |
| D12 | `apply-repeat-arduino-com18.raw.txt` | 198,460 | `1cc35d9e2f9d38c7f0463c36cbdd603ffa869bf8905fbea7051ab3618c2a44cd` |

</details>

<details>
<summary>D13–D14 · 22 files for 02dfa88</summary>

| Record | File | Bytes | SHA-256 |
| --- | --- | ---: | --- |
| D13 | `idf602-gate-com3.json` | 77,441 | `81f968c0dfba58a32f32e1528d39d3c5938ec5961b1d5a759291380db9d7d075` |
| D13 | `idf602-gate-com3.raw.txt` | 46,473 | `32f616d84182577c6401e88a990ca54ee82db7e18622746d75a27ef3690fcd22` |
| D13 | `arduino-gate-com18.json` | 88,560 | `cf48cfcda50cf81ba0f349ce4300068b86b6df16009a3fdc7fda711783f73f77` |
| D13 | `arduino-gate-com18.raw.txt` | 55,291 | `d49466baedd799bc1c007ba31eebb37fed24c704bcf4107ac4d071a0edf14083` |
| D13 | `chreject-idf-com3.json` | 3,913 | `e4ff9260c5baf9558bd3c3fe0ab001e5a3fe00e21a3cc9530e0a2f74f7d1787a` |
| D13 | `chreject-idf-com3.raw.txt` | 208,625 | `107942de0b273afd48b2dac5e2f740054dbabdd6e9a3490c04206b8ea15cb0db` |
| D13 | `chreject-arduino-com18.json` | 3,926 | `36fd5de6339f2e27749ae5563854162d13e87f013ebf07d380200b5c05973e49` |
| D13 | `chreject-arduino-com18.raw.txt` | 231,272 | `2a4d6d3632b789907475e701aa311389d377de1393b6cb905d8316382b533847` |
| D14 | `bsoak12h-idf-com3.json` | 1,751 | `a91f35b08bb208b739d2862f48cb13c6cd7fe9e14f7bf4c2051c098ff9b914f5` |
| D14 | `bsoak12h-idf-com3.cycles.jsonl` | 85,593 | `a87b84ca274307b96cc7560fdb08b3412769b82e7a68c2b2ba7666d8bda9d8f6` |
| D14 | `bsoak12h-idf-com3.raw.txt` | 219,506 | `26151e49e14980998fc75bd6eb9ec0aa3a18f1fa05770b77ebcebffe7f4a7abe` |
| D14 | `bsoak12h-arduino-com18.json` | 1,763 | `ce348e1eea874db84490b6fcf4f15c2f7bc3cb6d3cc7f2567143edbd92d7f636` |
| D14 | `bsoak12h-arduino-com18.cycles.jsonl` | 162,112 | `bda5270b1a96dd4b973a1fc77afcb0eab1358e044fba7915b895aecff4ffc4b7` |
| D14 | `bsoak12h-arduino-com18.raw.txt` | 408,226 | `1ca757eb9a5fd9a2d265c1122942f82d9bc0fbcd85c76c4883404547c49bcdbe` |
| D14 | `idf602-fullgate-com3.json` | 128,871 | `245eb93bd435d3e539b77c73584de79d7d321e135beca9a51882e589acb8d680` |
| D14 | `idf602-fullgate-com3.raw.txt` | 83,804 | `193b901f7dab0c192cf456205ebcbd948da63d7890cc3778588b529807993329` |
| D14 | `arduino-fullgate-com18.json` | 141,841 | `7c2c4c97c42f5ba941c12c11ebfdd97099e3f8be067f1f55ddb55b81dcf02735` |
| D14 | `arduino-fullgate-com18.raw.txt` | 94,731 | `8b6a1d29e09becec8364a10aeaa0b2c14c1a2d6e1865dfe7c202558caebb3074` |
| D14 | `idf602-lifecycle-com3.json` | 73,879 | `7a8daa9b00f27679a7b2857c910f8c4490f029d4ecfe88bb758c6651e1a6507b` |
| D14 | `idf602-lifecycle-com3.raw.txt` | 48,759 | `61627ba0110e99789f3a67d1ec9634acd3c06fd7b0987dcee93a781f102a45c4` |
| D14 | `arduino-lifecycle-com18.json` | 72,776 | `6d2b528fab6ebf02d1b95ca15155c6a60b1c8bf7444465ce284cf6f3a4c6a99a` |
| D14 | `arduino-lifecycle-com18.raw.txt` | 45,509 | `1096321a36aac61f8b8c0f2077abe1a4ba37055255dff7dd8c5382d6aa447e7d` |

</details>

## Retention

Add new runs to the index and the appropriate section. Follow the
[HIL evidence rules](../HIL_VALIDATION.md#evidence-rules). Keep raw
artifacts outside this tree and name the human operator for acceptance.
Retire a run only after a complete replacement on the same code and
when no current claim needs it. The superseded `a024e67` lifecycle
matrix and `ef98803` soaks interrupted by a host restart are available
with `git show 975010c:docs/reports/20261208/<name>.md`.
