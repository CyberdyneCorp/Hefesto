// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for the merge helper's conflict sidecar and the
// three-way merge (capability hefesto-collaboration-and-diff "Diff and merge
// input limits"; openspec/changes/m10-diff-collab task 13.1, design D7,
// D13). Input without a NUL byte is a sidecar: it is read back under the
// 16 MiB limit, and what reads is written and read again, which must give
// the same sidecar. Input with NUL bytes is three cell files (base, ours,
// theirs, split at the first two NULs): they are merged with the tiny test
// technology in both magic-compat modes, and the merge's conflicts take the
// sidecar's round trip too. The rectangle limit is lowered as a resource
// cap (the default is Q-COLLAB-21's).

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string>
#include <string_view>

#include "hefesto/collab/merge/merge.hpp"
#include "hefesto/collab/merge/sidecar.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tech/loader.hpp"

namespace {

namespace collab = hefesto::collab;

const hefesto::tech::Technology* tiny() {
  static const std::shared_ptr<const hefesto::tech::Technology> tech = [] {
    hefesto::platform::LocalFileSystem fs;
    hefesto::diag::CollectingSink sink;
    auto loaded = hefesto::tech::load_technology(fs, std::string{HEFESTO_SOURCE_DIR} + "/tests/data/tech/tiny.tech",
                                                 hefesto::tech::LoadOptions{}, sink);
    return loaded.ok() ? loaded.value() : nullptr;
  }();
  return tech.get();
}

// A sidecar Hefesto writes must read back, and from then on round-trip
// unchanged (the first write may replace ill-formed UTF-8 in record text).
void round_trip(const collab::Sidecar& sidecar) {
  const auto once = collab::parse_sidecar(collab::to_sidecar_json(sidecar), collab::Limits{});
  if (!once.ok()) {
    std::abort();
  }
  const auto twice = collab::parse_sidecar(collab::to_sidecar_json(once.value()), collab::Limits{});
  if (!twice.ok() || !(twice.value() == once.value())) {
    std::abort();
  }
}

void fuzz_sidecar(std::string_view text) {
  const auto read = collab::parse_sidecar(text, collab::Limits{});
  if (read.ok()) {
    round_trip(read.value());
  }
}

void fuzz_merge(std::string_view input) {
  const std::size_t first = input.find('\0');
  const std::size_t second = input.find('\0', first + 1);
  const std::string_view base = input.substr(0, first);
  const std::string_view ours =
      input.substr(first + 1, second == std::string_view::npos ? std::string_view::npos : second - first - 1);
  const std::string_view theirs = second == std::string_view::npos ? base : input.substr(second + 1);
  collab::MergeOptions options;
  options.cell = "top";
  options.limits.rects_per_cell = std::uint64_t{1} << 12U;
  for (const bool compat : {true, false}) {
    options.magic_compat = compat;
    const auto merged = collab::merge3(base, ours, theirs, tiny(), options);
    if (merged.ok()) {
      round_trip(collab::Sidecar{"top", merged.value().scale, merged.value().conflicts});
    }
  }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const std::string_view input{reinterpret_cast<const char*>(data), size};
  if (input.find('\0') == std::string_view::npos) {
    fuzz_sidecar(input);
  } else {
    fuzz_merge(input);
  }
  return 0;
}
