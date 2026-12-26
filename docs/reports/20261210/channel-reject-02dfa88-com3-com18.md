# LDC1612 channel 2 and 3 rejection, with sensor gates (`02dfa88`)

| Item | Value |
| --- | --- |
| Verdict | The script reported 2,200 expected rejections over 40 rounds with zero counted transfers in the rejection windows. Both 124-command sensor gates passed. |
| Runs (UTC) | 2026-12-10 15:46-15:51 |
| Firmware | Clean `02dfa88`, library 4.0.0. The driver and example sources match `ef98803`. Only comments changed in those sources since `v4.0.0`. The runner source at `02dfa88` includes the prompt fix. A clean clone avoided an unrelated local `idf_component.yml` edit. |
| Images | COM3: `examples/esp_idf/basic` with ESP-IDF v6.0.2, `sdkconfig.defaults.usb_serial_jtag` and `sdkconfig.defaults.likal_head`. COM18: `01_basic_bringup_cli`, environment `esp32s3_likal_head`, pioarduino 55.03.311, arduino-esp32 3.3.11, ESP-IDF v5.5.5 |
| Fixture | Both F2 boards: LDC1612 at `0x2A`, CH0 main coil, CH1 reference coil, 24 MHz CLKIN, free air, 400 kHz, 50 ms transfer timeout ([fixtures](../README.md#fixtures)) |
| Before the runs | Both boards had run another project's firmware. Both were reflashed with the images above; the gates were the first commands after boot |

## Sensor gates

Runner options: `--channel-count 2 --address 0x2A --expected-target esp32s3
--serial-dtr off --serial-rts off --include-config-matrix
--include-invalid-inputs --include-drive-tuning --sample-rate-count 20
--require-run`; the native run adds `--profile idf --expected-idf-version
v6.0.2 --startup-delay-s 8`. This is the
[`ef98803` gate](../20261208/gates-ef98803-com3-com18.md) without the mode
matrix and the protocol, reset and bus-frequency stress groups.

| Run | Board | Commands | Last `drv` snapshot | CH0 sample rate (20 samples) |
| --- | --- | --- | --- | --- |
| Native ESP-IDF 6.0.2 gate | COM3 | 124/124 | 163, 0 failures | 9.9 Hz |
| Arduino gate | COM18 | 124/124 | 631, 0 failures | 124 Hz |

The last `drv` snapshot preceded `initdrive 0` on each stack.
Both runs parsed the firmware identity `02dfa88` clean and MANUFACTURER_ID
`0x5449`, DEVICE_ID `0x3055`.

## Channel 2 and 3 rejection

The temporary host script was `channel_reject_test.py`. The bound
profile was LDC1612 with CH0 and CH1 selected and applied
(`APPLIED_ACTIVE`). Each of 20 rounds per board started with `xfer reset`.
The script checked rejection text and absence of scheduled work for 55
commands involving unavailable channels or modes. It then checked
`profile show` for staged changes and `xfer assert 0 0 0 0` for write,
write-read and discovery counts. The table groups command families.
The summary does not enumerate all 55 invocations or establish that each
argument was tested on both unavailable channels.

| Command families | Rejected by | Rejection |
| --- | --- | --- |
| `read 0x04`, `0x08`, `0x0C`, `0x07`, `0x0B`, `0x0F` | driver, `startAcquire()` | `INVALID_PARAM`, "Acquisition mask must be configured and nonzero"; `read` result `FAILED code=3` |
| `reg` of DATA2/DATA3 (`0x04`-`0x07`, with `confirm`), RCOUNT2/3, OFFSET2/3, SETTLECOUNT2/3, CLOCK_DIVIDERS2/3, DRIVE_CURRENT2/3 | driver, `readRegister16()` | `INVALID_PARAM`, "Register is unavailable on LDC1612" |
| `wreg ... confirm` of the ten channel 2/3 configuration registers | driver, `writeRegister16()` | `INVALID_PARAM`, "Register is unavailable on LDC1612" |
| `timing 0x04`, `0x08`, `0x0C` | driver timing helper | `INVALID_PARAM`, "Timing mask must be configured and nonzero" |
| `watch 0x04 1`, `stress 1 0x08`, `soak 1 0x0C` | example CLI session | `INVALID_PARAM`, "Session mask must be configured" |
| `mode single 2`/`3`, `mode seq 3`/`4`, `rcount`, `settle`, `findiv`, `frefdiv`, `offset`, `drive`, `sensorbounds` on channel 2 or 3 | example CLI staging | "channel N is unavailable on LDC1612" or "LDC1612 sequential mode supports exactly 2 channels" |
| `samplerate`, `initdrive`, `freq`, `last` (batch cached) on channel 2 or 3 | example CLI parsing | usage text |

| Board | Rounds | Negative commands | Rejection text mismatches | Rounds with a counted transfer | Staged profile changed |
| --- | ---: | ---: | ---: | ---: | ---: |
| COM3, native ESP-IDF 6.0.2 | 20 | 1,100 | 0 | 0 | 0 |
| COM18, Arduino | 20 | 1,100 | 0 | 0 | 0 |

After the rounds, on both boards: the state stayed `APPLIED_ACTIVE` with no
staged change, `verify` passed, `read 0x03` returned a CH0+CH1 batch valid and
fresh on both channels without error, and `samplerate 0 20` and
`samplerate 1 20` passed 20/20 (Arduino 116 and 123 Hz; native 9.9 Hz).

## What it shows and what it does not

- The [driver](../../../src/LDC161x.cpp) rejects unavailable registers
  for LDC1612. Acquisition and timing require a subset of the configured
  mask. Those mask checks alone cannot distinguish an unavailable channel
  from an unselected physical one.
- The [Arduino](../../../examples/common/Ldc161xCli.cpp) and
  [ESP-IDF](../../../examples/esp_idf/basic/main/Ldc161xIdfCli.cpp)
  examples reject the staged inputs before driver configuration validation.
  The zero counts refer to the instrumented transfer paths during each
  rejection window. No bus capture verifies electrical silence.
- [Native tests](../../../test/test_basic.cpp) reject an LDC1612 profile
  with CH2 selected. The bench did not test LDC1614 or sensor operation
  on CH2 or CH3.

## Raw files

The original report lists the bench archive at
`C:\esp\build\hil\ldc161x-02dfa88\` with scripts under `scripts\`.
The archive was unavailable for this review. Sizes and hashes below are
the original records.

| File | Bytes | SHA-256 |
| --- | ---: | --- |
| `idf602-gate-com3.json` | 77,441 | `81f968c0dfba58a32f32e1528d39d3c5938ec5961b1d5a759291380db9d7d075` |
| `idf602-gate-com3.raw.txt` | 46,473 | `32f616d84182577c6401e88a990ca54ee82db7e18622746d75a27ef3690fcd22` |
| `arduino-gate-com18.json` | 88,560 | `cf48cfcda50cf81ba0f349ce4300068b86b6df16009a3fdc7fda711783f73f77` |
| `arduino-gate-com18.raw.txt` | 55,291 | `d49466baedd799bc1c007ba31eebb37fed24c704bcf4107ac4d071a0edf14083` |
| `chreject-idf-com3.json` | 3,913 | `e4ff9260c5baf9558bd3c3fe0ab001e5a3fe00e21a3cc9530e0a2f74f7d1787a` |
| `chreject-idf-com3.raw.txt` | 208,625 | `107942de0b273afd48b2dac5e2f740054dbabdd6e9a3490c04206b8ea15cb0db` |
| `chreject-arduino-com18.json` | 3,926 | `36fd5de6339f2e27749ae5563854162d13e87f013ebf07d380200b5c05973e49` |
| `chreject-arduino-com18.raw.txt` | 231,272 | `2a4d6d3632b789907475e701aa311389d377de1393b6cb905d8316382b533847` |
