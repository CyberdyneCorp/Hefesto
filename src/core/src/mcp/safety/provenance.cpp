// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The HEFESTO_agent provenance property (agent-mcp-server "Audit log and
// provenance").

#include "hefesto/mcp/safety/provenance.hpp"

#include "hefesto/db/property.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mcp/tools/call_context.hpp"
#include "hefesto/mcp/safety/audit_log.hpp"

namespace hefesto::mcp::safety {

namespace {

std::string encode(std::string_view text) {
  static constexpr char kHex[] = "0123456789ABCDEF";
  std::string out;
  for (const char c : text) {
    const auto u = static_cast<unsigned char>(c);
    const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' ||
                       c == '_' || c == '-';
    if (plain) {
      out += c;
    } else {
      out += '%';
      out += kHex[u >> 4U];
      out += kHex[u & 0x0FU];
    }
  }
  return out;
}

}  // namespace

std::string agent_property_value(std::string_view client, std::string_view session,
                                 std::chrono::system_clock::time_point time) {
  return "v1:client=" + encode(client) + ";session=" + encode(session) + ";time=" + AuditLog::utc_time(time) +
         ";provider=;model=";
}

std::vector<std::string> mark_agent_cells(db::CellLibrary& cells, const std::vector<std::string>& changed,
                                          std::string_view client, std::string_view session,
                                          std::chrono::system_clock::time_point time) {
  const std::string value = agent_property_value(client, session, time);
  std::vector<std::string> marked;
  for (const auto& name : changed) {
    db::CellDef* def = cells.find(name);
    if (def == nullptr) {
      continue;
    }
    static_cast<void>(db::change_property(*def, kAgentProperty, db::PropertyValue{value}));
    marked.push_back(name);
  }
  return marked;
}

ProvenanceHook agent_provenance_hook() {
  return [](tools::CallContext& context, const std::vector<std::string>& cells) {
    if (context.editor != nullptr) {
      static_cast<void>(mark_agent_cells(context.editor->cells, cells, context.client, context.session_id,
                                         std::chrono::system_clock::now()));
    }
  };
}

}  // namespace hefesto::mcp::safety
