#!/bin/bash
set -euo pipefail
src=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$BUILD_ROOT" "$NET"
cp -r "$src"/../dependencies/. "$BUILD_ROOT/"
tar xzf "$BUILD_ROOT/sdk-src.tgz" -C "$BUILD_ROOT" sdk-0.42/include sdk-0.42/libc/netdb.c
bash "$src/../ps5/build.sh" > "$BUILD_ROOT/build.log" 2>&1 &
base_pid=$!
cd "$NET"
cp "$src/cc" .
chmod +x cc
cp "$src/../network-inputs/"{ff.tar.xz,tls.tar.bz2,cacert.pem} .
sha256sum -c "$src/sources.sha256"
mkdir -p ff hostff tls ps host
tar xf ff.tar.xz -C ff --strip-components=1
tar xf ff.tar.xz -C hostff --strip-components=1
tar xf tls.tar.bz2 -C tls --strip-components=1
config=(--enable-version3 --disable-autodetect --disable-everything --disable-programs --disable-doc --enable-network --disable-avdevice --disable-avfilter --disable-swscale --disable-shared --enable-static --disable-debug --disable-stripping --x86asmexe=nasm --enable-pthreads --disable-w32threads --disable-os2threads --enable-pic --enable-avcodec --enable-avutil --enable-swresample --enable-avformat --enable-protocol=http,https,tcp,tls --enable-demuxer=mpegps,mpegts,mov,matroska,hls,aac,mp3 --enable-parser=h264,hevc,aac,aac_latm,ac3,mpegaudio,mpegvideo,dvbsub --enable-decoder=aac,aac_latm,ac3,eac3,mp2,mp3,h264,hevc,mpeg1video,mpeg2video,mpeg4,mjpeg,webp,ass,ssa,srt,subrip,webvtt,movtext,dvbsub,dvdsub,pgssub --enable-bsf=h264_mp4toannexb,hevc_mp4toannexb --disable-devices --disable-filters --disable-iconv)
(cd host; ../hostff/configure "${config[@]}" --enable-openssl --enable-protocol=udp >conf.log 2>&1; make -j8 > build.log 2>&1) &
pid=$!
sed -i 's@^//#define MBEDTLS_NO_PLATFORM_ENTROPY@#define MBEDTLS_NO_PLATFORM_ENTROPY@; s@^//#define MBEDTLS_ENTROPY_HARDWARE_ALT@#define MBEDTLS_ENTROPY_HARDWARE_ALT@; s@^//#define MBEDTLS_THREADING_PTHREAD@#define MBEDTLS_THREADING_PTHREAD@; s@^//#define MBEDTLS_THREADING_C@#define MBEDTLS_THREADING_C@' tls/include/mbedtls/mbedtls_config.h
make -C tls/library -j8 CC="$NET/cc" CFLAGS="-O2" libmbedtls.a libmbedcrypto.a libmbedx509.a > tls.log 2>&1
(cd ps; ../ff/configure "${config[@]}" --target-os=freebsd --arch=x86_64 --enable-cross-compile --cc="$NET/cc" --ar=ar --ranlib=ranlib --enable-mbedtls --extra-cflags="-I$NET/tls/include" --extra-ldflags="-L$NET/tls/library" >conf.log 2>&1)
python3 "$src/adjust.py"
(cd ps; make -j8 >build.log 2>&1)
wait "$pid"
wait "$base_pid"
echo "Build dependencies checked"
