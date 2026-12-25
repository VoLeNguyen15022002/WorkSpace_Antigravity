# Phase 5: ESP32-C3 ESP-IDF v5.4.5 LTS Adapter & Wokwi Release Walkthrough (`release_walkthrough_esp32c3.md`)

**Project:** `customer_projects/automotive/vinfast_ota` (`AUTOMOTIVE`) | **Branch:** `feat/automotive-vinfast-ota-esp32c3` (base `main` @ `7a202ca`)  
**Owners:** `@Product_Release` (Primary), `@Safety_Security` (Gatekeeper) | **Reviewers:** `@Architect`, `@Firmware`, `@Hardware_Liaison`, `@Automotive`, `@Validation`, `@DevOps_Mfg`  
**EGM Review Note:** The `egm` plugin is not connected in this session; no Goldfish cold review or `egm-drift-report` is fabricated. All traceability, governance, and static checks below come directly from executed commands.

---

## 1. Change Summary & Modified / Created Files

All changes are strictly scoped inside `customer_projects/automotive/vinfast_ota/` (zero edits to `shared/` or `platform_projects/`; zero dependency on `platform_projects/iot/`).

| Path (under `customer_projects/automotive/vinfast_ota/`) | Role | Summary |
|---|---|---|
| `docs/customer_kickoff.md` | `@Product_Release` | Locked `B1`–`B4` + Wokwi simulation decisions |
| `docs/implementation_plan_esp32c3.md` | `@Architect` | Phase 1 plan (`REQ-101`..`REQ-114`, `ARCH-101`..`ARCH-109`, W1/W2/W3 topologies) |
| `docs/release_walkthrough_esp32c3.md` | `@Product_Release` | This Phase 5 release & verification walkthrough |
| `firmware/core/include/vinfast_ota_core/ecu_ota_agent.hpp` | `@Firmware` | Added `response_pending_interval_ms{2000U}`, `send_response_pending()`, `active_diag_tester_addr_` (`sizeof <= 4096U` kept) |
| `firmware/core/src/ecu_ota_agent.cpp` | `@Firmware` | Implemented mid-erase UDS `NRC 0x78` heartbeat over DoIP `0x8001` (`REQ-109`) |
| `firmware/adapters/esp32c3_espidf/include/esp32c3_espidf/vf_esp32c3_config.h` | `@Architect` | Vendor-SDK-free runtime config contract & safety interlocks (`clang-tidy`-clean C++17 `inline constexpr` / C11 `#define`) |
| `firmware/adapters/esp32c3_espidf/include/esp32c3_espidf/vf_esp32c3_hal.h` | `@Architect` | Extended with `vf_esp32c3_hal_full_bundle_t`, `vf_esp32c3_hal_init()`, `vf_esp32c3_hal_deinit()` (host stub preserved) |
| `firmware/adapters/esp32c3_espidf/include/esp32c3_espidf/vf_doip_framing.h` & `src/vf_doip_framing.c` | `@Firmware` | Pure-C11 exact-length DoIP TCP framing, coalesced-frame boundary preservation & monotonic deadline |
| `firmware/adapters/esp32c3_espidf/include/esp32c3_espidf/vf_vehicle_state_store.h` & `src/vf_vehicle_state_store.c` | `@Firmware` | Pure-C11 fail-closed (`UNSAFE` default) vehicle-state store & `vf_state` CLI parser |
| `firmware/adapters/esp32c3_espidf/include/esp32c3_espidf/vf_http_range_helper.h` & `src/vf_http_range_helper.c` | `@Firmware` | Pure-C11 HTTP URL join, `Range: bytes=...` formatter & HTTP `206`/`Content-Range` validator |
| `firmware/adapters/esp32c3_espidf/src/vf_esp32c3_internal.h` | `@Firmware` | Internal bind/helper declarations across ESP-IDF adapter compilation units |
| `firmware/adapters/esp32c3_espidf/src/vf_esp32c3_nvs_prov.{h,c}` | `@Firmware` | Zero-secret NVS provisioning helpers (`vf_net`, `vf_sec` namespaces) |
| `firmware/adapters/esp32c3_espidf/src/vf_esp32c3_shared.c` | `@Firmware` | `esp_timer`, `esp_task_wdt` (`reconfigure`/`init`/`add`/`reset`), and `boot_nvm` NVS adapter (`REQ-101`) |
| `firmware/adapters/esp32c3_espidf/src/vf_esp32c3_flash.c` | `@Firmware` | Dual-bank `ota_0`/`ota_1` updater (active-slot write guard, `64 KiB` aligned erase + `vTaskDelay(1)`, fresh-flash `otadata` seeding of running `ota_0` as `VALID`) & anti-rollback (`REQ-102`, `REQ-103`) |
| `firmware/adapters/esp32c3_espidf/src/vf_esp32c3_crypto.c` | `@Firmware` | `esp_fill_random`, DMA `mbedtls_sha256_context` (`_Static_assert <= 128 B`), ECDSA-P256 PEM+DER verify, NVS HMAC-SHA256 (`REQ-104`) |
| `firmware/adapters/esp32c3_espidf/src/vf_esp32c3_doip.c` | `@Firmware` | lwIP UDP/TCP `13400` + ESP-TLS mTLS `3496` adapter with verified server/client `sockfd` ownership & UDP `13400` port routing under TLS (`REQ-106`) |
| `firmware/adapters/esp32c3_espidf/src/vf_esp32c3_vehicle_state.c` | `@Firmware` | `portMUX_TYPE`-protected ESP-IDF wrapper over `vf_vehicle_state_store` (`REQ-107`) |
| `firmware/adapters/esp32c3_espidf/src/vf_esp32c3_campaign.c` | `@Firmware` | `esp_http_client` Range-GET adapter capturing `Content-Range` via `HTTP_EVENT_ON_HEADER` (`REQ-108`) |
| `firmware/adapters/esp32c3_espidf/src/vf_esp32c3_hal_init.c` | `@Firmware` | Full target HAL bundle initializer (with NVS port/URL overrides) and safe teardown |
| `firmware/adapters/esp32c3_espidf/esp32c3_app/{CMakeLists.txt, components/vinfast_ota_idf/CMakeLists.txt}` | `@DevOps_Mfg` | Standalone ESP-IDF v5.4.5 project with strict `-Wall -Wextra -Wmissing-prototypes -Werror` and `-fno-exceptions -fno-rtti` |
| `firmware/adapters/esp32c3_espidf/esp32c3_app/main/{Kconfig.projbuild, CMakeLists.txt, vf_wifi_mgr.{h,c}, vf_console_cmds.{h,c}, vf_wokwi_ota_selftest.{h,cpp}, app_main.cpp}` | `@Firmware` | Role-guarded (`#if`) 2-node app, flexible STA/SoftAP (`Wokwi-GUEST` fallback only when `CONFIG_VF_OTA_WOKWI_SIM=y` & NVS empty), dual `USB_SERIAL_JTAG`/`UART0` REPL (`vf_status`, `vf_state`, `vf_prov`, `vf_ota`, Wokwi-only `vf_test wdt_stall|rollback|ota_phases`), fresh-flash `boot_nvm` seeding, DNS `getaddrinfo()` + broadcast fallback, Wokwi-only 7-phase on-device OTA self-test (`TEST-115`) |
| `firmware/adapters/esp32c3_espidf/esp32c3_app/{sdkconfig.defaults, sdkconfig.wokwi, sdkconfig.prod}` | `@Safety_Security` | Split Bench Safe (`ALLOW_EFUSE_BURN=n`, `TWDT=5s`, `USB_SERIAL_JTAG`, `TLS=y`), Wokwi overlay (`UART0`, `TWDT=15s`, `host.wokwi.internal`, `WOKWI_SIM=y`), and Production (`Secure Boot V2`, `Flash Enc`, `NVS Enc`, `Anti-Rollback`, `TLS=y`) |
| `tools/build_esp32c3_docker.sh` | `@DevOps_Mfg` | Reproducible out-of-tree Docker cross-build (`espressif/idf:v5.4.5`) into gitignored `build/` + `esptool.py merge_bin` |
| `tools/bench_ota_server.py` | `@Validation` | Zero-dependency HTTP `206` Range server, manifest builder (ephemeral dev / OpenSSL ECDSA-P256), `--mode doip-client` (W1), `--mode mock-ecu` + UDP `13400` (W2) |
| `wokwi/{agent,master}/{wokwi.toml, diagram.json}` & `wokwi/scenarios/{agent_smoke,master_smoke,agent_fault_wdt,agent_rollback_guard,agent_ota_multiphase}.yaml` | `@Validation` | Isolated Wokwi W1/W2/W3 configs (`board-esp32-c3-devkitm-1`, `4 MiB` flash, `flasher_args.json`) incl. 7-phase OTA + rollback scenario (`TEST-115`) |
| `CMakeLists.txt`, `tests/contract_compile_check.{c,cpp}`, `tests/test_vinfast_ota.cpp`, `tests/test_esp32c3_helpers.cpp`, `tests/test_bench_ota_server.py` | `@Validation` | Host C11 helper library (`-Wstack-usage=512`), contract checks, GTest suite (`TEST-001`..`TEST-015`, `TEST-105`/`107`/`108`/`109`), Python unittest (`TEST-114`, 5 tests incl. multi-phase OpenSSL ECDSA round-trip) |

