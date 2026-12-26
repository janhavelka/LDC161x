# Active cancellation, deadline expiry and repeated apply (`ef98803`)

| Item | Value |
| --- | --- |
| Verdict | Bench record, 175 trials. The driver attempt counters were stable across the recorded post-result checks. The following `init` succeeded in every case. One COM3 `apply` write reported `I2C_ERROR`. |
| Runs (UTC) | 2026-12-08 15:53-16:04 |
| Firmware | `ef98803`, clean, as in the [same-day gates](gates-ef98803-com3-com18.md): native ESP-IDF 6.0.2 example on COM3, Arduino example on COM18 |
| Fixture | F2 boards, LDC1612 at `0x2A`, 400 kHz, 50 ms transfer timeout |
| Method | Temporary host scripts `cancel_deadline_test.py` and `apply_repeat_test.py`. The tested commands were `init`, `wake`, `resetreapply confirm` and `apply`. Trials requested a delayed `cancel` or a short deadline. Only `init`, `apply` and `resetreapply` accept a deadline argument. The script checked the terminal result, sampled the attempt counter twice 1 s apart, then ran `init` and `wake`. |

## Results

| Run | Cases | Outcomes | Original “after at least one transfer” count |
| --- | ---: | --- | ---: |
| COM3 native, cancel 0-60 ms, deadline 1-8 ms | 70 | 40 `CANCELLED`, 30 `TIMED_OUT` | 30 |
| COM3 native, cancel 0-150 ms, deadline 12-70 ms | 35 | 18 `CANCELLED`, 14 `TIMED_OUT`, 2 `SUCCESS`, 1 `FAILED` | 23 |
| COM18 Arduino, cancel 0-10 ms, deadline 1-8 ms | 70 | 8 `CANCELLED`, 13 `TIMED_OUT`, 49 `SUCCESS` | 21 |

Across both stacks there were 66 `CANCELLED`, 57 `TIMED_OUT`, 51 `SUCCESS`
and one `FAILED` result. Only 123 trials ended in cancellation or timeout.
The summary does not identify which outcomes the last column counts.
For example, the Arduino row lists 21 alongside 49 successes. A `wake`
on an already active device can also return success without scheduling
a job. The table cannot establish the exact mid-job cancellation and
timeout counts.

Both attempt-counter readings agreed in each trial. The reported driver
states follow the [job implementation](../../../src/LDC161x.cpp) for the
observed stop points.

- Before a transfer or partway through successful `init` identity reads,
  cancellation or expiry retained the previous state. Completing both
  identity reads can change `UNKNOWN` to `DIRTY`.
- After an interrupted configuration write sequence the driver reported
  `DIRTY`. After the reset write it reported `UNKNOWN` until both
  identity checks completed. A subsequent stop before replay completion
  left `DIRTY`.
- During the `wake` DATA drain, cancellation retained `APPLIED_SLEEPING`.
  These are software states. No independent readback established the exact
  device contents at each interruption.

## The one transport failure

On COM3, `apply 45` (45 ms deadline, after `sleep`) failed at its second
transfer, the RCOUNT0 write (`0x08`), with code 14 `I2C_ERROR` and raw detail
264 (`ESP_ERR_INVALID_RESPONSE`). The [example transport](../../../examples/esp32/I2cMasterTransport.cpp)
maps that detail to `I2C_ERROR`. The indication is consistent with a NACK.
The result carried `PARTIAL_WRITE|INDETERMINATE_WRITE`, identified the
phase, register and channel, and left the driver `DIRTY`. The next `init`
succeeded. The report estimates about 6,400 transfers in the COM3 trials.

A separate follow-up recorded 300 `sleep` plus `apply` cycles on each board
with no failures. The 3,900 reported transfers per board match 300 LDC1612
configuration replays of 13 writes. A successful replay ends asleep.
The [MCU reset runs](mcu-reset-ef98803-com3-com18.md) had separate failures.

## Evidence limits

The counter checks cover the sampled interval. They cannot establish
wire-level silence, the cause or electrical phase of the write failure,
or cancellation at every transfer boundary for every command.

## Raw files

The original report lists the bench archive at
`C:\esp\build\hil\ldc161x-ef98803\` with scripts under `scripts\`.
The archive was unavailable for this review. Sizes and hashes below are
the original records.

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
