/**
 * @file hal_watchdog.h
 * @brief Bounded hardware/software watchdog HAL interface contract.
 */

#ifndef EMBEDDED_HAL_WATCHDOG_H_
#define EMBEDDED_HAL_WATCHDOG_H_

#include <stddef.h>
#include <stdint.h>

#ifndef __cplusplus
#include <stdbool.h>
#endif

#include "hal/hal_status.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Minimum permitted watchdog timeout in milliseconds. */
#define HAL_WDT_MIN_TIMEOUT_MS (50U)

/** @brief Maximum permitted watchdog timeout in milliseconds. */
#define HAL_WDT_MAX_TIMEOUT_MS (60000U)

/**
 * @brief Initializes the watchdog with a bounded timeout.
 * @param ctx Adapter-owned context pointer.
 * @param timeout_ms Timeout in [HAL_WDT_MIN_TIMEOUT_MS, HAL_WDT_MAX_TIMEOUT_MS].
 * @return HAL_OK on success, HAL_ERR_INVALID_ARG if out of range, or I/O error.
 */
typedef hal_status_t (*hal_watchdog_init_fn)(void* ctx, uint32_t timeout_ms);

/**
 * @brief Refreshes (kicks) the active watchdog timer.
 * @param ctx Adapter-owned context pointer.
 * @return HAL_OK on success or an explicit error code.
 */
typedef hal_status_t (*hal_watchdog_kick_fn)(void* ctx);

/**
 * @brief Requests an immediate safe reset via watchdog or reset controller.
 * @param ctx Adapter-owned context pointer.
 * @return HAL_OK if reset request was accepted (target may not return).
 */
typedef hal_status_t (*hal_watchdog_force_reset_fn)(void* ctx);

/**
 * @brief Watchdog HAL virtual table.
 */
typedef struct hal_watchdog_if_s {
    void* ctx;
    hal_watchdog_init_fn init;
    hal_watchdog_kick_fn kick;
    hal_watchdog_force_reset_fn force_safe_reset;
} hal_watchdog_if_t;

/**
 * @brief Validates that a watchdog HAL descriptor contains all required callbacks.
 * @param iface Watchdog interface pointer to validate.
 * @return true when iface and all mandatory callbacks are non-NULL.
 */
static inline bool hal_watchdog_is_valid(const hal_watchdog_if_t* iface) {
    return (iface != NULL) && (iface->init != NULL) && (iface->kick != NULL) &&
           (iface->force_safe_reset != NULL);
}

#ifdef __cplusplus
}
#endif

#endif /* EMBEDDED_HAL_WATCHDOG_H_ */
