// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Tool classes and grants (Q-AGENT-12).
//
// Owner: TOOLS root (m11-agent-mcp-server design D3).

#include "hefesto/mcp/tools/grant.hpp"

#include <array>

namespace hefesto::mcp::tools {

namespace {

constexpr std::array<std::string_view, 3> kNames = {"read", "edit", "run"};

}  // namespace

std::string_view class_name(ToolClass cls) noexcept {
  return kNames.at(static_cast<std::size_t>(cls));
}

std::optional<ToolClass> parse_class(std::string_view name) noexcept {
  for (std::size_t i = 0; i < kNames.size(); ++i) {
    if (kNames.at(i) == name) {
      return static_cast<ToolClass>(i);
    }
  }
  return std::nullopt;
}

std::string grant_text(const Grant& grant) {
  std::string text;
  for (const ToolClass cls : {ToolClass::read, ToolClass::edit, ToolClass::run}) {
    if (grant.has(cls)) {
      text += text.empty() ? "" : ",";
      text += class_name(cls);
    }
  }
  return text;
}

}  // namespace hefesto::mcp::tools
