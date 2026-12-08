#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Makes the AppImage from a staging tree (Q-TAPEOUT-140; task 16.2) with
# linuxdeploy and appimagetool at pinned releases and the pinned type-2
# runtime, each checked against its SHA-256 before use. The Vulkan loader,
# the GPU drivers, X11, Wayland and glibc are left to the host. Runs in the
# Containerfile.el8 image (no FUSE: the tools run extracted).
#
#   appimage.sh <source dir> <stage dir> <output dir> <version> <arch>
#
# Output: <output dir>/Hefesto-<version>-linux-<arch>-unsigned.AppImage
set -eu

src=$1
stage=$2
out=$3
version=$4
arch=$5

linuxdeploy_release=1-alpha-20251107-1
appimagetool_release=1.9.1
runtime_release=20251108
case $arch in
  x86_64)
    linuxdeploy_sha=c20cd71e3a4e3b80c3483cef793cda3f4e990aca14014d23c544ca3ce1270b4d
    appimagetool_sha=ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0
    runtime_sha=2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d ;;
  aarch64)
    linuxdeploy_sha=620095110d693282b8ebeb244a95b5e911cf8f65f76c88b4b47d16ae6346fcff
    appimagetool_sha=f0837e7448a0c1e4e650a93bb3e85802546e60654ef287576f46c71c126a9158
    runtime_sha=00cbdfcf917cc6c0ff6d3347d59e0ca1f7f45a6df1a428a0d6d8a78664d87444 ;;
  *)
    echo "appimage.sh: unsupported architecture $arch" >&2
    exit 1 ;;
esac

work=$(mktemp -d)
tools="$work/tools"
mkdir -p "$tools"

fetch() {  # fetch <url> <sha256> <file>
  curl -sSfL -o "$3" "$1"
  echo "$2  $3" | sha256sum -c -
  chmod +x "$3"
}
gh=https://github.com
fetch "$gh/linuxdeploy/linuxdeploy/releases/download/$linuxdeploy_release/linuxdeploy-$arch.AppImage" \
      "$linuxdeploy_sha" "$tools/linuxdeploy"
fetch "$gh/AppImage/appimagetool/releases/download/$appimagetool_release/appimagetool-$arch.AppImage" \
      "$appimagetool_sha" "$tools/appimagetool"
fetch "$gh/AppImage/type2-runtime/releases/download/$runtime_release/runtime-$arch" \
      "$runtime_sha" "$tools/runtime"
export APPIMAGE_EXTRACT_AND_RUN=1

appdir="$work/AppDir"
lib="$appdir/usr/lib/hefesto"
mkdir -p "$lib"
cp -a "$stage/bin/." "$lib/"
cp -a "$stage/assets" "$stage/licenses" "$stage/stage-manifest.json" "$lib/"

# linuxdeploy deploys the dependencies of the ELF files already in the AppDir
# (usr/lib/hefesto stays where the asset lookups expect it). Host libraries
# are never bundled (Q-TAPEOUT-140).
"$tools/linuxdeploy" --appdir "$appdir" \
  --desktop-file "$src/packaging/linux/hefesto.desktop" \
  --icon-file "$src/packaging/linux/icons/hefesto.svg" \
  --custom-apprun "$src/packaging/linux/AppRun" \
  --exclude-library 'libvulkan.so*' --exclude-library 'libX11*' --exclude-library 'libxcb*' \
  --exclude-library 'libxkbcommon*' --exclude-library 'libwayland*' --exclude-library 'libdecor*' \
  --exclude-library 'libGL*' --exclude-library 'libEGL*'

target="$out/Hefesto-$version-linux-$arch-unsigned.AppImage"
ARCH=$arch "$tools/appimagetool" --no-appstream --runtime-file "$tools/runtime" "$appdir" "$target"
rm -rf "$work"
echo "appimage.sh: wrote $target"
