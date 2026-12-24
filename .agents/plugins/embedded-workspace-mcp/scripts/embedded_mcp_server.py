#!/usr/bin/env python3
"""Read-only, zero-secret Stdio MCP server for WorkSpace_Antigravity.

Uses Python 3.12 standard library only. All filesystem operations are jailed
inside REPO_ROOT and all subprocess invocations use shell=False.
"""

from __future__ import annotations

import json
import os
import re
import subprocess
import sys
from pathlib import Path
from typing import Any

PROTOCOL_VERSION = "2024-11-05"
SERVER_INFO = {"name": "embedded-workspace-mcp", "version": "1.0.0"}

SECRET_PATTERNS = (
    re.compile(r"AKIA[0-9A-Z]{16}"),
    re.compile(r"ghp_[A-Za-z0-9]{20,}"),
    re.compile(r"BEGIN [A-Z ]*PRIVATE KEY"),
    re.compile(r"\bsk-[A-Za-z0-9_-]{16,}"),
)
TRACE_ID_RE = {
    "REQ": re.compile(r"\bREQ-\d+\b"),
    "ARCH": re.compile(r"\bARCH-\d+\b"),
    "TEST": re.compile(r"\bTEST-\d+\b"),
}
ALLOWED_DOMAINS = ("all", "shared", "automotive", "iot")
SCAN_SUFFIXES = {".md", ".h", ".hpp", ".c", ".cpp", ".py"}
SKIP_DIR_NAMES = {".git", "build", "_deps", "__pycache__", ".pytest_cache"}


def detect_repo_root() -> Path:
    """Resolve repository root from env override or parent marker search."""
    override = os.environ.get("EMBEDDED_MCP_REPO_ROOT", "").strip()
    if override:
        candidate = Path(override).resolve()
        if candidate.is_dir():
            return candidate

    script_path = Path(__file__).resolve()
    for parent in script_path.parents:
        if (parent / ".git").exists() or (parent / "AGENTS.md").is_file():
            return parent
    return script_path.parents[4]


REPO_ROOT = detect_repo_root()


class PathJailError(ValueError):
    """Raised when a user-supplied path escapes REPO_ROOT."""


def resolve_inside_repo(repo_root: Path, raw_path: str) -> Path:
    """Resolve a path strictly inside repo_root or raise PathJailError."""
    if not isinstance(raw_path, str) or not raw_path.strip():
        raise PathJailError("Path must be a non-empty string.")
    root = repo_root.resolve()
    candidate = Path(raw_path)
    if candidate.is_absolute():
        resolved = candidate.resolve()
    else:
        resolved = (root / candidate).resolve()
    if not resolved.is_relative_to(root):
        raise PathJailError(f"Path escapes repository root: {raw_path}")
    return resolved


def _project_entry(repo_root: Path, kind: str, domain: str, path: Path) -> dict[str, Any]:
    return {
        "kind": kind,
        "domain": domain,
        "name": path.name,
        "path": str(path.relative_to(repo_root)),
        "has_cmake": (path / "CMakeLists.txt").is_file(),
        "has_readme": (path / "README.md").is_file(),
        "has_docs": (path / "docs").is_dir(),
        "has_hal": (path / "firmware" / "hal").is_dir(),
        "has_core": (path / "firmware" / "core").is_dir(),
        "has_tests": (path / "tests").is_dir(),
    }


def tool_list_workspace_projects(args: dict[str, Any]) -> tuple[dict[str, Any], bool]:
    domain = args.get("domain", "all")
    if domain not in ALLOWED_DOMAINS:
        return {"error": f"Invalid domain '{domain}'. Expected one of {list(ALLOWED_DOMAINS)}."}, True

    projects: list[dict[str, Any]] = []
    if domain in ("all", "shared"):
        shared_dir = REPO_ROOT / "shared"
        if shared_dir.is_dir():
            projects.append(_project_entry(REPO_ROOT, "shared", "shared", shared_dir))

    for dom in ("automotive", "iot"):
        if domain not in ("all", dom):
            continue
        plat_dir = REPO_ROOT / "platform_projects" / dom
        if plat_dir.is_dir():
            projects.append(_project_entry(REPO_ROOT, "platform", dom, plat_dir))

        cust_root = REPO_ROOT / "customer_projects" / dom
        if cust_root.is_dir():
            for child in sorted(cust_root.iterdir()):
                if child.is_dir() and not child.name.startswith("_"):
                    projects.append(_project_entry(REPO_ROOT, "customer", dom, child))

    return {"domain_filter": domain, "count": len(projects), "projects": projects}, False


