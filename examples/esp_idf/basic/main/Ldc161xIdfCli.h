#pragma once

#include <cstdarg>
#include <cstdint>

#include "LDC161x/LDC161x.h"

namespace ldc161x_idf_cli {

struct I2cBusInfo {
  bool open = false;
  int8_t port = -1;
  int8_t sda = -1;
  int8_t scl = -1;
  int8_t sdaLevel = -1;
  int8_t sclLevel = -1;
  uint8_t address = 0;
  uint32_t frequencyHz = 0;
};

struct I2cTransferStats {
  uint32_t writes = 0;
  uint32_t writeReads = 0;
  uint32_t discoveries = 0;
  uint32_t failures = 0;
  LDC161x::Status lastStatus = LDC161x::Status::Ok();
};

/// Tells the platform loop whether one prompt is due after a command/service
/// pass. Asynchronous work owns the outstanding prompt until it terminates.
enum class PromptAction : uint8_t {
  NONE,
  PRINT,
};

enum class CommandId : uint8_t {
  HELP,
  VERSION,
  COLOR,
  VERBOSE,
  BUS,
  BIND,
  END,
  INIT,
  APPLY,
  RESET_REAPPLY,
  SLEEP,
  WAKE,
  CANCEL,
  JOB,
  RESULT,
  INVALIDATE,
  BUS_RECOVER,
  BUS_FREQ,
  READ,
  LAST,
  WATCH,
  SAMPLE_RATE,
  READY,
  STATUS,
  STATUS_RAW,
  INTB,
  INIT_DRIVE,
  CFG,
  PROFILE,
  ADDR,
  VARIANT,
  MODE,
  REFCLK,
  DEGLITCH,
  ACTIVATION,
  TIMEOUT,
  RP,
  AUTOAMP,
  HIGH_CURRENT,
  INTB_CONFIG,
  ERRORS,
  ERROR,
  RCOUNT,
  SETTLE,
  FIN_DIV,
  FREF_DIV,
  OFFSET,
  DRIVE,
  SENSOR_BOUNDS,
  PROBE,
  DISCOVER,
  DUMP,
  VERIFY,
  REG,
  WREG,
  DECODE,
  FREQ,
  TIMING,
  DRIVE_UA,
  DRIVER,
  STATE,
  DIAG,
  XFER,
  SELFTEST,
  STRESS,
  STRESS_MIX,
  STRESS_ID,
  STRESS_RESET,
  STRESS_BUS_FREQ,
  SOAK,
  SD,
  UNKNOWN,
};

enum class SessionKind : uint8_t {
  NONE,
  PROBE,
  DISCOVER,
  DUMP_CONFIG,
  DUMP_ALL,
  VERIFY,
  WATCH,
  SAMPLE_RATE,
  STRESS,
  STRESS_MIX,
  STRESS_ID,
  STRESS_RESET,
  STRESS_BUS_FREQ,
  SOAK,
  SELF_TEST,
};

enum class SessionPhase : uint8_t {
  NONE,
  WAIT_INTERVAL,
  SAMPLE_READY,
  WAIT_ACQUIRE,
  PROBE_MANUFACTURER,
  PROBE_DEVICE,
  DISCOVER_MANUFACTURER,
  DISCOVER_DEVICE,
  DUMP_REGISTER,
  VERIFY_REGISTER,
  MIX_STATUS,
  MIX_READY,
  MIX_INTB,
  MIX_INIT_DRIVE,
  MIX_ACQUIRE,
  SELF_PURE,
  SELF_MANUFACTURER,
  SELF_DEVICE,
  SELF_STATUS,
  SELF_READY,
  SELF_INTB,
  SELF_INIT_DRIVE,
  SELF_VERIFY,
  SELF_ACQUIRE,
  STRESS_ID_MANUFACTURER,
  STRESS_ID_DEVICE,
  STRESS_RESET_SCHEDULE,
  STRESS_BUS_FREQ_SWITCH,
  STRESS_BUS_FREQ_RESTORE,
};

enum class OperationOwner : uint8_t {
  NONE,
  COMMAND,
  SESSION,
};

/// Native ESP-IDF diagnostic CLI. The surrounding application owns the
/// serial input buffer, bus, pins, scheduling, and recovery policy.
class Ldc161xIdfCli {
 public:
  using VPrintfFn = void (*)(void* user, const char* fmt, va_list args);
  using MakeConfigFn = LDC161x::Config (*)(void* user);
  using NowMsFn = uint64_t (*)(void* user);
  using I2cBusInfoFn = I2cBusInfo (*)(void* user);
  using I2cSetFrequencyFn = LDC161x::Status (*)(uint32_t frequencyHz,
                                                void* user);
  using I2cReadRegisterFn = LDC161x::Status (*)(uint8_t address,
                                                uint8_t registerAddress,
                                                uint16_t& value,
                                                uint32_t timeoutMs,
                                                void* user);
  using I2cTransferStatsFn = I2cTransferStats (*)(void* user);
  using I2cRecoverFn = LDC161x::Status (*)(void* user);
  using SdReadFn = LDC161x::Status (*)(bool& asserted, void* user);
  using SdWriteFn = LDC161x::Status (*)(bool asserted, void* user);

