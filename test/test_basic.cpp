/// @file test_basic.cpp
/// @brief Native production-contract and fault-injection tests for the v3 driver.

#include <unity.h>

#include <cstdint>
#include <limits>
#include <type_traits>

#include "LDC161x/LDC161x.h"
#include "support/FakeLdc161xDevice.h"

using namespace LDC161x;
using ldc161x_test::FakeLdc161xDevice;

namespace {

constexpr uint64_t NOW_MS = 100;
constexpr uint64_t DEADLINE_MS = 1000;
constexpr Status FORCED_READ =
    Status::Error(Err::I2C_TIMEOUT, "forced full-detail timeout", -1234567);
constexpr Status FORCED_WRITE =
    Status::Error(Err::I2C_BUS, "forced full-detail write fault", -7654321);

Status failingIntb(bool& asserted, void*) {
  asserted = false;
  return Status::Error(Err::I2C_ERROR, "forced INTB failure", -9001);
}

void assertCode(Err expected, const Status& actual) {
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(expected),
                          static_cast<uint8_t>(actual.code));
}

void assertOutcome(TerminalOutcome expected, const OperationResult& actual) {
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(expected),
                          static_cast<uint8_t>(actual.outcome));
}

void assertKind(JobKind expected, const OperationResult& actual) {
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(expected),
                          static_cast<uint8_t>(actual.kind));
}

struct OwnerSlot {
  OperationId operationId = 0;
  JobKind kind = JobKind::NONE;
  uint64_t deadlineMs = 0;
};

enum class GenericOwnerOutcome : uint8_t {
  OK = 0,
  CANCELLED,
  DEADLINE,
  TRANSPORT_FAILURE,
  DRIVER_FAILURE,
};

GenericOwnerOutcome genericOwnerOutcome(const OperationResult& result) {
  if (result.outcome == TerminalOutcome::SUCCESS) {
    return GenericOwnerOutcome::OK;
  }
  if (result.outcome == TerminalOutcome::CANCELLED) {
    return GenericOwnerOutcome::CANCELLED;
  }
  if (result.outcome == TerminalOutcome::TIMED_OUT) {
    return GenericOwnerOutcome::DEADLINE;
  }
  switch (result.status.code) {
    case Err::I2C_ERROR:
    case Err::I2C_NACK_ADDR:
    case Err::I2C_NACK_DATA:
    case Err::I2C_TIMEOUT:
    case Err::I2C_BUS:
      return GenericOwnerOutcome::TRANSPORT_FAILURE;
    default:
      return GenericOwnerOutcome::DRIVER_FAILURE;
  }
}

void assertCorrelated(const OwnerSlot& slot,
                      const OperationResult& result) {
  TEST_ASSERT_NOT_EQUAL_UINT64(0U, slot.operationId);
  TEST_ASSERT_EQUAL_UINT64(slot.operationId, result.operationId);
  assertKind(slot.kind, result);
  TEST_ASSERT_EQUAL_UINT64(slot.deadlineMs,
                           result.finalProgress.deadlineMs);
  TEST_ASSERT_FALSE(result.finalProgress.active);
}

Config makeConfig(FakeLdc161xDevice& fake,
                  DeviceVariant variant = DeviceVariant::LDC1612,
                  bool multiChannel = false) {
  Config config;
  config.i2cWrite = FakeLdc161xDevice::write;
  config.i2cWriteRead = FakeLdc161xDevice::writeRead;
  config.i2cUser = &fake;
  config.i2cTimeoutMs = 5;
  config.i2cAddress = I2cAddress::ADDR_GND;
  config.variant = variant;
  config.referenceClock = {RefClkSrc::INTERNAL, 43000000U, 200000U};
  config.deglitch = Deglitch::BW_1MHZ;
  config.errorReporting = ErrorReporting::all();
  config.intbDisabled = true;

  const uint8_t channelCount = variant == DeviceVariant::LDC1612 ? 2U : 4U;
  for (uint8_t ch = 0; ch < channelCount; ++ch) {
    ChannelConfig& channel = config.channel[ch];
    channel.rcount = 0x0080;
    channel.settleCount = 0x0004;
    channel.finDivider = 1;
    // Internal 43 MHz must be divided to <=35 MHz at the channel reference.
    channel.frefDivider = 2;
    channel.offset = 0;
    channel.driveCurrentCode = 16;
    channel.expectedSensorMinHz = 100000;
    channel.expectedSensorMaxHz = 500000;
  }

  if (!multiChannel) {
    config.channels = channelBit(Channel::CH0);
    config.mode = OperatingMode::SINGLE_CHANNEL;
    config.activeChannel = Channel::CH0;
    config.rrSequence = RRSequence::UNSPECIFIED;
  } else if (variant == DeviceVariant::LDC1612) {
    config.channels = ChannelMask{0x03};
    config.mode = OperatingMode::MULTI_CHANNEL_SEQUENTIAL;
    config.activeChannel = Channel::NONE;
    config.rrSequence = RRSequence::CH0_CH1;
  } else {
    config.channels = ChannelMask{0x0F};
    config.mode = OperatingMode::MULTI_CHANNEL_SEQUENTIAL;
    config.activeChannel = Channel::NONE;
    config.rrSequence = RRSequence::CH0_CH1_CH2_CH3;
  }
  return config;
}

uint8_t initTransfers(DeviceVariant variant) {
  return variant == DeviceVariant::LDC1612 ? 15U : 25U;
}

uint8_t applyTransfers(DeviceVariant variant) {
  return variant == DeviceVariant::LDC1612 ? 13U : 23U;
}

uint8_t resetTransfers(DeviceVariant variant) {
  return variant == DeviceVariant::LDC1612 ? 16U : 26U;
}

struct ExpectedStage {
  JobPhase phase;
  uint8_t reg;
  Channel channel;
};

ExpectedStage configStage(DeviceVariant variant, uint8_t transfer) {
  const uint8_t channelCount =
      variant == DeviceVariant::LDC1612 ? 2U : 4U;
  if (transfer == 1U) {
    return {JobPhase::FORCE_SLEEP, cmd::REG_CONFIG, Channel::NONE};
  }
  const uint8_t fieldTransfer = static_cast<uint8_t>(transfer - 2U);
  if (fieldTransfer < static_cast<uint8_t>(channelCount * 5U)) {
    const uint8_t channel = static_cast<uint8_t>(fieldTransfer / 5U);
    const uint8_t field = static_cast<uint8_t>(fieldTransfer % 5U);
    const JobPhase phases[] = {
        JobPhase::WRITE_RCOUNT, JobPhase::WRITE_SETTLECOUNT,
        JobPhase::WRITE_CLOCK_DIVIDERS, JobPhase::WRITE_OFFSET,
        JobPhase::WRITE_DRIVE_CURRENT};
    const uint8_t registers[] = {
        cmd::regRcount(channel), cmd::regSettleCount(channel),
        cmd::regClockDividers(channel), cmd::regOffset(channel),
        cmd::regDriveCurrent(channel)};
    return {phases[field], registers[field], static_cast<Channel>(channel)};
  }
  const uint8_t global =
      static_cast<uint8_t>(fieldTransfer - channelCount * 5U);
  if (global == 0U) {
    return {JobPhase::WRITE_ERROR_CONFIG, cmd::REG_ERROR_CONFIG, Channel::NONE};
  }
  if (global == 1U) {
    return {JobPhase::WRITE_MUX_CONFIG, cmd::REG_MUX_CONFIG, Channel::NONE};
  }
  return {JobPhase::NONE, 0xFFU, Channel::NONE};
}

ExpectedStage initializeStage(DeviceVariant variant, uint8_t transfer) {
  if (transfer == 1U) {
    return {JobPhase::VERIFY_MANUFACTURER, cmd::REG_MANUFACTURER_ID,
            Channel::NONE};
  }
  if (transfer == 2U) {
    return {JobPhase::VERIFY_DEVICE, cmd::REG_DEVICE_ID, Channel::NONE};
  }
  return configStage(variant, static_cast<uint8_t>(transfer - 2U));
}

ExpectedStage resetStage(DeviceVariant variant, uint8_t transfer) {
  if (transfer == 1U) {
    return {JobPhase::SOFTWARE_RESET, cmd::REG_RESET_DEV, Channel::NONE};
  }
  if (transfer == 2U) {
    return {JobPhase::VERIFY_MANUFACTURER, cmd::REG_MANUFACTURER_ID,
            Channel::NONE};
  }
  if (transfer == 3U) {
    return {JobPhase::VERIFY_DEVICE, cmd::REG_DEVICE_ID, Channel::NONE};
  }
  return configStage(variant, static_cast<uint8_t>(transfer - 3U));
}

ExpectedStage acquireStage(ChannelMask channels, uint8_t transfer) {
  if (transfer == 1U) {
    return {JobPhase::READ_STATUS_BEFORE, cmd::REG_STATUS, Channel::NONE};
  }
  uint8_t remaining = static_cast<uint8_t>(transfer - 2U);
  for (uint8_t channel = 0; channel < 4U; ++channel) {
    if ((channels.bits & static_cast<uint8_t>(1U << channel)) == 0U) {
      continue;
    }
    if (remaining == 0U) {
      return {JobPhase::READ_DATA_MSB, cmd::regDataMsb(channel),
              static_cast<Channel>(channel)};
    }
    if (remaining == 1U) {
      return {JobPhase::READ_DATA_LSB, cmd::regDataLsb(channel),
              static_cast<Channel>(channel)};
    }
    remaining = static_cast<uint8_t>(remaining - 2U);
  }
  return {JobPhase::READ_STATUS_AFTER, cmd::REG_STATUS, Channel::NONE};
}

void assertStage(const ExpectedStage& expected, const JobProgress& actual) {
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(expected.phase),
                          static_cast<uint8_t>(actual.phase));
  TEST_ASSERT_EQUAL_HEX8(expected.reg, actual.registerAddress);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(expected.channel),
                          static_cast<uint8_t>(actual.channel));
}

void assertFaultStage(const ExpectedStage& expected,
                      const ConfigFault& actual) {
  TEST_ASSERT_TRUE(actual.valid);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(expected.phase),
                          static_cast<uint8_t>(actual.phase));
  TEST_ASSERT_EQUAL_HEX8(expected.reg, actual.registerAddress);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(expected.channel),
                          static_cast<uint8_t>(actual.channel));
}

Status pollToTerminal(LDC161x::LDC161x& driver, uint64_t nowMs = NOW_MS,
                      uint8_t budget = 255) {
  Status status = Status::Error(Err::IN_PROGRESS, "not polled");
  for (uint8_t call = 0; call < 64U; ++call) {
    status = driver.poll(nowMs, budget);
    if (!driver.jobProgress().active) {
      return status;
    }
    ++nowMs;
  }
  TEST_FAIL_MESSAGE("bounded test poll did not terminate");
  return status;
}

Status pollOneToTerminal(LDC161x::LDC161x& driver,
                         FakeLdc161xDevice& fake, uint64_t& nowMs,
                         uint64_t expectedDeadlineMs) {
  Status status = Status::Error(Err::IN_PROGRESS, "not polled");
  for (uint8_t call = 0; call < 64U; ++call) {
    const JobProgress beforeProgress = driver.jobProgress();
    TEST_ASSERT_TRUE(beforeProgress.active);
    TEST_ASSERT_EQUAL_UINT64(expectedDeadlineMs, beforeProgress.deadlineMs);
    const uint16_t beforeTransfers = fake.transferCalls;
    status = driver.poll(nowMs, 1U);
    TEST_ASSERT_LESS_OR_EQUAL_UINT16(
        1U, static_cast<uint16_t>(fake.transferCalls - beforeTransfers));
    ++nowMs;
    const JobProgress afterProgress = driver.jobProgress();
    if (!afterProgress.active) {
      return status;
    }
    TEST_ASSERT_EQUAL_UINT64(expectedDeadlineMs, afterProgress.deadlineMs);
  }
  TEST_FAIL_MESSAGE("budget-one owner poll did not terminate");
  return status;
}

OperationResult takeResult(LDC161x::LDC161x& driver) {
  OperationResult result;
  TEST_ASSERT_TRUE(driver.resultAvailable());
  TEST_ASSERT_TRUE(driver.takeResult(result).ok());
  return result;
}

// Runs a complete wake job and consumes its result. Returns the start status
// when no job was admitted, otherwise the terminal status.
Status runWake(LDC161x::LDC161x& driver, OperationId operationId = 0xA11EU) {
  const Status start = driver.startWake(operationId, DEADLINE_MS);
  if (!start.inProgress()) {
    return start;
  }
  const Status terminal = pollToTerminal(driver);
  const OperationResult result = takeResult(driver);
  assertKind(JobKind::WAKE, result);
  TEST_ASSERT_EQUAL_UINT64(operationId, result.operationId);
  return terminal;
}

// One DATAx_MSB/DATAx_LSB pair per physical channel, then the CONFIG write.
uint8_t wakeTransfers(DeviceVariant variant) {
  return static_cast<uint8_t>(
      2U * (variant == DeviceVariant::LDC1614 ? 4U : 2U) + 1U);
}

void initialize(LDC161x::LDC161x& driver, FakeLdc161xDevice& fake,
                const Config& config, OperationId operationId = 1) {
  TEST_ASSERT_TRUE(driver.bind(config).ok());
  TEST_ASSERT_TRUE(driver.startInitialize(operationId, DEADLINE_MS).inProgress());
  TEST_ASSERT_TRUE(pollToTerminal(driver).ok());
  OperationResult result = takeResult(driver);
  assertOutcome(TerminalOutcome::SUCCESS, result);
  assertKind(JobKind::INITIALIZE, result);
  TEST_ASSERT_EQUAL_UINT64(operationId, result.operationId);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AppliedConfigState::APPLIED_SLEEPING),
                          static_cast<uint8_t>(driver.appliedConfigState()));
  (void)fake;
}

void initializeAndWake(LDC161x::LDC161x& driver, FakeLdc161xDevice& fake,
                       const Config& config, OperationId operationId = 1) {
  initialize(driver, fake, config, operationId);
  TEST_ASSERT_TRUE(runWake(driver).ok());
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AppliedConfigState::APPLIED_ACTIVE),
                          static_cast<uint8_t>(driver.appliedConfigState()));
}

uint16_t directRead(FakeLdc161xDevice& fake, uint8_t reg) {
  uint8_t rx[2] = {};
  TEST_ASSERT_TRUE(FakeLdc161xDevice::writeRead(
      fake.acceptedAddress, &reg, 1, rx, sizeof(rx), 5, &fake).ok());
  return static_cast<uint16_t>((static_cast<uint16_t>(rx[0]) << 8U) | rx[1]);
}

void test_status_and_public_type_contracts() {
  static_assert(sizeof(OperationId) == sizeof(uint64_t), "operation IDs are fixed width");
  static_assert(LDC161x::LDC161x::RESULT_CAPACITY == 2, "terminal capacity is contractual");
  static_assert(!std::is_copy_constructible<LDC161x::LDC161x>::value,
                "driver must not copy non-owning transport state");
  static_assert(!std::is_copy_assignable<LDC161x::LDC161x>::value,
                "driver must not copy non-owning transport state");
  static_assert(!std::is_move_constructible<LDC161x::LDC161x>::value,
                "driver address and state must remain stable");
  static_assert(!std::is_move_assignable<LDC161x::LDC161x>::value,
                "driver address and state must remain stable");
  static_assert(std::is_trivially_copyable<Config>::value, "Config stays value-like");
  static_assert(std::is_trivially_copyable<JobProgress>::value,
                "progress stays fixed-memory");
  static_assert(std::is_trivially_copyable<OperationResult>::value,
                "results stay fixed-memory");
  static_assert(std::is_standard_layout<SampleBatch>::value,
                "batch stays a portable aggregate");
  static_assert(sizeof(OperationResult) <= 384U, "terminal result size is bounded");
  static_assert(sizeof(LDC161x::LDC161x) <= 1024U, "driver instance size is bounded");

  TEST_ASSERT_TRUE(Status::Ok().ok());
  TEST_ASSERT_TRUE(Status::Error(Err::IN_PROGRESS, "working").inProgress());
  TEST_ASSERT_EQUAL_HEX8(0x03, validChannelMask(DeviceVariant::LDC1612).bits);
  TEST_ASSERT_EQUAL_HEX8(0x0F, validChannelMask(DeviceVariant::LDC1614).bits);
  TEST_ASSERT_TRUE((channelBit(Channel::CH0) | channelBit(Channel::CH3)).contains(
      Channel::CH3));
  TEST_ASSERT_FALSE(ChannelMask{0x0F}.contains(static_cast<Channel>(32)));
  TEST_ASSERT_TRUE(channelBit(static_cast<Channel>(32)).empty());
}

void test_behavioral_fake_models_shadow_status_unread_and_intb() {
  FakeLdc161xDevice fake;
  fake.reg[cmd::REG_ERROR_CONFIG] = ErrorReporting::all().dataReady
                                             ? cmd::MASK_ERRCFG_DRDY_2INT |
                                                   cmd::MASK_ERRCFG_OR_ERR2INT
                                             : 0U;
  fake.injectConversion(0, 0x01234567U, cmd::MASK_DATA_ERR_OR,
                        cmd::MASK_STATUS_ERR_OR);
  TEST_ASSERT_TRUE(fake.intbAsserted);
  TEST_ASSERT_TRUE((fake.statusValue() & cmd::MASK_STATUS_UNREADCONV0) != 0U);

  const uint16_t status = directRead(fake, cmd::REG_STATUS);
  TEST_ASSERT_TRUE((status & cmd::MASK_STATUS_ERR_OR) != 0U);
  TEST_ASSERT_FALSE(fake.intbAsserted);
  TEST_ASSERT_EQUAL_HEX16(0, fake.stickyStatusErrors);
  TEST_ASSERT_TRUE((status & cmd::MASK_STATUS_UNREADCONV0) != 0U);
  // STATUS does not clear UNREADCONVx; only the DATAx_MSB read below does.
  TEST_ASSERT_TRUE((fake.statusValue() & cmd::MASK_STATUS_UNREADCONV0) != 0U);

  const uint16_t msb = directRead(fake, cmd::REG_DATA0_MSB);
  fake.injectConversion(0, 0x07654321U);
  const uint16_t lsb = directRead(fake, cmd::REG_DATA0_LSB);
  TEST_ASSERT_EQUAL_HEX16(cmd::MASK_DATA_ERR_OR | 0x0123U, msb);
  TEST_ASSERT_EQUAL_HEX16(0x4567U, lsb);
  TEST_ASSERT_TRUE((fake.statusValue() & cmd::MASK_STATUS_UNREADCONV0) != 0U);

  (void)directRead(fake, cmd::REG_DATA0_MSB);
  TEST_ASSERT_FALSE((fake.statusValue() & cmd::MASK_STATUS_UNREADCONV0) != 0U);
}

void test_readiness_latches_scan_completion_and_status_keeps_first_error() {
  FakeLdc161xDevice fake;
  LDC161x::LDC161x driver;
  Config config = makeConfig(fake, DeviceVariant::LDC1614, true);
  config.intbDisabled = false;
  config.intbAsserted = FakeLdc161xDevice::readIntb;
  config.intbUser = &fake;
  initializeAndWake(driver, fake, config);
  fake.clearIo();
  bool ready = true;
  DeviceStatus observed{};
  for (uint8_t channel = 0U; channel < 3U; ++channel) {
    fake.injectConversion(channel, 0x00100000U + channel);
    TEST_ASSERT_TRUE(driver.readDataReady(ready, observed).ok());
    TEST_ASSERT_FALSE(ready);
    TEST_ASSERT_FALSE(observed.observed);
    TEST_ASSERT_FALSE(fake.intbAsserted);
  }
  TEST_ASSERT_EQUAL_UINT16(0U, fake.transferCalls);
  fake.injectConversion(3U, 0x00100003U);
  TEST_ASSERT_TRUE(driver.readDataReady(ready, observed).ok());
  TEST_ASSERT_TRUE(ready);
  TEST_ASSERT_TRUE(observed.observed);
  TEST_ASSERT_EQUAL_HEX8(0x0FU, observed.unreadChannels.bits);
  TEST_ASSERT_FALSE(fake.intbAsserted);
  // Reading STATUS consumes DRDY but not UNREADCONV: a second STATUS read
  // loses the scan-completion flag and still reports every unread channel.
  TEST_ASSERT_TRUE(driver.readDeviceStatus(observed).ok());
  TEST_ASSERT_FALSE(observed.dataReady);
  TEST_ASSERT_EQUAL_HEX8(0x0FU, observed.unreadChannels.bits);

  fake.injectConversion(0U, 0x00100000U, cmd::MASK_DATA_ERR_AE,
                        cmd::MASK_STATUS_ERR_AHE);
  fake.injectConversion(1U, 0U, cmd::MASK_DATA_ERR_UR,
                        cmd::MASK_STATUS_ERR_UR);
  TEST_ASSERT_TRUE(driver.startAcquire(config.channels, 111U,
                                       DEADLINE_MS).inProgress());
  TEST_ASSERT_TRUE(pollToTerminal(driver).ok());
  const OperationResult result = takeResult(driver);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(Channel::CH0),
                          static_cast<uint8_t>(
                              result.sampleBatch.statusBefore.errorChannel));
  TEST_ASSERT_TRUE(result.sampleBatch.statusBefore.errorAmplitudeHigh);
  TEST_ASSERT_FALSE(result.sampleBatch.statusBefore.errorUnderRange);
  // The second channel's DATA route retains evidence that STATUS cannot.
  TEST_ASSERT_TRUE(hasSampleQuality(result.sampleBatch.channel[1].quality,
                                    SampleQualityFlag::UNDER_RANGE));
  TEST_ASSERT_EQUAL_HEX8(0x03U, result.sampleBatch.errorChannels.bits);
  TEST_ASSERT_FALSE(fake.intbAsserted);

  fake.injectConversion(2U, 0x00100002U, cmd::MASK_DATA_ERR_AE,
                        cmd::MASK_STATUS_ERR_ALE);
  fake.injectConversion(0U, 0x00100000U);
  (void)directRead(fake, cmd::REG_DATA2_MSB);
  // Reading the attributed channel clears STATUS/INTB even when a different
  // channel still contains unread conversion data.
  TEST_ASSERT_FALSE(fake.intbAsserted);
  TEST_ASSERT_EQUAL_HEX16(0U, fake.stickyStatusErrors);
  TEST_ASSERT_TRUE((fake.unreadMask & 1U) != 0U);
}

void test_status_observers_keep_acquisition_freshness_and_data() {
  for (uint8_t observer = 0U; observer < 3U; ++observer) {
    FakeLdc161xDevice fake;
    LDC161x::LDC161x driver;
    const Config config = makeConfig(fake);
    initializeAndWake(driver, fake, config);
    fake.injectConversion(0U, 0x00123456U);
    DeviceStatus snapshot{};
    if (observer == 0U) {
      TEST_ASSERT_TRUE(driver.readDeviceStatus(snapshot).ok());
    } else if (observer == 1U) {
      bool ready = false;
      TEST_ASSERT_TRUE(driver.readDataReady(ready, snapshot).ok());
      TEST_ASSERT_TRUE(ready);
    } else {
      uint16_t raw = 0U;
      TEST_ASSERT_TRUE(driver.readRegister16(cmd::REG_STATUS, raw).ok());
      snapshot = LDC161x::LDC161x::decodeDeviceStatus(raw);
    }
    TEST_ASSERT_EQUAL_HEX8(1U, snapshot.unreadChannels.bits);
    // A STATUS observation does not clear UNREADCONVx, so the acquisition
    // still sees the conversion as unread and reports it fresh.
    TEST_ASSERT_TRUE(driver.startAcquire(config.channels, 112U,
                                         DEADLINE_MS).inProgress());
    TEST_ASSERT_TRUE(pollToTerminal(driver).ok());
    const OperationResult first = takeResult(driver);
    TEST_ASSERT_EQUAL_HEX8(1U, first.sampleBatch.freshChannels.bits);
    TEST_ASSERT_EQUAL_HEX8(1U, first.sampleBatch.validChannels.bits);
    TEST_ASSERT_EQUAL_HEX32(0x00123456U,
                            first.sampleBatch.channel[0].rawCount28);

    // The DATA read consumed the flag: without a new conversion the next
    // acquisition is stale.
    TEST_ASSERT_TRUE(driver.startAcquire(config.channels, 114U,
                                         DEADLINE_MS).inProgress());
    TEST_ASSERT_TRUE(pollToTerminal(driver).ok());
    const OperationResult stale = takeResult(driver);
    TEST_ASSERT_EQUAL_HEX8(0U, stale.sampleBatch.freshChannels.bits);
    TEST_ASSERT_EQUAL_HEX8(0U, stale.sampleBatch.validChannels.bits);
    TEST_ASSERT_TRUE(hasSampleQuality(stale.sampleBatch.channel[0].quality,
                                      SampleQualityFlag::STALE));

    fake.injectConversion(0U, 0x00123457U);
    TEST_ASSERT_TRUE(driver.startAcquire(config.channels, 113U,
                                         DEADLINE_MS).inProgress());
    TEST_ASSERT_TRUE(pollToTerminal(driver).ok());
    const OperationResult fresh = takeResult(driver);
    TEST_ASSERT_EQUAL_HEX8(1U, fresh.sampleBatch.freshChannels.bits);
    TEST_ASSERT_EQUAL_HEX8(1U, fresh.sampleBatch.validChannels.bits);
    TEST_ASSERT_EQUAL_HEX32(0x00123457U,
                            fresh.sampleBatch.channel[0].rawCount28);
  }
}

