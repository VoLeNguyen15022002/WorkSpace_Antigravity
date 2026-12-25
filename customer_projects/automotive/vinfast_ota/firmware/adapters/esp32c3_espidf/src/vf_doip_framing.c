/**
 * @file vf_doip_framing.c
 * @brief Deterministic zero-heap DoIP TCP stream framing helper (REQ-105, ARCH-104).
 */

#include "esp32c3_espidf/vf_doip_framing.h"

static uint32_t read_be32(const uint8_t* src) {
    const uint32_t b0 = (uint32_t)src[0];
    const uint32_t b1 = (uint32_t)src[1];
    const uint32_t b2 = (uint32_t)src[2];
    const uint32_t b3 = (uint32_t)src[3];
    return (b0 << 24U) | (b1 << 16U) | (b2 << 8U) | b3;
}

static hal_status_t compute_remaining_ms(const hal_clock_if_t* clock,
                                         uint64_t start_ms,
                                         uint32_t timeout_ms,
                                         uint32_t* out_rem_ms) {
    uint64_t now_ms = 0U;
    const hal_status_t clk_st = clock->now_ms(clock->ctx, &now_ms);
    if (!hal_status_is_ok(clk_st)) {
        return clk_st;
    }
    if (now_ms < start_ms) {
        return HAL_ERR_IO;
    }
    const uint64_t elapsed_ms = now_ms - start_ms;
    if (elapsed_ms >= (uint64_t)timeout_ms) {
        return HAL_ERR_TIMEOUT;
    }
    *out_rem_ms = (uint32_t)((uint64_t)timeout_ms - elapsed_ms);
    return HAL_OK;
}

hal_status_t vf_doip_stream_write_all(const vf_stream_io_t* io,
                                      const uint8_t* data,
                                      size_t len,
                                      uint32_t timeout_ms) {
    if (!vf_stream_io_is_valid(io) || (data == NULL) || (len == 0U) || (timeout_ms == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    uint64_t start_ms = 0U;
    const hal_status_t start_st = io->clock->now_ms(io->clock->ctx, &start_ms);
    if (!hal_status_is_ok(start_st)) {
        return start_st;
    }

    size_t sent = 0U;
    while (sent < len) {
        uint32_t rem_ms = 0U;
        const hal_status_t rem_st = compute_remaining_ms(io->clock, start_ms, timeout_ms, &rem_ms);
        if (!hal_status_is_ok(rem_st)) {
            return rem_st;
        }
        const size_t remain = len - sent;
        size_t written = 0U;
        const hal_status_t wr_st =
            io->write_some(io->io_ctx, &data[sent], remain, &written, rem_ms);
        if (!hal_status_is_ok(wr_st)) {
            return wr_st;
        }
        if ((written == 0U) || (written > remain)) {
            return HAL_ERR_IO;
        }
        sent += written;
    }
    return HAL_OK;
}

hal_status_t vf_doip_stream_read_exact(const vf_stream_io_t* io,
                                       uint8_t* out_buf,
                                       size_t exact_len,
                                       uint32_t timeout_ms) {
    if (!vf_stream_io_is_valid(io) || (timeout_ms == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    if (exact_len == 0U) {
        return HAL_OK;
    }
    if (out_buf == NULL) {
        return HAL_ERR_INVALID_ARG;
    }
    uint64_t start_ms = 0U;
    const hal_status_t start_st = io->clock->now_ms(io->clock->ctx, &start_ms);
    if (!hal_status_is_ok(start_st)) {
        return start_st;
    }

    size_t received = 0U;
    while (received < exact_len) {
        uint32_t rem_ms = 0U;
        const hal_status_t rem_st = compute_remaining_ms(io->clock, start_ms, timeout_ms, &rem_ms);
        if (!hal_status_is_ok(rem_st)) {
            return rem_st;
        }
        const size_t remain = exact_len - received;
        size_t got = 0U;
        const hal_status_t rd_st =
            io->read_some(io->io_ctx, &out_buf[received], remain, &got, rem_ms);
        if (!hal_status_is_ok(rd_st)) {
            return rd_st;
        }
        if ((got == 0U) || (got > remain)) {
            return HAL_ERR_IO;
        }
        received += got;
    }
    return HAL_OK;
}

hal_status_t vf_doip_stream_recv_frame(const vf_stream_io_t* io,
                                       uint8_t* out_frame,
                                       size_t frame_cap,
                                       size_t* out_frame_len,
                                       uint32_t timeout_ms) {
    if (out_frame_len == NULL) {
        return HAL_ERR_INVALID_ARG;
    }
    *out_frame_len = 0U;

    if (!vf_stream_io_is_valid(io) || (out_frame == NULL) || (frame_cap < VF_DOIP_HEADER_BYTES) ||
        (timeout_ms == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }

    uint64_t start_ms = 0U;
    const hal_status_t start_st = io->clock->now_ms(io->clock->ctx, &start_ms);
    if (!hal_status_is_ok(start_st)) {
        return start_st;
    }

    const hal_status_t hdr_st =
        vf_doip_stream_read_exact(io, out_frame, VF_DOIP_HEADER_BYTES, timeout_ms);
    if (!hal_status_is_ok(hdr_st)) {
        return hdr_st;
    }

    if ((out_frame[0] != VF_DOIP_PROTOCOL_VERSION) ||
        (out_frame[1] != VF_DOIP_PROTOCOL_VERSION_INV)) {
        return HAL_ERR_CRC;
    }

    const uint32_t payload_len = read_be32(&out_frame[4]);
    const uint32_t max_payload = (uint32_t)(VF_DOIP_MAX_PACKET_BYTES - VF_DOIP_HEADER_BYTES);
    if ((payload_len > max_payload) || ((VF_DOIP_HEADER_BYTES + (size_t)payload_len) > frame_cap)) {
        return HAL_ERR_INVALID_ARG;
    }

    if (payload_len > 0U) {
        uint32_t rem_ms = 0U;
        const hal_status_t rem_st = compute_remaining_ms(io->clock, start_ms, timeout_ms, &rem_ms);
        if (!hal_status_is_ok(rem_st)) {
            return rem_st;
        }
        const hal_status_t pay_st = vf_doip_stream_read_exact(io, &out_frame[VF_DOIP_HEADER_BYTES],
                                                              (size_t)payload_len, rem_ms);
        if (!hal_status_is_ok(pay_st)) {
            return pay_st;
        }
    }

    *out_frame_len = VF_DOIP_HEADER_BYTES + (size_t)payload_len;
    return HAL_OK;
}
