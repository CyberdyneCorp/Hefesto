#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Checks Hefesto.app (Q-TAPEOUT-143; task 16.3): every Mach-O is arm64 only,
# needs macOS 14 at most, loads nothing outside the bundle, /System or
# /usr/lib, and has no rpath leaving the bundle; the ICD file and the
# executables are where the layout says; hefesto-simd keeps its entitlements.
#
#   check_bundle.sh <Hefesto.app>
set -eu

app=$1
contents="$app/Contents"
status=0
fail() { echo "error: $*" >&2; status=1; }

for path in MacOS/hefesto MacOS/hefesto-cli MacOS/hefesto-simd Frameworks/libMoltenVK.dylib \
            Frameworks/libvulkan.1.dylib Resources/vulkan/icd.d/MoltenVK_icd.json Info.plist; do
  [ -e "$contents/$path" ] || fail "missing Contents/$path"
done
plutil -extract LSMinimumSystemVersion raw "$contents/Info.plist" | grep -qx '14.0' ||
  fail "LSMinimumSystemVersion is not 14.0"

for file in $(find "$app" -type f); do
  file "$file" | grep -q 'Mach-O' || continue
  echo "== $file"
  otool -L "$file" | tail -n +2
  [ "$(lipo -archs "$file")" = arm64 ] || fail "$file is not arm64 only: $(lipo -archs "$file")"
  minos=$(vtool -show-build "$file" | awk '/minos/{print $2; exit}')
  [ "$(printf '%s\n%s\n' "$minos" 14.0 | sort -V | tail -n 1)" = 14.0 ] || fail "$file needs macOS $minos"
  for dep in $(otool -L "$file" | tail -n +2 | awk '{print $1}'); do
    case $dep in
      /System/*|/usr/lib/*|@rpath/*|@executable_path/*|@loader_path/*) ;;
      *) fail "$file loads $dep from outside the bundle" ;;
    esac
  done
  for rpath in $(otool -l "$file" | awk '/cmd LC_RPATH/{getline; getline; print $2}'); do
    case $rpath in
      @executable_path/*|@loader_path/*) ;;
      *) fail "$file has rpath $rpath" ;;
    esac
  done
done

codesign -d --entitlements - --xml "$contents/MacOS/hefesto-simd" 2>/dev/null |
  grep -q 'com.apple.security.cs.disable-library-validation' ||
  fail "hefesto-simd lost src/simd/hefesto-simd.entitlements"
exit $status