void test_public_config_validation_is_pure_and_matches_bind_contract() {
  FakeLdc161xDevice fake;
  Config ldc1612 = makeConfig(fake, DeviceVariant::LDC1612);
  ldc1612.intbDisabled = false;
  ldc1612.intbAsserted = FakeLdc161xDevice::readIntb;
  ldc1612.intbUser = &fake;
  Config ldc1614 = makeConfig(fake, DeviceVariant::LDC1614, true);
  ldc1614.intbDisabled = false;
  ldc1614.intbAsserted = FakeLdc161xDevice::readIntb;
  ldc1614.intbUser = &fake;
  TEST_ASSERT_TRUE(LDC161x::LDC161x::validateConfig(ldc1612).ok());
  TEST_ASSERT_TRUE(LDC161x::LDC161x::validateConfig(ldc1614).ok());
  TEST_ASSERT_EQUAL_UINT16(0U, fake.transferCalls);
  TEST_ASSERT_EQUAL_UINT16(0U, fake.intbCalls);

  assertCode(Err::INVALID_CONFIG,
             LDC161x::LDC161x::validateConfig(Config{}));
  TEST_ASSERT_EQUAL_UINT16(0U, fake.transferCalls);
  TEST_ASSERT_EQUAL_UINT16(0U, fake.intbCalls);

  Config indexedFailure = ldc1612;
  indexedFailure.channel[1].finDivider = 0U;
  const Status indexed =
      LDC161x::LDC161x::validateConfig(indexedFailure);
  assertCode(Err::INVALID_CONFIG, indexed);
  TEST_ASSERT_EQUAL_INT32(1, indexed.detail);
  TEST_ASSERT_EQUAL_UINT16(0U, fake.transferCalls);
  TEST_ASSERT_EQUAL_UINT16(0U, fake.intbCalls);
}

void test_bind_is_zero_i2c_and_validates_complete_explicit_profile() {
  FakeLdc161xDevice fake;
  LDC161x::LDC161x driver;
  Config valid = makeConfig(fake);
  TEST_ASSERT_TRUE(driver.bind(valid).ok());
  TEST_ASSERT_EQUAL_UINT16(0, fake.transferCalls);
  TEST_ASSERT_TRUE(driver.isBound());
  TEST_ASSERT_EQUAL_UINT32(1, driver.configRevision());
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AppliedConfigState::UNKNOWN),
                          static_cast<uint8_t>(driver.appliedConfigState()));

  assertCode(Err::BUSY, driver.bind(valid));
  TEST_ASSERT_EQUAL_UINT16(0, fake.transferCalls);
  driver.end();
  TEST_ASSERT_FALSE(driver.isBound());
  TEST_ASSERT_EQUAL_UINT16(0, fake.transferCalls);

  Config cases[24] = {};
  for (Config& config : cases) {
    config = valid;
  }
  cases[0].i2cWrite = nullptr;
  cases[1].i2cWriteRead = nullptr;
  cases[2].i2cTimeoutMs = 0;
  cases[3].i2cAddress = I2cAddress::UNSPECIFIED;
  cases[4].variant = DeviceVariant::UNSPECIFIED;
  cases[5].channels = ChannelMask{};
  cases[6].channels = ChannelMask{0x80};
  cases[7].referenceClock.source = RefClkSrc::UNSPECIFIED;
  cases[8].referenceClock.frequencyHz = 0;
  cases[9].mode = OperatingMode::UNSPECIFIED;
  cases[10].deglitch = Deglitch::UNSPECIFIED;
  cases[11].channel[0].driveCurrentCode = 0xFF;
  cases[12].channel[0].rcount = 0x0004;
  cases[13].channel[0].finDivider = 0;
  cases[14].channel[0].frefDivider = 0;
  cases[15].channel[0].expectedSensorMinHz = 0;
  cases[16].channel[0].expectedSensorMaxHz =
      cases[16].channel[0].expectedSensorMinHz - 1U;
  cases[17].channel[0].expectedSensorMaxHz = 2000000U;
  cases[18].channel[0].expectedSensorMaxHz = 9000000U;
  cases[19].channels = channelBit(Channel::CH2);
  cases[20].mode = OperatingMode::MULTI_CHANNEL_SEQUENTIAL;
  cases[20].activeChannel = Channel::NONE;
  cases[20].rrSequence = RRSequence::UNSPECIFIED;
  cases[21].deglitch = static_cast<Deglitch>(2);
  cases[22].channel[0].frefDivider = 1;  // 43 MHz / 1 exceeds 35 MHz.
  // The complete physical register profile is required even when a physical
  // channel is not selected for conversion.
  cases[23].channel[1].finDivider = 0;

  for (uint8_t index = 0; index < 24U; ++index) {
    const Status publicValidation =
        LDC161x::LDC161x::validateConfig(cases[index]);
    TEST_ASSERT_EQUAL_UINT8_MESSAGE(
        static_cast<uint8_t>(Err::INVALID_CONFIG),
        static_cast<uint8_t>(publicValidation.code),
        "public invalid config case index");
    TEST_ASSERT_EQUAL_UINT16_MESSAGE(0, fake.transferCalls,
                                     "public validation touched I2C");
    LDC161x::LDC161x invalidDriver;
    const Status invalidStatus = invalidDriver.bind(cases[index]);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(publicValidation.code),
                            static_cast<uint8_t>(invalidStatus.code));
    TEST_ASSERT_EQUAL_INT32(publicValidation.detail, invalidStatus.detail);
    TEST_ASSERT_EQUAL_UINT8_MESSAGE(
        static_cast<uint8_t>(Err::INVALID_CONFIG),
        static_cast<uint8_t>(invalidStatus.code), "invalid config case index");
    TEST_ASSERT_FALSE(invalidDriver.isBound());
    TEST_ASSERT_EQUAL_UINT16_MESSAGE(0, fake.transferCalls,
                                     "bind validation touched I2C");
  }

  Config toleranceLimit = valid;
  toleranceLimit.referenceClock.frequencyHz = 35000000U;
  toleranceLimit.referenceClock.tolerancePpm = 1U;
  toleranceLimit.channel[0].frefDivider = 1;
  LDC161x::LDC161x toleranceLimitDriver;
  assertCode(Err::INVALID_CONFIG, toleranceLimitDriver.bind(toleranceLimit));

  Config internalRatio = valid;
  internalRatio.referenceClock = {RefClkSrc::INTERNAL, 43400000U, 0U};
  internalRatio.deglitch = Deglitch::BW_10MHZ;
  internalRatio.channel[0].finDivider = 2U;
  internalRatio.channel[0].expectedSensorMinHz = 8900000U;
  internalRatio.channel[0].expectedSensorMaxHz = 9000000U;
  assertCode(Err::INVALID_CONFIG,
             LDC161x::LDC161x::validateConfig(internalRatio));

  Config internalReferenceLimit = valid;
  internalReferenceLimit.referenceClock =
      {RefClkSrc::INTERNAL, 35000000U, 0U};
  internalReferenceLimit.channel[0].frefDivider = 1U;
  assertCode(Err::INVALID_CONFIG,
             LDC161x::LDC161x::validateConfig(internalReferenceLimit));

  Config internalOffset = valid;
  internalOffset.referenceClock = {RefClkSrc::INTERNAL, 35000000U, 0U};
  internalOffset.channel[0].finDivider = 1U;
  internalOffset.channel[0].frefDivider = 2U;
  internalOffset.channel[0].offset = 3744U;
  internalOffset.channel[0].expectedSensorMinHz = 1000000U;
  internalOffset.channel[0].expectedSensorMaxHz = 1000000U;
  internalOffset.deglitch = Deglitch::BW_10MHZ;
  assertCode(Err::INVALID_CONFIG,
             LDC161x::LDC161x::validateConfig(internalOffset));

  Config worstCaseRatio = valid;
  worstCaseRatio.deglitch = Deglitch::BW_10MHZ;
  worstCaseRatio.channel[0].expectedSensorMaxHz = 4375000U;
  LDC161x::LDC161x worstCaseRatioDriver;
  assertCode(Err::INVALID_CONFIG, worstCaseRatioDriver.bind(worstCaseRatio));

  Config deglitchEquality = valid;
  deglitchEquality.channel[0].expectedSensorMaxHz = 1000000U;
  LDC161x::LDC161x deglitchEqualityDriver;
  assertCode(Err::INVALID_CONFIG,
             deglitchEqualityDriver.bind(deglitchEquality));
  TEST_ASSERT_EQUAL_UINT16(0, fake.transferCalls);
}

void test_selected_channel_count_limits_apply_to_both_variants_and_modes() {
  const DeviceVariant variants[] = {DeviceVariant::LDC1612,
                                    DeviceVariant::LDC1614};
  for (DeviceVariant variant : variants) {
    const uint8_t count = variant == DeviceVariant::LDC1612 ? 2U : 4U;
    for (uint8_t multi = 0U; multi < 2U; ++multi) {
      for (uint8_t index = 0U; index < count; ++index) {
        FakeLdc161xDevice fake;
        Config config = makeConfig(fake, variant, multi != 0U);
        config.referenceClock = {RefClkSrc::EXTERNAL_CLOCK, 20000000U, 0U};
        if (multi == 0U) {
          config.activeChannel = static_cast<Channel>(index);
          config.channels = channelBit(config.activeChannel);
        }
        config.channel[index].rcount = 9U;
        config.channel[index].settleCount = 4U;
        TEST_ASSERT_TRUE(LDC161x::LDC161x::validateConfig(config).ok());

        for (uint16_t rcount = 5U; rcount < 9U; ++rcount) {
          config.channel[index].rcount = rcount;
          const Status invalid = LDC161x::LDC161x::validateConfig(config);
          assertCode(Err::INVALID_CONFIG, invalid);
          TEST_ASSERT_EQUAL_INT32(index, invalid.detail);
        }
        config.channel[index].rcount = 9U;
        for (uint16_t settle = 0U; settle < 4U; ++settle) {
          config.channel[index].settleCount = settle;
          const Status invalid = LDC161x::LDC161x::validateConfig(config);
          assertCode(Err::INVALID_CONFIG, invalid);
          TEST_ASSERT_EQUAL_INT32(index, invalid.detail);
        }
        config.channel[index].settleCount = 4U;
        if (multi == 0U) {
          // Unselected registers remain replayable without claiming that
          // their lower encodings are supported for active conversions.
          const uint8_t unused = static_cast<uint8_t>((index + 1U) % count);
          config.channel[unused].rcount = 5U;
          config.channel[unused].settleCount = 0U;
          TEST_ASSERT_TRUE(LDC161x::LDC161x::validateConfig(config).ok());
        }
        TEST_ASSERT_EQUAL_UINT16(0U, fake.transferCalls);
      }
    }
  }
}

void test_conversion_window_covers_slowest_divided_sensor_period() {
  FakeLdc161xDevice fake;
  const DeviceVariant variants[] = {DeviceVariant::LDC1612,
                                    DeviceVariant::LDC1614};
  for (DeviceVariant variant : variants) {
    for (uint8_t multi = 0U; multi < 2U; ++multi) {
      Config config = makeConfig(fake, variant, multi != 0U);
      config.referenceClock = {RefClkSrc::EXTERNAL_CLOCK, 14800000U, 0U};
      ChannelConfig& channel = config.channel[0];
      channel.rcount = 9U;  // 148 reference cycles including Eq. 7's +4.
      channel.finDivider = 4U;
      channel.frefDivider = 2U;
      channel.expectedSensorMinHz = 200000U;
      channel.expectedSensorMaxHz = 500000U;
      // Equality is one full period at 50 kHz divided sensor input.
      TEST_ASSERT_TRUE(LDC161x::LDC161x::validateConfig(config).ok());
      channel.expectedSensorMinHz = 199999U;
      const Status tooShort = LDC161x::LDC161x::validateConfig(config);
      assertCode(Err::INVALID_CONFIG, tooShort);
      TEST_ASSERT_EQUAL_INT32(0, tooShort.detail);
      channel.expectedSensorMinHz = 200000U;
      config.referenceClock.tolerancePpm = 1U;
      assertCode(Err::INVALID_CONFIG,
                 LDC161x::LDC161x::validateConfig(config));
      channel.rcount = 10U;
      TEST_ASSERT_TRUE(LDC161x::LDC161x::validateConfig(config).ok());
    }
  }

  Config slow = makeConfig(fake);
  slow.channel[0].expectedSensorMinHz = 1000U;
  slow.channel[0].expectedSensorMaxHz = 1000U;
  // Use the internal oscillator's guaranteed 55 MHz maximum, even when the
  // owner supplies its 35 MHz minimum as the nominal frequency.
  slow.referenceClock = {RefClkSrc::INTERNAL, 35000000U, 0U};
  slow.channel[0].rcount = 1718U;
  assertCode(Err::INVALID_CONFIG,
             LDC161x::LDC161x::validateConfig(slow));
  slow.channel[0].rcount = 1719U;
  TEST_ASSERT_TRUE(LDC161x::LDC161x::validateConfig(slow).ok());

  LDC161x::LDC161x driver;
  TEST_ASSERT_TRUE(driver.bind(slow).ok());
  const uint32_t revision = driver.configRevision();
  slow.channel[0].rcount = 1718U;
  assertCode(Err::INVALID_CONFIG, driver.updateDesiredConfig(slow));
  TEST_ASSERT_EQUAL_UINT32(revision, driver.configRevision());
  TEST_ASSERT_EQUAL_UINT16(1719U, driver.config().channel[0].rcount);
  FrameTiming timing{};
  timing.sequentialFrameUs = 123U;
  assertCode(Err::INVALID_CONFIG,
             LDC161x::LDC161x::estimateFrameTiming(slow, slow.channels, timing));
  TEST_ASSERT_EQUAL_UINT64(0U, timing.sequentialFrameUs);
  TEST_ASSERT_EQUAL_UINT16(0U, fake.transferCalls);
}

void test_initialize_exact_transfer_counts_and_zero_one_large_budgets() {
  const DeviceVariant variants[] = {DeviceVariant::LDC1612, DeviceVariant::LDC1614};
  for (DeviceVariant variant : variants) {
    FakeLdc161xDevice fake;
    LDC161x::LDC161x driver;
    Config config = makeConfig(fake, variant);
    TEST_ASSERT_TRUE(driver.bind(config).ok());
    TEST_ASSERT_TRUE(driver.startInitialize(10, DEADLINE_MS).inProgress());
    TEST_ASSERT_EQUAL_UINT8(initTransfers(variant), driver.jobProgress().maximumTransfers);

    TEST_ASSERT_TRUE(driver.poll(NOW_MS, 0).inProgress());
    TEST_ASSERT_EQUAL_UINT16(0, fake.transferCalls);
    while (driver.jobProgress().active) {
      const uint16_t before = fake.transferCalls;
      const Status status = driver.poll(NOW_MS, 1);
      TEST_ASSERT_LESS_OR_EQUAL_UINT16(1, fake.transferCalls - before);
      TEST_ASSERT_TRUE(status.ok() || status.inProgress());
    }
    TEST_ASSERT_EQUAL_UINT16(initTransfers(variant), fake.transferCalls);
    OperationResult result = takeResult(driver);
    assertOutcome(TerminalOutcome::SUCCESS, result);
    TEST_ASSERT_TRUE(hasEffect(result.effects, EffectFlag::PARTIAL_WRITE));
    TEST_ASSERT_TRUE(
        hasEffect(result.finalProgress.effects, EffectFlag::PARTIAL_WRITE));

    driver.end();
    fake.clearIo();
    TEST_ASSERT_TRUE(driver.bind(config).ok());
    TEST_ASSERT_TRUE(driver.startInitialize(11, DEADLINE_MS).inProgress());
    TEST_ASSERT_TRUE(driver.poll(NOW_MS, 255).ok());
    TEST_ASSERT_EQUAL_UINT16(initTransfers(variant), fake.transferCalls);
    TEST_ASSERT_FALSE(driver.jobProgress().active);
    (void)takeResult(driver);
  }
}

struct ExpectedWrite {
  uint8_t reg;
  uint16_t value;
};

struct ExpectedConfigurationRegister {
  uint8_t reg;
  uint16_t value;
  uint16_t mask;
};

void assertExpectedConfigurationRegisters(
    const Config& config, const FakeLdc161xDevice& fake,
    const ExpectedConfigurationRegister* expected, uint8_t count) {
  const uint16_t transfersBefore = fake.transferCalls;
  for (uint8_t index = 0U; index < count; ++index) {
    uint16_t value = 0xAAAAU;
    uint16_t mask = 0x5555U;
    TEST_ASSERT_TRUE(LDC161x::LDC161x::expectedConfigurationRegister(
                         config, expected[index].reg, value, mask)
                         .ok());
    TEST_ASSERT_EQUAL_HEX16(expected[index].value, value);
    TEST_ASSERT_EQUAL_HEX16(expected[index].mask, mask);
  }
  TEST_ASSERT_EQUAL_UINT16(transfersBefore, fake.transferCalls);
  TEST_ASSERT_EQUAL_UINT16(0U, fake.intbCalls);
}

void assertConfigWrites(const FakeLdc161xDevice& fake, uint8_t offset,
                        const ExpectedWrite* expected, uint8_t count) {
  for (uint8_t index = 0; index < count; ++index) {
    const FakeLdc161xDevice::Transfer& actual =
        fake.transferLog[static_cast<uint8_t>(offset + index)];
    TEST_ASSERT_EQUAL_UINT8(
        static_cast<uint8_t>(FakeLdc161xDevice::TransferKind::WRITE),
        static_cast<uint8_t>(actual.kind));
    TEST_ASSERT_EQUAL_HEX8(expected[index].reg, actual.reg);
    TEST_ASSERT_EQUAL_HEX16(expected[index].value, actual.value);
  }
}

void test_expected_configuration_register_maps_every_variant_register_and_mask() {
  static constexpr uint16_t CLOCK_MASK = 0xFFFFU;
  static constexpr uint16_t ERROR_MASK = 0xFFFFU;
  static constexpr uint16_t CONFIG_MASK = 0xDFFFU;
  static constexpr uint16_t MUX_MASK = 0xFFFFU;
  static constexpr uint16_t DRIVE_MASK = 0xF83FU;
  TEST_ASSERT_EQUAL_HEX16(0xF8FDU, cmd::MASK_ERRCFG_ALLOWED);
  TEST_ASSERT_EQUAL_HEX16(0xF800U, cmd::MASK_IDRIVE);

  static constexpr ExpectedConfigurationRegister LDC1612_REGISTERS[] = {
      {cmd::REG_RCOUNT0, 0x0080U, 0xFFFFU},
      {cmd::REG_SETTLECOUNT0, 0x0004U, 0xFFFFU},
      {cmd::REG_CLOCK_DIVIDERS0, 0x1002U, CLOCK_MASK},
      {cmd::REG_OFFSET0, 0x0000U, 0xFFFFU},
      {cmd::REG_DRIVE_CURRENT0, 0x8000U, DRIVE_MASK},
      {cmd::REG_RCOUNT1, 0x0080U, 0xFFFFU},
      {cmd::REG_SETTLECOUNT1, 0x0004U, 0xFFFFU},
      {cmd::REG_CLOCK_DIVIDERS1, 0x1002U, CLOCK_MASK},
      {cmd::REG_OFFSET1, 0x0000U, 0xFFFFU},
      {cmd::REG_DRIVE_CURRENT1, 0x8000U, DRIVE_MASK},
      {cmd::REG_ERROR_CONFIG, 0xF8FDU, ERROR_MASK},
      {cmd::REG_MUX_CONFIG, 0x0209U, MUX_MASK},
      {cmd::REG_CONFIG, 0x3C81U, CONFIG_MASK},
  };

  FakeLdc161xDevice ldc1612Fake;
  const Config ldc1612 = makeConfig(ldc1612Fake, DeviceVariant::LDC1612);
  Config observableCallbacks = ldc1612;
  observableCallbacks.intbDisabled = false;
  observableCallbacks.intbAsserted = FakeLdc161xDevice::readIntb;
  observableCallbacks.intbUser = &ldc1612Fake;
  uint16_t observableValue = 0U;
  uint16_t observableMask = 0U;
  TEST_ASSERT_TRUE(LDC161x::LDC161x::expectedConfigurationRegister(
                       observableCallbacks, cmd::REG_CONFIG, observableValue,
                       observableMask)
                       .ok());
  TEST_ASSERT_EQUAL_UINT16(0U, ldc1612Fake.transferCalls);
  TEST_ASSERT_EQUAL_UINT16(0U, ldc1612Fake.intbCalls);
  assertExpectedConfigurationRegisters(
      ldc1612, ldc1612Fake, LDC1612_REGISTERS,
      static_cast<uint8_t>(sizeof(LDC1612_REGISTERS) /
                           sizeof(LDC1612_REGISTERS[0])));
  LDC161x::LDC161x ldc1612Driver;
  initialize(ldc1612Driver, ldc1612Fake, ldc1612, 12010U);
  for (const ExpectedConfigurationRegister& expected : LDC1612_REGISTERS) {
    TEST_ASSERT_EQUAL_HEX16(
        static_cast<uint16_t>(expected.value & expected.mask),
        static_cast<uint16_t>(ldc1612Fake.reg[expected.reg] & expected.mask));
  }
  TEST_ASSERT_TRUE(runWake(ldc1612Driver).ok());
  TEST_ASSERT_EQUAL_HEX16(
      static_cast<uint16_t>(0x3C81U & CONFIG_MASK),
      static_cast<uint16_t>(ldc1612Fake.reg[cmd::REG_CONFIG] & CONFIG_MASK));

  static constexpr ExpectedConfigurationRegister LDC1614_REGISTERS[] = {
      {cmd::REG_RCOUNT0, 0x0100U, 0xFFFFU},
      {cmd::REG_SETTLECOUNT0, 0x0020U, 0xFFFFU},
      {cmd::REG_CLOCK_DIVIDERS0, 0x1008U, CLOCK_MASK},
      {cmd::REG_OFFSET0, 0x0001U, 0xFFFFU},
      {cmd::REG_DRIVE_CURRENT0, 0x5000U, DRIVE_MASK},
      {cmd::REG_RCOUNT1, 0x0101U, 0xFFFFU},
      {cmd::REG_SETTLECOUNT1, 0x0021U, 0xFFFFU},
      {cmd::REG_CLOCK_DIVIDERS1, 0x2009U, CLOCK_MASK},
      {cmd::REG_OFFSET1, 0x0002U, 0xFFFFU},
      {cmd::REG_DRIVE_CURRENT1, 0x5800U, DRIVE_MASK},
      {cmd::REG_RCOUNT2, 0x0102U, 0xFFFFU},
      {cmd::REG_SETTLECOUNT2, 0x0022U, 0xFFFFU},
      {cmd::REG_CLOCK_DIVIDERS2, 0x300AU, CLOCK_MASK},
      {cmd::REG_OFFSET2, 0x0003U, 0xFFFFU},
      {cmd::REG_DRIVE_CURRENT2, 0x6000U, DRIVE_MASK},
      {cmd::REG_RCOUNT3, 0x0103U, 0xFFFFU},
      {cmd::REG_SETTLECOUNT3, 0x0023U, 0xFFFFU},
      {cmd::REG_CLOCK_DIVIDERS3, 0x400BU, CLOCK_MASK},
      {cmd::REG_OFFSET3, 0x0004U, 0xFFFFU},
      {cmd::REG_DRIVE_CURRENT3, 0x6800U, DRIVE_MASK},
      {cmd::REG_ERROR_CONFIG, 0xF8FDU, ERROR_MASK},
      {cmd::REG_MUX_CONFIG, 0xC20FU, MUX_MASK},
      {cmd::REG_CONFIG, 0x2281U, CONFIG_MASK},
  };

  FakeLdc161xDevice ldc1614Fake;
  Config ldc1614 = makeConfig(ldc1614Fake, DeviceVariant::LDC1614, true);
  ldc1614.referenceClock = {RefClkSrc::EXTERNAL_CLOCK, 20000000U, 0U};
  ldc1614.deglitch = Deglitch::BW_33MHZ;
  ldc1614.sensorActivation = SensorActivation::FULL_CURRENT;
  ldc1614.rpOverrideEnabled = false;
  ldc1614.autoAmplitudeCorrectionEnabled = true;
  for (uint8_t channel = 0U; channel < 4U; ++channel) {
    ldc1614.channel[channel].rcount =
        static_cast<uint16_t>(0x0100U + channel);
    ldc1614.channel[channel].settleCount =
        static_cast<uint16_t>(0x0020U + channel);
    ldc1614.channel[channel].finDivider =
        static_cast<uint8_t>(channel + 1U);
    ldc1614.channel[channel].frefDivider =
        static_cast<uint16_t>(8U + channel);
    ldc1614.channel[channel].offset = static_cast<uint16_t>(channel + 1U);
    ldc1614.channel[channel].driveCurrentCode =
        DriveCurrentCode{static_cast<uint8_t>(10U + channel)};
    ldc1614.channel[channel].expectedSensorMinHz = 100000U;
    ldc1614.channel[channel].expectedSensorMaxHz = 300000U;
  }
  assertExpectedConfigurationRegisters(
      ldc1614, ldc1614Fake, LDC1614_REGISTERS,
      static_cast<uint8_t>(sizeof(LDC1614_REGISTERS) /
                           sizeof(LDC1614_REGISTERS[0])));
  LDC161x::LDC161x ldc1614Driver;
  initialize(ldc1614Driver, ldc1614Fake, ldc1614, 12011U);
  for (const ExpectedConfigurationRegister& expected : LDC1614_REGISTERS) {
    TEST_ASSERT_EQUAL_HEX16(
        static_cast<uint16_t>(expected.value & expected.mask),
        static_cast<uint16_t>(ldc1614Fake.reg[expected.reg] & expected.mask));
  }

  TEST_ASSERT_EQUAL_HEX16(0U,
                          static_cast<uint16_t>(CONFIG_MASK &
                                                cmd::MASK_CFG_SLEEP_MODE_EN));
  TEST_ASSERT_EQUAL_HEX16(cmd::MASK_CFG_RESERVED_LOW,
                          static_cast<uint16_t>(CONFIG_MASK &
                                                cmd::MASK_CFG_RESERVED_LOW));
  TEST_ASSERT_EQUAL_HEX16(0x0100U,
                          static_cast<uint16_t>(CONFIG_MASK & 0x0100U));
  TEST_ASSERT_EQUAL_HEX16(cmd::MASK_MUX_RESERVED,
                          static_cast<uint16_t>(MUX_MASK &
                                                cmd::MASK_MUX_RESERVED));
  TEST_ASSERT_EQUAL_HEX16(0x0C00U,
                          static_cast<uint16_t>(CLOCK_MASK & 0x0C00U));
  TEST_ASSERT_EQUAL_HEX16(0U,
                          static_cast<uint16_t>(DRIVE_MASK &
                                                cmd::MASK_INIT_IDRIVE));
  TEST_ASSERT_EQUAL_HEX16(0x003FU,
                          static_cast<uint16_t>(DRIVE_MASK & 0x003FU));
}

