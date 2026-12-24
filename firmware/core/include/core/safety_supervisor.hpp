/**
 * @file safety_supervisor.hpp
 * @brief Deterministic HYBRID safety, watchdog, and boot-rollback supervisor.
 *
 * Designed for C++17/20 with -fno-exceptions -fno-rtti, zero dynamic memory
 * allocation, fixed-width types, bounded timeouts, and strict C-ABI HAL
 * dependency injection so all logic is host-testable without target silicon.
 */

#ifndef EMBEDDED_CORE_SAFETY_SUPERVISOR_HPP_
#define EMBEDDED_CORE_SAFETY_SUPERVISOR_HPP_

#include <cstddef>
#include <cstdint>

#include "hal/hal_clock.h"
#include "hal/hal_comm.h"
#include "hal/hal_nvm.h"
#include "hal/hal_status.h"
#include "hal/hal_watchdog.h"

namespace embedded::core {

/**
 * @brief Top-level supervisor lifecycle and fail-safe states.
 */
enum class SupervisorState : std::uint8_t {
    kInit = 0U,
    kSelfTest = 1U,
    kNormal = 2U,
    kDegraded = 3U,
    kSafeState = 4U
};

/**
 * @brief Explicit fault identifiers latched by the supervisor.
 */
enum class FaultCode : std::uint16_t {
    kNone = 0U,
    kInvalidConfig = 1U,
    kWatchdogInitFailed = 2U,
    kWatchdogKickFailed = 3U,
    kClockReadFailed = 4U,
    kClockAnomaly = 5U,
    kNvmReadFailed = 6U,
    kNvmWriteFailed = 7U,
    kNvmCrcMismatch = 8U,
    kBootAttemptsExceeded = 9U,
    kTransientFaultThreshold = 10U,
    kDegradedTimeout = 11U,
    kCommTimeout = 12U,
    kRollbackFailed = 13U
};

/** @brief ASCII magic "BHR1" prefixing serialized boot-health NVM records. */
inline constexpr std::uint32_t kBootHealthMagic = 0x42485231U;

/** @brief Serialized boot-health record schema version. */
inline constexpr std::uint16_t kBootHealthVersion = 1U;

/**
 * @brief Exact serialized byte length of BootHealthRecord envelope:
 * magic(4) + version(2) + flags(2) + boot_attempts(4) + confirmed(4) + crc32(4).
 */
inline constexpr std::size_t kBootHealthSerializedBytes = 20U;

/**
 * @brief Logical representation of the CRC-protected NVM boot-health record.
 */
struct BootHealthRecord {
    std::uint32_t boot_attempts{0U};
    std::uint32_t confirmed{0U};
    std::uint16_t flags{0U};
};

/**
 * @brief Bounded configuration parameters validated during init().
 */
struct SupervisorConfig {
    std::uint32_t wdt_timeout_ms{500U};
    std::uint32_t max_boot_attempts{3U};
    std::uint32_t max_transient_faults{3U};
    std::uint32_t recovery_healthy_ticks{5U};
    std::uint32_t degraded_timeout_ms{5000U};
    std::uint32_t nvm_write_timeout_ms{200U};
};

/**
 * @brief Injected platform HAL dependencies (non-owning pointers).
 *
 * clock, watchdog, and nvm are mandatory; comm is optional.
 */
struct SupervisorHal {
    const hal_clock_if_t* clock{nullptr};
    const hal_watchdog_if_t* watchdog{nullptr};
    const hal_nvm_if_t* nvm{nullptr};
    const hal_comm_if_t* comm{nullptr};
};

/**
 * @brief Read-only diagnostic snapshot of supervisor state and counters.
 */
struct SupervisorTelemetry {
    SupervisorState state{SupervisorState::kInit};
    FaultCode latched_fault{FaultCode::kNone};
    std::uint32_t transient_fault_count{0U};
    std::uint32_t consecutive_healthy_ticks{0U};
    std::uint32_t boot_attempts{0U};
    bool boot_confirmed{false};
    bool rollback_requested{false};
    std::uint64_t last_tick_ms{0U};
};

/**
 * @brief Computes IEEE 802.3 CRC-32 (reflected polynomial 0xEDB88320).
 * @param data Pointer to input bytes (may be nullptr only if length == 0).
 * @param length Number of bytes to hash.
 * @return 32-bit CRC checksum.
 */
[[nodiscard]] std::uint32_t compute_crc32(const std::uint8_t* data, std::size_t length) noexcept;

/**
 * @brief Serializes a BootHealthRecord into a little-endian CRC-protected buffer.
 * @param record Record values to encode.
 * @param out_buf Destination buffer (must hold at least kBootHealthSerializedBytes).
 * @param buf_cap Destination buffer capacity in bytes.
 * @return HAL_OK on success or HAL_ERR_INVALID_ARG on invalid buffer/capacity.
 */
[[nodiscard]] hal_status_t serialize_boot_record(const BootHealthRecord& record,
                                                 std::uint8_t* out_buf,
                                                 std::size_t buf_cap) noexcept;

/**
 * @brief Validates magic, version, and CRC-32 and decodes a BootHealthRecord.
 * @param data Source buffer containing serialized record bytes.
 * @param data_len Source byte length (must equal kBootHealthSerializedBytes).
 * @param out_record Decoded record written only when validation succeeds.
 * @return HAL_OK, HAL_ERR_INVALID_ARG, or HAL_ERR_CRC on integrity mismatch.
 */
[[nodiscard]] hal_status_t deserialize_boot_record(const std::uint8_t* data,
                                                   std::size_t data_len,
                                                   BootHealthRecord& out_record) noexcept;

/**
 * @brief Deterministic state-machine supervisor enforcing watchdog, monotonic
 * clock checks, NVM boot-health validation, rollback triggering, and fail-safe
 * fault latching.
 */
class SafetySupervisor {
   public:
    SafetySupervisor() noexcept = default;
    ~SafetySupervisor() noexcept = default;

