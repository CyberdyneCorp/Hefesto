// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Tool classes and the grant of a connection (capability agent-mcp-server
// "Tool classes and allowlist"; Q-AGENT-12). SAFETY's compute_grant returns
// a Grant: the opt-in's classes intersected with the project's
// `mcp-allowed-classes` and `--allow`, minus the denied tools.
//
// Owner: TOOLS root (m11-agent-mcp-server design D3).

#pragma once

#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>

namespace hefesto::mcp::tools {

enum class ToolClass : std::uint8_t { read, edit, run };

/// "read", "edit" or "run".
[[nodiscard]] std::string_view class_name(ToolClass cls) noexcept;
[[nodiscard]] std::optional<ToolClass> parse_class(std::string_view name) noexcept;

struct Grant {
  std::set<ToolClass> classes{ToolClass::read};  // enabling grants read only
  std::set<std::string, std::less<>> denied_tools;

  [[nodiscard]] bool has(ToolClass cls) const { return classes.contains(cls); }
  /// The class is granted and the tool is not denied.
  [[nodiscard]] bool allows(ToolClass cls, std::string_view tool) const {
    return has(cls) && !denied_tools.contains(tool);
  }

  [[nodiscard]] static Grant read_only() { return Grant{}; }
  [[nodiscard]] static Grant all() { return Grant{{ToolClass::read, ToolClass::edit, ToolClass::run}, {}}; }

  friend bool operator==(const Grant&, const Grant&) = default;
};

/// The granted classes as "read,edit,run" in that order ("" when none).
[[nodiscard]] std::string grant_text(const Grant& grant);

}  // namespace hefesto::mcp::tools
