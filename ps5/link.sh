#!/bin/bash
set -eu
src=$(cd "$(dirname "$0")" && pwd)
cd "${BUILD_ROOT:?Set BUILD_ROOT to the prepared dependency directory}"
export LD_LIBRARY_PATH="$PWD/llvm/usr/lib/x86_64-linux-gnu:${LD_LIBRARY_PATH:-}"
export PATH="$PWD/llvm/usr/bin:$PATH"
title=out/ONYX01777
src="$src/../player"
entry=player

mkdir -p "$title"/{sce_sys,sce_module} stubs
python3 "$src/artwork.py"
cc=(clang-19 -target x86_64-sie-ps5 -ffreestanding -fno-builtin -nostdlib -fPIC -fno-plt -fno-stack-protector -fvisibility-nodllstorageclass=default)
ld=(ld.lld-19 -m elf_x86_64)
for lib in libkernel libSceLibcInternal libSceUserService libScePad libSceVideoOut libSceSystemService libSceAudioOut; do
    "${cc[@]}" -c "sdk-0.42/sce_stubs/$lib.c" -o "$lib.o"
    "${ld[@]}" -shared -soname "$lib.sprx" "$lib.o" -o "stubs/$lib.so"
done
# Only two integer typedefs are needed from the C++ standard headers.
sed -e '/^#include <cstddef>/d' -e 's/^#include <cstdint>/namespace std {using uint8_t=unsigned char; using uint64_t=unsigned long;}/' tooling/native/app_crt.cpp > crt.cpp
"${cc[@]}" -O2 -Wall -Werror -I. -c "$src/$entry.c" -o probe.o
"${cc[@]}" -O2 -Dexit=_exit -std=c++17 -fno-exceptions -fno-rtti -c crt.cpp -o crt.o
"${ld[@]}" -pie --eh-frame-hdr -z max-page-size=0x4000 --hash-style=gnu -T tooling/native/ps5-pie.ld --version-script tooling/native/app-symbols.map -e _start -o probe.elf crt.o probe.o --as-needed stubs/*.so
./ps5-native-tool link --in probe.elf --out eboot.elf --stub-dir stubs --module-sdk 0x02000009 --companion-sdk 0x08050001 --file-name eboot.elf
./ps5-native-tool self --sign --in eboot.elf --out "$title/eboot.bin" --magic 0x1D3D154F
./libc-builder tooling/native/runtime/{api-surface.txt,imports.txt} libc.raw.elf
./ps5-native-tool self --sign --in libc.raw.elf --out "$title/sce_module/libc.prx"
echo "e6ff45d16adf687855cc3b33b0c8a4132b6504360b221e0a34c7e99fb3ba0036  $title/sce_module/libc.prx" | sha256sum -c -
cp icon0.png "$title/sce_sys/"
cp "$src/param.json" "$title/sce_sys/"
