# Building Onyx Stream

## Requirements

An x86-64 Linux system with

- Clang 19 and LLD 19 with the Clang resource headers, GCC and G++ with C++20, GNU binutils, make and nasm
- development files of zlib and OpenSSL
- Python 3 with Pillow
- FFmpeg with libx264, AAC and MP3 encoders, for the test media
- the DejaVu Sans font, and Inter if the text should look like the release
- tar, xz, bzip2 and curl

## Build

    bash stream/bootstrap.sh

The script downloads the sources listed below, checks their SHA-256, builds the tools and FFmpeg, links the title and runs all tests. The path of the finished ZIP is printed at the end. Downloads are kept in dependencies/ and network-inputs/ and used again by the next build. Tool and font versions can change the bytes of the result.

## Sources that are downloaded

| Source | Used for | License |
| --- | --- | --- |
| [ProsperoStore native tools](https://github.com/darkxex/ProsperoStore/tree/22d5a44a053b4dad4f3a5867fe39d262a80a1b8c/tooling), BlackBearReloaded | Startup code, linker and container tool, loader companion | GPL-3.0-or-later |
| [PS5 Payload SDK v0.42](https://github.com/ps5-payload-dev/sdk/tree/v0.42), John Törnblom | Import stubs, headers, resolver | GPL-3.0-or-later |
| [FFmpeg 8.0.4](https://ffmpeg.org/releases/ffmpeg-8.0.4.tar.xz) | Network, containers and decoders | LGPL-3.0-or-later in this configuration |
| [Mbed TLS 3.6.7](https://deb.debian.org/debian/pool/main/m/mbedtls/mbedtls_3.6.7.orig.tar.bz2) | HTTPS | Apache-2.0 |
| [Mozilla root certificates, 2026-12-03](https://curl.se/ca/cacert-2026-12-03.pem) | HTTPS | MPL-2.0 |
| [PL_MPEG](https://github.com/phoboslab/pl_mpeg/tree/c871f2be022ece7ef4f64230b4fb8e1fb9eb6023), Dominic Szablewski | Local MPEG files | MIT |

The hashes are in ps5/sources.sha256, stream/sources.sha256 and ps5/build.sh. Changes to FFmpeg are made by stream/adjust.py, changes to the tools and the resolver by stream/target.py, changes to PL_MPEG by player/prepare.py.

Code that is already part of this repository: stream/heap.cpp is based on the allocator of [ps5-native-app-boilerplate and ProsperoTV](https://github.com/ThatGuyKalvin/ProsperoTV/tree/fa44ad4dcd03cdb9f25af16e79150f9b876ae9b9/tooling/native) by BlackBearReloaded and ThatGuyKalvin. The pixel layout in ps5/display.h is adapted from the [SDL port for PS5](https://github.com/ps5-payload-dev/SDL/tree/ee4c47dc0d617b3bc8f35108f9956baf228a1322/src) by John Törnblom (zlib license).

## Layout

- **stream/** is the app: interface, catalogue, playback, saved data, phone page, build scripts and tests.
- **player/** plays the local MPEG files in the media folder. add_video.py converts your own videos for it.
- **ps5/** holds the display code, the first build stage and the pinned hashes.
- **assets/** holds the drawn interface for nine languages, compressed, with the position of every button. stream/theme.py packs it into ui2.bin.
- **native/preflight.py** checks the structure of the finished ZIP.
- **sce_sys/** holds the icon and the metadata of the title.

## Tests

The tests run on the build computer. qa.c drives the real main function of the app with simulated console services and generated media from a local server: Xtream, M3U and HLS, series, jumps, subtitles, audio tracks, synchronism of picture and sound, colours, search, settings, a restart with a saved login and quitting. checks.c feeds saved data, playlists, answers and pictures, including thousands of damaged ones, to the parsers with address and undefined behaviour checks. heaptest.c runs the allocator with four threads. They do not replace a test on a console.

## Your own videos

    python3 player/add_video.py ONYX01777 "My video.mp4"

This converts a video with FFmpeg and adds it to the media folder of an extracted title. Up to 99 files are possible.
