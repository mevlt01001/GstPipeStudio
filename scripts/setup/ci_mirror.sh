#!/usr/bin/env bash
# ci_mirror.sh – lets apt on GitHub's machines ask Ubuntu's own server. Their list of mirrors
# begins with one that is down now and then, and apt then waits for hours.

set -euo pipefail

{ grep -rl 'mirror+file' /etc/apt || true; } | sudo xargs -r sed -i \
    's|mirror+file:/etc/apt/apt-mirrors.txt|http://archive.ubuntu.com/ubuntu/|'
