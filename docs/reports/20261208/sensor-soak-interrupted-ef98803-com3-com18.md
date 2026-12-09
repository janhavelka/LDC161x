# Sensor soaks on both stacks, stopped by a host restart (`ef98803`)

| Item | Value |
| --- | --- |
| Verdict | Incomplete: no device failure, but both runs were killed at about 7 h of the planned 12 h when Windows Update restarted the host at 2026-12-08 23:29 UTC (System event 1074, `MoUsoCoreWorker.exe`). The runner wrote no JSON result; the raw transcripts are the record |
| Runs (UTC) | 2026-12-08 16:06-23:29 (COM18) and 16:22-23:29 (COM3) |
| Firmware | `ef98803`, clean, as in the [same-day gates](gates-ef98803-com3-com18.md) |
| Fixture | F2 boards, LDC1612 at `0x2A`, 24 MHz CLKIN, 400 kHz, configured CH0+CH1 sequential mode |
| Runner | Gate options `--include-mode-matrix --include-stress --include-reset-stress --include-busfreq-stress`, then `--include-long-soak --soak-duration-s 43200 --soak-sample-count 10 --idle-gap-s 1.0`; COM18 Arduino with `--soak-cycle-delay-s 4 --sample-rate-channel 1`, COM3 native ESP-IDF 6.0.2 with `--soak-cycle-delay-s 1 --sample-rate-channel 0 --startup-delay-s 8` |

Each soak cycle runs `version`, `probe`, `verify` (13 registers),
`samplerate <channel> 10` and `drv`. The runner stops on the first failed
command, so reaching the soak means every gate command passed.

## Results up to the restart

| Board and stack | Complete cycles | Accepted samples | Transfers | Failures |
| --- | ---: | ---: | ---: | ---: |
| COM18, Arduino, CH1 | 6,349 | 63,490 CH1 | 1,787,549 | 0 |
| COM3, native ESP-IDF 6.0.2, CH0 | 10,545 | 105,450 CH0 | 580,725 | 0 |

- Every soak `probe` matched MANUFACTURER_ID `0x5449` and DEVICE_ID `0x3055`;
  no `verify` mismatch; every sample fresh, valid, error-free and in bounds.
- CH1 on COM18: 3,316,802.8-3,316,949.1 Hz; 484 of 63,490 samples reported
  `newer_pending=1`.
- CH0 on COM3: 3,385,705.3-3,385,811.2 Hz; every sample reported
  `newer_pending=1`, as expected for the native example's one transfer per
  FreeRTOS tick.
- Both transcripts end in the middle of a normal cycle at the restart; no
  failure precedes it.

## What it shows and what it does not

- Shows about 7 h of continuous identity, register readback and acquisition
  with the release code on both stacks, the first soak of CH1 and the first
  soak with ESP-IDF 6.0.2.
- Does not complete the planned 12 h, and has no runner summary. It does not
  cover LDC1614, `0x2B`, INTB, SD, production cadence or a shared-bus peer.

## Raw files

Not in the repository; kept on the bench host in
`C:\esp\build\hil\ldc161x-ef98803\`.

| File | Bytes | SHA-256 |
| --- | ---: | --- |
| `arduino-soak12h-ch1-com18.raw.txt` | 69,813,386 | `77379d3dc67c0ddc049a181ccbedb9b655e94791a40b12e1afe2368aae0a7454` |
| `idf602-soak12h-ch0-com3.raw.txt` | 53,392,587 | `1773c13a97244d5cd9b1891bd1687db56d52670e25a71fda061e01047c409c1d` |