void test_expected_configuration_register_rejects_nonprofile_and_variant_registers() {
  FakeLdc161xDevice fake;
  const Config config = makeConfig(fake, DeviceVariant::LDC1612);
  const uint8_t ldc1614Only[] = {
      cmd::REG_RCOUNT2,         cmd::REG_RCOUNT3,
      cmd::REG_OFFSET2,         cmd::REG_OFFSET3,
      cmd::REG_SETTLECOUNT2,    cmd::REG_SETTLECOUNT3,
      cmd::REG_CLOCK_DIVIDERS2, cmd::REG_CLOCK_DIVIDERS3,
      cmd::REG_DRIVE_CURRENT2,  cmd::REG_DRIVE_CURRENT3,
  };
  const uint8_t nonprofile[] = {
      cmd::REG_DATA0_MSB, cmd::REG_STATUS, cmd::REG_RESET_DEV,
      cmd::REG_MANUFACTURER_ID, cmd::REG_DEVICE_ID, 0x1DU, 0xFFU,
  };

  for (uint8_t reg : ldc1614Only) {
    uint16_t value = 0xAAAAU;
    uint16_t mask = 0x5555U;
    const Status status = LDC161x::LDC161x::expectedConfigurationRegister(
        config, reg, value, mask);
    assertCode(Err::INVALID_PARAM, status);
    TEST_ASSERT_EQUAL_INT32(reg, status.detail);
    TEST_ASSERT_EQUAL_HEX16(0U, value);
    TEST_ASSERT_EQUAL_HEX16(0U, mask);
  }
  for (uint8_t reg : nonprofile) {
    uint16_t value = 0xAAAAU;
    uint16_t mask = 0x5555U;
    const Status status = LDC161x::LDC161x::expectedConfigurationRegister(
        config, reg, value, mask);
    assertCode(Err::INVALID_PARAM, status);
    TEST_ASSERT_EQUAL_INT32(reg, status.detail);
    TEST_ASSERT_EQUAL_HEX16(0U, value);
    TEST_ASSERT_EQUAL_HEX16(0U, mask);
  }

  uint16_t value = 0xAAAAU;
  uint16_t mask = 0x5555U;
  const Status invalidConfig =
      LDC161x::LDC161x::expectedConfigurationRegister(
          Config{}, cmd::REG_CONFIG, value, mask);
  assertCode(Err::INVALID_CONFIG, invalidConfig);
  TEST_ASSERT_EQUAL_HEX16(0U, value);
  TEST_ASSERT_EQUAL_HEX16(0U, mask);
  TEST_ASSERT_EQUAL_UINT16(0U, fake.transferCalls);
}

void test_exact_register_replay_for_both_variants_and_all_replay_jobs() {
  static constexpr ExpectedWrite LDC1612_WRITES[] = {
      {cmd::REG_CONFIG, 0x3C81},
      {cmd::REG_RCOUNT0, 0x0080}, {cmd::REG_SETTLECOUNT0, 0x0004},
      {cmd::REG_CLOCK_DIVIDERS0, 0x1002}, {cmd::REG_OFFSET0, 0x0000},
      {cmd::REG_DRIVE_CURRENT0, 0x8000},
      {cmd::REG_RCOUNT1, 0x0080}, {cmd::REG_SETTLECOUNT1, 0x0004},
      {cmd::REG_CLOCK_DIVIDERS1, 0x1002}, {cmd::REG_OFFSET1, 0x0000},
      {cmd::REG_DRIVE_CURRENT1, 0x8000},
      {cmd::REG_ERROR_CONFIG, 0xF8FD}, {cmd::REG_MUX_CONFIG, 0x0209},
  };
  {
    FakeLdc161xDevice fake;
    LDC161x::LDC161x driver;
    Config config = makeConfig(fake, DeviceVariant::LDC1612);
    TEST_ASSERT_TRUE(driver.bind(config).ok());
    TEST_ASSERT_TRUE(driver.startInitialize(12001, DEADLINE_MS).inProgress());
    TEST_ASSERT_TRUE(pollToTerminal(driver).ok());
    (void)takeResult(driver);
    TEST_ASSERT_EQUAL_UINT8(
        static_cast<uint8_t>(FakeLdc161xDevice::TransferKind::READ),
        static_cast<uint8_t>(fake.transferLog[0].kind));
    TEST_ASSERT_EQUAL_HEX8(cmd::REG_MANUFACTURER_ID,
                           fake.transferLog[0].reg);
    TEST_ASSERT_EQUAL_HEX16(cmd::MANUFACTURER_ID_VALUE,
                            fake.transferLog[0].value);
    TEST_ASSERT_EQUAL_HEX8(cmd::REG_DEVICE_ID, fake.transferLog[1].reg);
    TEST_ASSERT_EQUAL_HEX16(cmd::DEVICE_ID_VALUE, fake.transferLog[1].value);
    assertConfigWrites(fake, 2U, LDC1612_WRITES, 13U);
  }

  static constexpr ExpectedWrite LDC1614_WRITES[] = {
      {cmd::REG_CONFIG, 0x2281},
      {cmd::REG_RCOUNT0, 0x0100}, {cmd::REG_SETTLECOUNT0, 0x0020},
      {cmd::REG_CLOCK_DIVIDERS0, 0x1008}, {cmd::REG_OFFSET0, 0x0001},
      {cmd::REG_DRIVE_CURRENT0, 0x5000},
      {cmd::REG_RCOUNT1, 0x0101}, {cmd::REG_SETTLECOUNT1, 0x0021},
      {cmd::REG_CLOCK_DIVIDERS1, 0x2009}, {cmd::REG_OFFSET1, 0x0002},
      {cmd::REG_DRIVE_CURRENT1, 0x5800},
      {cmd::REG_RCOUNT2, 0x0102}, {cmd::REG_SETTLECOUNT2, 0x0022},
      {cmd::REG_CLOCK_DIVIDERS2, 0x300A}, {cmd::REG_OFFSET2, 0x0003},
      {cmd::REG_DRIVE_CURRENT2, 0x6000},
      {cmd::REG_RCOUNT3, 0x0103}, {cmd::REG_SETTLECOUNT3, 0x0023},
      {cmd::REG_CLOCK_DIVIDERS3, 0x400B}, {cmd::REG_OFFSET3, 0x0004},
      {cmd::REG_DRIVE_CURRENT3, 0x6800},
      {cmd::REG_ERROR_CONFIG, 0xF8FD}, {cmd::REG_MUX_CONFIG, 0xC20F},
  };
  FakeLdc161xDevice fake;
  LDC161x::LDC161x driver;
  Config config = makeConfig(fake, DeviceVariant::LDC1614, true);
  config.referenceClock = {RefClkSrc::EXTERNAL_CLOCK, 20000000U, 0U};
  config.deglitch = Deglitch::BW_33MHZ;
  config.sensorActivation = SensorActivation::FULL_CURRENT;
  config.rpOverrideEnabled = false;
  config.autoAmplitudeCorrectionEnabled = true;
  for (uint8_t channel = 0; channel < 4U; ++channel) {
    config.channel[channel].rcount = static_cast<uint16_t>(0x0100U + channel);
    config.channel[channel].settleCount = static_cast<uint16_t>(0x0020U + channel);
    config.channel[channel].finDivider = static_cast<uint8_t>(channel + 1U);
    config.channel[channel].frefDivider = static_cast<uint16_t>(8U + channel);
    config.channel[channel].offset = static_cast<uint16_t>(channel + 1U);
    config.channel[channel].driveCurrentCode =
        DriveCurrentCode{static_cast<uint8_t>(10U + channel)};
    config.channel[channel].expectedSensorMinHz = 100000U;
    config.channel[channel].expectedSensorMaxHz = 300000U;
  }
  TEST_ASSERT_TRUE(driver.bind(config).ok());
  TEST_ASSERT_TRUE(driver.startInitialize(12002, DEADLINE_MS).inProgress());
  TEST_ASSERT_TRUE(pollToTerminal(driver).ok());
  (void)takeResult(driver);
  assertConfigWrites(fake, 2U, LDC1614_WRITES, 23U);

  fake.clearIo();
  TEST_ASSERT_TRUE(driver.startApplyConfig(12003, DEADLINE_MS).inProgress());
  TEST_ASSERT_TRUE(pollToTerminal(driver).ok());
  (void)takeResult(driver);
  assertConfigWrites(fake, 0U, LDC1614_WRITES, 23U);

  fake.clearIo();
  TEST_ASSERT_TRUE(driver.startResetAndReapply(12004, DEADLINE_MS).inProgress());
  TEST_ASSERT_TRUE(pollToTerminal(driver).ok());
  (void)takeResult(driver);
  const ExpectedWrite reset = {cmd::REG_RESET_DEV, cmd::MASK_RESET_DEV};
  assertConfigWrites(fake, 0U, &reset, 1U);
  TEST_ASSERT_EQUAL_HEX8(cmd::REG_MANUFACTURER_ID, fake.transferLog[1].reg);
  TEST_ASSERT_EQUAL_HEX8(cmd::REG_DEVICE_ID, fake.transferLog[2].reg);
  assertConfigWrites(fake, 3U, LDC1614_WRITES, 23U);
}

void test_large_poll_budget_uses_actual_remaining_transfer_count() {
  const DeviceVariant variants[] = {DeviceVariant::LDC1612,
                                    DeviceVariant::LDC1614};
  for (DeviceVariant variant : variants) {
    FakeLdc161xDevice fake;
    LDC161x::LDC161x driver;
    Config config = makeConfig(fake, variant);
    config.i2cTimeoutMs = 20U;
    TEST_ASSERT_TRUE(driver.bind(config).ok());
    TEST_ASSERT_TRUE(driver.startInitialize(12100U + initTransfers(variant),
                                            2000U).inProgress());
    TEST_ASSERT_TRUE(driver.poll(100U, 255U).ok());
    TEST_ASSERT_EQUAL_UINT16(initTransfers(variant), fake.transferCalls);
    for (uint8_t index = 0; index < initTransfers(variant); ++index) {
      TEST_ASSERT_EQUAL_UINT32(20U, fake.transferLog[index].timeoutMs);
    }
    (void)takeResult(driver);
  }

  FakeLdc161xDevice fake;
  LDC161x::LDC161x driver;
  Config config = makeConfig(fake);
  config.i2cTimeoutMs = 20U;
  TEST_ASSERT_TRUE(driver.bind(config).ok());
  TEST_ASSERT_TRUE(driver.startInitialize(12199, 2000U).inProgress());
  TEST_ASSERT_TRUE(driver.poll(100U, 14U).inProgress());
  TEST_ASSERT_TRUE(driver.poll(100U, 255U).ok());
  TEST_ASSERT_EQUAL_UINT32(20U, fake.transferLog[14].timeoutMs);
  (void)takeResult(driver);
}

void test_initialize_fails_once_at_every_transfer_with_full_provenance() {
  const DeviceVariant variants[] = {DeviceVariant::LDC1612, DeviceVariant::LDC1614};
  for (DeviceVariant variant : variants) {
    const uint8_t maximum = initTransfers(variant);
    for (uint8_t failed = 1; failed <= maximum; ++failed) {
      FakeLdc161xDevice fake;
      LDC161x::LDC161x driver;
      Config config = makeConfig(fake, variant);
      TEST_ASSERT_TRUE(driver.bind(config).ok());
      fake.failOnTransfer(failed, failed <= 2U ? FORCED_READ : FORCED_WRITE);
      TEST_ASSERT_TRUE(driver.startInitialize(1000U + failed, DEADLINE_MS).inProgress());
      const Status status = pollToTerminal(driver);
      assertCode(failed <= 2U ? FORCED_READ.code : FORCED_WRITE.code, status);
      TEST_ASSERT_EQUAL_UINT16_MESSAGE(failed, fake.transferCalls,
                                       "initialize retried or ran past failure");

      OperationResult result = takeResult(driver);
      assertOutcome(TerminalOutcome::FAILED, result);
      assertKind(JobKind::INITIALIZE, result);
      TEST_ASSERT_FALSE(result.finalProgress.active);
      TEST_ASSERT_EQUAL_UINT64(result.operationId,
                               result.finalProgress.operationId);
      TEST_ASSERT_EQUAL_UINT8(failed,
                              result.finalProgress.completedTransfers);
      const ExpectedStage failedStage = initializeStage(variant, failed);
      assertStage(failedStage, result.finalProgress);
      TEST_ASSERT_EQUAL_INT32(failed <= 2U ? FORCED_READ.detail : FORCED_WRITE.detail,
                              result.status.detail);
      if (failed <= 2U) {
        assertFaultStage(failedStage, result.configFault);
        TEST_ASSERT_EQUAL_INT32(FORCED_READ.detail,
                                result.configFault.cause.detail);
        TEST_ASSERT_EQUAL_UINT8(
            static_cast<uint8_t>(AppliedConfigState::UNKNOWN),
            static_cast<uint8_t>(driver.appliedConfigState()));
      } else {
        assertFaultStage(failedStage, result.configFault);
        TEST_ASSERT_TRUE(hasEffect(result.effects, EffectFlag::INDETERMINATE_WRITE));
        TEST_ASSERT_EQUAL_INT32(FORCED_WRITE.detail, result.configFault.cause.detail);
        TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AppliedConfigState::DIRTY),
                                static_cast<uint8_t>(driver.appliedConfigState()));
      }
    }
  }

  const uint8_t identityRegs[] = {cmd::REG_MANUFACTURER_ID, cmd::REG_DEVICE_ID};
  const uint16_t expectedCalls[] = {1, 2};
  for (uint8_t index = 0; index < 2U; ++index) {
    FakeLdc161xDevice fake;
    fake.reg[identityRegs[index]] ^= 0x0001U;
    LDC161x::LDC161x driver;
    TEST_ASSERT_TRUE(driver.bind(makeConfig(fake)).ok());
    TEST_ASSERT_TRUE(driver.startInitialize(1900U + index, DEADLINE_MS).inProgress());
    assertCode(Err::DEVICE_NOT_FOUND, pollToTerminal(driver));
    TEST_ASSERT_EQUAL_UINT16(expectedCalls[index], fake.transferCalls);
    OperationResult result = takeResult(driver);
    assertOutcome(TerminalOutcome::FAILED, result);
    TEST_ASSERT_TRUE(result.configFault.valid);
    TEST_ASSERT_EQUAL_HEX8(identityRegs[index],
                           result.configFault.registerAddress);
    TEST_ASSERT_EQUAL_UINT8(
        static_cast<uint8_t>(index == 0U ? JobPhase::VERIFY_MANUFACTURER
                                         : JobPhase::VERIFY_DEVICE),
        static_cast<uint8_t>(result.configFault.phase));
    TEST_ASSERT_EQUAL_UINT32(driver.configRevision(), result.configRevision);
  }

  FakeLdc161xDevice replaced;
  LDC161x::LDC161x repeated;
  Config repeatedConfig = makeConfig(replaced);
  initializeAndWake(repeated, replaced, repeatedConfig);
  replaced.clearIo();
  replaced.reg[cmd::REG_DEVICE_ID] ^= 1U;
  TEST_ASSERT_TRUE(repeated.startInitialize(1950, DEADLINE_MS).inProgress());
  assertCode(Err::DEVICE_NOT_FOUND, pollToTerminal(repeated));
  OperationResult mismatch = takeResult(repeated);
  TEST_ASSERT_TRUE(mismatch.configFault.valid);
  TEST_ASSERT_EQUAL_HEX8(cmd::REG_DEVICE_ID,
                         mismatch.configFault.registerAddress);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AppliedConfigState::UNKNOWN),
                          static_cast<uint8_t>(repeated.appliedConfigState()));
  assertCode(Err::CONFIG_DIRTY,
             repeated.startAcquire(channelBit(Channel::CH0), 1951,
                                   DEADLINE_MS));

  for (uint8_t failed = 1U; failed <= 2U; ++failed) {
    FakeLdc161xDevice unavailable;
    LDC161x::LDC161x driver;
    Config config = makeConfig(unavailable);
    initializeAndWake(driver, unavailable, config);
    unavailable.clearIo();
    unavailable.failOnTransfer(failed, FORCED_READ);
    TEST_ASSERT_TRUE(
        driver.startInitialize(1960U + failed, DEADLINE_MS).inProgress());
    assertCode(FORCED_READ.code, pollToTerminal(driver));
    const OperationResult failure = takeResult(driver);
    assertFaultStage(initializeStage(DeviceVariant::LDC1612, failed),
                     failure.configFault);
    TEST_ASSERT_EQUAL_INT32(FORCED_READ.detail,
                            failure.configFault.cause.detail);
    TEST_ASSERT_EQUAL_UINT8(
        static_cast<uint8_t>(AppliedConfigState::UNKNOWN),
        static_cast<uint8_t>(driver.appliedConfigState()));
    assertCode(Err::CONFIG_DIRTY,
               driver.startAcquire(channelBit(Channel::CH0), 1970U + failed,
                                   DEADLINE_MS));
  }
}

void test_initialize_cancel_is_bus_silent_at_every_phase() {
  const uint8_t maximum = initTransfers(DeviceVariant::LDC1614);
  for (uint8_t completed = 0; completed < maximum; ++completed) {
    FakeLdc161xDevice fake;
    LDC161x::LDC161x driver;
    Config config = makeConfig(fake, DeviceVariant::LDC1614);
    TEST_ASSERT_TRUE(driver.bind(config).ok());
    TEST_ASSERT_TRUE(driver.startInitialize(2000U + completed, DEADLINE_MS).inProgress());
    for (uint8_t step = 0; step < completed; ++step) {
      TEST_ASSERT_TRUE(driver.poll(NOW_MS, 1).inProgress());
    }
    const uint16_t before = fake.transferCalls;
    TEST_ASSERT_TRUE(driver.cancelJob().ok());
    TEST_ASSERT_EQUAL_UINT16_MESSAGE(before, fake.transferCalls, "cancel touched I2C");
    TEST_ASSERT_FALSE(driver.jobProgress().active);
    OperationResult result = takeResult(driver);
    assertOutcome(TerminalOutcome::CANCELLED, result);
    assertCode(Err::CANCELLED, result.status);
    TEST_ASSERT_FALSE(result.hasSampleBatch);
    if (completed > 2U) {
      TEST_ASSERT_TRUE(hasEffect(result.effects, EffectFlag::PARTIAL_WRITE));
      assertFaultStage(configStage(DeviceVariant::LDC1614,
                                   static_cast<uint8_t>(completed - 2U)),
                       result.configFault);
      TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AppliedConfigState::DIRTY),
                              static_cast<uint8_t>(driver.appliedConfigState()));
    }
  }
}

