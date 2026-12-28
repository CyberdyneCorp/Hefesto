// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for the layout diff's snapshot reader and engine
// (capability hefesto-collaboration-and-diff "Diff and merge input limits";
// openspec/changes/m10-diff-collab task 13.1, design D13). The input is two
// cell files separated by the first NUL byte (one file compared with
// itself when there is none). Both are read in both magic-compat modes and
// compared at cell and flat scope (each side's children are the other
// side's top, so circular uses and missing children are reached), and the
// report is rendered as JSON and text. The limits are lowered as resource
// caps (the defaults are Q-COLLAB-21's).

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "hefesto/collab/diff/diff.hpp"
#include "hefesto/collab/report/report.hpp"

namespace {

namespace collab = hefesto::collab;

collab::Side side(std::string text, const std::string& other) {
  collab::Side s;
  s.label = "fuzz";
  s.cell = "top";
  s.top = collab::SideCell{std::move(text), {}};
  s.resolve = [other](const std::string&, const collab::UseRec&) -> std::optional<collab::SideCell> {
    return collab::SideCell{other, {}};
  };
  return s;
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const std::string_view input{reinterpret_cast<const char*>(data), size};
  const std::size_t nul = input.find('\0');
  const std::string a{input.substr(0, nul)};
  const std::string b{nul == std::string_view::npos ? input : input.substr(nul + 1)};
  collab::DiffOptions options;
  options.limits.rects_per_cell = std::uint64_t{1} << 14U;
  options.limits.changes_per_category = std::uint64_t{1} << 12U;
  options.limits.regions = std::uint64_t{1} << 12U;
  options.limits.hier_cells = 64;
  for (const bool compat : {true, false}) {
    for (const collab::Scope scope : {collab::Scope::cell, collab::Scope::flat}) {
      options.magic_compat = compat;
      options.scope = scope;
      const auto report = collab::diff(side(a, b), side(b, a), options);
      if (report) {
        (void)collab::to_json(*report);
        (void)collab::to_text(*report);
      }
    }
  }
  return 0;
}
