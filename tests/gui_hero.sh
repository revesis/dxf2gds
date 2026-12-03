#!/usr/bin/env bash
# Produces the documentation screenshots (empty state + converted state).
set -u
export DISPLAY=:99 XDG_RUNTIME_DIR=/tmp WINEDEBUG=-all WINEPREFIX=/root/.wine
cd /work || exit 1
mkdir -p docs
wineserver -k >/dev/null 2>&1
pkill -x Xvfb >/dev/null 2>&1
sleep 1
Xvfb :99 -screen 0 1400x900x24 >/tmp/xvfb.log 2>&1 &
sleep 2

waitwin() {
  for i in $(seq 1 40); do
    W=$(xdotool search --name "GDS II" 2>/dev/null | head -1)
    [ -n "$W" ] && { echo "$W"; return; }
    sleep 1
  done
}

wine dist/dxf2gds.exe >/tmp/wine4.log 2>&1 &
WID=$(waitwin)
echo "empty wid=$WID"
sleep 4
import -window "$WID" docs/screenshot-empty.png && echo "empty shot"
wineserver -k >/dev/null 2>&1
sleep 2

wine dist/dxf2gds.exe "Z:\\work\\tests\\sample.dxf" >/tmp/wine5.log 2>&1 &
WID=$(waitwin)
echo "hero wid=$WID"
sleep 6
xdotool mousemove --window "$WID" 185 682 click 1
sleep 2
import -window "$WID" docs/screenshot-main.png && echo "main shot"
