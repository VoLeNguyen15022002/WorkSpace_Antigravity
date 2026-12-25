# Phase 1: ESP32-C3 ESP-IDF v5.4.5 LTS Adapter & Wokwi Simulation Plan (`implementation_plan_esp32c3.md`)

**Project:** `customer_projects/automotive/vinfast_ota` (`AUTOMOTIVE`) | **Branch:** `feat/automotive-vinfast-ota-esp32c3`  
**Owners:** `@Architect` (Primary), `@Safety_Security` (Gatekeeper) | **Reviewers:** `@Firmware`, `@Hardware_Liaison`, `@Automotive`, `@Validation`, `@DevOps_Mfg`  
**Verification Basis:** `[STATIC REVIEW ONLY]` (architecture, budgets, FMEA/TARA) · `[VERIFIED BY COMMAND]` (v5.4.5 tag/headers, Docker image manifest, traceability) · `[WOKWI SIM]` (RISC-V execution, OTA A/B flash, Wi-Fi/TCP/UDP, CLI, TWDT, Stack Guard, heap) · `[REQUIRES HARDWARE HIL]` (Secure Boot V2, Flash Encryption, physical OTP eFuse burn, RF Wi-Fi/SoftAP, physical brownout)  
**EGM Review Note:** The `egm` plugin is not connected in this session; per `AGENTS.md`, `@Safety_Security` adversarial review is documented directly below without fabricating a fresh-context Goldfish review.

---

## 1. Locked Context & Assumptions (`B1`–`B4` + Wokwi)

