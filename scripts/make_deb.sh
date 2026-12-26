#!/usr/bin/env bash
# make_deb.sh – makes <build>/GstPipeStudio-<ubuntu>-<arch>.deb for the Ubuntu it runs on, and tries every program in it.
#
#   scripts/make_deb.sh
#
# Run it where Qt 6 is (docker/dev.sh, CI). GPS_BUILD: its build folder (build-deb). GPS_DEB_VERSION: the package's
# version (that of CMakeLists.txt), for example 1.1.0~rc1. GPS_JOBS: how many compilers at once (4).
# tests/package/package_test.sh then installs the package on a clean Ubuntu and uses it.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
BUILD=${GPS_BUILD:-build-deb}
STAGE="$PWD/$BUILD/stage"
PROJECT_VERSION="$(sed -n 's/^project(GstPipeStudio VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)"
VERSION="${GPS_DEB_VERSION:-$PROJECT_VERSION}"
NAME="GstPipeStudio-$(. /etc/os-release && echo "$VERSION_ID")-$(uname -m).deb"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

cmake -S . -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release -DGPS_REQUIRE_QT=ON -DCMAKE_INSTALL_PREFIX=/usr \
    -DGPS_RUNTIME_INSTALL_DIR=lib/gstpipestudio/runtime \
    -DGPS_ELEM_INSTALL_DIR=lib/gstpipestudio/sdk >/dev/null  # the element SDK beside bin: os::places
cmake --build "$BUILD" -j"${GPS_JOBS:-4}" --target gps_studio
rm -rf "$STAGE" "$BUILD/$NAME" "$BUILD/$NAME.sha256"
DESTDIR="$STAGE" cmake --install "$BUILD" --component studio --strip >/dev/null
DESTDIR="$STAGE" cmake --install "$BUILD" --component Unspecified >/dev/null  # both SDKs
PRIVATE="$STAGE/usr/lib/gstpipestudio"
strip --strip-unneeded "$PRIVATE"/lib/*.so.*.* "$PRIVATE"/plugins/*/*.so

# The system libraries it needs, as packages. Qt's libraries are carried and belong to no package: --ignore-missing-info.
mkdir "$WORK/debian" && touch "$WORK/debian/control"
mapfile -t FILES < <(find "$STAGE/usr/lib" -type f \( -name '*.so*' -o -perm -u+x \) ! -name qt.conf)
LIBS="$(cd "$WORK" && dpkg-shlibdeps -O --ignore-missing-info -l"$PRIVATE/lib" "${FILES[@]}" 2>/dev/null |
        sed 's/^shlibs:Depends=//')"
[ -n "$LIBS" ] || { echo "make_deb.sh: dpkg-shlibdeps named no library" >&2; exit 1; }
# Qt built without this one's headers opens it by itself: the desktop's file dialog comes over it.
[[ "$LIBS" == *libdbus-1-3* ]] || LIBS="libdbus-1-3, $LIBS"

mkdir -p "$STAGE/DEBIAN"
cat > "$STAGE/DEBIAN/control" <<CONTROL
Package: gstpipestudio
Version: $VERSION
Architecture: $(dpkg --print-architecture)
Maintainer: mevlt01001 <https://github.com/mevlt01001>
Installed-Size: $(du -sk --exclude=DEBIAN "$STAGE" | cut -f1)
Section: video
Priority: optional
Homepage: https://mevlt01001.github.io/GstPipeStudio/
Depends: gstreamer1.0-plugins-base (>= 1.20), $LIBS
Recommends: gstreamer1.0-plugins-good, gstreamer1.0-plugins-bad, gstreamer1.0-plugins-ugly, gstreamer1.0-libav, gstreamer1.0-x, gstreamer1.0-gl, gstreamer1.0-alsa, gstreamer1.0-tools, build-essential, cmake, pkg-config, libgstreamer1.0-dev, libgstreamer-plugins-base1.0-dev
Suggests: xdg-desktop-portal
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
(cd "$STAGE" && find usr -type f -print0 | sort -z | xargs -0 md5sum) > "$STAGE/DEBIAN/md5sums"
dpkg-deb --root-owner-group -Zxz --build "$STAGE" "$WORK/$NAME" >/dev/null

# What is handed on is what was tried: the package taken apart, every file whole, every library found, every program started.
dpkg-deb --raw-extract "$WORK/$NAME" "$WORK/tried"
(cd "$WORK/tried" && md5sum --quiet --check DEBIAN/md5sums)
TRIED="$WORK/tried/usr/lib/gstpipestudio"
while read -r file; do
    if ldd "$file" 2>&1 | grep "not found"; then echo "make_deb.sh: ${file#"$WORK/tried"} lacks these libraries" >&2; exit 1; fi
    if ldd "$file" | grep libQt6 | grep -vq "$TRIED/"; then echo "make_deb.sh: ${file#"$WORK/tried"} takes Qt from this computer" >&2; exit 1; fi
done < <(find "$TRIED/bin" "$TRIED/plugins" -type f ! -name qt.conf; find "$WORK/tried/usr/lib" -name 'libgstgpsconf.so')
for program in "$TRIED"/bin/g*; do
    said="$("$program" --version)" || true
    case "$said" in
        "${program##*/} $PROJECT_VERSION (GStreamer "*) ;;
        *) echo "make_deb.sh: ${program##*/} --version said '$said'" >&2; exit 1 ;;
    esac
done
for command in "$WORK"/tried/usr/bin/*; do
    [ -x "$command" ] || { echo "make_deb.sh: ${command##*/} leads nowhere" >&2; exit 1; }
done

mv "$WORK/$NAME" "$BUILD/$NAME"
(cd "$BUILD" && sha256sum "$NAME" > "$NAME.sha256")
dpkg-deb --info "$BUILD/$NAME"
echo "made $BUILD/$NAME ($(du -h "$BUILD/$NAME" | cut -f1)): $(ls "$TRIED/bin" | grep -c '^g') programs tried"
