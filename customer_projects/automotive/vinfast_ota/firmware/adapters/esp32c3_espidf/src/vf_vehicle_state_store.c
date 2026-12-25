/**
 * @file vf_vehicle_state_store.c
 * @brief Fail-closed bench vehicle-state store and CLI parser (REQ-107, ARCH-105).
 */

#include "esp32c3_espidf/vf_vehicle_state_store.h"

#include <string.h>

static bool is_ascii_digit(char ch) {
    return (ch >= '0') && (ch <= '9');
}

static bool parse_u16_strict(const char* text, uint16_t* out_val) {
    if ((text == NULL) || (out_val == NULL) || (text[0] == '\0')) {
        return false;
    }
    uint32_t acc = 0U;
    for (size_t i = 0U; text[i] != '\0'; ++i) {
        if (!is_ascii_digit(text[i])) {
            return false;
        }
        const uint32_t digit = (uint32_t)(text[i] - '0');
        acc = (acc * 10U) + digit;
        if (acc > 65535U) {
            return false;
        }
    }
    *out_val = (uint16_t)acc;
    return true;
}

static bool parse_gear(const char* text, vf_gear_position_t* out_gear) {
    if ((text == NULL) || (out_gear == NULL)) {
        return false;
    }
    if (strcmp(text, "park") == 0) {
        *out_gear = VF_GEAR_PARK;
        return true;
    }
    if (strcmp(text, "rev") == 0) {
        *out_gear = VF_GEAR_REVERSE;
        return true;
    }
    if (strcmp(text, "neu") == 0) {
        *out_gear = VF_GEAR_NEUTRAL;
        return true;
    }
    if (strcmp(text, "drv") == 0) {
        *out_gear = VF_GEAR_DRIVE;
        return true;
    }
    if (strcmp(text, "unknown") == 0) {
        *out_gear = VF_GEAR_UNKNOWN;
        return true;
    }
    return false;
}

static void store_lock(const vf_vehicle_state_store_t* store) {
    if (store->lock != NULL) {
        store->lock(store->lock_ctx);
    }
}

static void store_unlock(const vf_vehicle_state_store_t* store) {
    if (store->unlock != NULL) {
        store->unlock(store->lock_ctx);
    }
}

hal_status_t vf_vehicle_state_store_init(vf_vehicle_state_store_t* store,
                                         void* lock_ctx,
                                         vf_vstate_lock_fn lock_fn,
                                         vf_vstate_unlock_fn unlock_fn) {
    if (store == NULL) {
        return HAL_ERR_INVALID_ARG;
    }
    if ((lock_fn == NULL) != (unlock_fn == NULL)) {
        return HAL_ERR_INVALID_ARG;
    }
    memset(store, 0, sizeof(*store));
    /* Default strictly fail-closed UNSAFE snapshot. */
    store->snapshot.speed_kmh_x10 = 0xFFFFU;
    store->snapshot.lv_battery_mv = 0U;
    store->snapshot.gear = VF_GEAR_UNKNOWN;
    store->snapshot.hv_drive_active = 1U;
    store->snapshot.sample_timestamp_ms = 0U;
    store->has_valid_update = false;
    store->heartbeat_auto_refresh = false;
    store->lock_ctx = lock_ctx;
    store->lock = lock_fn;
    store->unlock = unlock_fn;
    store->initialized = true;
    return HAL_OK;
}

hal_status_t vf_vehicle_state_store_set(vf_vehicle_state_store_t* store,
                                        const vf_vehicle_state_t* next_state) {
    if ((store == NULL) || (next_state == NULL)) {
        return HAL_ERR_INVALID_ARG;
    }
    if (!store->initialized) {
        return HAL_ERR_NOT_READY;
    }
    store_lock(store);
    store->snapshot = *next_state;
    store->has_valid_update = true;
    store_unlock(store);
    return HAL_OK;
}

