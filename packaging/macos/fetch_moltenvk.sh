#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Fetches the pinned MoltenVK release (Q-TAPEOUT-143; task 16.3), checks the
# tarball's SHA-256, and extracts the arm64 slice of libMoltenVK.dylib and the
# upstream ICD file into <dest>.
#
#   fetch_moltenvk.sh <dest dir>
set -eu

release=v1.4.2
sha256=f95765a6229cb7b915990a2890ce12ebe36a730b021545d3d52ae69ce4c4024e
dest=$1

work=$(mktemp -d)
curl -sSfL -o "$work/MoltenVK-macos.tar" \
  "https://github.com/KhronosGroup/MoltenVK/releases/download/$release/MoltenVK-macos.tar"
echo "$sha256  $work/MoltenVK-macos.tar" | shasum -a 256 -c -
inner=MoltenVK/MoltenVK/dynamic/dylib/macOS
tar -xf "$work/MoltenVK-macos.tar" -C "$work" "$inner/libMoltenVK.dylib" "$inner/MoltenVK_icd.json"

mkdir -p "$dest"
if lipo -archs "$work/$inner/libMoltenVK.dylib" | grep -qw x86_64; then
  lipo -thin arm64 "$work/$inner/libMoltenVK.dylib" -output "$dest/libMoltenVK.dylib"
else
  cp "$work/$inner/libMoltenVK.dylib" "$dest/libMoltenVK.dylib"
fi
cp "$work/$inner/MoltenVK_icd.json" "$dest/MoltenVK_icd.json"
rm -rf "$work"
echo "fetch_moltenvk.sh: MoltenVK $release ($(lipo -archs "$dest/libMoltenVK.dylib")) in $dest"
