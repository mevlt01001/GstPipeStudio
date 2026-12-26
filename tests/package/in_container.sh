#!/usr/bin/env bash
# in_container.sh – what package_test.sh does on the clean Ubuntu.
set -uo pipefail
export DEBIAN_FRONTEND=noninteractive LANG=C.UTF-8
FAILED=0
PROGRAMS="gps-check gps-doctor gps-edit gps-element gps-import gps-inspect gps-mcp gps-monitor gps-project gps-run gps-ship gstpipestudio"

step() { echo "-- $*"; }
bad() { echo "FAIL $*"; FAILED=1; }
# has <what it is> <text> <part> …: every part is in the text
has() {
    local what=$1 text=$2; shift 2
    for part; do [[ "$text" == *"$part"* ]] || bad "$what: no '$part' in: ${text:0:900}"; done
}
apt() { apt-get "$@" >/tmp/apt.log 2>&1 || { bad "apt-get $*"; tail -5 /tmp/apt.log; }; }
# as_user <command>: as a person, in a folder of their own
as_user() { su tester -c "cd ~ && $1"; }

step "it installs, with only what it cannot do without"
apt update
apt install -y --no-install-recommends /given/gstpipestudio.deb
useradd -m tester
touch /installed  # what is newer was written by using it
outside="$(dpkg -L gstpipestudio | grep -v '^/usr/' | grep -vE '^/(usr|\.)$')"
[ -z "$outside" ] || bad "files outside /usr: $outside"
grep -q gtk <(dpkg -s gstpipestudio | grep '^Depends') && bad "it needs GTK"

step "every program says its version and how it is used"
version="$(dpkg-query -W -f '${Version}' gstpipestudio)"
for program in $PROGRAMS; do
    said="$(as_user "$program --version" 2>&1)" || bad "$program --version ended with $?"
    has "$program --version" "$said" "$program ${version%%[~-]*} (GStreamer 1."
    said="$(as_user "$program --help" 2>&1)" || bad "$program --help ended with $?"
    has "$program --help" "$said" "Usage: $program"
done

