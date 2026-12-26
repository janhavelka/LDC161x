# HIL evidence reports

These 20 reports record physical runs on two fixtures. See the
[HIL procedure and coverage matrix](../HIL_VALIDATION.md) for the tests
and [validation status](../VALIDATION_STATUS.md) for open qualification
items. The [functional audit](../functional-audit-2026-12-25.md) covers a
separate example CLI defect reproduced on the host.

## Evidence checked on 26 December 2026

- **Six August reports.** All six JSON files and matching serial transcripts
  were recovered from `695b572`. The review checked sizes, SHA-256 digests,
  commands, counters and outcomes, including the failures. The records cover
  227 gate or diagnostic commands and 32,186 additional soak commands.
- **Fourteen December reports.** The bench archives were unavailable for
  independent replay. The review checked the recorded observations, totals,
  runner plans and source at the named revisions. The results below remain
  bench reports. The boot-console record lists filenames only, the freshness
  record lists hashes for two of three files and the DATA_LSB comparison lacks a raw filename,
  size and digest. A recorded hash alone cannot verify missing data.

## Fixtures

| ID | Board | Device and sensors | Bus and stack |
| --- | --- | --- | --- |
| F1 | ESP32-S2 on COM8 | LDC1614 at `0x2A` without sensors | Arduino example, library 3.1.0. Two direct identity tests used separate instrumentation. |
| F2 | Two ESP32-S3 boards (QFN56 rev v0.2) on COM3 and COM18 | Likal_coils LDC1612 at `0x2A`, CH0 main and CH1 reference, 16+16-turn 12 mm PCB coils with 300 pF C0G tanks in free air, external 24 MHz CLKIN | Arduino `esp32s3_likal_head` on both boards. Native ESP-IDF only on COM3. |

The examples used the ESP-IDF new-master transport with SDA 8, SCL 9,
a nominal 400 kHz bus and a 50 ms transfer timeout unless a test changed
the settings. Arduino runs used pioarduino 55.03.311, arduino-esp32
3.3.11 and ESP-IDF v5.5.5. Native F2 runs used ESP-IDF v6.0.1
(`c8ceed1` and `1992a80`) or v6.0.2 (`ef98803` and `02dfa88`).

The F2 starting profile selects CH0/CH1 sequential, RCOUNT 6000, SETTLECOUNT
150, dividers 1, drive code 20 and bounds of 1.5–5.5 MHz. The native
build used `sdkconfig.defaults.usb_serial_jtag` and `sdkconfig.defaults.likal_head`.
INTB and SD were unused. The shared TMP117 at `0x4B` and EEPROM at `0x54`
were outside the tests.

## Reports

| Date | Fixture | Revision | Run | Recorded outcome |
| --- | --- | --- | --- | --- |
| 2026-08-04 | F1 | Host `4efeb5e` dirty, target unknown | [Direct identity read in the failed-read state](20260804/transient-direct-identity-discriminator.md) | Runner `FAIL`, target identification missing, read address not acknowledged |
| 2026-08-04 | F1 | Host `4efeb5e` dirty, target unknown | [Direct identity read after a rail cycle](20260804/cold-start-direct-discriminator.md) | Runner `FAIL`, `0x5449` read twice, target identification missing |
| 2026-08-04 | F1 | `5e3199e` clean | [Default no-sensor matrix, RESET_DEV failure](20260804/comprehensive-no-sensor-5e3199e.md) | `FAIL` at `resetreapply` |
| 2026-08-04 | F1 | `e4d0436` clean | [Non-reset matrix after an MCU-only upload](20260804/nonreset-exhaustive-e4d0436.md) | `FAIL` at `discover` |
| 2026-08-04 | F1 | `e4d0436` clean | [Non-reset no-sensor matrix](20260804/nonreset-exhaustive-post-rail-v2-e4d0436.md) | `PASS` 187/187 |
| 2026-08-04 | F1 | `e4d0436` clean | [One-hour non-reset no-sensor soak](20260804/one-hour-nonreset-e4d0436.md) | `PASS`, 2,926 cycles |
| 2026-12-04 | F2, COM18 | `96399d8` clean | [Sensor HIL gate at the 400 kHz setting](20261204/sensor-hil-96399d8-com18.md) | `PASS` 82/82 |
| 2026-12-05 | F2, COM3 | `3623061`, `c52444c` clean | [Post-wake freshness bench](20261205/wake-freshness-bench-com3.md) | Bench record |
| 2026-12-05 | F2, COM3 | `3623061`, `c52444c` clean | [Boot `init` with and without a console host](20261205/boot-console-bench-com3.md) | Bench record |
| 2026-12-05 | F2, COM3 | `c52444c` clean | [Sensor HIL gate](20261205/sensor-hil-c52444c-com3.md) | `PASS` 82/82 |
| 2026-12-05 | F2, COM3 | `776a20c` clean | [First 12-hour soak attempt](20261205/sensor-soak-aborted-776a20c-com3.md) | Runner `FAIL` at the transcript limit, no device failure recorded before cutoff |
| 2026-12-05 to 06 | F2, COM3 | `776a20c` clean | [Sensor gate and 12-hour soak](20261205/sensor-soak-12h-776a20c-com3.md) | `PASS` 84/84, 10,346 cycles |
| 2026-12-07 | F2, COM3 | `c8ceed1` clean, ESP-IDF v6.0.1 | [First post-wake DATA_LSB by drain sequence](20261207/wake-lsb-latch-bench-com3.md) | Bench record |
| 2026-12-07 | F2, COM3 | `1992a80` clean, ESP-IDF v6.0.1 | [Native ESP-IDF sensor gate and one-hour soak](20261207/sensor-soak-1h-idf-1992a80-com3.md) | `PASS` 84/84, 1,479 cycles |
| 2026-12-07 | F2, COM3 | `1992a80` clean | [Sensor HIL gate, Arduino example](20261207/sensor-hil-arduino-1992a80-com3.md) | `PASS` 82/82 |
| 2026-12-08 | F2, COM3 and COM18 | `ef98803` clean | [Extended sensor gates and lifecycle matrices on both stacks](20261208/gates-ef98803-com3-com18.md) | Three sensor gates (185/185) and two lifecycle matrices (97/97) completed, three earlier attempts truncated |
| 2026-12-08 | F2, COM3 and COM18 | `ef98803` clean | [MCU-only reset during workloads](20261208/mcu-reset-ef98803-com3-com18.md) | 72 first boot successes, 8 more after one `init` retry |
| 2026-12-08 | F2, COM3 and COM18 | `ef98803` clean | [Active cancellation, deadline expiry and repeated apply](20261208/cancel-deadline-ef98803-com3-com18.md) | 175 trials, 123 cancelled or timed out, 51 successes, one write error |
| 2026-12-10 | F2, COM3 and COM18 | `02dfa88` clean | [LDC1612 channel 2 and 3 rejection, with sensor gates](20261210/channel-reject-02dfa88-com3-com18.md) | 2,200 reported rejections, zero counted transfers, two 124/124 gates |
| 2026-12-10 to 11 | F2, COM3 and COM18 | `02dfa88` clean | [12-hour two-channel batch soaks and final gates on both stacks](20261210/batch-soak-12h-02dfa88-com3-com18.md) | 218 completed cycles, zero failed cycles, 185/185 and 97/97 on each stack |

The latest reported firmware, `02dfa88`, ran on COM3 with native ESP-IDF
and on COM18 with Arduino. The `ef98803` repeats preceded the runner
prompt fix at `080aecc`. See the [release comparison](../VALIDATION_STATUS.md#release-state)
before applying any result to another revision. F1 predates the current driver.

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
