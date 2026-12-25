/**
 * @file vf_wokwi_ota_selftest.cpp
 * @brief Wokwi-only on-device multi-phase OTA firmware verification self-test (TEST-115).
 *
 * Compiled strictly when CONFIG_VF_OTA_WOKWI_SIM is enabled for the EcuOtaAgent role.
 * Non-Wokwi and OtaMaster builds incur zero code/RAM overhead.
 */

#include "vf_wokwi_ota_selftest.h"

#if defined(CONFIG_VF_OTA_WOKWI_SIM) && !defined(CONFIG_VF_OTA_ROLE_MASTER)

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "esp_image_format.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_random.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mbedtls/ecp.h"
#include "mbedtls/md.h"
#include "mbedtls/pk.h"
#include "mbedtls/platform_util.h"
#include "mbedtls/sha256.h"
#include "sdkconfig.h"
#include "vf_esp32c3_internal.h"
#include "vf_esp32c3_nvs_prov.h"
#include "vinfast_ota_core/uds_types.hpp"

namespace vinfast::ota {
namespace {

constexpr std::size_t kProbeSizeBytes = 2048U;
constexpr std::size_t kChunkSizeBytes = 1024U;
constexpr std::uint32_t kFlashTimeoutMs = 500U;
constexpr std::uint16_t kEcuAddr = static_cast<std::uint16_t>(CONFIG_VF_OTA_ECU_LOGICAL_ADDR);

/* Static buffers keep vinfast_ota_task (6144 B stack) safe from stack overflow. */
std::uint8_t s_req_buf[VF_UDS_MAX_BLOCK_LENGTH + 4U]{};
std::uint8_t s_resp_buf[256U]{};
std::uint8_t s_probe_buf[kProbeSizeBytes]{};
std::uint8_t s_chunk_buf[kChunkSizeBytes]{};
std::uint8_t s_readback_buf[kChunkSizeBytes]{};
std::uint8_t s_pubkey_der[128U]{};
std::uint8_t s_sig_der[MBEDTLS_PK_SIGNATURE_MAX_SIZE]{};
std::uint8_t s_uds27_key[VF_CRYPTO_KEY_BYTES]{};
std::uint8_t s_manifest_wire[VF_OTA_MANIFEST_SERIALIZED_BYTES]{};
esp_image_metadata_t s_img_meta{};
mbedtls_sha256_context s_ref_sha{};

int wokwi_mbedtls_rng(void* /*ctx*/, unsigned char* out, std::size_t len) noexcept {
    if ((out == nullptr) && (len > 0U)) {
        return -1;
    }
    if (len > 0U) {
        esp_fill_random(out, len);
    }
    return 0;
}

bool der_ecdsa_to_raw64(const std::uint8_t* der,
                        std::size_t der_len,
                        std::uint8_t out_raw[VF_CRYPTO_SIG_MAX_BYTES]) noexcept {
    if ((der == nullptr) || (der_len < 8U) || (der[0] != 0x30U)) {
        return false;
    }
    std::size_t idx = 2U;
    std::size_t seq_len = der[1];
    if ((seq_len & 0x80U) != 0U) {
        const std::size_t len_bytes = seq_len & 0x7FU;
        if ((len_bytes == 0U) || (len_bytes > 2U) || ((2U + len_bytes) > der_len)) {
            return false;
        }
        seq_len = 0U;
        for (std::size_t i = 0U; i < len_bytes; ++i) {
            seq_len = (seq_len << 8U) | der[2U + i];
        }
        idx = 2U + len_bytes;
    }
    if ((idx + seq_len) > der_len) {
        return false;
    }
    std::memset(out_raw, 0, VF_CRYPTO_SIG_MAX_BYTES);

    for (std::size_t part = 0U; part < 2U; ++part) {
        if ((idx + 2U) > der_len || (der[idx] != 0x02U)) {
            return false;
        }
        const std::size_t int_len = der[idx + 1U];
        idx += 2U;
        if ((int_len == 0U) || ((idx + int_len) > der_len)) {
            return false;
        }
        const std::uint8_t* val = &der[idx];
        std::size_t val_len = int_len;
        while ((val_len > 0U) && (val[0] == 0x00U)) {
            ++val;
            --val_len;
        }
        if (val_len > 32U) {
            return false;
        }
        std::memcpy(&out_raw[(part * 32U) + (32U - val_len)], val, val_len);
        idx += int_len;
    }
    return idx == der_len;
}

bool set_vstate_safe(bool safe) noexcept {
    if (safe) {
        const char* safe_argv[2] = {"vf_state", "safe"};
        const char* hb_argv[3] = {"vf_state", "heartbeat", "on"};
        return hal_status_is_ok(vf_esp32c3_vstate_apply_cli(2, safe_argv)) &&
               hal_status_is_ok(vf_esp32c3_vstate_apply_cli(3, hb_argv));
    }
    const char* moving_argv[2] = {"vf_state", "moving"};
    return hal_status_is_ok(vf_esp32c3_vstate_apply_cli(2, moving_argv));
}

bool uds_call(EcuOtaAgent& agent,
              const std::uint8_t* req,
              std::size_t req_len,
              std::size_t& out_resp_len) noexcept {
    out_resp_len = 0U;
    return hal_status_is_ok(
        agent.handle_uds_request(req, req_len, s_resp_buf, sizeof(s_resp_buf), out_resp_len));
}

bool is_nrc(std::size_t resp_len, std::uint8_t sid, std::uint8_t nrc) noexcept {
    return (resp_len == 3U) && (s_resp_buf[0] == VF_UDS_SID_NEGATIVE_RESPONSE) &&
           (s_resp_buf[1] == sid) && (s_resp_buf[2] == nrc);
}

void send_tester_present(EcuOtaAgent& agent) noexcept {
    const std::uint8_t tp[2] = {0x3EU, 0x80U};
    std::size_t resp_len = 0U;
    static_cast<void>(uds_call(agent, tp, sizeof(tp), resp_len));
}

void yield_and_tick(EcuOtaAgent& agent) noexcept {
    static_cast<void>(agent.tick());
    vTaskDelay(1);
}

bool compute_hmac_key(const std::uint8_t seed[VF_CRYPTO_SEED_BYTES],
                      std::uint8_t out_key[VF_CRYPTO_KEY_BYTES]) noexcept {
    const mbedtls_md_info_t* info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    if (info == nullptr) {
        return false;
    }
    return mbedtls_md_hmac(info, s_uds27_key, sizeof(s_uds27_key), seed, VF_CRYPTO_SEED_BYTES,
                           out_key) == 0;
}

bool enter_unlocked_programming(EcuOtaAgent& agent) noexcept {
    std::size_t resp_len = 0U;
    const std::uint8_t s_def[2] = {0x10U, 0x01U};
    const std::uint8_t s_ext[2] = {0x10U, 0x03U};
    const std::uint8_t s_prg[2] = {0x10U, 0x02U};
    const std::uint8_t sa_seed[2] = {0x27U, 0x01U};

    if (!uds_call(agent, s_def, sizeof(s_def), resp_len) || (s_resp_buf[0] != 0x50U)) {
        return false;
    }
    if (!uds_call(agent, s_ext, sizeof(s_ext), resp_len) || (s_resp_buf[0] != 0x50U)) {
        return false;
    }
    if (!uds_call(agent, s_prg, sizeof(s_prg), resp_len) || (s_resp_buf[0] != 0x50U)) {
        return false;
    }
    if (!uds_call(agent, sa_seed, sizeof(sa_seed), resp_len) ||
        (resp_len != (2U + VF_CRYPTO_SEED_BYTES)) || (s_resp_buf[0] != 0x67U)) {
        return false;
    }
    std::uint8_t key[VF_CRYPTO_KEY_BYTES]{};
    const bool hmac_ok = compute_hmac_key(&s_resp_buf[2], key);
    if (!hmac_ok) {
        mbedtls_platform_zeroize(key, sizeof(key));
        return false;
    }
    s_req_buf[0] = 0x27U;
    s_req_buf[1] = 0x02U;
    std::memcpy(&s_req_buf[2], key, sizeof(key));
    mbedtls_platform_zeroize(key, sizeof(key));
    if (!uds_call(agent, s_req_buf, 2U + VF_CRYPTO_KEY_BYTES, resp_len) || (resp_len != 2U) ||
        (s_resp_buf[0] != 0x67U) || (s_resp_buf[1] != 0x02U)) {
        return false;
    }
    return agent.telemetry().security_unlocked;
}

bool send_erase_routine(EcuOtaAgent& agent) noexcept {
    const std::uint8_t req[4] = {0x31U, 0x01U, 0xFFU, 0x00U};
    std::size_t resp_len = 0U;
    return uds_call(agent, req, sizeof(req), resp_len) && (resp_len == 5U) &&
           (s_resp_buf[0] == 0x71U) && (s_resp_buf[4] == 0x00U);
}

bool send_request_download(EcuOtaAgent& agent, std::uint32_t image_size) noexcept {
    const std::uint8_t req[11] = {0x34U,
                                  0x00U,
                                  0x44U,
                                  0x00U,
                                  0x00U,
                                  0x00U,
                                  0x00U,
                                  static_cast<std::uint8_t>((image_size >> 24U) & 0xFFU),
                                  static_cast<std::uint8_t>((image_size >> 16U) & 0xFFU),
                                  static_cast<std::uint8_t>((image_size >> 8U) & 0xFFU),
                                  static_cast<std::uint8_t>(image_size & 0xFFU)};
    std::size_t resp_len = 0U;
    return uds_call(agent, req, sizeof(req), resp_len) && (resp_len == 4U) &&
           (s_resp_buf[0] == 0x74U);
}

bool transfer_probe_2k(EcuOtaAgent& agent, const std::uint8_t* payload_2k) noexcept {
    if (!enter_unlocked_programming(agent) || !send_erase_routine(agent) ||
        !send_request_download(agent, static_cast<std::uint32_t>(kProbeSizeBytes))) {
        return false;
    }
    std::size_t resp_len = 0U;
    for (std::uint8_t blk = 0U; blk < 2U; ++blk) {
        const std::uint8_t bsc = static_cast<std::uint8_t>(blk + 1U);
        s_req_buf[0] = 0x36U;
        s_req_buf[1] = bsc;
        std::memcpy(&s_req_buf[2], payload_2k + (static_cast<std::size_t>(blk) * kChunkSizeBytes),
                    kChunkSizeBytes);
        if (!uds_call(agent, s_req_buf, 2U + kChunkSizeBytes, resp_len) || (resp_len != 2U) ||
            (s_resp_buf[0] != 0x76U) || (s_resp_buf[1] != bsc)) {
            return false;
        }
        yield_and_tick(agent);
    }
    const std::uint8_t exit_req[1] = {0x37U};
    return uds_call(agent, exit_req, sizeof(exit_req), resp_len) && (resp_len == 1U) &&
           (s_resp_buf[0] == 0x77U) && (agent.state() == AgentState::kTransferComplete);
}

bool sign_manifest_ecdsa(EcuOtaAgent& agent,
                         mbedtls_pk_context& pk,
                         const std::uint8_t digest[VF_CRYPTO_SHA256_BYTES],
                         std::uint32_t image_size,
                         std::uint32_t sec_ver,
                         std::uint16_t target_addr,
                         vf_ota_manifest_t& out_manifest) noexcept {
    std::memset(&out_manifest, 0, sizeof(out_manifest));
    out_manifest.magic = VF_OTA_MANIFEST_MAGIC;
    out_manifest.manifest_version = VF_OTA_MANIFEST_VERSION;
    out_manifest.target_ecu_logical_addr = target_addr;
    out_manifest.image_size_bytes = image_size;
    out_manifest.security_version = sec_ver;
    out_manifest.signature_len = VF_CRYPTO_SIG_MAX_BYTES;
    std::memcpy(out_manifest.sha256, digest, VF_CRYPTO_SHA256_BYTES);

    std::size_t sig_der_len = 0U;
    const int rc =
        mbedtls_pk_sign(&pk, MBEDTLS_MD_SHA256, digest, VF_CRYPTO_SHA256_BYTES, s_sig_der,
                        sizeof(s_sig_der), &sig_der_len, wokwi_mbedtls_rng, nullptr);
    send_tester_present(agent);
    yield_and_tick(agent);
    if (rc != 0) {
        return false;
    }
    return der_ecdsa_to_raw64(s_sig_der, sig_der_len, out_manifest.signature);
}

bool send_verify_manifest(EcuOtaAgent& agent,
                          const vf_ota_manifest_t& manifest,
                          bool flip_crc_byte,
                          std::size_t& out_resp_len) noexcept {
    if (!hal_status_is_ok(serialize_manifest(manifest, s_manifest_wire, sizeof(s_manifest_wire)))) {
        return false;
    }
    if (flip_crc_byte) {
        s_manifest_wire[10] ^= 0x01U;
    }
    s_req_buf[0] = 0x31U;
    s_req_buf[1] = 0x01U;
    s_req_buf[2] = 0xFFU;
    s_req_buf[3] = 0x01U;
    std::memcpy(&s_req_buf[4], s_manifest_wire, sizeof(s_manifest_wire));
    return uds_call(agent, s_req_buf, 4U + sizeof(s_manifest_wire), out_resp_len);
}

bool verify_slot_spot_check(const vf_hal_flash_bank_if_t& flash,
                            const esp_partition_t* running,
                            std::uint32_t offset,
                            std::size_t len) noexcept {
    if (esp_partition_read(running, offset, s_chunk_buf, len) != ESP_OK) {
        return false;
    }
    if (!hal_status_is_ok(flash.read_chunk(flash.ctx, VF_FLASH_SLOT_B, offset, s_readback_buf, len,
                                           kFlashTimeoutMs))) {
        return false;
    }
    return std::memcmp(s_chunk_buf, s_readback_buf, len) == 0;
}

void cleanup_keys(mbedtls_pk_context& pk) noexcept {
    mbedtls_pk_free(&pk);
    mbedtls_platform_zeroize(s_uds27_key, sizeof(s_uds27_key));
    mbedtls_platform_zeroize(s_pubkey_der, sizeof(s_pubkey_der));
    mbedtls_platform_zeroize(s_sig_der, sizeof(s_sig_der));
}

void fail_and_log(const char* phase, int detail, mbedtls_pk_context* pk) noexcept {
    if (pk != nullptr) {
        cleanup_keys(*pk);
    } else {
        mbedtls_platform_zeroize(s_uds27_key, sizeof(s_uds27_key));
    }
    std::printf("[OTA_TEST] FAIL %s detail=%d\n", phase, detail);
    std::fflush(stdout);
}

}  // namespace

void run_wokwi_ota_multiphase_selftest(EcuOtaAgent& agent,
                                       const vf_esp32c3_hal_full_bundle_t& hal) noexcept {
    std::printf("[OTA_TEST] START multiphase_ota_verification\n");
    std::fflush(stdout);
    yield_and_tick(agent);

    std::size_t resp_len = 0U;

    /* Phase 1: Preconditions fail-closed gate. */
    const std::uint8_t precond_req[4] = {0x31U, 0x01U, 0x02U, 0x03U};
    const std::uint8_t s_def[2] = {0x10U, 0x01U};
    const std::uint8_t s_ext[2] = {0x10U, 0x03U};
    const std::uint8_t s_prg[2] = {0x10U, 0x02U};

    if (!set_vstate_safe(false) || !uds_call(agent, precond_req, sizeof(precond_req), resp_len) ||
        !is_nrc(resp_len, 0x31U, VF_UDS_NRC_CONDITIONS_NOT_CORRECT)) {
        fail_and_log("PHASE1_UNSAFE_CHECK", static_cast<int>(resp_len), nullptr);
        return;
    }
    if (!uds_call(agent, s_ext, sizeof(s_ext), resp_len) || (s_resp_buf[0] != 0x50U) ||
        !uds_call(agent, s_prg, sizeof(s_prg), resp_len) ||
        !is_nrc(resp_len, 0x10U, VF_UDS_NRC_CONDITIONS_NOT_CORRECT)) {
        fail_and_log("PHASE1_UNSAFE_PROG", static_cast<int>(resp_len), nullptr);
        return;
    }
    if (!set_vstate_safe(true) || !uds_call(agent, precond_req, sizeof(precond_req), resp_len) ||
        (resp_len != 5U) || (s_resp_buf[0] != 0x71U) || (s_resp_buf[4] != 0x00U)) {
        fail_and_log("PHASE1_SAFE_CHECK", static_cast<int>(resp_len), nullptr);
        return;
    }
    std::printf("[OTA_TEST] PHASE1_PASS preconditions_fail_closed\n");
    std::fflush(stdout);
    yield_and_tick(agent);

    /* Phase 2: Session transitions & real HMAC-SHA256 SecurityAccess (0x27). */
    const std::uint8_t erase_req[4] = {0x31U, 0x01U, 0xFFU, 0x00U};
    const std::uint8_t sa_seed[2] = {0x27U, 0x01U};
    if (!uds_call(agent, s_def, sizeof(s_def), resp_len) ||
        !uds_call(agent, s_prg, sizeof(s_prg), resp_len) ||
        !is_nrc(resp_len, 0x10U, VF_UDS_NRC_SUBFUNC_NOT_IN_SESSION)) {
        fail_and_log("PHASE2_DEFAULT_TO_PROG", static_cast<int>(resp_len), nullptr);
        return;
    }
    if (!uds_call(agent, s_ext, sizeof(s_ext), resp_len) ||
        !uds_call(agent, s_prg, sizeof(s_prg), resp_len) || (s_resp_buf[0] != 0x50U) ||
        !uds_call(agent, erase_req, sizeof(erase_req), resp_len) ||
        !is_nrc(resp_len, 0x31U, VF_UDS_NRC_SECURITY_ACCESS_DENIED)) {
        fail_and_log("PHASE2_LOCKED_ERASE", static_cast<int>(resp_len), nullptr);
        return;
    }

    esp_fill_random(s_uds27_key, sizeof(s_uds27_key));
    if (!hal_status_is_ok(vf_nvs_prov_set_blob(VF_ESP32C3_NVS_NS_SEC, "uds27_key", s_uds27_key,
                                               sizeof(s_uds27_key)))) {
        fail_and_log("PHASE2_NVS_KEY", -1, nullptr);
        return;
    }

    if (!uds_call(agent, sa_seed, sizeof(sa_seed), resp_len) ||
        (resp_len != (2U + VF_CRYPTO_SEED_BYTES))) {
        fail_and_log("PHASE2_SEED1", static_cast<int>(resp_len), nullptr);
        return;
    }
    s_req_buf[0] = 0x27U;
    s_req_buf[1] = 0x02U;
    std::memset(&s_req_buf[2], 0x55, VF_CRYPTO_KEY_BYTES);
    if (!uds_call(agent, s_req_buf, 2U + VF_CRYPTO_KEY_BYTES, resp_len) ||
        !is_nrc(resp_len, 0x27U, VF_UDS_NRC_INVALID_KEY)) {
        fail_and_log("PHASE2_BAD_KEY", static_cast<int>(resp_len), nullptr);
        return;
    }
    if (!uds_call(agent, sa_seed, sizeof(sa_seed), resp_len) ||
        (resp_len != (2U + VF_CRYPTO_SEED_BYTES))) {
        fail_and_log("PHASE2_SEED2", static_cast<int>(resp_len), nullptr);
        return;
    }
    std::uint8_t valid_key[VF_CRYPTO_KEY_BYTES]{};
    const bool hmac_ok = compute_hmac_key(&s_resp_buf[2], valid_key);
    s_req_buf[0] = 0x27U;
    s_req_buf[1] = 0x02U;
    std::memcpy(&s_req_buf[2], valid_key, sizeof(valid_key));
    mbedtls_platform_zeroize(valid_key, sizeof(valid_key));
    if (!hmac_ok || !uds_call(agent, s_req_buf, 2U + VF_CRYPTO_KEY_BYTES, resp_len) ||
        (resp_len != 2U) || (s_resp_buf[0] != 0x67U) || (s_resp_buf[1] != 0x02U) ||
        !agent.telemetry().security_unlocked) {
        fail_and_log("PHASE2_VALID_KEY", static_cast<int>(resp_len), nullptr);
        return;
    }
    std::printf("[OTA_TEST] PHASE2_PASS session_and_security_access\n");
    std::fflush(stdout);
    yield_and_tick(agent);

    /* Phase 3: Active-slot protection, real ota_1 erase, transfer checks & read-back. */
    vf_flash_slot_t active = VF_FLASH_SLOT_B;
    vf_flash_slot_info_t inactive_info{};
    if (!hal_status_is_ok(hal.flash_bank.get_active_slot(hal.flash_bank.ctx, &active)) ||
        (active != VF_FLASH_SLOT_A) ||
        !hal_status_is_ok(
            hal.flash_bank.get_inactive_slot_info(hal.flash_bank.ctx, &inactive_info)) ||
        (inactive_info.slot != VF_FLASH_SLOT_B)) {
        fail_and_log("PHASE3_SLOT_INFO", static_cast<int>(active), nullptr);
        return;
    }
    for (std::size_t i = 0U; i < kProbeSizeBytes; ++i) {
        s_probe_buf[i] = static_cast<std::uint8_t>((i * 41U + 19U) & 0xFFU);
    }
    if ((hal.flash_bank.erase_sector(hal.flash_bank.ctx, VF_FLASH_SLOT_A, 0U, kFlashTimeoutMs) !=
         HAL_ERR_INVALID_ARG) ||
        (hal.flash_bank.write_chunk(hal.flash_bank.ctx, VF_FLASH_SLOT_A, 0U, s_probe_buf, 16U,
                                    kFlashTimeoutMs) != HAL_ERR_INVALID_ARG)) {
        fail_and_log("PHASE3_ACTIVE_GUARD", -1, nullptr);
        return;
    }
    if (!send_erase_routine(agent)) {
        fail_and_log("PHASE3_ERASE", static_cast<int>(s_resp_buf[2]), nullptr);
        return;
    }
    const std::uint8_t oversize_rd[11] = {0x34U, 0x00U, 0x44U, 0x00U, 0x00U, 0x00U,
                                          0x00U, 0x00U, 0x20U, 0x00U, 0x00U};
    if (!uds_call(agent, oversize_rd, sizeof(oversize_rd), resp_len) ||
        !is_nrc(resp_len, 0x34U, VF_UDS_NRC_REQUEST_OUT_OF_RANGE)) {
        fail_and_log("PHASE3_OVERSIZE_34", static_cast<int>(resp_len), nullptr);
        return;
    }
    if (!send_request_download(agent, static_cast<std::uint32_t>(kProbeSizeBytes))) {
        fail_and_log("PHASE3_VALID_34", static_cast<int>(resp_len), nullptr);
        return;
    }
    s_req_buf[0] = 0x36U;
    s_req_buf[1] = 0x02U;
    std::memcpy(&s_req_buf[2], s_probe_buf, kChunkSizeBytes);
    if (!uds_call(agent, s_req_buf, 2U + kChunkSizeBytes, resp_len) ||
        !is_nrc(resp_len, 0x36U, VF_UDS_NRC_WRONG_BLOCK_SEQ_COUNTER)) {
        fail_and_log("PHASE3_WRONG_BSC", static_cast<int>(resp_len), nullptr);
        return;
    }
    for (std::uint8_t blk = 0U; blk < 2U; ++blk) {
        const std::uint8_t bsc = static_cast<std::uint8_t>(blk + 1U);
        s_req_buf[0] = 0x36U;
        s_req_buf[1] = bsc;
        std::memcpy(&s_req_buf[2], s_probe_buf + (static_cast<std::size_t>(blk) * kChunkSizeBytes),
                    kChunkSizeBytes);
        if (!uds_call(agent, s_req_buf, 2U + kChunkSizeBytes, resp_len) || (resp_len != 2U) ||
            (s_resp_buf[0] != 0x76U) || (s_resp_buf[1] != bsc)) {
            fail_and_log("PHASE3_BLOCK_TX", bsc, nullptr);
            return;
        }
        yield_and_tick(agent);
    }
    const std::uint8_t exit_req[1] = {0x37U};
    if (!uds_call(agent, exit_req, sizeof(exit_req), resp_len) || (resp_len != 1U) ||
        (s_resp_buf[0] != 0x77U) || (agent.state() != AgentState::kTransferComplete)) {
        fail_and_log("PHASE3_TRANSFER_EXIT", static_cast<int>(resp_len), nullptr);
        return;
    }
    for (std::uint32_t blk = 0U; blk < 2U; ++blk) {
        const std::uint32_t off = blk * static_cast<std::uint32_t>(kChunkSizeBytes);
        if (!hal_status_is_ok(hal.flash_bank.read_chunk(hal.flash_bank.ctx, VF_FLASH_SLOT_B, off,
                                                        s_readback_buf, kChunkSizeBytes,
                                                        kFlashTimeoutMs)) ||
            (std::memcmp(s_readback_buf, s_probe_buf + off, kChunkSizeBytes) != 0)) {
            fail_and_log("PHASE3_READBACK", static_cast<int>(blk), nullptr);
            return;
        }
    }
    std::printf("[OTA_TEST] PHASE3_PASS flash_guard_erase_transfer_readback\n");
    std::fflush(stdout);
    yield_and_tick(agent);

    /* Phase 4: Multi-gate firmware verification on real ESP32-C3 mbedTLS ECDSA-P256. */
    mbedtls_pk_context pk;
    mbedtls_pk_init(&pk);
    int rc = mbedtls_pk_setup(&pk, mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY));
    if (rc == 0) {
        rc = mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1, mbedtls_pk_ec(pk), wokwi_mbedtls_rng,
                                 nullptr);
    }
    if (rc != 0) {
        fail_and_log("PHASE4_ECDSA_GENKEY", rc, &pk);
        return;
    }
    const int der_len = mbedtls_pk_write_pubkey_der(&pk, s_pubkey_der, sizeof(s_pubkey_der));
    if ((der_len <= 0) || (static_cast<std::size_t>(der_len) > sizeof(s_pubkey_der))) {
        fail_and_log("PHASE4_PUBKEY_DER", der_len, &pk);
        return;
    }
    const std::uint8_t* der_start =
        &s_pubkey_der[sizeof(s_pubkey_der) - static_cast<std::size_t>(der_len)];
    if (!hal_status_is_ok(vf_nvs_prov_set_blob(VF_ESP32C3_NVS_NS_SEC, "ota_pub_pem", der_start,
                                               static_cast<std::size_t>(der_len)))) {
        fail_and_log("PHASE4_NVS_PUBKEY", -1, &pk);
        return;
    }
    yield_and_tick(agent);

    std::uint8_t probe_digest[VF_CRYPTO_SHA256_BYTES]{};
    if (mbedtls_sha256(s_probe_buf, sizeof(s_probe_buf), probe_digest, 0) != 0) {
        fail_and_log("PHASE4_PROBE_SHA", -1, &pk);
        return;
    }
    vf_ota_manifest_t probe_manifest{};
    if (!sign_manifest_ecdsa(agent, pk, probe_digest, static_cast<std::uint32_t>(kProbeSizeBytes),
                             1U, kEcuAddr, probe_manifest)) {
        fail_and_log("PHASE4_SIGN_PROBE", -1, &pk);
        return;
    }

    /* Gate 4a: Bad manifest CRC-32 (runs directly on Phase 3 transfer). */
    if (!send_verify_manifest(agent, probe_manifest, true, resp_len) ||
        !is_nrc(resp_len, 0x31U, VF_UDS_NRC_PROGRAMMING_FAILURE) ||
        (agent.state() != AgentState::kFaultSafeState)) {
        fail_and_log("GATE4A_BAD_CRC", static_cast<int>(resp_len), &pk);
        return;
    }
    std::printf("[OTA_TEST] GATE4A_BAD_CRC_REJECTED\n");
    std::fflush(stdout);

    /* Gate 4b: Target ECU logical address mismatch. */
    vf_ota_manifest_t bad_addr_man = probe_manifest;
    bad_addr_man.target_ecu_logical_addr = static_cast<std::uint16_t>(kEcuAddr + 1U);
    if (!transfer_probe_2k(agent, s_probe_buf) ||
        !send_verify_manifest(agent, bad_addr_man, false, resp_len) ||
        !is_nrc(resp_len, 0x31U, VF_UDS_NRC_PROGRAMMING_FAILURE)) {
        fail_and_log("GATE4B_BAD_ECU_ADDR", static_cast<int>(resp_len), &pk);
        return;
    }
    std::printf("[OTA_TEST] GATE4B_BAD_ECU_ADDR_REJECTED\n");
    std::fflush(stdout);

    /* Gate 4c: Image size mismatch. */
    vf_ota_manifest_t bad_size_man = probe_manifest;
    bad_size_man.image_size_bytes = static_cast<std::uint32_t>(kProbeSizeBytes + 64U);
    if (!transfer_probe_2k(agent, s_probe_buf) ||
        !send_verify_manifest(agent, bad_size_man, false, resp_len) ||
        !is_nrc(resp_len, 0x31U, VF_UDS_NRC_PROGRAMMING_FAILURE)) {
        fail_and_log("GATE4C_BAD_SIZE", static_cast<int>(resp_len), &pk);
        return;
    }
    std::printf("[OTA_TEST] GATE4C_BAD_SIZE_REJECTED\n");
    std::fflush(stdout);

    /* Gate 4d: Payload bit-flip / SHA-256 mismatch. */
    s_probe_buf[1024] ^= 0x01U;
    const bool tx_tampered_ok = transfer_probe_2k(agent, s_probe_buf);
    s_probe_buf[1024] ^= 0x01U;
    if (!tx_tampered_ok || !send_verify_manifest(agent, probe_manifest, false, resp_len) ||
        !is_nrc(resp_len, 0x31U, VF_UDS_NRC_PROGRAMMING_FAILURE)) {
        fail_and_log("GATE4D_BAD_SHA256", static_cast<int>(resp_len), &pk);
        return;
    }
    std::printf("[OTA_TEST] GATE4D_BAD_SHA256_REJECTED\n");
    std::fflush(stdout);

    /* Gate 4e: Invalid ECDSA-P256 signature (real mbedtls_pk_verify failure). */
    vf_ota_manifest_t bad_sig_man = probe_manifest;
    bad_sig_man.signature[0] ^= 0x01U;
    if (!transfer_probe_2k(agent, s_probe_buf) ||
        !send_verify_manifest(agent, bad_sig_man, false, resp_len) ||
        !is_nrc(resp_len, 0x31U, VF_UDS_NRC_PROGRAMMING_FAILURE)) {
        fail_and_log("GATE4E_BAD_ECDSA_SIG", static_cast<int>(resp_len), &pk);
        return;
    }
    std::printf("[OTA_TEST] GATE4E_BAD_ECDSA_SIG_REJECTED\n");
    std::fflush(stdout);

    /* Gate 4f: Stream real running ota_0 app image into ota_1 and verify with real ECDSA-P256. */
    const esp_partition_t* running = esp_ota_get_running_partition();
    if (running == nullptr) {
        fail_and_log("GATE4F_RUNNING_PART", -1, &pk);
        return;
    }
    const esp_partition_pos_t part_pos = {running->address, running->size};
    std::memset(&s_img_meta, 0, sizeof(s_img_meta));
    const esp_err_t meta_err = esp_image_get_metadata(&part_pos, &s_img_meta);
    if ((meta_err != ESP_OK) || (s_img_meta.image_len == 0U) ||
        (s_img_meta.image_len > inactive_info.size_bytes)) {
        fail_and_log("GATE4F_IMG_META", static_cast<int>(meta_err), &pk);
        return;
    }

    if (!enter_unlocked_programming(agent) || !send_erase_routine(agent) ||
        !send_request_download(agent, s_img_meta.image_len)) {
        fail_and_log("GATE4F_PREP", static_cast<int>(s_resp_buf[2]), &pk);
        return;
    }
    mbedtls_sha256_init(&s_ref_sha);
    if (mbedtls_sha256_starts(&s_ref_sha, 0) != 0) {
        mbedtls_sha256_free(&s_ref_sha);
        fail_and_log("GATE4F_SHA_INIT", -1, &pk);
        return;
    }

    std::uint32_t offset = 0U;
    std::uint8_t bsc = 1U;
    std::uint32_t blk_count = 0U;
    while (offset < s_img_meta.image_len) {
        const std::uint32_t remain = s_img_meta.image_len - offset;
        const std::size_t chunk_len =
            (remain < kChunkSizeBytes) ? static_cast<std::size_t>(remain) : kChunkSizeBytes;
        if (esp_partition_read(running, offset, &s_req_buf[2], chunk_len) != ESP_OK) {
            mbedtls_sha256_free(&s_ref_sha);
            fail_and_log("GATE4F_READ_OTA0", static_cast<int>(offset), &pk);
            return;
        }
        if (mbedtls_sha256_update(&s_ref_sha, &s_req_buf[2], chunk_len) != 0) {
            mbedtls_sha256_free(&s_ref_sha);
            fail_and_log("GATE4F_SHA_UPD", static_cast<int>(offset), &pk);
            return;
        }
        s_req_buf[0] = 0x36U;
        s_req_buf[1] = bsc;
        if (!uds_call(agent, s_req_buf, 2U + chunk_len, resp_len) || (resp_len != 2U) ||
            (s_resp_buf[0] != 0x76U) || (s_resp_buf[1] != bsc)) {
            mbedtls_sha256_free(&s_ref_sha);
            fail_and_log("GATE4F_TX_BLOCK", static_cast<int>(blk_count), &pk);
            return;
        }
        offset += static_cast<std::uint32_t>(chunk_len);
        bsc = static_cast<std::uint8_t>(bsc + 1U);
        ++blk_count;
        if ((blk_count & 0x0FU) == 0U) {
            yield_and_tick(agent);
        }
    }
    yield_and_tick(agent);

    if (!uds_call(agent, exit_req, sizeof(exit_req), resp_len) || (resp_len != 1U) ||
        (s_resp_buf[0] != 0x77U) || (agent.state() != AgentState::kTransferComplete) ||
        (agent.telemetry().bytes_received != s_img_meta.image_len)) {
        mbedtls_sha256_free(&s_ref_sha);
        fail_and_log("GATE4F_EXIT", static_cast<int>(resp_len), &pk);
        return;
    }

    const std::size_t tail_len =
        (s_img_meta.image_len < kChunkSizeBytes) ? s_img_meta.image_len : kChunkSizeBytes;
    if (!verify_slot_spot_check(hal.flash_bank, running, 0U, tail_len) ||
        !verify_slot_spot_check(hal.flash_bank, running, s_img_meta.image_len / 2U, tail_len) ||
        !verify_slot_spot_check(hal.flash_bank, running,
                                s_img_meta.image_len - static_cast<std::uint32_t>(tail_len),
                                tail_len)) {
        mbedtls_sha256_free(&s_ref_sha);
        fail_and_log("GATE4F_SPOT_CHECK", -1, &pk);
        return;
    }

    std::uint8_t full_digest[VF_CRYPTO_SHA256_BYTES]{};
    const int fin_rc = mbedtls_sha256_finish(&s_ref_sha, full_digest);
    mbedtls_sha256_free(&s_ref_sha);
    if (fin_rc != 0) {
        fail_and_log("GATE4F_SHA_FIN", fin_rc, &pk);
        return;
    }
    vf_ota_manifest_t full_manifest{};
    if (!sign_manifest_ecdsa(agent, pk, full_digest, s_img_meta.image_len, 1U, kEcuAddr,
                             full_manifest)) {
        fail_and_log("GATE4F_SIGN_FULL", -1, &pk);
        return;
    }
    send_tester_present(agent);
    if (!send_verify_manifest(agent, full_manifest, false, resp_len) || (resp_len != 5U) ||
        (s_resp_buf[0] != 0x71U) || (s_resp_buf[4] != 0x00U) ||
        (agent.state() != AgentState::kVerifiedPendingCommit)) {
        fail_and_log("GATE4F_VERIFY_FULL", static_cast<int>(resp_len), &pk);
        return;
    }
    std::printf("[OTA_TEST] PHASE4_PASS all_6_firmware_gates_verified (image_bytes=%lu)\n",
                static_cast<unsigned long>(s_img_meta.image_len));
    std::fflush(stdout);
    yield_and_tick(agent);

    /* Phase 5: Pre-commit safety re-check, dual-bank commit (0x31 0xFF02) & HardReset. */
    const std::uint8_t reset_req[2] = {0x11U, 0x01U};
    const std::uint8_t commit_req[4] = {0x31U, 0x01U, 0xFFU, 0x02U};
    if (!uds_call(agent, reset_req, sizeof(reset_req), resp_len) ||
        !is_nrc(resp_len, 0x11U, VF_UDS_NRC_REQUEST_SEQUENCE_ERR)) {
        fail_and_log("PHASE5_RESET_BEFORE_COMMIT", static_cast<int>(resp_len), &pk);
        return;
    }
    if (!set_vstate_safe(false) || !uds_call(agent, commit_req, sizeof(commit_req), resp_len) ||
        !is_nrc(resp_len, 0x31U, VF_UDS_NRC_CONDITIONS_NOT_CORRECT) ||
        (agent.state() != AgentState::kVerifiedPendingCommit)) {
        fail_and_log("PHASE5_UNSAFE_COMMIT", static_cast<int>(resp_len), &pk);
        return;
    }
    if (!set_vstate_safe(true) || !uds_call(agent, commit_req, sizeof(commit_req), resp_len) ||
        (resp_len != 5U) || (s_resp_buf[0] != 0x71U) || (s_resp_buf[4] != 0x00U)) {
        fail_and_log("PHASE5_COMMIT", static_cast<int>(resp_len), &pk);
        return;
    }
    if (!uds_call(agent, reset_req, sizeof(reset_req), resp_len) || (resp_len != 2U) ||
        (s_resp_buf[0] != 0x51U) || (s_resp_buf[1] != 0x01U) ||
        (agent.state() != AgentState::kResetScheduled)) {
        fail_and_log("PHASE5_HARD_RESET", static_cast<int>(resp_len), &pk);
        return;
    }

    cleanup_keys(pk);
    const unsigned long free_heap = static_cast<unsigned long>(esp_get_free_heap_size());
    const unsigned long stack_hwm_bytes =
        static_cast<unsigned long>(uxTaskGetStackHighWaterMark(nullptr) * sizeof(StackType_t));
    std::printf(
        "[OTA_TEST] PHASE5_PASS commit_and_reset_scheduled (free_heap=%lu stack_hwm_bytes=%lu)\n",
        free_heap, stack_hwm_bytes);
    std::fflush(stdout);
    vTaskDelay(pdMS_TO_TICKS(150));
    static_cast<void>(hal.flash_bank.trigger_reset(hal.flash_bank.ctx));
}

}  // namespace vinfast::ota

#endif
