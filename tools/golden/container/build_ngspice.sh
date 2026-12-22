#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# The ngspice and OpenVAF step of the golden capture image (Q-SIM-23 (a); openspec/changes/
# m9-lvs-simulation design D19, task 3.2):
#
#   build_ngspice.sh <wrapper dir> <prefix> <version> <openvaf repo> <openvaf commit> <openvaf tag>
#
# <wrapper dir> is container/ngspice, the build context's copy of third_party/ngspice (pin.json,
# patches/series, the CMake wrapper). It builds the pinned ngspice-47 with the Hefesto patch series
# and the spec's feature table exactly as libngspice-hefesto is built, as the `ngspice` executable
# and the shared library, installs both under <prefix>, and checks that the executable reports
# <version> (<release>-hefesto<n>). The manifest and the source archive go to
# <prefix>/share/ngspice/. Then OpenVAF-reloaded (build-time tool only) is built from source at
# <openvaf commit> (verified after checkout) with the snapshot's rustc and LLVM 18, as the ngspice.yml
# `openvaf` job builds it, and installed as <prefix>/bin/openvaf-r. Its version line must name
# <openvaf tag> and the commit, as the withdrawn upstream binary did (`OpenVAF-Reloaded 20260616-0-g44cfee3b`).
set -euo pipefail

wrapper=$1 prefix=$2 version=$3 openvaf_repo=$4 openvaf_commit=$5 openvaf_tag=$6
build=/opt/src/hefesto-ngspice-build

apt-get -o Acquire::Check-Valid-Until=false update
apt-get install -y --no-install-recommends cmake ninja-build patch rustc cargo llvm-18-dev clang-18 libzstd-dev
rm -rf /var/lib/apt/lists/*

cmake -S "${wrapper}" -B "${build}" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DHEFESTO_NGSPICE_EXECUTABLE=ON -DCMAKE_INSTALL_PREFIX="${prefix}" \
    -DFETCHCONTENT_BASE_DIR=/opt/src/hefesto-ngspice-deps
cmake --build "${build}" -j"$(nproc)"
cmake --build "${build}" --target ngspice_hefesto_source_archive
cmake --install "${build}"
install -m 0644 "${build}"/ngspice-hefesto-*-src.tar.gz "${prefix}/share/ngspice/"
ldconfig

python3 -I "${wrapper}/tools/ngspice_manifest.py" check --manifest "${prefix}/share/ngspice/ngspice-manifest.json"
"${prefix}/bin/ngspice" -v | tee /tmp/ngspice-version.txt
grep -q "ngspice-${version} " /tmp/ngspice-version.txt
test -f "${prefix}/lib/libngspice-hefesto.so"
rm -f /tmp/ngspice-version.txt
echo "hefesto-golden: ngspice ${version}"

# OpenVAF-reloaded at the pinned commit. The tag is fetched too, so that `git describe` (openvaf-driver's
# build.rs) gives the release's version string; core.abbrev=8 matches the upstream binary's spelling.
# LLVM 18's bin directory is first on PATH: the `target` crate's build script runs `clang` (as the
# ngspice.yml job does with LLVM_BIN).
src=/opt/src/openvaf
fetch_commit "${src}" "${openvaf_repo}" "${openvaf_commit}"
git -C "${src}" fetch -q --depth 1 origin "refs/tags/${openvaf_tag}:refs/tags/${openvaf_tag}"
test "$(git -C "${src}" rev-parse "${openvaf_tag}^{commit}")" = "${openvaf_commit}"
git -C "${src}" config core.abbrev 8
(cd "${src}" && PATH="/usr/lib/llvm-18/bin:${PATH}" CARGO_HOME=/tmp/cargo-home LLVM_SYS_181_PREFIX=/usr/lib/llvm-18 \
    cargo build --release --locked --features llvm18 -j"$(nproc)")
install -s -m 0755 "${src}/target/release/openvaf-r" "${prefix}/bin/openvaf-r"
rm -rf "${src}" /tmp/cargo-home
"${prefix}/bin/openvaf-r" --version | head -n 1 | tee /tmp/openvaf-version.txt
grep -qx "OpenVAF-Reloaded ${openvaf_tag#_}-0-g${openvaf_commit:0:8}" /tmp/openvaf-version.txt
rm -f /tmp/openvaf-version.txt
rm -rf "${build}"
