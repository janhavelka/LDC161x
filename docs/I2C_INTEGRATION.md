# I2C owner integration contract

The driver owns the LDC1612/LDC1614 register protocol, fixed job scratch, and
result provenance. The application owns the shared bus and every scheduling or
recovery decision.

These contracts apply to bare-metal loops, RTOS tasks, and other serialized
owners. The core needs C++17, bounded transport callbacks, and an extended
monotonic clock. It does not require a particular manager, scheduler, framework,
application repository, or result queue implementation.

## Transport boundary

- Inject non-owning `Config::i2cWrite` and `Config::i2cWriteRead` callbacks.
  Each invocation is one complete physical transaction and must return within
  the supplied timeout.
- A register read must be one combined transaction: write the register pointer,
  issue a repeated START without an intervening STOP, then read both bytes.
  STOP-separated emulation is unsupported and has no coherent-read guarantee.
- Map framework errors to `Status`; retain backend detail in `Status::detail`.
  Do not leak `Wire` or `esp_err_t` types into the library contract.
- The application configures and owns pins, bus lifecycle, pull-ups, locks,
  queue admission, transaction timeout cap, retries, presence, health,
  backoff, GPIO reset/SD, and bus/SCL recovery.
- Serialize all calls to an instance. The driver is not thread-safe and no API
  is ISR-safe. INTB may wake/notify the owner; driver calls stay in owner/task
  context. Injected transport and INTB callbacks must not re-enter the same
  instance.

The driver never calls a transport callback from `bind()`, `updateDesiredConfig()`,
`cancelJob()`, `jobProgress()`, `takeResult()`, `invalidateAppliedState()`, or
`end()`. `validateConfig()` and `expectedConfigurationRegister()` are also
bus-silent pure helpers. A successful masked register comparison is diagnostic
evidence only; it does not authorize the helper or CLI to mark hardware
configuration trusted. Only a complete successful driver replay establishes an
applied state.

TI specifies the software-reset command but no software-reset recovery
interval. The core therefore neither guesses one nor retries a reset-adjacent
failure. Use `poll(nowMs, 1)` when the owner needs a scheduling boundary between
the reset write and the next identity read. A NACK or backend failure terminates
the job and preserves reset/write provenance. Once reset may have reached the
device, applied state is unknown; the application owns any bus/device recovery
and complete reinitialization.

The maintained ESP32 diagnostic demonstrates one explicit controller-recovery
policy for its sole owned device handle: remove the device, delete and recreate
the bus, and recreate the handle. It deliberately does not run a blind line
clear and does not treat an address-only ACK as device admission. TI documents
that early termination or a forbidden SDA pulse can corrupt an LDC161x I2C
transaction, while the ESP-IDF 5.5.5 bundled in the pinned Arduino platform
returns the same raw `ESP_ERR_INVALID_STATE` (`259`) for an ordinary
transaction NACK. That ambiguity is not authority to pulse a shared bus.

Controller reconstruction is not proof of device recovery. Only the required
complete initialization (both combined identity reads followed by full
replay) re-establishes trusted LDC applied state. This is example policy, not
core library behavior or a general shared-bus recipe. A production owner must
serialize reconstruction and rebuild any owner-retained handles. Invalidate
the LDC whose transaction or configuration trust failed and require bounded
device-specific admission before its ordinary operations resume. Controller-
resource reconstruction alone does not prove that peer hardware state changed;
a physical bus reset, line clear, or device reset instead invalidates every
module actually affected by that action. If an LDC remains unavailable and SD
or switched power is part of the product design, the owner may perform that
explicit device reset, wait the data-sheet-specified 2 ms after SD deassertion,
and then run complete initialization. Never replay only the failed register.

A failed write is not part of a read-failure controller fence. Preserve its
exact status and indeterminate-write evidence, mark applied state dirty or
unknown according to retained identity trust, and schedule complete
initialization later. Raw backend detail alone is not
authority for a second controller reconstruction or a physical line clear.

## Request lifecycle

1. Build and `bind()` one explicit desired profile. Binding performs zero I2C.
2. Reserve the application's request/result identity and choose a nonzero
   `OperationId` plus immutable absolute 64-bit deadline. Deadlines and
   `poll(nowMs, ...)` use one owner timeline. Natural `uint64_t` wrap is safe
   for deadline horizons shorter than 2^63 ms; extend a wrapping 32-bit
   millisecond clock to 64 bits before passing it to the driver.
