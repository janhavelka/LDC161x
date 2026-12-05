/**
 * @file BoardConfig.h
 * @brief Example board configuration for ESP32-S2 / ESP32-S3 reference hardware.
 *
 * These are convenience defaults for reference designs only.
 * NOT part of the library API. Override for your hardware.
 *
 * @warning The library itself is board-agnostic and owns no pins. The example
 *          transport/GPIO callbacks close over these application-owned pins.
 */

#pragma once

#include <Arduino.h>
#include <stdint.h>

namespace board {

// ====================================================================
// EXAMPLE DEFAULTS - ESP32-S2 / ESP32-S3 REFERENCE HARDWARE
// ====================================================================
// These values are NOT library defaults. They are example-only values.
// Override them for your board by creating your own BoardConfig.h or
// passing explicit values to Config structs in your application.
// ====================================================================

/// @brief I2C SDA pin (data line). Example default for ESP32-S2/S3.
static constexpr int I2C_SDA = 8;

/// @brief I2C SCL pin (clock line). Example default for ESP32-S2/S3.
static constexpr int I2C_SCL = 9;

#ifndef LDC161X_EXAMPLE_I2C_FREQUENCY_HZ
#define LDC161X_EXAMPLE_I2C_FREQUENCY_HZ 400000
#endif

/// @brief Example I2C clock frequency in Hz. Override for HIL A/B tests.
static constexpr uint32_t I2C_FREQ_HZ = LDC161X_EXAMPLE_I2C_FREQUENCY_HZ;

/// @brief I2C timeout in milliseconds for example transactions.
static constexpr uint16_t I2C_TIMEOUT_MS = 50;

#ifndef LDC161X_EXAMPLE_I2C_ADDRESS
#define LDC161X_EXAMPLE_I2C_ADDRESS 0x2A
#endif

#ifndef LDC161X_EXAMPLE_CHANNEL_COUNT
#define LDC161X_EXAMPLE_CHANNEL_COUNT 4
#endif

/// @brief Example default LDC I2C address. Override with build flags for HIL.
static constexpr uint8_t LDC_I2C_ADDRESS = LDC161X_EXAMPLE_I2C_ADDRESS;

/// @brief Example default LDC channel count. Override with build flags for LDC1612.
static constexpr uint8_t LDC_CHANNEL_COUNT = LDC161X_EXAMPLE_CHANNEL_COUNT;

#ifndef LDC161X_EXAMPLE_LIKAL_HEAD
#define LDC161X_EXAMPLE_LIKAL_HEAD 0
#endif

/// @brief Select the Likal_coils head profile instead of the generic
/// placeholder profile: LDC1612 at 0x2A, main coil on CH0, reference coil on
/// CH1, external 24 MHz oscillator on CLKIN. Enabled by the esp32s3_likal_head
/// PlatformIO environment.
static constexpr bool LIKAL_HEAD_PROFILE = LDC161X_EXAMPLE_LIKAL_HEAD != 0;

static_assert(!LIKAL_HEAD_PROFILE ||
                  (LDC161X_EXAMPLE_CHANNEL_COUNT == 2 &&
                   LDC161X_EXAMPLE_I2C_ADDRESS == 0x2A),
              "Likal_coils head profile is an LDC1612 strapped to 0x2A");

static_assert(LDC_I2C_ADDRESS == 0x2A || LDC_I2C_ADDRESS == 0x2B,
              "LDC example address must be 0x2A or 0x2B");
static_assert(LDC_CHANNEL_COUNT == 2 || LDC_CHANNEL_COUNT == 4,
              "LDC example variant must have 2 or 4 channels");
static_assert(I2C_FREQ_HZ >= 10000U && I2C_FREQ_HZ <= 400000U,
              "LDC example I2C frequency must be 10000..400000 Hz");

/// @brief INTB pin from LDC1614 (push-pull, active low).
/// Set to -1 to disable.
static constexpr int INTB_PIN = -1;

/// @brief Initialize INTB pin for examples.
inline void initIntbPin() {
  if (INTB_PIN >= 0) {
    pinMode(INTB_PIN, INPUT);
  }
}

/// @brief Transmit buffer for the ESP32-S3 USB Serial/JTAG console (HWCDC).
/// The arduino-esp32 default is 256 bytes. The Arduino example writes about
/// 320 bytes before it schedules the boot `init` and about 1 KB up to the
/// boot `init` result; this buffer holds all of it with margin.
static constexpr size_t CONSOLE_TX_BUFFER_BYTES = 4096;

/// @brief Initialize Serial for examples.
inline void initSerial(uint32_t baud = 115200) {
#if ARDUINO_USB_CDC_ON_BOOT && ARDUINO_USB_MODE && \
    ARDUHAL_LOG_LEVEL < ARDUHAL_LOG_LEVEL_DEBUG
  // While USB is enumerated but no application reads the port, HWCDC still
  // reports the port as connected (arduino-esp32 3.3.x). When its TX buffer
  // is full, each write then waits up to 20 x 100 ms before it is dropped,
  // and one such write used the boot `init` job's whole 2000 ms deadline.
  // With a buffer that holds the boot output, boot writes do not wait for a
  // host. A host that opens the port later does not receive that output; it
  // can read the boot init outcome with the `result` command.
  // The write timeout keeps the core default, so a host that reads sees no
  // new way to lose output. The size only applies before the first
  // Serial.begin(); the core calls begin() earlier only to print its debug
  // report (debug log level).
  Serial.setTxBufferSize(CONSOLE_TX_BUFFER_BYTES);
#endif
  Serial.begin(baud);
  // Allow native USB CDC targets (ESP32-S2/S3) to enumerate before first log.
  const uint32_t startMs = millis();
  while (!Serial && (millis() - startMs) < 3000U) {
    delay(10);
  }
}

}  // namespace board
