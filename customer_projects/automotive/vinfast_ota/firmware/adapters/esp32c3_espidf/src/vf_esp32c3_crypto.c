/**
 * @file vf_esp32c3_crypto.c
 * @brief ESP-IDF v5.4.5 hardware RNG, SHA-256, ECDSA-P256, and HMAC-SHA256 adapter (REQ-104).
 */

#ifdef ESP_PLATFORM

#include <string.h>

#include "esp32c3_espidf/vf_esp32c3_config.h"
#include "esp_random.h"
#include "mbedtls/md.h"
#include "mbedtls/pk.h"
#include "mbedtls/platform_util.h"
#include "mbedtls/sha256.h"
#include "vf_esp32c3_internal.h"
#include "vf_esp32c3_nvs_prov.h"
#include "vinfast_ota_hal/vf_hal_crypto.h"

_Static_assert(sizeof(mbedtls_sha256_context) <= sizeof(vf_sha256_ctx_t),
               "mbedtls_sha256_context exceeds opaque vf_sha256_ctx_t storage");

static uint8_t s_pubkey_pem[VF_PROV_PUBKEY_PEM_MAX_BYTES];

static size_t encode_asn1_integer(const uint8_t raw[32], uint8_t* out) {
    size_t start = 0U;
    while ((start < 31U) && (raw[start] == 0U)) {
        ++start;
    }
    const bool need_pad = (raw[start] & 0x80U) != 0U;
    const size_t body_len = (32U - start) + (need_pad ? 1U : 0U);
    size_t pos = 0U;
    out[pos++] = 0x02U;
    out[pos++] = (uint8_t)body_len;
    if (need_pad) {
        out[pos++] = 0x00U;
    }
    memcpy(&out[pos], &raw[start], 32U - start);
    pos += (32U - start);
    return pos;
}

static size_t raw64_to_ecdsa_der(const uint8_t raw[64], uint8_t out_der[80]) {
    uint8_t seq_body[76];
    const size_t r_len = encode_asn1_integer(&raw[0], &seq_body[0]);
    const size_t s_len = encode_asn1_integer(&raw[32], &seq_body[r_len]);
    const size_t total = r_len + s_len;
    out_der[0] = 0x30U;
    out_der[1] = (uint8_t)total;
    memcpy(&out_der[2], seq_body, total);
    return 2U + total;
}

