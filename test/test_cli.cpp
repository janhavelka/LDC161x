#include <unity.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "examples/common/Ldc161xCli.h"
#include "test/support/FakeLdc161xDevice.h"

namespace {

using ldc161x_test::FakeLdc161xDevice;

struct CliFixture {
  FakeLdc161xDevice fake{};
  uint64_t nowMs = 1000;
  uint16_t discoveryCalls = 0;
  uint16_t recoveryCalls = 0;
  uint16_t sdReadCalls = 0;
  uint16_t sdWriteCalls = 0;
  bool sdAsserted = false;
  bool useLdc1612 = false;
  uint32_t busFrequencyHz = 400000U;
  char output[32768]{};
  size_t outputLength = 0;

  void clearOutput() {
    output[0] = '\0';
    outputLength = 0;
  }
};

void capturePrintf(void* user, const char* format, va_list args) {
  auto* fixture = static_cast<CliFixture*>(user);
  if (fixture == nullptr || fixture->outputLength >= sizeof(fixture->output) - 1U) {
    return;
  }
  const size_t remaining = sizeof(fixture->output) - fixture->outputLength;
  const int written = std::vsnprintf(fixture->output + fixture->outputLength,
                                     remaining, format, args);
  if (written <= 0) return;
  const size_t accepted = static_cast<size_t>(written) < remaining
                              ? static_cast<size_t>(written)
                              : remaining - 1U;
  fixture->outputLength += accepted;
}

uint64_t fixtureNow(void* user) {
  return static_cast<CliFixture*>(user)->nowMs;
}

LDC161x::Status fixtureIntb(bool& asserted, void* user) {
  auto* fixture = static_cast<CliFixture*>(user);
  asserted = fixture->fake.intbAsserted;
  return LDC161x::Status::Ok();
}

LDC161x::Config fixtureConfig(void* user) {
  auto* fixture = static_cast<CliFixture*>(user);
  LDC161x::Config config;
  config.i2cWrite = FakeLdc161xDevice::write;
  config.i2cWriteRead = FakeLdc161xDevice::writeRead;
  config.i2cUser = &fixture->fake;
  config.i2cTimeoutMs = 25;
  config.i2cAddress = LDC161x::I2cAddress::ADDR_GND;
  config.intbAsserted = fixtureIntb;
  config.intbUser = fixture;
  config.variant = fixture->useLdc1612 ? LDC161x::DeviceVariant::LDC1612
                                      : LDC161x::DeviceVariant::LDC1614;
  config.channels = LDC161x::channelBit(LDC161x::Channel::CH0);
  config.referenceClock =
      LDC161x::ReferenceClock{LDC161x::RefClkSrc::INTERNAL, 43000000U, 200000U};
  config.mode = LDC161x::OperatingMode::SINGLE_CHANNEL;
  config.activeChannel = LDC161x::Channel::CH0;
  config.rrSequence = LDC161x::RRSequence::UNSPECIFIED;
  config.deglitch = LDC161x::Deglitch::BW_10MHZ;
  config.sensorActivation = LDC161x::SensorActivation::FULL_CURRENT;
  config.rpOverrideEnabled = true;
  config.autoAmplitudeCorrectionEnabled = false;
  config.highCurrentDriveEnabled = false;
  config.intbDisabled = false;
  config.errorReporting = LDC161x::ErrorReporting::all();
  for (uint8_t channel = 0; channel < 4U; ++channel) {
    config.channel[channel].rcount = 0x04D6;
    config.channel[channel].settleCount = 0x000A;
    config.channel[channel].finDivider = 2;
    config.channel[channel].frefDivider = 2;
    config.channel[channel].offset = 0;
    config.channel[channel].driveCurrentCode = LDC161x::DriveCurrentCode(10);
  }
  config.channel[0].expectedSensorMinHz = 100000;
  config.channel[0].expectedSensorMaxHz = 5000000;
  return config;
}

ldc161x_cli::I2cBusInfo fixtureBusInfo(void* user) {
  auto* fixture = static_cast<CliFixture*>(user);
  ldc161x_cli::I2cBusInfo info{};
  info.open = true;
  info.port = 0;
  info.sda = 8;
  info.scl = 9;
  info.sdaLevel = 1;
  info.sclLevel = 1;
  info.address = fixture->fake.acceptedAddress;
  info.frequencyHz = fixture->busFrequencyHz;
  return info;
}

LDC161x::Status fixtureSetFrequency(uint32_t frequencyHz, void* user) {
  auto* fixture = static_cast<CliFixture*>(user);
  if (frequencyHz < 10000U || frequencyHz > 400000U) {
    return LDC161x::Status::Error(LDC161x::Err::INVALID_PARAM,
                                  "invalid fixture I2C frequency");
  }
  fixture->busFrequencyHz = frequencyHz;
  return LDC161x::Status::Ok();
}

LDC161x::Status fixtureReadRegister(uint8_t address, uint8_t registerAddress,
                                    uint16_t& value, uint32_t, void* user) {
  auto* fixture = static_cast<CliFixture*>(user);
  ++fixture->discoveryCalls;
  value = 0U;
  if (address != fixture->fake.acceptedAddress) {
    return LDC161x::Status::Error(LDC161x::Err::I2C_ERROR,
                                  "fixture discovery NACK", 259);
  }
  if (registerAddress != LDC161x::cmd::REG_MANUFACTURER_ID &&
      registerAddress != LDC161x::cmd::REG_DEVICE_ID) {
    return LDC161x::Status::Error(LDC161x::Err::INVALID_PARAM,
                                  "unsupported fixture discovery register");
  }
  value = fixture->fake.reg[registerAddress];
  return LDC161x::Status::Ok();
}

ldc161x_cli::I2cTransferStats fixtureTransferStats(void* user) {
  auto* fixture = static_cast<CliFixture*>(user);
  ldc161x_cli::I2cTransferStats stats{};
  stats.writes = fixture->fake.writeCalls;
  stats.writeReads = fixture->fake.readCalls;
  stats.discoveries = fixture->discoveryCalls;
  return stats;
}

LDC161x::Status fixtureRecoverObserved(void* user) {
  ++static_cast<CliFixture*>(user)->recoveryCalls;
  return LDC161x::Status::Ok();
}

LDC161x::Status fixtureSdRead(bool& asserted, void* user) {
  auto* fixture = static_cast<CliFixture*>(user);
  ++fixture->sdReadCalls;
  asserted = fixture->sdAsserted;
  return LDC161x::Status::Ok();
}

LDC161x::Status fixtureSdWrite(bool asserted, void* user) {
  auto* fixture = static_cast<CliFixture*>(user);
  ++fixture->sdWriteCalls;
  fixture->sdAsserted = asserted;
  return LDC161x::Status::Ok();
}

ldc161x_cli::Cli::Platform fixturePlatform(CliFixture& fixture) {
  ldc161x_cli::Cli::Platform platform;
  platform.user = &fixture;
  platform.vprintf = capturePrintf;
  platform.makeConfig = fixtureConfig;
  platform.nowMs = fixtureNow;
  platform.i2cBusInfo = fixtureBusInfo;
  platform.i2cSetFrequency = fixtureSetFrequency;
  platform.i2cReadRegister = fixtureReadRegister;
  platform.i2cTransferStats = fixtureTransferStats;
  platform.i2cRecover = fixtureRecoverObserved;
  platform.sdRead = fixtureSdRead;
  platform.sdWrite = fixtureSdWrite;
  platform.discoveryTimeoutMs = 25;
  return platform;
}

bool contains(const CliFixture& fixture, const char* text) {
  return std::strstr(fixture.output, text) != nullptr;
}

ldc161x_cli::PromptAction serviceToIdle(ldc161x_cli::Cli& cli,
                                        CliFixture& fixture,
                                        uint16_t maximumPasses = 512,
                                        uint32_t stepMs = 1U) {
  ldc161x_cli::PromptAction finalAction = ldc161x_cli::PromptAction::NONE;
  for (uint16_t pass = 0; pass < maximumPasses && cli.asynchronousWorkActive(); ++pass) {
    const uint16_t before = fixture.fake.transferCalls;
    fixture.nowMs += stepMs;
    finalAction = cli.service();
    TEST_ASSERT_LESS_OR_EQUAL_UINT16(1U,
                                    fixture.fake.transferCalls - before);
  }
  TEST_ASSERT_FALSE_MESSAGE(cli.asynchronousWorkActive(), fixture.output);
  return finalAction;
}

void initializeToSleeping(ldc161x_cli::Cli& cli, LDC161x::LDC161x& device,
                          CliFixture& fixture) {
  TEST_ASSERT_EQUAL_UINT8(
      static_cast<uint8_t>(ldc161x_cli::PromptAction::NONE),
      static_cast<uint8_t>(cli.processCommand("init")));
  TEST_ASSERT_EQUAL_UINT8(
      static_cast<uint8_t>(ldc161x_cli::PromptAction::PRINT),
      static_cast<uint8_t>(serviceToIdle(cli, fixture)));
  TEST_ASSERT_EQUAL_UINT8(
      static_cast<uint8_t>(LDC161x::AppliedConfigState::APPLIED_SLEEPING),
      static_cast<uint8_t>(device.appliedConfigState()));
}

void initializeAndWake(ldc161x_cli::Cli& cli, LDC161x::LDC161x& device,
                       CliFixture& fixture) {
  initializeToSleeping(cli, device, fixture);
  TEST_ASSERT_EQUAL_UINT8(
      static_cast<uint8_t>(ldc161x_cli::PromptAction::NONE),
      static_cast<uint8_t>(cli.processCommand("wake")));
  TEST_ASSERT_EQUAL_UINT8(
      static_cast<uint8_t>(ldc161x_cli::PromptAction::PRINT),
      static_cast<uint8_t>(serviceToIdle(cli, fixture)));
  TEST_ASSERT_EQUAL_UINT8(
      static_cast<uint8_t>(LDC161x::AppliedConfigState::APPLIED_ACTIVE),
      static_cast<uint8_t>(device.appliedConfigState()));
}

void test_cli_fixed_memory_and_complete_colored_help() {
  TEST_ASSERT_LESS_OR_EQUAL_UINT32(2048U, sizeof(ldc161x_cli::Cli));
  CliFixture fixture;
  LDC161x::LDC161x device;
  ldc161x_cli::Cli cli(device, fixturePlatform(fixture));
  TEST_ASSERT_EQUAL_UINT8(
      static_cast<uint8_t>(ldc161x_cli::PromptAction::PRINT),
      static_cast<uint8_t>(cli.processCommand("help")));
  TEST_ASSERT_TRUE(contains(fixture, "\033[36m=== LDC161x CLI ==="));
  TEST_ASSERT_TRUE(contains(fixture, "profile commit confirm"));
  TEST_ASSERT_TRUE(contains(fixture, "stress_mix <n> [mask] confirm"));
  TEST_ASSERT_TRUE(contains(fixture, "command_count=71"));

  fixture.clearOutput();
  cli.processCommand("version");
  cli.processCommand("verbose 1");
  TEST_ASSERT_TRUE(contains(fixture, "version="));
  TEST_ASSERT_TRUE(contains(fixture, "firmware_git="));
  const char* timestampField = std::strstr(fixture.output, "build_timestamp=");
  TEST_ASSERT_NOT_NULL(timestampField);
  const char* timestamp = timestampField + std::strlen("build_timestamp=");
  const char* timestampEnd = std::strchr(timestamp, ' ');
  TEST_ASSERT_NOT_NULL(timestampEnd);
  TEST_ASSERT_EQUAL_UINT32(19U,
                           static_cast<uint32_t>(timestampEnd - timestamp));
  for (uint8_t index = 0U; index < 19U; ++index) {
    const bool separator = index == 4U || index == 7U || index == 10U ||
                           index == 13U || index == 16U;
    if (separator) {
      const char expected = index == 10U ? 'T' : (index < 10U ? '-' : ':');
      TEST_ASSERT_EQUAL_CHAR(expected, timestamp[index]);
    } else {
      TEST_ASSERT_TRUE(timestamp[index] >= '0' && timestamp[index] <= '9');
    }
  }
  TEST_ASSERT_TRUE(contains(fixture, "verbose enabled=1"));

  fixture.clearOutput();
  cli.processCommand("color off");
  cli.processCommand("help");
  TEST_ASSERT_NULL(std::strstr(fixture.output, "\033["));
}

void test_cli_strict_arguments_confirmation_and_zero_i2c_rejection() {
  CliFixture fixture;
  LDC161x::LDC161x device;
  ldc161x_cli::Cli cli(device, fixturePlatform(fixture));
  TEST_ASSERT_TRUE(device.bind(fixtureConfig(&fixture)).ok());
  fixture.fake.clearIo();

  cli.processCommand("status extra");
  cli.processCommand("reg 0x18");
  cli.processCommand("wreg 0x08 0x1234");
  cli.processCommand("mode seq 9");
  TEST_ASSERT_EQUAL_UINT16(0U, fixture.fake.transferCalls);
  TEST_ASSERT_TRUE(contains(fixture, "usage: status"));
  TEST_ASSERT_TRUE(contains(fixture, "usage: reg / rreg <addr> [confirm]"));
  TEST_ASSERT_TRUE(contains(fixture, "usage: wreg <addr> <value> confirm"));
  TEST_ASSERT_FALSE(contains(fixture, "CLI preview: field=mode"));

  fixture.clearOutput();
  cli.processCommand("reg 0x7E confirm");
  TEST_ASSERT_EQUAL_UINT16(1U, fixture.fake.transferCalls);
  TEST_ASSERT_TRUE(contains(
      fixture,
      "reg register=0x7E name=MANUFACTURER_ID access=R destructive=0 "
      "value=0x5449 reserved_valid=1"));
}

void test_cli_staging_is_bus_silent_transactional_and_commit_is_explicit() {
  CliFixture fixture;
  LDC161x::LDC161x device;
  ldc161x_cli::Cli cli(device, fixturePlatform(fixture));
  TEST_ASSERT_TRUE(device.bind(fixtureConfig(&fixture)).ok());
  fixture.fake.clearIo();

  cli.processCommand("rcount 0 1300");
  cli.processCommand("refclk internal 43000000 200000");
  cli.processCommand("error data-ready 1");
  TEST_ASSERT_EQUAL_UINT16(0U, fixture.fake.transferCalls);
  TEST_ASSERT_TRUE(contains(fixture, "CLI preview: field=rcount"));

  fixture.clearOutput();
  cli.processCommand("profile commit confirm");
  TEST_ASSERT_TRUE(contains(fixture, "requires verified sleeping hardware"));
  TEST_ASSERT_EQUAL_UINT16(0U, fixture.fake.transferCalls);

  fixture.clearOutput();
  TEST_ASSERT_EQUAL_UINT8(
      static_cast<uint8_t>(ldc161x_cli::PromptAction::NONE),
      static_cast<uint8_t>(cli.processCommand("init")));
  TEST_ASSERT_EQUAL_UINT8(
      static_cast<uint8_t>(ldc161x_cli::PromptAction::PRINT),
      static_cast<uint8_t>(serviceToIdle(cli, fixture)));
  TEST_ASSERT_EQUAL_UINT8(
      static_cast<uint8_t>(LDC161x::AppliedConfigState::APPLIED_SLEEPING),
      static_cast<uint8_t>(device.appliedConfigState()));

  fixture.clearOutput();
  cli.processCommand("profile commit confirm");
  TEST_ASSERT_TRUE(contains(fixture, "profile_commit=COMMITTED"));
  TEST_ASSERT_TRUE(contains(
      fixture, "Run 'apply' to replay the profile, then 'verify' for readback."));
}

void test_cli_async_prompt_correlation_and_one_transfer_service_budget() {
  CliFixture fixture;
  LDC161x::LDC161x device;
  ldc161x_cli::Cli cli(device, fixturePlatform(fixture));
  TEST_ASSERT_TRUE(device.bind(fixtureConfig(&fixture)).ok());

  TEST_ASSERT_EQUAL_UINT8(
      static_cast<uint8_t>(ldc161x_cli::PromptAction::NONE),
      static_cast<uint8_t>(cli.processCommand("init 5000")));
  TEST_ASSERT_TRUE(contains(fixture, "CLI scheduled: command=init session=0"));
  const ldc161x_cli::PromptAction terminal = serviceToIdle(cli, fixture);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ldc161x_cli::PromptAction::PRINT),
                          static_cast<uint8_t>(terminal));
  TEST_ASSERT_TRUE(contains(fixture, "CLI result: command=init session=0 outcome=SUCCESS code=0"));
  TEST_ASSERT_TRUE(contains(fixture, "maximum="));
}