3. Start one job. Starting validates and reserves state but performs zero I2C.
4. On each owner service pass, call `poll(nowMs, budget)`. A normal shared-bus
   policy can use budget one. A larger explicit budget is allowed for startup
   or maintenance scheduling.
5. Observe cache-only `JobProgress` or cancel bus-silently when the owner
   request expires or is withdrawn.
6. Consume each terminal `OperationResult` exactly once with `takeResult()` and
   correlate it to the application request before publication.

`OperationId == 0` is invalid. IDs in the active job or fixed terminal FIFO
cannot be reused. The FIFO has two entries so a cancelled terminal record can
remain available while one replacement job runs. Starts report
`RESULT_QUEUE_FULL` or `DUPLICATE_OPERATION_ID` instead of overwriting evidence.

`poll(now, 0)` performs no I2C but still applies deadline state. At or after the
deadline, it emits `TIMED_OUT` without beginning another transfer. For a
transfer that may start, the poll shares remaining whole-operation time across
its admitted callbacks and also applies the configured per-callback cap. Their
worst-case timeout sum cannot exceed the remaining time observed at the poll
boundary. The driver never sleeps, yields,
retries, or advances its own clock.

Direct one-transfer methods such as `sleep()` and `readDeviceStatus()` take the configured
callback timeout but no absolute deadline. When a larger application request
covers them, check its original deadline before admission, clip the physical
timeout to the remaining time, and check actual completion time in the
application transport callback. A write that finishes too late must retain
its possible hardware effects even though the request reports a timeout.
The core's result timestamp is the supplied terminal poll boundary; take
another application timestamp when actual callback completion time is needed.

## Operation classes

| Class | Bound |
| --- | --- |
| One-transfer steady state | STATUS/readiness, sleep, init-drive read, raw read/write: no more than one callback. |
| Wake | A DATAx_MSB/DATAx_LSB read pair per physical channel while asleep, then the CONFIG write: 5 callbacks for LDC1612 or 9 for LDC1614. |
| Acquisition | STATUS-before + MSB/LSB per selected channel + STATUS-after: `2 + 2N`, maximum 10. |
| Apply | 13 callbacks for LDC1612 or 23 for LDC1614. |
| Initialize | Two identity reads plus apply: 15 or 25 callbacks. |
| Reset/reapply | Software-reset write plus initialize: 16 or 26 callbacks. |

There is no device NVM procedure in this library. Calibration/commissioning
storage and endurance policy are therefore outside its operation set. Raw
diagnostic writes are bounded single transactions and never retried blindly.

## Failure, cancellation, and hardware effects

Jobs stop on the first transport failure. `OperationResult::effects` records
whether a destructive read reached or may have reached the device and whether
configuration writes are confirmed partial or may have taken effect despite an
error. `ConfigFault` retains the full original status, job, exact phase,
register, channel, and effect flags.

A failed callback cannot always prove whether a write reached the device. The
driver reports `INDETERMINATE_WRITE`, marks applied state dirty or unknown
according to retained identity trust, and leaves the retry/reconciliation
decision to the owner. It does not repeat the write. A
confirmed `I2C_NACK_ADDR` is different: the addressed device did not accept the
transaction, so that attempt alone is not reported as an indeterminate device
mutation. Earlier successful writes in the same job remain partial effects.

Return success only for a complete transfer. If a backend reports byte counts,
check both the requested write and read lengths. A zero byte count after a
failed transaction does not prove address NACK: some backends populate counts
only on complete success. Use `I2C_ERROR` with the original backend detail when
the failing phase is unknown, preserving possible write effects.

Cancellation is idempotent and issues no callback. Cancelling acquisition
discards private scratch and leaves the previous complete batch untouched.
Cancelling after a possible configuration mutation records dirty/unknown
applied state. A new operation can start immediately when result capacity is
available; the cancelled operation's ID cannot be mistaken for the replacement.

## Applied state and recovery

Desired configuration is not asserted as hardware truth. The driver exposes
`UNKNOWN`, `APPLYING`, `APPLIED_SLEEPING`, `APPLIED_ACTIVE`, and `DIRTY`.
Acquisition requires a trusted active configuration.

