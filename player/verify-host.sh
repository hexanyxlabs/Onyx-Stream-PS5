#!/bin/bash
set -euo pipefail
src=$(cd "$(dirname "$0")" && pwd)
cd "$BUILD_ROOT"
# Test a second file independently of the bundled movie, outside the title folder.
mkdir -p fixture
work=$(mktemp -d "$BUILD_ROOT/fixture/run.XXXXXX")
mkdir -p "$work/out"
cp -r out/ONYX01777 "$work/out/"
ffmpeg -v error -y -f lavfi -i testsrc2=size=352x288:rate=25 -f lavfi -i sine=sample_rate=48000:frequency=330 -t 2 -c:v mpeg4 -c:a aac -ac 2 "$work/Second movie.mp4"
python3 "$src/add_video.py" "$work/out/ONYX01777" "$work/Second movie.mp4"
printf 'not a video' > "$work/out/ONYX01777/media/03.mpg"
python3 - <<'PY'
import subprocess
symbols={line.split()[-1] for line in subprocess.check_output(['nm','-u','probe.o'],text=True).splitlines()}
assert all(s.startswith('sce') for s in symbols)
assert {'sceKernelOpen','sceKernelRead','sceAudioOutOutput','sceKernelGetProcessTime'} <= symbols
crt=subprocess.check_output(['nm','-u','crt.o'],text=True).split()
assert '_exit' in crt and 'exit' not in crt
PY
objcopy --redefine-sym main=player_main --redefine-sym memcpy=onyx_memcpy --redefine-sym memset=onyx_memset --redefine-sym memmove=onyx_memmove probe.o fixture/player.o
gcc -Wall -Werror -O2 "$src/host.c" fixture/player.o -o fixture/play-local
(cd "$work" && timeout 50 "$BUILD_ROOT/fixture/play-local")
