# Agent Tooling: Skills, Plugins (incl. EGM & Graphify) & MCP Matrix

Use this reference to route each specialist role to the right Antigravity skills, connected plugins, and MCP tools. Activate specialized R&D/science plugins **on demand** only when the customer/task scope requires them so routine firmware tasks stay lean.

---

## 1. 9-Role → Skill → Plugin → MCP Dispatch Matrix

| Role | Workspace Skills (`.agents/skills/`) | Official Plugins (Connected + EGM + Graphify) | MCP / CLI Tools |
|---|---|---|---|
| `@Architect` | `embedded-orchestrator`, `automotive-engineering` / `iot-edge-engineering` | **`egm`** (Elephant draft + Goldfish review), **`graphify`** (dependency & architecture graph), `superpowers` (`brainstorming`, `writing-plans`), `scientific-literature` (on-demand spec/PDF extraction), `science-overview` (on-demand) | `embedded-workspace-mcp` (`list_workspace_projects`, `audit_traceability`), `graphify` MCP, optional `context7` |
| `@Firmware` | `automotive-engineering` / `iot-edge-engineering` | **`egm`** (`egm-review-loop`, `egm-drift-report`, `egm-bootstrap`), **`graphify`** (`graphify_callers`/`graphify_trace`/`graphify_impact` before refactors), `superpowers` (`test-driven-development`, `systematic-debugging`), `scientific-literature` (`arxiv`/`paper-processing` on-demand for algorithm papers) | `embedded-workspace-mcp` (`check_memory_footprint`), `graphify` MCP |
| `@Hardware_Liaison` | `embedded-orchestrator` (`stack-presets.md`) | `chemistry` (EV BMS electrolyte/off-gas & chemical/gas sensor analytes, on-demand), `scientific-literature` (`paper-processing` for datasheet/app-note decomposition, on-demand); optional catalog: `robotics-hardware-design`, `cad` | Verified datasheet/TRM under `docs/` |
| `@Automotive` | `automotive-engineering` | **`egm`** (Goldfish spec audit), **`graphify`** (cross-domain isolation & CAN/UDS tracing), `android-cli-plugin` (AAOS companion/IVI), `google-cloud-agy-remote-beta` (telematics backend & Maps/GPS), `scientific-literature` (`arxiv`/`openalex` for BMS/CAN-IDS/safety R&D), `chemistry` (EV battery/gas analytes) | `embedded-workspace-mcp` (`audit_traceability`), optional `atlassian-twg-cli` / `linear` |
| `@IoT_EdgeAI` | `iot-edge-engineering` | `google-cloud-agy-remote-beta` (Cloud Run, Firestore, `firebase-sql`, Auth, Maps/GPS), `android-cli-plugin` (BLE/Wi-Fi companion app), **`egm`**, **`graphify`** (OTA/device-to-cloud flow tracing), `scientific-literature` (`arxiv`/`dataset-curator`/`paper-processing` for TinyML; `pubmed`/`clinical-trials`/`openfda-database` for Med-IoT), `chemistry` (`pubchem`/`chembl`/RDKit for gas/env sensors), `genomics` (bio-IoT / point-of-care diagnostics, on-demand), `science-overview` | `embedded-workspace-mcp`, optional `grafana-cloud-mcp` |
| `@Safety_Security` | `embedded-orchestrator` (`compliance-checklists.md`) | **`egm`** (Goldfish adversarial review), **`graphify`** (`graphify_file_neighbors`/`graphify_imports_exports`/`graphify_impact` to verify zero cross-domain / cross-customer edges & PR blast radius), `superpowers` (`requesting-code-review`, `verification-before-completion`), `scientific-literature` (`openfda-database` for Med-IoT FDA 510(k)/recalls & `pubmed`/safety literature, on-demand) | `embedded-workspace-mcp` (`check_governance_hygiene`, `audit_traceability`), `graphify` MCP, optional `deep-review` / `sonarqube` |
| `@Validation` | `automotive-engineering` / `iot-edge-engineering` | **`graphify`** (`graphify_tests_for`/`graphify_trace` — static lookup only; does not prove runtime behavior or full coverage), `superpowers` (`test-driven-development`, `systematic-debugging`, `verification-before-completion`), `scientific-literature` (`dataset-curator` for benchmark extraction, on-demand) | `embedded-workspace-mcp` (`audit_traceability`), GoogleTest/GMock, Valgrind, `pytest` |
| `@DevOps_Mfg` | `embedded-orchestrator` | `github` (`gh` PR/Actions/releases), `superpowers` (`using-git-worktrees`, `finishing-a-development-branch`), `google-cloud-agy-remote-beta` (cloud CI/deployment for IoT) | `embedded-workspace-mcp` (`check_memory_footprint`, `check_governance_hygiene`), `scripts/verify_host.sh` |
| `@Product_Release` | `embedded-orchestrator` | `github` (PR/release notes), **`egm`** (`egm-drift-report` before `GATE 3`), **`graphify`** (PR impact summary), `scientific-literature` (`clinical-trials`/`pubmed`/`openfda-database` for Med-IoT regulatory/recalls, on-demand) | `embedded-workspace-mcp` (`list_workspace_projects`, `audit_traceability`) |

