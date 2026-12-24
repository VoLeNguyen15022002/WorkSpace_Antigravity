/**
 * @file ota_master.cpp
 * @brief Deterministic streaming DoIP/UDS Vehicle OTA Master orchestrator.
 */

#include "vinfast_ota_core/ota_master.hpp"

#include <cstring>

#include "vinfast_ota_core/doip_codec.hpp"

namespace vinfast::ota {
namespace {

constexpr std::uint32_t kByteMask = 0xFFU;
constexpr std::size_t kDoipDiagPrefixBytes = VF_DOIP_HEADER_BYTES + 4U;
constexpr std::uint8_t kMaxResponsePendingLoops = 16U;
constexpr std::uint8_t kMaxDiscoveryRetries = 3U;

void write_be16(std::uint8_t* dst, std::uint16_t value) noexcept {
    dst[0] = static_cast<std::uint8_t>((value >> 8U) & kByteMask);
    dst[1] = static_cast<std::uint8_t>(value & kByteMask);
}

void write_be32(std::uint8_t* dst, std::uint32_t value) noexcept {
    dst[0] = static_cast<std::uint8_t>((value >> 24U) & kByteMask);
    dst[1] = static_cast<std::uint8_t>((value >> 16U) & kByteMask);
    dst[2] = static_cast<std::uint8_t>((value >> 8U) & kByteMask);
    dst[3] = static_cast<std::uint8_t>(value & kByteMask);
}

std::uint16_t read_be16(const std::uint8_t* src) noexcept {
    const auto b0 = static_cast<std::uint16_t>(src[0]);
    const auto b1 = static_cast<std::uint16_t>(src[1]);
    return static_cast<std::uint16_t>(static_cast<std::uint16_t>(b0 << 8U) | b1);
}

bool master_hal_is_valid(const OtaMasterHal& hal) noexcept {
    return hal_clock_is_valid(hal.clock) && hal_watchdog_is_valid(hal.watchdog) &&
           hal_nvm_is_valid(hal.nvm) && vf_hal_doip_is_valid_client(hal.doip_transport) &&
           vf_hal_crypto_is_valid(hal.crypto) && vf_hal_vehicle_state_is_valid(hal.vehicle_state) &&
           vf_hal_campaign_source_is_valid(hal.campaign_source);
}

bool master_config_is_valid(const OtaMasterConfig& cfg) noexcept {
    const bool tester_ok = (cfg.tester_logical_addr >= VF_DOIP_TESTER_ADDR_MIN) &&
                           (cfg.tester_logical_addr <= VF_DOIP_TESTER_ADDR_MAX);
    const bool ecu_ok = (cfg.target_ecu_logical_addr >= VF_DOIP_ECU_ADDR_MIN) &&
                        (cfg.target_ecu_logical_addr <= VF_DOIP_ECU_ADDR_MAX);
    const bool ep_ok = vf_hal_doip_endpoint_is_valid(&cfg.target_endpoint);
    const bool timers_ok = (cfg.p2_timeout_ms > 0U) && (cfg.p2_star_timeout_ms > 0U) &&
                           (cfg.io_timeout_ms > 0U) && (cfg.reboot_wait_ms > 0U);
    return tester_ok && ecu_ok && ep_ok && timers_ok;
}

UdsNrc extract_nrc(const std::uint8_t* resp, std::size_t len, std::uint8_t expected_sid) noexcept {
    if ((len >= 3U) && (resp[0] == VF_UDS_SID_NEGATIVE_RESPONSE) && (resp[1] == expected_sid)) {
        return static_cast<UdsNrc>(resp[2]);
    }
    return UdsNrc::kNone;
}

}  // namespace

hal_status_t OtaMaster::init(const OtaMasterHal& hal, const OtaMasterConfig& config) noexcept {
    if (!master_hal_is_valid(hal) || !master_config_is_valid(config)) {
        return HAL_ERR_INVALID_ARG;
    }
    hal_ = hal;
    config_ = config;
    telemetry_ = MasterTelemetry{};
    active_manifest_ = vf_ota_manifest_t{};
    state_entered_ms_ = 0U;
    tcp_connected_ = false;
    substep_ = 0U;
    discovery_retries_ = 0U;

    const embedded::core::SupervisorHal sup_hal{hal.clock, hal.watchdog, hal.nvm, nullptr};
    const hal_status_t sup_st = supervisor_.init(sup_hal, config.supervisor_config);
    if (!hal_status_is_ok(sup_st)) {
        return sup_st;
    }
    const hal_status_t self_test_st = supervisor_.run_self_test();
    if (!hal_status_is_ok(self_test_st)) {
        return self_test_st;
    }
    initialized_ = true;
    return HAL_OK;
}

void OtaMaster::transition_to(MasterState next, std::uint64_t now_ms) noexcept {
    telemetry_.state = next;
    state_entered_ms_ = now_ms;
    substep_ = 0U;
}

hal_status_t OtaMaster::abort(OtaAbortReason reason) noexcept {
    telemetry_.abort_reason = reason;
    if (tcp_connected_ && (hal_.doip_transport != nullptr)) {
        hal_.doip_transport->tcp_close(hal_.doip_transport->ctx);
        tcp_connected_ = false;
    }
    std::uint64_t now_ms = 0U;
    if ((hal_.clock != nullptr) && (hal_.clock->now_ms != nullptr)) {
        static_cast<void>(hal_.clock->now_ms(hal_.clock->ctx, &now_ms));
    }
    transition_to(MasterState::kAbortedSafe, now_ms);
    return (reason == OtaAbortReason::kUserAbort) ? HAL_OK : HAL_ERR_IO;
}

bool OtaMaster::check_local_preconditions() const noexcept {
    std::uint64_t now_ms = 0U;
    if (!hal_status_is_ok(hal_.clock->now_ms(hal_.clock->ctx, &now_ms))) {
        return false;
    }
    vf_vehicle_state_t vs{};
    if (!hal_status_is_ok(hal_.vehicle_state->read_snapshot(hal_.vehicle_state->ctx, &vs,
                                                            config_.io_timeout_ms))) {
        return false;
    }
    return vf_vehicle_preconditions_safe(&vs, now_ms);
}

hal_status_t OtaMaster::start_campaign() noexcept {
    if (!initialized_) {
        return HAL_ERR_NOT_READY;
    }
    if ((telemetry_.state != MasterState::kIdle) && (telemetry_.state != MasterState::kCompleted) &&
        (telemetry_.state != MasterState::kAbortedSafe)) {
        return HAL_ERR_BUSY;
    }
    if (!hal_status_is_ok(hal_.campaign_source->get_manifest(
            hal_.campaign_source->ctx, &active_manifest_, config_.io_timeout_ms)) ||
        !vf_ota_manifest_is_well_formed(&active_manifest_) ||
        (active_manifest_.target_ecu_logical_addr != config_.target_ecu_logical_addr)) {
        return abort(OtaAbortReason::kVerifyFailed);
    }
    std::uint64_t now_ms = 0U;
    const hal_status_t clk_st = hal_.clock->now_ms(hal_.clock->ctx, &now_ms);
    if (!hal_status_is_ok(clk_st)) {
        return clk_st;
    }
    telemetry_ = MasterTelemetry{};
    telemetry_.total_image_bytes = active_manifest_.image_size_bytes;
    telemetry_.target_security_version = active_manifest_.security_version;
    telemetry_.next_block_seq = 1U;
    discovery_retries_ = 0U;
    transition_to(MasterState::kDiscovering, now_ms);
    return HAL_OK;
}

hal_status_t OtaMaster::perform_routing_activation(std::uint8_t& out_resp_code) noexcept {
    const DoipRoutingActivationRequest req{config_.tester_logical_addr, VF_DOIP_ACT_TYPE_DEFAULT,
                                           0U};
    std::size_t tx_len = 0U;
    hal_status_t st = encode_routing_act_req(req, &tx_buf_[0], sizeof(tx_buf_), tx_len);
    if (!hal_status_is_ok(st)) {
        return st;
    }
    st = hal_.doip_transport->tcp_send(hal_.doip_transport->ctx, &tx_buf_[0], tx_len,
                                       config_.io_timeout_ms);
    if (!hal_status_is_ok(st)) {
        return st;
    }
    std::size_t rx_len = 0U;
    st = hal_.doip_transport->tcp_recv(hal_.doip_transport->ctx, &rx_buf_[0], sizeof(rx_buf_),
                                       &rx_len, config_.io_timeout_ms);
    if (!hal_status_is_ok(st)) {
        return st;
    }
    DoipRoutingActivationResponse resp{};
    st = decode_routing_act_resp(&rx_buf_[0], rx_len, resp);
    if (!hal_status_is_ok(st)) {
        return st;
    }
    out_resp_code = resp.response_code;
    return HAL_OK;
}

hal_status_t OtaMaster::wait_diag_response(std::uint8_t expected_sid,
                                           const std::uint8_t*& out_uds_resp,
                                           std::size_t& out_uds_len) noexcept {
    for (std::uint8_t attempt = 0U; attempt < kMaxResponsePendingLoops; ++attempt) {
        std::size_t rx_len = 0U;
        const hal_status_t rx_st =
            hal_.doip_transport->tcp_recv(hal_.doip_transport->ctx, &rx_buf_[0], sizeof(rx_buf_),
                                          &rx_len, config_.p2_star_timeout_ms);
        if (!hal_status_is_ok(rx_st)) {
            return rx_st;
        }
        DoipDiagnosticHeader addr{};
        const hal_status_t dec_st =
            decode_diag_msg(&rx_buf_[0], rx_len, addr, out_uds_resp, out_uds_len);
        if (!hal_status_is_ok(dec_st)) {
            return dec_st;
        }
        const UdsNrc nrc = extract_nrc(out_uds_resp, out_uds_len, expected_sid);
        if (nrc == UdsNrc::kResponsePending) {
            static_cast<void>(supervisor_.tick());
            continue;
        }
        telemetry_.last_ecu_nrc = nrc;
        return HAL_OK;
    }
    return HAL_ERR_TIMEOUT;
}

hal_status_t OtaMaster::send_uds_and_wait_response(std::size_t req_len,
                                                   std::uint8_t expected_sid,
                                                   const std::uint8_t*& out_uds_resp,
                                                   std::size_t& out_uds_len) noexcept {
    const auto payload_len = static_cast<std::uint32_t>(4U + req_len);
    const DoipHeader hdr{VF_DOIP_PROTOCOL_VERSION, VF_DOIP_PROTOCOL_VERSION_INV,
                         VF_DOIP_PT_DIAG_MSG, payload_len};
    hal_status_t st = encode_doip_header(hdr, &tx_buf_[0], sizeof(tx_buf_));
    if (!hal_status_is_ok(st)) {
        return st;
    }
    write_be16(&tx_buf_[VF_DOIP_HEADER_BYTES], config_.tester_logical_addr);
    write_be16(&tx_buf_[VF_DOIP_HEADER_BYTES + 2U], config_.target_ecu_logical_addr);
    st = hal_.doip_transport->tcp_send(hal_.doip_transport->ctx, &tx_buf_[0],
                                       kDoipDiagPrefixBytes + req_len, config_.io_timeout_ms);
    if (!hal_status_is_ok(st)) {
        return st;
    }

    std::size_t ack_len = 0U;
    st = hal_.doip_transport->tcp_recv(hal_.doip_transport->ctx, &rx_buf_[0], sizeof(rx_buf_),
                                       &ack_len, config_.io_timeout_ms);
    if (!hal_status_is_ok(st)) {
        return st;
    }
    bool positive = false;
    DoipDiagnosticAck ack{};
    st = decode_diag_ack(&rx_buf_[0], ack_len, positive, ack);
    if (!hal_status_is_ok(st) || !positive) {
        return HAL_ERR_IO;
    }
    return wait_diag_response(expected_sid, out_uds_resp, out_uds_len);
}

hal_status_t OtaMaster::step_discovering() noexcept {
    std::size_t tx_len = 0U;
    if (!hal_status_is_ok(encode_vehicle_id_req(&tx_buf_[0], sizeof(tx_buf_), tx_len))) {
        return abort(OtaAbortReason::kTransportError);
    }
    const hal_status_t tx_st =
        hal_.doip_transport->udp_send(hal_.doip_transport->ctx, &config_.target_endpoint,
                                      &tx_buf_[0], tx_len, config_.io_timeout_ms);
    if (!hal_status_is_ok(tx_st)) {
        return abort(OtaAbortReason::kTransportError);
    }
    vf_doip_endpoint_t src{};
    std::size_t rx_len = 0U;
    const hal_status_t rx_st =
        hal_.doip_transport->udp_recv(hal_.doip_transport->ctx, &src, &rx_buf_[0], sizeof(rx_buf_),
                                      &rx_len, config_.io_timeout_ms);
    DoipVehicleAnnouncement ann{};
    if (!hal_status_is_ok(rx_st) ||
        !hal_status_is_ok(decode_vehicle_announcement(&rx_buf_[0], rx_len, ann)) ||
        (ann.logical_address != config_.target_ecu_logical_addr)) {
        discovery_retries_ = static_cast<std::uint8_t>(discovery_retries_ + 1U);
        if (discovery_retries_ >= kMaxDiscoveryRetries) {
            return abort(OtaAbortReason::kDiscoveryTimeout);
        }
        return HAL_OK;
    }
    const hal_status_t conn_st =
        hal_.doip_transport->tcp_connect(hal_.doip_transport->ctx, &config_.target_endpoint,
                                         config_.require_tls, config_.io_timeout_ms);
    if (!hal_status_is_ok(conn_st)) {
        return abort(OtaAbortReason::kTransportError);
    }
    tcp_connected_ = true;
    std::uint64_t now_ms = 0U;
    static_cast<void>(hal_.clock->now_ms(hal_.clock->ctx, &now_ms));
    transition_to(MasterState::kRoutingActivating, now_ms);
    return HAL_OK;
}

hal_status_t OtaMaster::step_routing_activating() noexcept {
    std::uint8_t ra_code = 0U;
    if (!hal_status_is_ok(perform_routing_activation(ra_code))) {
        return abort(OtaAbortReason::kTransportError);
    }
    if (ra_code == VF_DOIP_RA_DENIED_REQUIRES_TLS) {
        return abort(OtaAbortReason::kTlsRequired);
    }
    if (ra_code != VF_DOIP_RA_SUCCESS) {
        return abort(OtaAbortReason::kRoutingDenied);
    }
    std::uint64_t now_ms = 0U;
    static_cast<void>(hal_.clock->now_ms(hal_.clock->ctx, &now_ms));
    transition_to(MasterState::kCheckingPreconditions, now_ms);
    return HAL_OK;
}

hal_status_t OtaMaster::step_checking_preconditions() noexcept {
    if (!check_local_preconditions()) {
        return abort(OtaAbortReason::kPreconditionUnsafe);
    }
    std::uint8_t* uds = &tx_buf_[kDoipDiagPrefixBytes];
    std::size_t req_len = 0U;
    std::uint8_t expected_sid = 0U;
    if (substep_ == 0U) {
        uds[0] = VF_UDS_SID_ROUTINE_CONTROL;
        uds[1] = VF_UDS_RC_START_ROUTINE;
        write_be16(&uds[2], config_.rid_check_preconditions);
        req_len = 4U;
        expected_sid = VF_UDS_SID_ROUTINE_CONTROL;
    } else if (substep_ == 1U) {
        uds[0] = VF_UDS_SID_DIAG_SESSION_CTRL;
        uds[1] = VF_UDS_SESSION_EXTENDED;
        req_len = 2U;
        expected_sid = VF_UDS_SID_DIAG_SESSION_CTRL;
    } else {
        uds[0] = VF_UDS_SID_DIAG_SESSION_CTRL;
        uds[1] = VF_UDS_SESSION_PROGRAMMING;
        req_len = 2U;
        expected_sid = VF_UDS_SID_DIAG_SESSION_CTRL;
    }
    const std::uint8_t* resp = nullptr;
    std::size_t resp_len = 0U;
    if (!hal_status_is_ok(send_uds_and_wait_response(req_len, expected_sid, resp, resp_len)) ||
        (resp_len == 0U) ||
        (resp[0] != static_cast<std::uint8_t>(expected_sid + VF_UDS_POS_RSP_OFFSET))) {
        return abort(OtaAbortReason::kPreconditionUnsafe);
    }
    if (substep_ < 2U) {
        substep_ = static_cast<std::uint8_t>(substep_ + 1U);
        return HAL_OK;
    }
    std::uint64_t now_ms = 0U;
    static_cast<void>(hal_.clock->now_ms(hal_.clock->ctx, &now_ms));
    transition_to(MasterState::kAuthenticating, now_ms);
    return HAL_OK;
}

hal_status_t OtaMaster::step_authenticating() noexcept {
    std::uint8_t* uds = &tx_buf_[kDoipDiagPrefixBytes];
    uds[0] = VF_UDS_SID_SECURITY_ACCESS;
    uds[1] = VF_UDS_SA_REQUEST_SEED;
    const std::uint8_t* resp = nullptr;
    std::size_t resp_len = 0U;
    if (!hal_status_is_ok(
            send_uds_and_wait_response(2U, VF_UDS_SID_SECURITY_ACCESS, resp, resp_len)) ||
        (resp_len != (2U + VF_CRYPTO_SEED_BYTES)) ||
        (resp[0] !=
         static_cast<std::uint8_t>(VF_UDS_SID_SECURITY_ACCESS + VF_UDS_POS_RSP_OFFSET))) {
        return abort(OtaAbortReason::kAuthFailed);
    }
    std::uint8_t key[VF_CRYPTO_KEY_BYTES]{};
    const hal_status_t k_st =
        hal_.crypto->compute_security_key(hal_.crypto->ctx, &resp[2], &key[0]);
    if (!hal_status_is_ok(k_st)) {
        return abort(OtaAbortReason::kAuthFailed);
    }
    uds[0] = VF_UDS_SID_SECURITY_ACCESS;
    uds[1] = VF_UDS_SA_SEND_KEY;
    std::memcpy(&uds[2], &key[0], VF_CRYPTO_KEY_BYTES);
    std::memset(&key[0], 0, sizeof(key));
    if (!hal_status_is_ok(send_uds_and_wait_response(2U + VF_CRYPTO_KEY_BYTES,
                                                     VF_UDS_SID_SECURITY_ACCESS, resp, resp_len)) ||
        (resp_len != 2U) ||
        (resp[0] !=
         static_cast<std::uint8_t>(VF_UDS_SID_SECURITY_ACCESS + VF_UDS_POS_RSP_OFFSET))) {
        return abort(OtaAbortReason::kAuthFailed);
    }
    std::uint64_t now_ms = 0U;
    static_cast<void>(hal_.clock->now_ms(hal_.clock->ctx, &now_ms));
    transition_to(MasterState::kErasingTarget, now_ms);
    return HAL_OK;
}

hal_status_t OtaMaster::step_erasing_target() noexcept {
    std::uint8_t* uds = &tx_buf_[kDoipDiagPrefixBytes];
    uds[0] = VF_UDS_SID_ROUTINE_CONTROL;
    uds[1] = VF_UDS_RC_START_ROUTINE;
    write_be16(&uds[2], config_.rid_erase_inactive_bank);
    const std::uint8_t* resp = nullptr;
    std::size_t resp_len = 0U;
    if (!hal_status_is_ok(
            send_uds_and_wait_response(4U, VF_UDS_SID_ROUTINE_CONTROL, resp, resp_len)) ||
        (resp_len < 5U) ||
        (resp[0] !=
         static_cast<std::uint8_t>(VF_UDS_SID_ROUTINE_CONTROL + VF_UDS_POS_RSP_OFFSET))) {
        return abort(OtaAbortReason::kEraseFailed);
    }
    std::uint64_t now_ms = 0U;
    static_cast<void>(hal_.clock->now_ms(hal_.clock->ctx, &now_ms));
    transition_to(MasterState::kRequestingDownload, now_ms);
    return HAL_OK;
}

hal_status_t OtaMaster::step_requesting_download() noexcept {
    std::uint8_t* uds = &tx_buf_[kDoipDiagPrefixBytes];
    uds[0] = VF_UDS_SID_REQUEST_DOWNLOAD;
    uds[1] = 0x00U;
    uds[2] = 0x44U;
    write_be32(&uds[3], 0U);
    write_be32(&uds[7], telemetry_.total_image_bytes);
    const std::uint8_t* resp = nullptr;
    std::size_t resp_len = 0U;
    if (!hal_status_is_ok(
            send_uds_and_wait_response(11U, VF_UDS_SID_REQUEST_DOWNLOAD, resp, resp_len)) ||
        (resp_len < 4U) ||
        (resp[0] !=
         static_cast<std::uint8_t>(VF_UDS_SID_REQUEST_DOWNLOAD + VF_UDS_POS_RSP_OFFSET))) {
        return abort(OtaAbortReason::kDownloadRejected);
    }
    const std::uint16_t max_block = read_be16(&resp[2]);
    if (max_block < 3U) {
        return abort(OtaAbortReason::kDownloadRejected);
    }
    telemetry_.max_block_length = (max_block > VF_UDS_MAX_BLOCK_LENGTH)
                                      ? static_cast<std::uint16_t>(VF_UDS_MAX_BLOCK_LENGTH)
                                      : max_block;
    telemetry_.bytes_sent = 0U;
    telemetry_.next_block_seq = 1U;
    telemetry_.block_retry_count = 0U;
    std::uint64_t now_ms = 0U;
    static_cast<void>(hal_.clock->now_ms(hal_.clock->ctx, &now_ms));
    transition_to(MasterState::kTransferringBlocks, now_ms);
    return HAL_OK;
}

hal_status_t OtaMaster::step_transferring_blocks() noexcept {
    if (!check_local_preconditions()) {
        return abort(OtaAbortReason::kPreconditionUnsafe);
    }
    const std::uint32_t remain = telemetry_.total_image_bytes - telemetry_.bytes_sent;
    const auto max_chunk = static_cast<std::uint32_t>(telemetry_.max_block_length - 2U);
    const std::uint32_t capped =
        (max_chunk > VF_CAMPAIGN_MAX_CHUNK_BYTES) ? VF_CAMPAIGN_MAX_CHUNK_BYTES : max_chunk;
    const std::size_t req_chunk = (remain < capped) ? remain : capped;

    std::uint8_t* uds = &tx_buf_[kDoipDiagPrefixBytes];
    std::size_t actual_len = 0U;
    const hal_status_t rd_st =
        hal_.campaign_source->read_chunk(hal_.campaign_source->ctx, telemetry_.bytes_sent, &uds[2],
                                         req_chunk, &actual_len, config_.io_timeout_ms);
    if (!hal_status_is_ok(rd_st) || (actual_len == 0U) || (actual_len > req_chunk)) {
        return abort(OtaAbortReason::kTransferFailed);
    }
    uds[0] = VF_UDS_SID_TRANSFER_DATA;
    uds[1] = telemetry_.next_block_seq;

    const std::uint8_t* resp = nullptr;
    std::size_t resp_len = 0U;
    const hal_status_t tx_st =
        send_uds_and_wait_response(2U + actual_len, VF_UDS_SID_TRANSFER_DATA, resp, resp_len);
    if ((tx_st == HAL_ERR_TIMEOUT) || (tx_st == HAL_ERR_IO)) {
        if (telemetry_.block_retry_count < config_.max_block_retries) {
            telemetry_.block_retry_count =
                static_cast<std::uint8_t>(telemetry_.block_retry_count + 1U);
            return HAL_OK;
        }
        return abort(OtaAbortReason::kTransferFailed);
    }
    if (!hal_status_is_ok(tx_st) || (resp_len != 2U) ||
        (resp[0] != static_cast<std::uint8_t>(VF_UDS_SID_TRANSFER_DATA + VF_UDS_POS_RSP_OFFSET)) ||
        (resp[1] != telemetry_.next_block_seq)) {
        return abort(OtaAbortReason::kTransferFailed);
    }
    telemetry_.block_retry_count = 0U;
    telemetry_.bytes_sent += static_cast<std::uint32_t>(actual_len);
    telemetry_.next_block_seq = static_cast<std::uint8_t>(telemetry_.next_block_seq + 1U);
    if (telemetry_.bytes_sent == telemetry_.total_image_bytes) {
        std::uint64_t now_ms = 0U;
        static_cast<void>(hal_.clock->now_ms(hal_.clock->ctx, &now_ms));
        transition_to(MasterState::kExitingTransfer, now_ms);
    }
    return HAL_OK;
}

hal_status_t OtaMaster::step_exiting_transfer() noexcept {
    std::uint8_t* uds = &tx_buf_[kDoipDiagPrefixBytes];
    uds[0] = VF_UDS_SID_REQUEST_TRANSFER_EXIT;
    const std::uint8_t* resp = nullptr;
    std::size_t resp_len = 0U;
    if (!hal_status_is_ok(
            send_uds_and_wait_response(1U, VF_UDS_SID_REQUEST_TRANSFER_EXIT, resp, resp_len)) ||
        (resp_len < 1U) ||
        (resp[0] !=
         static_cast<std::uint8_t>(VF_UDS_SID_REQUEST_TRANSFER_EXIT + VF_UDS_POS_RSP_OFFSET))) {
        return abort(OtaAbortReason::kTransferFailed);
    }
    std::uint64_t now_ms = 0U;
    static_cast<void>(hal_.clock->now_ms(hal_.clock->ctx, &now_ms));
    transition_to(MasterState::kVerifyingAndCommitting, now_ms);
    return HAL_OK;
}

hal_status_t OtaMaster::step_verifying_and_committing() noexcept {
    std::uint8_t* uds = &tx_buf_[kDoipDiagPrefixBytes];
    uds[0] = VF_UDS_SID_ROUTINE_CONTROL;
    uds[1] = VF_UDS_RC_START_ROUTINE;
    const std::uint8_t* resp = nullptr;
    std::size_t resp_len = 0U;
    if (substep_ == 0U) {
        write_be16(&uds[2], config_.rid_verify_image);
        if (!hal_status_is_ok(
                serialize_manifest(active_manifest_, &uds[4], VF_OTA_MANIFEST_SERIALIZED_BYTES))) {
            return abort(OtaAbortReason::kVerifyFailed);
        }
        if (!hal_status_is_ok(send_uds_and_wait_response(4U + VF_OTA_MANIFEST_SERIALIZED_BYTES,
                                                         VF_UDS_SID_ROUTINE_CONTROL, resp,
                                                         resp_len)) ||
            (resp_len < 5U) ||
            (resp[0] !=
             static_cast<std::uint8_t>(VF_UDS_SID_ROUTINE_CONTROL + VF_UDS_POS_RSP_OFFSET))) {
            return abort(OtaAbortReason::kVerifyFailed);
        }
        substep_ = 1U;
        return HAL_OK;
    }
    write_be16(&uds[2], config_.rid_commit_pending_slot);
    if (!hal_status_is_ok(
            send_uds_and_wait_response(4U, VF_UDS_SID_ROUTINE_CONTROL, resp, resp_len)) ||
        (resp_len < 5U) ||
        (resp[0] !=
         static_cast<std::uint8_t>(VF_UDS_SID_ROUTINE_CONTROL + VF_UDS_POS_RSP_OFFSET))) {
        return abort(OtaAbortReason::kCommitFailed);
    }
    std::uint64_t now_ms = 0U;
    static_cast<void>(hal_.clock->now_ms(hal_.clock->ctx, &now_ms));
    transition_to(MasterState::kResettingTarget, now_ms);
    return HAL_OK;
}

hal_status_t OtaMaster::step_resetting_target() noexcept {
    std::uint8_t* uds = &tx_buf_[kDoipDiagPrefixBytes];
    uds[0] = VF_UDS_SID_ECU_RESET;
    uds[1] = VF_UDS_RESET_HARD;
    const std::uint8_t* resp = nullptr;
    std::size_t resp_len = 0U;
    if (!hal_status_is_ok(send_uds_and_wait_response(2U, VF_UDS_SID_ECU_RESET, resp, resp_len)) ||
        (resp_len != 2U) ||
        (resp[0] != static_cast<std::uint8_t>(VF_UDS_SID_ECU_RESET + VF_UDS_POS_RSP_OFFSET))) {
        return abort(OtaAbortReason::kPostBootFailed);
    }
    hal_.doip_transport->tcp_close(hal_.doip_transport->ctx);
    tcp_connected_ = false;
    std::uint64_t now_ms = 0U;
    static_cast<void>(hal_.clock->now_ms(hal_.clock->ctx, &now_ms));
    transition_to(MasterState::kPostBootVerifying, now_ms);
    return HAL_OK;
}

hal_status_t OtaMaster::step_post_boot_verifying() noexcept {
    const hal_status_t conn_st =
        hal_.doip_transport->tcp_connect(hal_.doip_transport->ctx, &config_.target_endpoint,
                                         config_.require_tls, config_.io_timeout_ms);
    if (!hal_status_is_ok(conn_st)) {
        return abort(OtaAbortReason::kPostBootFailed);
    }
    tcp_connected_ = true;
    std::uint8_t ra_code = 0U;
    if (!hal_status_is_ok(perform_routing_activation(ra_code)) || (ra_code != VF_DOIP_RA_SUCCESS)) {
        return abort(OtaAbortReason::kPostBootFailed);
    }
    std::uint8_t* uds = &tx_buf_[kDoipDiagPrefixBytes];
    uds[0] = VF_UDS_SID_TESTER_PRESENT;
    uds[1] = 0x00U;
    const std::uint8_t* resp = nullptr;
    std::size_t resp_len = 0U;
    if (!hal_status_is_ok(
            send_uds_and_wait_response(2U, VF_UDS_SID_TESTER_PRESENT, resp, resp_len)) ||
        (resp_len != 2U) ||
        (resp[0] != static_cast<std::uint8_t>(VF_UDS_SID_TESTER_PRESENT + VF_UDS_POS_RSP_OFFSET))) {
        return abort(OtaAbortReason::kPostBootFailed);
    }
    std::uint64_t now_ms = 0U;
    static_cast<void>(hal_.clock->now_ms(hal_.clock->ctx, &now_ms));
    transition_to(MasterState::kCompleted, now_ms);
    return HAL_OK;
}

hal_status_t OtaMaster::step() noexcept {
    if (!initialized_) {
        return HAL_ERR_NOT_READY;
    }
    static_cast<void>(supervisor_.tick());
    switch (telemetry_.state) {
        case MasterState::kDiscovering:
            return step_discovering();
        case MasterState::kRoutingActivating:
            return step_routing_activating();
        case MasterState::kCheckingPreconditions:
            return step_checking_preconditions();
        case MasterState::kAuthenticating:
            return step_authenticating();
        case MasterState::kErasingTarget:
            return step_erasing_target();
        case MasterState::kRequestingDownload:
            return step_requesting_download();
        case MasterState::kTransferringBlocks:
            return step_transferring_blocks();
        case MasterState::kExitingTransfer:
            return step_exiting_transfer();
        case MasterState::kVerifyingAndCommitting:
            return step_verifying_and_committing();
        case MasterState::kResettingTarget:
            return step_resetting_target();
        case MasterState::kPostBootVerifying:
            return step_post_boot_verifying();
        case MasterState::kIdle:
        case MasterState::kCompleted:
        case MasterState::kAbortedSafe:
            return HAL_OK;
    }
    return HAL_ERR_INVALID_ARG;
}

MasterState OtaMaster::state() const noexcept {
    return telemetry_.state;
}

MasterTelemetry OtaMaster::telemetry() const noexcept {
    return telemetry_;
}

embedded::core::SupervisorState OtaMaster::supervisor_state() const noexcept {
    return supervisor_.state();
}

}  // namespace vinfast::ota