static hal_status_t crypto_get_random(void* ctx, uint8_t* out_buf, size_t len) {
    (void)ctx;
    if ((out_buf == NULL) || (len == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    esp_fill_random(out_buf, len);
    return HAL_OK;
}

static hal_status_t crypto_sha256_init(void* ctx, vf_sha256_ctx_t* hash_ctx) {
    (void)ctx;
    if (hash_ctx == NULL) {
        return HAL_ERR_INVALID_ARG;
    }
    mbedtls_sha256_context* mctx = (mbedtls_sha256_context*)hash_ctx->opaque;
    mbedtls_sha256_init(mctx);
    return (mbedtls_sha256_starts(mctx, 0) == 0) ? HAL_OK : HAL_ERR_IO;
}

static hal_status_t crypto_sha256_update(void* ctx,
                                         vf_sha256_ctx_t* hash_ctx,
                                         const uint8_t* data,
                                         size_t len) {
    (void)ctx;
    if ((hash_ctx == NULL) || ((len > 0U) && (data == NULL))) {
        return HAL_ERR_INVALID_ARG;
    }
    if (len == 0U) {
        return HAL_OK;
    }
    mbedtls_sha256_context* mctx = (mbedtls_sha256_context*)hash_ctx->opaque;
    return (mbedtls_sha256_update(mctx, data, len) == 0) ? HAL_OK : HAL_ERR_IO;
}

static hal_status_t crypto_sha256_final(void* ctx,
                                        vf_sha256_ctx_t* hash_ctx,
                                        uint8_t out_digest[VF_CRYPTO_SHA256_BYTES]) {
    (void)ctx;
    if ((hash_ctx == NULL) || (out_digest == NULL)) {
        return HAL_ERR_INVALID_ARG;
    }
    mbedtls_sha256_context* mctx = (mbedtls_sha256_context*)hash_ctx->opaque;
    const int rc = mbedtls_sha256_finish(mctx, out_digest);
    mbedtls_sha256_free(mctx);
    mbedtls_platform_zeroize(hash_ctx, sizeof(*hash_ctx));
    return (rc == 0) ? HAL_OK : HAL_ERR_IO;
}

static hal_status_t crypto_verify_sig(void* ctx,
                                      const uint8_t digest[VF_CRYPTO_SHA256_BYTES],
                                      const uint8_t* sig,
                                      size_t sig_len) {
    (void)ctx;
    if ((digest == NULL) || (sig == NULL) || (sig_len != VF_CRYPTO_SIG_MAX_BYTES)) {
        return HAL_ERR_INVALID_ARG;
    }
    size_t pem_len = 0U;
    const hal_status_t pem_st = vf_nvs_prov_get_blob(
        VF_ESP32C3_NVS_NS_SEC, "ota_pub_pem", s_pubkey_pem, sizeof(s_pubkey_pem) - 1U, &pem_len);
    if (!hal_status_is_ok(pem_st) || (pem_len == 0U)) {
        return HAL_ERR_NOT_READY;
    }
    s_pubkey_pem[pem_len] = '\0';

    mbedtls_pk_context pk;
    mbedtls_pk_init(&pk);
    const size_t parse_len = (s_pubkey_pem[0] == 0x30U) ? pem_len : (pem_len + 1U);
    int rc = mbedtls_pk_parse_public_key(&pk, s_pubkey_pem, parse_len);
    if (rc == 0) {
        uint8_t der[80];
        const size_t der_len = raw64_to_ecdsa_der(sig, der);
        rc =
            mbedtls_pk_verify(&pk, MBEDTLS_MD_SHA256, digest, VF_CRYPTO_SHA256_BYTES, der, der_len);
    }
    mbedtls_pk_free(&pk);
    mbedtls_platform_zeroize(s_pubkey_pem, sizeof(s_pubkey_pem));
    return (rc == 0) ? HAL_OK : HAL_ERR_AUTH;
}

static hal_status_t crypto_compute_key(void* ctx,
                                       const uint8_t seed[VF_CRYPTO_SEED_BYTES],
                                       uint8_t out_key[VF_CRYPTO_KEY_BYTES]) {
    (void)ctx;
    if ((seed == NULL) || (out_key == NULL)) {
        return HAL_ERR_INVALID_ARG;
    }
    uint8_t key[VF_CRYPTO_KEY_BYTES];
    size_t key_len = 0U;
    const hal_status_t st =
        vf_nvs_prov_get_blob(VF_ESP32C3_NVS_NS_SEC, "uds27_key", key, sizeof(key), &key_len);
    if (!hal_status_is_ok(st) || (key_len != VF_CRYPTO_KEY_BYTES)) {
        mbedtls_platform_zeroize(key, sizeof(key));
        return HAL_ERR_NOT_READY;
    }
    const mbedtls_md_info_t* info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    const int rc = (info != NULL) ? mbedtls_md_hmac(info, key, sizeof(key), seed,
                                                    VF_CRYPTO_SEED_BYTES, out_key)
                                  : -1;
    mbedtls_platform_zeroize(key, sizeof(key));
    return (rc == 0) ? HAL_OK : HAL_ERR_IO;
}

hal_status_t vf_esp32c3_crypto_bind(vf_hal_crypto_if_t* out_crypto) {
    if (out_crypto == NULL) {
        return HAL_ERR_INVALID_ARG;
    }
    out_crypto->ctx = NULL;
    out_crypto->get_random = crypto_get_random;
    out_crypto->sha256_init = crypto_sha256_init;
    out_crypto->sha256_update = crypto_sha256_update;
    out_crypto->sha256_final = crypto_sha256_final;
    out_crypto->verify_signature = crypto_verify_sig;
    out_crypto->compute_security_key = crypto_compute_key;
    out_crypto->verify_auth_token = NULL; /* Optional 0x29 hook. */
    return HAL_OK;
}

#endif /* ESP_PLATFORM */
