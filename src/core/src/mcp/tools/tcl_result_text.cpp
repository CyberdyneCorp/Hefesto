// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// tcl_result_text: the Tcl result string of a command value, through the
// binding's conversion (script/tcl/value_conversion.hpp; Q-AGENT-16).
//
// Owner: TOOLS root (m11-agent-mcp-server design D3).

#include "hefesto/mcp/tools/tcl_result_text.hpp"

#include <tcl.h>

#include <mutex>

#include "hefesto/script/tcl/value_conversion.hpp"

namespace hefesto::mcp::tools {

std::string tcl_result_text(const cmd::Value& value) {
  if (value.is_none()) {
    return {};
  }
  if (const auto* text = std::get_if<std::string>(&value.data())) {
    return *text;  // a string object's string form is the string itself
  }
  // Tcl's subsystems (the object allocator) must exist before an object is
  // made; Tcl_FindExecutable is idempotent and the script area calls it too.
  static std::once_flag once;
  std::call_once(once, [] { Tcl_FindExecutable(nullptr); });
  Tcl_Obj* object = script::to_tcl(value);
  Tcl_IncrRefCount(object);
  int length = 0;
  const char* bytes = Tcl_GetStringFromObj(object, &length);
  std::string result(bytes, static_cast<std::size_t>(length));
  Tcl_DecrRefCount(object);
  return result;
}

}  // namespace hefesto::mcp::tools
