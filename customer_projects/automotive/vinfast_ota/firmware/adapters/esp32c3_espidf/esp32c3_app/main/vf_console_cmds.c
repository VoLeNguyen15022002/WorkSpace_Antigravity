/**
 * @file vf_console_cmds.c
 * @brief Console CLI for vehicle state, NVS provisioning, OTA control, and Wokwi tests.
 *
 * Supports dual console backends via sdkconfig:
 * - USB Serial/JTAG (physical ESP32-C3 bench default)
 * - UART0 (Wokwi pre-silicon simulation overlay)
 * Pins GPIO2/8/9 and GPIO11-17 remain untouched.
 */

#include "vf_console_cmds.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp32c3_espidf/vf_esp32c3_config.h"
#include "esp_console.h"
#include "esp_ota_ops.h"
#include "mbedtls/platform_util.h"
#include "sdkconfig.h"
#include "vf_esp32c3_internal.h"
#include "vf_esp32c3_nvs_prov.h"

static vf_console_hooks_t s_hooks = {0};

static int hex_nibble(char ch) {
    if ((ch >= '0') && (ch <= '9')) {
        return ch - '0';
    }
    if ((ch >= 'a') && (ch <= 'f')) {
        return (ch - 'a') + 10;
    }
    if ((ch >= 'A') && (ch <= 'F')) {
        return (ch - 'A') + 10;
    }
    return -1;
}

static bool parse_hex_bytes(const char* hex, uint8_t* out_buf, size_t expected_bytes) {
    if ((hex == NULL) || (out_buf == NULL) || (strlen(hex) != (expected_bytes * 2U))) {
        return false;
    }
    for (size_t i = 0U; i < expected_bytes; ++i) {
        const int hi = hex_nibble(hex[i * 2U]);
        const int lo = hex_nibble(hex[(i * 2U) + 1U]);
        if ((hi < 0) || (lo < 0)) {
            return false;
        }
        out_buf[i] = (uint8_t)((hi << 4) | lo);
    }
    return true;
}

static bool parse_u16_arg(const char* s, uint16_t* out_val) {
    if ((s == NULL) || (s[0] == '\0') || (out_val == NULL)) {
        return false;
    }
    char* end = NULL;
    const unsigned long v = strtoul(s, &end, 10);
    if ((end == s) || (*end != '\0') || (v == 0UL) || (v > 65535UL)) {
        return false;
    }
    *out_val = (uint16_t)v;
    return true;
}

static int cmd_vf_status(int argc, char** argv) {
    (void)argc;
    (void)argv;
    vf_console_status_snapshot_t snap = {0};
    if (s_hooks.get_status != NULL) {
        s_hooks.get_status(&snap);
    }
    vf_vehicle_state_t vst = {0};
    uint64_t now_ms = 0U;
    const bool vst_ok = hal_status_is_ok(vf_esp32c3_vstate_get_snapshot(&vst, &now_ms));
    const bool safe = vst_ok && vf_vehicle_preconditions_safe(&vst, now_ms);

    printf("role=%s slot=%s fsm=%lu sup=%lu code=%lu progress=%lu/%lu tls=%d wifi=%d vstate=%s\n",
           (snap.role_name != NULL) ? snap.role_name : "unknown",
           (snap.active_slot != NULL) ? snap.active_slot : "unknown", (unsigned long)snap.fsm_state,
           (unsigned long)snap.sup_state, (unsigned long)snap.last_code,
           (unsigned long)snap.bytes_done, (unsigned long)snap.bytes_total,
           snap.tls_required ? 1 : 0, snap.wifi_connected ? 1 : 0, safe ? "SAFE" : "UNSAFE");
    return 0;
}

static int cmd_vf_state(int argc, char** argv) {
    const hal_status_t st = vf_esp32c3_vstate_apply_cli(argc, (const char* const*)argv);
    if (!hal_status_is_ok(st)) {
        printf(
            "ERR vf_state status=%d (usage: safe | moving | heartbeat on|off | set <spd_x10> "
            "<park|rev|neu|drv> <0|1> <lv_mv>)\n",
            (int)st);
        return 1;
    }
    printf("OK vf_state updated\n");
    return 0;
}

