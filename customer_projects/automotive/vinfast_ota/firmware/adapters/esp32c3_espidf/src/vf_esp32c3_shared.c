/**
 * @file vf_esp32c3_shared.c
 * @brief ESP-IDF v5.4.5 shared HAL adapters: clock, TWDT watchdog, and boot_nvm (REQ-101).
 */

#ifdef ESP_PLATFORM

#include <stdio.h>

#include "esp32c3_espidf/vf_esp32c3_config.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "hal/hal_clock.h"
#include "hal/hal_nvm.h"
#include "hal/hal_watchdog.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "vf_esp32c3_internal.h"

static bool s_boot_nvm_ready = false;

static hal_status_t esp_clock_now_ms(void* ctx, uint64_t* out_now_ms) {
    (void)ctx;
    if (out_now_ms == NULL) {
        return HAL_ERR_INVALID_ARG;
    }
    const int64_t us = esp_timer_get_time();
    if (us < 0) {
        return HAL_ERR_IO;
    }
    *out_now_ms = (uint64_t)us / 1000ULL;
    return HAL_OK;
}

static hal_status_t esp_wdt_init(void* ctx, uint32_t timeout_ms) {
    (void)ctx;
    if ((timeout_ms < HAL_WDT_MIN_TIMEOUT_MS) || (timeout_ms > HAL_WDT_MAX_TIMEOUT_MS)) {
        return HAL_ERR_INVALID_ARG;
    }
    const esp_task_wdt_config_t cfg = {
        .timeout_ms = timeout_ms, .idle_core_mask = 1U, .trigger_panic = true};
    esp_err_t err = esp_task_wdt_reconfigure(&cfg);
    if (err == ESP_ERR_INVALID_STATE) {
        err = esp_task_wdt_init(&cfg);
    }
    if (err != ESP_OK) {
        return HAL_ERR_IO;
    }
    err = esp_task_wdt_add(NULL);
    if ((err != ESP_OK) && (err != ESP_ERR_INVALID_ARG)) {
        return HAL_ERR_IO;
    }
    return HAL_OK;
}

static hal_status_t esp_wdt_kick(void* ctx) {
    (void)ctx;
    return (esp_task_wdt_reset() == ESP_OK) ? HAL_OK : HAL_ERR_IO;
}

static hal_status_t esp_wdt_force_reset(void* ctx) {
    (void)ctx;
    esp_restart();
    return HAL_OK;
}

static hal_status_t ensure_boot_nvm(void) {
    if (s_boot_nvm_ready) {
        return HAL_OK;
    }
    esp_err_t err = nvs_flash_init_partition(VF_ESP32C3_NVS_PART_BOOT);
    if ((err == ESP_ERR_NVS_NO_FREE_PAGES) || (err == ESP_ERR_NVS_NEW_VERSION_FOUND)) {
        err = nvs_flash_erase_partition(VF_ESP32C3_NVS_PART_BOOT);
        if (err == ESP_OK) {
            err = nvs_flash_init_partition(VF_ESP32C3_NVS_PART_BOOT);
        }
    }
    if (err != ESP_OK) {
        return HAL_ERR_IO;
    }
    s_boot_nvm_ready = true;
    return HAL_OK;
}

static hal_status_t esp_nvm_read(
    void* ctx, uint16_t record_id, uint8_t* out_buf, size_t buf_cap, size_t* out_len) {
    (void)ctx;
    if ((out_buf == NULL) || (out_len == NULL) || (buf_cap == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    *out_len = 0U;
    const hal_status_t init_st = ensure_boot_nvm();
    if (!hal_status_is_ok(init_st)) {
        return init_st;
    }
    char key[16];
    (void)snprintf(key, sizeof(key), "rec_%04x", (unsigned)record_id);
    nvs_handle_t handle = 0U;
    esp_err_t err = nvs_open_from_partition(VF_ESP32C3_NVS_PART_BOOT, VF_ESP32C3_NVS_NS_BOOT,
                                            NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return HAL_ERR_NOT_READY;
    }
    if (err != ESP_OK) {
        return HAL_ERR_IO;
    }
    size_t len = buf_cap;
    err = nvs_get_blob(handle, key, out_buf, &len);
    nvs_close(handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return HAL_ERR_NOT_READY;
    }
    if (err != ESP_OK) {
        return HAL_ERR_IO;
    }
    *out_len = len;
    return HAL_OK;
}

static hal_status_t esp_nvm_write(
    void* ctx, uint16_t record_id, const uint8_t* data, size_t data_len, uint32_t timeout_ms) {
    (void)ctx;
    if ((data == NULL) || (data_len == 0U) || (data_len > HAL_NVM_MAX_RECORD_BYTES) ||
        (timeout_ms == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    const hal_status_t init_st = ensure_boot_nvm();
    if (!hal_status_is_ok(init_st)) {
        return init_st;
    }
    char key[16];
    (void)snprintf(key, sizeof(key), "rec_%04x", (unsigned)record_id);
    nvs_handle_t handle = 0U;
    esp_err_t err = nvs_open_from_partition(VF_ESP32C3_NVS_PART_BOOT, VF_ESP32C3_NVS_NS_BOOT,
                                            NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return HAL_ERR_IO;
    }
    err = nvs_set_blob(handle, key, data, data_len);
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);
    return (err == ESP_OK) ? HAL_OK : HAL_ERR_IO;
}

static hal_status_t esp_nvm_rollback(void* ctx) {
    (void)ctx;
    return (esp_ota_mark_app_invalid_rollback_and_reboot() == ESP_OK) ? HAL_OK : HAL_ERR_ROLLBACK;
}

hal_status_t vf_esp32c3_shared_bind(hal_clock_if_t* out_clock,
                                    hal_watchdog_if_t* out_wdt,
                                    hal_nvm_if_t* out_nvm) {
    if ((out_clock == NULL) || (out_wdt == NULL) || (out_nvm == NULL)) {
        return HAL_ERR_INVALID_ARG;
    }
    const hal_status_t st = ensure_boot_nvm();
    if (!hal_status_is_ok(st)) {
        return st;
    }
    out_clock->ctx = NULL;
    out_clock->now_ms = esp_clock_now_ms;

    out_wdt->ctx = NULL;
    out_wdt->init = esp_wdt_init;
    out_wdt->kick = esp_wdt_kick;
    out_wdt->force_safe_reset = esp_wdt_force_reset;

    out_nvm->ctx = NULL;
    out_nvm->read_record = esp_nvm_read;
    out_nvm->write_record = esp_nvm_write;
    out_nvm->request_rollback = esp_nvm_rollback;
    return HAL_OK;
}

#endif /* ESP_PLATFORM */
