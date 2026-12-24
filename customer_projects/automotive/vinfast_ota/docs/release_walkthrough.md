# Phase 5: Release & Verification Walkthrough (`release_walkthrough.md`)

**Project:** `customer_projects/automotive/vinfast_ota` (`AUTOMOTIVE`) | **Branch:** `feat/automotive-vinfast-ota`  
**Owner:** `@Product_Release` | **Reviewers:** `@Safety_Security`, `@Validation`, `@DevOps_Mfg`  
**EGM Drift Note:** The `egm` plugin is not connected in this session; no `egm-drift-report` was fabricated. Drift and traceability are audited manually plus via `embedded-workspace-mcp` (`audit_traceability`).

---

## 1. Change Summary & Modified Files

All changes are strictly isolated inside `customer_projects/automotive/vinfast_ota/` (28 files total). Zero files in `shared/` or `platform_projects/` were modified, and zero dependency exists on `platform_projects/iot/` (`ISOLATION_OK`).

| Path (under `customer_projects/automotive/vinfast_ota/`) | Role | Summary |
|---|---|---|
| `CMakeLists.txt` | `@DevOps_Mfg` | Defines `vinfast_ota_hal`, `vinfast_ota_interface`, `vinfast_ota_core` (C++17, `-Wstack-usage=512`), `vinfast_ota_esp32c3_stub` (C11, `-Wstack-usage=512`), strict C11/C++17 contract compile-checks, and `test_vinfast_ota` (`GTest::gmock_main`). |
| `README.md` | `@Product_Release` | Onboarding & gate checklist (Step 0 through Phases 3–4 checked; Phase 5 `GATE 3` pending). |
| `docs/customer_kickoff.md` | `@Product_Release` | Locked customer answers (`A1`–`A4`), ESP32-C3 constraints, DoIP-only scope, `TBD` items. |
| `docs/implementation_plan.md` | `@Architect` | Phase 1 architecture (`REQ-001`..`REQ-014` → `ARCH-001`..`ARCH-008` → `TEST-001`..`TEST-014`), Mermaid diagrams, 4 MiB flash layout, FMEA/TARA (`RISK-01`..`RISK-10`), `GATE 1` approved. |
| `docs/misra_deviations.md` | `@Safety_Security` | Records `DEV-001` (`cppcheck constParameterCallback` on `vf_esp32c3_hal_stub.c`) and 0 deviations in HAL/core. |
| `docs/release_walkthrough.md` | `@Product_Release` | This Phase 5 verification walkthrough, deltas, open risks, HIL runbook, and `GATE 3`. |
| `firmware/hal/include/vinfast_ota_hal/vf_uds_config.h` | `@Architect` | ISO 13400-2:2019 & ISO 14229-1 protocol constants, timing limits, and configurable PoC RIDs (`0x0203`, `0xFF00`–`0xFF02`). |
| `firmware/hal/include/vinfast_ota_hal/vf_hal_doip_transport.h` | `@Architect` | C11 bounded-timeout UDP/TCP/TLS DoIP transport HAL contract (`vf_hal_doip_transport_if_t`). |
| `firmware/hal/include/vinfast_ota_hal/vf_hal_flash_bank.h` | `@Architect` | C11 dual-bank A/B flash HAL contract (`vf_hal_flash_bank_if_t`) with active-slot guard & anti-rollback hooks. |
| `firmware/hal/include/vinfast_ota_hal/vf_hal_crypto.h` | `@Architect` | C11 crypto HAL contract (`vf_hal_crypto_if_t`): TRNG, streaming SHA-256, signature verify, `0x27` key, `0x29` hook. |
| `firmware/hal/include/vinfast_ota_hal/vf_hal_vehicle_state.h` | `@Architect` | C11 vehicle safe precondition snapshot contract (`vf_hal_vehicle_state_if_t`, max age `500 ms`). |
| `firmware/hal/include/vinfast_ota_hal/vf_hal_campaign_source.h` | `@Architect` | C11 bounded chunk-pull streaming source (`vf_hal_campaign_source_if_t`, `<= 1,024 B`) + manifest struct. |
| `firmware/core/include/vinfast_ota_core/doip_codec.hpp` | `@Architect` | Zero-heap DoIP header, discovery, routing activation, alive check, diagnostic message/ACK declarations. |
| `firmware/core/include/vinfast_ota_core/uds_types.hpp` | `@Architect` | Strongly typed `UdsSession`, `UdsNrc`, `AgentState`, `MasterState`, `OtaAbortReason`, telemetry, manifest codec declarations. |
| `firmware/core/include/vinfast_ota_core/ecu_ota_agent.hpp` | `@Architect` | `EcuOtaAgent` class declaration (`static_assert(sizeof <= 4096U)`). |
| `firmware/core/include/vinfast_ota_core/ota_master.hpp` | `@Architect` | `OtaMaster` class declaration (`static_assert(sizeof <= 4096U)`). |
| `firmware/core/src/doip_codec.cpp` | `@Firmware` | Big-endian zero-heap ISO 13400-2:2019 codec implementation (`0x0000`, `0x0001`, `0x0004`–`0x0008`, `0x8001`–`0x8003`). |
| `firmware/core/src/manifest_codec.cpp` | `@Firmware` | Fixed 120-byte big-endian CRC-32 manifest codec reusing `embedded::core::compute_crc32`. |
| `firmware/core/src/ecu_ota_agent.cpp` | `@Firmware` | Target ECU UDS-over-DoIP reprogramming server FSM, `0x27` lockout + `0x29` hook, sector erase, active-slot guard, `SafetySupervisor` integration. |
| `firmware/core/src/ota_master.cpp` | `@Firmware` | Streaming chunk-pull OTA Master orchestrator FSM, NRC `0x78` loop with `supervisor_.tick()`, bounded retries, local precondition guard. |
| `firmware/adapters/esp32c3_espidf/README.md` | `@Firmware` | ESP32-C3 ESP-IDF v5.3/v5.4 LTS porting steps, reserved pins, OTP eFuse anti-rollback warnings (`[REQUIRES HARDWARE HIL]`). |
| `firmware/adapters/esp32c3_espidf/partitions_4mb_dual_ota.csv` | `@Hardware_Liaison` | 4 MiB dual-bank partition table (`ota_0`/`ota_1` 1,792 KiB each, Secure Boot V2 offset `0x10000`, NO `factory`/`test`). |
| `firmware/adapters/esp32c3_espidf/sdkconfig.defaults.example` | `@DevOps_Mfg` | Example ESP-IDF v5.x Kconfig baseline (zero secrets; Secure Boot/Flash Enc/anti-rollback gated for production). |
| `firmware/adapters/esp32c3_espidf/include/esp32c3_espidf/vf_esp32c3_hal.h` | `@Firmware` | Host-compilable ESP32-C3 HAL bundle header (`vf_esp32c3_hal_stub_init`). |
| `firmware/adapters/esp32c3_espidf/src/vf_esp32c3_hal_stub.c` | `@Firmware` | Host-compilable C11 adapter stub (`HAL_ERR_UNSUPPORTED` outside `ESP_PLATFORM`, `NULL`/timeout checks). |
| `tests/contract_compile_check.c` | `@Validation` | Strict C11 (`-Werror -Wstack-usage=512`) header contract compile check. |
| `tests/contract_compile_check.cpp` | `@Validation` | Strict C++17 (`-Werror -Wstack-usage=512`) header contract compile check. |
| `tests/test_vinfast_ota.cpp` | `@Validation` | 11 GoogleTest cases (2 suites) covering `TEST-001`..`TEST-014` via in-memory loopback fakes. |

