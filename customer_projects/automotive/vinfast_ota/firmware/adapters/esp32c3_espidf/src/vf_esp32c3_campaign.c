/**
 * @file vf_esp32c3_campaign.c
 * @brief ESP-IDF v5.4.5 HTTP/HTTPS Range-GET OTA campaign source adapter (REQ-108).
 *
 * Captures Content-Range via HTTP_EVENT_ON_HEADER because ESP-IDF v5.4.5
 * esp_http_client has no SAVE_RESPONSE_HEADERS Kconfig option.
 */

#ifdef ESP_PLATFORM

#include <string.h>
#include <strings.h>

#include "esp32c3_espidf/vf_esp32c3_config.h"
#include "esp32c3_espidf/vf_http_range_helper.h"
#include "esp_http_client.h"
#include "vf_esp32c3_internal.h"
#include "vf_esp32c3_nvs_prov.h"
#include "vinfast_ota_hal/vf_hal_campaign_source.h"

typedef struct vf_http_capture_s {
    char content_range[VF_HTTP_RANGE_HEADER_MAX_BYTES];
    bool has_content_range;
} vf_http_capture_t;

static char s_base_url[VF_ESP32C3_URL_MAX_LEN];
static uint8_t s_ca_pem[VF_PROV_PEM_MAX_BYTES];

static uint32_t read_be32(const uint8_t* src) {
    return ((uint32_t)src[0] << 24U) | ((uint32_t)src[1] << 16U) | ((uint32_t)src[2] << 8U) |
           (uint32_t)src[3];
}

static uint16_t read_be16(const uint8_t* src) {
    return (uint16_t)(((uint16_t)src[0] << 8U) | (uint16_t)src[1]);
}

static uint32_t crc32_ieee(const uint8_t* data, size_t len) {
    uint32_t crc = 0xFFFFFFFFU;
    for (size_t i = 0U; i < len; ++i) {
        crc ^= (uint32_t)data[i];
        for (uint32_t bit = 0U; bit < 8U; ++bit) {
            const uint32_t mask = (crc & 1U) ? 0xEDB88320U : 0U;
            crc = (crc >> 1U) ^ mask;
        }
    }
    return ~crc;
}

static hal_status_t decode_manifest_c(const uint8_t* data,
                                      size_t data_len,
                                      vf_ota_manifest_t* out_manifest) {
    if ((data == NULL) || (data_len != VF_OTA_MANIFEST_SERIALIZED_BYTES) ||
        (out_manifest == NULL)) {
        return HAL_ERR_INVALID_ARG;
    }
    const uint32_t expected_crc = read_be32(&data[116]);
    if (crc32_ieee(data, 116U) != expected_crc) {
        return HAL_ERR_CRC;
    }
    vf_ota_manifest_t parsed = {0};
    parsed.magic = read_be32(&data[0]);
    parsed.manifest_version = read_be16(&data[4]);
    parsed.target_ecu_logical_addr = read_be16(&data[6]);
    parsed.image_size_bytes = read_be32(&data[8]);
    parsed.security_version = read_be32(&data[12]);
    parsed.signature_len = read_be16(&data[16]);
    parsed.reserved = read_be16(&data[18]);
    memcpy(parsed.sha256, &data[20], VF_CRYPTO_SHA256_BYTES);
    memcpy(parsed.signature, &data[52], VF_CRYPTO_SIG_MAX_BYTES);
    parsed.header_crc32 = expected_crc;
    if (!vf_ota_manifest_is_well_formed(&parsed)) {
        return HAL_ERR_INVALID_ARG;
    }
    *out_manifest = parsed;
    return HAL_OK;
}

static esp_err_t http_event_cb(esp_http_client_event_t* evt) {
    if ((evt == NULL) || (evt->user_data == NULL)) {
        return ESP_OK;
    }
    if ((evt->event_id == HTTP_EVENT_ON_HEADER) && (evt->header_key != NULL) &&
        (evt->header_value != NULL)) {
        if (strcasecmp(evt->header_key, "Content-Range") == 0) {
            vf_http_capture_t* cap = (vf_http_capture_t*)evt->user_data;
            const size_t vlen = strlen(evt->header_value);
            if (vlen < sizeof(cap->content_range)) {
                memcpy(cap->content_range, evt->header_value, vlen + 1U);
                cap->has_content_range = true;
            }
        }
    }
    return ESP_OK;
}

static hal_status_t open_http_client(const char* url,
                                     uint32_t timeout_ms,
                                     vf_http_capture_t* capture,
                                     esp_http_client_handle_t* out_client) {
    const bool is_https = (strncmp(url, "https://", 8U) == 0);
    size_t ca_len = 0U;
    esp_http_client_config_t cfg = {0};
    cfg.url = url;
    cfg.timeout_ms = (int)timeout_ms;
    cfg.event_handler = http_event_cb;
    cfg.user_data = capture;
    cfg.disable_auto_redirect = true;
    cfg.buffer_size = 1024;
    cfg.buffer_size_tx = 512;

    if (is_https) {
        const hal_status_t st = vf_nvs_prov_get_blob(VF_ESP32C3_NVS_NS_SEC, "ca_cert_pem", s_ca_pem,
                                                     sizeof(s_ca_pem) - 1U, &ca_len);
        if (!hal_status_is_ok(st) || (ca_len == 0U)) {
            return HAL_ERR_NOT_READY;
        }
        s_ca_pem[ca_len] = '\0';
        cfg.cert_pem = (const char*)s_ca_pem;
    }

    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (client == NULL) {
        return HAL_ERR_IO;
    }
    *out_client = client;
    return HAL_OK;
}

