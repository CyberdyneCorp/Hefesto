// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for MANIFEST.sha256 read back (capability
// tapeout-shuttle-packages, "Package layout templates" and "Package input
// limits"; openspec/changes/m13-tapeout-shuttle design.md D9, D12, D14,
// tasks.md 9.3). Every input is read under the 1 MiB / 16 384-line limits;
// when it reads, writing the same header and files must give a manifest
// that reads again to the same files in sorted order, and the .zip of a
// few of its paths must build deterministically. Seed: a manifest of the
// TAPEOUT-SHUTTLE-06 package layout.
//
// Owner: PACKAGE.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "fuzz_common.hpp"
#include "hefesto/tapeout/shuttle/package/archive/manifest.hpp"
#include "hefesto/tapeout/shuttle/package/archive/zip.hpp"

namespace {

namespace shuttle = hefesto::tapeout::shuttle;

void check(bool condition) {
  if (!condition) {
    std::abort();
  }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const auto text = hefesto::fuzz::as_text(data, size);
  const auto manifest = shuttle::read_manifest(text);
  if (!manifest.ok()) {
    return 0;
  }
  const auto written = shuttle::write_manifest(manifest.value().header, manifest.value().files);
  check(written.ok());
  shuttle::ManifestLimits wide;
  wide.max_bytes = std::size_t{4} << 20;
  wide.max_lines = 65536;
  const auto again = shuttle::read_manifest(written.value(), wide);
  check(again.ok());
  check(again.value().header == manifest.value().header);
  check(again.value().files.size() == manifest.value().files.size());
  check(std::is_sorted(again.value().files.begin(), again.value().files.end(),
                       [](const auto& a, const auto& b) { return a.path < b.path; }));
  std::vector<shuttle::ZipEntry> entries;
  for (std::size_t i = 0; i < std::min<std::size_t>(again.value().files.size(), 8); ++i) {
    entries.push_back(shuttle::ZipEntry{again.value().files[i].path, again.value().files[i].sha256});
  }
  const auto first = shuttle::build_zip(entries);
  std::reverse(entries.begin(), entries.end());
  const auto second = shuttle::build_zip(entries);
  check(first.ok() == second.ok());
  if (first.ok()) {
    check(first.value() == second.value());
  }
  return 0;
}
