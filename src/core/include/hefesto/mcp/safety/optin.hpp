// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The per-project opt-in of the MCP server, the granted classes and the
// start checks (capability agent-mcp-server "Disabled by default,
// per-project opt-in", "Tool classes and allowlist", "Confidential
// projects"; Q-AGENT-5, -11, -12, -28; openspec/changes/m11-agent-mcp-server
// design D12).
//
//   - The opt-in lives only in the user settings layer (the preferences
//     file), key `mcp-optins`: a JSON object from the project folder's
//     canonical path to one record. Nothing inside the project is ever read
//     for it; a record over 64 KiB or malformed counts as disabled, with a
//     warning.
//   - The project (any layer but the user's opt-in) may only narrow:
//     `mcp-disabled` on in any layer refuses (MCP-SAFETY-003);
//     `mcp-allowed-classes` in every layer that sets it is intersected;
//     `confidential` on in any layer makes the project confidential.
//   - grant = opt-in classes ∩ every `mcp-allowed-classes` ∩ `--allow`,
//     minus the denied tools. Enabling grants `read` only by default.
//
// Owner: SAFETY (design D3).

#pragma once

#include <cstddef>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/app/settings_stack.hpp"
#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/mcp/tools/grant.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::mcp::safety {

/// Q-AGENT-23: the largest opt-in record read (its JSON text).
inline constexpr std::size_t kMaxOptInRecord = std::size_t{64} << 10U;

/// One project's opt-in (design D4).
struct OptIn {
  bool enabled = false;
  std::set<tools::ToolClass> classes = {tools::ToolClass::read};
  std::set<std::string> denied_tools;
  bool approve_without_asking = false;  // desktop only
  bool confidential_ack = false;        // Q-AGENT-28

  friend bool operator==(const OptIn&, const OptIn&) = default;
};

/// An opt-in as read, with the warning of a malformed record.
struct LoadedOptIn {
  OptIn optin;  // disabled when there is no record or it is malformed
  std::optional<diag::Diagnostic> warning;
};

/// The key of a project in `mcp-optins`: the folder's canonical path (links
/// resolved), generic form. Falls back to the absolute normalized path when
/// the folder does not exist.
[[nodiscard]] std::string optin_key(const platform::Path& project);

/// The opt-in of `project_canonical` from the user layer of `stack` only.
[[nodiscard]] LoadedOptIn load_optin(const app::SettingsStack& stack, const platform::Path& project_canonical);

/// `optins` (the `mcp-optins` JSON text, empty for none) with the record of
/// `key` replaced by `optin`, or removed when `optin` is nullopt. A malformed
/// map is replaced by one holding only this record.
[[nodiscard]] std::string with_optin(std::string_view optins, std::string_view key, const std::optional<OptIn>& optin);

/// Reads the preferences file, replaces the record of `project_canonical`
/// (nullopt removes it) and writes the file back atomically; every other
/// user setting is kept.
[[nodiscard]] diag::Status save_optin(platform::FileSystem& fs, const platform::Path& preferences,
                                      const platform::Path& project_canonical, const std::optional<OptIn>& optin);

/// The record's JSON text (one line).
[[nodiscard]] std::string optin_to_json(const OptIn& optin);

/// The classes a comma-separated list names (`read,edit`); nullopt for an
/// unknown word or an empty list.
[[nodiscard]] std::optional<std::set<tools::ToolClass>> parse_class_list(std::string_view text);
/// `read,edit,run` order.
[[nodiscard]] std::string class_list(const std::set<tools::ToolClass>& classes);

/// The per-user `confidential` mark of the project's PDK (Q-AGENT-5,
/// Q-AGENT-63; task 9.6), known before any session starts.
struct PdkMark {
  std::optional<bool> marked;               // nullopt: the project names no PDK
  std::optional<diag::Diagnostic> warning;  // the marks setting is malformed or over 64 KiB
};

/// Whether one of `pdk_names` (the variant and family of the project's
/// `hefesto.project` PDK pin; empty for a folder without one) is marked
/// confidential in the user layer of `stack` (pdk::kConfidentialMarks; no
/// other layer is read). A malformed marks setting marks nothing and warns.
[[nodiscard]] PdkMark pdk_confidential_mark(const app::SettingsStack& stack, const std::vector<std::string>& pdk_names);

/// Confidential (Q-AGENT-5): `confidential` on in any settings layer, or the
/// PDK manager's per-user mark of the project's PDK (`pdk_mark`, see
/// pdk_confidential_mark(); nullopt when the project names no PDK).
[[nodiscard]] bool is_confidential(const app::SettingsStack& stack, std::optional<bool> pdk_mark = std::nullopt);

/// The granted classes and tools: opt-in classes ∩ every layer's
/// `mcp-allowed-classes` ∩ `allow_flag` (nullopt: all), minus the denied
/// tools. A malformed `mcp-allowed-classes` grants nothing.
[[nodiscard]] tools::Grant compute_grant(const OptIn& optin, const app::SettingsStack& stack,
                                         const std::optional<std::set<tools::ToolClass>>& allow_flag);

/// Whether the server may start: MCP-SAFETY-001 (not enabled),
/// MCP-SAFETY-003 (`mcp-disabled`, or nothing granted by the project's
/// `mcp-allowed-classes`), MCP-SAFETY-002 (confidential without the
/// acknowledgment). The diagnostic's text names the fixing command for
/// `project`.
[[nodiscard]] diag::Status check_start(const OptIn& optin, const app::SettingsStack& stack, bool confidential,
                                       const platform::Path& project);

}  // namespace hefesto::mcp::safety
