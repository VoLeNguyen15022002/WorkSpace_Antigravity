/**
 * @file vf_esp32c3_hal_stub.c
 * @brief Host-compilable ESP32-C3 ESP-IDF v5.3/v5.4 LTS HAL adapter stub.
 *
 * No ESP-IDF headers or register addresses are assumed on host builds.
 * Replace each TODO(esp-idf-v5) body after verifying target SDK headers
 * [REQUIRES HARDWARE HIL].
 */

#include <stddef.h>
#include <string.h>

#include "esp32c3_espidf/vf_esp32c3_hal.h"

static hal_status_t stub_udp_send(void* ctx,
                                  const vf_doip_endpoint_t* dest,
                                  const uint8_t* data,
                                  size_t len,
                                  uint32_t timeout_ms) {
    (void)ctx;
    (void)len;
    if ((dest == NULL) || (data == NULL) || (timeout_ms == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(esp-idf-v5): Implement lwIP UDP send on port 13400. */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_udp_recv(void* ctx,
                                  vf_doip_endpoint_t* out_src,
                                  uint8_t* out_buf,
                                  size_t buf_cap,
                                  size_t* out_len,
                                  uint32_t timeout_ms) {
    (void)ctx;
    (void)buf_cap;
    (void)timeout_ms;
    if ((out_src == NULL) || (out_buf == NULL) || (out_len == NULL)) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(esp-idf-v5): Implement lwIP UDP recv with SO_RCVTIMEO. */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_tcp_connect(void* ctx,
                                     const vf_doip_endpoint_t* dest,
                                     bool use_tls,
                                     uint32_t timeout_ms) {
    (void)ctx;
    (void)use_tls;
    if ((dest == NULL) || (timeout_ms == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(esp-idf-v5): Implement lwIP TCP (13400) or esp-tls (3496) connect. */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_tcp_accept(void* ctx, vf_doip_endpoint_t* out_peer, uint32_t timeout_ms) {
    (void)ctx;
    (void)timeout_ms;
    if (out_peer == NULL) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(esp-idf-v5): Implement TCP / TLS accept with bounded timeout. */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_tcp_send(void* ctx, const uint8_t* data, size_t len, uint32_t timeout_ms) {
    (void)ctx;
    (void)len;
    if ((data == NULL) || (timeout_ms == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(esp-idf-v5): Implement TCP / mbedTLS bounded send. */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_tcp_recv(
    void* ctx, uint8_t* out_buf, size_t buf_cap, size_t* out_len, uint32_t timeout_ms) {
    (void)ctx;
    (void)buf_cap;
    (void)timeout_ms;
    if ((out_buf == NULL) || (out_len == NULL)) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(esp-idf-v5): Implement TCP / mbedTLS bounded recv. */
    return HAL_ERR_UNSUPPORTED;
}

static void stub_tcp_close(void* ctx) {
    (void)ctx;
    /* TODO(esp-idf-v5): Close active lwIP socket / TLS context. */
}

static bool stub_is_tls_active(void* ctx) {
    (void)ctx;
    /* TODO(esp-idf-v5): Return true only when mutual-TLS session is active. */
    return false;
}

static hal_status_t stub_get_active_slot(void* ctx, vf_flash_slot_t* out_slot) {
    (void)ctx;
    if (out_slot == NULL) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(esp-idf-v5): Query esp_ota_get_running_partition(). */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_get_inactive_info(void* ctx, vf_flash_slot_info_t* out_info) {
    (void)ctx;
    if (out_info == NULL) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(esp-idf-v5): Query esp_ota_get_next_update_partition(NULL). */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_erase_sector(void* ctx,
                                      vf_flash_slot_t slot,
                                      uint32_t offset,
                                      uint32_t timeout_ms) {
    (void)ctx;
    (void)offset;
    if (!vf_flash_slot_is_valid(slot) || (timeout_ms == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(esp-idf-v5): Guard active slot & erase 4096 B sector. */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_write_chunk(void* ctx,
                                     vf_flash_slot_t slot,
                                     uint32_t offset,
                                     const uint8_t* data,
                                     size_t len,
                                     uint32_t timeout_ms) {
    (void)ctx;
    (void)offset;
    (void)len;
    if (!vf_flash_slot_is_valid(slot) || (data == NULL) || (timeout_ms == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(esp-idf-v5): Write bounded chunk into inactive partition. */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_read_chunk(void* ctx,
                                    vf_flash_slot_t slot,
                                    uint32_t offset,
                                    uint8_t* out_buf,
                                    size_t len,
                                    uint32_t timeout_ms) {
    (void)ctx;
    (void)offset;
    (void)len;
    if (!vf_flash_slot_is_valid(slot) || (out_buf == NULL) || (timeout_ms == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(esp-idf-v5): Read bounded chunk from flash partition. */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_set_pending_slot(void* ctx,
                                          vf_flash_slot_t slot,
                                          uint32_t image_size,
                                          uint32_t security_version,
                                          uint32_t timeout_ms) {
    (void)ctx;
    (void)image_size;
    (void)security_version;
    if (!vf_flash_slot_is_valid(slot) || (timeout_ms == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(esp-idf-v5): Call esp_ota_set_boot_partition() after verification. */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_confirm_running_slot(void* ctx, uint32_t timeout_ms) {
    (void)ctx;
    if (timeout_ms == 0U) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(esp-idf-v5): Call esp_ota_mark_app_valid_cancel_rollback(). */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_request_rollback(void* ctx, uint32_t timeout_ms) {
    (void)ctx;
    if (timeout_ms == 0U) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(esp-idf-v5): Call esp_ota_mark_app_invalid_rollback_and_reboot(). */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_get_min_sec_ver(void* ctx, uint32_t* out_min_version) {
    (void)ctx;
    if (out_min_version == NULL) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(esp-idf-v5): Read OTP eFuse anti-rollback security version. */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_commit_sec_ver(void* ctx, uint32_t new_version, uint32_t timeout_ms) {
    (void)ctx;
    (void)new_version;
    if (timeout_ms == 0U) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(esp-idf-v5): Bump OTP eFuse SECURE_VERSION ONLY on confirmed security releases. */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_trigger_reset(void* ctx) {
    (void)ctx;
    /* TODO(esp-idf-v5): Call esp_restart(). */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_get_random(void* ctx, uint8_t* out_buf, size_t len) {
    (void)ctx;
    (void)len;
    if (out_buf == NULL) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(esp-idf-v5): Call esp_fill_random(). */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_sha256_init(void* ctx, vf_sha256_ctx_t* hash_ctx) {
    (void)ctx;
    if (hash_ctx == NULL) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(esp-idf-v5): Init mbedtls_sha256_context inside opaque storage. */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_sha256_update(void* ctx,
                                       vf_sha256_ctx_t* hash_ctx,
                                       const uint8_t* data,
                                       size_t len) {
    (void)ctx;
    (void)len;
    if ((hash_ctx == NULL) || (data == NULL)) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(esp-idf-v5): Call mbedtls_sha256_update(). */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_sha256_final(void* ctx,
                                      vf_sha256_ctx_t* hash_ctx,
                                      uint8_t out_digest[VF_CRYPTO_SHA256_BYTES]) {
    (void)ctx;
    if ((hash_ctx == NULL) || (out_digest == NULL)) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(esp-idf-v5): Call mbedtls_sha256_finish(). */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_verify_sig(void* ctx,
                                    const uint8_t digest[VF_CRYPTO_SHA256_BYTES],
                                    const uint8_t* sig,
                                    size_t sig_len) {
    (void)ctx;
    (void)sig_len;
    if ((digest == NULL) || (sig == NULL)) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(esp-idf-v5): Verify ECDSA-P256 / RSA-PSS signature using pinned public key. */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_compute_key(void* ctx,
                                     const uint8_t seed[VF_CRYPTO_SEED_BYTES],
                                     uint8_t out_key[VF_CRYPTO_KEY_BYTES]) {
    (void)ctx;
    if ((seed == NULL) || (out_key == NULL)) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(esp-idf-v5): Compute HMAC-SHA256 challenge response from HSM/NVS key. */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_read_vehicle_state(void* ctx,
                                            vf_vehicle_state_t* out_state,
                                            uint32_t timeout_ms) {
    (void)ctx;
    if ((out_state == NULL) || (timeout_ms == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(esp-idf-v5): Read validated vehicle telemetry snapshot. */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_get_manifest(void* ctx,
                                      vf_ota_manifest_t* out_manifest,
                                      uint32_t timeout_ms) {
    (void)ctx;
    if ((out_manifest == NULL) || (timeout_ms == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(esp-idf-v5): Fetch signed manifest from campaign source. */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_campaign_read_chunk(void* ctx,
                                             uint32_t offset,
                                             uint8_t* out_buf,
                                             size_t req_len,
                                             size_t* out_len,
                                             uint32_t timeout_ms) {
    (void)ctx;
    (void)offset;
    (void)req_len;
    if ((out_buf == NULL) || (out_len == NULL) || (timeout_ms == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(esp-idf-v5): Stream bounded chunk (<= 1024 B) from backend/source. */
    return HAL_ERR_UNSUPPORTED;
}

hal_status_t vf_esp32c3_hal_stub_init(vf_esp32c3_hal_bundle_t* out_bundle) {
    if (out_bundle == NULL) {
        return HAL_ERR_INVALID_ARG;
    }
    memset(out_bundle, 0, sizeof(*out_bundle));

    out_bundle->doip_transport.udp_send = stub_udp_send;
    out_bundle->doip_transport.udp_recv = stub_udp_recv;
    out_bundle->doip_transport.tcp_connect = stub_tcp_connect;
    out_bundle->doip_transport.tcp_accept = stub_tcp_accept;
    out_bundle->doip_transport.tcp_send = stub_tcp_send;
    out_bundle->doip_transport.tcp_recv = stub_tcp_recv;
    out_bundle->doip_transport.tcp_close = stub_tcp_close;
    out_bundle->doip_transport.is_tls_active = stub_is_tls_active;

    out_bundle->flash_bank.get_active_slot = stub_get_active_slot;
    out_bundle->flash_bank.get_inactive_slot_info = stub_get_inactive_info;
    out_bundle->flash_bank.erase_sector = stub_erase_sector;
    out_bundle->flash_bank.write_chunk = stub_write_chunk;
    out_bundle->flash_bank.read_chunk = stub_read_chunk;
    out_bundle->flash_bank.set_pending_slot = stub_set_pending_slot;
    out_bundle->flash_bank.confirm_running_slot = stub_confirm_running_slot;
    out_bundle->flash_bank.request_rollback = stub_request_rollback;
    out_bundle->flash_bank.get_min_security_version = stub_get_min_sec_ver;
    out_bundle->flash_bank.commit_security_version = stub_commit_sec_ver;
    out_bundle->flash_bank.trigger_reset = stub_trigger_reset;

    out_bundle->crypto.get_random = stub_get_random;
    out_bundle->crypto.sha256_init = stub_sha256_init;
    out_bundle->crypto.sha256_update = stub_sha256_update;
    out_bundle->crypto.sha256_final = stub_sha256_final;
    out_bundle->crypto.verify_signature = stub_verify_sig;
    out_bundle->crypto.compute_security_key = stub_compute_key;
    out_bundle->crypto.verify_auth_token = NULL;

    out_bundle->vehicle_state.read_snapshot = stub_read_vehicle_state;

    out_bundle->campaign_source.get_manifest = stub_get_manifest;
    out_bundle->campaign_source.read_chunk = stub_campaign_read_chunk;

    return HAL_OK;
}