static int cmd_vf_prov(int argc, char** argv) {
    if ((argc < 2) || (argv[1] == NULL)) {
        printf(
            "ERR usage: vf_prov show | wifi <ssid> [pass] | url <url> | target <ip> <port> | "
            "port <udp> <tcp> | key_hex <uds27_key|ota_pub_der> <hex>\n");
        return 1;
    }
    const char* sub = argv[1];
    if (strcmp(sub, "show") == 0) {
        char ssid[VF_PROV_SSID_MAX_BYTES] = {0};
        char url[VF_ESP32C3_URL_MAX_LEN] = {0};
        char host[VF_ESP32C3_HOST_MAX_LEN] = {0};
        uint16_t udp_p = 0U;
        uint16_t tcp_p = 0U;
        uint16_t tgt_p = 0U;
        uint8_t dummy[32];
        size_t len = 0U;
        if (!hal_status_is_ok(
                vf_nvs_prov_get_str(VF_ESP32C3_NVS_NS_NET, "wifi_ssid", ssid, sizeof(ssid)))) {
            ssid[0] = '\0';
        }
        if (!hal_status_is_ok(
                vf_nvs_prov_get_str(VF_ESP32C3_NVS_NS_NET, "camp_url", url, sizeof(url)))) {
            url[0] = '\0';
        }
        if (!hal_status_is_ok(
                vf_nvs_prov_get_str(VF_ESP32C3_NVS_NS_NET, "target_host", host, sizeof(host)))) {
            host[0] = '\0';
        }
        if (!hal_status_is_ok(vf_nvs_prov_get_u16(VF_ESP32C3_NVS_NS_NET, "doip_udp_p", &udp_p))) {
            udp_p = 0U;
        }
        if (!hal_status_is_ok(vf_nvs_prov_get_u16(VF_ESP32C3_NVS_NS_NET, "doip_tcp_p", &tcp_p))) {
            tcp_p = 0U;
        }
        if (!hal_status_is_ok(vf_nvs_prov_get_u16(VF_ESP32C3_NVS_NS_NET, "target_port", &tgt_p))) {
            tgt_p = 0U;
        }
        const bool has_key = hal_status_is_ok(
            vf_nvs_prov_get_blob(VF_ESP32C3_NVS_NS_SEC, "uds27_key", dummy, sizeof(dummy), &len));
        const hal_status_t pub_st =
            vf_nvs_prov_get_blob(VF_ESP32C3_NVS_NS_SEC, "ota_pub_pem", dummy, sizeof(dummy), &len);
        const bool has_pub = hal_status_is_ok(pub_st) || (pub_st == HAL_ERR_INVALID_ARG);
        mbedtls_platform_zeroize(dummy, sizeof(dummy));
        printf("ssid=%s url=%s target=%s:%u ports=%u/%u uds27_key=%s ota_pub=%s\n",
               (ssid[0] != '\0') ? ssid : "<unset>", (url[0] != '\0') ? url : "<unset>",
               (host[0] != '\0') ? host : "<unset>", (unsigned)tgt_p, (unsigned)udp_p,
               (unsigned)tcp_p, has_key ? "present" : "missing", has_pub ? "present" : "missing");
        return 0;
    }
    if ((strcmp(sub, "wifi") == 0) && ((argc == 3) || (argc == 4))) {
        const char* pass = (argc == 4) ? argv[3] : "";
        hal_status_t st = vf_nvs_prov_set_str(VF_ESP32C3_NVS_NS_NET, "wifi_ssid", argv[2]);
        if (hal_status_is_ok(st)) {
            st = vf_nvs_prov_set_str(VF_ESP32C3_NVS_NS_NET, "wifi_pass", pass);
        }
        printf(hal_status_is_ok(st) ? "OK wifi saved (reboot to apply)\n" : "ERR status=%d\n",
               (int)st);
        return hal_status_is_ok(st) ? 0 : 1;
    }
    if ((strcmp(sub, "url") == 0) && (argc == 3)) {
        hal_status_t st = vf_esp32c3_campaign_set_base_url(argv[2]);
        if (hal_status_is_ok(st)) {
            st = vf_nvs_prov_set_str(VF_ESP32C3_NVS_NS_NET, "camp_url", argv[2]);
        }
        printf(hal_status_is_ok(st) ? "OK url saved\n" : "ERR status=%d\n", (int)st);
        return hal_status_is_ok(st) ? 0 : 1;
    }
    if ((strcmp(sub, "target") == 0) && (argc == 4)) {
        uint16_t port = 0U;
        if (!parse_u16_arg(argv[3], &port)) {
            printf("ERR invalid port\n");
            return 1;
        }
        hal_status_t st = vf_nvs_prov_set_str(VF_ESP32C3_NVS_NS_NET, "target_host", argv[2]);
        if (hal_status_is_ok(st)) {
            st = vf_nvs_prov_set_u16(VF_ESP32C3_NVS_NS_NET, "target_port", port);
        }
        printf(hal_status_is_ok(st) ? "OK target saved (reboot to apply)\n" : "ERR status=%d\n",
               (int)st);
        return hal_status_is_ok(st) ? 0 : 1;
    }
    if ((strcmp(sub, "port") == 0) && (argc == 4)) {
        uint16_t udp_p = 0U;
        uint16_t tcp_p = 0U;
        if (!parse_u16_arg(argv[2], &udp_p) || !parse_u16_arg(argv[3], &tcp_p)) {
            printf("ERR invalid ports\n");
            return 1;
        }
        hal_status_t st = vf_nvs_prov_set_u16(VF_ESP32C3_NVS_NS_NET, "doip_udp_p", udp_p);
        if (hal_status_is_ok(st)) {
            st = vf_nvs_prov_set_u16(VF_ESP32C3_NVS_NS_NET, "doip_tcp_p", tcp_p);
        }
        printf(hal_status_is_ok(st) ? "OK ports saved (reboot to apply)\n" : "ERR status=%d\n",
               (int)st);
        return hal_status_is_ok(st) ? 0 : 1;
    }
    if ((strcmp(sub, "key_hex") == 0) && (argc == 4) && (argv[2] != NULL) && (argv[3] != NULL)) {
        if (strcmp(argv[2], "uds27_key") == 0) {
            uint8_t key[VF_CRYPTO_KEY_BYTES];
            if (!parse_hex_bytes(argv[3], key, sizeof(key))) {
                printf("ERR expected 64 hex chars\n");
                return 1;
            }
            const hal_status_t st =
                vf_nvs_prov_set_blob(VF_ESP32C3_NVS_NS_SEC, "uds27_key", key, sizeof(key));
            mbedtls_platform_zeroize(key, sizeof(key));
            printf(hal_status_is_ok(st) ? "OK uds27_key stored\n" : "ERR status=%d\n", (int)st);
            return hal_status_is_ok(st) ? 0 : 1;
        }
        if (strcmp(argv[2], "ota_pub_der") == 0) {
            const size_t hex_len = strlen(argv[3]);
            const size_t byte_len = hex_len / 2U;
            if (((hex_len % 2U) != 0U) || (byte_len < 64U) || (byte_len > 128U)) {
                printf("ERR expected 128..256 hex chars (64..128 bytes DER)\n");
                return 1;
            }
            uint8_t der[128];
            if (!parse_hex_bytes(argv[3], der, byte_len) || (der[0] != 0x30U)) {
                mbedtls_platform_zeroize(der, sizeof(der));
                printf("ERR invalid DER public key hex\n");
                return 1;
            }
            const hal_status_t st =
                vf_nvs_prov_set_blob(VF_ESP32C3_NVS_NS_SEC, "ota_pub_pem", der, byte_len);
            mbedtls_platform_zeroize(der, sizeof(der));
            printf(hal_status_is_ok(st) ? "OK ota_pub_der stored\n" : "ERR status=%d\n", (int)st);
            return hal_status_is_ok(st) ? 0 : 1;
        }
    }
    printf("ERR unknown vf_prov subcommand\n");
    return 1;
}

