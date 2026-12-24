/**
 * @file ota_master.hpp
 * @brief Vehicle OTA Master campaign orchestrator interface.
 *
 * Declarations only (Phase 2 Contract-First). Zero heap, streaming chunk-pull
 * design (<= 4096-byte static RAM) tailored for 4 MiB ESP32-C3 dual-bank flash.
 */

#ifndef VINFAST_OTA_CORE_OTA_MASTER_HPP_
#define VINFAST_OTA_CORE_OTA_MASTER_HPP_

#include <cstddef>
#include <cstdint>

#include "core/safety_supervisor.hpp"
#include "hal/hal_clock.h"
#include "hal/hal_nvm.h"
#include "hal/hal_status.h"
#include "hal/hal_watchdog.h"
#include "vinfast_ota_core/uds_types.hpp"
#include "vinfast_ota_hal/vf_hal_campaign_source.h"
#include "vinfast_ota_hal/vf_hal_crypto.h"
#include "vinfast_ota_hal/vf_hal_doip_transport.h"
#include "vinfast_ota_hal/vf_hal_vehicle_state.h"
#include "vinfast_ota_hal/vf_uds_config.h"

namespace vinfast::ota {

/**
 * @brief Injected non-owning HAL dependencies for OtaMaster.
 */
struct OtaMasterHal {
    const hal_clock_if_t* clock{nullptr};
    const hal_watchdog_if_t* watchdog{nullptr};
    const hal_nvm_if_t* nvm{nullptr};
    const vf_hal_doip_transport_if_t* doip_transport{nullptr};
    const vf_hal_crypto_if_t* crypto{nullptr};
    const vf_hal_vehicle_state_if_t* vehicle_state{nullptr};
    const vf_hal_campaign_source_if_t* campaign_source{nullptr};
};

/**
 * @brief Bounded configuration for OtaMaster campaign execution.
 */
struct OtaMasterConfig {
    std::uint16_t tester_logical_addr{VF_DOIP_TESTER_ADDR_DEFAULT};
    std::uint16_t target_ecu_logical_addr{VF_DOIP_ECU_ADDR_DEFAULT};
    vf_doip_endpoint_t target_endpoint{};
    bool require_tls{true};
    std::uint8_t max_block_retries{3U};
    std::uint32_t p2_timeout_ms{VF_UDS_P2_SERVER_MAX_MS};
    std::uint32_t p2_star_timeout_ms{VF_UDS_P2_STAR_SERVER_MAX_MS};
    std::uint32_t io_timeout_ms{500U};
    std::uint32_t reboot_wait_ms{5000U};
    std::uint16_t rid_check_preconditions{VF_UDS_RID_CHECK_PRECONDITIONS};
    std::uint16_t rid_erase_inactive_bank{VF_UDS_RID_ERASE_INACTIVE_BANK};
    std::uint16_t rid_verify_image{VF_UDS_RID_VERIFY_IMAGE};
    std::uint16_t rid_commit_pending_slot{VF_UDS_RID_COMMIT_PENDING_SLOT};
    embedded::core::SupervisorConfig supervisor_config{};
};

/**
 * @brief Deterministic DoIP/UDS OTA campaign orchestrator state machine.
 */
class OtaMaster {
   public:
    OtaMaster() noexcept = default;
    ~OtaMaster() noexcept = default;

    OtaMaster(const OtaMaster&) = delete;
    OtaMaster& operator=(const OtaMaster&) = delete;
    OtaMaster(OtaMaster&&) = delete;
    OtaMaster& operator=(OtaMaster&&) = delete;

    [[nodiscard]] hal_status_t init(const OtaMasterHal& hal,
                                    const OtaMasterConfig& config) noexcept;

    [[nodiscard]] hal_status_t start_campaign() noexcept;

    [[nodiscard]] hal_status_t step() noexcept;

    [[nodiscard]] hal_status_t abort(OtaAbortReason reason) noexcept;

    [[nodiscard]] MasterState state() const noexcept;

    [[nodiscard]] MasterTelemetry telemetry() const noexcept;

    [[nodiscard]] embedded::core::SupervisorState supervisor_state() const noexcept;

   private:
    [[nodiscard]] bool check_local_preconditions() const noexcept;
    [[nodiscard]] hal_status_t send_uds_and_wait_response(std::size_t req_len,
                                                          std::uint8_t expected_sid,
                                                          const std::uint8_t*& out_uds_resp,
                                                          std::size_t& out_uds_len) noexcept;
    [[nodiscard]] hal_status_t wait_diag_response(std::uint8_t expected_sid,
                                                  const std::uint8_t*& out_uds_resp,
                                                  std::size_t& out_uds_len) noexcept;
    [[nodiscard]] hal_status_t perform_routing_activation(std::uint8_t& out_resp_code) noexcept;
    [[nodiscard]] hal_status_t step_discovering() noexcept;
    [[nodiscard]] hal_status_t step_routing_activating() noexcept;
    [[nodiscard]] hal_status_t step_checking_preconditions() noexcept;
    [[nodiscard]] hal_status_t step_authenticating() noexcept;
    [[nodiscard]] hal_status_t step_erasing_target() noexcept;
    [[nodiscard]] hal_status_t step_requesting_download() noexcept;
    [[nodiscard]] hal_status_t step_transferring_blocks() noexcept;
    [[nodiscard]] hal_status_t step_exiting_transfer() noexcept;
    [[nodiscard]] hal_status_t step_verifying_and_committing() noexcept;
    [[nodiscard]] hal_status_t step_resetting_target() noexcept;
    [[nodiscard]] hal_status_t step_post_boot_verifying() noexcept;
    void transition_to(MasterState next, std::uint64_t now_ms) noexcept;

    OtaMasterHal hal_{};
    OtaMasterConfig config_{};
    embedded::core::SafetySupervisor supervisor_;
    MasterTelemetry telemetry_{};
    vf_ota_manifest_t active_manifest_{};
    std::uint64_t state_entered_ms_{0U};
    bool initialized_{false};
    bool tcp_connected_{false};
    std::uint8_t substep_{0U};
    std::uint8_t discovery_retries_{0U};
    std::uint8_t rx_buf_[VF_DOIP_MAX_PACKET_BYTES]{};
    std::uint8_t tx_buf_[VF_DOIP_MAX_PACKET_BYTES]{};
};

static_assert(sizeof(OtaMaster) <= 4096U, "OtaMaster exceeds 4096-byte static RAM budget");

}  // namespace vinfast::ota

#endif  // VINFAST_OTA_CORE_OTA_MASTER_HPP_
