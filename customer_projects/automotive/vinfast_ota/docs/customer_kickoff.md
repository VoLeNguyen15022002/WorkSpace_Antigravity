# Customer Kickoff & Intake Form — `vinfast_ota`

Complete this form before starting **Phase 1 (`GATE 1`)**. Unknown items are explicitly marked `TBD` so `@Architect` and `@Safety_Security` treat them as tracked risks rather than silent assumptions.

| Field | Customer Value |
|---|---|
| **Product Name & Description** | `vinfast_ota` — 2-node Automotive FOTA Bench PoC combining **(A) Target ECU Flash Bootloader & UDS Reprogramming Agent** (`EcuOtaAgent`) and **(B) Vehicle OTA Master** (`OtaMaster`) |
| **Domain Profile** | `AUTOMOTIVE` (strict isolation from `platform_projects/iot/`; zero dependency on `iot_hal/hal_ota.h`) |
| **Target Production Volume** | `Prototype (<50)` — 2-node bench / HIL PoC (`[REQUIRES HARDWARE HIL]` for silicon validation) |
| **Target MCU / SoC & Rev** | `ESP32-C3` (32-bit single-core RISC-V up to 160 MHz, 400 KiB SRAM, 384 KiB ROM, 8 KiB RTC SRAM, 4 MiB Flash, Wi-Fi 4 802.11b/g/n, HW Crypto RNG/ECC/RSA/SHA-2/AES). Exact module / board revision (e.g., `ESP32-C3-MINI-1` vs DevKit): `TBD` |
| **SDK / RTOS / AUTOSAR Version** | `ESP-IDF v5.3 / v5.4 LTS` + `FreeRTOS` (target adapter `[REQUIRES HARDWARE HIL]`). Host-first logic remains SDK-free |
| **Language Standard(s)** | `C11/C17` vendor-SDK-free HAL contracts + `C++17 (-fno-exceptions -fno-rtti)` deterministic core (0 heap in `firmware/core/`) |
| **Memory Budgets** | `Flash: 4 MiB (dual-bank ota_0 1,792 KiB + ota_1 1,792 KiB, NO factory/test partition for anti-rollback)` \| `Static RAM (core): <= 8 KiB (vs 400 KiB total SRAM)` \| `Stack: <= 512 B host fn (-Wstack-usage=512); 4,096 B target task [REQUIRES HARDWARE HIL]` \| `Heap: 0 B in RT/safety core` |
| **Safety Target** | `QM on ESP32-C3 silicon` (non-AEC-Q100, no lockstep core, no ECC RAM/Flash); **architecture ready for ISO 26262 `ASIL-B`** (`FTTI: 500 ms` watchdog via `SafetySupervisor`, CRC-32 boot health NVM, atomic A/B switch + auto-rollback, Vehicle Safe Preconditions) |
| **Security & OTA Target** | **ISO/SAE 21434** aligned: ESP32-C3 Secure Boot V2, Flash Encryption (XTS-AES-128), eFuse Anti-Rollback (`CONFIG_BOOTLOADER_APP_ANTI_ROLLBACK` + `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`), DoIP over TLS TCP `3496` (`DeniedRequiresTLS` `0x07` option on port `13400`), UDS `0x27` SecurityAccess lockout + extensible `0x29` Authentication hook |
| **Coding Standard & Analyzers** | `MISRA C:2012/2023` & `MISRA C++:2023` discipline, `clang-format`, `clang-tidy`, `cppcheck`, `valgrind` (Helix QAC/QACPP: `TBD`) |
| **Connectivity / Bus Protocols** | **DoIP only (`ISO 13400-2:2019`, protocol v`0x03`/inv `0xFC`) over Wi-Fi** (UDP `13400` discovery, TCP `13400` bench / TLS TCP `3496` secured) carrying **UDS (`ISO 14229-1`)** (`0x10`, `0x27`/`0x29`, `0x31`, `0x34`/`0x36`/`0x37`, `0x11`, `0x3E`). **No physical CAN / CAN-FD bus.** Wi-Fi topology (SoftAP vs external router): `TBD` |
| **Power / Thermal / EMC** | `Brownout detector enabled on ESP32-C3`; Vehicle LV battery precondition `12000–16000 mV` (via `vf_hal_vehicle_state_if_t`); physical thermal/EMC grade & automotive qualification: `TBD` (ESP32-C3 is bench PoC only) |
| **Host Test Framework** | `Google Test + GMock` (2-node Host Loopback E2E + fault-injection), `pytest` (MCP tests), `ASan/UBSan` (`host-debug`), `Valgrind` (`host-release`) |
| **Target Debug & HIL Equipment** | `USB Serial/JTAG` / `OpenOCD` (`TBD` exact bench setup; external HIL rig / traffic generator: `TBD`) |
| **Target Milestones & Deadline** | `A-sample: TBD | B-sample: TBD | C-sample: TBD | SOP: TBD` |

## Existing Workspace Inputs

- [ ] Reference schematics / pin-mux spreadsheet attached (`TBD` — reserve `GPIO2`, `GPIO8`, `GPIO9` strapping and `GPIO11`–`GPIO17` internal flash)
- [ ] Datasheet / TRM / SDK headers available in repo (`TBD` — ESP-IDF v5.3/v5.4 LTS not yet installed in this cloud VM)
- [ ] DBC / ARXML / UDS diagnostic matrix / cloud telemetry schema attached (`TBD` — PoC RIDs defined as configurable constants in Phase 2)
- [ ] Partition table / linker script / bootloader layout attached (4 MiB baseline drafted in `docs/implementation_plan.md`)
- [x] Existing CI / quality gates / test reports linked (`scripts/verify_host.sh` + `.github/workflows/host-ci.yml`)
