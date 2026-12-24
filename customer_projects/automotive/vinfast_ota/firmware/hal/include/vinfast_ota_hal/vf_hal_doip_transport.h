/**
 * @file vf_hal_doip_transport.h
 * @brief Platform-agnostic C11/C17 HAL contract for DoIP UDP/TCP/TLS transport.
 *
 * Zero lwIP, POSIX, or ESP-IDF dependencies. Every I/O callback enforces a
 * bounded timeout_ms and returns an explicit hal_status_t.
 */

#ifndef VINFAST_OTA_HAL_VF_HAL_DOIP_TRANSPORT_H_
#define VINFAST_OTA_HAL_VF_HAL_DOIP_TRANSPORT_H_

#include <stddef.h>
#include <stdint.h>

#ifndef __cplusplus
#include <stdbool.h>
#endif

#include "hal/hal_status.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Maximum bounded DoIP packet size supported on ESP32-C3 PoC. */
#define VF_DOIP_MAX_PACKET_BYTES (1280U)

/** @brief Maximum IPv4/IPv6 raw address byte length. */
#define VF_DOIP_ADDR_LEN_MAX (16U)

/**
 * @brief Network endpoint container supporting IPv4 (ip_len=4) or IPv6 (16).
 */
typedef struct vf_doip_endpoint_s {
    uint8_t ip_bytes[VF_DOIP_ADDR_LEN_MAX];
    uint8_t ip_len;
    uint8_t reserved;
    uint16_t port;
} vf_doip_endpoint_t;

typedef hal_status_t (*vf_doip_udp_send_fn)(void* ctx,
                                            const vf_doip_endpoint_t* dest,
                                            const uint8_t* data,
                                            size_t len,
                                            uint32_t timeout_ms);

typedef hal_status_t (*vf_doip_udp_recv_fn)(void* ctx,
                                            vf_doip_endpoint_t* out_src,
                                            uint8_t* out_buf,
                                            size_t buf_cap,
                                            size_t* out_len,
                                            uint32_t timeout_ms);

typedef hal_status_t (*vf_doip_tcp_connect_fn)(void* ctx,
                                               const vf_doip_endpoint_t* dest,
                                               bool use_tls,
                                               uint32_t timeout_ms);

typedef hal_status_t (*vf_doip_tcp_accept_fn)(void* ctx,
                                              vf_doip_endpoint_t* out_peer,
                                              uint32_t timeout_ms);

typedef hal_status_t (*vf_doip_tcp_send_fn)(void* ctx,
                                            const uint8_t* data,
                                            size_t len,
                                            uint32_t timeout_ms);

typedef hal_status_t (*vf_doip_tcp_recv_fn)(
    void* ctx, uint8_t* out_buf, size_t buf_cap, size_t* out_len, uint32_t timeout_ms);

typedef void (*vf_doip_tcp_close_fn)(void* ctx);

typedef bool (*vf_doip_is_tls_active_fn)(void* ctx);

/**
 * @brief DoIP UDP/TCP/TLS transport HAL virtual table.
 */
typedef struct vf_hal_doip_transport_if_s {
    void* ctx;
    vf_doip_udp_send_fn udp_send;
    vf_doip_udp_recv_fn udp_recv;
    vf_doip_tcp_connect_fn tcp_connect;
    vf_doip_tcp_accept_fn tcp_accept;
    vf_doip_tcp_send_fn tcp_send;
    vf_doip_tcp_recv_fn tcp_recv;
    vf_doip_tcp_close_fn tcp_close;
    vf_doip_is_tls_active_fn is_tls_active;
} vf_hal_doip_transport_if_t;

/**
 * @brief Validates an endpoint IP length (IPv4=4 or IPv6=16) and non-zero port.
 */
static inline bool vf_hal_doip_endpoint_is_valid(const vf_doip_endpoint_t* ep) {
    if (ep == NULL) {
        return false;
    }
    const bool ip_ok = (ep->ip_len == 4U) || (ep->ip_len == 16U);
    return ip_ok && (ep->port > 0U);
}

/**
 * @brief Validates callbacks required for a DoIP client node (OtaMaster).
 */
static inline bool vf_hal_doip_is_valid_client(const vf_hal_doip_transport_if_t* iface) {
    return (iface != NULL) && (iface->udp_send != NULL) && (iface->udp_recv != NULL) &&
           (iface->tcp_connect != NULL) && (iface->tcp_send != NULL) && (iface->tcp_recv != NULL) &&
           (iface->tcp_close != NULL) && (iface->is_tls_active != NULL);
}

/**
 * @brief Validates callbacks required for a DoIP server node (EcuOtaAgent).
 */
static inline bool vf_hal_doip_is_valid_server(const vf_hal_doip_transport_if_t* iface) {
    return (iface != NULL) && (iface->udp_send != NULL) && (iface->udp_recv != NULL) &&
           (iface->tcp_accept != NULL) && (iface->tcp_send != NULL) && (iface->tcp_recv != NULL) &&
           (iface->tcp_close != NULL) && (iface->is_tls_active != NULL);
}

#ifdef __cplusplus
}
#endif

#endif /* VINFAST_OTA_HAL_VF_HAL_DOIP_TRANSPORT_H_ */