  struct Platform {
    void* user = nullptr;
    VPrintfFn vprintf = nullptr;
    MakeConfigFn makeConfig = nullptr;
    NowMsFn nowMs = nullptr;
    I2cBusInfoFn i2cBusInfo = nullptr;
    I2cSetFrequencyFn i2cSetFrequency = nullptr;
    I2cReadRegisterFn i2cReadRegister = nullptr;
    I2cTransferStatsFn i2cTransferStats = nullptr;
    I2cRecoverFn i2cRecover = nullptr;
    SdReadFn sdRead = nullptr;
    SdWriteFn sdWrite = nullptr;
    const char* platformName = "unknown";
    const char* frameworkName = "unknown";
    const char* frameworkVersion = "unknown";
    const char* idfVersion = "unknown";
    const char* targetName = "unknown";
    const char* i2cBackend = "unknown";
    uint32_t discoveryTimeoutMs = 50;
  };

  Ldc161xIdfCli(LDC161x::LDC161x& device, Platform platform);
  Ldc161xIdfCli(const Ldc161xIdfCli&) = delete;
  Ldc161xIdfCli& operator=(const Ldc161xIdfCli&) = delete;
  Ldc161xIdfCli(Ldc161xIdfCli&&) = delete;
  Ldc161xIdfCli& operator=(Ldc161xIdfCli&&) = delete;

  LDC161x::Config makeDefaultConfig() const;
  PromptAction processCommand(const char* commandLine);
  PromptAction service();
  bool asynchronousWorkActive() const;
  void printPrompt() const;
  void printStatus(const LDC161x::Status& status) const;
  void printHelp() const;
  void logError(const char* fmt, ...) const;
  void logInfo(const char* fmt, ...) const;
  void printf(const char* fmt, ...) const;
  void println(const char* text = "") const;
  uint64_t nowMs() const;

 private:
  static constexpr uint8_t MAX_TOKENS = 8;
  static constexpr uint16_t MAX_LINE_LENGTH = 127;
  static constexpr uint32_t MAX_SESSION_COUNT = 100000;

  struct ParsedLine {
    char storage[MAX_LINE_LENGTH + 1U]{};
    const char* argv[MAX_TOKENS]{};
    uint8_t argc = 0;
  };

  struct PendingOperation {
    OperationOwner owner = OperationOwner::NONE;
    LDC161x::OperationId id = 0;
    LDC161x::JobKind kind = LDC161x::JobKind::NONE;
    CommandId command = CommandId::UNKNOWN;
    uint64_t startedMs = 0;
  };

  struct BatchValues {
    double frequencyHz[4]{};
    bool withinBounds[4]{};
    LDC161x::Status status[4]{};
  };

  struct ChannelStats {
    uint32_t selected = 0;
    uint32_t valid = 0;
    uint32_t fresh = 0;
    uint32_t errors = 0;
    uint32_t newerPending = 0;
    uint32_t boundsFailures = 0;
    double minimumHz = 0.0;
    double maximumHz = 0.0;
    bool hasFrequency = false;
  };

  struct SessionStats {
    uint32_t requested = 0;
    uint32_t completed = 0;
    uint32_t passed = 0;
    uint32_t failed = 0;
    uint32_t skipped = 0;
    uint64_t startedMs = 0;
    uint32_t latencySamples = 0;
    uint64_t latencyTotalMs = 0;
    uint32_t minimumLatencyMs = UINT32_MAX;
    uint32_t maximumLatencyMs = 0;
    bool hasFailure = false;
    LDC161x::Status firstFailure = LDC161x::Status::Ok();
    LDC161x::Status lastFailure = LDC161x::Status::Ok();
    ChannelStats channel[4]{};
  };

  struct DiagnosticSession {
    SessionKind kind = SessionKind::NONE;
    SessionPhase phase = SessionPhase::NONE;
    CommandId command = CommandId::UNKNOWN;
    uint32_t id = 0;
    LDC161x::ChannelMask channels{};
    uint32_t count = 0;
    uint32_t index = 0;
    uint32_t periodMs = 0;
    uint64_t nextDueMs = 0;
    uint64_t readyDeadlineMs = 0;
    uint32_t readyChecks = 0;
    uint32_t sampleReadyChecks = 0;
    uint8_t channel = 0;
    uint8_t physicalChannel = 0;
    uint8_t discoveryAddress = 0x2A;
    uint8_t discoveryResponding = 0;
    uint8_t discoveryMatched = 0;
    uint8_t discoveryMismatched = 0;
    uint8_t discoveryFailed = 0;
    uint8_t registerIndex = 0;
    bool iterationFailed = false;
    bool stopRequested = false;
    uint16_t manufacturerId = 0;
    uint16_t deviceId = 0;
    uint32_t initialFrequencyHz = 0;
    uint32_t activeFrequencyHz = 0;
    uint32_t firstFailureIteration = UINT32_MAX;
    LDC161x::Status restoreStatus = LDC161x::Status::Ok();
    LDC161x::DeviceStatus lastReadyStatus{};
    bool hasReadyStatus = false;
    SessionStats stats{};
  };