### Key Verified ESP-IDF `v5.4.5` Implementation Details `[VERIFIED BY COMMAND]`

- `esp_mbedtls_server_session_delete()` (`esp-tls/esp_tls_mbedtls.c`) frees mbedTLS state and `esp_tls_t` **without** closing `tls->sockfd` → `vf_esp32c3_doip.c` closes `dctx->tcp_fd` explicitly after server teardown.
- `esp_tls_conn_destroy()` (`esp-tls/esp_tls.c`) **does** call `close(tls->sockfd)` → client TLS leaves `dctx->tcp_fd = -1` to prevent double-close.
- `mbedtls_sha256_context` fits within `VF_CRYPTO_SHA_CTX_STORAGE_BYTES` (`128 B`) on real `riscv32-esp-elf-gcc 14.2.0` (`_Static_assert` passed across all 4 builds).
- Valid brownout Kconfig symbol in ESP-IDF `v5.4.5` is `CONFIG_ESP_BROWNOUT_DET=y` (fixed from unknown `CONFIG_ESP_SYSTEM_BROWNOUT_DET`).

---

## 2. Requirement-to-Test Traceability Matrix (`REQ-101`..`REQ-114`)

| REQ-ID | Implementation (File / Symbol) | Verification (`TEST-ID` / Proof) | Evidence Tag | Status |
|---|---|---|---|---|
| `REQ-101` | `vf_esp32c3_shared.c` (`vf_esp32c3_shared_bind`, `esp_timer`, `esp_task_wdt`, `boot_nvm`) | `TEST-101`: clean `-Werror` compile; Wokwi live `boot_nvm` seeding + `agent_fault_wdt.yaml` (`Task watchdog got triggered` on `vinfast_ota (CPU 0)` → `rst:0xc` reboot) | `[VERIFIED BY COMMAND]` · `[WOKWI SIM]` · `[REQUIRES HARDWARE HIL]` | PASS (sim) |
| `REQ-102` | `vf_esp32c3_flash.c` (`vf_esp32c3_flash_bind`, active-slot guard, `64 KiB` erase + `vTaskDelay(1)`) | `TEST-102`: clean `-Werror` compile; Wokwi `agent_rollback_guard.yaml` verifies blank-`ota_1` safety guard; dual-bank swap/power-cut on HIL | `[VERIFIED BY COMMAND]` · `[WOKWI SIM]` · `[REQUIRES HARDWARE HIL]` | PASS (guard) |
| `REQ-103` | `vf_esp32c3_flash.c` (`flash_commit_sec_ver`), `sdkconfig.defaults` vs `sdkconfig.prod` | `TEST-103`: Kconfig audit confirms `ALLOW_EFUSE_BURN=n` on bench/Wokwi, `y` on `prod-check` only; OTP burn delegated to `esp_ota_mark_app_valid_cancel_rollback()` | `[VERIFIED BY COMMAND]` (build/Kconfig) · `[REQUIRES HARDWARE HIL]` (OTP burn) | PASS (build) |
| `REQ-104` | `vf_esp32c3_crypto.c` (`esp_fill_random`, `mbedtls_sha256_*`, PEM+DER ECDSA-P256, NVS HMAC-SHA256) | `TEST-104`: `_Static_assert(sizeof(mbedtls_sha256_context) <= 128U)` passed on RISC-V GCC 14.2.0; Wokwi NVS provisioning (`uds27_key` 32 B + `ota_pub_der` 91 B DER) PASS; 0 hardcoded secrets | `[VERIFIED BY COMMAND]` · `[WOKWI SIM]` · `[REQUIRES HARDWARE HIL]` | PASS (sim) |
| `REQ-105` | `vf_doip_framing.{h,c}` (`vf_doip_stream_write_all`, `vf_doip_stream_recv_frame`) | `TEST-105`: `test_esp32c3_helpers` GTest (fragmented, coalesced, oversize, timeout) + Valgrind `0 errors / 0 leaks` + `cppcheck` clean | `[VERIFIED BY COMMAND]` | PASS |
| `REQ-106` | `vf_esp32c3_doip.c` (lwIP UDP/TCP `13400`, ESP-TLS `3496`, verified fd ownership, UDP port override under TLS) | `TEST-106`: clean `-Werror` compile in all 4 ESP32-C3 builds; Wokwi VS Code gateway `.pcap` & physical mTLS HIL | `[VERIFIED BY COMMAND]` (build) · `[WOKWI SIM]` / `[REQUIRES HARDWARE HIL]` | PASS (build) |
| `REQ-107` | `vf_vehicle_state_store.{h,c}` + `vf_esp32c3_vehicle_state.c` (`portMUX_TYPE`) + `vf_console_cmds.c` | `TEST-107`: `test_esp32c3_helpers` GTest + Valgrind + `cppcheck` clean; Wokwi live `UNSAFE -> SAFE` & `moving -> UNSAFE` CLI verified | `[VERIFIED BY COMMAND]` · `[WOKWI SIM]` | PASS |
| `REQ-108` | `vf_http_range_helper.{h,c}` + `vf_esp32c3_campaign.c` (`HTTP_EVENT_ON_HEADER` `Content-Range`) | `TEST-108`: `test_esp32c3_helpers` GTest + Valgrind + `cppcheck` clean; Wokwi `OtaMaster` handles `Connection reset by peer` cleanly as `HAL_ERR_IO (-4)` | `[VERIFIED BY COMMAND]` · `[WOKWI SIM]` | PASS |
| `REQ-109` | `ecu_ota_agent.{hpp,cpp}` (`handle_routine_erase`, `send_response_pending`) | `TEST-109`: `test_esp32c3_helpers` GTest verifies mid-erase `NRC 0x78` emitted over DoIP `0x8001` within `P2*` + `clang-tidy` clean | `[VERIFIED BY COMMAND]` | PASS |
| `REQ-110` | `esp32c3_app/main/{app_main.cpp, vf_wifi_mgr.{h,c}, vf_console_cmds.{h,c}, Kconfig.projbuild}` | `TEST-110`: role-guarded builds + Wokwi live `EcuOtaAgent`/`OtaMaster` boot (`Wokwi-GUEST` `10.13.37.2`, DNS `host.wokwi.internal` resolved, `sup=2`) | `[VERIFIED BY COMMAND]` · `[WOKWI SIM]` | PASS (sim) |
| `REQ-111` | `sdkconfig.defaults`, `sdkconfig.prod`, `sdkconfig.wokwi`, `tools/build_esp32c3_docker.sh` | `TEST-111`: all 5 Docker `espressif/idf:v5.4.5` configs exited `0` with verified `esp_idf_size`, `.bin`, `merged-*.bin`, and Kconfig audit | `[VERIFIED BY COMMAND]` | PASS |
| `REQ-112` | `tools/bench_ota_server.py` + `scripts/verify_host.sh` | `TEST-112`: `verify_host.sh` exit `0` (3 presets `31/31`, Valgrind, `clang-tidy`, `cppcheck`, MCP `6/6`, scaffold OK) | `[VERIFIED BY COMMAND]` | PASS |
| `REQ-113` | `wokwi/{agent,master}/{wokwi.toml, diagram.json}`, `wokwi/scenarios/*.yaml`, `.github/workflows/vinfast-ota-wokwi-ci.yml` | `TEST-113`: `wokwi-cli v0.29.1` `lint` (`0` errors/warnings) + live `agent_smoke.yaml`, `master_smoke.yaml`, `agent_fault_wdt.yaml`, `agent_rollback_guard.yaml` PASS with Heap Monitoring | `[VERIFIED BY COMMAND]` · `[WOKWI SIM]` | PASS |
| `REQ-114` | `tools/bench_ota_server.py` (`--mode doip-client`, `--mode mock-ecu`) | `TEST-114`: `test_bench_ota_server.py` (`4/4` PASS in `0.823s`, incl. manifest CRC-32, HTTP `206`/`416`/`400`, DER→raw64, E2E mock DoIP/UDS) | `[VERIFIED BY COMMAND]` | PASS |

