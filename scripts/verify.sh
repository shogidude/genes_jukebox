#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
set -eu
cd "$(dirname "$0")/.."
./scripts/setup.sh
./scripts/build.sh
./scripts/test.sh
.tools/bin/python scripts/package.py
.tools/bin/python scripts/packaged_smoke.py