    SafetySupervisor(const SafetySupervisor&) = delete;
    SafetySupervisor& operator=(const SafetySupervisor&) = delete;
    SafetySupervisor(SafetySupervisor&&) = delete;
    SafetySupervisor& operator=(SafetySupervisor&&) = delete;

    /**
     * @brief Validates HAL dependencies and configuration, then initializes WDT.
     * @param hal Non-owning HAL callback descriptors.
     * @param config Bounded supervisor thresholds and timeouts.
     * @return HAL_OK on transition to kSelfTest, or error entering kSafeState.
     */
    [[nodiscard]] hal_status_t init(const SupervisorHal& hal,
                                    const SupervisorConfig& config) noexcept;

    /**
     * @brief Reads and validates the NVM boot-health record and promotes or rolls back.
     * @return HAL_OK on transition to kNormal, or error entering kSafeState.
     */
    [[nodiscard]] hal_status_t run_self_test() noexcept;

    /**
     * @brief Executes one deterministic supervision cycle (clock, timeout, WDT kick).
     * @return HAL_OK when healthy, or explicit error code on fault/safe state.
     */
    [[nodiscard]] hal_status_t tick() noexcept;

    /**
     * @brief Records a recoverable transient fault and escalates at threshold.
     * @param fault Fault identifier (must not be kNone).
     * @return HAL_OK if absorbed in kDegraded, or error if latched in kSafeState.
     */
    [[nodiscard]] hal_status_t report_transient_fault(FaultCode fault) noexcept;

    /**
     * @brief Immediately latches a critical fault and enters kSafeState.
     * @param fault Critical fault identifier (must not be kNone).
     * @return Error status reflecting safe-state latch (or HAL_ERR_INVALID_ARG).
     */
    [[nodiscard]] hal_status_t report_critical_fault(FaultCode fault) noexcept;

    /**
     * @brief Clears kSafeState back to kInit only with a matching authorization token.
     * @param auth_token Caller-supplied reset authorization token.
     * @param expected_token Expected non-zero authorization token.
     * @return HAL_OK when reset succeeds, HAL_ERR_AUTH on mismatch, or error.
     */
    [[nodiscard]] hal_status_t request_authorized_reset(std::uint32_t auth_token,
                                                        std::uint32_t expected_token) noexcept;

    /** @brief Returns current supervisor state. */
    [[nodiscard]] SupervisorState state() const noexcept;

    /** @brief Returns currently latched fault code (kNone if healthy). */
    [[nodiscard]] FaultCode latched_fault() const noexcept;

    /** @brief Returns a value copy of current diagnostic telemetry. */
    [[nodiscard]] SupervisorTelemetry telemetry() const noexcept;

   private:
    SupervisorHal hal_{};
    SupervisorConfig config_{};
    SupervisorTelemetry telemetry_{};
    std::uint64_t degraded_since_ms_{0U};
    bool initialized_{false};
};

static_assert(sizeof(SafetySupervisor) <= 256U,
              "SafetySupervisor exceeds 256-byte static RAM budget");

}  // namespace embedded::core

#endif  // EMBEDDED_CORE_SAFETY_SUPERVISOR_HPP_
