/**
 * @file contract_compile_check.cpp
 * @brief Strict C++17 (-fno-exceptions -fno-rtti) compile-only verification
 * for HAL and SafetySupervisor contract headers.
 */

#include <type_traits>

#include "core/safety_supervisor.hpp"
#include "hal/hal_clock.h"
#include "hal/hal_comm.h"
#include "hal/hal_nvm.h"
#include "hal/hal_status.h"
#include "hal/hal_watchdog.h"

namespace {

using embedded::core::BootHealthRecord;
using embedded::core::FaultCode;
using embedded::core::SafetySupervisor;
using embedded::core::SupervisorConfig;
using embedded::core::SupervisorHal;
using embedded::core::SupervisorState;
using embedded::core::SupervisorTelemetry;

static_assert(sizeof(SafetySupervisor) <= 256U,
              "SafetySupervisor must fit in 256-byte static RAM budget");
static_assert(embedded::core::kBootHealthSerializedBytes <= HAL_NVM_MAX_RECORD_BYTES,
              "Boot-health record must fit in HAL_NVM_MAX_RECORD_BYTES");
static_assert(!std::is_copy_constructible_v<SafetySupervisor>,
              "SafetySupervisor must be non-copyable");
static_assert(!std::is_move_constructible_v<SafetySupervisor>,
              "SafetySupervisor must be non-movable");
static_assert(std::is_default_constructible_v<SafetySupervisor>,
              "SafetySupervisor must be default-constructible");

using CrcFn = std::uint32_t (*)(const std::uint8_t*, std::size_t) noexcept;
using SerializeFn = hal_status_t (*)(const BootHealthRecord&, std::uint8_t*, std::size_t) noexcept;
using DeserializeFn = hal_status_t (*)(const std::uint8_t*,
                                       std::size_t,
                                       BootHealthRecord&) noexcept;

using InitFn = hal_status_t (SafetySupervisor::*)(const SupervisorHal&,
                                                  const SupervisorConfig&) noexcept;
using SelfTestFn = hal_status_t (SafetySupervisor::*)() noexcept;
using TickFn = hal_status_t (SafetySupervisor::*)() noexcept;
using ReportFaultFn = hal_status_t (SafetySupervisor::*)(FaultCode) noexcept;
using ResetFn = hal_status_t (SafetySupervisor::*)(std::uint32_t, std::uint32_t) noexcept;
using StateFn = SupervisorState (SafetySupervisor::*)() const noexcept;
using LatchedFaultFn = FaultCode (SafetySupervisor::*)() const noexcept;
using TelemetryFn = SupervisorTelemetry (SafetySupervisor::*)() const noexcept;

static_assert(std::is_same_v<decltype(&embedded::core::compute_crc32), CrcFn>);
static_assert(std::is_same_v<decltype(&embedded::core::serialize_boot_record), SerializeFn>);
static_assert(std::is_same_v<decltype(&embedded::core::deserialize_boot_record), DeserializeFn>);
static_assert(std::is_same_v<decltype(&SafetySupervisor::init), InitFn>);
static_assert(std::is_same_v<decltype(&SafetySupervisor::run_self_test), SelfTestFn>);
static_assert(std::is_same_v<decltype(&SafetySupervisor::tick), TickFn>);
static_assert(std::is_same_v<decltype(&SafetySupervisor::report_transient_fault), ReportFaultFn>);
static_assert(std::is_same_v<decltype(&SafetySupervisor::report_critical_fault), ReportFaultFn>);
static_assert(std::is_same_v<decltype(&SafetySupervisor::request_authorized_reset), ResetFn>);
static_assert(std::is_same_v<decltype(&SafetySupervisor::state), StateFn>);
static_assert(std::is_same_v<decltype(&SafetySupervisor::latched_fault), LatchedFaultFn>);
static_assert(std::is_same_v<decltype(&SafetySupervisor::telemetry), TelemetryFn>);

}  // namespace

bool core_contract_cpp17_verify(const SupervisorHal& hal, hal_status_t status) noexcept;

bool core_contract_cpp17_verify(const SupervisorHal& hal, hal_status_t status) noexcept {
    SupervisorConfig cfg{};
    BootHealthRecord rec{};
    SupervisorTelemetry tel{};
    return hal_status_is_ok(status) && hal_clock_is_valid(hal.clock) &&
           hal_watchdog_is_valid(hal.watchdog) && hal_nvm_is_valid(hal.nvm) &&
           hal_comm_is_valid(hal.comm) && (cfg.wdt_timeout_ms >= HAL_WDT_MIN_TIMEOUT_MS) &&
           (rec.boot_attempts == 0U) && (tel.state == SupervisorState::kInit);
}