static int cmd_vf_ota(int argc, char** argv) {
    if ((argc != 2) || (argv[1] == NULL)) {
        printf("ERR usage: vf_ota start | abort | status\n");
        return 1;
    }
    if (strcmp(argv[1], "status") == 0) {
        return cmd_vf_status(argc, argv);
    }
    if (s_hooks.ota_action == NULL) {
        printf("ERR ota action unavailable\n");
        return 1;
    }
    if (strcmp(argv[1], "start") == 0) {
        s_hooks.ota_action(1U);
        printf("OK ota start requested\n");
        return 0;
    }
    if (strcmp(argv[1], "abort") == 0) {
        s_hooks.ota_action(2U);
        printf("OK ota abort requested\n");
        return 0;
    }
    printf("ERR usage: vf_ota start | abort | status\n");
    return 1;
}

#ifdef CONFIG_VF_OTA_WOKWI_SIM
static int cmd_vf_test(int argc, char** argv) {
    if ((argc != 2) || (argv[1] == NULL)) {
        printf("ERR usage: vf_test wdt_stall | rollback | ota_phases\n");
        return 1;
    }
    if (strcmp(argv[1], "wdt_stall") == 0) {
        printf("OK Wokwi TWDT stall requested\n");
        if (s_hooks.request_wdt_stall != NULL) {
            s_hooks.request_wdt_stall();
        }
        return 0;
    }
    if (strcmp(argv[1], "rollback") == 0) {
        printf("OK Wokwi rollback requested\n");
        const esp_err_t err = esp_ota_mark_app_invalid_rollback_and_reboot();
        printf("ERR rollback returned %d\n", (int)err);
        return 1;
    }
    if (strcmp(argv[1], "ota_phases") == 0) {
        if (s_hooks.request_ota_selftest == NULL) {
            printf("ERR ota_phases unavailable\n");
            return 1;
        }
        printf("OK Wokwi multi-phase OTA test requested\n");
        s_hooks.request_ota_selftest();
        return 0;
    }
    printf("ERR usage: vf_test wdt_stall | rollback | ota_phases\n");
    return 1;
}
#endif

