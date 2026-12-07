# Boot `init` with and without a USB console host (COM3)

Boot console transcripts on the F2 board on COM3 (ESP32-S3 USB Serial/JTAG
console, LDC1612 at `0x2A`, 400 kHz; [fixtures](../README.md#fixtures)),
taken on 2026-12-05 for promptset item 03. A temporary host script reset the
ESP32-S3 with esptool `--after watchdog_reset`, opened the port with DTR=0 and
RTS=0, and sent `color off`, `result` and `state`. `result` prints the boot
initialization job's terminal result.

| Firmware | Host during boot | Boot `init` result | Runs |
| --- | --- | --- | --- |
| `3623061`, clean | None (port opened only after boot: once after flashing, once after a watchdog reset) | `TIMED_OUT`, `phase=VERIFY_DEVICE reg=0x7F`, 1 of 15 transfers, `completed_ms=4138`, `code=11`; state `applied=UNKNOWN` | 2 |
| `3623061`, clean | Port open from 0.36 s after the reset command returned | `SUCCESS`, 15/15 transfers, `completed_ms=229`; `APPLIED_SLEEPING` | 1 |
| `c52444c`, clean | None | `SUCCESS`, 15/15 transfers, `completed_ms=140`; `APPLIED_SLEEPING` | 2 |
| `c52444c`, clean | Port opened 8 s after reset, listen only for 3 s | 0 bytes received | 1 |

Cause, as diagnosed in `c52444c`: with no application reading the port,
arduino-esp32 3.3.x still treats the USB Serial/JTAG port as connected, and
once its 256-byte transmit buffer is full each write waits up to 2 s. The boot
output used the boot job's 2,000 ms deadline. `c52444c` sets a 4096-byte
transmit buffer before `Serial.begin()` on ESP32-S3.

The timed-out job stopped after one transfer and left the applied state
`UNKNOWN`, which is the documented deadline behavior. A host that opens the
port late does not receive the boot output (`9ac4eff` corrected the earlier
note that said it would).

## What it shows and what it does not

- Shows that the ESP32-S3 Arduino example's boot `init` no longer depends on a
  console host, on this board.
- Does not show the ESP32-S2 TinyUSB console or the native ESP-IDF console
  (both unchanged), the LDC rail state across these resets, or SDA/SCL during
  the timed-out job.

## Raw files

Not in the repository; kept only in a temporary directory on the bench host:
`after_flash.txt`, `boot_nohost1.txt`, `boot_host1.txt` (`3623061`) and
`p03_nohost_1.txt`, `p03_nohost_2.txt`, `p03_latehost.txt` (`c52444c`).
