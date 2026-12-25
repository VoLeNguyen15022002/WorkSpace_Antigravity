/**
 * @file vf_esp32c3_doip.c
 * @brief ESP-IDF v5.4.5 lwIP UDP/TCP + ESP-TLS mTLS DoIP transport adapter (REQ-105, REQ-106).
 *
 * Zero dynamic allocation inside the framing path; PEM certificates/keys are loaded
 * strictly from NVS namespace "vf_sec" (zero secrets in git). Reuses pure-C
 * vf_doip_stream_write_all() and vf_doip_stream_recv_frame() for TCP fragmentation
 * and coalesced frame handling.
 */

#ifdef ESP_PLATFORM

#include <errno.h>
#include <fcntl.h>
#include <string.h>

#include "esp32c3_espidf/vf_doip_framing.h"
#include "esp32c3_espidf/vf_esp32c3_config.h"
#include "esp_tls.h"
#include "lwip/inet.h"
#include "lwip/sockets.h"
#include "mbedtls/platform_util.h"
#include "vf_esp32c3_internal.h"
#include "vf_esp32c3_nvs_prov.h"
#include "vinfast_ota_hal/vf_hal_doip_transport.h"

typedef struct vf_doip_ctx_s {
    vf_esp32c3_node_role_t role;
    bool require_tls;
    bool initialized;
    bool tls_active;
    uint16_t udp_port;
    uint16_t tcp_port;
    int udp_fd;
    int listen_fd;
    int tcp_fd;
    esp_tls_t* tls;
    const hal_clock_if_t* clock;
} vf_doip_ctx_t;

static vf_doip_ctx_t s_doip_ctx = {
    .role = VF_ESP32C3_ROLE_AGENT,
    .require_tls = true,
    .initialized = false,
    .tls_active = false,
    .udp_port = VF_DOIP_UDP_DISCOVERY_PORT,
    .tcp_port = VF_DOIP_TCP_PORT_TLS,
    .udp_fd = -1,
    .listen_fd = -1,
    .tcp_fd = -1,
    .tls = NULL,
    .clock = NULL,
};

static uint8_t s_ca_pem[VF_PROV_PEM_MAX_BYTES];
static uint8_t s_cert_pem[VF_PROV_PEM_MAX_BYTES];
static uint8_t s_key_pem[VF_PROV_PEM_MAX_BYTES];

static void zeroize_tls_buffers(void) {
    mbedtls_platform_zeroize(s_ca_pem, sizeof(s_ca_pem));
    mbedtls_platform_zeroize(s_cert_pem, sizeof(s_cert_pem));
    mbedtls_platform_zeroize(s_key_pem, sizeof(s_key_pem));
}

static hal_status_t load_tls_pems_from_nvs(size_t* out_ca_len,
                                           size_t* out_cert_len,
                                           size_t* out_key_len) {
    size_t ca_len = 0U;
    size_t cert_len = 0U;
    size_t key_len = 0U;
    zeroize_tls_buffers();

    hal_status_t st = vf_nvs_prov_get_blob(VF_ESP32C3_NVS_NS_SEC, "ca_cert_pem", s_ca_pem,
                                           sizeof(s_ca_pem) - 1U, &ca_len);
    if (!hal_status_is_ok(st) || (ca_len == 0U)) {
        zeroize_tls_buffers();
        return HAL_ERR_NOT_READY;
    }
    st = vf_nvs_prov_get_blob(VF_ESP32C3_NVS_NS_SEC, "dev_cert_pem", s_cert_pem,
                              sizeof(s_cert_pem) - 1U, &cert_len);
    if (!hal_status_is_ok(st) || (cert_len == 0U)) {
        zeroize_tls_buffers();
        return HAL_ERR_NOT_READY;
    }
    st = vf_nvs_prov_get_blob(VF_ESP32C3_NVS_NS_SEC, "dev_key_pem", s_key_pem,
                              sizeof(s_key_pem) - 1U, &key_len);
    if (!hal_status_is_ok(st) || (key_len == 0U)) {
        zeroize_tls_buffers();
        return HAL_ERR_NOT_READY;
    }
    s_ca_pem[ca_len] = '\0';
    s_cert_pem[cert_len] = '\0';
    s_key_pem[key_len] = '\0';
    *out_ca_len = ca_len + 1U;
    *out_cert_len = cert_len + 1U;
    *out_key_len = key_len + 1U;
    return HAL_OK;
}

