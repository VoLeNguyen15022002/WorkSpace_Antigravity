/**
 * @file ecu_ota_agent.hpp
 * @brief Target ECU Flash Bootloader & UDS Reprogramming Agent interface.
 *
 * Declarations only (Phase 2 Contract-First). Zero heap, -fno-exceptions,
 * -fno-rtti, non-copyable/non-movable, static RAM bounded <= 4096 bytes.
 */

#ifndef VINFAST_OTA_CORE_ECU_OTA_AGENT_HPP_
#define VINFAST_OTA_CORE_ECU_OTA_AGENT_HPP_

#include <cstddef>
#include <cstdint>

#include "core/safety_supervisor.hpp"
#include "hal/hal_clock.h"
#include "hal/hal_nvm.h"
#include "hal/hal_status.h"
#include "hal/hal_watchdog.h"
#include "vinfast_ota_core/doip_codec.hpp"
#include "vinfast_ota_core/uds_types.hpp"
#include "vinfast_ota_hal/vf_hal_campaign_source.h"
#include "vinfast_ota_hal/vf_hal_crypto.h"
#include "vinfast_ota_hal/vf_hal_doip_transport.h"
#include "vinfast_ota_hal/vf_hal_flash_bank.h"
#include "vinfast_ota_hal/vf_hal_vehicle_state.h"
#include "vinfast_ota_hal/vf_uds_config.h"

namespace vinfast::ota {

/**
 * @brief Injected non-owning HAL dependencies for EcuOtaAgent.
 */
struct EcuOtaAgentHal {
    const hal_clock_if_t* clock{nullptr};
    const hal_watchdog_if_t* watchdog{nullptr};
    const hal_nvm_if_t* nvm{nullptr};
    const vf_hal_doip_transport_if_t* doip_transport{nullptr};
    const vf_hal_flash_bank_if_t* flash_bank{nullptr};
    const vf_hal_crypto_if_t* crypto{nullptr};
    const vf_hal_vehicle_state_if_t* vehicle_state{nullptr};
};

/**
 * @brief Bounded configuration for EcuOtaAgent (configurable PoC RIDs).
 */
struct EcuOtaAgentConfig {
    std::uint16_t ecu_logical_addr{VF_DOIP_ECU_ADDR_DEFAULT};
    std::uint16_t allowed_tester_addr{VF_DOIP_TESTER_ADDR_DEFAULT};
    std::uint8_t vin[kDoipVinBytes]{};
    std::uint8_t eid[kDoipEidBytes]{};
    std::uint8_t gid[kDoipGidBytes]{};
    bool require_tls{true};
    std::uint32_t s3_timeout_ms{VF_UDS_S3_SERVER_MS};
    std::uint32_t security_lockout_ms{VF_UDS_SECURITY_LOCKOUT_MS};
    std::uint8_t security_max_attempts{VF_UDS_SECURITY_MAX_ATTEMPTS};
    std::uint16_t max_block_length{VF_UDS_MAX_BLOCK_LENGTH};
    std::uint32_t io_timeout_ms{200U};
    std::uint32_t flash_timeout_ms{500U};
    std::uint32_t response_pending_interval_ms{2000U};
    std::uint16_t rid_check_preconditions{VF_UDS_RID_CHECK_PRECONDITIONS};
    std::uint16_t rid_erase_inactive_bank{VF_UDS_RID_ERASE_INACTIVE_BANK};
    std::uint16_t rid_verify_image{VF_UDS_RID_VERIFY_IMAGE};
    std::uint16_t rid_commit_pending_slot{VF_UDS_RID_COMMIT_PENDING_SLOT};
    embedded::core::SupervisorConfig supervisor_config{};
};

/**
 * @brief Deterministic UDS-over-DoIP reprogramming server state machine.
 */
class EcuOtaAgent {
   public:
    EcuOtaAgent() noexcept = default;
    ~EcuOtaAgent() noexcept = default;

    EcuOtaAgent(const EcuOtaAgent&) = delete;
    EcuOtaAgent& operator=(const EcuOtaAgent&) = delete;
    EcuOtaAgent(EcuOtaAgent&&) = delete;
    EcuOtaAgent& operator=(EcuOtaAgent&&) = delete;

    [[nodiscard]] hal_status_t init(const EcuOtaAgentHal& hal,
                                    const EcuOtaAgentConfig& config) noexcept;

    [[nodiscard]] hal_status_t confirm_post_boot_health() noexcept;

    [[nodiscard]] hal_status_t poll_once(std::uint32_t timeout_ms) noexcept;

    [[nodiscard]] hal_status_t handle_uds_request(const std::uint8_t* req,
                                                  std::size_t req_len,
                                                  std::uint8_t* out_resp,
                                                  std::size_t resp_cap,
                                                  std::size_t& out_resp_len) noexcept;

