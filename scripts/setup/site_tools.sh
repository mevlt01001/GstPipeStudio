#!/usr/bin/env bash
# site_tools.sh – makes sure what builds the website is on this system, Ubuntu 24.04 (it uses apt): a compiler for
# WebAssembly, Python's markdown package and node.
set -euo pipefail

# sudo, unless we are root already (a container usually is root and has no sudo)
SUDO=sudo
[ "$(id -u)" = 0 ] && SUDO=

$SUDO apt-get update
$SUDO env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends clang-18 lld-18 wasi-libc \
    libc++-18-dev-wasm32 libc++abi-18-dev-wasm32 libclang-rt-18-dev-wasm32 binaryen python3-markdown nodejs

# exit code of the script: 0 = every tool answers
clang++-18 --version && wasm-opt --version && node --version && python3 -c 'import markdown'
