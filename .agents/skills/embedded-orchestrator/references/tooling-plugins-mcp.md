# Agent Tooling: Skills, Plugins (incl. EGM & Graphify) & MCP Matrix

Use this reference to route each specialist role to the right Antigravity skills, connected plugins, and MCP tools. Activate specialized R&D/science plugins **on demand** only when the customer/task scope requires them so routine firmware tasks stay lean.

---

## 1. 9-Role → Skill → Plugin → MCP Dispatch Matrix

| Role | Workspace Skills (`.agents/skills/`) | Official Plugins (Connected + EGM + Graphify) | MCP / CLI Tools |
|---|---|---|---|
| `@Architect` | `embedded-orchestrator`, `automotive-engineering` / `iot-edge-engineering` | **`egm`** (Elephant draft + Goldfish review), **`graphify`** (dependency & architecture graph), `superpowers` (`brainstorming`, `writing-plans`), `scientific-literature` (on-demand spec/PDF extraction), `science-overview` (on-demand) | `embedded-workspace-mcp` (`list_workspace_projects`, `audit_traceability`), `graphify` MCP, optional `context7` |
| `@Firmware` | `automotive-engineering` / `iot-edge-engineering` | **`egm`** (`egm-lite`, drift check), **`graphify`** (call-graph & blast-radius lookup before refactors), `superpowers` (`test-driven-development`, `systematic-debugging`), `scientific-literature` (`arxiv`/`paper-processing` on-demand for algorithm papers) | `embedded-workspace-mcp` (`check_memory_footprint`), `graphify` MCP |
| `@Hardware_Liaison` | `embedded-orchestrator` (`stack-presets.md`) | `chemistry` (EV BMS electrolyte/off-gas & chemical/gas sensor analytes, on-demand), `scientific-literature` (`paper-processing` for datasheet/app-note decomposition, on-demand); optional catalog: `robotics-hardware-design`, `cad` | Verified datasheet/TRM under `docs/` |
| `@Automotive` | `automotive-engineering` | **`egm`** (Goldfish spec audit), **`graphify`** (cross-domain isolation & CAN/UDS tracing), `android-cli-plugin` (AAOS companion/IVI), `google-cloud-agy-remote-beta` (telematics backend & Maps/GPS), `scientific-literature` (`arxiv`/`openalex` for BMS/CAN-IDS/safety R&D), `chemistry` (EV battery/gas analytes) | `embedded-workspace-mcp` (`audit_traceability`), optional `atlassian-twg-cli` / `linear` |
| `@IoT_EdgeAI` | `iot-edge-engineering` | `google-cloud-agy-remote-beta` (Cloud Run, Firestore, Auth, Maps/GPS), `android-cli-plugin` (BLE/Wi-Fi companion app), **`egm`**, **`graphify`** (OTA/device-to-cloud flow tracing), `scientific-literature` (`arxiv`/`dataset-curator`/`paper-processing` for TinyML; `pubmed`/`clinical-trials` for Med-IoT), `chemistry` (gas/env sensors & `openfda-database` for medical devices), `genomics` (bio-IoT / point-of-care diagnostics, on-demand), `science-overview` | `embedded-workspace-mcp`, optional `grafana-cloud-mcp` |
| `@Safety_Security` | `embedded-orchestrator` (`compliance-checklists.md`) | **`egm`** (Goldfish adversarial review), **`graphify`** (verify zero cross-domain / cross-customer edges & audit PR blast radius), `superpowers` (`requesting-code-review`, `verification-before-completion`), `chemistry` (`openfda-database` for Med-IoT FDA 510(k)/recalls, on-demand), `scientific-literature` (`pubmed`/safety literature, on-demand) | `embedded-workspace-mcp` (`check_governance_hygiene`, `audit_traceability`), `graphify` MCP, optional `deep-review` / `sonarqube` |
| `@Validation` | `automotive-engineering` / `iot-edge-engineering` | **`graphify`** (impacted-test & call-path tracing), `superpowers` (`test-driven-development`, `systematic-debugging`, `verification-before-completion`), `scientific-literature` (`dataset-curator` for benchmark extraction, on-demand) | `embedded-workspace-mcp` (`audit_traceability`), GoogleTest/GMock, Valgrind, `pytest` |
| `@DevOps_Mfg` | `embedded-orchestrator` | `github` (`gh` PR/Actions/releases), `superpowers` (`using-git-worktrees`, `finishing-a-development-branch`), `google-cloud-agy-remote-beta` (cloud CI/deployment for IoT) | `embedded-workspace-mcp` (`check_memory_footprint`, `check_governance_hygiene`), `scripts/verify_host.sh` |
| `@Product_Release` | `embedded-orchestrator` | `github` (PR/release notes), **`egm`** (drift check before `GATE 3`), **`graphify`** (PR impact summary), `scientific-literature` (`clinical-trials`/`pubmed` for Med-IoT regulatory claims, on-demand), `chemistry` (`openfda-database` recalls/clearances, on-demand) | `embedded-workspace-mcp` (`list_workspace_projects`, `audit_traceability`) |

