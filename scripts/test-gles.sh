#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
cpp=app/src/main/cpp
# Reuse Khronos headers from the Android SDK without pulling in Android libc.
sdk=$(sed -n 's/^sdk.dir=//p' local.properties 2>/dev/null || true)
for include in "$sdk"/ndk/*/toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/include; do
    if [[ -d "$include/GLES3" ]]; then
        ln -s "$include"/{GLES3,EGL,KHR} "$out/"
        break
    fi
done
"${CXX:-c++}" -std=c++17 -O1 -I"$out" -Itests/gles -I"$cpp" tests/gles/scene.cpp \
    "$cpp"/{game,engineframe,race,camera,raceview,trackscene,racesnapshot,carasset}.cpp \
    -o "$out/test" -l:libEGL.so.1 -l:libGL.so.1
EGL_PLATFORM=surfaceless LIBGL_ALWAYS_SOFTWARE=1 "$out/test"
