/**
 * @file app_main.cpp
 * @brief ESP32-C3 ESP-IDF v5.4.5 entrypoint for EcuOtaAgent or OtaMaster.
 *
 * Uses static zero-heap core objects and a dedicated 6144-byte vinfast_ota_task.
 */

#include <atomic>
#include <cstdint>
#include <cstring>

#include "core/safety_supervisor.hpp"
#include "esp32c3_espidf/vf_esp32c3_config.h"
#include "esp32c3_espidf/vf_esp32c3_hal.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/inet.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"
#include "sdkconfig.h"
#include "vf_console_cmds.h"
#include "vf_esp32c3_nvs_prov.h"
#include "vf_wifi_mgr.h"
#include "vf_wokwi_ota_selftest.h"
#include "vinfast_ota_core/ecu_ota_agent.hpp"
#include "vinfast_ota_core/ota_master.hpp"

namespace {

constexpr const char* kTag = "vf_ota_app";
constexpr UBaseType_t kOtaTaskPriority = 5U;

vf_esp32c3_hal_full_bundle_t g_hal{};
#if defined(CONFIG_VF_OTA_ROLE_MASTER)
vinfast::ota::OtaMaster g_master{};
#else
vinfast::ota::EcuOtaAgent g_agent{};
#endif
std::atomic<uint32_t> g_ota_cmd{0U};
std::atomic<bool> g_wdt_stall_req{false};
std::atomic<bool> g_ota_selftest_req{false};

const char* running_slot_label() noexcept {
    const esp_partition_t* part = esp_ota_get_running_partition();
    if (part == nullptr) {
        return "none";
    }
    if (part->subtype == ESP_PARTITION_SUBTYPE_APP_OTA_0) {
        return "ota_0";
    }
    if (part->subtype == ESP_PARTITION_SUBTYPE_APP_OTA_1) {
        return "ota_1";
    }
    return "other";
}

void ensure_initial_boot_health_record() noexcept {
    if (!hal_nvm_is_valid(&g_hal.nvm)) {
        return;
    }
    uint8_t existing[embedded::core::kBootHealthSerializedBytes]{};
    size_t read_len = 0U;
    const hal_status_t read_st = g_hal.nvm.read_record(g_hal.nvm.ctx, HAL_NVM_BOOT_HEALTH_RECORD_ID,
                                                       existing, sizeof(existing), &read_len);
    if (read_st != HAL_ERR_NOT_READY) {
        /* Leave existing (valid or corrupted) records intact for SafetySupervisor. */
        return;
    }
    const embedded::core::BootHealthRecord seed{0U, 1U, 0U};
    uint8_t encoded[embedded::core::kBootHealthSerializedBytes]{};
    if (!hal_status_is_ok(embedded::core::serialize_boot_record(seed, encoded, sizeof(encoded)))) {
        ESP_LOGE(kTag, "Failed to encode initial boot_nvm record");
        return;
    }
    const hal_status_t wr_st = g_hal.nvm.write_record(g_hal.nvm.ctx, HAL_NVM_BOOT_HEALTH_RECORD_ID,
                                                      encoded, sizeof(encoded), 500U);
    if (hal_status_is_ok(wr_st)) {
        ESP_LOGI(kTag, "Seeded initial boot_nvm health record on fresh flash");
    } else {
        ESP_LOGE(kTag, "Failed to seed initial boot_nvm record: %d", static_cast<int>(wr_st));
    }
}

#if defined(CONFIG_VF_OTA_ROLE_MASTER)
bool resolve_ipv4_endpoint(const char* host_str,
                           uint16_t port,
                           uint16_t fallback_port,
                           vf_doip_endpoint_t& out_ep) noexcept {
    const uint16_t eff_port = (port > 0U) ? port : fallback_port;
    std::memset(&out_ep, 0, sizeof(out_ep));
    out_ep.ip_len = 4U;
    out_ep.port = eff_port;

    if ((host_str != nullptr) && (host_str[0] != '\0')) {
        struct in_addr addr {};
        if (inet_pton(AF_INET, host_str, &addr) == 1) {
            std::memcpy(out_ep.ip_bytes, &addr.s_addr, 4U);
            return true;
        }
        struct addrinfo hints {};
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_STREAM;
        struct addrinfo* res = nullptr;
        if ((getaddrinfo(host_str, nullptr, &hints, &res) == 0) && (res != nullptr)) {
            const auto* sin = reinterpret_cast<const struct sockaddr_in*>(res->ai_addr);
            std::memcpy(out_ep.ip_bytes, &sin->sin_addr.s_addr, 4U);
            freeaddrinfo(res);
            return true;
        }
        if (res != nullptr) {
            freeaddrinfo(res);
        }
    }

    /* Broadcast fallback keeps OtaMaster::init() valid prior to NVS provisioning. */
    out_ep.ip_bytes[0] = 0xFFU;
    out_ep.ip_bytes[1] = 0xFFU;
    out_ep.ip_bytes[2] = 0xFFU;
    out_ep.ip_bytes[3] = 0xFFU;
    return false;
}
#endif

void build_runtime_config(vf_esp32c3_runtime_config_t& out_cfg) noexcept {
    std::memset(&out_cfg, 0, sizeof(out_cfg));
#if defined(CONFIG_VF_OTA_ROLE_MASTER)
    out_cfg.role = VF_ESP32C3_ROLE_MASTER;
#else
    out_cfg.role = VF_ESP32C3_ROLE_AGENT;
#endif
#if defined(CONFIG_VF_OTA_WIFI_MODE_SOFTAP)
    out_cfg.wifi_mode = VF_ESP32C3_WIFI_SOFTAP;
#else
    out_cfg.wifi_mode = VF_ESP32C3_WIFI_STA;
#endif
#if defined(CONFIG_VF_OTA_REQUIRE_TLS)
    out_cfg.require_tls = true;
#else
    out_cfg.require_tls = false;
#endif
#if defined(CONFIG_VF_OTA_ALLOW_EFUSE_BURN)
    out_cfg.allow_efuse_burn = true;
#else
    out_cfg.allow_efuse_burn = false;
#endif
#if defined(CONFIG_VF_OTA_WOKWI_SIM)
    out_cfg.wokwi_sim_mode = true;
#else
    out_cfg.wokwi_sim_mode = false;
#endif
    out_cfg.doip_udp_port = static_cast<uint16_t>(CONFIG_VF_OTA_DOIP_UDP_PORT);
    out_cfg.doip_tcp_port = static_cast<uint16_t>(CONFIG_VF_OTA_DOIP_TCP_PORT);
    out_cfg.target_port = static_cast<uint16_t>(
        (CONFIG_VF_OTA_TARGET_PORT > 0) ? CONFIG_VF_OTA_TARGET_PORT : CONFIG_VF_OTA_DOIP_TCP_PORT);
    out_cfg.wdt_timeout_ms = static_cast<uint32_t>(CONFIG_VF_OTA_WDT_TIMEOUT_MS);
    std::strncpy(out_cfg.target_host, CONFIG_VF_OTA_TARGET_HOST, sizeof(out_cfg.target_host) - 1U);
    std::strncpy(out_cfg.campaign_base_url, CONFIG_VF_OTA_CAMPAIGN_URL,
                 sizeof(out_cfg.campaign_base_url) - 1U);
}

void on_console_status(vf_console_status_snapshot_t* out_snap) noexcept {
    if (out_snap == nullptr) {
        return;
    }
    std::memset(out_snap, 0, sizeof(*out_snap));
    out_snap->active_slot = running_slot_label();
#if defined(CONFIG_VF_OTA_REQUIRE_TLS)
    out_snap->tls_required = true;
#else
    out_snap->tls_required = false;
#endif
    out_snap->wifi_connected = vf_wifi_mgr_is_connected();

#if defined(CONFIG_VF_OTA_ROLE_MASTER)
    out_snap->role_name = "OtaMaster";
    const auto tel = g_master.telemetry();
    out_snap->fsm_state = static_cast<uint32_t>(tel.state);
    out_snap->sup_state = static_cast<uint32_t>(g_master.supervisor_state());
    out_snap->last_code = static_cast<uint32_t>(tel.abort_reason);
    out_snap->bytes_done = tel.bytes_sent;
    out_snap->bytes_total = tel.total_image_bytes;
#else
    out_snap->role_name = "EcuOtaAgent";
    const auto tel = g_agent.telemetry();
    out_snap->fsm_state = static_cast<uint32_t>(tel.state);
    out_snap->sup_state = static_cast<uint32_t>(g_agent.supervisor_state());
    out_snap->last_code = static_cast<uint32_t>(tel.last_nrc);
    out_snap->bytes_done = tel.bytes_received;
    out_snap->bytes_total = tel.expected_image_bytes;
#endif
}

void on_console_ota_action(uint32_t action) noexcept {
    g_ota_cmd.store(action, std::memory_order_release);
}

void on_console_wdt_stall() noexcept {
    g_wdt_stall_req.store(true, std::memory_order_release);
}

void on_console_ota_selftest() noexcept {
    g_ota_selftest_req.store(true, std::memory_order_release);
}

#if !defined(CONFIG_VF_OTA_ROLE_MASTER)
void run_agent_loop(const vf_esp32c3_runtime_config_t& rcfg) noexcept {
    vinfast::ota::EcuOtaAgentHal hal{};
    hal.clock = &g_hal.clock;
    hal.watchdog = &g_hal.watchdog;
    hal.nvm = &g_hal.nvm;
    hal.doip_transport = &g_hal.doip_transport;
    hal.flash_bank = &g_hal.flash_bank;
    hal.crypto = &g_hal.crypto;
    hal.vehicle_state = &g_hal.vehicle_state;

    vinfast::ota::EcuOtaAgentConfig cfg{};
    cfg.ecu_logical_addr = static_cast<uint16_t>(CONFIG_VF_OTA_ECU_LOGICAL_ADDR);
    cfg.allowed_tester_addr = static_cast<uint16_t>(CONFIG_VF_OTA_TESTER_LOGICAL_ADDR);
    cfg.require_tls = rcfg.require_tls;
    cfg.supervisor_config.wdt_timeout_ms = rcfg.wdt_timeout_ms;
    std::memcpy(cfg.vin, "VFOTAESP32C3POC01", vinfast::ota::kDoipVinBytes);
    std::memcpy(cfg.eid, "\x02\x00\x00\x00\x01\x00", vinfast::ota::kDoipEidBytes);
    std::memcpy(cfg.gid, "\x02\x00\x00\x00\x00\x01", vinfast::ota::kDoipGidBytes);

    ensure_initial_boot_health_record();
    if (!hal_status_is_ok(g_agent.init(hal, cfg))) {
        ESP_LOGE(kTag, "EcuOtaAgent init failed");
        for (;;) {
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
    }
    const hal_status_t confirm_st = g_agent.confirm_post_boot_health();
    ESP_LOGI(kTag, "EcuOtaAgent ready (slot=%s tls=%d confirm=%d)", running_slot_label(),
             rcfg.require_tls ? 1 : 0, static_cast<int>(confirm_st));

    for (;;) {
        if (g_wdt_stall_req.load(std::memory_order_acquire)) {
            ESP_LOGW(kTag, "Entering deliberate TWDT stall (Wokwi test)");
            for (;;) {
                vTaskDelay(pdMS_TO_TICKS(500));
            }
        }
#if defined(CONFIG_VF_OTA_WOKWI_SIM)
        if (g_ota_selftest_req.exchange(false, std::memory_order_acq_rel)) {
            vinfast::ota::run_wokwi_ota_multiphase_selftest(g_agent, g_hal);
        }
#endif
        (void)g_agent.poll_once(100U);
        (void)g_agent.tick();
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}
#else
void run_master_loop(const vf_esp32c3_runtime_config_t& rcfg) noexcept {
    vinfast::ota::OtaMasterHal hal{};
    hal.clock = &g_hal.clock;
    hal.watchdog = &g_hal.watchdog;
    hal.nvm = &g_hal.nvm;
    hal.doip_transport = &g_hal.doip_transport;
    hal.crypto = &g_hal.crypto;
    hal.vehicle_state = &g_hal.vehicle_state;
    hal.campaign_source = &g_hal.campaign_source;

    vinfast::ota::OtaMasterConfig cfg{};
    cfg.tester_logical_addr = static_cast<uint16_t>(CONFIG_VF_OTA_TESTER_LOGICAL_ADDR);
    cfg.target_ecu_logical_addr = static_cast<uint16_t>(CONFIG_VF_OTA_ECU_LOGICAL_ADDR);
    cfg.require_tls = rcfg.require_tls;
    cfg.supervisor_config.wdt_timeout_ms = rcfg.wdt_timeout_ms;

    char host[VF_ESP32C3_HOST_MAX_LEN]{};
    std::strncpy(host, rcfg.target_host, sizeof(host) - 1U);
    (void)vf_nvs_prov_get_str(VF_ESP32C3_NVS_NS_NET, "target_host", host, sizeof(host));
    uint16_t port = rcfg.target_port;
    (void)vf_nvs_prov_get_u16(VF_ESP32C3_NVS_NS_NET, "target_port", &port);
    const bool resolved =
        resolve_ipv4_endpoint(host, port, rcfg.doip_tcp_port, cfg.target_endpoint);

    ensure_initial_boot_health_record();
    if (!hal_status_is_ok(g_master.init(hal, cfg))) {
        ESP_LOGE(kTag, "OtaMaster init failed");
        for (;;) {
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
    }
    ESP_LOGI(kTag, "OtaMaster ready (slot=%s tls=%d target=%s:%u)", running_slot_label(),
             rcfg.require_tls ? 1 : 0, resolved ? host : "255.255.255.255",
             static_cast<unsigned>(cfg.target_endpoint.port));

    for (;;) {
        if (g_wdt_stall_req.load(std::memory_order_acquire)) {
            ESP_LOGW(kTag, "Entering deliberate TWDT stall (Wokwi test)");
            for (;;) {
                vTaskDelay(pdMS_TO_TICKS(500));
            }
        }
        const uint32_t cmd = g_ota_cmd.exchange(0U, std::memory_order_acq_rel);
        if (cmd == 1U) {
            const hal_status_t st = g_master.start_campaign();
            ESP_LOGI(kTag, "start_campaign -> %d", static_cast<int>(st));
        } else if (cmd == 2U) {
            const hal_status_t st = g_master.abort(vinfast::ota::OtaAbortReason::kUserAbort);
            ESP_LOGI(kTag, "abort -> %d", static_cast<int>(st));
        }
        (void)g_master.step();
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}
#endif

void vinfast_ota_task(void* arg) noexcept {
    const auto* rcfg = static_cast<const vf_esp32c3_runtime_config_t*>(arg);
    if (rcfg == nullptr) {
        vTaskDelete(nullptr);
        return;
    }
#if defined(CONFIG_VF_OTA_ROLE_MASTER)
    run_master_loop(*rcfg);
#else
    run_agent_loop(*rcfg);
#endif
}

vf_esp32c3_runtime_config_t g_runtime_cfg{};

}  // namespace

extern "C" void app_main(void) {
    build_runtime_config(g_runtime_cfg);
    ESP_LOGI(kTag, "Booting vinfast_ota_esp32c3 (reset_reason=%d role=%d wokwi=%d)",
             static_cast<int>(esp_reset_reason()), static_cast<int>(g_runtime_cfg.role),
             g_runtime_cfg.wokwi_sim_mode ? 1 : 0);

    const hal_status_t wifi_st =
        vf_wifi_mgr_start(g_runtime_cfg.wifi_mode, g_runtime_cfg.wokwi_sim_mode, 15000U);
    if (!hal_status_is_ok(wifi_st)) {
        ESP_LOGW(kTag, "Wi-Fi start returned %d (continuing so console CLI can provision)",
                 static_cast<int>(wifi_st));
    }

    const hal_status_t hal_st = vf_esp32c3_hal_init(&g_runtime_cfg, &g_hal);
    if (!hal_status_is_ok(hal_st)) {
        ESP_LOGE(kTag, "vf_esp32c3_hal_init failed: %d", static_cast<int>(hal_st));
    }

    const vf_console_hooks_t hooks = {
        .get_status = on_console_status,
        .ota_action = on_console_ota_action,
        .request_wdt_stall = on_console_wdt_stall,
        .request_ota_selftest = on_console_ota_selftest,
    };
    const hal_status_t con_st = vf_console_start(&hooks);
    if (!hal_status_is_ok(con_st)) {
        ESP_LOGE(kTag, "vf_console_start failed: %d", static_cast<int>(con_st));
    }

    if (hal_status_is_ok(hal_st)) {
        const BaseType_t created =
            xTaskCreate(vinfast_ota_task, "vinfast_ota", VF_ESP32C3_TASK_STACK_BYTES,
                        &g_runtime_cfg, kOtaTaskPriority, nullptr);
        if (created != pdPASS) {
            ESP_LOGE(kTag, "Failed to create vinfast_ota task");
        }
    }
}