---

## 2. Elephant-Goldfish Model (`egm`) & Graphify (`graphify`)

### Elephant-Goldfish Model (`egm`)
- **Install officially (never copy raw `skills/` alone — EGM skills read reviewer personas and standards from the plugin root):**
  - Antigravity App / Cloud: Connect the `egm` plugin card in the Plugins UI (or chat card). Start a **new conversation** after connecting so EGM skills load.
  - Antigravity CLI / Desktop:
    ```bash
    agy plugin install https://github.com/google/elephant-goldfish-model
    ```
- **Verified skills (`v0.1.1`, 7 skills):** `egm-brainstorm`, `egm-draft`, `egm-review`, `egm-resolve`, `egm-review-loop`, `egm-drift-report`, `egm-bootstrap`.
- **Phase mapping:**
  - **Phase 1 (before `GATE 1`):** `@Architect` runs as **Elephant** (`egm-brainstorm` / `egm-draft`) to draft `implementation_plan.md`; **Goldfish** (`egm-review` / `egm-review-loop` in isolated zero-context reviewers) and `@Safety_Security` challenge assumptions, followed by `egm-resolve`.
  - **Phases 2–4:** Use `superpowers` (`test-driven-development`, `systematic-debugging`, `verification-before-completion`), `egm-review-loop` for document/spec review iterations, and `egm-bootstrap` for README bootstrapping.
  - **Phase 5 (before `GATE 3`):** Run `egm-drift-report` between approved design docs and checked-in code alongside `embedded-workspace-mcp` (`audit_traceability`, `check_memory_footprint`).
- **Fallback:** If a session does not have `egm` connected, `AGENTS.md` gates still apply directly without faking a cold review in the same context.

### Graphify (`graphify`) — Codebase Knowledge Graph
- **Official hosted plugin (`v1.0.0`, OAuth — no API key committed):**
  - Antigravity Plugins UI: connect the `graphify` plugin (Streamable HTTP MCP at `https://api.graphify.com/mcp`).
  - Antigravity CLI / Desktop:
    ```bash
    agy plugin install https://github.com/Graphify-Labs/graphify-antigravity
    ```
  - **Verified tools:** `list_workspaces`, `list_repositories`, `set_workspace`, `query_graph`, `graphify_find`, `graphify_node`, `graphify_callers`, `graphify_trace`, `graphify_file_neighbors`, `graphify_imports_exports`, `graphify_rank_files`, `graphify_impact`, `graphify_tests_for`, `recall`, `remember`.
