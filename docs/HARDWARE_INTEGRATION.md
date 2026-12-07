# LDC1614/LDC1612 hardware integration checklist

This is a board/application integration aid, not hardware-validation evidence.
Use the exact target schematic, the TI LDC1612/LDC1614 datasheet, and captured
target logs for a release decision.

## Freeze the hardware profile

`Config` is deliberately invalid by default. Before binding the driver, the
application must explicitly supply:

- `DeviceVariant::LDC1612` or `DeviceVariant::LDC1614`; the common identity
  registers cannot distinguish the variants;
- `I2cAddress::ADDR_GND` (`0x2A`) or `I2cAddress::ADDR_VDD` (`0x2B`);
- the populated `ChannelMask`, operating mode, active channel or round-robin
  sequence, known register values for every physical variant channel, and
  sensor-frequency bounds for every selected channel;
- the internal or external reference-clock frequency and tolerance; and
- the required readiness and error-reporting policy.

The LDC1612 supports channels 0 and 1. Channels 2 and 3 are LDC1614-only. Do
not infer populated channels from the part name or from a successful identity
read.

## Electrical checklist

| Signal | Integration rule |
| --- | --- |
| VDD | Supply 2.7 V to 3.6 V and verify tolerance, startup, ripple, and brownout behavior on the target. |
| SCL/SDA | Use 10-400 kHz and external pull-ups sized for capacitance and voltage domain; verify repeated START on a logic analyzer. The application owns bus setup, locking, timeout, and recovery. The datasheet requires an SCL low time of at least 1.3 us. On ESP32-S3, ESP-IDF's master gives a 300 ns SDA hold and a 1.25 us SCL low time at 400 kHz; an LDC1612 on the 2026-12-04 bench board failed every transaction until the hold reached about 350 ns. Raise both (see the [ESP-IDF I2C procedure](IDF_PORT.md#esp32-s3-timing-at-400-khz)) or run at 355 kHz or less. |
| ADDR | Low selects `0x2A`; high selects `0x2B`. Do not let it float. |
| SD | Low is normal operation and high is shutdown. Do not let it float. The application owns this pin and must invalidate the driver's applied-state belief after device power loss or reset. |
| CLKIN | Tie to ground for the internal oscillator. An external clock must stay within 2-40 MHz including tolerance, with 40-60% duty cycle. |
| INTB | This is a configurable push-pull output. The application owns its GPIO setup and may inject a bus-silent asserted-state callback. Do not assume open-drain behavior or an internal driver pull-up. |

