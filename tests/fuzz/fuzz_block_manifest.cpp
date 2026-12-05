// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for the block manifest `block.json` (capability
// digital-flow-block-import "Block storage and manifest", "Block import
// input limits"; openspec/changes/m10-digital-flow design.md D17, tasks.md
// 3.4). Every input is parsed under the Q-DIGITAL-18 manifest limits; when
// it parses, the writer's text must parse to the same manifest and write
// back byte-identical, and the lexical path check must accept every path.
// Seeds: hand-made manifests (corpus/fuzz_block_manifest/).
//
// Owner: BLOCK.

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "fuzz_common.hpp"
#include "hefesto/digital/block/manifest/manifest.hpp"

namespace {

void check(bool condition) {
  if (!condition) {
    std::abort();
  }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  namespace digital = hefesto::digital;
  digital::ManifestLimits limits;
  limits.manifest_bytes = 64 * 1024;
  auto parsed = digital::parse_manifest(hefesto::fuzz::as_text(data, size), limits);
  if (!parsed.ok()) {
    return 0;
  }
  const std::string text = digital::write_manifest(parsed.value());
  auto again = digital::parse_manifest(text, digital::ManifestLimits{});
  check(again.ok());
  check(again.value() == parsed.value());
  check(digital::write_manifest(again.value()) == text);
  for (const digital::ViewFile* file : parsed.value().all_files()) {
    check(digital::is_safe_relative_path(file->path));
  }
  return 0;
}