void test_cli_cooperative_probe_scan_watch_and_machine_evidence() {
  CliFixture fixture;
  LDC161x::LDC161x device;
  ldc161x_cli::Cli cli(device, fixturePlatform(fixture));
  TEST_ASSERT_TRUE(device.bind(fixtureConfig(&fixture)).ok());

  cli.processCommand("probe");
  serviceToIdle(cli, fixture);
  TEST_ASSERT_TRUE(contains(fixture, "manufacturer_id=0x5449"));
  TEST_ASSERT_TRUE(contains(fixture, "device_id=0x3055"));

  fixture.clearOutput();
  fixture.discoveryCalls = 0;
  cli.processCommand("scan");
  serviceToIdle(cli, fixture);
  TEST_ASSERT_EQUAL_UINT16(3U, fixture.discoveryCalls);
  TEST_ASSERT_TRUE(contains(
      fixture,
      "discover tested=2 responding=1 matched=1 mismatched=0 failed=1"));

  fixture.clearOutput();
  cli.processCommand("init");
  serviceToIdle(cli, fixture);
  cli.processCommand("wake");
  serviceToIdle(cli, fixture);
  fixture.fake.injectConversion(0, 0x01234567U);
  cli.processCommand("read 0x01");
  serviceToIdle(cli, fixture);
  TEST_ASSERT_TRUE(contains(fixture, "CLI result: command=read"));
  TEST_ASSERT_TRUE(contains(fixture, "revision="));
  cli.processCommand("last 0");
  TEST_ASSERT_TRUE(contains(fixture, "sample channel=0"));
  fixture.fake.injectConversion(0, 0x01234567U);
  cli.processCommand("watch 0x01 2 0");
  serviceToIdle(cli, fixture);
  TEST_ASSERT_TRUE(contains(fixture, "batch type=SEQUENTIAL_READOUT"));
  TEST_ASSERT_TRUE(contains(fixture, "status_before="));
  TEST_ASSERT_TRUE(contains(fixture, "status_after="));
  TEST_ASSERT_TRUE(contains(fixture, "Watch results: requested=2 completed=2"));
}

