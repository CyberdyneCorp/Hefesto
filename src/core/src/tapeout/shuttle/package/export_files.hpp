// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The in-memory side of export_package (design D7-D9): the metadata file,
// the copied files and the generated views, produced before anything is
// written. Private to tapeout/shuttle/package.
//
// Owner: PACKAGE.

#pragma once

#include <string>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/shuttle/package/export.hpp"
#include "hefesto/tapeout/shuttle/package/fs/paths.hpp"

namespace hefesto::tapeout::shuttle::detail {

/// What the export resolved before producing files.
struct ExportPlan {
  std::string top;
  std::string slot;
  std::string design;  // the user's cell
  std::string metadata;  // the metadata file's bytes; empty when the profile has none
  Placeholders placeholders;
};

/// One package file: its bytes, or `keep` for a template clone's own copy.
struct PackageFile {
  std::string path;
  Generator generator = Generator::copy;
  std::string bytes;
  bool keep = false;
};

/// Resolves top, slot, metadata and placeholders; any error stops the
/// export before a file is written.
[[nodiscard]] diag::Outcome<ExportPlan> plan_export(const ExportRequest& request, editor::EditorState& editor);

/// The bytes of every planned file, in profile order; `assembled` is the
/// cell the layout views are written from. Warnings go to `warnings`.
[[nodiscard]] diag::Outcome<std::vector<PackageFile>> produce_files(const ExportRequest& request,
                                                                   const ExportPlan& plan,
                                                                   const std::vector<PlannedFile>& planned,
                                                                   const std::string& assembled,
                                                                   editor::EditorState& editor,
                                                                   std::vector<diag::Diagnostic>& warnings);

}  // namespace hefesto::tapeout::shuttle::detail
