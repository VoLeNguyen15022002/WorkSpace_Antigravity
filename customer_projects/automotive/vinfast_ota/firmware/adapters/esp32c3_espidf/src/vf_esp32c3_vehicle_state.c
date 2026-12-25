/**
 * @file vf_esp32c3_vehicle_state.c
 * @brief Thread-safe ESP-IDF v5.4.5 vehicle-state adapter backed by portMUX_TYPE (REQ-107).
 */

#ifdef ESP_PLATFORM

#include "esp32c3_espidf/vf_vehicle_state_store.h"
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"
#include "vf_esp32c3_internal.h"

static portMUX_TYPE s_vstate_mux = portMUX_INITIALIZER_UNLOCKED;
static vf_vehicle_state_store_t s_vstate_store;
static const hal_clock_if_t* s_vstate_clock = NULL;

static void vstate_lock(void* lock_ctx) {
    portMUX_TYPE* mux = (portMUX_TYPE*)lock_ctx;
    portENTER_CRITICAL(mux);
}

static void vstate_unlock(void* lock_ctx) {
    portMUX_TYPE* mux = (portMUX_TYPE*)lock_ctx;
    portEXIT_CRITICAL(mux);
}

static hal_status_t vstate_read_snapshot(void* ctx,
                                         vf_vehicle_state_t* out_state,
                                         uint32_t timeout_ms) {
    (void)ctx;
    if ((out_state == NULL) || (timeout_ms == 0U) || !hal_clock_is_valid(s_vstate_clock)) {
        return HAL_ERR_INVALID_ARG;
    }
    uint64_t now_ms = 0U;
    const hal_status_t clk_st = s_vstate_clock->now_ms(s_vstate_clock->ctx, &now_ms);
    if (!hal_status_is_ok(clk_st)) {
        return clk_st;
    }
    return vf_vehicle_state_store_read(&s_vstate_store, now_ms, out_state);
}

hal_status_t vf_esp32c3_vehicle_state_bind(const hal_clock_if_t* clock,
                                           vf_hal_vehicle_state_if_t* out_vstate) {
    if (!hal_clock_is_valid(clock) || (out_vstate == NULL)) {
        return HAL_ERR_INVALID_ARG;
    }
    const hal_status_t init_st =
        vf_vehicle_state_store_init(&s_vstate_store, &s_vstate_mux, vstate_lock, vstate_unlock);
    if (!hal_status_is_ok(init_st)) {
        return init_st;
    }
    s_vstate_clock = clock;
    out_vstate->ctx = NULL;
    out_vstate->read_snapshot = vstate_read_snapshot;
    return HAL_OK;
}

hal_status_t vf_esp32c3_vstate_apply_cli(int argc, const char* const* argv) {
    if (!hal_clock_is_valid(s_vstate_clock)) {
        return HAL_ERR_NOT_READY;
    }
    uint64_t now_ms = 0U;
    const hal_status_t clk_st = s_vstate_clock->now_ms(s_vstate_clock->ctx, &now_ms);
    if (!hal_status_is_ok(clk_st)) {
        return clk_st;
    }
    vf_vehicle_state_t next = {0};
    bool is_hb = false;
    bool hb_val = false;
    const hal_status_t parse_st =
        vf_vehicle_state_parse_cli(argc, argv, now_ms, &next, &is_hb, &hb_val);
    if (!hal_status_is_ok(parse_st)) {
        return parse_st;
    }
    if (is_hb) {
        return vf_vehicle_state_store_set_heartbeat(&s_vstate_store, hb_val);
    }
    return vf_vehicle_state_store_set(&s_vstate_store, &next);
}

hal_status_t vf_esp32c3_vstate_get_snapshot(vf_vehicle_state_t* out_state, uint64_t* out_now_ms) {
    if ((out_state == NULL) || (out_now_ms == NULL) || !hal_clock_is_valid(s_vstate_clock)) {
        return HAL_ERR_INVALID_ARG;
    }
    const hal_status_t clk_st = s_vstate_clock->now_ms(s_vstate_clock->ctx, out_now_ms);
    if (!hal_status_is_ok(clk_st)) {
        return clk_st;
    }
    return vf_vehicle_state_store_read(&s_vstate_store, *out_now_ms, out_state);
}

#endif /* ESP_PLATFORM */