    [[nodiscard]] hal_status_t tick() noexcept;

    [[nodiscard]] AgentState state() const noexcept;

    [[nodiscard]] UdsSession session() const noexcept;

    [[nodiscard]] AgentTelemetry telemetry() const noexcept;

    [[nodiscard]] embedded::core::SupervisorState supervisor_state() const noexcept;

   private:
    [[nodiscard]] bool check_preconditions(std::uint64_t now_ms) const noexcept;
    void reset_to_default_session(std::uint64_t now_ms) noexcept;
    void record_auth_failure(std::uint64_t now_ms,
                             std::uint8_t* out_resp,
                             std::size_t& out_resp_len) noexcept;
    void handle_session_ctrl(const std::uint8_t* req,
                             std::size_t req_len,
                             std::uint64_t now_ms,
                             std::uint8_t* out_resp,
                             std::size_t& out_resp_len) noexcept;
    void handle_tester_present(const std::uint8_t* req,
                               std::size_t req_len,
                               std::uint8_t* out_resp,
                               std::size_t& out_resp_len) noexcept;
    void handle_security_access(const std::uint8_t* req,
                                std::size_t req_len,
                                std::uint64_t now_ms,
                                std::uint8_t* out_resp,
                                std::size_t resp_cap,
                                std::size_t& out_resp_len) noexcept;
    void handle_authentication(const std::uint8_t* req,
                               std::size_t req_len,
                               std::uint64_t now_ms,
                               std::uint8_t* out_resp,
                               std::size_t& out_resp_len) noexcept;
    void handle_routine_control(const std::uint8_t* req,
                                std::size_t req_len,
                                std::uint64_t now_ms,
                                std::uint8_t* out_resp,
                                std::size_t resp_cap,
                                std::size_t& out_resp_len) noexcept;
    void handle_routine_erase(std::uint64_t now_ms,
                              std::uint8_t* out_resp,
                              std::size_t& out_resp_len) noexcept;
    void handle_routine_verify(const std::uint8_t* req,
                               std::size_t req_len,
                               std::uint8_t* out_resp,
                               std::size_t& out_resp_len) noexcept;
    void handle_routine_commit(std::uint64_t now_ms,
                               std::uint8_t* out_resp,
                               std::size_t& out_resp_len) noexcept;
    void handle_request_download(const std::uint8_t* req,
                                 std::size_t req_len,
                                 std::uint8_t* out_resp,
                                 std::size_t resp_cap,
                                 std::size_t& out_resp_len) noexcept;
    void handle_transfer_data(const std::uint8_t* req,
                              std::size_t req_len,
                              std::uint8_t* out_resp,
                              std::size_t& out_resp_len) noexcept;
    void handle_transfer_exit(std::size_t req_len,
                              std::uint8_t* out_resp,
                              std::size_t& out_resp_len) noexcept;
    void handle_ecu_reset(const std::uint8_t* req,
                          std::size_t req_len,
                          std::uint64_t now_ms,
                          std::uint8_t* out_resp,
                          std::size_t& out_resp_len) noexcept;
    void service_udp_discovery() noexcept;
    [[nodiscard]] hal_status_t handle_tcp_frame(std::size_t rx_len) noexcept;
    [[nodiscard]] hal_status_t handle_doip_routing_act(std::size_t rx_len) noexcept;
    [[nodiscard]] hal_status_t handle_doip_diag_msg(std::size_t rx_len) noexcept;
    void send_generic_nack(std::uint8_t nack_code) noexcept;
    void send_response_pending(std::uint8_t sid) noexcept;

    EcuOtaAgentHal hal_{};
    EcuOtaAgentConfig config_{};
    embedded::core::SafetySupervisor supervisor_;
    AgentTelemetry telemetry_{};
    vf_ota_manifest_t active_manifest_{};
    vf_sha256_ctx_t sha_ctx_{};
    vf_flash_slot_info_t inactive_slot_{};
    std::uint8_t pending_seed_[VF_CRYPTO_SEED_BYTES]{};
    bool seed_pending_{false};
    bool initialized_{false};
    bool tcp_connected_{false};
    bool slot_committed_{false};
    bool reset_pending_{false};
    bool sha_active_{false};
    std::uint16_t active_diag_tester_addr_{0U};
    std::uint32_t erase_next_offset_{0U};
    std::uint32_t write_offset_{0U};
    std::uint8_t rx_buf_[VF_DOIP_MAX_PACKET_BYTES]{};
    std::uint8_t tx_buf_[VF_DOIP_MAX_PACKET_BYTES]{};
};

static_assert(sizeof(EcuOtaAgent) <= 4096U, "EcuOtaAgent exceeds 4096-byte static RAM budget");

}  // namespace vinfast::ota

#endif  // VINFAST_OTA_CORE_ECU_OTA_AGENT_HPP_
