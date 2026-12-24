/**
 * @file contract_compile_check.c
 * @brief Strict C11 compile-only contract verification for all HAL headers.
 */

#include "hal/hal_clock.h"
#include "hal/hal_comm.h"
#include "hal/hal_nvm.h"
#include "hal/hal_status.h"
#include "hal/hal_watchdog.h"

_Static_assert(HAL_OK == 0, "HAL_OK must be zero");
_Static_assert(HAL_WDT_MIN_TIMEOUT_MS < HAL_WDT_MAX_TIMEOUT_MS,
               "Watchdog min timeout must be strictly less than max timeout");
_Static_assert(HAL_NVM_MAX_RECORD_BYTES >= 20U,
               "NVM max record size must accommodate boot-health envelope");
_Static_assert(HAL_COMM_MAX_PAYLOAD_BYTES >= 8U,
               "Comm max payload must fit at least classic CAN 8-byte frame");

bool hal_contract_c11_verify(const hal_clock_if_t* clock,
                             const hal_watchdog_if_t* watchdog,
                             const hal_nvm_if_t* nvm,
                             const hal_comm_if_t* comm,
                             hal_status_t status);

bool hal_contract_c11_verify(const hal_clock_if_t* clock,
                             const hal_watchdog_if_t* watchdog,
                             const hal_nvm_if_t* nvm,
                             const hal_comm_if_t* comm,
                             hal_status_t status) {
    return hal_status_is_ok(status) && hal_clock_is_valid(clock) &&
           hal_watchdog_is_valid(watchdog) && hal_nvm_is_valid(nvm) &&
           hal_comm_is_valid(comm);
}