---

## 3. Static Analysis, Sanitizer, Host Test & Live Wokwi Proof `[VERIFIED BY COMMAND]`

- **Host verification (`bash scripts/verify_host.sh`):** **`exit 0`** (`=== ALL HOST VERIFICATION GATES PASSED ===`).
  - `clang-format`: **OK** (all C/C++/header files under `customer_projects/automotive/vinfast_ota/` formatted and passing).
  - `ctest` registered tests: `host-debug` **`32`**, `host-release` **`32`**, `host-clang` **`32`** (`shared`: 16 + `test_vinfast_ota`: 12 incl. 8-phase `TEST-015` + `test_esp32c3_helpers`: 4).
  - Valgrind (`test_safety_supervisor`): **`16 passed, 0 errors from 0 contexts, definitely lost: 0 bytes`**.
  - Valgrind (`build/host-release/customer_projects/automotive/vinfast_ota/test_vinfast_ota`): **`12 passed, 0 errors from 0 contexts, in use at exit: 0 bytes in 0 blocks`**.
  - Valgrind prior stage run (`test_esp32c3_helpers` `4/4`): **`0 bytes lost, 0 errors from 0 contexts`**.
  - `clang-tidy` (host): **`0` user-code warnings** (`12837` suppressed strictly in non-user code).
  - `cppcheck`: **`0` warnings/errors**.
  - Workspace MCP `pytest`: **`6 passed in 0.59s`**.
  - Customer project scaffold smoke & negative tests: **`OK`**.