void test_deadline_timeout_is_bus_silent_wrap_safe_and_caps_callback_timeout() {
  {
    FakeLdc161xDevice fake;
    LDC161x::LDC161x driver;
    TEST_ASSERT_TRUE(driver.bind(makeConfig(fake)).ok());
    TEST_ASSERT_TRUE(driver.startInitialize(3001, 500).inProgress());
    assertCode(Err::TIMEOUT, driver.poll(500, 0));
    TEST_ASSERT_EQUAL_UINT16(0, fake.transferCalls);
    OperationResult result = takeResult(driver);
    assertOutcome(TerminalOutcome::TIMED_OUT, result);
  }
  {
    FakeLdc161xDevice fake;
    LDC161x::LDC161x driver;
    Config config = makeConfig(fake);
    config.i2cTimeoutMs = 50;
    TEST_ASSERT_TRUE(driver.bind(config).ok());
    const uint64_t wrapBoundary = static_cast<uint64_t>(UINT32_MAX) + 2ULL;
    TEST_ASSERT_TRUE(driver.startInitialize(3002, wrapBoundary).inProgress());
    TEST_ASSERT_TRUE(driver.poll(wrapBoundary - 3ULL, 1).inProgress());
    TEST_ASSERT_EQUAL_UINT32(3, fake.transferLog[0].timeoutMs);
    const uint16_t before = fake.transferCalls;
    assertCode(Err::TIMEOUT, driver.poll(wrapBoundary, 255));
    TEST_ASSERT_EQUAL_UINT16(before, fake.transferCalls);
    assertOutcome(TerminalOutcome::TIMED_OUT, takeResult(driver));
  }
  {
    FakeLdc161xDevice fake;
    LDC161x::LDC161x driver;
    TEST_ASSERT_TRUE(driver.bind(makeConfig(fake)).ok());
    const uint64_t deadline = std::numeric_limits<uint64_t>::max();
    TEST_ASSERT_TRUE(driver.startInitialize(3003, deadline).inProgress());
    TEST_ASSERT_TRUE(driver.poll(deadline - 1ULL, 1).inProgress());
    TEST_ASSERT_EQUAL_UINT32(1, fake.transferLog[0].timeoutMs);
  }
  {
    FakeLdc161xDevice fake;
    LDC161x::LDC161x driver;
    Config config = makeConfig(fake);
    config.i2cTimeoutMs = 50;
    TEST_ASSERT_TRUE(driver.bind(config).ok());
    const uint64_t nowBeforeWrap =
        std::numeric_limits<uint64_t>::max() - 5ULL;
    const uint64_t deadlineAfterWrap = 4ULL;
    TEST_ASSERT_TRUE(
        driver.startInitialize(3005, deadlineAfterWrap).inProgress());
    TEST_ASSERT_TRUE(driver.poll(nowBeforeWrap, 1).inProgress());
    TEST_ASSERT_EQUAL_UINT32(10, fake.transferLog[0].timeoutMs);
    const uint16_t before = fake.transferCalls;
    assertCode(Err::TIMEOUT, driver.poll(deadlineAfterWrap, 1));
    TEST_ASSERT_EQUAL_UINT16(before, fake.transferCalls);
    assertOutcome(TerminalOutcome::TIMED_OUT, takeResult(driver));
  }
  {
    FakeLdc161xDevice fake;
    LDC161x::LDC161x driver;
    Config config = makeConfig(fake);
    config.i2cTimeoutMs = 50;
    TEST_ASSERT_TRUE(driver.bind(config).ok());
    const uint64_t nowBeforeWrap =
        std::numeric_limits<uint64_t>::max() - 5ULL;
    TEST_ASSERT_TRUE(driver.startInitialize(3006, 0).inProgress());
    TEST_ASSERT_TRUE(driver.poll(nowBeforeWrap, 1).inProgress());
    TEST_ASSERT_EQUAL_UINT32(6, fake.transferLog[0].timeoutMs);
    const uint16_t before = fake.transferCalls;
    assertCode(Err::TIMEOUT, driver.poll(0, 1));
    TEST_ASSERT_EQUAL_UINT16(before, fake.transferCalls);
    assertOutcome(TerminalOutcome::TIMED_OUT, takeResult(driver));
  }
  {
    FakeLdc161xDevice fake;
    LDC161x::LDC161x driver;
    Config config = makeConfig(fake);
    config.i2cTimeoutMs = 50;
    TEST_ASSERT_TRUE(driver.bind(config).ok());
    TEST_ASSERT_TRUE(driver.startInitialize(3004, 105).inProgress());
    TEST_ASSERT_TRUE(driver.poll(100, 5).inProgress());
    TEST_ASSERT_EQUAL_UINT16(5, fake.transferCalls);
    for (uint8_t index = 0; index < 5U; ++index) {
      TEST_ASSERT_EQUAL_UINT32(1, fake.transferLog[index].timeoutMs);
    }
  }
}

void test_deadline_expiry_is_silent_at_every_multistep_operation_phase() {
  for (uint8_t completed = 0; completed < initTransfers(DeviceVariant::LDC1614);
       ++completed) {
    FakeLdc161xDevice fake;
    LDC161x::LDC161x driver;
    TEST_ASSERT_TRUE(driver.bind(makeConfig(fake, DeviceVariant::LDC1614)).ok());
    TEST_ASSERT_TRUE(driver.startInitialize(3100U + completed, 200).inProgress());
    for (uint8_t step = 0; step < completed; ++step) {
      TEST_ASSERT_TRUE(driver.poll(100, 1).inProgress());
    }
    const uint16_t before = fake.transferCalls;
    assertCode(Err::TIMEOUT, driver.poll(200, 0));
    TEST_ASSERT_EQUAL_UINT16(before, fake.transferCalls);
    OperationResult result = takeResult(driver);
    assertOutcome(TerminalOutcome::TIMED_OUT, result);
    TEST_ASSERT_FALSE(result.hasSampleBatch);
    assertStage(initializeStage(DeviceVariant::LDC1614,
                                static_cast<uint8_t>(completed + 1U)),
                result.finalProgress);
    if (completed > 2U) {
      assertFaultStage(configStage(DeviceVariant::LDC1614,
                                   static_cast<uint8_t>(completed - 2U)),
                       result.configFault);
      TEST_ASSERT_TRUE(hasEffect(result.effects, EffectFlag::PARTIAL_WRITE));
      TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AppliedConfigState::DIRTY),
                              static_cast<uint8_t>(driver.appliedConfigState()));
    } else {
      TEST_ASSERT_FALSE(result.configFault.valid);
    }
  }

  for (uint8_t completed = 0; completed < applyTransfers(DeviceVariant::LDC1614);
       ++completed) {
    FakeLdc161xDevice fake;
    LDC161x::LDC161x driver;
    Config config = makeConfig(fake, DeviceVariant::LDC1614);
    initialize(driver, fake, config);
    fake.clearIo();
    TEST_ASSERT_TRUE(driver.startApplyConfig(3200U + completed, 200).inProgress());
    for (uint8_t step = 0; step < completed; ++step) {
      TEST_ASSERT_TRUE(driver.poll(100, 1).inProgress());
    }
    const uint16_t before = fake.transferCalls;
    assertCode(Err::TIMEOUT, driver.poll(200, 0));
    TEST_ASSERT_EQUAL_UINT16(before, fake.transferCalls);
    OperationResult result = takeResult(driver);
    assertOutcome(TerminalOutcome::TIMED_OUT, result);
    assertStage(configStage(DeviceVariant::LDC1614,
                            static_cast<uint8_t>(completed + 1U)),
                result.finalProgress);
    if (completed != 0U) {
      assertFaultStage(configStage(DeviceVariant::LDC1614, completed),
                       result.configFault);
      TEST_ASSERT_TRUE(hasEffect(result.effects, EffectFlag::PARTIAL_WRITE));
    } else {
      TEST_ASSERT_FALSE(result.configFault.valid);
    }
  }

  for (uint8_t completed = 0; completed < resetTransfers(DeviceVariant::LDC1614);
       ++completed) {
    FakeLdc161xDevice fake;
    LDC161x::LDC161x driver;
    Config config = makeConfig(fake, DeviceVariant::LDC1614);
    initialize(driver, fake, config);
    fake.clearIo();
    TEST_ASSERT_TRUE(
        driver.startResetAndReapply(3300U + completed, 200).inProgress());
    uint64_t resetNowMs = 100U;
    while (fake.transferCalls < completed) {
      TEST_ASSERT_TRUE(driver.poll(resetNowMs, 1).inProgress());
      ++resetNowMs;
    }
    const uint16_t before = fake.transferCalls;
    assertCode(Err::TIMEOUT, driver.poll(200, 0));
    TEST_ASSERT_EQUAL_UINT16(before, fake.transferCalls);
    OperationResult result = takeResult(driver);
    assertOutcome(TerminalOutcome::TIMED_OUT, result);
    assertStage(resetStage(DeviceVariant::LDC1614,
                           static_cast<uint8_t>(completed + 1U)),
                result.finalProgress);
    if (completed != 0U) {
      const ExpectedStage lastWrite = completed <= 3U
                                          ? resetStage(DeviceVariant::LDC1614, 1U)
                                          : configStage(
                                                DeviceVariant::LDC1614,
                                                static_cast<uint8_t>(completed - 3U));
      assertFaultStage(lastWrite, result.configFault);
      TEST_ASSERT_TRUE(hasEffect(result.effects, EffectFlag::PARTIAL_WRITE));
    } else {
      TEST_ASSERT_FALSE(result.configFault.valid);
    }
    const AppliedConfigState expectedState =
        completed == 0U
            ? AppliedConfigState::APPLIED_SLEEPING
            : (completed < 3U ? AppliedConfigState::UNKNOWN
                              : AppliedConfigState::DIRTY);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(expectedState),
                            static_cast<uint8_t>(driver.appliedConfigState()));
  }

  for (uint8_t completed = 0; completed < 6U; ++completed) {
    FakeLdc161xDevice fake;
    LDC161x::LDC161x driver;
    Config config = makeConfig(fake, DeviceVariant::LDC1612, true);
    initializeAndWake(driver, fake, config);
    fake.clearIo();
    fake.injectConversion(0, 0x00111111U);
    fake.injectConversion(1, 0x00222222U);
    TEST_ASSERT_TRUE(driver.startAcquire(ChannelMask{0x03}, 3400U + completed,
                                         200).inProgress());
    for (uint8_t step = 0; step < completed; ++step) {
      TEST_ASSERT_TRUE(driver.poll(100, 1).inProgress());
    }
    const uint16_t before = fake.transferCalls;
    assertCode(Err::TIMEOUT, driver.poll(200, 0));
    TEST_ASSERT_EQUAL_UINT16(before, fake.transferCalls);
    OperationResult result = takeResult(driver);
    assertOutcome(TerminalOutcome::TIMED_OUT, result);
    TEST_ASSERT_FALSE(result.hasSampleBatch);
    assertStage(acquireStage(ChannelMask{0x03},
                             static_cast<uint8_t>(completed + 1U)),
                result.finalProgress);
    TEST_ASSERT_EQUAL_UINT8(completed,
                            result.finalProgress.completedTransfers);
    TEST_ASSERT_EQUAL_UINT8(
        completed == 0U ? 0U : effectFlag(EffectFlag::READ_SIDE_EFFECTS),
        result.effects);
  }
}

void test_result_ids_fifo_backpressure_exactly_once_and_stale_clear() {
  FakeLdc161xDevice fake;
  LDC161x::LDC161x driver;
  Config config = makeConfig(fake);
  TEST_ASSERT_TRUE(driver.bind(config).ok());
  assertCode(Err::INVALID_PARAM, driver.startInitialize(0, DEADLINE_MS));

  TEST_ASSERT_TRUE(driver.startInitialize(41, DEADLINE_MS).inProgress());
  assertCode(Err::DUPLICATE_OPERATION_ID,
             driver.startInitialize(41, DEADLINE_MS));
  TEST_ASSERT_TRUE(pollToTerminal(driver).ok());
  assertCode(Err::DUPLICATE_OPERATION_ID,
             driver.startApplyConfig(41, DEADLINE_MS));

  TEST_ASSERT_TRUE(driver.startApplyConfig(42, DEADLINE_MS).inProgress());
  TEST_ASSERT_TRUE(pollToTerminal(driver).ok());
  assertCode(Err::RESULT_QUEUE_FULL,
             driver.startApplyConfig(43, DEADLINE_MS));

  OperationResult first = takeResult(driver);
  OperationResult second = takeResult(driver);
  TEST_ASSERT_EQUAL_UINT64(41, first.operationId);
  TEST_ASSERT_EQUAL_UINT64(42, second.operationId);
  TEST_ASSERT_FALSE(driver.resultAvailable());

  OperationResult stale;
  stale.operationId = 0xDEADBEEFU;
  stale.hasSampleBatch = true;
  assertCode(Err::RESULT_NOT_READY, driver.takeResult(stale));
  TEST_ASSERT_EQUAL_UINT64(0, stale.operationId);
  TEST_ASSERT_FALSE(stale.hasSampleBatch);

  TEST_ASSERT_TRUE(driver.startApplyConfig(41, DEADLINE_MS).inProgress());
  TEST_ASSERT_TRUE(pollToTerminal(driver).ok());
  TEST_ASSERT_EQUAL_UINT64(41, takeResult(driver).operationId);
}

void test_cancelled_result_survives_immediate_replacement_and_cancel_is_idempotent() {
  FakeLdc161xDevice fake;
  LDC161x::LDC161x driver;
  TEST_ASSERT_TRUE(driver.bind(makeConfig(fake)).ok());
  TEST_ASSERT_TRUE(driver.startInitialize(51, DEADLINE_MS).inProgress());
  TEST_ASSERT_TRUE(driver.poll(NOW_MS, 1).inProgress());
  const uint16_t beforeCancel = fake.transferCalls;
  TEST_ASSERT_TRUE(driver.cancelJob().ok());
  TEST_ASSERT_EQUAL_UINT16(beforeCancel, fake.transferCalls);
  TEST_ASSERT_TRUE(driver.cancelJob().ok());
  TEST_ASSERT_EQUAL_UINT16(beforeCancel, fake.transferCalls);

  TEST_ASSERT_TRUE(driver.startInitialize(52, DEADLINE_MS).inProgress());
  TEST_ASSERT_TRUE(pollToTerminal(driver).ok());
  OperationResult cancelled = takeResult(driver);
  OperationResult replacement = takeResult(driver);
  TEST_ASSERT_EQUAL_UINT64(51, cancelled.operationId);
  assertOutcome(TerminalOutcome::CANCELLED, cancelled);
  TEST_ASSERT_EQUAL_UINT64(52, replacement.operationId);
  assertOutcome(TerminalOutcome::SUCCESS, replacement);
}

void test_external_owner_one_transfer_service_contract_and_recovery() {
  FakeLdc161xDevice fake;
  LDC161x::LDC161x driver;
  const Config config = makeConfig(fake, DeviceVariant::LDC1612);
  uint64_t nowMs = 100U;

  TEST_ASSERT_TRUE(driver.bind(config).ok());
  TEST_ASSERT_EQUAL_UINT16(0U, fake.transferCalls);
  const OwnerSlot initializeSlot{91001U, JobKind::INITIALIZE, 800U};
  TEST_ASSERT_TRUE(
      driver.startInitialize(initializeSlot.operationId,
                             initializeSlot.deadlineMs)
          .inProgress());
  TEST_ASSERT_EQUAL_UINT16(0U, fake.transferCalls);
  TEST_ASSERT_EQUAL_UINT64(initializeSlot.deadlineMs,
                           driver.jobProgress().deadlineMs);
  TEST_ASSERT_TRUE(
      pollOneToTerminal(driver, fake, nowMs, initializeSlot.deadlineMs).ok());
  OperationResult initialized = takeResult(driver);
  assertCorrelated(initializeSlot, initialized);
  assertOutcome(TerminalOutcome::SUCCESS, initialized);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(GenericOwnerOutcome::OK),
                          static_cast<uint8_t>(
                              genericOwnerOutcome(initialized)));
  TEST_ASSERT_FALSE(driver.resultAvailable());

  const uint16_t beforeWake = fake.transferCalls;
  const OwnerSlot wakeSlot{91003U, JobKind::WAKE, 850U};
  TEST_ASSERT_TRUE(
      driver.startWake(wakeSlot.operationId, wakeSlot.deadlineMs).inProgress());
  TEST_ASSERT_EQUAL_UINT16(beforeWake, fake.transferCalls);
  TEST_ASSERT_TRUE(
      pollOneToTerminal(driver, fake, nowMs, wakeSlot.deadlineMs).ok());
  OperationResult woken = takeResult(driver);
  assertCorrelated(wakeSlot, woken);
  assertOutcome(TerminalOutcome::SUCCESS, woken);
  TEST_ASSERT_EQUAL_UINT16(
      static_cast<uint16_t>(beforeWake + wakeTransfers(DeviceVariant::LDC1612)),
      fake.transferCalls);

  fake.clearIo();
  fake.injectConversion(0U, 0x00123456U);
  const OwnerSlot cancelledSlot{91002U, JobKind::ACQUIRE, 900U};
  TEST_ASSERT_TRUE(
      driver.startAcquire(channelBit(Channel::CH0),
                          cancelledSlot.operationId,
                          cancelledSlot.deadlineMs)
          .inProgress());
  const uint16_t beforeCancelledPoll = fake.transferCalls;
  TEST_ASSERT_TRUE(driver.poll(nowMs, 1U).inProgress());
  ++nowMs;
  TEST_ASSERT_EQUAL_UINT16(
      static_cast<uint16_t>(beforeCancelledPoll + 1U), fake.transferCalls);
  TEST_ASSERT_EQUAL_UINT64(cancelledSlot.deadlineMs,
                           driver.jobProgress().deadlineMs);
  const uint16_t beforeCancel = fake.transferCalls;
  TEST_ASSERT_TRUE(driver.cancelJob().ok());
  TEST_ASSERT_EQUAL_UINT16(beforeCancel, fake.transferCalls);
  OperationResult cancelled = takeResult(driver);
  assertCorrelated(cancelledSlot, cancelled);
  assertOutcome(TerminalOutcome::CANCELLED, cancelled);
  assertCode(Err::CANCELLED, cancelled.status);
  TEST_ASSERT_EQUAL_UINT64(0U, cancelled.completedUptimeMs);
  TEST_ASSERT_EQUAL_UINT8(
      static_cast<uint8_t>(GenericOwnerOutcome::CANCELLED),
      static_cast<uint8_t>(genericOwnerOutcome(cancelled)));
  TEST_ASSERT_FALSE(driver.resultAvailable());

  fake.injectConversion(0U, 0x00543210U);
  const OwnerSlot replacementSlot{91003U, JobKind::ACQUIRE, 950U};
  TEST_ASSERT_TRUE(
      driver.startAcquire(channelBit(Channel::CH0),
                          replacementSlot.operationId,
                          replacementSlot.deadlineMs)
          .inProgress());
  TEST_ASSERT_TRUE(
      pollOneToTerminal(driver, fake, nowMs, replacementSlot.deadlineMs).ok());
  OperationResult replacement = takeResult(driver);
  assertCorrelated(replacementSlot, replacement);
  assertOutcome(TerminalOutcome::SUCCESS, replacement);
  TEST_ASSERT_TRUE(replacement.hasSampleBatch);
  TEST_ASSERT_EQUAL_HEX32(
      0x00543210U, replacement.sampleBatch.channel[0].rawCount28);
  TEST_ASSERT_TRUE(
      replacement.sampleBatch.freshChannels.contains(Channel::CH0));
  TEST_ASSERT_TRUE(
      replacement.sampleBatch.validChannels.contains(Channel::CH0));
  TEST_ASSERT_EQUAL_UINT64(nowMs - 1U, replacement.completedUptimeMs);
  TEST_ASSERT_EQUAL_UINT64(replacement.completedUptimeMs,
                           replacement.sampleBatch.completedUptimeMs);
  TEST_ASSERT_FALSE(driver.resultAvailable());

  fake.clearIo();
  const Status genericBusFailure =
      Status::Error(Err::I2C_BUS, "generic owner bus failure", -51001);
  fake.failOnTransfer(1U, genericBusFailure, true);
  const OwnerSlot failedApplySlot{91004U, JobKind::APPLY_CONFIG, 1000U};
  TEST_ASSERT_TRUE(
      driver.startApplyConfig(failedApplySlot.operationId,
                              failedApplySlot.deadlineMs)
          .inProgress());
  TEST_ASSERT_EQUAL_UINT16(0U, fake.transferCalls);
  const Status failedPoll = driver.poll(nowMs, 1U);
  ++nowMs;
  assertCode(Err::I2C_BUS, failedPoll);
  TEST_ASSERT_EQUAL_UINT16(1U, fake.transferCalls);
  TEST_ASSERT_FALSE(driver.jobProgress().active);
  OperationResult failedApply = takeResult(driver);
  assertCorrelated(failedApplySlot, failedApply);
  assertOutcome(TerminalOutcome::FAILED, failedApply);
  assertCode(Err::I2C_BUS, failedApply.status);
  TEST_ASSERT_EQUAL_INT32(genericBusFailure.detail,
                          failedApply.status.detail);
  TEST_ASSERT_TRUE(hasEffect(failedApply.effects,
                             EffectFlag::INDETERMINATE_WRITE));
  TEST_ASSERT_TRUE(failedApply.configFault.valid);
  TEST_ASSERT_EQUAL_INT32(genericBusFailure.detail,
                          failedApply.configFault.cause.detail);
  TEST_ASSERT_EQUAL_UINT8(
      static_cast<uint8_t>(GenericOwnerOutcome::TRANSPORT_FAILURE),
      static_cast<uint8_t>(genericOwnerOutcome(failedApply)));
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AppliedConfigState::DIRTY),
                          static_cast<uint8_t>(
                              driver.appliedConfigState()));
  TEST_ASSERT_FALSE(driver.resultAvailable());

  const uint16_t beforeInvalidate = fake.transferCalls;
  driver.invalidateAppliedState(failedApply.status);
  TEST_ASSERT_EQUAL_UINT16(beforeInvalidate, fake.transferCalls);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AppliedConfigState::UNKNOWN),
                          static_cast<uint8_t>(
                              driver.appliedConfigState()));
  TEST_ASSERT_TRUE(driver.configFault().valid);
  TEST_ASSERT_EQUAL_INT32(genericBusFailure.detail,
                          driver.configFault().cause.detail);
  assertCode(Err::CONFIG_DIRTY,
             driver.startAcquire(channelBit(Channel::CH0), 91005U, 1100U));
  TEST_ASSERT_EQUAL_UINT16(beforeInvalidate, fake.transferCalls);

  fake.clearIo();
  const OwnerSlot recoverySlot{91006U, JobKind::INITIALIZE, 1200U};
  TEST_ASSERT_TRUE(
      driver.startInitialize(recoverySlot.operationId,
                             recoverySlot.deadlineMs)
          .inProgress());
  TEST_ASSERT_TRUE(
      pollOneToTerminal(driver, fake, nowMs, recoverySlot.deadlineMs).ok());
  TEST_ASSERT_EQUAL_UINT16(initTransfers(DeviceVariant::LDC1612),
                           fake.transferCalls);
  OperationResult recovered = takeResult(driver);
  assertCorrelated(recoverySlot, recovered);
  assertOutcome(TerminalOutcome::SUCCESS, recovered);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(GenericOwnerOutcome::OK),
                          static_cast<uint8_t>(genericOwnerOutcome(recovered)));
  TEST_ASSERT_EQUAL_UINT8(
      static_cast<uint8_t>(AppliedConfigState::APPLIED_SLEEPING),
      static_cast<uint8_t>(driver.appliedConfigState()));
  TEST_ASSERT_FALSE(driver.configFault().valid);
  TEST_ASSERT_FALSE(driver.resultAvailable());
}

void test_progress_is_cache_only_and_reports_exact_phase_and_budget() {
  FakeLdc161xDevice fake;
  LDC161x::LDC161x driver;
  TEST_ASSERT_TRUE(driver.bind(makeConfig(fake, DeviceVariant::LDC1614)).ok());
  TEST_ASSERT_TRUE(driver.startInitialize(61, DEADLINE_MS).inProgress());
  const JobProgress initial = driver.jobProgress();
  TEST_ASSERT_TRUE(initial.active);
  TEST_ASSERT_EQUAL_UINT64(61, initial.operationId);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(JobPhase::VERIFY_MANUFACTURER),
                          static_cast<uint8_t>(initial.phase));
  TEST_ASSERT_EQUAL_UINT8(25, initial.maximumTransfers);
  TEST_ASSERT_EQUAL_UINT16(0, fake.transferCalls);

  TEST_ASSERT_TRUE(driver.poll(NOW_MS, 1).inProgress());
  const uint16_t afterPoll = fake.transferCalls;
  const JobProgress progress = driver.jobProgress();
  TEST_ASSERT_EQUAL_UINT8(1, progress.completedTransfers);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(JobPhase::VERIFY_DEVICE),
                          static_cast<uint8_t>(progress.phase));
  (void)driver.jobProgress();
  (void)driver.resultAvailable();
  TEST_ASSERT_EQUAL_UINT16(afterPoll, fake.transferCalls);
}

