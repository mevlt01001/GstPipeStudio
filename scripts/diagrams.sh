#!/usr/bin/env bash
# diagrams.sh – makes docs/diagrams/ (PlantUML) from the code, by the diagrams src/.clang-uml lists.
#
#   scripts/diagrams.sh [--check]
#     --check      exit 1 if the diagrams in git are not the ones the code makes now (CI)
#
# Reads compile_commands.json from GPS_BUILD (default build; configure it first: cmake -S . -B build).
# Needs clang-uml: it is in the Docker image (scripts/setup/lint_tools.sh). Exit code: 0 = made (and, with --check, unchanged).
set -euo pipefail
cd "$(git -C "$(dirname "${BASH_SOURCE[0]}")" rev-parse --show-toplevel)"

CHECK=0
case "${1:-}" in
    --check) CHECK=1 ;;
    -h|--help) sed -n '2,8p' "${BASH_SOURCE[0]}"; exit 0 ;;
    "") ;;
    *) echo "diagrams.sh: unknown argument $1" >&2; exit 2 ;;
esac
BUILD="$(realpath "${GPS_BUILD:-build}")"
command -v clang-uml >/dev/null || { echo "diagrams.sh: no clang-uml; it is in the Docker image" >&2; exit 2; }
[ -f "$BUILD/compile_commands.json" ] || {
    echo "diagrams.sh: $BUILD/compile_commands.json is missing; configure first: cmake -S . -B $BUILD" >&2; exit 2; }

# The headers are those of the compiler that builds the code: clang would take the newest GCC's, which this clang may not
# know how to read.
# clang-uml ends with 0 although a diagram failed: what it says decides.
SAID="$(cd src && clang-uml --quiet -c .clang-uml -d "$BUILD" --query-driver . -t "${GPS_LINT_JOBS:-4}" -g plantuml 2>&1)" || { echo "$SAID" >&2; exit 1; }
if grep -q '\[error\]' <<<"$SAID"; then
    echo "$SAID" >&2
    echo "diagrams.sh: a diagram was not made; was $BUILD configured in this folder?" >&2
    exit 1
fi
scripts/sort_diagrams.py docs/diagrams/*.puml
echo "diagrams.sh: docs/diagrams/ made"

if [ $CHECK = 1 ] && [ -n "$(git status --porcelain -- docs/diagrams)" ]; then
    git status --short -- docs/diagrams
    echo "diagrams.sh: the diagrams changed with the code; run scripts/diagrams.sh and commit them" >&2
    exit 1
fi