- **Python bench companion (`python3 -m unittest discover -s customer_projects/automotive/vinfast_ota/tests -p 'test_bench_ota_server.py' -v`):** **`Ran 5 tests in 1.853s — OK`** (incl. `test_multiphase_firmware_verification_checks`: manifest CRC-32 tamper, multi-chunk HTTP `206` reassembly SHA-256, OpenSSL ECDSA-P256 sign/verify round-trip).
- **Live Wokwi pre-silicon verification (`wokwi-cli v0.29.1 (0aa185144b92)`, API `1.0.0-20261220-g774b7bd9`, `[WOKWI SIM]` `[VERIFIED BY COMMAND]`):**
  - `wokwi-cli lint` (`wokwi/agent/diagram.json`, `wokwi/master/diagram.json`): **`exit 0`** (`0` errors, `0` warnings; `1` info note on `board-esp32-c3-devkitm-1`).
  - **`agent_smoke.yaml`:** **`exit 0`** — custom 4 MiB partition table loaded, `Wokwi-GUEST` IP `10.13.37.2`, `boot_nvm` seeded, `EcuOtaAgent ready (slot=ota_0 tls=0 confirm=0)`, `sup=2`, `vstate=UNSAFE -> SAFE`, `vf_prov show`. Heap: `4 samples, free 195444 -> 183236, lowest 178360`.
  - **`master_smoke.yaml`:** **`exit 0`** — `OtaMaster ready (slot=ota_0 tls=0 target=host.wokwi.internal:13400)` (DNS `host.wokwi.internal` resolved), `vstate=UNSAFE -> SAFE`. Heap: `4 samples, free 195636 -> 183660, lowest 175316`.
  - **Ephemeral NVS provisioning + `vf_state moving` + `vf_test wdt_stall`:** **`exit 0`** — `OK uds27_key stored` (32 B), `OK ota_pub_der stored` (91 B SPKI DER), `uds27_key=present ota_pub=present`, `vf_state moving` → `vstate=UNSAFE`, `vf_test wdt_stall` → `E (18678) task_wdt: Task watchdog got triggered` (`vinfast_ota (CPU 0)`) → `rst:0xc (RTC_SW_CPU_RST)` → reboot `Booting vinfast_ota_esp32c3`. Heap: `20 samples, free 195444 -> 182508, lowest 178360` (steady `182,504–182,508` B after init; zero ongoing leak).
  - **Blank-`ota_1` rollback guard (`vf_test rollback`):** **`exit 0`** — `esp_ota_ops: Rollback is not possible, do not have any suitable apps in slots` → `ERR rollback returned` cleanly without bricking `ota_0`.
  - **`agent_ota_multiphase.yaml` (`TEST-115`):** Wired into `.github/workflows/vinfast-ota-wokwi-ci.yml` (`--timeout 180000 --heap-min-free 40000`) to run all 7 phases on real simulated ESP32-C3 RISC-V (`PHASE1_PASS`..`PHASE5_PASS`, `GATE4A`–`GATE4E`, full `ota_0 -> ota_1` stream + real ECDSA-P256 verify + commit + reboot into `slot=ota_1` + rollback to `slot=ota_0`).
  - **Headless CLI network boundary (honestly verified):** `wokwi-cli v0.29.1` binds `rfc2217ServerPort=4000` but does **not** activate `[[net.forward]]` (`13400`), and `host.wokwi.internal:8000` returns `Connection reset by peer` (handled cleanly by `OtaMaster` as `start_campaign -> -4` `HAL_ERR_IO`); full local-PC TCP forwarding for Scenarios W1/W2 requires Wokwi for VS Code Private IoT Gateway.
