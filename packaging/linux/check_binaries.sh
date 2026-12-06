#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Checks the Linux executables of a package (Q-TAPEOUT-140, -142):
#   - no dynamic symbol needs a glibc newer than 2.28 (the EL8 build glibc),
#   - OpenSSL is linked statically (no libssl or libcrypto in NEEDED),
#   - nothing needs a library outside the host set the packages rely on.
#
#   check_binaries.sh <executable>...
set -eu

max_glibc=2.28
status=0

newest() {
  # Newest version among the given GLIBC_x.y[.z] / GLIBCXX_x.y.z names.
  sed -n "s/.*${1}_\([0-9][0-9.]*\).*/\1/p" | sort -u -V | tail -n 1
}

for exe in "$@"; do
  symbols=$(objdump -T "$exe")
  glibc=$(printf '%s\n' "$symbols" | newest GLIBC)
  glibcxx=$(printf '%s\n' "$symbols" | newest GLIBCXX)
  echo "$exe: newest GLIBC symbol ${glibc:-none}, newest GLIBCXX symbol ${glibcxx:-none}"
  if [ -n "$glibc" ] && [ "$(printf '%s\n%s\n' "$glibc" "$max_glibc" | sort -V | tail -n 1)" != "$max_glibc" ]; then
    echo "error: $exe needs GLIBC_$glibc, newer than $max_glibc" >&2
    status=1
  fi
  needed=$(objdump -p "$exe" | sed -n 's/^ *NEEDED *//p')
  echo "$exe: NEEDED $(echo $needed)"
  for lib in $needed; do
    case $lib in
      libssl*|libcrypto*)
        echo "error: $exe links $lib dynamically; OpenSSL must be static" >&2
        status=1 ;;
      libc.so.6|libm.so.6|libdl.so.2|libpthread.so.0|librt.so.1|ld-linux*|libstdc++.so.6|libgcc_s.so.1) ;;
      libvulkan.so.1|libX11.so.6|libxcb.so.1) ;;  # from the host (Q-TAPEOUT-140)
      *)
        echo "error: $exe needs $lib, which is neither bundled nor provided by the host set" >&2
        status=1 ;;
    esac
  done
done
exit $status
