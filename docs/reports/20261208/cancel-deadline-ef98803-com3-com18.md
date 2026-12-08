# Active cancellation, deadline expiry and repeated apply (`ef98803`)

| Item | Value |
| --- | --- |
| Verdict | Bench record: in all 175 cancel/deadline cases no transfer followed the terminal result and `init` restored the device; one transport failure (a write NACK) in about 6,400 transfers on COM3 |
| Runs (UTC) | 2026-12-08 15:53-16:04 |
| Firmware | `ef98803`, clean, as in the [same-day gates](gates-ef98803-com3-com18.md): native ESP-IDF 6.0.2 example on COM3, Arduino example on COM18 |
| Fixture | F2 boards, LDC1612 at `0x2A`, 400 kHz, 50 ms transfer timeout |
| Method | Temporary host scripts `cancel_deadline_test.py` and `apply_repeat_test.py` (kept with the raw files). Each case schedules `init`, `wake`, `resetreapply confirm` or `apply`, then either sends `cancel` after a random delay or passes a job deadline too short to finish. The script records the terminal result, reads the transport attempt counter twice 1 s apart with no command in between, then runs `init` and `wake` |

## Results

| Run | Cases | Outcomes | Terminal after at least one transfer |
| --- | ---: | --- | ---: |
| COM3 native, cancel 0-60 ms, deadline 1-8 ms | 70 | 40 `CANCELLED`, 30 `TIMED_OUT` | 30 |
| COM3 native, cancel 0-150 ms, deadline 12-70 ms | 35 | 18 `CANCELLED`, 14 `TIMED_OUT`, 2 `SUCCESS`, 1 `FAILED` | 23 |
| COM18 Arduino, cancel 0-10 ms, deadline 1-8 ms | 70 | 8 `CANCELLED`, 13 `TIMED_OUT`, 49 `SUCCESS` | 21 |

- In all 175 cases the attempt counter did not change in the second after the
  terminal result, and the following `init` succeeded.
- The applied state matched what had reached the device. A job stopped before
  any transfer, or `init` stopped during its identity reads, left the
  previous state. `apply` or `init` stopped after a configuration write left
  `DIRTY`. `resetreapply` stopped after the RESET_DEV write but before both
  identity reads left `UNKNOWN`, and stopped after them left `DIRTY`. `wake`
  cancelled during its DATA drain left the chip asleep and trusted
  (`APPLIED_SLEEPING`).
- `SUCCESS` means the job finished before the cancel or deadline took effect;
  the Arduino example completes a job within a few milliseconds.

## The one transport failure

On COM3, `apply 45` (45 ms deadline, after `sleep`) failed at its second
transfer, the RCOUNT0 write (`0x08`), with code 14 `I2C_ERROR` and raw detail
264 (`ESP_ERR_INVALID_RESPONSE`, which ESP-IDF 6.0.x returns for a NACK).
The result carried `PARTIAL_WRITE|INDETERMINATE_WRITE`, the configuration fault
named the phase, register and channel, the applied state became `DIRTY`, and
the next `init` succeeded. A follow-up of 300 `sleep` plus `apply` cycles on
each board (3,900 transfers per board) had no failure. Apart from the
expected first-transfer failures after MCU-only resets
([report](mcu-reset-ef98803-com3-com18.md)), no other transport failure
occurred on either board in the runs of this day before the soaks. The cause
is not known; there was no bus capture.

## What it shows and what it does not

- Shows active cancellation and deadline expiry of initialize, apply,
  reset/reapply and wake jobs on hardware, the applied-state rules after each
  stop point, and correct reporting of a real write failure.
- Does not show bus silence at the wire level (the evidence is the driver's
  transport attempt counter, not a bus capture), or the cause of the one NACK.

## Raw files

Not in the repository; kept on the bench host in
`C:\esp\build\hil\ldc161x-ef98803\`; the scripts are in `scripts\`.

| File | Bytes | SHA-256 |
| --- | ---: | --- |
| `cancel-deadline-idf-com3.json` | 31,385 | `e43275834722a6038cebd7273aec28191a2bf479f2f868ab130c37af5c42b5e7` |
| `cancel-deadline-idf-com3.raw.txt` | 248,809 | `7e2d976f3b61067e8b640e1c4ac31a305797a13d19191b6b2b27bcafbe84ff8d` |
| `cancel-deadline-midjob-idf-com3.json` | 15,655 | `16e98b328fcf1b8dec0ad7702cddbe86653a7413c43ba4f0dcf48d54b33e5942` |
| `cancel-deadline-midjob-idf-com3.raw.txt` | 129,695 | `e7938de39905a0e8287892b622bb569fc89782dba6d985c71678ebf743fdbf56` |
| `cancel-deadline-arduino-com18.json` | 31,503 | `e0108a1180d891c30fc4e0fd472e939eca27e3b5e8e3511a144c5f7858182df2` |
| `cancel-deadline-arduino-com18.raw.txt` | 250,009 | `089742cc7bdb9ab1fe4866bba5716da1621c54ec530b6ce0ef2d9a6e51bb2f5a` |
| `apply-repeat-idf-com3.raw.txt` | 201,361 | `f137899e19aec5acb1eded72d98639b83dbc3d0670d49adc6a7f1675c4080d3c` |
| `apply-repeat-arduino-com18.raw.txt` | 198,460 | `1cc35d9e2f9d38c7f0463c36cbdd603ffa869bf8905fbea7051ab3618c2a44cd` |