void test_cli_all_canonical_commands_reject_surplus_arguments_without_i2c() {
  static const char* const commands[] = {
      "help help extra",
      "version extra",
      "color on extra",
      "verbose 1 extra",
      "bind extra",
      "end extra",
      "init 100 200",
      "apply 100 200",
      "resetreapply 100 confirm extra",
      "sleep extra",
      "wake extra",
      "cancel extra",
      "job extra",
      "result extra",
      "invalidate confirm extra",
      "busrecover confirm extra",
      "bus extra",
      "busfreq 100000 confirm extra",
      "read 1 extra",
      "last 0 extra",
      "watch 1 1 0 extra",
      "samplerate 0 1 extra",
      "ready extra",
      "status extra",
      "status_raw extra",
      "intb extra",
      "initdrive 0 extra",
      "cfg extra",
      "profile show extra",
      "addr extra",
      "variant extra",
      "mode single 0 extra",
      "refclk internal 43000000 200000 extra",
      "deglitch 10 extra",
      "activation full extra",
      "timeout 25 extra",
      "rp 1 extra",
      "autoamp 1 extra",
      "highcurrent 1 extra",
      "intbconfig 1 extra",
      "errors show extra",
      "error data-ready 1 extra",
      "rcount 0 1300 extra",
      "settle 0 10 extra",
      "findiv 0 2 extra",
      "frefdiv 0 2 extra",
      "offset 0 0 extra",
      "drive 0 10 extra",
      "sensorbounds 0 100000 5000000 extra",
      "probe extra",
      "scan extra",
      "dump config extra",
      "verify extra",
      "reg 0x7E confirm extra",
      "wreg 0x08 1 confirm extra",
      "decode status 0 extra",
      "freq 0 1 extra",
      "timing 1 extra",
      "driveua 1 extra",
      "drv extra",
      "state extra",
      "diag extra",
      "xfer stats extra",
      "selftest extra",
      "stress 1 1 extra",
      "stress_mix 1 1 confirm extra",
      "stress_id 1 extra",
      "stress_reset 1 confirm extra",
      "stress_busfreq 1 confirm extra",
      "soak 1 1 extra",
      "sd status extra",
  };
  static_assert(sizeof(commands) / sizeof(commands[0]) == 71U,
                "Canonical surplus-argument matrix must cover all commands");

  CliFixture fixture;
  LDC161x::LDC161x device;
  ldc161x_cli::Cli cli(device, fixturePlatform(fixture));
  TEST_ASSERT_TRUE(device.bind(fixtureConfig(&fixture)).ok());
  fixture.fake.clearIo();
  for (const char* command : commands) {
    fixture.clearOutput();
    const uint16_t before = fixture.fake.transferCalls;
    TEST_ASSERT_EQUAL_UINT8(
        static_cast<uint8_t>(ldc161x_cli::PromptAction::PRINT),
        static_cast<uint8_t>(cli.processCommand(command)));
    TEST_ASSERT_EQUAL_UINT16(before, fixture.fake.transferCalls);
    TEST_ASSERT_TRUE_MESSAGE(contains(fixture, "usage:"), command);
    TEST_ASSERT_FALSE(contains(fixture, "unknown command"));
    TEST_ASSERT_FALSE(cli.asynchronousWorkActive());
  }
}

void test_cli_all_aliases_dispatch_to_their_canonical_families() {
  struct AliasCase {
    const char* command;
    const char* evidence;
    bool asynchronous;
  };
  static const AliasCase aliases[] = {
      {"?", "command_count=71", false},
      {"ver", "version=", false},
      {"stop", "command=cancel", false},
      {"progress", "job active=", false},
      {"acquire 0x01", "command=read", false},
      {"drdy", "ready=", false},
      {"settings", "cfg label=", false},
      {"id", "manufacturer_id=", true},
      {"rreg 0x7E", "register=0x7E", false},
      {"health", "drv bound=", false},
      {"i2c", "bus open=", false},
      {"i2cfreq", "busfreq previous_hz=", false},
      {"scan", "command=discover", true},
  };
  CliFixture fixture;
  LDC161x::LDC161x device;
  ldc161x_cli::Cli cli(device, fixturePlatform(fixture));
  TEST_ASSERT_TRUE(device.bind(fixtureConfig(&fixture)).ok());
  for (const AliasCase& alias : aliases) {
    fixture.clearOutput();
    const ldc161x_cli::PromptAction action = cli.processCommand(alias.command);
    if (alias.asynchronous) {
      TEST_ASSERT_EQUAL_UINT8(
          static_cast<uint8_t>(ldc161x_cli::PromptAction::NONE),
          static_cast<uint8_t>(action));
      serviceToIdle(cli, fixture);
    } else {
      TEST_ASSERT_EQUAL_UINT8(
          static_cast<uint8_t>(ldc161x_cli::PromptAction::PRINT),
          static_cast<uint8_t>(action));
    }
    TEST_ASSERT_TRUE_MESSAGE(contains(fixture, alias.evidence), alias.command);
    TEST_ASSERT_FALSE(contains(fixture, "unknown command"));
  }
}

void test_cli_complete_staged_profile_surface_is_silent_and_transactional() {
  struct SettingCase {
    const char* command;
    const char* evidence;
  };
  static const SettingCase settings[] = {
      {"mode single 0", "mode=single channel=0 count=1"},
      {"refclk external 40000000 100", "source=external hz=40000000 ppm=100"},
      {"deglitch 33", "mhz=33"},
      {"activation low", "mode=low"},
      {"timeout 50", "timeout_ms=50"},
      {"rp 0", "enabled=0"},
      {"autoamp 1", "enabled=1"},
      {"highcurrent 1", "enabled=1"},
      {"intbconfig 0", "enabled=0"},
      {"errors none", "errors data_under=0 data_over=0 data_watchdog=0"},
      {"rcount 0 1300", "channel=0 value=1300"},
      {"settle 0 20", "channel=0 value=20"},
      {"findiv 0 3", "channel=0 value=3"},
      {"frefdiv 0 4", "channel=0 value=4"},
      {"offset 0 5", "channel=0 value=5"},
      {"drive 0 6", "channel=0 code=6"},
      {"sensorbounds 0 200000 4000000", "channel=0 low_hz=200000 high_hz=4000000"},
  };
  static const char* const errorRoutes[] = {
      "data-under",          "data-over",          "data-watchdog",
      "data-amplitude-high", "data-amplitude-low", "status-under",
      "status-over",         "status-watchdog",    "status-amplitude-high",
      "status-amplitude-low", "status-zero-count",  "data-ready",
  };

  CliFixture fixture;
  LDC161x::LDC161x device;
  ldc161x_cli::Cli cli(device, fixturePlatform(fixture));
  TEST_ASSERT_TRUE(device.bind(fixtureConfig(&fixture)).ok());
  initializeToSleeping(cli, device, fixture);
  fixture.fake.clearIo();

  fixture.clearOutput();
  cli.processCommand("profile validate");
  TEST_ASSERT_TRUE(contains(fixture, "dirty=0 valid=1 outcome=VALID"));
  cli.processCommand("profile commit confirm");
  TEST_ASSERT_TRUE(contains(fixture, "profile_commit=UNCHANGED"));
  TEST_ASSERT_EQUAL_UINT16(0U, fixture.fake.transferCalls);

  fixture.clearOutput();
  cli.processCommand("profile reset");
  cli.processCommand("profile show");
  TEST_ASSERT_TRUE(contains(fixture, "outcome=RESET"));
  TEST_ASSERT_TRUE(contains(fixture, "cfg label=staged"));
  cli.processCommand("profile discard");
  TEST_ASSERT_TRUE(contains(fixture, "outcome=DISCARDED"));

  for (const SettingCase& setting : settings) {
    fixture.clearOutput();
    TEST_ASSERT_EQUAL_UINT8(
        static_cast<uint8_t>(ldc161x_cli::PromptAction::PRINT),
        static_cast<uint8_t>(cli.processCommand(setting.command)));
    TEST_ASSERT_TRUE_MESSAGE(contains(fixture, setting.evidence), setting.command);
    TEST_ASSERT_TRUE(contains(fixture, "outcome=STAGED"));
    TEST_ASSERT_EQUAL_UINT16(0U, fixture.fake.transferCalls);
  }
  for (const char* route : errorRoutes) {
    char command[64];
    std::snprintf(command, sizeof(command), "error %s 1", route);
    fixture.clearOutput();
    cli.processCommand(command);
    TEST_ASSERT_TRUE(contains(fixture, "field="));
    TEST_ASSERT_TRUE(contains(fixture, "enabled=1"));
    TEST_ASSERT_EQUAL_UINT16(0U, fixture.fake.transferCalls);
  }

  fixture.clearOutput();
  cli.processCommand("mode seq 3");
  TEST_ASSERT_TRUE(contains(fixture, "mode=seq channel=none count=3"));
  fixture.clearOutput();
  cli.processCommand("mode sequential 4");
  TEST_ASSERT_TRUE(contains(fixture, "usage: mode <single ch|seq count>"));
  cli.processCommand("profile show");
  TEST_ASSERT_TRUE_MESSAGE(
      contains(fixture, "selected=0x07 mode=MULTI_CHANNEL_SEQUENTIAL"),
      fixture.output);

  fixture.clearOutput();
  cli.processCommand("cfg");
  cli.processCommand("addr");
  cli.processCommand("variant");
  cli.processCommand("errors show");
  cli.processCommand("errors all");
  TEST_ASSERT_TRUE(contains(fixture, "cfg label=desired"));
  TEST_ASSERT_TRUE(contains(fixture, "address=0x2A build_profile_only=1"));
  TEST_ASSERT_TRUE(contains(fixture, "variant=LDC1614 variant_channels=4"));
  TEST_ASSERT_TRUE(contains(
      fixture,
      "errors data_under=1 data_over=1 data_watchdog=1 "
      "data_amplitude_high=1 data_amplitude_low=1"));

  fixture.clearOutput();
  cli.processCommand("sensorbounds 0 5000000 100000");
  cli.processCommand("profile validate");
  TEST_ASSERT_TRUE(contains(fixture, "outcome=INVALID"));
  cli.processCommand("profile discard");
  cli.processCommand("profile validate");
  TEST_ASSERT_TRUE(contains(fixture, "dirty=0 valid=1 outcome=VALID"));
  TEST_ASSERT_EQUAL_UINT16(0U, fixture.fake.transferCalls);
}

