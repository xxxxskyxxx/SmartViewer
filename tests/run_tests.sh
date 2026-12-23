#!/bin/sh
# Native tests for the platform-independent parts (Linux / macOS / WSL; g++ and gcc required).
set -e
cd "$(dirname "$0")"
mkdir -p build
g++ -std=c++17 -O2 -Wall test_thumbnails.cpp -o build/test_thumbnails
g++ -std=c++17 -O2 -Wall test_subtitles.cpp -o build/test_subtitles
[ build/ufbx.o -nt ../third_party/ufbx/ufbx.c ] || gcc -O2 -c ../third_party/ufbx/ufbx.c -o build/ufbx.o
g++ -std=c++17 -O2 -c ../src/model3d.cpp -o build/model3d.o
g++ -std=c++17 -O2 -Wall test_model.cpp build/model3d.o build/ufbx.o -o build/test_model -lpthread -lm
./build/test_thumbnails data/testvray.max
./build/test_subtitles
./build/test_model
# optional viewer: render any FBX/OBJ/GLB/STL to a PPM (needs libpng-dev for textures)
if [ -f /usr/include/png.h ]; then
  g++ -std=c++17 -O2 render_model.cpp build/model3d.o build/ufbx.o -o build/render_model -lpthread -lpng
  echo "build/render_model <model> out.ppm [wire]  — renders a model for a quick look"
fi
