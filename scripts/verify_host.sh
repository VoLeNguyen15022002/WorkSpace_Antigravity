#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$REPO_ROOT"

echo "=== 1. Governance & Skill Hygiene ==="
bytes="$(wc -c < AGENTS.md)"
echo "AGENTS.md bytes: ${bytes}"
test "$bytes" -lt 12000

python3 - <<'PY'
from pathlib import Path
import re

skill_path = Path(".agents/skills/embedded-orchestrator/SKILL.md")
skill = skill_path.read_text(encoding="utf-8")
assert skill.startswith("---\n"), "Missing YAML frontmatter in SKILL.md"
fm = skill.split("---\n", 2)[1]
assert "name: embedded-orchestrator" in fm, "Missing skill name"
assert "description:" in fm, "Missing skill description"
assert "Use when" in fm, "Description must start with triggering condition"
for match in re.finditer(r"\(\./(references/[^)]+)\)", skill):
    target = skill_path.parent / match.group(1)
    assert target.is_file(), f"Broken skill reference link: {target}"
print("Skill hygiene check: OK")
PY

echo "=== 2. Formatting Check (clang-format) ==="
mapfile -t format_files < <(
  find firmware tests -type f \( -name '*.h' -o -name '*.hpp' -o -name '*.c' -o -name '*.cpp' \) | sort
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
  build/host-release/tests/test_safety_supervisor

echo "=== 5. Static Analysis (clang-tidy) ==="
clang-tidy -p build/host-clang firmware/core/src/safety_supervisor.cpp

echo "=== 6. Static Analysis (cppcheck) ==="
cppcheck \
  --enable=warning,style,performance,portability \
  --inline-suppr \
  --suppress=missingIncludeSystem \
  --error-exitcode=1 \
  --std=c++17 \
  -Ifirmware/core/include \
  -Ifirmware/hal/include \
  firmware/core/src

cppcheck \
  --enable=warning,style,performance,portability \
  --inline-suppr \
  --suppress=missingIncludeSystem \
  --suppress=constParameterCallback:firmware/adapters/target_stub/src/target_hal_stub.c \
  --error-exitcode=1 \
  --std=c11 \
  -Ifirmware/adapters/target_stub/include \
  -Ifirmware/hal/include \
  firmware/adapters/target_stub/src

echo "=== 7. Host Archive Size Summary ==="
size build/host-release/firmware/core/libembedded_core.a \
     build/host-release/firmware/adapters/target_stub/libembedded_target_stub.a

echo "=== ALL HOST VERIFICATION GATES PASSED ==="
