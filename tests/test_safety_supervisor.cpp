/**
 * @file test_safety_supervisor.cpp
 * @brief Host unit, boundary, and fault-injection tests for SafetySupervisor
 * and target_stub HAL adapters.
 */

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "core/safety_supervisor.hpp"
#include "mocks/hal_mocks.hpp"
#include "target_stub/target_hal_stub.h"

namespace {

using embedded::core::BootHealthRecord;
using embedded::core::compute_crc32;
using embedded::core::deserialize_boot_record;
using embedded::core::FaultCode;
using embedded::core::kBootHealthSerializedBytes;
using embedded::core::SafetySupervisor;
using embedded::core::serialize_boot_record;
using embedded::core::SupervisorConfig;
using embedded::core::SupervisorHal;
using embedded::core::SupervisorState;
using embedded::tests::MockClockHal;
using embedded::tests::MockCommHal;
using embedded::tests::MockNvmHal;
using embedded::tests::MockWatchdogHal;
using ::testing::_;
using ::testing::DoAll;
using ::testing::NiceMock;
using ::testing::Return;
using ::testing::SetArgPointee;

using RecordBytes = std::array<std::uint8_t, kBootHealthSerializedBytes>;

RecordBytes make_serialized_record(const BootHealthRecord& rec) {
    RecordBytes buf{};
    EXPECT_EQ(serialize_boot_record(rec, buf.data(), buf.size()), HAL_OK);
    return buf;
}

void stub_nvm_read(MockNvmHal& nvm, const RecordBytes& bytes) {
    ON_CALL(nvm, read_record(HAL_NVM_BOOT_HEALTH_RECORD_ID, _, _, _))
        .WillByDefault([bytes](std::uint16_t, std::uint8_t* out_buf, std::size_t buf_cap,
                               std::size_t* out_len) {
            if ((out_buf == nullptr) || (out_len == nullptr) || (buf_cap < bytes.size())) {
                return HAL_ERR_INVALID_ARG;
            }
            std::memcpy(out_buf, bytes.data(), bytes.size());
            *out_len = bytes.size();
            return HAL_OK;
        });
}

class SafetySupervisorFixture : public ::testing::Test {
   protected:
    void SetUp() override {
        hal_.clock = clock_.iface();
        hal_.watchdog = watchdog_.iface();
        hal_.nvm = nvm_.iface();
        hal_.comm = nullptr;

        cfg_.wdt_timeout_ms = 500U;
        cfg_.max_boot_attempts = 3U;
        cfg_.max_transient_faults = 3U;
        cfg_.recovery_healthy_ticks = 3U;
        cfg_.degraded_timeout_ms = 1000U;
        cfg_.nvm_write_timeout_ms = 150U;

        ON_CALL(clock_, now_ms(_)).WillByDefault([this](std::uint64_t* out_ms) {
            *out_ms = now_ms_;
            return HAL_OK;
        });
        ON_CALL(watchdog_, init(_)).WillByDefault(Return(HAL_OK));
        ON_CALL(watchdog_, kick()).WillByDefault(Return(HAL_OK));
        ON_CALL(nvm_, write_record(_, _, _, _)).WillByDefault(Return(HAL_OK));
        ON_CALL(nvm_, request_rollback()).WillByDefault(Return(HAL_OK));
    }

    void boot_to_normal(const BootHealthRecord& initial_rec = BootHealthRecord{0U, 0U, 0U}) {
        const RecordBytes rec_bytes = make_serialized_record(initial_rec);
        stub_nvm_read(nvm_, rec_bytes);
        ASSERT_EQ(supervisor_.init(hal_, cfg_), HAL_OK);
        ASSERT_EQ(supervisor_.state(), SupervisorState::kSelfTest);
        ASSERT_EQ(supervisor_.run_self_test(), HAL_OK);
        ASSERT_EQ(supervisor_.state(), SupervisorState::kNormal);
    }

