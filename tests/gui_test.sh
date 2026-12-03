#!/usr/bin/env bash
# GUI smoke test: launches the built exe under Wine/Xvfb and drives it with
# xdotool, capturing a screenshot after each step. Run inside the build image:
#   podman exec dxf2gds-build bash /work/tests/gui_test.sh
set -u
export DISPLAY=:99
export XDG_RUNTIME_DIR=/tmp
export WINEDEBUG=-all
export WINEPREFIX=/root/.wine
cd /work || exit 1
OUT=tests/out
mkdir -p "$OUT"

pkill -f dxf2gds.exe >/dev/null 2>&1
pkill Xvfb >/dev/null 2>&1
sleep 1
Xvfb :99 -screen 0 1400x900x24 >/tmp/xvfb.log 2>&1 &
sleep 2

rm -f tests/sample.gds
wine dist/dxf2gds.exe "Z:\\work\\tests\\sample.dxf" >/tmp/wine.log 2>&1 &
sleep 10

WID=$(xdotool search --name "GDS II" | head -1)
if [ -z "${WID:-}" ]; then echo "FAIL: window not found"; cat /tmp/wine.log; exit 1; fi
echo "window=$WID"
xdotool getwindowgeometry "$WID"

shot() { import -window "$WID" "$OUT/$1.png" 2>/dev/null && echo "  shot $1"; }
click() { xdotool mousemove --window "$WID" "$1" "$2" click 1; sleep "${3:-0.6}"; }
wheel() { xdotool mousemove --window "$WID" "$1" "$2" click 4; sleep 0.3; }

shot 01_loaded

# 1. select the M2 row in the layer list
click 100 495
shot 02_layer_selected

# 2. bump its GDS layer number with the plus stepper
click 337 616
shot 03_layer_bumped

# 3. toggle text output off
click 335 383
shot 04_text_off

# 4. fit view
click 1185 84
shot 05_fit

# 5. zoom in twice over the canvas
wheel 800 400
wheel 800 400
shot 06_zoom

# 6. convert + export
click 185 682 1.5
shot 07_converted

# 7. drag-pan the canvas
xdotool mousemove --window "$WID" 800 400 mousedown 1
xdotool mousemove --window "$WID" 700 330
xdotool mouseup 1
sleep 0.5
shot 08_panned

ls -l tests/sample.gds 2>/dev/null && echo "GDS written"
tail -3 /tmp/wine.log
