// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Opening a run's final layout (hefesto/digital/results/layout.hpp;
// digital-flow-results "Opening the final layout"). Native.
//
// Owner: RESULTS.

#include "hefesto/digital/results/layout.hpp"

#include <algorithm>
#include <set>

#include "hefesto/db/cell.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/gds/read/read.hpp"
#include "hefesto/pcell/framework/tcl_list.hpp"

namespace hefesto::digital::results {

namespace {

std::vector<platform::Path> files_with(platform::FileSystem& files, const platform::Path& dir,
                                       std::string_view suffix) {
  std::vector<platform::Path> out;
  auto listed = files.list(dir);
  if (!listed.ok()) {
    return out;
  }
  for (const platform::Path& p : listed.value()) {
    if (p.filename().string().ends_with(suffix)) {
      out.push_back(p);
    }
  }
  return out;  // sorted by the file system contract
}

// The only file, else `<design><suffix>`, else the first whose name starts with the design name.
std::optional<platform::Path> pick(const std::vector<platform::Path>& candidates, const std::string& design,
                                   std::string_view suffix) {
  if (candidates.size() == 1) {
    return candidates.front();
  }
  for (const platform::Path& p : candidates) {
    if (p.filename().string() == design + std::string{suffix}) {
      return p;
    }
  }
  for (const platform::Path& p : candidates) {
    if (p.filename().string().starts_with(design)) {
      return p;
    }
  }
  return std::nullopt;
}

std::set<std::string> cell_names(editor::EditorState& editor) {
  std::set<std::string> out;
  editor.cells.for_each([&out](db::CellDef& def) { out.insert(def.name()); });
  return out;
}

}  // namespace

FinalLayoutChoice choose_final_layout(platform::FileSystem& files, const RunResults& run) {
  FinalLayoutChoice choice;
  const platform::Path final_dir = run.run_dir / "final";
  const std::string design = run.summary.design == kUnknown ? std::string{} : run.summary.design;
  choice.gds = pick(files_with(files, final_dir / "gds", ".gds"), design, ".gds");
  choice.def = pick(files_with(files, final_dir / "def", ".def"), design, ".def");
  if (!files_with(files, final_dir / "mag", ".mag").empty()) {
    choice.mag_dir = final_dir / "mag";
  }
  choice.can_import_block = !files_with(files, final_dir / "lef", ".lef").empty();
  return choice;
}

LayoutComparison plan_layout_comparison(platform::FileSystem& files, const RunResults& baseline,
                                        const RunResults& other) {
  LayoutComparison out;
  std::vector<std::string> words{"diff", "-scope", "hier"};
  for (const RunResults* run : {&baseline, &other}) {
    const std::string design = run->summary.design == kUnknown ? std::string{} : run->summary.design;
    const auto cell = pick(files_with(files, run->run_dir / "final" / "mag", ".mag"), design, ".mag");
    if (!cell) {
      out.notice = "Run " + run->summary.tag + " has no layout of its design in final/mag/ to compare.";
      return out;
    }
    words.push_back(cell->generic_string());
  }
  out.command = pcell::merge_tcl_list(words);
  return out;
}

diag::Outcome<std::string> open_final_layout(editor::EditorState& editor, platform::FileSystem& files,
                                             const RunResults& run) {
  const FinalLayoutChoice choice = choose_final_layout(files, run);
  if (!choice.gds) {
    return diag::make(codes::kMalformedReport,
                      "Run " + run.summary.tag + " has no final layout in final/gds/ to open.");
  }
  const std::set<std::string> before = cell_names(editor);
  gds::GdsReadOptions options;
  options.stream_read = editor.mask.stream_read;
  options.stream_read.readonly = true;  // read-only vendor views
  options.settings = editor.mask.gds;
  options.rescale_allowed = editor.mask.rescale_allowed;
  options.warnings = editor.mask.warnings;
  options.typed_name = choice.gds->generic_string();
  options.files = &files;
  options.time_zone = editor.mask.time_zone;
  options.gds_file = choice.gds->generic_string();
  const cmd::CommandResult read = gds::read(editor, *choice.gds, options);
  if (!read.ok()) {
    std::string why;
    for (const diag::Diagnostic& d : read.diagnostics) {
      why += d.severity == diag::Severity::error ? "; " + d.code + ": " + d.text : std::string{};
    }
    return diag::make(codes::kMalformedReport, "The final layout " + choice.gds->generic_string() +
                                                   " could not be read" + why);
  }
  std::string top;
  editor.cells.for_each([&](db::CellDef& def) {
    if (!before.contains(def.name())) {
      def.flags().no_edit = true;  // read-only: closed without saving
      top = def.name() == run.summary.design || top.empty() ? def.name() : top;
    }
  });
  return top;
}

}  // namespace hefesto::digital::results
