# Lifecycle command matrix, Arduino example, COM3 (`a024e67`)

| Item | Value |
| --- | --- |
| Verdict | `PASS`, 97/97 |
| Run (UTC) | 2026-12-08 14:35 |
| Firmware | `a024e67`, clean, library 4.0.0, Arduino example `01_basic_bringup_cli`, environment `esp32s3_likal_head`. `a024e67` changes only documentation and comments after the `v4.0.0` commit `a158349`, so its library and example code are those of the release |
| Platform | ESP32-S3, pioarduino 55.03.311, arduino-esp32 3.3.11, ESP-IDF v5.5.5, `esp-idf-new-master` backend, 400 kHz, 50 ms transfer timeout |
| Fixture | F2 board on COM3: LDC1612 at `0x2A`, CH0 main coil, CH1 reference coil, 24 MHz CLKIN, free air ([fixtures](../README.md#fixtures)) |
| Runner | `tools/ldc161x_hil_runner.py --profile arduino --fixture no-sensor --port COM3 --channel-count 2 --address 0x2A --expected-target esp32s3 --include-invalid-inputs --serial-dtr off --serial-rts off --startup-delay-s 4 --require-run`; host checkout `a024e67`, clean; firmware-reported commit `a024e67`, clean |
| Commands | 97 passed, 0 failed: the 59-command default matrix of the `no-sensor` fixture plus 38 invalid-input checks; 2.0 s of command time |
| Transfers | Final `drv` after `end`/`bind`/`init`/`cancel`/`wake`: 20 attempts, 0 failures |

## Coverage

The `no-sensor` fixture matrix runs on any board; with sensors fitted it
exercises the lifecycle commands that the sensor gate does not send.

- `discover`, `init`, `apply`, `resetreapply confirm`, then `wake`, `probe`,
  identity registers, STATUS, `cfg`, `job`, `result`, profile commands,
  `dump config`, `dump all confirm`, `verify`, `selftest`, `sleep`/`wake`.
- Raw `wreg 0x1A 0x3481 confirm` (CONFIG) followed by `init`;
  `invalidate confirm` followed by `init`.
- Owner `busrecover confirm` (controller rebuild), then `state`, `init`,
  `wake`, `probe`, `drv`.
- `end`, `bind`, `init`; idle `cancel`, then `wake` and `drv`.
- 38 invalid inputs (arguments, ranges, unconfirmed destructive commands)
  rejected; the runner's classifier accepts only the expected error tokens.

## What it shows and what it does not

- Shows that the release code handles raw-write and explicit invalidation,
  owner controller rebuild, unbind/rebind and idle cancel on an LDC1612,
  each followed by a clean identity plus replay.
- Does not show cancellation of an active job, a stuck bus or a bus held low,
  unplug/replug, INTB, SD, `0x2B`, LDC1614, sensor acquisition quality, or the
  native ESP-IDF example. `busrecover` rebuilt the controller on an idle bus;
  it was not a recovery from a fault.

## Raw files

Not in the repository; kept on the bench host in
`C:\esp\build\hil\ldc161x-a024e67\`. `lifecycle.json` (72,830 bytes, SHA-256
`b765806a01eb712a51371af3653951e9580639795677f5dacc3cbb923a75e86f`) and
`lifecycle.raw.txt` (45,510 bytes, SHA-256
`610e59c2ca3fb9c791cefface4a7a6b484756de14061a1342f1e45f0881e905`);
`lifecycle.md` is a rendering of the same run, and `firmware.factory.bin` is
the flashed image.
