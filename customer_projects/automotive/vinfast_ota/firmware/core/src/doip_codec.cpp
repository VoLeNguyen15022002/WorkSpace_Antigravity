/**
 * @file doip_codec.cpp
 * @brief Deterministic zero-heap DoIP (ISO 13400-2:2019) frame codec.
 */

#include "vinfast_ota_core/doip_codec.hpp"

#include <cstring>

#include "vinfast_ota_hal/vf_hal_doip_transport.h"
#include "vinfast_ota_hal/vf_uds_config.h"

namespace vinfast::ota {
namespace {

constexpr std::uint32_t kByteMask = 0xFFU;
constexpr std::size_t kGenericNackPayloadBytes = 1U;
constexpr std::size_t kVehicleIdReqPayloadBytes = 0U;
constexpr std::size_t kVehicleAnnouncementPayloadBytes = 32U;
constexpr std::size_t kRoutingActReqPayloadBytes = 7U;
constexpr std::size_t kRoutingActRespPayloadBytes = 9U;
constexpr std::size_t kAliveCheckReqPayloadBytes = 0U;
constexpr std::size_t kAliveCheckRespPayloadBytes = 2U;
constexpr std::size_t kDiagAddrHeaderBytes = 4U;
constexpr std::size_t kDiagAckPayloadBytes = 5U;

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

std::uint32_t read_be32(const std::uint8_t* src) noexcept {
    const auto b0 = static_cast<std::uint32_t>(src[0]);
    const auto b1 = static_cast<std::uint32_t>(src[1]);
    const auto b2 = static_cast<std::uint32_t>(src[2]);
    const auto b3 = static_cast<std::uint32_t>(src[3]);
    return (b0 << 24U) | (b1 << 16U) | (b2 << 8U) | b3;
}

hal_status_t write_header_checked(std::uint16_t payload_type,
                                  std::uint32_t payload_len,
                                  std::uint8_t* out_buf,
                                  std::size_t buf_cap,
                                  std::size_t& out_len) noexcept {
    const std::size_t total = VF_DOIP_HEADER_BYTES + static_cast<std::size_t>(payload_len);
    if ((out_buf == nullptr) || (buf_cap < total) || (total > VF_DOIP_MAX_PACKET_BYTES)) {
        return HAL_ERR_INVALID_ARG;
    }
    const DoipHeader hdr{VF_DOIP_PROTOCOL_VERSION, VF_DOIP_PROTOCOL_VERSION_INV, payload_type,
                         payload_len};
    const hal_status_t st = encode_doip_header(hdr, out_buf, buf_cap);
    if (!hal_status_is_ok(st)) {
        return st;
    }
    out_len = total;
    return HAL_OK;
}

hal_status_t decode_expected_header(const std::uint8_t* data,
                                    std::size_t data_len,
                                    std::uint16_t expected_type,
                                    std::size_t expected_payload_len) noexcept {
    DoipHeader hdr{};
    const hal_status_t st = decode_doip_header(data, data_len, hdr);
    if (!hal_status_is_ok(st)) {
        return st;
    }
    if ((hdr.payload_type != expected_type) ||
        (static_cast<std::size_t>(hdr.payload_length) != expected_payload_len)) {
        return HAL_ERR_INVALID_ARG;
    }
    if (data_len < (VF_DOIP_HEADER_BYTES + expected_payload_len)) {
        return HAL_ERR_INVALID_ARG;
    }
    return HAL_OK;
}

}  // namespace

hal_status_t encode_doip_header(DoipHeader header,
                                std::uint8_t* out_buf,
                                std::size_t buf_cap) noexcept {
    if ((out_buf == nullptr) || (buf_cap < VF_DOIP_HEADER_BYTES)) {
        return HAL_ERR_INVALID_ARG;
    }
    if ((header.protocol_version != VF_DOIP_PROTOCOL_VERSION) ||
        (header.inverse_version != VF_DOIP_PROTOCOL_VERSION_INV)) {
        return HAL_ERR_INVALID_ARG;
    }
    out_buf[0] = header.protocol_version;
    out_buf[1] = header.inverse_version;
    write_be16(&out_buf[2], header.payload_type);
    write_be32(&out_buf[4], header.payload_length);
    return HAL_OK;
}

hal_status_t decode_doip_header(const std::uint8_t* data,
                                std::size_t data_len,
                                DoipHeader& out_header) noexcept {
    if ((data == nullptr) || (data_len < VF_DOIP_HEADER_BYTES)) {
        return HAL_ERR_INVALID_ARG;
    }
    const std::uint8_t version = data[0];
    const std::uint8_t inv = data[1];
    if ((version != VF_DOIP_PROTOCOL_VERSION) || (inv != VF_DOIP_PROTOCOL_VERSION_INV)) {
        return HAL_ERR_CRC;
    }
    const std::uint16_t ptype = read_be16(&data[2]);
    const std::uint32_t plen = read_be32(&data[4]);
    if (plen > (VF_DOIP_MAX_PACKET_BYTES - VF_DOIP_HEADER_BYTES)) {
        return HAL_ERR_INVALID_ARG;
    }
    out_header.protocol_version = version;
    out_header.inverse_version = inv;
    out_header.payload_type = ptype;
    out_header.payload_length = plen;
    return HAL_OK;
}

hal_status_t encode_generic_nack(std::uint8_t nack_code,
                                 std::uint8_t* out_buf,
                                 std::size_t buf_cap,
                                 std::size_t& out_len) noexcept {
    const hal_status_t st = write_header_checked(
        VF_DOIP_PT_GENERIC_HEADER_NACK, static_cast<std::uint32_t>(kGenericNackPayloadBytes),
        out_buf, buf_cap, out_len);
    if (!hal_status_is_ok(st)) {
        return st;
    }
    out_buf[VF_DOIP_HEADER_BYTES] = nack_code;
    return HAL_OK;
}

hal_status_t encode_vehicle_id_req(std::uint8_t* out_buf,
                                   std::size_t buf_cap,
                                   std::size_t& out_len) noexcept {
    return write_header_checked(VF_DOIP_PT_VEHICLE_ID_REQ,
                                static_cast<std::uint32_t>(kVehicleIdReqPayloadBytes), out_buf,
                                buf_cap, out_len);
}

hal_status_t encode_vehicle_announcement(const DoipVehicleAnnouncement& ann,
                                         std::uint8_t* out_buf,
                                         std::size_t buf_cap,
                                         std::size_t& out_len) noexcept {
    const hal_status_t st = write_header_checked(
        VF_DOIP_PT_VEHICLE_ANNOUNCEMENT,
        static_cast<std::uint32_t>(kVehicleAnnouncementPayloadBytes), out_buf, buf_cap, out_len);
    if (!hal_status_is_ok(st)) {
        return st;
    }
    std::uint8_t* p = &out_buf[VF_DOIP_HEADER_BYTES];
    std::memcpy(&p[0], &ann.vin[0], kDoipVinBytes);
    write_be16(&p[17], ann.logical_address);
    std::memcpy(&p[19], &ann.eid[0], kDoipEidBytes);
    std::memcpy(&p[25], &ann.gid[0], kDoipGidBytes);
    p[31] = ann.further_action_required;
    return HAL_OK;
}

hal_status_t decode_vehicle_announcement(const std::uint8_t* data,
                                         std::size_t data_len,
                                         DoipVehicleAnnouncement& out_ann) noexcept {
    const hal_status_t st = decode_expected_header(data, data_len, VF_DOIP_PT_VEHICLE_ANNOUNCEMENT,
                                                   kVehicleAnnouncementPayloadBytes);
    if (!hal_status_is_ok(st)) {
        return st;
    }
    const std::uint8_t* p = &data[VF_DOIP_HEADER_BYTES];
    std::memcpy(&out_ann.vin[0], &p[0], kDoipVinBytes);
    out_ann.logical_address = read_be16(&p[17]);
    std::memcpy(&out_ann.eid[0], &p[19], kDoipEidBytes);
    std::memcpy(&out_ann.gid[0], &p[25], kDoipGidBytes);
    out_ann.further_action_required = p[31];
    return HAL_OK;
}

hal_status_t encode_routing_act_req(const DoipRoutingActivationRequest& req,
                                    std::uint8_t* out_buf,
                                    std::size_t buf_cap,
                                    std::size_t& out_len) noexcept {
    const hal_status_t st = write_header_checked(
        VF_DOIP_PT_ROUTING_ACT_REQ, static_cast<std::uint32_t>(kRoutingActReqPayloadBytes), out_buf,
        buf_cap, out_len);
    if (!hal_status_is_ok(st)) {
        return st;
    }
    std::uint8_t* p = &out_buf[VF_DOIP_HEADER_BYTES];
    write_be16(&p[0], req.source_address);
    p[2] = req.activation_type;
    write_be32(&p[3], req.reserved);
    return HAL_OK;
}

hal_status_t decode_routing_act_req(const std::uint8_t* data,
                                    std::size_t data_len,
                                    DoipRoutingActivationRequest& out_req) noexcept {
    const hal_status_t st = decode_expected_header(data, data_len, VF_DOIP_PT_ROUTING_ACT_REQ,
                                                   kRoutingActReqPayloadBytes);
    if (!hal_status_is_ok(st)) {
        return st;
    }
    const std::uint8_t* p = &data[VF_DOIP_HEADER_BYTES];
    out_req.source_address = read_be16(&p[0]);
    out_req.activation_type = p[2];
    out_req.reserved = read_be32(&p[3]);
    return HAL_OK;
}

hal_status_t encode_routing_act_resp(const DoipRoutingActivationResponse& resp,
                                     std::uint8_t* out_buf,
                                     std::size_t buf_cap,
                                     std::size_t& out_len) noexcept {
    const hal_status_t st = write_header_checked(
        VF_DOIP_PT_ROUTING_ACT_RESP, static_cast<std::uint32_t>(kRoutingActRespPayloadBytes),
        out_buf, buf_cap, out_len);
    if (!hal_status_is_ok(st)) {
        return st;
    }
    std::uint8_t* p = &out_buf[VF_DOIP_HEADER_BYTES];
    write_be16(&p[0], resp.tester_logical_address);
    write_be16(&p[2], resp.entity_logical_address);
    p[4] = resp.response_code;
    write_be32(&p[5], resp.reserved);
    return HAL_OK;
}

hal_status_t decode_routing_act_resp(const std::uint8_t* data,
                                     std::size_t data_len,
                                     DoipRoutingActivationResponse& out_resp) noexcept {
    const hal_status_t st = decode_expected_header(data, data_len, VF_DOIP_PT_ROUTING_ACT_RESP,
                                                   kRoutingActRespPayloadBytes);
    if (!hal_status_is_ok(st)) {
        return st;
    }
    const std::uint8_t* p = &data[VF_DOIP_HEADER_BYTES];
    out_resp.tester_logical_address = read_be16(&p[0]);
    out_resp.entity_logical_address = read_be16(&p[2]);
    out_resp.response_code = p[4];
    out_resp.reserved = read_be32(&p[5]);
    return HAL_OK;
}

hal_status_t encode_alive_check_req(std::uint8_t* out_buf,
                                    std::size_t buf_cap,
                                    std::size_t& out_len) noexcept {
    return write_header_checked(VF_DOIP_PT_ALIVE_CHECK_REQ,
                                static_cast<std::uint32_t>(kAliveCheckReqPayloadBytes), out_buf,
                                buf_cap, out_len);
}

hal_status_t encode_alive_check_resp(std::uint16_t source_addr,
                                     std::uint8_t* out_buf,
                                     std::size_t buf_cap,
                                     std::size_t& out_len) noexcept {
    const hal_status_t st = write_header_checked(
        VF_DOIP_PT_ALIVE_CHECK_RESP, static_cast<std::uint32_t>(kAliveCheckRespPayloadBytes),
        out_buf, buf_cap, out_len);
    if (!hal_status_is_ok(st)) {
        return st;
    }
    write_be16(&out_buf[VF_DOIP_HEADER_BYTES], source_addr);
    return HAL_OK;
}

hal_status_t encode_diag_msg(DoipDiagnosticHeader addr_hdr,
                             const std::uint8_t* uds_payload,
                             std::size_t uds_len,
                             std::uint8_t* out_buf,
                             std::size_t buf_cap,
                             std::size_t& out_len) noexcept {
    if ((uds_payload == nullptr) || (uds_len == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    const std::size_t payload_len = kDiagAddrHeaderBytes + uds_len;
    if (payload_len > (VF_DOIP_MAX_PACKET_BYTES - VF_DOIP_HEADER_BYTES)) {
        return HAL_ERR_INVALID_ARG;
    }
    const hal_status_t st = write_header_checked(
        VF_DOIP_PT_DIAG_MSG, static_cast<std::uint32_t>(payload_len), out_buf, buf_cap, out_len);
    if (!hal_status_is_ok(st)) {
        return st;
    }
    std::uint8_t* p = &out_buf[VF_DOIP_HEADER_BYTES];
    write_be16(&p[0], addr_hdr.source_addr);
    write_be16(&p[2], addr_hdr.target_addr);
    std::memcpy(&p[kDiagAddrHeaderBytes], uds_payload, uds_len);
    return HAL_OK;
}

hal_status_t decode_diag_msg(const std::uint8_t* data,
                             std::size_t data_len,
                             DoipDiagnosticHeader& out_addr_hdr,
                             const std::uint8_t*& out_uds_payload,
                             std::size_t& out_uds_len) noexcept {
    DoipHeader hdr{};
    const hal_status_t st = decode_doip_header(data, data_len, hdr);
    if (!hal_status_is_ok(st)) {
        return st;
    }
    if ((hdr.payload_type != VF_DOIP_PT_DIAG_MSG) || (hdr.payload_length <= kDiagAddrHeaderBytes)) {
        return HAL_ERR_INVALID_ARG;
    }
    const std::size_t total = VF_DOIP_HEADER_BYTES + static_cast<std::size_t>(hdr.payload_length);
    if (data_len < total) {
        return HAL_ERR_INVALID_ARG;
    }
    const std::uint8_t* p = &data[VF_DOIP_HEADER_BYTES];
    out_addr_hdr.source_addr = read_be16(&p[0]);
    out_addr_hdr.target_addr = read_be16(&p[2]);
    out_uds_payload = &p[kDiagAddrHeaderBytes];
    out_uds_len = static_cast<std::size_t>(hdr.payload_length) - kDiagAddrHeaderBytes;
    return HAL_OK;
}

hal_status_t encode_diag_ack(bool positive,
                             DoipDiagnosticAck ack,
                             std::uint8_t* out_buf,
                             std::size_t buf_cap,
                             std::size_t& out_len) noexcept {
    const std::uint16_t ptype =
        positive ? VF_DOIP_PT_DIAG_MSG_POS_ACK : VF_DOIP_PT_DIAG_MSG_NEG_ACK;
    const hal_status_t st = write_header_checked(
        ptype, static_cast<std::uint32_t>(kDiagAckPayloadBytes), out_buf, buf_cap, out_len);
    if (!hal_status_is_ok(st)) {
        return st;
    }
    std::uint8_t* p = &out_buf[VF_DOIP_HEADER_BYTES];
    write_be16(&p[0], ack.source_addr);
    write_be16(&p[2], ack.target_addr);
    p[4] = ack.ack_code;
    return HAL_OK;
}

hal_status_t decode_diag_ack(const std::uint8_t* data,
                             std::size_t data_len,
                             bool& out_positive,
                             DoipDiagnosticAck& out_ack) noexcept {
    DoipHeader hdr{};
    const hal_status_t st = decode_doip_header(data, data_len, hdr);
    if (!hal_status_is_ok(st)) {
        return st;
    }
    if ((hdr.payload_type != VF_DOIP_PT_DIAG_MSG_POS_ACK) &&
        (hdr.payload_type != VF_DOIP_PT_DIAG_MSG_NEG_ACK)) {
        return HAL_ERR_INVALID_ARG;
    }
    if ((static_cast<std::size_t>(hdr.payload_length) != kDiagAckPayloadBytes) ||
        (data_len < (VF_DOIP_HEADER_BYTES + kDiagAckPayloadBytes))) {
        return HAL_ERR_INVALID_ARG;
    }
    const std::uint8_t* p = &data[VF_DOIP_HEADER_BYTES];
    out_positive = (hdr.payload_type == VF_DOIP_PT_DIAG_MSG_POS_ACK);
    out_ack.source_addr = read_be16(&p[0]);
    out_ack.target_addr = read_be16(&p[2]);
    out_ack.ack_code = p[4];
    return HAL_OK;
}

}  // namespace vinfast::ota
