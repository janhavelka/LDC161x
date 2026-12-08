# MCU-only reset during I2C traffic, LDC powered (`ef98803`)

| Item | Value |
| --- | --- |
| Verdict | Bench record: 80/80 resets ended with identity, wake, samples and 13-register readback correct; 8 needed a second `init` |
| Runs (UTC) | 2026-12-08 15:50-15:59 (COM18) and 16:04-16:21 (COM3) |
| Firmware | `ef98803`, clean, as in the [same-day gates](gates-ef98803-com3-com18.md): Arduino example on COM18, native ESP-IDF 6.0.2 example on COM3 |
| Fixture | F2 boards, LDC1612 at `0x2A`, 400 kHz. The LDC, TMP117 and EEPROM stayed powered from USB throughout; only the ESP32-S3 was reset |
| Method | Temporary host script `mcu_reset_test.py` (kept with the raw files). Each iteration starts CLI traffic, waits a random 0.3-3.0 s, then resets the ESP32-S3 with `esptool --before default-reset --after watchdog-reset chip-id`, reopens the port and runs `version`, `bus`, `drv`, `probe`, `wake`, `samplerate 0 3`, `verify` and `drv`. A boot `init` that did not reach an applied state was followed by one `init`, and by `busrecover confirm` plus `init` only if that failed |
| Traffic | Alternating `stress_id 100000` (back-to-back identity reads) and `soak 30 0x03` (CH0+CH1 acquisition), 20 resets each per board |

## Results

| Board and stack | Traffic | Boot `init` succeeded | Boot `init` failed | Final state |
| --- | --- | ---: | ---: | --- |
| COM18, Arduino | `soak 30 0x03` | 20 | 0 | 20/20 correct |
| COM18, Arduino | `stress_id 100000` | 12 | 8 | 20/20 correct; each failed boot recovered with one plain `init` |
| COM3, native ESP-IDF 6.0.2 | `soak 30 0x03` | 20 | 0 | 20/20 correct |
| COM3, native ESP-IDF 6.0.2 | `stress_id 100000` | 20 | 0 | 20/20 correct |

Each failed boot `init` stopped at its first transfer (1 attempt, 1 failure,
code 14 `I2C_ERROR`), left the applied state `UNKNOWN`, and was followed by a
successful `init` without `busrecover`. When the CLI was queried after boot,
SDA and SCL read high in all 80 cases. This matches a reset that interrupts a
read while the LDC drives SDA low: the first transaction after boot fails and
releases the bus. The library reported it and kept the state untrusted.

The Arduino example runs `stress_id` back to back, so the bus is busy most of
the time. The native ESP-IDF example advances one transfer per FreeRTOS tick,
so its bus is idle almost all the time and a reset rarely lands inside a
transfer; its 40/40 clean boots are not evidence that the case cannot occur on
ESP-IDF. Reopening the native port does not reset the board (transfer
counters unchanged across a reopen).

## What it shows and what it does not

- Shows that an MCU-only reset with the LDC1612 powered, including resets that
  hit a transfer, ends in a bounded recovery: at most one failed transaction,
  then a normal `init` restores identity and replay. An owner should expect
  and retry one failed `init` after an MCU-only reset.
- Does not show the F1 condition (LDC1614 refusing reads until a rail cycle),
  the exact bus state at the reset (no logic analyzer), resets of the LDC rail,
  SD, or a bus held low by a fault.

## Raw files

Not in the repository; kept on the bench host in
`C:\esp\build\hil\ldc161x-ef98803\`; the script is in `scripts\`.

| File | Bytes | SHA-256 |
| --- | ---: | --- |
| `mcu-reset-arduino-com18.json` | 18,776 | `8b1e24182c77c23ea2df43dd1d73053911e3e26da0c475d83e87f2b33ad029d0` |
| `mcu-reset-arduino-com18.raw.txt` | 253,755 | `71682445cb8950afcff3e62d67611b31b03b83835648cd7531e372e141043071` |
| `mcu-reset-idf-com3.json` | 18,790 | `9bedf9359555b3243e16fb0523d52eaf5fa5ae5121d02d76768118b903adbdb8` |
| `mcu-reset-idf-com3.raw.txt` | 206,331 | `d694ad80e6ec38b7918b8fe5ea49b96fe78524bef25952e878c27cca93c148b5` |
