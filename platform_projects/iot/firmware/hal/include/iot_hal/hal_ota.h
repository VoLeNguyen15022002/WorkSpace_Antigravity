/**
 * @file hal_ota.h
 * @brief Platform-agnostic C11/C17 ABI contract for dual-bank A/B OTA updates
 *        and monotonic anti-rollback confirmation.
 *
 * Zero vendor SDK or flash-controller register dependencies.
 */

#ifndef IOT_HAL_OTA_H_
#define IOT_HAL_OTA_H_

#include <stddef.h>
#include <stdint.h>

#ifndef __cplusplus
#include <stdbool.h>
#endif

#include "hal/hal_status.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Maximum supported firmware chunk length per write call in bytes. */
#define HAL_OTA_MAX_CHUNK_BYTES (4096U)

/** @brief Exact SHA-256 image digest length in bytes. */
#define HAL_OTA_SHA256_BYTES (32U)

/**
 * @brief Logical dual-bank OTA partition slot identifier.
 */
typedef enum hal_ota_slot_e { HAL_OTA_SLOT_A = 0, HAL_OTA_SLOT_B = 1 } hal_ota_slot_t;

/**
 * @brief Metadata envelope for verifying a candidate OTA image before activation.
 */
typedef struct hal_ota_image_meta_s {
    uint32_t image_size_bytes;
    uint32_t security_version;
    uint8_t sha256[HAL_OTA_SHA256_BYTES];
} hal_ota_image_meta_t;

/**
 * @brief Begins staging a new OTA image into the inactive target slot.
 * @param ctx Adapter-owned context pointer.
 * @param target_slot Inactive slot (must not overwrite active running slot).
 * @param meta Non-NULL image metadata (size, anti-rollback version, SHA-256).
 * @param timeout_ms Mandatory maximum erase/prepare timeout in ms (> 0).
 * @return HAL_OK on success or an explicit error code.
 */
typedef hal_status_t (*hal_ota_begin_fn)(void* ctx,
                                         hal_ota_slot_t target_slot,
                                         const hal_ota_image_meta_t* meta,
                                         uint32_t timeout_ms);

/**
 * @brief Writes a bounded image chunk at the specified offset.
 * @param ctx Adapter-owned context pointer.
 * @param offset Byte offset within the staged slot.
 * @param data Non-NULL source chunk buffer.
 * @param data_len Chunk size in bytes (1..HAL_OTA_MAX_CHUNK_BYTES).
 * @param timeout_ms Mandatory maximum write timeout in ms (> 0).
 * @return HAL_OK on success or an explicit error code.
 */
typedef hal_status_t (*hal_ota_write_chunk_fn)(
    void* ctx, uint32_t offset, const uint8_t* data, size_t data_len, uint32_t timeout_ms);

/**
 * @brief Verifies image signature, SHA-256, and anti-rollback version, then
 *        marks target slot pending-verify for next boot.
 * @param ctx Adapter-owned context pointer.
 * @param meta Non-NULL metadata used to validate the staged image.
 * @return HAL_OK on success, HAL_ERR_AUTH/HAL_ERR_CRC/HAL_ERR_ROLLBACK on fail.
 */
typedef hal_status_t (*hal_ota_verify_and_mark_pending_fn)(void* ctx,
                                                           const hal_ota_image_meta_t* meta);

/**
 * @brief Confirms the currently running image healthy to cancel auto-rollback.
 * @param ctx Adapter-owned context pointer.
 * @return HAL_OK on success or an explicit error code.
 */
typedef hal_status_t (*hal_ota_confirm_running_fn)(void* ctx);

/**
 * @brief Marks the currently running image invalid and triggers A/B rollback.
 * @param ctx Adapter-owned context pointer.
 * @return HAL_OK when rollback request is durably latched.
 */
typedef hal_status_t (*hal_ota_rollback_fn)(void* ctx);

/**
 * @brief Dual-bank A/B OTA HAL virtual table.
 */
typedef struct hal_ota_if_s {
    void* ctx;
    hal_ota_begin_fn begin;
    hal_ota_write_chunk_fn write_chunk;
    hal_ota_verify_and_mark_pending_fn verify_and_mark_pending;
    hal_ota_confirm_running_fn confirm_running;
    hal_ota_rollback_fn rollback;
} hal_ota_if_t;

/**
 * @brief Validates that an OTA HAL descriptor contains all required callbacks.
 * @param iface Interface descriptor pointer to check.
 * @return true when iface and all mandatory callbacks are non-NULL.
 */
static inline bool hal_ota_is_valid(const hal_ota_if_t* iface) {
    return (iface != NULL) && (iface->begin != NULL) && (iface->write_chunk != NULL) &&
           (iface->verify_and_mark_pending != NULL) && (iface->confirm_running != NULL) &&
           (iface->rollback != NULL);
}

/**
 * @brief Validates OTA image metadata contains non-zero size and version.
 * @param meta Metadata pointer to check.
 * @return true when metadata is non-NULL with non-zero size and security version.
 */
static inline bool hal_ota_meta_is_valid(const hal_ota_image_meta_t* meta) {
    return (meta != NULL) && (meta->image_size_bytes > 0U) && (meta->security_version > 0U);
}

#ifdef __cplusplus
}
#endif

#endif /* IOT_HAL_OTA_H_ */
