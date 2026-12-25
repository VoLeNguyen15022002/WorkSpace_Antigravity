/**
 * @file test_vinfast_ota.cpp
 * @brief Unit, boundary, fault-injection, and 2-node Host Loopback E2E tests
 * covering TEST-001 through TEST-015 for customer_projects/automotive/vinfast_ota.
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <deque>
#include <vector>

#include "core/safety_supervisor.hpp"
#include "esp32c3_espidf/vf_esp32c3_hal.h"
#include "vinfast_ota_core/doip_codec.hpp"
#include "vinfast_ota_core/ecu_ota_agent.hpp"
#include "vinfast_ota_core/ota_master.hpp"
#include "vinfast_ota_core/uds_types.hpp"

namespace {

using namespace vinfast::ota;

constexpr std::uint32_t kTestSectorBytes = 4096U;
constexpr std::uint32_t kTestSlotBytes = 16384U;
constexpr std::uint32_t kTestSharedKeyByte = 0xA5U;
constexpr std::uint32_t kTestSigByte = 0x5CU;

void compute_fake_digest(const std::uint8_t* data,
                         std::size_t len,
                         std::uint8_t out_digest[VF_CRYPTO_SHA256_BYTES]) {
    const std::uint32_t crc = embedded::core::compute_crc32(data, len);
    std::memset(out_digest, 0, VF_CRYPTO_SHA256_BYTES);
    out_digest[0] = static_cast<std::uint8_t>((crc >> 24U) & 0xFFU);
    out_digest[1] = static_cast<std::uint8_t>((crc >> 16U) & 0xFFU);
    out_digest[2] = static_cast<std::uint8_t>((crc >> 8U) & 0xFFU);
    out_digest[3] = static_cast<std::uint8_t>(crc & 0xFFU);
    for (std::size_t i = 0U; i < VF_CRYPTO_SHA256_BYTES; ++i) {
        if (i >= 4U) {
            out_digest[i] =
                static_cast<std::uint8_t>((crc ^ static_cast<std::uint32_t>(i)) & 0xFFU);
        }
    }
}

struct FakeShaState {
    std::uint32_t crc{0xFFFFFFFFU};
    std::uint32_t len{0U};
};

struct FakeClock {
    std::uint64_t now_ms{1000U};
    hal_clock_if_t iface{};

    static hal_status_t read_now(void* ctx, std::uint64_t* out_now) {
        if (out_now == nullptr) {
            return HAL_ERR_INVALID_ARG;
        }
        *out_now = static_cast<FakeClock*>(ctx)->now_ms;
        return HAL_OK;
    }

    FakeClock() {
        iface.ctx = this;
        iface.now_ms = read_now;
    }
};

struct FakeWatchdog {
    std::uint32_t init_count{0U};
    std::uint32_t kick_count{0U};
    std::uint32_t reset_count{0U};
    hal_watchdog_if_t iface{};

    static hal_status_t do_init(void* ctx, std::uint32_t timeout_ms) {
        if (timeout_ms < HAL_WDT_MIN_TIMEOUT_MS) {
            return HAL_ERR_INVALID_ARG;
        }
        ++static_cast<FakeWatchdog*>(ctx)->init_count;
        return HAL_OK;
    }
    static hal_status_t do_kick(void* ctx) {
        ++static_cast<FakeWatchdog*>(ctx)->kick_count;
        return HAL_OK;
    }
    static hal_status_t do_reset(void* ctx) {
        ++static_cast<FakeWatchdog*>(ctx)->reset_count;
        return HAL_OK;
    }

    FakeWatchdog() {
        iface.ctx = this;
        iface.init = do_init;
        iface.kick = do_kick;
        iface.force_safe_reset = do_reset;
    }
};

struct FakeNvm {
    std::vector<std::uint8_t> boot_record;
    std::uint32_t rollback_calls{0U};
    hal_nvm_if_t iface{};

    void seed_boot_record(std::uint32_t boot_attempts, bool confirmed) {
        embedded::core::BootHealthRecord rec{};
        rec.boot_attempts = boot_attempts;
        rec.confirmed = confirmed ? 1U : 0U;
        boot_record.assign(embedded::core::kBootHealthSerializedBytes, 0U);
        ASSERT_EQ(HAL_OK, embedded::core::serialize_boot_record(rec, boot_record.data(),
                                                                boot_record.size()));
    }

    static hal_status_t do_read(void* ctx,
                                std::uint16_t record_id,
                                std::uint8_t* out_buf,
                                std::size_t cap,
                                std::size_t* len) {
        auto* self = static_cast<FakeNvm*>(ctx);
        if ((record_id != HAL_NVM_BOOT_HEALTH_RECORD_ID) || (cap < self->boot_record.size())) {
            return HAL_ERR_IO;
        }
        std::memcpy(out_buf, self->boot_record.data(), self->boot_record.size());
        *len = self->boot_record.size();
        return HAL_OK;
    }
    static hal_status_t do_write(void* ctx,
                                 std::uint16_t record_id,
                                 const std::uint8_t* data,
                                 std::size_t len,
                                 std::uint32_t timeout_ms) {
        auto* self = static_cast<FakeNvm*>(ctx);
        if ((record_id != HAL_NVM_BOOT_HEALTH_RECORD_ID) || (timeout_ms == 0U)) {
            return HAL_ERR_INVALID_ARG;
        }
        self->boot_record.assign(data, data + len);
        return HAL_OK;
    }
    static hal_status_t do_rollback(void* ctx) {
        ++static_cast<FakeNvm*>(ctx)->rollback_calls;
        return HAL_OK;
    }

    FakeNvm() {
        iface.ctx = this;
        iface.read_record = do_read;
        iface.write_record = do_write;
        iface.request_rollback = do_rollback;
        seed_boot_record(0U, true);
    }
};

struct FakeVehicleState {
    FakeClock* clock{nullptr};
    std::uint16_t speed_kmh_x10{0U};
    std::uint16_t lv_battery_mv{13200U};
    vf_gear_position_t gear{VF_GEAR_PARK};
    std::uint8_t hv_drive_active{0U};
    std::uint64_t age_ms{10U};
    vf_hal_vehicle_state_if_t iface{};

    static hal_status_t do_read(void* ctx,
                                vf_vehicle_state_t* out_state,
                                std::uint32_t timeout_ms) {
        auto* self = static_cast<FakeVehicleState*>(ctx);
        if ((out_state == nullptr) || (timeout_ms == 0U)) {
            return HAL_ERR_INVALID_ARG;
        }
        out_state->speed_kmh_x10 = self->speed_kmh_x10;
        out_state->lv_battery_mv = self->lv_battery_mv;
        out_state->gear = self->gear;
        out_state->hv_drive_active = self->hv_drive_active;
        out_state->sample_timestamp_ms =
            (self->clock->now_ms >= self->age_ms) ? (self->clock->now_ms - self->age_ms) : 0U;
        return HAL_OK;
    }

    explicit FakeVehicleState(FakeClock* clk) : clock(clk) {
        iface.ctx = this;
        iface.read_snapshot = do_read;
    }
};

struct FakeFlashBank {
    vf_flash_slot_t active_slot{VF_FLASH_SLOT_A};
    vf_flash_slot_t pending_slot{VF_FLASH_SLOT_A};
    bool has_pending{false};
    bool active_slot_modified{false};
    bool fail_erase{false};
    bool fail_write{false};
    bool fail_confirm{false};
    std::uint32_t min_security_version{2U};
    std::uint32_t pending_security_version{0U};
    std::uint32_t erase_calls{0U};
    std::uint32_t confirm_calls{0U};
    std::uint32_t rollback_calls{0U};
    std::uint32_t reset_calls{0U};
    std::array<std::vector<std::uint8_t>, 2> banks;
    vf_hal_flash_bank_if_t iface{};

    static hal_status_t do_get_active(void* ctx, vf_flash_slot_t* out_slot) {
        *out_slot = static_cast<FakeFlashBank*>(ctx)->active_slot;
        return HAL_OK;
    }
    static hal_status_t do_get_inactive(void* ctx, vf_flash_slot_info_t* out_info) {
        auto* self = static_cast<FakeFlashBank*>(ctx);
        out_info->slot = vf_flash_slot_other(self->active_slot);
        out_info->base_addr = (out_info->slot == VF_FLASH_SLOT_A) ? 0x020000U : 0x1E0000U;
        out_info->size_bytes = kTestSlotBytes;
        out_info->sector_size_bytes = kTestSectorBytes;
        return HAL_OK;
    }
    static hal_status_t do_erase(void* ctx,
                                 vf_flash_slot_t slot,
                                 std::uint32_t offset,
                                 std::uint32_t timeout_ms) {
        auto* self = static_cast<FakeFlashBank*>(ctx);
        if (timeout_ms == 0U) {
            return HAL_ERR_INVALID_ARG;
        }
        if (slot == self->active_slot) {
            self->active_slot_modified = true;
            return HAL_ERR_INVALID_ARG;
        }
        if (self->fail_erase || ((offset + kTestSectorBytes) > self->banks[slot].size())) {
            return HAL_ERR_IO;
        }
        std::fill_n(self->banks[slot].begin() + offset, kTestSectorBytes, std::uint8_t{0xFFU});
        ++self->erase_calls;
        return HAL_OK;
    }
    static hal_status_t do_write(void* ctx,
                                 vf_flash_slot_t slot,
                                 std::uint32_t offset,
                                 const std::uint8_t* data,
                                 std::size_t len,
                                 std::uint32_t timeout_ms) {
        auto* self = static_cast<FakeFlashBank*>(ctx);
        if (timeout_ms == 0U) {
            return HAL_ERR_INVALID_ARG;
        }
        if (slot == self->active_slot) {
            self->active_slot_modified = true;
            return HAL_ERR_INVALID_ARG;
        }
        if (self->fail_write || ((offset + len) > self->banks[slot].size())) {
            return HAL_ERR_IO;
        }
        std::memcpy(self->banks[slot].data() + offset, data, len);
        return HAL_OK;
    }
    static hal_status_t do_read(void* ctx,
                                vf_flash_slot_t slot,
                                std::uint32_t offset,
                                std::uint8_t* out_buf,
                                std::size_t len,
                                std::uint32_t timeout_ms) {
        auto* self = static_cast<FakeFlashBank*>(ctx);
        if ((timeout_ms == 0U) || ((offset + len) > self->banks[slot].size())) {
            return HAL_ERR_INVALID_ARG;
        }
        std::memcpy(out_buf, self->banks[slot].data() + offset, len);
        return HAL_OK;
    }
    static hal_status_t do_set_pending(void* ctx,
                                       vf_flash_slot_t slot,
                                       std::uint32_t image_size,
                                       std::uint32_t sec_ver,
                                       std::uint32_t timeout_ms) {
        (void)image_size;
        auto* self = static_cast<FakeFlashBank*>(ctx);
        if ((timeout_ms == 0U) || (slot == self->active_slot)) {
            return HAL_ERR_INVALID_ARG;
        }
        self->pending_slot = slot;
        self->pending_security_version = sec_ver;
        self->has_pending = true;
        return HAL_OK;
    }
    static hal_status_t do_confirm(void* ctx, std::uint32_t timeout_ms) {
        auto* self = static_cast<FakeFlashBank*>(ctx);
        if ((timeout_ms == 0U) || self->fail_confirm) {
            return HAL_ERR_IO;
        }
        ++self->confirm_calls;
        return HAL_OK;
    }
    static hal_status_t do_rollback(void* ctx, std::uint32_t timeout_ms) {
        auto* self = static_cast<FakeFlashBank*>(ctx);
        if (timeout_ms == 0U) {
            return HAL_ERR_INVALID_ARG;
        }
        ++self->rollback_calls;
        self->active_slot = vf_flash_slot_other(self->active_slot);
        self->has_pending = false;
        return HAL_OK;
    }
    static hal_status_t do_get_min_ver(void* ctx, std::uint32_t* out_ver) {
        *out_ver = static_cast<FakeFlashBank*>(ctx)->min_security_version;
        return HAL_OK;
    }
    static hal_status_t do_commit_ver(void* ctx, std::uint32_t ver, std::uint32_t timeout_ms) {
        auto* self = static_cast<FakeFlashBank*>(ctx);
        if ((timeout_ms == 0U) || (ver < self->min_security_version)) {
            return HAL_ERR_INVALID_ARG;
        }
        self->min_security_version = ver;
        return HAL_OK;
    }
    static hal_status_t do_reset(void* ctx) {
        auto* self = static_cast<FakeFlashBank*>(ctx);
        ++self->reset_calls;
        if (self->has_pending) {
            self->active_slot = self->pending_slot;
            self->has_pending = false;
        }
        return HAL_OK;
    }

    FakeFlashBank() {
        banks[0].assign(kTestSlotBytes, std::uint8_t{0xAAU});
        banks[1].assign(kTestSlotBytes, std::uint8_t{0xFFU});
        iface.ctx = this;
        iface.get_active_slot = do_get_active;
        iface.get_inactive_slot_info = do_get_inactive;
        iface.erase_sector = do_erase;
        iface.write_chunk = do_write;
        iface.read_chunk = do_read;
        iface.set_pending_slot = do_set_pending;
        iface.confirm_running_slot = do_confirm;
        iface.request_rollback = do_rollback;
        iface.get_min_security_version = do_get_min_ver;
        iface.commit_security_version = do_commit_ver;
        iface.trigger_reset = do_reset;
    }
};

struct FakeCrypto {
    bool reject_sig{false};
    bool enable_auth_hook{false};
    bool accept_auth_token{true};
    std::uint8_t seed_counter{1U};
    vf_hal_crypto_if_t iface{};

    static hal_status_t do_random(void* ctx, std::uint8_t* out_buf, std::size_t len) {
        auto* self = static_cast<FakeCrypto*>(ctx);
        for (std::size_t i = 0U; i < len; ++i) {
            out_buf[i] =
                static_cast<std::uint8_t>(self->seed_counter + static_cast<std::uint8_t>(i));
        }
        self->seed_counter = static_cast<std::uint8_t>(self->seed_counter + 7U);
        return HAL_OK;
    }
    static hal_status_t do_sha_init(void* ctx, vf_sha256_ctx_t* hash_ctx) {
        (void)ctx;
        FakeShaState st{};
        std::memcpy(hash_ctx->opaque, &st, sizeof(st));
        return HAL_OK;
    }
    static hal_status_t do_sha_update(void* ctx,
                                      vf_sha256_ctx_t* hash_ctx,
                                      const std::uint8_t* data,
                                      std::size_t len) {
        (void)ctx;
        FakeShaState st{};
        std::memcpy(&st, hash_ctx->opaque, sizeof(st));
        for (std::size_t i = 0U; i < len; ++i) {
            st.crc ^= static_cast<std::uint32_t>(data[i]);
            for (std::uint32_t bit = 0U; bit < 8U; ++bit) {
                st.crc = ((st.crc & 1U) != 0U) ? ((st.crc >> 1U) ^ 0xEDB88320U) : (st.crc >> 1U);
            }
        }
        st.len += static_cast<std::uint32_t>(len);
        std::memcpy(hash_ctx->opaque, &st, sizeof(st));
        return HAL_OK;
    }
    static hal_status_t do_sha_final(void* ctx,
                                     vf_sha256_ctx_t* hash_ctx,
                                     std::uint8_t out_digest[VF_CRYPTO_SHA256_BYTES]) {
        (void)ctx;
        FakeShaState st{};
        std::memcpy(&st, hash_ctx->opaque, sizeof(st));
        const std::uint32_t crc = (st.len == 0U) ? 0U : (st.crc ^ 0xFFFFFFFFU);
        out_digest[0] = static_cast<std::uint8_t>((crc >> 24U) & 0xFFU);
        out_digest[1] = static_cast<std::uint8_t>((crc >> 16U) & 0xFFU);
        out_digest[2] = static_cast<std::uint8_t>((crc >> 8U) & 0xFFU);
        out_digest[3] = static_cast<std::uint8_t>(crc & 0xFFU);
        for (std::size_t i = 4U; i < VF_CRYPTO_SHA256_BYTES; ++i) {
            out_digest[i] =
                static_cast<std::uint8_t>((crc ^ static_cast<std::uint32_t>(i)) & 0xFFU);
        }
        return HAL_OK;
    }
    static hal_status_t do_verify_sig(void* ctx,
                                      const std::uint8_t digest[VF_CRYPTO_SHA256_BYTES],
                                      const std::uint8_t* sig,
                                      std::size_t sig_len) {
        auto* self = static_cast<FakeCrypto*>(ctx);
        if (self->reject_sig || (sig_len != VF_CRYPTO_SIG_MAX_BYTES)) {
            return HAL_ERR_AUTH;
        }
        for (std::size_t i = 0U; i < VF_CRYPTO_SHA256_BYTES; ++i) {
            if (sig[i] != static_cast<std::uint8_t>(digest[i] ^ kTestSigByte)) {
                return HAL_ERR_AUTH;
            }
        }
        return HAL_OK;
    }
    static hal_status_t do_compute_key(void* ctx,
                                       const std::uint8_t seed[VF_CRYPTO_SEED_BYTES],
                                       std::uint8_t out_key[VF_CRYPTO_KEY_BYTES]) {
        (void)ctx;
        for (std::size_t i = 0U; i < VF_CRYPTO_KEY_BYTES; ++i) {
            out_key[i] =
                static_cast<std::uint8_t>(seed[i % VF_CRYPTO_SEED_BYTES] ^ kTestSharedKeyByte);
        }
        return HAL_OK;
    }
    static hal_status_t do_verify_auth(void* ctx, const std::uint8_t* token, std::size_t len) {
        auto* self = static_cast<FakeCrypto*>(ctx);
        if (!self->accept_auth_token || (token == nullptr) || (len < 4U)) {
            return HAL_ERR_AUTH;
        }
        return HAL_OK;
    }

    explicit FakeCrypto(bool with_auth_hook = false) : enable_auth_hook(with_auth_hook) {
        iface.ctx = this;
        iface.get_random = do_random;
        iface.sha256_init = do_sha_init;
        iface.sha256_update = do_sha_update;
        iface.sha256_final = do_sha_final;
        iface.verify_signature = do_verify_sig;
        iface.compute_security_key = do_compute_key;
        iface.verify_auth_token = with_auth_hook ? do_verify_auth : nullptr;
    }
};

struct FakeCampaignSource {
    std::vector<std::uint8_t> image;
    vf_ota_manifest_t manifest{};
    std::uint32_t read_calls{0U};
    vf_hal_campaign_source_if_t iface{};

    void load_image(std::size_t size_bytes,
                    std::uint32_t sec_ver,
                    std::uint16_t target_addr = VF_DOIP_ECU_ADDR_DEFAULT,
                    bool corrupt_sig = false) {
        image.resize(size_bytes);
        for (std::size_t i = 0U; i < size_bytes; ++i) {
            image[i] = static_cast<std::uint8_t>((i * 31U + 17U) & 0xFFU);
        }
        manifest = vf_ota_manifest_t{};
        manifest.magic = VF_OTA_MANIFEST_MAGIC;
        manifest.manifest_version = VF_OTA_MANIFEST_VERSION;
        manifest.target_ecu_logical_addr = target_addr;
        manifest.image_size_bytes = static_cast<std::uint32_t>(size_bytes);
        manifest.security_version = sec_ver;
        manifest.signature_len = VF_CRYPTO_SIG_MAX_BYTES;
        compute_fake_digest(image.data(), image.size(), manifest.sha256);
        for (std::size_t i = 0U; i < VF_CRYPTO_SHA256_BYTES; ++i) {
            manifest.signature[i] = static_cast<std::uint8_t>(manifest.sha256[i] ^ kTestSigByte);
        }
        if (corrupt_sig) {
            manifest.signature[0] ^= 0xFFU;
        }
    }

    static hal_status_t do_get_manifest(void* ctx,
                                        vf_ota_manifest_t* out_manifest,
                                        std::uint32_t timeout_ms) {
        if ((out_manifest == nullptr) || (timeout_ms == 0U)) {
            return HAL_ERR_INVALID_ARG;
        }
        *out_manifest = static_cast<FakeCampaignSource*>(ctx)->manifest;
        return HAL_OK;
    }
    static hal_status_t do_read_chunk(void* ctx,
                                      std::uint32_t offset,
                                      std::uint8_t* out_buf,
                                      std::size_t req_len,
                                      std::size_t* out_len,
                                      std::uint32_t timeout_ms) {
        auto* self = static_cast<FakeCampaignSource*>(ctx);
        if ((timeout_ms == 0U) || (offset >= self->image.size()) ||
            (req_len > VF_CAMPAIGN_MAX_CHUNK_BYTES)) {
            return HAL_ERR_INVALID_ARG;
        }
        const std::size_t avail = self->image.size() - offset;
        const std::size_t to_copy = std::min(avail, req_len);
        std::memcpy(out_buf, self->image.data() + offset, to_copy);
        *out_len = to_copy;
        ++self->read_calls;
        return HAL_OK;
    }

    FakeCampaignSource() {
        iface.ctx = this;
        iface.get_manifest = do_get_manifest;
        iface.read_chunk = do_read_chunk;
    }
};

struct VirtualDoipBus {
    std::deque<std::vector<std::uint8_t>> udp_to_ecu;
    std::deque<std::vector<std::uint8_t>> udp_to_master;
    std::deque<std::vector<std::uint8_t>> tcp_to_ecu;
    std::deque<std::vector<std::uint8_t>> tcp_to_master;
    bool client_tls_active{true};
    bool server_accept_ready{false};
    bool client_connected{false};
    bool drop_next_transfer{false};
    std::uint32_t transfer_sends_seen{0U};
    std::uint32_t drop_on_transfer_send{0U};
    EcuOtaAgent* ecu{nullptr};
    vf_hal_doip_transport_if_t client_if{};
    vf_hal_doip_transport_if_t server_if{};

    static vf_doip_endpoint_t make_ep(std::uint16_t port) {
        vf_doip_endpoint_t ep{};
        ep.ip_bytes[0] = 192U;
        ep.ip_bytes[1] = 168U;
        ep.ip_bytes[2] = 4U;
        ep.ip_bytes[3] = 1U;
        ep.ip_len = 4U;
        ep.port = port;
        return ep;
    }

    static hal_status_t cli_udp_send(void* ctx,
                                     const vf_doip_endpoint_t* dest,
                                     const std::uint8_t* data,
                                     std::size_t len,
                                     std::uint32_t timeout_ms) {
        (void)dest;
        auto* self = static_cast<VirtualDoipBus*>(ctx);
        if (timeout_ms == 0U) {
            return HAL_ERR_INVALID_ARG;
        }
        self->udp_to_ecu.emplace_back(data, data + len);
        if (self->ecu != nullptr) {
            static_cast<void>(self->ecu->poll_once(10U));
        }
        return HAL_OK;
    }
    static hal_status_t cli_udp_recv(void* ctx,
                                     vf_doip_endpoint_t* out_src,
                                     std::uint8_t* out_buf,
                                     std::size_t cap,
                                     std::size_t* out_len,
                                     std::uint32_t timeout_ms) {
        (void)timeout_ms;
        auto* self = static_cast<VirtualDoipBus*>(ctx);
        if (self->udp_to_master.empty()) {
            return HAL_ERR_TIMEOUT;
        }
        const auto& pkt = self->udp_to_master.front();
        if (pkt.size() > cap) {
            return HAL_ERR_INVALID_ARG;
        }
        *out_src = make_ep(VF_DOIP_UDP_DISCOVERY_PORT);
        std::memcpy(out_buf, pkt.data(), pkt.size());
        *out_len = pkt.size();
        self->udp_to_master.pop_front();
        return HAL_OK;
    }
    static hal_status_t cli_tcp_connect(void* ctx,
                                        const vf_doip_endpoint_t* dest,
                                        bool use_tls,
                                        std::uint32_t timeout_ms) {
        (void)dest;
        auto* self = static_cast<VirtualDoipBus*>(ctx);
        if (timeout_ms == 0U) {
            return HAL_ERR_INVALID_ARG;
        }
        self->client_tls_active = use_tls;
        self->client_connected = true;
        self->server_accept_ready = true;
        return HAL_OK;
    }
    static hal_status_t cli_tcp_send(void* ctx,
                                     const std::uint8_t* data,
                                     std::size_t len,
                                     std::uint32_t timeout_ms) {
        auto* self = static_cast<VirtualDoipBus*>(ctx);
        if (timeout_ms == 0U) {
            return HAL_ERR_INVALID_ARG;
        }
        if ((len > 12U) && (data[12] == VF_UDS_SID_TRANSFER_DATA)) {
            ++self->transfer_sends_seen;
            if (self->drop_next_transfer ||
                ((self->drop_on_transfer_send > 0U) &&
                 (self->transfer_sends_seen == self->drop_on_transfer_send))) {
                self->drop_next_transfer = false;
                return HAL_ERR_TIMEOUT;
            }
        }
        self->tcp_to_ecu.emplace_back(data, data + len);
        if (self->ecu != nullptr) {
            static_cast<void>(self->ecu->poll_once(10U));
        }
        return HAL_OK;
    }
    static hal_status_t cli_tcp_recv(void* ctx,
                                     std::uint8_t* out_buf,
                                     std::size_t cap,
                                     std::size_t* out_len,
                                     std::uint32_t timeout_ms) {
        (void)timeout_ms;
        auto* self = static_cast<VirtualDoipBus*>(ctx);
        if (self->tcp_to_master.empty()) {
            return HAL_ERR_TIMEOUT;
        }
        const auto& pkt = self->tcp_to_master.front();
        if (pkt.size() > cap) {
            return HAL_ERR_INVALID_ARG;
        }
        std::memcpy(out_buf, pkt.data(), pkt.size());
        *out_len = pkt.size();
        self->tcp_to_master.pop_front();
        return HAL_OK;
    }
    static void cli_tcp_close(void* ctx) {
        static_cast<VirtualDoipBus*>(ctx)->client_connected = false;
    }
    static bool is_tls(void* ctx) {
        return static_cast<VirtualDoipBus*>(ctx)->client_tls_active;
    }

    static hal_status_t srv_udp_send(void* ctx,
                                     const vf_doip_endpoint_t* dest,
                                     const std::uint8_t* data,
                                     std::size_t len,
                                     std::uint32_t timeout_ms) {
        (void)dest;
        (void)timeout_ms;
        static_cast<VirtualDoipBus*>(ctx)->udp_to_master.emplace_back(data, data + len);
        return HAL_OK;
    }
    static hal_status_t srv_udp_recv(void* ctx,
                                     vf_doip_endpoint_t* out_src,
                                     std::uint8_t* out_buf,
                                     std::size_t cap,
                                     std::size_t* out_len,
                                     std::uint32_t timeout_ms) {
        (void)timeout_ms;
        auto* self = static_cast<VirtualDoipBus*>(ctx);
        if (self->udp_to_ecu.empty()) {
            return HAL_ERR_TIMEOUT;
        }
        const auto& pkt = self->udp_to_ecu.front();
        if (pkt.size() > cap) {
            return HAL_ERR_INVALID_ARG;
        }
        *out_src = make_ep(VF_DOIP_UDP_DISCOVERY_PORT);
        std::memcpy(out_buf, pkt.data(), pkt.size());
        *out_len = pkt.size();
        self->udp_to_ecu.pop_front();
        return HAL_OK;
    }
    static hal_status_t srv_tcp_accept(void* ctx,
                                       vf_doip_endpoint_t* out_peer,
                                       std::uint32_t timeout_ms) {
        (void)timeout_ms;
        auto* self = static_cast<VirtualDoipBus*>(ctx);
        if (!self->server_accept_ready) {
            return HAL_ERR_TIMEOUT;
        }
        self->server_accept_ready = false;
        *out_peer = make_ep(VF_DOIP_TCP_PORT_TLS);
        return HAL_OK;
    }
    static hal_status_t srv_tcp_send(void* ctx,
                                     const std::uint8_t* data,
                                     std::size_t len,
                                     std::uint32_t timeout_ms) {
        (void)timeout_ms;
        static_cast<VirtualDoipBus*>(ctx)->tcp_to_master.emplace_back(data, data + len);
        return HAL_OK;
    }
    static hal_status_t srv_tcp_recv(void* ctx,
                                     std::uint8_t* out_buf,
                                     std::size_t cap,
                                     std::size_t* out_len,
                                     std::uint32_t timeout_ms) {
        (void)timeout_ms;
        auto* self = static_cast<VirtualDoipBus*>(ctx);
        if (self->tcp_to_ecu.empty()) {
            return HAL_ERR_TIMEOUT;
        }
        const auto& pkt = self->tcp_to_ecu.front();
        if (pkt.size() > cap) {
            return HAL_ERR_INVALID_ARG;
        }
        std::memcpy(out_buf, pkt.data(), pkt.size());
        *out_len = pkt.size();
        self->tcp_to_ecu.pop_front();
        return HAL_OK;
    }
    static void srv_tcp_close(void* ctx) {
        static_cast<VirtualDoipBus*>(ctx)->server_accept_ready = false;
    }

    VirtualDoipBus() {
        client_if.ctx = this;
        client_if.udp_send = cli_udp_send;
        client_if.udp_recv = cli_udp_recv;
        client_if.tcp_connect = cli_tcp_connect;
        client_if.tcp_send = cli_tcp_send;
        client_if.tcp_recv = cli_tcp_recv;
        client_if.tcp_close = cli_tcp_close;
        client_if.is_tls_active = is_tls;

        server_if.ctx = this;
        server_if.udp_send = srv_udp_send;
        server_if.udp_recv = srv_udp_recv;
        server_if.tcp_accept = srv_tcp_accept;
        server_if.tcp_send = srv_tcp_send;
        server_if.tcp_recv = srv_tcp_recv;
        server_if.tcp_close = srv_tcp_close;
        server_if.is_tls_active = is_tls;
    }
};

class VinfastOtaLoopbackFixture : public ::testing::Test {
   protected:
    FakeClock clock_;
    FakeWatchdog wdt_ecu_;
    FakeWatchdog wdt_master_;
    FakeNvm nvm_ecu_;
    FakeNvm nvm_master_;
    FakeVehicleState vstate_{&clock_};
    FakeFlashBank flash_;
    FakeCrypto crypto_{true};
    FakeCampaignSource source_;
    VirtualDoipBus bus_;
    EcuOtaAgent ecu_;
    OtaMaster master_;

    void init_nodes(bool require_tls = true,
                    std::uint16_t max_block_length = VF_UDS_MAX_BLOCK_LENGTH,
                    bool confirm_boot = true) {
        bus_.udp_to_ecu.clear();
        bus_.udp_to_master.clear();
        bus_.tcp_to_ecu.clear();
        bus_.tcp_to_master.clear();
        bus_.server_accept_ready = false;
        bus_.client_connected = false;
        bus_.client_tls_active = require_tls;
        bus_.ecu = &ecu_;
        EcuOtaAgentHal ecu_hal{};
        ecu_hal.clock = &clock_.iface;
        ecu_hal.watchdog = &wdt_ecu_.iface;
        ecu_hal.nvm = &nvm_ecu_.iface;
        ecu_hal.doip_transport = &bus_.server_if;
        ecu_hal.flash_bank = &flash_.iface;
        ecu_hal.crypto = &crypto_.iface;
        ecu_hal.vehicle_state = &vstate_.iface;

        EcuOtaAgentConfig ecu_cfg{};
        ecu_cfg.require_tls = require_tls;
        ecu_cfg.max_block_length = max_block_length;
        const char* vin = "VF8POC12345678901";
        std::memcpy(ecu_cfg.vin, vin, kDoipVinBytes);
        ASSERT_EQ(HAL_OK, ecu_.init(ecu_hal, ecu_cfg));
        if (confirm_boot) {
            ASSERT_EQ(HAL_OK, ecu_.confirm_post_boot_health());
        }

        OtaMasterHal master_hal{};
        master_hal.clock = &clock_.iface;
        master_hal.watchdog = &wdt_master_.iface;
        master_hal.nvm = &nvm_master_.iface;
        master_hal.doip_transport = &bus_.client_if;
        master_hal.crypto = &crypto_.iface;
        master_hal.vehicle_state = &vstate_.iface;
        master_hal.campaign_source = &source_.iface;

        OtaMasterConfig master_cfg{};
        master_cfg.target_endpoint = VirtualDoipBus::make_ep(VF_DOIP_TCP_PORT_TLS);
        master_cfg.require_tls = require_tls;
        ASSERT_EQ(HAL_OK, master_.init(master_hal, master_cfg));
    }

    void run_master_until_terminal(std::uint32_t max_steps = 400U) {
        for (std::uint32_t i = 0U; i < max_steps; ++i) {
            const MasterState st = master_.state();
            if ((st == MasterState::kCompleted) || (st == MasterState::kAbortedSafe)) {
                break;
            }
            static_cast<void>(master_.step());
        }
    }

    std::size_t send_uds(const std::vector<std::uint8_t>& req, std::vector<std::uint8_t>& resp) {
        resp.assign(256U, 0U);
        std::size_t resp_len = 0U;
        const hal_status_t st =
            ecu_.handle_uds_request(req.data(), req.size(), resp.data(), resp.size(), resp_len);
        EXPECT_EQ(HAL_OK, st);
        resp.resize(resp_len);
        return resp_len;
    }

    void enter_unlocked_programming() {
        std::vector<std::uint8_t> resp;
        send_uds({0x10U, 0x03U}, resp);
        ASSERT_EQ(0x50U, resp[0]);
        send_uds({0x10U, 0x02U}, resp);
        ASSERT_EQ(0x50U, resp[0]);
        send_uds({0x27U, 0x01U}, resp);
        ASSERT_EQ(2U + VF_CRYPTO_SEED_BYTES, resp.size());
        std::uint8_t key[VF_CRYPTO_KEY_BYTES]{};
        ASSERT_EQ(HAL_OK, crypto_.iface.compute_security_key(crypto_.iface.ctx, &resp[2], key));
        std::vector<std::uint8_t> key_req{0x27U, 0x02U};
        key_req.insert(key_req.end(), key, key + VF_CRYPTO_KEY_BYTES);
        send_uds(key_req, resp);
        ASSERT_EQ(0x67U, resp[0]);
    }
};

// TEST-001: DoIP ISO 13400-2:2019 codec validation & TLS Required (0x07) rejection.
TEST_F(VinfastOtaLoopbackFixture, DoipCodecAndTlsRequiredPolicy_TEST001) {
    std::uint8_t buf[VF_DOIP_MAX_PACKET_BYTES]{};
    std::size_t len = 0U;
    DoipHeader hdr{0x02U, 0xFDU, VF_DOIP_PT_VEHICLE_ID_REQ, 0U};
    EXPECT_EQ(HAL_ERR_INVALID_ARG, encode_doip_header(hdr, buf, sizeof(buf)));

    buf[0] = 0x02U;
    buf[1] = 0xFDU;
    EXPECT_EQ(HAL_ERR_CRC, decode_doip_header(buf, VF_DOIP_HEADER_BYTES, hdr));

    DoipVehicleAnnouncement ann{};
    ann.logical_address = VF_DOIP_ECU_ADDR_DEFAULT;
    ann.vin[0] = 'V';
    ASSERT_EQ(HAL_OK, encode_vehicle_announcement(ann, buf, sizeof(buf), len));
    DoipVehicleAnnouncement parsed{};
    ASSERT_EQ(HAL_OK, decode_vehicle_announcement(buf, len, parsed));
    EXPECT_EQ(parsed.logical_address, VF_DOIP_ECU_ADDR_DEFAULT);
    EXPECT_EQ(parsed.vin[0], 'V');

    init_nodes(true);
    source_.load_image(2048U, 3U);
    bus_.client_tls_active = false;
    OtaMasterHal mh{};
    mh.clock = &clock_.iface;
    mh.watchdog = &wdt_master_.iface;
    mh.nvm = &nvm_master_.iface;
    mh.doip_transport = &bus_.client_if;
    mh.crypto = &crypto_.iface;
    mh.vehicle_state = &vstate_.iface;
    mh.campaign_source = &source_.iface;
    OtaMasterConfig mc{};
    mc.target_endpoint = VirtualDoipBus::make_ep(VF_DOIP_TCP_PORT_UNSECURED);
    mc.require_tls = false;
    ASSERT_EQ(HAL_OK, master_.init(mh, mc));
    ASSERT_EQ(HAL_OK, master_.start_campaign());
    run_master_until_terminal(10U);
    EXPECT_EQ(MasterState::kAbortedSafe, master_.state());
    EXPECT_EQ(OtaAbortReason::kTlsRequired, master_.telemetry().abort_reason);
}

// TEST-002: UDS 0x10 sessions, 0x3E TesterPresent suppress bit, and S3 timeout reversion.
TEST_F(VinfastOtaLoopbackFixture, UdsSessionTesterPresentAndS3Timeout_TEST002) {
    init_nodes();
    std::vector<std::uint8_t> resp;
    send_uds({0x10U, 0x02U}, resp);
    EXPECT_EQ(0x7FU, resp[0]);
    EXPECT_EQ(VF_UDS_NRC_SUBFUNC_NOT_IN_SESSION, resp[2]);

    send_uds({0x10U, 0x03U}, resp);
    EXPECT_EQ(UdsSession::kExtended, ecu_.session());

    EXPECT_EQ(0U, send_uds({0x3EU, 0x80U}, resp));
    clock_.now_ms += VF_UDS_S3_SERVER_MS - 100U;
    ASSERT_EQ(HAL_OK, ecu_.tick());
    EXPECT_EQ(UdsSession::kExtended, ecu_.session());

    clock_.now_ms += 200U;
    ASSERT_EQ(HAL_OK, ecu_.tick());
    EXPECT_EQ(UdsSession::kDefault, ecu_.session());
    EXPECT_FALSE(ecu_.telemetry().security_unlocked);
}

// TEST-003: Vehicle Safe Preconditions reject unsafe speed, gear, HV drive, LV rail, or stale age.
TEST_F(VinfastOtaLoopbackFixture, VehiclePreconditionsFailClosed_TEST003) {
    init_nodes();
    std::vector<std::uint8_t> resp;
    send_uds({0x10U, 0x03U}, resp);

    vstate_.speed_kmh_x10 = 5U;
    send_uds({0x10U, 0x02U}, resp);
    EXPECT_EQ(VF_UDS_NRC_CONDITIONS_NOT_CORRECT, resp[2]);

    vstate_.speed_kmh_x10 = 0U;
    vstate_.gear = VF_GEAR_DRIVE;
    send_uds({0x31U, 0x01U, 0x02U, 0x03U}, resp);
    EXPECT_EQ(VF_UDS_NRC_CONDITIONS_NOT_CORRECT, resp[2]);

    vstate_.gear = VF_GEAR_PARK;
    vstate_.lv_battery_mv = 11500U;
    send_uds({0x10U, 0x02U}, resp);
    EXPECT_EQ(VF_UDS_NRC_CONDITIONS_NOT_CORRECT, resp[2]);

    vstate_.lv_battery_mv = 13200U;
    vstate_.age_ms = VF_VEHICLE_STATE_MAX_AGE_MS + 10U;
    send_uds({0x10U, 0x02U}, resp);
    EXPECT_EQ(VF_UDS_NRC_CONDITIONS_NOT_CORRECT, resp[2]);
}

// TEST-004: UDS 0x27 sequence/lockout/delay protection and 0x29 authentication hook.
TEST_F(VinfastOtaLoopbackFixture, SecurityAccessLockoutAndAuthHook_TEST004) {
    init_nodes();
    std::vector<std::uint8_t> resp;
    send_uds({0x10U, 0x03U}, resp);
    send_uds({0x10U, 0x02U}, resp);

    std::vector<std::uint8_t> bad_key(2U + VF_CRYPTO_KEY_BYTES, 0x00U);
    bad_key[0] = 0x27U;
    bad_key[1] = 0x02U;
    send_uds(bad_key, resp);
    EXPECT_EQ(VF_UDS_NRC_REQUEST_SEQUENCE_ERR, resp[2]);

    for (int i = 0; i < 2; ++i) {
        send_uds({0x27U, 0x01U}, resp);
        send_uds(bad_key, resp);
        EXPECT_EQ(VF_UDS_NRC_INVALID_KEY, resp[2]);
    }
    send_uds({0x27U, 0x01U}, resp);
    send_uds(bad_key, resp);
    EXPECT_EQ(VF_UDS_NRC_EXCEEDED_ATTEMPTS, resp[2]);

    send_uds({0x27U, 0x01U}, resp);
    EXPECT_EQ(VF_UDS_NRC_TIME_DELAY_NOT_EXPIRED, resp[2]);

    clock_.now_ms += VF_UDS_SECURITY_LOCKOUT_MS;
    send_uds({0x29U, 0x01U, 0x01U, 0x02U, 0x03U, 0x04U}, resp);
    EXPECT_EQ(0x69U, resp[0]);
    EXPECT_TRUE(ecu_.telemetry().security_unlocked);
    send_uds({0x29U, 0x00U}, resp);
    EXPECT_FALSE(ecu_.telemetry().security_unlocked);
}

// TEST-005 & TEST-006: RoutineControl 0x31 gating, 0x34 bounds, 0x36 BSC wraparound (255 -> 0),
// 0x37.
TEST_F(VinfastOtaLoopbackFixture, RoutineControlAndBscWraparound_TEST005_TEST006) {
    init_nodes(true, 10U);  // 8-byte payload chunks -> 260 blocks to force BSC wraparound 255 -> 0!
    std::vector<std::uint8_t> resp;
    send_uds({0x10U, 0x03U}, resp);
    send_uds({0x10U, 0x02U}, resp);
    send_uds({0x31U, 0x01U, 0xFFU, 0x00U}, resp);
    EXPECT_EQ(VF_UDS_NRC_SECURITY_ACCESS_DENIED, resp[2]);

    enter_unlocked_programming();
    send_uds({0x31U, 0x01U, 0xFFU, 0x00U}, resp);
    ASSERT_EQ(0x71U, resp[0]);
    EXPECT_EQ(4U, flash_.erase_calls);

    // Oversize image rejected by 0x34.
    send_uds({0x34U, 0x00U, 0x44U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x01U, 0x00U, 0x00U}, resp);
    EXPECT_EQ(VF_UDS_NRC_REQUEST_OUT_OF_RANGE, resp[2]);

    // 260 * 8 = 2080 bytes forces sequence counter 1..255 -> 0..4.
    send_uds({0x34U, 0x00U, 0x44U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x08U, 0x20U}, resp);
    ASSERT_EQ(0x74U, resp[0]);

    // Wrong sequence counter rejected.
    send_uds({0x36U, 0x05U, 1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U}, resp);
    EXPECT_EQ(VF_UDS_NRC_WRONG_BLOCK_SEQ_COUNTER, resp[2]);

    std::uint8_t bsc = 1U;
    for (std::uint32_t i = 0U; i < 260U; ++i) {
        std::vector<std::uint8_t> blk{0x36U, bsc, 1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U};
        send_uds(blk, resp);
        ASSERT_EQ(0x76U, resp[0]);
        ASSERT_EQ(bsc, resp[1]);
        bsc = static_cast<std::uint8_t>(bsc + 1U);
    }
    EXPECT_EQ(5U, bsc);
    send_uds({0x37U}, resp);
    EXPECT_EQ(0x77U, resp[0]);
    EXPECT_EQ(AgentState::kTransferComplete, ecu_.state());
}

// TEST-007 & TEST-008: Manifest CRC/signature/anti-rollback rejection & active slot protection.
TEST_F(VinfastOtaLoopbackFixture, ManifestIntegrityAntiRollbackAndActiveSlotGuard_TEST007_TEST008) {
    init_nodes();
    enter_unlocked_programming();
    std::vector<std::uint8_t> resp;
    send_uds({0x31U, 0x01U, 0xFFU, 0x00U}, resp);
    ASSERT_EQ(0x71U, resp[0]);

    source_.load_image(512U, 1U);  // Downgrade (min_security_version = 2).
    send_uds({0x34U, 0x00U, 0x44U, 0U, 0U, 0U, 0U, 0U, 0U, 0x02U, 0x00U}, resp);
    ASSERT_EQ(0x74U, resp[0]);
    std::vector<std::uint8_t> blk{0x36U, 0x01U};
    blk.insert(blk.end(), source_.image.begin(), source_.image.end());
    send_uds(blk, resp);
    ASSERT_EQ(0x76U, resp[0]);
    send_uds({0x37U}, resp);
    ASSERT_EQ(0x77U, resp[0]);

    std::uint8_t man_buf[VF_OTA_MANIFEST_SERIALIZED_BYTES]{};
    ASSERT_EQ(HAL_OK, serialize_manifest(source_.manifest, man_buf, sizeof(man_buf)));
    std::vector<std::uint8_t> verify_req{0x31U, 0x01U, 0xFFU, 0x01U};
    verify_req.insert(verify_req.end(), man_buf, man_buf + sizeof(man_buf));
    send_uds(verify_req, resp);
    EXPECT_EQ(VF_UDS_NRC_PROGRAMMING_FAILURE, resp[2]);
    EXPECT_EQ(AgentState::kFaultSafeState, ecu_.state());
    EXPECT_FALSE(flash_.has_pending);
    EXPECT_FALSE(flash_.active_slot_modified);
    EXPECT_EQ(HAL_ERR_INVALID_ARG,
              flash_.iface.erase_sector(flash_.iface.ctx, flash_.active_slot, 0U, 100U));
    EXPECT_EQ(HAL_ERR_INVALID_ARG, flash_.iface.write_chunk(flash_.iface.ctx, flash_.active_slot,
                                                            0U, man_buf, 8U, 100U));
    EXPECT_TRUE(flash_.active_slot_modified);  // Guard recorded attempted active-slot access.
}

// TEST-009: Post-boot self-test failure triggers automatic dual-bank rollback.
TEST_F(VinfastOtaLoopbackFixture, PostBootSelfTestFailureTriggersRollback_TEST009) {
    flash_.active_slot = VF_FLASH_SLOT_B;
    nvm_ecu_.seed_boot_record(4U, false);  // Exceeds max_boot_attempts = 3.
    init_nodes(true, VF_UDS_MAX_BLOCK_LENGTH, false);
    EXPECT_NE(HAL_OK, ecu_.confirm_post_boot_health());
    EXPECT_EQ(1U, flash_.rollback_calls);
    EXPECT_EQ(VF_FLASH_SLOT_A, flash_.active_slot);
    EXPECT_EQ(AgentState::kFaultSafeState, ecu_.state());
}

// TEST-010 & TEST-011: Full 2-node streaming OTA Master <-> Agent happy path & ESP32-C3 budget.
TEST_F(VinfastOtaLoopbackFixture, FullTwoNodeStreamingOtaHappyPath_TEST010_TEST011) {
    init_nodes();
    source_.load_image(3072U, 3U);  // 3 * 1024 B streaming chunks.
    ASSERT_EQ(HAL_OK, master_.start_campaign());
    run_master_until_terminal();

    EXPECT_EQ(MasterState::kCompleted, master_.state());
    EXPECT_EQ(OtaAbortReason::kNone, master_.telemetry().abort_reason);
    EXPECT_EQ(3U, source_.read_calls);
    EXPECT_EQ(3072U, master_.telemetry().bytes_sent);
    EXPECT_EQ(1U, flash_.reset_calls);
    EXPECT_EQ(VF_FLASH_SLOT_B, flash_.active_slot);
    EXPECT_FALSE(flash_.active_slot_modified);
    EXPECT_EQ(0, std::memcmp(flash_.banks[VF_FLASH_SLOT_B].data(), source_.image.data(),
                             source_.image.size()));
    nvm_ecu_.seed_boot_record(1U, false);
    init_nodes(true, VF_UDS_MAX_BLOCK_LENGTH, false);
    EXPECT_EQ(HAL_OK, ecu_.confirm_post_boot_health());
    EXPECT_TRUE(ecu_.telemetry().post_boot_confirmed);
}

// TEST-012: OtaMaster handles NRC 0x78 ResponsePending while servicing SafetySupervisor watchdog.
TEST_F(VinfastOtaLoopbackFixture, ResponsePendingAndWatchdogTick_TEST012) {
    init_nodes();
    source_.load_image(1024U, 3U);
    ASSERT_EQ(HAL_OK, master_.start_campaign());
    ASSERT_EQ(HAL_OK, master_.step());  // Discovering -> RoutingActivating.
    ASSERT_EQ(HAL_OK, master_.step());  // RoutingActivating -> CheckingPreconditions.
    ASSERT_EQ(HAL_OK, master_.step());  // 0x31 0x0203
    ASSERT_EQ(HAL_OK, master_.step());  // 0x10 0x03
    ASSERT_EQ(HAL_OK, master_.step());  // 0x10 0x02
    ASSERT_EQ(HAL_OK, master_.step());  // 0x27 -> ErasingTarget.
    EXPECT_EQ(MasterState::kErasingTarget, master_.state());

    // Push a synthetic NRC 0x78 frame ahead of the real erase response on next receive.
    std::uint8_t nrc78[3]{0x7FU, VF_UDS_SID_ROUTINE_CONTROL, VF_UDS_NRC_RESPONSE_PENDING};
    std::uint8_t pkt[32]{};
    std::size_t pkt_len = 0U;
    ASSERT_EQ(HAL_OK, encode_diag_msg({VF_DOIP_ECU_ADDR_DEFAULT, VF_DOIP_TESTER_ADDR_DEFAULT},
                                      nrc78, sizeof(nrc78), pkt, sizeof(pkt), pkt_len));
    const std::uint32_t wdt_before = wdt_master_.kick_count;
    bus_.tcp_to_master.emplace_back(pkt, pkt + pkt_len);
    // Reorder inside test: inject positive ACK first? Better: pop after real ACK via direct call.
    bus_.tcp_to_master.clear();
    bus_.tcp_to_ecu.clear();

    // Send ACK + NRC 0x78 + real 0x71 positive response directly in queue with ecu detached.
    bus_.ecu = nullptr;
    std::uint8_t ack_pkt[32]{};
    std::size_t ack_len = 0U;
    ASSERT_EQ(HAL_OK,
              encode_diag_ack(true, {VF_DOIP_ECU_ADDR_DEFAULT, VF_DOIP_TESTER_ADDR_DEFAULT, 0U},
                              ack_pkt, sizeof(ack_pkt), ack_len));
    std::uint8_t pos71[5]{0x71U, 0x01U, 0xFFU, 0x00U, 0x00U};
    std::uint8_t pos_pkt[32]{};
    std::size_t pos_len = 0U;
    ASSERT_EQ(HAL_OK, encode_diag_msg({VF_DOIP_ECU_ADDR_DEFAULT, VF_DOIP_TESTER_ADDR_DEFAULT},
                                      pos71, sizeof(pos71), pos_pkt, sizeof(pos_pkt), pos_len));
    bus_.tcp_to_master.emplace_back(ack_pkt, ack_pkt + ack_len);
    bus_.tcp_to_master.emplace_back(pkt, pkt + pkt_len);
    bus_.tcp_to_master.emplace_back(pos_pkt, pos_pkt + pos_len);

    ASSERT_EQ(HAL_OK, master_.step());
    EXPECT_EQ(MasterState::kRequestingDownload, master_.state());
    EXPECT_GT(wdt_master_.kick_count, wdt_before);
}

// TEST-013: Static RAM budgets, manifest codec round-trip, and ESP32-C3 stub guard checks.
TEST(VinfastOtaContractAndStubTest, BudgetsManifestCodecAndEsp32C3Stub_TEST013) {
    EXPECT_LE(sizeof(EcuOtaAgent), 4096U);
    EXPECT_LE(sizeof(OtaMaster), 4096U);

    vf_ota_manifest_t man{};
    man.magic = VF_OTA_MANIFEST_MAGIC;
    man.manifest_version = VF_OTA_MANIFEST_VERSION;
    man.target_ecu_logical_addr = VF_DOIP_ECU_ADDR_DEFAULT;
    man.image_size_bytes = 1024U;
    man.security_version = 5U;
    man.signature_len = VF_CRYPTO_SIG_MAX_BYTES;
    std::uint8_t wire[VF_OTA_MANIFEST_SERIALIZED_BYTES]{};
    ASSERT_EQ(HAL_OK, serialize_manifest(man, wire, sizeof(wire)));

    vf_ota_manifest_t decoded{};
    ASSERT_EQ(HAL_OK, deserialize_manifest(wire, sizeof(wire), decoded));
    EXPECT_EQ(decoded.security_version, 5U);

    wire[10] ^= 0x01U;
    EXPECT_EQ(HAL_ERR_CRC, deserialize_manifest(wire, sizeof(wire), decoded));

    EXPECT_EQ(HAL_ERR_INVALID_ARG, vf_esp32c3_hal_stub_init(nullptr));
    vf_esp32c3_hal_bundle_t bundle{};
    ASSERT_EQ(HAL_OK, vf_esp32c3_hal_stub_init(&bundle));
    EXPECT_TRUE(vf_hal_doip_is_valid_client(&bundle.doip_transport));
    EXPECT_TRUE(vf_hal_doip_is_valid_server(&bundle.doip_transport));
    EXPECT_TRUE(vf_hal_flash_bank_is_valid(&bundle.flash_bank));
    EXPECT_TRUE(vf_hal_crypto_is_valid(&bundle.crypto));
    EXPECT_TRUE(vf_hal_vehicle_state_is_valid(&bundle.vehicle_state));
    EXPECT_TRUE(vf_hal_campaign_source_is_valid(&bundle.campaign_source));
    vf_flash_slot_t slot = VF_FLASH_SLOT_A;
    EXPECT_EQ(HAL_ERR_UNSUPPORTED, bundle.flash_bank.get_active_slot(nullptr, &slot));
    EXPECT_EQ(HAL_ERR_INVALID_ARG, bundle.flash_bank.get_active_slot(nullptr, nullptr));
}

// TEST-014: Fault injection suite — transient retry succeeds, bad signature aborts,
// power-loss mid-0x36 retains active Slot A, and vehicle moving mid-campaign aborts safely.
TEST_F(VinfastOtaLoopbackFixture, FaultInjectionEndToEnd_TEST014) {
    // 1. Transient single block drop retries and completes.
    init_nodes();
    source_.load_image(2048U, 3U);
    bus_.drop_on_transfer_send = 1U;
    ASSERT_EQ(HAL_OK, master_.start_campaign());
    run_master_until_terminal();
    EXPECT_EQ(MasterState::kCompleted, master_.state());

    // 2. Corrupted signature aborts safely without switching slots.
    flash_.active_slot = VF_FLASH_SLOT_A;
    flash_.has_pending = false;
    flash_.reset_calls = 0U;
    bus_.drop_on_transfer_send = 0U;
    init_nodes();
    source_.load_image(1024U, 4U, VF_DOIP_ECU_ADDR_DEFAULT, true);
    ASSERT_EQ(HAL_OK, master_.start_campaign());
    run_master_until_terminal();
    EXPECT_EQ(MasterState::kAbortedSafe, master_.state());
    EXPECT_EQ(OtaAbortReason::kVerifyFailed, master_.telemetry().abort_reason);
    EXPECT_EQ(VF_FLASH_SLOT_A, flash_.active_slot);
    EXPECT_EQ(0U, flash_.reset_calls);

    // 3. Vehicle starts moving mid-transfer -> aborts safely, Slot A retained.
    init_nodes();
    source_.load_image(3072U, 4U);
    ASSERT_EQ(HAL_OK, master_.start_campaign());
    for (int i = 0; i < 8; ++i) {
        ASSERT_EQ(HAL_OK, master_.step());
    }
    ASSERT_EQ(MasterState::kTransferringBlocks, master_.state());
    vstate_.speed_kmh_x10 = 25U;
    static_cast<void>(master_.step());
    EXPECT_EQ(MasterState::kAbortedSafe, master_.state());
    EXPECT_EQ(OtaAbortReason::kPreconditionUnsafe, master_.telemetry().abort_reason);
    EXPECT_EQ(VF_FLASH_SLOT_A, flash_.active_slot);

    // 4. Simulated power-loss mid-0x36 transfer retains active Slot A and recovers cleanly.
    vstate_.speed_kmh_x10 = 0U;
    flash_.active_slot = VF_FLASH_SLOT_A;
    flash_.has_pending = false;
    flash_.active_slot_modified = false;
    init_nodes();
    source_.load_image(3072U, 4U);
    ASSERT_EQ(HAL_OK, master_.start_campaign());
    for (int i = 0; i < 9; ++i) {
        ASSERT_EQ(HAL_OK, master_.step());
    }
    ASSERT_EQ(MasterState::kTransferringBlocks, master_.state());
    EXPECT_GT(ecu_.telemetry().bytes_received, 0U);
    EXPECT_LT(ecu_.telemetry().bytes_received, 3072U);

    // Sudden power-loss / reboot without committing Slot B.
    init_nodes();
    EXPECT_EQ(VF_FLASH_SLOT_A, flash_.active_slot);
    EXPECT_FALSE(flash_.has_pending);
    EXPECT_FALSE(flash_.active_slot_modified);
    EXPECT_EQ(UdsSession::kDefault, ecu_.session());
    EXPECT_FALSE(ecu_.telemetry().security_unlocked);

    // Fresh campaign after reboot completes cleanly onto Slot B.
    ASSERT_EQ(HAL_OK, master_.start_campaign());
    run_master_until_terminal();
    EXPECT_EQ(MasterState::kCompleted, master_.state());
    EXPECT_EQ(VF_FLASH_SLOT_B, flash_.active_slot);
}

// TEST-015: Complete 8-phase OTA firmware verification lifecycle covering
// preconditions, auth, bank erase/transfer guards, 6-gate manifest/hash/sig
// checks, pre-commit safety re-check, post-boot read-back confirmation,
// ping-pong B->A fault rollback back to B, and clean B->A recovery onto A.
TEST_F(VinfastOtaLoopbackFixture, FullMultiPhaseFirmwareVerificationLifecycle_TEST015) {
    auto make_image = [](std::size_t size_bytes, std::uint8_t salt) {
        std::vector<std::uint8_t> img(size_bytes, 0U);
        for (std::size_t i = 0U; i < size_bytes; ++i) {
            img[i] = static_cast<std::uint8_t>((i * 37U + salt * 13U + 7U) & 0xFFU);
        }
        return img;
    };

    auto make_signed_manifest = [](const std::vector<std::uint8_t>& img, std::uint32_t sec_ver,
                                   std::uint16_t target_addr = VF_DOIP_ECU_ADDR_DEFAULT,
                                   std::uint32_t declared_size_override = 0U,
                                   bool corrupt_sig = false) {
        vf_ota_manifest_t man{};
        man.magic = VF_OTA_MANIFEST_MAGIC;
        man.manifest_version = VF_OTA_MANIFEST_VERSION;
        man.target_ecu_logical_addr = target_addr;
        man.image_size_bytes = (declared_size_override > 0U)
                                   ? declared_size_override
                                   : static_cast<std::uint32_t>(img.size());
        man.security_version = sec_ver;
        man.signature_len = VF_CRYPTO_SIG_MAX_BYTES;
        compute_fake_digest(img.data(), img.size(), man.sha256);
        for (std::size_t i = 0U; i < VF_CRYPTO_SHA256_BYTES; ++i) {
            man.signature[i] = static_cast<std::uint8_t>(man.sha256[i] ^ kTestSigByte);
        }
        if (corrupt_sig) {
            man.signature[0] ^= 0xFFU;
        }
        return man;
    };

    auto send_verify = [&](const vf_ota_manifest_t& man, std::vector<std::uint8_t>& resp,
                           bool flip_crc_byte = false) {
        std::uint8_t wire[VF_OTA_MANIFEST_SERIALIZED_BYTES]{};
        ASSERT_EQ(HAL_OK, serialize_manifest(man, wire, sizeof(wire)));
        if (flip_crc_byte) {
            wire[10] ^= 0x01U;
        }
        std::vector<std::uint8_t> req{0x31U, 0x01U, 0xFFU, 0x01U};
        req.insert(req.end(), wire, wire + sizeof(wire));
        send_uds(req, resp);
    };

    auto transfer_payload_for_verify = [&](const std::vector<std::uint8_t>& img) {
        std::vector<std::uint8_t> resp;
        send_uds({0x10U, 0x01U}, resp);
        ASSERT_EQ(0x50U, resp[0]);
        enter_unlocked_programming();
        send_uds({0x31U, 0x01U, 0xFFU, 0x00U}, resp);
        ASSERT_EQ(5U, resp.size());
        ASSERT_EQ(0x71U, resp[0]);
        ASSERT_EQ(0x00U, resp[4]);

        const auto total = static_cast<std::uint32_t>(img.size());
        send_uds({0x34U, 0x00U, 0x44U, 0x00U, 0x00U, 0x00U, 0x00U,
                  static_cast<std::uint8_t>((total >> 24U) & 0xFFU),
                  static_cast<std::uint8_t>((total >> 16U) & 0xFFU),
                  static_cast<std::uint8_t>((total >> 8U) & 0xFFU),
                  static_cast<std::uint8_t>(total & 0xFFU)},
                 resp);
        ASSERT_EQ(4U, resp.size());
        ASSERT_EQ(0x74U, resp[0]);

        std::size_t offset = 0U;
        std::uint8_t bsc = 1U;
        while (offset < img.size()) {
            const std::size_t chunk_len =
                std::min<std::size_t>(img.size() - offset, VF_FLASH_MAX_WRITE_CHUNK_BYTES);
            std::vector<std::uint8_t> blk{0x36U, bsc};
            blk.insert(blk.end(), img.begin() + static_cast<std::ptrdiff_t>(offset),
                       img.begin() + static_cast<std::ptrdiff_t>(offset + chunk_len));
            send_uds(blk, resp);
            ASSERT_EQ(2U, resp.size());
            ASSERT_EQ(0x76U, resp[0]);
            ASSERT_EQ(bsc, resp[1]);
            offset += chunk_len;
            bsc = static_cast<std::uint8_t>(bsc + 1U);
        }
        send_uds({0x37U}, resp);
        ASSERT_EQ(1U, resp.size());
        ASSERT_EQ(0x77U, resp[0]);
        ASSERT_EQ(AgentState::kTransferComplete, ecu_.state());
    };

    auto reset_vstate_safe = [&]() {
        vstate_.speed_kmh_x10 = 0U;
        vstate_.gear = VF_GEAR_PARK;
        vstate_.hv_drive_active = 0U;
        vstate_.lv_battery_mv = 13200U;
        vstate_.age_ms = 10U;
    };

    // Phase 1: Vehicle preconditions fail-closed matrix (0x31 0x0203).
    init_nodes();
    std::vector<std::uint8_t> resp;
    vstate_.speed_kmh_x10 = 5U;
    send_uds({0x31U, 0x01U, 0x02U, 0x03U}, resp);
    EXPECT_EQ(0x7FU, resp[0]);
    EXPECT_EQ(VF_UDS_NRC_CONDITIONS_NOT_CORRECT, resp[2]);

    reset_vstate_safe();
    vstate_.gear = VF_GEAR_DRIVE;
    send_uds({0x31U, 0x01U, 0x02U, 0x03U}, resp);
    EXPECT_EQ(0x7FU, resp[0]);
    EXPECT_EQ(VF_UDS_NRC_CONDITIONS_NOT_CORRECT, resp[2]);

    reset_vstate_safe();
    vstate_.hv_drive_active = 1U;
    send_uds({0x31U, 0x01U, 0x02U, 0x03U}, resp);
    EXPECT_EQ(0x7FU, resp[0]);
    EXPECT_EQ(VF_UDS_NRC_CONDITIONS_NOT_CORRECT, resp[2]);

    reset_vstate_safe();
    vstate_.lv_battery_mv = 11500U;
    send_uds({0x31U, 0x01U, 0x02U, 0x03U}, resp);
    EXPECT_EQ(0x7FU, resp[0]);
    EXPECT_EQ(VF_UDS_NRC_CONDITIONS_NOT_CORRECT, resp[2]);

    reset_vstate_safe();
    vstate_.age_ms = VF_VEHICLE_STATE_MAX_AGE_MS + 10U;
    send_uds({0x31U, 0x01U, 0x02U, 0x03U}, resp);
    EXPECT_EQ(0x7FU, resp[0]);
    EXPECT_EQ(VF_UDS_NRC_CONDITIONS_NOT_CORRECT, resp[2]);

    reset_vstate_safe();
    send_uds({0x31U, 0x01U, 0x02U, 0x03U}, resp);
    ASSERT_EQ(5U, resp.size());
    EXPECT_EQ(0x71U, resp[0]);
    EXPECT_EQ(0x00U, resp[4]);

    // Phase 2: Session transitions & cryptographic SecurityAccess (0x10 + 0x27).
    send_uds({0x10U, 0x02U}, resp);
    EXPECT_EQ(0x7FU, resp[0]);
    EXPECT_EQ(VF_UDS_NRC_SUBFUNC_NOT_IN_SESSION, resp[2]);

    send_uds({0x10U, 0x03U}, resp);
    ASSERT_EQ(0x50U, resp[0]);
    EXPECT_EQ(AgentState::kExtendedSession, ecu_.state());

    send_uds({0x10U, 0x02U}, resp);
    ASSERT_EQ(0x50U, resp[0]);
    EXPECT_EQ(AgentState::kProgrammingLocked, ecu_.state());

    send_uds({0x31U, 0x01U, 0xFFU, 0x00U}, resp);
    EXPECT_EQ(0x7FU, resp[0]);
    EXPECT_EQ(VF_UDS_NRC_SECURITY_ACCESS_DENIED, resp[2]);

    send_uds({0x27U, 0x01U}, resp);
    ASSERT_EQ(2U + VF_CRYPTO_SEED_BYTES, resp.size());
    std::vector<std::uint8_t> bad_key(2U + VF_CRYPTO_KEY_BYTES, 0x00U);
    bad_key[0] = 0x27U;
    bad_key[1] = 0x02U;
    send_uds(bad_key, resp);
    EXPECT_EQ(0x7FU, resp[0]);
    EXPECT_EQ(VF_UDS_NRC_INVALID_KEY, resp[2]);

    send_uds({0x27U, 0x01U}, resp);
    ASSERT_EQ(2U + VF_CRYPTO_SEED_BYTES, resp.size());
    std::uint8_t valid_key[VF_CRYPTO_KEY_BYTES]{};
    ASSERT_EQ(HAL_OK, crypto_.iface.compute_security_key(crypto_.iface.ctx, &resp[2], valid_key));
    std::vector<std::uint8_t> key_req{0x27U, 0x02U};
    key_req.insert(key_req.end(), valid_key, valid_key + VF_CRYPTO_KEY_BYTES);
    send_uds(key_req, resp);
    ASSERT_EQ(2U, resp.size());
    EXPECT_EQ(0x67U, resp[0]);
    EXPECT_EQ(0x02U, resp[1]);
    EXPECT_TRUE(ecu_.telemetry().security_unlocked);
    EXPECT_EQ(AgentState::kProgrammingUnlocked, ecu_.state());

    // Phase 3: Inactive bank erase, active-slot isolation & transfer protocol checks.
    send_uds({0x31U, 0x01U, 0xFFU, 0x00U}, resp);
    ASSERT_EQ(5U, resp.size());
    EXPECT_EQ(0x71U, resp[0]);
    EXPECT_EQ(AgentState::kErasedReady, ecu_.state());
    EXPECT_FALSE(flash_.active_slot_modified);
    EXPECT_TRUE(std::all_of(flash_.banks[VF_FLASH_SLOT_B].begin(),
                            flash_.banks[VF_FLASH_SLOT_B].end(),
                            [](std::uint8_t b) { return b == 0xFFU; }));

    // 0x34 non-zero addr, zero size, oversize, and invalid format rejections.
    send_uds({0x34U, 0x00U, 0x44U, 0x00U, 0x00U, 0x01U, 0x00U, 0x00U, 0x00U, 0x08U, 0x00U}, resp);
    EXPECT_EQ(VF_UDS_NRC_REQUEST_OUT_OF_RANGE, resp[2]);
    send_uds({0x34U, 0x00U, 0x44U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U}, resp);
    EXPECT_EQ(VF_UDS_NRC_REQUEST_OUT_OF_RANGE, resp[2]);
    send_uds({0x34U, 0x00U, 0x44U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x40U, 0x01U}, resp);
    EXPECT_EQ(VF_UDS_NRC_REQUEST_OUT_OF_RANGE, resp[2]);
    send_uds({0x34U, 0x01U, 0x44U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x08U, 0x00U}, resp);
    EXPECT_EQ(VF_UDS_NRC_UPLOAD_DOWNLOAD_DENIED, resp[2]);

    // Valid 0x34 for 2048 B -> wrong BSC rejected -> partial transfer -> premature 0x37 rejected.
    send_uds({0x34U, 0x00U, 0x44U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x08U, 0x00U}, resp);
    ASSERT_EQ(0x74U, resp[0]);
    const std::vector<std::uint8_t> probe_2k = make_image(2048U, 1U);
    std::vector<std::uint8_t> wrong_bsc{0x36U, 0x02U};
    wrong_bsc.insert(wrong_bsc.end(), probe_2k.begin(), probe_2k.begin() + 1024);
    send_uds(wrong_bsc, resp);
    EXPECT_EQ(VF_UDS_NRC_WRONG_BLOCK_SEQ_COUNTER, resp[2]);

    std::vector<std::uint8_t> blk1{0x36U, 0x01U};
    blk1.insert(blk1.end(), probe_2k.begin(), probe_2k.begin() + 1024);
    send_uds(blk1, resp);
    ASSERT_EQ(0x76U, resp[0]);
    ASSERT_EQ(0x01U, resp[1]);

    send_uds({0x37U}, resp);
    EXPECT_EQ(0x7FU, resp[0]);
    EXPECT_EQ(VF_UDS_NRC_PROGRAMMING_FAILURE, resp[2]);
    EXPECT_EQ(AgentState::kFaultSafeState, ecu_.state());
    EXPECT_FALSE(flash_.has_pending);

    // Phase 4: 6-gate firmware verification matrix (0x31 0xFF01) + clean v3 verification.
    const std::vector<std::uint8_t> v3_image = make_image(4096U, 3U);
    const vf_ota_manifest_t v3_manifest = make_signed_manifest(v3_image, 3U);

    // Gate 4.1: Corrupted manifest CRC-32.
    transfer_payload_for_verify(v3_image);
    send_verify(v3_manifest, resp, true);
    EXPECT_EQ(0x7FU, resp[0]);
    EXPECT_EQ(VF_UDS_NRC_PROGRAMMING_FAILURE, resp[2]);
    EXPECT_EQ(AgentState::kFaultSafeState, ecu_.state());
    EXPECT_FALSE(flash_.has_pending);
    EXPECT_EQ(VF_FLASH_SLOT_A, flash_.active_slot);

    // Gate 4.2: Target ECU logical address mismatch.
    transfer_payload_for_verify(v3_image);
    send_verify(make_signed_manifest(v3_image, 3U, 0x0101U), resp);
    EXPECT_EQ(0x7FU, resp[0]);
    EXPECT_EQ(VF_UDS_NRC_PROGRAMMING_FAILURE, resp[2]);
    EXPECT_EQ(AgentState::kFaultSafeState, ecu_.state());
    EXPECT_FALSE(flash_.has_pending);
    EXPECT_EQ(VF_FLASH_SLOT_A, flash_.active_slot);

    // Gate 4.3: Image byte-size mismatch.
    transfer_payload_for_verify(v3_image);
    send_verify(make_signed_manifest(v3_image, 3U, VF_DOIP_ECU_ADDR_DEFAULT, 4096U + 16U), resp);
    EXPECT_EQ(0x7FU, resp[0]);
    EXPECT_EQ(VF_UDS_NRC_PROGRAMMING_FAILURE, resp[2]);
    EXPECT_EQ(AgentState::kFaultSafeState, ecu_.state());
    EXPECT_FALSE(flash_.has_pending);
    EXPECT_EQ(VF_FLASH_SLOT_A, flash_.active_slot);

    // Gate 4.4: Anti-rollback downgrade (security_version 1 < min_security_version 2).
    transfer_payload_for_verify(v3_image);
    send_verify(make_signed_manifest(v3_image, 1U), resp);
    EXPECT_EQ(0x7FU, resp[0]);
    EXPECT_EQ(VF_UDS_NRC_PROGRAMMING_FAILURE, resp[2]);
    EXPECT_EQ(AgentState::kFaultSafeState, ecu_.state());
    EXPECT_FALSE(flash_.has_pending);
    EXPECT_EQ(VF_FLASH_SLOT_A, flash_.active_slot);

    // Gate 4.5: Payload bit-flip / SHA-256 digest mismatch.
    std::vector<std::uint8_t> tampered_image = v3_image;
    tampered_image[2048] ^= 0x01U;
    transfer_payload_for_verify(tampered_image);
    send_verify(v3_manifest, resp);
    EXPECT_EQ(0x7FU, resp[0]);
    EXPECT_EQ(VF_UDS_NRC_PROGRAMMING_FAILURE, resp[2]);
    EXPECT_EQ(AgentState::kFaultSafeState, ecu_.state());
    EXPECT_FALSE(flash_.has_pending);
    EXPECT_EQ(VF_FLASH_SLOT_A, flash_.active_slot);

    // Gate 4.6: Invalid asymmetric signature.
    transfer_payload_for_verify(v3_image);
    send_verify(make_signed_manifest(v3_image, 3U, VF_DOIP_ECU_ADDR_DEFAULT, 0U, true), resp);
    EXPECT_EQ(0x7FU, resp[0]);
    EXPECT_EQ(VF_UDS_NRC_PROGRAMMING_FAILURE, resp[2]);
    EXPECT_EQ(AgentState::kFaultSafeState, ecu_.state());
    EXPECT_FALSE(flash_.has_pending);
    EXPECT_EQ(VF_FLASH_SLOT_A, flash_.active_slot);

    // Gate 4.7: Clean v3 firmware passes all verification checks.
    transfer_payload_for_verify(v3_image);
    send_verify(v3_manifest, resp);
    ASSERT_EQ(5U, resp.size());
    EXPECT_EQ(0x71U, resp[0]);
    EXPECT_EQ(0x00U, resp[4]);
    EXPECT_EQ(AgentState::kVerifiedPendingCommit, ecu_.state());

    // Phase 5: Pre-commit safety re-check, dual-bank commit (0x31 0xFF02) & HardReset (0x11 0x01).
    send_uds({0x11U, 0x01U}, resp);
    EXPECT_EQ(0x7FU, resp[0]);
    EXPECT_EQ(VF_UDS_NRC_REQUEST_SEQUENCE_ERR, resp[2]);
    EXPECT_EQ(VF_FLASH_SLOT_A, flash_.active_slot);

    vstate_.hv_drive_active = 1U;
    send_uds({0x31U, 0x01U, 0xFFU, 0x02U}, resp);
    EXPECT_EQ(0x7FU, resp[0]);
    EXPECT_EQ(VF_UDS_NRC_CONDITIONS_NOT_CORRECT, resp[2]);
    EXPECT_EQ(AgentState::kVerifiedPendingCommit, ecu_.state());
    EXPECT_FALSE(flash_.has_pending);

    vstate_.hv_drive_active = 0U;
    send_uds({0x31U, 0x01U, 0xFFU, 0x02U}, resp);
    ASSERT_EQ(5U, resp.size());
    EXPECT_EQ(0x71U, resp[0]);
    EXPECT_EQ(0x00U, resp[4]);
    EXPECT_TRUE(flash_.has_pending);
    EXPECT_EQ(VF_FLASH_SLOT_B, flash_.pending_slot);
    EXPECT_EQ(3U, flash_.pending_security_version);

    send_uds({0x11U, 0x01U}, resp);
    ASSERT_EQ(2U, resp.size());
    EXPECT_EQ(0x51U, resp[0]);
    EXPECT_EQ(0x01U, resp[1]);
    EXPECT_EQ(AgentState::kResetScheduled, ecu_.state());

    ASSERT_EQ(HAL_OK, flash_.iface.trigger_reset(flash_.iface.ctx));
    EXPECT_EQ(VF_FLASH_SLOT_B, flash_.active_slot);
    EXPECT_FALSE(flash_.has_pending);

    // Phase 6: Post-boot flash read-back & health confirmation on Slot B.
    std::vector<std::uint8_t> readback(v3_image.size(), 0U);
    ASSERT_EQ(HAL_OK, flash_.iface.read_chunk(flash_.iface.ctx, VF_FLASH_SLOT_B, 0U,
                                              readback.data(), readback.size(), 100U));
    EXPECT_EQ(v3_image, readback);

    nvm_ecu_.seed_boot_record(1U, false);
    init_nodes(true, VF_UDS_MAX_BLOCK_LENGTH, false);
    const std::uint32_t confirm_before = flash_.confirm_calls;
    EXPECT_EQ(HAL_OK, ecu_.confirm_post_boot_health());
    EXPECT_TRUE(ecu_.telemetry().post_boot_confirmed);
    EXPECT_EQ(confirm_before + 1U, flash_.confirm_calls);
    EXPECT_EQ(embedded::core::SupervisorState::kNormal, ecu_.supervisor_state());
    EXPECT_EQ(HAL_OK, flash_.iface.commit_security_version(flash_.iface.ctx, 3U, 100U));
    EXPECT_EQ(3U, flash_.min_security_version);

    // Phase 7: Ping-pong Slot B -> Slot A campaign (v4) + post-boot fault rollback to Slot B.
    source_.image = make_image(3072U, 4U);
    source_.manifest = make_signed_manifest(source_.image, 4U);
    ASSERT_EQ(HAL_OK, master_.start_campaign());
    run_master_until_terminal();
    EXPECT_EQ(MasterState::kCompleted, master_.state());
    EXPECT_EQ(VF_FLASH_SLOT_A, flash_.active_slot);
    ASSERT_EQ(HAL_OK, flash_.iface.read_chunk(flash_.iface.ctx, VF_FLASH_SLOT_B, 0U,
                                              readback.data(), readback.size(), 100U));
    EXPECT_EQ(v3_image, readback);

    nvm_ecu_.seed_boot_record(4U, false);  // Exceeds max_boot_attempts = 3.
    init_nodes(true, VF_UDS_MAX_BLOCK_LENGTH, false);
    const std::uint32_t rb_before = flash_.rollback_calls;
    EXPECT_NE(HAL_OK, ecu_.confirm_post_boot_health());
    EXPECT_EQ(rb_before + 1U, flash_.rollback_calls);
    EXPECT_EQ(VF_FLASH_SLOT_B, flash_.active_slot);
    EXPECT_EQ(AgentState::kFaultSafeState, ecu_.state());
    ASSERT_EQ(HAL_OK, flash_.iface.read_chunk(flash_.iface.ctx, VF_FLASH_SLOT_B, 0U,
                                              readback.data(), readback.size(), 100U));
    EXPECT_EQ(v3_image, readback);

    // Phase 8: Clean recovery campaign Slot B -> Slot A (v5, partial trailing block) & confirm.
    nvm_ecu_.seed_boot_record(0U, true);
    init_nodes();
    source_.image = make_image(2560U, 5U);  // 2 * 1024 + 512 B partial block.
    source_.manifest = make_signed_manifest(source_.image, 5U);
    ASSERT_EQ(HAL_OK, master_.start_campaign());
    run_master_until_terminal();
    EXPECT_EQ(MasterState::kCompleted, master_.state());
    EXPECT_EQ(VF_FLASH_SLOT_A, flash_.active_slot);

    std::vector<std::uint8_t> readback_v5(source_.image.size(), 0U);
    ASSERT_EQ(HAL_OK, flash_.iface.read_chunk(flash_.iface.ctx, VF_FLASH_SLOT_A, 0U,
                                              readback_v5.data(), readback_v5.size(), 100U));
    EXPECT_EQ(source_.image, readback_v5);

    nvm_ecu_.seed_boot_record(1U, false);
    init_nodes(true, VF_UDS_MAX_BLOCK_LENGTH, false);
    EXPECT_EQ(HAL_OK, ecu_.confirm_post_boot_health());
    EXPECT_TRUE(ecu_.telemetry().post_boot_confirmed);
    EXPECT_EQ(embedded::core::SupervisorState::kNormal, ecu_.supervisor_state());
    EXPECT_FALSE(flash_.active_slot_modified);
}

}  // namespace