  void vprintfToOutput(const char* fmt, va_list args) const;
  bool parseLine(const char* input, ParsedLine& parsed) const;
  CommandId resolveCommand(const char* token) const;
  bool commandAllowedWhileBusy(CommandId id) const;
  PromptAction usage(const char* synopsis) const;
  PromptAction promptActionForCurrentState() const;

  PromptAction handleCommand(CommandId id, const ParsedLine& line);
  PromptAction handleProfile(const ParsedLine& line);
  PromptAction handleSetting(CommandId id, const ParsedLine& line);
  PromptAction handleDump(const ParsedLine& line);
  PromptAction handleDecode(const ParsedLine& line);
  PromptAction handleSd(const ParsedLine& line);

  LDC161x::Status scheduleCommandJob(CommandId command,
                                     LDC161x::JobKind kind,
                                     LDC161x::ChannelMask channels,
                                     uint32_t deadlineMs);
  LDC161x::Status scheduleSessionJob(LDC161x::JobKind kind);
  LDC161x::Status scheduleSessionAcquire();
  void drainResults();
  void handleOperationResult(const LDC161x::OperationResult& result);
  void handleSessionOperationResult(const LDC161x::OperationResult& result);

  LDC161x::Status startSession(SessionKind kind, CommandId command,
                               uint32_t count = 0,
                               LDC161x::ChannelMask channels = {},
                               uint32_t periodMs = 0,
                               uint8_t channel = 0);
  void advanceSession(uint64_t nowMs);
  void advanceSamplingSession(uint64_t nowMs);
  void advanceMixedSession();
  void advanceProbeSession();
  void advanceDiscoverSession();
  void advanceIdentityStressSession();
  void advanceResetStressSession();
  void advanceBusFrequencyStressSession();
  void advanceDumpSession();
  void advanceVerifySession(bool selfTest);
  void advanceSelfTestSession();
  void stopActiveWork();
  void finishSession(const LDC161x::Status& status, const char* outcome);
  void printSessionSummary() const;
  void recordSessionFailure(const LDC161x::Status& status);
  void recordBatchStats();
  void recordLatency(uint64_t startedMs, uint64_t completedMs);
  void selfTestPass(const char* name);
  void selfTestFail(const char* name, const LDC161x::Status& status);
  void selfTestSkip(const char* name, const char* reason);

  void ensureStagedProfile();
  void resetStagedProfile();
  void discardStagedProfile();
  void markStagedChanged(const char* field);
  void printConfig(const LDC161x::Config& config, const char* label) const;
  void printDriver() const;
  void printBus() const;
  void printDiagnostics() const;
  I2cTransferStats transferStatsSinceBaseline() const;
  void printState() const;
  void printProgress() const;
  BatchValues calculateBatchValues(const LDC161x::SampleBatch& batch) const;
  void printResult(const LDC161x::OperationResult& result,
                   const BatchValues& values) const;
  void printBatch(const LDC161x::SampleBatch& batch,
                  const BatchValues& values) const;
  void printDeviceStatus(const LDC161x::DeviceStatus& status,
                         const char* label = "STATUS") const;
  void printConfigFault(const LDC161x::ConfigFault& fault) const;
  void printQuality(LDC161x::SampleQualityFlags quality) const;
  void printRegisterValue(uint8_t registerAddress, uint16_t value,
                          const char* scope) const;

  LDC161x::OperationId nextOperationId();
  uint32_t nextSessionId();

  LDC161x::LDC161x& _device;
  Platform _platform;
  LDC161x::OperationId _nextOperationId = 1;
  uint32_t _nextSessionId = 1;
  PendingOperation _pending{};
  DiagnosticSession _session{};
  LDC161x::OperationResult _lastResult{};
  LDC161x::SampleBatch _lastBatch{};
  BatchValues _lastValues{};
  bool _hasLastResult = false;
  bool _hasLastBatch = false;
  LDC161x::Config _stagedConfig{};
  bool _stagedInitialized = false;
  bool _stagedDirty = false;
  bool _colorEnabled = true;
  bool _verbose = false;
  bool _promptDeferred = false;
  uint64_t _lastNowMs = 0;
  I2cTransferStats _transferBaseline{};
};

}  // namespace ldc161x_idf_cli
