#!/usr/bin/env bash
# check_lint_tools.sh – makes sure clang-tidy, clang-format (LLVM 23) and clang-uml are on this system (it uses apt).
set -euo pipefail

LLVM=23
CODENAME="$(. /etc/os-release && echo "$VERSION_CODENAME")"

# sudo, unless we are root already (a container usually is root and has no sudo)
SUDO=sudo
[ "$(id -u)" = 0 ] && SUDO=

$SUDO apt-get update
$SUDO env DEBIAN_FRONTEND=noninteractive apt-get install -y ca-certificates curl gnupg software-properties-common

# LLVM's own apt repository: the distributions ship older clang-tidy versions.
$SUDO install -d /etc/apt/keyrings
curl -fsSL https://apt.llvm.org/llvm-snapshot.gpg.key | $SUDO gpg --dearmor --yes -o /etc/apt/keyrings/llvm.gpg
echo "deb [signed-by=/etc/apt/keyrings/llvm.gpg] http://apt.llvm.org/$CODENAME/ llvm-toolchain-$CODENAME-$LLVM main" |
    $SUDO tee /etc/apt/sources.list.d/llvm.list >/dev/null

# clang-uml's maintainer publishes it in a PPA.
$SUDO add-apt-repository -y ppa:bkryza/clang-uml

$SUDO apt-get update
$SUDO env DEBIAN_FRONTEND=noninteractive apt-get install -y "clang-tidy-$LLVM" "clang-format-$LLVM" "clang-tools-$LLVM" clang-uml

# Plain names, so scripts and editors find them without the version suffix.
for tool in clang-tidy clang-format run-clang-tidy clang-tidy-diff git-clang-format; do
    for path in "/usr/bin/$tool-$LLVM" "/usr/bin/$tool-$LLVM.py" "/usr/lib/llvm-$LLVM/bin/$tool" "/usr/lib/llvm-$LLVM/share/clang/$tool.py"; do
        if [ -e "$path" ]; then $SUDO ln -sf "$path" "/usr/local/bin/$tool"; break; fi
    done
done

# exit code of the script: 0 = every tool answers
clang-tidy --version && clang-format --version && run-clang-tidy -h >/dev/null && clang-tidy-diff -h >/dev/null &&
    git-clang-format -h >/dev/null && clang-uml --version
