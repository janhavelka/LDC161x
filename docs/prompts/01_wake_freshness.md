# 01 - Do not report sleep-cleared data as fresh after wake

**Status: DONE in `dded2b3`; see the index table.** Read [the execution index](README.md) first. Its
verified facts, fixture rules, implementation rules and CI closeout are part
of this prompt. No predecessor is required. Record the fetched execution
baseline.

## Execute this task

After `wake()`, the first acquisition must never mark a channel FRESH unless a
conversion has completed on that channel since wake. Deliver the fix, the
tests and the documentation, not a proposal. Default behavior outside the
first post-wake acquisition must not change.

## Recheck the current mechanism

At the preparation baseline:

- `LDC161x::wake()` (`src/LDC161x.cpp`, around line 1156) is one bounded
  CONFIG write. `sleep()` is around line 1126.
- `_buildAcquisition()` (around line 903) sets `freshChannels` from the
  STATUS-before `UNREADCONVx` bits of the selected channels and
  `overrunChannels` from STATUS-after.
- Because `UNREADCONVx` survives sleep, a flag set before sleep is still set
  after wake. The first acquisition then reads DATA that sleep cleared to 0,
  reports it FRESH and decodes it as UNDER_RANGE.
- The header documents this limitation on `sleep()`/`wake()`
  (`include/LDC161x/LDC161x.h`, around lines 394-411) and points to
  `estimateFrameTiming()` (around line 484).

Read `sleep`, `wake`, the job engine, `_buildAcquisition`, `startAcquire`,
`poll`, `invalidateAppliedState`, and the applied-state transitions before
choosing a design.

## Measure on the bench first

With the fixture firmware and the CLI, record for CH0 and CH1 and keep the
transcript:

1. STATUS while active (`status_raw`).
2. STATUS after `sleep`.
3. Whether a `DATAx_MSB` read while asleep clears `UNREADCONVx`
   (`reg 0x00 confirm` / `reg 0x02 confirm`, then `status_raw`).
4. STATUS immediately after `wake`, and again after one frame time.

If the fixture is unavailable, say so, and choose a design that does not
depend on the unmeasured behavior.

## Choose the smallest deterministic fix

Candidates (pick from the evidence; justify the choice against `AGENTS.md`):

- Drain stale `UNREADCONVx` while still asleep: read `DATAx_MSB` of every
  physical channel before the CONFIG write that wakes the chip. This turns
  wake into a bounded multi-transfer job advanced by `poll()`, and changes the
  public API. Only valid if step 3 shows the read clears the flag while
  asleep.
- Record the owner time of the successful wake write. Until the worst-case
  frame time from `estimateFrameTiming()` has elapsed on the owner timeline,
  do not mark any channel FRESH. The acquisition's `poll(nowMs)` already
  supplies time. Note that `wake()` currently takes no time argument.

Whatever you choose: no hidden waits, no retries, and nothing that presents
cached state as verified hardware state. If the API changes, decide the
SemVer level from the actual change. `library.json` is the version source;
regenerate with `python scripts/generate_version.py sync`.

## Make the test model match the hardware

`test/support/FakeLdc161xDevice.h` does not match the hardware:

- a STATUS read clears all unread flags (around line 310; header comment lines
  17-18). It must not.
- sleep clears unread evidence through `clearConversionEvidence()` (around
  line 340). Make it follow what the bench step measured, or what the datasheet
  states if the bench step did not run.

Fix the comment in `test/test_basic.cpp` around line 411 ("Reading STATUS
consumes DRDY and UNREADCONV"). Expect other tests to change; keep what each
one is testing. Add native tests for the post-wake case: stale flag before
sleep, wake, acquisition before and after the first conversion.

## Documentation and HIL

- Update the Doxygen for `sleep()`, `wake()` and `startAcquire()`, README,
  `docs/I2C_INTEGRATION.md`, `docs/HARDWARE_INTEGRATION.md` and `CHANGELOG.md`.
- The HIL mode matrix runs `samplerate` shortly after `wake`. Confirm on the
  bench, with clean committed firmware, that the first post-wake sample now
  waits instead of being rejected.

## Done when

The fake model and the hardware agree, the new tests pass, all checks in the
index pass, CI passes all seven jobs on the exact final commit, and the index
table records the resolution SHA and the hardware result (or NOT RUN).
