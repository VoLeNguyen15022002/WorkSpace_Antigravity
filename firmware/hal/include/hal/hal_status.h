/**
 * @file hal_status.h
 * @brief Platform-agnostic HAL status codes and compiler result-check macros.
 *
 * Compatible with strict C11/C17 and C++17/20 compilers with zero vendor SDK
 * dependencies.
 */

#ifndef EMBEDDED_HAL_STATUS_H_
#define EMBEDDED_HAL_STATUS_H_

#include <stdint.h>

#ifndef __cplusplus
#include <stdbool.h>
#endif

#if defined(__cplusplus) && (__cplusplus >= 201703L)
#define HAL_NODISCARD [[nodiscard]]
#define HAL_NODISCARD_TYPE [[nodiscard]]
#elif defined(__GNUC__) || defined(__clang__)
#define HAL_NODISCARD __attribute__((warn_unused_result))
#define HAL_NODISCARD_TYPE
#else
#define HAL_NODISCARD
#define HAL_NODISCARD_TYPE
#endif

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Canonical return codes for all HAL contracts and core APIs.
 */
typedef enum HAL_NODISCARD_TYPE hal_status_e {
    HAL_OK = 0,
    HAL_ERR_INVALID_ARG = -1,
    HAL_ERR_TIMEOUT = -2,
    HAL_ERR_BUSY = -3,
    HAL_ERR_IO = -4,
    HAL_ERR_CRC = -5,
    HAL_ERR_AUTH = -6,
    HAL_ERR_ROLLBACK = -7,
    HAL_ERR_NOT_READY = -8,
    HAL_ERR_UNSUPPORTED = -9
} hal_status_t;

#ifdef __cplusplus
static_assert(sizeof(hal_status_t) <= 4U, "hal_status_t must fit in 32 bits");
#else
_Static_assert(sizeof(hal_status_t) <= 4U, "hal_status_t must fit in 32 bits");
#endif

/**
 * @brief Convenience check for success status.
 * @param status Status code to evaluate.
 * @return true when status equals HAL_OK.
 */
static inline bool hal_status_is_ok(hal_status_t status) {
    return (status == HAL_OK);
}

#ifdef __cplusplus
}
#endif

#endif /* EMBEDDED_HAL_STATUS_H_ */
