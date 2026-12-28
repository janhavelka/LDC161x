# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Fixed

- Corrected the recovery example to recognize `IN_PROGRESS` on admission.
  Clarified when queued results block recovery, what a pending conversion
  establishes and what the LDC1612 wake comparison measured.
- Fixed [cached sample display](docs/VALIDATION_STATUS.md)
  in both example CLIs. `last`, `last <channel>` and `result` preserve each
  acquisition's frequency and bounds verdict across profile changes.
- Corrected both CLI prompts and the integration guides to distinguish
  profile replay (`apply`) from masked register readback (`verify`).
- Removed a legacy HIL fallback that could mark incomplete sample-rate
  output as passing. A pass requires a successful command and matching summary.

### Changed

- Simplified driver job tracking and reduced the session state in both
  diagnostic CLIs. Rebuild consumers with the updated class definitions.
- Updated the hardware and HIL guides to describe readiness checks, recovery,
  fixture requirements and the limits of the recorded evidence.
- Reconciled the 20 dated records in the [bench evidence](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/README.md).
  The register groups tests by topic and retains original report links,
  archive details and the limits of each claim.

## [4.0.1] - 2026-12-11

The driver and executable example sources differ from 4.0.0 only in
comments and version definitions. Builds can also embed a Git revision
and source status.

### Changed

- CI also builds the native ESP-IDF example for ESP32-P4. The ESP-IDF
  component stays target-independent by decision: `idf_component.yml` declares
  no `targets`. Native ESP-IDF hardware records cover only ESP32-S3.

**Documentation**

- Documented first-transfer failures after MCU-only resets and the
  additional initialization that succeeded in the affected trials.
  The exact transfer phase at reset was unobserved.
- The evidence summaries now list only the runs that a current statement
  depends on; the report index lists the others.

### Removed

