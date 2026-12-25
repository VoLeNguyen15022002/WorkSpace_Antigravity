/**
 * @file vf_wifi_mgr.h
 * @brief Flexible Kconfig/NVS Wi-Fi manager (STA or SoftAP, zero secrets in git).
 */

#ifndef VINFAST_OTA_APP_VF_WIFI_MGR_H_
#define VINFAST_OTA_APP_VF_WIFI_MGR_H_

#include <stddef.h>
#include <stdint.h>

#ifndef __cplusplus
#include <stdbool.h>
#endif

#include "esp32c3_espidf/vf_esp32c3_config.h"
#include "hal/hal_status.h"

#ifdef __cplusplus
extern "C" {
#endif

HAL_NODISCARD hal_status_t vf_wifi_mgr_start(vf_esp32c3_wifi_mode_t default_mode,
                                             bool wokwi_sim_mode,
                                             uint32_t connect_timeout_ms);

bool vf_wifi_mgr_is_connected(void);

HAL_NODISCARD hal_status_t vf_wifi_mgr_get_ip_str(char* out_buf, size_t buf_cap);

#ifdef __cplusplus
}
#endif

#endif /* VINFAST_OTA_APP_VF_WIFI_MGR_H_ */