static hal_status_t campaign_get_manifest(void* ctx,
                                          vf_ota_manifest_t* out_manifest,
                                          uint32_t timeout_ms) {
    (void)ctx;
    if ((out_manifest == NULL) || (timeout_ms == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    if (s_base_url[0] == '\0') {
        return HAL_ERR_NOT_READY;
    }
    char url[VF_HTTP_URL_JOIN_MAX_BYTES];
    const hal_status_t url_st = vf_http_build_url(s_base_url, "manifest.bin", url, sizeof(url));
    if (!hal_status_is_ok(url_st)) {
        return url_st;
    }

    vf_http_capture_t cap = {0};
    esp_http_client_handle_t client = NULL;
    hal_status_t st = open_http_client(url, timeout_ms, &cap, &client);
    if (!hal_status_is_ok(st)) {
        return st;
    }

    esp_err_t err = esp_http_client_open(client, 0);
    if (err != ESP_OK) {
        (void)esp_http_client_cleanup(client);
        return HAL_ERR_IO;
    }
    const int64_t content_len = esp_http_client_fetch_headers(client);
    const int status = esp_http_client_get_status_code(client);
    if ((status != 200) ||
        ((content_len >= 0) && (content_len != (int64_t)VF_OTA_MANIFEST_SERIALIZED_BYTES))) {
        (void)esp_http_client_close(client);
        (void)esp_http_client_cleanup(client);
        return HAL_ERR_IO;
    }

    uint8_t buf[VF_OTA_MANIFEST_SERIALIZED_BYTES];
    size_t got = 0U;
    while (got < sizeof(buf)) {
        const int n = esp_http_client_read(client, (char*)&buf[got], (int)(sizeof(buf) - got));
        if (n <= 0) {
            break;
        }
        got += (size_t)n;
    }
    (void)esp_http_client_close(client);
    (void)esp_http_client_cleanup(client);
    if (got != sizeof(buf)) {
        return HAL_ERR_IO;
    }
    return decode_manifest_c(buf, got, out_manifest);
}

static hal_status_t campaign_read_chunk(void* ctx,
                                        uint32_t offset,
                                        uint8_t* out_buf,
                                        size_t req_len,
                                        size_t* out_len,
                                        uint32_t timeout_ms) {
    (void)ctx;
    if ((out_buf == NULL) || (out_len == NULL) || (req_len == 0U) ||
        (req_len > VF_CAMPAIGN_MAX_CHUNK_BYTES) || (timeout_ms == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    *out_len = 0U;
    if (s_base_url[0] == '\0') {
        return HAL_ERR_NOT_READY;
    }
    char url[VF_HTTP_URL_JOIN_MAX_BYTES];
    hal_status_t st = vf_http_build_url(s_base_url, "firmware.bin", url, sizeof(url));
    if (!hal_status_is_ok(st)) {
        return st;
    }
    char range_hdr[VF_HTTP_RANGE_HEADER_MAX_BYTES];
    st = vf_http_format_range_header(offset, req_len, range_hdr, sizeof(range_hdr));
    if (!hal_status_is_ok(st)) {
        return st;
    }

    vf_http_capture_t cap = {0};
    esp_http_client_handle_t client = NULL;
    st = open_http_client(url, timeout_ms, &cap, &client);
    if (!hal_status_is_ok(st)) {
        return st;
    }
    (void)esp_http_client_set_header(client, "Range", range_hdr);
    esp_err_t err = esp_http_client_open(client, 0);
    if (err != ESP_OK) {
        (void)esp_http_client_cleanup(client);
        return HAL_ERR_IO;
    }
    const int64_t content_len = esp_http_client_fetch_headers(client);
    const int status = esp_http_client_get_status_code(client);

    size_t expected = 0U;
    st = vf_http_validate_range_response(status, offset, req_len,
                                         cap.has_content_range ? cap.content_range : NULL,
                                         content_len, &expected);
    if (!hal_status_is_ok(st)) {
        (void)esp_http_client_close(client);
        (void)esp_http_client_cleanup(client);
        return st;
    }

    size_t got = 0U;
    while (got < expected) {
        const int n = esp_http_client_read(client, (char*)&out_buf[got], (int)(expected - got));
        if (n <= 0) {
            break;
        }
        got += (size_t)n;
    }
    (void)esp_http_client_close(client);
    (void)esp_http_client_cleanup(client);
    if (got != expected) {
        return HAL_ERR_IO;
    }
    *out_len = got;
    return HAL_OK;
}

hal_status_t vf_esp32c3_campaign_set_base_url(const char* url) {
    if (url == NULL) {
        return HAL_ERR_INVALID_ARG;
    }
    const size_t len = strlen(url);
    if ((len == 0U) || (len >= sizeof(s_base_url))) {
        return HAL_ERR_INVALID_ARG;
    }
    if ((strncmp(url, "http://", 7U) != 0) && (strncmp(url, "https://", 8U) != 0)) {
        return HAL_ERR_INVALID_ARG;
    }
    memcpy(s_base_url, url, len + 1U);
    return HAL_OK;
}

hal_status_t vf_esp32c3_campaign_bind(const vf_esp32c3_runtime_config_t* cfg,
                                      vf_hal_campaign_source_if_t* out_campaign) {
    if ((cfg == NULL) || (out_campaign == NULL)) {
        return HAL_ERR_INVALID_ARG;
    }
    s_base_url[0] = '\0';
    if (cfg->campaign_base_url[0] != '\0') {
        const hal_status_t st = vf_esp32c3_campaign_set_base_url(cfg->campaign_base_url);
        if (!hal_status_is_ok(st)) {
            return st;
        }
    }
    out_campaign->ctx = NULL;
    out_campaign->get_manifest = campaign_get_manifest;
    out_campaign->read_chunk = campaign_read_chunk;
    return HAL_OK;
}

#endif /* ESP_PLATFORM */