void test_cli_selected_timing_minima_reject_invalid_staged_single_channel() {
  CliFixture fixture;
  LDC161x::LDC161x device;
  ldc161x_cli::Cli cli(device, fixturePlatform(fixture));
  TEST_ASSERT_TRUE(device.bind(fixtureConfig(&fixture)).ok());
  fixture.fake.clearIo();
  cli.processCommand("mode single 0");
  // Keep the conversion above one divided sensor period at RCOUNT=9.
  cli.processCommand("sensorbounds 0 1000000 5000000");
  cli.processCommand("rcount 0 8");
  cli.processCommand("settle 0 4");
  fixture.clearOutput();
  cli.processCommand("profile validate");
  TEST_ASSERT_TRUE(contains(fixture, "outcome=INVALID"));
  cli.processCommand("rcount 0 9");
  cli.processCommand("settle 0 3");
  fixture.clearOutput();
  cli.processCommand("profile validate");
  TEST_ASSERT_TRUE(contains(fixture, "outcome=INVALID"));
  cli.processCommand("settle 0 4");
  fixture.clearOutput();
  cli.processCommand("profile validate");
  TEST_ASSERT_TRUE(contains(fixture, "valid=1 outcome=VALID"));
  TEST_ASSERT_EQUAL_UINT16(0U, fixture.fake.transferCalls);
  TEST_ASSERT_EQUAL_UINT16(0x04D6U, device.config().channel[0].rcount);
}

void test_cli_ldc1612_rejects_every_channel_2_3_staged_path_atomically() {
  static const char* const invalidCommands[] = {
      "mode single 2",       "mode single 3",       "mode seq 3",
      "mode seq 4",          "rcount 2 1300",       "settle 2 10",
      "findiv 2 2",          "frefdiv 2 2",         "offset 2 0",
      "drive 2 10",          "sensorbounds 2 1 2",  "rcount 3 1300",
      "settle 3 10",         "findiv 3 2",          "frefdiv 3 2",
      "offset 3 0",          "drive 3 10",          "sensorbounds 3 1 2",
  };
  CliFixture fixture;
  fixture.useLdc1612 = true;
  LDC161x::LDC161x device;
  ldc161x_cli::Cli cli(device, fixturePlatform(fixture));
  TEST_ASSERT_TRUE(device.bind(fixtureConfig(&fixture)).ok());
  fixture.fake.clearIo();
  for (const char* command : invalidCommands) {
    fixture.clearOutput();
    cli.processCommand(command);
    TEST_ASSERT_FALSE(contains(fixture, "outcome=STAGED"));
    TEST_ASSERT_TRUE(contains(fixture, "LDC1612") ||
                     contains(fixture, "unavailable"));
  }
  fixture.clearOutput();
  cli.processCommand("profile show");
  TEST_ASSERT_TRUE(contains(fixture, "variant=LDC1612 variant_channels=2 selected=0x01"));
  TEST_ASSERT_EQUAL_UINT16(0U, fixture.fake.transferCalls);
}

void test_cli_reading_register_and_pure_helpers_emit_complete_evidence() {
  CliFixture fixture;
  LDC161x::LDC161x device;
  ldc161x_cli::Cli cli(device, fixturePlatform(fixture));
  TEST_ASSERT_TRUE(device.bind(fixtureConfig(&fixture)).ok());
  fixture.fake.clearIo();
  fixture.fake.injectConversion(
      0U, 0x01234567U, LDC161x::cmd::MASK_DATA_ERR_AE,
      LDC161x::cmd::MASK_STATUS_ERR_AHE);

  cli.processCommand("status");
  cli.processCommand("status_raw");
  fixture.fake.injectConversion(0U, 0x00123456U);
  cli.processCommand("ready");
  cli.processCommand("intb");
  cli.processCommand("initdrive 0");
  cli.processCommand("reg 0x7E");
  cli.processCommand("wreg 0x08 0x04D6 confirm");
  cli.processCommand("decode status 0x0049");
  cli.processCommand("decode data 0x0001 0x0002");
  cli.processCommand("freq 0 0x01234567");
  cli.processCommand("timing 0x01");
  cli.processCommand("driveua 10");
  cli.processCommand("sd status");
  cli.processCommand("sd assert confirm");
  cli.processCommand("sd release confirm");

  TEST_ASSERT_TRUE(contains(fixture, "STATUS=0x"));
  TEST_ASSERT_TRUE(contains(fixture, "observed=1 raw=0x"));
  TEST_ASSERT_TRUE(contains(fixture, "status_raw=0x"));
  TEST_ASSERT_TRUE(contains(fixture, "ready="));
  TEST_ASSERT_TRUE(contains(fixture, "intb asserted="));
  TEST_ASSERT_TRUE(contains(fixture, "channel=0 init_drive_code="));
  TEST_ASSERT_TRUE(contains(
      fixture,
      "reg register=0x7E name=MANUFACTURER_ID access=R destructive=0 "
      "value=0x5449 reserved_valid=1"));
  TEST_ASSERT_TRUE(contains(
      fixture,
      "wreg register=0x08 name=RCOUNT0 access=RW value=0x04D6 code=0"));
  TEST_ASSERT_TRUE(contains(fixture, "decode kind=status"));
  TEST_ASSERT_TRUE(contains(fixture, "decode kind=data"));
  TEST_ASSERT_TRUE(contains(fixture, "frequency_hz="));
  TEST_ASSERT_TRUE(contains(fixture, "wake_settle_us="));
  TEST_ASSERT_TRUE(contains(fixture, "microamps="));
  TEST_ASSERT_TRUE(contains(fixture, "sd state=released outcome=SUCCESS code=0"));
  TEST_ASSERT_EQUAL_UINT16(2U, fixture.sdWriteCalls);
  TEST_ASSERT_EQUAL_UINT16(1U, fixture.sdReadCalls);
  // STATUS, status_raw, INIT_IDRIVE, reg, and wreg each transfer once. READY
  // reports CONFIG_DIRTY without touching the bus before configuration applies.
  TEST_ASSERT_EQUAL_UINT16(5U, fixture.fake.transferCalls);
}

void test_cli_lifecycle_recovery_cancellation_failure_and_cached_result_paths() {
  CliFixture fixture;
  LDC161x::LDC161x device;
  ldc161x_cli::Cli cli(device, fixturePlatform(fixture));

  cli.processCommand("bind");
  TEST_ASSERT_TRUE(device.isBound());
  initializeToSleeping(cli, device, fixture);
  fixture.clearOutput();
  TEST_ASSERT_EQUAL_UINT8(
      static_cast<uint8_t>(ldc161x_cli::PromptAction::NONE),
      static_cast<uint8_t>(cli.processCommand("apply")));
  cli.processCommand("job");
  TEST_ASSERT_TRUE_MESSAGE(contains(fixture, "job active=1"), fixture.output);
  serviceToIdle(cli, fixture);
  cli.processCommand("result");
  TEST_ASSERT_TRUE(contains(fixture, "kind=APPLY_CONFIG outcome=SUCCESS"));

  fixture.clearOutput();
  cli.processCommand("resetreapply 5000 confirm");
  serviceToIdle(cli, fixture);
  TEST_ASSERT_TRUE(contains(fixture, "command=resetreapply"));
  cli.processCommand("wake");
  serviceToIdle(cli, fixture);
  TEST_ASSERT_TRUE(contains(fixture, "kind=WAKE outcome=SUCCESS"));
  TEST_ASSERT_TRUE(contains(fixture, "phase=WRITE_FINAL_CONFIG reg=0x1A"));
  fixture.clearOutput();
  cli.processCommand("wake");
  TEST_ASSERT_TRUE(contains(fixture, "wake already_active=1"));
  TEST_ASSERT_TRUE(
      contains(fixture, "CLI result: command=wake session=0 outcome=SUCCESS code=0"));
  cli.processCommand("sleep");
  cli.processCommand("invalidate confirm");
  TEST_ASSERT_TRUE(contains(fixture, "command=invalidate outcome=SUCCESS"));
  cli.processCommand("busrecover confirm");
  TEST_ASSERT_EQUAL_UINT16(1U, fixture.recoveryCalls);
  TEST_ASSERT_TRUE(contains(fixture, "command=busrecover outcome=SUCCESS"));
  cli.processCommand("drv");
  cli.processCommand("state");
  TEST_ASSERT_TRUE(contains(fixture, "drv bound=1"));
  TEST_ASSERT_TRUE(contains(fixture, "state bound=1"));

  cli.processCommand("end");
  TEST_ASSERT_FALSE(device.isBound());
  cli.processCommand("bind");
  fixture.clearOutput();
  cli.processCommand("init");
  TEST_ASSERT_EQUAL_UINT8(
      static_cast<uint8_t>(ldc161x_cli::PromptAction::NONE),
      static_cast<uint8_t>(cli.processCommand("cancel")));
  TEST_ASSERT_EQUAL_UINT8(
      static_cast<uint8_t>(ldc161x_cli::PromptAction::PRINT),
      static_cast<uint8_t>(serviceToIdle(cli, fixture)));
  TEST_ASSERT_TRUE(contains(fixture, "command=init session=0 outcome=CANCELLED"));

  fixture.clearOutput();
  cli.processCommand("scan");
  TEST_ASSERT_EQUAL_UINT8(
      static_cast<uint8_t>(ldc161x_cli::PromptAction::PRINT),
      static_cast<uint8_t>(cli.processCommand("cancel")));
  TEST_ASSERT_TRUE(contains(fixture, "command=discover"));
  TEST_ASSERT_TRUE(contains(fixture, "outcome=CANCELLED"));

  fixture.clearOutput();
  fixture.fake.clearIo();
  fixture.fake.failOnTransfer(
      1U, LDC161x::Status::Error(LDC161x::Err::I2C_TIMEOUT,
                                 "CLI forced init failure", -9100));
  cli.processCommand("init");
  serviceToIdle(cli, fixture);
  TEST_ASSERT_TRUE(contains(fixture, "outcome=FAILED"));
  TEST_ASSERT_TRUE(contains(fixture, "detail=-9100"));
}

