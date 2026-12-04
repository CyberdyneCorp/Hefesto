// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Block import (capability digital-flow-block-import "Import sources",
// "Block storage and manifest", "Untrusted block views", "Block import input
// limits", "Platform availability"; design D4, D6; Q-DIGITAL-5, -13, -17,
// -18). plan_import reads and checks a source and writes nothing;
// commit_import copies every view through the temporary folder
// `blocks/.<name>.tmp/` (byte-identical copies, hashes and sizes), writes the
// manifest, renames the folder to `blocks/<name>/` and loads the block. At an
// input limit, a refusal or a cancel nothing is left behind.
//
// Sources: a run's `final/` folder, one entry of a LibreLane configuration's
// MACROS dictionary (JSON, or YAML through the minimal mapping reader of
// block/import/macros.hpp until CONFIG 8.1 replaces it in R2), or loose
// files whose view is inferred from the extension and may be overridden.
//
// Owner: IMPORT.

#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/digital/block/manifest/manifest.hpp"
#include "hefesto/digital/limits.hpp"
#include "hefesto/digital/platform.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::digital {

enum class ImportKind : std::uint8_t { run_final, macro, files };

/// A loose file with the view the user chose for it (overrides inference).
struct ViewOverride {
  platform::Path path;
  std::string view;
  std::string corner;  // for corner-keyed views (lib, spef, sdf); "" = none
};

/// What to import ("Import sources").
struct ImportSource {
  ImportKind kind = ImportKind::files;
  /// run_final: the `final/` folder; macro: the configuration file.
  platform::Path path;
  /// macro: the MACROS entry key (the block name); "" = the only entry.
  std::string macro_key;
  /// files: the selected files (view inferred from the extension).
  std::vector<platform::Path> files;
  /// files: explicit views (`block import -view <file> <view id>`).
  std::vector<ViewOverride> overrides;
  /// The block name; "" = from the source (run design, MACROS key, LEF macro).
  std::string name;
  /// run_final: the run's LibreLane version and tag, when known.
  std::optional<std::string> librelane_version;
  std::optional<std::string> run_tag;
  /// Block update: an existing block of the same name is not a refusal.
  bool replace = false;
};

/// A MACROS `instances` placement, handed to PLACE as data.
struct MacroInstance {
  std::string name;
  std::string x;            // microns, as written
  std::string y;
  std::string orientation;  // as written (N, R0, MX, ...)

  friend bool operator==(const MacroInstance&, const MacroInstance&) = default;
};

/// One source file of a planned view.
struct PlannedFile {
  platform::Path source;
  std::string stored;  // path relative to the block folder
  std::string sha256;
  std::uint64_t bytes = 0;
};

/// One planned view: files, or files per corner key.
struct PlannedView {
  std::string id;
  bool cornered = false;
  std::vector<PlannedFile> files;
  std::map<std::string, std::vector<PlannedFile>> corners;
};

/// What the project offers import (the technology's PDK and grid).
struct ProjectView {
  platform::FileSystem& fs;
  platform::Path project;
  std::string pdk_name;               // "" = the project has no PDK
  std::string pdk_version;
  std::int64_t manufacturing_grid_nm = 0;  // 0 = unknown (no tolerance)
  HostPlatform platform = HostPlatform::desktop;
};

/// The result of planning: everything commit_import needs, nothing written.
struct ImportPlan {
  std::string name;
  platform::Path block_dir;  // blocks/<name>
  Manifest manifest;         // with hashes, sizes, checks
  std::map<std::string, PlannedView> views;
  std::vector<diag::Diagnostic> warnings;
  std::vector<MacroInstance> instances;
  bool abstract_only = false;
};

/// Called with the bytes copied so far and the total; returns false to cancel.
using ImportProgress = std::function<bool(std::uint64_t done, std::uint64_t total)>;

/// The view id of a file name by extension ("Import sources" table);
/// nullopt when none matches.
[[nodiscard]] std::optional<std::string> infer_view(std::string_view filename);
/// True for the views whose files are corner-keyed (lib, spef, sdf).
[[nodiscard]] bool is_corner_view(std::string_view view) noexcept;
/// True for the views gzip is accepted for (gds, lef, vh, lib, spef).
[[nodiscard]] bool accepts_gzip(std::string_view view) noexcept;

/// Reads and checks `source` (no file written). When the import is refused
/// and `refused_warnings` is set, the warnings gathered before the refusal
/// (for example the DIGITAL-BLOCK-010 skips behind DIGITAL-BLOCK-001) are
/// appended to it.
[[nodiscard]] diag::Outcome<ImportPlan> plan_import(const ImportSource& source, const ProjectView& project,
                                                    const Limits& limits,
                                                       std::vector<diag::Diagnostic>* refused_warnings = nullptr);
/// Copies the views through the temporary folder, writes the manifest,
/// renames the folder into place (no session change).
[[nodiscard]] diag::Status write_block(platform::FileSystem& fs, const ImportPlan& plan,
                                       const ImportProgress& progress = {});
/// write_block, then registers and loads the block in `editor`'s store.
[[nodiscard]] diag::Status commit_import(editor::EditorState& editor, const ImportPlan& plan,
                                         const ImportProgress& progress = {});

/// The project view of `editor`'s session over `fs` (PDK and grid from the
/// technology, the store's project folder and platform). The manufacturing
/// grid is placement_grid()'s (Q-DIGITAL-48).
[[nodiscard]] ProjectView project_view(editor::EditorState& editor, platform::FileSystem& fs);

/// The text of a view file, gzip inflated, stopping with DIGITAL-BLOCK-018
/// once it would pass `max` bytes (a small .gz may inflate without bound).
[[nodiscard]] diag::Outcome<std::string> read_view_text(platform::FileSystem& fs, const platform::Path& path,
                                                        std::uint64_t max);

}  // namespace hefesto::digital
