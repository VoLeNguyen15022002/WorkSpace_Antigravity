# Customer Kickoff & Intake Form

Complete this form before starting **Phase 1 (`GATE 1`)**. Leave unknown items explicitly marked `TBD` so `@Architect` and `@Safety_Security` treat them as tracked risks rather than silent assumptions.

| Field | Customer Value |
|---|---|
| **Product Name & Description** | `[e.g., 48V Smart BMS / Industrial LoRaWAN Vibration Node]` |
| **Domain Profile** | `[AUTOMOTIVE | IOT | HYBRID]` |
| **Target Production Volume** | `[Prototype (<50) | Pilot (~1k) | Mass (100k+)]` |
| **Target MCU / SoC & Rev** | `[Exact part number & silicon revision, or TBD]` |
| **SDK / RTOS / AUTOSAR Version** | `[e.g., ESP-IDF v5.x / Zephyr 3.x / Classic AUTOSAR 4.4 / FreeRTOS]` |
| **Language Standard(s)** | `[C11/C17 | C++17/20 (-fno-exceptions -fno-rtti) | Rust]` |
| **Memory Budgets** | `Flash: [___ KiB/MiB] | Static RAM: [___ KiB] | Stack per task: [___ B] | Heap: [0 B in RT/safety]` |
| **Safety Target** | `[QM | ASIL-A | ASIL-B | ASIL-C | ASIL-D | FTTI: ___ ms]` |
| **Security & OTA Target** | `[ISO/SAE 21434 | PSA Level ___ | SESIP | Secure Boot | Flash Enc | A/B Anti-Rollback OTA]` |
| **Coding Standard & Analyzers** | `[MISRA C:2012/2023 | MISRA C++:2023 | Helix QAC | clang-tidy | cppcheck]` |
| **Connectivity / Bus Protocols** | `[CAN/CAN-FD | LIN | UDS (ISO 14229) | Ethernet/SOME/IP | MQTT | CoAP | LwM2M | BLE | LoRaWAN]` |
| **Power / Thermal / EMC** | `[Sleep: ___ µA | Battery: ___ mAh / ___ yr | Temp: -40..+___°C | AEC-Q / EMC standard]` |
| **Host Test Framework** | `[Google Test + GMock (default) | Unity/Ceedling | pytest]` |
| **Target Debug & HIL Equipment** | `[Trace32 | OpenOCD | J-Link | Vector CANoe/VT | dSPACE | None yet]` |
| **Target Milestones & Deadline** | `[A-sample: ____ | B-sample: ____ | C-sample: ____ | SOP: ____]` |

## Existing Workspace Inputs

- [ ] Reference schematics / pin-mux spreadsheet attached
- [ ] Datasheet / TRM / SDK headers available in repo
- [ ] DBC / ARXML / UDS diagnostic matrix / cloud telemetry schema attached
- [ ] Partition table / linker script / bootloader layout attached
- [ ] Existing CI / quality gates / test reports linked
