// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stub (openspec/changes/m13-tapeout-shuttle tasks.md 2.2): answers
// CORE-NOTIMPL-011 until PACKAGE lands it.
//
// Owner: PACKAGE.

#include "hefesto/tapeout/shuttle/package/views/verilog.hpp"

#include "hefesto/tapeout/shuttle/not_implemented.hpp"

namespace hefesto::tapeout::shuttle {

diag::Outcome<VerilogText> write_verilog_blackbox(std::string_view /*module_name*/,
                                                  std::span<const LayoutPort> /*ports*/,
                                                  std::span<const std::string> /*template_order*/) {
  return not_implemented("shuttle::write_verilog_blackbox");
}

diag::Outcome<diag::Done> check_gl_power_pins(std::string_view /*netlist_text*/, std::string_view /*top*/,
                                              std::span<const PowerPin> /*pins*/) {
  return not_implemented("shuttle::check_gl_power_pins");
}

}  // namespace hefesto::tapeout::shuttle