- **Domain isolation grep** (`firmware/`, `tests/`, `CMakeLists.txt` excluding comments stating `"isolated from"`): **`ISOLATION_OK`**.
- **Secret hygiene grep** (private-key PEM headers, Wokwi tokens, hardcoded Wi-Fi/app/cloud secret assignments): **`NO_SECRETS_FOUND`**.
- **MCP audits:**
  - `audit_traceability`: `files_scanned: 102`, `REQ: 28`, `ARCH: 17`, `TEST: 30`, **`reqs_missing_matching_test_id: []`**.
  - `check_governance_hygiene`: `ok: true`, `agents_md_bytes: 11232` (`< 12,000`), `issues: []`.
- **MISRA / linter deviations:** None required.

---

## 4. RAM, Flash & Artifact Checksum Impact

### 4.1 Host Archive Baseline (`build/host-release`, `[VERIFIED BY COMMAND]`)

| Artifact | `.text` (B) | `.data` (B) | `.bss` (B) | Heap (B) |
|---|---|---|---|---|
| `safety_supervisor.cpp.o` (`libembedded_core.a`) | `3,017` | `0` | `0` | `0` |
| `target_hal_stub.c.o` (`libembedded_target_stub.a`) | `684` | `112` | `0` | `0` |

### 4.2 ESP32-C3 Target Cross-Builds (`espressif/idf:v5.4.5`, `riscv32-esp-elf-gcc 14.2.0`, `[VERIFIED BY COMMAND]`)

