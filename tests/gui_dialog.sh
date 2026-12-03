#!/usr/bin/env bash
# Opens the native file dialogs to make sure they work under Wine.
set -u
export DISPLAY=:99 XDG_RUNTIME_DIR=/tmp WINEDEBUG=-all WINEPREFIX=/root/.wine
cd /work || exit 1
wineserver -k >/dev/null 2>&1
pkill -x Xvfb >/dev/null 2>&1
sleep 1
Xvfb :99 -screen 0 1400x900x24 >/tmp/xvfb.log 2>&1 &
sleep 2
wine dist/dxf2gds.exe "Z:\\work\\tests\\sample.dxf" >/tmp/wine3.log 2>&1 &
WID=""
for i in $(seq 1 40); do
  WID=$(xdotool search --name "GDS II" 2>/dev/null | head -1)
  [ -n "$WID" ] && break
  sleep 1
done
echo "wid=$WID after ${i}s"
sleep 5
xdotool mousemove --window "$WID" 185 191 click 1
sleep 3
DID=$(xdotool search --name "选择 DXF" 2>/dev/null | head -1)
echo "open dialog window=$DID"
[ -n "$DID" ] && import -window "$DID" tests/out/dlg_open.png && echo "open dialog shot"
xdotool key --clearmodifiers Escape
sleep 1.5
xdotool mousemove --window "$WID" 241 718 click 1
sleep 3
SID=$(xdotool search --name "导出 GDSII" 2>/dev/null | head -1)
echo "save dialog window=$SID"
[ -n "$SID" ] && import -window "$SID" tests/out/dlg_save.png && echo "save dialog shot"
xdotool key --clearmodifiers Escape
sleep 1
import -window "$WID" tests/out/dlg_after.png && echo "after shot"
