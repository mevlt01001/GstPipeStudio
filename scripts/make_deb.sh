#!/usr/bin/env bash
# make_deb.sh – makes <build>/GstPipeStudio-<ubuntu>-<arch>.deb for the Ubuntu it runs on.
#
#   scripts/make_deb.sh
#
# Run it where Qt 6 is (docker/dev.sh, CI). GPS_BUILD: its build folder (build-deb). GPS_DEB_VERSION: the package's
# version (that of CMakeLists.txt), for example 1.1.0~rc1. GPS_JOBS: how many compilers at once (4).
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
BUILD=${GPS_BUILD:-build-deb}
STAGE="$PWD/$BUILD/stage"
VERSION="${GPS_DEB_VERSION:-$(sed -n 's/^project(GstPipeStudio VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)}"

cmake -S . -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release -DGPS_REQUIRE_QT=ON -DCMAKE_INSTALL_PREFIX=/usr \
    -DGPS_ELEM_INSTALL_DIR=lib/gstpipestudio/sdk >/dev/null  # the element SDK beside bin: os::places
cmake --build "$BUILD" -j"${GPS_JOBS:-4}" --target gps_studio
rm -rf "$STAGE"
DESTDIR="$STAGE" cmake --install "$BUILD" --component studio >/dev/null
DESTDIR="$STAGE" cmake --install "$BUILD" --component Unspecified >/dev/null  # the element SDK only

# The system libraries it needs, as packages. Qt's libraries are carried and belong to no package: --ignore-missing-info.
PRIVATE="$STAGE/usr/lib/gstpipestudio"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
mkdir "$WORK/debian" && touch "$WORK/debian/control"
mapfile -t FILES < <(find "$STAGE/usr/lib" -type f \( -name '*.so*' -o -perm -u+x \) ! -name qt.conf)
LIBS="$(cd "$WORK" && dpkg-shlibdeps -O --ignore-missing-info -l"$PRIVATE/lib" "${FILES[@]}" 2>/dev/null |
        sed 's/^shlibs:Depends=//')"

mkdir -p "$STAGE/DEBIAN"
cat > "$STAGE/DEBIAN/control" <<CONTROL
Package: gstpipestudio
Version: $VERSION
Architecture: $(dpkg --print-architecture)
Maintainer: mevlt01001 <https://github.com/mevlt01001>
Section: video
Priority: optional
Homepage: https://github.com/mevlt01001/GstPipeStudio
Depends: gstreamer1.0-plugins-base (>= 1.20), $LIBS
Recommends: gstreamer1.0-plugins-good, gstreamer1.0-plugins-bad, gstreamer1.0-plugins-ugly, gstreamer1.0-libav, gstreamer1.0-x, gstreamer1.0-gl, gstreamer1.0-tools, build-essential, cmake, pkg-config, libgstreamer1.0-dev, libgstreamer-plugins-base1.0-dev
Conflicts: gstpipestudio-v3
Replaces: gstpipestudio-v3
Description: Build, check, measure and ship GStreamer pipelines
 A window for GStreamer and DeepStream pipelines: put elements together, see
 at once what does not fit and why, play the pipeline and see which element is
 slow, then export it as a library for other programs. Elements of one's own
 can be made from blocks, a small script or C++. AI clients can work in the
 open window over MCP. Everything can be done without the window too, with
 gps-check, gps-run, gps-monitor, gps-edit and others, each with --help.
CONTROL
NAME="GstPipeStudio-$(. /etc/os-release && echo "$VERSION_ID")-$(uname -m).deb"
dpkg-deb --root-owner-group -Zxz --build "$STAGE" "$BUILD/$NAME" >/dev/null
(cd "$BUILD" && sha256sum "$NAME" > "$NAME.sha256")
dpkg-deb --info "$BUILD/$NAME"
echo "made $BUILD/$NAME"
