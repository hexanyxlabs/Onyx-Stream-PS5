#!/bin/bash
set -eu
src=$(cd "$(dirname "$0")" && pwd)
cd "$NET"
./cc -I. -I"$BUILD_ROOT" -O2 -Wall -Werror -fno-builtin -ffreestanding -DONYX_SIM -c "$src/app.c" -o qa-main.o
objcopy --redefine-sym main=player_main --redefine-sym memcpy=onyx_memcpy --redefine-sym memset=onyx_memset --redefine-sym memmove=onyx_memmove qa-main.o qa-renamed.o
gcc -Wall -Werror -O2 -Ihost -Ihostff -DONYX_SIM "$src/qa.c" "$src/"{online,play,picture,pair,store,noise}.c qa-renamed.o -Wl,--start-group host/lib*/*.a -Wl,--end-group -lcrypto -lssl -lm -lpthread -o qa &
player=$!
gcc -Wall -Werror -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -Ihost -Ihostff -DONYX_SIM "$src/checks.c" "$src/"{online,picture,pair,store,noise}.c -Wl,--start-group host/lib*/*.a -Wl,--end-group -lcrypto -lssl -lm -lpthread -o checks
names=(-Dmalloc=heap_malloc -Dfree=heap_free -Dcalloc=heap_calloc -Drealloc=heap_realloc -Dposix_memalign=heap_posix_memalign -Dmmap=heap_mmap -Dmunmap=heap_munmap)
g++ -std=c++17 -O2 -fno-exceptions -fno-rtti -fno-builtin "${names[@]}" -c "$src/heap.cpp" -o heap-host.o
gcc -O1 -Wall -Werror "$src/heaptest.c" heap-host.o -lpthread -o heaptest
./heaptest
wait "$player"
python3 "$src/qa.py"
