/**
 * @file contract_compile_check.cpp
 * @brief Strict C++17 (-fno-exceptions -fno-rtti) compile-only verification
 * for vinfast_ota HAL and core interface contracts.
 */

#include <type_traits>

#include "vinfast_ota_core/doip_codec.hpp"
#include "vinfast_ota_core/ecu_ota_agent.hpp"
#include "vinfast_ota_core/ota_master.hpp"
#include "vinfast_ota_core/uds_types.hpp"
#include "vinfast_ota_hal/vf_hal_campaign_source.h"
#include "vinfast_ota_hal/vf_hal_crypto.h"
#include "vinfast_ota_hal/vf_hal_doip_transport.h"
#include "vinfast_ota_hal/vf_hal_flash_bank.h"
#include "vinfast_ota_hal/vf_hal_vehicle_state.h"
#include "vinfast_ota_hal/vf_uds_config.h"

namespace {

using embedded::core::SupervisorState;
using vinfast::ota::AgentState;
using vinfast::ota::AgentTelemetry;
using vinfast::ota::DoipDiagnosticAck;
using vinfast::ota::DoipDiagnosticHeader;
using vinfast::ota::DoipHeader;
using vinfast::ota::DoipRoutingActivationRequest;
using vinfast::ota::DoipRoutingActivationResponse;
using vinfast::ota::DoipVehicleAnnouncement;
using vinfast::ota::EcuOtaAgent;
using vinfast::ota::EcuOtaAgentConfig;
using vinfast::ota::EcuOtaAgentHal;
using vinfast::ota::MasterState;
using vinfast::ota::MasterTelemetry;
using vinfast::ota::OtaAbortReason;
using vinfast::ota::OtaMaster;
using vinfast::ota::OtaMasterConfig;
using vinfast::ota::OtaMasterHal;
using vinfast::ota::UdsSession;

static_assert(sizeof(EcuOtaAgent) <= 4096U, "EcuOtaAgent must fit in 4096-byte static RAM budget");
static_assert(sizeof(OtaMaster) <= 4096U, "OtaMaster must fit in 4096-byte static RAM budget");

static_assert(!std::is_copy_constructible_v<EcuOtaAgent>, "EcuOtaAgent must be non-copyable");
static_assert(!std::is_move_constructible_v<EcuOtaAgent>, "EcuOtaAgent must be non-movable");
static_assert(std::is_default_constructible_v<EcuOtaAgent>,
              "EcuOtaAgent must be default-constructible");

static_assert(!std::is_copy_constructible_v<OtaMaster>, "OtaMaster must be non-copyable");
static_assert(!std::is_move_constructible_v<OtaMaster>, "OtaMaster must be non-movable");
static_assert(std::is_default_constructible_v<OtaMaster>,
              "OtaMaster must be default-constructible");

using AgentInitFn = hal_status_t (EcuOtaAgent::*)(const EcuOtaAgentHal&,
                                                  const EcuOtaAgentConfig&) noexcept;
using AgentConfirmFn = hal_status_t (EcuOtaAgent::*)() noexcept;
using AgentPollFn = hal_status_t (EcuOtaAgent::*)(std::uint32_t) noexcept;
using AgentHandleUdsFn = hal_status_t (EcuOtaAgent::*)(
    const std::uint8_t*, std::size_t, std::uint8_t*, std::size_t, std::size_t&) noexcept;
using AgentTickFn = hal_status_t (EcuOtaAgent::*)() noexcept;
using AgentStateFn = AgentState (EcuOtaAgent::*)() const noexcept;
using AgentSessionFn = UdsSession (EcuOtaAgent::*)() const noexcept;
using AgentTelemetryFn = AgentTelemetry (EcuOtaAgent::*)() const noexcept;
using AgentSupStateFn = SupervisorState (EcuOtaAgent::*)() const noexcept;

static_assert(std::is_same_v<decltype(&EcuOtaAgent::init), AgentInitFn>);
static_assert(std::is_same_v<decltype(&EcuOtaAgent::confirm_post_boot_health), AgentConfirmFn>);
static_assert(std::is_same_v<decltype(&EcuOtaAgent::poll_once), AgentPollFn>);
static_assert(std::is_same_v<decltype(&EcuOtaAgent::handle_uds_request), AgentHandleUdsFn>);
static_assert(std::is_same_v<decltype(&EcuOtaAgent::tick), AgentTickFn>);
static_assert(std::is_same_v<decltype(&EcuOtaAgent::state), AgentStateFn>);
static_assert(std::is_same_v<decltype(&EcuOtaAgent::session), AgentSessionFn>);
static_assert(std::is_same_v<decltype(&EcuOtaAgent::telemetry), AgentTelemetryFn>);
static_assert(std::is_same_v<decltype(&EcuOtaAgent::supervisor_state), AgentSupStateFn>);

using MasterInitFn = hal_status_t (OtaMaster::*)(const OtaMasterHal&,
                                                 const OtaMasterConfig&) noexcept;
using MasterStartFn = hal_status_t (OtaMaster::*)() noexcept;
using MasterStepFn = hal_status_t (OtaMaster::*)() noexcept;
using MasterAbortFn = hal_status_t (OtaMaster::*)(OtaAbortReason) noexcept;
using MasterStateFn = MasterState (OtaMaster::*)() const noexcept;
using MasterTelemetryFn = MasterTelemetry (OtaMaster::*)() const noexcept;
using MasterSupStateFn = SupervisorState (OtaMaster::*)() const noexcept;

static_assert(std::is_same_v<decltype(&OtaMaster::init), MasterInitFn>);
static_assert(std::is_same_v<decltype(&OtaMaster::start_campaign), MasterStartFn>);
static_assert(std::is_same_v<decltype(&OtaMaster::step), MasterStepFn>);
static_assert(std::is_same_v<decltype(&OtaMaster::abort), MasterAbortFn>);
static_assert(std::is_same_v<decltype(&OtaMaster::state), MasterStateFn>);
static_assert(std::is_same_v<decltype(&OtaMaster::telemetry), MasterTelemetryFn>);
static_assert(std::is_same_v<decltype(&OtaMaster::supervisor_state), MasterSupStateFn>);

using SerializeManifestFn = hal_status_t (*)(const vf_ota_manifest_t&,
                                             std::uint8_t*,
                                             std::size_t) noexcept;
using DeserializeManifestFn = hal_status_t (*)(const std::uint8_t*,
                                               std::size_t,
                                               vf_ota_manifest_t&) noexcept;
using EncodeHeaderFn = hal_status_t (*)(DoipHeader, std::uint8_t*, std::size_t) noexcept;
using DecodeHeaderFn = hal_status_t (*)(const std::uint8_t*, std::size_t, DoipHeader&) noexcept;
using EncodeDiagFn = hal_status_t (*)(DoipDiagnosticHeader,
                                      const std::uint8_t*,
                                      std::size_t,
                                      std::uint8_t*,
                                      std::size_t,
                                      std::size_t&) noexcept;
using DecodeDiagFn = hal_status_t (*)(const std::uint8_t*,
                                      std::size_t,
                                      DoipDiagnosticHeader&,
                                      const std::uint8_t*&,
                                      std::size_t&) noexcept;

static_assert(std::is_same_v<decltype(&vinfast::ota::serialize_manifest), SerializeManifestFn>);
static_assert(std::is_same_v<decltype(&vinfast::ota::deserialize_manifest), DeserializeManifestFn>);
static_assert(std::is_same_v<decltype(&vinfast::ota::encode_doip_header), EncodeHeaderFn>);
static_assert(std::is_same_v<decltype(&vinfast::ota::decode_doip_header), DecodeHeaderFn>);
static_assert(std::is_same_v<decltype(&vinfast::ota::encode_diag_msg), EncodeDiagFn>);
static_assert(std::is_same_v<decltype(&vinfast::ota::decode_diag_msg), DecodeDiagFn>);

}  // namespace

