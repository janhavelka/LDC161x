# Preserve acquisition-time values in both LDC161x CLI caches

Execute this as **one implementation task**. Deliver the correction, regression
coverage, documentation and verification. This file is the entire promptset.
Preparation baseline `b29942fa71e302dfb34675ab5cde9033874847f6`.
Fetch the current branch before editing and record the actual starting SHA.
Recheck all assumptions if the code has moved.

## Scope and ownership

Read the root [AGENTS.md](../../AGENTS.md), any applicable nested instructions,
[contribution rules](../../CONTRIBUTING.md), [CI workflow](../../.github/workflows/ci.yml),
[review](../FINDING_REVIEW.md) and [reproduction](../VALIDATION_STATUS.md#cached-sample-display).
Only the 25 December functional finding #1 remains a demonstrated software
bug. Keep the F02, F17, F23 and F26 corrections from `06d771f`. R1 is product
qualification. R2 records two unexplained historical read failures. Leave
both open. No reset delays, retries, bus changes, new hardware claims,
flashing, version bump, release, or work on another repository.

1. Inspect upstream, branch, status and diff. Fast-forward only when safe.
   Keep the existing branch and worktree. Preserve unrelated work.
2. **Spawn two subagents** before implementation. Give both the baseline
   and this file. Have one independently trace Arduino and IDF cache writes,
   display paths, lifetimes and possible stale contexts. Have the other
   reproduce the defect and inspect native test registration, IDF parity,
   HIL parsing and memory limits. Ask for concrete counterexamples, file
   references and expected outputs. Use read-only reviews or isolated
   temporary probes. Only the lead edits tracked files, runs shared build
   outputs and mutates Git. If delegation is unavailable, perform and
   report both passes yourself.
3. Reconcile their findings against the actual code. Write the failing
   regression first, implement the smallest complete fix, then conduct the
   independent and personal reviews below. Do not stop at a proposal.

## Trace the actual fault

Inspect both [Arduino CLI](../../examples/common/Ldc161xCli.cpp) and
[native IDF CLI](../../examples/esp_idf/basic/main/Ldc161xIdfCli.cpp)
with their corresponding headers. Search symbols instead of relying on
line numbers.

- `handleOperationResult` and `handleSessionOperationResult` both update
  `_lastResult`. They also retain the most recent complete acquisition
  separately in `_lastBatch`. Non-acquisition jobs can replace only the
  terminal result. Follow `drainResults` including unmatched results.
- `printResult` can call `printBatch`. `last` prints the saved batch.
  `last <channel>` prints a filtered copy with five masks narrowed. The
  copy must keep the original physical channel index. Direct read, watch
  and verbose session output also reach the renderer.
- Today `printBatch` uses `_device.config()` for frequency and bounds.
  `sleep` is direct and `profile commit confirm` replaces the desired
  profile without replacing the cached acquisition. Consequently `result`
  can also re-render the old batch under the new revision. Confirm this
  path with the fixture before editing. The preparation host reproduced
  all three edits below with `result`, `last` and `last 0` on both CLIs.
- Inspect [core](../../src/LDC161x.cpp) `bind`, `end`, `updateDesiredConfig`,
  `_buildAcquisition` and `calculateSensorFrequencyHz`. The last helper
  validates the complete profile, including selection. A subsequent
  deselection can make the historical channel ineligible for that helper.

## Required behavior

Preserve the historical numeric `frequency_hz` and `bounds` verdict for
every selected channel of a successfully captured batch, even after staging,
discard, commit, apply, wake or a later failed acquisition. Make this true
for both CLIs, including `result` whenever its own result has a batch.
Keep the existing independent lifetimes of `result` and `last`.

- Prefer a compact fixed-size cache of checked derived values per physical
  channel alongside the last batch. Populate it in one place per CLI at
  successful correlated batch acceptance, before rendering or further profile
  changes. Reuse `calculateSensorFrequencyHz`, its double precision, existing
  inclusive bounds and error handling. Capture only the inputs or results
  needed. Avoid a second conversion formula, heap storage, copied callback
  contexts, or per-sample history. Reuse existing calculations where practical.
- Verify that the bound profile revision matches the batch when deriving
  values. Make association explicit when printing a filtered copy or
  `result`. Do not select cached values by object address or assume equal
  config revisions identify the same acquisition. Unmatched results must
  never replace or borrow the last batch's values. Where context genuinely
  cannot be established, use the existing unavailable/unknown output with
  an accurate error code. A normal profile change must retain the saved
  numeric values. Clearing the cache on commit would lose useful history.
- Only a new complete acquisition replaces the historical batch and its
  derived values together. Preserve current handling of stale and faulty
  complete batches. No partial publication on cancellation, timeout or
  transport failure. `end` clears both caches and their context before
  rebind, even though revision numbering restarts at 1.
- Preserve command names, field order, six decimals, quality and STATUS
  semantics, revision, timestamps, terminal provenance, prompts and
  acceptance rules. Keep `freq desired` and `freq staged` tied to their
  requested profiles. Do not change session acceptance or statistics.
  All cached display commands must use zero transport attempts.
- Keep the framework implementations separate and respect the existing
  source boundaries. No new public API or core changes. Preserve the
  2048-byte static assertions, no heap allocation and at most one transfer
  per service pass. Measure both classes before and after on the same host
  toolchain. Both were 1160 bytes on the preparation host. This figure is
  ABI-dependent.

## Regression matrix

Reuse [test_cli.cpp](../../test/test_cli.cpp), `CliFixture`, `fixtureConfig`,
`fixturePlatform`, `initializeAndWake`, `serviceToIdle` and the behavioral
fake. Register persistent Unity tests in `registerLdc161xCliTests`.
Clear captured output before each command. Check the actual row and header
for that invocation so old text cannot satisfy an assertion.

For **each** row start a fresh LDC1614 fixture at revision 1. Use CH0,
43 MHz internal reference, both dividers 2, zero offset and bounds
100000–5000000 Hz. Bind, initialize and wake. Inject
`fixture.fake.injectConversion(0, 0x01234567U)` and run `read 0x01`.
Service asynchronous commands to completion. Baseline output must include
`raw28=0x1234567`, `FRESH`, `frequency_hz=3057777.691633 bounds=PASS`.

| Staged edit | Frequency after a new revision-2 read (Hz) | Bounds |
| --- | ---: | --- |
| `findiv 0 3` | 4586666.537449 | `PASS` |
| `findiv 0 4` | 6115555.383265 | `OUT_OF_RANGE` |
| `sensorbounds 0 100000 3000000` | 3057777.691633 | `OUT_OF_RANGE` |

1. Capture the original `last`, `last 0` and `result`. Run `sleep`, stage
   the edit and check all three again. Run `profile commit confirm` and
   assert `COMMITTED` and desired revision 2. Repeat all three before
   starting another job. Each must still show revision 1, the baseline
   frequency and `PASS`. Assert unchanged raw words, count, quality, masks,
   STATUS snapshots and completion time. Check transfer counters around
   each display. On the unfixed baseline record the incorrect derived
   values and verify the regression fails for that reason.
2. Run `apply` and `wake`. Confirm `last` still shows the original batch.
   `result` must now describe the latest job without an unrelated batch.
   Reinject the same raw count and read again. Require revision 2 and
   exactly the new values in the table for live and cached output.
3. Exercise session caching on LDC1612. Set `fixture.useLdc1612 = true`
   before building the profile. Use `MULTI_CHANNEL_SEQUENTIAL`, mask `0x03`,
   `Channel::NONE` as active channel, `RRSequence::CH0_CH1` and the same
   explicit bounds for both. After wake inject CH0 `0x01234567U` and CH1
   `0x01000000U`. Run `watch 0x03 1 0` to completion. Check both rows and
   `last 1` with selected, valid and fresh masks `0x02`, zero error and
   pending masks. Run `sleep`, `mode single 0`, `profile commit confirm`.
   Both CLIs currently change CH1 to `unavailable` and `UNKNOWN` with code 3.
   Require `frequency_hz=2687500.000000 bounds=PASS` before and after the
   edit. Keep CH2/3 rejection bus-silent. Separately check two acquisitions
   with different counts in the same revision to rule out revision-only reuse.
4. Verify an attempted read that fails or is cancelled leaves the previous
   complete batch and derived values intact while `result` reflects the
   new terminal outcome. Check empty cache, absent channel, `end` and
   rebind. Retain the existing non-acquisition stress regression.
5. Exercise the same edit matrix on the **actual IDF CLI** as well as the
   Arduino CLI. The current native PlatformIO suite links only the Arduino
   implementation. Use a separate C++17 host test or temporary harness
   using the existing fixture with the IDF header, namespace and class
   (`ldc161x_idf_cli::Ldc161xIdfCli`). Compile the real IDF CLI source
   and `src/LDC161x.cpp` separately from Arduino with g++ and include paths
   `-I. -Iinclude`. Do not substitute a reimplementation or link one
   framework into the other. Record the commands and results. Extend the
   [existing parity check](../../tools/check_idf_example_contract.py) to
   cover cache acceptance and rendering methods where practical. Source
   equality alone is insufficient behavioral evidence.

## Documentation and contract checks

- Update [validation status](../VALIDATION_STATUS.md), both example READMEs,
  [changelog](../../CHANGELOG.md) under Unreleased and any affected index
  or root README text. Keep existing links and historical evidence usable.
  Preserve the dated review baseline in [FINDING_REVIEW.md](../FINDING_REVIEW.md)
  and distinguish the subsequent correction from the original observations.
  Move only the verified CLI issue out of the open list. Keep R1/R2 and the
  hardware evidence limits intact.
- Check [HIL parsing](../../tools/ldc161x_hil_runner.py) and
  [host tests](../../tools/test_ldc161x_hil_runner.py). Normal cached sample
  rows must still parse with numeric frequency and the real verdict.
  Never relax acceptance to pass missing, stale or out-of-range evidence.
  Correct remaining comments in the `samplerate` and pending-conversion
  tests that infer completion after both words or lossless delivery from
  `newer_pending`. It only reports unread data again at STATUS-after.
  Preserve the parser behavior and check command parity.

## Independent review and closeout

Before committing, give one subagent the completed diff to challenge cache
association, overwrites, masks, revision changes and errors. Have another
check IDF parity, memory, regression sensitivity, HIL compatibility and
documentation. Require file and symbol references and a reproducer for
suspected defects. Personally audit `git diff` and staged changes against
every acceptance criterion. Verify the tests would fail on the original
defect in both implementations. Resolve confirmed issues and rerun affected
checks. Report any rejected review claim with the reason.

Use the current CI commands and pinned environment. On Windows use the
existing VS Code-managed PlatformIO via the wrapper only. If it cannot
find Core, follow AGENTS.md. Run from the repository root with Python 3.11.

```powershell
python tools/check_core_timing_guard.py
python tools/check_cli_contract.py
python tools/check_idf_example_contract.py
python tools/check_readiness_claims.py
python tools/check_repository_hygiene.py
python tools/test_ldc161x_hil_runner.py
python scripts/generate_version.py check
python tools/check_clean_consumer_compile.py
.\scripts\pio.cmd test -e native
.\scripts\pio.cmd run -e esp32s3dev
.\scripts\pio.cmd run -e esp32s2dev
doxygen Doxyfile
git diff --check
```

Follow the repository rule for retiring completed prompts. Remove only
this prompt when its software work is complete, include that removal in
the final changes and recheck links and hygiene. Preserve unrelated work.
Stage only owned changes, run `git diff --cached --check`, commit and
push each meaningful completed chunk per AGENTS.md. This touches both
diagnostic implementations and their shared contracts. Verify the full
existing CI run on the exact final commit, including native ESP-IDF
targets. Fix failures at their cause, push and recheck the new SHA.
Confirm upstream synchronization. Report commits, before/after evidence,
test counts, both CLI sizes, review outcomes, CI link and any blocked checks.
Keep host and build results separate from physical evidence.
