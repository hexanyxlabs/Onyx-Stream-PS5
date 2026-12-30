#!/bin/bash
set -euo pipefail
src=$(cd "$(dirname "$0")" && pwd)
cd "$NET"
title=out/ONYX01777
mkdir -p "$title"/{sce_sys,sce_module,media}
xz -dc "$src/../assets/ui.bin.xz" > ui.bin
cp "$src/../assets/layout.json" "$src/../sce_sys/icon0.png" .
sha256sum -c "$src/../assets/ui.sha256"

cp "$BUILD_ROOT"/art.h .
python3 "$src/theme.py"
cp ui2.bin "$src/NOTICE.txt" "$title/"
cp "$BUILD_ROOT/out/ONYX01777/media/"{01.mpg,titles.txt} "$title/media/"
cp "$src/param.json" icon0.png "$title/sce_sys/"
cp "$BUILD_ROOT/out/ONYX01777/sce_module/libc.prx" "$title/sce_module/"
echo "e6ff45d16adf687855cc3b33b0c8a4132b6504360b221e0a34c7e99fb3ba0036  $title/sce_module/libc.prx" | sha256sum -c -
./cc -I. -I"$BUILD_ROOT" -O2 -Wall -Werror -fno-builtin -ffreestanding -c "$src/app.c" -o app.o
extra=()
for part in online play picture pair store noise; do
    ./cc -Ips -Iff -Wall -Werror -c "$src/$part.c" -O2 -o "$part.o"
    extra+=("$part.o")
done
ld.lld-19 -m elf_x86_64 --gc-sections -pie --eh-frame-hdr -z max-page-size=0x4000 --hash-style=gnu -T "$BUILD_ROOT/tooling/native/ps5-pie.ld" --version-script "$BUILD_ROOT/tooling/native/app-symbols.map" -e _start -o stream.elf "$BUILD_ROOT/crt.o" app.o netdb.o "${extra[@]}" heap.o trust.o compat.o ps/lib*/*.a tls/library/*.a --as-needed stubs/*.so
./stream-tool link --in stream.elf --out eboot.elf --stub-dir stubs --module-sdk 0x02000009 --companion-sdk 0x08050001 --file-name eboot.elf
for lib in libSceLibcInternal.prx libSceLibcInternal.sprx libSceNet.prx; do
    readelf --dynamic --wide eboot.elf | grep -F "[$lib]"
done
# Other system libraries exist on the console but are not loaded for this title.
# A call into one of them crashes, as libSceRandom did in 0.4.0.
extra=$(readelf --dynamic --wide eboot.elf | sed -n 's/.*(NEEDED).*\[\(.*\)\.s\?prx\]/\1/p' | grep -vxE 'libkernel|libSce(LibcInternal|Net|NetCtl|Pad|SystemService|UserService|VideoOut|AudioOut)' || true)
[[ -z "$extra" ]] || { echo "Not loaded on the console: $extra"; exit 1; }
./stream-tool self --sign --in eboot.elf --out "$title/eboot.bin" --magic 0x1D3D154F
bash "$src/qa.sh"
sed 's/"NOTICE.txt"]/"NOTICE.txt","ui2.bin"]/' "$src/../ps5/verify.py" > check.py
python3 check.py
mv Onyx-Local.zip ONYX01777-0.5.0.zip
python3 "$src/../native/preflight.py" ONYX01777-0.5.0.zip "$src/param.json"
sha256sum ONYX01777-0.5.0.zip
