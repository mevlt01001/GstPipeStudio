#!/usr/bin/env bash
# lint.sh – checks v3's C++ against its style: clang-format, clang-tidy (v3/.clang-tidy) and check_uses.py.
#
#   v3/scripts/lint.sh [--all] [--fix] [file ...]
#     no file      the C++ files changed since HEAD (untracked ones too); with --all, every file of v3
#     --fix        applies the format and the clang-tidy fixes instead of reporting them
#
# clang-tidy reads compile_commands.json from GPS_BUILD (default build-v3; configure it first:
# cmake -S v3 -B build-v3). Tools: GPS_CLANG_TIDY / GPS_CLANG_FORMAT, else PATH, else the copies the VS Code
# C/C++ extension bundles. Exit code: 0 = no finding.
set -uo pipefail
cd "$(git -C "$(dirname "${BASH_SOURCE[0]}")" rev-parse --show-toplevel)"

ALL=0; FIX=0; FILES=()
for arg in "$@"; do
    case "$arg" in
        --all) ALL=1 ;;
        --fix) FIX=1 ;;
        -h|--help) sed -n '2,10p' "${BASH_SOURCE[0]}"; exit 0 ;;
        *) FILES+=("$arg") ;;
    esac
done
BUILD="${GPS_BUILD:-build-v3}"
JOBS="${GPS_LINT_JOBS:-4}"

# The VS Code extension ships its tools without the execute bit, so they are run from a private copy.
find_tool() {  # find_tool <env value> <name>
    if [ -n "$1" ]; then echo "$1"; return; fi
    if command -v "$2" >/dev/null; then command -v "$2"; return; fi
    local bundled copy
    bundled="$(ls -d "$HOME"/.vscode/extensions/ms-vscode.cpptools-*/LLVM/bin/"$2" 2>/dev/null | sort -V | tail -n1)"
    [ -n "$bundled" ] || return 1
    copy="${XDG_CACHE_HOME:-$HOME/.cache}/gps-lint/$(basename "$(dirname "$(dirname "$(dirname "$bundled")")")")/$2"
    if [ ! -x "$copy" ]; then mkdir -p "$(dirname "$copy")" && cp "$bundled" "$copy" && chmod +x "$copy"; fi
    echo "$copy"
}
TIDY="$(find_tool "${GPS_CLANG_TIDY:-}" clang-tidy)" || { echo "lint.sh: no clang-tidy found" >&2; exit 2; }
FORMAT="$(find_tool "${GPS_CLANG_FORMAT:-}" clang-format)" || { echo "lint.sh: no clang-format found" >&2; exit 2; }

# clang finds GCC's C++ headers through the GCC the build uses; a bundled clang also lacks its own builtin headers.
GCC_DIR="$(dirname "$(g++ -print-libgcc-file-name)")"
EXTRA=(--extra-arg="--gcc-install-dir=$GCC_DIR")
case "$TIDY" in *gps-lint*) EXTRA+=(--extra-arg="-isystem$GCC_DIR/include") ;; esac

# The files: given, every one, or the changed ones.
if [ ${#FILES[@]} -eq 0 ]; then
    if [ $ALL = 1 ]; then
        mapfile -t FILES < <(git ls-files --cached --others --exclude-standard 'v3/*.cpp' 'v3/*.cc' 'v3/*.h' |
            sort -u)  # also what is new and not added yet
    else
        mapfile -t FILES < <({ git diff --name-only HEAD -- v3; git ls-files --others --exclude-standard v3; } |
            grep -E '\.(cpp|cc|h)$' | sort -u | while read -r f; do [ -f "$f" ] && echo "$f"; done)
    fi
fi
if [ ${#FILES[@]} -eq 0 ]; then echo "lint.sh: no C++ file to check"; exec python3 v3/scripts/check_uses.py v3; fi

# clang-tidy runs on sources; a changed header is checked through the sources of its folder.
mapfile -t SOURCES < <(for f in "${FILES[@]}"; do
    case "$f" in
        *.h) ls "$(dirname "$f")"/*.cpp "$(dirname "$f")"/*.cc 2>/dev/null ;;
        *) echo "$f" ;;
    esac
done | sort -u)

status=0

echo "== clang-format ($("$FORMAT" --version | grep -o 'version [0-9.]*'), ${#FILES[@]} files)"
if [ $FIX = 1 ]; then
    "$FORMAT" -i "${FILES[@]}"
else
    count=$("$FORMAT" --dry-run "${FILES[@]}" 2>&1 | grep -c ': warning: code should be clang-formatted') || true
    echo "$count places need formatting"; [ "$count" = 0 ] || status=1
fi

echo "== clang-tidy ($("$TIDY" --version | grep -o 'version [0-9.]*'), ${#SOURCES[@]} sources)"
if [ ! -f "$BUILD/compile_commands.json" ]; then
    echo "lint.sh: $BUILD/compile_commands.json is missing; configure first: cmake -S v3 -B $BUILD" >&2; exit 2
fi
MAP="$BUILD/modules.map"
[ -f "$MAP" ] || { echo "lint.sh: $MAP is missing; configure again: cmake -S v3 -B $BUILD" >&2; exit 2; }
# The layering check: a file is part of the module of its folder (check_uses.py rule 1), a test of <module>.tests.
tidy_one() {  # tidy_one <file> [clang-tidy option ...]
    local file="$1" dir name; shift
    dir="$(dirname "${file#v3/}")"
    case "/$dir/" in
        */tests/*) dir="${dir%%/tests*}"; name="${dir//\//.}.tests" ;;
        *) name="${dir//\//.}" ;;
    esac
    # -fno-cxx-modules: under C++20 clang would import the map's headers as modules (Google: no C++20 modules).
    "$TIDY" -p "$BUILD" --quiet "${EXTRA[@]}" --extra-arg=-fno-cxx-modules --extra-arg=-fmodules-decluse \
        --extra-arg="-fmodule-name=$name" \
        --extra-arg="-fmodule-map-file=$PWD/$MAP" "$@" "$file" 2>/dev/null
}
LOG="$BUILD/lint-tidy.log"; FOUND="$BUILD/lint-findings.txt"
if [ $FIX = 1 ]; then
    # One file at a time: two processes fixing the same header would write it twice.
    for f in "${SOURCES[@]}"; do tidy_one "$f" --fix; done >"$LOG"
else
    export -f tidy_one; export TIDY BUILD MAP; export EXTRA_LIST="${EXTRA[*]}"
    printf '%s\0' "${SOURCES[@]}" | xargs -0 -P "$JOBS" -I{} bash -c 'EXTRA=($EXTRA_LIST); tidy_one "$1"' _ {} >"$LOG"
fi
# A header seen from several sources reports its warnings once.
grep -E ': (warning|error): ' "$LOG" | sort -u >"$FOUND"
# Without --all, only the warnings in the files asked for count, not those in the headers they include; errors all do.
if [ $ALL = 0 ]; then
    { grep ': error: ' "$FOUND"; printf "$PWD/%s:\n" "${FILES[@]}" | grep -F -f - "$FOUND" | grep -v ': error: '; } >"$FOUND.mine"
    mv "$FOUND.mine" "$FOUND"
fi
grep -v ': error: ' "$FOUND" | grep -o '\[[a-z0-9.,-]*\]$' | sort | uniq -c | sort -rn
errors=$(grep -c ': error: ' "$FOUND") || true
total=$(wc -l <"$FOUND")
echo "$total findings ($errors errors), listed in $FOUND"
[ "$total" = 0 ] || status=1

echo "== check_uses.py"
python3 v3/scripts/check_uses.py v3 || status=1
exit $status