void test_cli_dump_verify_selftest_sampling_stress_soak_and_failures() {
  CliFixture fixture;
  LDC161x::LDC161x device;
  ldc161x_cli::Cli cli(device, fixturePlatform(fixture));
  TEST_ASSERT_TRUE(device.bind(fixtureConfig(&fixture)).ok());
  initializeAndWake(cli, device, fixture);

  fixture.clearOutput();
  fixture.fake.clearIo();
  cli.processCommand("dump config");
  serviceToIdle(cli, fixture);
  TEST_ASSERT_TRUE(contains(fixture, "dump_config register="));
  TEST_ASSERT_TRUE(contains(fixture, "dump complete scope=config count="));

  fixture.clearOutput();
  fixture.fake.clearIo();
  cli.processCommand("dump all confirm");
  serviceToIdle(cli, fixture);
  TEST_ASSERT_TRUE(contains(fixture, "DATA and STATUS reads consume"));
  TEST_ASSERT_TRUE(contains(fixture, "dump complete scope=all count="));

  fixture.clearOutput();
  fixture.fake.clearIo();
  cli.processCommand("verify");
  serviceToIdle(cli, fixture);
  TEST_ASSERT_TRUE(contains(fixture, "checked="));
  TEST_ASSERT_TRUE(contains(fixture, "matched="));
  TEST_ASSERT_TRUE(contains(fixture, "read_failures="));

  fixture.clearOutput();
  fixture.fake.clearIo();
  fixture.fake.failOnTransfer(
      1U, LDC161x::Status::Error(LDC161x::Err::I2C_TIMEOUT,
                                 "CLI forced verify read failure", -9190));
  cli.processCommand("verify");
  serviceToIdle(cli, fixture);
  TEST_ASSERT_TRUE(contains(
      fixture,
      "verify complete checked=23 matched=22 mismatched=0 read_failures=1"));
  TEST_ASSERT_TRUE(contains(fixture, "outcome=FAILED"));

  fixture.clearOutput();
  fixture.fake.clearIo();
  fixture.fake.injectConversion(0U, 0x01234567U);
  cli.processCommand("selftest");
  serviceToIdle(cli, fixture);
  TEST_ASSERT_TRUE(contains(fixture, "selftest identity=completed config=completed status=completed helpers=completed"));
  TEST_ASSERT_TRUE(contains(fixture, "Selftest result: pass="));

  fixture.clearOutput();
  fixture.fake.clearIo();
  fixture.fake.injectConversion(0U, 0x01234567U);
  cli.processCommand("samplerate 0 1");
  serviceToIdle(cli, fixture);
  TEST_ASSERT_TRUE(contains(fixture, "SampleRate result: requested=1 ok=1 fail=0"));
  TEST_ASSERT_TRUE(contains(fixture, "ready_status_raw=0x0048"));

  fixture.clearOutput();
  fixture.fake.clearIo();
  fixture.fake.injectConversion(0U, 0x01234567U);
  cli.processCommand("stress 2 0x01");
  serviceToIdle(cli, fixture);
  TEST_ASSERT_TRUE(contains(fixture, "Stress result: requested=2 ok=2 fail=0"));

  fixture.clearOutput();
  fixture.fake.clearIo();
  fixture.fake.injectConversion(0U, 0x01234567U);
  cli.processCommand("stress_mix 1 0x01 confirm");
  serviceToIdle(cli, fixture);
  TEST_ASSERT_TRUE(contains(fixture, "StressMix results: requested=1 ok=1 fail=0"));

  fixture.clearOutput();
  fixture.fake.clearIo();
  fixture.fake.injectConversion(0U, 0x01234567U);
  cli.processCommand("soak 1 0x01");
  serviceToIdle(cli, fixture, 128U, 100U);
  TEST_ASSERT_TRUE(contains(fixture, "Soak results: seconds=1 cycles="));

  fixture.clearOutput();
  fixture.fake.clearIo();
  fixture.fake.failOnTransfer(
      1U, LDC161x::Status::Error(LDC161x::Err::I2C_BUS,
                                 "CLI forced probe failure", -9200));
  cli.processCommand("probe");
  serviceToIdle(cli, fixture);
  TEST_ASSERT_TRUE(contains(fixture, "command=probe"));
  TEST_ASSERT_TRUE(contains(fixture, "outcome=FAILED"));

  fixture.clearOutput();
  fixture.fake.clearIo();
  fixture.fake.reg[LDC161x::cmd::REG_RCOUNT0] ^= 1U;
  cli.processCommand("verify");
  serviceToIdle(cli, fixture);
  TEST_ASSERT_TRUE(contains(fixture, "mismatched=1"));
  TEST_ASSERT_TRUE(contains(fixture, "outcome=FAILED"));
}

void test_cli_samplerate_requires_ready_fresh_valid_fault_free_in_bounds_samples() {
  CliFixture fixture;
  LDC161x::LDC161x device;
  ldc161x_cli::Cli cli(device, fixturePlatform(fixture));
  TEST_ASSERT_TRUE(device.bind(fixtureConfig(&fixture)).ok());
  initializeAndWake(cli, device, fixture);

  fixture.clearOutput();
  fixture.fake.clearIo();
  fixture.fake.injectConversion(0U, 0x01234567U);
  cli.processCommand("samplerate 0 1");
  serviceToIdle(cli, fixture);
  TEST_ASSERT_TRUE(contains(fixture, "samplerate_ready sample=0 check=1 ready=1"));
  TEST_ASSERT_TRUE(contains(fixture, "selected=1 valid=1 fresh=1 error=0 newer_pending=0 within_bounds=1"));
  TEST_ASSERT_TRUE(contains(fixture, "requested=1 ok=1 fail=0"));
  TEST_ASSERT_TRUE(contains(fixture, "outcome=SUCCESS code=0"));

  fixture.clearOutput();
  fixture.fake.clearIo();
  fixture.fake.injectConversion(0U, 0x01234567U);
  cli.processCommand("samplerate 0 1");
  ++fixture.nowMs;
  TEST_ASSERT_EQUAL_UINT8(
      static_cast<uint8_t>(ldc161x_cli::PromptAction::NONE),
      static_cast<uint8_t>(cli.service()));
  fixture.fake.unreadMask = 0U;
  serviceToIdle(cli, fixture, 64U, 100U);
  TEST_ASSERT_TRUE(contains(fixture, "ready=0"));
  TEST_ASSERT_TRUE(contains(fixture, "requested=1 ok=0 fail=1"));
  TEST_ASSERT_TRUE(contains(fixture, "outcome=FAILED"));

  fixture.clearOutput();
  fixture.fake.clearIo();
  fixture.fake.injectConversion(0U, 0x01234567U,
                                LDC161x::cmd::MASK_DATA_ERR_AE);
  cli.processCommand("samplerate 0 1");
  serviceToIdle(cli, fixture);
  TEST_ASSERT_TRUE(contains(fixture, "error=1"));
  TEST_ASSERT_TRUE(contains(fixture, "outcome=FAILED"));

  fixture.clearOutput();
  fixture.fake.clearIo();
  fixture.fake.injectConversion(0U, 1U);
  cli.processCommand("samplerate 0 1");
  serviceToIdle(cli, fixture);
  TEST_ASSERT_TRUE(contains(fixture, "within_bounds=0"));
  TEST_ASSERT_TRUE(contains(fixture, "frequency outside configured bounds"));
  TEST_ASSERT_TRUE(contains(fixture, "outcome=FAILED"));

  fixture.clearOutput();
  fixture.fake.clearIo();
  cli.processCommand("samplerate 0 1");
  serviceToIdle(cli, fixture, 64U, 100U);
  TEST_ASSERT_TRUE(contains(fixture, "ready=0"));
  TEST_ASSERT_TRUE(contains(fixture, "readiness deadline expired"));
  TEST_ASSERT_TRUE(contains(fixture, "requested=1 ok=0 fail=1"));
  TEST_ASSERT_TRUE(contains(fixture, "outcome=FAILED"));

  fixture.clearOutput();
  fixture.fake.clearIo();
  fixture.fake.injectConversion(0U, 0x01234567U);
  fixture.fake.failOnTransfer(
      2U, LDC161x::Status::Error(LDC161x::Err::I2C_TIMEOUT,
                                 "CLI forced sample failure", -9300));
  cli.processCommand("samplerate 0 1");
  serviceToIdle(cli, fixture);
  TEST_ASSERT_TRUE(contains(
      fixture, "Operation result: operation="));
  TEST_ASSERT_TRUE(contains(fixture, "kind=ACQUIRE outcome=FAILED effects="));
  TEST_ASSERT_TRUE(contains(fixture, "detail=-9300"));
  fixture.clearOutput();
  cli.processCommand("result");
  TEST_ASSERT_TRUE(contains(fixture, "kind=ACQUIRE outcome=FAILED effects="));
  TEST_ASSERT_TRUE(contains(fixture, "detail=-9300"));
}

void test_cli_samplerate_accepts_coherent_sample_with_newer_pending_evidence() {
  CliFixture fixture;
  LDC161x::LDC161x device;
  ldc161x_cli::Cli cli(device, fixturePlatform(fixture));
  TEST_ASSERT_TRUE(device.bind(fixtureConfig(&fixture)).ok());
  initializeAndWake(cli, device, fixture);

  // The fake injects after the LSB here. newer_pending only reports unread
  // data again at STATUS-after and does not invalidate the captured pair.
  fixture.clearOutput();
  fixture.fake.clearIo();
  fixture.fake.injectConversion(0U, 0x01234567U);
  fixture.fake.scheduleConversionAfter(3U, 0U, 0x07654321U);
  cli.processCommand("samplerate 0 1");
  serviceToIdle(cli, fixture);
  TEST_ASSERT_TRUE(contains(
      fixture,
      "selected=1 valid=1 fresh=1 error=0 newer_pending=1 within_bounds=1"));
  TEST_ASSERT_TRUE(contains(
      fixture,
      "session_channel=0 selected=1 valid=1 fresh=1 error=0 newer_pending=1 bounds_fail=0"));
  TEST_ASSERT_TRUE(contains(fixture, "requested=1 ok=1 fail=0"));
  TEST_ASSERT_TRUE(contains(fixture, "outcome=SUCCESS code=0"));

  // A sample rejected for another reason still reports newer_pending as
  // detail bit 0x10: selected 0x01 | valid 0x02 | fresh 0x04 |
  // newer_pending 0x10 = 23.
  fixture.clearOutput();
  fixture.fake.clearIo();
  fixture.fake.injectConversion(0U, 1U);
  fixture.fake.scheduleConversionAfter(3U, 0U, 1U);
  cli.processCommand("samplerate 0 1");
  serviceToIdle(cli, fixture);
  TEST_ASSERT_TRUE(contains(
      fixture,
      "selected=1 valid=1 fresh=1 error=0 newer_pending=1 within_bounds=0"));
  TEST_ASSERT_TRUE(contains(fixture, "frequency outside configured bounds"));
  TEST_ASSERT_TRUE(contains(fixture, "detail=23"));
  TEST_ASSERT_TRUE(contains(fixture, "requested=1 ok=0 fail=1"));
  TEST_ASSERT_TRUE(contains(fixture, "outcome=FAILED"));
}

