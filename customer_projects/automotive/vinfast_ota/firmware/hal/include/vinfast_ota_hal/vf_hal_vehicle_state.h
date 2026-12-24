/**
 * @file vf_hal_vehicle_state.h
 * @brief Vehicle safety preconditions HAL contract for ISO 26262-ready FOTA.
 *
 * Fails closed: stale, missing, or out-of-range telemetry prohibits entering
 * Programming Session, erasing flash, committing pending slots, or resetting.
 */

#ifndef VINFAST_OTA_HAL_VF_HAL_VEHICLE_STATE_H_
#define VINFAST_OTA_HAL_VF_HAL_VEHICLE_STATE_H_

#include <stddef.h>
#include <stdint.h>

#ifndef __cplusplus
#include <stdbool.h>
#endif

#include "hal/hal_status.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Minimum safe 12V low-voltage battery rail (mV) for flashing. */
#define VF_VEHICLE_LV_MIN_MV (12000U)

/** @brief Maximum safe 12V low-voltage battery rail (mV) for flashing. */
#define VF_VEHICLE_LV_MAX_MV (16000U)

/** @brief Maximum permitted age of a vehicle-state snapshot (ms). */
#define VF_VEHICLE_STATE_MAX_AGE_MS (500U)

/**
 * @brief Transmission gear position codes.
 */
typedef enum vf_gear_position_e {
    VF_GEAR_UNKNOWN = 0U,
    VF_GEAR_PARK = 1U,
    VF_GEAR_REVERSE = 2U,
    VF_GEAR_NEUTRAL = 3U,
    VF_GEAR_DRIVE = 4U
} vf_gear_position_t;

/**
 * @brief Snapshot of safety-critical vehicle state for OTA preconditions.
 */
typedef struct vf_vehicle_state_s {
    uint16_t speed_kmh_x10;
    uint16_t lv_battery_mv;
    vf_gear_position_t gear;
    uint8_t hv_drive_active;
    uint8_t reserved[3];
    uint64_t sample_timestamp_ms;
} vf_vehicle_state_t;

typedef hal_status_t (*vf_vehicle_read_state_fn)(void* ctx,
                                                 vf_vehicle_state_t* out_state,
                                                 uint32_t timeout_ms);

/**
 * @brief Vehicle state HAL virtual table.
 */
typedef struct vf_hal_vehicle_state_if_s {
    void* ctx;
    vf_vehicle_read_state_fn read_snapshot;
} vf_hal_vehicle_state_if_t;

/**
 * @brief Validates that a vehicle-state HAL descriptor has required callbacks.
 */
static inline bool vf_hal_vehicle_state_is_valid(const vf_hal_vehicle_state_if_t* iface) {
    return (iface != NULL) && (iface->read_snapshot != NULL);
}

/**
 * @brief Evaluates whether vehicle state satisfies safe OTA preconditions.
 *
 * Fails closed on NULL input, non-zero speed, non-PARK gear, active HV drive,
 * LV battery outside [12000, 16000] mV, backward timestamp, or age > 500 ms.
 */
static inline bool vf_vehicle_preconditions_safe(const vf_vehicle_state_t* st, uint64_t now_ms) {
    if (st == NULL) {
        return false;
    }
    if (now_ms < st->sample_timestamp_ms) {
        return false;
    }
    if ((now_ms - st->sample_timestamp_ms) > VF_VEHICLE_STATE_MAX_AGE_MS) {
        return false;
    }
    return (st->speed_kmh_x10 == 0U) && (st->gear == VF_GEAR_PARK) && (st->hv_drive_active == 0U) &&
           (st->lv_battery_mv >= VF_VEHICLE_LV_MIN_MV) &&
           (st->lv_battery_mv <= VF_VEHICLE_LV_MAX_MV);
}

#ifdef __cplusplus
}
#endif

#endif /* VINFAST_OTA_HAL_VF_HAL_VEHICLE_STATE_H_ */
