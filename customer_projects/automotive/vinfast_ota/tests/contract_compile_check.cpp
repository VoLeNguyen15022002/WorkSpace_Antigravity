/**
 * @file contract_compile_check.cpp
 * @brief Strict C++17 (-fno-exceptions -fno-rtti) compile-only verification
 * for vinfast_ota HAL, core, and ESP32-C3 adapter interface contracts.
 */

#include <type_traits>

#include "esp32c3_espidf/vf_doip_framing.h"
#include "esp32c3_espidf/vf_esp32c3_config.h"
#include "esp32c3_espidf/vf_esp32c3_hal.h"
#include "esp32c3_espidf/vf_http_range_helper.h"
#include "esp32c3_espidf/vf_vehicle_state_store.h"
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
static_assert(VF_ESP32C3_TASK_STACK_BYTES == 6144U, "vinfast_ota_task stack must be 6144 bytes");
static_assert(VF_ESP32C3_CONSOLE_STACK_BYTES == 4096U, "console REPL stack must be 4096 bytes");
static_assert(VF_HTTP_RANGE_HEADER_MAX_BYTES == 64U, "Range header buffer must be 64 bytes");
static_assert(VF_HTTP_URL_JOIN_MAX_BYTES == 160U, "Joined URL buffer must be 160 bytes");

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

using EspHalInitFn = hal_status_t (*)(const vf_esp32c3_runtime_config_t*,
                                      vf_esp32c3_hal_full_bundle_t*);
using EspHalDeinitFn = void (*)(vf_esp32c3_hal_full_bundle_t*);
using DoipRecvFrameFn =
    hal_status_t (*)(const vf_stream_io_t*, uint8_t*, size_t, size_t*, uint32_t);
using VstateReadFn = hal_status_t (*)(const vf_vehicle_state_store_t*,
                                      uint64_t,
                                      vf_vehicle_state_t*);
using HttpValidateFn = hal_status_t (*)(int, uint32_t, size_t, const char*, int64_t, size_t*);

static_assert(std::is_same_v<decltype(&vf_esp32c3_hal_init), EspHalInitFn>);
static_assert(std::is_same_v<decltype(&vf_esp32c3_hal_deinit), EspHalDeinitFn>);
static_assert(std::is_same_v<decltype(&vf_doip_stream_recv_frame), DoipRecvFrameFn>);
static_assert(std::is_same_v<decltype(&vf_vehicle_state_store_read), VstateReadFn>);
static_assert(std::is_same_v<decltype(&vf_http_validate_range_response), HttpValidateFn>);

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
                                            const MasterTelemetry& m_tel,
                                            const vf_esp32c3_runtime_config_t& esp_cfg,
                                            const vf_stream_io_t& stream_io,
                                            const vf_esp32c3_hal_full_bundle_t& full_bundle,
                                            vf_esp32c3_node_role_t role) noexcept;

bool vinfast_ota_core_contract_cpp17_verify(const EcuOtaAgentHal& agent_hal,
                                            const OtaMasterHal& master_hal,
                                            const EcuOtaAgentConfig& agent_cfg,
                                            const OtaMasterConfig& master_cfg,
                                            const DoipVehicleAnnouncement& ann,
                                            const DoipRoutingActivationRequest& ra_req,
                                            const DoipRoutingActivationResponse& ra_resp,
                                            const DoipDiagnosticAck& diag_ack,
                                            const AgentTelemetry& a_tel,
                                            const MasterTelemetry& m_tel,
                                            const vf_esp32c3_runtime_config_t& esp_cfg,
                                            const vf_stream_io_t& stream_io,
                                            const vf_esp32c3_hal_full_bundle_t& full_bundle,
                                            vf_esp32c3_node_role_t role) noexcept {
    return hal_clock_is_valid(agent_hal.clock) && hal_watchdog_is_valid(agent_hal.watchdog) &&
           hal_nvm_is_valid(agent_hal.nvm) &&
           vf_hal_doip_is_valid_server(agent_hal.doip_transport) &&
           vf_hal_flash_bank_is_valid(agent_hal.flash_bank) &&
           vf_hal_crypto_is_valid(agent_hal.crypto) &&
           vf_hal_vehicle_state_is_valid(agent_hal.vehicle_state) &&
           vf_hal_doip_is_valid_client(master_hal.doip_transport) &&
           vf_hal_campaign_source_is_valid(master_hal.campaign_source) &&
           (agent_cfg.max_block_length == VF_UDS_MAX_BLOCK_LENGTH) &&
           (agent_cfg.response_pending_interval_ms == 2000U) &&
           (master_cfg.p2_timeout_ms == VF_UDS_P2_SERVER_MAX_MS) && (ann.logical_address == 0U) &&
           (ra_req.source_address == 0U) && (ra_resp.response_code == 0U) &&
           (diag_ack.ack_code == 0U) && (a_tel.state == AgentState::kIdleDefault) &&
           (m_tel.state == MasterState::kIdle) && vf_esp32c3_runtime_config_is_valid(&esp_cfg) &&
           vf_stream_io_is_valid(&stream_io) &&
           vf_esp32c3_hal_full_bundle_is_valid(&full_bundle, role);
}