Before ordering the PCB, check these additional layout and test-access facts
against [TI's datasheet](https://www.ti.com/lit/ds/symlink/ldc1614.pdf),
sections 5, 8.1.5, 8.2.7, 9, and 10:

- Place the recommended 1 uF X7R bypass at VDD/GND with a small return loop;
  consider local bulk capacitance for a remote supply. Connect the GND pin;
  the exposed pad is not a replacement for it.
- Route each INAx/INBx pair together. Put the tank capacitor by its coil;
  leave copper planes out from under/between coil layers, provide at least
  20% of the coil diameter as clearance to surrounding planes, and avoid a
  closed conductive ring around a coil.
- Choose a stable tank capacitor and keep resonance below 80% of the coil's
  self-resonant frequency. Unused sensor pins may remain unconnected; never
  select an unpopulated channel in the conversion sequence.
- Provide access to SDA, SCL, INTB, SD, VDD, ground, and sensor waveforms for
  qualification. Account for probe capacitance when measuring the tank.
  INTB outputs from multiple devices cannot be tied together as a wired OR.
- Tune drive across the full target travel for 1.2-1.8 V peak oscillation.
  The normal-current lookup is not a high-current calibration curve.
  High-current drive is restricted to single-channel CH0 and ignores IDRIVE;
  changing the programmed drive code does not tune that mode's current
  ([SNOA950, section 7](https://www.ti.com/lit/an/snoa950/snoa950.pdf)).

If the product needs device-local recovery without disturbing other I2C
devices, route SD to an owner-controlled GPIO and give it a defined hardware
default. A pull-up plus open-drain MCU control is a useful pattern: the LDC
remains shut down through MCU reset/boot and enters normal operation only after
the owner has safely released the bus pins. After SD is released low, wait at
least the data-sheet maximum 2 ms before the first combined identity read,
then replay the complete profile. TI specifies no minimum SD-high reset pulse,
so qualify that pulse width on the target rather than inventing a library
constant. If switched LDC power is used instead, prevent SDA/SCL back-powering
above the unpowered device's absolute maximum rating.

COM8 evidence makes independent MCU reset a required integration case: an LDC
that was readable immediately before an ESP32-S2 upload/reboot refused its first
combined read afterward while its rail remained powered; a true shared rail
cycle restored it. The exact edge was not captured, so this does not prove an
MCU GPIO glitch. It does prove that products must qualify MCU reset while the
LDC stays energized. Holding SD at its defined shutdown default until bus pins
and owner state are ready, then waiting at least 2 ms after release before one
full initialization, is the simple isolated design pattern to qualify.

## Sensor and timing checklist

- Keep each LC sensor within the datasheet's 1 kHz to 10 MHz supported range
  across tolerance, temperature, target position, and material variation.
- Validate `RCOUNT`, `SETTLECOUNT`, FIN/FREF dividers, offset, deglitch, and
  drive-current code from the actual LC tank, Q/Rp, target amplitude, clock,
  resolution, and cadence requirements. Library validation catches known
  register and clock-plan contradictions; it cannot qualify a physical coil.
- For every selected channel, use `RCOUNT >= 9` and `SETTLECOUNT >= 4` in
  both single and sequential modes (Table 43). Also meet the coil-dependent
  lower bound `SETTLECOUNT >= ceil(Q * fREF / (16 * fSENSOR))` with margin.
  Register encodings below those operating limits remain available through
  raw diagnostics; the existence of an encoding does not qualify its use.
  The conversion window must also span at least one divided sensor-input
  period at the minimum declared frequency; otherwise the profile can produce
  zero-count errors before any transport problem occurs.
- `estimateFrameTiming()` rounds programmed timing upward using clock bounds,
  but TI supplies only a typical channel-switch delay. Automatic current
  calibration/correction and fault recovery have additional timing uncertainty.
  Measure cadence and use bounded readiness/deadline handling; do not use the
  estimate alone as a guaranteed sample-ready deadline.
- In sequential mode, selected channels convert at different times. A returned
  batch is transactionally committed as one result, but it is not a
  simultaneous sensor frame. Budget channel settling/conversion, switch time,
  STATUS/DATA readout, clock tolerance, and application scheduling latency.
- Treat fresh raw zero and `0x0FFFFFFF` as under-range and over-range endpoints
  even if device error reporting is disabled. Stale/sleep-cleared data is not a
  conversion endpoint. Use per-channel quality and batch masks rather than
  treating a decoded 28-bit value as automatically usable.
- Frequency conversion is a chip-level calculation, not calibration to
  inductance, displacement, level, coating thickness, or material identity.
- Startup drive calibration and ongoing amplitude correction are supported
  through `rpOverrideEnabled` and `autoAmplitudeCorrectionEnabled`.
  Automatic changes can shift conversion codes; fixed drive is preferable
  when precision requires a stable current. For manual normal-drive tuning,
  the first-order relation is `Vpeak = 4 * Rp * Idrive / pi`, using ohms and
  amperes. Verify amplitude physically rather than treating it as calibrated.

## Firmware ownership and side effects

- The driver is framework-neutral and retains non-owning transport callbacks.
  It owns no bus, task, queue, lock, retry, backoff, GPIO, or recovery policy.
- Serialize all calls to one instance. Public APIs are not internally
  thread-safe and are not ISR-safe. An interrupt may notify the owner, but the
  owner task must call the driver.
- Start operations with a caller-owned ID and absolute deadline. Advance them
  with a caller-selected transport budget. A budget of zero performs no I2C.
  Cancellation and invalidation are bus-silent.
- After owner-observed removal, reset, brownout, shutdown, or shared-bus
  recovery, call `invalidateAppliedState(reason)` with the owner-observed
  cause, which is retained as configuration-fault provenance, and complete
  initialization before acquiring another trusted sample. Invalidation sets
  `UNKNOWN`; `startApplyConfig()` alone cannot restore the identity trust lost
  at that boundary.
- Reading `DATAx_MSB` latches its corresponding LSB, consumes
  `UNREADCONVx`, and can clear the channel's latched error/INTB evidence.
  Reading STATUS captures then clears the latched error bits, `ERR_CHAN`, and
  INTB evidence; it does not clear `UNREADCONVx`. Production acquisition
  therefore preserves a STATUS snapshot before any DATA read and reports
  `UNREADCONVx` in the later STATUS snapshot as `newerConversionPending` and
  `NEWER_CONVERSION_PENDING`: a newer conversion completed after the coherent
  DATA read, and nothing was lost. That flag does not detect a conversion that
  was overwritten before it was read.
- Entering sleep clears DATA, latched error status, and INTB evidence. Treat it
  as a destructive acquisition boundary and do not expect a pre-sleep sample
  to remain available after wake. Sleep does not clear `UNREADCONVx`;
  `startWake()` clears it with a `DATAx_MSB`/`DATAx_LSB` read pair per
  physical channel while the chip is asleep, so the first acquisition after wake reports a channel
  fresh only once a conversion on it has completed since wake.
- A failed or cancelled write sequence can leave hardware partially changed or
  indeterminate. Inspect the terminal operation result and configuration fault;
  do not publish cached configuration as verified hardware state.
- Raw register writes are advanced diagnostics and invalidate applied trust.
  Readback does not promote the core's applied state. Complete a full apply
  when identity remains known, or initialize after reset/unknown state, before
  normal acquisition. DATA/STATUS reads consume evidence but do not themselves
  invalidate configuration.

## Diagnostic CLI safety boundary

- Syntactic acceptance or pure validation of `refclk`, `sensorbounds`,
  `deglitch`, `drive`, `highcurrent`, and channel timing values does not qualify
  an LC tank, reference clock, target, or thermal/current limit.
- `profile commit confirm` updates desired cache only. A subsequent cooperative
  replay and readback are still not a substitute for electrical measurements.
- STATUS, DATA, destructive raw-register reads, and `dump all confirm` consume
  or alter silicon evidence. Use the retained pre/post STATUS and effect fields.
- A no-sensor self-test, protocol-qualified address discovery, configuration
  verify, or protocol stress run can
  validate bounded transport behavior and register protocol only. It cannot
  validate conversion accuracy, fresh sensor cadence, drive tuning, INTB/SD
  electrical behavior, or production application policy.

## Required physical evidence before release

Capture raw logs or a logic trace for the exact board, variant, address strap,
clock, channel mask, LC tanks, and firmware cadence. The required evidence set
is maintained once in the hardware-evidence checklist of
[Validation status](VALIDATION_STATUS.md).

The F1 ESP32-S2/LDC1614 no-sensor and F2 ESP32-S3/LDC1612 bench reports
qualify only their own fixtures and firmware commits. They do not satisfy these
gates for another board or for release firmware.
