#!/bin/bash
set -euo pipefail
src=$(cd "$(dirname "$0")" && pwd)
cd "$NET"
python3 "$src/target.py"
./cc -c "$src/heap.cpp" -std=c++17 -O2 -fno-exceptions -fno-rtti -o heap.o
./cc -c netdb.c -O2 -o netdb.o
./cc -c "$src/compat.c" -O2 -o compat.o
./cc -c trust.c -o trust.o
mkdir -p stubs
for lib in libkernel libSceLibcInternal libSceNet libSceNetCtl libSceVideoOut libSceSystemService libSceAudioOut libScePad libSceUserService; do
    ./cc -c "$SDK/sce_stubs/$lib.c" -o "$lib.o"
    ld.lld-19 -m elf_x86_64 -shared -soname "$lib.sprx" "$lib.o" -o "stubs/$lib.so"
done
g++ -std=c++20 -O1 -I"$BUILD_ROOT/tooling/native" "$BUILD_ROOT"/{native_app_builder,self_container}.o elf_object.cpp sce_module_writer.cpp -lz -o stream-tool
