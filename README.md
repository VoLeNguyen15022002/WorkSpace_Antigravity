# WorkSpace_Antigravity — Production Embedded AI Team (`HYBRID`)

Production workspace for **Automotive** (ISO 26262, ASPICE SWE.1–SWE.6, ISO/SAE 21434, AUTOSAR, UDS, CAN/CAN-FD, MISRA C/C++) and **IoT Edge** (ESP-IDF, Zephyr, FreeRTOS, MQTT/CoAP/LwM2M, TLS/mTLS, dual-bank A/B OTA, TinyML), orchestrated by a 9-specialist AI team with **Elephant-Goldfish Model (`egm`)** design-first review and a read-only **Stdio MCP server**.

## Repository Layout

```text
.
├── AGENTS.md                                      # Always-on orchestrator rules, isolation, EGM/MCP & GATE 1-3 (<12 KB)
├── .agents/
│   ├── environment.json                           # Repeatable cloud environment setup
│   ├── plugins/embedded-workspace-mcp/            # Read-only Python 3.12 stdlib Stdio MCP server (4 tools, 0 secrets)
│   └── skills/
│       ├── embedded-orchestrator/                 # 9 role cards, presets, checklists, EGM/MCP matrix, task briefs
│       ├── automotive-engineering/                # Automotive domain skill
│       └── iot-edge-engineering/                  # IoT Edge domain skill
├── docs/
│   ├── templates/                                 # Kickoff, Plan, Walkthrough, MISRA deviation, MCP integration guide
│   └── prompt-pack/                               # Archived master prompt & CrewAI/AutoGen starter YAML
├── shared/                                        # Cross-domain MCU-agnostic core
│   ├── firmware/{hal,core,adapters/target_stub}/  # C11 HAL contracts, C++17 SafetySupervisor, target porting stub
│   └── tests/                                     # Contract checks, GMock HAL mocks, GTest & MCP pytest suites
├── platform_projects/                             # Two strictly isolated domains
│   ├── automotive/                                # hal_can.h, docs, firmware/{hal,core,adapters}/, tests/
│   └── iot/                                       # hal_ota.h, docs, firmware/{hal,core,adapters}/, tests/
├── customer_projects/                             # Same format as platform_projects/
│   ├── automotive/_template/                      # Auto-skipped by CMake; scaffolded via new_customer_project.sh
│   └── iot/_template/
├── scripts/
│   ├── verify_host.sh                             # Full build, test, Valgrind, clang-tidy, cppcheck, MCP & scaffold gate
│   └── new_customer_project.sh                    # Creates customer_projects/<domain>/<name>/ safely
├── CMakeLists.txt / CMakePresets.json             # Super-build across shared/, platform_projects/, customer_projects/
├── .clang-format / .clang-tidy                    # Formatting and static analysis rules
└── .github/workflows/host-ci.yml                  # Automated host verification CI workflow
```

## Quick Start

```bash
# Run full host verification gate (governance, format, 3 CMake presets, GTest, Valgrind, clang-tidy, cppcheck, MCP pytest, scaffold test, size)
bash scripts/verify_host.sh

# Create a new customer project (domain: automotive | iot)
bash scripts/new_customer_project.sh automotive demo_ecu
bash scripts/new_customer_project.sh iot demo_sensor
```

## Plugins & Elephant-Goldfish Model (`egm`)

- **Connected plugins — Core, Cloud & Mobile:** `superpowers`, `github`, `google-cloud-agy-remote-beta` (IoT/telematics backend, Maps/GPS), `android-cli-plugin` (companion apps & AAOS).
- **Connected plugins — R&D, Sensing & Med-IoT (on-demand):** `scientific-literature` (TinyML/BMS/CAN-IDS/spec PDF extraction & Med-IoT incl. `openfda-database`), `chemistry` (EV BMS electrolyte/off-gas & gas sensors), `genomics` (bio-IoT / diagnostics), `science-overview` (discovery).
- **Workspace MCP plugin:** `.agents/plugins/embedded-workspace-mcp/` (`list_workspace_projects`, `check_memory_footprint`, `audit_traceability`, `check_governance_hygiene`).
- **EGM (`google/elephant-goldfish-model`):** Enable `egm` from the Antigravity Plugins UI (or run `agy plugin install https://github.com/google/elephant-goldfish-model` on Desktop/CLI). Never copy only EGM's `skills/` directory manually. Use Elephant (`egm-brainstorm`/`egm-draft`) → Goldfish (`egm-review`/`egm-resolve`) before `GATE 1`, `egm-review-loop` for document/spec review loops, and `egm-drift-report` before `GATE 3`.
- **Graphify (`graphify`):** Enable the official hosted plugin from the Antigravity Plugins UI (or `agy plugin install https://github.com/Graphify-Labs/graphify-antigravity`, Streamable HTTP MCP `https://api.graphify.com/mcp`; verify `resolved: semantic` & snapshot freshness), or install the separate local CLI `graphify-mcp` (`uv tool install "graphifyy[mcp]"`). Used for codebase knowledge graph discovery, blast-radius analysis, isolation audits, and PR impact review.

## Starting a New Customer Project

1. Run `bash scripts/new_customer_project.sh <automotive|iot> <project_name>`.
2. Fill in `customer_projects/<domain>/<project_name>/docs/customer_kickoff.md`.
3. Follow **Phase 1 (`GATE 1`)** → **Phase 2 (`GATE 2`)** → **Phases 3–4** → **Phase 5 (`GATE 3`)** per `AGENTS.md`.
4. Copy `shared/firmware/adapters/target_stub/` into your project's `firmware/adapters/<mcu_sdk>/` and implement against verified vendor SDK headers.