#!/usr/bin/env bash
# Compila FLTK 1.3.9 statico per Windows (MinGW-w64) e lo installa in $1 (default: ./deps/fltk-mingw).
set -euo pipefail
PREFIX="$(realpath -m "${1:-deps/fltk-mingw}")"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
WORK="$(mktemp -d)"
git clone --quiet --depth 1 --branch release-1.3.9 https://github.com/fltk/fltk.git "$WORK/fltk"
cmake -S "$WORK/fltk" -B "$WORK/build" \
  -DCMAKE_TOOLCHAIN_FILE="$ROOT/cmake/mingw-w64-x86_64.cmake" \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$PREFIX" \
  -DFLTK_BUILD_TEST=OFF -DFLTK_BUILD_EXAMPLES=OFF -DOPTION_USE_GL=OFF \
  -DOPTION_USE_SYSTEM_LIBJPEG=OFF -DOPTION_USE_SYSTEM_LIBPNG=OFF -DOPTION_USE_SYSTEM_ZLIB=OFF
cmake --build "$WORK/build" -j"$(nproc)"
cmake --install "$WORK/build"
rm -rf "$WORK"
echo "FLTK per Windows installato in $PREFIX"