---

## 2. Requirement-to-Test Traceability Matrix

| REQ-ID | Implementation (File / Symbol) | Test Case (`TEST-ID` / GTest Name) | Evidence Tag | Status |
|---|---|---|---|---|
| `REQ-001` | `doip_codec.cpp` (`encode_doip_header`, `decode_doip_header`, `encode_vehicle_announcement`, `decode_vehicle_announcement`), `ecu_ota_agent.cpp` (`handle_doip_routing_act`), `ota_master.cpp` (`perform_routing_activation`) | `TEST-001` — `VinfastOtaLoopbackFixture.DoipCodecAndTlsRequiredPolicy_TEST001` | `[VERIFIED BY COMMAND]` | PASS |
| `REQ-002` | `ecu_ota_agent.cpp` (`handle_session_ctrl`, `handle_tester_present`, `reset_to_default_session`, `tick`) | `TEST-002` — `VinfastOtaLoopbackFixture.UdsSessionTesterPresentAndS3Timeout_TEST002` | `[VERIFIED BY COMMAND]` | PASS |
| `REQ-003` | `ecu_ota_agent.cpp` (`check_preconditions`), `ota_master.cpp` (`check_local_preconditions`), `vf_hal_vehicle_state.h` | `TEST-003` — `VinfastOtaLoopbackFixture.VehiclePreconditionsFailClosed_TEST003` | `[VERIFIED BY COMMAND]` | PASS |
| `REQ-004` | `ecu_ota_agent.cpp` (`handle_security_access`, `record_auth_failure`, `handle_authentication`), `vf_hal_crypto.h` | `TEST-004` — `VinfastOtaLoopbackFixture.SecurityAccessLockoutAndAuthHook_TEST004` | `[VERIFIED BY COMMAND]` | PASS |
| `REQ-005` | `ecu_ota_agent.cpp` (`handle_routine_control`, `handle_routine_erase`, `handle_routine_verify`, `handle_routine_commit`), `vf_uds_config.h` | `TEST-005` — `VinfastOtaLoopbackFixture.RoutineControlAndBscWraparound_TEST005_TEST006` | `[VERIFIED BY COMMAND]` | PASS |
| `REQ-006` | `ecu_ota_agent.cpp` (`handle_request_download`, `handle_transfer_data`, `handle_transfer_exit`) | `TEST-006` — `VinfastOtaLoopbackFixture.RoutineControlAndBscWraparound_TEST005_TEST006` | `[VERIFIED BY COMMAND]` | PASS |
| `REQ-007` | `manifest_codec.cpp` (`serialize_manifest`, `deserialize_manifest`), `ecu_ota_agent.cpp` (`handle_routine_verify`) | `TEST-007` — `VinfastOtaLoopbackFixture.ManifestIntegrityAntiRollbackAndActiveSlotGuard_TEST007_TEST008` | `[VERIFIED BY COMMAND]` | PASS |
| `REQ-008` | `vf_hal_flash_bank.h`, `ecu_ota_agent.cpp` (`handle_routine_erase`, `handle_routine_commit`, `handle_ecu_reset`) | `TEST-008` — `VinfastOtaLoopbackFixture.ManifestIntegrityAntiRollbackAndActiveSlotGuard_TEST007_TEST008` | `[VERIFIED BY COMMAND]` | PASS |
| `REQ-009` | `ecu_ota_agent.cpp` (`confirm_post_boot_health`, `SafetySupervisor` integration) | `TEST-009` — `VinfastOtaLoopbackFixture.PostBootSelfTestFailureTriggersRollback_TEST009` | `[VERIFIED BY COMMAND]` | PASS |
| `REQ-010` | `ota_master.cpp` (`start_campaign`, `step`, `step_discovering`..`step_post_boot_verifying`, `abort`) | `TEST-010` — `VinfastOtaLoopbackFixture.FullTwoNodeStreamingOtaHappyPath_TEST010_TEST011` | `[VERIFIED BY COMMAND]` | PASS |
| `REQ-011` | `vf_hal_campaign_source.h`, `ota_master.cpp` (`step_transferring_blocks`) | `TEST-011` — `VinfastOtaLoopbackFixture.FullTwoNodeStreamingOtaHappyPath_TEST010_TEST011` | `[VERIFIED BY COMMAND]` | PASS |
| `REQ-012` | `ota_master.cpp` (`init`, `wait_diag_response`, `send_uds_and_wait_response`), `ecu_ota_agent.cpp` (`tick`) | `TEST-012` — `VinfastOtaLoopbackFixture.ResponsePendingAndWatchdogTick_TEST012` | `[VERIFIED BY COMMAND]` | PASS |
| `REQ-013` | `ecu_ota_agent.hpp`/`ota_master.hpp` (`static_assert`), `manifest_codec.cpp`, `vf_esp32c3_hal_stub.c` (`vf_esp32c3_hal_stub_init`), `CMakeLists.txt` | `TEST-013` — `VinfastOtaContractAndStubTest.BudgetsManifestCodecAndEsp32C3Stub_TEST013` | `[VERIFIED BY COMMAND]` | PASS |
| `REQ-014` | End-to-end 2-node loopback: transient block drop retry, bad signature abort, vehicle-moving mid-transfer abort, simulated power-loss mid-`0x36` abort & recovery | `TEST-014` — `VinfastOtaLoopbackFixture.FaultInjectionEndToEnd_TEST014` | `[VERIFIED BY COMMAND]` (host); physical brownout/Wi-Fi RF `[REQUIRES HARDWARE HIL]` | PASS |

