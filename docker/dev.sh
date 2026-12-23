#!/usr/bin/env bash
# dev.sh – runs a command on this checkout inside a development image, as your own user.
# Usage: docker/dev.sh [ubuntu|deepstream] [command ...]
#   No command: configure, build and run every test in build-docker-<variant>/ (git ignores it).
#   deepstream: with your GPUs; what TensorRT compiles for the tests is kept in the build folder.
set -euo pipefail
DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

VARIANT="${1:-ubuntu}"
case "$VARIANT" in
    ubuntu)     IMAGE=gstpipestudio-dev; GPU=() ;;
    deepstream) IMAGE=gstpipestudio-dev-deepstream; GPU=(--gpus all) ;;
    *) echo 'Usage: docker/dev.sh [ubuntu|deepstream] [command ...]' >&2; exit 2 ;;
esac
shift || true
docker image inspect "$IMAGE" >/dev/null 2>&1 || "$DIR/docker/build.sh" "$VARIANT"

BUILD="build-docker-$VARIANT"
DEFAULT="cmake -S . -B $BUILD -G Ninja -DGPS_REQUIRE_QT=ON && cmake --build $BUILD -j4 && ctest --test-dir $BUILD -j4 --output-on-failure"
TTY=(); [[ -t 0 ]] && TTY=(-it)

docker run --rm "${TTY[@]}" "${GPU[@]}" --user "$(id -u):$(id -g)" \
    --env HOME=/tmp/home --env QT_QPA_PLATFORM=offscreen --env GPS_DS_CACHE="/workspace/$BUILD/ds-cache" \
    --volume "$DIR:/workspace" --workdir /workspace --entrypoint bash "$IMAGE" \
    -c 'mkdir -p "$HOME/.local/share" && eval "$1"' _ "${*:-$DEFAULT}"
