/**
 * @file vf_hal_campaign_source.h
 * @brief Bounded chunk-pull OTA campaign source HAL contract for OtaMaster.
 *
 * Enables streaming firmware in <= 1024-byte blocks so a 4 MiB ESP32-C3
 * OtaMaster never requires a third full-size flash staging partition.
 */

#ifndef VINFAST_OTA_HAL_VF_HAL_CAMPAIGN_SOURCE_H_
#define VINFAST_OTA_HAL_VF_HAL_CAMPAIGN_SOURCE_H_

#include <stddef.h>
#include <stdint.h>

#ifndef __cplusplus
#include <stdbool.h>
#endif

#include "hal/hal_status.h"
#include "vinfast_ota_hal/vf_hal_crypto.h"
#include "vinfast_ota_hal/vf_uds_config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief ASCII magic "VFO1" prefixing serialized OTA manifests. */
#define VF_OTA_MANIFEST_MAGIC (0x56464F31U)

/** @brief OTA manifest binary schema version. */
#define VF_OTA_MANIFEST_VERSION (1U)

/**
 * @brief Exact serialized byte length of vf_ota_manifest_t envelope:
 * magic(4) + manifest_version(2) + target_ecu_logical_addr(2) +
 * image_size_bytes(4) + security_version(4) + signature_len(2) + reserved(2) +
 * sha256(32) + signature(64) + header_crc32(4) = 120 bytes.
 */
#define VF_OTA_MANIFEST_SERIALIZED_BYTES (120U)

/** @brief Maximum chunk size pulled per read_chunk() call. */
#define VF_CAMPAIGN_MAX_CHUNK_BYTES (1024U)

/**
 * @brief Signed OTA manifest describing a target ECU firmware package.
 */
typedef struct vf_ota_manifest_s {
    uint32_t magic;
    uint16_t manifest_version;
    uint16_t target_ecu_logical_addr;
    uint32_t image_size_bytes;
    uint32_t security_version;
    uint16_t signature_len;
    uint16_t reserved;
    uint8_t sha256[VF_CRYPTO_SHA256_BYTES];
    uint8_t signature[VF_CRYPTO_SIG_MAX_BYTES];
    uint32_t header_crc32;
} vf_ota_manifest_t;

typedef hal_status_t (*vf_campaign_get_manifest_fn)(void* ctx,
                                                    vf_ota_manifest_t* out_manifest,
                                                    uint32_t timeout_ms);

typedef hal_status_t (*vf_campaign_read_chunk_fn)(void* ctx,
                                                  uint32_t offset,
                                                  uint8_t* out_buf,
                                                  size_t req_len,
                                                  size_t* out_len,
                                                  uint32_t timeout_ms);

/**
 * @brief Streaming OTA campaign source HAL virtual table.
 */
typedef struct vf_hal_campaign_source_if_s {
    void* ctx;
    vf_campaign_get_manifest_fn get_manifest;
    vf_campaign_read_chunk_fn read_chunk;
} vf_hal_campaign_source_if_t;

/**
 * @brief Validates that a campaign source HAL descriptor has required callbacks.
 */
static inline bool vf_hal_campaign_source_is_valid(const vf_hal_campaign_source_if_t* iface) {
    return (iface != NULL) && (iface->get_manifest != NULL) && (iface->read_chunk != NULL);
}

/**
 * @brief Checks structural validity of manifest metadata bounds (prior to crypto).
 */
static inline bool vf_ota_manifest_is_well_formed(const vf_ota_manifest_t* manifest) {
    if (manifest == NULL) {
        return false;
    }
    const bool addr_ok = (manifest->target_ecu_logical_addr >= VF_DOIP_ECU_ADDR_MIN) &&
                         (manifest->target_ecu_logical_addr <= VF_DOIP_ECU_ADDR_MAX);
    const bool sig_ok =
        (manifest->signature_len > 0U) && (manifest->signature_len <= VF_CRYPTO_SIG_MAX_BYTES);
    return (manifest->magic == VF_OTA_MANIFEST_MAGIC) &&
           (manifest->manifest_version == VF_OTA_MANIFEST_VERSION) && addr_ok &&
           (manifest->image_size_bytes > 0U) && sig_ok;
}

#ifdef __cplusplus
}
#endif

#endif /* VINFAST_OTA_HAL_VF_HAL_CAMPAIGN_SOURCE_H_ */
