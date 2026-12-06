#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Makes the .deb from the same staging tree as the AppImage (Q-TAPEOUT-141;
# task 16.2): files under /usr/lib/hefesto, hefesto and hefesto-cli links in
# /usr/bin, the .desktop file and the icon; Depends lists only libraries the
# host provides. Runs in the Containerfile.el8 image (dpkg-deb from EPEL).
#
#   make_deb.sh <source dir> <stage dir> <output dir> <version> <arch>
#
# Output: <output dir>/hefesto_<version>_<deb arch>-unsigned.deb
set -eu

src=$1
stage=$2
out=$3
version=$4
arch=$5

case $arch in
  x86_64) deb_arch=amd64 ;;
  aarch64) deb_arch=arm64 ;;
  *) echo "make_deb.sh: unsupported architecture $arch" >&2; exit 1 ;;
esac
# Debian versions may not contain '-' outside the revision.
deb_version=$(printf '%s' "$version" | tr '-' '+')

work=$(mktemp -d)
root="$work/root"
lib="$root/usr/lib/hefesto"
mkdir -p "$lib" "$root/usr/bin" "$root/DEBIAN" "$root/usr/share/applications" \
         "$root/usr/share/icons/hicolor/scalable/apps" "$root/usr/share/doc/hefesto"
cp -a "$stage/bin/." "$lib/"
cp -a "$stage/assets" "$stage/licenses" "$stage/stage-manifest.json" "$lib/"
ln -s ../lib/hefesto/hefesto "$root/usr/bin/hefesto"
ln -s ../lib/hefesto/hefesto-cli "$root/usr/bin/hefesto-cli"
install -m 0644 "$src/packaging/linux/hefesto.desktop" "$root/usr/share/applications/hefesto.desktop"
install -m 0644 "$src/packaging/linux/icons/hefesto.svg" "$root/usr/share/icons/hicolor/scalable/apps/hefesto.svg"
install -m 0644 "$src/LICENSE" "$root/usr/share/doc/hefesto/copyright"

size=$(du -sk "$root/usr" | cut -f1)
sed -e "s/@VERSION@/$deb_version/" -e "s/@ARCH@/$deb_arch/" -e "s/@INSTALLED_SIZE@/$size/" \
    "$src/packaging/linux/deb/control.in" > "$root/DEBIAN/control"
chmod -R u+rwX,go+rX,go-w "$root"

target="$out/hefesto_${deb_version}_${deb_arch}-unsigned.deb"
dpkg-deb -Zxz --build "$root" "$target"
dpkg-deb --info "$target"
rm -rf "$work"
echo "make_deb.sh: wrote $target"
