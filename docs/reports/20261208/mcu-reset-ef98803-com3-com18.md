# MCU resets during I2C workloads with USB power connected (`ef98803`)

| Item | Value |
| --- | --- |
| Verdict | All 80 trials passed the final identity, wake, sampling and masked 13-register checks. Eight boot `init` attempts failed and required a second `init`. |
| Runs (UTC) | 2026-12-08 15:50-15:59 (COM18) and 16:04-16:21 (COM3) |
| Firmware | `ef98803`, clean, as in the [same-day gates](gates-ef98803-com3-com18.md): Arduino example on COM18, native ESP-IDF 6.0.2 example on COM3 |
| Fixture | F2 boards, LDC1612 at `0x2A`, 400 kHz. The reset targeted the ESP32-S3. USB power to the LDC, TMP117 and EEPROM stayed connected. The supply rail was not monitored. |
| Method | Temporary host script `mcu_reset_test.py`. Each iteration starts CLI traffic, waits a random 0.3-3.0 s, then resets the ESP32-S3 with `esptool --before default-reset --after watchdog-reset chip-id`, reopens the port and runs `version`, `bus`, `drv`, `probe`, `wake`, `samplerate 0 3`, `verify` and `drv`. A boot `init` that did not reach an applied state was followed by one `init`, and by `busrecover confirm` plus `init` only if that failed |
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
SDA and SCL read high in all 80 cases. Those readings came after the
boot attempt. No capture establishes the line levels at reset, whether
it interrupted a transfer, or what caused the eight failures.

The native [console loop](../../../examples/esp_idf/basic/main/main.cpp)
delays one tick per pass. The Arduino loop services the identity workload
differently. Board, port and stack varied together. The 40 native trials
cannot establish that the failure is specific to Arduino. In the native
port reopen check, the transfer counters were unchanged.

## Evidence limits

- All eight failures occurred during the 20 Arduino identity-stress trials.
  One owner-issued `init` succeeded after each failure. No `busrecover`
  was needed here. This does not establish a general retry bound or justify
  replaying an uncertain write.
- No persistent read failure like [F1](../20260804/nonreset-exhaustive-e4d0436.md)
  was reported. Sensor power cycling, SD behavior and an externally held
  bus were outside these tests.

## Raw files

The original report lists the bench archive at
`C:\esp\build\hil\ldc161x-ef98803\` with the script under `scripts\`.
The archive was unavailable for this review. Sizes and hashes below are
the original records.

| File | Bytes | SHA-256 |
| --- | ---: | --- |
| `mcu-reset-arduino-com18.json` | 18,776 | `8b1e24182c77c23ea2df43dd1d73053911e3e26da0c475d83e87f2b33ad029d0` |
| `mcu-reset-arduino-com18.raw.txt` | 253,755 | `71682445cb8950afcff3e62d67611b31b03b83835648cd7531e372e141043071` |
| `mcu-reset-idf-com3.json` | 18,790 | `9bedf9359555b3243e16fb0523d52eaf5fa5ae5121d02d76768118b903adbdb8` |
| `mcu-reset-idf-com3.raw.txt` | 206,331 | `d694ad80e6ec38b7918b8fe5ea49b96fe78524bef25952e878c27cca93c148b5` |
