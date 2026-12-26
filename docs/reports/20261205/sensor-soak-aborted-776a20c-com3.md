# First 12-hour soak attempt, stopped by the transcript limit (`776a20c`)

| Item | Value |
| --- | --- |
| Verdict | `FAIL` (`evidence_type=serial_failure`): the runner stopped at its 128 MiB raw-transcript limit; no device failure was recorded |
| Run end (UTC) | 2026-12-05 20:47:40; device uptime at the cut-off was about 4 h 04 min |
| Firmware | `776a20c`, clean, library 4.0.0, Arduino example, environment `esp32s3_likal_head` |
| Platform | ESP32-S3, pioarduino 55.03.311, arduino-esp32 3.3.11, ESP-IDF v5.5.5, 400 kHz |
| Fixture | F2 board on COM3, as in the [12-hour run](sensor-soak-12h-776a20c-com3.md) |
| Runner | Same as the 12-hour run except `--soak-cycle-delay-s 1` |
| Gate | 84/84 passed |
| Soak | 12,428 complete cycles; cycle 12,429 was cut off inside `samplerate` after its `verify` |
| Samples | 124,280 accepted CH0 samples from completed `samplerate` commands. The transcript tally lists 569 `newer_pending=1` rows. |
| Register verifies | 12,429, all 13/13 matched |
| Core counter | 3,416,392 attempts, 0 failures at the last `drv` (cycle 12,428) |
| Reset evidence | 0 startup banners in the soak section |

The runner of that revision kept the whole transcript in memory, capped at
128 MiB. It reported `bounded transcript capture limit exceeded` and wrote no
soak summary, so its JSON shows the soak as `NOT_RUN`. The counts above come
from parsing the raw transcript. A sensor cycle with 10 samples writes about
11 KB, so at a 1 s delay the cap is reached after about 4 hours; the
successful repeat used a 4 s delay. Revision `0ae36e8` later added
streaming to `--raw-transcript-out`. The 128 MiB limit still applies
to runs held in memory without that option.

## What it shows and what it does not

- The completed cycles cover about four hours of identity, readback and
  CH0 acquisition checks. No core failure or startup banner was recorded
  before the cutoff. The interrupted cycle has no complete result.
- It is not a passing run and is not counted as soak acceptance. Its limits
  are those of the 12-hour run.

## Raw files

The recorded bench-host location is
`C:\esp\build\hil\ldc161x-776a20c\`. `soak12h.json` (83,897 bytes, SHA-256
`9699e12cb16e21f79bbaf40a9f935d1160f1bbab3b80c0164aa3a83e02405b26`) and
`soak12h.serial.txt` (134,217,664 bytes, SHA-256
`964c0a7a695e9d0b3b7cdae37e712516a921236e2cb09bdaca909175905aa077`).
