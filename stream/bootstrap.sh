#!/bin/bash
set -euo pipefail
src=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$src/.." && pwd)
work=$(mktemp -d)
export BUILD_ROOT="$work/base" NET="$work/net" SDK="$work/base/sdk-0.42"
echo "Build root $work"
mkdir -p "$BUILD_ROOT" "$NET"
if [[ ! -d "$root/dependencies" ]];then
    bash "$root/ps5/build.sh"
    mkdir -p "$root/dependencies"
    (cd "$BUILD_ROOT";while read -r hash path;do cp --parents "$path" "$root/dependencies/";done < "$root/ps5/sources.sha256";cp pl_mpeg.h "$root/dependencies/")
fi
mkdir -p "$root/network-inputs"
(cd "$root/network-inputs"
if [[ ! -f ff.tar.xz ]]; then curl -fLsS https://ffmpeg.org/releases/ffmpeg-8.0.4.tar.xz -o ff.tar.xz; fi
if [[ ! -f tls.tar.bz2 ]]; then curl -fLsS https://deb.debian.org/debian/pool/main/m/mbedtls/mbedtls_3.6.7.orig.tar.bz2 -o tls.tar.bz2; fi
if [[ ! -f cacert.pem ]]; then curl -fLsS https://curl.se/ca/cacert-2026-12-03.pem -o cacert.pem; fi)
bash "$src/deps.sh"
bash "$src/tool.sh"
bash "$src/build.sh"
echo "Verified folder archive at $NET/ONYX01777-0.5.0.zip"
