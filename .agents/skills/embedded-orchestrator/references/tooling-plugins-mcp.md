# Agent Tooling: Skills, Plugins (incl. EGM) & MCP Matrix

Use this reference to route each specialist role to the right Antigravity skills, connected plugins, and MCP tools. Activate specialized R&D/science plugins **on demand** only when the customer/task scope requires them so routine firmware tasks stay lean.

---

## 1. 9-Role → Skill → Plugin → MCP Dispatch Matrix

| Role | Workspace Skills (`.agents/skills/`) | Official Plugins (Connected + EGM) | MCP / CLI Tools |
|---|---|---|---|
| `@Architect` | `embedded-orchestrator`, `automotive-engineering` / `iot-edge-engineering` | **`egm`** (Elephant draft + Goldfish review), `superpowers` (`brainstorming`, `writing-plans`), `scientific-literature` (on-demand spec/PDF extraction), `science-overview` (on-demand) | `embedded-workspace-mcp` (`list_workspace_projects`, `audit_traceability`), optional `context7` |
| `@Firmware` | `automotive-engineering` / `iot-edge-engineering` | **`egm`** (`egm-lite`, drift check), `superpowers` (`test-driven-development`, `systematic-debugging`), `scientific-literature` (`arxiv`/`paper-processing` on-demand for algorithm papers) | `embedded-workspace-mcp` (`check_memory_footprint`) |
| `@Hardware_Liaison` | `embedded-orchestrator` (`stack-presets.md`) | `chemistry` (EV BMS electrolyte/off-gas & chemical/gas sensor analytes, on-demand), `scientific-literature` (`paper-processing` for datasheet/app-note decomposition, on-demand); optional catalog: `robotics-hardware-design`, `cad` | Verified datasheet/TRM under `docs/` |
| `@Automotive` | `automotive-engineering` | **`egm`** (Goldfish spec audit), `android-cli-plugin` (AAOS companion/IVI), `google-cloud-agy-remote-beta` (telematics backend & Maps/GPS), `scientific-literature` (`arxiv`/`openalex` for BMS/CAN-IDS/safety R&D), `chemistry` (EV battery/gas analytes) | `embedded-workspace-mcp` (`audit_traceability`), optional `atlassian-twg-cli` / `linear` |
| `@IoT_EdgeAI` | `iot-edge-engineering` | `google-cloud-agy-remote-beta` (Cloud Run, Firestore, Auth, Maps/GPS), `android-cli-plugin` (BLE/Wi-Fi companion app), **`egm`**, `scientific-literature` (`arxiv`/`dataset-curator`/`paper-processing` for TinyML; `pubmed`/`clinical-trials` for Med-IoT), `chemistry` (gas/env sensors & `openfda-database` for medical devices), `genomics` (bio-IoT / point-of-care diagnostics, on-demand), `science-overview` | `embedded-workspace-mcp`, optional `grafana-cloud-mcp` |
| `@Safety_Security` | `embedded-orchestrator` (`compliance-checklists.md`) | **`egm`** (Goldfish adversarial review), `superpowers` (`requesting-code-review`, `verification-before-completion`), `chemistry` (`openfda-database` for Med-IoT FDA 510(k)/recalls, on-demand), `scientific-literature` (`pubmed`/safety literature, on-demand) | `embedded-workspace-mcp` (`check_governance_hygiene`, `audit_traceability`), optional `deep-review` / `sonarqube` |
| `@Validation` | `automotive-engineering` / `iot-edge-engineering` | `superpowers` (`test-driven-development`, `systematic-debugging`, `verification-before-completion`), `scientific-literature` (`dataset-curator` for benchmark extraction, on-demand) | `embedded-workspace-mcp` (`audit_traceability`), GoogleTest/GMock, Valgrind, `pytest` |
| `@DevOps_Mfg` | `embedded-orchestrator` | `github` (`gh` PR/Actions/releases), `superpowers` (`using-git-worktrees`, `finishing-a-development-branch`), `google-cloud-agy-remote-beta` (cloud CI/deployment for IoT) | `embedded-workspace-mcp` (`check_memory_footprint`, `check_governance_hygiene`), `scripts/verify_host.sh` |
| `@Product_Release` | `embedded-orchestrator` | `github` (PR/release notes), **`egm`** (drift check before `GATE 3`), `scientific-literature` (`clinical-trials`/`pubmed` for Med-IoT regulatory claims, on-demand), `chemistry` (`openfda-database` recalls/clearances, on-demand) | `embedded-workspace-mcp` (`list_workspace_projects`, `audit_traceability`) |

