/**
 * @file vf_doip_framing.h
 * @brief Pure-C DoIP TCP stream framing and bounded I/O contract (REQ-105, ARCH-104).
 *
 * Handles TCP fragmentation, coalesced multi-frame boundaries (e.g., 0x8002 ACK
 * + 0x8001 DiagMsg), oversize headers, and monotonic deadline enforcement.
 * Zero lwIP, POSIX, or ESP-IDF includes.
 */

#ifndef VINFAST_OTA_ADAPTER_VF_DOIP_FRAMING_H_
#define VINFAST_OTA_ADAPTER_VF_DOIP_FRAMING_H_

#include <stddef.h>
#include <stdint.h>

#ifndef __cplusplus
#include <stdbool.h>
#endif

#include "hal/hal_clock.h"
#include "hal/hal_status.h"
#include "vinfast_ota_hal/vf_hal_doip_transport.h"
#include "vinfast_ota_hal/vf_uds_config.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Reads up to max_len bytes from a stream within timeout_ms.
 * @param io_ctx Adapter-owned stream context.
 * @param out_buf Non-NULL output buffer.
 * @param max_len Maximum bytes requested (> 0).
 * @param out_read Non-NULL count of bytes actually read (0 on timeout).
 * @param timeout_ms Remaining timeout budget in milliseconds.
 * @return HAL_OK, HAL_ERR_TIMEOUT, or HAL_ERR_IO on EOF/error.
 */
typedef hal_status_t (*vf_stream_read_some_fn)(
    void* io_ctx, uint8_t* out_buf, size_t max_len, size_t* out_read, uint32_t timeout_ms);

/**
 * @brief Writes up to len bytes to a stream within timeout_ms.
 * @param io_ctx Adapter-owned stream context.
 * @param data Non-NULL source buffer.
 * @param len Byte count requested (> 0).
 * @param out_written Non-NULL count of bytes actually written.
 * @param timeout_ms Remaining timeout budget in milliseconds.
 * @return HAL_OK, HAL_ERR_TIMEOUT, or HAL_ERR_IO on closed/error socket.
 */
typedef hal_status_t (*vf_stream_write_some_fn)(
    void* io_ctx, const uint8_t* data, size_t len, size_t* out_written, uint32_t timeout_ms);

/**
 * @brief Non-owning stream I/O descriptor paired with a monotonic clock.
 */
typedef struct vf_stream_io_s {
    void* io_ctx;
    const hal_clock_if_t* clock;
    vf_stream_read_some_fn read_some;
    vf_stream_write_some_fn write_some;
} vf_stream_io_t;

/**
 * @brief Validates that a stream I/O descriptor has clock and read/write callbacks.
 */
static inline bool vf_stream_io_is_valid(const vf_stream_io_t* io) {
    return (io != NULL) && hal_clock_is_valid(io->clock) && (io->read_some != NULL) &&
           (io->write_some != NULL);
}

/**
 * @brief Writes all len bytes across partial sends until complete or deadline expires.
 */
HAL_NODISCARD hal_status_t vf_doip_stream_write_all(const vf_stream_io_t* io,
                                                    const uint8_t* data,
                                                    size_t len,
                                                    uint32_t timeout_ms);

/**
 * @brief Reads exactly exact_len bytes across partial receives until complete or deadline expires.
 */
HAL_NODISCARD hal_status_t vf_doip_stream_read_exact(const vf_stream_io_t* io,
                                                     uint8_t* out_buf,
                                                     size_t exact_len,
                                                     uint32_t timeout_ms);

/**
 * @brief Reads exactly one framed ISO 13400-2:2019 DoIP message without over-reading
 *        subsequent coalesced frames in the TCP stream.
 */
HAL_NODISCARD hal_status_t vf_doip_stream_recv_frame(const vf_stream_io_t* io,
                                                     uint8_t* out_frame,
                                                     size_t frame_cap,
                                                     size_t* out_frame_len,
                                                     uint32_t timeout_ms);

#ifdef __cplusplus
}
#endif

#endif /* VINFAST_OTA_ADAPTER_VF_DOIP_FRAMING_H_ */
