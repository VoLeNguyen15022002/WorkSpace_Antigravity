/**
 * @file doip_codec.hpp
 * @brief Deterministic zero-heap DoIP (ISO 13400-2:2019) frame codec interfaces.
 *
 * Declarations only (Phase 2 Contract-First). Implementations belong to Phase 3.
 */

#ifndef VINFAST_OTA_CORE_DOIP_CODEC_HPP_
#define VINFAST_OTA_CORE_DOIP_CODEC_HPP_

#include <cstddef>
#include <cstdint>

#include "hal/hal_status.h"

namespace vinfast::ota {

/** @brief Fixed VIN length per ISO 13400-2 vehicle announcement. */
inline constexpr std::size_t kDoipVinBytes = 17U;

/** @brief Fixed Entity Identifier (EID) length in bytes. */
inline constexpr std::size_t kDoipEidBytes = 6U;

/** @brief Fixed Group Identifier (GID) length in bytes. */
inline constexpr std::size_t kDoipGidBytes = 6U;

/**
 * @brief Parsed 8-byte generic DoIP header (big-endian on wire).
 */
struct DoipHeader {
    std::uint8_t protocol_version{0U};
    std::uint8_t inverse_version{0U};
    std::uint16_t payload_type{0U};
    std::uint32_t payload_length{0U};
};

/**
 * @brief DoIP vehicle announcement / identification response (0x0004).
 */
struct DoipVehicleAnnouncement {
    std::uint8_t vin[kDoipVinBytes]{};
    std::uint16_t logical_address{0U};
    std::uint8_t eid[kDoipEidBytes]{};
    std::uint8_t gid[kDoipGidBytes]{};
    std::uint8_t further_action_required{0U};
};

/**
 * @brief DoIP routing activation request payload (0x0005).
 */
struct DoipRoutingActivationRequest {
    std::uint16_t source_address{0U};
    std::uint8_t activation_type{0U};
    std::uint32_t reserved{0U};
};

/**
 * @brief DoIP routing activation response payload (0x0006).
 */
struct DoipRoutingActivationResponse {
    std::uint16_t tester_logical_address{0U};
    std::uint16_t entity_logical_address{0U};
    std::uint8_t response_code{0U};
    std::uint32_t reserved{0U};
};

/**
 * @brief DoIP diagnostic message addressing header (0x8001).
 */
struct DoipDiagnosticHeader {
    std::uint16_t source_addr{0U};
    std::uint16_t target_addr{0U};
};

/**
 * @brief DoIP diagnostic message positive/negative ACK (0x8002 / 0x8003).
 */
struct DoipDiagnosticAck {
    std::uint16_t source_addr{0U};
    std::uint16_t target_addr{0U};
    std::uint8_t ack_code{0U};
};

[[nodiscard]] hal_status_t encode_doip_header(DoipHeader header,
                                              std::uint8_t* out_buf,
                                              std::size_t buf_cap) noexcept;

[[nodiscard]] hal_status_t decode_doip_header(const std::uint8_t* data,
                                              std::size_t data_len,
                                              DoipHeader& out_header) noexcept;

[[nodiscard]] hal_status_t encode_generic_nack(std::uint8_t nack_code,
                                               std::uint8_t* out_buf,
                                               std::size_t buf_cap,
                                               std::size_t& out_len) noexcept;

[[nodiscard]] hal_status_t encode_vehicle_id_req(std::uint8_t* out_buf,
                                                 std::size_t buf_cap,
                                                 std::size_t& out_len) noexcept;

[[nodiscard]] hal_status_t encode_vehicle_announcement(const DoipVehicleAnnouncement& ann,
                                                       std::uint8_t* out_buf,
                                                       std::size_t buf_cap,
                                                       std::size_t& out_len) noexcept;

[[nodiscard]] hal_status_t decode_vehicle_announcement(const std::uint8_t* data,
                                                       std::size_t data_len,
                                                       DoipVehicleAnnouncement& out_ann) noexcept;

[[nodiscard]] hal_status_t encode_routing_act_req(const DoipRoutingActivationRequest& req,
                                                  std::uint8_t* out_buf,
                                                  std::size_t buf_cap,
                                                  std::size_t& out_len) noexcept;

[[nodiscard]] hal_status_t decode_routing_act_req(const std::uint8_t* data,
                                                  std::size_t data_len,
                                                  DoipRoutingActivationRequest& out_req) noexcept;

[[nodiscard]] hal_status_t encode_routing_act_resp(const DoipRoutingActivationResponse& resp,
                                                   std::uint8_t* out_buf,
                                                   std::size_t buf_cap,
                                                   std::size_t& out_len) noexcept;

[[nodiscard]] hal_status_t decode_routing_act_resp(
    const std::uint8_t* data,
    std::size_t data_len,
    DoipRoutingActivationResponse& out_resp) noexcept;

[[nodiscard]] hal_status_t encode_alive_check_req(std::uint8_t* out_buf,
                                                  std::size_t buf_cap,
                                                  std::size_t& out_len) noexcept;

[[nodiscard]] hal_status_t encode_alive_check_resp(std::uint16_t source_addr,
                                                   std::uint8_t* out_buf,
                                                   std::size_t buf_cap,
                                                   std::size_t& out_len) noexcept;

[[nodiscard]] hal_status_t encode_diag_msg(DoipDiagnosticHeader addr_hdr,
                                           const std::uint8_t* uds_payload,
                                           std::size_t uds_len,
                                           std::uint8_t* out_buf,
                                           std::size_t buf_cap,
                                           std::size_t& out_len) noexcept;

[[nodiscard]] hal_status_t decode_diag_msg(const std::uint8_t* data,
                                           std::size_t data_len,
                                           DoipDiagnosticHeader& out_addr_hdr,
                                           const std::uint8_t*& out_uds_payload,
                                           std::size_t& out_uds_len) noexcept;

[[nodiscard]] hal_status_t encode_diag_ack(bool positive,
                                           DoipDiagnosticAck ack,
                                           std::uint8_t* out_buf,
                                           std::size_t buf_cap,
                                           std::size_t& out_len) noexcept;

[[nodiscard]] hal_status_t decode_diag_ack(const std::uint8_t* data,
                                           std::size_t data_len,
                                           bool& out_positive,
                                           DoipDiagnosticAck& out_ack) noexcept;

}  // namespace vinfast::ota

#endif  // VINFAST_OTA_CORE_DOIP_CODEC_HPP_
