#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Builds the staging tree of the Linux packages inside the Containerfile.el8
# image (task 16.2): one Release build tree (desktop, CLI, simulation worker)
# with OpenSSL linked statically (Q-TAPEOUT-142), staged into
# <output dir>/stage-<arch>. check_binaries.sh, appimage.sh and
# deb/make_deb.sh then run on that one tree (Q-TAPEOUT-140, -141).
#
#   build.sh <source dir> <output dir> <version>
#
# HEFESTO_PACKAGE_JOBS limits the compile jobs (default: all processors).
set -eu

src=$1
out=$2
version=$3
arch=$(uname -m)
build=/tmp/hefesto-build
jobs=${HEFESTO_PACKAGE_JOBS:-$(nproc)}

mkdir -p "$out"
cmake -S "$src" -B "$build" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DFETCHCONTENT_BASE_DIR="$build/deps" \
  -DHEFESTO_BUILD_DESKTOP=ON \
  -DHEFESTO_BUILD_TESTS=OFF \
  -DHEFESTO_PACKAGING=ON \
  -DHEFESTO_OPS_TEST=OFF \
  -DHEFESTO_OPS_TEST_KEYS=OFF \
  -DOPENSSL_ROOT_DIR=/opt/openssl \
  -DOPENSSL_USE_STATIC_LIBS=TRUE \
  -DCURL_CA_BUNDLE=none \
  -DCURL_CA_PATH=none
cmake --build "$build" --target hefesto hefesto-cli hefesto-simd -j "$jobs"

stage="$out/stage-$arch"
rm -rf "$stage"
python3.11 "$src/packaging/common/stage.py" --source "$src" --build "$build" --out "$stage"
echo "build.sh: staged Hefesto $version for $arch in $stage"
