#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
set -eu
cd "$(dirname "$0")/.."
./scripts/setup.sh
./scripts/build-package.sh
