/**
 * @file target_hal_stub.c
 * @brief Vendor-SDK-free stub implementation of HAL interfaces.
 *
 * Replace each callback in a customer-specific adapter copy under
 * firmware/adapters/<mcu_sdk>/ after inspecting verified SDK headers.
 */

#include "target_stub/target_hal_stub.h"

static hal_status_t stub_clock_now_ms(void* ctx, uint64_t* out_now_ms) {
    (void)ctx;
    if (out_now_ms == NULL) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(customer-sdk): Read monotonic millisecond timer from target SDK. */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_wdt_init(void* ctx, uint32_t timeout_ms) {
    (void)ctx;
    if ((timeout_ms < HAL_WDT_MIN_TIMEOUT_MS) || (timeout_ms > HAL_WDT_MAX_TIMEOUT_MS)) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(customer-sdk): Configure hardware watchdog timeout window. */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_wdt_kick(void* ctx) {
    (void)ctx;
    /* TODO(customer-sdk): Service hardware watchdog counter. */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_wdt_force_safe_reset(void* ctx) {
    (void)ctx;
    /* TODO(customer-sdk): Trigger controlled safe reset via reset controller. */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_nvm_read_record(
    void* ctx, uint16_t record_id, uint8_t* out_buf, size_t buf_cap, size_t* out_len) {
    (void)ctx;
    (void)record_id;
    if ((out_buf == NULL) || (out_len == NULL) || (buf_cap == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(customer-sdk): Read record from FEE/NVS/LittleFS partition. */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_nvm_write_record(
    void* ctx, uint16_t record_id, const uint8_t* data, size_t data_len, uint32_t timeout_ms) {
    (void)ctx;
    (void)record_id;
    if ((data == NULL) || (data_len == 0U) || (data_len > HAL_NVM_MAX_RECORD_BYTES) ||
        (timeout_ms == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(customer-sdk): Persist atomic record with bounded timeout_ms. */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_nvm_request_rollback(void* ctx) {
    (void)ctx;
    /* TODO(customer-sdk): Mark active OTA/FBL slot invalid and select backup. */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_comm_send_frame(void* ctx,
                                         uint32_t channel_id,
                                         const uint8_t* payload,
                                         size_t payload_len,
                                         uint32_t timeout_ms) {
    (void)ctx;
    (void)channel_id;
    if (((payload_len > 0U) && (payload == NULL)) || (payload_len > HAL_COMM_MAX_PAYLOAD_BYTES) ||
        (timeout_ms == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(customer-sdk): Transmit CAN/CAN-FD/UART/MQTT frame with timeout. */
    return HAL_ERR_UNSUPPORTED;
}

static hal_status_t stub_comm_recv_frame(void* ctx,
                                         uint32_t* out_channel_id,
                                         uint8_t* out_buf,
                                         size_t buf_cap,
                                         size_t* out_len,
                                         uint32_t timeout_ms) {
    (void)ctx;
    (void)timeout_ms;
    if ((out_channel_id == NULL) || (out_buf == NULL) || (out_len == NULL) || (buf_cap == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    /* TODO(customer-sdk): Receive frame with bounded timeout_ms. */
    return HAL_ERR_UNSUPPORTED;
}

static const hal_clock_if_t kStubClockIf = {
    NULL,
    stub_clock_now_ms,
};

static const hal_watchdog_if_t kStubWatchdogIf = {
    NULL,
    stub_wdt_init,
    stub_wdt_kick,
    stub_wdt_force_safe_reset,
};

static const hal_nvm_if_t kStubNvmIf = {
    NULL,
    stub_nvm_read_record,
    stub_nvm_write_record,
    stub_nvm_request_rollback,
};

static const hal_comm_if_t kStubCommIf = {
    NULL,
    stub_comm_send_frame,
    stub_comm_recv_frame,
};

const hal_clock_if_t* target_stub_clock_if(void) {
    return &kStubClockIf;
}

const hal_watchdog_if_t* target_stub_watchdog_if(void) {
    return &kStubWatchdogIf;
}

const hal_nvm_if_t* target_stub_nvm_if(void) {
    return &kStubNvmIf;
}

const hal_comm_if_t* target_stub_comm_if(void) {
    return &kStubCommIf;
}
