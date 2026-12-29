#!/bin/bash
# Usage: build.sh release, or build.sh <test number>. Needs git, cmake, g++-mingw-w64-x86-64-posix. The OpenXR SDK is fetched on the first run.
set -e; cd "$(dirname "$0")"; N=${1:?test number, or release}; if [ "$N" = release ]; then L=$(cat VERSION); OUT=OutlawsVR.dll; else L="Test$N"; OUT=OutlawsVR_Test$N.dll; fi; X=x86_64-w64-mingw32; mkdir -p build dist; M=third/minhook; S=third/OpenXR-SDK
[ -d $S ] || git clone --depth 1 --branch release-1.1.65 https://github.com/KhronosGroup/OpenXR-SDK $S
if [ ! -f build/xr/src/loader/libopenxr_loader.a ]; then
  cmake -S $S -B build/xr -DCMAKE_TOOLCHAIN_FILE=$PWD/src/mingw.cmake -DCMAKE_BUILD_TYPE=Release -DDYNAMIC_LOADER=OFF -DBUILD_TESTS=OFF -DBUILD_API_LAYERS=OFF -DCMAKE_CXX_FLAGS="-DWINAPI_PARTITION_SYSTEM=0 -Wno-error" -DCMAKE_C_FLAGS="-Wno-error"
  cmake --build build/xr --target openxr_loader -j"$(nproc)"
fi
for f in $M/src/*.c $M/src/hde/hde64.c; do $X-gcc-posix -O2 -I$M/include -c $f -o build/$(basename $f .c).o; done
$X-g++-posix -O2 -std=c++20 -Wall -Wno-misleading-indentation -Wno-unknown-pragmas -Wno-cast-function-type -Wno-unused-function -DBUILD_NAME="\"OutlawsVR $L\"" -isystem $M/include -isystem third/streamline -isystem $S/include -shared -static -s \
  -o dist/$OUT src/mod.cpp build/{buffer,hook,trampoline,hde64}.o build/xr/src/loader/libopenxr_loader.a $(ls build/xr/src/external/jsoncpp/*.a 2>/dev/null) -lole32 -lshell32 -luuid -lgdi32 -luser32 -ladvapi32 -lpsapi -ldxguid -lwindowscodecs
$X-gcc-posix -O2 -Wall -Wno-cast-function-type -shared -static -s -o dist/version.dll src/loader.c src/version.def; ls -l dist
