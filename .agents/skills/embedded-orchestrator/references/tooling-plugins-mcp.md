# Agent Tooling: Skills, Plugins (incl. EGM) & MCP Matrix

Use this reference to route each specialist role to the right Antigravity skills, connected plugins, and MCP tools.

---

## 1. 9-Role → Skill → Plugin → MCP Dispatch Matrix

| Role | Workspace Skills (`.agents/skills/`) | Official Plugins | MCP / CLI Tools |
|---|---|---|---|
| `@Architect` | `embedded-orchestrator`, `automotive-engineering` / `iot-edge-engineering` | **`egm`** (Elephant draft + Goldfish review), `superpowers` (`brainstorming`, `writing-plans`) | `embedded-workspace-mcp` (`list_workspace_projects`, `audit_traceability`), optional `context7` |
| `@Firmware` | `automotive-engineering` / `iot-edge-engineering` | **`egm`** (`egm-lite`, drift check), `superpowers` (`test-driven-development`, `systematic-debugging`) | `embedded-workspace-mcp` (`check_memory_footprint`) |
| `@Hardware_Liaison` | `embedded-orchestrator` (`stack-presets.md`) | Optional catalog: `robotics-hardware-design`, `cad` | Verified datasheet/TRM under `docs/` |
| `@Automotive` | `automotive-engineering` | **`egm`** (Goldfish spec audit), `android-cli-plugin` (if AAOS companion) | `embedded-workspace-mcp` (`audit_traceability`), optional `atlassian-twg-cli` / `linear` |
| `@IoT_EdgeAI` | `iot-edge-engineering` | `google-cloud-agy-remote-beta` (Cloud Run/Firestore), `android-cli-plugin`, **`egm`** | `embedded-workspace-mcp`, optional `grafana-cloud-mcp` |
| `@Safety_Security` | `embedded-orchestrator` (`compliance-checklists.md`) | **`egm`** (Goldfish adversarial review), `superpowers` (`requesting-code-review`, `verification-before-completion`) | `embedded-workspace-mcp` (`check_governance_hygiene`, `audit_traceability`), optional `deep-review` / `sonarqube` |
| `@Validation` | `automotive-engineering` / `iot-edge-engineering` | `superpowers` (`test-driven-development`, `systematic-debugging`, `verification-before-completion`) | `embedded-workspace-mcp` (`audit_traceability`), GoogleTest/GMock, Valgrind, `pytest` |
| `@DevOps_Mfg` | `embedded-orchestrator` | `github` (`gh` PR/Actions/CI), `superpowers` (`using-git-worktrees`, `finishing-a-development-branch`) | `embedded-workspace-mcp` (`check_memory_footprint`, `check_governance_hygiene`), `scripts/verify_host.sh` |
| `@Product_Release` | `embedded-orchestrator` | `github` (PR/release), **`egm`** (drift check before `GATE 3`) | `embedded-workspace-mcp` (`list_workspace_projects`, `audit_traceability`) |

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

## 3. Plugin Inventory

- **Connected in cloud environment:** `superpowers`, `github`, `google-cloud-agy-remote-beta`, `android-cli-plugin`.
- **Repo-scoped workspace plugin:** `.agents/plugins/embedded-workspace-mcp/` (read-only Python 3.12 stdlib Stdio MCP server).
- **Recommended to enable per customer need:** `egm` (spec/review), `context7` (up-to-date SDK docs), `deep-review` / `sonarqube` (code quality), `grafana-cloud-mcp` (IoT telemetry), `linear` / `atlassian-twg-cli` (issue tracking), `robotics-hardware-design` / `cad` (HW liaison).

Never commit API keys, tokens, or personal credentials in `.agents/plugins/*/mcp_config.json`.