---

## 3. Static Analysis, Sanitizer & Host Test Proof `[VERIFIED BY COMMAND]`

- **Workspace gate (`bash scripts/verify_host.sh`):** exit `0` — `=== ALL HOST VERIFICATION GATES PASSED ===`
  - `AGENTS.md`: `11232` bytes (`< 12000`).
  - Governance hygiene: `OK (skills=['automotive-engineering', 'embedded-orchestrator', 'iot-edge-engineering'], domains=['automotive', 'iot'])`.
  - `clang-format --dry-run --Werror` (LLVM `18.1.3`): `OK (36 files)`.
  - `host-debug` (GCC `13.3.0`, ASan/UBSan): `100% tests passed, 0 tests failed out of 27`.
  - `host-release` (GCC `13.3.0`): `100% tests passed, 0 tests failed out of 27`.
  - `host-clang` (Clang `18.1.3`): `100% tests passed, 0 tests failed out of 27`.
  - Workspace MCP server `pytest`: `6 passed in 0.52s`.
  - Customer project scaffold smoke & negative tests: `OK`.
- **Valgrind memory & leak verification:**
  - `valgrind --leak-check=full --show-leak-kinds=definite,indirect,possible --errors-for-leak-kinds=definite,indirect,possible --error-exitcode=1 build/host-release/customer_projects/automotive/vinfast_ota/test_vinfast_ota`: exit `0`, **`11/11` tests passed** (2 suites, `318 ms`), **`in use at exit: 0 bytes in 0 blocks`**, `1,027 allocs, 1,027 frees, 592,760 bytes allocated` (GTest/test harness allocations), **`0 errors from 0 contexts`**.
  - `test_safety_supervisor` (via `verify_host.sh`): `16 tests passed`, `in use at exit: 160 bytes in 2 blocks`, `0 errors from 0 contexts`.
