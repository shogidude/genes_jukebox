#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
set -eu
mkdir -p /work
tar -xf /input/source.tar -C /work
cd /work
./scripts/linux-prerequisites.sh
mkdir -p .deps/downloads
cp /archives/* .deps/downloads/
export IMAGEIO_FFMPEG_EXE=/usr/bin/ffmpeg
./scripts/setup.sh
./scripts/build.sh
./scripts/test.sh
.tools/bin/python scripts/package.py
