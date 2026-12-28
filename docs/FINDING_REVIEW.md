# Which audit findings still apply?

Reviewed on 28 December 2026 against `main` at `0a06ca5`. The
[open items](VALIDATION_STATUS.md#open-items) remain the action list.
At that revision one reproducible software defect affected the history
display in both examples. The [subsequent CLI correction](VALIDATION_STATUS.md#cached-sample-display)
closes that finding. The two hardware questions remain open. No reviewed
finding established a core runtime defect.

The tables cover 67 numbered entries across five reviews, including
duplicates. The [documentation corrections](https://github.com/janhavelka/LDC161x/commit/06d771fa52fe0d20cdc2cd3a82e5cbbfbf7d052b)
address F02, F17, F23 and F26 without changing runtime behavior.

A fixed issue was real on an older revision. A rejected claim lacks
evidence of a defect, even where the observation is accurate.
A narrowed claim retains only the part supported by the evidence.
The review also covers the later corrections to those reports.

## Current findings

The decisions below describe the review baseline at `0a06ca5`.

| Source | Decision | Evidence and scope |
| --- | --- | --- |
| [25 December functional audit](https://github.com/janhavelka/LDC161x/blob/4a86966177b8ea29a9efa0b8b38124122328a456/docs/functional-audit-2026-12-25.md) #1 | **Keep, low severity** | Both `printBatch` implementations compute frequency and bounds from the current desired profile. The cached revision, quality and raw count stay intact. The [reproduction](VALIDATION_STATUS.md#reproduction) demonstrates misleading historical output without a new conversion. Count this once across both CLIs. |
| R1 | **Keep as a qualification requirement** | F2 provides useful LDC1612 results. The [coverage gaps](VALIDATION_STATUS.md#not-covered-by-hardware-evidence) still include populated LDC1614 channels, `0x2B`, INTB/SD and controlled faults. Qualify the actual product configuration. |
| R2 | **Keep as two unexplained observations** | [A3](reports/README.md#two-early-stops) failed the identity read after the reset write. A4 failed discovery after upload. Detail 259 cannot identify the ACK phase or cause. The reduced A5 and A6 passes omitted reset. The direct reader also changed between A1 and A2. Repeat each sequence with bus and rail captures before prescribing a delay or a driver patch. |
| R3 | Closed by design | [Component policy](IDF_PORT.md#source-boundary-checks) keeps the component target-independent. The CI target list limits build evidence only. |

R1–R3 come from the [retained branch review](https://github.com/janhavelka/LDC161x/blob/v4.0.0/docs/RETAINED_BRANCH_AUDIT.md).
The sections below use each report's own IDs. H1 and H-01 belong to different reports.

## Code audit

The [original candidates](https://github.com/janhavelka/LDC161x/blob/022baa602779e2b8056e61d13f089b11153a69f9/docs/CODE_AUDIT.md)
refer to `9a86034` (v3.1.0). The [resolution and October corrections](https://github.com/janhavelka/LDC161x/blob/v4.0.0/docs/CODE_AUDIT_RESOLUTION.md)
contain interim conclusions. In particular, the first F11 rejection and the
later claim about STATUS clearing unread flags do not hold.

Evidence includes the [driver](../src/LDC161x.cpp), [public contract](../include/LDC161x/LDC161x.h),
[configuration](../include/LDC161x/Config.h), [core tests](../test/test_basic.cpp),
[CLI tests](../test/test_cli.cpp) and both renderers
([Arduino](../examples/common/Ldc161xCli.cpp), [ESP-IDF](../examples/esp_idf/basic/main/Ldc161xIdfCli.cpp)).
Test references give line numbers at `0a06ca5`.

| ID | Decision | Reason |
| --- | --- | --- |
| F01 | Fixed | `referenceClockBoundsHz` uses the full internal 35–55 MHz envelope for validation. A narrow nominal tolerance cannot relax divider, input or offset limits. See core tests 633–659. |
| F02 | Fixed, narrower interpretation | `_buildAcquisition` keeps pending data independent of validity. Core test 2200 injects between MSB and LSB. The captured pair stays coherent. The pending bit proves neither loss nor lossless delivery. Both the CLI and runner accept it alone. |
| F03 | Fixed | `writeRegister16` preserves `UNKNOWN` and `startApplyConfig` rejects it. A raw write previously bypassed the identity fence for replay. Acquisition still required replay and wake. See core test 2546. |
| F04 | Reject | `poll(now, 1)` spends the callback budget on reset. The owner can wait before polling `VERIFY_MANUFACTURER`. Larger budgets can continue immediately. R2 supplies no required interval. |
| F05 | Reject | `_pollAcquire` decodes both STATUS words. `_buildAcquisition` uses DATA and attributable STATUS-before faults for quality. Later errors cannot reliably be assigned to the captured pair. Inspect `statusAfter` separately. |
| F06 | Fixed with F01 | `estimateFrameTiming` uses the internal 35 MHz floor. The switching term is typical, so this estimate cannot guarantee readiness by a deadline. |
| F07 | Narrowed and fixed | An ambiguous first STATUS failure can consume evidence. `_pollAcquire` records `READ_SIDE_EFFECTS` unless address NACK is confirmed. Later failures already carry the bit. See core test 2040. |
| F08 | Narrowed and fixed | Success used to clear the effect bit. Job kind, outcome and count survived. `_finishJob` now retains `PARTIAL_WRITE` even on success. Use the outcome to decide completion. |
| F09 | Reject | Clearing RP override does not always make programmed drive inert. CONFIG on p. 29 describes low-power activation using DRIVE_CURRENT. Effective current also depends on calibration and drive mode. |
| F10 | Conditional, fixed | A stale zero before the first conversion could imply under-range. `_buildAcquisition` removes inferred endpoint faults on stale samples and preserves explicit flags. See core tests 2268 and 2446. |
| F11 | Reverse initial rejection, fixed | Defined 0/1 settle encodings do not satisfy Table 43 for selected channels. `validateConfig` requires SETTLECOUNT ≥4 and RCOUNT ≥9 in both modes. Core test 673 covers both variants. A chronic amplitude fault was speculative. |
| F12 | Efficiency issue fixed | `configWriteAt` emits one sleeping CONFIG. Apply, initialize and reset/reapply take at most 13/15/16 transfers on LDC1612 and 23/25/26 on LDC1614. Wake separately takes 5/9. |
| F13 | Maintenance only | Raw writes reuse `_recordConfigFault`. Reset can invalidate identity while ordinary replay may retain it. Different failure transitions justify separate branches. |
| F14 | Maintenance only, resolved | `IDENTITY_STEPS` shares the two checks while retaining the exact phase and register. Core test 1154 injects failures at each step. |
| F15 | Reject as a functional defect | Separate CLIs are intentional. The [IDF checker](../tools/check_idf_example_contract.py) compares commands and selected behavior. It cannot prove full equivalence or catch a defect shared by both. |
| F16 | Narrowed and fixed | Both `handleSessionOperationResult` paths preserve cancellation and timeout. The old session display rewrote a copy. The cached result survived. See CLI test 1131. |
| F17 | Reject as a contract violation | `freshChannels` is sampled before DATA. A conversion arriving before its MSB can be consumed and returned as stale with no pending bit. The old assurance that every mid-batch arrival remains pending was too strong. |
| F18 | Contract clarified | `I2cWriteReadFn` requires repeated START and the ESP32 owner uses `i2c_master_transmit_receive`. STOP-separated emulation lacks a guarantee. Specific silent corruption was unproven. |
| F19 | Documentation fixed | `ErrorReporting::dataReady` covers STATUS.DRDY and INTB routing. `readDataReady` reports `INVALID_CONFIG` with DRDY routing disabled. |
| F20 | Documentation fixed | `WATCHDOG` can come from DATA or STATUS-before for the attributed channel. See `decodeChannelSample` and `_buildAcquisition`. |
| F21 | Reject | `CONFIG_UNKNOWN` is explicitly reserved for compatibility. `AppliedConfigState` carries trust. A decode label does not make the bit reachable. |
| F22 | Reject | [CommandTable.h](../include/LDC161x/CommandTable.h) exports register facts for consumers. No internal caller is required for every constant. |
| F23 | Valid guidance error, corrected | `invalidateAppliedState` queues cancellation and reserves the ID. One free slot still permits a different ID. The [recovery example](../README.md#applied-configuration-and-recovery) now tests `inProgress()` because `startInitialize` returns `IN_PROGRESS` on admission and `ok()` would report false. |
| F24 | Reject | The checked timing and frequency helpers validate the whole `Config`. Validation checks callback presence without issuing traffic. No partial-profile or execution-time promise was broken. |
| F25 | Maintenance only, resolved | `advanceAcquireChannel` uses `nextChannel` from `Channel::NONE` and for subsequent channels. The redundant first-channel helper is gone. |
| F26 | Narrowed and corrected | Sleep clears DATA and interrupt evidence. The [F2 comparison](reports/README.md#wake-sequences) shows unread flags surviving sleep. `_pollWake` drains MSB then LSB per physical channel. Neither the old blanket clearing claim nor the proposed latch mechanism is established. |
| F27 | Documented limitation | `SampleBatch` reports observable faults. Disabled routes can hide errors. STATUS identifies one error channel and zero-count has no DATA flag. A valid sample gives no assurance that all faults were observable. |
| F28 | Maintenance only, resolved | The [timing guard](../tools/check_core_timing_guard.py) directly checks forbidden patterns. The unused allow-list path is gone. |
| F29 | Reject | `requireConfirmation` calls `isConfirmed`. A redundant wrapper is live and no confirmation bypass was shown. |
| F30 | Fixed | `advanceVerifySession` separates failed reads from mismatches. CLI assertion at line 857 checks 23 registers with 22 matches, one read failure and zero mismatches. |
| F31 | Reject | [Transport](../examples/esp32/I2cMasterTransport.cpp) rejects invalid contexts before an SDK attempt. `recordTransfer` tracks attempts and their failures. Counting local rejection as a failed transfer would break that denominator. |
| F32 | Fixed | [Native CMake](../examples/esp_idf/basic/main/CMakeLists.txt) supplies UTC date and time at configuration. Both CLIs print a single timestamp token. The runner tests malformed tokens. |
| F33 | Duplicate of F07 | The ambiguous read and the test for it describe one defect. Core test 2040 checks failure positions and the confirmed address-NACK exception. Additional test suggestions alone establish no runtime failure. |
| F34 | Test gap addressed | Core test 2607 directly checks LDC1612 rejection of unavailable registers and masks with zero transfers. The fake need not guess the physical variant from shared identity registers. |

## Industry readiness

The [exploration report](https://github.com/janhavelka/LDC161x/blob/66b5968d40704827b071e24fdd1a9d169a41c8fd/docs/LDC1614_INDUSTRY_READINESS_EXPLORATION_REPORT.md)
predates the cooperative API. The retained branch review revisited these
same IDs. Its transfer counts and file names describe an earlier tree.

| ID | Decision | Reason |
| --- | --- | --- |
| H1 | Narrowed to R1 | Old readiness claims exceeded the evidence. The [wording check](../tools/check_readiness_claims.py) and [bench register](reports/README.md) now distinguish the fixtures tested from deployment qualification. A blanket claim of no HIL is obsolete. |
| H2 | Fixed, incorrect field name | `refClkSrc` selected the old clock, not `sensorActivation`. `validateConfig` checks the full clock envelope and `configWriteAt` puts the device to sleep first. `calculateSensorFrequencyHz` uses the configured dividers. |
| H3 | Fixed | `_recordConfigFault` preserves phase, register, channel, effects and full status. Raw and partial writes can invalidate trust. Completed replay confirms callbacks only. Readback is separate. |
| H4 | Superseded | The old recovery clock could stall backoff. Blocking reads did have a poll cap. `poll` now uses owner time, deadline and callback budget. Bounded callback duration remains an owner responsibility. |
| H5 | Mixed, addressed | A missing generated header, heap-backed parsing and absent IDF builds were real gaps. See tracked `Version.h`, [native parser](../examples/esp_idf/basic/main/Ldc161xIdfCli.h), bounded [input handling](../examples/esp_idf/basic/main/main.cpp) and [CI](../.github/workflows/ci.yml). Console stalls were conditional. Hardware remains R1. |
| M1 | Fixed | `readRegister16` and `writeRegister16` check variant and access. Raw writes deliberately allow diagnostic values and invalidate trust. See core tests 2607 and 2745. |
| M2 | Fixed | `readDataReady` returns a `Status` and preserves the observed snapshot when read. Callback errors remain distinguishable from a false readiness result. |
| M3 | Partly valid, addressed | Older documentation already required single-threaded use. The class now deletes copy and move and documents serialization, ISR limits and callback non-reentrancy. See core test 346. |
| M4 | Test gap addressed | Both variants, invalid profiles, failure positions and cancellation have direct tests. An optional coverage threshold and tests for a retired recovery ladder are separate from correctness. |
| M5 | Mixed | The old drive current table citation was wrong. The 33 MHz encoding was already 7. The [source notes](reference/extracted-md/08_variant_differences_and_open_questions.md) explain the Table 45 conflict. No mandatory reset delay follows from R2. |
| M6 | Overstated | The optional INTB pull-up was unnecessary. The report did not establish damage or a prohibition. The IDF example now disables both internal pulls. Verify the signal on the actual board. |
| M7 | Documentation clarified | The examples already described bring-up. The [owner guide](I2C_INTEGRATION.md) assigns scheduling, locking and recovery to the application. |
| M8 | Valid mechanism, wrong API names | Old `cfg.errorConfig` masks omitted DATA fault routes. The cited Boolean setters were absent. Both example entry points now choose `ErrorReporting::all()`. F27 still applies. |
| L1 | Metadata fixed | Tracked defaults and [version generation](../scripts/generate_version.py) support stable metadata including `SOURCE_DATE_EPOCH`. That cannot establish binary reproducibility. |
| L2 | Ambiguity removed | Calling a probe safely never guaranteed success without a transport. Use `bind` then `startInitialize`. Unbound diagnostics return `NOT_BOUND`. |
| L3 | Reject as a defect | Same decision as R3. S2/S3/P4 build coverage does not require a component target whitelist. |

## TunnelMonitor suitability

The [initial report](https://github.com/janhavelka/LDC161x/blob/a09f492659d4eb8299dc9fa41524bf6014b62dd6/docs/TUNNELMONITOR_NODE_SUITABILITY_AUDIT.md)
covered the v2 design. The [later review](https://github.com/janhavelka/LDC161x/blob/cf790f9e038789f55e84380c35b5872a42cbafe9/docs/TUNNELMONITOR_NODE_SUITABILITY_AUDIT.md)
added H-13. These decisions address only this library.

| ID | Decision | Reason |
| --- | --- | --- |
| H-01 | External decision | The report describes a particular consumer checkout. This repository cannot establish the consumer's current board, measurement, calibration or integration decisions. |
| H-02 | Fixed | `bind` and `startInitialize` are bus-silent. Core test 775 checks budgeted initialization, now 15/25 total transfers. |
| H-03 | Fixed | `cancelJob` queues a result without I2C. Core test 1545 checks immediate replacement and exactly-once retrieval. |
| H-04 | Contract fixed | `_pollAcquire` retains both STATUS snapshots and read effects. STATUS consumes DRDY and error evidence. The matching MSB consumes the unread indication. |
| H-05 | Narrowed | Disabled routes remain legal. Both diagnostics enable all routes and `readDataReady` explicitly rejects disabled DRDY. A valid profile need not enable every fault route. |
| H-06 | Publication fixed | `_finishJob` publishes the batch only on complete success. Sequential channels can have different ages. No simultaneous-frame guarantee follows. |
| H-07 | Ownership fixed | `TransportStats` is diagnostic. The owner schedules recovery and calls `invalidateAppliedState`. The core has no bus reset or offline policy. |
| H-08 | Fixed within F27 limits | `_buildAcquisition` separates fresh, valid and error masks. Stale data alone is invalid without being a sensor error. |
| H-09 | Fixed | `startAcquire` requires `APPLIED_ACTIVE` before I2C. Diagnostic register access remains intentional. See core test 2644. |
| H-10 | Fixed within scope | Checked frequency and frame helpers use explicit clock facts and report scheduling inputs. Owner latency and physical calibration remain external. |
| H-11 | Fixed | `validateConfig` checks the explicit variant, address, clock, selection and physical channel profiles. Shared identity words cannot identify the variant. |
| H-12 | Superseded | Multi-transfer work uses `start*`, `poll` and `takeResult`. Direct single-attempt diagnostics do not create a second job engine. |
| H-13 | Fixed after v3.0.0 | `dueOrPast` handles unsigned rollover. Core test 1293 checks callback timeout and silent expiry. The owner must use one timeline and deadline horizons below 2^63 ms. |

The old P2 checklist also requested tool pins, coverage wording, source
provenance, an annotated release and physical evidence. The
[host pins](../requirements-dev.txt) and [platform pin](../platformio.ini)
are explicit. The old `native_cov` environment is gone. The
[PDF manifest](reference/PDF_MANIFEST.md) identifies the retained datasheet.
`v4.0.1` is annotated. R1 and R2 describe the remaining evidence needs.

## Subsequent reviews

The October review and [December follow-up](https://github.com/janhavelka/LDC161x/blob/v4.0.0/docs/prompts/README.md)
also raised these points. The hardware references are TI
[SNOSCY9A, revision A](https://www.ti.com/lit/ds/symlink/ldc1614.pdf),
especially Table 43 and sections 8.1.8–8.1.9, and
[SNOA959](https://www.ti.com/lit/an/snoa959/snoa959.pdf), sections 2.1–2.2.

| Finding | Decision and evidence |
| --- | --- |
| October selected-channel timing | Fixed. F11 corrects the earlier disposition for both count fields. |
| Zero-count window | Fixed for the stated inputs. `validateConfig` compares conversion length with the slowest declared divided input period. It cannot guarantee oscillation. |
| Timing guarantee | Narrowed. `estimateFrameTiming` rounds conservatively but typical switching, adjustment and recovery prevent a hard upper bound. |
| Scan readiness and sticky errors | Test model corrected. `test_readiness_latches_scan_completion_and_status_keeps_first_error` distinguishes per-channel unread flags from end-of-scan DRDY. |
| STATUS destroying unread flags | Reject this premise of the October review. SNOA959 §2.1 differs from the later datasheet pp. 47–48. F2 recorded `0x404C` then `0x000C`. Keeping the acquisition's own first snapshot still protects error evidence. |
| Incomplete HIL evidence | Fixed in the [runner](../tools/ldc161x_hil_runner.py). It checks channel evidence, identity and consistent target provenance. A host SHA alone cannot qualify firmware. |
| Package verification | Fixed. The [consumer check](../tools/check_clean_consumer_compile.py) uses the wrapper on Windows, checks isolated headers and package inputs, and runs a consumer with bounded waits. |
| Portability | Contract clarified. The core uses integer raw storage and injected callbacks. The owner must distinguish ambiguous transport failure from a confirmed address NACK. |
| Application-owned INTB | Fixed. A GPIO observer is optional for interrupt routing. Without one, `readDataReady` can read STATUS and `readIntb` reports the missing observer. |
| Divider rounding | Fixed. Cross-products preserve strict frequency and offset boundaries. See core test 3164. |
| Reference summaries | Corrected. The [drive notes](reference/application_notes/sensor_configuration_settings.md) distinguish the normal formula, high-current mode and automatic adjustment. Physical drive tuning remains R1. |
| Restart during a command | Fixed. The [runner tests](../tools/test_ldc161x_hil_runner.py) reject unexpected startup banners even with otherwise valid replies. |
| Interrupted or failed serial reads | Fixed. Partial received bytes survive disconnect and interruption. The interrupted run still fails. |
| Asynchronous reply limit | Fixed. `test_async_response_capture_limit_covers_both_reads` checks the shared limit across both parts. |
| Host text mistaken for target output | Fixed. A disconnect before any received bytes leaves `hardware_attached` false. |
| December item 01, wake freshness | Fixed in the job. See F10 and F26. The [low-word comparison](reports/README.md#wake-sequences) supports the paired drain. The fake's overwrite mechanism remains an assumption. |
| December item 02, pending conversion | Fixed across API, CLI and runner. See F02 and F17. The old sample-rate rejection rule and `DATA_LOST` label are obsolete. |
| December item 03, console timeout | Mitigated on the tested setup. [BoardConfig.h](../examples/common/BoardConfig.h) requests a 4096-byte TX buffer. The [comparison](reports/README.md#console-startup) recorded successful boots afterward. It did not time individual writes or guarantee delivery of boot logs. |

## Verification boundary

A temporary C++17 host probe used the [CLI fixture](../test/test_cli.cpp)
with each implementation separately. It checked both display commands
before staging, while staged, after committing each profile edit and
after replay with a new acquisition. Only the derived display changed
for the old sample. The next acquisition used revision 2.
Separate assertions exercised F17 by injecting after transfer 1 and F23 by
starting recovery with one slot free, then attempting a start with both full.

The six August JSON/transcript pairs at `695b572` matched all 12 sizes and
SHA-256 digests in the [archive inventory](reports/README.md#archive-inventory).
A3 and A4 failure records were checked directly. The December summaries
remain reported observations. Their raw captures were unavailable for replay.
No hardware was operated in this review.