void test_cli_samplerate_owns_readiness_and_preserves_one_deadline() {
  for (uint8_t useIntb = 0U; useIntb < 2U; ++useIntb) {
    CliFixture fixture;
    LDC161x::LDC161x device;
    ldc161x_cli::Cli cli(device, fixturePlatform(fixture));
    LDC161x::Config config = fixtureConfig(&fixture);
    if (useIntb == 0U) {
      config.intbAsserted = nullptr;
      config.intbDisabled = true;
    }
    TEST_ASSERT_TRUE(device.bind(config).ok());
    initializeAndWake(cli, device, fixture);
    fixture.clearOutput();
    fixture.fake.clearIo();
    // The first complete acquisition has no conversion. The next one must
    // retain fresh evidence from its own initial STATUS, without a pre-read.
    fixture.fake.scheduleConversionAfter(4U, 0U, 0x01234567U);
    cli.processCommand("samplerate 0 1");
    ++fixture.nowMs;
    (void)cli.service();
    TEST_ASSERT_TRUE(device.jobProgress().active);
    const uint64_t deadline = device.jobProgress().deadlineMs;
    for (uint8_t pass = 0U; pass < 4U; ++pass) {
      ++fixture.nowMs;
      const uint16_t before = fixture.fake.transferCalls;
      (void)cli.service();
      TEST_ASSERT_EQUAL_UINT16(before + 1U, fixture.fake.transferCalls);
    }
    TEST_ASSERT_FALSE(device.jobProgress().active);
    TEST_ASSERT_TRUE(cli.asynchronousWorkActive());
    ++fixture.nowMs;
    (void)cli.service();
    TEST_ASSERT_TRUE(device.jobProgress().active);
    TEST_ASSERT_EQUAL_UINT64(deadline, device.jobProgress().deadlineMs);
    serviceToIdle(cli, fixture);
    TEST_ASSERT_EQUAL_UINT16(8U, fixture.fake.transferCalls);
    TEST_ASSERT_TRUE(contains(fixture, "check=1 ready=0"));
    TEST_ASSERT_TRUE(contains(fixture, "check=2 ready=1"));
    TEST_ASSERT_TRUE(contains(fixture, "requested=1 ok=1 fail=0"));
    TEST_ASSERT_TRUE(contains(fixture, "outcome=SUCCESS code=0"));

    fixture.clearOutput();
    fixture.fake.clearIo();
    cli.processCommand("samplerate 0 1");
    ++fixture.nowMs;
    (void)cli.service();
    fixture.nowMs = device.jobProgress().deadlineMs;
    (void)cli.service();
    serviceToIdle(cli, fixture);
    TEST_ASSERT_EQUAL_UINT16(0U, fixture.fake.transferCalls);
    TEST_ASSERT_TRUE(contains(fixture, "kind=ACQUIRE outcome=TIMED_OUT"));
    TEST_ASSERT_TRUE(contains(fixture, "requested=1 ok=0 fail=1"));
  }

  CliFixture fixture;
  LDC161x::LDC161x device;
  ldc161x_cli::Cli cli(device, fixturePlatform(fixture));
  LDC161x::Config config = fixtureConfig(&fixture);
  config.errorReporting.dataReady = false;
  TEST_ASSERT_TRUE(device.bind(config).ok());
  initializeAndWake(cli, device, fixture);
  fixture.clearOutput();
  fixture.fake.clearIo();
  fixture.fake.injectConversion(0U, 0x01234567U);
  cli.processCommand("samplerate 0 1");
  serviceToIdle(cli, fixture);
  TEST_ASSERT_EQUAL_UINT16(4U, fixture.fake.transferCalls);
  TEST_ASSERT_TRUE(contains(fixture, "ready=1 status_snapshot=1 status_raw=0x0008"));
  TEST_ASSERT_TRUE(contains(fixture, "requested=1 ok=1 fail=0"));
}

void test_cli_samplerate_accepts_fresh_channel_before_scan_drdy() {
  CliFixture fixture;
  LDC161x::LDC161x device;
  ldc161x_cli::Cli cli(device, fixturePlatform(fixture));
  LDC161x::Config config = fixtureConfig(&fixture);
  config.mode = LDC161x::OperatingMode::MULTI_CHANNEL_SEQUENTIAL;
  config.activeChannel = LDC161x::Channel::NONE;
  config.rrSequence = LDC161x::RRSequence::CH0_CH1;
  config.channels = LDC161x::ChannelMask{0x03U};
  config.channel[1].expectedSensorMinHz = config.channel[0].expectedSensorMinHz;
  config.channel[1].expectedSensorMaxHz = config.channel[0].expectedSensorMaxHz;
  TEST_ASSERT_TRUE(device.bind(config).ok());
  initializeAndWake(cli, device, fixture);
  fixture.clearOutput();
  fixture.fake.clearIo();
  // CH0 completed; CH1 has not. DRDY denotes end-of-scan, but CH0 already
  // has a new conversion and its original unread evidence must be retained.
  fixture.fake.injectConversion(0U, 0x01234567U);
  cli.processCommand("samplerate 0 1");
  serviceToIdle(cli, fixture);
  TEST_ASSERT_EQUAL_UINT16(4U, fixture.fake.transferCalls);
  TEST_ASSERT_TRUE(contains(fixture, "ready=1 status_snapshot=1 status_raw=0x0008"));
  TEST_ASSERT_TRUE(contains(fixture, "requested=1 ok=1 fail=0"));
  TEST_ASSERT_TRUE(contains(fixture, "outcome=SUCCESS code=0"));
}

void test_cli_session_cancel_and_deadline_keep_terminal_outcome() {
  CliFixture fixture;
  LDC161x::LDC161x device;
  ldc161x_cli::Cli cli(device, fixturePlatform(fixture));
  TEST_ASSERT_TRUE(device.bind(fixtureConfig(&fixture)).ok());
  initializeAndWake(cli, device, fixture);

  fixture.clearOutput();
  fixture.fake.clearIo();
  fixture.fake.injectConversion(0U, 0x01234567U);
  cli.processCommand("watch 1 2");
  ++fixture.nowMs;
  (void)cli.service();
  ++fixture.nowMs;
  (void)cli.service();
  TEST_ASSERT_TRUE(device.jobProgress().active);
  cli.processCommand("cancel");
  serviceToIdle(cli, fixture);
  TEST_ASSERT_TRUE(contains(fixture, "kind=ACQUIRE outcome=CANCELLED"));
  TEST_ASSERT_FALSE(contains(fixture, "kind=ACQUIRE outcome=FAILED"));
  TEST_ASSERT_FALSE(contains(fixture, "first_failure"));

  fixture.clearOutput();
  fixture.fake.clearIo();
  fixture.fake.injectConversion(0U, 0x01234567U);
  cli.processCommand("watch 1 1");
  ++fixture.nowMs;
  (void)cli.service();
  fixture.nowMs += 2500U;
  (void)cli.service();
  serviceToIdle(cli, fixture);
  TEST_ASSERT_TRUE(contains(fixture, "kind=ACQUIRE outcome=TIMED_OUT"));
  TEST_ASSERT_FALSE(contains(fixture, "kind=ACQUIRE outcome=FAILED"));
}

void runCommand(ldc161x_cli::Cli& cli, CliFixture& fixture, const char* command) {
  fixture.clearOutput();
  cli.processCommand(command);
  serviceToIdle(cli, fixture);
}

void checkDisplay(ldc161x_cli::Cli& cli, CliFixture& fixture,
                  const char* command, const char* expected) {
  const uint16_t before = fixture.fake.transferCalls;
  runCommand(cli, fixture, command);
  TEST_ASSERT_EQUAL_UINT16(before, fixture.fake.transferCalls);
  TEST_ASSERT_TRUE_MESSAGE(contains(fixture, expected), fixture.output);
}

void checkCachedRead(ldc161x_cli::Cli& cli, CliFixture& fixture,
                     const char* batch) {
  checkDisplay(cli, fixture, "last", batch);
  checkDisplay(cli, fixture, "last 0", batch);
  checkDisplay(cli, fixture, "result", batch);
  TEST_ASSERT_TRUE(contains(fixture, "kind=ACQUIRE outcome=SUCCESS"));
}

