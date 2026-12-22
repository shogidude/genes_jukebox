#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
set -eu
cd "$(dirname "$0")/.."
export PATH="$PWD/.tools/bin:$PATH"
export PKG_CONFIG_PATH="$PWD/.deps/prefix/lib/pkgconfig"
if [ "$(uname -s)" = Darwin ]; then
  gene_sdk=$(xcrun --show-sdk-path)
  export CXXFLAGS="${CXXFLAGS:-} -isystem $gene_sdk/usr/include/c++/v1"
  export OBJCXXFLAGS="$CXXFLAGS"
fi
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$PWD/.deps/prefix" -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0
cmake --build build --parallel 6
