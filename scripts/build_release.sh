#!/bin/sh
# Builds SmartViewer.exe, the installer and the distribution zip (installer + manual only).
# Needs: x86_64-w64-mingw32-g++ (posix threads), makensis 3.x, python3, zip.
#   Ubuntu/Debian: sudo apt install g++-mingw-w64-x86-64-posix mingw-w64-tools nsis python3 zip
set -e
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VER=$(sed -n 's/^#define APP_VERSION  L"\(.*\)"/\1/p' "$ROOT/src/common.h")
echo "== Smart Viewer $VER"

python3 "$ROOT/tools/i18n/gen_lang.py"          # translations (fails if a string has no English)
sh "$ROOT/src/build.sh"                         # SmartViewer.exe

# the installer script takes its files from installer/
cp "$ROOT/src/SmartViewer.exe" "$ROOT/installer/"
cp "$ROOT/third_party/pdfium/bin/pdfium.dll" "$ROOT/installer/"
cp "$ROOT/docs/SmartViewer_사용설명서.pdf" "$ROOT/installer/"
cd "$ROOT/installer" && LANG=C.UTF-8 makensis -V2 SmartViewer.nsi    # LANG: makensis crashes on the Korean file name otherwise

mkdir -p "$ROOT/dist/SmartViewer"
cp "$ROOT/installer/SmartViewer_Setup_$VER.exe" "$ROOT/docs/SmartViewer_사용설명서.pdf" "$ROOT/dist/SmartViewer/"
cd "$ROOT/dist" && rm -f "SmartViewer_$VER.zip" && zip -q -r "SmartViewer_$VER.zip" SmartViewer
echo "== dist/SmartViewer_$VER.zip"
ls -l "$ROOT/dist/SmartViewer"
