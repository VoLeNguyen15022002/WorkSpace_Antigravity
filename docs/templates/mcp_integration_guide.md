# External MCP Integration Guide

Use this guide when a customer project requires connecting external **Model Context Protocol (MCP)** servers alongside the repo's built-in read-only `.agents/plugins/embedded-workspace-mcp/`.

## Security Rules (`@Safety_Security`)

1. **Zero secrets in Git:** Never hardcode API tokens, bearer headers, passwords, or private keys in `mcp_config.json`. Inject credentials via OS/environment variables or Antigravity's OAuth UI.
2. **Transport requirement:** Use **Stdio** for local CLI servers or **Streamable HTTP** (`url` pointing to `/mcp`, **not** legacy `/sse`) for remote services.
3. **Repo plugin vs global host config:** Share team-approved non-secret definitions in `.agents/plugins/<name>/mcp_config.json`. Do not mutate global host `mcp_config.json` in shared automation.

## Reference Recipes

### 1. Built-in Workspace Audit MCP (Already Included)

Defined in `.agents/plugins/embedded-workspace-mcp/mcp_config.json` (Stdio, Python 3.12 stdlib, read-only).

### 2. Graphify Codebase Knowledge Graph (`graphify`)

- **Hosted Streamable HTTP (recommended, OAuth via Antigravity Plugins UI — no secrets committed):**
  Connect the official `graphify` plugin or add the remote Streamable HTTP endpoint:

```json
{
  "mcpServers": {
    "graphify": {
      "url": "https://api.graphify.com/mcp"
    }
  }
}
```

- **Local Stdio mode (no account required):** Install via `uv tool install "graphifyy[mcp]"` and point `graphify-mcp` at your local `graphify-out/` graph (ignored via `.gitignore`). Always verify `INFERRED` edges directly against source files before modifying safety-critical code.

### 3. Documentation Lookup (`context7` — Streamable HTTP)

Prefer enabling the official `context7` plugin from the Antigravity Plugins UI. Custom remote endpoint example (no secret committed):

```json
{
  "mcpServers": {
    "customer-docs": {
      "url": "https://docs.example-customer.internal/mcp"
    }
  }
}
```

### 4. Issue Tracking / Telemetry (`linear`, `atlassian-twg-cli`, `grafana-cloud-mcp`, `sentry`)

Connect directly through **Plugins** in Antigravity so OAuth tokens stay managed outside the repository.

### 5. Local Hardware Probe / Debugger MCP (Desktop Only — `[REQUIRES HARDWARE HIL]`)

On an engineer's local workstation (never inside a remote cloud VM without hardware attached), wrap OpenOCD / J-Link / serial console tools behind a local Stdio server using environment-provided paths:

```json
{
  "mcpServers": {
    "local-hil-probe": {
      "command": "python3",
      "args": ["tools/hil_mcp_server.py"],
      "env": {
        "HIL_PROBE_SERIAL": "${HIL_PROBE_SERIAL}",
        "HIL_READONLY_DEFAULT": "true"
      }
    }
  }
}
```

Keep flashing/erase operations gated behind explicit user `APPROVE` (**GATE 3**).
