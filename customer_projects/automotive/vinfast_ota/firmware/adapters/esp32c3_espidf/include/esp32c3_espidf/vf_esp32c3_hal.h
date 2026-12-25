/**
 * @file vf_esp32c3_hal.h
 * @brief ESP32-C3 ESP-IDF v5.4.5 LTS HAL adapter bundle declarations.
 *
 * Host builds use vf_esp32c3_hal_stub_init() (all callbacks return
 * HAL_ERR_UNSUPPORTED). Target ESP-IDF builds implement vf_esp32c3_hal_init()
 * and vf_esp32c3_hal_deinit() with zero-heap static contexts (Phase 3).
 */

#ifndef VINFAST_OTA_ADAPTER_ESP32C3_HAL_H_
#define VINFAST_OTA_ADAPTER_ESP32C3_HAL_H_

#include "esp32c3_espidf/vf_esp32c3_config.h"
#include "hal/hal_clock.h"
#include "hal/hal_nvm.h"
#include "hal/hal_status.h"
#include "hal/hal_watchdog.h"
#include "vinfast_ota_hal/vf_hal_campaign_source.h"
#include "vinfast_ota_hal/vf_hal_crypto.h"
#include "vinfast_ota_hal/vf_hal_doip_transport.h"
#include "vinfast_ota_hal/vf_hal_flash_bank.h"
#include "vinfast_ota_hal/vf_hal_vehicle_state.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Bundle of the 5 project-scoped vinfast_ota HAL descriptors (host stub).
 */
typedef struct vf_esp32c3_hal_bundle_s {
    vf_hal_doip_transport_if_t doip_transport;
    vf_hal_flash_bank_if_t flash_bank;
    vf_hal_crypto_if_t crypto;
    vf_hal_vehicle_state_if_t vehicle_state;
    vf_hal_campaign_source_if_t campaign_source;
} vf_esp32c3_hal_bundle_t;

/**
 * @brief Full target HAL bundle pairing shared (clock/WDT/NVM) and vinfast_ota HALs.
 */
typedef struct vf_esp32c3_hal_full_bundle_s {
    hal_clock_if_t clock;
    hal_watchdog_if_t watchdog;
    hal_nvm_if_t nvm;
    vf_hal_doip_transport_if_t doip_transport;
    vf_hal_flash_bank_if_t flash_bank;
    vf_hal_crypto_if_t crypto;
    vf_hal_vehicle_state_if_t vehicle_state;
    vf_hal_campaign_source_if_t campaign_source;
} vf_esp32c3_hal_full_bundle_t;

/**
 * @brief Validates all mandatory HAL callbacks for the requested ESP32-C3 node role.
 */
static inline bool vf_esp32c3_hal_full_bundle_is_valid(const vf_esp32c3_hal_full_bundle_t* bundle,
                                                       vf_esp32c3_node_role_t role) {
    if ((bundle == NULL) || !vf_esp32c3_node_role_is_valid(role)) {
        return false;
    }
    const bool common_ok =
        hal_clock_is_valid(&bundle->clock) && hal_watchdog_is_valid(&bundle->watchdog) &&
        hal_nvm_is_valid(&bundle->nvm) && vf_hal_crypto_is_valid(&bundle->crypto) &&
        vf_hal_vehicle_state_is_valid(&bundle->vehicle_state);
    if (!common_ok) {
        return false;
    }
    if (role == VF_ESP32C3_ROLE_AGENT) {
        return vf_hal_doip_is_valid_server(&bundle->doip_transport) &&
               vf_hal_flash_bank_is_valid(&bundle->flash_bank);
    }
    return vf_hal_doip_is_valid_client(&bundle->doip_transport) &&
           vf_hal_campaign_source_is_valid(&bundle->campaign_source);
}

/**
 * @brief Populates all 5 HAL descriptors with ESP32-C3 host stub callbacks.
 * @param out_bundle Non-NULL output bundle to initialize.
 * @return HAL_OK on success or HAL_ERR_INVALID_ARG when out_bundle is NULL.
 */
HAL_NODISCARD hal_status_t vf_esp32c3_hal_stub_init(vf_esp32c3_hal_bundle_t* out_bundle);

/**
 * @brief Initializes the target ESP32-C3 full HAL bundle using static contexts.
 * @note Implemented in Phase 3 for ESP-IDF v5.4.5 builds.
 */
HAL_NODISCARD hal_status_t vf_esp32c3_hal_init(const vf_esp32c3_runtime_config_t* cfg,
                                               vf_esp32c3_hal_full_bundle_t* out_bundle);

/**
 * @brief Closes open sockets/NVS handles and clears the target HAL bundle safely.
 * @note Implemented in Phase 3 for ESP-IDF v5.4.5 builds.
 */
void vf_esp32c3_hal_deinit(vf_esp32c3_hal_full_bundle_t* bundle);

#ifdef __cplusplus
}
#endif

#endif /* VINFAST_OTA_ADAPTER_ESP32C3_HAL_H_ */
