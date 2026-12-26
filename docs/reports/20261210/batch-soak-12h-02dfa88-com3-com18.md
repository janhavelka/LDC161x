# 12-hour two-channel batch soaks and final gates on both stacks (`02dfa88`)

| Item | Value |
| --- | --- |
| Verdict | Both soaks passed the script checks across 218 cycles with no reported transport failures. Each board then passed a 185-command gate and a 97-command lifecycle matrix. |
| Runs (UTC) | Soaks 2026-12-10 15:52 to 2026-12-11 03:58; gates and lifecycle matrices 2026-12-11 03:58-03:59 |
| Firmware | `02dfa88`, clean, library 4.0.0, the images of the [same-day rejection run](channel-reject-02dfa88-com3-com18.md): native ESP-IDF 6.0.2 example on COM3, Arduino example on COM18. The driver and example sources match `ef98803`. Only comments changed in those sources since `v4.0.0`. The runner source at `02dfa88` includes the prompt fix |
| Fixture | Both F2 boards: LDC1612 at `0x2A`, compiled CH0+CH1 sequential profile, 24 MHz CLKIN, coils in free air, 400 kHz, 50 ms transfer timeout ([fixtures](../README.md#fixtures)) |
| Host | Windows restarts for updates were disabled for the run; the host did not restart |

## Soak method

The temporary host script `batch_soak.py` issued one command at a time.
Each cycle used the following checks.

1. `soak 300 0x03` scheduled the next acquisition 1 s after each completion
   for 300 s. Both channels had to be valid and fresh in every paced batch,
   without error flags or frequency outside 1.5–5.5 MHz.
2. `stress 2000 0x03` requested 2,000 unpaced batches. Checks required no
   errors or bounds failures and at least one valid reading per channel.
   The stress criterion allowed batches without fresh data.
3. `verify` checked the masked fields of 13 configuration registers.
4. `drv` checked that the transport failure count did not increase.

The last cycle could finish after the 12-hour cutoff for starting new
cycles. No cycle triggered the scripted recovery.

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

- The [native console](../../../examples/esp_idf/basic/main/main.cpp)
  delays one tick per loop pass. Native throughput corresponds to about
  140 ms per unpaced batch and 1.14 s per paced batch. All 150,000 native
  stress batches were valid on both channels. The run also reported newer
  conversions pending.
- Arduino throughput corresponds to about 1.3 ms per unpaced batch. Only
  38,832 CH0 and 25,373 CH1 stress readings were valid. Those counts do
  not give the number of jointly valid batches. The [CLI statistics](../../../examples/common/Ldc161xCli.cpp)
  can include frequencies from readings without fresh data.
- The [acquisition path](../../../src/LDC161x.cpp) uses six transfers per
  CH0+CH1 batch. Together with 13 reads per `verify`, the totals reconcile
  to `169800 × 6 + 75 × 13 = 1019775` and
  `328900 × 6 + 143 × 13 = 1975259` respectively.
- Both runs reported firmware `02dfa88` clean at the start and end and
  MANUFACTURER_ID `0x5449`, DEVICE_ID `0x3055` at the start.

## Gates after the soaks

Runner options as in the
[`ef98803` gate](../20261208/gates-ef98803-com3-com18.md): the 185-command
sensor gate with the mode matrix, protocol, reset and bus-frequency stress,
configuration limits, invalid inputs, drive-current readout and a 20-sample
CH0 `samplerate`; the lifecycle matrix with `--fixture no-sensor
--include-invalid-inputs`.

| Run | Board | Commands | Last `drv` snapshot | `samplerate` samples |
| --- | --- | --- | --- | --- |
| Native ESP-IDF 6.0.2 gate | COM3 | 185/185 | 830, 0 failures | 32 fresh, valid, in bounds; 3,370,182-3,385,082 Hz |
| Arduino gate | COM18 | 185/185 | 1,394, 0 failures | 32 fresh, valid, in bounds; 3,312,591-3,316,204 Hz |
| Native ESP-IDF 6.0.2 lifecycle | COM3 | 97/97 | 20, 0 failures (after `end`/`bind`) | no `samplerate` series |
| Arduino lifecycle | COM18 | 97/97 | 20, 0 failures (after `end`/`bind`) | no `samplerate` series |

All four post-soak runs passed on their first recorded attempt.
The `drv` values cover the current binding at the last snapshot. The
sensor gate still had `initdrive 0` to run. The lifecycle set included
`read 0x01`, but no `samplerate` series. Its 20 transfers followed the
last `end`/`bind`. None of these snapshots count the soak workload.

## Evidence limits

Across 62,700 paced and 436,000 unpaced batches, the boards recorded
2,995,034 driver transfers without a reported transport failure. Each
periodic `verify` passed at its observation point. These separate
board and stack combinations exercised the compiled sequential profile.
Free-air frequency ranges establish neither target accuracy nor response.
The runs omit a production scheduler, peer traffic under load, LDC1614,
INTB and SD.

## Raw files

The original report lists the bench archive at
`C:\esp\build\hil\ldc161x-02dfa88\` with scripts under `scripts\`. The
`.cycles.jsonl` files hold one record per soak cycle.
The archive was unavailable for this review. Sizes and hashes below are
the original records.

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
