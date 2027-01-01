// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// export_package (capability tapeout-shuttle-packages "Package layout
// templates", "Final layout assembly", "Generated companion views",
// "Submission readiness summary"; design D4, D7-D10). The order:
//   1. resolve the top, slot and metadata; check the target folder;
//   2. assemble through the ports and produce every file in memory (views,
//      black-box Verilog, metadata, copies); any error stops here and
//      nothing is written (exit status 2);
//   3. write each file through AtomicPackageWriter (cancellable between
//      files: a cancelled export leaves no manifest and no temporary file);
//   4. validate the written package and run sign-off on the written GDS,
//      read back from disk, through the sign-off port;
//   5. write MANIFEST.sha256 last, then the optional `.zip`;
//   6. build the readiness summary.
// Copy sources are looked up in the project folder, then in the target
// folder (a template clone's own file is kept, not rewritten); a missing
// required source stops the export, a missing optional one is skipped
// (Q-TAPEOUT-163). The Tiny Tapeout `info.yaml` is the target's, else the
// project's, else a generated one (Q-TAPEOUT-164).
//
// Owner: PACKAGE.

#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/gds/write/subtree.hpp"
#include "hefesto/tapeout/shuttle/package/fs/target.hpp"
#include "hefesto/tapeout/shuttle/package/validate/readiness.hpp"
#include "hefesto/tapeout/shuttle/ports/cancel.hpp"
#include "hefesto/tapeout/shuttle/ports/shuttle_ports.hpp"
#include "hefesto/tapeout/shuttle/profile/profile.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::tapeout::shuttle {

/// IHP repository options; empty members come from an existing
/// doc/info.json or the folder name `IHP__<abbrev><NNNN>`.
struct IhpOptions {
  std::string abbrev;
  std::string digits;
  std::string design_type;
};

/// The export stages reported to ExportRequest::progress, in order.
inline constexpr std::string_view kStageAssembly = "assembly";
inline constexpr std::string_view kStageViews = "views";
inline constexpr std::string_view kStageWriting = "writing";
inline constexpr std::string_view kStageSignoff = "sign-off";
inline constexpr std::string_view kStageArchive = "archive";

struct ExportRequest {
  ProgramProfile profile;
  std::string top;          // empty = the profile's top rule decides
  std::string design_cell;  // the user's cell when a port wraps it; empty = top (Q-TAPEOUT-157)
  std::string slot;         // slot or tiles name; empty = the metadata's, else the profile's first
  std::string option;       // identification option ("cob")
  std::optional<std::string> layout_format;  // "gds", "gds.gz", "oas" (Q-TAPEOUT-107)
  /// Metadata fields to set before writing (dotted key path, value).
  std::vector<std::pair<std::string, std::string>> metadata;
  IhpOptions ihp;
  std::filesystem::path folder;
  std::filesystem::path project_dir;  // copy sources and info.yaml; empty = none
  std::optional<std::filesystem::path> netlist;  // the IHP release netlist (copy source "netlist")
  std::optional<std::filesystem::path> zip;
  std::string pdk_variant;  // empty = the profile's first variant
  std::string pdk_pin;      // "<variant>@<hash>", for sign-off and doc/info.json pdk_version
  bool draft = false;
  ShuttlePorts ports;
  CancelToken cancel;
  /// How the layout writers read unavailable subcells (the command's
  /// gds::command_subtree_loader); empty: they cannot be read.
  gds::SubtreeLoader subtree;
  /// Called with each stage name (kStage*) as it starts; may be empty.
  std::function<void(std::string_view stage)> progress;
};

struct ExportResult {
  std::filesystem::path folder;
  std::string top;
  std::string slot;
  TargetKind target = TargetKind::empty;
  std::vector<std::string> files;  // relative paths written or kept, sorted
  std::string manifest_sha256;
  FillFreshness fill = FillFreshness::unknown;  // of the assembled layout, for the sign-off run
  std::vector<diag::Diagnostic> validation;
  std::vector<diag::Diagnostic> warnings;  // assembly, views, stale earlier files
  SignoffSummary signoff;
  Readiness readiness;
  std::vector<std::string> summary;  // summary_lines()
};

/// The profile's default top: a literal rule's first name, else
/// `top.default`; empty when the profile has none.
[[nodiscard]] std::string default_top(const ProgramProfile& profile);

/// The top an export of `request` uses: `top`, else default_top(), else
/// the Tiny Tapeout `info.yaml` `top_module` (the target's, else the
/// project's), else the IHP repository name of the target folder without
/// `IHP__`; empty when none is known.
[[nodiscard]] std::string proposed_top(const ExportRequest& request);

[[nodiscard]] diag::Outcome<ExportResult> export_package(const ExportRequest& request, editor::EditorState& editor);

}  // namespace hefesto::tapeout::shuttle
