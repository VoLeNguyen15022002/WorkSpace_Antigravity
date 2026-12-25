/**
 * @file vf_vehicle_state_store.h
 * @brief Fail-closed bench vehicle-state store and CLI parser contract (REQ-107, ARCH-105).
 *
 * Thread-safe via optional adapter-supplied lock/unlock callbacks (e.g., portMUX_TYPE
 * on ESP32-C3). Initializes strictly UNSAFE until explicitly updated by console CLI.
 */

#ifndef VINFAST_OTA_ADAPTER_VF_VEHICLE_STATE_STORE_H_
#define VINFAST_OTA_ADAPTER_VF_VEHICLE_STATE_STORE_H_

#include <stddef.h>
#include <stdint.h>

#ifndef __cplusplus
#include <stdbool.h>
#endif

#include "hal/hal_status.h"
#include "vinfast_ota_hal/vf_hal_vehicle_state.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*vf_vstate_lock_fn)(void* lock_ctx);
typedef void (*vf_vstate_unlock_fn)(void* lock_ctx);

/**
 * @brief Caller-allocated vehicle-state store (zero dynamic allocation).
 */
typedef struct vf_vehicle_state_store_s {
    vf_vehicle_state_t snapshot;
    bool initialized;
    bool has_valid_update;
    bool heartbeat_auto_refresh;
    void* lock_ctx;
    vf_vstate_lock_fn lock;
    vf_vstate_unlock_fn unlock;
} vf_vehicle_state_store_t;

/**
 * @brief Initializes the store to a fail-closed UNSAFE snapshot.
 * @param store Non-NULL store instance.
 * @param lock_ctx Optional adapter lock context.
 * @param lock_fn Optional lock callback (must pair with unlock_fn).
 * @param unlock_fn Optional unlock callback (must pair with lock_fn).
 */
HAL_NODISCARD hal_status_t vf_vehicle_state_store_init(vf_vehicle_state_store_t* store,
                                                       void* lock_ctx,
                                                       vf_vstate_lock_fn lock_fn,
                                                       vf_vstate_unlock_fn unlock_fn);

/**
 * @brief Atomically stores a new vehicle-state snapshot.
 */
HAL_NODISCARD hal_status_t vf_vehicle_state_store_set(vf_vehicle_state_store_t* store,
                                                      const vf_vehicle_state_t* next_state);

/**
 * @brief Enables or disables automatic timestamp refresh for bench heartbeat testing.
 */
HAL_NODISCARD hal_status_t vf_vehicle_state_store_set_heartbeat(vf_vehicle_state_store_t* store,
                                                                bool enabled);

/**
 * @brief Reads the current snapshot; returns HAL_ERR_NOT_READY if uninitialized.
 */
HAL_NODISCARD hal_status_t vf_vehicle_state_store_read(const vf_vehicle_state_store_t* store,
                                                       uint64_t now_ms,
                                                       vf_vehicle_state_t* out_state);

/**
 * @brief Parses vf_state CLI arguments (safe, moving, set, heartbeat on/off).
 */
HAL_NODISCARD hal_status_t vf_vehicle_state_parse_cli(int argc,
                                                      const char* const* argv,
                                                      uint64_t now_ms,
                                                      vf_vehicle_state_t* out_state,
                                                      bool* out_is_heartbeat_cmd,
                                                      bool* out_heartbeat_val);

#ifdef __cplusplus
}
#endif

#endif /* VINFAST_OTA_ADAPTER_VF_VEHICLE_STATE_STORE_H_ */
