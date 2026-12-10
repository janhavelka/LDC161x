# Extended sensor gates and lifecycle matrices on both stacks (`ef98803`)

| Item | Value |
| --- | --- |
| Verdict | `PASS` on every run below; three runs passed on repeat after a runner bug failed their first attempt (see Failed attempts) |
| Runs (UTC) | 2026-12-08 15:45-16:06 |
| Firmware | `ef98803`, clean, library 4.0.0. `ef98803` changes only documentation and comments after the `v4.0.0` commit `a158349`. Built from a clean clone of `ef98803` because the working checkout had an unrelated uncommitted `idf_component.yml` change |
| Arduino image | `01_basic_bringup_cli`, environment `esp32s3_likal_head`, pioarduino 55.03.311, arduino-esp32 3.3.11, ESP-IDF v5.5.5 |
| Native image | `examples/esp_idf/basic` with ESP-IDF v6.0.2 (the CI version), `sdkconfig.defaults.usb_serial_jtag` and `sdkconfig.defaults.likal_head` |
| Fixture | Both F2 boards, COM3 and COM18: LDC1612 at `0x2A`, CH0 main coil, CH1 reference coil, 24 MHz CLKIN, free air, 400 kHz, 50 ms transfer timeout ([fixtures](../README.md#fixtures)) |
| Gate options | `--channel-count 2 --address 0x2A --expected-target esp32s3 --serial-dtr off --serial-rts off --include-mode-matrix --include-stress --include-reset-stress --include-busfreq-stress --include-drive-tuning --include-config-matrix --include-invalid-inputs --sample-rate-count 20 --sample-rate-channel 0 --require-run`; native runs add `--profile idf --expected-idf-version v6.0.2 --startup-delay-s 8` |
| Lifecycle options | `--fixture no-sensor --include-invalid-inputs` with the same board options |

## Results

| Run | Board | Commands | Final `drv` transfers | Samples |
| --- | --- | --- | --- | --- |
| Arduino gate | COM18 | 185/185 | 1,406, 0 failures | 32 fresh, valid, in bounds; 3,313,423-3,316,924 Hz |
| Arduino gate | COM3 | 185/185 (repeat) | 1,386, 0 failures | 32 fresh, valid, in bounds; 3,371,005-3,385,798 Hz |
| Native ESP-IDF 6.0.2 gate | COM3 | 185/185 (repeat) | 830, 0 failures | 32 fresh, valid, in bounds; 3,371,007-3,385,798 Hz |
| Native ESP-IDF 6.0.2 lifecycle | COM3 | 97/97 | 20, 0 failures (after `end`/`bind`) | none (lifecycle set) |
| Arduino lifecycle | COM18 | 97/97 (repeat) | 20, 0 failures (after `end`/`bind`) | none (lifecycle set) |

The 185-command gate adds four groups to the earlier 82/84-command gates:
cache-only configuration limits for both LDC1612 channels, 38 invalid inputs,
a 20-sample `samplerate` run on CH0, and the drive-current readout
(`initdrive 0`: INIT_DRIVE code 20, nominal 297 uA). The configuration matrix
checks staging and validation only; it does not tune the coil.

## Failed attempts

Three first attempts failed because of a runner bug, not the firmware, the
console or I2C. The runner stopped reading a response when a USB read ended
in `>` followed only by whitespace. Usage and help text such as `<value>`,
`<lsb>` and `<count> ` can end a read that way, so the runner kept a response
without its prompt and failed the command. Reading resumed correctly on the
next command, which is why the unchanged repeats passed. The runner now stops
only at a prompt line (fixed on 2026-12-10, with a regression test).

- Arduino gate on COM3: `FAIL` at command 161 (`decode status 0x10000`); the
  kept output ended at `<lsb>`.
- Arduino lifecycle on COM18: `FAIL` at command 82 (`settle 0 65536`); the
  kept output ended at `<value>` and a newline.
- Native gate on COM3: `FAIL` at `help`, the first command; the kept output
  ended at `stress_busfreq <count> `. The 8 s startup delay used for the
  repeat was not needed.

## What it shows and what it does not

- Shows the complete sensor gate with the native ESP-IDF example on ESP-IDF
  6.0.2, the second F2 board on the release code, and the lifecycle commands
  (raw write, invalidation, `busrecover`, `end`/`bind`, idle `cancel`,
  reset/reapply) on both stacks.
- Does not show LDC1614, channels 2-3, `0x2B`, INTB, SD, measurement accuracy
  or coil tuning. The invalid-input timing failures are CLI/USB console
  behavior, not driver or I2C behavior.

## Raw files

Not in the repository; kept on the bench host in
`C:\esp\build\hil\ldc161x-ef98803\` with the flashed images
(`arduino.factory.bin`, 454,128 bytes, SHA-256
`777bc146ef1aa5ccc2a7c74ad03ff158a33b8b1dcde9926cb5e8a741c32fbf76`;
`idf602-app.bin`, 280,400 bytes, SHA-256
`1e272ee4095cce34d1cd17a1329b0ef252d8b7a362896c7824bc028aad89ec64`).

| File | Bytes | SHA-256 |
| --- | ---: | --- |
| `arduino-gate-com18.raw.txt` | 95,038 | `439736cbb23e19c4583865793e0034f37f56c7efe9f78a99edd7a6a10b4105bd` |
| `arduino-gate-com3-r2.raw.txt` | 94,527 | `01998d3f83562b3e35c056f9a928b7d5d3d1cfbc2dda9d19ee6a6223661a3658` |
| `idf602-gate-com3-r2.raw.txt` | 83,804 | `38b6ed899eaadf43ddec5de728e14e7f6ff27518edeee61de84972425b2d33dc` |
| `idf602-lifecycle-com3.raw.txt` | 48,759 | `79db66afadc1bbe6080ff473f4d759702c926f16b21f71080cdab981296faffd` |
| `arduino-lifecycle-com18-r2.raw.txt` | 45,509 | `37e36072b907db35afba22ac190adc844e07a3c59e339c245d24051020a4ee8f` |
| `arduino-gate-com3.raw.txt` (failed attempt) | 71,201 | `7056ec9d24da0528a9a01fa7258458fc8d9ab95be7c7e43ad9b905a832c6c0c5` |
| `idf602-gate-com3.raw.txt` (failed attempt) | 10,559 | `fd1008c43459002c644fc786092cb235fc628b007b5d12ce4061a08118bd4762` |
| `arduino-lifecycle-com18.raw.txt` (failed attempt) | 44,044 | `89ce10e3a1675dca1709311f72282fd70b72ecad34100291e2cace18f3d29567` |

Each transcript has a runner JSON file of the same name with `.json` instead
of `.raw.txt`.
