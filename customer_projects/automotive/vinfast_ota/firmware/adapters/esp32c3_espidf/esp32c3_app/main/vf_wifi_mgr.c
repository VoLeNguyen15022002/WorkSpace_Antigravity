/**
 * @file vf_wifi_mgr.c
 * @brief Flexible NVS/Kconfig Wi-Fi manager with guarded Wokwi-GUEST fallback.
 *
 * Credentials are never hardcoded or logged. "Wokwi-GUEST" is used strictly when
 * CONFIG_VF_OTA_WOKWI_SIM is enabled AND NVS key vf_net/wifi_ssid is empty.
 */

#include "vf_wifi_mgr.h"

#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "lwip/inet.h"
#include "mbedtls/platform_util.h"
#include "vf_esp32c3_nvs_prov.h"

#define VF_WIFI_CONNECTED_BIT (BIT0)
#define VF_WIFI_FAIL_BIT (BIT1)
#define VF_WIFI_MAX_RETRIES (8U)

static const char* TAG = "vf_wifi";
static EventGroupHandle_t s_wifi_events = NULL;
static uint32_t s_retry_count = 0U;
static bool s_connected = false;
static bool s_ip_valid = false;
static esp_ip4_addr_t s_ip_addr = {0};

static void wifi_event_handler(void* arg,
                               esp_event_base_t event_base,
                               int32_t event_id,
                               void* event_data) {
    (void)arg;
    if ((event_base == WIFI_EVENT) && (event_id == WIFI_EVENT_STA_START)) {
        (void)esp_wifi_connect();
    } else if ((event_base == WIFI_EVENT) && (event_id == WIFI_EVENT_STA_DISCONNECTED)) {
        s_connected = false;
        s_ip_valid = false;
        if (s_retry_count < VF_WIFI_MAX_RETRIES) {
            ++s_retry_count;
            (void)esp_wifi_connect();
        } else if (s_wifi_events != NULL) {
            (void)xEventGroupSetBits(s_wifi_events, VF_WIFI_FAIL_BIT);
        }
    } else if ((event_base == IP_EVENT) && (event_id == IP_EVENT_STA_GOT_IP)) {
        const ip_event_got_ip_t* evt = (const ip_event_got_ip_t*)event_data;
        if (evt != NULL) {
            s_ip_addr = evt->ip_info.ip;
            s_ip_valid = true;
            ESP_LOGI(TAG, "STA IP acquired: " IPSTR, IP2STR(&s_ip_addr));
        }
        s_retry_count = 0U;
        s_connected = true;
        if (s_wifi_events != NULL) {
            (void)xEventGroupSetBits(s_wifi_events, VF_WIFI_CONNECTED_BIT);
        }
    } else if ((event_base == WIFI_EVENT) && (event_id == WIFI_EVENT_AP_START)) {
        s_connected = true;
        if (s_wifi_events != NULL) {
            (void)xEventGroupSetBits(s_wifi_events, VF_WIFI_CONNECTED_BIT);
        }
        ESP_LOGI(TAG, "SoftAP started");
    }
}

static hal_status_t start_sta(const char* ssid, const char* pass, uint32_t connect_timeout_ms) {
    (void)esp_netif_create_default_wifi_sta();
    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_err_t err = esp_wifi_init(&init_cfg);
    if (err != ESP_OK) {
        return HAL_ERR_IO;
    }

    wifi_config_t wifi_cfg = {0};
    const size_t ssid_len = strlen(ssid);
    const size_t pass_len = strlen(pass);
    if ((ssid_len == 0U) || (ssid_len >= sizeof(wifi_cfg.sta.ssid)) ||
        (pass_len >= sizeof(wifi_cfg.sta.password))) {
        return HAL_ERR_INVALID_ARG;
    }
    memcpy(wifi_cfg.sta.ssid, ssid, ssid_len);
    if (pass_len > 0U) {
        memcpy(wifi_cfg.sta.password, pass, pass_len);
        wifi_cfg.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
    } else {
        wifi_cfg.sta.threshold.authmode = WIFI_AUTH_OPEN;
    }

    err = esp_wifi_set_mode(WIFI_MODE_STA);
    if (err == ESP_OK) {
        err = esp_wifi_set_config(WIFI_IF_STA, &wifi_cfg);
    }
    if (err == ESP_OK) {
        err = esp_wifi_start();
    }
    mbedtls_platform_zeroize(&wifi_cfg, sizeof(wifi_cfg));
    if (err != ESP_OK) {
        return HAL_ERR_IO;
    }

    const EventBits_t bits =
        xEventGroupWaitBits(s_wifi_events, VF_WIFI_CONNECTED_BIT | VF_WIFI_FAIL_BIT, pdFALSE,
                            pdFALSE, pdMS_TO_TICKS(connect_timeout_ms));
    if ((bits & VF_WIFI_CONNECTED_BIT) != 0U) {
        return HAL_OK;
    }
    return HAL_ERR_TIMEOUT;
}

