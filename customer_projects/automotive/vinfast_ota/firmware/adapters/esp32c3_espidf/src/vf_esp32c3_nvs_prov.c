/**
 * @file vf_esp32c3_nvs_prov.c
 * @brief NVS provisioning storage helpers for Wi-Fi, DoIP TLS, and crypto keys.
 */

#ifdef ESP_PLATFORM

#include "vf_esp32c3_nvs_prov.h"

#include <string.h>

#include "esp32c3_espidf/vf_esp32c3_config.h"
#include "nvs.h"
#include "nvs_flash.h"

static bool s_nvs_ready = false;

static hal_status_t map_nvs_err(esp_err_t err) {
    if (err == ESP_OK) {
        return HAL_OK;
    }
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return HAL_ERR_NOT_READY;
    }
    if ((err == ESP_ERR_NVS_INVALID_LENGTH) || (err == ESP_ERR_INVALID_ARG)) {
        return HAL_ERR_INVALID_ARG;
    }
    return HAL_ERR_IO;
}

hal_status_t vf_nvs_prov_init(void) {
    if (s_nvs_ready) {
        return HAL_OK;
    }
    esp_err_t err = nvs_flash_init_partition(VF_ESP32C3_NVS_PART_DEFAULT);
    if ((err == ESP_ERR_NVS_NO_FREE_PAGES) || (err == ESP_ERR_NVS_NEW_VERSION_FOUND)) {
        err = nvs_flash_erase_partition(VF_ESP32C3_NVS_PART_DEFAULT);
        if (err == ESP_OK) {
            err = nvs_flash_init_partition(VF_ESP32C3_NVS_PART_DEFAULT);
        }
    }
    if (err != ESP_OK) {
        return HAL_ERR_IO;
    }
    s_nvs_ready = true;
    return HAL_OK;
}

