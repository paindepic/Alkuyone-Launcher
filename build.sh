#!/usr/bin/env bash
# Build Alkuone.nro with devkitPro (CMake + Ninja + Aurore).
# devkitPro's toolchain does not like spaces in paths, so the project is copied
# to a temporary folder without spaces, built there, and the NRO is copied back.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
MSYS_BASH="/c/devkitPro/msys2/usr/bin/bash"

if [ ! -x "$MSYS_BASH" ]; then
    echo "devkitPro introuvable (C:/devkitPro). Installe devkitPro (Switch dev) d'abord."
    exit 1
fi

BASE="${LOCALAPPDATA:-$HOME}"
if [ ! -d "$BASE/Temp" ]; then
    BASE="${TEMP:-$HOME}"
fi
TMP="$BASE/Temp/alkuone-build"
TMP="${TMP//\\//}"
case "$TMP" in
    *" "*)
        TMP="/tmp/alkuone-build-ws"
        echo "Chemin temporaire avec espace: bascule vers $TMP"
        ;;
esac

rm -rf "$TMP"
mkdir -p "$TMP"
cp -r "$ROOT/CMakeLists.txt" "$ROOT/source" "$ROOT/resources" "$ROOT/romfs" "$ROOT/third_party" "$TMP/"
if [ -f "$ROOT/icon.jpg" ]; then
    cp "$ROOT/icon.jpg" "$TMP/"
fi

LOG="$TMP/build.log"
set +e
"$MSYS_BASH" -lc "export DEVKITPRO=/opt/devkitpro; P=\$(cygpath -u '$TMP'); cd \"\$P\" && cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DAURORE_PLATFORM=SWITCH -DAURORE_GRAPHICS=DEKO3D -DAURORE_WINDOW=GLFW > configure.log 2>&1 && cmake --build build --target Alkuone.nro -j 8" > "$LOG" 2>&1
RC=$?
set -e

if [ $RC -ne 0 ] || [ ! -f "$TMP/build/Alkuone.nro" ]; then
    echo "--- configure.log (tail) ---"
    tail -25 "$TMP/configure.log" 2>/dev/null || true
    echo "--- errors ---"
    grep -nE "error:|FAILED:|Error [0-9]|undefined reference|No such file|fatal error" "$LOG" | head -25 || true
    echo "Build echoue. Log: $LOG"
    exit 1
fi

cp "$TMP/build/Alkuone.nro" "$ROOT/Alkuone.nro"
echo "OK: $ROOT/Alkuone.nro"