def _parse_size_output(output: str) -> list[dict[str, Any]]:
    rows: list[dict[str, Any]] = []
    for line in output.splitlines():
        parts = line.split()
        if len(parts) < 6 or parts[0] == "text":
            continue
        try:
            text_b = int(parts[0])
            data_b = int(parts[1])
            bss_b = int(parts[2])
            dec_b = int(parts[3])
        except ValueError:
            continue
        rows.append(
            {
                "object": " ".join(parts[5:]),
                "text_bytes": text_b,
                "data_bytes": data_b,
                "bss_bytes": bss_b,
                "total_bytes": dec_b,
            }
        )
    return rows


def tool_check_memory_footprint(args: dict[str, Any]) -> tuple[dict[str, Any], bool]:
    raw_build_dir = args.get("build_dir", "build/host-release")
    max_text_bytes = args.get("max_text_bytes", 4096)
    if not isinstance(max_text_bytes, int) or max_text_bytes <= 0:
        return {"error": "max_text_bytes must be a positive integer."}, True

    try:
        build_path = resolve_inside_repo(REPO_ROOT, raw_build_dir)
    except PathJailError as exc:
        return {"error": str(exc)}, True

    if not build_path.exists():
        return {
            "status": "not_built",
            "build_dir": raw_build_dir,
            "max_text_bytes": max_text_bytes,
            "archives": [],
        }, False

    if not build_path.is_dir():
        return {"error": f"build_dir is not a directory: {raw_build_dir}"}, True

    archives = sorted(
        p for p in build_path.rglob("*.a") if "_deps" not in p.relative_to(build_path).parts
    )
    results: list[dict[str, Any]] = []
    all_within_budget = True

    for archive in archives:
        proc = subprocess.run(
            ["size", str(archive)],
            shell=False,
            capture_output=True,
            text=True,
            check=False,
        )
        if proc.returncode != 0:
            results.append(
                {
                    "archive": str(archive.relative_to(REPO_ROOT)),
                    "error": proc.stderr.strip() or f"size exited {proc.returncode}",
                }
            )
            all_within_budget = False
            continue

        objects = _parse_size_output(proc.stdout)
        text_total = sum(obj["text_bytes"] for obj in objects)
        data_total = sum(obj["data_bytes"] for obj in objects)
        bss_total = sum(obj["bss_bytes"] for obj in objects)
        within_budget = text_total <= max_text_bytes
        if not within_budget:
            all_within_budget = False
        results.append(
            {
                "archive": str(archive.relative_to(REPO_ROOT)),
                "text_bytes": text_total,
                "data_bytes": data_total,
                "bss_bytes": bss_total,
                "within_budget": within_budget,
                "objects": objects,
            }
        )

    return {
        "status": "ok",
        "build_dir": raw_build_dir,
        "max_text_bytes": max_text_bytes,
        "all_within_budget": all_within_budget,
        "archives": results,
    }, False


def _iter_trace_files(scope_path: Path, repo_root: Path) -> list[Path]:
    if scope_path.is_file():
        return [scope_path] if scope_path.suffix in SCAN_SUFFIXES else []

    files: list[Path] = []
    for root_str, dirnames, filenames in os.walk(scope_path):
        root_dir = Path(root_str)
        dirnames[:] = sorted(
            d
            for d in dirnames
            if d not in SKIP_DIR_NAMES
            and not (root_dir / d).relative_to(repo_root).as_posix().startswith("docs/prompt-pack")
        )
        for fname in sorted(filenames):
            fpath = root_dir / fname
            if fpath.suffix in SCAN_SUFFIXES:
                files.append(fpath)
    return files