hal_status_t vf_nvs_prov_get_str(const char* ns, const char* key, char* out_buf, size_t buf_cap) {
    if ((ns == NULL) || (key == NULL) || (out_buf == NULL) || (buf_cap == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    if (!s_nvs_ready) {
        return HAL_ERR_NOT_READY;
    }
    nvs_handle_t handle = 0U;
    esp_err_t err = nvs_open_from_partition(VF_ESP32C3_NVS_PART_DEFAULT, ns, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        return map_nvs_err(err);
    }
    size_t len = buf_cap;
    err = nvs_get_str(handle, key, out_buf, &len);
    nvs_close(handle);
    return map_nvs_err(err);
}

hal_status_t vf_nvs_prov_set_str(const char* ns, const char* key, const char* val) {
    if ((ns == NULL) || (key == NULL) || (val == NULL)) {
        return HAL_ERR_INVALID_ARG;
    }
    if (!s_nvs_ready) {
        return HAL_ERR_NOT_READY;
    }
    nvs_handle_t handle = 0U;
    esp_err_t err =
        nvs_open_from_partition(VF_ESP32C3_NVS_PART_DEFAULT, ns, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return map_nvs_err(err);
    }
    err = nvs_set_str(handle, key, val);
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);
    return map_nvs_err(err);
}

hal_status_t vf_nvs_prov_get_blob(
    const char* ns, const char* key, uint8_t* out_buf, size_t buf_cap, size_t* out_len) {
    if ((ns == NULL) || (key == NULL) || (out_buf == NULL) || (out_len == NULL) ||
        (buf_cap == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    *out_len = 0U;
    if (!s_nvs_ready) {
        return HAL_ERR_NOT_READY;
    }
    nvs_handle_t handle = 0U;
    esp_err_t err = nvs_open_from_partition(VF_ESP32C3_NVS_PART_DEFAULT, ns, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        return map_nvs_err(err);
    }
    size_t len = buf_cap;
    err = nvs_get_blob(handle, key, out_buf, &len);
    nvs_close(handle);
    if (err == ESP_OK) {
        *out_len = len;
    }
    return map_nvs_err(err);
}

hal_status_t vf_nvs_prov_set_blob(const char* ns,
                                  const char* key,
                                  const uint8_t* data,
                                  size_t len) {
    if ((ns == NULL) || (key == NULL) || (data == NULL) || (len == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    if (!s_nvs_ready) {
        return HAL_ERR_NOT_READY;
    }
    nvs_handle_t handle = 0U;
    esp_err_t err =
        nvs_open_from_partition(VF_ESP32C3_NVS_PART_DEFAULT, ns, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return map_nvs_err(err);
    }
    err = nvs_set_blob(handle, key, data, len);
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);
    return map_nvs_err(err);
}

hal_status_t vf_nvs_prov_get_u16(const char* ns, const char* key, uint16_t* out_val) {
    if ((ns == NULL) || (key == NULL) || (out_val == NULL)) {
        return HAL_ERR_INVALID_ARG;
    }
    if (!s_nvs_ready) {
        return HAL_ERR_NOT_READY;
    }
    nvs_handle_t handle = 0U;
    esp_err_t err = nvs_open_from_partition(VF_ESP32C3_NVS_PART_DEFAULT, ns, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        return map_nvs_err(err);
    }
    err = nvs_get_u16(handle, key, out_val);
    nvs_close(handle);
    return map_nvs_err(err);
}

hal_status_t vf_nvs_prov_set_u16(const char* ns, const char* key, uint16_t val) {
    if ((ns == NULL) || (key == NULL)) {
        return HAL_ERR_INVALID_ARG;
    }
    if (!s_nvs_ready) {
        return HAL_ERR_NOT_READY;
    }
    nvs_handle_t handle = 0U;
    esp_err_t err =
        nvs_open_from_partition(VF_ESP32C3_NVS_PART_DEFAULT, ns, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return map_nvs_err(err);
    }
    err = nvs_set_u16(handle, key, val);
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);
    return map_nvs_err(err);
}

hal_status_t vf_nvs_prov_get_u8(const char* ns, const char* key, uint8_t* out_val) {
    if ((ns == NULL) || (key == NULL) || (out_val == NULL)) {
        return HAL_ERR_INVALID_ARG;
    }
    if (!s_nvs_ready) {
        return HAL_ERR_NOT_READY;
    }
    nvs_handle_t handle = 0U;
    esp_err_t err = nvs_open_from_partition(VF_ESP32C3_NVS_PART_DEFAULT, ns, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        return map_nvs_err(err);
    }
    err = nvs_get_u8(handle, key, out_val);
    nvs_close(handle);
    return map_nvs_err(err);
}

hal_status_t vf_nvs_prov_set_u8(const char* ns, const char* key, uint8_t val) {
    if ((ns == NULL) || (key == NULL)) {
        return HAL_ERR_INVALID_ARG;
    }
    if (!s_nvs_ready) {
        return HAL_ERR_NOT_READY;
    }
    nvs_handle_t handle = 0U;
    esp_err_t err =
        nvs_open_from_partition(VF_ESP32C3_NVS_PART_DEFAULT, ns, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return map_nvs_err(err);
    }
    err = nvs_set_u8(handle, key, val);
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);
    return map_nvs_err(err);
}

hal_status_t vf_nvs_prov_erase_key(const char* ns, const char* key) {
    if ((ns == NULL) || (key == NULL)) {
        return HAL_ERR_INVALID_ARG;
    }
    if (!s_nvs_ready) {
        return HAL_ERR_NOT_READY;
    }
    nvs_handle_t handle = 0U;
    esp_err_t err =
        nvs_open_from_partition(VF_ESP32C3_NVS_PART_DEFAULT, ns, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return map_nvs_err(err);
    }
    err = nvs_erase_key(handle, key);
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);
    return map_nvs_err(err);
}

#endif /* ESP_PLATFORM */
