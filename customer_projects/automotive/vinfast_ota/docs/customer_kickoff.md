# Customer Kickoff & Intake Form — `vinfast_ota`

Complete this form before starting **Phase 1 (`GATE 1`)**. Unknown items are explicitly marked `TBD` so `@Architect` and `@Safety_Security` treat them as tracked risks rather than silent assumptions.

| Field | Customer Value |
|---|---|
| **Product Name & Description** | `vinfast_ota` — 2-node Automotive FOTA Bench PoC combining **(A) Target ECU Flash Bootloader & UDS Reprogramming Agent** (`EcuOtaAgent`) and **(B) Vehicle OTA Master** (`OtaMaster`) |
| **Domain Profile** | `AUTOMOTIVE` (strict isolation from `platform_projects/iot/`; zero dependency on `iot_hal/hal_ota.h`) |
| **Target Production Volume** | `Prototype (<50)` — 2-node bench / HIL PoC (`[REQUIRES HARDWARE HIL]` for silicon validation) |
| **Target MCU / SoC & Rev** | `ESP32-C3` (32-bit single-core RISC-V up to 160 MHz, 400 KiB SRAM, 384 KiB ROM, 8 KiB RTC SRAM, 4 MiB Flash, Wi-Fi 4 802.11b/g/n, HW Crypto RNG/ECC/RSA/SHA-2/AES). Exact module / board revision (e.g., `ESP32-C3-MINI-1` vs DevKit): `TBD` |
| **SDK / RTOS / AUTOSAR Version** | **`ESP-IDF v5.4 LTS` (`v5.4.5`, verified via official `espressif/idf:v5.4.5` Docker image and GitHub tag `v5.4.5`) + `FreeRTOS`** (`B1` locked). Host-first core logic remains SDK-free |
| **Language Standard(s)** | `C11/C17` vendor-SDK-free HAL contracts + `C++17 (-fno-exceptions -fno-rtti)` deterministic core (0 heap in `firmware/core/`) |
| **Memory Budgets** | `Flash: 4 MiB (dual-bank ota_0 1,792 KiB + ota_1 1,792 KiB, boot_nvm 64 KiB, nvs_keys 4 KiB, NO factory/test partition for anti-rollback)` \| `Static RAM (core): <= 8 KiB (vs 400 KiB total SRAM)` \| `Stack: <= 512 B host fn (-Wstack-usage=512); vinfast_ota_task 6,144 B, console_repl 4,096 B on ESP32-C3` \| `Heap: 0 B in RT/safety core` |
| **Safety Target** | `QM on ESP32-C3 silicon` (non-AEC-Q100, no lockstep core, no ECC RAM/Flash); **architecture ready for ISO 26262 `ASIL-B`** (`FTTI: 500 ms` watchdog via `SafetySupervisor`, CRC-32 boot health NVM, atomic A/B switch + auto-rollback, Vehicle Safe Preconditions) |
| **Security & OTA Target** | **Bench Safe default (`B4` locked):** `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y`, `CONFIG_ESP_BROWNOUT_DET=y`, `CONFIG_ESP_TASK_WDT_EN=y`, `CONFIG_VF_OTA_ALLOW_EFUSE_BURN=n` (zero accidental OTP eFuse burns on dev boards). **Separate `sdkconfig.prod`:** ESP32-C3 Secure Boot V2, Flash Encryption (XTS-AES-128), NVS Encryption, OTP eFuse Anti-Rollback (`CONFIG_BOOTLOADER_APP_ANTI_ROLLBACK=y`), mandatory DoIP over TLS TCP `3496` (`DeniedRequiresTLS 0x07` on `13400`), UDS `0x27` lockout + extensible `0x29` hook |
| **Coding Standard & Analyzers** | `MISRA C:2012/2023` & `MISRA C++:2023` discipline, `clang-format`, `clang-tidy`, `cppcheck`, `valgrind` (Helix QAC/QACPP: `TBD`) |
| **Connectivity / Bus Protocols** | **DoIP only (`ISO 13400-2:2019`, protocol v`0x03`/inv `0xFC`) over Wi-Fi** carrying **UDS (`ISO 14229-1`)** (`0x10`, `0x27`/`0x29`, `0x31`, `0x34`/`0x36`/`0x37`, `0x11`, `0x3E`). **No physical CAN / CAN-FD bus.** **`B2` locked:** flexible Kconfig/NVS Wi-Fi (supports external Router STA or `OtaMaster` SoftAP + `EcuOtaAgent` STA), mbedTLS/ESP-TLS TCP `3496` (certs/keys in NVS, 0 secrets in git) + bench TCP `13400` switch for initial bring-up |
| **Campaign Source & Vehicle State** | **`B3` locked:** `OtaMaster` streams `manifest.bin` (120 B) + firmware chunks (`<= 1,024 B`) via **HTTP/HTTPS Range-GET (`esp_http_client`)** from local PC bench server. `vf_hal_vehicle_state_if_t` driven by **USB-Serial/JTAG console CLI (`esp_console_new_repl_usb_serial_jtag`)**, defaulting fail-closed (`UNSAFE`), leaving `GPIO2`/`GPIO8`/`GPIO9` and `GPIO11`–`GPIO17` untouched |
| **Power / Thermal / EMC** | `Brownout detector enabled on ESP32-C3`; Vehicle LV battery precondition `12000–16000 mV` (via `vf_hal_vehicle_state_if_t`); physical thermal/EMC grade & automotive qualification: `TBD` (ESP32-C3 is bench PoC only) |
| **Host Test Framework** | `Google Test + GMock` (2-node Host Loopback E2E + pure-C helper tests + fault-injection), `pytest` (MCP tests), `ASan/UBSan` (`host-debug`), `Valgrind` (`host-release`) |
| **Wokwi Simulation Tier** | **`wokwi.com` / Wokwi for VS Code / `wokwi-cli`:** `board-esp32-c3-devkitm-1` (`4 MiB` flash loaded via ESP-IDF `flasher_args.json` for VS Code/`wokwi-cli`, or merged `.bin` via `idf.py merge-bin` for `wokwi.com` browser upload); `Wokwi-GUEST` virtual AP + Private IoT Gateway (`host.wokwi.internal` outgoing, `[[net.forward]]` incoming DoIP TCP `13400`/`3496`, max 1 Wi-Fi board per `diagram.json`); dual console (`USB_SERIAL_JTAG` without `$serialMonitor` pins or `UART0` via `sdkconfig.wokwi`). Covers RISC-V core, SPI Flash A/B OTA, Wi-Fi/lwIP/TCP/UDP + `.pcap`, TWDT, RISC-V Stack Guard, RNG/SHA/AES/RSA; Secure Boot V2, Flash Encryption, OTP eFuse burn, and physical brownout remain `[REQUIRES HARDWARE HIL]` |
| **Target Debug & HIL Equipment** | `USB Serial/JTAG` / `OpenOCD` (`TBD` exact bench setup; external HIL rig / traffic generator: `TBD`); Wokwi `gdbServerPort` / `rfc2217ServerPort` available for pre-silicon debug |
| **Target Milestones & Deadline** | `A-sample: TBD | B-sample: TBD | C-sample: TBD | SOP: TBD` |

## Existing Workspace Inputs

- [ ] Reference schematics / pin-mux spreadsheet attached (`TBD` — reserve `GPIO2`, `GPIO8`, `GPIO9` strapping and `GPIO11`–`GPIO17` internal flash)
- [x] Datasheet / TRM / SDK headers verified (`ESP-IDF v5.4.5` headers verified online via `raw.githubusercontent.com/espressif/esp-idf/v5.4.5/`; official `espressif/idf:v5.4.5` Docker manifest verified available)
- [ ] DBC / ARXML / UDS diagnostic matrix / cloud telemetry schema attached (`TBD` — PoC RIDs defined as configurable constants in `vf_uds_config.h`)
- [x] Partition table / bootloader layout drafted (`firmware/adapters/esp32c3_espidf/partitions_4mb_dual_ota.csv`, 4 MiB dual-bank, NO `factory`/`test`)
- [x] Existing CI / quality gates / test reports linked (`scripts/verify_host.sh` + `.github/workflows/host-ci.yml`, PR #4 merged at `7a202ca`)