void test_apply_exact_counts_failure_cancel_and_ambiguous_write_provenance() {
  const DeviceVariant variants[] = {DeviceVariant::LDC1612, DeviceVariant::LDC1614};
  for (DeviceVariant variant : variants) {
    {
      FakeLdc161xDevice fake;
      LDC161x::LDC161x driver;
      Config config = makeConfig(fake, variant);
      initialize(driver, fake, config);
      fake.clearIo();
      TEST_ASSERT_TRUE(driver.startApplyConfig(70, DEADLINE_MS).inProgress());
      TEST_ASSERT_TRUE(driver.poll(NOW_MS, 0).inProgress());
      TEST_ASSERT_EQUAL_UINT16(0, fake.transferCalls);
      TEST_ASSERT_TRUE(driver.poll(NOW_MS, 255).ok());
      TEST_ASSERT_EQUAL_UINT16(applyTransfers(variant), fake.transferCalls);
      const OperationResult result = takeResult(driver);
      assertOutcome(TerminalOutcome::SUCCESS, result);
      TEST_ASSERT_TRUE(hasEffect(result.effects, EffectFlag::PARTIAL_WRITE));
      TEST_ASSERT_TRUE(
          hasEffect(result.finalProgress.effects, EffectFlag::PARTIAL_WRITE));
    }

    const uint8_t maximum = applyTransfers(variant);
    for (uint8_t failed = 1; failed <= maximum; ++failed) {
      FakeLdc161xDevice fake;
      LDC161x::LDC161x driver;
      Config config = makeConfig(fake, variant);
      initialize(driver, fake, config);
      fake.clearIo();
      fake.failOnTransfer(failed, FORCED_WRITE, (failed & 1U) != 0U);
      TEST_ASSERT_TRUE(driver.startApplyConfig(7100U + failed, DEADLINE_MS).inProgress());
      assertCode(FORCED_WRITE.code, pollToTerminal(driver));
      TEST_ASSERT_EQUAL_UINT16_MESSAGE(failed, fake.transferCalls,
                                       "apply retried or ran past failure");
      OperationResult result = takeResult(driver);
      assertOutcome(TerminalOutcome::FAILED, result);
      const ExpectedStage failedStage = configStage(variant, failed);
      assertStage(failedStage, result.finalProgress);
      assertFaultStage(failedStage, result.configFault);
      TEST_ASSERT_EQUAL_INT32(FORCED_WRITE.detail, result.configFault.cause.detail);
      TEST_ASSERT_TRUE(hasEffect(result.effects, EffectFlag::INDETERMINATE_WRITE));
      if (failed > 1U) {
        TEST_ASSERT_TRUE(hasEffect(result.effects, EffectFlag::PARTIAL_WRITE));
      }
    }
  }

  for (uint8_t completed = 0; completed < applyTransfers(DeviceVariant::LDC1614);
       ++completed) {
    FakeLdc161xDevice fake;
    LDC161x::LDC161x driver;
    Config config = makeConfig(fake, DeviceVariant::LDC1614);
    initialize(driver, fake, config);
    fake.clearIo();
    TEST_ASSERT_TRUE(driver.startApplyConfig(7200U + completed, DEADLINE_MS).inProgress());
    for (uint8_t step = 0; step < completed; ++step) {
      TEST_ASSERT_TRUE(driver.poll(NOW_MS, 1).inProgress());
    }
    const uint16_t before = fake.transferCalls;
    TEST_ASSERT_TRUE(driver.cancelJob().ok());
    TEST_ASSERT_EQUAL_UINT16(before, fake.transferCalls);
    OperationResult result = takeResult(driver);
    assertOutcome(TerminalOutcome::CANCELLED, result);
    if (completed != 0U) {
      TEST_ASSERT_TRUE(hasEffect(result.effects, EffectFlag::PARTIAL_WRITE));
      assertFaultStage(configStage(DeviceVariant::LDC1614, completed),
                       result.configFault);
      TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AppliedConfigState::DIRTY),
                              static_cast<uint8_t>(driver.appliedConfigState()));
    }
  }
}

void test_config_fault_retains_exact_register_channel_phase_status_and_effect() {
  FakeLdc161xDevice fake;
  LDC161x::LDC161x driver;
  Config config = makeConfig(fake);
  initialize(driver, fake, config);
  fake.clearIo();
  // FORCE_SLEEP, RCOUNT0, SETTLECOUNT0, then CLOCK_DIVIDERS0.
  fake.failOnTransfer(4, FORCED_WRITE, true);
  TEST_ASSERT_TRUE(driver.startApplyConfig(80, DEADLINE_MS).inProgress());
  assertCode(Err::I2C_BUS, pollToTerminal(driver));
  OperationResult result = takeResult(driver);
  TEST_ASSERT_TRUE(result.configFault.valid);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(JobKind::APPLY_CONFIG),
                          static_cast<uint8_t>(result.configFault.job));
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(JobPhase::WRITE_CLOCK_DIVIDERS),
                          static_cast<uint8_t>(result.configFault.phase));
  TEST_ASSERT_EQUAL_HEX8(cmd::REG_CLOCK_DIVIDERS0,
                         result.configFault.registerAddress);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(Channel::CH0),
                          static_cast<uint8_t>(result.configFault.channel));
  TEST_ASSERT_EQUAL_INT32(FORCED_WRITE.detail, result.configFault.cause.detail);
  TEST_ASSERT_EQUAL_STRING(FORCED_WRITE.msg, result.configFault.cause.msg);
  TEST_ASSERT_TRUE(hasEffect(result.configFault.effects,
                             EffectFlag::INDETERMINATE_WRITE));
  TEST_ASSERT_EQUAL_HEX16(config.channel[0].finDivider << cmd::BIT_FIN_DIVIDER |
                              config.channel[0].frefDivider,
                          fake.reg[cmd::REG_CLOCK_DIVIDERS0]);

  fake.clearIo();
  TEST_ASSERT_TRUE(
      driver.writeRegister16(cmd::REG_RCOUNT1, config.channel[1].rcount).ok());
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(JobKind::NONE),
                          static_cast<uint8_t>(driver.configFault().job));
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(JobPhase::WRITE_RCOUNT),
                          static_cast<uint8_t>(driver.configFault().phase));
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(Channel::CH1),
                          static_cast<uint8_t>(driver.configFault().channel));
  fake.clearIo();
  TEST_ASSERT_TRUE(driver.startInitialize(81, DEADLINE_MS).inProgress());
  TEST_ASSERT_TRUE(pollToTerminal(driver).ok());
  TEST_ASSERT_EQUAL_UINT16(15, fake.transferCalls);
  assertOutcome(TerminalOutcome::SUCCESS, takeResult(driver));
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AppliedConfigState::APPLIED_SLEEPING),
                          static_cast<uint8_t>(driver.appliedConfigState()));
}

void test_reset_reapply_exact_counts_all_failures_cancellation_and_no_retry() {
  const DeviceVariant variants[] = {DeviceVariant::LDC1612, DeviceVariant::LDC1614};
  for (DeviceVariant variant : variants) {
    {
      FakeLdc161xDevice fake;
      LDC161x::LDC161x driver;
      Config config = makeConfig(fake, variant);
      initialize(driver, fake, config);
      fake.clearIo();
      TEST_ASSERT_TRUE(driver.startResetAndReapply(90, DEADLINE_MS).inProgress());
      TEST_ASSERT_TRUE(pollToTerminal(driver).ok());
      TEST_ASSERT_EQUAL_UINT16(resetTransfers(variant), fake.transferCalls);
      const OperationResult result = takeResult(driver);
      assertOutcome(TerminalOutcome::SUCCESS, result);
      TEST_ASSERT_TRUE(hasEffect(result.effects, EffectFlag::PARTIAL_WRITE));
      TEST_ASSERT_TRUE(
          hasEffect(result.finalProgress.effects, EffectFlag::PARTIAL_WRITE));
    }

    for (uint8_t failed = 1; failed <= resetTransfers(variant); ++failed) {
      FakeLdc161xDevice fake;
      LDC161x::LDC161x driver;
      Config config = makeConfig(fake, variant);
      initialize(driver, fake, config);
      fake.clearIo();
      const Status forced = failed == 1U || failed > 3U ? FORCED_WRITE : FORCED_READ;
      fake.failOnTransfer(failed, forced, failed == 1U);
      TEST_ASSERT_TRUE(
          driver.startResetAndReapply(9000U + failed, DEADLINE_MS).inProgress());
      assertCode(forced.code, pollToTerminal(driver));
      TEST_ASSERT_EQUAL_UINT16_MESSAGE(failed, fake.transferCalls,
                                       "reset/reapply retried or ran past failure");
      OperationResult result = takeResult(driver);
      assertOutcome(TerminalOutcome::FAILED, result);
      const ExpectedStage failedStage = resetStage(variant, failed);
      assertStage(failedStage, result.finalProgress);
      assertFaultStage(failedStage, result.configFault);
      TEST_ASSERT_EQUAL_INT32(forced.detail, result.configFault.cause.detail);
      const AppliedConfigState expectedState =
          failed <= 3U ? AppliedConfigState::UNKNOWN
                       : AppliedConfigState::DIRTY;
      TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(expectedState),
                              static_cast<uint8_t>(driver.appliedConfigState()));
    }
  }

  for (uint8_t completed = 0; completed < resetTransfers(DeviceVariant::LDC1614);
       ++completed) {
    FakeLdc161xDevice fake;
    LDC161x::LDC161x driver;
    Config config = makeConfig(fake, DeviceVariant::LDC1614);
    initialize(driver, fake, config);
    fake.clearIo();
    TEST_ASSERT_TRUE(
        driver.startResetAndReapply(9200U + completed, DEADLINE_MS).inProgress());
    uint64_t resetNowMs = NOW_MS;
    while (fake.transferCalls < completed) {
      TEST_ASSERT_TRUE(driver.poll(resetNowMs, 1).inProgress());
      ++resetNowMs;
    }
    const uint16_t before = fake.transferCalls;
    TEST_ASSERT_TRUE(driver.cancelJob().ok());
    TEST_ASSERT_EQUAL_UINT16(before, fake.transferCalls);
    OperationResult result = takeResult(driver);
    assertOutcome(TerminalOutcome::CANCELLED, result);
    if (completed != 0U) {
      TEST_ASSERT_TRUE(hasEffect(result.effects, EffectFlag::PARTIAL_WRITE));
      const ExpectedStage lastWrite = completed <= 3U
                                          ? resetStage(DeviceVariant::LDC1614, 1U)
                                          : configStage(
                                                DeviceVariant::LDC1614,
                                                static_cast<uint8_t>(completed - 3U));
      assertFaultStage(lastWrite, result.configFault);
      const AppliedConfigState expectedState =
          completed < 3U ? AppliedConfigState::UNKNOWN
                         : AppliedConfigState::DIRTY;
      TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(expectedState),
                              static_cast<uint8_t>(driver.appliedConfigState()));
    }
  }

  FakeLdc161xDevice mismatched;
  LDC161x::LDC161x mismatchDriver;
  Config mismatchConfig = makeConfig(mismatched);
  initialize(mismatchDriver, mismatched, mismatchConfig);
  mismatched.clearIo();
  TEST_ASSERT_TRUE(
      mismatchDriver.startResetAndReapply(9300, DEADLINE_MS).inProgress());
  TEST_ASSERT_TRUE(mismatchDriver.poll(NOW_MS, 1).inProgress());
  mismatched.reg[cmd::REG_DEVICE_ID] ^= 1U;
  assertCode(Err::DEVICE_NOT_FOUND,
             pollToTerminal(mismatchDriver, NOW_MS, 1));
  OperationResult mismatch = takeResult(mismatchDriver);
  TEST_ASSERT_TRUE(mismatch.configFault.valid);
  TEST_ASSERT_TRUE(hasEffect(mismatch.effects, EffectFlag::PARTIAL_WRITE));
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AppliedConfigState::UNKNOWN),
                          static_cast<uint8_t>(mismatchDriver.appliedConfigState()));
  const uint16_t beforeApply = mismatched.transferCalls;
  assertCode(Err::CONFIG_DIRTY,
             mismatchDriver.startApplyConfig(9301, DEADLINE_MS));
  TEST_ASSERT_EQUAL_UINT16(beforeApply, mismatched.transferCalls);
}

OperationResult acquire(LDC161x::LDC161x& driver, ChannelMask mask,
                        OperationId operationId, uint64_t nowMs = NOW_MS,
                        uint8_t budget = 255) {
  TEST_ASSERT_TRUE(driver.startAcquire(mask, operationId, DEADLINE_MS).inProgress());
  TEST_ASSERT_TRUE(pollToTerminal(driver, nowMs, budget).ok());
  return takeResult(driver);
}

void test_acquire_exact_budget_order_status_evidence_and_each_error_channel() {
  FakeLdc161xDevice fake;
  LDC161x::LDC161x driver;
  Config config = makeConfig(fake, DeviceVariant::LDC1614, true);
  config.intbDisabled = false;
  config.intbAsserted = FakeLdc161xDevice::readIntb;
  config.intbUser = &fake;
  initializeAndWake(driver, fake, config);

  for (uint8_t source = 0; source < 4U; ++source) {
    fake.clearIo();
    const uint32_t raw = 0x00100000U + source;
    fake.injectConversion(source, raw, cmd::MASK_DATA_ERR_AE,
                          cmd::MASK_STATUS_ERR_ALE);
    bool intb = false;
    const uint16_t beforeIntb = fake.transferCalls;
    TEST_ASSERT_TRUE(driver.readIntb(intb).ok());
    TEST_ASSERT_TRUE(intb);
    TEST_ASSERT_EQUAL_UINT16(beforeIntb, fake.transferCalls);
    const ChannelMask mask{static_cast<uint8_t>(1U << source)};
    OperationResult result = acquire(driver, mask, 100U + source);
    assertOutcome(TerminalOutcome::SUCCESS, result);
    TEST_ASSERT_TRUE(result.hasSampleBatch);
    TEST_ASSERT_EQUAL_UINT64(NOW_MS, result.sampleBatch.completedUptimeMs);
    TEST_ASSERT_EQUAL_UINT32(driver.configRevision(),
                             result.sampleBatch.configRevision);
    TEST_ASSERT_EQUAL_UINT16(4, fake.transferCalls);
    TEST_ASSERT_EQUAL_UINT8(4, result.finalProgress.completedTransfers);
    TEST_ASSERT_EQUAL_HEX8(cmd::REG_STATUS,
                           result.finalProgress.registerAddress);
    TEST_ASSERT_EQUAL_HEX8(cmd::REG_STATUS, fake.transferLog[0].reg);
    TEST_ASSERT_EQUAL_HEX8(cmd::regDataMsb(source), fake.transferLog[1].reg);
    TEST_ASSERT_EQUAL_HEX8(cmd::regDataLsb(source), fake.transferLog[2].reg);
    TEST_ASSERT_EQUAL_HEX8(cmd::REG_STATUS, fake.transferLog[3].reg);
    TEST_ASSERT_EQUAL_UINT8(source,
                            static_cast<uint8_t>(result.sampleBatch.statusBefore.errorChannel));
    TEST_ASSERT_TRUE(result.sampleBatch.statusBefore.errorAmplitudeLow);
    TEST_ASSERT_TRUE(result.sampleBatch.statusBefore.unreadChannels.contains(
        static_cast<Channel>(source)));
    TEST_ASSERT_EQUAL_HEX32(raw, result.sampleBatch.channel[source].rawCount28);
    TEST_ASSERT_TRUE(hasEffect(result.effects, EffectFlag::READ_SIDE_EFFECTS));
    TEST_ASSERT_FALSE(fake.intbAsserted);
    TEST_ASSERT_TRUE(driver.readIntb(intb).ok());
    TEST_ASSERT_FALSE(intb);
  }

  fake.clearIo();
  for (uint8_t ch = 0; ch < 4U; ++ch) {
    fake.injectConversion(ch, 0x00200000U + ch);
  }
  TEST_ASSERT_TRUE(driver.startAcquire(ChannelMask{0x0F}, 105, DEADLINE_MS).inProgress());
  TEST_ASSERT_EQUAL_UINT8(10, driver.jobProgress().maximumTransfers);
  TEST_ASSERT_TRUE(driver.poll(NOW_MS, 0).inProgress());
  TEST_ASSERT_EQUAL_UINT16(0, fake.transferCalls);
  TEST_ASSERT_TRUE(driver.poll(NOW_MS, 255).ok());
  TEST_ASSERT_EQUAL_UINT16(10, fake.transferCalls);
  TEST_ASSERT_EQUAL_HEX8(0x0F, takeResult(driver).sampleBatch.validChannels.bits);
}

void test_acquire_failure_at_every_phase_preserves_prior_complete_publication() {
  for (uint8_t failed = 1; failed <= 6U; ++failed) {
    FakeLdc161xDevice fake;
    LDC161x::LDC161x driver;
    Config config = makeConfig(fake, DeviceVariant::LDC1612, true);
    initializeAndWake(driver, fake, config);

    fake.injectConversion(0, 0x00111111U);
    fake.injectConversion(1, 0x00222222U);
    TEST_ASSERT_TRUE(
        driver.startAcquire(ChannelMask{0x03}, 201, DEADLINE_MS).inProgress());
    TEST_ASSERT_TRUE(pollToTerminal(driver).ok());
    // Keep the complete batch queued while the next operation fails.

    fake.clearIo();
    fake.injectConversion(0, 0x00333333U);
    fake.injectConversion(1, 0x00444444U);
    fake.failOnTransfer(failed, FORCED_READ);
    TEST_ASSERT_TRUE(
        driver.startAcquire(ChannelMask{0x03}, 202, DEADLINE_MS).inProgress());
    assertCode(FORCED_READ.code, pollToTerminal(driver));
    TEST_ASSERT_EQUAL_UINT16_MESSAGE(failed, fake.transferCalls,
                                     "acquisition retried or ran past failure");

    OperationResult prior = takeResult(driver);
    OperationResult failure = takeResult(driver);
    TEST_ASSERT_EQUAL_UINT64(201, prior.operationId);
    TEST_ASSERT_TRUE(prior.hasSampleBatch);
    TEST_ASSERT_EQUAL_HEX32(0x00111111U, prior.sampleBatch.channel[0].rawCount28);
    TEST_ASSERT_EQUAL_HEX32(0x00222222U, prior.sampleBatch.channel[1].rawCount28);
    TEST_ASSERT_EQUAL_UINT64(202, failure.operationId);
    assertOutcome(TerminalOutcome::FAILED, failure);
    TEST_ASSERT_FALSE(failure.hasSampleBatch);
    TEST_ASSERT_EQUAL_UINT8(failed,
                            failure.finalProgress.completedTransfers);
    assertStage(acquireStage(ChannelMask{0x03}, failed),
                failure.finalProgress);
    TEST_ASSERT_EQUAL_INT32(FORCED_READ.detail, failure.status.detail);
    TEST_ASSERT_TRUE(
        hasEffect(failure.effects, EffectFlag::READ_SIDE_EFFECTS));
  }

  FakeLdc161xDevice nackFake;
  LDC161x::LDC161x nackDriver;
  Config nackConfig = makeConfig(nackFake);
  initializeAndWake(nackDriver, nackFake, nackConfig);
  nackFake.clearIo();
  nackFake.failOnTransfer(
      1U, Status::Error(Err::I2C_NACK_ADDR, "forced address NACK", 0x2A));
  TEST_ASSERT_TRUE(
      nackDriver.startAcquire(channelBit(Channel::CH0), 203, DEADLINE_MS)
          .inProgress());
  assertCode(Err::I2C_NACK_ADDR, pollToTerminal(nackDriver));
  TEST_ASSERT_EQUAL_HEX8(0U, takeResult(nackDriver).effects);
}

void test_acquire_cancel_every_phase_is_silent_atomic_and_restartable() {
  for (uint8_t completed = 0; completed < 6U; ++completed) {
    FakeLdc161xDevice fake;
    LDC161x::LDC161x driver;
    Config config = makeConfig(fake, DeviceVariant::LDC1612, true);
    initializeAndWake(driver, fake, config);
    fake.clearIo();
    fake.injectConversion(0, 0x00111111U);
    fake.injectConversion(1, 0x00222222U);
    TEST_ASSERT_TRUE(driver.startAcquire(ChannelMask{0x03}, 300U + completed,
                                         DEADLINE_MS).inProgress());
    for (uint8_t step = 0; step < completed; ++step) {
      TEST_ASSERT_TRUE(driver.poll(NOW_MS, 1).inProgress());
    }
    const uint16_t before = fake.transferCalls;
    TEST_ASSERT_TRUE(driver.cancelJob().ok());
    TEST_ASSERT_EQUAL_UINT16(before, fake.transferCalls);
    OperationResult cancelled = takeResult(driver);
    assertOutcome(TerminalOutcome::CANCELLED, cancelled);
    TEST_ASSERT_FALSE(cancelled.hasSampleBatch);

    fake.injectConversion(0, 0x00555555U);
    OperationResult replacement = acquire(driver, channelBit(Channel::CH0),
                                          400U + completed);
    assertOutcome(TerminalOutcome::SUCCESS, replacement);
    TEST_ASSERT_EQUAL_HEX32(0x00555555U,
                            replacement.sampleBatch.channel[0].rawCount28);
  }
}

void test_ldc1614_acquire_failure_cancel_deadline_and_fresh_stale_paths() {
  for (uint8_t failed = 1U; failed <= 10U; ++failed) {
    FakeLdc161xDevice fake;
    LDC161x::LDC161x driver;
    Config config = makeConfig(fake, DeviceVariant::LDC1614, true);
    initializeAndWake(driver, fake, config);
    fake.clearIo();
    for (uint8_t channel = 0; channel < 4U; ++channel) {
      fake.injectConversion(channel, 0x00100000U + channel);
    }
    fake.failOnTransfer(failed, FORCED_READ);
    TEST_ASSERT_TRUE(
        driver.startAcquire(ChannelMask{0x0F}, 13000U + failed,
                            DEADLINE_MS).inProgress());
    assertCode(FORCED_READ.code, pollToTerminal(driver));
    OperationResult result = takeResult(driver);
    assertOutcome(TerminalOutcome::FAILED, result);
    assertStage(acquireStage(ChannelMask{0x0F}, failed), result.finalProgress);
    TEST_ASSERT_FALSE(result.hasSampleBatch);
  }

  for (uint8_t completed = 0U; completed < 10U; ++completed) {
    FakeLdc161xDevice fake;
    LDC161x::LDC161x driver;
    Config config = makeConfig(fake, DeviceVariant::LDC1614, true);
    initializeAndWake(driver, fake, config);
    fake.clearIo();
    for (uint8_t channel = 0; channel < 4U; ++channel) {
      fake.injectConversion(channel, 0x00200000U + channel);
    }
    TEST_ASSERT_TRUE(
        driver.startAcquire(ChannelMask{0x0F}, 13100U + completed,
                            200U).inProgress());
    for (uint8_t step = 0U; step < completed; ++step) {
      TEST_ASSERT_TRUE(driver.poll(100U, 1U).inProgress());
    }
    const uint16_t before = fake.transferCalls;
    if ((completed & 1U) == 0U) {
      TEST_ASSERT_TRUE(driver.cancelJob().ok());
      TEST_ASSERT_EQUAL_UINT16(before, fake.transferCalls);
      OperationResult result = takeResult(driver);
      assertOutcome(TerminalOutcome::CANCELLED, result);
      assertStage(acquireStage(ChannelMask{0x0F},
                               static_cast<uint8_t>(completed + 1U)),
                  result.finalProgress);
    } else {
      assertCode(Err::TIMEOUT, driver.poll(200U, 0U));
      TEST_ASSERT_EQUAL_UINT16(before, fake.transferCalls);
      OperationResult result = takeResult(driver);
      assertOutcome(TerminalOutcome::TIMED_OUT, result);
      assertStage(acquireStage(ChannelMask{0x0F},
                               static_cast<uint8_t>(completed + 1U)),
                  result.finalProgress);
    }
  }

  FakeLdc161xDevice fake;
  LDC161x::LDC161x driver;
  Config config = makeConfig(fake);
  initializeAndWake(driver, fake, config);
  fake.injectConversion(0, 0x00555555U);
  OperationResult fresh = acquire(driver, channelBit(Channel::CH0), 13200U);
  TEST_ASSERT_TRUE(fresh.sampleBatch.freshChannels.contains(Channel::CH0));
  TEST_ASSERT_TRUE(hasSampleQuality(fresh.sampleBatch.channel[0].quality,
                                    SampleQualityFlag::FRESH));
  TEST_ASSERT_FALSE(hasSampleQuality(fresh.sampleBatch.channel[0].quality,
                                     SampleQualityFlag::STALE));
  OperationResult stale = acquire(driver, channelBit(Channel::CH0), 13201U);
  TEST_ASSERT_FALSE(stale.sampleBatch.freshChannels.contains(Channel::CH0));
  TEST_ASSERT_FALSE(stale.sampleBatch.validChannels.contains(Channel::CH0));
  TEST_ASSERT_TRUE(hasSampleQuality(stale.sampleBatch.channel[0].quality,
                                    SampleQualityFlag::STALE));
}

