#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
src=$(cd "$(dirname "$0")" && pwd)
export BUILD_ROOT="${BUILD_ROOT:-$(mktemp -d)}"
mkdir -p "$BUILD_ROOT"
BUILD_ROOT=$(realpath "$BUILD_ROOT")
cd "$BUILD_ROOT"
echo "Build directory: $BUILD_ROOT"
# A source kit can populate these inputs in advance for offline use.
fetch() {
    local name=$1 url=$2
    if [[ ! -f $name ]]; then
        mkdir -p "$(dirname "$name")"
        curl --fail --location --silent --show-error --retry 2 "$url" -o "$name.part"
        mv "$name.part" "$name"
    fi
}
while read -r hash path; do
    if [[ $path == sdk-src.tgz ]]; then
        url=https://codeload.github.com/ps5-payload-dev/sdk/tar.gz/refs/tags/v0.42
    else
        url=https://raw.githubusercontent.com/darkxex/ProsperoStore/22d5a44a053b4dad4f3a5867fe39d262a80a1b8c/$path
    fi
    fetch "$path" "$url"
    echo "$hash  $path" | sha256sum -c -
done < "$src/sources.sha256"
tar xzf sdk-src.tgz sdk-0.42/sce_stubs sdk-0.42/LICENSE
for unit in native_app_builder self_container elf_object sce_module_writer libc_builder; do
    g++ -std=c++20 -O1 -c "tooling/native/$unit.cpp" -o "$unit.o"
done
g++ native_app_builder.o self_container.o elf_object.o sce_module_writer.o -lz -o ps5-native-tool
g++ libc_builder.o -o libc-builder
fetch pl_mpeg.h https://raw.githubusercontent.com/phoboslab/pl_mpeg/c871f2be022ece7ef4f64230b4fb8e1fb9eb6023/pl_mpeg.h
echo "3a8cb30c83c2a1147719c30fe0c8b93da2987aa43140077c575b39aaa75fc2c9  pl_mpeg.h" | sha256sum -c -
bash "$src/../player/build.sh"
