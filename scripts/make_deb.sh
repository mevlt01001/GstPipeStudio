#!/usr/bin/env bash
# make_deb.sh – makes <build>/GstPipeStudio-v3-<version>-<ubuntu>-<arch>.deb, the studio to try (package gstpipestudio-v3,
# beside v2's). Run it in the repository's root where Qt 6 is (docker/dev.sh deepstream 'v3/scripts/make_deb.sh').
# GPS_BUILD: its build folder (build-deb-v3).
set -euo pipefail
BUILD=${GPS_BUILD:-build-deb-v3}
STAGE="$PWD/$BUILD/stage"
OUT="$PWD/$BUILD"

cmake -S v3 -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release -DGPS_REQUIRE_QT=ON -DCMAKE_INSTALL_PREFIX=/usr \
    -DGPS_ELEM_INSTALL_DIR=lib/gstpipestudio-v3/sdk >/dev/null  # the element SDK beside bin: os::places
cmake --build "$BUILD" -j4 --target gps_studio
rm -rf "$STAGE"
DESTDIR="$STAGE" cmake --install "$BUILD" --component studio >/dev/null
DESTDIR="$STAGE" cmake --install "$BUILD" --component Unspecified >/dev/null  # the element SDK only

# The system libraries it needs, as packages. Qt's libraries are carried and belong to no package: --ignore-missing-info.
PRIVATE="$STAGE/usr/lib/gstpipestudio-v3"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
mkdir "$WORK/debian" && touch "$WORK/debian/control"
mapfile -t FILES < <(find "$PRIVATE" -type f \( -name '*.so*' -o -perm -u+x \) ! -name qt.conf)
LIBS="$(cd "$WORK" && dpkg-shlibdeps -O --ignore-missing-info -l"$PRIVATE/lib" "${FILES[@]}" 2>/dev/null |
        sed 's/^shlibs:Depends=//')"

VERSION="$(sed -n 's/^project(GstPipeStudioV3 VERSION \([0-9.]*\).*/\1/p' v3/CMakeLists.txt)~17a"
ARCH="$(dpkg --print-architecture)"
UBUNTU="$(. /etc/os-release && echo "$VERSION_ID")"
mkdir -p "$STAGE/DEBIAN"
cat > "$STAGE/DEBIAN/control" <<CONTROL
Package: gstpipestudio-v3
Version: $VERSION
Architecture: $ARCH
Maintainer: mevlt01001 <mevlutbasaran01@gmail.com>
Section: video
Priority: optional
Homepage: https://github.com/mevlt01001/GstPipeStudio
Depends: gstreamer1.0-plugins-base (>= 1.20), $LIBS
Recommends: gstreamer1.0-plugins-good, build-essential, cmake, pkg-config, libgstreamer1.0-dev, libgstreamer-plugins-base1.0-dev
Suggests: gstreamer1.0-plugins-bad, gstreamer1.0-plugins-ugly, gstreamer1.0-libav
Description: GstPipeStudio 3 preview: design, validate and run GStreamer pipelines
 The rebuilt studio's window (step 17a): pipelines validated as
 they are edited, run with their log and live metrics, exported as a shared
 library, extended with custom elements; several in tabs, kept on quit. AI
 clients work in the open window. Everything can be done without the window
 too: gps-doc-v3, gps-run-v3, gps-element-v3 and others, each with --help.
 Installs beside gstpipestudio as gstpipestudio-v3.
CONTROL
mkdir -p "$OUT"
NAME="GstPipeStudio-v3-$VERSION-$UBUNTU-$ARCH.deb"
dpkg-deb --root-owner-group -Zxz --build "$STAGE" "$OUT/$NAME" >/dev/null
(cd "$OUT" && sha256sum "$NAME" > "$NAME.sha256")
dpkg-deb --info "$OUT/$NAME"
echo "made $OUT/$NAME"
