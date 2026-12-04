// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs of block import (tasks.md 4.1, 4.2, 4.10 replace them).
//
// Owner: IMPORT.

#include "hefesto/digital/block/import/import.hpp"

#include "hefesto/digital/not_implemented.hpp"

namespace hefesto::digital {

std::optional<std::string> infer_view(std::string_view /*filename*/) {
  return std::nullopt;
}

bool is_corner_view(std::string_view view) noexcept {
  return view == "lib" || view == "spef" || view == "sdf";
}

bool accepts_gzip(std::string_view view) noexcept {
  return view == "gds" || view == "lef" || view == "vh" || view == "lib" || view == "spef";
}

diag::Outcome<ImportPlan> plan_import(const ImportSource& /*source*/, const ProjectView& /*project*/,
                                      const Limits& /*limits*/) {
  return not_implemented("digital::plan_import");
}

diag::Status write_block(platform::FileSystem& /*fs*/, const ImportPlan& /*plan*/, const ImportProgress& /*progress*/) {
  return not_implemented("digital::write_block");
}

diag::Status commit_import(editor::EditorState& /*editor*/, const ImportPlan& /*plan*/,
                           const ImportProgress& /*progress*/) {
  return not_implemented("digital::commit_import");
}

ProjectView project_view(editor::EditorState& /*editor*/, platform::FileSystem& fs) {
  return ProjectView{fs, {}, {}, {}, 0, build_platform()};
}

}  // namespace hefesto::digital
