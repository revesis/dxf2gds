#!/usr/bin/env bash
# Cross-builds dist/dxf2gds.exe. Runs inside the podman build image:
#   podman exec dxf2gds-build bash /work/build.sh
set -euo pipefail
cd "$(dirname "$0")"

CXX=${CXX:-x86_64-w64-mingw32-g++}
OUT=dist/dxf2gds.exe
mkdir -p dist build

SRC=(
  src/dxf.cpp
  src/geom.cpp
  src/gds.cpp
  src/plat.cpp
  src/convert.cpp
  src/ui.cpp
  src/main.cpp
)

RC=${RC:-x86_64-w64-mingw32-windres}
$RC -I src src/app.rc -O coff -o build/app_res.o

$CXX -std=c++17 -O2 -municode -mwindows -static -static-libgcc -static-libstdc++ \
  -Wall -Wextra -Wno-unused-parameter -finput-charset=UTF-8 \
  -o "$OUT" "${SRC[@]}" build/app_res.o \
  -lgdi32 -lcomdlg32 -lshell32 -ldwmapi -lcomctl32 -lole32

echo "built: $OUT"
ls -l "$OUT"
