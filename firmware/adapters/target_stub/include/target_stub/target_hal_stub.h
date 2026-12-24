/**
 * @file target_hal_stub.h
 * @brief Customer MCU/SDK HAL adapter template returning HAL_ERR_UNSUPPORTED.
 *
 * Copy firmware/adapters/target_stub/ to firmware/adapters/<mcu_sdk>/ when a
 * customer locks target silicon and SDK headers. Never add unverified register
 * addresses or fabricated SDK calls to this stub.
 */

#ifndef EMBEDDED_ADAPTERS_TARGET_HAL_STUB_H_
#define EMBEDDED_ADAPTERS_TARGET_HAL_STUB_H_

#include "hal/hal_clock.h"
#include "hal/hal_comm.h"
#include "hal/hal_nvm.h"
#include "hal/hal_watchdog.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Returns the stub monotonic clock HAL descriptor. */
const hal_clock_if_t* target_stub_clock_if(void);

/** @brief Returns the stub watchdog HAL descriptor. */
const hal_watchdog_if_t* target_stub_watchdog_if(void);

/** @brief Returns the stub NVM and A/B rollback HAL descriptor. */
const hal_nvm_if_t* target_stub_nvm_if(void);

/** @brief Returns the stub communication transport HAL descriptor. */
const hal_comm_if_t* target_stub_comm_if(void);

#ifdef __cplusplus
}
#endif

#endif /* EMBEDDED_ADAPTERS_TARGET_HAL_STUB_H_ */
