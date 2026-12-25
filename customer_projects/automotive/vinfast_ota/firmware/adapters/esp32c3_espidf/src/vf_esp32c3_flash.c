/**
 * @file vf_esp32c3_flash.c
 * @brief ESP-IDF v5.4.5 dual-bank A/B flash and anti-rollback adapter (REQ-102, REQ-103).
 */

#ifdef ESP_PLATFORM

#include "esp32c3_espidf/vf_esp32c3_config.h"
#include "esp_efuse.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "vf_esp32c3_internal.h"
#include "vinfast_ota_hal/vf_hal_flash_bank.h"

typedef struct vf_flash_ctx_s {
    bool allow_efuse_burn;
} vf_flash_ctx_t;

static vf_flash_ctx_t s_flash_ctx = {false};

static bool partition_to_slot(const esp_partition_t* part, vf_flash_slot_t* out_slot) {
    if ((part == NULL) || (out_slot == NULL)) {
        return false;
    }
    if (part->subtype == ESP_PARTITION_SUBTYPE_APP_OTA_0) {
        *out_slot = VF_FLASH_SLOT_A;
        return true;
    }
    if (part->subtype == ESP_PARTITION_SUBTYPE_APP_OTA_1) {
        *out_slot = VF_FLASH_SLOT_B;
        return true;
    }
    return false;
}

static const esp_partition_t* find_slot_partition(vf_flash_slot_t slot) {
    const esp_partition_subtype_t subtype = (slot == VF_FLASH_SLOT_A)
                                                ? ESP_PARTITION_SUBTYPE_APP_OTA_0
                                                : ESP_PARTITION_SUBTYPE_APP_OTA_1;
    return esp_partition_find_first(ESP_PARTITION_TYPE_APP, subtype, NULL);
}

static uint32_t choose_erase_granularity(const esp_partition_t* part) {
    if (((part->address % VF_ESP32C3_ERASE_BLOCK_PREFERRED_BYTES) == 0U) &&
        ((part->size % VF_ESP32C3_ERASE_BLOCK_PREFERRED_BYTES) == 0U)) {
        return VF_ESP32C3_ERASE_BLOCK_PREFERRED_BYTES;
    }
    return VF_FLASH_DEFAULT_SECTOR_BYTES;
}

static hal_status_t flash_get_active_slot(void* ctx, vf_flash_slot_t* out_slot) {
    (void)ctx;
    if (out_slot == NULL) {
        return HAL_ERR_INVALID_ARG;
    }
    return partition_to_slot(esp_ota_get_running_partition(), out_slot) ? HAL_OK
                                                                        : HAL_ERR_NOT_READY;
}

static hal_status_t flash_get_inactive_info(void* ctx, vf_flash_slot_info_t* out_info) {
    (void)ctx;
    if (out_info == NULL) {
        return HAL_ERR_INVALID_ARG;
    }
    const esp_partition_t* next = esp_ota_get_next_update_partition(NULL);
    vf_flash_slot_t slot = VF_FLASH_SLOT_A;
    if (!partition_to_slot(next, &slot)) {
        return HAL_ERR_NOT_READY;
    }
    out_info->slot = slot;
    out_info->base_addr = next->address;
    out_info->size_bytes = next->size;
    out_info->sector_size_bytes = choose_erase_granularity(next);
    return HAL_OK;
}

