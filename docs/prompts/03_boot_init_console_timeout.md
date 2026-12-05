# 03 - Boot-time init must not depend on the USB console

**Status: DONE in `c52444c` and `9ac4eff`; see the index table.** Read [the execution index](README.md) first. Its
fixture rules, implementation rules and CI closeout are part of this prompt.
No predecessor is required. Record the fetched execution baseline.

## Execute this task

Make the Arduino example's boot-time `init` succeed on ESP32-S3 whether or not
a host has the USB console open, without losing console output that a
connected host or the HIL runner needs.

## Observed behavior

After flashing with `--after watchdog_reset`, with no host attached, the boot
`init` ended TIMED_OUT after one transfer. A manual `init` afterwards always
succeeded. With `ARDUINO_USB_CDC_ON_BOOT=1` on ESP32-S3 the console is the USB
Serial/JTAG port (HWCDC). Each write blocks for up to about 100 ms when no host
has the port open. The CLI job deadline is `JOB_DEADLINE_MS = 2000`
(`examples/common/Ldc161xCli.cpp`, line 15), and per-step logging during the
boot job uses up that budget.

## Requested work

1. Reproduce on the bench: time the boot `init` with and without a host
   attached, and confirm the cause from the transcript.
2. Fix it in the example only; the core library does not change. Options to
   weigh:
   - start the boot `init` deadline after boot logging;
   - avoid per-step logging while the boot job runs;
   - skip blocking writes when no host is connected.
   A zero HWCDC TX timeout can drop lines when the buffer fills while a host
   is reading, which would corrupt HIL transcripts; do not trade one failure
   for another.
3. Keep the Arduino and ESP-IDF examples in command and output parity. Apply
   the same fix to the ESP-IDF example if its console has the same behavior,
   or record why it does not.

## Done when

The boot `init` succeeds with no host attached (bench transcript), a full HIL
runner pass on clean committed firmware is unchanged, native tests and contract
checkers pass, and the index table records the resolution SHA. This is an
example-only change: follow the CI policy in `AGENTS.md` for whether to wait
on remote CI.
