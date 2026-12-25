/**
 * @file vf_http_range_helper.c
 * @brief Pure-C HTTP/HTTPS Range-GET URL, header, and response validator (REQ-108, ARCH-106).
 */

#include "esp32c3_espidf/vf_http_range_helper.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

static bool is_ascii_digit(char ch) {
    return (ch >= '0') && (ch <= '9');
}

static bool has_whitespace(const char* text) {
    for (size_t i = 0U; text[i] != '\0'; ++i) {
        const char ch = text[i];
        if ((ch == ' ') || (ch == '\t') || (ch == '\r') || (ch == '\n')) {
            return true;
        }
    }
    return false;
}

static bool parse_u64_span(const char** cursor, uint64_t* out_val) {
    const char* p = *cursor;
    if (!is_ascii_digit(*p)) {
        return false;
    }
    uint64_t acc = 0U;
    while (is_ascii_digit(*p)) {
        const uint64_t digit = (uint64_t)(*p - '0');
        if (acc > ((UINT64_MAX - digit) / 10U)) {
            return false;
        }
        acc = (acc * 10U) + digit;
        ++p;
    }
    *cursor = p;
    *out_val = acc;
    return true;
}

hal_status_t vf_http_build_url(const char* base_url,
                               const char* rel_path,
                               char* out_url,
                               size_t out_cap) {
    if ((base_url == NULL) || (rel_path == NULL) || (out_url == NULL) || (out_cap < 16U)) {
        return HAL_ERR_INVALID_ARG;
    }
    if (has_whitespace(base_url) || has_whitespace(rel_path)) {
        return HAL_ERR_INVALID_ARG;
    }

    size_t scheme_len = 0U;
    if (strncmp(base_url, "http://", 7U) == 0) {
        scheme_len = 7U;
    } else if (strncmp(base_url, "https://", 8U) == 0) {
        scheme_len = 8U;
    } else {
        return HAL_ERR_INVALID_ARG;
    }

    size_t base_len = strlen(base_url);
    while ((base_len > scheme_len) && (base_url[base_len - 1U] == '/')) {
        --base_len;
    }
    if (base_len <= scheme_len) {
        return HAL_ERR_INVALID_ARG;
    }

    const char* rel = rel_path;
    while (*rel == '/') {
        ++rel;
    }
    const size_t rel_len = strlen(rel);
    if (rel_len == 0U) {
        return HAL_ERR_INVALID_ARG;
    }

    if ((base_len > (out_cap - 2U)) || (rel_len > (out_cap - base_len - 2U))) {
        return HAL_ERR_INVALID_ARG;
    }

    memcpy(out_url, base_url, base_len);
    out_url[base_len] = '/';
    memcpy(&out_url[base_len + 1U], rel, rel_len);
    out_url[base_len + 1U + rel_len] = '\0';
    return HAL_OK;
}

hal_status_t vf_http_format_range_header(uint32_t offset,
                                         size_t req_len,
                                         char* out_hdr,
                                         size_t out_cap) {
    if ((out_hdr == NULL) || (out_cap < 16U) || (req_len == 0U) ||
        (req_len > VF_CAMPAIGN_MAX_CHUNK_BYTES)) {
        return HAL_ERR_INVALID_ARG;
    }
    const uint64_t end64 = (uint64_t)offset + (uint64_t)(req_len - 1U);
    if (end64 > (uint64_t)UINT32_MAX) {
        return HAL_ERR_INVALID_ARG;
    }
    const uint32_t end = (uint32_t)end64;
    const int n = snprintf(out_hdr, out_cap, "bytes=%" PRIu32 "-%" PRIu32, offset, end);
    if ((n <= 0) || ((size_t)n >= out_cap)) {
        out_hdr[0] = '\0';
        return HAL_ERR_INVALID_ARG;
    }
    return HAL_OK;
}

hal_status_t vf_http_validate_range_response(int status_code,
                                             uint32_t req_offset,
                                             size_t req_len,
                                             const char* content_range_hdr,
                                             int64_t content_length,
                                             size_t* out_expected_bytes) {
    if (out_expected_bytes == NULL) {
        return HAL_ERR_INVALID_ARG;
    }
    *out_expected_bytes = 0U;

    if ((req_len == 0U) || (req_len > VF_CAMPAIGN_MAX_CHUNK_BYTES)) {
        return HAL_ERR_INVALID_ARG;
    }
    if (status_code != VF_HTTP_STATUS_PARTIAL_CONTENT) {
        return HAL_ERR_IO;
    }
    if ((content_range_hdr == NULL) || (strncmp(content_range_hdr, "bytes ", 6U) != 0)) {
        return HAL_ERR_IO;
    }

    const char* cursor = &content_range_hdr[6];
    uint64_t start = 0U;
    uint64_t end = 0U;
    uint64_t total = 0U;
    if (!parse_u64_span(&cursor, &start) || (*cursor != '-')) {
        return HAL_ERR_IO;
    }
    ++cursor;
    if (!parse_u64_span(&cursor, &end) || (*cursor != '/')) {
        return HAL_ERR_IO;
    }
    ++cursor;
    if (!parse_u64_span(&cursor, &total) || (*cursor != '\0')) {
        return HAL_ERR_IO;
    }

    if ((start != (uint64_t)req_offset) || (end < start) || (end >= total)) {
        return HAL_ERR_IO;
    }
    const uint64_t span = (end - start) + 1U;
    if ((span > (uint64_t)req_len) || (span > (uint64_t)VF_CAMPAIGN_MAX_CHUNK_BYTES)) {
        return HAL_ERR_IO;
    }
    if ((content_length >= 0) && ((uint64_t)content_length != span)) {
        return HAL_ERR_IO;
    }
    *out_expected_bytes = (size_t)span;
    return HAL_OK;
}
