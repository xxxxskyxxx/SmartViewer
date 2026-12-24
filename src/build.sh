#!/bin/sh
set -e
cd "$(dirname "$0")"
x86_64-w64-mingw32-windres res.rc -O coff -o res.o
[ ufbx.o -nt ../third_party/ufbx/ufbx.c ] || x86_64-w64-mingw32-gcc -O2 -c ../third_party/ufbx/ufbx.c -o ufbx.o
x86_64-w64-mingw32-g++ -O2 -std=c++17 -municode -mwindows -DUNICODE -D_UNICODE \
  -Wall -Wno-unknown-pragmas -Wno-missing-field-initializers -Wno-cast-function-type \
  main.cpp image.cpp json.cpp dialog.cpp compress.cpp print.cpp thumb3d.cpp model3d.cpp subtitle.cpp video.cpp vector.cpp lang.cpp update.cpp res.o ufbx.o -o SmartViewer.exe \
  -static -static-libgcc -static-libstdc++ -s \
  -lole32 -loleaut32 -luuid -lwindowscodecs -lshlwapi -lshell32 -lcomdlg32 -lcomctl32 -lgdi32 -luser32 -lmfuuid -ld3d11 -lwinmm -ldwmapi -lwinspool -ladvapi32 -lurlmon -lwinhttp
ls -la SmartViewer.exe