When the application observes removal, power loss, SD assertion, brownout,
external chip reset, or shared-bus recovery, it calls
`invalidateAppliedState(reason)` with the original evidence. This is bus-silent.
After the device returns, run `startInitialize()` to check both identity
registers and replay every configured register. A matching identity alone is
not proof that configuration survived. If either identity transaction fails,
the driver makes applied configuration unknown and records the exact fault;
normal acquisition remains blocked until a complete initialization succeeds.

An MCU-only reset can interrupt a read while the LDC drives SDA low. The
first transaction after the MCU restarts can then fail and release the bus.
On the F2 bench (ESP32-S3, LDC1612, LDC powered throughout), 8 of 20 resets
during back-to-back identity reads made the boot `startInitialize()` fail at
its first transfer, and one more `startInitialize()` succeeded every time
without `busrecover` or a line clear
([report](https://github.com/janhavelka/LDC161x/blob/main/docs/reports/20261208/mcu-reset-ef98803-com3-com18.md)).
The owner's startup policy should allow at least one retry of the
initialization after a failed first transfer. That retry is application
policy; the driver never retries.

The library has no OFFLINE admission latch, retry count, recovery backoff,
bus-reset callback, or hard-reset callback. `TransportStats` is diagnostic
only and never suppresses an owner request.

## DATA, STATUS, and INTB effects

LDC reads are not observationally neutral:

- `DATAx_MSB` latches its LSB shadow, clears `UNREADCONVx`, and can clear the
  channel error that asserted STATUS/INTB;
- a `DATAx_MSB` read without its `DATAx_LSB` read leaves the low word
  pending: on an LDC1612 bench, once a later conversion overwrote that
  result, the next MSB/LSB pair returned `DATAx_LSB` `0x0000`, so always read
  the pair;
- STATUS returns a snapshot, clears DRDY, the latched error bits and
  `ERR_CHAN`, and deasserts INTB; it does not clear `UNREADCONVx`; and
- another conversion can overwrite an unread result during a chunked batch.

Entering sleep also destroys conversion evidence: DATA values, latched error
status, and INTB assertion are cleared. Treat sleep as an explicit acquisition
boundary rather than a reversible pause of the last sample. Sleep does not
clear `UNREADCONVx`, so `startWake()` reads each physical channel's
`DATAx_MSB`/`DATAx_LSB` pair while the chip is still asleep, then wakes it.
The first acquisition after wake reports a channel fresh only after a
conversion on it has completed since wake.

`startAcquire()` therefore owns the complete protocol: STATUS before DATA,
MSB then LSB for each channel, and STATUS after DATA. Its fixed `SampleBatch`
preserves both snapshots and the selected, valid, fresh, error and
newer-conversion-pending masks. `newerConversionPending` (quality flag
`NEWER_CONVERSION_PENDING`) means STATUS-after shows `UNREADCONVx` for a
channel the job just read: a newer conversion completed after the coherent
read, and nothing was lost. It cannot detect an unread conversion that was
overwritten before the read. Do not split STATUS reads into an application
adapter and DATA reads into the library.
In particular, `readDataReady()` is a destructive diagnostic snapshot, not a
preflight for acquiring the same conversion: that extra STATUS read clears the
latched error bits and `ERR_CHAN` that the acquisition would otherwise report.
Use the acquisition's initial snapshot for per-channel readiness,
or observe the optional INTB GPIO without reading STATUS.

Sequential autoscan channels are measured at different times. Complete-batch
commit prevents partial publication but does not create simultaneous sampling
or guarantee that a slow host read saw one same-instant sensor frame. Use the
timing estimate, masks, clock tolerance, and application cadence to decide
whether mixed-age sequential results meet the product contract.

Keep raw 28-bit codes in `uint32_t` storage: a 32-bit floating-point value
cannot preserve every raw count. Publish derived engineering values separately,
with units and calibration, while retaining the masks, STATUS snapshots,
quality, configuration revision, and original fault/effect provenance.

INTB routing and the optional `Config::intbAsserted` callback are independent.
An application may own the GPIO interrupt entirely; its ISR should only notify
the serialized owner. Without the observer callback, `readDataReady()` reads
STATUS directly, while `readIntb()` reports that no observer is available.