void checkProfileEdit(const char* edit, const char* newValues) {
  CliFixture fixture;
  LDC161x::LDC161x device;
  ldc161x_cli::Cli cli(device, fixturePlatform(fixture));
  TEST_ASSERT_TRUE(device.bind(fixtureConfig(&fixture)).ok());
  initializeAndWake(cli, device, fixture);

  char batch[768];
  auto readAndCheck = [&](unsigned revision, const char* values) {
    fixture.fake.injectConversion(0, 0x01234567U);
    runCommand(cli, fixture, "read 0x01");
    const int length = std::snprintf(
        batch, sizeof(batch),
        "batch type=SEQUENTIAL_READOUT selected=0x01 valid=0x01 fresh=0x01 "
        "error=0x00 newer_pending=0x00 revision=%u completed_ms=%llu simultaneous=0\n"
        "status_before=0x0048 observed=1 raw=0x0048 drdy=1 unread=0x01 "
        "err_ch=255 ur=0 or=0 wd=0 ah=0 al=0 zc=0\n"
        "status_after=0x0000 observed=1 raw=0x0000 drdy=0 unread=0x00 "
        "err_ch=255 ur=0 or=0 wd=0 ah=0 al=0 zc=0\n"
        "sample channel=0 msb=0x0123 lsb=0x4567 raw=0x1234567 raw28=0x1234567 "
        "quality=0x0001 quality_names=FRESH frequency_hz=%s\n",
        revision, static_cast<unsigned long long>(fixture.nowMs), values);
    TEST_ASSERT_TRUE(length > 0 && static_cast<size_t>(length) < sizeof(batch));
    TEST_ASSERT_TRUE_MESSAGE(contains(fixture, batch), fixture.output);
    checkCachedRead(cli, fixture, batch);
  };
  readAndCheck(1, "3057777.691633 bounds=PASS");
  runCommand(cli, fixture, "sleep");
  checkDisplay(cli, fixture, edit, "outcome=STAGED");
  checkCachedRead(cli, fixture, batch);
  checkDisplay(cli, fixture, "profile discard", "outcome=DISCARDED");
  checkCachedRead(cli, fixture, batch);
  checkDisplay(cli, fixture, edit, "outcome=STAGED");
  checkDisplay(cli, fixture, "profile commit confirm",
               "profile_commit=COMMITTED config_revision=2");
  TEST_ASSERT_EQUAL_UINT32(2U, device.configRevision());
  checkCachedRead(cli, fixture, batch);

  runCommand(cli, fixture, "apply");
  checkDisplay(cli, fixture, "last", batch);
  checkDisplay(cli, fixture, "result", "kind=APPLY_CONFIG outcome=SUCCESS");
  TEST_ASSERT_FALSE(contains(fixture, "batch type="));
  runCommand(cli, fixture, "wake");
  checkDisplay(cli, fixture, "last", batch);
  checkDisplay(cli, fixture, "result", "kind=WAKE outcome=SUCCESS");
  TEST_ASSERT_FALSE(contains(fixture, "batch type="));
  readAndCheck(2, newValues);
}

void test_cli_cached_frequency_survives_divider_change() {
  checkProfileEdit("findiv 0 3", "4586666.537449 bounds=PASS");
}

void test_cli_cached_frequency_and_verdict_survive_divider_change() {
  checkProfileEdit("findiv 0 4", "6115555.383265 bounds=OUT_OF_RANGE");
}

void test_cli_cached_verdict_survives_bounds_change() {
  checkProfileEdit("sensorbounds 0 100000 3000000", "3057777.691633 bounds=OUT_OF_RANGE");
}

void test_cli_watch_keeps_deselected_channel_and_filtered_masks() {
  CliFixture fixture;
  fixture.useLdc1612 = true;
  LDC161x::LDC161x device;
  ldc161x_cli::Cli cli(device, fixturePlatform(fixture));
  auto config = fixtureConfig(&fixture);
  config.mode = LDC161x::OperatingMode::MULTI_CHANNEL_SEQUENTIAL;
  config.activeChannel = LDC161x::Channel::NONE;
  config.rrSequence = LDC161x::RRSequence::CH0_CH1;
  config.channels = LDC161x::ChannelMask{0x03U};
  config.channel[1] = config.channel[0];
  TEST_ASSERT_TRUE(device.bind(config).ok());
  initializeAndWake(cli, device, fixture);
  fixture.fake.injectConversion(0, 0x01234567U);
  fixture.fake.injectConversion(1, 0x01000000U);
  runCommand(cli, fixture, "watch 0x03 1 0");
  const char* ch1 =
      "sample channel=1 msb=0x0100 lsb=0x0000 raw=0x1000000 raw28=0x1000000 "
      "quality=0x0001 quality_names=FRESH frequency_hz=2687500.000000 bounds=PASS\n";
  auto checkBoth = [&]() {
    TEST_ASSERT_TRUE(contains(fixture, "selected=0x03 valid=0x03 fresh=0x03 "
                                       "error=0x00 newer_pending=0x00 revision=1 "));
    TEST_ASSERT_TRUE(contains(fixture, "sample channel=0 msb=0x0123 lsb=0x4567 "
                                       "raw=0x1234567 raw28=0x1234567 quality=0x0001 "
                                       "quality_names=FRESH frequency_hz=3057777.691633 bounds=PASS\n"));
    TEST_ASSERT_TRUE_MESSAGE(contains(fixture, ch1), fixture.output);
  };
  auto checkHistory = [&]() {
    checkDisplay(cli, fixture, "result", "kind=ACQUIRE outcome=SUCCESS");
    checkBoth();
    checkDisplay(cli, fixture, "last", "batch type=");
    checkBoth();
    checkDisplay(cli, fixture, "last 1", ch1);
    TEST_ASSERT_TRUE(contains(fixture, "selected=0x02 valid=0x02 fresh=0x02 "
                                       "error=0x00 newer_pending=0x00 revision=1 "));
    TEST_ASSERT_FALSE(contains(fixture, "sample channel=0"));
    checkDisplay(cli, fixture, "last 2", "usage: last [channel]");
    checkDisplay(cli, fixture, "last 3", "usage: last [channel]");
  };
  checkBoth();
  checkHistory();
  runCommand(cli, fixture, "sleep");
  checkDisplay(cli, fixture, "mode single 0", "outcome=STAGED");
  checkDisplay(cli, fixture, "profile commit confirm",
               "profile_commit=COMMITTED config_revision=2");
  checkHistory();
}

void test_cli_cache_tracks_complete_reads_across_failure_and_rebind() {
  CliFixture fixture;
  LDC161x::LDC161x device;
  ldc161x_cli::Cli cli(device, fixturePlatform(fixture));
  auto checkEmpty = [&]() {
    checkDisplay(cli, fixture, "last", "No cached sample batch");
    checkDisplay(cli, fixture, "result", "No cached terminal result");
  };
  checkEmpty();
  TEST_ASSERT_TRUE(device.bind(fixtureConfig(&fixture)).ok());
  initializeAndWake(cli, device, fixture);
  fixture.fake.injectConversion(0, 0x01234567U);
  runCommand(cli, fixture, "read 0x01");
  checkCachedRead(cli, fixture, "frequency_hz=3057777.691633 bounds=PASS");
  checkDisplay(cli, fixture, "last 1", "Channel absent from cached batch");
  fixture.fake.injectConversion(0, 0x01000000U);
  runCommand(cli, fixture, "read 0x01");
  const char* second = "raw28=0x1000000 quality=0x0001 quality_names=FRESH "
                       "frequency_hz=2687500.000000 bounds=PASS";
  checkCachedRead(cli, fixture, second);
  TEST_ASSERT_TRUE(contains(fixture, "revision=1 "));

  fixture.fake.injectConversion(0, 0x01234567U);
  fixture.fake.failOnTransfer(fixture.fake.transferCalls + 3U,
                              LDC161x::Status::Error(LDC161x::Err::I2C_ERROR, "LSB failed"));
  runCommand(cli, fixture, "read 0x01");
  checkDisplay(cli, fixture, "result", "kind=ACQUIRE outcome=FAILED");
  TEST_ASSERT_TRUE(contains(fixture, "LSB failed"));
  TEST_ASSERT_FALSE(contains(fixture, "batch type="));
  checkDisplay(cli, fixture, "last", second);
  checkDisplay(cli, fixture, "end", "command=end outcome=SUCCESS");
  checkEmpty();
  checkDisplay(cli, fixture, "bind", "command=bind outcome=SUCCESS");
  TEST_ASSERT_EQUAL_UINT32(1U, device.configRevision());
  checkEmpty();
}

void test_cli_complete_stale_and_faulted_batches_replace_history() {
  CliFixture fixture;
  LDC161x::LDC161x device;
  ldc161x_cli::Cli cli(device, fixturePlatform(fixture));
  TEST_ASSERT_TRUE(device.bind(fixtureConfig(&fixture)).ok());
  initializeAndWake(cli, device, fixture);
  fixture.fake.injectConversion(0, 0x01234567U);
  runCommand(cli, fixture, "read 0x01");
  runCommand(cli, fixture, "read 0x01");
  checkCachedRead(cli, fixture, "quality_names=STALE frequency_hz=3057777.691633 bounds=PASS");
  fixture.fake.injectConversion(0, 0x01000000U, LDC161x::cmd::MASK_DATA_ERR_WD);
  runCommand(cli, fixture, "read 0x01");
  const char* fault = "quality_names=FRESH|WATCHDOG frequency_hz=2687500.000000 bounds=PASS";
  checkCachedRead(cli, fixture, fault);
  runCommand(cli, fixture, "sleep");
  checkDisplay(cli, fixture, "findiv 0 3", "outcome=STAGED");
  checkDisplay(cli, fixture, "freq desired 0 0x1000000", "frequency_hz=2687500.000000 code=0");
  checkDisplay(cli, fixture, "freq staged 0 0x1000000", "frequency_hz=4031250.000000 code=0");
  checkDisplay(cli, fixture, "profile commit confirm", "profile_commit=COMMITTED");
  checkCachedRead(cli, fixture, fault);
}

void test_cli_foreign_and_delayed_results_do_not_borrow_cached_values() {
  CliFixture fixture;
  LDC161x::LDC161x device;
  ldc161x_cli::Cli cli(device, fixturePlatform(fixture));
  auto config = fixtureConfig(&fixture);
  TEST_ASSERT_TRUE(device.bind(config).ok());
  initializeAndWake(cli, device, fixture);
  fixture.fake.injectConversion(0, 0x01234567U);
  runCommand(cli, fixture, "read 0x01");
  fixture.clearOutput();
  fixture.fake.injectConversion(0, 0x01000000U);
  TEST_ASSERT_TRUE(device.startAcquire(config.channels, 99U, fixture.nowMs + 100U).inProgress());
  serviceToIdle(cli, fixture);
  TEST_ASSERT_TRUE(contains(fixture, "unmatched terminal result"));
  TEST_ASSERT_TRUE(contains(fixture, "raw28=0x1000000"));
  TEST_ASSERT_TRUE(contains(fixture, "frequency_hz=2687500.000000 bounds=PASS"));
  checkCachedRead(cli, fixture, "frequency_hz=3057777.691633 bounds=PASS");

  // Queue a correlated result, then change the profile before the CLI drains it.
  fixture.clearOutput();
  fixture.fake.injectConversion(0, 0x01000000U);
  cli.processCommand("read 0x01");
  TEST_ASSERT_TRUE(device.poll(++fixture.nowMs, 4U).ok());
  TEST_ASSERT_TRUE(device.sleep().ok());
  config.channel[0].finDivider = 3;
  TEST_ASSERT_TRUE(device.updateDesiredConfig(config).ok());
  cli.service();
  TEST_ASSERT_TRUE(contains(fixture, "raw28=0x1000000"));
  checkCachedRead(cli, fixture, "frequency_hz=unavailable bounds=UNKNOWN frequency_code=2");
}