def tool_audit_traceability(args: dict[str, Any]) -> tuple[dict[str, Any], bool]:
    raw_scope = args.get("scope", ".")
    try:
        scope_path = resolve_inside_repo(REPO_ROOT, raw_scope)
    except PathJailError as exc:
        return {"error": str(exc)}, True

    if not scope_path.exists():
        return {"error": f"Scope does not exist: {raw_scope}"}, True

    found: dict[str, dict[str, list[str]]] = {"REQ": {}, "ARCH": {}, "TEST": {}}
    files = _iter_trace_files(scope_path, REPO_ROOT)

    for fpath in files:
        try:
            content = fpath.read_text(encoding="utf-8", errors="ignore")
        except OSError:
            continue
        rel = fpath.relative_to(REPO_ROOT).as_posix()
        for prefix, pattern in TRACE_ID_RE.items():
            for match in pattern.findall(content):
                found[prefix].setdefault(match, [])
                if rel not in found[prefix][match]:
                    found[prefix][match].append(rel)

    reqs_missing_test = []
    for req_id in sorted(found["REQ"]):
        num = req_id.split("-", 1)[1]
        if f"TEST-{num}" not in found["TEST"]:
            reqs_missing_test.append(req_id)

    return {
        "scope": raw_scope,
        "files_scanned": len(files),
        "counts": {k: len(v) for k, v in found.items()},
        "ids": {k: sorted(v.keys()) for k, v in found.items()},
        "reqs_missing_matching_test_id": reqs_missing_test,
    }, False


def _parse_frontmatter(text: str) -> dict[str, str] | None:
    if not text.startswith("---\n"):
        return None
    parts = text.split("---\n", 2)
    if len(parts) < 3:
        return None
    raw_fm = parts[1]
    data: dict[str, str] = {}
    lines = raw_fm.splitlines()
    idx = 0
    while idx < len(lines):
        line = lines[idx]
        if not line.strip() or line.lstrip().startswith("#"):
            idx += 1
            continue
        if ":" not in line or line.startswith((" ", "\t")):
            idx += 1
            continue
        key, val = line.split(":", 1)
        key = key.strip()
        val = val.strip()
        if val in (">-", ">", "|-", "|"):
            chunks: list[str] = []
            idx += 1
            while idx < len(lines) and (lines[idx].startswith(" ") or not lines[idx].strip()):
                if lines[idx].strip():
                    chunks.append(lines[idx].strip())
                idx += 1
            data[key] = " ".join(chunks)
            continue
        data[key] = val.strip('"').strip("'")
        idx += 1
    return data


def _check_secrets(text: str, rel_path: str, issues: list[str]) -> None:
    for pattern in SECRET_PATTERNS:
        if pattern.search(text):
            issues.append(f"Potential secret pattern matched in {rel_path}")


