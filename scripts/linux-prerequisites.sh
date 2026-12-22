#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
set -eu
export DEBIAN_FRONTEND=noninteractive
apt-get update
apt-get install -y --no-install-recommends build-essential pkg-config python3 python3-venv curl ca-certificates xz-utils git \
 libfontconfig1-dev libfreetype-dev libx11-dev libx11-xcb-dev libxext-dev libxrender-dev libxi-dev libsm-dev libice-dev \
 libxcb1-dev libxcb-cursor-dev libxcb-xkb-dev libxcb-icccm4-dev libxcb-keysyms1-dev libxcb-image0-dev libxcb-render-util0-dev \
 libxcb-shape0-dev libxcb-randr0-dev libxcb-sync-dev libxcb-xfixes0-dev libxcb-util-dev libxcb-xinput-dev libxcb-xinerama0-dev \
 libxkbcommon-dev libxkbcommon-x11-dev libdbus-1-dev libssl-dev libasound2-dev xvfb xauth patchelf strace ffmpeg
