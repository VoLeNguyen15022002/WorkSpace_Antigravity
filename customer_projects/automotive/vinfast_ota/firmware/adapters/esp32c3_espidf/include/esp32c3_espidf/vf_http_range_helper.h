/**
 * @file vf_http_range_helper.h
 * @brief Pure-C HTTP/HTTPS Range-GET helper contract (REQ-108, ARCH-106).
 *
 * Formats bounded Range headers, joins campaign URLs safely, and rejects
 * non-206 or oversize Content-Range responses before buffering into RAM.
 */

#ifndef VINFAST_OTA_ADAPTER_VF_HTTP_RANGE_HELPER_H_
#define VINFAST_OTA_ADAPTER_VF_HTTP_RANGE_HELPER_H_

#include <stddef.h>
#include <stdint.h>

#ifndef __cplusplus
#include <stdbool.h>
#endif

#include "hal/hal_status.h"
#include "vinfast_ota_hal/vf_hal_campaign_source.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Maximum formatted HTTP Range header length (including NUL terminator). */
#define VF_HTTP_RANGE_HEADER_MAX_BYTES (64U)

/** @brief Maximum joined campaign URL length (including NUL terminator). */
#define VF_HTTP_URL_JOIN_MAX_BYTES (160U)

/** @brief Mandatory HTTP status code for partial Range responses. */
#define VF_HTTP_STATUS_PARTIAL_CONTENT (206)

/**
 * @brief Safely joins base_url and rel_path into out_url without double slashes or truncation.
 */
HAL_NODISCARD hal_status_t vf_http_build_url(const char* base_url,
                                             const char* rel_path,
                                             char* out_url,
                                             size_t out_cap);

/**
 * @brief Formats "bytes=<start>-<end>" for a bounded chunk request
 * (1..VF_CAMPAIGN_MAX_CHUNK_BYTES).
 */
HAL_NODISCARD hal_status_t vf_http_format_range_header(uint32_t offset,
                                                       size_t req_len,
                                                       char* out_hdr,
                                                       size_t out_cap);

/**
 * @brief Validates HTTP 206 status, Content-Range bounds, and exact payload length.
 */
HAL_NODISCARD hal_status_t vf_http_validate_range_response(int status_code,
                                                           uint32_t req_offset,
                                                           size_t req_len,
                                                           const char* content_range_hdr,
                                                           int64_t content_length,
                                                           size_t* out_expected_bytes);

#ifdef __cplusplus
}
#endif

#endif /* VINFAST_OTA_ADAPTER_VF_HTTP_RANGE_HELPER_H_ */
