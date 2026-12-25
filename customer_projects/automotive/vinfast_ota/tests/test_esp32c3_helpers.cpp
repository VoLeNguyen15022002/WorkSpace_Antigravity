/**
 * @file test_esp32c3_helpers.cpp
 * @brief Host GoogleTest suite covering TEST-105, TEST-107, TEST-108, and TEST-109.
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <deque>
#include <vector>

#include "esp32c3_espidf/vf_doip_framing.h"
#include "esp32c3_espidf/vf_http_range_helper.h"
#include "esp32c3_espidf/vf_vehicle_state_store.h"
#include "vinfast_ota_core/doip_codec.hpp"
#include "vinfast_ota_core/ecu_ota_agent.hpp"
#include "vinfast_ota_hal/vf_uds_config.h"

namespace {

using vinfast::ota::AgentState;
using vinfast::ota::decode_diag_ack;
using vinfast::ota::decode_diag_msg;
using vinfast::ota::decode_doip_header;
using vinfast::ota::DoipDiagnosticAck;
using vinfast::ota::DoipDiagnosticHeader;
using vinfast::ota::DoipHeader;
using vinfast::ota::EcuOtaAgent;
using vinfast::ota::EcuOtaAgentConfig;
using vinfast::ota::EcuOtaAgentHal;
using vinfast::ota::encode_diag_msg;
using vinfast::ota::encode_routing_act_req;

struct MockClock {
    std::uint64_t now_ms{1000U};
    std::uint64_t step_per_read_ms{0U};
    hal_clock_if_t iface{};

    MockClock() {
        iface.ctx = this;
        iface.now_ms = [](void* ctx, std::uint64_t* out_now) -> hal_status_t {
            if (out_now == nullptr) {
                return HAL_ERR_INVALID_ARG;
            }
            auto* self = static_cast<MockClock*>(ctx);
            *out_now = self->now_ms;
            self->now_ms += self->step_per_read_ms;
            return HAL_OK;
        };
    }
};

struct MockStream {
    std::vector<std::uint8_t> rx_bytes;
    std::size_t rx_pos{0U};
    std::size_t max_read_chunk{1U};
    std::vector<std::uint8_t> tx_bytes;
    std::size_t max_write_chunk{3U};
    bool return_timeout_on_empty{false};

    static hal_status_t read_some(void* ctx,
                                  std::uint8_t* out_buf,
                                  std::size_t max_len,
                                  std::size_t* out_read,
                                  std::uint32_t timeout_ms) {
        (void)timeout_ms;
        auto* self = static_cast<MockStream*>(ctx);
        if ((out_buf == nullptr) || (out_read == nullptr) || (max_len == 0U)) {
            return HAL_ERR_INVALID_ARG;
        }
        if (self->rx_pos >= self->rx_bytes.size()) {
            *out_read = 0U;
            return self->return_timeout_on_empty ? HAL_ERR_TIMEOUT : HAL_ERR_IO;
        }
        const std::size_t avail = self->rx_bytes.size() - self->rx_pos;
        const std::size_t count = std::min({avail, max_len, self->max_read_chunk});
        std::memcpy(out_buf, &self->rx_bytes[self->rx_pos], count);
        self->rx_pos += count;
        *out_read = count;
        return HAL_OK;
    }

    static hal_status_t write_some(void* ctx,
                                   const std::uint8_t* data,
                                   std::size_t len,
                                   std::size_t* out_written,
                                   std::uint32_t timeout_ms) {
        (void)timeout_ms;
        auto* self = static_cast<MockStream*>(ctx);
        if ((data == nullptr) || (out_written == nullptr) || (len == 0U)) {
            return HAL_ERR_INVALID_ARG;
        }
        const std::size_t count = std::min(len, self->max_write_chunk);
        self->tx_bytes.insert(self->tx_bytes.end(), data, data + count);
        *out_written = count;
        return HAL_OK;
    }
};

struct LockCounter {
    std::uint32_t locks{0U};
    std::uint32_t unlocks{0U};

    static void lock(void* ctx) {
        ++static_cast<LockCounter*>(ctx)->locks;
    }
    static void unlock(void* ctx) {
        ++static_cast<LockCounter*>(ctx)->unlocks;
    }
};

// TEST-105: Pure-C DoIP TCP framing handles fragmentation, coalesced frames, oversize, and errors.
TEST(Esp32C3HelpersTest, DoipFramingFragmentedCoalescedAndErrors_TEST105) {
    MockClock clk{};
    MockStream stream{};
    vf_stream_io_t io{&stream, &clk.iface, MockStream::read_some, MockStream::write_some};

    // Build two coalesced DoIP frames: 0x8002 ACK (13 B) + 0x8001 DiagMsg (15 B).
    std::uint8_t ack_frame[32]{};
    std::size_t ack_len = 0U;
    ASSERT_EQ(HAL_OK, vinfast::ota::encode_diag_ack(
                          true, {VF_DOIP_ECU_ADDR_DEFAULT, VF_DOIP_TESTER_ADDR_DEFAULT, 0U},
                          &ack_frame[0], sizeof(ack_frame), ack_len));

    const std::uint8_t uds[3]{0x71U, 0x01U, 0xFFU};
    std::uint8_t diag_frame[32]{};
    std::size_t diag_len = 0U;
    ASSERT_EQ(HAL_OK,
              encode_diag_msg({VF_DOIP_ECU_ADDR_DEFAULT, VF_DOIP_TESTER_ADDR_DEFAULT}, &uds[0],
                              sizeof(uds), &diag_frame[0], sizeof(diag_frame), diag_len));

    stream.rx_bytes.insert(stream.rx_bytes.end(), &ack_frame[0], &ack_frame[ack_len]);
    stream.rx_bytes.insert(stream.rx_bytes.end(), &diag_frame[0], &diag_frame[diag_len]);
    stream.max_read_chunk = 1U;  // Force 1-byte TCP fragmentation.

    std::uint8_t out[VF_DOIP_MAX_PACKET_BYTES]{};
    std::size_t out_len = 0U;
    ASSERT_EQ(HAL_OK, vf_doip_stream_recv_frame(&io, &out[0], sizeof(out), &out_len, 500U));
    ASSERT_EQ(ack_len, out_len);
    bool positive = false;
    DoipDiagnosticAck ack{};
    ASSERT_EQ(HAL_OK, decode_diag_ack(&out[0], out_len, positive, ack));
    EXPECT_TRUE(positive);

    // Second coalesced frame must remain intact with zero over-read.
    ASSERT_EQ(HAL_OK, vf_doip_stream_recv_frame(&io, &out[0], sizeof(out), &out_len, 500U));
    ASSERT_EQ(diag_len, out_len);
    DoipDiagnosticHeader addr{};
    const std::uint8_t* payload = nullptr;
    std::size_t payload_len = 0U;
    ASSERT_EQ(HAL_OK, decode_diag_msg(&out[0], out_len, addr, payload, payload_len));
    ASSERT_EQ(sizeof(uds), payload_len);
    EXPECT_EQ(0x71U, payload[0]);

    // EOF mid-frame returns HAL_ERR_IO.
    stream.rx_bytes = {VF_DOIP_PROTOCOL_VERSION, VF_DOIP_PROTOCOL_VERSION_INV, 0x00U};
    stream.rx_pos = 0U;
    EXPECT_EQ(HAL_ERR_IO, vf_doip_stream_recv_frame(&io, &out[0], sizeof(out), &out_len, 500U));

    // Bad version returns HAL_ERR_CRC.
    stream.rx_bytes = {0x02U, 0xFDU, 0x00U, 0x01U, 0x00U, 0x00U, 0x00U, 0x00U};
    stream.rx_pos = 0U;
    EXPECT_EQ(HAL_ERR_CRC, vf_doip_stream_recv_frame(&io, &out[0], sizeof(out), &out_len, 500U));

    // Oversize payload length rejected before reading payload.
    stream.rx_bytes = {VF_DOIP_PROTOCOL_VERSION,
                       VF_DOIP_PROTOCOL_VERSION_INV,
                       0x80U,
                       0x01U,
                       0x00U,
                       0x01U,
                       0x00U,
                       0x00U};
    stream.rx_pos = 0U;
    EXPECT_EQ(HAL_ERR_INVALID_ARG,
              vf_doip_stream_recv_frame(&io, &out[0], sizeof(out), &out_len, 500U));

    // Partial write_all succeeds across 3-byte chunks.
    stream.tx_bytes.clear();
    stream.max_write_chunk = 3U;
    ASSERT_EQ(HAL_OK, vf_doip_stream_write_all(&io, &diag_frame[0], diag_len, 500U));
    ASSERT_EQ(diag_len, stream.tx_bytes.size());
    EXPECT_EQ(0, std::memcmp(&diag_frame[0], stream.tx_bytes.data(), diag_len));

    // Deadline expiry returns HAL_ERR_TIMEOUT.
    clk.now_ms = 1000U;
    clk.step_per_read_ms = 30U;
    stream.rx_bytes.assign(20U, 0xAAU);
    stream.rx_pos = 0U;
    stream.max_read_chunk = 1U;
    EXPECT_EQ(HAL_ERR_TIMEOUT, vf_doip_stream_read_exact(&io, &out[0], 10U, 50U));
}

// TEST-107: Vehicle state store defaults UNSAFE, enforces locks, CLI parsing, and heartbeat rules.
TEST(Esp32C3HelpersTest, VehicleStateStoreFailClosedAndCli_TEST107) {
    vf_vehicle_state_store_t store{};
    vf_vehicle_state_t snap{};
    EXPECT_EQ(HAL_ERR_NOT_READY, vf_vehicle_state_store_read(&store, 1000U, &snap));

    LockCounter locks{};
    EXPECT_EQ(HAL_ERR_INVALID_ARG,
              vf_vehicle_state_store_init(&store, &locks, LockCounter::lock, nullptr));
    ASSERT_EQ(HAL_OK,
              vf_vehicle_state_store_init(&store, &locks, LockCounter::lock, LockCounter::unlock));

    ASSERT_EQ(HAL_OK, vf_vehicle_state_store_read(&store, 1000U, &snap));
    EXPECT_FALSE(vf_vehicle_preconditions_safe(&snap, 1000U));
    EXPECT_EQ(locks.locks, locks.unlocks);

    // Parse "vf_state safe".
    bool is_hb = false;
    bool hb_val = false;
    const char* safe_argv[] = {"vf_state", "safe"};
    ASSERT_EQ(HAL_OK, vf_vehicle_state_parse_cli(2, &safe_argv[0], 2000U, &snap, &is_hb, &hb_val));
    EXPECT_FALSE(is_hb);
    EXPECT_TRUE(vf_vehicle_preconditions_safe(&snap, 2000U));
    ASSERT_EQ(HAL_OK, vf_vehicle_state_store_set(&store, &snap));

    // Stale > 500 ms fails closed when heartbeat OFF.
    ASSERT_EQ(HAL_OK, vf_vehicle_state_store_read(&store, 2600U, &snap));
    EXPECT_FALSE(vf_vehicle_preconditions_safe(&snap, 2600U));

    // Enable heartbeat -> stays fresh.
    const char* hb_argv[] = {"vf_state", "heartbeat", "on"};
    ASSERT_EQ(HAL_OK, vf_vehicle_state_parse_cli(3, &hb_argv[0], 2600U, &snap, &is_hb, &hb_val));
    EXPECT_TRUE(is_hb);
    EXPECT_TRUE(hb_val);
    ASSERT_EQ(HAL_OK, vf_vehicle_state_store_set_heartbeat(&store, true));
    ASSERT_EQ(HAL_OK, vf_vehicle_state_store_read(&store, 9000U, &snap));
    EXPECT_TRUE(vf_vehicle_preconditions_safe(&snap, 9000U));

    // Moving remains unsafe even with heartbeat ON.
    const char* moving_argv[] = {"vf_state", "moving"};
    ASSERT_EQ(HAL_OK,
              vf_vehicle_state_parse_cli(2, &moving_argv[0], 9100U, &snap, &is_hb, &hb_val));
    ASSERT_EQ(HAL_OK, vf_vehicle_state_store_set(&store, &snap));
    ASSERT_EQ(HAL_OK, vf_vehicle_state_store_read(&store, 12000U, &snap));
    EXPECT_FALSE(vf_vehicle_preconditions_safe(&snap, 12000U));

    // Explicit "set" command and invalid inputs.
    const char* set_ok[] = {"vf_state", "set", "0", "park", "0", "13400"};
    ASSERT_EQ(HAL_OK, vf_vehicle_state_parse_cli(6, &set_ok[0], 5000U, &snap, &is_hb, &hb_val));
    EXPECT_TRUE(vf_vehicle_preconditions_safe(&snap, 5000U));

    const char* set_overflow[] = {"vf_state", "set", "70000", "park", "0", "13400"};
    EXPECT_EQ(HAL_ERR_INVALID_ARG,
              vf_vehicle_state_parse_cli(6, &set_overflow[0], 5000U, &snap, &is_hb, &hb_val));
    const char* set_bad_gear[] = {"vf_state", "set", "0", "sport", "0", "13400"};
    EXPECT_EQ(HAL_ERR_INVALID_ARG,
              vf_vehicle_state_parse_cli(6, &set_bad_gear[0], 5000U, &snap, &is_hb, &hb_val));
    const char* set_bad_hv[] = {"vf_state", "set", "0", "park", "2", "13400"};
    EXPECT_EQ(HAL_ERR_INVALID_ARG,
              vf_vehicle_state_parse_cli(6, &set_bad_hv[0], 5000U, &snap, &is_hb, &hb_val));
    EXPECT_EQ(locks.locks, locks.unlocks);
}

// TEST-108: HTTP Range-GET helper URL join, header formatting, and strict 206 validation.
TEST(Esp32C3HelpersTest, HttpRangeHelperUrlFormatAndValidation_TEST108) {
    char url[VF_HTTP_URL_JOIN_MAX_BYTES]{};
    ASSERT_EQ(HAL_OK, vf_http_build_url("http://host.wokwi.internal:8080///", "/manifest.bin",
                                        &url[0], sizeof(url)));
    EXPECT_STREQ("http://host.wokwi.internal:8080/manifest.bin", &url[0]);
    ASSERT_EQ(HAL_OK, vf_http_build_url("https://bench.local", "fw.bin", &url[0], sizeof(url)));
    EXPECT_STREQ("https://bench.local/fw.bin", &url[0]);
    EXPECT_EQ(HAL_ERR_INVALID_ARG,
              vf_http_build_url("ftp://bench.local", "fw.bin", &url[0], sizeof(url)));
    EXPECT_EQ(HAL_ERR_INVALID_ARG, vf_http_build_url("http://bench.local", "fw.bin", &url[0], 10U));

    char hdr[VF_HTTP_RANGE_HEADER_MAX_BYTES]{};
    ASSERT_EQ(HAL_OK, vf_http_format_range_header(0U, 1024U, &hdr[0], sizeof(hdr)));
    EXPECT_STREQ("bytes=0-1023", &hdr[0]);
    EXPECT_EQ(HAL_ERR_INVALID_ARG, vf_http_format_range_header(0U, 0U, &hdr[0], sizeof(hdr)));
    EXPECT_EQ(HAL_ERR_INVALID_ARG, vf_http_format_range_header(0U, 1025U, &hdr[0], sizeof(hdr)));
    EXPECT_EQ(HAL_ERR_INVALID_ARG,
              vf_http_format_range_header(UINT32_MAX, 2U, &hdr[0], sizeof(hdr)));

    std::size_t expected = 0U;
    ASSERT_EQ(HAL_OK, vf_http_validate_range_response(206, 0U, 1024U, "bytes 0-1023/3072", 1024,
                                                      &expected));
    EXPECT_EQ(1024U, expected);
    ASSERT_EQ(HAL_OK, vf_http_validate_range_response(206, 2048U, 1024U, "bytes 2048-3071/3072", -1,
                                                      &expected));
    EXPECT_EQ(1024U, expected);

    EXPECT_EQ(HAL_ERR_IO, vf_http_validate_range_response(200, 0U, 1024U, "bytes 0-1023/3072", 1024,
                                                          &expected));
    EXPECT_EQ(HAL_ERR_IO, vf_http_validate_range_response(206, 512U, 1024U, "bytes 0-1023/3072",
                                                          1024, &expected));
    EXPECT_EQ(HAL_ERR_IO,
              vf_http_validate_range_response(206, 0U, 1024U, "bytes 0-1023/3072", 512, &expected));
    EXPECT_EQ(HAL_ERR_IO,
              vf_http_validate_range_response(206, 0U, 512U, "bytes 0-1023/3072", 1024, &expected));
}

struct ErasePendingHarness {
    std::uint64_t now_ms{1000U};
    std::deque<std::vector<std::uint8_t>> rx_frames;
    std::vector<std::vector<std::uint8_t>> tx_frames;
    std::vector<std::uint8_t> boot_record;
    std::uint32_t erase_calls{0U};

    hal_clock_if_t clock{};
    hal_watchdog_if_t watchdog{};
    hal_nvm_if_t nvm{};
    vf_hal_doip_transport_if_t doip{};
    vf_hal_flash_bank_if_t flash{};
    vf_hal_crypto_if_t crypto{};
    vf_hal_vehicle_state_if_t vstate{};

    ErasePendingHarness() {
        embedded::core::BootHealthRecord rec{};
        rec.boot_attempts = 0U;
        rec.confirmed = 1U;
        boot_record.assign(embedded::core::kBootHealthSerializedBytes, 0U);
        static_cast<void>(
            embedded::core::serialize_boot_record(rec, boot_record.data(), boot_record.size()));

        clock.ctx = this;
        clock.now_ms = [](void* ctx, std::uint64_t* out_now) -> hal_status_t {
            *out_now = static_cast<ErasePendingHarness*>(ctx)->now_ms;
            return HAL_OK;
        };

        watchdog.ctx = this;
        watchdog.init = [](void*, std::uint32_t) -> hal_status_t { return HAL_OK; };
        watchdog.kick = [](void*) -> hal_status_t { return HAL_OK; };
        watchdog.force_safe_reset = [](void*) -> hal_status_t { return HAL_OK; };

        nvm.ctx = this;
        nvm.read_record = [](void* ctx, std::uint16_t record_id, std::uint8_t* out_buf,
                             std::size_t cap, std::size_t* out_len) -> hal_status_t {
            auto* self = static_cast<ErasePendingHarness*>(ctx);
            if ((record_id != HAL_NVM_BOOT_HEALTH_RECORD_ID) || (cap < self->boot_record.size())) {
                return HAL_ERR_IO;
            }
            std::memcpy(out_buf, self->boot_record.data(), self->boot_record.size());
            *out_len = self->boot_record.size();
            return HAL_OK;
        };
        nvm.write_record = [](void* ctx, std::uint16_t record_id, const std::uint8_t* data,
                              std::size_t len, std::uint32_t) -> hal_status_t {
            if ((record_id != HAL_NVM_BOOT_HEALTH_RECORD_ID) || (data == nullptr)) {
                return HAL_ERR_INVALID_ARG;
            }
            auto* self = static_cast<ErasePendingHarness*>(ctx);
            self->boot_record.assign(data, data + len);
            return HAL_OK;
        };
        nvm.request_rollback = [](void*) -> hal_status_t { return HAL_OK; };

        doip.ctx = this;
        doip.udp_send = [](void*, const vf_doip_endpoint_t*, const std::uint8_t*, std::size_t,
                           std::uint32_t) -> hal_status_t { return HAL_OK; };
        doip.udp_recv = [](void*, vf_doip_endpoint_t*, std::uint8_t*, std::size_t, std::size_t*,
                           std::uint32_t) -> hal_status_t { return HAL_ERR_TIMEOUT; };
        doip.tcp_connect = [](void*, const vf_doip_endpoint_t*, bool,
                              std::uint32_t) -> hal_status_t { return HAL_OK; };
        doip.tcp_accept = [](void*, vf_doip_endpoint_t* out_peer, std::uint32_t) -> hal_status_t {
            std::memset(out_peer, 0, sizeof(*out_peer));
            out_peer->ip_len = 4U;
            out_peer->port = VF_DOIP_TCP_PORT_TLS;
            return HAL_OK;
        };
        doip.tcp_send = [](void* ctx, const std::uint8_t* data, std::size_t len,
                           std::uint32_t) -> hal_status_t {
            auto* self = static_cast<ErasePendingHarness*>(ctx);
            self->tx_frames.emplace_back(data, data + len);
            return HAL_OK;
        };
        doip.tcp_recv = [](void* ctx, std::uint8_t* out_buf, std::size_t cap, std::size_t* out_len,
                           std::uint32_t) -> hal_status_t {
            auto* self = static_cast<ErasePendingHarness*>(ctx);
            if (self->rx_frames.empty()) {
                return HAL_ERR_TIMEOUT;
            }
            const auto& front = self->rx_frames.front();
            if (front.size() > cap) {
                return HAL_ERR_INVALID_ARG;
            }
            std::memcpy(out_buf, front.data(), front.size());
            *out_len = front.size();
            self->rx_frames.pop_front();
            return HAL_OK;
        };
        doip.tcp_close = [](void*) {};
        doip.is_tls_active = [](void*) -> bool { return true; };

        flash.ctx = this;
        flash.get_active_slot = [](void*, vf_flash_slot_t* out_slot) -> hal_status_t {
            *out_slot = VF_FLASH_SLOT_A;
            return HAL_OK;
        };
        flash.get_inactive_slot_info = [](void*, vf_flash_slot_info_t* out_info) -> hal_status_t {
            out_info->slot = VF_FLASH_SLOT_B;
            out_info->base_addr = 0x1E0000U;
            out_info->size_bytes = 4U * VF_FLASH_DEFAULT_SECTOR_BYTES;
            out_info->sector_size_bytes = VF_FLASH_DEFAULT_SECTOR_BYTES;
            return HAL_OK;
        };
        flash.erase_sector = [](void* ctx, vf_flash_slot_t, std::uint32_t,
                                std::uint32_t) -> hal_status_t {
            auto* self = static_cast<ErasePendingHarness*>(ctx);
            ++self->erase_calls;
            self->now_ms += 1200U;  // 4 * 1200 = 4800 ms total erase duration.
            return HAL_OK;
        };
        flash.write_chunk = [](void*, vf_flash_slot_t, std::uint32_t, const std::uint8_t*,
                               std::size_t, std::uint32_t) -> hal_status_t { return HAL_OK; };
        flash.read_chunk = [](void*, vf_flash_slot_t, std::uint32_t, std::uint8_t*, std::size_t,
                              std::uint32_t) -> hal_status_t { return HAL_OK; };
        flash.set_pending_slot = [](void*, vf_flash_slot_t, std::uint32_t, std::uint32_t,
                                    std::uint32_t) -> hal_status_t { return HAL_OK; };
        flash.confirm_running_slot = [](void*, std::uint32_t) -> hal_status_t { return HAL_OK; };
        flash.request_rollback = [](void*, std::uint32_t) -> hal_status_t { return HAL_OK; };
        flash.get_min_security_version = [](void*, std::uint32_t* out_ver) -> hal_status_t {
            *out_ver = 1U;
            return HAL_OK;
        };
        flash.commit_security_version = [](void*, std::uint32_t, std::uint32_t) -> hal_status_t {
            return HAL_OK;
        };
        flash.trigger_reset = [](void*) -> hal_status_t { return HAL_OK; };

        crypto.ctx = this;
        crypto.get_random = [](void*, std::uint8_t* buf, std::size_t len) -> hal_status_t {
            std::memset(buf, 0x11, len);
            return HAL_OK;
        };
        crypto.sha256_init = [](void*, vf_sha256_ctx_t*) -> hal_status_t { return HAL_OK; };
        crypto.sha256_update = [](void*, vf_sha256_ctx_t*, const std::uint8_t*,
                                  std::size_t) -> hal_status_t { return HAL_OK; };
        crypto.sha256_final = [](void*, vf_sha256_ctx_t*, std::uint8_t* digest) -> hal_status_t {
            std::memset(digest, 0x22, VF_CRYPTO_SHA256_BYTES);
            return HAL_OK;
        };
        crypto.verify_signature = [](void*, const std::uint8_t*, const std::uint8_t*,
                                     std::size_t) -> hal_status_t { return HAL_OK; };
        crypto.compute_security_key = [](void*, const std::uint8_t*,
                                         std::uint8_t* out_key) -> hal_status_t {
            std::memset(out_key, 0x33, VF_CRYPTO_KEY_BYTES);
            return HAL_OK;
        };

        vstate.ctx = this;
        vstate.read_snapshot = [](void* ctx, vf_vehicle_state_t* out_state,
                                  std::uint32_t) -> hal_status_t {
            out_state->speed_kmh_x10 = 0U;
            out_state->lv_battery_mv = 13200U;
            out_state->gear = VF_GEAR_PARK;
            out_state->hv_drive_active = 0U;
            out_state->sample_timestamp_ms = static_cast<ErasePendingHarness*>(ctx)->now_ms;
            return HAL_OK;
        };
    }

    void push_uds(const std::vector<std::uint8_t>& uds) {
        std::uint8_t pkt[64]{};
        std::size_t pkt_len = 0U;
        ASSERT_EQ(HAL_OK, encode_diag_msg({VF_DOIP_TESTER_ADDR_DEFAULT, VF_DOIP_ECU_ADDR_DEFAULT},
                                          uds.data(), uds.size(), &pkt[0], sizeof(pkt), pkt_len));
        rx_frames.emplace_back(&pkt[0], &pkt[pkt_len]);
    }
};

// TEST-109: EcuOtaAgent emits mid-erase NRC 0x78 frames over connected DoIP TCP.
TEST(Esp32C3HelpersTest, EcuAgentMidEraseResponsePending_TEST109) {
    ErasePendingHarness h{};
    EcuOtaAgent ecu{};
    EcuOtaAgentHal hal{&h.clock, &h.watchdog, &h.nvm, &h.doip, &h.flash, &h.crypto, &h.vstate};
    EcuOtaAgentConfig cfg{};
    cfg.require_tls = true;
    cfg.response_pending_interval_ms = 2000U;
    cfg.supervisor_config.wdt_timeout_ms = 5000U;
    ASSERT_EQ(HAL_OK, ecu.init(hal, cfg));
    ASSERT_EQ(HAL_OK, ecu.confirm_post_boot_health());

    std::uint8_t ra_buf[32]{};
    std::size_t ra_len = 0U;
    ASSERT_EQ(HAL_OK,
              encode_routing_act_req({VF_DOIP_TESTER_ADDR_DEFAULT, VF_DOIP_ACT_TYPE_DEFAULT, 0U},
                                     &ra_buf[0], sizeof(ra_buf), ra_len));
    h.rx_frames.emplace_back(&ra_buf[0], &ra_buf[ra_len]);
    ASSERT_EQ(HAL_OK, ecu.poll_once(100U));

    h.push_uds({0x10U, 0x03U});
    ASSERT_EQ(HAL_OK, ecu.poll_once(100U));
    h.push_uds({0x10U, 0x02U});
    ASSERT_EQ(HAL_OK, ecu.poll_once(100U));
    h.push_uds({0x27U, 0x01U});
    ASSERT_EQ(HAL_OK, ecu.poll_once(100U));
    std::vector<std::uint8_t> key_req(2U + VF_CRYPTO_KEY_BYTES, 0x33U);
    key_req[0] = 0x27U;
    key_req[1] = 0x02U;
    h.push_uds(key_req);
    ASSERT_EQ(HAL_OK, ecu.poll_once(100U));

    // Clear prior TX frames and trigger 4-sector slow erase (4 * 1200 ms = 4800 ms).
    h.tx_frames.clear();
    h.push_uds({0x31U, 0x01U, 0xFFU, 0x00U});
    ASSERT_EQ(HAL_OK, ecu.poll_once(100U));

    EXPECT_EQ(4U, h.erase_calls);
    EXPECT_EQ(AgentState::kErasedReady, ecu.state());
    ASSERT_EQ(4U, h.tx_frames.size());  // 1x 0x8002 ACK + 2x NRC 0x78 + 1x final 0x71

    DoipHeader hdr0{};
    ASSERT_EQ(HAL_OK, decode_doip_header(h.tx_frames[0].data(), h.tx_frames[0].size(), hdr0));
    EXPECT_EQ(VF_DOIP_PT_DIAG_MSG_POS_ACK, hdr0.payload_type);

    for (std::size_t idx = 1U; idx <= 2U; ++idx) {
        DoipDiagnosticHeader addr{};
        const std::uint8_t* payload = nullptr;
        std::size_t len = 0U;
        ASSERT_EQ(HAL_OK, decode_diag_msg(h.tx_frames[idx].data(), h.tx_frames[idx].size(), addr,
                                          payload, len));
        ASSERT_EQ(3U, len);
        EXPECT_EQ(VF_UDS_SID_NEGATIVE_RESPONSE, payload[0]);
        EXPECT_EQ(VF_UDS_SID_ROUTINE_CONTROL, payload[1]);
        EXPECT_EQ(VF_UDS_NRC_RESPONSE_PENDING, payload[2]);
    }

    DoipDiagnosticHeader final_addr{};
    const std::uint8_t* final_payload = nullptr;
    std::size_t final_len = 0U;
    ASSERT_EQ(HAL_OK, decode_diag_msg(h.tx_frames[3].data(), h.tx_frames[3].size(), final_addr,
                                      final_payload, final_len));
    ASSERT_EQ(5U, final_len);
    EXPECT_EQ(0x71U, final_payload[0]);
    EXPECT_EQ(0x01U, final_payload[1]);
    EXPECT_EQ(0xFFU, final_payload[2]);
    EXPECT_EQ(0x00U, final_payload[3]);
    EXPECT_EQ(0x00U, final_payload[4]);
}

}  // namespace
