# WorkSpace_Antigravity — Production Embedded AI Team (`HYBRID`)

Production-ready workspace foundation for **Automotive** (ISO 26262, ASPICE, ISO/SAE 21434, AUTOSAR, UDS, CAN/CAN-FD, MISRA C/C++) and **IoT Edge** (ESP-IDF, Zephyr, FreeRTOS, TLS/mTLS, dual-bank A/B OTA, TinyML) embedded software orchestrated by a 9-specialist AI engineering team.

## Repository Layout

```text
.
├── AGENTS.md                                      # Always-on orchestrator rules, 9-role roster & GATE 1-3 workflow
├── .agents/
│   ├── environment.json                           # Repeatable cloud environment setup
│   └── skills/embedded-orchestrator/              # Progressive-disclosure skill pack & references
│       ├── SKILL.md
│       └── references/
│           ├── specialists.md                     # Full 9-specialist role cards
│           ├── stack-presets.md                   # Automotive ECU, IoT Node, Gateway/Zonal presets
│           ├── compliance-checklists.md           # ISO 26262 / 21434 / MISRA / PSA / OTA checklists
│           └── task-templates.md                  # 5 copy-ready task prompts
├── docs/
│   ├── templates/                                 # Customer kickoff, Phase 1 plan, Phase 5 walkthrough, MISRA deviation
│   └── prompt-pack/                               # Archived master prompt & CrewAI/AutoGen starter YAML
├── firmware/
│   ├── hal/include/hal/                           # C11/C17 ABI, vendor-SDK-free HAL contracts
│   ├── core/                                      # Deterministic C++17 SafetySupervisor (-fno-exceptions -fno-rtti, 0 heap)
│   └── adapters/target_stub/                      # Customer MCU/SDK adapter porting template
├── tests/                                         # Compile-only contract checks + GoogleTest/GMock fault-injection suite
├── scripts/verify_host.sh                         # Full host build, test, sanitizer, Valgrind & static-analysis gate
├── .clang-format / .clang-tidy                    # Formatting and static analysis rules
└── .github/workflows/host-ci.yml                  # Automated host verification CI workflow
```

## Quick Start (Host-First Verification)

```bash
bash scripts/verify_host.sh
```

`scripts/verify_host.sh` validates:
1. `AGENTS.md` size budget (`< 12,000` bytes) and `embedded-orchestrator` skill frontmatter/links.
2. `clang-format --dry-run --Werror` across `firmware/` and `tests/`.
3. Configure, build (`-Wall -Wextra -Wpedantic -Werror -Wconversion -Wsign-conversion -Wshadow`), and `ctest` execution across `host-debug` (GCC + ASan/UBSan), `host-release` (GCC), and `host-clang` (Clang).
4. `valgrind` full leak/error check on `test_safety_supervisor`.
5. `clang-tidy` (C++17 core) and `cppcheck` (C++17 core + C11 stub).
6. Static archive `size` summary (`.text`/`.data`/`.bss`).

## Starting a New Customer Project

1. Fill in `docs/templates/customer_kickoff_template.md` with target MCU/SoC, SDK version, RAM/Flash budgets, language standard, safety/security targets, and test tools.
2. Run through **Phase 1 (`GATE 1`)** -> **Phase 2 (`GATE 2`)** -> **Phases 3–4** -> **Phase 5 (`GATE 3`)** as defined in `AGENTS.md`.
3. Copy `firmware/adapters/target_stub/` to `firmware/adapters/<mcu_sdk>/` and implement the 4 HAL interfaces against verified vendor SDK headers. Keep core logic and HAL contracts MCU-agnostic.