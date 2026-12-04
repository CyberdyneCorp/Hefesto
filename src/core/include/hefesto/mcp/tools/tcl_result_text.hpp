// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The text of a tool result (capability agent-mcp-server "Tool results
// equal script results"; Q-AGENT-16): the Tcl result string a script would
// get from the same command value, produced by the conversion the Tcl
// binding uses (script/tcl/value_conversion.hpp: to_tcl, then Tcl's string
// form), so the first text block equals the script's result byte for byte.
//
// Tcl keeps per-thread data for the objects it makes: a thread other than
// the process's main thread that calls this must call
// script::release_thread_tcl_state() before it ends (the headless worker
// does).
//
// Owner: TOOLS root (m11-agent-mcp-server design D3).

#pragma once

#include <string>

#include "hefesto/cmd/value.hpp"

namespace hefesto::mcp::tools {

[[nodiscard]] std::string tcl_result_text(const cmd::Value& value);

}  // namespace hefesto::mcp::tools