- **Separate open-source local CLI (no account required):** Install `Graphify-Labs/graphify` via `uv tool install "graphifyy[mcp]"` and run `graphify-mcp` against the local `graphify-out/` graph (ignored via `.gitignore`), which models `EXTRACTED` vs `INFERRED` edges.
- **How to use safely:**
  - Use during **Step 0** discovery, before refactors (**blast-radius analysis**), to audit strict `automotive` ↔ `iot` and customer-to-customer isolation, and during **PR review**.
  - Hosted rules: `graphify_node` can return `resolved: semantic` (verify exact symbol against source files), indexed snapshots may lag checked-out/uncommitted edits, `set_workspace`/`remember` have persistent/scope effects, and never put secrets in hosted queries.
  - Local CLI rules: always distinguish `EXTRACTED` edges (explicit AST/source relationships) from `INFERRED` edges (verify inferred edges directly against source files per the Zero-Hallucination guardrail).

---

## 3. Complete Plugin Inventory

| Plugin | Status | Embedded Use Case | Activation Mode |
|---|---|---|---|
| `superpowers` | Connected | Brainstorming, planning, TDD, systematic debugging, worktrees, code review, verification-before-completion (15 skills + SessionStart hook) | Always applicable |
| `github` | Connected | `gh` PRs, code reviews, GitHub Actions CI debugging, releases | Always applicable |
| `google-cloud-agy-remote-beta` | Connected | IoT/telematics cloud backend (Cloud Run, Firestore, `firebase-sql`, Firebase Auth, Maps/GPS, `gcloud`, Workspace integration; 17 skills + 2 rules) | On-demand (cloud/fleet/GPS scope) |
| `android-cli-plugin` | Connected | `android-cli` (plus sidecar skills `compose-preview`, `android-device-hub`) for BLE/Wi-Fi companion apps & AAOS | On-demand (mobile/AAOS scope) |
| `scientific-literature` | Connected | `literature-search-arxiv`/`openalex`/`biorxiv`/`europepmc`, `paper-finder`/`paper-processing`/`dataset-curator`/`citation-checker` (TinyML, BMS, CAN IDS, spec PDF extraction) + `pubmed-database`/`clinical-trials-database`/`openfda-database` (Med-IoT FDA 510(k)/recalls); bundles local sidecar MCP servers (`citations_viewer_mcp`, `dataset_viewer`) | On-demand (R&D / Med-IoT / spec PDF) |
| `chemistry` | Connected | `pubchem-database`/`chembl-database`/cheminformatics/RDKit (EV BMS electrolyte/off-gas & chemical/gas sensor analytes; 14 skills) | On-demand (BMS / gas sensing) |
| `genomics` | Connected | Bio-IoT / point-of-care diagnostic devices & bio-ontologies (18 skills) | On-demand (bio-IoT / diagnostics only) |
| `science-overview` | Connected | Discover capabilities across installed science plugins (1 skill) | On-demand (plugin discovery) |
| `egm` (Elephant-Goldfish Model) | Not connected (install via Plugins UI / `agy plugin install`) | 7 verified skills (`egm-brainstorm`, `egm-draft`, `egm-review`, `egm-resolve`, `egm-review-loop`, `egm-drift-report`, `egm-bootstrap`) for Elephant drafting → Goldfish cold review & drift check | Recommended for all design-first work |
| `graphify` | Not connected (install via Plugins UI / `agy plugin install`) | Official hosted Streamable HTTP MCP (`https://api.graphify.com/mcp`: callers/trace/impact/tests/memory); separate local CLI `graphifyy` (`graphify-mcp`, `graphify-out/`, `EXTRACTED` vs `INFERRED` edges) | Recommended for discovery, refactors & audits |
| `embedded-workspace-mcp` | Repo-scoped (`.agents/plugins/`) | Read-only Python 3.12 stdlib Stdio MCP server (`list_workspace_projects`, `check_memory_footprint`, `audit_traceability`, `check_governance_hygiene`) | Always available in repo |

- **Optional catalog plugins to enable per customer need:** `context7` (up-to-date SDK docs), `deep-review` / `sonarqube` (code quality), `grafana-cloud-mcp` (IoT telemetry), `linear` / `atlassian-twg-cli` (issue tracking), `robotics-hardware-design` / `cad` (HW liaison).
- **Note:** Plugins installed in the Antigravity UI after a conversation begins appear starting in the next new conversation.

Never commit API keys, tokens, or personal credentials in `.agents/plugins/*/mcp_config.json`.
