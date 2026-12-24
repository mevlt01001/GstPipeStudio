#!/usr/bin/env bash
# run.sh – starts GstPipeStudio from an image on your desktop, without installing it on this computer.
set -euo pipefail
DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
stop() { printf '%s\n' "$@" >&2; exit 1; }

if [[ "${1:-}" == --help ]]; then
    cat <<'HELP'
Usage: docker/run.sh [deepstream] [gps-<program>] [arguments]

Starts the window, or a program of the command line. The image is made the first
time, from the package in build-deb/ (docs/development/README.md: Make a package).

deepstream   On NVIDIA's DeepStream image, with your graphics card. The first time
             it is downloaded: about 15 GB. NVIDIA's licence comes with it. Another
             version: DEEPSTREAM_IMAGE=nvcr.io/nvidia/deepstream:<tag>

The folder you are in is /work there, and what is saved in it is yours. Settings
and elements of your own are kept in ~/.local/share/gstpipestudio-docker.

Examples
  docker/run.sh
  docker/run.sh deepstream my.conf
  docker/run.sh deepstream gps-inspect element nvinfer
HELP
    exit 0
fi

VARIANT=ubuntu; BASE=ubuntu:22.04; GPU=()
if [[ "${1:-}" == deepstream ]]; then
    shift
    VARIANT=deepstream; BASE="${DEEPSTREAM_IMAGE:-nvcr.io/nvidia/deepstream:6.4-gc-triton-devel}"; GPU=(--gpus all)
fi
PROGRAM=gstpipestudio
if [[ "${1:-}" == gps-* ]]; then PROGRAM="$1"; shift; fi

command -v docker >/dev/null || stop 'Install Docker first: https://docs.docker.com/engine/install/ubuntu/'
docker info >/dev/null 2>&1 || stop 'Docker is not running, or this user may not use it: https://docs.docker.com/engine/install/linux-postinstall/'

# The image: made again when the package changed, which takes a moment when it did not.
IMAGE="gstpipestudio-$VARIANT"
compgen -G "$DIR/build-deb/*.deb" >/dev/null ||
    stop 'There is no package in build-deb/. Make one with scripts/make_deb.sh, or put the one of the release there.'
QUIET=(--quiet)
if ! docker image inspect "$IMAGE" >/dev/null 2>&1; then
    echo "Making the image $IMAGE. This is needed once and takes some minutes." >&2; QUIET=()
fi
docker build "${QUIET[@]}" --build-arg BASE="$BASE" --tag "$IMAGE" --file "$DIR/docker/Dockerfile.runtime" "$DIR" >&2

if [[ "$VARIANT" == deepstream ]] && ! docker run --rm "${GPU[@]}" --entrypoint true "$IMAGE" 2>/dev/null; then
    stop 'Docker cannot use the graphics card. Install the NVIDIA Container Toolkit:' \
         'https://docs.nvidia.com/datacenter/cloud-native/container-toolkit/latest/install-guide.html'
fi

STATE_DIR="$(mktemp -d)"
CID_FILE="$STATE_DIR/container.cid"
cleanup() {
    if [[ -s "$CID_FILE" ]]; then docker rm -f "$(cat "$CID_FILE")" >/dev/null 2>&1 || true; fi
    rm -rf "$STATE_DIR"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

# The window gets one X11 cookie, not the whole screen's (no xhost +).
SCREEN=()
if [[ "$PROGRAM" == gstpipestudio ]]; then
    [[ -n "${DISPLAY:-}" && -d /tmp/.X11-unix ]] || stop 'There is no screen (X11 or XWayland) here. Run this from a terminal on your desktop.'
    command -v xauth >/dev/null || stop 'Install xauth first: sudo apt install xauth'
    COOKIE="$(xauth nlist "$DISPLAY" 2>/dev/null)"
    [[ -n "$COOKIE" ]] || stop 'Your screen has no X11 cookie to pass on. Run this from a terminal on your desktop.'
    COOKIE_FILE="$STATE_DIR/xauth"
    (umask 077; : > "$COOKIE_FILE")
    printf '%s\n' "$COOKIE" | sed 's/^..../ffff/' | xauth -f "$COOKIE_FILE" nmerge -
    SCREEN=(--env DISPLAY --env QT_QPA_PLATFORM=xcb --env XAUTHORITY=/tmp/gstpipestudio.xauth
            --mount "type=bind,source=$COOKIE_FILE,target=/tmp/gstpipestudio.xauth,readonly"
            --mount type=bind,source=/tmp/.X11-unix,target=/tmp/.X11-unix,readonly)
fi

KEPT="${XDG_DATA_HOME:-$HOME/.local/share}/gstpipestudio-docker/$VARIANT"
mkdir -p "$KEPT"
# A program answers a person in words and another program in JSON: it has to see which one asks.
TERMINAL=(--interactive)
if [[ -t 0 && -t 1 ]]; then TERMINAL+=(--tty); fi
docker run --rm --init --cidfile "$CID_FILE" --user "$(id -u):$(id -g)" "${TERMINAL[@]}" "${GPU[@]}" "${SCREEN[@]}" \
    --env HOME=/home/you --mount "type=bind,source=$KEPT,target=/home/you" \
    --mount "type=bind,source=$PWD,target=/work" --workdir /work --entrypoint "$PROGRAM" "$IMAGE" "$@"
