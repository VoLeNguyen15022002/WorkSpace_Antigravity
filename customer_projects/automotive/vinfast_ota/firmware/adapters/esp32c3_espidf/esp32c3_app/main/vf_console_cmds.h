/**
 * @file vf_console_cmds.h
 * @brief Serial console REPL command registration (USB-Serial/JTAG or UART0).
 */

#ifndef VINFAST_OTA_APP_VF_CONSOLE_CMDS_H_
#define VINFAST_OTA_APP_VF_CONSOLE_CMDS_H_

#include <stdint.h>

#ifndef __cplusplus
#include <stdbool.h>
#endif

#include "hal/hal_status.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Read-only status snapshot printed by vf_status console command.
 */
typedef struct vf_console_status_snapshot_s {
    const char* role_name;
    const char* active_slot;
    uint32_t fsm_state;
    uint32_t sup_state;
    uint32_t last_code;
    uint32_t bytes_done;
    uint32_t bytes_total;
    bool tls_required;
    bool wifi_connected;
} vf_console_status_snapshot_t;

typedef void (*vf_console_get_status_fn)(vf_console_status_snapshot_t* out_snap);
typedef void (*vf_console_ota_action_fn)(uint32_t action); /* 1=start, 2=abort */
typedef void (*vf_console_wdt_stall_fn)(void);
typedef void (*vf_console_ota_selftest_fn)(void);

typedef struct vf_console_hooks_s {
    vf_console_get_status_fn get_status;
    vf_console_ota_action_fn ota_action;
    vf_console_wdt_stall_fn request_wdt_stall;
    vf_console_ota_selftest_fn request_ota_selftest;
} vf_console_hooks_t;

HAL_NODISCARD hal_status_t vf_console_start(const vf_console_hooks_t* hooks);

#ifdef __cplusplus
}
#endif

#endif /* VINFAST_OTA_APP_VF_CONSOLE_CMDS_H_ */
