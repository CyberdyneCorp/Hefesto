#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Lays out Hefesto.app from a staging tree (Q-TAPEOUT-143; task 16.3):
#
#   Contents/MacOS/{hefesto,hefesto-cli,hefesto-simd}
#   Contents/Frameworks/{libMoltenVK.dylib,libvulkan.1.dylib}
#   Contents/Resources/vulkan/icd.d/MoltenVK_icd.json   (relative library_path)
#   Contents/Resources/{assets,licenses,stage-manifest.json}
#   Contents/Info.plist, Contents/PkgInfo
#
# Every reference to the Vulkan loader is rewritten to @rpath, rpaths that
# leave the bundle are removed, and a library outside the bundle, /System or
# /usr/lib is an error. A Mach-O changed by install_name_tool gets an ad-hoc
# signature again (the same kind the linker gives it; hefesto-simd keeps
# src/simd/hefesto-simd.entitlements). Nothing is signed with an identity
# here (Q-TAPEOUT-144).
#
#   make_app.sh <source dir> <stage dir> <moltenvk dir> <libvulkan.1.dylib> <out dir> <version>
#
# Output: <out dir>/Hefesto.app
set -eu

src=$1
stage=$2
moltenvk=$3
loader=$4
out=$5
version=$6

app="$out/Hefesto.app"
contents="$app/Contents"
rm -rf "$app"
mkdir -p "$contents/MacOS" "$contents/Frameworks" "$contents/Resources/vulkan/icd.d"

cp -p "$stage/bin/"* "$contents/MacOS/"
cp -R "$stage/assets" "$stage/licenses" "$contents/Resources/"
cp "$stage/stage-manifest.json" "$contents/Resources/"
cp "$moltenvk/libMoltenVK.dylib" "$contents/Frameworks/libMoltenVK.dylib"
cp -L "$loader" "$contents/Frameworks/libvulkan.1.dylib"

python3 - "$moltenvk/MoltenVK_icd.json" "$contents/Resources/vulkan/icd.d/MoltenVK_icd.json" <<'EOF'
import json, sys
icd = json.load(open(sys.argv[1]))
icd["ICD"]["library_path"] = "../../../Frameworks/libMoltenVK.dylib"
json.dump(icd, open(sys.argv[2], "w"), indent=4)
EOF

short_version=${version%%-*}
sed -e "s/@VERSION@/$version/" -e "s/@SHORT_VERSION@/$short_version/" \
    "$src/packaging/macos/Info.plist.in" > "$contents/Info.plist"
plutil -lint "$contents/Info.plist"
printf 'APPL????' > "$contents/PkgInfo"

changed=""
mark() { changed="$changed $1"; }

# Rewrites the dependencies of one Mach-O; fails on one from outside.
fix_dependencies() {
  file=$1
  for dep in $(otool -L "$file" | tail -n +2 | awk '{print $1}'); do
    case $dep in
      /System/*|/usr/lib/*|@rpath/*|@executable_path/*|@loader_path/*) ;;
      */libvulkan.1.dylib|*/libvulkan.dylib)
        install_name_tool -change "$dep" @rpath/libvulkan.1.dylib "$file"
        mark "$file" ;;
      *)
        echo "make_app.sh: $file needs $dep, which is not in the bundle" >&2
        exit 1 ;;
    esac
  done
}

# Drops every rpath that does not stay inside the bundle.
fix_rpaths() {
  file=$1
  for rpath in $(otool -l "$file" | awk '/cmd LC_RPATH/{getline; getline; print $2}'); do
    case $rpath in
      @*) ;;
      *) install_name_tool -delete_rpath "$rpath" "$file"; mark "$file" ;;
    esac
  done
}

for lib in "$contents/Frameworks/"*.dylib; do
  name=$(basename "$lib")
  if [ "$(otool -D "$lib" | tail -n 1)" != "@rpath/$name" ]; then
    install_name_tool -id "@rpath/$name" "$lib"
    mark "$lib"
  fi
  fix_dependencies "$lib"
  fix_rpaths "$lib"
done

for exe in "$contents/MacOS/"*; do
  fix_dependencies "$exe"
  fix_rpaths "$exe"
  if otool -L "$exe" | grep -q '@rpath/' &&
     ! otool -l "$exe" | grep -q '@executable_path/../Frameworks'; then
    install_name_tool -add_rpath @executable_path/../Frameworks "$exe"
    mark "$exe"
  fi
done

for file in $(printf '%s\n' $changed | sort -u); do
  if [ "$(basename "$file")" = hefesto-simd ]; then
    codesign --force --sign - --entitlements "$src/src/simd/hefesto-simd.entitlements" "$file"
  else
    codesign --force --sign - "$file"
  fi
done
echo "make_app.sh: wrote $app (ad-hoc signatures only; not signed with an identity)"