| Parameter | Locked Value | Evidence / Source |
|---|---|---|
| Base Repo State | `main` @ `7a202ca` (PR #4 merged; 2-node DoIP/UDS core + host tests verified) | `git log -n 2` `[VERIFIED BY COMMAND]` |
| Domain Isolation | `AUTOMOTIVE` only — **zero** `#include` or CMake link to `platform_projects/iot/` | `AGENTS.md`, `customer_kickoff.md` |
| SDK & Cross-Build (`B1`) | **`ESP-IDF v5.4 LTS` (`v5.4.5`) + `FreeRTOS`**; out-of-tree Docker cross-build via `espressif/idf:v5.4.5` into `build/esp32c3-agent` and `build/esp32c3-master` | `git ls-remote`, `docker manifest inspect` `[VERIFIED BY COMMAND]` |
| Wi-Fi & DoIP Security (`B2`) | Flexible Kconfig/NVS: external Router STA or `OtaMaster` SoftAP + `EcuOtaAgent` STA; supports mbedTLS/ESP-TLS TCP `3496` (certs/keys in NVS, 0 secrets in git) + bench TCP `13400` switch | User `B2` |
| Campaign Source (`B3`) | `OtaMaster` pulls `manifest.bin` (120 B) + firmware chunks (`<= 1,024 B`) via HTTP/HTTPS Range-GET (`esp_http_client`) from local PC bench server | User `B3` |
| Vehicle State (`B3`) | `vf_hal_vehicle_state_if_t` driven by USB-Serial/JTAG console CLI (`esp_console_new_repl_usb_serial_jtag`); defaults fail-closed (`UNSAFE`); pins `GPIO2`/`8`/`9` and `GPIO11`–`17` untouched | User `B3` |
| Security Profile (`B4`) | **Bench Safe default (`sdkconfig.defaults`):** App Rollback + Brownout + Task WDT enabled, `CONFIG_VF_OTA_ALLOW_EFUSE_BURN=n`. **Production (`sdkconfig.prod`):** Secure Boot V2, Flash Encryption, NVS Encryption, OTP eFuse Anti-Rollback, mandatory TLS `3496` | User `B4` |
| Wokwi Simulation (`wokwi.com`) | Pre-silicon RISC-V simulation via `board-esp32-c3-devkitm-1` (`flasher_args.json` for Wokwi for VS Code / `wokwi-cli`; merged `.bin` for `wokwi.com` browser upload), `sdkconfig.wokwi` overlay (`Wokwi-GUEST` fallback, `TWDT=15s`, `USB_SERIAL_JTAG` or `UART0`), Private IoT Gateway (`host.wokwi.internal` / `[[net.forward]]`), automated `.yaml` scenarios & heap monitoring | `docs.wokwi.com` + User request |

### Key Verified ESP-IDF `v5.4.5` Header Findings `[VERIFIED BY COMMAND]`

- `components/esp_system/include/esp_task_wdt.h`: `esp_task_wdt_config_t` (`timeout_ms`, `idle_core_mask`, `trigger_panic`), `esp_task_wdt_init()`, `esp_task_wdt_reconfigure()`, `esp_task_wdt_add()`, `esp_task_wdt_reset()`, `esp_task_wdt_delete()`.
- `components/app_update/include/esp_ota_ops.h`: `esp_ota_get_running_partition()`, `esp_ota_get_next_update_partition()`, `esp_ota_set_boot_partition()`, `esp_ota_mark_app_valid_cancel_rollback()`, `esp_ota_mark_app_invalid_rollback_and_reboot()`, `esp_ota_get_state_partition()`, `esp_ota_check_rollback_is_possible()`.
- `components/efuse/include/esp_efuse.h`: `esp_efuse_read_secure_version()`, `esp_efuse_check_secure_version()`, and `esp_efuse_update_secure_version()` (explicit header note: *"Do not use this function in your applications. This function is called as part of the other API."*).
- `components/mbedtls/port/include/sha256_alt.h`: `mbedtls_sha256_context` under DMA/resume holds `total[2]` (8 B) + `state[8]` (32 B) + `buffer[64]` (64 B) + `first_block` (4 B) + `mode` (4 B) + `sha_state` (4 B) = **`116 B`** estimated (`<= 128 B` `VF_CRYPTO_SHA_CTX_STORAGE_BYTES`; enforced with `_Static_assert` during ESP32-C3 cross-build).
- `components/esp-tls/esp_tls.h`: `esp_tls_cfg_server_t`, `esp_tls_server_session_create()`, `esp_tls_server_session_delete()`, `esp_tls_conn_new_sync()`, `esp_tls_conn_read()`, `esp_tls_conn_write()`, `esp_tls_conn_destroy()`.
- `components/console/esp_console.h`: `esp_console_dev_usb_serial_jtag_config_t`, `ESP_CONSOLE_DEV_USB_SERIAL_JTAG_CONFIG_DEFAULT()`, `esp_console_new_repl_usb_serial_jtag()`.

### Verified Wokwi Documentation Facts (`docs.wokwi.com`)

- **Board & Flash Loading:** `board-esp32-c3-devkitm-1` (4 MiB flash default). Wokwi for VS Code and `wokwi-cli` read `build/flasher_args.json` to load bootloader, custom `partitions_4mb_dual_ota.csv`, `ota_data_initial.bin`, and app `.bin` at exact offsets/flash size. Uploading only a plain `.bin` falls back to Wokwi's default bootloader/partition table and breaks OTA; browser uploads to `wokwi.com` must use a merged image (`idf.py merge-bin` / `esptool merge_bin`, or `idf.py uf2`).
- **Networking:** Default virtual AP is `Wokwi-GUEST` (open, channel 6, BSSID `42:13:37:55:aa:01`; DHCP IP `10.10.0.2` on Public Gateway, `10.13.37.2` on Private Gateway). The Private Wokwi IoT Gateway (bundled in Wokwi for VS Code; paying plan required on browser) supports TCP/UDP (**no ICMP/ping**), outgoing connections to PC via `host.wokwi.internal:<port>`, and incoming forwarding via `[[net.forward]]`. Wireshark `.pcap` export is built in.
- **Multi-Board Constraint:** Wokwi for VS Code `5.0+` supports two ESP32-family boards via `[[mcu]]`, **but `[[net.forward]]` supports at most one Wi-Fi board** (not two Wi-Fi boards in the same `diagram.json`).
- **Console, CPU Speed & Peripherals:** On ESP32-C3, `USB Serial + JTAG` supports **serial** (not JTAG) when `"serialInterface": "USB_SERIAL_JTAG"` is set (removing `$serialMonitor` pin connections in `diagram.json`); `UART0` is also supported. `cpuFrequency` defaults to `"auto"` (~8 MHz virtual CPU cap; peripheral timing unaffected). Simulated peripherals include GPIO, UART, SPI, I2C, timers, Watchdog, **RISC-V Stack Guard** (Debug Assist), RNG, AES, SHA, RSA, Wi-Fi, and GDB debugging; **ECC accelerator is N/A on C3 (`—`)** and Bluetooth is unsupported (`❌`).
- **Automation & Secrets:** `wokwi-cli --scenario <file>.yaml` supports `wait-serial`, `write-serial`, `delay`, `--expect-text`, `--fail-text`, and ESP-IDF **Heap Monitoring** (reads `esp_get_free_heap_size()` / `esp_get_minimum_free_heap_size()` directly from RAM). `WOKWI_CLI_TOKEN` (`wok_...`, 44 chars) is injected via environment/CI secret only — **never committed**.
- **Build Hygiene Assumption:** Out-of-tree build directories (`build/esp32c3-agent`, `build/esp32c3-master`) stay under gitignored `build/` so generated ESP-IDF C/H files never pollute `customer_projects/` or break `scripts/verify_host.sh` `clang-format` scans.

---

## 2. Requirements & Traceability Matrix Preview

Extends Phase 1 core requirements (`REQ-001`..`REQ-014`) with ESP32-C3 target adapter and Wokwi simulation requirements (`REQ-101`..`REQ-114`):

| REQ-ID | Category | Requirement | Architecture (`ARCH-ID`) | Verification (`TEST-ID`) |
|---|---|---|---|---|
| `REQ-101` | Shared HAL | Implement ESP32-C3 adapters for `hal_clock_if_t` (`esp_timer_get_time() / 1000`), `hal_watchdog_if_t` (`esp_task_wdt_reconfigure()`/`add()`/`reset()`, `force_safe_reset` → `esp_restart()`), and `hal_nvm_if_t` (`boot_nvm` NVS partition, `nvs_open_from_partition`, `nvs_get_blob`/`nvs_set_blob`/`nvs_commit`, rollback hook). | `ARCH-101` | `TEST-101` |
| `REQ-102` | Flash A/B | Implement `vf_hal_flash_bank_if_t` over `esp_ota_ops.h` & `esp_partition.h` (`ota_0`/`ota_1`, NO `factory`/`test`), **refusing** erase/write targeting the active running partition, using 64 KiB block-aligned erase (4 KiB sector fallback) with `vTaskDelay(1)` yield between operations, plus `esp_ota_set_boot_partition()`, `esp_ota_mark_app_valid_cancel_rollback()`, and `esp_ota_mark_app_invalid_rollback_and_reboot()`. | `ARCH-102` | `TEST-102` |
| `REQ-103` | Anti-Rollback | Implement `get_min_security_version()` via `esp_efuse_read_secure_version()` and safety-interlocked `commit_security_version()` returning `HAL_ERR_UNSUPPORTED` when `CONFIG_VF_OTA_ALLOW_EFUSE_BURN=n` (bench default); production delegates OTP burn strictly to `esp_ota_mark_app_valid_cancel_rollback()` under `CONFIG_BOOTLOADER_APP_ANTI_ROLLBACK=y`. | `ARCH-102` | `TEST-103` |
| `REQ-104` | HW Crypto | Implement `vf_hal_crypto_if_t` via `esp_fill_random()`, `mbedtls_sha256_*` inside opaque `vf_sha256_ctx_t` (`_Static_assert(sizeof(mbedtls_sha256_context) <= sizeof(vf_sha256_ctx_t))`), ECDSA-P256 raw 64-byte `(r\|\|s)` verification using NVS-provisioned public key, and HMAC-SHA256 `0x27` key from NVS (fail-closed `HAL_ERR_NOT_READY` if unprovisioned; 0 hardcoded secrets). | `ARCH-103` | `TEST-104` |
| `REQ-105` | DoIP Framing | Deliver pure-C, host-testable DoIP TCP framing & bounded I/O helper (`vf_doip_framing.h/.c`) implementing exact 8-byte header parse, payload-length validation (`<= VF_DOIP_MAX_PACKET_BYTES`), TCP fragmentation reassembly, coalesced multi-frame boundary preservation (`ACK + DiagMsg`), and monotonic deadline `write_all`/`read_exact`. | `ARCH-104` | `TEST-105` |
| `REQ-106` | DoIP Transport | Implement `vf_hal_doip_transport_if_t` over lwIP UDP `13400` (discovery + broadcast/unicast), TCP `13400` (bench switch), and mbedTLS/ESP-TLS TCP `3496` (`esp_tls_server_session_create` / `esp_tls_conn_new_sync` using NVS-provisioned certs/keys); `is_tls_active()` returns `true` only after successful TLS handshake. | `ARCH-104` | `TEST-106` |
| `REQ-107` | Vehicle State | Implement pure-C fail-closed store (`vf_vehicle_state_store.h/.c`, `portMUX_TYPE` lock on ESP32-C3) + USB-Serial/JTAG console CLI (`vf_state safe`, `vf_state moving`, `vf_state set`, `vf_state heartbeat`). Defaults to `UNSAFE` (`VF_GEAR_UNKNOWN`, `hv_drive_active=1`, stale timestamp) and leaves `GPIO2`/`8`/`9` & `GPIO11`–`17` untouched. | `ARCH-105` | `TEST-107` |
| `REQ-108` | Campaign Source | Implement pure-C HTTP Range header/status helper (`vf_http_range_helper.h/.c`) + `esp_http_client` adapter (`vf_hal_campaign_source_if_t`) fetching `GET /manifest.bin` (120 B) and `Range: bytes=start-end` (`<= 1,024 B`, validating HTTP `206` & exact `Content-Range`/length) with zero 3rd flash staging partition. | `ARCH-106` | `TEST-108` |
| `REQ-109` | Mid-Erase `0x78` | Enhance `EcuOtaAgent::handle_routine_erase()` to emit UDS `NRC 0x78` (`ResponsePending`) wrapped in DoIP `0x8001` when connected over TCP and elapsed erase time exceeds `2,000 ms`, keeping `OtaMaster` within `P2* = 5,000 ms` across a full `1,792 KiB` ESP32-C3 bank erase (`~4–6 s`). | `ARCH-107` | `TEST-109` |
| `REQ-110` | 2-Node ESP App | Deliver standalone ESP-IDF v5.4.5 application (`esp32c3_app/`) supporting both roles via Kconfig (`CONFIG_VF_OTA_ROLE_AGENT` / `CONFIG_VF_OTA_ROLE_MASTER`), flexible Wi-Fi STA/SoftAP configured via NVS (`vf_prov` CLI, 0 committed secrets), USB-Serial/JTAG REPL, and `vinfast_ota_task` (`6,144 B` stack). | `ARCH-107` | `TEST-110` |
| `REQ-111` | Profiles & Build | Split `sdkconfig.defaults` (Bench Safe) vs `sdkconfig.prod` (Secure Boot V2, Flash Enc, NVS Enc, Anti-Rollback, mandatory TLS `3496`), and verify clean out-of-tree Docker `espressif/idf:v5.4.5` cross-builds for both `EcuOtaAgent` and `OtaMaster` with real `idf.py size` / `.map` metrics. | `ARCH-107` | `TEST-111` |
| `REQ-112` | Bench Tool & Gate | Deliver zero-dependency Python companion (`tools/bench_ota_server.py`) providing HTTP `206` Range serving and on-demand ephemeral dev manifest signing (zero committed keys), plus green `bash scripts/verify_host.sh`, Valgrind (`0 errors / 0 leaks`), `clang-tidy`, and `cppcheck`. | `ARCH-108` | `TEST-112` |
| `REQ-113` | Wokwi Package | Provide Wokwi simulation package (`wokwi/agent/{wokwi.toml,diagram.json}`, `wokwi/master/{wokwi.toml,diagram.json}`, `wokwi/scenarios/{agent_smoke.yaml,master_smoke.yaml}`), `esp32c3_app/sdkconfig.wokwi`, `esptool merge_bin` / `idf.py merge-bin` recipe for `wokwi.com` browser upload, and dual console support (`USB_SERIAL_JTAG` + `UART0`) in `vf_console_cmds.c`. | `ARCH-109` | `TEST-113` |
| `REQ-114` | Wokwi Bench Peer | Extend `tools/bench_ota_server.py` with Wokwi test peer modes: `--doip-client` driving full DoIP/UDS OTA to Scenario W1 `EcuOtaAgent` via `localhost:13400`/`3496`, and `--mock-ecu` + UDP `13400` discovery responder serving Scenario W2 `OtaMaster` via `host.wokwi.internal`, verified by Python unit tests. | `ARCH-108` | `TEST-114` |

---

## 3. Decision Log

| ID | Decision | Options Considered | Rationale & Trade-Off |
|---|---|---|---|
| `DEC-101` | Extract **pure-C `vf_doip_framing.h/.c`** for TCP stream framing (`read_exact`/`write_all` + coalesced-frame boundary). | Parse inline inside `lwip_recv()` wrapper. | TCP is a byte stream — a single `recv()` can split a DoIP header or merge `0x8002` ACK + `0x8001` DiagMsg. Extracting pure C enables deterministic host GoogleTest + Valgrind verification before touching silicon. |
| `DEC-102` | Erase inactive bank in **`64 KiB` aligned steps** (4 KiB fallback) with `vTaskDelay(1)` yield + **mid-erase `NRC 0x78` every `2,000 ms`** (`REQ-109`). | Monolithic `1,792 KiB` erase; 4 KiB-only erase (448 calls). | `28 x 64 KiB` is faster (~4 s) while still yielding to Wi-Fi/lwIP/IDLE WDT; mid-erase `0x78` prevents `OtaMaster` `P2*` (`5,000 ms`) timeouts on real SPI flash. Trade-off: minimal, backwards-compatible change in `ecu_ota_agent.cpp` + unit test. |
| `DEC-103` | Wrap `mbedtls_sha256_context` inside opaque `vf_sha256_ctx_t` (`128 B`) gated by `_Static_assert`. | Heap-allocate `mbedtls_sha256_context` in `sha256_init()`. | Zero heap allocation in `sha256_init()`/`update()`/`final()`; ESP-IDF v5.4.5 `sha256_alt.h` estimates `116 B <= 128 B`, verified at compile time on `riscv32-esp-elf-gcc`. |
| `DEC-104` | Store **all Wi-Fi credentials, TLS certs/keys, ECDSA public key, and `0x27` HMAC key in NVS** via CLI (`vf_prov`) — zero secrets in git/Kconfig. | Embed PEMs via `EMBED_TXTFILES`; Kconfig strings. | Complies with `AGENTS.md` Guardrail #7 (`No Secrets in Code`) and allows provisioning/rotating keys on bench devices without reflashing firmware. Fails closed (`HAL_ERR_NOT_READY`) when keys are absent. |
| `DEC-105` | Build out-of-tree into `build/esp32c3-agent` & `build/esp32c3-master` using official **`espressif/idf:v5.4.5` Docker image**. | Install ESP-IDF directly in `/opt` on VM; build inside `esp32c3_app/build/`. | Reproducible pinned SDK (`v5.4.5`), zero pollution of VM or `customer_projects/` (keeping `clang-format` clean), and real `.elf`/`.map`/`idf.py size` evidence inside this session. |
| `DEC-106` | Delegate OTP eFuse `SECURE_VERSION` burn strictly to **`esp_ota_mark_app_valid_cancel_rollback()`** (`CONFIG_BOOTLOADER_APP_ANTI_ROLLBACK=y` in `sdkconfig.prod` only). | Call `esp_efuse_update_secure_version()` directly from `commit_security_version()`. | Official ESP-IDF v5.4.5 `esp_efuse.h` explicitly warns *"Do not use this function in your applications"*. Bench builds keep `CONFIG_VF_OTA_ALLOW_EFUSE_BURN=n` so dev boards cannot burn OTP bits by mistake. |
| `DEC-107` | Use **isolated Wokwi scenarios W1 (`EcuOtaAgent`) and W2 (`OtaMaster`)** plus optional 2-instance PC bridge rather than putting 2 Wi-Fi boards in one `diagram.json`. | Single `diagram.json` with 2 `board-esp32-c3-devkitm-1` Wi-Fi boards. | Verified Wokwi docs state `[[net.forward]]` supports **at most one Wi-Fi board** per diagram. Separate W1/W2 diagrams work reliably in VS Code, `wokwi.com`, and `wokwi-cli` while exercising both real RISC-V nodes end-to-end. |
| `DEC-108` | Isolate Wokwi overrides in **`esp32c3_app/sdkconfig.wokwi`** overlay (`Wokwi-GUEST` fallback only when `CONFIG_VF_OTA_WOKWI_SIM=y` & NVS empty, `TWDT=15s`, `UART0`/`USB_SERIAL_JTAG` dual console, `flasher_args.json` + merged `.bin`). | Modify `sdkconfig.defaults` or `sdkconfig.prod` for simulator quirks. | Keeps real hardware bench/production configs untouched while accommodating Wokwi's ~8 MHz virtual CPU cap and custom OTA partition loading requirement. |

---

## 4. Component Architecture, FreeRTOS Boundaries, File Layout & Wokwi Topologies

### 4.1 Layered Adapter Architecture (`ARCH-101`..`ARCH-109`)

```mermaid
flowchart TD
    subgraph App["esp32c3_app (ESP-IDF v5.4.5 FreeRTOS App — Role: EcuOtaAgent or OtaMaster)"]
        MAIN["app_main + Kconfig Role Switch + Wi-Fi STA/SoftAP (ARCH-107)"]
        TASK["vinfast_ota_task (6,144 B stack, prio 5) + TWDT owner"]
        CLI["Console REPL (USB-Serial/JTAG or UART0): vf_state / vf_prov / vf_ota"]
    end

    subgraph Core["Host-Verified Core (C++17, -fno-exceptions -fno-rtti, 0 B Heap)"]
        VCORE["vinfast_ota_core: EcuOtaAgent + OtaMaster + DoIP/UDS/Manifest Codecs"]
        SUP["shared/firmware/core: SafetySupervisor (FTTI 500 ms)"]
    end

    subgraph HAL["C11 Vendor-SDK-Free HAL Boundary"]
        VHAL["vinfast_ota_hal/*.h + shared/firmware/hal/*.h"]
    end

    subgraph Helpers["Pure-C Host-Testable Helpers (ARCH-104..106)"]
        FRAME["vf_doip_framing.h/.c (exact TCP framing + deadline)"]
        VSTORE["vf_vehicle_state_store.h/.c (fail-closed state store)"]
        HRANGE["vf_http_range_helper.h/.c (HTTP 206 Range parser)"]
    end

    subgraph Adapters["ESP-IDF v5.4.5 C11 Adapters (ARCH-101..106)"]
        SHAREDA["vf_esp32c3_shared.c (esp_timer, esp_task_wdt, boot_nvm NVS)"]
        FLASHA["vf_esp32c3_flash.c (esp_ota_ops, esp_partition, esp_efuse read)"]
        CRYPTOA["vf_esp32c3_crypto.c (esp_fill_random, mbedtls SHA-256/ECDSA/HMAC)"]
        DOIPA["vf_esp32c3_doip.c (lwIP UDP/TCP 13400 + ESP-TLS TCP 3496)"]
        VSTATEA["vf_esp32c3_vehicle_state.c (portMUX_TYPE + console bridge)"]
        CAMPA["vf_esp32c3_campaign.c (esp_http_client Range-GET <= 1024 B)"]
    end

    subgraph Sim["Wokwi Simulation Layer (ARCH-109)"]
        WOKWI["wokwi/{agent,master}/ + sdkconfig.wokwi + scenarios/*.yaml"]
    end

    MAIN --> TASK
    MAIN --> CLI
    TASK --> VCORE
    TASK --> SUP
    CLI --> VSTORE
    VCORE --> VHAL
    SUP --> VHAL
    VHAL -.-> SHAREDA
    VHAL -.-> FLASHA
    VHAL -.-> CRYPTOA
    VHAL -.-> DOIPA
    VHAL -.-> VSTATEA
    VHAL -.-> CAMPA
    DOIPA --> FRAME
    VSTATEA --> VSTORE
    CAMPA --> HRANGE
    WOKWI -.-> App
```

### 4.2 FreeRTOS Task, Priority & ISR Boundary `[STATIC REVIEW ONLY]`

| Context | Priority | Stack (B) | Responsibilities | Blocking / ISR Rules |
|---|---|---|---|---|
| `vinfast_ota_task` | `5` | `6,144` | Owns `SafetySupervisor`, `EcuOtaAgent` *or* `OtaMaster`, TWDT registration & kick, bounded DoIP/flash loops | Yields via `vTaskDelay(1)` between erase/write chunks and bounded socket timeouts (`<= 500 ms`) |
| `console_repl` (`esp_console`) | `2` | `4,096` | `USB_SERIAL_JTAG` or `UART0` CLI (`vf_state`, `vf_prov`, `vf_ota start/abort/status`) | Never touches flash/OTA state directly; posts atomic commands or writes locked `vf_vehicle_state_store` |
| ESP-IDF `wifi` / `tiT` (lwIP) / `esp_timer` | IDF default | IDF default | Radio MAC, TCP/IP stack, monotonic timer dispatch | Managed by ESP-IDF; zero app flash/crypto work inside callbacks |
| Hardware ISRs | IRQ | — | Driver-internal only | **Zero** flash erase/write, **zero** crypto, **zero** unconditional WDT kick |

### 4.3 Planned File Layout (under `customer_projects/automotive/vinfast_ota/`)

- `firmware/core/src/ecu_ota_agent.cpp` — minimal update adding mid-erase `NRC 0x78` heartbeat (`REQ-109`).
- `firmware/adapters/esp32c3_espidf/`:
  - `CMakeLists.txt` — ESP-IDF component registration (`idf_component_register`, gated so host CMake ignores IDF calls).
  - `Kconfig.projbuild` — role (`AGENT`/`MASTER`), Wi-Fi mode (`STA`/`SOFTAP`), TLS requirement, bench port, `VF_OTA_ALLOW_EFUSE_BURN` (default `n`), `VF_OTA_WOKWI_SIM` (default `n`).
  - `include/esp32c3_espidf/{vf_esp32c3_hal.h, vf_esp32c3_config.h, vf_doip_framing.h, vf_vehicle_state_store.h, vf_http_range_helper.h}`
  - `src/{vf_doip_framing.c, vf_vehicle_state_store.c, vf_http_range_helper.c}` — pure C11, compiled & tested on both Linux host and ESP32-C3.
  - `src/{vf_esp32c3_shared.c, vf_esp32c3_flash.c, vf_esp32c3_crypto.c, vf_esp32c3_doip.c, vf_esp32c3_vehicle_state.c, vf_esp32c3_campaign.c, vf_esp32c3_nvs_prov.c, vf_esp32c3_hal_init.c}` — ESP-IDF v5.4.5 implementations (`#ifdef ESP_PLATFORM`, host builds continue using `vf_esp32c3_hal_stub.c`).
  - `esp32c3_app/{CMakeLists.txt, sdkconfig.defaults, sdkconfig.prod, sdkconfig.wokwi, main/{CMakeLists.txt, app_main.cpp, vf_console_cmds.c, vf_wifi_mgr.c}}` (reuses `../partitions_4mb_dual_ota.csv` via relative path to avoid duplicate CSV drift).
- `wokwi/` (`REQ-113`):
  - `wokwi/agent/{wokwi.toml, diagram.json}` — `board-esp32-c3-devkitm-1` loading `build/esp32c3-agent/flasher_args.json` + `[[net.forward]]` for TCP `13400` / `3496`.
  - `wokwi/master/{wokwi.toml, diagram.json}` — `board-esp32-c3-devkitm-1` loading `build/esp32c3-master/flasher_args.json` connecting to `host.wokwi.internal`.
  - `wokwi/scenarios/{agent_smoke.yaml, master_smoke.yaml}` — `wokwi-cli --scenario` automated serial/command smoke scripts (zero secrets).
- `tools/bench_ota_server.py` — zero-dep Python companion supporting HTTP `206` Range serving, ephemeral dev manifest signing (0 secrets stored), `--doip-client` (Scenario W1), and `--mock-ecu` + UDP `13400` discovery responder (Scenario W2) (`REQ-112`, `REQ-114`).
- `tests/test_esp32c3_helpers.cpp` — GoogleTest suite for `vf_doip_framing`, `vf_vehicle_state_store`, `vf_http_range_helper`, and `ecu_ota_agent` mid-erase `NRC 0x78`.

### 4.4 Wokwi Simulation Topologies & Coverage Matrix (`ARCH-109`)

```mermaid
flowchart TD
    subgraph W1["Scenario W1: EcuOtaAgent in Wokwi"]
        W1_MCU["board-esp32-c3-devkitm-1 (flasher_args.json / merged .bin)"]
        W1_GW["Private IoT Gateway ([[net.forward]] 13400 / 3496)"]
        W1_PC["PC: tools/bench_ota_server.py --doip-client"]
        W1_PC <-->|"DoIP TCP 13400 / TLS 3496"| W1_GW <-->|"Wokwi-GUEST"| W1_MCU
    end

    subgraph W2["Scenario W2: OtaMaster in Wokwi"]
        W2_MCU["board-esp32-c3-devkitm-1 (flasher_args.json / merged .bin)"]
        W2_PC["PC: bench_ota_server.py (HTTP 206 Range + UDP 13400 + --mock-ecu or W1 Bridge)"]
        W2_MCU <-->|"host.wokwi.internal"| W2_PC
    end

    subgraph W3["Scenario W3: Automated CI Smoke"]
        W3_CLI["wokwi-cli --scenario *.yaml (WOKWI_CLI_TOKEN env only)"]
        W3_MON["wait-serial / write-serial / RISC-V Stack Guard / Heap Monitoring"]
        W3_CLI --> W3_MON
    end
```

| Verification Item | Wokwi (`[WOKWI SIM]`) | Physical Silicon (`[REQUIRES HARDWARE HIL]`) |
|---|---|---|
| RISC-V ESP-IDF v5.4.5 boot, custom 4 MiB `partitions_4mb_dual_ota.csv`, `otadata` init | Yes (`flasher_args.json` / merged `.bin`) | Yes (regression check) |
| Dual-bank `ota_0` → `ota_1` write, `esp_ota_set_boot_partition()`, reboot, confirm & rollback | Yes (software/simulated flash) | Yes + power-cut durability |
| DoIP UDP `13400`, TCP `13400`, mbedTLS TCP `3496` framing & Wireshark `.pcap` capture | Yes (Private IoT Gateway; no ICMP) | Yes (real 2-node RF/SoftAP) |
| HTTP/HTTPS `206` Range-GET chunk streaming (`<= 1,024 B`) from PC server | Yes (`host.wokwi.internal`) | Yes |
| `vf_state` / `vf_prov` / `vf_ota` CLI (`USB_SERIAL_JTAG` serial or `UART0`) | Yes (JTAG debug uses `gdbServerPort`) | Yes (incl. hardware JTAG) |
| TWDT trip, RISC-V Stack Guard overflow trap, `esp_get_minimum_free_heap_size()` | Yes (with `sdkconfig.wokwi` `TWDT=15s`) | Yes (real-time 160 MHz margins) |
| Secure Boot V2 ROM signature check & XTS-AES-128 Flash Encryption | **No** | **Required** |
| Physical OTP eFuse `SECURE_VERSION` anti-rollback burn | **No** | **Required** |
| Physical Wi-Fi 4 RF throughput, SoftAP multi-node & brownout cut mid-erase/mid-`0x36` | **No** | **Required** |

---

## 5. Memory, Stack, Flash & Timing Budget Estimate `[STATIC REVIEW ONLY]`

### 5.1 4 MiB Flash Layout (Existing `partitions_4mb_dual_ota.csv`, NO `factory`/`test`)

| Partition | Offset | Size | Purpose |
|---|---|---|---|
| `bootloader` | `0x0000` | `64 KiB` | 2nd-stage bootloader (`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y`) |
| `partition_table` | `0x10000` | `4 KiB` | Custom table (Secure Boot V2 offset alignment) |
| `nvs` | `0x11000` | `24 KiB` | Wi-Fi config, TLS certs/keys, ECDSA pubkey, `0x27` key, campaign URL (`vf_prov`) |
| `otadata` | `0x17000` | `8 KiB` | Redundant 2-sector A/B slot state |
| `phy_init` | `0x19000` | `4 KiB` | RF calibration data |
| `ota_0` | `0x20000` | `1,792 KiB` | Bank A firmware |
| `ota_1` | `0x1E0000` | `1,792 KiB` | Bank B firmware (never erased when active) |
| `boot_nvm` | `0x3A0000` | `64 KiB` | `SafetySupervisor` CRC-32 boot health record |
| `nvs_keys` | `0x3B0000` | `4 KiB` | Encrypted NVS key partition (production `sdkconfig.prod`) |

### 5.2 Target SRAM & Erase Timing Budget (ESP32-C3: `400 KiB` SRAM total)

| Region / Operation | Budget Estimate | Constraint / Verification Plan |
|---|---|---|
| `vinfast_ota_core` + `SafetySupervisor` static RAM | `<= 8 KiB` | Verified `<= 4,096 B` each for `EcuOtaAgent`/`OtaMaster` (`static_assert`) |
| ESP-IDF Wi-Fi + lwIP + mbedTLS + HTTP client | `~120–160 KiB` | Single TLS session max; check via Wokwi Heap Monitoring + `esp_get_free_heap_size()` `[REQUIRES HARDWARE HIL]` |
| `vinfast_ota_task` + `console_repl` stacks | `6,144 B` + `4,096 B` | Check via Wokwi RISC-V Stack Guard + `uxTaskGetStackHighWaterMark()` `[REQUIRES HARDWARE HIL]` |
| Full `1,792 KiB` bank erase (`28 x 64 KiB` blocks) | `~4.2–6.0 s` (silicon) | `vTaskDelay(1)` per block + `supervisor_.tick()` + `NRC 0x78` every `2,000 ms` |
| Expected Flash `.bin` size (per role) | `~900–1,350 KiB` (`50–75%` of `1,792 KiB` slot) | Measured accurately via Docker `espressif/idf:v5.4.5` `idf.py size` after Phase 3 |

---

## 6. Threat, Safety & Failure-Mode Analysis (FMEA / STRIDE)

| ID | Risk / Failure Mode | Impact | Mitigation | Fallback / Verification |
|---|---|---|---|---|
| `RISK-101` | TCP fragmentation or coalesced `0x8002` ACK + `0x8001` DiagMsg corrupts DoIP reads | Protocol desync / campaign abort | Pure-C exact-length framing helper (`vf_doip_framing.c`) + bounded monotonic deadline | `TEST-105` (fragmented, coalesced, oversize, timeout) |
| `RISK-102` | `1,792 KiB` SPI flash erase exceeds `P2*` (`5,000 ms`) or trips TWDT (`500 ms` FTTI / `5 s` TWDT) | Mid-erase watchdog reset or master timeout | 64 KiB erase blocks + `vTaskDelay(1)` yield + mid-erase `NRC 0x78` every `2,000 ms` | `TEST-109` (host) + Wokwi/HIL WDT check |
| `RISK-103` | Accidental OTP eFuse `SECURE_VERSION` burn on bench DevKit | Irreversible bricking / OTP exhaustion | `CONFIG_VF_OTA_ALLOW_EFUSE_BURN=n` default; never call `esp_efuse_update_secure_version()` directly; separate `sdkconfig.prod` | `TEST-103` + `sdkconfig.defaults` vs `sdkconfig.prod` review |
| `RISK-104` | Hardcoded Wi-Fi password, TLS key, `0x27` secret, or `WOKWI_CLI_TOKEN` committed to git | Credential leak / ISO/SAE 21434 violation | All device secrets provisioned exclusively to NVS via `vf_prov`; `WOKWI_CLI_TOKEN` passed via env/CI secret only; adapter fails closed (`HAL_ERR_NOT_READY`) | Secret grep + `TEST-104` |
| `RISK-105` | Uninitialized / stale / concurrent bench vehicle state permits unsafe flash | Hazard if ported without real vehicle bus | `vf_vehicle_state_store` initializes `UNSAFE` (`VF_GEAR_UNKNOWN`, `hv_drive_active=1`, stale ts), mutex/`portMUX_TYPE` protected, requires explicit `vf_state safe` + `heartbeat` within `500 ms` | `TEST-107` |
| `RISK-106` | mbedTLS server + HTTP client simultaneous RAM spikes on single-core 400 KiB ESP32-C3 | Allocation failure / TLS abort | `EcuOtaAgent` (TLS server) and `OtaMaster` (HTTP client + TLS client) build as separate roles; single active TLS session; disable unneeded session tickets | `TEST-111` (`.map`/`size`) + Wokwi Heap Monitoring + HIL watermark |
| `RISK-107` | HTTP server ignores `Range` header and returns `200 OK` full `1.7 MiB` body | RAM overflow / flash corruption | `vf_http_range_helper.c` rejects non-`206`, invalid `Content-Range`, or length mismatch `> 1,024 B` immediately | `TEST-108` + `tools/bench_ota_server.py` |
| `RISK-108` | In-tree ESP-IDF `build/` files get picked up by `clang-format` in `scripts/verify_host.sh` | CI failure | Always build out-of-tree into gitignored `build/esp32c3-agent` and `build/esp32c3-master` | `scripts/verify_host.sh` |
| `RISK-109` | Wokwi default ~8 MHz virtual CPU cap makes ECDSA-P256 / TLS handshake trip `5 s` TWDT | False-positive watchdog reset in simulator | Set `CONFIG_ESP_TASK_WDT_TIMEOUT_S=15` inside **`sdkconfig.wokwi` only** (never loosening `sdkconfig.defaults` or `sdkconfig.prod`) | `TEST-113` (`sdkconfig.wokwi` review + Wokwi scenario) |
| `RISK-110` | Uploading a plain application `.bin` to Wokwi uses default bootloader/partition table | `otadata` / `ota_0` / `ota_1` missing; OTA crashes | Always reference `build/esp32c3-{agent,master}/flasher_args.json` in `wokwi.toml`; document `esptool merge_bin` / `idf.py merge-bin` for `wokwi.com` browser uploads | `TEST-113` |
| `RISK-111` | Placing two Wi-Fi ESP32-C3 boards in one Wokwi `diagram.json` breaks `[[net.forward]]` | Cannot reach DoIP TCP `13400`/`3496` from PC | Use isolated **Scenario W1** (`EcuOtaAgent`) and **Scenario W2** (`OtaMaster`) configs with `--doip-client` / `--mock-ecu` (or PC TCP bridge) | `TEST-113`, `TEST-114` |

---

## 7. Next Steps & RACI

| Phase | Deliverables | Primary Owner | Reviewer | Gate |
|---|---|---|---|---|
| Phase 1 | Updated `customer_kickoff.md` + `implementation_plan_esp32c3.md` (incl. Wokwi simulation tier) | `@Architect` + `@Safety_Security` | `@Firmware` + `@Hardware_Liaison` | **GATE 1** (current) |
| Phase 2 | Pure-C helper headers (`vf_doip_framing.h`, `vf_vehicle_state_store.h`, `vf_http_range_helper.h`), `vf_esp32c3_config.h`, strict `-Werror` compile checks | `@Architect` + `@Firmware` | `@Safety_Security` | **GATE 2** |
| Phase 3 | ESP-IDF v5.4.5 modular C11 adapters + `esp32c3_app/` (incl. `sdkconfig.defaults`, `sdkconfig.prod`, `sdkconfig.wokwi`, dual console) + mid-erase `NRC 0x78` + `wokwi/{agent,master}/` + `wokwi/scenarios/*.yaml` + `tools/bench_ota_server.py` (`--doip-client`, `--mock-ecu`) + Docker `espressif/idf:v5.4.5` cross-builds & `merge_bin` recipe | `@Firmware` + `@DevOps_Mfg` | `@Safety_Security` | Internal static review |
| Phase 4 | `test_esp32c3_helpers.cpp` (`TEST-105`, `107`, `108`, `109`), Python tests (`TEST-114`), `verify_host.sh` + Valgrind + `clang-tidy` + `cppcheck` | `@Validation` + `@DevOps_Mfg` | `@Safety_Security` | Verification proof |
| Phase 5 | `release_walkthrough_esp32c3.md` (exact `.elf`/`.map`/`idf.py size`, Wokwi W1/W2/W3 runbook + `merge_bin`, bench flashing & `vf_prov`/`vf_state` runbook, open HIL items) | `@Product_Release` | `@Safety_Security` + User | **GATE 3** |

---

## GATE 1
Reply **`APPROVE`** to lock this ESP32-C3 ESP-IDF v5.4.5 LTS + Wokwi simulation plan and begin **Phase 2** (contract headers & strict `-Werror` host compile checks).
