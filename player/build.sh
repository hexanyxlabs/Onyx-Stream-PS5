#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
src=$(cd "$(dirname "$0")" && pwd)
cd "${BUILD_ROOT:?Run bash ps5/build.sh from the project root}"
title=out/ONYX01777
mkdir -p "$title/media"
cp "$src/NOTICE.txt" "$title/"
python3 "$src/prepare.py"
bash "$src/../ps5/link.sh"
bash "$src/verify-host.sh"
python3 "$src/../ps5/verify.py"
python3 "$src/../native/preflight.py" Onyx-Local.zip "$src/param.json"
sha256sum Onyx-Local.zip