hal_status_t vf_vehicle_state_store_set_heartbeat(vf_vehicle_state_store_t* store, bool enabled) {
    if (store == NULL) {
        return HAL_ERR_INVALID_ARG;
    }
    if (!store->initialized) {
        return HAL_ERR_NOT_READY;
    }
    store_lock(store);
    store->heartbeat_auto_refresh = enabled;
    store_unlock(store);
    return HAL_OK;
}

hal_status_t vf_vehicle_state_store_read(const vf_vehicle_state_store_t* store,
                                         uint64_t now_ms,
                                         vf_vehicle_state_t* out_state) {
    if ((store == NULL) || (out_state == NULL)) {
        return HAL_ERR_INVALID_ARG;
    }
    if (!store->initialized) {
        return HAL_ERR_NOT_READY;
    }
    store_lock(store);
    *out_state = store->snapshot;
    if (store->heartbeat_auto_refresh && store->has_valid_update) {
        out_state->sample_timestamp_ms = now_ms;
    }
    store_unlock(store);
    return HAL_OK;
}

hal_status_t vf_vehicle_state_parse_cli(int argc,
                                        const char* const* argv,
                                        uint64_t now_ms,
                                        vf_vehicle_state_t* out_state,
                                        bool* out_is_heartbeat_cmd,
                                        bool* out_heartbeat_val) {
    if ((argv == NULL) || (out_state == NULL) || (out_is_heartbeat_cmd == NULL) ||
        (out_heartbeat_val == NULL) || (argc < 2) || (argv[1] == NULL)) {
        return HAL_ERR_INVALID_ARG;
    }
    memset(out_state, 0, sizeof(*out_state));
    *out_is_heartbeat_cmd = false;
    *out_heartbeat_val = false;

    const char* cmd = argv[1];
    if ((strcmp(cmd, "safe") == 0) && (argc == 2)) {
        out_state->speed_kmh_x10 = 0U;
        out_state->lv_battery_mv = 13200U;
        out_state->gear = VF_GEAR_PARK;
        out_state->hv_drive_active = 0U;
        out_state->sample_timestamp_ms = now_ms;
        return HAL_OK;
    }
    if ((strcmp(cmd, "moving") == 0) && (argc == 2)) {
        out_state->speed_kmh_x10 = 250U;
        out_state->lv_battery_mv = 13200U;
        out_state->gear = VF_GEAR_DRIVE;
        out_state->hv_drive_active = 1U;
        out_state->sample_timestamp_ms = now_ms;
        return HAL_OK;
    }
    if ((strcmp(cmd, "heartbeat") == 0) && (argc == 3) && (argv[2] != NULL)) {
        if (strcmp(argv[2], "on") == 0) {
            *out_is_heartbeat_cmd = true;
            *out_heartbeat_val = true;
            return HAL_OK;
        }
        if (strcmp(argv[2], "off") == 0) {
            *out_is_heartbeat_cmd = true;
            *out_heartbeat_val = false;
            return HAL_OK;
        }
        return HAL_ERR_INVALID_ARG;
    }
    if ((strcmp(cmd, "set") == 0) && (argc == 6)) {
        uint16_t speed_x10 = 0U;
        vf_gear_position_t gear = VF_GEAR_UNKNOWN;
        uint16_t lv_mv = 0U;
        if (!parse_u16_strict(argv[2], &speed_x10) || !parse_gear(argv[3], &gear) ||
            (argv[4] == NULL) || !parse_u16_strict(argv[5], &lv_mv)) {
            return HAL_ERR_INVALID_ARG;
        }
        uint8_t hv = 0U;
        if (strcmp(argv[4], "0") == 0) {
            hv = 0U;
        } else if (strcmp(argv[4], "1") == 0) {
            hv = 1U;
        } else {
            return HAL_ERR_INVALID_ARG;
        }
        out_state->speed_kmh_x10 = speed_x10;
        out_state->gear = gear;
        out_state->hv_drive_active = hv;
        out_state->lv_battery_mv = lv_mv;
        out_state->sample_timestamp_ms = now_ms;
        return HAL_OK;
    }
    return HAL_ERR_INVALID_ARG;
}
