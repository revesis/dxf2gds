#!/usr/bin/env bash
# Loads the large stress drawing in the GUI and captures screenshots.
set -u
export DISPLAY=:99 XDG_RUNTIME_DIR=/tmp WINEDEBUG=-all WINEPREFIX=/root/.wine
cd /work || exit 1
wineserver -k >/dev/null 2>&1
pkill -x Xvfb >/dev/null 2>&1
sleep 1
Xvfb :99 -screen 0 1400x900x24 >/tmp/xvfb.log 2>&1 &
sleep 2
wine dist/dxf2gds.exe "Z:\\work\\tests\\out\\stress.dxf" >/tmp/wine2.log 2>&1 &
WID=""
for i in $(seq 1 40); do
  WID=$(xdotool search --name "GDS II" 2>/dev/null | head -1)
  [ -n "$WID" ] && break
  sleep 1
done
echo "wid=$WID after ${i}s"
sleep 6
[ -z "$WID" ] && { echo "no window"; cat /tmp/wine2.log; exit 1; }
import -window "$WID" tests/out/stress1.png && echo shot1
xdotool mousemove --window "$WID" 800 400 click 4 click 4
sleep 1.5
import -window "$WID" tests/out/stress2.png && echo shot2
xdotool mousemove --window "$WID" 800 400 mousedown 1 mousemove 640 300 mouseup 1
sleep 1
import -window "$WID" tests/out/stress3.png && echo shot3
