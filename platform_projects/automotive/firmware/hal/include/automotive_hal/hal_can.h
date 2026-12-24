/**
 * @file hal_can.h
 * @brief Platform-agnostic C11/C17 ABI contract for CAN / CAN-FD buses.
 *
 * Zero vendor SDK or register dependencies. All transmit/receive operations
 * enforce explicit timeouts and bounded frame payload lengths.
 */

#ifndef AUTOMOTIVE_HAL_CAN_H_
#define AUTOMOTIVE_HAL_CAN_H_

#include <stddef.h>
#include <stdint.h>

#ifndef __cplusplus
#include <stdbool.h>
#endif

#include "hal/hal_status.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Maximum data length in bytes for classic CAN frames. */
#define HAL_CAN_CLASSIC_MAX_DATA_BYTES (8U)

/** @brief Maximum data length in bytes for CAN-FD frames. */
#define HAL_CAN_MAX_DATA_BYTES (64U)

/** @brief Frame flag indicating a 29-bit extended identifier. */
#define HAL_CAN_FLAG_EXTENDED_ID (1U << 0U)

/** @brief Frame flag indicating CAN-FD format. */
#define HAL_CAN_FLAG_FD_FRAME (1U << 1U)

/** @brief Frame flag indicating CAN-FD Bit Rate Switch (BRS). */
#define HAL_CAN_FLAG_BRS (1U << 2U)

/** @brief Maximum valid 11-bit standard CAN identifier. */
#define HAL_CAN_STD_ID_MAX (0x7FFU)

/** @brief Maximum valid 29-bit extended CAN identifier. */
#define HAL_CAN_EXT_ID_MAX (0x1FFFFFFFU)

/**
 * @brief Bounded CAN / CAN-FD frame container.
 */
typedef struct hal_can_frame_s {
    uint32_t id;
    uint8_t dlc_bytes;
    uint8_t flags;
    uint16_t reserved;
    uint8_t data[HAL_CAN_MAX_DATA_BYTES];
} hal_can_frame_t;

/**
 * @brief Transmits a validated CAN/CAN-FD frame within timeout_ms.
 * @param ctx Adapter-owned context pointer.
 * @param frame Non-NULL pointer to frame to transmit.
 * @param timeout_ms Mandatory transmit timeout in milliseconds (> 0).
 * @return HAL_OK on success or an explicit error code.
 */
typedef hal_status_t (*hal_can_send_fn)(void* ctx,
                                        const hal_can_frame_t* frame,
                                        uint32_t timeout_ms);

/**
 * @brief Receives a CAN/CAN-FD frame within timeout_ms.
 * @param ctx Adapter-owned context pointer.
 * @param out_frame Non-NULL output buffer receiving frame.
 * @param timeout_ms Mandatory receive timeout in milliseconds.
 * @return HAL_OK on success, HAL_ERR_TIMEOUT on expiry, or another error code.
 */
typedef hal_status_t (*hal_can_recv_fn)(void* ctx, hal_can_frame_t* out_frame, uint32_t timeout_ms);

/**
 * @brief CAN / CAN-FD HAL virtual table.
 */
typedef struct hal_can_if_s {
    void* ctx;
    hal_can_send_fn send;
    hal_can_recv_fn recv;
} hal_can_if_t;

/**
 * @brief Validates that a CAN HAL descriptor contains required callbacks.
 * @param iface Interface descriptor pointer to check.
 * @return true when iface and all mandatory callbacks are non-NULL.
 */
static inline bool hal_can_is_valid(const hal_can_if_t* iface) {
    return (iface != NULL) && (iface->send != NULL) && (iface->recv != NULL);
}

/**
 * @brief Validates CAN identifier range, FD flags, and payload byte length.
 * @param frame Frame pointer to validate.
 * @return true when frame metadata satisfies classic CAN or CAN-FD bounds.
 */
static inline bool hal_can_frame_is_valid(const hal_can_frame_t* frame) {
    if (frame == NULL) {
        return false;
    }
    const bool is_ext = (frame->flags & HAL_CAN_FLAG_EXTENDED_ID) != 0U;
    const bool is_fd = (frame->flags & HAL_CAN_FLAG_FD_FRAME) != 0U;
    const bool is_brs = (frame->flags & HAL_CAN_FLAG_BRS) != 0U;
    const uint32_t max_id = is_ext ? HAL_CAN_EXT_ID_MAX : HAL_CAN_STD_ID_MAX;
    const uint8_t max_len =
        is_fd ? (uint8_t)HAL_CAN_MAX_DATA_BYTES : (uint8_t)HAL_CAN_CLASSIC_MAX_DATA_BYTES;
    if (is_brs && !is_fd) {
        return false;
    }
    return (frame->id <= max_id) && (frame->dlc_bytes <= max_len);
}

#ifdef __cplusplus
}
#endif

#endif /* AUTOMOTIVE_HAL_CAN_H_ */