- Removed the finished implementation promptset
  [`docs/prompts/`](https://github.com/janhavelka/LDC161x/tree/v4.0.0/docs/prompts)
  and the finished audit records
  [`docs/CODE_AUDIT_RESOLUTION.md`](https://github.com/janhavelka/LDC161x/blob/v4.0.0/docs/CODE_AUDIT_RESOLUTION.md)
  and
  [`docs/RETAINED_BRANCH_AUDIT.md`](https://github.com/janhavelka/LDC161x/blob/v4.0.0/docs/RETAINED_BRANCH_AUDIT.md)
  from the tree. They remain available at tag `v4.0.0`.
- Removed two superseded hardware reports, the `a024e67` lifecycle matrix and
  the `ef98803` soaks stopped by a host restart. Later complete runs of the
  same code replace them.

### Fixed

- The HIL runner stopped reading a response when a USB read ended in `>`
  inside usage or help text (for example `<value>` or `<count> `), then failed
  the command for a missing prompt. It now stops only at a prompt line, as its
  classifier already required. Three failed attempts on 2026-12-08 had
  matching response endings. Their repeats succeeded before this change.
- Corrected API comments in `LDC161x.h` and `LDC161x.cpp`: a STATUS read also
  clears DRDY; `sleep()` performs at most one CONFIG write, returns `OK`
  without I2C when the chip is already asleep, and leaves `DIRTY` with
  `ConfigFault` provenance after a write that may have reached the device; the
  wake-drain note describes the paired read. No executable code changed.
- Corrected the README, this changelog and the maintained guides after the
  4.0.0 release, including stale evidence counts, the ESP-IDF transport error
  code note and the MCU-only restart pass condition.

**Hardware evidence**

- F2 `02dfa88` completed two 12-hour batch soaks with 218 cycles and
  2,995,034 driver attempts without a recorded transfer failure. Both
  boards passed the final sensor and lifecycle gates. The separate
  channel checks reported 2,200 selected rejections with zero counted
  transfers. The native example ran on COM3 and Arduino on COM18.
- F2 `ef98803` recorded 80 MCU resets during workloads. Eight boot
  initializations needed one additional attempt. Of 175 cancellation and
  deadline trials, 66 cancelled, 57 timed out, 51 succeeded and one
  configuration write failed.

## [4.0.0] - 2026-12-07

### Added

- General C++17 integration instructions and portable owner-deadline,
  raw-count storage, and ambiguous-NACK requirements.
- HIL live mode matrix and sensor/no-sensor soaks for Arduino and native
  ESP-IDF, with strict per-channel/per-sample evidence validation.
- Bounded manual HIL procedures with pass criteria for sensor mapping, INTB,
  SD, power/restart, address/variant, cancellation, and shared-bus faults.
- Standalone compilation of every packaged public header, packaged version
  and ESP-IDF input checks, and time limits for package-consumer checks.
- ESP-IDF I2C procedure for this chip in `docs/IDF_PORT.md`: bus
  requirements from the datasheet, new-master bus and device setup, the
  ESP32-S3 400 kHz timing correction with its bench evidence, local native
  builds, hardware bring-up, and how to diagnose speed-dependent failures.
- Repository-only implementation promptsets in `docs/prompts/` for the
  wake-freshness, pending-conversion naming and boot-console findings, with
  their resolution records. The hygiene check allows that directory;
  `idf_component.yml` excludes it.
- Opt-in `esp32s3_likal_head` PlatformIO environment for an ESP32-S3 with a
  Likal_coils sensor head: LDC1612 at `0x2A`, main coil on CH0 and reference
  coil on CH1 scanned in sequence, external 24 MHz clock. Its drive code and
  sensor bounds are free-air bench values. Example-only.
- Opt-in settings for running the native ESP-IDF example on a native-USB
  ESP32-S3 fixture: `sdkconfig.defaults.usb_serial_jtag` selects the USB
  Serial/JTAG console (the example then installs its driver, which `select()`
  input needs), and `sdkconfig.defaults.likal_head` selects a new menuconfig
  profile with the Arduino `esp32s3_likal_head` values. On the USB
  Serial/JTAG console the example flushes each prompt with `fflush()` and
  `fsync()`, which waits at most about 50 ms; without it the prompt, which has
  no trailing newline, stayed in the driver and the HIL runner timed out on
  its first command. The default build is unchanged.

### Changed

**Breaking changes**

- Renamed the package, GitHub repository, include directory, namespace and
  driver class from `LDC1614` to `LDC161x`. The generated `Version.h` macros
  (for example `LDC161X_VERSION_STRING`), the `LDC161X_REPRODUCIBLE_BUILD`
  build variable and the example build macros now use the `LDC161X_` prefix
  instead of `LDC1614_`. Repository tools and example sources follow the new
  name, for example `tools/ldc161x_hil_runner.py`. The native ESP-IDF example
  requires the component `LDC161x`, and ESP-IDF names a component after its
  directory, so the checkout directory must have that name. Select the exact
  chip with `DeviceVariant::LDC1612` or `DeviceVariant::LDC1614`.
- Replaced `wake()` with the poll-driven job
  `startWake(operationId, deadlineMs)` (`JobKind::WAKE`, new phase
  `JobPhase::DRAIN_STALE_DATA`). While the chip is still asleep it reads
  `DATAx_MSB` and then `DATAx_LSB` of every physical channel, then writes the
  waking CONFIG value: 5 transfers on LDC1612, 9 on LDC1614. It returns `OK`
  without admitting a job when the chip is already active. A failed,
  cancelled or expired drain leaves the chip asleep and its configuration
  trusted; an ambiguous CONFIG write failure leaves the state `DIRTY` with
  `ConfigFault` provenance. The example `wake` command is now a scheduled job
  in both CLIs and prints `wake already_active=1` when no job was needed; the
  HIL runner checks it as a job.
- Renamed the acquisition evidence that named a pending newer conversion as
  data loss: `SampleQualityFlag::DATA_LOST` is now
  `SampleQualityFlag::NEWER_CONVERSION_PENDING` (same bit, `1U << 7`), and
  `SampleBatch::overrunChannels` is now `SampleBatch::newerConversionPending`.
  Both are set when STATUS-after shows `UNREADCONVx` for a channel the job
  just read. The bit alone does not invalidate the sample. It cannot date
  a conversion relative to the LSB read or count overwritten results.
  There are no deprecated aliases. Both
  example CLIs print `newer_pending=` instead of `overrun=` in `batch`,
  `samplerate_sample` and `session_channel` lines, and
  `NEWER_CONVERSION_PENDING` instead of `DATA_LOST` in `quality_names`; the
  CLI contract and the HIL runner require the new names.

- The working tree now holds short Markdown reports under `docs/reports/`.
  Raw runner JSON and serial transcripts are excluded from the tree. The
  2026-08-04 raw transcripts and runner JSON were replaced by reports that
  keep their facts, byte counts and SHA-256 and name the commit from which
  the raw files can be recovered. New reports cover the 2026-12-04,
  2026-12-05 and 2026-12-07 ESP32-S3 + LDC1612 runs, including the 12-hour
  soak and the `1992a80` gates on the Arduino and native ESP-IDF examples,
  and `docs/HIL_VALIDATION.md` describes the current evidence per fixture.
- Unified author, copyright and contact metadata: THYMOS Solution s.r.o.,
  Jan Havelka, info@thymos.cz. `library.json` now names the GitHub repository
  as its homepage.

### Fixed

- Allow application-owned INTB handling without a driver GPIO observer, and
  compare FIN/FREF and OFFSET limits as exact divider ratios instead of
  rejecting valid profiles after whole-hertz rounding.
- Correct the normal-drive amplitude formula and document that CH0 high-current
  mode ignores IDRIVE. Clarify automatic-amplitude precision tradeoffs,
  ISR ownership, and nominal timing limits.
- Enforce Table 43's selected-channel RCOUNT and SETTLECOUNT minimums in
  single-channel mode too, and reject conversion windows shorter than one
  divided sensor-input period within the declared frequency/clock bounds.
  `cmd::CONVERSION_RCOUNT_MIN` and `cmd::CONVERSION_SETTLE_MIN` name the
  limits; `MULTI_RCOUNT_MIN` and `MULTI_SETTLE_MIN` remain as aliases.
- Correct the native device model's scan-complete data-ready and sticky
  first-error behavior; add focused timing/readiness regressions.
- Remove the diagnostic sample-rate command's destructive pre-read in both
  frameworks. Readiness now uses per-channel freshness from the acquisition
  itself, including fresh channels before the end of a sequential scan.
- Drain unread flags before waking to avoid marking sleep-cleared data
  fresh. On 5 December an LDC1612 showed STATUS `0x000C` in sleep,
  `0x0000` after the two MSB reads, `0x0000` immediately after wake
  and `0x404C` on a later read. The released drain reads each
  `DATAx_MSB`/`DATAx_LSB` pair. In a separate 7 December comparison
  the first delayed read returned zero low words twice after MSB-only
  drains. The paired-drain case returned nonzero low words.
- The native fixture preserves unread flags through STATUS reads and
  sleep and clears each flag on the matching MSB read. It models a
  pending low word after an incomplete pair. The bench comparison did
  not establish that internal mechanism.
- The ESP32-S3 Arduino example requests a 4096-byte HWCDC transmit buffer
  before `Serial.begin()`. Two earlier boots with no host timed out
  after one transfer. Both recorded no-host boots with the larger buffer
  succeeded. A late opener received no bytes in one observation window.
  Use `result` to inspect the boot job. The write timeout, ESP32-S2
  and native consoles were unchanged.
- Reject incomplete or contradictory HIL batch, chip identity, and firmware
  provenance evidence, and bound host receive/transcript memory with visible
  failure when exhausted.
- Reject unexpected firmware restarts during every HIL command, retain partial
  output after serial failures or interruption, and apply the receive limit to
  the complete asynchronous response. Host exception text alone no longer
  counts as evidence of attached hardware.
- Use the mandated Windows PlatformIO wrapper in the clean-consumer checker;
  execute the packaged consumer and compile with strict warnings, exceptions
  and RTTI disabled.
- Clarify typical versus guaranteed timing, normal versus high-current lookup
  values, PCB layout/test access, and the datasheet feature coverage.
- Distinguish configuration replay from register readback, acquisition success
  from measurement quality, and current branch changes from the published
  release. Expand callback contracts, example build instructions, and HIL
  setup and failure handling.
- Corrected post-release documentation state: added the missing `[3.2.0]`
  changelog link definition, moved the `[Unreleased]` comparison base to
  `v3.2.0`, and restated the release/HIL prose so it describes `3.2.0` as
  published rather than pending publication.
- The diagnostic `samplerate` session in both CLIs no longer rejects a sample
  only because a newer conversion is pending on its channel. The bit
  means the channel was unread again at STATUS-after. It is still
  printed (now as `newer_pending=`) and still sets detail bit `0x10` when
  another condition rejects the sample. The HIL runner accepts
  `newer_pending=1` in per-sample samplerate records, no longer fails sensor
  fixtures on nonzero `newer_pending=` session counts, and accepts sample
  quality `0x0081` (FRESH plus `NEWER_CONVERSION_PENDING`).
- Corrected public and integration documentation against the datasheet: a
  STATUS read clears the latched error bits and `ERR_CHAN` and de-asserts INTB
  but does not clear `UNREADCONVx`, which a `DATAx_MSB` read clears. Sleep
  clears DATA, but the datasheet does not state that it clears `UNREADCONVx`,
  and on the LDC1612 bench it did not; `startWake()` now clears the stale
  flags before waking (see the breaking change above). The
  `NEWER_CONVERSION_PENDING` flag does not detect an overwritten unread
  conversion.
- Added a linker wrapper for `_i2c_hal_set_bus_timing` to both ESP32
  examples. On ESP32-S3 it targets at least 500 ns SDA hold and
  1.35 µs SCL low. An LDC1612 bench sweep reported failed transactions
  at 300 and 325 ns and successful ones at 350 ns and above for the
  sampled combinations. The `esp32s3_likal_head` environment requests
  400 kHz. Verify wire timing on each target.
- Stop recompiling the framework on every PlatformIO build: `generate_version.py`
  also runs as a `post:` script and adds the build time and commit to project
  sources only.
- The HIL runner no longer ends long soaks at 128 MiB of transcript. With
  `--raw-transcript-out` it streams the raw transcript up to 2 GiB
  (`MAX_TRANSCRIPT_BYTES`); a 24-hour sensor soak at the default cadence
  writes about 0.8 GB (measured 9.2 kB/s on ESP32-S3 with an LDC1612). Host
  memory keeps at most 128 MiB of transcript and then only distinct identity
  and binding lines, so the run-wide consistency checks still cover the
  whole run. The raw file is no longer rewritten from memory, Markdown embeds
  a transcript only up to 1 MiB, and a soak stopped by a capture limit, file
  error or interrupt records its complete cycles instead of reporting that it
  did not start. The JSON `transcript_capture` field records whether the
  transcript was streamed, the limits, and whether the in-memory copy is
  complete. Without `--raw-transcript-out` the 128 MiB limit remains.

## [3.2.0] - 2026-09-09

### Fixed

- Validate internal-oscillator limits and conservative timing against the full
  guaranteed 35 MHz to 55 MHz range, independent of the nominal value supplied
  for frequency conversion.
- Preserve coherent channel validity when STATUS-after reports that a newer
  conversion is pending, while retaining overrun/data-loss evidence.
- Preserve the identity-before-apply fence across raw writes, reset failures,
  cancellation, and partial jobs; retain successful replay write effects in
  terminal results.
- Report possible destructive read effects for ambiguous failed STATUS and
  DATA-MSB transactions, and avoid deriving range faults from stale zero data.
- Keep cancelled/timed-out CLI sessions distinct from failures, count verify
  read failures once, and emit an unambiguous ISO-like build timestamp.
- Reject contradictory cached-operation evidence in the HIL parser and enforce
  audited terminal-outcome/verify behavior parity across both diagnostic CLIs.

### Changed

- `SampleBatch::validChannels` now includes fresh, coherent samples with no
  decoded range/silicon error even when STATUS-after reports a newer conversion
  pending. These channels were previously excluded. `overrunChannels` and
  `DATA_LOST` evidence remain visible and may coexist with validity; owners
  requiring a non-overrun batch must check that evidence separately.
- Removed the redundant trailing sleeping CONFIG write from full replay. For
  LDC1612/LDC1614 respectively, maximum callbacks decrease from 14/24 to 13/23
  for apply, from 16/26 to 15/25 for initialize, and from 17/27 to 16/26 for
  reset/reapply. Owners comparing exact transfer counts or scheduling from
  these budgets must account for the earlier completion.
- Documented combined-read, sleep-destruction, error-routing, result-draining,
  and sample-validity contracts and expanded their native regression coverage.

## [3.1.0] - 2026-08-05

### Added

- Public, bus-silent `validateConfig()` and canonical configuration-register
  expectation helpers for staged profile validation and exact masked readback.
- Comprehensive, table-driven Arduino and native ESP-IDF diagnostic CLIs with
  complete typed profile editing, register verification, INTB/SD visibility,
  pure calculation/decoder commands, and retained result/sample inspection.
- Fixed-memory cooperative protocol-qualified discovery, dump, verify,
  self-test, watch, stress,
  mixed-stress, sample-rate, and bounded soak sessions with cancellation and
  exact operation/session correlation.
- A host-only CLI contract manifest that enforces identical command, help,
  safety, evidence, and output schemas without compiling either framework's
  CLI implementation into the other.
- An explicit external-owner composition test covering immutable deadlines,
  one-transfer polling, cancellation/replacement, conservative transport-fault
  classification, invalidation, and full reinitialization.
- Bounded Arduino no-sensor HIL soak execution with explicit duration, complete
  cycle counts, per-command outcomes, latency/reset counters, exact final
  active-state checks, and optional raw transcript output.
- Sibling-library-style HIL configuration and invalid-input matrices covering
  safe cache-only setting boundaries, exact rejection output, recovery fences,
  and explicit `NOT_RUN` gates for sensor, INTB, SD, address/variant, drive, and
  active-cancellation fixtures.
- Native ESP-IDF LDC address discovery with the same bounded combined-read
  NACK/timeout/bus-error contract as the Arduino bring-up CLI.
- Explicit application-owned `busrecover` diagnostics in both example CLIs;
  recovery invalidates applied state and requires complete initialization.

### Changed

- Replaced the compressed diagnostic help with sibling-library-compatible ANSI
  coloring, aligned 32-column command rows, safety sections, symbolic statuses,
  complete configuration/progress/result/fault output, and named sample quality.
- Configuration commands now edit a fixed staged profile with zero I2C; one
  explicit validated commit updates desired state and the cooperative `apply`
  job remains the only path that writes the complete profile.
- Arduino serial input and native ESP-IDF console input are bounded per owner
  pass, and asynchronous commands defer their prompt until a correlated
  terminal result or diagnostic-session summary is printed.
- HIL stress and sensor-gated sample-rate coverage now use stable CLI
  scheduled/result envelopes for both maintained firmware profiles.
- Reduced validation status to repeatable release checks, retained evidence
  boundaries, and unresolved physical validation.
- Consolidated HIL artifact guidance into the maintained validation procedure;
  retained transcript-bearing JSON and raw serial captures while removing
  generated Markdown copies and completed report/audit narratives.
- Removed both rebuildable raw PDF extraction trees. All vendor PDFs, concise
  per-document summaries, and curated implementation notes remain.
- Removed unused library/example includes, an orphaned example LED constant,
  dead HIL and cross-project version-generator helpers, redundant CLI checks,
  stale PlatformIO flags, and the coverage environment that produced no report.
- Reduced CI to distinct checks; the HIL host suite already covers parser and
  no-port behavior, while the clean-consumer check already packs the library.
- Exported the maintained guides, contribution and Doxygen configuration, and
  primary datasheet so documentation links in packaged README files remain
  usable.
- Added a repository release procedure with the complete validation, commit,
  annotated-tag, push, and GitHub publication commands.
- Added a CI hygiene check for broken local documentation links, generated or
  one-time tracked files, and JSON/raw HIL transcript integrity.
- The version generator now synchronizes and checks `idf_component.yml` and
  Doxygen project metadata from the authoritative `library.json` version.
- Pin maintained Arduino builds to pioarduino `55.03.311` (Arduino 3.3.11,
  ESP-IDF 5.5.5 libraries). PlatformIO is pinned to the required 6.1.19 host
  version. The example I2C frequency is now an explicit compile-time setting,
  reported at startup, so 100/400 kHz HIL comparisons retain their actual
  condition. Every target must still repeat combined write/read and controlled
  NACK testing.
- The Arduino and native ESP-IDF diagnostics now share one example-owned
  ESP-IDF new-master transport with exact backend error detail and bounded
  explicit controller recovery. Recovery removes the owned device,
  deletes/recreates the owned bus, and recreates the device handle; it does not
  line-clear or use an address-only ACK as admission. Initial open rolls back
  the bus if device registration fails. The redundant Wire adapter and unused
  host framework stubs were removed. Complete combined identity reads and
  replay remain mandatory after recovery.

### Removed

- Removed superseded HIL parser/recovery experiments, duplicate embedded
  transcripts, generated report copies, and historical debug bundles from the
  current evidence archive. Commit `d3b434a` retains the 20260722, 20260803,
  and 20260804 evidence removed at release; the generated Markdown report
  copies were removed earlier in this cycle and remain at `0fef0f9^`
  (`117c4f8`).
- Removed the consumer-specific work ledger and the obsolete
  `prompts/**` package exclusion from this generic library repository.
- Removed the duplicate legacy prose `stress` summary and its host-parser
  fallback; the structured counted/rate record remains the command contract.

### Fixed

- Arduino and native ESP-IDF sample-rate sessions now apply the same bounded
  readiness gate and reject stale, invalid, faulted, overrun, or out-of-range
  samples instead of counting transport success as measurement success.
- Diagnostic sessions retain the latest correlated core result and print full
  effect, phase, register, channel, status, and configuration-fault provenance
  on failed or cancelled acquisitions.
- HIL register-read/write and job-progress evidence now parses the current
  structured metadata fields, requires unique complete records, reconciles
  session counters, and verifies exact identity decode output instead of
  rejecting valid records or joining stale fields across lines.
- CLI input length checks are bounded before copying, asynchronous work rejects
  a missing monotonic-clock callback instead of freezing at time zero, and
  cancelling a synchronous session no longer emits a second deferred prompt.
- Removed the experimental fixed post-reset delay after COM8 evidence showed it
  did not correct the ESP-IDF transport failure. Reset/reapply remains fully
  cooperative and reports the first reset-adjacent transport error unchanged.
- ESP-IDF 5.5.x raw `ESP_ERR_INVALID_STATE` transaction failures are no longer
  mislabeled as shared-bus failures. The driver uses that value for every
  synchronous transaction that does not reach `DONE`, including an ordinary
  NACK, so the example retains raw detail 259 while returning generic
  `I2C_ERROR` and avoiding destructive owner-wide escalation.
- ESP32 example recovery no longer line-clears after an ambiguous transaction
  result or reports an address-only ACK as device recovery. It reconstructs
  controller resources, invalidates applied state, and requires complete
  initialization/replay to qualify the LDC.
- Retained COM8 phase evidence now distinguishes raw ESP-IDF detail 259 from
  the observed wire-level failure: the LDC acknowledged its write address and
  register pointer but rejected the repeated-start read address until a true
  target rail cycle. Recovery guidance therefore terminates the operation,
  avoids register retry/line clearing, and prefers bounded device-local SD or
  power recovery followed by full identity and replay.
- Exact clean COM8 evidence now includes a 187/187-command non-reset matrix and
  a 3,600-second, 2,926-cycle controller-reconstruction/re-admission soak with
  32,186 commands, zero failures/unknowns/resets, and 32 ms worst latency. A
  separate MCU-only upload/reboot recurrence still required a true LDC rail
  cycle, so independent MCU reset is an explicit hardware integration gate.
- `selftest` is now a real bounded diagnostic rather than an alias for two
  identity reads; it reports explicit pass, failure, and fixture-dependent skip
  counts.
- Acquisition output now includes both STATUS snapshots, raw register halves,
  calculated frequency/range evidence, configuration revision, and symbolic
  quality; driver output includes full cached configuration-fault provenance.
- Long HIL runs journal raw serial evidence incrementally and convert serial
  command or serial-context close exceptions into explicit failed artifacts
  instead of losing the complete run before output creation.
- Expected HIL failures can be scoped to one normalized command so a known
  negative reset result cannot mask recovery, replay, or identity failures.
- Reduced custom soak gates require explicit opt-in and are labeled separately
  from the complete default matrix in both JSON and rendered reports.
- The HIL runner now refuses to enter a timed soak unless every base command,
  firmware/fixture expectation, and reset-banner check passes; complete-cycle
  accounting no longer treats a partially executed cycle as complete.
- Firmware-restart detection now matches only the maintained Arduino/native
  boot banners. Normal `help` output no longer blocks every full soak, and an
  actual base-command failure takes precedence in the recorded gate reason.
- Raw writes, destructive all-register dumps, silicon reset/reapply, owner bus
  recovery, invalidation, mixed stress, and example-owned shutdown transitions
  require explicit confirmation and preserve dirty/unknown state evidence.
- The no-sensor HIL classifier now accepts observed silicon sensor-condition
  flags only when the command still supplies its required structured evidence;
  transport, identity, timeout, and nonzero-status failures remain failures.
- Failed identity reads during re-initialization now invalidate previously
  trusted applied configuration and retain exact `ConfigFault` provenance.
- Acquisition reports destructive-read effects only after a STATUS or DATA-MSB
  transaction succeeds; an address NACK before any read no longer claims a
  hardware side effect.
- Amplitude-high/low fault samples remain explicit but are no longer included
  in `validChannels`.
- OFFSET validation now includes `FIN_DIVIDER`, matching the public frequency
  calculation and preventing an accepted offset from masking the configured
  minimum sensor frequency.
- Diagnostic discovery now refuses to interleave with an active cooperative
  driver job, tests only the two supported LDC strap addresses with complete
  combined identity reads, and no longer runs implicitly at Arduino startup.
  The HIL sequence explicitly reconstructs the application-owned controller
  and replays configuration after controlled absent-address NACK traffic.
- ESP32-S2 internal-USB uploads now use automatic 1200-baud bootloader entry,
  wait for port re-enumeration, avoid a second pre-flash reset, and hard-reset
  back into the application instead of requiring operator reset cycles or
  remaining in the flasher stub.
- Maintained ESP32 PlatformIO uploads suppress esptool's Unicode progress bar,
  avoiding Windows console-encoding failures that can interrupt a flash and
  leave the native USB loader endpoint occupied.
- Native ESP-IDF optional-GPIO mask construction now shifts a validated runtime
  index, avoiding ESP-IDF 6 compile-time overflow diagnostics when INTB is
  configured as `GPIO_NUM_NC`.
- Absolute 64-bit job deadlines now use half-range wrap-safe comparison, so a
  valid deadline immediately after `uint64_t` rollover is not timed out early.
- The HIL runner rejects non-finite timing arguments and applies one absolute
  command timeout across both scheduled and terminal async responses.
- The HIL runner strips ANSI only for parsing while retaining raw evidence,
  distinguishes expected no-sensor quality counters from transport failures,
  activates both fixture profiles after initialization/reset replay, validates
  the true RCOUNT boundaries, requires a clean final staged profile, and stops
  at the first unexpected base-command failure. Every unsent command is
  retained as explicit `NOT_RUN` instead of exercising a poisoned backend.
- HIL JSON now references the separately retained raw transcript by filename,
  byte count, and SHA-256 instead of embedding a duplicate full transcript.
- Release, validation, and HIL documentation now separates the retained
  no-sensor evidence from exact-release and sensor-equipped acceptance.
- Added explicit repository line-ending rules for source, documentation,
  metadata, Windows command wrappers, and binary PDF references.
- Updated maintained GitHub Actions to the current Node 24-based checkout,
  Python setup, and cache major versions.

## [3.0.0] - 2026-07-22

### Added

- One fixed-memory cooperative job engine for initialization, configuration
  apply, software reset/reapply, and status-aware channel acquisition.
- Caller-owned nonzero `OperationId`, absolute 64-bit deadline, per-poll
  transport budget, cache-only `JobProgress`, bus-silent `cancelJob()`, and a
  fixed two-entry exactly-once terminal `OperationResult` FIFO.
- Full terminal provenance: success/failure/cancel/timeout outcome, destructive
  read and partial/indeterminate write effects, desired configuration revision,
  and structured `ConfigFault` with the original status, phase, register, and
  channel.
- Fixed `SampleBatch` with pre/post DATA STATUS snapshots,
  selected/valid/fresh/error/overrun masks, per-channel raw register words,
  28-bit count, silicon quality flags, and owner poll-boundary timestamp.
- Explicit `DeviceVariant`, `I2cAddress`, `Channel`, `ChannelMask`,
  `ReferenceClock`, sensor-frequency bounds, and typed `ErrorReporting`.
- Bus-silent `invalidateAppliedState()` for owner-observed removal, brownout,
  chip reset, shutdown, or shared-bus recovery.
- Checked `double` frequency calculation, conservative fixed-unit frame timing,
  nominal drive-current lookup, pure STATUS/DATA decoders, and error-policy
  encoder.
- Behavioral fake-device tests for shadow latching, UNREAD consumption,
  STATUS/error clearing, INTB deassertion, conversion overrun, and ambiguous
  transport writes, plus exhaustive phase failure/cancellation tables.
- Pinned host tools in `requirements-dev.txt` and an exact maintained Espressif
  PlatformIO platform URL.

### Changed

- Curated Doxygen now publishes the public headers plus maintained integration,
  validation, and HIL guides while excluding internal instructions and raw
  vendor/reference trace material.
- Documentation generation now fails on undocumented public API, missing
  parameter documentation, and Doxygen documentation errors, and is exercised
  in CI.
- Reconciled README navigation, contribution checks, validation evidence, and
  the consolidated v3.0.0 release identity.
- Expanded native tests with exact LDC1612/LDC1614 replay transcripts, precise
  phase/register/channel provenance, four-channel acquisition faults,
  cancellation/deadline paths, freshness, lifecycle, one-transfer boundaries,
  clock/OFFSET/frequency endpoints, and individual register-field encodings.
- Removed unused v2-era example helper headers and their stale guard
  requirements; current examples retain only their actual owners.
- Clarified monotonic 64-bit owner time, non-reentrant callbacks, poll-boundary
  timestamps, external-owner retry boundaries, release-tag verification, and HIL
  evidence limits.
- **Breaking:** `begin(config)` is replaced by zero-I2C `bind(config)` followed
  by `startInitialize(id, deadline)`, budgeted `poll()`, and exactly-once
  `takeResult()`.
- **Breaking:** `readChannel`, `readAllChannels`, `readFreshChannels`, and
  `startReadChannels` are replaced by one `startAcquire()` protocol that always
  preserves destructive STATUS evidence and commits a complete batch only.
- **Breaking:** `syncConfig()` becomes `startApplyConfig()`;
  `resetAndReapply()` becomes `startResetAndReapply()`.
- **Breaking:** `tick()`, blocking read helpers, driver-owned `recover()`, the
  OFFLINE/DEGRADED state machine, retry/backoff policy, and bus/hard-reset hooks
  are removed. Applications retain scheduling, health, retry, and recovery
  authority; `TransportStats` is non-authoritative diagnostics only.
- Default `Config` is intentionally invalid. Variant, address, reference clock,
  channel mask/profile, mode, deglitch, and readiness/error policy must be
  explicit before binding.
- Applied configuration is represented as unknown/applying/applied sleeping/
  applied active/dirty. Acquisition rejects untrusted or inactive hardware
  state, and matching identity after return still requires complete replay.
- Arduino and native ESP-IDF diagnostic examples now advance no more than one
  driver transport callback per service pass and consume terminal results by ID.
- HIL defaults were migrated away from removed v2 commands. Asynchronous v3
  jobs require correlated terminal-result evidence; immediate `IN_PROGRESS`
  output is not classified as completion.
- Documentation now states DATAx_MSB/STATUS/UNREAD/INTB destructive effects,
  sequential non-simultaneous channel timing, concurrency/ISR/latency limits,
  external-owner retry/deadline/recovery policy, and exact operation maxima.
- `native_cov` is described as coverage instrumentation only because no report
  or threshold is produced.

### Removed

- Removed one-time implementation instructions and superseded COM8 dry-run and
  empty-payload audit artifacts. Current guides, cited chip-only hardware
  evidence, and vendor-source traceability remain.

### Fixed

- Divide each poll's remaining deadline across the callbacks actually left in
  the job, so a large caller budget cannot spuriously shorten callback timeouts
  near completion.
- Validate external reference-clock tolerance and the datasheet OFFSET versus
  minimum-sensor-frequency constraint with overflow-safe worst-case arithmetic.
- Treat a confirmed address NACK as a known no-device-mutation result while
  retaining conservative ambiguity for timeout, bus, and data-NACK failures.
- Make advanced raw access variant-aware and reject writes to read-only
  DATA/STATUS/identity registers.
- Require trusted active configuration before destructive readiness polling.
- Correct the behavioral fake so wrong-address transactions cannot mutate
  device or destructive-read state.
- Require command-specific HIL evidence, exact device identity, configured
  address/channel facts, clean firmware-reported Git identity, and nonzero exit
  for ambiguous verification runs. Host and flashed firmware revisions are now
  recorded separately.
- Distinguish normal address NACK from Arduino scan transport failures and stop
  the bounded diagnostic scan on timeout/bus error.
- Share one timeout budget across the Arduino combined write/read phases instead
  of allowing each phase to consume the full callback timeout.
- Include untracked source files in flashed-firmware cleanliness metadata and
  report Git status failures as unknown rather than clean.
- Install Graphviz with Doxygen in CI so enabled include and collaboration
  diagrams do not fail documentation generation when `dot` is unavailable.
- Cold initialization, configuration replay, and reset/reapply can no longer
  monopolize an external bus owner in one library call.
- Deadline or application cancellation cannot leave an old job busy or permit
  a stale completion to be attributed to its replacement.
- Acquisition no longer discards the STATUS snapshot that can be destroyed by
  later DATA reads, nor publishes partial cache changes when a later phase
  fails or is cancelled.
- Raw endpoint saturation, watchdog, amplitude, zero-count, and data-loss
  conditions remain visible independently of transport success. Configuration
  trust remains explicit through applied state and acquisition admission.
- A transport failure that may have committed a write remains explicitly
  indeterminate and is never converted to success by a blind retry.

**Validation limits**

- Existing ESP32-S2/COM8 chip-only artifacts were produced against v2. They do
  not validate v3 IDs, deadlines, cancellation, result delivery, applied-state
  invalidation, or acquisition semantics.
- No committed raw v3 target transcript or logic trace validates sensor-attached
  conversion, INTB/SD, address variants, fault injection, exact board clock
  plans, coils, calibration, or soak behavior.

## [2.0.0] - 2026-07-01

### Added

- Dirty/sync-needed partial hardware-state contract with `Err::CONFIG_DIRTY`,
  `hardwareConfigDirty()`, `hardwareConfigDirtyError()`, `syncConfig()`, and
  dirty-state fields in `SettingsSnapshot`.
- Freshness APIs: `FreshChannelData` and `readFreshChannels()` for
  STATUS/`UNREADCONVx`-driven latest-versus-unread conversion handling.
- Poll-chunked I2C APIs for selected channel reads, cached config apply, and
  reset/reapply with one active job per driver instance.
- Clean package consumer compile guard that packs the library, extracts the
  archive, and compiles a consumer against the packaged public headers and
  source.
- HIL procedure and conservative runner: `docs/HIL_VALIDATION.md` and
  `tools/ldc1614_hil_runner.py`. A no-hardware run is
  `NOT_RUN`, not a pass.
- Reproducible version metadata controls through `SOURCE_DATE_EPOCH` and
  `LDC1614_REPRODUCIBLE_BUILD=1`.
- Maintained docs index and validation status pages that separate software
  hardening evidence from hardware validation limitations.
- ESP-IDF component metadata, root `CMakeLists.txt`, and an interactive
  `examples/esp_idf/basic` CLI application using the ESP-IDF new I2C master
  driver, `esp_timer`, FreeRTOS yield hook, optional INTB GPIO hook, and
  optional bus/hard reset callbacks.
- Arduino diagnostic CLI coverage through `examples/common/Ldc1614Cli.cpp` and
  a separate ESP-IDF fixed-buffer native CLI with a contract-checked safe command
  subset.
- `tools/check_idf_example_contract.py` to guard ESP-IDF CLI parity, native I2C
  driver usage, and absence of Arduino compatibility facades.
- IDF port notes documenting the framework-neutral core boundary and validation
  status.
- Explicit `readDataReady(bool&)` API for DRDY checks with `Status` error reporting.
- Expanded settings snapshot API: `getSettings(SettingsSnapshot&)`, by-value `settings()`, `driverState()`, and per-channel `hasSample()`.
- Public timing helpers `calcSettleTimeUs()` and `calcSampleTimeUs()`.
- Runtime setters for single-channel mode, auto-scan sequence, deglitch bandwidth, `ERROR_CONFIG`, INTB output, reference clock source, sensor activation policy, RP override, auto amplitude correction, and high-current drive.
- `Status::is(Err)` for type-safe error checks.
- Validation for `ERROR_CONFIG` reserved bits and LDC1612 round-robin sequence limits.
- Native tests for data-ready error propagation, STATUS parsing, channel data parsing, recovery identity validation, runtime setter cache commits, and configuration constraints.
- Native tests for public raw-register preconditions, invalid register rejection, explicit channel-count rejection, non-finite reference clocks, and stalled-clock blocking wait timeouts.
- Native coverage proving latched `OFFLINE` blocks normal I2C operations without touching the bus while `recover()` remains the explicit recovery path.
- Bringup CLI commands covering the runtime configuration surface, identity readback, reinitialization aliases, and timing calculations.

### Changed

- `LDC1614` copy and move construction/assignment are deleted to avoid implicit
  duplication of non-owning transport callbacks and cached device state.
- `sampleTimestampMs()` may return `0` for a valid cached sample; use
  `hasSample()` or `getLastSample()` validity status to test whether a sample is
  present.
- Full configuration apply and runtime configuration writes now document and
  report dirty hardware/cache divergence when a multi-register sequence can
  partially reach the device.
- ESP-IDF diagnostic CLI path now uses native fixed-buffer sources and is guarded
  against Arduino facade/shared Arduino CLI leakage.
- Active poll-chunked jobs block other public I2C APIs with `BUSY` until
  `poll()` completes or fails the job.
- `probe()` now preserves non-address transport failures instead of collapsing
  all I2C failures into `DEVICE_NOT_FOUND`.
- Recovery backoff is enforced only when `Config::nowMs` is configured, avoiding
  permanent `BUSY` recovery behavior in no-timebase integrations.
- Package export contents are explicit in `library.json`, and ESP-IDF CMake now
  checks generated `Version.h` consistency instead of mutating source trees.
- Readiness wording was tightened across maintained docs and metadata. Hardware
  validation remains pending for target boards and sensors.
- Removed Arduino `millis()` and `yield()` fallbacks from the driver core.
  Applications should provide `Config::nowMs` and `Config::cooperativeYield`
  when blocking helpers need wall-clock time or cooperative scheduling.
- Declared `espidf` framework support in PlatformIO metadata while keeping the
  Arduino example functionality equivalent through example-local hooks.
- Doxyfile project metadata now matches `library.json`.
- Explicit recovery/reset bypass internals now use the shared `ScopedOfflineI2cAllowance` / `_reassertOfflineLatch()` procedure so failed recovery attempts that begin from `OFFLINE` keep the latch asserted.
- Doxyfile inputs now focus generated API docs on public headers and top-level
  project docs, avoiding extracted application-note math warnings.
- Reference documentation now uses human-readable vendor PDF names and keeps
  compact notes, application notes, how-to guides, and raw PDF markdown under
  `docs/reference/`.
- Blocking read helpers now propagate `readDataReady()` failures instead of converting I2C errors into timeouts.
- Blocking read helpers now have a finite poll cap even if the injected clock callback stops advancing.
- Runtime setters now commit cached configuration only after successful register writes.
- `begin()` now resets cached runtime/health before validation, normalizes `offlineThreshold = 0` to one, and startup I2C no longer inflates runtime success counters.
- `recover()` now validates both `MANUFACTURER_ID` and `DEVICE_ID` and documents the recovery ladder.
- Public raw register helpers now reject calls before `begin()` and reject addresses outside the LDC1614 register map before touching I2C.
- README now documents runtime setters, configuration constraints, CLI coverage, and STATUS/INTB data-ready behavior.
- Health behavior is now standardized on latched `OFFLINE`: normal public I2C operations return `BUSY` with `Driver is offline; call recover()` and do not touch I2C until `recover()` succeeds.
- Arduino and ESP-IDF examples maintain overlapping diagnostic behavior through
  repo-local command/source contract checks while each framework owns its own
  bus, timing, CLI input, and pin setup.
- Core timing guard now enforces zero Arduino timing calls/includes in
  `include/` and `src/`.

### Fixed

- Blocking timing/freshness helpers validate clock callbacks before polling,
  preserve data-ready/status failures, and expose fresh unread conversions
  explicitly.
- Expanded native tests and fake-bus fault injection cover lifecycle, health,
  register, validation, recovery, timing, and poll-budget behavior.
- INTB data-ready checks now read STATUS when the pin is asserted so sensor errors are not misreported as data-ready events.
- Channel cache and calculation helpers now reject channels outside the configured LDC1612/LDC1614 channel count.
- Recovery identity mismatches now update health counters/state instead of returning a semantic failure with a healthy driver state.

**Validation limits**

- Local pure ESP-IDF builds require `idf.py` or CI logs and must not be inferred
  from PlatformIO Arduino builds.
- ESP32-S2 no-sensor HIL logs under `docs/reports/` validate LDC1614 identity,
  I2C register access, configuration readback, reset/reapply, recovery, and
  bounded precondition/error paths with the chip present at `0x2A`.
- No committed sensor-attached HIL logs validate live DATAx/STATUS conversion
  side effects, INTB/SD behavior, address strap variants, fault injection, board
  clock plans, sensor limits, or soak behavior.

## [1.0.0] - 2026-04-05

### Added

- Initial release of the LDC1614/LDC1612 driver library.
- Complete register map in `CommandTable.h` with all addresses, bit masks, field values, and per-channel address helpers.
- `Status` struct with error codes including `SENSOR_ERROR` for device-reported faults.
- `Config` struct with transport callbacks, per-channel configuration, global conversion settings, and health tracking.
- `LDC1614` driver class with managed synchronous architecture and 4-state health tracking (UNINIT/READY/DEGRADED/OFFLINE).
- Lifecycle: `begin()` with comprehensive config validation, `tick()`, `end()`.
- Diagnostics: `probe()` (raw, no health tracking) and `recover()` (tracked).
- Data readback: `readChannel()`, `readAllChannels()`, `dataReady()` (INTB pin or STATUS polling).
- Device status: `readDeviceStatus()` with full error flag parsing, `readStatusRaw()`.
- Control: `sleep()`, `wake()`, `softReset()`.
- Runtime configuration (sleep mode only): `setActiveChannel()`, `setRcount()`, `setSettleCount()`, `setClockDividers()`, `setOffset()`, `setDriveCurrent()`, `readInitIdrive()`.
- Raw register access: `readRegister16()`, `writeRegister16()`.
- Utility: `calcSensorFrequency()`, `calcConversionTimeUs()`.
- Transport wrapper architecture: Raw and Tracked wrappers with health tracking in tracked layer only.
- Example helpers in `examples/common/` (BoardConfig, Log, I2cTransport, I2cScanner, CommandHandler, BusDiag, BuildConfig).
- Interactive CLI example in `examples/01_basic_bringup_cli/`.
- Native contract tests with FakeBus mock covering Status, Config, lifecycle, health transitions, and transport validation.
- PlatformIO build configuration for ESP32-S2, ESP32-S3, and native test environments.
- Auto-generated `Version.h` via `scripts/generate_version.py`.
- Lifecycle accessors `isInitialized()` and `getConfig()` for cached state inspection without extra I2C.
- Blocking read helpers `readChannelBlocking()` / `readAllChannelsBlocking()` plus sample-cache helpers (`getLastSample()`, `sampleTimestampMs()`, `sampleAgeMs()`).
- `getSettings()` snapshot coverage in the public API and README.

### Changed

- README and bringup example documentation now describe `resetAndReapply()`, raw `readRegister16()` / `writeRegister16()` access, and the full `examples/common/` helper set.
- CLI help now marks raw register writes as diagnostic/service operations that can desynchronize cached config until reinitialization.

[Unreleased]: https://github.com/janhavelka/LDC161x/compare/v4.0.1...HEAD
[4.0.1]: https://github.com/janhavelka/LDC161x/compare/v4.0.0...v4.0.1
[4.0.0]: https://github.com/janhavelka/LDC161x/compare/v3.2.0...v4.0.0
[3.2.0]: https://github.com/janhavelka/LDC161x/compare/v3.1.0...v3.2.0
[3.1.0]: https://github.com/janhavelka/LDC161x/compare/v3.0.0...v3.1.0
[3.0.0]: https://github.com/janhavelka/LDC161x/compare/v2.0.0...v3.0.0
[2.0.0]: https://github.com/janhavelka/LDC161x/compare/v1.0.0...v2.0.0
[1.0.0]: https://github.com/janhavelka/LDC161x/releases/tag/v1.0.0
