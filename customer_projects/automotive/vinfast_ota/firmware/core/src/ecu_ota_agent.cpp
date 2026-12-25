/**
 * @file ecu_ota_agent.cpp
 * @brief Deterministic Target ECU Flash Bootloader & UDS Reprogramming Agent.
 */

#include "vinfast_ota_core/ecu_ota_agent.hpp"

#include <cstring>

namespace vinfast::ota {
namespace {

constexpr std::uint32_t kByteMask = 0xFFU;
constexpr std::size_t kDoipDiagPrefixBytes = VF_DOIP_HEADER_BYTES + 4U;
constexpr std::size_t kMaxUdsPayloadBytes = VF_DOIP_MAX_PACKET_BYTES - kDoipDiagPrefixBytes;
constexpr std::size_t kNegativeRespBytes = 3U;
constexpr std::size_t kSessionRespBytes = 6U;
constexpr std::size_t kRequestDownloadReqBytes = 11U;
constexpr std::size_t kSendKeyReqBytes = 2U + VF_CRYPTO_KEY_BYTES;
constexpr std::size_t kVerifyRoutineReqBytes = 4U + VF_OTA_MANIFEST_SERIALIZED_BYTES;
constexpr std::uint32_t kP2StarUnitMs = 10U;
constexpr std::uint8_t kFormatUncompressed = 0x00U;
constexpr std::uint8_t kAddrLenFormat44 = 0x44U;
constexpr std::uint8_t kLengthFmtId2Bytes = 0x20U;
constexpr std::uint8_t kRoutineStatusOk = 0x00U;

void write_be16(std::uint8_t* dst, std::uint16_t value) noexcept {
    dst[0] = static_cast<std::uint8_t>((value >> 8U) & kByteMask);
    dst[1] = static_cast<std::uint8_t>(value & kByteMask);
}

std::uint16_t read_be16(const std::uint8_t* src) noexcept {
    const auto b0 = static_cast<std::uint16_t>(src[0]);
    const auto b1 = static_cast<std::uint16_t>(src[1]);
    return static_cast<std::uint16_t>(static_cast<std::uint16_t>(b0 << 8U) | b1);
}

std::uint32_t read_be32(const std::uint8_t* src) noexcept {
    const auto b0 = static_cast<std::uint32_t>(src[0]);
    const auto b1 = static_cast<std::uint32_t>(src[1]);
    const auto b2 = static_cast<std::uint32_t>(src[2]);
    const auto b3 = static_cast<std::uint32_t>(src[3]);
    return (b0 << 24U) | (b1 << 16U) | (b2 << 8U) | b3;
}

void write_nrc(std::uint8_t sid,
               UdsNrc nrc,
               AgentTelemetry& telemetry,
               std::uint8_t* out_resp,
               std::size_t& out_resp_len) noexcept {
    out_resp[0] = VF_UDS_SID_NEGATIVE_RESPONSE;
    out_resp[1] = sid;
    out_resp[2] = static_cast<std::uint8_t>(nrc);
    out_resp_len = kNegativeRespBytes;
    telemetry.last_nrc = nrc;
}

void write_session_pos_resp(std::uint8_t sub,
                            std::uint8_t* out_resp,
                            std::size_t& out_resp_len) noexcept {
    const auto p2_star_tens =
        static_cast<std::uint16_t>(VF_UDS_P2_STAR_SERVER_MAX_MS / kP2StarUnitMs);
    out_resp[0] = static_cast<std::uint8_t>(VF_UDS_SID_DIAG_SESSION_CTRL + VF_UDS_POS_RSP_OFFSET);
    out_resp[1] = sub;
    write_be16(&out_resp[2], VF_UDS_P2_SERVER_MAX_MS);
    write_be16(&out_resp[4], p2_star_tens);
    out_resp_len = kSessionRespBytes;
}

bool agent_hal_is_valid(const EcuOtaAgentHal& hal) noexcept {
    return hal_clock_is_valid(hal.clock) && hal_watchdog_is_valid(hal.watchdog) &&
           hal_nvm_is_valid(hal.nvm) && vf_hal_doip_is_valid_server(hal.doip_transport) &&
           vf_hal_flash_bank_is_valid(hal.flash_bank) && vf_hal_crypto_is_valid(hal.crypto) &&
           vf_hal_vehicle_state_is_valid(hal.vehicle_state);
}

bool agent_config_is_valid(const EcuOtaAgentConfig& cfg) noexcept {
    const bool ecu_ok = (cfg.ecu_logical_addr >= VF_DOIP_ECU_ADDR_MIN) &&
                        (cfg.ecu_logical_addr <= VF_DOIP_ECU_ADDR_MAX);
    const bool tester_ok = (cfg.allowed_tester_addr >= VF_DOIP_TESTER_ADDR_MIN) &&
                           (cfg.allowed_tester_addr <= VF_DOIP_TESTER_ADDR_MAX);
    const bool block_ok =
        (cfg.max_block_length >= 4U) && (cfg.max_block_length <= VF_UDS_MAX_BLOCK_LENGTH);
    const bool timers_ok = (cfg.s3_timeout_ms > 0U) && (cfg.io_timeout_ms > 0U) &&
                           (cfg.flash_timeout_ms > 0U) && (cfg.response_pending_interval_ms > 0U) &&
                           (cfg.security_max_attempts >= 1U);
    return ecu_ok && tester_ok && block_ok && timers_ok;
}

}  // namespace

hal_status_t EcuOtaAgent::init(const EcuOtaAgentHal& hal,
                               const EcuOtaAgentConfig& config) noexcept {
    if (!agent_hal_is_valid(hal) || !agent_config_is_valid(config)) {
        return HAL_ERR_INVALID_ARG;
    }
    hal_ = hal;
    config_ = config;
    telemetry_ = AgentTelemetry{};
    std::memset(&active_manifest_, 0, sizeof(active_manifest_));
    std::memset(&sha_ctx_, 0, sizeof(sha_ctx_));
    std::memset(&inactive_slot_, 0, sizeof(inactive_slot_));
    std::memset(&pending_seed_[0], 0, sizeof(pending_seed_));
    seed_pending_ = false;
    tcp_connected_ = false;
    slot_committed_ = false;
    reset_pending_ = false;
    sha_active_ = false;
    active_diag_tester_addr_ = 0U;
    erase_next_offset_ = 0U;
    write_offset_ = 0U;

    const embedded::core::SupervisorHal sup_hal{hal.clock, hal.watchdog, hal.nvm, nullptr};
    const hal_status_t sup_st = supervisor_.init(sup_hal, config.supervisor_config);
    if (!hal_status_is_ok(sup_st)) {
        telemetry_.state = AgentState::kFaultSafeState;
        return sup_st;
    }

    std::uint64_t now_ms = 0U;
    const hal_status_t clk_st = hal_.clock->now_ms(hal_.clock->ctx, &now_ms);
    if (!hal_status_is_ok(clk_st)) {
        telemetry_.state = AgentState::kFaultSafeState;
        return clk_st;
    }
    telemetry_.last_activity_ms = now_ms;
    initialized_ = true;
    return HAL_OK;
}

hal_status_t EcuOtaAgent::confirm_post_boot_health() noexcept {
    if (!initialized_) {
        return HAL_ERR_NOT_READY;
    }
    const hal_status_t test_st = supervisor_.run_self_test();
    if (!hal_status_is_ok(test_st)) {
        static_cast<void>(
            hal_.flash_bank->request_rollback(hal_.flash_bank->ctx, config_.flash_timeout_ms));
        telemetry_.state = AgentState::kFaultSafeState;
        telemetry_.post_boot_confirmed = false;
        return test_st;
    }
    const hal_status_t confirm_st =
        hal_.flash_bank->confirm_running_slot(hal_.flash_bank->ctx, config_.flash_timeout_ms);
    if (!hal_status_is_ok(confirm_st)) {
        static_cast<void>(
            hal_.flash_bank->request_rollback(hal_.flash_bank->ctx, config_.flash_timeout_ms));
        telemetry_.state = AgentState::kFaultSafeState;
        telemetry_.post_boot_confirmed = false;
        return confirm_st;
    }
    telemetry_.post_boot_confirmed = true;
    return HAL_OK;
}

bool EcuOtaAgent::check_preconditions(std::uint64_t now_ms) const noexcept {
    vf_vehicle_state_t vs{};
    const hal_status_t st =
        hal_.vehicle_state->read_snapshot(hal_.vehicle_state->ctx, &vs, config_.io_timeout_ms);
    if (!hal_status_is_ok(st)) {
        return false;
    }
    return vf_vehicle_preconditions_safe(&vs, now_ms);
}

void EcuOtaAgent::reset_to_default_session(std::uint64_t now_ms) noexcept {
    telemetry_.session = UdsSession::kDefault;
    telemetry_.state = AgentState::kIdleDefault;
    telemetry_.security_unlocked = false;
    telemetry_.expected_image_bytes = 0U;
    telemetry_.bytes_received = 0U;
    telemetry_.next_block_seq = 1U;
    telemetry_.last_activity_ms = now_ms;
    seed_pending_ = false;
    sha_active_ = false;
    slot_committed_ = false;
    erase_next_offset_ = 0U;
    write_offset_ = 0U;
    std::memset(&pending_seed_[0], 0, sizeof(pending_seed_));
}

void EcuOtaAgent::record_auth_failure(std::uint64_t now_ms,
                                      std::uint8_t* out_resp,
                                      std::size_t& out_resp_len) noexcept {
    telemetry_.security_unlocked = false;
    if (telemetry_.failed_auth_attempts < 255U) {
        telemetry_.failed_auth_attempts =
            static_cast<std::uint8_t>(telemetry_.failed_auth_attempts + 1U);
    }
    if (telemetry_.failed_auth_attempts >= config_.security_max_attempts) {
        telemetry_.lockout_until_ms =
            now_ms + static_cast<std::uint64_t>(config_.security_lockout_ms);
        telemetry_.failed_auth_attempts = 0U;
        write_nrc(VF_UDS_SID_SECURITY_ACCESS, UdsNrc::kExceededNumberOfAttempts, telemetry_,
                  out_resp, out_resp_len);
        return;
    }
    write_nrc(VF_UDS_SID_SECURITY_ACCESS, UdsNrc::kInvalidKey, telemetry_, out_resp, out_resp_len);
}

hal_status_t EcuOtaAgent::tick() noexcept {
    if (!initialized_) {
        return HAL_ERR_NOT_READY;
    }
    std::uint64_t now_ms = 0U;
    const hal_status_t clk_st = hal_.clock->now_ms(hal_.clock->ctx, &now_ms);
    if (!hal_status_is_ok(clk_st)) {
        telemetry_.state = AgentState::kFaultSafeState;
        return clk_st;
    }
    const hal_status_t sup_st = supervisor_.tick();
    if (!hal_status_is_ok(sup_st)) {
        telemetry_.state = AgentState::kFaultSafeState;
        return sup_st;
    }
    if ((telemetry_.session != UdsSession::kDefault) && (now_ms >= telemetry_.last_activity_ms) &&
        ((now_ms - telemetry_.last_activity_ms) >=
         static_cast<std::uint64_t>(config_.s3_timeout_ms))) {
        reset_to_default_session(now_ms);
    }
    return HAL_OK;
}

void EcuOtaAgent::handle_session_ctrl(const std::uint8_t* req,
                                      std::size_t req_len,
                                      std::uint64_t now_ms,
                                      std::uint8_t* out_resp,
                                      std::size_t& out_resp_len) noexcept {
    if (req_len != 2U) {
        write_nrc(VF_UDS_SID_DIAG_SESSION_CTRL, UdsNrc::kIncorrectMessageLength, telemetry_,
                  out_resp, out_resp_len);
        return;
    }
    const auto sub = static_cast<std::uint8_t>(req[1] & 0x7FU);
    if (sub == VF_UDS_SESSION_DEFAULT) {
        reset_to_default_session(now_ms);
        write_session_pos_resp(sub, out_resp, out_resp_len);
        return;
    }
    if (sub == VF_UDS_SESSION_EXTENDED) {
        telemetry_.session = UdsSession::kExtended;
        telemetry_.state = AgentState::kExtendedSession;
        telemetry_.security_unlocked = false;
        seed_pending_ = false;
        write_session_pos_resp(sub, out_resp, out_resp_len);
        return;
    }
    if (sub == VF_UDS_SESSION_PROGRAMMING) {
        if (telemetry_.session == UdsSession::kDefault) {
            write_nrc(VF_UDS_SID_DIAG_SESSION_CTRL, UdsNrc::kSubFunctionNotSupportedInActiveSession,
                      telemetry_, out_resp, out_resp_len);
            return;
        }
        if (!check_preconditions(now_ms)) {
            write_nrc(VF_UDS_SID_DIAG_SESSION_CTRL, UdsNrc::kConditionsNotCorrect, telemetry_,
                      out_resp, out_resp_len);
            return;
        }
        telemetry_.session = UdsSession::kProgramming;
        telemetry_.state = AgentState::kProgrammingLocked;
        telemetry_.security_unlocked = false;
        seed_pending_ = false;
        write_session_pos_resp(sub, out_resp, out_resp_len);
        return;
    }
    write_nrc(VF_UDS_SID_DIAG_SESSION_CTRL, UdsNrc::kSubFunctionNotSupported, telemetry_, out_resp,
              out_resp_len);
}

void EcuOtaAgent::handle_tester_present(const std::uint8_t* req,
                                        std::size_t req_len,
                                        std::uint8_t* out_resp,
                                        std::size_t& out_resp_len) noexcept {
    if (req_len != 2U) {
        write_nrc(VF_UDS_SID_TESTER_PRESENT, UdsNrc::kIncorrectMessageLength, telemetry_, out_resp,
                  out_resp_len);
        return;
    }
    const bool suppress = (req[1] & VF_UDS_SUPPRESS_POS_RSP_MASK) != 0U;
    const auto sub = static_cast<std::uint8_t>(req[1] & 0x7FU);
    if (sub != 0x00U) {
        write_nrc(VF_UDS_SID_TESTER_PRESENT, UdsNrc::kSubFunctionNotSupported, telemetry_, out_resp,
                  out_resp_len);
        return;
    }
    if (suppress) {
        out_resp_len = 0U;
        return;
    }
    out_resp[0] = static_cast<std::uint8_t>(VF_UDS_SID_TESTER_PRESENT + VF_UDS_POS_RSP_OFFSET);
    out_resp[1] = 0x00U;
    out_resp_len = 2U;
}

void EcuOtaAgent::handle_security_access(const std::uint8_t* req,
                                         std::size_t req_len,
                                         std::uint64_t now_ms,
                                         std::uint8_t* out_resp,
                                         std::size_t resp_cap,
                                         std::size_t& out_resp_len) noexcept {
    if (telemetry_.session == UdsSession::kDefault) {
        write_nrc(VF_UDS_SID_SECURITY_ACCESS, UdsNrc::kServiceNotSupportedInActiveSession,
                  telemetry_, out_resp, out_resp_len);
        return;
    }
    if (req_len < 2U) {
        write_nrc(VF_UDS_SID_SECURITY_ACCESS, UdsNrc::kIncorrectMessageLength, telemetry_, out_resp,
                  out_resp_len);
        return;
    }
    if (now_ms < telemetry_.lockout_until_ms) {
        write_nrc(VF_UDS_SID_SECURITY_ACCESS, UdsNrc::kRequiredTimeDelayNotExpired, telemetry_,
                  out_resp, out_resp_len);
        return;
    }
    const std::uint8_t sub = req[1];
    if (sub == VF_UDS_SA_REQUEST_SEED) {
        if ((req_len != 2U) || (resp_cap < (2U + VF_CRYPTO_SEED_BYTES))) {
            write_nrc(VF_UDS_SID_SECURITY_ACCESS, UdsNrc::kIncorrectMessageLength, telemetry_,
                      out_resp, out_resp_len);
            return;
        }
        out_resp[0] = static_cast<std::uint8_t>(VF_UDS_SID_SECURITY_ACCESS + VF_UDS_POS_RSP_OFFSET);
        out_resp[1] = VF_UDS_SA_REQUEST_SEED;
        if (telemetry_.security_unlocked) {
            std::memset(&out_resp[2], 0, VF_CRYPTO_SEED_BYTES);
            out_resp_len = 2U + VF_CRYPTO_SEED_BYTES;
            return;
        }
        const hal_status_t rng_st =
            hal_.crypto->get_random(hal_.crypto->ctx, &pending_seed_[0], VF_CRYPTO_SEED_BYTES);
        if (!hal_status_is_ok(rng_st)) {
            write_nrc(VF_UDS_SID_SECURITY_ACCESS, UdsNrc::kGeneralReject, telemetry_, out_resp,
                      out_resp_len);
            return;
        }
        seed_pending_ = true;
        std::memcpy(&out_resp[2], &pending_seed_[0], VF_CRYPTO_SEED_BYTES);
        out_resp_len = 2U + VF_CRYPTO_SEED_BYTES;
        return;
    }
    if (sub == VF_UDS_SA_SEND_KEY) {
        if (req_len != kSendKeyReqBytes) {
            write_nrc(VF_UDS_SID_SECURITY_ACCESS, UdsNrc::kIncorrectMessageLength, telemetry_,
                      out_resp, out_resp_len);
            return;
        }
        if (!seed_pending_) {
            write_nrc(VF_UDS_SID_SECURITY_ACCESS, UdsNrc::kRequestSequenceError, telemetry_,
                      out_resp, out_resp_len);
            return;
        }
        std::uint8_t expected_key[VF_CRYPTO_KEY_BYTES]{};
        const hal_status_t key_st = hal_.crypto->compute_security_key(
            hal_.crypto->ctx, &pending_seed_[0], &expected_key[0]);
        seed_pending_ = false;
        std::memset(&pending_seed_[0], 0, sizeof(pending_seed_));
        if (!hal_status_is_ok(key_st) ||
            !vf_crypto_constant_time_equal(&req[2], &expected_key[0], VF_CRYPTO_KEY_BYTES)) {
            std::memset(&expected_key[0], 0, sizeof(expected_key));
            record_auth_failure(now_ms, out_resp, out_resp_len);
            return;
        }
        std::memset(&expected_key[0], 0, sizeof(expected_key));
        telemetry_.failed_auth_attempts = 0U;
        telemetry_.security_unlocked = true;
        if (telemetry_.state == AgentState::kProgrammingLocked) {
            telemetry_.state = AgentState::kProgrammingUnlocked;
        }
        out_resp[0] = static_cast<std::uint8_t>(VF_UDS_SID_SECURITY_ACCESS + VF_UDS_POS_RSP_OFFSET);
        out_resp[1] = VF_UDS_SA_SEND_KEY;
        out_resp_len = 2U;
        return;
    }
    write_nrc(VF_UDS_SID_SECURITY_ACCESS, UdsNrc::kSubFunctionNotSupported, telemetry_, out_resp,
              out_resp_len);
}

void EcuOtaAgent::handle_authentication(const std::uint8_t* req,
                                        std::size_t req_len,
                                        std::uint64_t now_ms,
                                        std::uint8_t* out_resp,
                                        std::size_t& out_resp_len) noexcept {
    if (req_len < 2U) {
        write_nrc(VF_UDS_SID_AUTHENTICATION, UdsNrc::kIncorrectMessageLength, telemetry_, out_resp,
                  out_resp_len);
        return;
    }
    const std::uint8_t sub = req[1];
    if (sub == VF_UDS_AUTH_DEAUTHENTICATE) {
        telemetry_.security_unlocked = false;
        out_resp[0] = static_cast<std::uint8_t>(VF_UDS_SID_AUTHENTICATION + VF_UDS_POS_RSP_OFFSET);
        out_resp[1] = VF_UDS_AUTH_DEAUTHENTICATE;
        out_resp_len = 2U;
        return;
    }
    if (sub == VF_UDS_AUTH_VERIFY_CERT_UNIDIR) {
        if (hal_.crypto->verify_auth_token == nullptr) {
            write_nrc(VF_UDS_SID_AUTHENTICATION, UdsNrc::kSubFunctionNotSupported, telemetry_,
                      out_resp, out_resp_len);
            return;
        }
        if (now_ms < telemetry_.lockout_until_ms) {
            write_nrc(VF_UDS_SID_AUTHENTICATION, UdsNrc::kRequiredTimeDelayNotExpired, telemetry_,
                      out_resp, out_resp_len);
            return;
        }
        if (req_len < 3U) {
            write_nrc(VF_UDS_SID_AUTHENTICATION, UdsNrc::kIncorrectMessageLength, telemetry_,
                      out_resp, out_resp_len);
            return;
        }
        const hal_status_t st =
            hal_.crypto->verify_auth_token(hal_.crypto->ctx, &req[2], req_len - 2U);
        if (!hal_status_is_ok(st)) {
            record_auth_failure(now_ms, out_resp, out_resp_len);
            return;
        }
        telemetry_.failed_auth_attempts = 0U;
        telemetry_.security_unlocked = true;
        if (telemetry_.state == AgentState::kProgrammingLocked) {
            telemetry_.state = AgentState::kProgrammingUnlocked;
        }
        out_resp[0] = static_cast<std::uint8_t>(VF_UDS_SID_AUTHENTICATION + VF_UDS_POS_RSP_OFFSET);
        out_resp[1] = VF_UDS_AUTH_VERIFY_CERT_UNIDIR;
        out_resp[2] = 0x00U;
        out_resp_len = 3U;
        return;
    }
    write_nrc(VF_UDS_SID_AUTHENTICATION, UdsNrc::kSubFunctionNotSupported, telemetry_, out_resp,
              out_resp_len);
}

void EcuOtaAgent::handle_routine_erase(std::uint64_t now_ms,
                                       std::uint8_t* out_resp,
                                       std::size_t& out_resp_len) noexcept {
    if (telemetry_.session != UdsSession::kProgramming) {
        write_nrc(VF_UDS_SID_ROUTINE_CONTROL, UdsNrc::kServiceNotSupportedInActiveSession,
                  telemetry_, out_resp, out_resp_len);
        return;
    }
    if (!telemetry_.security_unlocked) {
        write_nrc(VF_UDS_SID_ROUTINE_CONTROL, UdsNrc::kSecurityAccessDenied, telemetry_, out_resp,
                  out_resp_len);
        return;
    }
    if (!check_preconditions(now_ms)) {
        write_nrc(VF_UDS_SID_ROUTINE_CONTROL, UdsNrc::kConditionsNotCorrect, telemetry_, out_resp,
                  out_resp_len);
        return;
    }
    vf_flash_slot_t active = VF_FLASH_SLOT_A;
    if (!hal_status_is_ok(hal_.flash_bank->get_active_slot(hal_.flash_bank->ctx, &active)) ||
        !hal_status_is_ok(
            hal_.flash_bank->get_inactive_slot_info(hal_.flash_bank->ctx, &inactive_slot_)) ||
        (inactive_slot_.slot == active) || (inactive_slot_.size_bytes == 0U) ||
        (inactive_slot_.sector_size_bytes == 0U)) {
        telemetry_.state = AgentState::kFaultSafeState;
        write_nrc(VF_UDS_SID_ROUTINE_CONTROL, UdsNrc::kGeneralProgrammingFailure, telemetry_,
                  out_resp, out_resp_len);
        return;
    }
    std::uint32_t offset = 0U;
    std::uint64_t last_pending_ms = now_ms;
    while (offset < inactive_slot_.size_bytes) {
        const hal_status_t er_st = hal_.flash_bank->erase_sector(
            hal_.flash_bank->ctx, inactive_slot_.slot, offset, config_.flash_timeout_ms);
        const hal_status_t sup_st = supervisor_.tick();
        if (!hal_status_is_ok(er_st) || !hal_status_is_ok(sup_st)) {
            telemetry_.state = AgentState::kFaultSafeState;
            write_nrc(VF_UDS_SID_ROUTINE_CONTROL, UdsNrc::kGeneralProgrammingFailure, telemetry_,
                      out_resp, out_resp_len);
            return;
        }
        std::uint64_t cur_ms = last_pending_ms;
        if (tcp_connected_ && hal_status_is_ok(hal_.clock->now_ms(hal_.clock->ctx, &cur_ms)) &&
            (cur_ms >= last_pending_ms) &&
            ((cur_ms - last_pending_ms) >=
             static_cast<std::uint64_t>(config_.response_pending_interval_ms))) {
            send_response_pending(VF_UDS_SID_ROUTINE_CONTROL);
            last_pending_ms = cur_ms;
            telemetry_.last_activity_ms = cur_ms;
        }
        const std::uint32_t remain = inactive_slot_.size_bytes - offset;
        const std::uint32_t step =
            (remain < inactive_slot_.sector_size_bytes) ? remain : inactive_slot_.sector_size_bytes;
        offset += step;
        erase_next_offset_ = offset;
    }
    telemetry_.state = AgentState::kErasedReady;
    telemetry_.bytes_received = 0U;
    telemetry_.expected_image_bytes = 0U;
    telemetry_.next_block_seq = 1U;
    slot_committed_ = false;
    sha_active_ = false;
    out_resp[0] = static_cast<std::uint8_t>(VF_UDS_SID_ROUTINE_CONTROL + VF_UDS_POS_RSP_OFFSET);
    out_resp[1] = VF_UDS_RC_START_ROUTINE;
    write_be16(&out_resp[2], config_.rid_erase_inactive_bank);
    out_resp[4] = kRoutineStatusOk;
    out_resp_len = 5U;
}

void EcuOtaAgent::handle_routine_verify(const std::uint8_t* req,
                                        std::size_t req_len,
                                        std::uint8_t* out_resp,
                                        std::size_t& out_resp_len) noexcept {
    if ((telemetry_.session != UdsSession::kProgramming) || !telemetry_.security_unlocked) {
        write_nrc(VF_UDS_SID_ROUTINE_CONTROL,
                  (telemetry_.session != UdsSession::kProgramming)
                      ? UdsNrc::kServiceNotSupportedInActiveSession
                      : UdsNrc::kSecurityAccessDenied,
                  telemetry_, out_resp, out_resp_len);
        return;
    }
    if ((telemetry_.state != AgentState::kTransferComplete) || !sha_active_) {
        write_nrc(VF_UDS_SID_ROUTINE_CONTROL, UdsNrc::kRequestSequenceError, telemetry_, out_resp,
                  out_resp_len);
        return;
    }
    if (req_len != kVerifyRoutineReqBytes) {
        write_nrc(VF_UDS_SID_ROUTINE_CONTROL, UdsNrc::kIncorrectMessageLength, telemetry_, out_resp,
                  out_resp_len);
        return;
    }
    const hal_status_t dec_st =
        deserialize_manifest(&req[4], VF_OTA_MANIFEST_SERIALIZED_BYTES, active_manifest_);
    std::uint8_t digest[VF_CRYPTO_SHA256_BYTES]{};
    const hal_status_t hash_st = hal_.crypto->sha256_final(hal_.crypto->ctx, &sha_ctx_, &digest[0]);
    sha_active_ = false;
    std::uint32_t min_sec_ver = 0U;
    const hal_status_t ver_st =
        hal_.flash_bank->get_min_security_version(hal_.flash_bank->ctx, &min_sec_ver);
    const bool meta_ok = hal_status_is_ok(dec_st) && hal_status_is_ok(hash_st) &&
                         hal_status_is_ok(ver_st) &&
                         (active_manifest_.target_ecu_logical_addr == config_.ecu_logical_addr) &&
                         (active_manifest_.image_size_bytes == telemetry_.bytes_received) &&
                         (active_manifest_.security_version >= min_sec_ver);
    const bool hash_ok =
        meta_ok && vf_crypto_constant_time_equal(&digest[0], &active_manifest_.sha256[0],
                                                 VF_CRYPTO_SHA256_BYTES);
    const bool sig_ok = hash_ok && hal_status_is_ok(hal_.crypto->verify_signature(
                                       hal_.crypto->ctx, &digest[0], &active_manifest_.signature[0],
                                       active_manifest_.signature_len));
    if (!sig_ok) {
        active_manifest_ = vf_ota_manifest_t{};
        telemetry_.state = AgentState::kFaultSafeState;
        write_nrc(VF_UDS_SID_ROUTINE_CONTROL, UdsNrc::kGeneralProgrammingFailure, telemetry_,
                  out_resp, out_resp_len);
        return;
    }
    telemetry_.state = AgentState::kVerifiedPendingCommit;
    out_resp[0] = static_cast<std::uint8_t>(VF_UDS_SID_ROUTINE_CONTROL + VF_UDS_POS_RSP_OFFSET);
    out_resp[1] = VF_UDS_RC_START_ROUTINE;
    write_be16(&out_resp[2], config_.rid_verify_image);
    out_resp[4] = kRoutineStatusOk;
    out_resp_len = 5U;
}

void EcuOtaAgent::handle_routine_commit(std::uint64_t now_ms,
                                        std::uint8_t* out_resp,
                                        std::size_t& out_resp_len) noexcept {
    if ((telemetry_.session != UdsSession::kProgramming) || !telemetry_.security_unlocked) {
        write_nrc(VF_UDS_SID_ROUTINE_CONTROL,
                  (telemetry_.session != UdsSession::kProgramming)
                      ? UdsNrc::kServiceNotSupportedInActiveSession
                      : UdsNrc::kSecurityAccessDenied,
                  telemetry_, out_resp, out_resp_len);
        return;
    }
    if (telemetry_.state != AgentState::kVerifiedPendingCommit) {
        write_nrc(VF_UDS_SID_ROUTINE_CONTROL, UdsNrc::kRequestSequenceError, telemetry_, out_resp,
                  out_resp_len);
        return;
    }
    if (!check_preconditions(now_ms)) {
        write_nrc(VF_UDS_SID_ROUTINE_CONTROL, UdsNrc::kConditionsNotCorrect, telemetry_, out_resp,
                  out_resp_len);
        return;
    }
    const hal_status_t st = hal_.flash_bank->set_pending_slot(
        hal_.flash_bank->ctx, inactive_slot_.slot, active_manifest_.image_size_bytes,
        active_manifest_.security_version, config_.flash_timeout_ms);
    if (!hal_status_is_ok(st)) {
        telemetry_.state = AgentState::kFaultSafeState;
        write_nrc(VF_UDS_SID_ROUTINE_CONTROL, UdsNrc::kGeneralProgrammingFailure, telemetry_,
                  out_resp, out_resp_len);
        return;
    }
    slot_committed_ = true;
    out_resp[0] = static_cast<std::uint8_t>(VF_UDS_SID_ROUTINE_CONTROL + VF_UDS_POS_RSP_OFFSET);
    out_resp[1] = VF_UDS_RC_START_ROUTINE;
    write_be16(&out_resp[2], config_.rid_commit_pending_slot);
    out_resp[4] = kRoutineStatusOk;
    out_resp_len = 5U;
}

void EcuOtaAgent::handle_routine_control(const std::uint8_t* req,
                                         std::size_t req_len,
                                         std::uint64_t now_ms,
                                         std::uint8_t* out_resp,
                                         std::size_t resp_cap,
                                         std::size_t& out_resp_len) noexcept {
    if ((req_len < 4U) || (resp_cap < 5U)) {
        write_nrc(VF_UDS_SID_ROUTINE_CONTROL, UdsNrc::kIncorrectMessageLength, telemetry_, out_resp,
                  out_resp_len);
        return;
    }
    if (req[1] != VF_UDS_RC_START_ROUTINE) {
        write_nrc(VF_UDS_SID_ROUTINE_CONTROL, UdsNrc::kSubFunctionNotSupported, telemetry_,
                  out_resp, out_resp_len);
        return;
    }
    const std::uint16_t rid = read_be16(&req[2]);
    if (rid == config_.rid_check_preconditions) {
        if (!check_preconditions(now_ms)) {
            write_nrc(VF_UDS_SID_ROUTINE_CONTROL, UdsNrc::kConditionsNotCorrect, telemetry_,
                      out_resp, out_resp_len);
            return;
        }
        out_resp[0] = static_cast<std::uint8_t>(VF_UDS_SID_ROUTINE_CONTROL + VF_UDS_POS_RSP_OFFSET);
        out_resp[1] = VF_UDS_RC_START_ROUTINE;
        write_be16(&out_resp[2], rid);
        out_resp[4] = kRoutineStatusOk;
        out_resp_len = 5U;
        return;
    }
    if (rid == config_.rid_erase_inactive_bank) {
        handle_routine_erase(now_ms, out_resp, out_resp_len);
        return;
    }
    if (rid == config_.rid_verify_image) {
        handle_routine_verify(req, req_len, out_resp, out_resp_len);
        return;
    }
    if (rid == config_.rid_commit_pending_slot) {
        handle_routine_commit(now_ms, out_resp, out_resp_len);
        return;
    }
    write_nrc(VF_UDS_SID_ROUTINE_CONTROL, UdsNrc::kRequestOutOfRange, telemetry_, out_resp,
              out_resp_len);
}

void EcuOtaAgent::handle_request_download(const std::uint8_t* req,
                                          std::size_t req_len,
                                          std::uint8_t* out_resp,
                                          std::size_t resp_cap,
                                          std::size_t& out_resp_len) noexcept {
    if (telemetry_.session != UdsSession::kProgramming) {
        write_nrc(VF_UDS_SID_REQUEST_DOWNLOAD, UdsNrc::kServiceNotSupportedInActiveSession,
                  telemetry_, out_resp, out_resp_len);
        return;
    }
    if (!telemetry_.security_unlocked) {
        write_nrc(VF_UDS_SID_REQUEST_DOWNLOAD, UdsNrc::kSecurityAccessDenied, telemetry_, out_resp,
                  out_resp_len);
        return;
    }
    if (telemetry_.state != AgentState::kErasedReady) {
        write_nrc(VF_UDS_SID_REQUEST_DOWNLOAD, UdsNrc::kRequestSequenceError, telemetry_, out_resp,
                  out_resp_len);
        return;
    }
    if ((req_len != kRequestDownloadReqBytes) || (resp_cap < 4U)) {
        write_nrc(VF_UDS_SID_REQUEST_DOWNLOAD, UdsNrc::kIncorrectMessageLength, telemetry_,
                  out_resp, out_resp_len);
        return;
    }
    const std::uint8_t data_fmt = req[1];
    const std::uint8_t addr_len_fmt = req[2];
    const std::uint32_t mem_addr = read_be32(&req[3]);
    const std::uint32_t image_size = read_be32(&req[7]);
    if ((data_fmt != kFormatUncompressed) || (addr_len_fmt != kAddrLenFormat44)) {
        write_nrc(VF_UDS_SID_REQUEST_DOWNLOAD, UdsNrc::kUploadDownloadNotAccepted, telemetry_,
                  out_resp, out_resp_len);
        return;
    }
    if ((mem_addr != 0U) || (image_size == 0U) || (image_size > inactive_slot_.size_bytes)) {
        write_nrc(VF_UDS_SID_REQUEST_DOWNLOAD, UdsNrc::kRequestOutOfRange, telemetry_, out_resp,
                  out_resp_len);
        return;
    }
    if (!hal_status_is_ok(hal_.crypto->sha256_init(hal_.crypto->ctx, &sha_ctx_))) {
        telemetry_.state = AgentState::kFaultSafeState;
        write_nrc(VF_UDS_SID_REQUEST_DOWNLOAD, UdsNrc::kGeneralProgrammingFailure, telemetry_,
                  out_resp, out_resp_len);
        return;
    }
    telemetry_.expected_image_bytes = image_size;
    telemetry_.bytes_received = 0U;
    telemetry_.next_block_seq = 1U;
    write_offset_ = 0U;
    sha_active_ = true;
    telemetry_.state = AgentState::kDownloading;
    out_resp[0] = static_cast<std::uint8_t>(VF_UDS_SID_REQUEST_DOWNLOAD + VF_UDS_POS_RSP_OFFSET);
    out_resp[1] = kLengthFmtId2Bytes;
    write_be16(&out_resp[2], config_.max_block_length);
    out_resp_len = 4U;
}

void EcuOtaAgent::handle_transfer_data(const std::uint8_t* req,
                                       std::size_t req_len,
                                       std::uint8_t* out_resp,
                                       std::size_t& out_resp_len) noexcept {
    if ((telemetry_.session != UdsSession::kProgramming) || !telemetry_.security_unlocked) {
        write_nrc(VF_UDS_SID_TRANSFER_DATA,
                  (telemetry_.session != UdsSession::kProgramming)
                      ? UdsNrc::kServiceNotSupportedInActiveSession
                      : UdsNrc::kSecurityAccessDenied,
                  telemetry_, out_resp, out_resp_len);
        return;
    }
    if (telemetry_.state != AgentState::kDownloading) {
        write_nrc(VF_UDS_SID_TRANSFER_DATA, UdsNrc::kRequestSequenceError, telemetry_, out_resp,
                  out_resp_len);
        return;
    }
    if ((req_len < 3U) || (req_len > static_cast<std::size_t>(config_.max_block_length))) {
        write_nrc(VF_UDS_SID_TRANSFER_DATA, UdsNrc::kIncorrectMessageLength, telemetry_, out_resp,
                  out_resp_len);
        return;
    }
    const std::uint8_t bsc = req[1];
    if (bsc != telemetry_.next_block_seq) {
        write_nrc(VF_UDS_SID_TRANSFER_DATA, UdsNrc::kWrongBlockSequenceCounter, telemetry_,
                  out_resp, out_resp_len);
        return;
    }
    const std::size_t chunk_len = req_len - 2U;
    if ((chunk_len >
         static_cast<std::size_t>(telemetry_.expected_image_bytes - telemetry_.bytes_received)) ||
        (chunk_len > VF_FLASH_MAX_WRITE_CHUNK_BYTES)) {
        write_nrc(VF_UDS_SID_TRANSFER_DATA, UdsNrc::kTransferDataSuspended, telemetry_, out_resp,
                  out_resp_len);
        return;
    }
    vf_flash_slot_t active = VF_FLASH_SLOT_A;
    if (!hal_status_is_ok(hal_.flash_bank->get_active_slot(hal_.flash_bank->ctx, &active)) ||
        (inactive_slot_.slot == active)) {
        telemetry_.state = AgentState::kFaultSafeState;
        write_nrc(VF_UDS_SID_TRANSFER_DATA, UdsNrc::kGeneralProgrammingFailure, telemetry_,
                  out_resp, out_resp_len);
        return;
    }
    const hal_status_t wr_st =
        hal_.flash_bank->write_chunk(hal_.flash_bank->ctx, inactive_slot_.slot, write_offset_,
                                     &req[2], chunk_len, config_.flash_timeout_ms);
    const hal_status_t ha_st =
        hal_.crypto->sha256_update(hal_.crypto->ctx, &sha_ctx_, &req[2], chunk_len);
    const hal_status_t sup_st = supervisor_.tick();
    if (!hal_status_is_ok(wr_st) || !hal_status_is_ok(ha_st) || !hal_status_is_ok(sup_st)) {
        telemetry_.state = AgentState::kFaultSafeState;
        write_nrc(VF_UDS_SID_TRANSFER_DATA, UdsNrc::kGeneralProgrammingFailure, telemetry_,
                  out_resp, out_resp_len);
        return;
    }
    telemetry_.bytes_received += static_cast<std::uint32_t>(chunk_len);
    write_offset_ += static_cast<std::uint32_t>(chunk_len);
    telemetry_.next_block_seq = static_cast<std::uint8_t>(telemetry_.next_block_seq + 1U);
    out_resp[0] = static_cast<std::uint8_t>(VF_UDS_SID_TRANSFER_DATA + VF_UDS_POS_RSP_OFFSET);
    out_resp[1] = bsc;
    out_resp_len = 2U;
}

void EcuOtaAgent::handle_transfer_exit(std::size_t req_len,
                                       std::uint8_t* out_resp,
                                       std::size_t& out_resp_len) noexcept {
    if ((telemetry_.session != UdsSession::kProgramming) || !telemetry_.security_unlocked) {
        write_nrc(VF_UDS_SID_REQUEST_TRANSFER_EXIT,
                  (telemetry_.session != UdsSession::kProgramming)
                      ? UdsNrc::kServiceNotSupportedInActiveSession
                      : UdsNrc::kSecurityAccessDenied,
                  telemetry_, out_resp, out_resp_len);
        return;
    }
    if (telemetry_.state != AgentState::kDownloading) {
        write_nrc(VF_UDS_SID_REQUEST_TRANSFER_EXIT, UdsNrc::kRequestSequenceError, telemetry_,
                  out_resp, out_resp_len);
        return;
    }
    if (req_len != 1U) {
        write_nrc(VF_UDS_SID_REQUEST_TRANSFER_EXIT, UdsNrc::kIncorrectMessageLength, telemetry_,
                  out_resp, out_resp_len);
        return;
    }
    if (telemetry_.bytes_received != telemetry_.expected_image_bytes) {
        telemetry_.state = AgentState::kFaultSafeState;
        write_nrc(VF_UDS_SID_REQUEST_TRANSFER_EXIT, UdsNrc::kGeneralProgrammingFailure, telemetry_,
                  out_resp, out_resp_len);
        return;
    }
    telemetry_.state = AgentState::kTransferComplete;
    out_resp[0] =
        static_cast<std::uint8_t>(VF_UDS_SID_REQUEST_TRANSFER_EXIT + VF_UDS_POS_RSP_OFFSET);
    out_resp_len = 1U;
}

void EcuOtaAgent::handle_ecu_reset(const std::uint8_t* req,
                                   std::size_t req_len,
                                   std::uint64_t now_ms,
                                   std::uint8_t* out_resp,
                                   std::size_t& out_resp_len) noexcept {
    if (req_len != 2U) {
        write_nrc(VF_UDS_SID_ECU_RESET, UdsNrc::kIncorrectMessageLength, telemetry_, out_resp,
                  out_resp_len);
        return;
    }
    if (req[1] != VF_UDS_RESET_HARD) {
        write_nrc(VF_UDS_SID_ECU_RESET, UdsNrc::kSubFunctionNotSupported, telemetry_, out_resp,
                  out_resp_len);
        return;
    }
    if (!check_preconditions(now_ms)) {
        write_nrc(VF_UDS_SID_ECU_RESET, UdsNrc::kConditionsNotCorrect, telemetry_, out_resp,
                  out_resp_len);
        return;
    }
    if ((telemetry_.session == UdsSession::kProgramming) && !slot_committed_) {
        write_nrc(VF_UDS_SID_ECU_RESET, UdsNrc::kRequestSequenceError, telemetry_, out_resp,
                  out_resp_len);
        return;
    }
    telemetry_.state = AgentState::kResetScheduled;
    reset_pending_ = true;
    out_resp[0] = static_cast<std::uint8_t>(VF_UDS_SID_ECU_RESET + VF_UDS_POS_RSP_OFFSET);
    out_resp[1] = VF_UDS_RESET_HARD;
    out_resp_len = 2U;
}

hal_status_t EcuOtaAgent::handle_uds_request(const std::uint8_t* req,
                                             std::size_t req_len,
                                             std::uint8_t* out_resp,
                                             std::size_t resp_cap,
                                             std::size_t& out_resp_len) noexcept {
    if (!initialized_) {
        return HAL_ERR_NOT_READY;
    }
    if ((req == nullptr) || (req_len == 0U) || (out_resp == nullptr) ||
        (resp_cap < kNegativeRespBytes)) {
        return HAL_ERR_INVALID_ARG;
    }
    std::uint64_t now_ms = 0U;
    const hal_status_t clk_st = hal_.clock->now_ms(hal_.clock->ctx, &now_ms);
    if (!hal_status_is_ok(clk_st)) {
        telemetry_.state = AgentState::kFaultSafeState;
        return clk_st;
    }
    telemetry_.last_activity_ms = now_ms;
    telemetry_.last_nrc = UdsNrc::kNone;
    out_resp_len = 0U;

    const std::uint8_t sid = req[0];
    switch (sid) {
        case VF_UDS_SID_DIAG_SESSION_CTRL:
            handle_session_ctrl(req, req_len, now_ms, out_resp, out_resp_len);
            break;
        case VF_UDS_SID_TESTER_PRESENT:
            handle_tester_present(req, req_len, out_resp, out_resp_len);
            break;
        case VF_UDS_SID_SECURITY_ACCESS:
            handle_security_access(req, req_len, now_ms, out_resp, resp_cap, out_resp_len);
            break;
        case VF_UDS_SID_AUTHENTICATION:
            handle_authentication(req, req_len, now_ms, out_resp, out_resp_len);
            break;
        case VF_UDS_SID_ROUTINE_CONTROL:
            handle_routine_control(req, req_len, now_ms, out_resp, resp_cap, out_resp_len);
            break;
        case VF_UDS_SID_REQUEST_DOWNLOAD:
            handle_request_download(req, req_len, out_resp, resp_cap, out_resp_len);
            break;
        case VF_UDS_SID_TRANSFER_DATA:
            handle_transfer_data(req, req_len, out_resp, out_resp_len);
            break;
        case VF_UDS_SID_REQUEST_TRANSFER_EXIT:
            handle_transfer_exit(req_len, out_resp, out_resp_len);
            break;
        case VF_UDS_SID_ECU_RESET:
            handle_ecu_reset(req, req_len, now_ms, out_resp, out_resp_len);
            break;
        default:
            write_nrc(sid, UdsNrc::kServiceNotSupported, telemetry_, out_resp, out_resp_len);
            break;
    }
    return HAL_OK;
}

void EcuOtaAgent::send_generic_nack(std::uint8_t nack_code) noexcept {
    std::size_t tx_len = 0U;
    if (hal_status_is_ok(encode_generic_nack(nack_code, &tx_buf_[0], sizeof(tx_buf_), tx_len))) {
        static_cast<void>(hal_.doip_transport->tcp_send(hal_.doip_transport->ctx, &tx_buf_[0],
                                                        tx_len, config_.io_timeout_ms));
    }
}

void EcuOtaAgent::send_response_pending(std::uint8_t sid) noexcept {
    if (!tcp_connected_ || (active_diag_tester_addr_ == 0U)) {
        return;
    }
    const std::uint8_t uds[3]{VF_UDS_SID_NEGATIVE_RESPONSE, sid, VF_UDS_NRC_RESPONSE_PENDING};
    std::uint8_t pkt[24]{};
    std::size_t pkt_len = 0U;
    const DoipDiagnosticHeader addr{config_.ecu_logical_addr, active_diag_tester_addr_};
    if (hal_status_is_ok(
            encode_diag_msg(addr, &uds[0], sizeof(uds), &pkt[0], sizeof(pkt), pkt_len))) {
        static_cast<void>(hal_.doip_transport->tcp_send(hal_.doip_transport->ctx, &pkt[0], pkt_len,
                                                        config_.io_timeout_ms));
    }
}

void EcuOtaAgent::service_udp_discovery() noexcept {
    vf_doip_endpoint_t src{};
    std::size_t udp_len = 0U;
    const hal_status_t st = hal_.doip_transport->udp_recv(
        hal_.doip_transport->ctx, &src, &rx_buf_[0], sizeof(rx_buf_), &udp_len, 0U);
    if (!hal_status_is_ok(st)) {
        return;
    }
    DoipHeader hdr{};
    if (!hal_status_is_ok(decode_doip_header(&rx_buf_[0], udp_len, hdr)) ||
        (hdr.payload_type != VF_DOIP_PT_VEHICLE_ID_REQ)) {
        return;
    }
    DoipVehicleAnnouncement ann{};
    std::memcpy(&ann.vin[0], &config_.vin[0], kDoipVinBytes);
    ann.logical_address = config_.ecu_logical_addr;
    std::memcpy(&ann.eid[0], &config_.eid[0], kDoipEidBytes);
    std::memcpy(&ann.gid[0], &config_.gid[0], kDoipGidBytes);
    ann.further_action_required = 0x00U;
    std::size_t tx_len = 0U;
    if (hal_status_is_ok(encode_vehicle_announcement(ann, &tx_buf_[0], sizeof(tx_buf_), tx_len))) {
        static_cast<void>(hal_.doip_transport->udp_send(hal_.doip_transport->ctx, &src, &tx_buf_[0],
                                                        tx_len, config_.io_timeout_ms));
    }
}

hal_status_t EcuOtaAgent::handle_doip_routing_act(std::size_t rx_len) noexcept {
    DoipRoutingActivationRequest req{};
    if (!hal_status_is_ok(decode_routing_act_req(&rx_buf_[0], rx_len, req))) {
        send_generic_nack(VF_DOIP_NACK_INVALID_PAYLOAD_LEN);
        return HAL_ERR_INVALID_ARG;
    }
    DoipRoutingActivationResponse resp{};
    resp.tester_logical_address = req.source_address;
    resp.entity_logical_address = config_.ecu_logical_addr;

    const bool tls_ok =
        !config_.require_tls || hal_.doip_transport->is_tls_active(hal_.doip_transport->ctx);
    if (!tls_ok) {
        resp.response_code = VF_DOIP_RA_DENIED_REQUIRES_TLS;
    } else if (req.source_address != config_.allowed_tester_addr) {
        resp.response_code = VF_DOIP_RA_DENIED_UNKNOWN_SA;
    } else {
        resp.response_code = VF_DOIP_RA_SUCCESS;
        telemetry_.routing_activated = true;
    }

    std::size_t tx_len = 0U;
    if (hal_status_is_ok(encode_routing_act_resp(resp, &tx_buf_[0], sizeof(tx_buf_), tx_len))) {
        static_cast<void>(hal_.doip_transport->tcp_send(hal_.doip_transport->ctx, &tx_buf_[0],
                                                        tx_len, config_.io_timeout_ms));
    }
    if (resp.response_code != VF_DOIP_RA_SUCCESS) {
        hal_.doip_transport->tcp_close(hal_.doip_transport->ctx);
        tcp_connected_ = false;
        telemetry_.routing_activated = false;
        return HAL_ERR_AUTH;
    }
    return HAL_OK;
}

hal_status_t EcuOtaAgent::handle_doip_diag_msg(std::size_t rx_len) noexcept {
    DoipDiagnosticHeader addr{};
    const std::uint8_t* uds_req = nullptr;
    std::size_t uds_len = 0U;
    if (!hal_status_is_ok(decode_diag_msg(&rx_buf_[0], rx_len, addr, uds_req, uds_len))) {
        send_generic_nack(VF_DOIP_NACK_INVALID_PAYLOAD_LEN);
        return HAL_ERR_INVALID_ARG;
    }
    DoipDiagnosticAck ack{config_.ecu_logical_addr, addr.source_addr, 0x00U};
    if (!telemetry_.routing_activated || (addr.source_addr != config_.allowed_tester_addr)) {
        ack.ack_code = VF_DOIP_DIAG_NACK_INVALID_SA;
    } else if (addr.target_addr != config_.ecu_logical_addr) {
        ack.ack_code = VF_DOIP_DIAG_NACK_UNKNOWN_TA;
    }
    const bool pos_ack = (ack.ack_code == 0x00U);
    std::size_t ack_len = 0U;
    if (hal_status_is_ok(encode_diag_ack(pos_ack, ack, &tx_buf_[0], sizeof(tx_buf_), ack_len))) {
        static_cast<void>(hal_.doip_transport->tcp_send(hal_.doip_transport->ctx, &tx_buf_[0],
                                                        ack_len, config_.io_timeout_ms));
    }
    if (!pos_ack) {
        return HAL_ERR_AUTH;
    }

    std::size_t resp_len = 0U;
    active_diag_tester_addr_ = addr.source_addr;
    const hal_status_t uds_st = handle_uds_request(uds_req, uds_len, &tx_buf_[kDoipDiagPrefixBytes],
                                                   kMaxUdsPayloadBytes, resp_len);
    active_diag_tester_addr_ = 0U;
    if (!hal_status_is_ok(uds_st)) {
        return uds_st;
    }
    if (resp_len > 0U) {
        const auto payload_len = static_cast<std::uint32_t>(4U + resp_len);
        const DoipHeader hdr{VF_DOIP_PROTOCOL_VERSION, VF_DOIP_PROTOCOL_VERSION_INV,
                             VF_DOIP_PT_DIAG_MSG, payload_len};
        if (hal_status_is_ok(encode_doip_header(hdr, &tx_buf_[0], sizeof(tx_buf_)))) {
            write_be16(&tx_buf_[VF_DOIP_HEADER_BYTES], config_.ecu_logical_addr);
            write_be16(&tx_buf_[VF_DOIP_HEADER_BYTES + 2U], addr.source_addr);
            static_cast<void>(hal_.doip_transport->tcp_send(hal_.doip_transport->ctx, &tx_buf_[0],
                                                            kDoipDiagPrefixBytes + resp_len,
                                                            config_.io_timeout_ms));
        }
    }
    if (reset_pending_) {
        reset_pending_ = false;
        telemetry_.routing_activated = false;
        tcp_connected_ = false;
        hal_.doip_transport->tcp_close(hal_.doip_transport->ctx);
        return hal_.flash_bank->trigger_reset(hal_.flash_bank->ctx);
    }
    return HAL_OK;
}

hal_status_t EcuOtaAgent::handle_tcp_frame(std::size_t rx_len) noexcept {
    DoipHeader hdr{};
    if (!hal_status_is_ok(decode_doip_header(&rx_buf_[0], rx_len, hdr))) {
        send_generic_nack(VF_DOIP_NACK_INCORRECT_PATTERN);
        return HAL_ERR_CRC;
    }
    if (hdr.payload_type == VF_DOIP_PT_ROUTING_ACT_REQ) {
        return handle_doip_routing_act(rx_len);
    }
    if (hdr.payload_type == VF_DOIP_PT_ALIVE_CHECK_REQ) {
        std::size_t tx_len = 0U;
        if (hal_status_is_ok(encode_alive_check_resp(config_.ecu_logical_addr, &tx_buf_[0],
                                                     sizeof(tx_buf_), tx_len))) {
            static_cast<void>(hal_.doip_transport->tcp_send(hal_.doip_transport->ctx, &tx_buf_[0],
                                                            tx_len, config_.io_timeout_ms));
        }
        return HAL_OK;
    }
    if (hdr.payload_type == VF_DOIP_PT_DIAG_MSG) {
        return handle_doip_diag_msg(rx_len);
    }
    send_generic_nack(VF_DOIP_NACK_UNKNOWN_PAYLOAD_TYPE);
    return HAL_ERR_UNSUPPORTED;
}

hal_status_t EcuOtaAgent::poll_once(std::uint32_t timeout_ms) noexcept {
    if (!initialized_) {
        return HAL_ERR_NOT_READY;
    }
    service_udp_discovery();
    if (!tcp_connected_) {
        vf_doip_endpoint_t peer{};
        const hal_status_t acc_st =
            hal_.doip_transport->tcp_accept(hal_.doip_transport->ctx, &peer, timeout_ms);
        if (!hal_status_is_ok(acc_st)) {
            return acc_st;
        }
        tcp_connected_ = true;
        telemetry_.routing_activated = false;
    }
    std::size_t rx_len = 0U;
    const hal_status_t rx_st = hal_.doip_transport->tcp_recv(hal_.doip_transport->ctx, &rx_buf_[0],
                                                             sizeof(rx_buf_), &rx_len, timeout_ms);
    if (!hal_status_is_ok(rx_st)) {
        if (rx_st == HAL_ERR_IO) {
            hal_.doip_transport->tcp_close(hal_.doip_transport->ctx);
            tcp_connected_ = false;
            telemetry_.routing_activated = false;
        }
        return rx_st;
    }
    return handle_tcp_frame(rx_len);
}

AgentState EcuOtaAgent::state() const noexcept {
    return telemetry_.state;
}

UdsSession EcuOtaAgent::session() const noexcept {
    return telemetry_.session;
}

AgentTelemetry EcuOtaAgent::telemetry() const noexcept {
    return telemetry_;
}

embedded::core::SupervisorState EcuOtaAgent::supervisor_state() const noexcept {
    return supervisor_.state();
}

}  // namespace vinfast::ota