def tool_check_governance_hygiene(_args: dict[str, Any]) -> tuple[dict[str, Any], bool]:
    issues: list[str] = []

    agents_path = REPO_ROOT / "AGENTS.md"
    agents_bytes = 0
    if not agents_path.is_file():
        issues.append("Missing AGENTS.md at repository root.")
    else:
        agents_bytes = agents_path.stat().st_size
        if agents_bytes >= 12000:
            issues.append(f"AGENTS.md exceeds 12,000-byte target ({agents_bytes} bytes).")

    skills_root = REPO_ROOT / ".agents" / "skills"
    skills_checked: list[str] = []
    if not skills_root.is_dir():
        issues.append("Missing .agents/skills/ directory.")
    else:
        for skill_dir in sorted(p for p in skills_root.iterdir() if p.is_dir()):
            skill_md = skill_dir / "SKILL.md"
            if not skill_md.is_file():
                issues.append(f"Missing SKILL.md in {skill_dir.relative_to(REPO_ROOT)}")
                continue
            skills_checked.append(skill_dir.name)
            content = skill_md.read_text(encoding="utf-8")
            fm = _parse_frontmatter(content)
            if fm is None:
                issues.append(f"Missing/invalid YAML frontmatter in {skill_md.relative_to(REPO_ROOT)}")
                continue
            if fm.get("name") != skill_dir.name:
                issues.append(
                    f"Skill name mismatch in {skill_md.relative_to(REPO_ROOT)}: "
                    f"'{fm.get('name')}' != '{skill_dir.name}'"
                )
            desc = fm.get("description", "")
            if not desc.startswith("Use when"):
                issues.append(
                    f"Skill description in {skill_md.relative_to(REPO_ROOT)} must start with 'Use when'."
                )
            for match in re.finditer(r"\(\./(references/[^)]+)\)", content):
                ref_target = skill_dir / match.group(1)
                if not ref_target.is_file():
                    issues.append(
                        f"Broken reference link '{match.group(1)}' in {skill_md.relative_to(REPO_ROOT)}"
                    )

    plugins_root = REPO_ROOT / ".agents" / "plugins"
    plugins_checked: list[str] = []
    if plugins_root.is_dir():
        for plugin_dir in sorted(p for p in plugins_root.iterdir() if p.is_dir()):
            plugins_checked.append(plugin_dir.name)
            for fname in ("plugin.json", "mcp_config.json"):
                cfg_path = plugin_dir / fname
                if not cfg_path.is_file():
                    if fname == "plugin.json":
                        issues.append(f"Missing plugin.json in {plugin_dir.relative_to(REPO_ROOT)}")
                    continue
                raw = cfg_path.read_text(encoding="utf-8")
                rel_cfg = cfg_path.relative_to(REPO_ROOT).as_posix()
                _check_secrets(raw, rel_cfg, issues)
                try:
                    parsed = json.loads(raw)
                except json.JSONDecodeError as exc:
                    issues.append(f"Invalid JSON in {rel_cfg}: {exc}")
                    continue
                if fname == "mcp_config.json" and isinstance(parsed, dict):
                    servers = parsed.get("mcpServers", {})
                    if isinstance(servers, dict):
                        for srv_name, srv_cfg in servers.items():
                            if not isinstance(srv_cfg, dict):
                                continue
                            for arg in srv_cfg.get("args", []):
                                if isinstance(arg, str) and arg.endswith((".py", ".sh")):
                                    try:
                                        script_path = resolve_inside_repo(REPO_ROOT, arg)
                                    except PathJailError as exc:
                                        issues.append(
                                            f"Plugin '{srv_name}' script escapes repo: {exc}"
                                        )
                                        continue
                                    if not script_path.is_file():
                                        issues.append(
                                            f"Plugin '{srv_name}' references missing script: {arg}"
                                        )

    platform_root = REPO_ROOT / "platform_projects"
    platform_domains: list[str] = []
    if not platform_root.is_dir():
        issues.append("Missing platform_projects/ directory.")
    else:
        platform_domains = sorted(p.name for p in platform_root.iterdir() if p.is_dir())
        if platform_domains != ["automotive", "iot"]:
            issues.append(
                f"platform_projects/ must contain strictly ['automotive', 'iot'], "
                f"found {platform_domains}"
            )

    return {
        "ok": len(issues) == 0,
        "agents_md_bytes": agents_bytes,
        "skills_checked": skills_checked,
        "plugins_checked": plugins_checked,
        "platform_domains": platform_domains,
        "issues": issues,
    }, False


TOOL_SPECS = [
    {
        "name": "list_workspace_projects",
        "description": (
            "Lists shared/, platform_projects/{automotive,iot}, and active customer_projects/ "
            "directories (skipping _template) with layout health flags."
        ),
        "inputSchema": {
            "type": "object",
            "properties": {
                "domain": {
                    "type": "string",
                    "enum": list(ALLOWED_DOMAINS),
                    "default": "all",
                    "description": "Filter projects by domain.",
                }
            },
            "additionalProperties": False,
        },
    },
    {
        "name": "check_memory_footprint",
        "description": (
            "Runs 'size' (shell=False) on built static archives inside build_dir and compares "
            "text bytes against max_text_bytes."
        ),
        "inputSchema": {
            "type": "object",
            "properties": {
                "build_dir": {
                    "type": "string",
                    "default": "build/host-release",
                    "description": "Repository-relative build directory.",
                },
                "max_text_bytes": {
                    "type": "integer",
                    "minimum": 1,
                    "default": 4096,
                    "description": "Maximum allowed .text byte budget per archive.",
                },
            },
            "additionalProperties": False,
        },
    },
    {
        "name": "audit_traceability",
        "description": (
            "Scans repository docs and source/test files for REQ-xxx, ARCH-xxx, and TEST-xxx IDs "
            "and flags requirements without matching TEST-xxx IDs."
        ),
        "inputSchema": {
            "type": "object",
            "properties": {
                "scope": {
                    "type": "string",
                    "default": ".",
                    "description": "Repository-relative file or directory scope.",
                }
            },
            "additionalProperties": False,
        },
    },
    {
        "name": "check_governance_hygiene",
        "description": (
            "Checks AGENTS.md byte budget, all workspace SKILL.md frontmatter and links, "
            "plugin/mcp_config JSON validity and secret hygiene, and platform_projects domain isolation."
        ),
        "inputSchema": {
            "type": "object",
            "properties": {},
            "additionalProperties": False,
        },
    },
]

