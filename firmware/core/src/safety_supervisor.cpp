/**
 * @file safety_supervisor.cpp
 * @brief Deterministic HYBRID safety, watchdog, and boot-rollback supervisor.
 */

#include "core/safety_supervisor.hpp"

#include <array>
#include <limits>

namespace embedded::core {
namespace {

constexpr std::uint32_t kCrc32Init = 0xFFFFFFFFU;
constexpr std::uint32_t kCrc32PolyReflected = 0xEDB88320U;
constexpr std::uint32_t kCrc32FinalXor = 0xFFFFFFFFU;
constexpr std::uint32_t kBitsPerByte = 8U;
constexpr std::uint32_t kByteMask = 0xFFU;

constexpr std::size_t kOffsetMagic = 0U;
constexpr std::size_t kOffsetVersion = 4U;
constexpr std::size_t kOffsetFlags = 6U;
constexpr std::size_t kOffsetBootAttempts = 8U;
constexpr std::size_t kOffsetConfirmed = 12U;
constexpr std::size_t kOffsetCrc32 = 16U;

constexpr std::uint32_t kMaxConfigBootAttempts = 100U;
constexpr std::uint32_t kMaxConfigTransientFaults = 1000U;
constexpr std::uint32_t kMaxConfigRecoveryTicks = 10000U;

void write_le16(std::uint8_t* dst, std::uint16_t value) noexcept {
    dst[0] = static_cast<std::uint8_t>(value & 0x00FFU);
    dst[1] = static_cast<std::uint8_t>((value >> 8U) & 0x00FFU);
}

void write_le32(std::uint8_t* dst, std::uint32_t value) noexcept {
    dst[0] = static_cast<std::uint8_t>(value & kByteMask);
    dst[1] = static_cast<std::uint8_t>((value >> 8U) & kByteMask);
    dst[2] = static_cast<std::uint8_t>((value >> 16U) & kByteMask);
    dst[3] = static_cast<std::uint8_t>((value >> 24U) & kByteMask);
}

std::uint16_t read_le16(const std::uint8_t* src) noexcept {
    const auto b0 = static_cast<std::uint16_t>(src[0]);
    const auto b1 = static_cast<std::uint16_t>(src[1]);
    return static_cast<std::uint16_t>(b0 | static_cast<std::uint16_t>(b1 << 8U));
}

std::uint32_t read_le32(const std::uint8_t* src) noexcept {
    const auto b0 = static_cast<std::uint32_t>(src[0]);
    const auto b1 = static_cast<std::uint32_t>(src[1]);
    const auto b2 = static_cast<std::uint32_t>(src[2]);
    const auto b3 = static_cast<std::uint32_t>(src[3]);
    return b0 | (b1 << 8U) | (b2 << 16U) | (b3 << 24U);
}

std::uint32_t saturating_increment(std::uint32_t value) noexcept {
    if (value < std::numeric_limits<std::uint32_t>::max()) {
        return value + 1U;
    }
    return value;
}

bool is_hal_valid(const SupervisorHal& hal) noexcept {
    const bool required_ok = hal_clock_is_valid(hal.clock) && hal_watchdog_is_valid(hal.watchdog) &&
                             hal_nvm_is_valid(hal.nvm);
    const bool optional_comm_ok = (hal.comm == nullptr) || hal_comm_is_valid(hal.comm);
    return required_ok && optional_comm_ok;
}

bool is_config_valid(const SupervisorConfig& config) noexcept {
    const bool wdt_ok = (config.wdt_timeout_ms >= HAL_WDT_MIN_TIMEOUT_MS) &&
                        (config.wdt_timeout_ms <= HAL_WDT_MAX_TIMEOUT_MS);
    const bool boot_ok =
        (config.max_boot_attempts >= 1U) && (config.max_boot_attempts <= kMaxConfigBootAttempts);
    const bool transient_ok = (config.max_transient_faults >= 1U) &&
                              (config.max_transient_faults <= kMaxConfigTransientFaults);
    const bool recovery_ok = (config.recovery_healthy_ticks >= 1U) &&
                             (config.recovery_healthy_ticks <= kMaxConfigRecoveryTicks);
    const bool timeouts_ok =
        (config.degraded_timeout_ms >= 1U) && (config.nvm_write_timeout_ms >= 1U);
    return wdt_ok && boot_ok && transient_ok && recovery_ok && timeouts_ok;
}

void enter_safe_state(SupervisorTelemetry& telemetry, FaultCode fault) noexcept {
    telemetry.state = SupervisorState::kSafeState;
    telemetry.latched_fault = fault;
    telemetry.consecutive_healthy_ticks = 0U;
}

hal_status_t trigger_rollback_and_latch(const hal_nvm_if_t* nvm,
                                        SupervisorTelemetry& telemetry,
                                        FaultCode cause_fault,
                                        hal_status_t cause_status) noexcept {
    const hal_status_t rollback_status = nvm->request_rollback(nvm->ctx);
    if (!hal_status_is_ok(rollback_status)) {
        telemetry.rollback_requested = false;
        enter_safe_state(telemetry, FaultCode::kRollbackFailed);
        return HAL_ERR_ROLLBACK;
    }
    telemetry.rollback_requested = true;
    enter_safe_state(telemetry, cause_fault);
    return cause_status;
}

}  // namespace

std::uint32_t compute_crc32(const std::uint8_t* data, std::size_t length) noexcept {
    if ((data == nullptr) || (length == 0U)) {
        return 0U;
    }

    std::uint32_t crc = kCrc32Init;
    for (std::size_t i = 0U; i < length; ++i) {
        crc ^= static_cast<std::uint32_t>(data[i]);
        for (std::uint32_t bit = 0U; bit < kBitsPerByte; ++bit) {
            if ((crc & 1U) != 0U) {
                crc = (crc >> 1U) ^ kCrc32PolyReflected;
            } else {
                crc >>= 1U;
            }
        }
    }
    return crc ^ kCrc32FinalXor;
}

hal_status_t serialize_boot_record(const BootHealthRecord& record,
                                   std::uint8_t* out_buf,
                                   std::size_t buf_cap) noexcept {
    if ((out_buf == nullptr) || (buf_cap < kBootHealthSerializedBytes)) {
        return HAL_ERR_INVALID_ARG;
    }

    write_le32(&out_buf[kOffsetMagic], kBootHealthMagic);
    write_le16(&out_buf[kOffsetVersion], kBootHealthVersion);
    write_le16(&out_buf[kOffsetFlags], record.flags);
    write_le32(&out_buf[kOffsetBootAttempts], record.boot_attempts);
    write_le32(&out_buf[kOffsetConfirmed], record.confirmed);

    const std::uint32_t crc = compute_crc32(out_buf, kOffsetCrc32);
    write_le32(&out_buf[kOffsetCrc32], crc);
    return HAL_OK;
}

hal_status_t deserialize_boot_record(const std::uint8_t* data,
                                     std::size_t data_len,
                                     BootHealthRecord& out_record) noexcept {
    if ((data == nullptr) || (data_len != kBootHealthSerializedBytes)) {
        return HAL_ERR_INVALID_ARG;
    }

    const std::uint32_t expected_crc = read_le32(&data[kOffsetCrc32]);
    const std::uint32_t actual_crc = compute_crc32(data, kOffsetCrc32);
    if (expected_crc != actual_crc) {
        return HAL_ERR_CRC;
    }

    const std::uint32_t magic = read_le32(&data[kOffsetMagic]);
    const std::uint16_t version = read_le16(&data[kOffsetVersion]);
    if ((magic != kBootHealthMagic) || (version != kBootHealthVersion)) {
        return HAL_ERR_CRC;
    }

    out_record.flags = read_le16(&data[kOffsetFlags]);
    out_record.boot_attempts = read_le32(&data[kOffsetBootAttempts]);
    out_record.confirmed = read_le32(&data[kOffsetConfirmed]);
    return HAL_OK;
}

hal_status_t SafetySupervisor::init(const SupervisorHal& hal,
                                    const SupervisorConfig& config) noexcept {
    hal_ = SupervisorHal{};
    config_ = SupervisorConfig{};
    telemetry_ = SupervisorTelemetry{};
    degraded_since_ms_ = 0U;
    initialized_ = false;

    if (!is_hal_valid(hal) || !is_config_valid(config)) {
        enter_safe_state(telemetry_, FaultCode::kInvalidConfig);
        return HAL_ERR_INVALID_ARG;
    }

    std::uint64_t now_ms = 0U;
    const hal_status_t clock_status = hal.clock->now_ms(hal.clock->ctx, &now_ms);
    if (!hal_status_is_ok(clock_status)) {
        enter_safe_state(telemetry_, FaultCode::kClockReadFailed);
        return clock_status;
    }

    const hal_status_t wdt_status = hal.watchdog->init(hal.watchdog->ctx, config.wdt_timeout_ms);
    if (!hal_status_is_ok(wdt_status)) {
        enter_safe_state(telemetry_, FaultCode::kWatchdogInitFailed);
        return wdt_status;
    }

    hal_ = hal;
    config_ = config;
    telemetry_.last_tick_ms = now_ms;
    telemetry_.state = SupervisorState::kSelfTest;
    initialized_ = true;
    return HAL_OK;
}

hal_status_t SafetySupervisor::run_self_test() noexcept {
    if (!initialized_ || (telemetry_.state != SupervisorState::kSelfTest)) {
        return HAL_ERR_NOT_READY;
    }

    std::array<std::uint8_t, kBootHealthSerializedBytes> read_buf{};
    std::size_t read_len = 0U;
    const hal_status_t read_status = hal_.nvm->read_record(
        hal_.nvm->ctx, HAL_NVM_BOOT_HEALTH_RECORD_ID, read_buf.data(), read_buf.size(), &read_len);
    if (!hal_status_is_ok(read_status)) {
        return trigger_rollback_and_latch(hal_.nvm, telemetry_, FaultCode::kNvmReadFailed,
                                          read_status);
    }

    BootHealthRecord record{};
    const hal_status_t decode_status = deserialize_boot_record(read_buf.data(), read_len, record);
    if (!hal_status_is_ok(decode_status)) {
        return trigger_rollback_and_latch(hal_.nvm, telemetry_, FaultCode::kNvmCrcMismatch,
                                          HAL_ERR_CRC);
    }

    const std::uint32_t next_attempts = saturating_increment(record.boot_attempts);
    telemetry_.boot_attempts = next_attempts;

    if ((record.confirmed == 0U) && (next_attempts > config_.max_boot_attempts)) {
        return trigger_rollback_and_latch(hal_.nvm, telemetry_, FaultCode::kBootAttemptsExceeded,
                                          HAL_ERR_ROLLBACK);
    }

    record.boot_attempts = next_attempts;
    record.confirmed = 1U;

    std::array<std::uint8_t, kBootHealthSerializedBytes> write_buf{};
    const hal_status_t encode_status =
        serialize_boot_record(record, write_buf.data(), write_buf.size());
    if (!hal_status_is_ok(encode_status)) {
        enter_safe_state(telemetry_, FaultCode::kNvmWriteFailed);
        return encode_status;
    }

    const hal_status_t write_status =
        hal_.nvm->write_record(hal_.nvm->ctx, HAL_NVM_BOOT_HEALTH_RECORD_ID, write_buf.data(),
                               write_buf.size(), config_.nvm_write_timeout_ms);
    if (!hal_status_is_ok(write_status)) {
        enter_safe_state(telemetry_, FaultCode::kNvmWriteFailed);
        return write_status;
    }

    const hal_status_t kick_status = hal_.watchdog->kick(hal_.watchdog->ctx);
    if (!hal_status_is_ok(kick_status)) {
        enter_safe_state(telemetry_, FaultCode::kWatchdogKickFailed);
        return kick_status;
    }

    telemetry_.boot_confirmed = true;
    telemetry_.transient_fault_count = 0U;
    telemetry_.consecutive_healthy_ticks = 0U;
    telemetry_.state = SupervisorState::kNormal;
    return HAL_OK;
}

hal_status_t SafetySupervisor::tick() noexcept {
    if (!initialized_ || ((telemetry_.state != SupervisorState::kNormal) &&
                          (telemetry_.state != SupervisorState::kDegraded))) {
        return HAL_ERR_NOT_READY;
    }

    std::uint64_t now_ms = 0U;
    const hal_status_t clock_status = hal_.clock->now_ms(hal_.clock->ctx, &now_ms);
    if (!hal_status_is_ok(clock_status)) {
        enter_safe_state(telemetry_, FaultCode::kClockReadFailed);
        return clock_status;
    }

    if (now_ms < telemetry_.last_tick_ms) {
        enter_safe_state(telemetry_, FaultCode::kClockAnomaly);
        return HAL_ERR_IO;
    }

    telemetry_.last_tick_ms = now_ms;

    if ((telemetry_.state == SupervisorState::kDegraded) &&
        ((now_ms - degraded_since_ms_) >=
         static_cast<std::uint64_t>(config_.degraded_timeout_ms))) {
        enter_safe_state(telemetry_, FaultCode::kDegradedTimeout);
        return HAL_ERR_TIMEOUT;
    }

    const hal_status_t kick_status = hal_.watchdog->kick(hal_.watchdog->ctx);
    if (!hal_status_is_ok(kick_status)) {
        enter_safe_state(telemetry_, FaultCode::kWatchdogKickFailed);
        return kick_status;
    }

    if (telemetry_.state == SupervisorState::kDegraded) {
        telemetry_.consecutive_healthy_ticks =
            saturating_increment(telemetry_.consecutive_healthy_ticks);
        if (telemetry_.consecutive_healthy_ticks >= config_.recovery_healthy_ticks) {
            telemetry_.state = SupervisorState::kNormal;
            telemetry_.transient_fault_count = 0U;
            telemetry_.consecutive_healthy_ticks = 0U;
            telemetry_.latched_fault = FaultCode::kNone;
            degraded_since_ms_ = 0U;
        }
    }

    return HAL_OK;
}

hal_status_t SafetySupervisor::report_transient_fault(FaultCode fault) noexcept {
    if (fault == FaultCode::kNone) {
        return HAL_ERR_INVALID_ARG;
    }

    if (!initialized_ || ((telemetry_.state != SupervisorState::kNormal) &&
                          (telemetry_.state != SupervisorState::kDegraded))) {
        return HAL_ERR_NOT_READY;
    }

    telemetry_.consecutive_healthy_ticks = 0U;
    telemetry_.transient_fault_count = saturating_increment(telemetry_.transient_fault_count);
    telemetry_.latched_fault = fault;

    if (telemetry_.transient_fault_count >= config_.max_transient_faults) {
        enter_safe_state(telemetry_, FaultCode::kTransientFaultThreshold);
        return HAL_ERR_IO;
    }

    if (telemetry_.state == SupervisorState::kNormal) {
        telemetry_.state = SupervisorState::kDegraded;
        degraded_since_ms_ = telemetry_.last_tick_ms;
    }

    return HAL_OK;
}

hal_status_t SafetySupervisor::report_critical_fault(FaultCode fault) noexcept {
    if (fault == FaultCode::kNone) {
        return HAL_ERR_INVALID_ARG;
    }

    enter_safe_state(telemetry_, fault);
    return HAL_ERR_IO;
}

hal_status_t SafetySupervisor::request_authorized_reset(std::uint32_t auth_token,
                                                        std::uint32_t expected_token) noexcept {
    if ((auth_token == 0U) || (expected_token == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }

    if (telemetry_.state != SupervisorState::kSafeState) {
        return HAL_ERR_NOT_READY;
    }

    // Constant-time comparison without early return on bit positions.
    if ((auth_token ^ expected_token) != 0U) {
        return HAL_ERR_AUTH;
    }

    hal_ = SupervisorHal{};
    config_ = SupervisorConfig{};
    telemetry_ = SupervisorTelemetry{};
    degraded_since_ms_ = 0U;
    initialized_ = false;
    return HAL_OK;
}

SupervisorState SafetySupervisor::state() const noexcept {
    return telemetry_.state;
}

FaultCode SafetySupervisor::latched_fault() const noexcept {
    return telemetry_.latched_fault;
}

SupervisorTelemetry SafetySupervisor::telemetry() const noexcept {
    return telemetry_;
}

}  // namespace embedded::core