void test_acquire_reports_newer_conversion_pending_without_invalidating_sample() {
  FakeLdc161xDevice fake;
  LDC161x::LDC161x driver;
  Config config = makeConfig(fake);
  initializeAndWake(driver, fake, config);
  fake.clearIo();
  fake.injectConversion(0, 0x01234567U);
  // STATUS-before is transfer 1, DATA0_MSB is transfer 2. The new conversion
  // arrives after the MSB has latched the old matching LSB.
  fake.scheduleConversionAfter(2, 0, 0x07654321U);
  OperationResult result = acquire(driver, channelBit(Channel::CH0), 501);
  TEST_ASSERT_EQUAL_HEX32(0x01234567U, result.sampleBatch.channel[0].rawCount28);
  TEST_ASSERT_TRUE(result.sampleBatch.newerConversionPending.contains(Channel::CH0));
  TEST_ASSERT_TRUE(hasSampleQuality(result.sampleBatch.channel[0].quality,
                                    SampleQualityFlag::NEWER_CONVERSION_PENDING));
  TEST_ASSERT_TRUE(result.sampleBatch.validChannels.contains(Channel::CH0));
  TEST_ASSERT_FALSE(result.sampleBatch.errorChannels.contains(Channel::CH0));
}

void test_sample_quality_endpoints_watchdog_amplitude_and_status_zero_count() {
  ChannelSample under = LDC161x::LDC161x::decodeChannelSample(0x0000, 0x0000);
  TEST_ASSERT_TRUE(hasSampleQuality(under.quality, SampleQualityFlag::UNDER_RANGE));
  ChannelSample over = LDC161x::LDC161x::decodeChannelSample(0x0FFF, 0xFFFF);
  TEST_ASSERT_TRUE(hasSampleQuality(over.quality, SampleQualityFlag::OVER_RANGE));
  ChannelSample watchdog = LDC161x::LDC161x::decodeChannelSample(
      static_cast<uint16_t>(cmd::MASK_DATA_ERR_WD | 0x0001U), 0x0002);
  TEST_ASSERT_TRUE(hasSampleQuality(watchdog.quality, SampleQualityFlag::WATCHDOG));
  ChannelSample amplitude = LDC161x::LDC161x::decodeChannelSample(
      static_cast<uint16_t>(cmd::MASK_DATA_ERR_AE | 0x0001U), 0x0002);
  TEST_ASSERT_TRUE(hasSampleQuality(amplitude.quality,
                                    SampleQualityFlag::AMPLITUDE_SUSPECT));

  struct Case {
    uint32_t raw;
    uint16_t dataErrors;
    uint16_t statusErrors;
    SampleQualityFlag expected;
    bool expectedValid;
  };
  const Case cases[] = {
      {0x00000000U, 0, 0, SampleQualityFlag::UNDER_RANGE, false},
      {0x0FFFFFFFU, 0, 0, SampleQualityFlag::OVER_RANGE, false},
      {0x00010002U, cmd::MASK_DATA_ERR_WD, cmd::MASK_STATUS_ERR_WD,
       SampleQualityFlag::WATCHDOG, false},
      {0x00010002U, cmd::MASK_DATA_ERR_AE, 0,
       SampleQualityFlag::AMPLITUDE_SUSPECT, false},
      {0x00010002U, 0, cmd::MASK_STATUS_ERR_ALE,
       SampleQualityFlag::AMPLITUDE_SUSPECT, false},
      {0x00010002U, 0, cmd::MASK_STATUS_ERR_ZC,
       SampleQualityFlag::ZERO_COUNT, false},
  };
  for (uint8_t index = 0; index < sizeof(cases) / sizeof(cases[0]); ++index) {
    FakeLdc161xDevice fake;
    LDC161x::LDC161x driver;
    Config config = makeConfig(fake);
    initializeAndWake(driver, fake, config);
    fake.injectConversion(0, cases[index].raw, cases[index].dataErrors,
                          cases[index].statusErrors);
    OperationResult result = acquire(driver, channelBit(Channel::CH0),
                                     600U + index);
    const ChannelSample& sample = result.sampleBatch.channel[0];
    TEST_ASSERT_TRUE(hasSampleQuality(sample.quality, cases[index].expected));
    TEST_ASSERT_EQUAL(cases[index].expectedValid,
                      result.sampleBatch.validChannels.contains(Channel::CH0));
    TEST_ASSERT_TRUE(result.sampleBatch.errorChannels.contains(Channel::CH0));
  }
}

void test_sleep_keeps_unread_flag_and_wake_drains_stale_zero() {
  FakeLdc161xDevice fake;
  LDC161x::LDC161x driver;
  Config config = makeConfig(fake);
  config.intbDisabled = false;
  config.intbAsserted = FakeLdc161xDevice::readIntb;
  config.intbUser = &fake;
  initializeAndWake(driver, fake, config);
  fake.injectConversion(0U, 0x01234567U, cmd::MASK_DATA_ERR_WD,
                        cmd::MASK_STATUS_ERR_WD);
  TEST_ASSERT_TRUE(fake.intbAsserted);

  TEST_ASSERT_TRUE(driver.sleep().ok());
  TEST_ASSERT_FALSE(fake.intbAsserted);
  // Sleep clears DATA and interrupt evidence but leaves UNREADCONV0 set.
  TEST_ASSERT_EQUAL_HEX8(0x01U, fake.unreadMask);
  TEST_ASSERT_EQUAL_HEX16(0U, fake.liveMsb[0]);
  TEST_ASSERT_EQUAL_HEX16(0U, fake.liveLsb[0]);
  TEST_ASSERT_FALSE(fake.shadowValid[0]);
  TEST_ASSERT_TRUE(runWake(driver).ok());
  TEST_ASSERT_EQUAL_HEX8(0x00U, fake.unreadMask);

  const OperationResult result =
      acquire(driver, channelBit(Channel::CH0), 14000U);
  const ChannelSample& sample = result.sampleBatch.channel[0];
  TEST_ASSERT_EQUAL_HEX32(0U, sample.rawCount28);
  TEST_ASSERT_TRUE(
      hasSampleQuality(sample.quality, SampleQualityFlag::STALE));
  TEST_ASSERT_FALSE(
      hasSampleQuality(sample.quality, SampleQualityFlag::UNDER_RANGE));
  TEST_ASSERT_FALSE(
      hasSampleQuality(sample.quality, SampleQualityFlag::OVER_RANGE));
  TEST_ASSERT_FALSE(result.sampleBatch.validChannels.contains(Channel::CH0));
  TEST_ASSERT_FALSE(result.sampleBatch.errorChannels.contains(Channel::CH0));

  struct StaleCrossedRangeCase {
    uint16_t msb;
    uint16_t lsb;
    SampleQualityFlag expected;
    SampleQualityFlag rejected;
  };
  static constexpr StaleCrossedRangeCase CROSSED_RANGE_CASES[] = {
      {cmd::MASK_DATA_ERR_OR, 0U, SampleQualityFlag::OVER_RANGE,
       SampleQualityFlag::UNDER_RANGE},
      {static_cast<uint16_t>(cmd::MASK_DATA_ERR_UR | 0x0FFFU), 0xFFFFU,
       SampleQualityFlag::UNDER_RANGE, SampleQualityFlag::OVER_RANGE},
  };
  for (uint8_t index = 0U;
       index < sizeof(CROSSED_RANGE_CASES) / sizeof(CROSSED_RANGE_CASES[0]);
       ++index) {
    FakeLdc161xDevice crossedFake;
    LDC161x::LDC161x crossedDriver;
    Config crossedConfig = makeConfig(crossedFake);
    initializeAndWake(crossedDriver, crossedFake, crossedConfig);
    crossedFake.liveMsb[0] = CROSSED_RANGE_CASES[index].msb;
    crossedFake.liveLsb[0] = CROSSED_RANGE_CASES[index].lsb;
    const OperationResult crossedResult = acquire(
        crossedDriver, channelBit(Channel::CH0), 14001U + index);
    const ChannelSample& crossedSample = crossedResult.sampleBatch.channel[0];
    TEST_ASSERT_TRUE(
        hasSampleQuality(crossedSample.quality, SampleQualityFlag::STALE));
    TEST_ASSERT_TRUE(hasSampleQuality(crossedSample.quality,
                                      CROSSED_RANGE_CASES[index].expected));
    TEST_ASSERT_FALSE(hasSampleQuality(crossedSample.quality,
                                       CROSSED_RANGE_CASES[index].rejected));
  }
}

void sleepWithStaleUnread(LDC161x::LDC161x& driver, FakeLdc161xDevice& fake,
                         uint8_t channelCount) {
  for (uint8_t ch = 0; ch < channelCount; ++ch) {
    fake.injectConversion(ch, 0x00200000U + ch);
  }
  TEST_ASSERT_TRUE(driver.sleep().ok());
  TEST_ASSERT_EQUAL_HEX8(static_cast<uint8_t>((1U << channelCount) - 1U),
                         fake.unreadMask);
  fake.clearIo();
}

void test_wake_drains_stale_unread_before_waking_for_both_variants() {
  static constexpr DeviceVariant VARIANTS[] = {DeviceVariant::LDC1612,
                                               DeviceVariant::LDC1614};
  for (DeviceVariant variant : VARIANTS) {
    const uint8_t channelCount = variant == DeviceVariant::LDC1614 ? 4U : 2U;
    FakeLdc161xDevice fake;
    LDC161x::LDC161x driver;
    Config config = makeConfig(fake, variant, true);
    initializeAndWake(driver, fake, config);
    sleepWithStaleUnread(driver, fake, channelCount);

    TEST_ASSERT_TRUE(driver.startWake(0xBEEFU, DEADLINE_MS).inProgress());
    TEST_ASSERT_EQUAL_UINT16(0U, fake.transferCalls);
    TEST_ASSERT_TRUE(driver.poll(NOW_MS, 0U).inProgress());
    TEST_ASSERT_EQUAL_UINT16(0U, fake.transferCalls);
    for (uint8_t transfer = 0; transfer < wakeTransfers(variant); ++transfer) {
      const bool drain = transfer < 2U * channelCount;
      const uint8_t drainChannel = static_cast<uint8_t>(transfer / 2U);
      const uint8_t drainReg = (transfer % 2U) == 0U
                                   ? cmd::regDataMsb(drainChannel)
                                   : cmd::regDataLsb(drainChannel);
      const ExpectedStage expected =
          drain ? ExpectedStage{JobPhase::DRAIN_STALE_DATA, drainReg,
                                static_cast<Channel>(drainChannel)}
                : ExpectedStage{JobPhase::WRITE_FINAL_CONFIG, cmd::REG_CONFIG,
                                Channel::NONE};
      assertStage(expected, driver.jobProgress());
      TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AppliedConfigState::APPLIED_SLEEPING),
                              static_cast<uint8_t>(driver.appliedConfigState()));
      const Status status = driver.poll(NOW_MS, 1U);
      TEST_ASSERT_EQUAL_UINT16(transfer + 1U, fake.transferCalls);
      const FakeLdc161xDevice::Transfer& logged = fake.transferLog[transfer];
      TEST_ASSERT_EQUAL_HEX8(expected.reg, logged.reg);
      if (drain) {
        TEST_ASSERT_TRUE(status.inProgress());
        TEST_ASSERT_EQUAL_UINT8(
            static_cast<uint8_t>(FakeLdc161xDevice::TransferKind::READ),
            static_cast<uint8_t>(logged.kind));
        // The chip is asleep: DATA reads as zero and only its flag clears.
        // Each MSB read clears one channel's flag; its LSB read completes the
        // pair and leaves no LSB pending.
        TEST_ASSERT_EQUAL_HEX16(0U, logged.value);
        TEST_ASSERT_EQUAL_HEX8(
            static_cast<uint8_t>(((1U << channelCount) - 1U) &
                                 ~((1U << (drainChannel + 1U)) - 1U)),
            fake.unreadMask);
        TEST_ASSERT_EQUAL((transfer % 2U) == 0U,
                          fake.lsbPending[drainChannel]);
      } else {
        TEST_ASSERT_TRUE(status.ok());
        TEST_ASSERT_EQUAL_UINT8(
            static_cast<uint8_t>(FakeLdc161xDevice::TransferKind::WRITE),
            static_cast<uint8_t>(logged.kind));
        TEST_ASSERT_EQUAL_HEX16(0U,
                                logged.value & cmd::MASK_CFG_SLEEP_MODE_EN);
      }
    }
    TEST_ASSERT_FALSE(driver.jobProgress().active);
    const OperationResult woken = takeResult(driver);
    assertKind(JobKind::WAKE, woken);
    assertOutcome(TerminalOutcome::SUCCESS, woken);
    TEST_ASSERT_EQUAL_UINT64(0xBEEFU, woken.operationId);
    TEST_ASSERT_FALSE(woken.hasSampleBatch);
    TEST_ASSERT_TRUE(hasEffect(woken.effects, EffectFlag::READ_SIDE_EFFECTS));
    TEST_ASSERT_TRUE(hasEffect(woken.effects, EffectFlag::PARTIAL_WRITE));
    TEST_ASSERT_EQUAL_UINT8(wakeTransfers(variant),
                            woken.finalProgress.completedTransfers);
    TEST_ASSERT_EQUAL_UINT8(wakeTransfers(variant),
                            woken.finalProgress.maximumTransfers);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AppliedConfigState::APPLIED_ACTIVE),
                            static_cast<uint8_t>(driver.appliedConfigState()));

    // Before the first conversion after wake, no channel is fresh and the
    // sleep-cleared zero is reported as stale, not as an under-range sample.
    const ChannelMask all = config.channels;
    const OperationResult beforeConversion = acquire(driver, all, 0xC001U);
    TEST_ASSERT_EQUAL_HEX8(0U, beforeConversion.sampleBatch.statusBefore.unreadChannels.bits);
    TEST_ASSERT_EQUAL_HEX8(0U, beforeConversion.sampleBatch.freshChannels.bits);
    TEST_ASSERT_EQUAL_HEX8(0U, beforeConversion.sampleBatch.validChannels.bits);
    for (uint8_t ch = 0; ch < channelCount; ++ch) {
      const ChannelSample& sample = beforeConversion.sampleBatch.channel[ch];
      TEST_ASSERT_EQUAL_HEX32(0U, sample.rawCount28);
      TEST_ASSERT_TRUE(hasSampleQuality(sample.quality, SampleQualityFlag::STALE));
      TEST_ASSERT_FALSE(
          hasSampleQuality(sample.quality, SampleQualityFlag::UNDER_RANGE));
    }

    // The first completed conversion is fresh and valid.
    for (uint8_t ch = 0; ch < channelCount; ++ch) {
      fake.injectConversion(ch, 0x00210000U + ch);
    }
    const OperationResult afterConversion = acquire(driver, all, 0xC002U);
    TEST_ASSERT_EQUAL_HEX8(all.bits, afterConversion.sampleBatch.freshChannels.bits);
    TEST_ASSERT_EQUAL_HEX8(all.bits, afterConversion.sampleBatch.validChannels.bits);
    TEST_ASSERT_EQUAL_HEX32(0x00210000U,
                            afterConversion.sampleBatch.channel[0].rawCount28);
  }
}

void test_wake_drain_pairs_keep_the_low_word_of_later_samples() {
  // Bench model (see FakeLdc161xDevice): an MSB read without its LSB read,
  // followed by conversions that overwrite an unread result, clears the LSB.
  FakeLdc161xDevice msbOnly;
  msbOnly.injectConversion(0U, 0x00200000U);
  (void)directRead(msbOnly, cmd::REG_DATA0_MSB);
  msbOnly.injectConversion(0U, 0x0021ABCDU);
  msbOnly.injectConversion(0U, 0x0021ABCEU);
  TEST_ASSERT_EQUAL_HEX16(0x0021U, directRead(msbOnly, cmd::REG_DATA0_MSB));
  TEST_ASSERT_EQUAL_HEX16(0x0000U, directRead(msbOnly, cmd::REG_DATA0_LSB));

  // The wake job reads each pair, so samples taken after several unread
  // conversions keep their low word.
  FakeLdc161xDevice fake;
  LDC161x::LDC161x driver;
  Config config = makeConfig(fake, DeviceVariant::LDC1612, true);
  initializeAndWake(driver, fake, config);
  sleepWithStaleUnread(driver, fake, 2U);
  TEST_ASSERT_TRUE(runWake(driver, 0xB0B0U).ok());
  TEST_ASSERT_FALSE(fake.lsbPending[0]);
  TEST_ASSERT_FALSE(fake.lsbPending[1]);
  for (uint8_t conversion = 0; conversion < 3U; ++conversion) {
    fake.injectConversion(0U, 0x0021ABC0U + conversion);
    fake.injectConversion(1U, 0x0022ABC0U + conversion);
  }
  const OperationResult result = acquire(driver, config.channels, 0xB0B1U);
  TEST_ASSERT_EQUAL_HEX32(0x0021ABC2U, result.sampleBatch.channel[0].rawCount28);
  TEST_ASSERT_EQUAL_HEX32(0x0022ABC2U, result.sampleBatch.channel[1].rawCount28);
  TEST_ASSERT_EQUAL_HEX8(0x03U, result.sampleBatch.validChannels.bits);
}

void test_wake_start_rules_failures_cancel_and_deadline_leave_chip_asleep() {
  FakeLdc161xDevice fake;
  LDC161x::LDC161x driver;
  Config config = makeConfig(fake, DeviceVariant::LDC1612, true);

  assertCode(Err::NOT_BOUND, driver.startWake(1U, DEADLINE_MS));
  TEST_ASSERT_TRUE(driver.bind(config).ok());
  assertCode(Err::CONFIG_DIRTY, driver.startWake(1U, DEADLINE_MS));
  TEST_ASSERT_EQUAL_UINT16(0U, fake.transferCalls);
  driver.end();
  initialize(driver, fake, config);
  assertCode(Err::INVALID_PARAM, driver.startWake(0U, DEADLINE_MS));
  TEST_ASSERT_TRUE(driver.startApplyConfig(2U, DEADLINE_MS).inProgress());
  assertCode(Err::BUSY, driver.startWake(3U, DEADLINE_MS));
  TEST_ASSERT_TRUE(pollToTerminal(driver).ok());
  (void)takeResult(driver);

  // Already active: OK with no job, no result and no I2C.
  TEST_ASSERT_TRUE(runWake(driver).ok());
  fake.clearIo();
  TEST_ASSERT_TRUE(driver.startWake(4U, DEADLINE_MS).ok());
  TEST_ASSERT_FALSE(driver.jobProgress().active);
  TEST_ASSERT_FALSE(driver.resultAvailable());
  TEST_ASSERT_EQUAL_UINT16(0U, fake.transferCalls);

  // A failed drain read stops before the CONFIG write: the chip stays asleep
  // and trusted, with no configuration fault.
  for (uint8_t failAt = 1U; failAt <= 4U; ++failAt) {
    sleepWithStaleUnread(driver, fake, 2U);
    const uint16_t sleepingConfig = fake.reg[cmd::REG_CONFIG];
    fake.failOnTransfer(failAt, Status::Error(Err::I2C_TIMEOUT, "drain", -9));
    assertCode(Err::I2C_TIMEOUT, runWake(driver, 10U + failAt));
    TEST_ASSERT_EQUAL_UINT16(failAt, fake.transferCalls);
    TEST_ASSERT_EQUAL_HEX16(sleepingConfig, fake.reg[cmd::REG_CONFIG]);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AppliedConfigState::APPLIED_SLEEPING),
                            static_cast<uint8_t>(driver.appliedConfigState()));
    TEST_ASSERT_FALSE(driver.configFault().valid);
    fake.clearIo();
    TEST_ASSERT_TRUE(runWake(driver, 20U + failAt).ok());
    TEST_ASSERT_EQUAL_HEX8(0U, fake.unreadMask);
  }

  // Cancellation and deadline expiry are bus-silent and leave the chip asleep.
  sleepWithStaleUnread(driver, fake, 2U);
  TEST_ASSERT_TRUE(driver.startWake(30U, DEADLINE_MS).inProgress());
  TEST_ASSERT_TRUE(driver.poll(NOW_MS, 1U).inProgress());
  TEST_ASSERT_TRUE(driver.cancelJob().ok());
  TEST_ASSERT_EQUAL_UINT16(1U, fake.transferCalls);
  OperationResult cancelled = takeResult(driver);
  assertKind(JobKind::WAKE, cancelled);
  assertOutcome(TerminalOutcome::CANCELLED, cancelled);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AppliedConfigState::APPLIED_SLEEPING),
                          static_cast<uint8_t>(driver.appliedConfigState()));

  TEST_ASSERT_TRUE(driver.startWake(31U, NOW_MS + 5U).inProgress());
  TEST_ASSERT_TRUE(driver.poll(NOW_MS, 1U).inProgress());
  const uint16_t beforeExpiry = fake.transferCalls;
  assertCode(Err::TIMEOUT, driver.poll(NOW_MS + 5U, 255U));
  TEST_ASSERT_EQUAL_UINT16(beforeExpiry, fake.transferCalls);
  OperationResult expired = takeResult(driver);
  assertOutcome(TerminalOutcome::TIMED_OUT, expired);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AppliedConfigState::APPLIED_SLEEPING),
                          static_cast<uint8_t>(driver.appliedConfigState()));
  TEST_ASSERT_FALSE(driver.configFault().valid);
  TEST_ASSERT_TRUE(runWake(driver, 32U).ok());
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AppliedConfigState::APPLIED_ACTIVE),
                          static_cast<uint8_t>(driver.appliedConfigState()));
}

void test_identity_fence_survives_raw_writes_reset_failures_and_cancellation() {
  {
    FakeLdc161xDevice fake;
    LDC161x::LDC161x driver;
    TEST_ASSERT_TRUE(driver.bind(makeConfig(fake)).ok());
    TEST_ASSERT_TRUE(
        driver.writeRegister16(cmd::REG_RCOUNT0, 0x0123U).ok());
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AppliedConfigState::UNKNOWN),
                            static_cast<uint8_t>(driver.appliedConfigState()));
    const uint16_t before = fake.transferCalls;
    assertCode(Err::CONFIG_DIRTY,
               driver.startApplyConfig(14010U, DEADLINE_MS));
    TEST_ASSERT_EQUAL_UINT16(before, fake.transferCalls);
  }

  {
    FakeLdc161xDevice fake;
    LDC161x::LDC161x driver;
    TEST_ASSERT_TRUE(driver.bind(makeConfig(fake)).ok());
    fake.failOnTransfer(2U, FORCED_READ);
    TEST_ASSERT_TRUE(
        driver.startResetAndReapply(14011U, DEADLINE_MS).inProgress());
    assertCode(FORCED_READ.code, pollToTerminal(driver));
    (void)takeResult(driver);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AppliedConfigState::UNKNOWN),
                            static_cast<uint8_t>(driver.appliedConfigState()));
    assertCode(Err::CONFIG_DIRTY,
               driver.startApplyConfig(14012U, DEADLINE_MS));
  }

  {
    FakeLdc161xDevice fake;
    LDC161x::LDC161x driver;
    TEST_ASSERT_TRUE(driver.bind(makeConfig(fake)).ok());
    TEST_ASSERT_TRUE(
        driver.startResetAndReapply(14013U, DEADLINE_MS).inProgress());
    TEST_ASSERT_TRUE(driver.poll(NOW_MS, 1U).inProgress());
    TEST_ASSERT_TRUE(driver.cancelJob().ok());
    (void)takeResult(driver);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AppliedConfigState::UNKNOWN),
                            static_cast<uint8_t>(driver.appliedConfigState()));
    assertCode(Err::CONFIG_DIRTY,
               driver.startApplyConfig(14014U, DEADLINE_MS));
  }

  {
    FakeLdc161xDevice fake;
    LDC161x::LDC161x driver;
    TEST_ASSERT_TRUE(driver.bind(makeConfig(fake)).ok());
    TEST_ASSERT_TRUE(driver.startInitialize(14015U, DEADLINE_MS).inProgress());
    TEST_ASSERT_TRUE(driver.poll(NOW_MS, 2U).inProgress());
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AppliedConfigState::DIRTY),
                            static_cast<uint8_t>(driver.appliedConfigState()));
    TEST_ASSERT_TRUE(driver.cancelJob().ok());
    (void)takeResult(driver);
    TEST_ASSERT_TRUE(
        driver.startApplyConfig(14016U, DEADLINE_MS).inProgress());
    TEST_ASSERT_TRUE(driver.cancelJob().ok());
  }
}