static void close_active_stream(vf_doip_ctx_t* dctx) {
    if (dctx->tls != NULL) {
        if (dctx->role == VF_ESP32C3_ROLE_AGENT) {
            /* esp_mbedtls_server_session_delete() does not close sockfd; tcp_fd closed below. */
            esp_tls_server_session_delete(dctx->tls);
        } else {
            /* esp_tls_conn_destroy() closes tls->sockfd (tcp_fd remains -1 on client TLS). */
            (void)esp_tls_conn_destroy(dctx->tls);
        }
        dctx->tls = NULL;
    }
    if (dctx->tcp_fd >= 0) {
        close(dctx->tcp_fd);
        dctx->tcp_fd = -1;
    }
    dctx->tls_active = false;
    zeroize_tls_buffers();
}

static void close_fd_if_open(int* fd) {
    if (*fd >= 0) {
        close(*fd);
        *fd = -1;
    }
}

static hal_status_t wait_fd_ready(int fd, bool for_write, uint32_t timeout_ms) {
    if (fd < 0) {
        return HAL_ERR_NOT_READY;
    }
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(fd, &fds);
    struct timeval tv = {
        .tv_sec = (time_t)(timeout_ms / 1000U),
        .tv_usec = (suseconds_t)((timeout_ms % 1000U) * 1000U),
    };
    const int rc = select(fd + 1, for_write ? NULL : &fds, for_write ? &fds : NULL, NULL, &tv);
    if (rc == 0) {
        return HAL_ERR_TIMEOUT;
    }
    if (rc < 0) {
        return HAL_ERR_IO;
    }
    return HAL_OK;
}

static hal_status_t set_sock_timeouts(int fd, uint32_t timeout_ms) {
    struct timeval tv = {
        .tv_sec = (time_t)(timeout_ms / 1000U),
        .tv_usec = (suseconds_t)((timeout_ms % 1000U) * 1000U),
    };
    if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) != 0) {
        return HAL_ERR_IO;
    }
    if (setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv)) != 0) {
        return HAL_ERR_IO;
    }
    return HAL_OK;
}

static hal_status_t set_fd_nonblock(int fd, bool nonblock) {
    const int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0) {
        return HAL_ERR_IO;
    }
    const int next = nonblock ? (flags | O_NONBLOCK) : (flags & ~O_NONBLOCK);
    return (fcntl(fd, F_SETFL, next) == 0) ? HAL_OK : HAL_ERR_IO;
}

static bool ep_to_sockaddr(const vf_doip_endpoint_t* ep, struct sockaddr_in* out_addr) {
    if ((ep == NULL) || (out_addr == NULL) || (ep->ip_len != 4U) || (ep->port == 0U)) {
        return false;
    }
    memset(out_addr, 0, sizeof(*out_addr));
    out_addr->sin_family = AF_INET;
    out_addr->sin_port = htons(ep->port);
    memcpy(&out_addr->sin_addr.s_addr, ep->ip_bytes, 4U);
    return true;
}

static void sockaddr_to_ep(const struct sockaddr_in* addr, vf_doip_endpoint_t* out_ep) {
    memset(out_ep, 0, sizeof(*out_ep));
    out_ep->ip_len = 4U;
    out_ep->port = ntohs(addr->sin_port);
    memcpy(out_ep->ip_bytes, &addr->sin_addr.s_addr, 4U);
}

