/**
 * @file vf_hal_flash_bank.h
 * @brief Dual-bank A/B flash, atomic slot commit, and anti-rollback HAL contract.
 *
 * Automotive-scoped contract (strictly isolated from platform_projects/iot/).
 * Adapters MUST refuse erase or write operations targeting the active running
 * slot and MUST enforce sector-level bounded timeout_ms.
 */

#ifndef VINFAST_OTA_HAL_VF_HAL_FLASH_BANK_H_
#define VINFAST_OTA_HAL_VF_HAL_FLASH_BANK_H_

#include <stddef.h>
#include <stdint.h>

#ifndef __cplusplus
#include <stdbool.h>
#endif

#include "hal/hal_status.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Default SPI flash sector erase granularity in bytes (ESP32-C3). */
#define VF_FLASH_DEFAULT_SECTOR_BYTES (4096U)

/** @brief Maximum bounded flash write chunk in bytes per call. */
#define VF_FLASH_MAX_WRITE_CHUNK_BYTES (1024U)

/**
 * @brief Dual-bank A/B firmware slot identifiers (no factory/test slot).
 */
typedef enum vf_flash_slot_e { VF_FLASH_SLOT_A = 0U, VF_FLASH_SLOT_B = 1U } vf_flash_slot_t;

/**
 * @brief Geometry descriptor for one firmware flash bank.
 */
typedef struct vf_flash_slot_info_s {
    vf_flash_slot_t slot;
    uint32_t base_addr;
    uint32_t size_bytes;
    uint32_t sector_size_bytes;
} vf_flash_slot_info_t;

typedef hal_status_t (*vf_flash_get_active_slot_fn)(void* ctx, vf_flash_slot_t* out_slot);

typedef hal_status_t (*vf_flash_get_inactive_info_fn)(void* ctx, vf_flash_slot_info_t* out_info);

typedef hal_status_t (*vf_flash_erase_sector_fn)(void* ctx,
                                                 vf_flash_slot_t slot,
                                                 uint32_t offset,
                                                 uint32_t timeout_ms);

typedef hal_status_t (*vf_flash_write_chunk_fn)(void* ctx,
                                                vf_flash_slot_t slot,
                                                uint32_t offset,
                                                const uint8_t* data,
                                                size_t len,
                                                uint32_t timeout_ms);

typedef hal_status_t (*vf_flash_read_chunk_fn)(void* ctx,
                                               vf_flash_slot_t slot,
                                               uint32_t offset,
                                               uint8_t* out_buf,
                                               size_t len,
                                               uint32_t timeout_ms);

typedef hal_status_t (*vf_flash_set_pending_slot_fn)(void* ctx,
                                                     vf_flash_slot_t slot,
                                                     uint32_t image_size,
                                                     uint32_t security_version,
                                                     uint32_t timeout_ms);

typedef hal_status_t (*vf_flash_confirm_running_slot_fn)(void* ctx, uint32_t timeout_ms);

typedef hal_status_t (*vf_flash_request_rollback_fn)(void* ctx, uint32_t timeout_ms);

typedef hal_status_t (*vf_flash_get_min_sec_ver_fn)(void* ctx, uint32_t* out_min_version);

typedef hal_status_t (*vf_flash_commit_sec_ver_fn)(void* ctx,
                                                   uint32_t new_version,
                                                   uint32_t timeout_ms);

typedef hal_status_t (*vf_flash_trigger_reset_fn)(void* ctx);

/**
 * @brief Dual-bank flash & anti-rollback HAL virtual table.
 */
typedef struct vf_hal_flash_bank_if_s {
    void* ctx;
    vf_flash_get_active_slot_fn get_active_slot;
    vf_flash_get_inactive_info_fn get_inactive_slot_info;
    vf_flash_erase_sector_fn erase_sector;
    vf_flash_write_chunk_fn write_chunk;
    vf_flash_read_chunk_fn read_chunk;
    vf_flash_set_pending_slot_fn set_pending_slot;
    vf_flash_confirm_running_slot_fn confirm_running_slot;
    vf_flash_request_rollback_fn request_rollback;
    vf_flash_get_min_sec_ver_fn get_min_security_version;
    vf_flash_commit_sec_ver_fn commit_security_version;
    vf_flash_trigger_reset_fn trigger_reset;
} vf_hal_flash_bank_if_t;

/**
 * @brief Checks that a flash slot value is strictly SLOT_A or SLOT_B.
 */
static inline bool vf_flash_slot_is_valid(vf_flash_slot_t slot) {
    return (slot == VF_FLASH_SLOT_A) || (slot == VF_FLASH_SLOT_B);
}

/**
 * @brief Returns the opposite dual-bank slot identifier.
 */
static inline vf_flash_slot_t vf_flash_slot_other(vf_flash_slot_t slot) {
    return (slot == VF_FLASH_SLOT_A) ? VF_FLASH_SLOT_B : VF_FLASH_SLOT_A;
}

/**
 * @brief Validates that all mandatory dual-bank flash callbacks are non-NULL.
 */
static inline bool vf_hal_flash_bank_is_valid(const vf_hal_flash_bank_if_t* iface) {
    return (iface != NULL) && (iface->get_active_slot != NULL) &&
           (iface->get_inactive_slot_info != NULL) && (iface->erase_sector != NULL) &&
           (iface->write_chunk != NULL) && (iface->read_chunk != NULL) &&
           (iface->set_pending_slot != NULL) && (iface->confirm_running_slot != NULL) &&
           (iface->request_rollback != NULL) && (iface->get_min_security_version != NULL) &&
           (iface->commit_security_version != NULL) && (iface->trigger_reset != NULL);
}

#ifdef __cplusplus
}
#endif

#endif /* VINFAST_OTA_HAL_VF_HAL_FLASH_BANK_H_ */