void test_ldc1612_binding_rejects_ldc1614_only_registers_and_masks() {
  FakeLdc161xDevice fake;
  LDC161x::LDC161x driver;
  Config config = makeConfig(fake, DeviceVariant::LDC1612, true);
  initializeAndWake(driver, fake, config);
  fake.clearIo();

  static constexpr uint8_t LDC1614_ONLY[] = {
      cmd::REG_RCOUNT2, cmd::REG_RCOUNT3,
      cmd::REG_OFFSET2, cmd::REG_OFFSET3,
      cmd::REG_SETTLECOUNT2, cmd::REG_SETTLECOUNT3,
      cmd::REG_CLOCK_DIVIDERS2, cmd::REG_CLOCK_DIVIDERS3,
      cmd::REG_DRIVE_CURRENT2, cmd::REG_DRIVE_CURRENT3,
  };
  for (uint8_t reg : LDC1614_ONLY) {
    uint16_t raw = 0xFFFFU;
    assertCode(Err::INVALID_PARAM, driver.readRegister16(reg, raw));
    TEST_ASSERT_EQUAL_HEX16(0U, raw);
    assertCode(Err::INVALID_PARAM,
               driver.writeRegister16(reg, 0x1234U));
  }
  uint16_t raw = 0xFFFFU;
  assertCode(Err::INVALID_PARAM,
             driver.readRegister16(cmd::REG_DATA3_LSB, raw));
  TEST_ASSERT_EQUAL_HEX16(0U, raw);
  assertCode(Err::INVALID_PARAM,
             driver.startAcquire(ChannelMask{0x0FU}, 14020U, DEADLINE_MS));
  assertCode(Err::INVALID_PARAM,
             driver.startAcquire(ChannelMask{0x04U}, 14021U, DEADLINE_MS));
  assertCode(Err::INVALID_PARAM,
             driver.startAcquire(ChannelMask{}, 14022U, DEADLINE_MS));
  TEST_ASSERT_EQUAL_UINT16(0U, fake.transferCalls);
  TEST_ASSERT_EQUAL_UINT8(
      static_cast<uint8_t>(AppliedConfigState::APPLIED_ACTIVE),
      static_cast<uint8_t>(driver.appliedConfigState()));
}

void test_dirty_unknown_invalidation_rejects_acquire_and_matching_return_replays_all() {
  FakeLdc161xDevice fake;
  LDC161x::LDC161x driver;
  Config config = makeConfig(fake, DeviceVariant::LDC1614);
  initializeAndWake(driver, fake, config);
  fake.clearIo();

  const Status brownout = Status::Error(Err::I2C_BUS, "owner observed brownout", -99123);
  driver.invalidateAppliedState(brownout);
  TEST_ASSERT_EQUAL_UINT16(0, fake.transferCalls);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AppliedConfigState::UNKNOWN),
                          static_cast<uint8_t>(driver.appliedConfigState()));
  TEST_ASSERT_TRUE(driver.configFault().valid);
  TEST_ASSERT_EQUAL_INT32(brownout.detail, driver.configFault().cause.detail);
  assertCode(Err::CONFIG_DIRTY,
             driver.startAcquire(channelBit(Channel::CH0), 701, DEADLINE_MS));
  TEST_ASSERT_EQUAL_UINT16(0, fake.transferCalls);

  TEST_ASSERT_TRUE(driver.startInitialize(702, DEADLINE_MS).inProgress());
  TEST_ASSERT_TRUE(pollToTerminal(driver).ok());
  TEST_ASSERT_EQUAL_UINT16(25, fake.transferCalls);
  assertOutcome(TerminalOutcome::SUCCESS, takeResult(driver));
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AppliedConfigState::APPLIED_SLEEPING),
                          static_cast<uint8_t>(driver.appliedConfigState()));
}

void test_update_rebind_end_and_repeated_lifecycle_are_zero_i2c_and_revisioned() {
  FakeLdc161xDevice first;
  FakeLdc161xDevice second;
  LDC161x::LDC161x driver;
  Config firstConfig = makeConfig(first);
  initialize(driver, first, firstConfig);
  TEST_ASSERT_TRUE(runWake(driver).ok());
  first.clearIo();

  Config forbiddenWhileActive = firstConfig;
  forbiddenWhileActive.channel[0].rcount++;
  const uint32_t activeRevision = driver.configRevision();
  assertCode(Err::BUSY, driver.updateDesiredConfig(forbiddenWhileActive));
  TEST_ASSERT_EQUAL_UINT16(0, first.transferCalls);
  TEST_ASSERT_EQUAL_UINT32(activeRevision, driver.configRevision());
  TEST_ASSERT_TRUE(driver.sleep().ok());
  first.clearIo();

  Config invalid = firstConfig;
  invalid.channel[0].driveCurrentCode = 0xFF;
  const uint32_t originalRevision = driver.configRevision();
  assertCode(Err::INVALID_CONFIG, driver.updateDesiredConfig(invalid));
  TEST_ASSERT_EQUAL_UINT16(0, first.transferCalls);
  TEST_ASSERT_EQUAL_UINT32(originalRevision, driver.configRevision());

  Config changedBinding = firstConfig;
  changedBinding.i2cUser = &second;
  assertCode(Err::INVALID_CONFIG, driver.updateDesiredConfig(changedBinding));
  changedBinding = firstConfig;
  changedBinding.i2cAddress = I2cAddress::ADDR_VDD;
  assertCode(Err::INVALID_CONFIG, driver.updateDesiredConfig(changedBinding));
  changedBinding = firstConfig;
  changedBinding.variant = DeviceVariant::LDC1614;
  changedBinding.channel[2] = changedBinding.channel[0];
  changedBinding.channel[3] = changedBinding.channel[0];
  assertCode(Err::INVALID_CONFIG, driver.updateDesiredConfig(changedBinding));
  TEST_ASSERT_EQUAL_UINT16(0, first.transferCalls);
  TEST_ASSERT_EQUAL_UINT16(0, second.transferCalls);
  TEST_ASSERT_EQUAL_UINT32(originalRevision, driver.configRevision());

  Config changed = firstConfig;
  changed.channel[0].rcount++;
  const uint32_t beforeRevision = driver.configRevision();
  TEST_ASSERT_TRUE(driver.updateDesiredConfig(changed).ok());
  TEST_ASSERT_EQUAL_UINT16(0, first.transferCalls);
  TEST_ASSERT_EQUAL_UINT32(beforeRevision + 1U, driver.configRevision());
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AppliedConfigState::DIRTY),
                          static_cast<uint8_t>(driver.appliedConfigState()));

  TEST_ASSERT_TRUE(driver.startApplyConfig(801, DEADLINE_MS).inProgress());
  TEST_ASSERT_EQUAL_UINT32(driver.configRevision(),
                           driver.jobProgress().configRevision);
  assertCode(Err::BUSY, driver.updateDesiredConfig(firstConfig));
  TEST_ASSERT_TRUE(driver.cancelJob().ok());
  OperationResult revisioned = takeResult(driver);
  TEST_ASSERT_EQUAL_UINT32(driver.configRevision(), revisioned.configRevision);

  driver.end();
  TEST_ASSERT_EQUAL_UINT16(0, first.transferCalls);
  TEST_ASSERT_FALSE(driver.isBound());
  OperationResult discarded;
  assertCode(Err::RESULT_NOT_READY, driver.takeResult(discarded));

  Config secondConfig = makeConfig(second);
  secondConfig.i2cAddress = I2cAddress::ADDR_VDD;
  second.acceptedAddress = 0x2B;
  TEST_ASSERT_TRUE(driver.bind(secondConfig).ok());
  TEST_ASSERT_EQUAL_UINT16(0, second.transferCalls);
  TEST_ASSERT_TRUE(driver.startInitialize(802, DEADLINE_MS).inProgress());
  TEST_ASSERT_TRUE(pollToTerminal(driver).ok());
  TEST_ASSERT_EQUAL_UINT16(0, first.transferCalls);
  TEST_ASSERT_EQUAL_UINT16(15, second.transferCalls);
  TEST_ASSERT_EQUAL_HEX8(0x2B, second.transferLog[0].address);
}

void test_owner_safe_single_transfer_and_diagnostic_dirty_contracts() {
  FakeLdc161xDevice fake;
  LDC161x::LDC161x driver;
  Config config = makeConfig(fake);
  initialize(driver, fake, config);
  fake.clearIo();

  TEST_ASSERT_TRUE(runWake(driver).ok());
  const uint16_t wake = wakeTransfers(DeviceVariant::LDC1612);
  TEST_ASSERT_EQUAL_UINT16(wake, fake.transferCalls);
  fake.injectConversion(0, 0x00123456U);
  DeviceStatus status;
  TEST_ASSERT_TRUE(driver.readDeviceStatus(status).ok());
  TEST_ASSERT_EQUAL_UINT16(wake + 1U, fake.transferCalls);
  TEST_ASSERT_TRUE(driver.sleep().ok());
  TEST_ASSERT_EQUAL_UINT16(wake + 2U, fake.transferCalls);

  TEST_ASSERT_TRUE(driver.writeRegister16(cmd::REG_CONFIG, cmd::CONFIG_DEFAULT).ok());
  TEST_ASSERT_EQUAL_UINT16(wake + 3U, fake.transferCalls);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AppliedConfigState::DIRTY),
                          static_cast<uint8_t>(driver.appliedConfigState()));
  const ConfigFault rawFault = driver.configFault();
  TEST_ASSERT_TRUE(rawFault.valid);
  Config revised = driver.config();
  revised.channel[0].rcount++;
  TEST_ASSERT_TRUE(driver.updateDesiredConfig(revised).ok());
  TEST_ASSERT_TRUE(driver.configFault().valid);
  TEST_ASSERT_EQUAL_HEX8(rawFault.registerAddress,
                         driver.configFault().registerAddress);
  TEST_ASSERT_EQUAL_INT32(rawFault.cause.detail,
                          driver.configFault().cause.detail);

  fake.clearIo();
  fake.failOnTransfer(1, FORCED_WRITE, true);
  assertCode(FORCED_WRITE.code,
             driver.writeRegister16(cmd::REG_RCOUNT1, 0x1234));
  const ConfigFault diagnosticFailure = driver.configFault();
  TEST_ASSERT_TRUE(diagnosticFailure.valid);
  TEST_ASSERT_EQUAL_HEX8(cmd::REG_RCOUNT1,
                         diagnosticFailure.registerAddress);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(Channel::CH1),
                          static_cast<uint8_t>(diagnosticFailure.channel));
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(JobPhase::WRITE_RCOUNT),
                          static_cast<uint8_t>(diagnosticFailure.phase));
  TEST_ASSERT_EQUAL_INT32(FORCED_WRITE.detail,
                          diagnosticFailure.cause.detail);

  FakeLdc161xDevice noDrdyFake;
  LDC161x::LDC161x noDrdy;
  Config noDrdyConfig = makeConfig(noDrdyFake);
  noDrdyConfig.errorReporting.dataReady = false;
  initializeAndWake(noDrdy, noDrdyFake, noDrdyConfig);
  noDrdyFake.clearIo();
  bool ready = true;
  DeviceStatus observed;
  assertCode(Err::INVALID_CONFIG, noDrdy.readDataReady(ready, observed));
  TEST_ASSERT_FALSE(ready);
  TEST_ASSERT_EQUAL_UINT16(0, noDrdyFake.transferCalls);

  FakeLdc161xDevice intbFake;
  LDC161x::LDC161x intbDriver;
  Config intbConfig = makeConfig(intbFake);
  intbConfig.intbDisabled = false;
  intbConfig.intbAsserted = FakeLdc161xDevice::readIntb;
  intbConfig.intbUser = &intbFake;
  initializeAndWake(intbDriver, intbFake, intbConfig);
  intbFake.clearIo();
  ready = true;
  observed = DeviceStatus{};
  TEST_ASSERT_TRUE(intbDriver.readDataReady(ready, observed).ok());
  TEST_ASSERT_FALSE(ready);
  TEST_ASSERT_FALSE(observed.observed);
  TEST_ASSERT_EQUAL_UINT16(0, intbFake.transferCalls);
  intbFake.stickyStatusErrors = cmd::MASK_STATUS_ERR_ZC;
  intbFake.errorChannel = 0;
  intbFake.unreadMask = 0;
  intbFake.intbAsserted = true;
  ready = true;
  observed = DeviceStatus{};
  TEST_ASSERT_TRUE(intbDriver.readDataReady(ready, observed).ok());
  TEST_ASSERT_FALSE(ready);
  TEST_ASSERT_TRUE(observed.errorZeroCount);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(Channel::CH0),
                          static_cast<uint8_t>(observed.errorChannel));
  TEST_ASSERT_EQUAL_UINT16(1, intbFake.transferCalls);
  TEST_ASSERT_EQUAL_HEX16(0, intbFake.stickyStatusErrors);
}

void test_single_transfer_boundaries_confirmed_nack_and_lifecycle_cleanup() {
  FakeLdc161xDevice fake;
  LDC161x::LDC161x driver;
  Config config = makeConfig(fake);
  TEST_ASSERT_TRUE(driver.bind(config).ok());

  bool ready = true;
  DeviceStatus observed;
  assertCode(Err::CONFIG_DIRTY, driver.readDataReady(ready, observed));
  TEST_ASSERT_FALSE(ready);
  TEST_ASSERT_EQUAL_UINT16(0U, fake.transferCalls);

  TEST_ASSERT_TRUE(driver.startInitialize(14000U, DEADLINE_MS).inProgress());
  assertCode(Err::BUSY, driver.readDataReady(ready, observed));
  TEST_ASSERT_TRUE(driver.poll(NOW_MS, 3U).inProgress());
  const uint16_t beforeEnd = fake.transferCalls;
  driver.end();
  TEST_ASSERT_EQUAL_UINT16(beforeEnd, fake.transferCalls);
  TEST_ASSERT_FALSE(driver.isBound());
  TEST_ASSERT_FALSE(driver.resultAvailable());

  fake.clearIo();
  TEST_ASSERT_TRUE(driver.bind(config).ok());
  TEST_ASSERT_TRUE(driver.startInitialize(14001U, DEADLINE_MS).inProgress());
  TEST_ASSERT_TRUE(driver.poll(NOW_MS, 3U).inProgress());
  const uint16_t beforeInvalidate = fake.transferCalls;
  driver.invalidateAppliedState(
      Status::Error(Err::I2C_BUS, "owner recovery", -14001));
  TEST_ASSERT_EQUAL_UINT16(beforeInvalidate, fake.transferCalls);
  OperationResult cancelled = takeResult(driver);
  assertOutcome(TerminalOutcome::CANCELLED, cancelled);
  assertCode(Err::CONFIG_DIRTY,
             driver.startAcquire(channelBit(Channel::CH0), 14002U,
                                 DEADLINE_MS));

  driver.end();
  fake.clearIo();
  TEST_ASSERT_TRUE(driver.bind(config).ok());
  TEST_ASSERT_TRUE(driver.startInitialize(14003U, DEADLINE_MS).inProgress());
  TEST_ASSERT_TRUE(pollToTerminal(driver).ok());
  (void)takeResult(driver);
  TEST_ASSERT_TRUE(driver.sleep().ok());
  TEST_ASSERT_EQUAL_UINT16(initTransfers(DeviceVariant::LDC1612),
                           fake.transferCalls);
  TEST_ASSERT_TRUE(runWake(driver).ok());
  const uint16_t woken = static_cast<uint16_t>(
      initTransfers(DeviceVariant::LDC1612) +
      wakeTransfers(DeviceVariant::LDC1612));
  TEST_ASSERT_EQUAL_UINT16(woken, fake.transferCalls);
  fake.injectConversion(0, 0x00123456U);
  ready = false;
  observed = DeviceStatus{};
  TEST_ASSERT_TRUE(driver.readDataReady(ready, observed).ok());
  TEST_ASSERT_TRUE(ready);
  TEST_ASSERT_TRUE(observed.observed);
  TEST_ASSERT_EQUAL_UINT16(woken + 1U, fake.transferCalls);
  // Already awake: no job and no I2C.
  TEST_ASSERT_TRUE(runWake(driver).ok());
  TEST_ASSERT_TRUE(driver.sleep().ok());
  TEST_ASSERT_EQUAL_UINT16(woken + 2U, fake.transferCalls);
  TEST_ASSERT_TRUE(driver.sleep().ok());

  fake.reg[cmd::REG_DRIVE_CURRENT1] =
      static_cast<uint16_t>(0x1BU << cmd::BIT_INIT_IDRIVE);
  uint8_t initDrive = 0xFFU;
  TEST_ASSERT_TRUE(driver.readInitDriveCurrent(Channel::CH1, initDrive).ok());
  TEST_ASSERT_EQUAL_UINT8(0x1BU, initDrive);
  const uint16_t beforeInvalidChannel = fake.transferCalls;
  assertCode(Err::INVALID_PARAM,
             driver.readInitDriveCurrent(Channel::CH2, initDrive));
  TEST_ASSERT_EQUAL_UINT8(0U, initDrive);
  TEST_ASSERT_EQUAL_UINT16(beforeInvalidChannel, fake.transferCalls);

  uint16_t raw = 0xFFFFU;
  assertCode(Err::INVALID_PARAM,
             driver.readRegister16(cmd::REG_DATA2_MSB, raw));
  TEST_ASSERT_EQUAL_UINT16(0U, raw);
  assertCode(Err::INVALID_PARAM,
             driver.writeRegister16(cmd::REG_STATUS, 0U));
  assertCode(Err::INVALID_PARAM,
             driver.writeRegister16(cmd::REG_MANUFACTURER_ID, 0U));
  TEST_ASSERT_EQUAL_UINT16(beforeInvalidChannel, fake.transferCalls);

  fake.clearIo();
  fake.failOnTransfer(1U, FORCED_READ);
  raw = 0xFFFFU;
  const Status rawReadFailure = driver.readRegister16(cmd::REG_RCOUNT0, raw);
  assertCode(FORCED_READ.code, rawReadFailure);
  TEST_ASSERT_EQUAL_INT32(FORCED_READ.detail, rawReadFailure.detail);
  TEST_ASSERT_EQUAL_UINT16(0U, raw);
  TEST_ASSERT_EQUAL_UINT16(1U, fake.transferCalls);

  fake.acceptedAddress = 0x2BU;
  const uint16_t priorConfig = fake.reg[cmd::REG_CONFIG];
  TEST_ASSERT_TRUE(driver.startApplyConfig(14004U, DEADLINE_MS).inProgress());
  assertCode(Err::I2C_NACK_ADDR, pollToTerminal(driver));
  OperationResult applyNack = takeResult(driver);
  assertOutcome(TerminalOutcome::FAILED, applyNack);
  TEST_ASSERT_EQUAL_UINT8(0U, applyNack.effects);
  TEST_ASSERT_FALSE(applyNack.configFault.valid);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AppliedConfigState::APPLIED_SLEEPING),
                          static_cast<uint8_t>(driver.appliedConfigState()));
  assertCode(Err::I2C_NACK_ADDR, runWake(driver));
  TEST_ASSERT_EQUAL_HEX16(priorConfig, fake.reg[cmd::REG_CONFIG]);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AppliedConfigState::APPLIED_SLEEPING),
                          static_cast<uint8_t>(driver.appliedConfigState()));
  TEST_ASSERT_FALSE(driver.configFault().valid);

  fake.acceptedAddress = 0x2AU;
  fake.clearIo();
  // Transfers 1-2 drain DATA0/DATA1; transfer 3 is the waking CONFIG write.
  fake.failOnTransfer(wakeTransfers(DeviceVariant::LDC1612), FORCED_WRITE,
                      true);
  assertCode(FORCED_WRITE.code, runWake(driver));
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AppliedConfigState::DIRTY),
                          static_cast<uint8_t>(driver.appliedConfigState()));
  TEST_ASSERT_TRUE(hasEffect(driver.configFault().effects,
                             EffectFlag::INDETERMINATE_WRITE));

  FakeLdc161xDevice partialNackFake;
  LDC161x::LDC161x partialNackDriver;
  Config partialNackConfig = makeConfig(partialNackFake);
  initialize(partialNackDriver, partialNackFake, partialNackConfig);
  partialNackFake.clearIo();
  partialNackFake.failOnTransfer(
      2U, Status::Error(Err::I2C_NACK_ADDR, "forced address NACK", 0x2A));
  TEST_ASSERT_TRUE(
      partialNackDriver.startApplyConfig(14005U, DEADLINE_MS).inProgress());
  assertCode(Err::I2C_NACK_ADDR, pollToTerminal(partialNackDriver));
  OperationResult partialNack = takeResult(partialNackDriver);
  TEST_ASSERT_TRUE(hasEffect(partialNack.effects, EffectFlag::PARTIAL_WRITE));
  TEST_ASSERT_FALSE(
      hasEffect(partialNack.effects, EffectFlag::INDETERMINATE_WRITE));
  assertFaultStage(configStage(DeviceVariant::LDC1612, 2U),
                   partialNack.configFault);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AppliedConfigState::DIRTY),
                          static_cast<uint8_t>(
                              partialNackDriver.appliedConfigState()));

  FakeLdc161xDevice gpioFake;
  LDC161x::LDC161x gpioDriver;
  Config gpioConfig = makeConfig(gpioFake);
  gpioConfig.intbDisabled = false;
  gpioConfig.intbAsserted = failingIntb;
  initializeAndWake(gpioDriver, gpioFake, gpioConfig);
  gpioFake.clearIo();
  ready = true;
  observed = DeviceStatus{};
  const Status gpioFailure = gpioDriver.readDataReady(ready, observed);
  assertCode(Err::I2C_ERROR, gpioFailure);
  TEST_ASSERT_EQUAL_INT32(-9001, gpioFailure.detail);
  TEST_ASSERT_FALSE(ready);
  TEST_ASSERT_EQUAL_UINT16(0U, gpioFake.transferCalls);
}

void test_transport_stats_are_diagnostic_only_and_failures_never_suppress_requests() {
  FakeLdc161xDevice fake;
  LDC161x::LDC161x driver;
  Config config = makeConfig(fake);
  initializeAndWake(driver, fake, config);
  fake.clearIo();
  for (uint8_t attempt = 1; attempt <= 6U; ++attempt) {
    fake.failOnTransfer(attempt, FORCED_READ);
    DeviceStatus status;
    assertCode(FORCED_READ.code, driver.readDeviceStatus(status));
  }
  const TransportStats stats = driver.transportStats();
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32(6, stats.totalFailures);
  TEST_ASSERT_EQUAL_INT32(FORCED_READ.detail, stats.lastStatus.detail);

  fake.failTransfer = 0;
  DeviceStatus status;
  TEST_ASSERT_TRUE(driver.readDeviceStatus(status).ok());
  TEST_ASSERT_EQUAL_UINT16(7, fake.transferCalls);
}

