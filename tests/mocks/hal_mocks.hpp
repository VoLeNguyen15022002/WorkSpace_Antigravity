/**
 * @file hal_mocks.hpp
 * @brief GMock wrappers adapting C-ABI HAL virtual tables for host verification.
 */

#ifndef EMBEDDED_TESTS_HAL_MOCKS_HPP_
#define EMBEDDED_TESTS_HAL_MOCKS_HPP_

#include <gmock/gmock.h>

#include <cstddef>
#include <cstdint>

#include "hal/hal_clock.h"
#include "hal/hal_comm.h"
#include "hal/hal_nvm.h"
#include "hal/hal_status.h"
#include "hal/hal_watchdog.h"

namespace embedded::tests {

class MockClockHal {
   public:
    MOCK_METHOD(hal_status_t, now_ms, (std::uint64_t * out_now_ms));

    [[nodiscard]] const hal_clock_if_t* iface() noexcept {
        iface_.ctx = this;
        iface_.now_ms = &MockClockHal::now_ms_thunk;
        return &iface_;
    }

   private:
    static hal_status_t now_ms_thunk(void* ctx, std::uint64_t* out_now_ms) {
        return static_cast<MockClockHal*>(ctx)->now_ms(out_now_ms);
    }

    hal_clock_if_t iface_{};
};

class MockWatchdogHal {
   public:
    MOCK_METHOD(hal_status_t, init, (std::uint32_t timeout_ms));
    MOCK_METHOD(hal_status_t, kick, ());
    MOCK_METHOD(hal_status_t, force_safe_reset, ());

    [[nodiscard]] const hal_watchdog_if_t* iface() noexcept {
        iface_.ctx = this;
        iface_.init = &MockWatchdogHal::init_thunk;
        iface_.kick = &MockWatchdogHal::kick_thunk;
        iface_.force_safe_reset = &MockWatchdogHal::force_safe_reset_thunk;
        return &iface_;
    }

   private:
    static hal_status_t init_thunk(void* ctx, std::uint32_t timeout_ms) {
        return static_cast<MockWatchdogHal*>(ctx)->init(timeout_ms);
    }

    static hal_status_t kick_thunk(void* ctx) {
        return static_cast<MockWatchdogHal*>(ctx)->kick();
    }

    static hal_status_t force_safe_reset_thunk(void* ctx) {
        return static_cast<MockWatchdogHal*>(ctx)->force_safe_reset();
    }

    hal_watchdog_if_t iface_{};
};

class MockNvmHal {
   public:
    MOCK_METHOD(hal_status_t,
                read_record,
                (std::uint16_t record_id,
                 std::uint8_t* out_buf,
                 std::size_t buf_cap,
                 std::size_t* out_len));
    MOCK_METHOD(hal_status_t,
                write_record,
                (std::uint16_t record_id,
                 const std::uint8_t* data,
                 std::size_t data_len,
                 std::uint32_t timeout_ms));
    MOCK_METHOD(hal_status_t, request_rollback, ());

    [[nodiscard]] const hal_nvm_if_t* iface() noexcept {
        iface_.ctx = this;
        iface_.read_record = &MockNvmHal::read_thunk;
        iface_.write_record = &MockNvmHal::write_thunk;
        iface_.request_rollback = &MockNvmHal::rollback_thunk;
        return &iface_;
    }

   private:
    static hal_status_t read_thunk(void* ctx,
                                   std::uint16_t record_id,
                                   std::uint8_t* out_buf,
                                   std::size_t buf_cap,
                                   std::size_t* out_len) {
        return static_cast<MockNvmHal*>(ctx)->read_record(record_id, out_buf, buf_cap, out_len);
    }

    static hal_status_t write_thunk(void* ctx,
                                    std::uint16_t record_id,
                                    const std::uint8_t* data,
                                    std::size_t data_len,
                                    std::uint32_t timeout_ms) {
        return static_cast<MockNvmHal*>(ctx)->write_record(record_id, data, data_len, timeout_ms);
    }

    static hal_status_t rollback_thunk(void* ctx) {
        return static_cast<MockNvmHal*>(ctx)->request_rollback();
    }

    hal_nvm_if_t iface_{};
};

class MockCommHal {
   public:
    MOCK_METHOD(hal_status_t,
                send_frame,
                (std::uint32_t channel_id,
                 const std::uint8_t* payload,
                 std::size_t payload_len,
                 std::uint32_t timeout_ms));
    MOCK_METHOD(hal_status_t,
                recv_frame,
                (std::uint32_t * out_channel_id,
                 std::uint8_t* out_buf,
                 std::size_t buf_cap,
                 std::size_t* out_len,
                 std::uint32_t timeout_ms));

    [[nodiscard]] const hal_comm_if_t* iface() noexcept {
        iface_.ctx = this;
        iface_.send_frame = &MockCommHal::send_thunk;
        iface_.recv_frame = &MockCommHal::recv_thunk;
        return &iface_;
    }

   private:
    static hal_status_t send_thunk(void* ctx,
                                   std::uint32_t channel_id,
                                   const std::uint8_t* payload,
                                   std::size_t payload_len,
                                   std::uint32_t timeout_ms) {
        return static_cast<MockCommHal*>(ctx)->send_frame(channel_id, payload, payload_len,
                                                          timeout_ms);
    }

    static hal_status_t recv_thunk(void* ctx,
                                   std::uint32_t* out_channel_id,
                                   std::uint8_t* out_buf,
                                   std::size_t buf_cap,
                                   std::size_t* out_len,
                                   std::uint32_t timeout_ms) {
        return static_cast<MockCommHal*>(ctx)->recv_frame(out_channel_id, out_buf, buf_cap, out_len,
                                                          timeout_ms);
    }

    hal_comm_if_t iface_{};
};

}  // namespace embedded::tests

#endif  // EMBEDDED_TESTS_HAL_MOCKS_HPP_
