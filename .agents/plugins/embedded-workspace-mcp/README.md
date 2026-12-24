# `embedded-workspace-mcp` Plugin

Repo-scoped, read-only Stdio **Model Context Protocol (MCP)** server built purely with the Python 3.12 standard library (zero external dependencies, zero secrets).

## Exposed Tools

| Tool | Purpose |
|---|---|
| `list_workspace_projects(domain="all")` | Lists `shared/`, `platform_projects/{automotive,iot}/`, and active `customer_projects/{automotive,iot}/*` directories (skipping `_template`) with layout health flags. |
| `check_memory_footprint(build_dir="build/host-release", max_text_bytes=4096)` | Runs `size` (`shell=False`) on built `.a` archives (excluding `_deps/`) and checks `.text` byte budgets. Returns `status: "not_built"` when the build dir is absent. |
| `audit_traceability(scope=".")` | Scans markdown and source/test files (excluding `.git/`, `build/`, `_deps/`, `docs/prompt-pack/`) for `REQ-xxx`, `ARCH-xxx`, and `TEST-xxx` IDs and flags requirements without matching `TEST-xxx` IDs. |
| `check_governance_hygiene()` | Audits `AGENTS.md` size (`< 12,000` B), every `.agents/skills/*/SKILL.md` frontmatter and `./references/*` links, `.agents/plugins/*/{plugin,mcp_config}.json` syntax/secret hygiene/scripts, and strict `platform_projects/` domain isolation (`automotive`, `iot`). |

## Security Model

- **Read-only:** No write, delete, shell-execution, or network tools are exposed.
- **Path jail:** All user-supplied paths are resolved and verified with `Path.resolve().is_relative_to(REPO_ROOT)`. Traversal outside the repo returns `isError: true`.
- **Safe subprocesses:** Invokes `size` with explicit argv and `shell=False`.
- **Zero secrets:** No credentials or API tokens exist in `mcp_config.json`.

## Testing

```bash
pytest -v shared/tests/test_embedded_mcp_server.py
```

Or without `pytest`:

```bash
python3 -m unittest -v shared/tests/test_embedded_mcp_server.py
```
