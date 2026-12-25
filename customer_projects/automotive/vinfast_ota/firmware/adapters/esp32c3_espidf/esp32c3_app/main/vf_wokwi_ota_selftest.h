/**
 * @file vf_wokwi_ota_selftest.h
 * @brief Wokwi-only on-device multi-phase OTA firmware verification self-test (TEST-115).
 */

#ifndef VINFAST_OTA_APP_VF_WOKWI_OTA_SELFTEST_H_
#define VINFAST_OTA_APP_VF_WOKWI_OTA_SELFTEST_H_

#include "esp32c3_espidf/vf_esp32c3_hal.h"
#include "sdkconfig.h"
#include "vinfast_ota_core/ecu_ota_agent.hpp"

#if defined(CONFIG_VF_OTA_WOKWI_SIM) && !defined(CONFIG_VF_OTA_ROLE_MASTER)

namespace vinfast::ota {

/**
 * @brief Executes the full on-device multi-phase OTA firmware verification test.
 *
 * Uses ephemeral in-RAM ECDSA-P256 and HMAC-SHA256 keys (zero hardcoded secrets)
 * and exercises real ESP-IDF v5.4.5 flash, mbedTLS crypto, UDS, and OTA commit APIs.
 */
void run_wokwi_ota_multiphase_selftest(EcuOtaAgent& agent,
                                       const vf_esp32c3_hal_full_bundle_t& hal) noexcept;

}  // namespace vinfast::ota

#endif

#endif  // VINFAST_OTA_APP_VF_WOKWI_OTA_SELFTEST_H_
