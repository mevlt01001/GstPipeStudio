#!/usr/bin/env bash
# make_film.sh – films the window at work and takes its pictures, on a screen
# nobody sees: for the README and the website.
#
# Usage: scripts/make_film.sh shoot <build folder> <folder>    into <folder>,
#            with Xvfb, openbox, xdotool, ImageMagick
#        scripts/make_film.sh cut <folder>            out of it, into docs/media,
#            with ffmpeg
#
# Where it clicks is counted in pixels of a 1280x800 window. When the window
# has changed, look at the film before you commit it.
# SPDX-License-Identifier: MIT
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
size=1440x900    # of the screen and the pictures
filmed=1280x800
rate=15        # pictures a second
display=:97
line="gst-launch-1.0 videotestsrc horizontal-speed=4 ! video/x-raw,format=I420,width=1280,height=720 ! videoscale ! video/x-raw,width=384,height=216 ! autovideosink"

shoot() {
  mkdir -p "$2/film"
  shots=$(cd "$2" && pwd)
  bin=$(cd "$1" && pwd)/bin
  work=$(mktemp -d)
  export DISPLAY=$display QT_QPA_PLATFORM=xcb LIBGL_ALWAYS_SOFTWARE=1
  export GPS_USER_DIR=$work/user PATH=$bin:$PATH
  trap end EXIT
  Xvfb "$display" -screen 0 "${size}x24" +extension GLX >"$work/x.log" 2>&1 &
  started+=($!)
  sleep 1
  desktop
  HOME=$work openbox --config-file "$work/rc.xml" >"$work/openbox.log" 2>&1 &
  started+=($!)
  film
  pictures light
  pictures dark
}

started=()
end() {
  for pid in "${started[@]}"; do kill "$pid" 2>/dev/null || true; done
  wait 2>/dev/null || true
  rm -rf "$work"
}
# Plain frames round the windows, and the sink's where nothing is behind it.
desktop() {
  mkdir -p "$work/.themes/Plain/openbox-3"
  cat >"$work/.themes/Plain/openbox-3/themerc" <<'END'
border.width: 1
border.color: #c4c9d1
padding.width: 6
padding.height: 5
window.handle.width: 0
window.client.padding.width: 0
window.label.text.justify: center
*.title.bg: flat solid
*.title.bg.color: #eceef2
*.label.bg: parentrelative
*.button.*.bg: parentrelative
window.*.label.text.color: #181a1f
window.*.button.*.image.color: #575c66
window.*.title.separator.color: #dee1e6
END
  cat >"$work/rc.xml" <<'END'
<openbox_config xmlns="http://openbox.org/3.4/rc">
  <theme><name>Plain</name><titleLayout>LC</titleLayout></theme>
  <applications>
    <application title="GstPipeStudio">
      <position force="yes"><x>868</x><y>232</y></position>
    </application>
  </applications>
</openbox_config>
END
}

window() {  # <light|dark> <width>x<height> [<file> …]
  local theme=$1 wide=$2
  shift 2
  rm -rf "$GPS_USER_DIR"  # nothing left over from the last one
  mkdir -p "$GPS_USER_DIR/config"
  printf '[General]\ntheme=%s\n' "$theme" >"$GPS_USER_DIR/config/settings.ini"
  gstpipestudio "$@" >"$work/window.log" 2>&1 &
  app=$!
  started+=("$app")
  local id=
  for _ in $(seq 100); do
    id=$(xdotool search --onlyvisible --name GstPipeStudio 2>/dev/null | tail -1) || true
    [ -n "$id" ] && break
    sleep 0.1
  done
  xdotool windowmove "$id" 0 0 windowsize "$id" "${wide%x*}" "${wide#*x}"
  sleep 2
}
close() {
  kill "$app"
  wait "$app" 2>/dev/null || true
}
glide() {  # <x> <y>: the mouse goes there as a hand does
  local x y steps=14 i
  eval "$(xdotool getmouselocation --shell | grep -E '^[XY]=')"
  for i in $(seq "$steps"); do
    x=$((X + ($1 - X) * i / steps)) y=$((Y + ($2 - Y) * i / steps))
    xdotool mousemove "$x" "$y"
    sleep 0.02
  done
}
click() { glide "$1" "$2"; sleep 0.25; xdotool click 1; }
shot() { import -window root "$shots/$1.png"; }

# A command that GStreamer refuses is pasted, mended with one click and played.
film() {
  window light "$filmed"
  xdotool mousemove 640 640
  gst-launch-1.0 -q ximagesrc display-name="$display" use-damage=false \
    endx=$((${filmed%x*} - 1)) endy=$((${filmed#*x} - 1)) \
    ! "video/x-raw,framerate=$rate/1" ! videoconvert ! pngenc compression-level=1 \
    ! multifilesink location="$shots/film/%04d.png" >"$work/camera.log" 2>&1 &
  local camera=$!
  started+=("$camera")
  sleep 1.5
  xdotool key ctrl+shift+i
  sleep 0.7
  xdotool type --delay 9 -- "$line"
  sleep 0.8
  xdotool key ctrl+Return
  sleep 3.4         # the refused link, in red
  click 1108 566    # what mends it
  sleep 2.4
  click 1097 24     # Run
  sleep 6
  click 1097 24     # Stop
  sleep 1.2
  kill -INT "$camera"
  wait "$camera" || true
  close
}

# The slow element of an example, found while it plays.
pictures() {  # <light|dark>
  window "$1" "$size" "$root/examples/find-the-slow-one.conf"
  xdotool key F5  # it is new here: nothing starts before Check
  sleep 2
  xdotool key ctrl+Return
  sleep 8
  xdotool mousemove 760 560
  shot "window-$1"
  close
}

cut() {
  local media=$root/docs/media
  ffmpeg -loglevel error -y -framerate "$rate" -i "$1/film/%04d.png" \
    -c:v libx264 -preset veryslow -crf 24 -pix_fmt yuv420p \
    -movflags +faststart "$media/film.mp4"
  ffmpeg -loglevel error -y -framerate "$rate" -i "$1/film/%04d.png" \
    -vf "fps=8,scale=960:-1:flags=lanczos" -c:v libwebp_anim -loop 0 \
    -quality 72 -compression_level 6 "$media/film.webp"
  # What stands there until it plays: the refused link.
  ffmpeg -loglevel error -y -i "$1/film/0100.png" -c:v libwebp -lossless 1 \
    "$media/film-still.webp"
  local theme
  for theme in light dark; do
    ffmpeg -loglevel error -y -i "$1/window-$theme.png" -c:v libwebp \
      -lossless 1 -compression_level 6 "$media/window-$theme.webp"
  done
  # For the software centres, which want this kind.
  ffmpeg -loglevel error -y -i "$1/window-light.png" -pred mixed \
    "$media/window.png"
  ls -l "$media"
}

case "${1:-}" in
  shoot) shoot "$2" "$3" ;;
  cut) cut "$2" ;;
  *) sed -n '3,13s/^# \{0,1\}//p' "$0"; exit 2 ;;
esac