TOOL_DISPATCH = {
    "list_workspace_projects": tool_list_workspace_projects,
    "check_memory_footprint": tool_check_memory_footprint,
    "audit_traceability": tool_audit_traceability,
    "check_governance_hygiene": tool_check_governance_hygiene,
}


def _send_response(payload: dict[str, Any]) -> None:
    sys.stdout.write(json.dumps(payload, separators=(",", ":")) + "\n")
    sys.stdout.flush()


def handle_request(msg: dict[str, Any]) -> dict[str, Any] | None:
    if "id" not in msg:
        return None
    req_id = msg["id"]
    method = msg.get("method")
    params = msg.get("params", {})

    if not isinstance(method, str):
        return {
            "jsonrpc": "2.0",
            "id": req_id,
            "error": {"code": -32600, "message": "Invalid Request: method must be a string"},
        }
    if params is None:
        params = {}
    if not isinstance(params, dict):
        return {
            "jsonrpc": "2.0",
            "id": req_id,
            "error": {"code": -32602, "message": "Invalid params: expected JSON object"},
        }

    if method == "initialize":
        return {
            "jsonrpc": "2.0",
            "id": req_id,
            "result": {
                "protocolVersion": PROTOCOL_VERSION,
                "capabilities": {"tools": {}},
                "serverInfo": SERVER_INFO,
            },
        }
    if method == "ping":
        return {"jsonrpc": "2.0", "id": req_id, "result": {}}
    if method == "tools/list":
        return {"jsonrpc": "2.0", "id": req_id, "result": {"tools": TOOL_SPECS}}
    if method == "tools/call":
        name = params.get("name")
        arguments = params.get("arguments", {})
        if not isinstance(name, str) or name not in TOOL_DISPATCH:
            return {
                "jsonrpc": "2.0",
                "id": req_id,
                "error": {"code": -32601, "message": f"Unknown tool: {name}"},
            }
        if not isinstance(arguments, dict):
            return {
                "jsonrpc": "2.0",
                "id": req_id,
                "error": {"code": -32602, "message": "Invalid arguments: expected JSON object"},
            }
        result_data, is_error = TOOL_DISPATCH[name](arguments)
        return {
            "jsonrpc": "2.0",
            "id": req_id,
            "result": {
                "content": [{"type": "text", "text": json.dumps(result_data, indent=2)}],
                "isError": is_error,
            },
        }

    return {
        "jsonrpc": "2.0",
        "id": req_id,
        "error": {"code": -32601, "message": f"Method not found: {method}"},
    }


def main() -> int:
    for line in sys.stdin:
        stripped = line.strip()
        if not stripped:
            continue
        try:
            msg = json.loads(stripped)
        except json.JSONDecodeError as exc:
            _send_response(
                {
                    "jsonrpc": "2.0",
                    "id": None,
                    "error": {"code": -32700, "message": f"Parse error: {exc}"},
                }
            )
            continue
        if not isinstance(msg, dict):
            _send_response(
                {
                    "jsonrpc": "2.0",
                    "id": None,
                    "error": {"code": -32600, "message": "Invalid Request: expected JSON object"},
                }
            )
            continue
        response = handle_request(msg)
        if response is not None:
            _send_response(response)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
