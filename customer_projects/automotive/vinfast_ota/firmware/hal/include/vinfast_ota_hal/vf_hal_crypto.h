/**
 * @file vf_hal_crypto.h
 * @brief Hardware-backed cryptographic & UDS 0x27/0x29 HAL contract.
 *
 * Abstracts ESP32-C3 hardware crypto (RNG, SHA-256, ECC/RSA) and future HSM/HSE
 * peripherals without exposing vendor headers or hardcoded keys.
 */

#ifndef VINFAST_OTA_HAL_VF_HAL_CRYPTO_H_
#define VINFAST_OTA_HAL_VF_HAL_CRYPTO_H_

#include <stddef.h>
#include <stdint.h>

#ifndef __cplusplus
#include <stdbool.h>
#endif

#include "hal/hal_status.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief SHA-256 digest length in bytes. */
#define VF_CRYPTO_SHA256_BYTES (32U)

/** @brief UDS SecurityAccess (0x27) CSPRNG seed length in bytes. */
#define VF_CRYPTO_SEED_BYTES (16U)

/** @brief UDS SecurityAccess (0x27) derived key length in bytes. */
#define VF_CRYPTO_KEY_BYTES (32U)

/** @brief Maximum asymmetric signature length in bytes (e.g., ECDSA-P256 raw). */
#define VF_CRYPTO_SIG_MAX_BYTES (64U)

/** @brief Fixed opaque storage reserved for adapter SHA-256 context (bytes). */
#define VF_CRYPTO_SHA_CTX_STORAGE_BYTES (128U)

/**
 * @brief Aligned, fixed-size opaque streaming SHA-256 context container.
 */
typedef struct vf_sha256_ctx_s {
    uint64_t opaque[VF_CRYPTO_SHA_CTX_STORAGE_BYTES / 8U];
} vf_sha256_ctx_t;

typedef hal_status_t (*vf_crypto_get_random_fn)(void* ctx, uint8_t* out_buf, size_t len);

typedef hal_status_t (*vf_crypto_sha256_init_fn)(void* ctx, vf_sha256_ctx_t* hash_ctx);

typedef hal_status_t (*vf_crypto_sha256_update_fn)(void* ctx,
                                                   vf_sha256_ctx_t* hash_ctx,
                                                   const uint8_t* data,
                                                   size_t len);

typedef hal_status_t (*vf_crypto_sha256_final_fn)(void* ctx,
                                                  vf_sha256_ctx_t* hash_ctx,
                                                  uint8_t out_digest[VF_CRYPTO_SHA256_BYTES]);

typedef hal_status_t (*vf_crypto_verify_sig_fn)(void* ctx,
                                                const uint8_t digest[VF_CRYPTO_SHA256_BYTES],
                                                const uint8_t* sig,
                                                size_t sig_len);

typedef hal_status_t (*vf_crypto_compute_key_fn)(void* ctx,
                                                 const uint8_t seed[VF_CRYPTO_SEED_BYTES],
                                                 uint8_t out_key[VF_CRYPTO_KEY_BYTES]);

/** @brief Optional extensible hook for UDS 0x29 Authentication certificate verification. */
typedef hal_status_t (*vf_crypto_verify_auth_token_fn)(void* ctx,
                                                       const uint8_t* token,
                                                       size_t token_len);

/**
 * @brief Cryptographic HAL virtual table.
 */
typedef struct vf_hal_crypto_if_s {
    void* ctx;
    vf_crypto_get_random_fn get_random;
    vf_crypto_sha256_init_fn sha256_init;
    vf_crypto_sha256_update_fn sha256_update;
    vf_crypto_sha256_final_fn sha256_final;
    vf_crypto_verify_sig_fn verify_signature;
    vf_crypto_compute_key_fn compute_security_key;
    vf_crypto_verify_auth_token_fn verify_auth_token; /* Optional (0x29 hook). */
} vf_hal_crypto_if_t;

/**
 * @brief Validates mandatory crypto callbacks (verify_auth_token may be NULL).
 */
static inline bool vf_hal_crypto_is_valid(const vf_hal_crypto_if_t* iface) {
    return (iface != NULL) && (iface->get_random != NULL) && (iface->sha256_init != NULL) &&
           (iface->sha256_update != NULL) && (iface->sha256_final != NULL) &&
           (iface->verify_signature != NULL) && (iface->compute_security_key != NULL);
}

/**
 * @brief Constant-time byte-slice equality comparison (cast-free).
 * @return true only when a and b are non-NULL and identical across len bytes.
 */
static inline bool vf_crypto_constant_time_equal(const uint8_t* a, const uint8_t* b, size_t len) {
    if ((a == NULL) || (b == NULL)) {
        return false;
    }
    uint32_t diff = 0U;
    for (size_t i = 0U; i < len; ++i) {
        const uint32_t va = a[i];
        const uint32_t vb = b[i];
        diff |= (va ^ vb);
    }
    return (diff == 0U);
}

#ifdef __cplusplus
}
#endif

#endif /* VINFAST_OTA_HAL_VF_HAL_CRYPTO_H_ */
