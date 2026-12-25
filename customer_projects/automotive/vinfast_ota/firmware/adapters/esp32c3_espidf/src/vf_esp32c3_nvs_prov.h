/**
 * @file vf_esp32c3_nvs_prov.h
 * @brief Internal NVS provisioning read/write helpers (zero hardcoded secrets).
 */

#ifndef VINFAST_OTA_ADAPTER_ESP32C3_NVS_PROV_H_
#define VINFAST_OTA_ADAPTER_ESP32C3_NVS_PROV_H_

#include <stddef.h>
#include <stdint.h>

#ifndef __cplusplus
#include <stdbool.h>
#endif

#include "hal/hal_status.h"
#include "vinfast_ota_hal/vf_hal_crypto.h"

#ifdef __cplusplus
extern "C" {
#endif

#define VF_PROV_PEM_MAX_BYTES (2048U)
#define VF_PROV_PUBKEY_PEM_MAX_BYTES (512U)
#define VF_PROV_SSID_MAX_BYTES (33U)
#define VF_PROV_PASS_MAX_BYTES (65U)

HAL_NODISCARD hal_status_t vf_nvs_prov_init(void);
HAL_NODISCARD hal_status_t vf_nvs_prov_get_str(const char* ns,
                                               const char* key,
                                               char* out_buf,
                                               size_t buf_cap);
HAL_NODISCARD hal_status_t vf_nvs_prov_set_str(const char* ns, const char* key, const char* val);
HAL_NODISCARD hal_status_t vf_nvs_prov_get_blob(
    const char* ns, const char* key, uint8_t* out_buf, size_t buf_cap, size_t* out_len);
HAL_NODISCARD hal_status_t vf_nvs_prov_set_blob(const char* ns,
                                                const char* key,
                                                const uint8_t* data,
                                                size_t len);
HAL_NODISCARD hal_status_t vf_nvs_prov_get_u16(const char* ns, const char* key, uint16_t* out_val);
HAL_NODISCARD hal_status_t vf_nvs_prov_set_u16(const char* ns, const char* key, uint16_t val);
HAL_NODISCARD hal_status_t vf_nvs_prov_get_u8(const char* ns, const char* key, uint8_t* out_val);
HAL_NODISCARD hal_status_t vf_nvs_prov_set_u8(const char* ns, const char* key, uint8_t val);
HAL_NODISCARD hal_status_t vf_nvs_prov_erase_key(const char* ns, const char* key);

#ifdef __cplusplus
}
#endif

#endif /* VINFAST_OTA_ADAPTER_ESP32C3_NVS_PROV_H_ */
