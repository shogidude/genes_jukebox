#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
set -eu
cd "$(dirname "$0")/.."
test -d .tools || python3 -m venv .tools
.tools/bin/python -m pip install cmake==3.31.6 ninja==1.11.1.4 imageio-ffmpeg==0.6.0
.tools/bin/python scripts/setup.py