---

## 2. Elephant-Goldfish Model (`egm`) Integration

- **Install officially (never copy raw `skills/` alone — EGM skills read reviewer personas and standards from the plugin root):**
  - Antigravity App / Cloud: Connect the `egm` plugin card in the Plugins UI (or chat card). Start a **new conversation** after connecting so `/egm` skills load.
  - Antigravity CLI / Desktop:
    ```bash
    agy plugin install https://github.com/google/elephant-goldfish-model
    ```
- **How EGM maps to our 5 gated phases:**
  - **Phase 1 (before `GATE 1`):** `@Architect` runs as **Elephant** (`/egm` → `egm-brainstorm` / `egm-draft`) to draft `implementation_plan.md`; then **Goldfish** (`egm-review` in fresh zero-context subagents) and `@Safety_Security` challenge assumptions, followed by `egm-resolve`.
  - **Phases 2–4:** Use `superpowers` (`test-driven-development`, `systematic-debugging`, `verification-before-completion`) plus `egm-lite` for small scoped iterations or refactors.
  - **Phase 5 (before `GATE 3`):** Run EGM drift check between the approved design doc and checked-in code alongside `embedded-workspace-mcp` (`audit_traceability`, `check_memory_footprint`).
- **Fallback:** If a session does not have `egm` connected, `AGENTS.md` gates still apply directly without faking a cold review in the same context.

---

## 3. Complete Plugin Inventory

| Plugin | Status | Embedded Use Case | Activation Mode |
|---|---|---|---|
| `superpowers` | Connected | Brainstorming, planning, TDD, systematic debugging, worktrees, code review, verification-before-completion | Always applicable |
| `github` | Connected | `gh` PRs, code reviews, GitHub Actions CI debugging, releases | Always applicable |
| `google-cloud-agy-remote-beta` | Connected | IoT/telematics cloud backend (Cloud Run, Firestore, Firebase Auth, Maps/GPS fleet tracking) | On-demand (cloud/fleet/GPS scope) |
| `android-cli-plugin` | Connected | Android companion apps (BLE/Wi-Fi provisioning) & AAOS infotainment validation | On-demand (mobile/AAOS scope) |
| `scientific-literature` | Connected | `arxiv`/`openalex`/`paper-processing`/`dataset-curator` (TinyML, BMS, sensor fusion, CAN IDS, PDF spec extraction); `pubmed`/`clinical-trials` (Med-IoT) | On-demand (R&D / Med-IoT / spec PDF) |
| `chemistry` | Connected | `pubchem`/cheminformatics (EV BMS electrolyte/off-gas & chemical/gas sensors); `openfda-database` (FDA 510(k)/recall compliance for Med-IoT) | On-demand (BMS / gas sensing / Med-IoT) |
| `genomics` | Connected | Bio-IoT / point-of-care diagnostic devices & bio-ontologies | On-demand (bio-IoT / diagnostics only) |
| `science-overview` | Connected | Discover capabilities across installed science plugins | On-demand (plugin discovery) |
| `egm` (Elephant-Goldfish Model) | Connect via Plugins UI / `agy plugin install` | Elephant spec drafting → fresh-context Goldfish cold review (`GATE 1`), `egm-lite`, drift check (`GATE 3`) | Recommended for all design-first work |
| `embedded-workspace-mcp` | Repo-scoped (`.agents/plugins/`) | Read-only Python 3.12 stdlib Stdio MCP server (`list_workspace_projects`, `check_memory_footprint`, `audit_traceability`, `check_governance_hygiene`) | Always available in repo |

- **Optional catalog plugins to enable per customer need:** `context7` (up-to-date SDK docs), `deep-review` / `sonarqube` (code quality), `grafana-cloud-mcp` (IoT telemetry), `linear` / `atlassian-twg-cli` (issue tracking), `robotics-hardware-design` / `cad` (HW liaison).
- **Note:** Plugins installed in the Antigravity UI after a conversation begins appear starting in the next new conversation.

Never commit API keys, tokens, or personal credentials in `.agents/plugins/*/mcp_config.json`.
