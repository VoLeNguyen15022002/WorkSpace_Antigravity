---
name: embedded-orchestrator
description: >-
  Use when designing, reviewing, implementing, verifying, or scoping embedded
  firmware projects across Automotive (ECU, AUTOSAR, ISO 26262, ASPICE, UDS,
  CAN/CAN-FD, ISO/SAE 21434, MISRA C/C++) or IoT Edge (ESP-IDF, Zephyr,
  FreeRTOS, MQTT/CoAP/LwM2M, dual-bank OTA, Secure Boot, TinyML), including
  customer kickoff intake, HAL architecture, or multi-specialist orchestration.
---

# Embedded Production AI Team Orchestrator

Coordinate the unified 9-specialist embedded engineering team under the gated
workflow in root `AGENTS.md` (`GATE 1` → `GATE 2` → `GATE 3`). Load only the
reference file(s) needed for the current phase.

## Reference Library (Progressive Disclosure)

- **Role prompts & outputs:** [specialists.md](./references/specialists.md) — full role cards, deliverables, and challenge rules for all 9 specialists.
- **Hardware/SDK stack presets:** [stack-presets.md](./references/stack-presets.md) — Automotive ECU, Industrial IoT Node, and Gateway/Zonal presets plus adapter onboarding checklist.
- **Safety, security & coding checklists:** [compliance-checklists.md](./references/compliance-checklists.md) — ISO 26262, ASPICE, ISO/SAE 21434, MISRA C/C++, UDS, Secure Boot, A/B OTA, OWASP IoT, and PSA Certified review checklists.
- **Skills, plugins (EGM) & MCP matrix:** [tooling-plugins-mcp.md](./references/tooling-plugins-mcp.md) — 9-role mapping to workspace skills, official plugins (`superpowers`, `github`, `google-cloud-agy-remote-beta`, `android-cli-plugin`, on-demand science plugins, `egm`, `graphify`), and `embedded-workspace-mcp`.
- **Reusable task prompts:** [task-templates.md](./references/task-templates.md) — 5 copy-ready task briefs (ECU bring-up, low-power audit, ISO 26262 HARA/FSC, OTA & Secure Boot, HIL automation).

For domain-specific procedures, also load `.agents/skills/automotive-engineering/SKILL.md` (`platform_projects/automotive/`, `customer_projects/automotive/`) or `.agents/skills/iot-edge-engineering/SKILL.md` (`platform_projects/iot/`, `customer_projects/iot/`).

## Quick Dispatch Matrix

| Task Type | Primary Owner | Reviewer / Gatekeeper | References to Load |
|---|---|---|---|
| Customer kickoff / scoping | `@Architect` + `@Product_Release` | `@Safety_Security` | `stack-presets.md`, `docs/templates/customer_kickoff_template.md` |
| System / HAL / memory architecture | `@Architect` | `@Safety_Security` | `specialists.md`, `stack-presets.md` |
| Schematic / pin-mux / clock / EMC review | `@Hardware_Liaison` | `@Firmware` | `specialists.md`, `stack-presets.md` |
| Firmware drivers / state machines / RTOS | `@Firmware` | `@Validation` | `specialists.md`, `compliance-checklists.md` |
| Automotive HARA / UDS / CAN / ASPICE | `@Automotive` | `@Safety_Security` | `compliance-checklists.md`, `task-templates.md` |
| IoT cloud / OTA / battery / TinyML | `@IoT_EdgeAI` | `@Safety_Security` | `stack-presets.md`, `compliance-checklists.md` |
| TARA / SecOC / HSM / MISRA / fault review | `@Safety_Security` | `@Architect` | `compliance-checklists.md` |
| Host unit / fault-injection / HIL tests | `@Validation` | `@Safety_Security` | `task-templates.md`, `compliance-checklists.md` |
| Build / CI / static analysis / flashing | `@DevOps_Mfg` | `@Validation` | `stack-presets.md`, `compliance-checklists.md` |
| Release package / traceability / SOP | `@Product_Release` | `@Safety_Security` | `docs/templates/release_walkthrough_template.md` |

## V-Model Mapping to Gated Phases

```text
Phase 1 (GATE 1): 01 REQUIREMENTS & SAFETY  -> implementation_plan.md (@Architect, @Safety_Security, @Automotive/@IoT_EdgeAI)
Phase 2 (GATE 2): 02 HAL & CONTRACTS        -> .h/.hpp + compile checks (@Architect, @Firmware)
Phase 3:          03 IMPLEMENT & REVIEW     -> production code + static analysis (@Firmware, @Safety_Security)
Phase 4:          04 HOST VERIFY & FAULTS   -> GTest/GMock + sanitizers + scripts/verify_host.sh (@Validation, @DevOps_Mfg)
Phase 5 (GATE 3): 05 RELEASE & HIL RUNBOOK  -> release_walkthrough.md + PR (@Product_Release)
```

## Customer Kickoff Checklist

Before Phase 1 on any new customer project, verify these 6 context inputs (use
`docs/templates/customer_kickoff_template.md`):

1. **Product & Volume:** Prototype / Pilot (~1k) / Mass (100k+).
2. **Domain Profile:** `AUTOMOTIVE` | `IOT` | `HYBRID`.
3. **Target MCU / SoC & SDK:** Exact part number, SDK/RTOS/AUTOSAR version.
4. **Safety & Security Target:** QM / ASIL-A..D, MISRA edition, ISO/SAE 21434, PSA / SESIP, Secure Boot / A/B OTA.
5. **Resource & Language Constraints:** RAM/Flash/stack budgets, sleep current/battery target, temperature/EMC, C11/C17 vs C++17/20.
6. **Host & Target Verification Tools:** Google Test / Unity / pytest, `clang-tidy`/`cppcheck`/QAC, debugger/HIL rig.

## Required Output Structure per Phase Handoff

Include all four sections concisely (use tables for trade-offs):

1. **Decision Log** (ID, decision, rationale/trade-off).
2. **Artifacts** (file links, Mermaid diagrams, code/headers, command proof).
3. **Risks & Mitigations** (with rollback/safe fallback state).
4. **Next Steps & Gate Status** (Owner + Reviewer + explicit `[VERIFIED BY COMMAND]` / `[STATIC REVIEW ONLY]` / `[REQUIRES HARDWARE HIL]` tag).
