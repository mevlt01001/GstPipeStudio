#!/usr/bin/env bash
# build.sh – compiles the website's viewer: site/viewer/build.sh <out.wasm>
# Needs what scripts/setup/site_tools.sh installs.
# SPDX-License-Identifier: MIT
set -euo pipefail
out=$(realpath -m "$1")
src=${GPS_SRC:-$(cd "$(dirname "$0")/../../src" && pwd)}
here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

# The modules the viewer stands on; what of them it does not call is left out
# by the linker.
modules=(colors doc/conffile doc/diagram doc/importing doc/launchsyntax
  doc/launchtext doc/picture doc/planning doc/privacy doc/sharelink
  doc/templates geometry json
  layoutengine model/capswords model/graph model/padkey model/plan
  nvidia/badge routing utf8)
sources=("$here/viewer.cc")
for module in "${modules[@]}"; do sources+=("$src/$module"/*.cc); done
how=(--target=wasm32-wasi -std=c++20 -Oz -flto -fno-exceptions -fno-rtti
  "-I$src")

export work
compile() {
  clang++-18 "${@:2}" -c "$1" -o "$work/$(echo "$1" | tr / _).o"
}
export -f compile
printf '%s\0' "${sources[@]}" |
  xargs -0 -P 4 -I{} bash -c 'compile "$@"' _ {} "${how[@]}"
clang++-18 "${how[@]}" -mexec-model=reactor -Wl,--strip-all -Wl,--gc-sections \
  "$work"/*.o -o "$work/viewer.wasm"
wasm-opt -Oz --enable-bulk-memory --enable-sign-ext \
  --enable-mutable-globals "$work/viewer.wasm" -o "$out"