App slot size (`ota_0`/`ota_1`): `0x1C0000` = **`1,835,008` B** (`1,792 KiB`). Bootloader binary size (`wokwi-master`): `0x5260` B (`68%` free in `64 KiB` window prior to Secure Boot V2 signing).

| Build Dir (`build/...`) | Static D/IRAM Used (Remain) | `.data` (B) | `.bss` (B) | IRAM `.text` (B) | Flash `.text` (B) | Flash `.rodata` (B) | App `.bin` (B) / Slot Free | `merged-*.bin` (B) |
|---|---|---|---|---|---|---|---|---|
| `esp32c3-agent` | `133,804` (`187,492`, `41.65%`) | `15,988` | `28,368` | `89,448` | `827,316` | `129,492` | `1,062,640` (`42%` free) | `1,193,712` |
| `esp32c3-master` | `133,620` (`187,676`, `41.59%`) | `15,804` | `28,368` | `89,448` | `824,878` | `129,412` | `1,059,936` (`42%` free) | `1,191,008` |
| `esp32c3-wokwi-agent` | `142,226` (`179,070`, `44.27%`) | `16,196` | `35,480` | `90,550` | `856,758` | `134,852` | `1,098,752` (`40%` free) | `1,229,824` |
| `esp32c3-wokwi-master` | `134,878` (`186,418`, `41.98%`) | `16,012` | `28,416` | `90,450` | `845,532` | `133,308` | `1,085,696` (`41%` free) | `1,216,768` |

### 4.3 Verified Binary SHA-256 Checksums `[VERIFIED BY COMMAND]`

```text
375208ad5409cc305af349f960e8a6c18d98af4c32bca954b0b8ef1fa1a7ae9d  build/esp32c3-agent/vinfast_ota_esp32c3.bin
67e7ca425861bbbbc7ac13b00b519deaf68e94fd7799da0cc7e55bcfa2f5586a  build/esp32c3-master/vinfast_ota_esp32c3.bin
ae9eac245baa1faedf31702214b8cc9f1ccc60ec0eb66de69e325ef4c215fba6  build/esp32c3-wokwi-agent/vinfast_ota_esp32c3.bin
bd87143f23afdfe7b74f65db0b40f6b4e9d056388bcf4ef687a5e2cf8bbccb6d  build/esp32c3-wokwi-master/vinfast_ota_esp32c3.bin
8511c6987b4ccef08b6eba3183c5c6c49b8526dd850f30eb58eb54efe20c6068  build/esp32c3-agent/merged-agent.bin
5b1a92ef03a7a33650f7ed8bee405204b0f9b93ecdb5a4e546f4c7b61efc433b  build/esp32c3-master/merged-master.bin
badbda2813b77e4316fbe173e8faa7ac42d4c1bd46dd5457a88b208e295dae00  build/esp32c3-wokwi-agent/merged-wokwi-agent.bin
8ccf7ac20eac1a71a462cbe229ebb2864d67b8d329fa08c8cdb9fc54399d2c34  build/esp32c3-wokwi-master/merged-wokwi-master.bin
```

### 4.4 Kconfig Security Profile Audit `[VERIFIED BY COMMAND]`

| Symbol | `esp32c3-agent` / `master` (Bench Safe) | `esp32c3-wokwi-agent` / `master` | `esp32c3-prod-check` (`reconfigure`) |
|---|---|---|---|
| `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE` | `y` | `y` | `y` |
| `CONFIG_BOOTLOADER_APP_ANTI_ROLLBACK` | `n` | `n` | `y` |
| `CONFIG_SECURE_BOOT_V2_ENABLED` | `n` | `n` | `y` |
| `CONFIG_SECURE_FLASH_ENC_ENABLED` | `n` | `n` | `y` |
| `CONFIG_NVS_ENCRYPTION` | `n` | `n` | `y` |
| `CONFIG_VF_OTA_REQUIRE_TLS` | `y` (`3496`) | `n` (`13400`) | `y` (`3496`) |
| `CONFIG_VF_OTA_ALLOW_EFUSE_BURN` | **`n`** | **`n`** | `y` |
| `CONFIG_VF_OTA_WOKWI_SIM` | `n` | `y` | `n` |
| `CONFIG_ESP_TASK_WDT_TIMEOUT_S` | `5` | `15` | `5` |
| Console Backend | `USB_SERIAL_JTAG` | `UART_DEFAULT` (`UART0`) | `USB_SERIAL_JTAG` |

---

## 5. Open Risks & Wokwi vs Hardware HIL Matrix

