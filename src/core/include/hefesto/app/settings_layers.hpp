// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Filling the settings layers (capability hefesto-settings "Layered
// settings resolution", "Project files", "Global nets and power names",
// "Magic startup-file compatibility", "Preference sync" export/import):
// built-in defaults, PDK and user startup-file settings, user preferences,
// project file and session overrides, and the hand-over of the effective
// compatibility settings to settings::ProjectSettings (the typed store that
// command handlers read through CommandContext::project()).
//
// Owner: PDK (openspec/changes/m1-core-viewer/design.md, D2).

#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/app/project_file.hpp"
#include "hefesto/app/settings_stack.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/settings/project_settings.hpp"

namespace hefesto::app {

// Setting names of "Global nets and power names" in the stack. `globalNets`
// holds the names separated by single spaces, in ascending byte order.
inline constexpr std::string_view kGlobalNets = "globalNets";
inline constexpr std::string_view kVdd = "vdd";
inline constexpr std::string_view kGnd = "gnd";
inline constexpr std::string_view kSub = "sub";
/// The PDK root chosen in the settings ("Install layout compatible with ciel", step 1).
inline constexpr std::string_view kPdkRoot = "pdk-root";
/// on/off: the automatic PDK update check (hefesto-pdk-manager "Updates"); built-in on.
inline constexpr std::string_view kPdkUpdateCheck = "pdk-update-check";

// agent-mcp-server (hook H2; Q-AGENT-11, -12, -27, -28). Project-layer names
// that may only narrow the MCP server: `mcp-disabled` (on/off; on refuses
// with MCP-SAFETY-003), `mcp-allowed-classes` (comma-separated subset of
// read, edit, run) and `confidential` (on/off; Q-AGENT-5). They are not
// typed project settings, so `setting` neither lists nor changes them.
inline constexpr std::string_view kMcpDisabled = "mcp-disabled";
inline constexpr std::string_view kMcpAllowedClasses = "mcp-allowed-classes";
inline constexpr std::string_view kConfidential = "confidential";
/// User-layer names (the preferences file only): `mcp-optins` is a JSON map
/// from canonical project path to the opt-in record, never read from any
/// other layer; `mcp-audit-retention-days` is the audit-log retention
/// (built-in 90).
inline constexpr std::string_view kMcpOptins = "mcp-optins";
inline constexpr std::string_view kMcpAuditRetentionDays = "mcp-audit-retention-days";
inline constexpr std::string_view kMcpAuditRetentionDefault = "90";

/// User-layer name (the preferences file only): the author written in the
/// review notes of EM and IR violations (capability
/// reliability-visualization "Review notes"; Q-RELIABILITY-42). Built-in
/// empty: a note then has no author. Read it with
/// reliability::review_author().
inline constexpr std::string_view kReviewAuthor = "reliability.review-author";

/// Built-in layer: the typed project settings at their defaults
/// (settings::setting_names(): the three compat settings on,
/// portable-netlist-paths off, script-strict off),
/// vdd `vdd!`, gnd `gnd!` (Magic's system startup file values), no globals,
/// pdk-update-check on, mcp-audit-retention-days 90, reliability.review-author
/// empty.
void install_builtin_defaults(SettingsStack& stack);

/// Project layer from a project file (typed settings as on/off, other
/// settings verbatim, the set fields of the global nets).
void apply_project(SettingsStack& stack, const ProjectFile& project);

/// Copies the effective value of each settings::setting_names() entry into
/// the typed project settings.
void apply_effective(const SettingsStack& stack, settings::ProjectSettings& typed);

/// User preferences file (export/import format): a flat JSON object of
/// string values, keys in byte order. A missing file is an empty layer;
/// a malformed one fails with APP-SETTINGS-001.
[[nodiscard]] diag::Status load_preferences(platform::FileSystem& fs, const platform::Path& path,
                                            SettingsStack& stack);
[[nodiscard]] diag::Status save_preferences(platform::FileSystem& fs, const platform::Path& path,
                                            const SettingsStack& stack);

}  // namespace hefesto::app