step "it says what is missing, and that is enough to get it"
said="$(as_user "gps-doctor check")" || bad "not ready: $said"
has "gps-doctor" "$said" '"ready":true' x264enc gstreamer1.0-plugins-ugly build-essential
command="$(sed 's/.*"install":"\([^"]*\)".*/\1/' <<< "$said")"
has "the command" "$command" "sudo apt install "
said="$(as_user "gps-inspect element x264enc")"
has "gps-inspect" "$said" "sudo apt install gstreamer1.0-plugins-ugly"
apt install -y ${command#sudo apt install }
said="$(as_user "gps-doctor check")"
has "gps-doctor afterwards" "$said" '"missing":[]' '"install":""'

step "a pipeline is imported, checked, played and measured"
said="$(as_user "gps-import --output p.conf 'videotestsrc num-buffers=30 ! videoconvert ! x264enc ! fakesink'")"
has "gps-import" "$said" '"status":"ok"'
said="$(as_user "gps-check p.conf" 2>/dev/null)"
has "gps-check" "$said" '"status":"ok"' '"complete":true'
said="$(as_user "gps-run p.conf" 2>/dev/null)"
has "gps-run" "$said" '"status":"eos"'
said="$(as_user "gps-monitor p.conf" 2>/dev/null)"
has "gps-monitor" "$said" '"type":"sample"' '"status":"eos"'
for example in /usr/share/gstpipestudio/examples/*.conf /usr/share/gstpipestudio/examples/monitoring/*.conf; do
    has "$example" "$(as_user "gps-edit show $example" 2>/dev/null)" '"elements"'
done
has "the examples' folder" "$(ls /usr/share/gstpipestudio/examples)" network-camera.conf webcam.conf monitoring

step "a .conf is an element for GStreamer's own programs"
apt install -y --no-install-recommends gstreamer1.0-tools
as_user "mkdir -p elements && gps-import --output elements/testpicture.conf 'videotestsrc num-buffers=3 ! videoconvert'" >/dev/null 2>&1
has "gst-inspect-1.0" "$(as_user "GPS_PIPELINE_PATH=~/elements gst-inspect-1.0 testpicture" 2>&1)" "testpicture" "SRC"
as_user "GPS_PIPELINE_PATH=~/elements gst-launch-1.0 -q testpicture ! fakesink" || bad "gst-launch-1.0 does not play it"

step "an element of one's own is made from a script, built, installed and tried"
as_user "cat > redder.json" <<'JSON'
{"id": "redder", "longName": "Redder at the top", "archetype": "VideoFilter",
 "ports": [{"name": "sink", "capsPreset": "VideoRaw", "capsDetail": "RGBA"},
           {"name": "src", "direction": "Src", "capsPreset": "VideoRaw", "capsDetail": "RGBA"}],
 "properties": [{"name": "rows", "type": "Int", "default": "40", "min": "0", "max": "4000"}]}
JSON
as_user "cat > redder.gps" <<'SCRIPT'
on frame(f):
    for p in f.pixels():
        if p.y < rows:
            p.r = 255
SCRIPT
has "new" "$(as_user "gps-element new redder.json" 2>&1)" '"status":"ok"'
has "set-script" "$(as_user "gps-element set-script redder redder.gps" 2>&1)" '"status":"ok"'
has "build" "$(as_user "gps-element build redder" 2>/tmp/build.log)" '"status":"ok"'
has "install" "$(as_user "gps-element install redder" 2>&1)" '"status":"ok"' redder
has "try" "$(as_user "gps-element try redder" 2>/dev/null)" '"status":"ok"' '"framesOut":40'

step "a pipeline becomes a library, which plays in GStreamer"
as_user "gps-import --output own.conf 'videotestsrc num-buffers=5 ! redder ! fakesink'" >/dev/null 2>&1
has "gps-ship" "$(as_user "gps-ship own.conf testpipe shipped" 2>/tmp/ship.log)" '"status":"ok"' libtestpipe
as_user "GST_PLUGIN_PATH=~/shipped gst-inspect-1.0 testpipe >/dev/null" || bad "the library is no element"

step "the installed C++ SDK loads an export without using its bundled sources"
as_user "mkdir consumer && cat > consumer/CMakeLists.txt" <<'CMAKE'
cmake_minimum_required(VERSION 3.16)
project(consumer LANGUAGES CXX)
find_package(GpsRuntimeSdk CONFIG REQUIRED)
if(NOT GpsRuntimeSdk_VERSION)
    message(FATAL_ERROR "Missing SDK version")
endif()
add_executable(host ../shipped/example_host.cpp)
target_link_libraries(host PRIVATE GpsRuntimeSdk::Runtime)
CMAKE
as_user "cmake -S consumer -B consumer/build -DGpsRuntimeSdk_DIR=/usr/lib/gstpipestudio/runtime/cmake &&
    cmake --build consumer/build -j4 && consumer/build/host ./shipped/libtestpipe.so" || bad "installed runtime SDK"

step "the window opens, by a double click too"
apt install -y --no-install-recommends xvfb xauth xdotool x11-utils dbus-x11 desktop-file-utils appstream shared-mime-info xdg-utils libglib2.0-bin
as_user "cp /usr/share/gstpipestudio/examples/network-camera.conf . && printf '[other]\nkey=1\n' > other.conf"
has "the type of a pipeline" "$(as_user "xdg-mime query filetype network-camera.conf; gio info -a standard::content-type p.conf" 2>&1)" \
    "application/x-gstpipestudio-pipeline" "content-type: application/x-gstpipestudio-pipeline"
has "the type of another .conf" "$(as_user "gio info -a standard::content-type other.conf" 2>&1)" "text/plain"
has "what opens it" "$(as_user "xdg-mime query default application/x-gstpipestudio-pipeline")" gstpipestudio.desktop
desktop-file-validate /usr/share/applications/gstpipestudio.desktop || bad "the .desktop file"
appstreamcli validate --no-net /usr/share/metainfo/io.github.mevlt01001.GstPipeStudio.metainfo.xml > /tmp/appstream.log 2>&1 ||
    { bad "the AppStream file"; cat /tmp/appstream.log; }
as_user "cat > window.sh" <<'WINDOW'
gstpipestudio "$1" > window.log 2>&1 &
app=$!
window="$(timeout 30 xdotool search --sync --onlyvisible --name "$2")"
[ -n "$window" ] && xprop -id "${window%%$'\n'*}" WM_CLASS
sleep 1
kill -0 $app && echo "it goes on"
kill $app
WINDOW
for given in network-camera.conf --example; do
    said="$(as_user "xvfb-run -a -s '-screen 0 1280x800x24' dbus-run-session bash window.sh $given GstPipeStudio" 2>&1)"
    has "the window with $given" "$said" '"gstpipestudio", "gstpipestudio"' "it goes on"
    [ -s /home/tester/window.log ] && { echo "it said:"; head -5 /home/tester/window.log; }
done

step "it goes without a trace"
find / -xdev -newer /installed -type f \( -path '/usr/*gstpipestudio*' -o -path '/etc/*gstpipestudio*' -o -path '/var/*gstpipestudio*' \) \
    -not -path '/var/lib/dpkg/*' -not -path '/usr/share/mime/*' 2>/dev/null | sed 's/^/written while it was used: /' > /tmp/written
[ -s /tmp/written ] && { bad "it writes into the system"; cat /tmp/written; }
[ -z "$(dpkg -V gstpipestudio)" ] || bad "its own files were changed: $(dpkg -V gstpipestudio)"
apt purge -y gstpipestudio
left="$(find / -xdev \( -iname '*gstpipestudio*' -o -name 'gps-*' -o -name '*gstgpsconf*' \) -not -path '/home/*' -not -path '/given/*' -not -path '/proc/*' \
    -not -path '/var/log/*' -not -path '/tmp/*' 2>/dev/null)"
[ -z "$left" ] || bad "left behind: $left"

[ $FAILED = 0 ] && echo "package_test: passed" || echo "package_test: FAILED"
exit $FAILED
