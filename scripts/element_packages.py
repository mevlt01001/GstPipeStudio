#!/usr/bin/env python3
"""element_packages.py – writes src/os/packages/table.cc: which package of Ubuntu brings which GStreamer element.

  element_packages.py      (needs docker and the network; about ten minutes)

It installs the packages in a container of each release and asks their plugins. Ubuntu's package index names the packages,
but its lists of their elements are not used: they lack souphttpsrc, and have elements that only the computer which built
the package had.
"""
import os
import subprocess
import sys
import textwrap

RELEASES = ("22.04", "24.04")
# These bring elements too, but the index does not say so.
UNLISTED = ("libgstreamer1.0-0 gstreamer1.0-nice gstreamer1.0-pipewire gstreamer1.0-rtsp gstreamer1.0-plugins-rtp gstreamer1.0-espeak "
            "gstreamer1.0-libcamera libges-1.0-0 libaravis-0.8-0 clapper")
ASK = """
export DEBIAN_FRONTEND=noninteractive
apt-get update -qq && apt-get install -y -qq gstreamer1.0-tools >&2 || exit 1
for package in $(apt-cache dumpavail | awk '/^Package: /{p=$2} /^Gstreamer-Elements: /{print p}' | sort -u) $UNLISTED; do
    apt-get install -y -qq $package >&2 || continue      # not every release has every package
    for plugin in $(dpkg -L $package | grep '/gstreamer-1.0/[^/]*[.]so$'); do
        gst-inspect-1.0 --print-plugin-auto-install-info $plugin 2>/dev/null | sed -n "s/^element-/$package /p"
    done
done
"""
TABLE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "os", "packages", "table.cc")
HEAD = """// table.cc – see table.h. Written by scripts/element_packages.py.
// SPDX-License-Identifier: MIT
#include "os/packages/table.h"

namespace gps::os {

const char* const kElementsOfUbuntu = R"(
"""
TAIL = """)";

}  // namespace gps::os
"""


def brought(release):
    """{(package, element)} of one release."""
    answer = subprocess.run(["docker", "run", "--rm", "--env", f"UNLISTED={UNLISTED}", f"ubuntu:{release}", "bash", "-c", ASK],
                            stdout=subprocess.PIPE, text=True, check=True).stdout
    return {tuple(line.split()) for line in answer.splitlines()}


def main():
    found = {release: brought(release) for release in RELEASES}
    everywhere = set.intersection(*found.values())
    rows = {}
    for package, element in everywhere:
        rows.setdefault(package, []).append(element)
    for release, pairs in found.items():
        for package, element in pairs - everywhere:
            rows.setdefault(f"{package}/{release}", []).append(element)
    with open(TABLE, "w") as table:
        table.write(HEAD)
        for row in sorted(rows):
            table.write(textwrap.fill(f"{row}: {' '.join(sorted(rows[row]))}", 80, subsequent_indent="  ", break_long_words=False,
                                      break_on_hyphens=False) + "\n")
        table.write(TAIL)
    print(f"{os.path.relpath(TABLE)}: {len(rows)} rows, {sum(map(len, rows.values()))} elements")


if __name__ == "__main__":
    sys.exit(main())
