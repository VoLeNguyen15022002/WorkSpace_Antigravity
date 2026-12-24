/**
 * @file hal_comm.h
 * @brief Bounded, timeout-enforced communication transport HAL contract.
 *
 * Abstracts automotive buses (CAN/CAN-FD, UDS transport) and IoT links
 * (UART, MQTT frame bridge, BLE/LoRaWAN payload queues).
 */

#ifndef EMBEDDED_HAL_COMM_H_
#define EMBEDDED_HAL_COMM_H_

#include <stddef.h>
#include <stdint.h>

#ifndef __cplusplus
#include <stdbool.h>
#endif

#include "hal/hal_status.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Maximum supported frame payload length in bytes. */
#define HAL_COMM_MAX_PAYLOAD_BYTES (64U)

/**
 * @brief Sends a bounded frame payload within timeout_ms.
 * @param ctx Adapter-owned context pointer.
 * @param channel_id Logical channel or frame identifier.
 * @param payload Source payload buffer (must be non-NULL when payload_len > 0).
 * @param payload_len Payload byte length (<= HAL_COMM_MAX_PAYLOAD_BYTES).
 * @param timeout_ms Mandatory transmit timeout in milliseconds (> 0).
 * @return HAL_OK on success or an explicit error code.
 */
typedef hal_status_t (*hal_comm_send_fn)(void* ctx,
                                                       uint32_t channel_id,
                                                       const uint8_t* payload,
                                                       size_t payload_len,
                                                       uint32_t timeout_ms);

/**
 * @brief Receives a bounded frame payload within timeout_ms.
 * @param ctx Adapter-owned context pointer.
 * @param out_channel_id Output logical channel or frame identifier.
 * @param out_buf Destination buffer (must be non-NULL).
 * @param buf_cap Destination buffer capacity in bytes.
 * @param out_len Output received payload byte length.
 * @param timeout_ms Mandatory receive timeout in milliseconds.
 * @return HAL_OK on success, HAL_ERR_TIMEOUT on expiry, or another error code.
 */
typedef hal_status_t (*hal_comm_recv_fn)(void* ctx,
                                                       uint32_t* out_channel_id,
                                                       uint8_t* out_buf,
                                                       size_t buf_cap,
                                                       size_t* out_len,
                                                       uint32_t timeout_ms);

/**
 * @brief Communication transport HAL virtual table.
 */
typedef struct hal_comm_if_s {
    void* ctx;
    hal_comm_send_fn send_frame;
    hal_comm_recv_fn recv_frame;
} hal_comm_if_t;

/**
 * @brief Validates that a comm HAL descriptor contains all required callbacks.
 * @param iface Comm interface pointer to validate.
 * @return true when iface and all mandatory callbacks are non-NULL.
 */
static inline bool hal_comm_is_valid(const hal_comm_if_t* iface) {
    return (iface != NULL) && (iface->send_frame != NULL) && (iface->recv_frame != NULL);
}

#ifdef __cplusplus
}
#endif

#endif /* EMBEDDED_HAL_COMM_H_ */
