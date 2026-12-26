# Boot `init` with and without a USB console host (COM3)

Boot console transcripts on the F2 board on COM3 (ESP32-S3 USB Serial/JTAG
console, LDC1612 at `0x2A`, 400 kHz; [fixtures](../README.md#fixtures)),
taken on 2026-12-05. A temporary host script reset the
ESP32-S3 with esptool `--after watchdog_reset`, opened the port with DTR=0 and
RTS=0, and sent `color off`, `result` and `state`. `result` prints the boot
initialization job's terminal result. The `completed_ms` field is the
uptime supplied to the terminal poll. It does not measure job duration.

| Firmware | Host during boot | Boot `init` result | Runs |
| --- | --- | --- | --- |
| `3623061`, clean | None (port opened only after boot: once after flashing, once after a watchdog reset) | `TIMED_OUT`, `phase=VERIFY_DEVICE reg=0x7F`, 1 of 15 transfers, `completed_ms=4138`, `code=11`; state `applied=UNKNOWN` | 2 |
| `3623061`, clean | Port open from 0.36 s after the reset command returned | `SUCCESS`, 15/15 transfers, `completed_ms=229`; `APPLIED_SLEEPING` | 1 |
| `c52444c`, clean | None | `SUCCESS`, 15/15 transfers, `completed_ms=140`; `APPLIED_SLEEPING` | 2 |
| `c52444c`, clean | Port opened 8 s after reset, listen only for 3 s | 0 bytes received | 1 |

The diagnosis in `c52444c` was that boot output filled the 256-byte
HWCDC transmit buffer. A blocked write could consume the 2,000 ms
initialization deadline. The transcripts show the timeout and the last
completed transfer count. They provide no per-write timing. The job
stopped before the DEVICE_ID transfer and left the applied state
`UNKNOWN`.

The Arduino example requests a 4096-byte transmit buffer before
`Serial.begin()` on the tested ESP32-S3 USB Serial/JTAG path. The
late-opening host received no bytes in its three-second observation
window. The earlier claim of guaranteed boot output was corrected in
`9ac4eff`.

## What it shows and what it does not

- Both recorded `c52444c` boot attempts without an open console port
  completed initialization on this board.
- Does not show the ESP32-S2 TinyUSB console or the native ESP-IDF console
  (both unchanged), the LDC rail state across these resets, or SDA/SCL during
  the timed-out job.

## Raw files

The original record names temporary bench-host files outside this checkout.
`after_flash.txt`, `boot_nohost1.txt`, `boot_host1.txt` (`3623061`) and
`p03_nohost_1.txt`, `p03_nohost_2.txt`, `p03_latehost.txt` (`c52444c`).
