"""Stdio JSON-RPC 2.0 tests for .agents/plugins/embedded-workspace-mcp."""

from __future__ import annotations

import json
import subprocess
import sys
import unittest
from pathlib import Path
from typing import Any

REPO_ROOT = Path(__file__).resolve().parents[2]
SERVER_SCRIPT = (
    REPO_ROOT
    / ".agents"
    / "plugins"
    / "embedded-workspace-mcp"
    / "scripts"
    / "embedded_mcp_server.py"
)


class EmbeddedMcpServerTest(unittest.TestCase):
    def setUp(self) -> None:
        self.proc = subprocess.Popen(
            [sys.executable, str(SERVER_SCRIPT)],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            cwd=str(REPO_ROOT),
        )

    def tearDown(self) -> None:
        if self.proc.stdin is not None:
            self.proc.stdin.close()
        self.proc.wait(timeout=5)
        if self.proc.stdout is not None:
            self.proc.stdout.close()
        if self.proc.stderr is not None:
            self.proc.stderr.close()

    def _rpc(self, req_id: int, method: str, params: dict[str, Any] | None = None) -> dict[str, Any]:
        assert self.proc.stdin is not None
        assert self.proc.stdout is not None
        msg: dict[str, Any] = {"jsonrpc": "2.0", "id": req_id, "method": method}
        if params is not None:
            msg["params"] = params
        self.proc.stdin.write(json.dumps(msg) + "\n")
        self.proc.stdin.flush()
        line = self.proc.stdout.readline()
        self.assertTrue(line, f"Server closed stdout prematurely for method={method}")
        return json.loads(line)

    def _call_tool(self, req_id: int, name: str, arguments: dict[str, Any]) -> tuple[dict[str, Any], bool]:
        resp = self._rpc(req_id, "tools/call", {"name": name, "arguments": arguments})
        self.assertIn("result", resp, f"Unexpected error response: {resp}")
        result = resp["result"]
        is_error = bool(result.get("isError", False))
        payload = json.loads(result["content"][0]["text"])
        return payload, is_error

    def test_initialize_ping_and_tools_list(self) -> None:
        init = self._rpc(1, "initialize", {})
        self.assertEqual(init["result"]["serverInfo"]["name"], "embedded-workspace-mcp")
        self.assertEqual(init["result"]["protocolVersion"], "2024-11-05")

        ping = self._rpc(2, "ping")
        self.assertEqual(ping["result"], {})

        tools_resp = self._rpc(3, "tools/list")
        names = {tool["name"] for tool in tools_resp["result"]["tools"]}
        self.assertEqual(
            names,
            {
                "list_workspace_projects",
                "check_memory_footprint",
                "audit_traceability",
                "check_governance_hygiene",
            },
        )

    def test_list_workspace_projects_and_domain_filter(self) -> None:
        payload, is_err = self._call_tool(1, "list_workspace_projects", {"domain": "all"})
        self.assertFalse(is_err)
        paths = {p["path"] for p in payload["projects"]}
        self.assertIn("shared", paths)
        self.assertIn("platform_projects/automotive", paths)
        self.assertIn("platform_projects/iot", paths)

        auto_only, is_err = self._call_tool(2, "list_workspace_projects", {"domain": "automotive"})
        self.assertFalse(is_err)
        self.assertTrue(all(p["domain"] == "automotive" for p in auto_only["projects"]))

        bad, is_err = self._call_tool(3, "list_workspace_projects", {"domain": "invalid"})
        self.assertTrue(is_err)
        self.assertIn("error", bad)

    def test_check_governance_hygiene_passes(self) -> None:
        payload, is_err = self._call_tool(1, "check_governance_hygiene", {})
        self.assertFalse(is_err)
        self.assertTrue(payload["ok"], f"Governance issues: {payload['issues']}")
        self.assertLess(payload["agents_md_bytes"], 12000)
        self.assertEqual(payload["platform_domains"], ["automotive", "iot"])
        self.assertIn("embedded-orchestrator", payload["skills_checked"])
        self.assertIn("automotive-engineering", payload["skills_checked"])
        self.assertIn("iot-edge-engineering", payload["skills_checked"])

    def test_audit_traceability_and_path_jail(self) -> None:
        payload, is_err = self._call_tool(
            1, "audit_traceability", {"scope": "docs/templates/implementation_plan_template.md"}
        )
        self.assertFalse(is_err)
        self.assertGreaterEqual(payload["counts"]["REQ"], 1)
        self.assertGreaterEqual(payload["counts"]["ARCH"], 1)
        self.assertGreaterEqual(payload["counts"]["TEST"], 1)

        bad, is_err = self._call_tool(2, "audit_traceability", {"scope": "../.."})
        self.assertTrue(is_err)
        self.assertIn("error", bad)

    def test_check_memory_footprint_and_path_jail(self) -> None:
        payload, is_err = self._call_tool(
            1, "check_memory_footprint", {"build_dir": "build/host-release", "max_text_bytes": 4096}
        )
        self.assertFalse(is_err)
        self.assertIn(payload["status"], ("ok", "not_built"))
        if payload["status"] == "ok" and payload["archives"]:
            archive_names = {a["archive"] for a in payload["archives"]}
            self.assertIn("build/host-release/shared/firmware/core/libembedded_core.a", archive_names)

        missing, is_err = self._call_tool(
            2, "check_memory_footprint", {"build_dir": "build/does-not-exist"}
        )
        self.assertFalse(is_err)
        self.assertEqual(missing["status"], "not_built")

        bad, is_err = self._call_tool(3, "check_memory_footprint", {"build_dir": "../../etc"})
        self.assertTrue(is_err)
        self.assertIn("error", bad)

    def test_unknown_tool_and_method_return_jsonrpc_error(self) -> None:
        bad_tool = self._rpc(1, "tools/call", {"name": "nonexistent_tool", "arguments": {}})
        self.assertIn("error", bad_tool)
        self.assertEqual(bad_tool["error"]["code"], -32601)

        bad_method = self._rpc(2, "unknown/method", {})
        self.assertIn("error", bad_method)
        self.assertEqual(bad_method["error"]["code"], -32601)


if __name__ == "__main__":
    unittest.main()