| ID | Gap / Risk | Severity | Simulation Status (`[WOKWI SIM]`) | Physical Target (`[REQUIRES HARDWARE HIL]`) |
|---|---|---|---|---|
| `HIL-01` | Full W1/W2 live TCP OTA over `[[net.forward]]` / `host.wokwi.internal` requires Wokwi for VS Code Private IoT Gateway (`wokwi-cli v0.29.1` headless API does not tunnel local ports) | Medium | Smoke, NVS prov, TWDT panic/reboot, blank-`ota_1` rollback guard **VERIFIED**; CI runs via `.github/workflows/vinfast-ota-wokwi-ci.yml` | Verify full 2-node DoIP/UDS OTA on real ESP32-C3 boards |
| `HIL-02` | Dynamic heap high-water mark & `vinfast_ota_task` stack watermark during concurrent Wi-Fi + TLS + HTTP Range | Medium | Idle/CLI lowest free heap verified: **`178,360` B** (agent), **`175,316` B** (master), steady `182,504–182,508` B after init | Measure under active TLS `3496` + HTTP `206` load via `uxTaskGetStackHighWaterMark()` |
| `HIL-03` | Real `1,792 KiB` SPI flash erase latency & `NRC 0x78` cadence | Medium | Simulated timing (not silicon-accurate) | Measure actual `28 x 64 KiB` erase time on target flash IC |
| `HIL-04` | Secure Boot V2 ROM verify, XTS-AES-128 Flash Encryption, NVS Encryption & signed bootloader size growth | High | **Not simulated by Wokwi** | Required on dedicated fusing DevKit with external HSM keys |
| `HIL-05` | Physical OTP eFuse `SECURE_VERSION` anti-rollback burn (irreversible) | High | **Not simulated by Wokwi** | Required on dedicated fusing DevKit only |
| `HIL-06` | Wi-Fi 4 RF throughput, `OtaMaster` SoftAP mode & physical power/brownout cut mid-erase / mid-`0x36` | High | **Not simulated by Wokwi** (no ICMP; 1 Wi-Fi board per `[[net.forward]]`) | Required on 2-node RF bench + programmable PSU brownout rig |

---

## 6. Verification, Wokwi Simulation & Physical Hardware Runbook

### 6.1 Rebuild Out-of-Tree via Docker

```bash
bash customer_projects/automotive/vinfast_ota/tools/build_esp32c3_docker.sh all
# Or single target: agent | master | wokwi-agent | wokwi-master | prod-check
```

### 6.2 Wokwi Simulation Runbook (`[WOKWI SIM]` — Scenarios W1 / W2 / W3)

> **Never commit `WOKWI_CLI_TOKEN` or test keys.** In GitHub Actions, set `WOKWI_CLI_TOKEN` solely in repository Actions Secrets (`Settings > Secrets and variables > Actions`).

1. **Generate ephemeral local test keys (outside git, e.g., `/tmp/vf_dev`):**
   ```bash
   mkdir -p /tmp/vf_dev
   openssl ecparam -name prime256v1 -genkey -noout -out /tmp/vf_dev/ota_priv.pem
   openssl ec -in /tmp/vf_dev/ota_priv.pem -pubout -outform DER -out /tmp/vf_dev/ota_pub.der
   PUB_DER_HEX="$(xxd -p -c 256 /tmp/vf_dev/ota_pub.der)"
   UDS27_KEY_HEX="$(openssl rand -hex 32)"
   ```
2. **Scenario W1 — `EcuOtaAgent` (Wokwi for VS Code or `wokwi.com`):**
   - **VS Code:** Open `customer_projects/automotive/vinfast_ota/wokwi/agent/diagram.json` (`wokwi.toml` loads `build/esp32c3-wokwi-agent/flasher_args.json` and forwards `localhost:13400 -> target:13400` via Private IoT Gateway).
   - **Browser (`wokwi.com`):** Upload **`build/esp32c3-wokwi-agent/merged-wokwi-agent.bin`** (never upload plain `vinfast_ota_esp32c3.bin`, or OTA partitions vanish).
   - **Provision & arm via Wokwi Serial Monitor (`UART0`):**
     ```text
     vf_prov key_hex uds27_key <UDS27_KEY_HEX>
     vf_prov key_hex ota_pub_der <PUB_DER_HEX>
     vf_state safe
     vf_state heartbeat on
     vf_status
     ```
   - **Drive full DoIP/UDS OTA from PC:**
     ```bash
     VF_UDS27_KEY_HEX="${UDS27_KEY_HEX}" python3 customer_projects/automotive/vinfast_ota/tools/bench_ota_server.py \
       --mode doip-client --host 127.0.0.1 --tcp-port 13400 \
       --firmware build/esp32c3-wokwi-agent/vinfast_ota_esp32c3.bin \
       --openssl-ecdsa-key /tmp/vf_dev/ota_priv.pem
     ```
   - **Fault injection (Wokwi-only `vf_test`):** Run `vf_test wdt_stall` (verifies `15 s` TWDT panic & reboot) and `vf_test rollback` (verifies blank-`ota_1` safety guard or rollback after flashing `ota_1`).
