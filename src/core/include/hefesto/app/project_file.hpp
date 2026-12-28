// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `hefesto.project` file (capability hefesto-settings "Project files";
// PDK pin per hefesto-pdk-manager "Per-project version pinning"). Text with
// a deterministic key order so it diffs well. Extends the M0 project
// settings JSON (settings::ProjectSettings), which it embeds unchanged.
//
// Owner: PDK (openspec/changes/m1-core-viewer/design.md, D2).

#pragma once

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/settings/project_settings.hpp"

namespace hefesto::app {

inline constexpr std::string_view kProjectFileName = "hefesto.project";
/// Per-user state of a project, beside it and not meant for version control
/// (hefesto-settings "Project files"; Q-COLLAB-17).
inline constexpr std::string_view kWorkspaceFileName = ".hefesto/workspace.json";

struct PdkPin {
  std::string family;
  std::string variant;
  std::string version;                  // full 40-hex hash
  std::vector<std::string> libraries;

  friend bool operator==(const PdkPin&, const PdkPin&) = default;
};

/// "Global nets and power names" (hefesto-settings): an unset field leaves
/// the lower settings layer's value in place.
struct GlobalNets {
  std::optional<std::vector<std::string>> global_nets;  // `globalNets`, unique, exact
  std::optional<std::string> vdd;
  std::optional<std::string> gnd;
  std::optional<std::string> sub;

  friend bool operator==(const GlobalNets&, const GlobalNets&) = default;
};

/// Open documents and window layout: per-user state, stored in
/// `.hefesto/workspace.json`, never in `hefesto.project` (Q-COLLAB-17).
struct Workspace {
  std::vector<std::string> open_documents;
  std::string window_layout;  // opaque shell state (JSON text; empty = none)

  [[nodiscard]] bool empty() const noexcept { return open_documents.empty() && window_layout.empty(); }
  friend bool operator==(const Workspace&, const Workspace&) = default;
};

struct ProjectFile {
  std::optional<PdkPin> pdk;
  std::vector<std::string> cell_search_paths;      // relative to the project folder
  settings::ProjectSettings settings;              // the settings::setting_names() booleans
  std::map<std::string, std::string> extra_settings;  // other project-layer settings, sorted
  GlobalNets nets;                                 // "Global nets and power names"
  /// Read from `.hefesto/workspace.json`, or once from the `documents` and
  /// `windowLayout` keys of a project file written before Q-COLLAB-17.
  Workspace workspace;
  /// The project file still holds `documents` or `windowLayout`: the next
  /// save_project() leaves them out (the "Old project file migrated" scenario).
  bool legacy_workspace = false;

  friend bool operator==(const ProjectFile&, const ProjectFile&) = default;
};

/// The file text: JSON, keys in byte order, two-space indent, final newline,
/// so equal projects give identical bytes ("Project files": deterministic
/// key order). The workspace is never part of it. Shape:
///   {"cellSearchPaths":[...],"format":"hefesto.project",
///    "globalNets":{"globalNets":[...],"gnd":..,"sub":..,"vdd":..},
///    "pdk":{"family","libraries","variant","version"},
///    "settings":{"magic-compat":true,...,"<name>":"<value>"},
///    "version":1}
[[nodiscard]] std::string to_text(const ProjectFile& project);
/// Parses the file text; unknown top-level keys are ignored (newer
/// writers), malformed values fail with APP-PROJECT-001. The `documents`
/// and `windowLayout` keys of older files fill `workspace` and set
/// `legacy_workspace`.
[[nodiscard]] diag::Outcome<ProjectFile> parse_project(std::string_view text, std::string_view source_name = {});
/// Reads `hefesto.project` and, when present and well formed,
/// `.hefesto/workspace.json`, which wins over the older keys.
[[nodiscard]] diag::Outcome<ProjectFile> load_project(platform::FileSystem& fs, const platform::Path& folder);
/// Writes `hefesto.project` (never with the workspace) and, when the
/// workspace is not empty, `.hefesto/workspace.json` (Q-COLLAB-28): a
/// migrated list.
[[nodiscard]] diag::Status save_project(platform::FileSystem& fs, const platform::Path& folder,
                                        const ProjectFile& project);

/// The workspace file text: {"documents":[...],"format":"hefesto.workspace",
/// "version":1,"windowLayout":{...}}, keys in byte order, two-space indent,
/// final newline.
[[nodiscard]] std::string workspace_text(const Workspace& workspace);
/// Parses the workspace text; malformed values fail with APP-PROJECT-001.
[[nodiscard]] diag::Outcome<Workspace> parse_workspace(std::string_view text, std::string_view source_name = {});
/// Writes only `.hefesto/workspace.json`: opening, closing or arranging
/// windows never touches `hefesto.project`.
[[nodiscard]] diag::Status save_workspace(platform::FileSystem& fs, const platform::Path& folder,
                                          const Workspace& workspace);

}  // namespace hefesto::app
