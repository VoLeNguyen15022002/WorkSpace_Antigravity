/**
 * @file vf_esp32c3_hal.h
 * @brief Host-compilable ESP32-C3 ESP-IDF v5.x adapter stub declarations.
 *
 * All callbacks return HAL_ERR_UNSUPPORTED on host builds and are tagged
 * [REQUIRES HARDWARE HIL] pending target ESP-IDF v5.3/v5.4 LTS integration.
 */

#ifndef VINFAST_OTA_ADAPTER_ESP32C3_HAL_H_
#define VINFAST_OTA_ADAPTER_ESP32C3_HAL_H_

#include "hal/hal_status.h"
#include "vinfast_ota_hal/vf_hal_campaign_source.h"
#include "vinfast_ota_hal/vf_hal_crypto.h"
#include "vinfast_ota_hal/vf_hal_doip_transport.h"
#include "vinfast_ota_hal/vf_hal_flash_bank.h"
#include "vinfast_ota_hal/vf_hal_vehicle_state.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Bundle of all vinfast_ota HAL descriptors populated by the adapter.
 */
typedef struct vf_esp32c3_hal_bundle_s {
    vf_hal_doip_transport_if_t doip_transport;
    vf_hal_flash_bank_if_t flash_bank;
    vf_hal_crypto_if_t crypto;
    vf_hal_vehicle_state_if_t vehicle_state;
    vf_hal_campaign_source_if_t campaign_source;
} vf_esp32c3_hal_bundle_t;

/**
 * @brief Populates all 5 HAL descriptors with ESP32-C3 stub callbacks.
 * @param out_bundle Non-NULL output bundle to initialize.
 * @return HAL_OK on success or HAL_ERR_INVALID_ARG when out_bundle is NULL.
 */
HAL_NODISCARD hal_status_t vf_esp32c3_hal_stub_init(vf_esp32c3_hal_bundle_t* out_bundle);

#ifdef __cplusplus
}
#endif

#endif /* VINFAST_OTA_ADAPTER_ESP32C3_HAL_H_ */
