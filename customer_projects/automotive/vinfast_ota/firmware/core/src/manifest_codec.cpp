/**
 * @file manifest_codec.cpp
 * @brief Fixed 120-byte big-endian CRC-protected OTA manifest codec.
 */

#include <cstring>

#include "core/safety_supervisor.hpp"
#include "vinfast_ota_core/uds_types.hpp"

namespace vinfast::ota {
namespace {

constexpr std::uint32_t kByteMask = 0xFFU;
constexpr std::size_t kOffsetMagic = 0U;
constexpr std::size_t kOffsetVersion = 4U;
constexpr std::size_t kOffsetTargetAddr = 6U;
constexpr std::size_t kOffsetImageSize = 8U;
constexpr std::size_t kOffsetSecVersion = 12U;
constexpr std::size_t kOffsetSigLen = 16U;
constexpr std::size_t kOffsetReserved = 18U;
constexpr std::size_t kOffsetSha256 = 20U;
constexpr std::size_t kOffsetSig = 52U;
constexpr std::size_t kOffsetCrc32 = 116U;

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

}  // namespace

hal_status_t serialize_manifest(const vf_ota_manifest_t& manifest,
                                std::uint8_t* out_buf,
                                std::size_t buf_cap) noexcept {
    if ((out_buf == nullptr) || (buf_cap < VF_OTA_MANIFEST_SERIALIZED_BYTES)) {
        return HAL_ERR_INVALID_ARG;
    }
    if (!vf_ota_manifest_is_well_formed(&manifest)) {
        return HAL_ERR_INVALID_ARG;
    }
    write_be32(&out_buf[kOffsetMagic], manifest.magic);
    write_be16(&out_buf[kOffsetVersion], manifest.manifest_version);
    write_be16(&out_buf[kOffsetTargetAddr], manifest.target_ecu_logical_addr);
    write_be32(&out_buf[kOffsetImageSize], manifest.image_size_bytes);
    write_be32(&out_buf[kOffsetSecVersion], manifest.security_version);
    write_be16(&out_buf[kOffsetSigLen], manifest.signature_len);
    write_be16(&out_buf[kOffsetReserved], manifest.reserved);
    std::memcpy(&out_buf[kOffsetSha256], &manifest.sha256[0], VF_CRYPTO_SHA256_BYTES);
    std::memcpy(&out_buf[kOffsetSig], &manifest.signature[0], VF_CRYPTO_SIG_MAX_BYTES);
    const std::uint32_t crc = embedded::core::compute_crc32(out_buf, kOffsetCrc32);
    write_be32(&out_buf[kOffsetCrc32], crc);
    return HAL_OK;
}

hal_status_t deserialize_manifest(const std::uint8_t* data,
                                  std::size_t data_len,
                                  vf_ota_manifest_t& out_manifest) noexcept {
    if ((data == nullptr) || (data_len != VF_OTA_MANIFEST_SERIALIZED_BYTES)) {
        return HAL_ERR_INVALID_ARG;
    }
    const std::uint32_t expected_crc = read_be32(&data[kOffsetCrc32]);
    const std::uint32_t actual_crc = embedded::core::compute_crc32(data, kOffsetCrc32);
    if (actual_crc != expected_crc) {
        return HAL_ERR_CRC;
    }

    vf_ota_manifest_t parsed{};
    parsed.magic = read_be32(&data[kOffsetMagic]);
    parsed.manifest_version = read_be16(&data[kOffsetVersion]);
    parsed.target_ecu_logical_addr = read_be16(&data[kOffsetTargetAddr]);
    parsed.image_size_bytes = read_be32(&data[kOffsetImageSize]);
    parsed.security_version = read_be32(&data[kOffsetSecVersion]);
    parsed.signature_len = read_be16(&data[kOffsetSigLen]);
    parsed.reserved = read_be16(&data[kOffsetReserved]);
    std::memcpy(&parsed.sha256[0], &data[kOffsetSha256], VF_CRYPTO_SHA256_BYTES);
    std::memcpy(&parsed.signature[0], &data[kOffsetSig], VF_CRYPTO_SIG_MAX_BYTES);
    parsed.header_crc32 = expected_crc;

    if (!vf_ota_manifest_is_well_formed(&parsed)) {
        return HAL_ERR_INVALID_ARG;
    }
    out_manifest = parsed;
    return HAL_OK;
}

}  // namespace vinfast::ota