static void register_commands(void) {
    const esp_console_cmd_t cmds[] = {
        {.command = "vf_status",
         .help = "Print role, slot, FSM/supervisor state, and preconditions",
         .hint = NULL,
         .func = cmd_vf_status,
         .argtable = NULL},
        {.command = "vf_state",
         .help = "Update bench vehicle state (safe|moving|heartbeat|set)",
         .hint = NULL,
         .func = cmd_vf_state,
         .argtable = NULL},
        {.command = "vf_prov",
         .help = "Provision NVS net/sec config (show|wifi|url|target|port|key_hex)",
         .hint = NULL,
         .func = cmd_vf_prov,
         .argtable = NULL},
        {.command = "vf_ota",
         .help = "Control OTA master campaign (start|abort|status)",
         .hint = NULL,
         .func = cmd_vf_ota,
         .argtable = NULL},
#ifdef CONFIG_VF_OTA_WOKWI_SIM
        {.command = "vf_test",
         .help = "Wokwi-only fault injection/self-test (wdt_stall|rollback|ota_phases)",
         .hint = NULL,
         .func = cmd_vf_test,
         .argtable = NULL},
#endif
    };
    const size_t count = sizeof(cmds) / sizeof(cmds[0]);
    for (size_t i = 0U; i < count; ++i) {
        (void)esp_console_cmd_register(&cmds[i]);
    }
}

hal_status_t vf_console_start(const vf_console_hooks_t* hooks) {
    if (hooks == NULL) {
        return HAL_ERR_INVALID_ARG;
    }
    s_hooks = *hooks;

    esp_console_repl_t* repl = NULL;
    esp_console_repl_config_t repl_cfg = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    repl_cfg.prompt = "vf_ota>";
    repl_cfg.max_cmdline_length = 256;
    repl_cfg.task_stack_size = VF_ESP32C3_CONSOLE_STACK_BYTES;

#if defined(CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG)
    esp_console_dev_usb_serial_jtag_config_t hw_cfg =
        ESP_CONSOLE_DEV_USB_SERIAL_JTAG_CONFIG_DEFAULT();
    const esp_err_t err = esp_console_new_repl_usb_serial_jtag(&hw_cfg, &repl_cfg, &repl);
#else
    esp_console_dev_uart_config_t hw_cfg = ESP_CONSOLE_DEV_UART_CONFIG_DEFAULT();
    const esp_err_t err = esp_console_new_repl_uart(&hw_cfg, &repl_cfg, &repl);
#endif
    if ((err != ESP_OK) || (repl == NULL)) {
        return HAL_ERR_IO;
    }
    (void)esp_console_register_help_command();
    register_commands();
    return (esp_console_start_repl(repl) == ESP_OK) ? HAL_OK : HAL_ERR_IO;
}