    NiceMock<MockClockHal> clock_;
    NiceMock<MockWatchdogHal> watchdog_;
    NiceMock<MockNvmHal> nvm_;
    NiceMock<MockCommHal> comm_;
    SupervisorHal hal_{};
    SupervisorConfig cfg_{};
    SafetySupervisor supervisor_{};
    std::uint64_t now_ms_{1000U};
};

TEST(SafetySupervisorBudgetTest, FitsWithinStaticRamBudget) {
    EXPECT_LE(sizeof(SafetySupervisor), 256U);
}

TEST(CrcAndRecordTest, StandardCrc32VectorAndGuards) {
    const std::array<std::uint8_t, 9> vector = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    EXPECT_EQ(compute_crc32(vector.data(), vector.size()), 0xCBF43926U);
    EXPECT_EQ(compute_crc32(vector.data(), 0U), 0U);
    EXPECT_EQ(compute_crc32(nullptr, 9U), 0U);
}

TEST(CrcAndRecordTest, SerializeDeserializeRoundTripAndCorruptionDetection) {
    const BootHealthRecord expected{2U, 1U, 0x00A5U};
    RecordBytes buf{};

    EXPECT_EQ(serialize_boot_record(expected, nullptr, buf.size()), HAL_ERR_INVALID_ARG);
    EXPECT_EQ(serialize_boot_record(expected, buf.data(), buf.size() - 1U), HAL_ERR_INVALID_ARG);
    ASSERT_EQ(serialize_boot_record(expected, buf.data(), buf.size()), HAL_OK);

    BootHealthRecord decoded{};
    EXPECT_EQ(deserialize_boot_record(nullptr, buf.size(), decoded), HAL_ERR_INVALID_ARG);
    EXPECT_EQ(deserialize_boot_record(buf.data(), buf.size() - 1U, decoded), HAL_ERR_INVALID_ARG);
    ASSERT_EQ(deserialize_boot_record(buf.data(), buf.size(), decoded), HAL_OK);
    EXPECT_EQ(decoded.boot_attempts, expected.boot_attempts);
    EXPECT_EQ(decoded.confirmed, expected.confirmed);
    EXPECT_EQ(decoded.flags, expected.flags);

    // Payload bit-flip
    RecordBytes corrupted_payload = buf;
    corrupted_payload[8] ^= 0x01U;
    EXPECT_EQ(deserialize_boot_record(corrupted_payload.data(), corrupted_payload.size(), decoded),
              HAL_ERR_CRC);

    // CRC bit-flip
    RecordBytes corrupted_crc = buf;
    corrupted_crc[19] ^= 0x80U;
    EXPECT_EQ(deserialize_boot_record(corrupted_crc.data(), corrupted_crc.size(), decoded),
              HAL_ERR_CRC);

    // Invalid magic with recomputed CRC
    RecordBytes bad_magic = buf;
    bad_magic[0] = 0x00U;
    const std::uint32_t bad_magic_crc = compute_crc32(bad_magic.data(), 16U);
    bad_magic[16] = static_cast<std::uint8_t>(bad_magic_crc & 0xFFU);
    bad_magic[17] = static_cast<std::uint8_t>((bad_magic_crc >> 8U) & 0xFFU);
    bad_magic[18] = static_cast<std::uint8_t>((bad_magic_crc >> 16U) & 0xFFU);
    bad_magic[19] = static_cast<std::uint8_t>((bad_magic_crc >> 24U) & 0xFFU);
    EXPECT_EQ(deserialize_boot_record(bad_magic.data(), bad_magic.size(), decoded), HAL_ERR_CRC);

    // Invalid version with recomputed CRC
    RecordBytes bad_version = buf;
    bad_version[4] = 99U;
    const std::uint32_t bad_version_crc = compute_crc32(bad_version.data(), 16U);
    bad_version[16] = static_cast<std::uint8_t>(bad_version_crc & 0xFFU);
    bad_version[17] = static_cast<std::uint8_t>((bad_version_crc >> 8U) & 0xFFU);
    bad_version[18] = static_cast<std::uint8_t>((bad_version_crc >> 16U) & 0xFFU);
    bad_version[19] = static_cast<std::uint8_t>((bad_version_crc >> 24U) & 0xFFU);
    EXPECT_EQ(deserialize_boot_record(bad_version.data(), bad_version.size(), decoded),
              HAL_ERR_CRC);
}

TEST_F(SafetySupervisorFixture, InitRejectsInvalidHalAndOutOfBoundsConfig) {
    SupervisorHal bad_hal = hal_;
    bad_hal.clock = nullptr;
    EXPECT_EQ(supervisor_.init(bad_hal, cfg_), HAL_ERR_INVALID_ARG);
    EXPECT_EQ(supervisor_.state(), SupervisorState::kSafeState);
    EXPECT_EQ(supervisor_.latched_fault(), FaultCode::kInvalidConfig);

    bad_hal = hal_;
    bad_hal.watchdog = nullptr;
    EXPECT_EQ(supervisor_.init(bad_hal, cfg_), HAL_ERR_INVALID_ARG);

    bad_hal = hal_;
    bad_hal.nvm = nullptr;
    EXPECT_EQ(supervisor_.init(bad_hal, cfg_), HAL_ERR_INVALID_ARG);

    hal_comm_if_t partial_comm{};
    partial_comm.ctx = &comm_;
    partial_comm.send_frame = nullptr;
    partial_comm.recv_frame = nullptr;
    bad_hal = hal_;
    bad_hal.comm = &partial_comm;
    EXPECT_EQ(supervisor_.init(bad_hal, cfg_), HAL_ERR_INVALID_ARG);

    SupervisorConfig bad_cfg = cfg_;
    bad_cfg.wdt_timeout_ms = HAL_WDT_MIN_TIMEOUT_MS - 1U;
    EXPECT_EQ(supervisor_.init(hal_, bad_cfg), HAL_ERR_INVALID_ARG);

    bad_cfg = cfg_;
    bad_cfg.wdt_timeout_ms = HAL_WDT_MAX_TIMEOUT_MS + 1U;
    EXPECT_EQ(supervisor_.init(hal_, bad_cfg), HAL_ERR_INVALID_ARG);

    bad_cfg = cfg_;
    bad_cfg.max_boot_attempts = 0U;
    EXPECT_EQ(supervisor_.init(hal_, bad_cfg), HAL_ERR_INVALID_ARG);

    bad_cfg = cfg_;
    bad_cfg.degraded_timeout_ms = 0U;
    EXPECT_EQ(supervisor_.init(hal_, bad_cfg), HAL_ERR_INVALID_ARG);

    bad_cfg = cfg_;
    bad_cfg.nvm_write_timeout_ms = 0U;
    EXPECT_EQ(supervisor_.init(hal_, bad_cfg), HAL_ERR_INVALID_ARG);
}

TEST_F(SafetySupervisorFixture, InitLatchesClockAndWatchdogFailures) {
    EXPECT_CALL(clock_, now_ms(_)).WillOnce(Return(HAL_ERR_IO));
    EXPECT_EQ(supervisor_.init(hal_, cfg_), HAL_ERR_IO);
    EXPECT_EQ(supervisor_.state(), SupervisorState::kSafeState);
    EXPECT_EQ(supervisor_.latched_fault(), FaultCode::kClockReadFailed);

    EXPECT_CALL(clock_, now_ms(_)).WillOnce(DoAll(SetArgPointee<0>(1000U), Return(HAL_OK)));
    EXPECT_CALL(watchdog_, init(cfg_.wdt_timeout_ms)).WillOnce(Return(HAL_ERR_BUSY));
    EXPECT_EQ(supervisor_.init(hal_, cfg_), HAL_ERR_BUSY);
    EXPECT_EQ(supervisor_.state(), SupervisorState::kSafeState);
    EXPECT_EQ(supervisor_.latched_fault(), FaultCode::kWatchdogInitFailed);
}

TEST_F(SafetySupervisorFixture, SelfTestGuardsAndHealthyBootConfirmation) {
    EXPECT_EQ(supervisor_.run_self_test(), HAL_ERR_NOT_READY);

    RecordBytes written{};
    bool captured = false;
    EXPECT_CALL(nvm_, write_record(HAL_NVM_BOOT_HEALTH_RECORD_ID, _, kBootHealthSerializedBytes,
                                   cfg_.nvm_write_timeout_ms))
        .WillOnce([&](std::uint16_t, const std::uint8_t* data, std::size_t len, std::uint32_t) {
            std::memcpy(written.data(), data, len);
            captured = true;
            return HAL_OK;
        });

    hal_.comm = comm_.iface();
    boot_to_normal(BootHealthRecord{1U, 0U, 0x03U});
    ASSERT_TRUE(captured);

    BootHealthRecord saved{};
    ASSERT_EQ(deserialize_boot_record(written.data(), written.size(), saved), HAL_OK);
    EXPECT_EQ(saved.boot_attempts, 2U);
    EXPECT_EQ(saved.confirmed, 1U);
    EXPECT_EQ(saved.flags, 0x03U);
    EXPECT_TRUE(supervisor_.telemetry().boot_confirmed);
    EXPECT_FALSE(supervisor_.telemetry().rollback_requested);
}

TEST_F(SafetySupervisorFixture, CorruptedNvmRecordTriggersRollback) {
    RecordBytes corrupted = make_serialized_record(BootHealthRecord{0U, 0U, 0U});
    corrupted[10] ^= 0xFFU;  // Simulate power loss mid-write
    stub_nvm_read(nvm_, corrupted);

    ASSERT_EQ(supervisor_.init(hal_, cfg_), HAL_OK);
    EXPECT_CALL(nvm_, request_rollback()).WillOnce(Return(HAL_OK));
    EXPECT_EQ(supervisor_.run_self_test(), HAL_ERR_CRC);
    EXPECT_EQ(supervisor_.state(), SupervisorState::kSafeState);
    EXPECT_EQ(supervisor_.latched_fault(), FaultCode::kNvmCrcMismatch);
    EXPECT_TRUE(supervisor_.telemetry().rollback_requested);
}

TEST_F(SafetySupervisorFixture, NvmReadFailureAndRollbackFailureLatchRollbackFailed) {
    EXPECT_CALL(nvm_, read_record(HAL_NVM_BOOT_HEALTH_RECORD_ID, _, _, _))
        .WillOnce(Return(HAL_ERR_IO));
    EXPECT_CALL(nvm_, request_rollback()).WillOnce(Return(HAL_OK));

    ASSERT_EQ(supervisor_.init(hal_, cfg_), HAL_OK);
    EXPECT_EQ(supervisor_.run_self_test(), HAL_ERR_IO);
    EXPECT_EQ(supervisor_.latched_fault(), FaultCode::kNvmReadFailed);
    EXPECT_TRUE(supervisor_.telemetry().rollback_requested);

    // Re-init and fail rollback itself
    EXPECT_CALL(nvm_, read_record(HAL_NVM_BOOT_HEALTH_RECORD_ID, _, _, _))
        .WillOnce(Return(HAL_ERR_IO));
    EXPECT_CALL(nvm_, request_rollback()).WillOnce(Return(HAL_ERR_IO));

    ASSERT_EQ(supervisor_.init(hal_, cfg_), HAL_OK);
    EXPECT_EQ(supervisor_.run_self_test(), HAL_ERR_ROLLBACK);
    EXPECT_EQ(supervisor_.state(), SupervisorState::kSafeState);
    EXPECT_EQ(supervisor_.latched_fault(), FaultCode::kRollbackFailed);
    EXPECT_FALSE(supervisor_.telemetry().rollback_requested);
}

TEST_F(SafetySupervisorFixture, UnconfirmedBootAttemptsExceededTriggersRollback) {
    const RecordBytes bytes = make_serialized_record(BootHealthRecord{3U, 0U, 0U});
    stub_nvm_read(nvm_, bytes);

    ASSERT_EQ(supervisor_.init(hal_, cfg_), HAL_OK);
    EXPECT_CALL(nvm_, request_rollback()).WillOnce(Return(HAL_OK));
    EXPECT_EQ(supervisor_.run_self_test(), HAL_ERR_ROLLBACK);
    EXPECT_EQ(supervisor_.state(), SupervisorState::kSafeState);
    EXPECT_EQ(supervisor_.latched_fault(), FaultCode::kBootAttemptsExceeded);
    EXPECT_EQ(supervisor_.telemetry().boot_attempts, 4U);
    EXPECT_TRUE(supervisor_.telemetry().rollback_requested);
}

TEST_F(SafetySupervisorFixture, ConfirmedImageWithHighBootCountDoesNotRollback) {
    const RecordBytes bytes = make_serialized_record(BootHealthRecord{50U, 1U, 0U});
    stub_nvm_read(nvm_, bytes);

    ASSERT_EQ(supervisor_.init(hal_, cfg_), HAL_OK);
    EXPECT_CALL(nvm_, request_rollback()).Times(0);
    EXPECT_EQ(supervisor_.run_self_test(), HAL_OK);
    EXPECT_EQ(supervisor_.state(), SupervisorState::kNormal);
    EXPECT_EQ(supervisor_.telemetry().boot_attempts, 51U);
}

TEST_F(SafetySupervisorFixture, NvmWriteTimeoutAndWatchdogKickFailureInSelfTest) {
    const RecordBytes bytes = make_serialized_record(BootHealthRecord{0U, 0U, 0U});
    stub_nvm_read(nvm_, bytes);

    ASSERT_EQ(supervisor_.init(hal_, cfg_), HAL_OK);
    EXPECT_CALL(nvm_, write_record(_, _, _, _)).WillOnce(Return(HAL_ERR_TIMEOUT));
    EXPECT_EQ(supervisor_.run_self_test(), HAL_ERR_TIMEOUT);
    EXPECT_EQ(supervisor_.state(), SupervisorState::kSafeState);
    EXPECT_EQ(supervisor_.latched_fault(), FaultCode::kNvmWriteFailed);

    ASSERT_EQ(supervisor_.init(hal_, cfg_), HAL_OK);
    EXPECT_CALL(nvm_, write_record(_, _, _, _)).WillOnce(Return(HAL_OK));
    EXPECT_CALL(watchdog_, kick()).WillOnce(Return(HAL_ERR_IO));
    EXPECT_EQ(supervisor_.run_self_test(), HAL_ERR_IO);
    EXPECT_EQ(supervisor_.state(), SupervisorState::kSafeState);
    EXPECT_EQ(supervisor_.latched_fault(), FaultCode::kWatchdogKickFailed);
}

TEST_F(SafetySupervisorFixture, TickClockBackwardJumpAndWatchdogKickFailure) {
    boot_to_normal();

    now_ms_ = 999U;  // Backward monotonic jump from 1000 -> 999
    EXPECT_CALL(watchdog_, kick()).Times(0);
    EXPECT_EQ(supervisor_.tick(), HAL_ERR_IO);
    EXPECT_EQ(supervisor_.state(), SupervisorState::kSafeState);
    EXPECT_EQ(supervisor_.latched_fault(), FaultCode::kClockAnomaly);
    ASSERT_TRUE(::testing::Mock::VerifyAndClearExpectations(&watchdog_));

    now_ms_ = 2000U;
    boot_to_normal();
    now_ms_ = 2100U;
    EXPECT_CALL(watchdog_, kick()).WillOnce(Return(HAL_ERR_TIMEOUT));
    EXPECT_EQ(supervisor_.tick(), HAL_ERR_TIMEOUT);
    EXPECT_EQ(supervisor_.state(), SupervisorState::kSafeState);
    EXPECT_EQ(supervisor_.latched_fault(), FaultCode::kWatchdogKickFailed);
}

TEST_F(SafetySupervisorFixture, TransientFaultRecoveryAndThresholdEscalation) {
    boot_to_normal();

    EXPECT_EQ(supervisor_.report_transient_fault(FaultCode::kNone), HAL_ERR_INVALID_ARG);
    ASSERT_EQ(supervisor_.report_transient_fault(FaultCode::kCommTimeout), HAL_OK);
    EXPECT_EQ(supervisor_.state(), SupervisorState::kDegraded);
    EXPECT_EQ(supervisor_.latched_fault(), FaultCode::kCommTimeout);

    now_ms_ = 1100U;
    ASSERT_EQ(supervisor_.tick(), HAL_OK);
    now_ms_ = 1200U;
    ASSERT_EQ(supervisor_.tick(), HAL_OK);
    EXPECT_EQ(supervisor_.state(), SupervisorState::kDegraded);
    now_ms_ = 1300U;
    ASSERT_EQ(supervisor_.tick(), HAL_OK);
    EXPECT_EQ(supervisor_.state(), SupervisorState::kNormal);
    EXPECT_EQ(supervisor_.latched_fault(), FaultCode::kNone);
    EXPECT_EQ(supervisor_.telemetry().transient_fault_count, 0U);

    // Threshold escalation (max_transient_faults = 3)
    ASSERT_EQ(supervisor_.report_transient_fault(FaultCode::kCommTimeout), HAL_OK);
    ASSERT_EQ(supervisor_.report_transient_fault(FaultCode::kCommTimeout), HAL_OK);
    EXPECT_EQ(supervisor_.report_transient_fault(FaultCode::kCommTimeout), HAL_ERR_IO);
    EXPECT_EQ(supervisor_.state(), SupervisorState::kSafeState);
    EXPECT_EQ(supervisor_.latched_fault(), FaultCode::kTransientFaultThreshold);
}

TEST_F(SafetySupervisorFixture, DegradedTimeoutExpiresIntoSafeState) {
    boot_to_normal();

    ASSERT_EQ(supervisor_.report_transient_fault(FaultCode::kCommTimeout), HAL_OK);
    ASSERT_EQ(supervisor_.state(), SupervisorState::kDegraded);

    now_ms_ = 1000U + cfg_.degraded_timeout_ms;
    EXPECT_CALL(watchdog_, kick()).Times(0);
    EXPECT_EQ(supervisor_.tick(), HAL_ERR_TIMEOUT);
    EXPECT_EQ(supervisor_.state(), SupervisorState::kSafeState);
    EXPECT_EQ(supervisor_.latched_fault(), FaultCode::kDegradedTimeout);
}

TEST_F(SafetySupervisorFixture, CriticalFaultLatchRefusesWdtKickAndAuthorizedResetWorks) {
    boot_to_normal();

    EXPECT_EQ(supervisor_.report_critical_fault(FaultCode::kNone), HAL_ERR_INVALID_ARG);
    EXPECT_EQ(supervisor_.request_authorized_reset(0xABCDU, 0xABCDU), HAL_ERR_NOT_READY);

    EXPECT_EQ(supervisor_.report_critical_fault(FaultCode::kClockAnomaly), HAL_ERR_IO);
    EXPECT_EQ(supervisor_.state(), SupervisorState::kSafeState);
    EXPECT_EQ(supervisor_.latched_fault(), FaultCode::kClockAnomaly);

    EXPECT_CALL(watchdog_, kick()).Times(0);
    EXPECT_EQ(supervisor_.tick(), HAL_ERR_NOT_READY);

    EXPECT_EQ(supervisor_.request_authorized_reset(0U, 0x5A5AU), HAL_ERR_INVALID_ARG);
    EXPECT_EQ(supervisor_.request_authorized_reset(0x5A5AU, 0U), HAL_ERR_INVALID_ARG);
    EXPECT_EQ(supervisor_.request_authorized_reset(0x1234U, 0x5A5AU), HAL_ERR_AUTH);
    EXPECT_EQ(supervisor_.state(), SupervisorState::kSafeState);

    ASSERT_EQ(supervisor_.request_authorized_reset(0x5A5AU, 0x5A5AU), HAL_OK);
    EXPECT_EQ(supervisor_.state(), SupervisorState::kInit);
    EXPECT_EQ(supervisor_.latched_fault(), FaultCode::kNone);
    ASSERT_TRUE(::testing::Mock::VerifyAndClearExpectations(&watchdog_));

    // Clean re-init after authorized reset
    boot_to_normal(BootHealthRecord{0U, 0U, 0U});
}

TEST(TargetStubTest, ReturnsUnsupportedAndValidatesNullPointers) {
    const hal_clock_if_t* clock = target_stub_clock_if();
    const hal_watchdog_if_t* wdt = target_stub_watchdog_if();
    const hal_nvm_if_t* nvm = target_stub_nvm_if();
    const hal_comm_if_t* comm = target_stub_comm_if();

    ASSERT_TRUE(hal_clock_is_valid(clock));
    ASSERT_TRUE(hal_watchdog_is_valid(wdt));
    ASSERT_TRUE(hal_nvm_is_valid(nvm));
    ASSERT_TRUE(hal_comm_is_valid(comm));

    std::uint64_t ts = 0U;
    EXPECT_EQ(clock->now_ms(clock->ctx, nullptr), HAL_ERR_INVALID_ARG);
    EXPECT_EQ(clock->now_ms(clock->ctx, &ts), HAL_ERR_UNSUPPORTED);

    EXPECT_EQ(wdt->init(wdt->ctx, 10U), HAL_ERR_INVALID_ARG);
    EXPECT_EQ(wdt->init(wdt->ctx, 500U), HAL_ERR_UNSUPPORTED);
    EXPECT_EQ(wdt->kick(wdt->ctx), HAL_ERR_UNSUPPORTED);
    EXPECT_EQ(wdt->force_safe_reset(wdt->ctx), HAL_ERR_UNSUPPORTED);

    std::array<std::uint8_t, 20> buf{};
    std::size_t out_len = 0U;
    EXPECT_EQ(nvm->read_record(nvm->ctx, 1U, nullptr, buf.size(), &out_len), HAL_ERR_INVALID_ARG);
    EXPECT_EQ(nvm->read_record(nvm->ctx, 1U, buf.data(), buf.size(), &out_len),
              HAL_ERR_UNSUPPORTED);
    EXPECT_EQ(nvm->write_record(nvm->ctx, 1U, buf.data(), buf.size(), 0U), HAL_ERR_INVALID_ARG);
    EXPECT_EQ(nvm->write_record(nvm->ctx, 1U, buf.data(), buf.size(), 100U), HAL_ERR_UNSUPPORTED);
    EXPECT_EQ(nvm->request_rollback(nvm->ctx), HAL_ERR_UNSUPPORTED);

    std::uint32_t channel_id = 0U;
    EXPECT_EQ(comm->send_frame(comm->ctx, 1U, buf.data(), buf.size(), 0U), HAL_ERR_INVALID_ARG);
    EXPECT_EQ(comm->send_frame(comm->ctx, 1U, buf.data(), buf.size(), 50U), HAL_ERR_UNSUPPORTED);
    EXPECT_EQ(comm->recv_frame(comm->ctx, nullptr, buf.data(), buf.size(), &out_len, 50U),
              HAL_ERR_INVALID_ARG);
    EXPECT_EQ(comm->recv_frame(comm->ctx, &channel_id, buf.data(), buf.size(), &out_len, 50U),
              HAL_ERR_UNSUPPORTED);
}

}  // namespace
