/**
 * @file vf_esp32c3_config.h
 * @brief Vendor-SDK-free runtime configuration contract for the ESP32-C3 adapter.
 *
 * Defines node role, Wi-Fi mode, NVS namespaces, safety interlocks, and
 * bounded stack/watchdog defaults shared by host checks, Wokwi, and ESP-IDF.
 */

#ifndef VINFAST_OTA_ADAPTER_ESP32C3_CONFIG_H_
#define VINFAST_OTA_ADAPTER_ESP32C3_CONFIG_H_

#include <stddef.h>
#include <stdint.h>

#ifndef __cplusplus
#include <stdbool.h>
#endif

#include "hal/hal_status.h"
#include "hal/hal_watchdog.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
/** @brief Default ESP-IDF NVS partition label for provisioning/net/sec config. */
inline constexpr const char* VF_ESP32C3_NVS_PART_DEFAULT = "nvs";

/** @brief Dedicated NVS partition label storing SafetySupervisor boot records. */
inline constexpr const char* VF_ESP32C3_NVS_PART_BOOT = "boot_nvm";

/** @brief NVS namespace for boot-health records. */
inline constexpr const char* VF_ESP32C3_NVS_NS_BOOT = "vf_boot";

/** @brief NVS namespace for provisioned keys and certificates (zero secrets in git). */
inline constexpr const char* VF_ESP32C3_NVS_NS_SEC = "vf_sec";

/** @brief NVS namespace for Wi-Fi, DoIP endpoint, and campaign URL settings. */
inline constexpr const char* VF_ESP32C3_NVS_NS_NET = "vf_net";

/** @brief Default open virtual AP SSID used only when Wokwi simulation mode is enabled. */
inline constexpr const char* VF_ESP32C3_WOKWI_SSID = "Wokwi-GUEST";
#else
/** @brief Default ESP-IDF NVS partition label for provisioning/net/sec config. */
#define VF_ESP32C3_NVS_PART_DEFAULT "nvs"

/** @brief Dedicated NVS partition label storing SafetySupervisor boot records. */
#define VF_ESP32C3_NVS_PART_BOOT "boot_nvm"

/** @brief NVS namespace for boot-health records. */
#define VF_ESP32C3_NVS_NS_BOOT "vf_boot"

/** @brief NVS namespace for provisioned keys and certificates (zero secrets in git). */
#define VF_ESP32C3_NVS_NS_SEC "vf_sec"

/** @brief NVS namespace for Wi-Fi, DoIP endpoint, and campaign URL settings. */
#define VF_ESP32C3_NVS_NS_NET "vf_net"

/** @brief Default open virtual AP SSID used only when Wokwi simulation mode is enabled. */
#define VF_ESP32C3_WOKWI_SSID "Wokwi-GUEST"
#endif

/** @brief Maximum bounded length (including NUL terminator) for campaign base URL. */
#define VF_ESP32C3_URL_MAX_LEN (128U)

/** @brief Maximum bounded length (including NUL terminator) for target host string. */
#define VF_ESP32C3_HOST_MAX_LEN (64U)

/** @brief Preferred aligned SPI flash erase block size in bytes (fallback 4 KiB). */
#define VF_ESP32C3_ERASE_BLOCK_PREFERRED_BYTES (65536U)

/** @brief Planned FreeRTOS stack allocation in bytes for vinfast_ota_task. */
#define VF_ESP32C3_TASK_STACK_BYTES (6144U)

/** @brief Planned FreeRTOS stack allocation in bytes for console REPL task. */
#define VF_ESP32C3_CONSOLE_STACK_BYTES (4096U)

/** @brief Default bench Task WDT timeout in milliseconds. */
#define VF_ESP32C3_WDT_TIMEOUT_BENCH_MS (5000U)

/** @brief Wokwi-only Task WDT timeout compensating for ~8 MHz virtual CPU cap. */
#define VF_ESP32C3_WDT_TIMEOUT_WOKWI_MS (15000U)

/**
 * @brief Firmware role selected for an ESP32-C3 build.
 */
typedef enum vf_esp32c3_node_role_e {
    VF_ESP32C3_ROLE_AGENT = 0U,
    VF_ESP32C3_ROLE_MASTER = 1U
} vf_esp32c3_node_role_t;

/**
 * @brief Wi-Fi operating mode configured via Kconfig/NVS.
 */
typedef enum vf_esp32c3_wifi_mode_e {
    VF_ESP32C3_WIFI_STA = 0U,
    VF_ESP32C3_WIFI_SOFTAP = 1U
} vf_esp32c3_wifi_mode_t;

/**
 * @brief Bounded runtime configuration for initializing the ESP32-C3 HAL bundle.
 */
typedef struct vf_esp32c3_runtime_config_s {
    vf_esp32c3_node_role_t role;
    vf_esp32c3_wifi_mode_t wifi_mode;
    bool require_tls;
    bool allow_efuse_burn;
    bool wokwi_sim_mode;
    uint16_t doip_udp_port;
    uint16_t doip_tcp_port;
    uint16_t target_port;
    uint32_t wdt_timeout_ms;
    char target_host[VF_ESP32C3_HOST_MAX_LEN];
    char campaign_base_url[VF_ESP32C3_URL_MAX_LEN];
} vf_esp32c3_runtime_config_t;

/**
 * @brief Validates that role is strictly AGENT or MASTER.
 */
static inline bool vf_esp32c3_node_role_is_valid(vf_esp32c3_node_role_t role) {
    return (role == VF_ESP32C3_ROLE_AGENT) || (role == VF_ESP32C3_ROLE_MASTER);
}

/**
 * @brief Validates that Wi-Fi mode is strictly STA or SOFTAP.
 */
static inline bool vf_esp32c3_wifi_mode_is_valid(vf_esp32c3_wifi_mode_t mode) {
    return (mode == VF_ESP32C3_WIFI_STA) || (mode == VF_ESP32C3_WIFI_SOFTAP);
}

/**
 * @brief Validates runtime configuration bounds and Wokwi eFuse safety interlock.
 * @return true only when all enums, ports, watchdog timeout, and safety rules pass.
 */
static inline bool vf_esp32c3_runtime_config_is_valid(const vf_esp32c3_runtime_config_t* cfg) {
    if (cfg == NULL) {
        return false;
    }
    const bool wdt_ok = (cfg->wdt_timeout_ms >= HAL_WDT_MIN_TIMEOUT_MS) &&
                        (cfg->wdt_timeout_ms <= HAL_WDT_MAX_TIMEOUT_MS);
    const bool efuse_safe = !cfg->wokwi_sim_mode || !cfg->allow_efuse_burn;
    return vf_esp32c3_node_role_is_valid(cfg->role) &&
           vf_esp32c3_wifi_mode_is_valid(cfg->wifi_mode) && (cfg->doip_udp_port > 0U) &&
           (cfg->doip_tcp_port > 0U) && wdt_ok && efuse_safe;
}

#ifdef __cplusplus
}
#endif

#endif /* VINFAST_OTA_ADAPTER_ESP32C3_CONFIG_H_ */