static hal_status_t start_softap(const char* ssid, const char* pass) {
    (void)esp_netif_create_default_wifi_ap();
    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_err_t err = esp_wifi_init(&init_cfg);
    if (err != ESP_OK) {
        return HAL_ERR_IO;
    }

    wifi_config_t wifi_cfg = {0};
    const size_t ssid_len = strlen(ssid);
    const size_t pass_len = strlen(pass);
    if ((ssid_len == 0U) || (ssid_len >= sizeof(wifi_cfg.ap.ssid)) || (pass_len < 8U) ||
        (pass_len >= sizeof(wifi_cfg.ap.password))) {
        /* Refuse insecure or unprovisioned SoftAP configurations. */
        return HAL_ERR_NOT_READY;
    }
    memcpy(wifi_cfg.ap.ssid, ssid, ssid_len);
    wifi_cfg.ap.ssid_len = (uint8_t)ssid_len;
    memcpy(wifi_cfg.ap.password, pass, pass_len);
    wifi_cfg.ap.max_connection = 2U;
    wifi_cfg.ap.authmode = WIFI_AUTH_WPA2_PSK;

    err = esp_wifi_set_mode(WIFI_MODE_AP);
    if (err == ESP_OK) {
        err = esp_wifi_set_config(WIFI_IF_AP, &wifi_cfg);
    }
    if (err == ESP_OK) {
        err = esp_wifi_start();
    }
    mbedtls_platform_zeroize(&wifi_cfg, sizeof(wifi_cfg));
    return (err == ESP_OK) ? HAL_OK : HAL_ERR_IO;
}

hal_status_t vf_wifi_mgr_start(vf_esp32c3_wifi_mode_t default_mode,
                               bool wokwi_sim_mode,
                               uint32_t connect_timeout_ms) {
    if (!vf_esp32c3_wifi_mode_is_valid(default_mode) || (connect_timeout_ms == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    hal_status_t st = vf_nvs_prov_init();
    if (!hal_status_is_ok(st)) {
        return st;
    }

    esp_err_t err = esp_netif_init();
    if ((err != ESP_OK) && (err != ESP_ERR_INVALID_STATE)) {
        return HAL_ERR_IO;
    }
    err = esp_event_loop_create_default();
    if ((err != ESP_OK) && (err != ESP_ERR_INVALID_STATE)) {
        return HAL_ERR_IO;
    }
    if (s_wifi_events == NULL) {
        s_wifi_events = xEventGroupCreate();
        if (s_wifi_events == NULL) {
            return HAL_ERR_IO;
        }
    }
    (void)esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL);
    (void)esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL);

    uint8_t nvs_mode = (uint8_t)default_mode;
    if (!hal_status_is_ok(vf_nvs_prov_get_u8(VF_ESP32C3_NVS_NS_NET, "wifi_mode", &nvs_mode))) {
        nvs_mode = (uint8_t)default_mode;
    }
    const vf_esp32c3_wifi_mode_t mode = (nvs_mode == (uint8_t)VF_ESP32C3_WIFI_SOFTAP)
                                            ? VF_ESP32C3_WIFI_SOFTAP
                                            : VF_ESP32C3_WIFI_STA;

    char ssid[VF_PROV_SSID_MAX_BYTES] = {0};
    char pass[VF_PROV_PASS_MAX_BYTES] = {0};
    if (!hal_status_is_ok(
            vf_nvs_prov_get_str(VF_ESP32C3_NVS_NS_NET, "wifi_ssid", ssid, sizeof(ssid)))) {
        ssid[0] = '\0';
    }
    if (!hal_status_is_ok(
            vf_nvs_prov_get_str(VF_ESP32C3_NVS_NS_NET, "wifi_pass", pass, sizeof(pass)))) {
        pass[0] = '\0';
    }

    if (ssid[0] == '\0') {
        if (wokwi_sim_mode && (mode == VF_ESP32C3_WIFI_STA)) {
            strncpy(ssid, VF_ESP32C3_WOKWI_SSID, sizeof(ssid) - 1U);
            pass[0] = '\0';
            ESP_LOGW(TAG, "Wokwi sim fallback: connecting to open virtual AP");
        } else {
            ESP_LOGW(TAG, "Wi-Fi SSID not provisioned in NVS (vf_net/wifi_ssid)");
            mbedtls_platform_zeroize(pass, sizeof(pass));
            return HAL_ERR_NOT_READY;
        }
    }

    st = (mode == VF_ESP32C3_WIFI_SOFTAP) ? start_softap(ssid, pass)
                                          : start_sta(ssid, pass, connect_timeout_ms);
    mbedtls_platform_zeroize(pass, sizeof(pass));
    return st;
}

bool vf_wifi_mgr_is_connected(void) {
    return s_connected;
}

hal_status_t vf_wifi_mgr_get_ip_str(char* out_buf, size_t buf_cap) {
    if ((out_buf == NULL) || (buf_cap < 16U)) {
        return HAL_ERR_INVALID_ARG;
    }
    if (!s_ip_valid) {
        out_buf[0] = '\0';
        return HAL_ERR_NOT_READY;
    }
    const char* res = esp_ip4addr_ntoa(&s_ip_addr, out_buf, (int)buf_cap);
    return (res != NULL) ? HAL_OK : HAL_ERR_IO;
}
