---
name: automotive-engineering
description: >-
  Use when working on Automotive ECU firmware, AUTOSAR, ISO 26262, ASPICE
  SWE.1-SWE.6, ISO/SAE 21434, MISRA C/C++, CAN/CAN-FD, UDS (ISO 14229),
  SOME/IP, or projects under platform_projects/automotive/ and
  customer_projects/automotive/.
---

# Automotive Domain Engineering

Apply this skill alongside root `AGENTS.md` and `embedded-orchestrator` when working inside `platform_projects/automotive/` or `customer_projects/automotive/<project>/`.

## Domain Layout & HAL Contract

- Platform baseline: `platform_projects/automotive/`
- Customer engagements: `customer_projects/automotive/<project>/` (created via `bash scripts/new_customer_project.sh automotive <project_name>`)
- Domain HAL contract: `automotive_hal/hal_can.h` (C11/C17 ABI, bounded classic CAN 8 B / CAN-FD 64 B, mandatory transmit/receive timeouts, ID & BRS validation via `hal_can_frame_is_valid()`).
- Cross-domain core: `shared/firmware/hal/` and `shared/firmware/core/` (`SafetySupervisor`).
- **Strict isolation:** Never include or link anything from `platform_projects/iot/` or another customer project.

## Role Ownership & Tooling

| Deliverable | Primary Owner | Reviewer | Tooling / Plugins |
|---|---|---|---|
| HARA, Safety Goals, FSC/TSC, FTTI | `@Automotive` | `@Safety_Security` | `egm` (Elephant draft → Goldfish cold review before `GATE 1`) |
| TARA, SecOC, HSM, Secure Boot | `@Safety_Security` | `@Architect` | `egm` Goldfish adversarial review, `embedded-workspace-mcp` |
| Pin-mux, clock tree, crystal, EMC, AEC-Q | `@Hardware_Liaison` | `@Firmware` | Verified TRM/schematic only (Zero Hallucination) |
| CAN/UDS/DTC/E2E core & MCAL adapters | `@Firmware` | `@Validation` | `superpowers:test-driven-development`, `egm-lite` |
| Host & HIL verification | `@Validation` | `@Safety_Security` | GoogleTest/GMock, Valgrind, CAPL / `python-can`, Vector CANoe |

## Verification & HIL Checklist

- [ ] Strict C11/C++17 compile (`-Wall -Wextra -Wpedantic -Werror -Wconversion -Wsign-conversion -Wshadow`, GCC `-Wstack-usage=512`, C++ `-fno-exceptions -fno-rtti`).
- [ ] `bash scripts/verify_host.sh` passes (`[VERIFIED BY COMMAND]`).
- [ ] Zero fabricated register addresses, DIDs, NRCs, or unverified ISO sub-clause numbers.
- [ ] Unavoidable MISRA deviations recorded using `docs/templates/misra_deviation_template.md`.
- [ ] Target ECU items (`Trace32`, `Helix QAC/QACPP`, `CANoe`, physical bus/EMC/thermal tests) explicitly tagged `[REQUIRES HARDWARE HIL]`.
