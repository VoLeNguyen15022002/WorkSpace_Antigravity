#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

usage() {
  echo "Usage: bash scripts/new_customer_project.sh <automotive|iot> <project_name> [--dest-root <dir>]" >&2
  exit 1
}

if [ "$#" -lt 2 ]; then
  usage
fi

DOMAIN="$1"
PROJECT_NAME="$2"
shift 2

DEST_ROOT="${REPO_ROOT}/customer_projects"
while [ "$#" -gt 0 ]; do
  case "$1" in
    --dest-root)
      if [ "$#" -lt 2 ]; then
        usage
      fi
      DEST_ROOT="$2"
      shift 2
      ;;
    *)
      echo "Error: unknown argument '$1'" >&2
      usage
      ;;
  esac
done

case "$DOMAIN" in
  automotive|iot) ;;
  *)
    echo "Error: invalid domain '${DOMAIN}'. Expected 'automotive' or 'iot'." >&2
    exit 1
    ;;
esac

if ! [[ "$PROJECT_NAME" =~ ^[a-z][a-z0-9_]{1,47}$ ]]; then
  echo "Error: invalid project_name '${PROJECT_NAME}'. Must match ^[a-z][a-z0-9_]{1,47}$." >&2
  exit 1
fi

TEMPLATE_DIR="${REPO_ROOT}/customer_projects/${DOMAIN}/_template"
if [ ! -d "$TEMPLATE_DIR" ]; then
  echo "Error: missing template directory '${TEMPLATE_DIR}'." >&2
  exit 1
fi

TARGET_DIR="${DEST_ROOT}/${DOMAIN}/${PROJECT_NAME}"
if [ -e "$TARGET_DIR" ]; then
  echo "Error: target directory already exists: '${TARGET_DIR}'." >&2
  exit 1
fi

mkdir -p "${DEST_ROOT}/${DOMAIN}"
cp -r "$TEMPLATE_DIR" "$TARGET_DIR"

python3 - "$TARGET_DIR" "$PROJECT_NAME" <<'PY'
from pathlib import Path
import sys

target = Path(sys.argv[1])
proj = sys.argv[2]
for rel in ("CMakeLists.txt", "README.md"):
    path = target / rel
    if path.is_file():
        path.write_text(path.read_text(encoding="utf-8").replace("@PROJECT_NAME@", proj), encoding="utf-8")
PY

rm -f "${TARGET_DIR}/docs/.gitkeep"
cp "${REPO_ROOT}/docs/templates/customer_kickoff_template.md" "${TARGET_DIR}/docs/customer_kickoff.md"
cp "${REPO_ROOT}/docs/templates/implementation_plan_template.md" "${TARGET_DIR}/docs/implementation_plan.md"
cp "${REPO_ROOT}/docs/templates/release_walkthrough_template.md" "${TARGET_DIR}/docs/release_walkthrough.md"
cp "${REPO_ROOT}/docs/templates/misra_deviation_template.md" "${TARGET_DIR}/docs/misra_deviations.md"

echo "Created customer project: ${TARGET_DIR}"
echo "Next steps:"
echo "  1. Fill in ${TARGET_DIR}/docs/customer_kickoff.md"
echo "  2. Run EGM Elephant draft + Goldfish review for ${TARGET_DIR}/docs/implementation_plan.md (GATE 1)"
echo "  3. Verify with: bash scripts/verify_host.sh"
