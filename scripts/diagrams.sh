#!/usr/bin/env bash
# diagrams.sh – makes docs/v3/diagrams/ (PlantUML) from v3's code, by the diagrams v3/.clang-uml lists.
#
#   v3/scripts/diagrams.sh [--check]
#     --check      exit 1 if the diagrams in git are not the ones the code makes now (CI)
#
# Reads compile_commands.json from GPS_BUILD (default build-v3; configure it first: cmake -S v3 -B build-v3).
# Needs clang-uml: it is in the Docker image (scripts/check_lint_tools.sh). Exit code: 0 = made (and, with --check, unchanged).
set -euo pipefail
cd "$(git -C "$(dirname "${BASH_SOURCE[0]}")" rev-parse --show-toplevel)"

CHECK=0
case "${1:-}" in
    --check) CHECK=1 ;;
    -h|--help) sed -n '2,8p' "${BASH_SOURCE[0]}"; exit 0 ;;
    "") ;;
    *) echo "diagrams.sh: unknown argument $1" >&2; exit 2 ;;
esac
BUILD="$(realpath "${GPS_BUILD:-build-v3}")"
command -v clang-uml >/dev/null || { echo "diagrams.sh: no clang-uml; it is in the Docker image" >&2; exit 2; }
[ -f "$BUILD/compile_commands.json" ] || {
    echo "diagrams.sh: $BUILD/compile_commands.json is missing; configure first: cmake -S v3 -B $BUILD" >&2; exit 2; }

(cd v3 && clang-uml --quiet -c .clang-uml -d "$BUILD" -t "${GPS_LINT_JOBS:-4}" -g plantuml)
echo "diagrams.sh: docs/v3/diagrams/ made"

if [ $CHECK = 1 ] && [ -n "$(git status --porcelain -- docs/v3/diagrams)" ]; then
    git status --short -- docs/v3/diagrams
    echo "diagrams.sh: the diagrams changed with the code; run v3/scripts/diagrams.sh and commit them" >&2
    exit 1
fi
