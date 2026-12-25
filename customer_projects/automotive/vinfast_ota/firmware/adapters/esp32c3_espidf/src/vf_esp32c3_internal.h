/**
 * @file vf_esp32c3_internal.h
 * @brief Internal cross-file bind declarations for the ESP32-C3 ESP-IDF v5.4.5 adapter.
 */

#ifndef VINFAST_OTA_ADAPTER_ESP32C3_INTERNAL_H_
#define VINFAST_OTA_ADAPTER_ESP32C3_INTERNAL_H_

#include <stddef.h>
#include <stdint.h>

#ifndef __cplusplus
#include <stdbool.h>
#endif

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

HAL_NODISCARD hal_status_t vf_esp32c3_shared_bind(hal_clock_if_t* out_clock,
                                                  hal_watchdog_if_t* out_wdt,
                                                  hal_nvm_if_t* out_nvm);

HAL_NODISCARD hal_status_t vf_esp32c3_flash_bind(bool allow_efuse_burn,
                                                 vf_hal_flash_bank_if_t* out_flash);

HAL_NODISCARD hal_status_t vf_esp32c3_crypto_bind(vf_hal_crypto_if_t* out_crypto);

HAL_NODISCARD hal_status_t vf_esp32c3_doip_bind(const vf_esp32c3_runtime_config_t* cfg,
                                                const hal_clock_if_t* clock,
                                                vf_hal_doip_transport_if_t* out_doip);

void vf_esp32c3_doip_close(void);

HAL_NODISCARD hal_status_t vf_esp32c3_vehicle_state_bind(const hal_clock_if_t* clock,
                                                         vf_hal_vehicle_state_if_t* out_vstate);

HAL_NODISCARD hal_status_t vf_esp32c3_vstate_apply_cli(int argc, const char* const* argv);

HAL_NODISCARD hal_status_t vf_esp32c3_vstate_get_snapshot(vf_vehicle_state_t* out_state,
                                                          uint64_t* out_now_ms);

HAL_NODISCARD hal_status_t vf_esp32c3_campaign_bind(const vf_esp32c3_runtime_config_t* cfg,
                                                    vf_hal_campaign_source_if_t* out_campaign);

HAL_NODISCARD hal_status_t vf_esp32c3_campaign_set_base_url(const char* url);

#ifdef __cplusplus
}
#endif

#endif /* VINFAST_OTA_ADAPTER_ESP32C3_INTERNAL_H_ */
