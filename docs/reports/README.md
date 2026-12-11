# HIL evidence reports

Short reports of the hardware runs that the current validation statements rely
on. Each report names the firmware-reported commit and source status, the
platform, the fixture, the runner options or host script, the command, cycle and transfer
counts, every failure, the verdict, and what the run does and does not show.
The procedure and the coverage matrix are in
[HIL validation](../HIL_VALIDATION.md). None of these reports is a release
certificate.

Raw runner JSON and serial transcripts are not kept in the tree. Each report
gives their file names, sizes and SHA-256 digests and where they are: in Git
history for the 2026-08-04 runs, on the bench host for later runs.

## Fixtures

| ID | Board | Device and sensors | Bus and stack |
| --- | --- | --- | --- |
| F1 | ESP32-S2 on COM8 | LDC1614 at `0x2A`, no coils or sensors | SDA 8 / SCL 9, 400 kHz, 50 ms transfer timeout; Arduino example on pioarduino 55.03.311, arduino-esp32 3.3.11, ESP-IDF v5.5.5 |
| F2 | ESP32-S3 (QFN56 rev v0.2), two boards of the same design on COM18 and COM3 | Likal_coils head: LDC1612 at `0x2A`, CH0 main coil, CH1 reference coil (16+16-turn 12 mm PCB coils, 300 pF C0G tanks), external 24 MHz oscillator on CLKIN, coils in free air; INTB and SD not used; a TMP117 at `0x4B` and an EEPROM at `0x54` share the bus and are not addressed by the LDC runs | SDA 8 / SCL 9, 400 kHz, 50 ms transfer timeout; Arduino example environment `esp32s3_likal_head` on pioarduino 55.03.311, arduino-esp32 3.3.11, ESP-IDF v5.5.5; native ESP-IDF example with `sdkconfig.defaults.usb_serial_jtag` and `sdkconfig.defaults.likal_head` on ESP-IDF v6.0.1 and v6.0.2 |

F2 runs the compiled `esp32s3_likal_head` profile: CH0/CH1 sequential, RCOUNT
6000, SETTLECOUNT 150, dividers 1, drive code 20, sensor bounds 1.5-5.5 MHz.
Both fixtures use the shared ESP-IDF new-master example transport. The native
ESP-IDF example ran `1992a80` on ESP-IDF v6.0.1 and `ef98803` and `02dfa88`
on v6.0.2; the 2026-12-07 wake LSB bench also used that example.

## Reports

