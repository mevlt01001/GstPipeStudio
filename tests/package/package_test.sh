#!/usr/bin/env bash
# package_test.sh – installs a package on a clean Ubuntu, in a container of its own, and uses it as a person would.
#
#   tests/package/package_test.sh <GstPipeStudio-<ubuntu>-<arch>.deb>      (needs docker and the network; some five minutes)
#
# The Ubuntu is the one in the file's name. Exit: 0 when everything held.
set -euo pipefail
[ $# = 1 ] && [ -f "$1" ] || { sed -n '2,6p' "${BASH_SOURCE[0]}" >&2; exit 2; }
DEB="$(realpath "$1")"
UBUNTU="$(basename "$DEB" | sed -n 's/^GstPipeStudio-\([0-9.]*\)-.*[.]deb$/\1/p')"
[ -n "$UBUNTU" ] || { echo "package_test.sh: no Ubuntu in the name of $DEB" >&2; exit 2; }
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
exec docker run --rm --init --volume "$DEB:/given/gstpipestudio.deb:ro" --volume "$HERE/in_container.sh:/given/test.sh:ro" \
    "ubuntu:$UBUNTU" bash /given/test.sh