void test_cli_nonacquisition_stress_preserves_last_batch_without_false_failure() {
  CliFixture fixture;
  LDC161x::LDC161x device;
  ldc161x_cli::Cli cli(device, fixturePlatform(fixture));
  TEST_ASSERT_TRUE(device.bind(fixtureConfig(&fixture)).ok());
  initializeAndWake(cli, device, fixture);

  fixture.fake.clearIo();
  fixture.fake.injectConversion(0U, 0x01234567U);
  cli.processCommand("read 0x01");
  serviceToIdle(cli, fixture);

  fixture.clearOutput();
  cli.processCommand("stress_reset 1 confirm");
  serviceToIdle(cli, fixture);
  TEST_ASSERT_TRUE(contains(
      fixture,
      "ResetStress result: requested=1 completed=1 ok=1 fail=0 "));
  TEST_ASSERT_FALSE(contains(fixture, "first_failure "));

  fixture.clearOutput();
  cli.processCommand("last 0");
  TEST_ASSERT_TRUE(contains(fixture, "raw28=0x1234567"));

  fixture.clearOutput();
  cli.processCommand("stress_busfreq 1 confirm");
  serviceToIdle(cli, fixture);
  TEST_ASSERT_TRUE(contains(
      fixture,
      "BusFrequencyStress result: requested=1 completed=1 ok=1 fail=0 "));
  TEST_ASSERT_TRUE(contains(fixture, "active_hz=400000 restored_hz=400000 restore_code=0"));
  TEST_ASSERT_FALSE(contains(fixture, "first_failure "));

  fixture.clearOutput();
  cli.processCommand("last 0");
  TEST_ASSERT_TRUE(contains(fixture, "raw28=0x1234567"));
}

void test_cli_prompt_actions_and_parser_boundaries_are_exact_and_bus_silent() {
  CliFixture fixture;
  LDC161x::LDC161x device;
  ldc161x_cli::Cli cli(device, fixturePlatform(fixture));
  TEST_ASSERT_TRUE(device.bind(fixtureConfig(&fixture)).ok());

  TEST_ASSERT_EQUAL_UINT8(
      static_cast<uint8_t>(ldc161x_cli::PromptAction::PRINT),
      static_cast<uint8_t>(cli.processCommand("help")));
  fixture.clearOutput();
  TEST_ASSERT_EQUAL_UINT8(
      static_cast<uint8_t>(ldc161x_cli::PromptAction::NONE),
      static_cast<uint8_t>(cli.processCommand("init")));
  TEST_ASSERT_EQUAL_UINT8(
      static_cast<uint8_t>(ldc161x_cli::PromptAction::NONE),
      static_cast<uint8_t>(cli.processCommand("job")));
  uint16_t promptCount = 0U;
  for (uint16_t pass = 0U; pass < 128U && cli.asynchronousWorkActive(); ++pass) {
    ++fixture.nowMs;
    if (cli.service() == ldc161x_cli::PromptAction::PRINT) ++promptCount;
  }
  TEST_ASSERT_FALSE(cli.asynchronousWorkActive());
  TEST_ASSERT_EQUAL_UINT16(1U, promptCount);
  TEST_ASSERT_EQUAL_UINT8(
      static_cast<uint8_t>(ldc161x_cli::PromptAction::NONE),
      static_cast<uint8_t>(cli.service()));

  fixture.clearOutput();
  fixture.fake.clearIo();
  TEST_ASSERT_EQUAL_UINT8(
      static_cast<uint8_t>(ldc161x_cli::PromptAction::NONE),
      static_cast<uint8_t>(cli.processCommand("scan")));
  TEST_ASSERT_TRUE(cli.asynchronousWorkActive());
  TEST_ASSERT_EQUAL_UINT8(
      static_cast<uint8_t>(ldc161x_cli::PromptAction::PRINT),
      static_cast<uint8_t>(cli.processCommand("cancel")));
  TEST_ASSERT_FALSE(cli.asynchronousWorkActive());
  TEST_ASSERT_EQUAL_UINT8(
      static_cast<uint8_t>(ldc161x_cli::PromptAction::NONE),
      static_cast<uint8_t>(cli.service()));
  TEST_ASSERT_TRUE(contains(fixture, "command=cancel outcome=SUCCESS"));

  fixture.fake.clearIo();
  char longLine[130];
  std::memset(longLine, 'x', sizeof(longLine) - 1U);
  longLine[sizeof(longLine) - 1U] = '\0';
  cli.processCommand(longLine);
  char unterminatedLine[128];
  std::memset(unterminatedLine, 'x', sizeof(unterminatedLine));
  cli.processCommand(unterminatedLine);
  cli.processCommand("help a b c d e f g h");
  cli.processCommand("timeout -1");
  cli.processCommand("timeout +1");
  cli.processCommand("timeout 0x100000000");
  char nonPrintable[] = {'h', 'e', 'l', 'p', '\x01', '\0'};
  cli.processCommand(nonPrintable);
  TEST_ASSERT_EQUAL_UINT16(0U, fixture.fake.transferCalls);
  TEST_ASSERT_TRUE(contains(fixture, "input exceeds"));
  TEST_ASSERT_TRUE(contains(fixture, "too many arguments"));
  TEST_ASSERT_TRUE(contains(fixture, "non-printable"));

  CliFixture missingClockFixture;
  LDC161x::LDC161x missingClockDevice;
  ldc161x_cli::Cli::Platform missingClockPlatform =
      fixturePlatform(missingClockFixture);
  missingClockPlatform.nowMs = nullptr;
  ldc161x_cli::Cli missingClockCli(missingClockDevice, missingClockPlatform);
  TEST_ASSERT_TRUE(
      missingClockDevice.bind(fixtureConfig(&missingClockFixture)).ok());
  TEST_ASSERT_EQUAL_UINT8(
      static_cast<uint8_t>(ldc161x_cli::PromptAction::PRINT),
      static_cast<uint8_t>(missingClockCli.processCommand("init")));
  TEST_ASSERT_EQUAL_UINT8(
      static_cast<uint8_t>(ldc161x_cli::PromptAction::PRINT),
      static_cast<uint8_t>(missingClockCli.processCommand("scan")));
  TEST_ASSERT_FALSE(missingClockCli.asynchronousWorkActive());
  TEST_ASSERT_EQUAL_UINT16(0U, missingClockFixture.fake.transferCalls);
  TEST_ASSERT_TRUE(contains(missingClockFixture, "monotonic clock callback"));
}

}  // namespace

/// Registration hook intentionally kept separate from test_basic.cpp so the
/// root test owner can place it in the single Unity main without a second main.
void registerLdc161xCliTests() {
  RUN_TEST(test_cli_fixed_memory_and_complete_colored_help);
  RUN_TEST(test_cli_strict_arguments_confirmation_and_zero_i2c_rejection);
  RUN_TEST(test_cli_staging_is_bus_silent_transactional_and_commit_is_explicit);
  RUN_TEST(test_cli_async_prompt_correlation_and_one_transfer_service_budget);
  RUN_TEST(test_cli_cooperative_probe_scan_watch_and_machine_evidence);
  RUN_TEST(test_cli_all_canonical_commands_reject_surplus_arguments_without_i2c);
  RUN_TEST(test_cli_all_aliases_dispatch_to_their_canonical_families);
  RUN_TEST(test_cli_complete_staged_profile_surface_is_silent_and_transactional);
  RUN_TEST(test_cli_selected_timing_minima_reject_invalid_staged_single_channel);
  RUN_TEST(test_cli_ldc1612_rejects_every_channel_2_3_staged_path_atomically);
  RUN_TEST(test_cli_reading_register_and_pure_helpers_emit_complete_evidence);
  RUN_TEST(test_cli_lifecycle_recovery_cancellation_failure_and_cached_result_paths);
  RUN_TEST(test_cli_dump_verify_selftest_sampling_stress_soak_and_failures);
  RUN_TEST(test_cli_samplerate_requires_ready_fresh_valid_fault_free_in_bounds_samples);
  RUN_TEST(test_cli_samplerate_accepts_coherent_sample_with_newer_pending_evidence);
  RUN_TEST(test_cli_samplerate_owns_readiness_and_preserves_one_deadline);
  RUN_TEST(test_cli_samplerate_accepts_fresh_channel_before_scan_drdy);
  RUN_TEST(test_cli_session_cancel_and_deadline_keep_terminal_outcome);
  RUN_TEST(test_cli_cached_frequency_survives_divider_change);
  RUN_TEST(test_cli_cached_frequency_and_verdict_survive_divider_change);
  RUN_TEST(test_cli_cached_verdict_survives_bounds_change);
  RUN_TEST(test_cli_watch_keeps_deselected_channel_and_filtered_masks);
  RUN_TEST(test_cli_cache_tracks_complete_reads_across_failure_and_rebind);
  RUN_TEST(test_cli_complete_stale_and_faulted_batches_replace_history);
  RUN_TEST(test_cli_foreign_and_delayed_results_do_not_borrow_cached_values);
  RUN_TEST(test_cli_nonacquisition_stress_preserves_last_batch_without_false_failure);
  RUN_TEST(test_cli_prompt_actions_and_parser_boundaries_are_exact_and_bus_silent);
}