static hal_status_t flash_erase_sector(void* ctx,
                                       vf_flash_slot_t slot,
                                       uint32_t offset,
                                       uint32_t timeout_ms) {
    (void)ctx;
    if (!vf_flash_slot_is_valid(slot) || (timeout_ms == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    vf_flash_slot_t active = VF_FLASH_SLOT_A;
    if (!partition_to_slot(esp_ota_get_running_partition(), &active) || (slot == active)) {
        return HAL_ERR_INVALID_ARG;
    }
    const esp_partition_t* part = find_slot_partition(slot);
    if (part == NULL) {
        return HAL_ERR_NOT_READY;
    }
    const uint32_t erase_len = choose_erase_granularity(part);
    if (((offset % erase_len) != 0U) || (offset >= part->size) ||
        ((part->size - offset) < erase_len)) {
        return HAL_ERR_INVALID_ARG;
    }
    const esp_err_t err = esp_partition_erase_range(part, offset, erase_len);
    vTaskDelay(1); /* Yield to IDLE0 TWDT and Wi-Fi/lwIP tasks. */
    return (err == ESP_OK) ? HAL_OK : HAL_ERR_IO;
}

static hal_status_t flash_write_chunk(void* ctx,
                                      vf_flash_slot_t slot,
                                      uint32_t offset,
                                      const uint8_t* data,
                                      size_t len,
                                      uint32_t timeout_ms) {
    (void)ctx;
    if (!vf_flash_slot_is_valid(slot) || (data == NULL) || (len == 0U) ||
        (len > VF_FLASH_MAX_WRITE_CHUNK_BYTES) || (timeout_ms == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    vf_flash_slot_t active = VF_FLASH_SLOT_A;
    if (!partition_to_slot(esp_ota_get_running_partition(), &active) || (slot == active)) {
        return HAL_ERR_INVALID_ARG;
    }
    const esp_partition_t* part = find_slot_partition(slot);
    if ((part == NULL) || (offset >= part->size) || (len > (part->size - offset))) {
        return HAL_ERR_INVALID_ARG;
    }
    const esp_err_t err = esp_partition_write(part, offset, data, len);
    return (err == ESP_OK) ? HAL_OK : HAL_ERR_IO;
}

static hal_status_t flash_read_chunk(void* ctx,
                                     vf_flash_slot_t slot,
                                     uint32_t offset,
                                     uint8_t* out_buf,
                                     size_t len,
                                     uint32_t timeout_ms) {
    (void)ctx;
    if (!vf_flash_slot_is_valid(slot) || (out_buf == NULL) || (len == 0U) || (timeout_ms == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    const esp_partition_t* part = find_slot_partition(slot);
    if ((part == NULL) || (offset >= part->size) || (len > (part->size - offset))) {
        return HAL_ERR_INVALID_ARG;
    }
    const esp_err_t err = esp_partition_read(part, offset, out_buf, len);
    return (err == ESP_OK) ? HAL_OK : HAL_ERR_IO;
}

static hal_status_t flash_set_pending_slot(void* ctx,
                                           vf_flash_slot_t slot,
                                           uint32_t image_size,
                                           uint32_t security_version,
                                           uint32_t timeout_ms) {
    (void)ctx;
    (void)security_version;
    if (!vf_flash_slot_is_valid(slot) || (image_size == 0U) || (timeout_ms == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    vf_flash_slot_t active = VF_FLASH_SLOT_A;
    if (!partition_to_slot(esp_ota_get_running_partition(), &active) || (slot == active)) {
        return HAL_ERR_INVALID_ARG;
    }
    const esp_partition_t* part = find_slot_partition(slot);
    if ((part == NULL) || (image_size > part->size)) {
        return HAL_ERR_INVALID_ARG;
    }
    return (esp_ota_set_boot_partition(part) == ESP_OK) ? HAL_OK : HAL_ERR_IO;
}

static hal_status_t flash_confirm_running_slot(void* ctx, uint32_t timeout_ms) {
    (void)ctx;
    if (timeout_ms == 0U) {
        return HAL_ERR_INVALID_ARG;
    }
    const esp_partition_t* running = esp_ota_get_running_partition();
    if (running == NULL) {
        return HAL_ERR_NOT_READY;
    }
    esp_ota_img_states_t state = ESP_OTA_IMG_UNDEFINED;
    const esp_err_t st_err = esp_ota_get_state_partition(running, &state);
    if (st_err == ESP_ERR_NOT_FOUND) {
        /* Fresh-flash otadata is blank (no factory partition): seed running ota_0 as VALID so
         * the first ota_0 -> ota_1 OTA preserves a rollback target in otadata[0]. */
        if (esp_ota_set_boot_partition(running) != ESP_OK) {
            return HAL_ERR_IO;
        }
        return (esp_ota_mark_app_valid_cancel_rollback() == ESP_OK) ? HAL_OK : HAL_ERR_IO;
    }
    if ((st_err == ESP_OK) && (state == ESP_OTA_IMG_PENDING_VERIFY)) {
        return (esp_ota_mark_app_valid_cancel_rollback() == ESP_OK) ? HAL_OK : HAL_ERR_IO;
    }
    return (st_err == ESP_OK) ? HAL_OK : HAL_ERR_IO;
}

static hal_status_t flash_request_rollback(void* ctx, uint32_t timeout_ms) {
    (void)ctx;
    if (timeout_ms == 0U) {
        return HAL_ERR_INVALID_ARG;
    }
    return (esp_ota_mark_app_invalid_rollback_and_reboot() == ESP_OK) ? HAL_OK : HAL_ERR_ROLLBACK;
}

static hal_status_t flash_get_min_sec_ver(void* ctx, uint32_t* out_min_version) {
    (void)ctx;
    if (out_min_version == NULL) {
        return HAL_ERR_INVALID_ARG;
    }
    *out_min_version = esp_efuse_read_secure_version();
    return HAL_OK;
}

static hal_status_t flash_commit_sec_ver(void* ctx, uint32_t new_version, uint32_t timeout_ms) {
    const vf_flash_ctx_t* fctx = (const vf_flash_ctx_t*)ctx;
    if ((fctx == NULL) || (timeout_ms == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    const uint32_t cur_ver = esp_efuse_read_secure_version();
    if (new_version < cur_ver) {
        return HAL_ERR_ROLLBACK;
    }
    if (!fctx->allow_efuse_burn) {
        return HAL_ERR_UNSUPPORTED;
    }
#ifdef CONFIG_BOOTLOADER_APP_ANTI_ROLLBACK
    /* OTP burn is delegated strictly to esp_ota_mark_app_valid_cancel_rollback() (DEC-106). */
    return (esp_efuse_read_secure_version() >= new_version) ? HAL_OK : HAL_ERR_NOT_READY;
#else
    return HAL_ERR_UNSUPPORTED;
#endif
}

static hal_status_t flash_trigger_reset(void* ctx) {
    (void)ctx;
    esp_restart();
    return HAL_OK;
}

hal_status_t vf_esp32c3_flash_bind(bool allow_efuse_burn, vf_hal_flash_bank_if_t* out_flash) {
    if (out_flash == NULL) {
        return HAL_ERR_INVALID_ARG;
    }
    s_flash_ctx.allow_efuse_burn = allow_efuse_burn;
    out_flash->ctx = &s_flash_ctx;
    out_flash->get_active_slot = flash_get_active_slot;
    out_flash->get_inactive_slot_info = flash_get_inactive_info;
    out_flash->erase_sector = flash_erase_sector;
    out_flash->write_chunk = flash_write_chunk;
    out_flash->read_chunk = flash_read_chunk;
    out_flash->set_pending_slot = flash_set_pending_slot;
    out_flash->confirm_running_slot = flash_confirm_running_slot;
    out_flash->request_rollback = flash_request_rollback;
    out_flash->get_min_security_version = flash_get_min_sec_ver;
    out_flash->commit_security_version = flash_commit_sec_ver;
    out_flash->trigger_reset = flash_trigger_reset;
    return HAL_OK;
}

#endif /* ESP_PLATFORM */
