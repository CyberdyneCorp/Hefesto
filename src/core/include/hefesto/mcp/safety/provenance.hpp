// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `HEFESTO_agent` provenance property (capability agent-mcp-server
// "Audit log and provenance"; capability hefesto-mag-extensions; Q-AGENT-27;
// design D12): after each call that changed cells, every changed cell gets
//   HEFESTO_agent = v1:client=<name>;session=<id>;time=<UTC>;provider=;model=
// through the recorded property API (db::change_property), inside the call's merged undo
// step (the property change is an undo event with magic-compat OFF, as
// every property change is). The provider and model stay empty: the server
// cannot know them. Names are percent-encoded outside [A-Za-z0-9._-] so the
// value is one word in a `.mag` `string` property.
//
// Owner: SAFETY (design D3).

#pragma once

#include <chrono>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/db/cell.hpp"
#include "hefesto/mcp/server/provenance.hpp"

namespace hefesto::mcp::safety {

inline constexpr std::string_view kAgentProperty = "HEFESTO_agent";

/// The property value (schema version v1).
[[nodiscard]] std::string agent_property_value(std::string_view client, std::string_view session,
                                               std::chrono::system_clock::time_point time);

/// Sets the property on every named cell of `cells` that exists; returns the
/// names it was set on.
std::vector<std::string> mark_agent_cells(db::CellLibrary& cells, const std::vector<std::string>& changed,
                                          std::string_view client, std::string_view session,
                                          std::chrono::system_clock::time_point time);

/// The server's provenance hook (SessionHost::provenance): marks the changed
/// cells of the call's editor session with the call's client and session.
[[nodiscard]] ProvenanceHook agent_provenance_hook();

}  // namespace hefesto::mcp::safety
