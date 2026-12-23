#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Rebuild a verified personal package using the already installed dependencies.
set -eu
cd "$(dirname "$0")/.."
./scripts/build.sh
./scripts/test.sh
.tools/bin/python scripts/package.py
.tools/bin/python scripts/packaged_smoke.py
