/**
 * @file hal_clock.h
 * @brief Monotonic millisecond clock HAL interface contract.
 */

#ifndef EMBEDDED_HAL_CLOCK_H_
#define EMBEDDED_HAL_CLOCK_H_

#include <stddef.h>
#include <stdint.h>

#ifndef __cplusplus
#include <stdbool.h>
#endif

#include "hal/hal_status.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Reads a strictly monotonic millisecond timestamp.
 * @param ctx Adapter-owned context pointer (may be NULL if stateless).
 * @param out_now_ms Non-NULL output pointer receiving elapsed ms.
 * @return HAL_OK on success or an explicit error code.
 */
typedef hal_status_t (*hal_clock_now_ms_fn)(void* ctx, uint64_t* out_now_ms);

/**
 * @brief Monotonic clock HAL virtual table.
 */
typedef struct hal_clock_if_s {
    void* ctx;
    hal_clock_now_ms_fn now_ms;
} hal_clock_if_t;

/**
 * @brief Validates that a clock HAL descriptor contains required callbacks.
 * @param iface Clock interface pointer to validate.
 * @return true when iface and all mandatory callbacks are non-NULL.
 */
static inline bool hal_clock_is_valid(const hal_clock_if_t* iface) {
    return (iface != NULL) && (iface->now_ms != NULL);
}

#ifdef __cplusplus
}
#endif

#endif /* EMBEDDED_HAL_CLOCK_H_ */