void test_pure_error_status_frequency_and_timing_helpers_cover_boundaries() {
  const uint16_t allMask = LDC161x::LDC161x::encodeErrorReporting(ErrorReporting::all());
  TEST_ASSERT_EQUAL_HEX16(cmd::MASK_ERRCFG_ALLOWED, allMask);
  const uint16_t individualMasks[] = {
      cmd::MASK_ERRCFG_UR_ERR2OUT, cmd::MASK_ERRCFG_OR_ERR2OUT,
      cmd::MASK_ERRCFG_WD_ERR2OUT, cmd::MASK_ERRCFG_AH_ERR2OUT,
      cmd::MASK_ERRCFG_AL_ERR2OUT, cmd::MASK_ERRCFG_UR_ERR2INT,
      cmd::MASK_ERRCFG_OR_ERR2INT, cmd::MASK_ERRCFG_WD_ERR2INT,
      cmd::MASK_ERRCFG_AH_ERR2INT, cmd::MASK_ERRCFG_AL_ERR2INT,
      cmd::MASK_ERRCFG_ZC_ERR2INT, cmd::MASK_ERRCFG_DRDY_2INT};
  for (uint8_t index = 0; index < 12U; ++index) {
    ErrorReporting reporting{};
    switch (index) {
      case 0: reporting.dataUnderRange = true; break;
      case 1: reporting.dataOverRange = true; break;
      case 2: reporting.dataWatchdog = true; break;
      case 3: reporting.dataAmplitudeHigh = true; break;
      case 4: reporting.dataAmplitudeLow = true; break;
      case 5: reporting.statusUnderRange = true; break;
      case 6: reporting.statusOverRange = true; break;
      case 7: reporting.statusWatchdog = true; break;
      case 8: reporting.statusAmplitudeHigh = true; break;
      case 9: reporting.statusAmplitudeLow = true; break;
      case 10: reporting.statusZeroCount = true; break;
      default: reporting.dataReady = true; break;
    }
    TEST_ASSERT_EQUAL_HEX16(
        individualMasks[index],
        LDC161x::LDC161x::encodeErrorReporting(reporting));
  }

  uint16_t nominalMicroamps = 0;
  TEST_ASSERT_TRUE(LDC161x::LDC161x::nominalDriveCurrentMicroamps(
                       DriveCurrentCode{0}, nominalMicroamps)
                       .ok());
  TEST_ASSERT_EQUAL_UINT16(16, nominalMicroamps);
  TEST_ASSERT_TRUE(LDC161x::LDC161x::nominalDriveCurrentMicroamps(
                       DriveCurrentCode{cmd::IDRIVE_MAX}, nominalMicroamps)
                       .ok());
  TEST_ASSERT_EQUAL_UINT16(1563, nominalMicroamps);
  nominalMicroamps = 0xFFFFU;
  assertCode(Err::INVALID_PARAM,
             LDC161x::LDC161x::nominalDriveCurrentMicroamps(
                 DriveCurrentCode{static_cast<uint8_t>(cmd::IDRIVE_MAX + 1U)},
                 nominalMicroamps));
  TEST_ASSERT_EQUAL_UINT16(0, nominalMicroamps);

  const uint16_t rawStatus = static_cast<uint16_t>(
      (2U << cmd::BIT_STATUS_ERR_CHAN) | cmd::MASK_STATUS_ERR_UR |
      cmd::MASK_STATUS_ERR_ZC | cmd::MASK_STATUS_DRDY |
      cmd::MASK_STATUS_UNREADCONV2);
  const DeviceStatus decoded = LDC161x::LDC161x::decodeDeviceStatus(rawStatus);
  TEST_ASSERT_TRUE(decoded.observed);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(Channel::CH2),
                          static_cast<uint8_t>(decoded.errorChannel));
  TEST_ASSERT_TRUE(decoded.errorUnderRange);
  TEST_ASSERT_TRUE(decoded.errorZeroCount);
  TEST_ASSERT_TRUE(decoded.dataReady);
  TEST_ASSERT_TRUE(decoded.unreadChannels.contains(Channel::CH2));

  FakeLdc161xDevice fake;
  Config config = makeConfig(fake, DeviceVariant::LDC1612, true);
  double frequency = -1.0;
  TEST_ASSERT_TRUE(LDC161x::LDC161x::calculateSensorFrequencyHz(
      config, Channel::CH0, 0x08000000U, frequency).ok());
  TEST_ASSERT_TRUE(frequency >= 10749999.999 && frequency <= 10750000.001);
  double nextFrequency = 0.0;
  TEST_ASSERT_TRUE(LDC161x::LDC161x::calculateSensorFrequencyHz(
      config, Channel::CH0, 0x08000001U, nextFrequency).ok());
  TEST_ASSERT_TRUE(nextFrequency > frequency);

  double endpointFrequency = -1.0;
  TEST_ASSERT_TRUE(LDC161x::LDC161x::calculateSensorFrequencyHz(
      config, Channel::CH0, 0U, endpointFrequency).ok());
  TEST_ASSERT_TRUE(endpointFrequency == 0.0);
  TEST_ASSERT_TRUE(LDC161x::LDC161x::calculateSensorFrequencyHz(
      config, Channel::CH0, 0x0FFFFFFFU, endpointFrequency).ok());
  TEST_ASSERT_TRUE(endpointFrequency > 21499999.0 &&
                   endpointFrequency < 21500001.0);
  endpointFrequency = 123.0;
  assertCode(Err::INVALID_PARAM,
             LDC161x::LDC161x::calculateSensorFrequencyHz(
                 config, Channel::CH0, 0x10000000U, endpointFrequency));
  TEST_ASSERT_TRUE(endpointFrequency == 0.0);

  Config finDividerConfig = config;
  finDividerConfig.channel[0].finDivider = 2U;
  double dividedInputFrequency = 0.0;
  TEST_ASSERT_TRUE(LDC161x::LDC161x::calculateSensorFrequencyHz(
      finDividerConfig, Channel::CH0, 0x04000000U,
      dividedInputFrequency).ok());
  TEST_ASSERT_TRUE(dividedInputFrequency >= 10749999.999 &&
                   dividedInputFrequency <= 10750000.001);

  Config offsetConfig = config;
  offsetConfig.channel[0].offset = 1;
  double offsetFrequency = 0.0;
  TEST_ASSERT_TRUE(LDC161x::LDC161x::calculateSensorFrequencyHz(
      offsetConfig, Channel::CH0, 0x08000000U, offsetFrequency).ok());
  TEST_ASSERT_TRUE(offsetFrequency > frequency);

  Config invalidClock = config;
  invalidClock.referenceClock.frequencyHz = 0;
  frequency = 123.0;
  assertCode(Err::INVALID_CONFIG,
             LDC161x::LDC161x::calculateSensorFrequencyHz(
                 invalidClock, Channel::CH0, 1, frequency));
  TEST_ASSERT_TRUE(frequency == 0.0);
  assertCode(Err::INVALID_PARAM,
             LDC161x::LDC161x::calculateSensorFrequencyHz(
                 config, Channel::CH3, 1, frequency));

  FrameTiming one;
  TEST_ASSERT_TRUE(LDC161x::LDC161x::estimateFrameTiming(
      config, channelBit(Channel::CH0), one).ok());
  TEST_ASSERT_EQUAL_UINT8(4, one.acquisitionTransfers);
  TEST_ASSERT_TRUE(one.wakeAndSettleUs > 0);
  TEST_ASSERT_TRUE(one.conversionUs > 0);
  TEST_ASSERT_TRUE(one.sequentialFrameUs >= one.conversionUs);

  FrameTiming two;
  TEST_ASSERT_TRUE(LDC161x::LDC161x::estimateFrameTiming(
      config, ChannelMask{0x03}, two).ok());
  TEST_ASSERT_EQUAL_UINT8(6, two.acquisitionTransfers);
  TEST_ASSERT_EQUAL_UINT64(two.sequentialFrameUs, one.sequentialFrameUs);

  Config externalTiming = makeConfig(fake);
  externalTiming.referenceClock =
      {RefClkSrc::EXTERNAL_CLOCK, 40000000U, 0U};
  FrameTiming external;
  TEST_ASSERT_TRUE(LDC161x::LDC161x::estimateFrameTiming(
      externalTiming, channelBit(Channel::CH0), external).ok());
  // Wake uses the 35 MHz fINT lower bound, while settle/conversion/switch use
  // the configured 20 MHz channel reference after FREF_DIVIDER=2.
  TEST_ASSERT_EQUAL_UINT64(473, external.wakeAndSettleUs);
  TEST_ASSERT_EQUAL_UINT64(103, external.conversionUs);
  TEST_ASSERT_EQUAL_UINT64(577, external.sequentialFrameUs);

  FrameTiming invalidTiming;
  assertCode(Err::INVALID_PARAM, LDC161x::LDC161x::estimateFrameTiming(
                                     config, ChannelMask{}, invalidTiming));
  assertCode(Err::INVALID_PARAM, LDC161x::LDC161x::estimateFrameTiming(
                                     config, ChannelMask{0x80}, invalidTiming));

  Config internalTypical = makeConfig(fake);
  internalTypical.referenceClock =
      {RefClkSrc::INTERNAL, 43400000U, 0U};
  FrameTiming conservative;
  TEST_ASSERT_TRUE(LDC161x::LDC161x::estimateFrameTiming(
      internalTypical, channelBit(Channel::CH0), conservative).ok());
  TEST_ASSERT_EQUAL_UINT64(473, conservative.wakeAndSettleUs);
  TEST_ASSERT_EQUAL_UINT64(118, conservative.conversionUs);
  TEST_ASSERT_EQUAL_UINT64(592, conservative.sequentialFrameUs);
}

void test_exact_divider_ratios_preserve_strict_clock_and_offset_boundaries() {
  const DeviceVariant variants[] = {DeviceVariant::LDC1612,
                                    DeviceVariant::LDC1614};
  for (DeviceVariant variant : variants) {
    for (uint8_t multi = 0U; multi < 2U; ++multi) {
      FakeLdc161xDevice fake;
      Config ratio = makeConfig(fake, variant, multi != 0U);
      ratio.referenceClock = {RefClkSrc::EXTERNAL_CLOCK, 20000001U, 0U};
      ratio.deglitch = Deglitch::BW_10MHZ;
      ratio.channel[0].finDivider = 3U;
      ratio.channel[0].frefDivider = 3U;
      ratio.channel[0].expectedSensorMinHz = 5000000U;
      ratio.channel[0].expectedSensorMaxHz = 5000000U;
      // 4 * (5 MHz / 3) < 20,000,001 Hz / 3. Rounding fIN up to
      // whole hertz before comparison incorrectly rejects this profile.
      TEST_ASSERT_TRUE(LDC161x::LDC161x::validateConfig(ratio).ok());
      ratio.referenceClock.frequencyHz = 20000000U;
      assertCode(Err::INVALID_CONFIG,
                 LDC161x::LDC161x::validateConfig(ratio)); // Exact equality.
      ratio.referenceClock.frequencyHz = 19999999U;
      assertCode(Err::INVALID_CONFIG,
                 LDC161x::LDC161x::validateConfig(ratio)); // Above limit.
      ratio.referenceClock = {RefClkSrc::EXTERNAL_CLOCK, 20000001U, 1U};
      assertCode(Err::INVALID_CONFIG,
                 LDC161x::LDC161x::validateConfig(ratio)); // Tolerance crosses.

      Config offset = makeConfig(fake, variant, multi != 0U);
      offset.referenceClock = {RefClkSrc::EXTERNAL_CLOCK, 20000003U, 0U};
      offset.channel[0].finDivider = 3U;
      offset.channel[0].frefDivider = 7U;
      offset.channel[0].offset = 271U;
      offset.channel[0].expectedSensorMinHz = 35444U;
      // The equivalent sensor offset is 35,443.99248 Hz. Rounding fREF
      // upward first gives 35,444.00134 Hz and loses this valid profile.
      TEST_ASSERT_TRUE(LDC161x::LDC161x::validateConfig(offset).ok());
      offset.channel[0].expectedSensorMinHz = 35443U;
      assertCode(Err::INVALID_CONFIG,
                 LDC161x::LDC161x::validateConfig(offset));
      offset.channel[0].expectedSensorMinHz = 35444U;
      offset.referenceClock.tolerancePpm = 1U;
      assertCode(Err::INVALID_CONFIG,
                 LDC161x::LDC161x::validateConfig(offset));
      TEST_ASSERT_EQUAL_UINT16(0U, fake.transferCalls);
    }
  }
}

void test_application_owned_intb_requires_no_driver_gpio_callback() {
  FakeLdc161xDevice fake;
  LDC161x::LDC161x driver;
  Config config = makeConfig(fake);
  config.intbDisabled = false;
  TEST_ASSERT_NULL(config.intbAsserted);
  TEST_ASSERT_TRUE(LDC161x::LDC161x::validateConfig(config).ok());
  initializeAndWake(driver, fake, config);
  TEST_ASSERT_EQUAL_HEX16(0U, fake.reg[cmd::REG_CONFIG] &
                                 cmd::MASK_CFG_INTB_DIS);
  fake.clearIo();

  bool asserted = true;
  assertCode(Err::INVALID_CONFIG, driver.readIntb(asserted));
  TEST_ASSERT_FALSE(asserted);
  TEST_ASSERT_EQUAL_UINT16(0U, fake.transferCalls);
  TEST_ASSERT_EQUAL_UINT16(0U, fake.intbCalls);

  // An application may observe the hardware pin itself and then request an
  // acquisition from its serialized foreground owner, with no GPIO injection.
  fake.injectConversion(0U, 0x00123456U);
  TEST_ASSERT_TRUE(fake.intbAsserted);
  TEST_ASSERT_TRUE(driver.startAcquire(config.channels, 16001U,
                                       DEADLINE_MS).inProgress());
  TEST_ASSERT_TRUE(pollToTerminal(driver).ok());
  const OperationResult acquired = takeResult(driver);
  TEST_ASSERT_TRUE(acquired.hasSampleBatch);
  TEST_ASSERT_EQUAL_HEX8(0x01U, acquired.sampleBatch.freshChannels.bits);
  TEST_ASSERT_TRUE(acquired.sampleBatch.statusBefore.dataReady);
  TEST_ASSERT_EQUAL_UINT16(4U, fake.transferCalls);
  TEST_ASSERT_EQUAL_UINT16(0U, fake.intbCalls);

  fake.clearIo();
  fake.injectConversion(0U, 0x00654321U);
  bool ready = false;
  DeviceStatus observed;
  TEST_ASSERT_TRUE(driver.readDataReady(ready, observed).ok());
  TEST_ASSERT_TRUE(ready);
  TEST_ASSERT_TRUE(observed.observed);
  TEST_ASSERT_TRUE(observed.unreadChannels.contains(Channel::CH0));
  TEST_ASSERT_EQUAL_UINT16(1U, fake.transferCalls);
  TEST_ASSERT_EQUAL_UINT16(0U, fake.intbCalls);
}

void test_clock_offset_mode_and_config_encoding_boundaries() {
  FakeLdc161xDevice fake;
  Config external = makeConfig(fake);
  external.referenceClock = {RefClkSrc::EXTERNAL_CLOCK, 40000000U, 1U};
  LDC161x::LDC161x externalHigh;
  assertCode(Err::INVALID_CONFIG, externalHigh.bind(external));
  external.referenceClock = {RefClkSrc::EXTERNAL_CLOCK, 2000000U, 1U};
  LDC161x::LDC161x externalLow;
  assertCode(Err::INVALID_CONFIG, externalLow.bind(external));

  Config offset = makeConfig(fake);
  offset.referenceClock = {RefClkSrc::EXTERNAL_CLOCK, 20000000U, 0U};
  offset.channel[0].expectedSensorMinHz = 156250U;
  offset.channel[0].offset = 1023U;
  LDC161x::LDC161x below;
  TEST_ASSERT_TRUE(below.bind(offset).ok());
  offset.channel[0].offset = 1024U;
  LDC161x::LDC161x equal;
  assertCode(Err::INVALID_CONFIG, equal.bind(offset));
  offset.channel[0].offset = 1025U;
  LDC161x::LDC161x above;
  assertCode(Err::INVALID_CONFIG, above.bind(offset));

  offset.channel[0].finDivider = 2U;
  offset.channel[0].offset = 511U;
  LDC161x::LDC161x dividedBelow;
  TEST_ASSERT_TRUE(dividedBelow.bind(offset).ok());
  offset.channel[0].offset = 512U;
  LDC161x::LDC161x dividedEqual;
  assertCode(Err::INVALID_CONFIG, dividedEqual.bind(offset));

  for (uint8_t active = 0U; active < 4U; ++active) {
    FakeLdc161xDevice modeFake;
    LDC161x::LDC161x modeDriver;
    Config mode = makeConfig(modeFake, DeviceVariant::LDC1614);
    mode.channels = channelBit(static_cast<Channel>(active));
    mode.activeChannel = static_cast<Channel>(active);
    TEST_ASSERT_TRUE(modeDriver.bind(mode).ok());
    TEST_ASSERT_TRUE(
        modeDriver.startInitialize(15000U + active, DEADLINE_MS).inProgress());
    TEST_ASSERT_TRUE(pollToTerminal(modeDriver).ok());
    (void)takeResult(modeDriver);
    const uint16_t expected = static_cast<uint16_t>(
        0x3C81U | (static_cast<uint16_t>(active) <<
                   cmd::BIT_CFG_ACTIVE_CHAN));
    TEST_ASSERT_EQUAL_HEX16(expected, modeFake.reg[cmd::REG_CONFIG]);
  }

  FakeLdc161xDevice highCurrentFake;
  LDC161x::LDC161x highCurrentDriver;
  Config highCurrent = makeConfig(highCurrentFake, DeviceVariant::LDC1614);
  highCurrent.highCurrentDriveEnabled = true;
  TEST_ASSERT_TRUE(highCurrentDriver.bind(highCurrent).ok());
  TEST_ASSERT_TRUE(
      highCurrentDriver.startInitialize(15010U, DEADLINE_MS).inProgress());
  TEST_ASSERT_TRUE(pollToTerminal(highCurrentDriver).ok());
  (void)takeResult(highCurrentDriver);
  TEST_ASSERT_TRUE((highCurrentFake.reg[cmd::REG_CONFIG] &
                    cmd::MASK_CFG_HIGH_CURRENT_DRV) != 0U);

  FakeLdc161xDevice threeFake;
  LDC161x::LDC161x threeDriver;
  Config three = makeConfig(threeFake, DeviceVariant::LDC1614, true);
  three.channels = ChannelMask{0x07};
  three.rrSequence = RRSequence::CH0_CH1_CH2;
  TEST_ASSERT_TRUE(threeDriver.bind(three).ok());
  TEST_ASSERT_TRUE(threeDriver.startInitialize(15011U, DEADLINE_MS).inProgress());
  TEST_ASSERT_TRUE(pollToTerminal(threeDriver).ok());
  (void)takeResult(threeDriver);
  TEST_ASSERT_EQUAL_HEX16(0xA209U, threeFake.reg[cmd::REG_MUX_CONFIG]);

  const Deglitch deglitches[] = {Deglitch::BW_1MHZ, Deglitch::BW_3MHZ,
                                 Deglitch::BW_10MHZ, Deglitch::BW_33MHZ};
  const uint16_t encodings[] = {0x0209U, 0x020CU, 0x020DU, 0x020FU};
  for (uint8_t index = 0; index < 4U; ++index) {
    FakeLdc161xDevice deglitchFake;
    LDC161x::LDC161x deglitchDriver;
    Config deglitch = makeConfig(deglitchFake);
    deglitch.deglitch = deglitches[index];
    TEST_ASSERT_TRUE(deglitchDriver.bind(deglitch).ok());
    TEST_ASSERT_TRUE(deglitchDriver.startInitialize(15020U + index,
                                                    DEADLINE_MS).inProgress());
    TEST_ASSERT_TRUE(pollToTerminal(deglitchDriver).ok());
    (void)takeResult(deglitchDriver);
    TEST_ASSERT_EQUAL_HEX16(encodings[index],
                            deglitchFake.reg[cmd::REG_MUX_CONFIG]);
  }
}

}  // namespace

void setUp() {}
void tearDown() {}

void registerLdc161xCliTests();

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_status_and_public_type_contracts);
  RUN_TEST(test_behavioral_fake_models_shadow_status_unread_and_intb);
  RUN_TEST(test_readiness_latches_scan_completion_and_status_keeps_first_error);
  RUN_TEST(test_status_observers_keep_acquisition_freshness_and_data);
  RUN_TEST(test_public_config_validation_is_pure_and_matches_bind_contract);
  RUN_TEST(test_bind_is_zero_i2c_and_validates_complete_explicit_profile);
  RUN_TEST(test_selected_channel_count_limits_apply_to_both_variants_and_modes);
  RUN_TEST(test_conversion_window_covers_slowest_divided_sensor_period);
  RUN_TEST(test_initialize_exact_transfer_counts_and_zero_one_large_budgets);
  RUN_TEST(test_expected_configuration_register_maps_every_variant_register_and_mask);
  RUN_TEST(test_expected_configuration_register_rejects_nonprofile_and_variant_registers);
  RUN_TEST(test_exact_register_replay_for_both_variants_and_all_replay_jobs);
  RUN_TEST(test_large_poll_budget_uses_actual_remaining_transfer_count);
  RUN_TEST(test_initialize_fails_once_at_every_transfer_with_full_provenance);
  RUN_TEST(test_initialize_cancel_is_bus_silent_at_every_phase);
  RUN_TEST(test_deadline_timeout_is_bus_silent_wrap_safe_and_caps_callback_timeout);
  RUN_TEST(test_deadline_expiry_is_silent_at_every_multistep_operation_phase);
  RUN_TEST(test_result_ids_fifo_backpressure_exactly_once_and_stale_clear);
  RUN_TEST(test_cancelled_result_survives_immediate_replacement_and_cancel_is_idempotent);
  RUN_TEST(test_external_owner_one_transfer_service_contract_and_recovery);
  RUN_TEST(test_progress_is_cache_only_and_reports_exact_phase_and_budget);
  RUN_TEST(test_apply_exact_counts_failure_cancel_and_ambiguous_write_provenance);
  RUN_TEST(test_config_fault_retains_exact_register_channel_phase_status_and_effect);
  RUN_TEST(test_reset_reapply_exact_counts_all_failures_cancellation_and_no_retry);
  RUN_TEST(test_acquire_exact_budget_order_status_evidence_and_each_error_channel);
  RUN_TEST(test_acquire_failure_at_every_phase_preserves_prior_complete_publication);
  RUN_TEST(test_acquire_cancel_every_phase_is_silent_atomic_and_restartable);
  RUN_TEST(test_ldc1614_acquire_failure_cancel_deadline_and_fresh_stale_paths);
  RUN_TEST(test_acquire_reports_newer_conversion_pending_without_invalidating_sample);
  RUN_TEST(test_sample_quality_endpoints_watchdog_amplitude_and_status_zero_count);
  RUN_TEST(test_sleep_keeps_unread_flag_and_wake_drains_stale_zero);
  RUN_TEST(test_wake_drains_stale_unread_before_waking_for_both_variants);
  RUN_TEST(test_wake_drain_pairs_keep_the_low_word_of_later_samples);
  RUN_TEST(test_wake_start_rules_failures_cancel_and_deadline_leave_chip_asleep);
  RUN_TEST(test_identity_fence_survives_raw_writes_reset_failures_and_cancellation);
  RUN_TEST(test_ldc1612_binding_rejects_ldc1614_only_registers_and_masks);
  RUN_TEST(test_dirty_unknown_invalidation_rejects_acquire_and_matching_return_replays_all);
  RUN_TEST(test_update_rebind_end_and_repeated_lifecycle_are_zero_i2c_and_revisioned);
  RUN_TEST(test_owner_safe_single_transfer_and_diagnostic_dirty_contracts);
  RUN_TEST(test_single_transfer_boundaries_confirmed_nack_and_lifecycle_cleanup);
  RUN_TEST(test_transport_stats_are_diagnostic_only_and_failures_never_suppress_requests);
  RUN_TEST(test_pure_error_status_frequency_and_timing_helpers_cover_boundaries);
  RUN_TEST(test_clock_offset_mode_and_config_encoding_boundaries);
  RUN_TEST(test_exact_divider_ratios_preserve_strict_clock_and_offset_boundaries);
  RUN_TEST(test_application_owned_intb_requires_no_driver_gpio_callback);
  registerLdc161xCliTests();
  return UNITY_END();
}
