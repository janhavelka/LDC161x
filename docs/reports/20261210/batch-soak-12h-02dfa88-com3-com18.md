# 12-hour two-channel batch soaks and final gates on both stacks (`02dfa88`)

| Item | Value |
| --- | --- |
| Verdict | `PASS`: both 12-hour soaks completed with no failed cycle and no transport failure; afterwards both boards passed the 185-command sensor gate and the 97-command lifecycle matrix on the first attempt |
| Runs (UTC) | Soaks 2026-12-10 15:52 to 2026-12-11 03:58; gates and lifecycle matrices 2026-12-11 03:58-03:59 |
| Firmware | `02dfa88`, clean, library 4.0.0, the images of the [same-day rejection run](channel-reject-02dfa88-com3-com18.md): native ESP-IDF 6.0.2 example on COM3, Arduino example on COM18. The library and example code are the same as `ef98803` and `v4.0.0` |
| Fixture | Both F2 boards: LDC1612 at `0x2A`, compiled CH0+CH1 sequential profile, 24 MHz CLKIN, coils in free air, 400 kHz, 50 ms transfer timeout ([fixtures](../README.md#fixtures)) |
| Host | Windows restarts for updates were disabled for the run; the host did not restart |

## Soak method

Temporary host script `batch_soak.py`, kept with the raw files. It runs one
firmware command at a time and checks each result. One cycle is:

1. `soak 300 0x03`: one CH0+CH1 acquisition batch per second for 300 s. Every
   batch must be valid and fresh on both channels, with no error flag and no
   frequency outside the 1.5-5.5 MHz bounds.
2. `stress 2000 0x03`: 2,000 back-to-back CH0+CH1 batches. Every batch must
   finish without error or out-of-bounds frequency, and each channel must have
   at least one valid batch. Back-to-back batches outrun the conversion round
   of both channels (about 8 ms), so most of them correctly carry no unread
   conversion and are not valid.
3. `verify`: the 13 configuration registers must read back as applied.
4. `drv`: the driver transport failure count must not increase.

A failed cycle would have been recorded, followed by one `init` and `wake`;
none was needed. Cycles start until 12 hours have passed, so the last cycle
ends a few minutes after that.

## Soak results

| Item | COM3, native ESP-IDF 6.0.2 | COM18, Arduino |
| --- | ---: | ---: |
| Cycles, failed cycles | 75, 0 | 143, 0 |
| Paced batches (`soak`) | 19,800 (264 per 300 s) | 42,900 (300 per 300 s) |
| Paced batches valid and fresh on CH0 and CH1 | 19,800 | 42,900 |
| Back-to-back batches (`stress`) | 150,000 at 7.1 Hz | 286,000 at 757-762 Hz |
| Back-to-back batches valid on CH0 / CH1 | 150,000 / 150,000 | 38,832 / 25,373 |
| Error flags, out-of-bounds frequencies | 0, 0 | 0, 0 |
| `verify` passed | 75/75 | 143/143 |
| Driver transfers during the soak, failures | 1,019,775, 0 | 1,975,259, 0 |
| CH0 frequency range | 3,385,026-3,385,189 Hz | 3,312,587-3,312,733 Hz |
| CH1 frequency range | 3,370,152-3,370,325 Hz | 3,316,160-3,316,303 Hz |
| Applied state before and after | `APPLIED_ACTIVE` | `APPLIED_ACTIVE` |

- The native example advances one transfer per FreeRTOS tick, so a batch
  takes about 140 ms there. Its paced batches therefore come about every
  1.14 s instead of every 1.00 s, and every batch reports newer conversions
  pending. On the Arduino example a batch takes about 1.3 ms.
- Both runs parsed the firmware identity `02dfa88` clean at the start and at
  the end, and MANUFACTURER_ID `0x5449`, DEVICE_ID `0x3055` at the start.

## Gates after the soaks

Runner options as in the
[`ef98803` gate](../20261208/gates-ef98803-com3-com18.md): the 185-command
sensor gate with the mode matrix, protocol, reset and bus-frequency stress,
configuration limits, invalid inputs, drive-current readout and a 20-sample
CH0 `samplerate`; the lifecycle matrix with `--fixture no-sensor
--include-invalid-inputs`.

| Run | Board | Commands | Final `drv` transfers | Samples |
| --- | --- | --- | --- | --- |
| Native ESP-IDF 6.0.2 gate | COM3 | 185/185 | 830, 0 failures | 32 fresh, valid, in bounds; 3,370,182-3,385,082 Hz |
| Arduino gate | COM18 | 185/185 | 1,394, 0 failures | 32 fresh, valid, in bounds; 3,312,591-3,316,204 Hz |
| Native ESP-IDF 6.0.2 lifecycle | COM3 | 97/97 | 20, 0 failures (after `end`/`bind`) | none (lifecycle set) |
| Arduino lifecycle | COM18 | 97/97 | 20, 0 failures (after `end`/`bind`) | none (lifecycle set) |

Every run passed on its first attempt.

## What it shows and what it does not

- Shows 12 hours of the compiled two-channel sequential profile on both
  stacks: about three million transfers with no transport failure, every
  paced batch valid and fresh on both channels, and the configuration intact.
  This is the first completed 12-hour run on ESP-IDF 6.0.2, the version CI
  uses, and the first sequential-batch soak.
- The coils were in free air with no moving target, so the run says nothing
  about measurement accuracy or response to a target. The frequency ranges
  show stability only on this bench.
- Does not cover a production scheduler, a shared-bus peer under load,
  LDC1614, INTB or SD.

## Raw files

Not in the repository; kept on the bench host in
`C:\esp\build\hil\ldc161x-02dfa88\`; the scripts are in `scripts\`. The
`.cycles.jsonl` files hold one record per soak cycle.

| File | Bytes | SHA-256 |
| --- | ---: | --- |
| `bsoak12h-idf-com3.json` | 1,751 | `a91f35b08bb208b739d2862f48cb13c6cd7fe9e14f7bf4c2051c098ff9b914f5` |
| `bsoak12h-idf-com3.cycles.jsonl` | 85,593 | `a87b84ca274307b96cc7560fdb08b3412769b82e7a68c2b2ba7666d8bda9d8f6` |
| `bsoak12h-idf-com3.raw.txt` | 219,506 | `26151e49e14980998fc75bd6eb9ec0aa3a18f1fa05770b77ebcebffe7f4a7abe` |
| `bsoak12h-arduino-com18.json` | 1,763 | `ce348e1eea874db84490b6fcf4f15c2f7bc3cb6d3cc7f2567143edbd92d7f636` |
| `bsoak12h-arduino-com18.cycles.jsonl` | 162,112 | `bda5270b1a96dd4b973a1fc77afcb0eab1358e044fba7915b895aecff4ffc4b7` |
| `bsoak12h-arduino-com18.raw.txt` | 408,226 | `1ca757eb9a5fd9a2d265c1122942f82d9bc0fbcd85c76c4883404547c49bcdbe` |
| `idf602-fullgate-com3.json` | 128,871 | `245eb93bd435d3e539b77c73584de79d7d321e135beca9a51882e589acb8d680` |
| `idf602-fullgate-com3.raw.txt` | 83,804 | `193b901f7dab0c192cf456205ebcbd948da63d7890cc3778588b529807993329` |
| `arduino-fullgate-com18.json` | 141,841 | `7c2c4c97c42f5ba941c12c11ebfdd97099e3f8be067f1f55ddb55b81dcf02735` |
| `arduino-fullgate-com18.raw.txt` | 94,731 | `8b6a1d29e09becec8364a10aeaa0b2c14c1a2d6e1865dfe7c202558caebb3074` |
| `idf602-lifecycle-com3.json` | 73,879 | `7a8daa9b00f27679a7b2857c910f8c4490f029d4ecfe88bb758c6651e1a6507b` |
| `idf602-lifecycle-com3.raw.txt` | 48,759 | `61627ba0110e99789f3a67d1ec9634acd3c06fd7b0987dcee93a781f102a45c4` |
| `arduino-lifecycle-com18.json` | 72,776 | `6d2b528fab6ebf02d1b95ca15155c6a60b1c8bf7444465ce284cf6f3a4c6a99a` |
| `arduino-lifecycle-com18.raw.txt` | 45,509 | `1096321a36aac61f8b8c0f2077abe1a4ba37055255dff7dd8c5382d6aa447e7d` |