static hal_status_t stream_read_some(
    void* io_ctx, uint8_t* out_buf, size_t max_len, size_t* out_read, uint32_t timeout_ms) {
    vf_doip_ctx_t* dctx = (vf_doip_ctx_t*)io_ctx;
    *out_read = 0U;
    if ((dctx == NULL) || (out_buf == NULL) || (max_len == 0U) || (timeout_ms == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    if (dctx->tls != NULL) {
        int sockfd = -1;
        if (esp_tls_get_conn_sockfd(dctx->tls, &sockfd) != ESP_OK) {
            return HAL_ERR_IO;
        }
        if (esp_tls_get_bytes_avail(dctx->tls) <= 0) {
            const hal_status_t w = wait_fd_ready(sockfd, false, timeout_ms);
            if (!hal_status_is_ok(w)) {
                return w;
            }
        }
        const ssize_t n = esp_tls_conn_read(dctx->tls, out_buf, max_len);
        if (n > 0) {
            *out_read = (size_t)n;
            return HAL_OK;
        }
        if ((n == ESP_TLS_ERR_SSL_WANT_READ) || (n == ESP_TLS_ERR_SSL_WANT_WRITE)) {
            return HAL_ERR_TIMEOUT;
        }
        return HAL_ERR_IO;
    }
    if (dctx->tcp_fd < 0) {
        return HAL_ERR_NOT_READY;
    }
    const hal_status_t w = wait_fd_ready(dctx->tcp_fd, false, timeout_ms);
    if (!hal_status_is_ok(w)) {
        return w;
    }
    const ssize_t n = recv(dctx->tcp_fd, out_buf, max_len, 0);
    if (n > 0) {
        *out_read = (size_t)n;
        return HAL_OK;
    }
    if ((n < 0) && ((errno == EAGAIN) || (errno == EWOULDBLOCK))) {
        return HAL_ERR_TIMEOUT;
    }
    return HAL_ERR_IO;
}

static hal_status_t stream_write_some(
    void* io_ctx, const uint8_t* data, size_t len, size_t* out_written, uint32_t timeout_ms) {
    vf_doip_ctx_t* dctx = (vf_doip_ctx_t*)io_ctx;
    *out_written = 0U;
    if ((dctx == NULL) || (data == NULL) || (len == 0U) || (timeout_ms == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    if (dctx->tls != NULL) {
        int sockfd = -1;
        if (esp_tls_get_conn_sockfd(dctx->tls, &sockfd) != ESP_OK) {
            return HAL_ERR_IO;
        }
        const hal_status_t w = wait_fd_ready(sockfd, true, timeout_ms);
        if (!hal_status_is_ok(w)) {
            return w;
        }
        const ssize_t n = esp_tls_conn_write(dctx->tls, data, len);
        if (n > 0) {
            *out_written = (size_t)n;
            return HAL_OK;
        }
        if ((n == ESP_TLS_ERR_SSL_WANT_READ) || (n == ESP_TLS_ERR_SSL_WANT_WRITE)) {
            return HAL_ERR_TIMEOUT;
        }
        return HAL_ERR_IO;
    }
    if (dctx->tcp_fd < 0) {
        return HAL_ERR_NOT_READY;
    }
    const hal_status_t w = wait_fd_ready(dctx->tcp_fd, true, timeout_ms);
    if (!hal_status_is_ok(w)) {
        return w;
    }
    const ssize_t n = send(dctx->tcp_fd, data, len, 0);
    if (n > 0) {
        *out_written = (size_t)n;
        return HAL_OK;
    }
    if ((n < 0) && ((errno == EAGAIN) || (errno == EWOULDBLOCK))) {
        return HAL_ERR_TIMEOUT;
    }
    return HAL_ERR_IO;
}

static hal_status_t doip_udp_send(void* ctx,
                                  const vf_doip_endpoint_t* dest,
                                  const uint8_t* data,
                                  size_t len,
                                  uint32_t timeout_ms) {
    vf_doip_ctx_t* dctx = (vf_doip_ctx_t*)ctx;
    if ((dctx == NULL) || !dctx->initialized || (dctx->udp_fd < 0) || (dest == NULL) ||
        (data == NULL) || (len == 0U) || (len > VF_DOIP_MAX_PACKET_BYTES) || (timeout_ms == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    struct sockaddr_in addr;
    if (!ep_to_sockaddr(dest, &addr)) {
        return HAL_ERR_INVALID_ARG;
    }
    if ((dctx->role == VF_ESP32C3_ROLE_MASTER) && (dest->port == dctx->tcp_port)) {
        /* Route DoIP UDP discovery to udp_port (13400) even when TLS tcp_port is 3496. */
        addr.sin_port = htons(dctx->udp_port);
    }
    (void)set_sock_timeouts(dctx->udp_fd, timeout_ms);
    const ssize_t n =
        sendto(dctx->udp_fd, data, len, 0, (const struct sockaddr*)&addr, sizeof(addr));
    return (n == (ssize_t)len) ? HAL_OK : HAL_ERR_IO;
}

static hal_status_t doip_udp_recv(void* ctx,
                                  vf_doip_endpoint_t* out_src,
                                  uint8_t* out_buf,
                                  size_t buf_cap,
                                  size_t* out_len,
                                  uint32_t timeout_ms) {
    vf_doip_ctx_t* dctx = (vf_doip_ctx_t*)ctx;
    if ((dctx == NULL) || !dctx->initialized || (dctx->udp_fd < 0) || (out_src == NULL) ||
        (out_buf == NULL) || (buf_cap == 0U) || (out_len == NULL) || (timeout_ms == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    *out_len = 0U;
    const hal_status_t w = wait_fd_ready(dctx->udp_fd, false, timeout_ms);
    if (!hal_status_is_ok(w)) {
        return w;
    }
    struct sockaddr_in src;
    socklen_t src_len = (socklen_t)sizeof(src);
    const ssize_t n = recvfrom(dctx->udp_fd, out_buf, buf_cap, 0, (struct sockaddr*)&src, &src_len);
    if (n <= 0) {
        return ((errno == EAGAIN) || (errno == EWOULDBLOCK)) ? HAL_ERR_TIMEOUT : HAL_ERR_IO;
    }
    sockaddr_to_ep(&src, out_src);
    *out_len = (size_t)n;
    return HAL_OK;
}

static hal_status_t doip_tcp_connect(void* ctx,
                                     const vf_doip_endpoint_t* dest,
                                     bool use_tls,
                                     uint32_t timeout_ms) {
    vf_doip_ctx_t* dctx = (vf_doip_ctx_t*)ctx;
    if ((dctx == NULL) || !dctx->initialized || (dest == NULL) || (timeout_ms == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    if (dctx->require_tls && !use_tls) {
        return HAL_ERR_AUTH;
    }
    close_active_stream(dctx);

    struct sockaddr_in addr;
    if (!ep_to_sockaddr(dest, &addr)) {
        return HAL_ERR_INVALID_ARG;
    }

    if (use_tls) {
        size_t ca_len = 0U;
        size_t cert_len = 0U;
        size_t key_len = 0U;
        const hal_status_t pem_st = load_tls_pems_from_nvs(&ca_len, &cert_len, &key_len);
        if (!hal_status_is_ok(pem_st)) {
            return pem_st;
        }
        char ip_str[INET_ADDRSTRLEN];
        if (inet_ntop(AF_INET, &addr.sin_addr, ip_str, sizeof(ip_str)) == NULL) {
            zeroize_tls_buffers();
            return HAL_ERR_INVALID_ARG;
        }
        esp_tls_cfg_t cfg = {0};
        cfg.cacert_buf = s_ca_pem;
        cfg.cacert_bytes = ca_len;
        cfg.clientcert_buf = s_cert_pem;
        cfg.clientcert_bytes = cert_len;
        cfg.clientkey_buf = s_key_pem;
        cfg.clientkey_bytes = key_len;
        cfg.timeout_ms = (int)timeout_ms;
        cfg.skip_common_name = true; /* Bench/Wokwi IP endpoints verified via private CA. */

        esp_tls_t* tls = esp_tls_init();
        if (tls == NULL) {
            zeroize_tls_buffers();
            return HAL_ERR_IO;
        }
        const int rc =
            esp_tls_conn_new_sync(ip_str, (int)strlen(ip_str), (int)dest->port, &cfg, tls);
        zeroize_tls_buffers();
        if (rc != 1) {
            (void)esp_tls_conn_destroy(tls);
            return HAL_ERR_IO;
        }
        dctx->tls = tls;
        dctx->tls_active = true;
        return HAL_OK;
    }

    int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd < 0) {
        return HAL_ERR_IO;
    }
    (void)set_fd_nonblock(fd, true);
    int rc = connect(fd, (const struct sockaddr*)&addr, sizeof(addr));
    if (rc != 0) {
        if (errno != EINPROGRESS) {
            close(fd);
            return HAL_ERR_IO;
        }
        const hal_status_t w = wait_fd_ready(fd, true, timeout_ms);
        if (!hal_status_is_ok(w)) {
            close(fd);
            return w;
        }
        int so_err = 0;
        socklen_t so_len = (socklen_t)sizeof(so_err);
        if ((getsockopt(fd, SOL_SOCKET, SO_ERROR, &so_err, &so_len) != 0) || (so_err != 0)) {
            close(fd);
            return HAL_ERR_IO;
        }
    }
    (void)set_sock_timeouts(fd, timeout_ms);
    dctx->tcp_fd = fd;
    dctx->tls_active = false;
    return HAL_OK;
}

static hal_status_t doip_tcp_accept(void* ctx, vf_doip_endpoint_t* out_peer, uint32_t timeout_ms) {
    vf_doip_ctx_t* dctx = (vf_doip_ctx_t*)ctx;
    if ((dctx == NULL) || !dctx->initialized || (dctx->listen_fd < 0) || (out_peer == NULL) ||
        (timeout_ms == 0U)) {
        return HAL_ERR_INVALID_ARG;
    }
    const hal_status_t w = wait_fd_ready(dctx->listen_fd, false, timeout_ms);
    if (!hal_status_is_ok(w)) {
        return w;
    }
    struct sockaddr_in peer;
    socklen_t peer_len = (socklen_t)sizeof(peer);
    int client_fd = accept(dctx->listen_fd, (struct sockaddr*)&peer, &peer_len);
    if (client_fd < 0) {
        return HAL_ERR_IO;
    }
    close_active_stream(dctx);
    (void)set_sock_timeouts(client_fd, timeout_ms);
    sockaddr_to_ep(&peer, out_peer);

    if (dctx->require_tls) {
        size_t ca_len = 0U;
        size_t cert_len = 0U;
        size_t key_len = 0U;
        const hal_status_t pem_st = load_tls_pems_from_nvs(&ca_len, &cert_len, &key_len);
        if (!hal_status_is_ok(pem_st)) {
            close(client_fd);
            return pem_st;
        }
        esp_tls_cfg_server_t srv_cfg = {0};
        srv_cfg.cacert_buf = s_ca_pem;
        srv_cfg.cacert_bytes = ca_len;
        srv_cfg.servercert_buf = s_cert_pem;
        srv_cfg.servercert_bytes = cert_len;
        srv_cfg.serverkey_buf = s_key_pem;
        srv_cfg.serverkey_bytes = key_len;
        esp_tls_t* tls = esp_tls_init();
        if (tls == NULL) {
            zeroize_tls_buffers();
            close(client_fd);
            return HAL_ERR_IO;
        }
        const int rc = esp_tls_server_session_create(&srv_cfg, client_fd, tls);
        zeroize_tls_buffers();
        if (rc != 0) {
            esp_tls_server_session_delete(tls);
            close(client_fd);
            return HAL_ERR_AUTH;
        }
        dctx->tls = tls;
        dctx->tcp_fd = client_fd;
        dctx->tls_active = true;
        return HAL_OK;
    }

    dctx->tcp_fd = client_fd;
    dctx->tls_active = false;
    return HAL_OK;
}

static hal_status_t doip_tcp_send(void* ctx, const uint8_t* data, size_t len, uint32_t timeout_ms) {
    vf_doip_ctx_t* dctx = (vf_doip_ctx_t*)ctx;
    if ((dctx == NULL) || !dctx->initialized) {
        return HAL_ERR_NOT_READY;
    }
    const vf_stream_io_t io = {
        .io_ctx = dctx,
        .clock = dctx->clock,
        .read_some = stream_read_some,
        .write_some = stream_write_some,
    };
    return vf_doip_stream_write_all(&io, data, len, timeout_ms);
}

static hal_status_t doip_tcp_recv(
    void* ctx, uint8_t* out_buf, size_t buf_cap, size_t* out_len, uint32_t timeout_ms) {
    vf_doip_ctx_t* dctx = (vf_doip_ctx_t*)ctx;
    if ((dctx == NULL) || !dctx->initialized) {
        return HAL_ERR_NOT_READY;
    }
    const vf_stream_io_t io = {
        .io_ctx = dctx,
        .clock = dctx->clock,
        .read_some = stream_read_some,
        .write_some = stream_write_some,
    };
    return vf_doip_stream_recv_frame(&io, out_buf, buf_cap, out_len, timeout_ms);
}

static void doip_tcp_close(void* ctx) {
    vf_doip_ctx_t* dctx = (vf_doip_ctx_t*)ctx;
    if (dctx != NULL) {
        close_active_stream(dctx);
    }
}

static bool doip_is_tls_active(void* ctx) {
    const vf_doip_ctx_t* dctx = (const vf_doip_ctx_t*)ctx;
    return (dctx != NULL) && dctx->tls_active;
}

static hal_status_t open_udp_socket(uint16_t bind_port, int* out_fd) {
    int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd < 0) {
        return HAL_ERR_IO;
    }
    int opt = 1;
    (void)setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    (void)setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &opt, sizeof(opt));
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(bind_port);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(fd, (const struct sockaddr*)&addr, sizeof(addr)) != 0) {
        close(fd);
        return HAL_ERR_IO;
    }
    *out_fd = fd;
    return HAL_OK;
}

static hal_status_t open_tcp_listener(uint16_t bind_port, int* out_fd) {
    int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd < 0) {
        return HAL_ERR_IO;
    }
    int opt = 1;
    (void)setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(bind_port);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(fd, (const struct sockaddr*)&addr, sizeof(addr)) != 0) {
        close(fd);
        return HAL_ERR_IO;
    }
    if (listen(fd, 1) != 0) {
        close(fd);
        return HAL_ERR_IO;
    }
    *out_fd = fd;
    return HAL_OK;
}

hal_status_t vf_esp32c3_doip_bind(const vf_esp32c3_runtime_config_t* cfg,
                                  const hal_clock_if_t* clock,
                                  vf_hal_doip_transport_if_t* out_doip) {
    if ((cfg == NULL) || !hal_clock_is_valid(clock) || (out_doip == NULL)) {
        return HAL_ERR_INVALID_ARG;
    }
    vf_esp32c3_doip_close();
    s_doip_ctx.role = cfg->role;
    s_doip_ctx.require_tls = cfg->require_tls;
    s_doip_ctx.udp_port = cfg->doip_udp_port;
    s_doip_ctx.tcp_port = cfg->doip_tcp_port;
    s_doip_ctx.clock = clock;

    const uint16_t udp_bind = (cfg->role == VF_ESP32C3_ROLE_AGENT) ? cfg->doip_udp_port : 0U;
    hal_status_t st = open_udp_socket(udp_bind, &s_doip_ctx.udp_fd);
    if (!hal_status_is_ok(st)) {
        vf_esp32c3_doip_close();
        return st;
    }
    if (cfg->role == VF_ESP32C3_ROLE_AGENT) {
        st = open_tcp_listener(cfg->doip_tcp_port, &s_doip_ctx.listen_fd);
        if (!hal_status_is_ok(st)) {
            vf_esp32c3_doip_close();
            return st;
        }
    }
    s_doip_ctx.initialized = true;

    out_doip->ctx = &s_doip_ctx;
    out_doip->udp_send = doip_udp_send;
    out_doip->udp_recv = doip_udp_recv;
    out_doip->tcp_connect = doip_tcp_connect;
    out_doip->tcp_accept = doip_tcp_accept;
    out_doip->tcp_send = doip_tcp_send;
    out_doip->tcp_recv = doip_tcp_recv;
    out_doip->tcp_close = doip_tcp_close;
    out_doip->is_tls_active = doip_is_tls_active;
    return HAL_OK;
}

void vf_esp32c3_doip_close(void) {
    close_active_stream(&s_doip_ctx);
    close_fd_if_open(&s_doip_ctx.listen_fd);
    close_fd_if_open(&s_doip_ctx.udp_fd);
    s_doip_ctx.initialized = false;
    s_doip_ctx.clock = NULL;
}

#endif /* ESP_PLATFORM */