| Date | Fixture | Firmware | Run | Verdict |
| --- | --- | --- | --- | --- |
| 2026-08-04 | F1 | `4efeb5e` dirty instrumentation | [Direct identity read in the failed-read state](20260804/transient-direct-identity-discriminator.md) | Diagnostic `FAIL` |
| 2026-08-04 | F1 | `4efeb5e` dirty instrumentation | [Direct identity read after a rail cycle](20260804/cold-start-direct-discriminator.md) | Diagnostic `FAIL`, reads `0x5449` |
| 2026-08-04 | F1 | `5e3199e` clean | [Default no-sensor matrix, RESET_DEV failure](20260804/comprehensive-no-sensor-5e3199e.md) | `FAIL` at `resetreapply` |
| 2026-08-04 | F1 | `e4d0436` clean | [Non-reset matrix after an MCU-only upload](20260804/nonreset-exhaustive-e4d0436.md) | `FAIL` at `discover` |
| 2026-08-04 | F1 | `e4d0436` clean | [Non-reset no-sensor matrix](20260804/nonreset-exhaustive-post-rail-v2-e4d0436.md) | `PASS` 187/187 |
| 2026-08-04 | F1 | `e4d0436` clean | [One-hour non-reset no-sensor soak](20260804/one-hour-nonreset-e4d0436.md) | `PASS`, 2,926 cycles |
| 2026-12-04 | F2, COM18 | `96399d8` clean | [Sensor HIL gate at 400 kHz](20261204/sensor-hil-96399d8-com18.md) | `PASS` 82/82 |
| 2026-12-05 | F2, COM3 | `3623061`, `c52444c` clean | [Post-wake freshness bench](20261205/wake-freshness-bench-com3.md) | Bench record |
| 2026-12-05 | F2, COM3 | `3623061`, `c52444c` clean | [Boot `init` with and without a console host](20261205/boot-console-bench-com3.md) | Bench record |
| 2026-12-05 | F2, COM3 | `c52444c` clean | [Sensor HIL gate](20261205/sensor-hil-c52444c-com3.md) | `PASS` 82/82 |
| 2026-12-05 | F2, COM3 | `776a20c` clean | [First 12-hour soak attempt](20261205/sensor-soak-aborted-776a20c-com3.md) | `FAIL`: runner transcript limit after about 4 h, no device failure |
| 2026-12-05 to 06 | F2, COM3 | `776a20c` clean | [Sensor gate and 12-hour soak](20261205/sensor-soak-12h-776a20c-com3.md) | `PASS` 84/84, 10,346 cycles |
| 2026-12-07 | F2, COM3 | `c8ceed1` clean, ESP-IDF v6.0.1 | [Post-wake DATA_LSB `0x0000`: cause](20261207/wake-lsb-latch-bench-com3.md) | Bench record |
| 2026-12-07 | F2, COM3 | `1992a80` clean, ESP-IDF v6.0.1 | [Native ESP-IDF sensor gate and one-hour soak](20261207/sensor-soak-1h-idf-1992a80-com3.md) | `PASS` 84/84, 1,479 cycles |
| 2026-12-07 | F2, COM3 | `1992a80` clean | [Sensor HIL gate, Arduino example](20261207/sensor-hil-arduino-1992a80-com3.md) | `PASS` 82/82 |
| 2026-12-08 | F2, COM3 and COM18 | `ef98803` clean, ESP-IDF v6.0.2 | [Extended sensor gates and lifecycle matrices on both stacks](20261208/gates-ef98803-com3-com18.md) | `PASS` 185/185 x3, 97/97 x2 (after repeats) |
| 2026-12-08 | F2, COM3 and COM18 | `ef98803` clean, ESP-IDF v6.0.2 | [MCU-only reset during I2C traffic](20261208/mcu-reset-ef98803-com3-com18.md) | Bench record, 80/80 recovered |
| 2026-12-08 | F2, COM3 and COM18 | `ef98803` clean, ESP-IDF v6.0.2 | [Active cancellation, deadline expiry and repeated apply](20261208/cancel-deadline-ef98803-com3-com18.md) | Bench record, 175 cases, one write NACK |
| 2026-12-10 | F2, COM3 and COM18 | `02dfa88` clean, ESP-IDF v6.0.2 | [LDC1612 channel 2 and 3 rejection, with sensor gates](20261210/channel-reject-02dfa88-com3-com18.md) | `PASS`: 2,200 commands rejected with no transfer; gates 124/124 x2 |
| 2026-12-10 to 11 | F2, COM3 and COM18 | `02dfa88` clean, ESP-IDF v6.0.2 | [12-hour two-channel batch soaks and final gates on both stacks](20261210/batch-soak-12h-02dfa88-com3-com18.md) | `PASS`: 218 cycles, 0 failures; 185/185 x2, 97/97 x2 |

`02dfa88` is the most recent firmware with hardware evidence, on both F2
boards with both the Arduino and the native ESP-IDF example. Its library and
example code are the same as `ef98803` and `v4.0.0`. The F1 runs used
library 3.1.0 and do not describe current driver behavior.

## Retention

- Commit only the short Markdown report. Keep the runner JSON, raw transcript
  and any `--markdown-out` rendering with the release artifacts or the bench
  archive, and record their names, sizes and SHA-256 digests in the report.
- The 2026-08-04 JSON and transcripts were removed after `695b572`; recover
  them with `git show 695b572:docs/reports/20260804/<name>.json` and
  `<name>.serial.txt`. Earlier superseded bundles, parser experiments and
  generated reports are in history through `d3b434a`.
- The `operator` field records the tooling session that drove the runner
  (`Codex`, `OpenAI Codex`, `unattended bench session`), not the person who
  handled the fixture. A run used for release acceptance must also name that
  person.
- Add a report only for a run that a current statement depends on, with an
  exact fixture description and the firmware-reported Git identity and status.
- Remove a report once a later complete run of the same code replaces it and
  no statement cites it. The `a024e67` lifecycle matrix and the `ef98803`
  soaks stopped by a host restart were removed after `975010c`; read them
  with `git show 975010c:docs/reports/20261208/<name>.md`.
