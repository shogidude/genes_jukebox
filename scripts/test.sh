#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
set -eu
cd "$(dirname "$0")/.."
.tools/bin/python scripts/fixtures.py
.tools/bin/ctest --test-dir build --output-on-failure