bool vinfast_ota_core_contract_cpp17_verify(const EcuOtaAgentHal& agent_hal,
                                            const OtaMasterHal& master_hal,
                                            const EcuOtaAgentConfig& agent_cfg,
                                            const OtaMasterConfig& master_cfg,
                                            const DoipVehicleAnnouncement& ann,
                                            const DoipRoutingActivationRequest& ra_req,
                                            const DoipRoutingActivationResponse& ra_resp,
                                            const DoipDiagnosticAck& diag_ack,
                                            const AgentTelemetry& a_tel,
                                            const MasterTelemetry& m_tel) noexcept;

bool vinfast_ota_core_contract_cpp17_verify(const EcuOtaAgentHal& agent_hal,
                                            const OtaMasterHal& master_hal,
                                            const EcuOtaAgentConfig& agent_cfg,
                                            const OtaMasterConfig& master_cfg,
                                            const DoipVehicleAnnouncement& ann,
                                            const DoipRoutingActivationRequest& ra_req,
                                            const DoipRoutingActivationResponse& ra_resp,
                                            const DoipDiagnosticAck& diag_ack,
                                            const AgentTelemetry& a_tel,
                                            const MasterTelemetry& m_tel) noexcept {
    return hal_clock_is_valid(agent_hal.clock) && hal_watchdog_is_valid(agent_hal.watchdog) &&
           hal_nvm_is_valid(agent_hal.nvm) &&
           vf_hal_doip_is_valid_server(agent_hal.doip_transport) &&
           vf_hal_flash_bank_is_valid(agent_hal.flash_bank) &&
           vf_hal_crypto_is_valid(agent_hal.crypto) &&
           vf_hal_vehicle_state_is_valid(agent_hal.vehicle_state) &&
           vf_hal_doip_is_valid_client(master_hal.doip_transport) &&
           vf_hal_campaign_source_is_valid(master_hal.campaign_source) &&
           (agent_cfg.max_block_length == VF_UDS_MAX_BLOCK_LENGTH) &&
           (master_cfg.p2_timeout_ms == VF_UDS_P2_SERVER_MAX_MS) && (ann.logical_address == 0U) &&
           (ra_req.source_address == 0U) && (ra_resp.response_code == 0U) &&
           (diag_ack.ack_code == 0U) && (a_tel.state == AgentState::kIdleDefault) &&
           (m_tel.state == MasterState::kIdle);
}
