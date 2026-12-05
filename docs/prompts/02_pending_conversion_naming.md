# 02 - Name the pending-conversion evidence for what it is

**Status: DONE in `776a20c`; see the index table.** Read [the execution index](README.md) first. Its
verified facts, implementation rules and CI closeout are part of this prompt.
Prerequisite: prompt 01 is committed. Record the fetched execution baseline.

## Execute this task

Stop calling "a newer conversion completed after this coherent read" data
loss in the public API and the diagnostic output.

## Recheck the current mechanism

At the preparation baseline:

- `include/LDC161x/LDC161x.h`: `SampleQualityFlag::DATA_LOST = 1U << 7`
  (around line 131), already commented "New conversion pending after this
  coherent sample was read"; `SampleBatch::overrunChannels` (around line 171).
- `src/LDC161x.cpp`: `_buildAcquisition()` sets `overrunChannels` from
  STATUS-after (around line 912) and adds `DATA_LOST` to the sample quality
  (around line 961).
- Both CLIs print `overrun=` in batch, sample-rate and session lines and
  `DATA_LOST` in `quality_names`. `tools/ldc161x_cli_contract.py` lists output
  keys. The HIL runner parses these names and, since `7cc8b84`, treats the bit
  as reported evidence, not a failure.

## Requested change

1. Rename the flag and the mask to names that say a newer conversion is
   pending, for example `NEWER_CONVERSION_PENDING` and `pendingChannels`.
   Operator decision, 2026-12-05: a clean MAJOR rename with no deprecated
   aliases. No released consumer uses the library; FieldCore-node adapts at its
   next LDC161x pin (its RodTester gap RT-LIB-03). The rename goes into the
   unreleased 4.0.0, which is already MAJOR for the `LDC1614` to `LDC161x`
   rename: list it under `[Unreleased]` Breaking changes and do not bump the
   version again.
2. If CLI output keys change, update both CLIs, `tools/ldc161x_cli_contract.py`,
   the HIL runner patterns and their tests in the same change, and keep the
   Arduino and ESP-IDF CLIs in parity.
3. Update Doxygen, README, the integration docs and `CHANGELOG.md`.
4. Leave historical records unchanged: `docs/CODE_AUDIT_RESOLUTION.md` and the
   released sections of `CHANGELOG.md`.

## Done when

No public name or maintained document calls this evidence data loss, all
checks in the index pass, and CI passes all seven jobs on the exact final
commit. Update the index table with the resolution SHA.
