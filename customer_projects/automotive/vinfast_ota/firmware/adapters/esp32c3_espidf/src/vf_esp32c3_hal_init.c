/**
 * @file vf_esp32c3_hal_init.c
 * @brief Top-level ESP32-C3 ESP-IDF v5.4.5 full HAL bundle initializer and teardown.
 */

#ifdef ESP_PLATFORM

#include <string.h>

#include "esp32c3_espidf/vf_esp32c3_hal.h"
#include "vf_esp32c3_internal.h"
#include "vf_esp32c3_nvs_prov.h"

hal_status_t vf_esp32c3_hal_init(const vf_esp32c3_runtime_config_t* cfg,
                                 vf_esp32c3_hal_full_bundle_t* out_bundle) {
    if ((out_bundle == NULL) || !vf_esp32c3_runtime_config_is_valid(cfg)) {
        return HAL_ERR_INVALID_ARG;
    }
    memset(out_bundle, 0, sizeof(*out_bundle));

    hal_status_t st = vf_nvs_prov_init();
    if (!hal_status_is_ok(st)) {
        return st;
    }

    vf_esp32c3_runtime_config_t effective = *cfg;
    uint16_t nvs_port = 0U;
    if (hal_status_is_ok(vf_nvs_prov_get_u16(VF_ESP32C3_NVS_NS_NET, "doip_udp_p", &nvs_port)) &&
        (nvs_port > 0U)) {
        effective.doip_udp_port = nvs_port;
    }
    if (hal_status_is_ok(vf_nvs_prov_get_u16(VF_ESP32C3_NVS_NS_NET, "doip_tcp_p", &nvs_port)) &&
        (nvs_port > 0U)) {
        effective.doip_tcp_port = nvs_port;
    }
    char nvs_url[VF_ESP32C3_URL_MAX_LEN] = {0};
    if (hal_status_is_ok(
            vf_nvs_prov_get_str(VF_ESP32C3_NVS_NS_NET, "camp_url", nvs_url, sizeof(nvs_url))) &&
        (nvs_url[0] != '\0')) {
        memcpy(effective.campaign_base_url, nvs_url, sizeof(effective.campaign_base_url));
    }

    st = vf_esp32c3_shared_bind(&out_bundle->clock, &out_bundle->watchdog, &out_bundle->nvm);
    if (!hal_status_is_ok(st)) {
        vf_esp32c3_hal_deinit(out_bundle);
        return st;
    }
    st = vf_esp32c3_flash_bind(effective.allow_efuse_burn, &out_bundle->flash_bank);
    if (!hal_status_is_ok(st)) {
        vf_esp32c3_hal_deinit(out_bundle);
        return st;
    }
    st = vf_esp32c3_crypto_bind(&out_bundle->crypto);
    if (!hal_status_is_ok(st)) {
        vf_esp32c3_hal_deinit(out_bundle);
        return st;
    }
    st = vf_esp32c3_doip_bind(&effective, &out_bundle->clock, &out_bundle->doip_transport);
    if (!hal_status_is_ok(st)) {
        vf_esp32c3_hal_deinit(out_bundle);
        return st;
    }
    st = vf_esp32c3_vehicle_state_bind(&out_bundle->clock, &out_bundle->vehicle_state);
    if (!hal_status_is_ok(st)) {
        vf_esp32c3_hal_deinit(out_bundle);
        return st;
    }
    st = vf_esp32c3_campaign_bind(&effective, &out_bundle->campaign_source);
    if (!hal_status_is_ok(st)) {
        vf_esp32c3_hal_deinit(out_bundle);
        return st;
    }

    if (!vf_esp32c3_hal_full_bundle_is_valid(out_bundle, effective.role)) {
        vf_esp32c3_hal_deinit(out_bundle);
        return HAL_ERR_IO;
    }
    return HAL_OK;
}

void vf_esp32c3_hal_deinit(vf_esp32c3_hal_full_bundle_t* bundle) {
    vf_esp32c3_doip_close();
    if (bundle != NULL) {
        memset(bundle, 0, sizeof(*bundle));
    }
}

#endif /* ESP_PLATFORM */
