#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$REPO_ROOT"

echo "=== 1. Governance, Skills, Plugins & Domain Isolation Hygiene ==="
bytes="$(wc -c < AGENTS.md)"
echo "AGENTS.md bytes: ${bytes}"
test "$bytes" -lt 12000

python3 - <<'PY'
import json
import re
from pathlib import Path

# Validate all workspace skills
skills_root = Path(".agents/skills")
skill_dirs = sorted(p for p in skills_root.iterdir() if p.is_dir())
expected_skills = {"embedded-orchestrator", "automotive-engineering", "iot-edge-engineering"}
found_skills = {p.name for p in skill_dirs}
assert expected_skills.issubset(found_skills), f"Missing skills: {expected_skills - found_skills}"

for skill_dir in skill_dirs:
    skill_path = skill_dir / "SKILL.md"
    assert skill_path.is_file(), f"Missing {skill_path}"
    skill = skill_path.read_text(encoding="utf-8")
    assert skill.startswith("---\n"), f"Missing YAML frontmatter in {skill_path}"
    fm = skill.split("---\n", 2)[1]
    assert f"name: {skill_dir.name}" in fm, f"Skill name mismatch in {skill_path}"
    assert "description:" in fm, f"Missing skill description in {skill_path}"
    assert "Use when" in fm, f"Description must start with 'Use when' in {skill_path}"
    for match in re.finditer(r"\(\./(references/[^)]+)\)", skill):
        target = skill_dir / match.group(1)
        assert target.is_file(), f"Broken skill reference link: {target}"

# Validate workspace MCP plugin manifests
plugin_dir = Path(".agents/plugins/embedded-workspace-mcp")
for fname in ("plugin.json", "mcp_config.json"):
    cfg = plugin_dir / fname
    assert cfg.is_file(), f"Missing {cfg}"
    json.loads(cfg.read_text(encoding="utf-8"))

# Enforce strictly two domains in platform_projects/
domains = sorted(p.name for p in Path("platform_projects").iterdir() if p.is_dir())
assert domains == ["automotive", "iot"], f"Expected ['automotive', 'iot'], got {domains}"

print(f"Governance hygiene check: OK (skills={sorted(found_skills)}, domains={domains})")
PY

echo "=== 2. Formatting Check (clang-format) ==="
format_roots=(shared platform_projects)
while IFS= read -r proj_dir; do
  format_roots+=("$proj_dir")
done < <(find customer_projects -mindepth 2 -maxdepth 2 -type d ! -name '_*' | sort)

mapfile -t format_files < <(
  find "${format_roots[@]}" -type f \( -name '*.h' -o -name '*.hpp' -o -name '*.c' -o -name '*.cpp' \) | sort
)
clang-format --dry-run --Werror "${format_files[@]}"
echo "clang-format check: OK (${#format_files[@]} files)"

echo "=== 3. Configure, Build & Test (host-debug, host-release, host-clang) ==="
for preset in host-debug host-release host-clang; do
  echo "--- Preset: ${preset} ---"
  cmake --preset "${preset}"
  cmake --build --preset "${preset}"
  ctest --preset "${preset}" --output-on-failure
done

echo "=== 4. Valgrind Leak & Memory Error Check ==="
valgrind \
  --leak-check=full \
  --show-leak-kinds=definite,indirect,possible \
  --errors-for-leak-kinds=definite,indirect,possible \
  --error-exitcode=1 \
  build/host-release/shared/tests/test_safety_supervisor

echo "=== 5. Static Analysis (clang-tidy) ==="
clang-tidy -p build/host-clang shared/firmware/core/src/safety_supervisor.cpp

echo "=== 6. Static Analysis (cppcheck) ==="
cppcheck \
  --enable=warning,style,performance,portability \
  --inline-suppr \
  --suppress=missingIncludeSystem \
  --error-exitcode=1 \
  --std=c++17 \
  -Ishared/firmware/core/include \
  -Ishared/firmware/hal/include \
  shared/firmware/core/src

cppcheck \
  --enable=warning,style,performance,portability \
  --inline-suppr \
  --suppress=missingIncludeSystem \
  --suppress=constParameterCallback:shared/firmware/adapters/target_stub/src/target_hal_stub.c \
  --error-exitcode=1 \
  --std=c11 \
  -Ishared/firmware/adapters/target_stub/include \
  -Ishared/firmware/hal/include \
  shared/firmware/adapters/target_stub/src

cppcheck \
  --enable=warning,style,performance,portability \
  --inline-suppr \
  --suppress=missingIncludeSystem \
  --error-exitcode=1 \
  --std=c11 \
  -Iplatform_projects/automotive/firmware/hal/include \
  -Ishared/firmware/hal/include \
  platform_projects/automotive/tests/contract_compile_check.c

cppcheck \
  --enable=warning,style,performance,portability \
  --inline-suppr \
  --suppress=missingIncludeSystem \
  --error-exitcode=1 \
  --std=c11 \
  -Iplatform_projects/iot/firmware/hal/include \
  -Ishared/firmware/hal/include \
  platform_projects/iot/tests/contract_compile_check.c

echo "=== 7. Workspace MCP Server Tests ==="
if command -v pytest >/dev/null 2>&1; then
  pytest -v shared/tests/test_embedded_mcp_server.py
else
  python3 -m unittest -v shared/tests/test_embedded_mcp_server.py
fi

echo "=== 8. Customer Project Scaffold Smoke & Negative Tests ==="
tmp_dest="$(mktemp -d)"
trap 'rm -rf "$tmp_dest"' EXIT

bash scripts/new_customer_project.sh automotive demo_ecu --dest-root "$tmp_dest"
bash scripts/new_customer_project.sh iot demo_sensor --dest-root "$tmp_dest"

for spec in "automotive:demo_ecu" "iot:demo_sensor"; do
  dom="${spec%%:*}"
  name="${spec##*:}"
  pdir="${tmp_dest}/${dom}/${name}"
  test -f "${pdir}/CMakeLists.txt"
  test -f "${pdir}/README.md"
  ! grep -q '@PROJECT_NAME@' "${pdir}/CMakeLists.txt"
  ! grep -q '@PROJECT_NAME@' "${pdir}/README.md"
  for doc in customer_kickoff.md implementation_plan.md release_walkthrough.md misra_deviations.md; do
    test -f "${pdir}/docs/${doc}"
  done
done

# Negative tests: invalid domain, invalid names, duplicate directory
! bash scripts/new_customer_project.sh hybrid bad_proj --dest-root "$tmp_dest" 2>/dev/null
! bash scripts/new_customer_project.sh automotive _bad --dest-root "$tmp_dest" 2>/dev/null
! bash scripts/new_customer_project.sh iot ../evil --dest-root "$tmp_dest" 2>/dev/null
! bash scripts/new_customer_project.sh automotive demo_ecu --dest-root "$tmp_dest" 2>/dev/null
echo "Customer scaffold tests: OK"

echo "=== 9. Host Archive Size Summary ==="
size build/host-release/shared/firmware/core/libembedded_core.a \
     build/host-release/shared/firmware/adapters/target_stub/libembedded_target_stub.a

echo "=== ALL HOST VERIFICATION GATES PASSED ==="