- **Static analyzers:**
  - `clang-tidy` (LLVM `18.1.3`) `-p build/host-clang` on `doip_codec.cpp`, `manifest_codec.cpp`, `ecu_ota_agent.cpp`, `ota_master.cpp`, `contract_compile_check.cpp`: exit `0` (`CLANG_TIDY_OK`, `19669` warnings suppressed in non-user code; **`0` user-code warnings/errors**).
  - `cppcheck` `2.13.0` `--std=c++17 --enable=warning,style,performance,portability --error-exitcode=1` on `firmware/core/src`: exit `0` (`CPPCHECK_OK`).
  - `cppcheck` `2.13.0` `--std=c11 --enable=warning,style,performance,portability --error-exitcode=1` on `contract_compile_check.c` and `vf_esp32c3_hal_stub.c` (file-scoped `--suppress=constParameterCallback`): exit `0` (`CPPCHECK_OK`).
  - **Helix QAC / QACPP:** Not installed in this cloud VM — **`UNVERIFIED — RUN ON HOST/TARGET`**.
- **Domain isolation grep:** `#include.*iot_hal|target_link_libraries.*iot|link.*platform_projects/iot` across `firmware/`, `tests/`, `CMakeLists.txt` → **`ISOLATION_OK`**.
- **MISRA / linter deviations:** [misra_deviations.md](file:///home/antigravity/VoLeNguyen15022002/WorkSpace_Antigravity/customer_projects/automotive/vinfast_ota/docs/misra_deviations.md) (`DEV-001` only, `vf_esp32c3_hal_stub.c`; **0 deviations** in HAL contracts and core sources).
- **MCP audits (`embedded-workspace-mcp`):**
  - `audit_traceability` (`customer_projects/automotive/vinfast_ota`): `files_scanned: 25`, `REQ: 14`, `ARCH: 8`, `TEST: 14`, `reqs_missing_matching_test_id: []`.
  - `check_memory_footprint` (`build/host-release`, `max_text_bytes: 32768`): `libvinfast_ota_core.a` = `27,318 B` `.text` (`0` `.data`, `0` `.bss`, `within_budget: true`), `libvinfast_ota_esp32c3_stub.a` = `1,946 B` `.text` (`0` `.data`, `0` `.bss`, `within_budget: true`), `libembedded_core.a` = `3,017 B` (`within_budget: true`), `libembedded_target_stub.a` = `684 B` (`within_budget: true`). Test-only archives (`libgmock.a` `86,418 B`, `libgtest.a` `353,755 B`) cause `all_within_budget: false` as expected.
  - `check_governance_hygiene`: `ok: true`, `issues: []`, `agents_md_bytes: 11232`.

---

## 4. RAM, Flash & Stack Delta Impact

Host object sizes measured via `size` (Berkeley format, where `.rodata` is folded into `.text`) on `build/host-release/customer_projects/automotive/vinfast_ota/`:

| Target / Artifact | `.text` (B) | `.rodata` (B) | `.data` (B) | `.bss` (B) | Max Stack (B) | Heap (B) | Evidence Tag |
|---|---|---|---|---|---|---|---|
| `doip_codec.cpp.o` (`libvinfast_ota_core.a`) | `2,190` | in `.text` | `0` | `0` | `<= 512` / fn | `0` | `[VERIFIED BY COMMAND]` |
| `manifest_codec.cpp.o` (`libvinfast_ota_core.a`) | `836` | in `.text` | `0` | `0` | `<= 512` / fn | `0` | `[VERIFIED BY COMMAND]` |
| `ecu_ota_agent.cpp.o` (`libvinfast_ota_core.a`) | `13,692` | in `.text` | `0` | `0` | `<= 512` / fn | `0` | `[VERIFIED BY COMMAND]` |
| `ota_master.cpp.o` (`libvinfast_ota_core.a`) | `10,600` | in `.text` | `0` | `0` | `<= 512` / fn | `0` | `[VERIFIED BY COMMAND]` |
| **Total `libvinfast_ota_core.a`** | **`27,318`** | in `.text` | **`0`** | **`0`** | `<= 512` / fn | **`0`** | `[VERIFIED BY COMMAND]` |
| `vf_esp32c3_hal_stub.c.o` (`libvinfast_ota_esp32c3_stub.a`) | `1,946` | in `.text` | `0` | `0` | `<= 512` / fn | `0` | `[VERIFIED BY COMMAND]` |
| `EcuOtaAgent` / `OtaMaster` object RAM (`static_assert`) | — | — | — | `<= 4,096` each | — | `0` | `[VERIFIED BY COMMAND]` |
| Target MCU `.map` (ESP32-C3, ESP-IDF v5.3/v5.4 LTS) | TBD | TBD | TBD | TBD | `4,096` (task plan) | `0` (core) | `[REQUIRES HARDWARE HIL]` |

*Note:* GCC `13.3.0` `-Wstack-usage=512` passed with `-Werror` on `vinfast_ota_core`, `vinfast_ota_esp32c3_stub`, `vinfast_ota_hal_contract_c11_check`, and `vinfast_ota_core_contract_cpp17_check`. `libvinfast_ota_core.a` (`27,318 B`) is within the `32,768 B` host text budget and represents `~1.5%` of a single `1,792 KiB` (`1,835,008 B`) `ota_0`/`ota_1` slot.

---

## 5. Open Risks & Deferred Items

| ID | Risk / Gap | Impact | Owner | Target Resolution |
|---|---|---|---|---|
| `OPEN-01` | `ESP32-C3` silicon is non-AEC-Q100 (`QM` bench PoC only; no lockstep core, no ECC SRAM/Flash). | Cannot be used for production `ASIL-B` ECU deployment. | `@Automotive` / `@Architect` | Migrate `firmware/adapters/` to `NXP S32K3xx` / `AURIX TC3xx` / `S32G` for production. |
| `OPEN-02` | `TODO(esp-idf-v5)` callbacks in `vf_esp32c3_hal_stub.c` return `HAL_ERR_UNSUPPORTED` on host; ESP-IDF v5.3/v5.4 LTS SDK is not installed in this cloud VM. | Target Wi-Fi/lwIP/mbedTLS/flash/eFuse integration unverified on silicon. | `@Firmware` / `@DevOps_Mfg` | Implement against verified ESP-IDF v5.3/v5.4 LTS headers on target build host (`[REQUIRES HARDWARE HIL]`). |
| `OPEN-03` | `TBD` items in `customer_kickoff.md`: exact ESP32-C3 board/module rev, Wi-Fi topology (`SoftAP` vs router), HIL equipment, sample milestones. | Hardware pin-mux, RF latency, and schedule risk. | `@Product_Release` / `@Hardware_Liaison` | Confirm with customer before target bring-up. |
| `OPEN-04` | Physical SPI flash brownout / power-loss mid-sector-erase or mid-`0x36` write is unverified on silicon (host simulated mid-`0x36` drop passed in `TEST-014`). | Potential `otadata` corruption or incomplete erase behavior if brownout detector misconfigured. | `@Validation` / `@Hardware_Liaison` | Execute power-cut HIL rig sweep (`[REQUIRES HARDWARE HIL]`). |
| `OPEN-05` | ESP32-C3 OTP eFuse `SECURE_VERSION` bits are finite and one-time programmable (`RISK-10`). | Accidental bumps in debug builds permanently exhaust anti-rollback slots. | `@DevOps_Mfg` / `@Safety_Security` | Keep `CONFIG_BOOTLOADER_APP_ANTI_ROLLBACK` disabled on bench builds; burn only on confirmed signed releases. |
| `OPEN-06` | Helix QAC / QACPP full MISRA C:2012/2023 & MISRA C++:2023 compliance scan not executed (`clang-tidy`/`cppcheck` only). | Formal automotive MISRA certificate incomplete. | `@Safety_Security` / `@DevOps_Mfg` | Run customer CI QAC/QACPP (`UNVERIFIED — RUN ON HOST/TARGET`). |
| `OPEN-07` | `egm` plugin unconnected in session (no fresh-context Goldfish review / drift report). | Independent cold-context doc review deferred. | `@Architect` / `@Safety_Security` | Re-run `egm-drift-report` if `egm` plugin is connected in a future session. |

---

## 6. Target Hardware Verification, Flashing & Rollback Runbook `[REQUIRES HARDWARE HIL]`

1. **Cross-build (`ESP-IDF v5.3 / v5.4 LTS`):**
   - On a target build host with ESP-IDF v5.3 or v5.4 LTS installed, verify SDK header signatures before replacing `TODO(esp-idf-v5)` bodies in `firmware/adapters/esp32c3_espidf/src/vf_esp32c3_hal_stub.c`.
   - Copy `sdkconfig.defaults.example` to `sdkconfig.defaults` (do **not** commit Wi-Fi passwords, private keys, or certs).
   - Run `idf.py set-target esp32c3 && idf.py build` using `partitions_4mb_dual_ota.csv`.
   - Record release image checksum: `sha256sum build/<app>.bin` → `<computed-at-build-time>`.
2. **Secure provisioning & flashing (`4 MiB` Flash, NO `factory`/`test`):**
   - Verify exact offsets against compiled ESP-IDF v5.x bootloader size before flashing: `bootloader` (`0x0000`, `64 KiB`), `partition_table` (`0x10000`, `4 KiB`), `nvs` (`0x11000`, `24 KiB`), `otadata` (`0x17000`, `8 KiB`), `phy_init` (`0x19000`, `4 KiB`), `ota_0` (`0x20000`, `1,792 KiB`), `ota_1` (`0x1E0000`, `1,792 KiB`), `boot_nvm` (`0x3A0000`, `64 KiB`), `nvs_keys` (`0x3B0000`, `4 KiB`, encrypted).
   - Keep reserved pins untouched: strapping (`GPIO2`, `GPIO8`, `GPIO9`) and internal SPI flash (`GPIO11`–`GPIO17`).
   - Production provisioning checklist: generate Secure Boot V2 signing key offline (HSM/KMS, never in repo), enable `CONFIG_SECURE_BOOT=y`, `CONFIG_SECURE_BOOT_V2_ENABLED=y`, `CONFIG_SECURE_FLASH_ENC_ENABLED=y`, `CONFIG_NVS_ENCRYPTION=y`, `CONFIG_ESP_BROWNOUT_DET=y`, `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y`. Enable `CONFIG_BOOTLOADER_APP_ANTI_ROLLBACK=y` **only** on release-signed builds.
3. **Smoke & HIL verification:**
   - Verify DoIP UDP `13400` discovery, TLS TCP `3496` mutual-TLS routing activation, and `DeniedRequiresTLS (0x07)` rejection on unsecured TCP `13400` when `require_tls = true`.
   - Measure `uxTaskGetStackHighWaterMark()` on `vinfast_ota_task` (`4,096 B` baseline) across erase/write/TLS handshake.
   - Inject watchdog stall (`FTTI = 500 ms`), verify reset and safe boot; verify physical brownout cut mid-erase and mid-`0x36` leaves active slot bootable.
   - Inject vehicle-moving telemetry (`speed > 0` or `gear != PARK`) and confirm `NRC 0x22` abort without ECU reset.
   - Flash valid-signed image programmed to fail `SafetySupervisor::run_self_test()`, confirm automatic rollback to previous valid bank without bumping eFuse `SECURE_VERSION`.
4. **Rollback procedure:**
   - **Automatic:** Unconfirmed new slot failing self-test or exceeding `max_boot_attempts = 3` triggers `esp_ota_mark_app_invalid_rollback_and_reboot()` / bootloader rollback to the prior valid bank (`ota_0` ↔ `ota_1`).
   - **Manual bench recovery:** Reflash the last-known-good signed image (must satisfy `security_version >=` currently burned OTP eFuse `SECURE_VERSION` if anti-rollback is enabled) into the active/inactive OTA slot via USB Serial/JTAG with `idf.py flash`, reset `otadata` cleanly if corrupted on non-locked bench units, and confirm `SafetySupervisor` reports confirmed healthy boot.

---

## GATE 3
Reply **`APPROVE`** to commit branch `feat/automotive-vinfast-ota`, push, and open a Pull Request (or request revisions before release).