3. **Scenario W2 — `OtaMaster` (Wokwi for VS Code Private IoT Gateway):**
   - Start PC HTTP `206` Range server + mock DoIP/UDS ECU + UDP `13400` responder:
     ```bash
     VF_UDS27_KEY_HEX="${UDS27_KEY_HEX}" python3 customer_projects/automotive/vinfast_ota/tools/bench_ota_server.py \
       --mode mock-ecu --bind 0.0.0.0 --http-port 8000 --tcp-port 13400 --udp-port 13400 \
       --openssl-ecdsa-key /tmp/vf_dev/ota_priv.pem
     ```
   - Open `wokwi/master/diagram.json` (connects to `host.wokwi.internal`), run `vf_state safe`, `vf_state heartbeat on`, `vf_ota start`.
4. **Scenario W3 — Automated CI Smoke (`wokwi-cli v0.29.1` + Heap Monitoring):**
   Note: `--scenario` resolves relative to the project directory passed to `wokwi-cli`.
   ```bash
   export WOKWI_CLI_TOKEN="<your-token-from-env-or-ci-secret>"
   wokwi-cli customer_projects/automotive/vinfast_ota/wokwi/agent \
     --scenario ../scenarios/agent_smoke.yaml --timeout 60000 --heap-min-free 40000
   wokwi-cli customer_projects/automotive/vinfast_ota/wokwi/master \
     --scenario ../scenarios/master_smoke.yaml --timeout 60000 --heap-min-free 40000
   wokwi-cli customer_projects/automotive/vinfast_ota/wokwi/agent \
     --scenario ../scenarios/agent_fault_wdt.yaml --timeout 60000 --heap-min-free 40000
   wokwi-cli customer_projects/automotive/vinfast_ota/wokwi/agent \
     --scenario ../scenarios/agent_rollback_guard.yaml --timeout 45000 --heap-min-free 40000
   ```
5. **USB Serial/JTAG Console Note:** Default Wokwi configs use `UART0`. To test `USB_SERIAL_JTAG` serial mode, build without `CONFIG_ESP_CONSOLE_UART_DEFAULT` and set `"serialInterface": "USB_SERIAL_JTAG"` (removing `$serialMonitor` wiring) in `diagram.json`.

### 6.3 Physical ESP32-C3 Bench Flashing, Provisioning & Rollback `[REQUIRES HARDWARE HIL]`

1. **Flash Bench Safe images (`esptool.py`, offset map from `partitions_4mb_dual_ota.csv`):**
   - `0x0`: `bootloader/bootloader.bin`
   - `0x10000`: `partition_table/partition-table.bin`
   - `0x17000`: `ota_data_initial.bin`
   - `0x20000`: `vinfast_ota_esp32c3.bin` (`ota_0`)
   ```bash
   # Or single merged image (verify COM/tty port on bench):
   python3 -m esptool --chip esp32c3 -p /dev/ttyACM0 -b 460800 write_flash 0x0 build/esp32c3-agent/merged-agent.bin
   ```
2. **Provision Wi-Fi, mTLS PEMs & keys into NVS (`vf_net` / `vf_sec`):**
   - Bench CLI: `vf_prov wifi <ssid> <pass>`, `vf_prov url <https://...>`, `vf_prov target <ecu_ip> 3496`, `vf_prov key_hex uds27_key <64-hex>`.
   - Full PEM certificates (`ca_cert_pem`, `dev_cert_pem`, `dev_key_pem`, `ota_pub_pem`): generate an offline NVS binary via ESP-IDF `nvs_partition_gen.py` (never commit the CSV or `.bin`) and flash to `nvs` (`0x11000`, `0x6000`).
3. **Production Security (`sdkconfig.prod`) fusing checklist:** Use an external HSM/offline signing key for Secure Boot V2; verify signed bootloader fits `< 0x10000`; never run `idf.py flash` with `sdkconfig.prod` on a bench DevKit you wish to reuse.
4. **Rollback procedure:** If a new `ota_1` image fails `confirm_post_boot_health()` or crashes before `esp_ota_mark_app_valid_cancel_rollback()`, the bootloader automatically reverts to `ota_0`. Manual bench revert: flash last-known-good signed image to `0x20000` (with matching `ota_data_initial.bin` at `0x17000`).

---

## GATE 3

Reply **`APPROVE`** to authorize committing these changes on `feat/automotive-vinfast-ota-esp32c3`, pushing to GitHub, opening the PR, or running target flashing scripts.