---

## 2. Elephant-Goldfish Model (`egm`) & Graphify (`graphify`)

### Elephant-Goldfish Model (`egm`)
- **Install officially (never copy raw `skills/` alone — EGM skills read reviewer personas and standards from the plugin root):**
  - Antigravity App / Cloud: Connect the `egm` plugin card in the Plugins UI (or chat card). Start a **new conversation** after connecting so `/egm` skills load.
  - Antigravity CLI / Desktop:
    ```bash
    agy plugin install https://github.com/google/elephant-goldfish-model
    ```
- **Phase mapping:**
  - **Phase 1 (before `GATE 1`):** `@Architect` runs as **Elephant** (`/egm` → `egm-brainstorm` / `egm-draft`) to draft `implementation_plan.md`; **Goldfish** (`egm-review` in fresh zero-context subagents) and `@Safety_Security` challenge assumptions, followed by `egm-resolve`.
  - **Phases 2–4:** Use `superpowers` (`test-driven-development`, `systematic-debugging`, `verification-before-completion`) plus `egm-lite` for small scoped iterations or refactors.
  - **Phase 5 (before `GATE 3`):** Run EGM drift check between the approved design doc and checked-in code alongside `embedded-workspace-mcp` (`audit_traceability`, `check_memory_footprint`).
- **Fallback:** If a session does not have `egm` connected, `AGENTS.md` gates still apply directly without faking a cold review in the same context.

### Graphify (`graphify`) — Codebase Knowledge Graph
- **Connection options:**
  - Antigravity Plugins UI: connect the `graphify` plugin (hosted Streamable HTTP MCP at `https://api.graphify.com/mcp` using OAuth — no API key committed).
  - Local Stdio mode (no account required): `uv tool install "graphifyy[mcp]"` and run `graphify-mcp` against the local `graphify-out/` graph (ignored via `.gitignore`).
- **How to use safely:**
  - Use during **Step 0** discovery, before refactors (**blast-radius analysis**), to audit strict `automotive` ↔ `iot` and customer-to-customer isolation, and during **PR review**.
  - Always distinguish `EXTRACTED` edges (explicit AST/source relationships) from `INFERRED` edges (verify inferred edges directly against source files per the Zero-Hallucination guardrail).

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
| `graphify` | Connect via Plugins UI / `graphify-mcp` | Codebase knowledge graph (tree-sitter AST + docs/PDFs, `EXTRACTED` vs `INFERRED` edges, blast-radius & PR impact) | Recommended for discovery, refactors & audits |
| `embedded-workspace-mcp` | Repo-scoped (`.agents/plugins/`) | Read-only Python 3.12 stdlib Stdio MCP server (`list_workspace_projects`, `check_memory_footprint`, `audit_traceability`, `check_governance_hygiene`) | Always available in repo |

- **Optional catalog plugins to enable per customer need:** `context7` (up-to-date SDK docs), `deep-review` / `sonarqube` (code quality), `grafana-cloud-mcp` (IoT telemetry), `linear` / `atlassian-twg-cli` (issue tracking), `robotics-hardware-design` / `cad` (HW liaison).
- **Note:** Plugins installed in the Antigravity UI after a conversation begins appear starting in the next new conversation.

Never commit API keys, tokens, or personal credentials in `.agents/plugins/*/mcp_config.json`.
