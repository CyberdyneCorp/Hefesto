// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for MACROS entries of LibreLane configurations
// (capability digital-flow-block-import "Import sources", "Untrusted block
// views", "Block import input limits"; openspec/changes/m10-digital-flow
// design.md D17, tasks.md 14.1). The first byte picks the syntax (even:
// JSON, odd: the minimal YAML reader) and the second whether the entry is
// named; the rest is the configuration text, read under small Q-DIGITAL-18
// limits. Every resolved path must be absolute (`dir::` and relative paths
// under the configuration folder; a preprocessor expression is never
// resolved), and every warning must be DIGITAL-BLOCK-010. Seeds:
// corpus/fuzz_macros_entry/.
//
// Owner: IMPORT.

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "fuzz_common.hpp"
#include "hefesto/digital/block/import/macros.hpp"

namespace {

void check(bool condition) {
  if (!condition) {
    std::abort();
  }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  namespace digital = hefesto::digital;
  if (size < 2) {
    return 0;
  }
  const auto syntax = (data[0] & 1U) != 0 ? digital::ConfigSyntax::yaml : digital::ConfigSyntax::json;
  const std::string key = (data[1] & 1U) != 0 ? "spm" : "";
  digital::Limits limits;
  limits.config_bytes = 256 * 1024;
  limits.config_depth = 16;
  limits.config_keys = 4096;
  limits.macros_entries = 64;
  auto entry = digital::parse_macros_entry(hefesto::fuzz::as_text(data + 2, size - 2), syntax, "/cfg", key, limits);
  if (!entry.ok()) {
    return 0;
  }
  for (const auto& warning : entry.value().warnings) {
    check(warning.code == "DIGITAL-BLOCK-010");
  }
  // `dir::` and relative paths resolve under /cfg, absolute ones stay: a
  // skipped preprocessor expression never reaches the views.
  for (const auto& [view, paths] : entry.value().views) {
    for (const auto& path : paths) {
      check(path.is_absolute());
    }
  }
  return 0;
}
