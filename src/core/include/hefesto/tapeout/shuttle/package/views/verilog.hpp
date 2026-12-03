// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Companion Verilog views (capability tapeout-shuttle-packages "Generated
// companion views"; design D7; Q-TAPEOUT-29):
// - the black-box module `src/project.v`: ports in the program template's
//   order, buses collapsed, directions from the port `class`; a port with
//   no class is written `inout` with a warning; a bus with missing bits
//   stops the export;
// - the gate-level power-pin check of a user-supplied netlist (Caravel
//   `verilog/gl/<top>.v`), read with the LVS Verilog reader; never
//   synthesised.
//
// Owner: PACKAGE (scaffold stub by SCAFFOLD).

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/shuttle/profile/profile.hpp"

namespace hefesto::tapeout::shuttle {

enum class PortDirection : std::uint8_t { input, output, inout };

/// One layout port (label port) of the top: `name` may carry a bit index
/// ("ui_in[3]"); `direction` is empty when the port has no `class`.
struct LayoutPort {
  std::string name;
  std::optional<PortDirection> direction;
  bool power = false;  // one of the profile's power pins
};

/// Generated Verilog text and its warnings.
struct VerilogText {
  std::string text;
  std::vector<diag::Diagnostic> warnings;
};

/// The black-box module `module_name` with exactly `ports`; buses in
/// `template_order` first, in that order, then the rest by name.
[[nodiscard]] diag::Outcome<VerilogText> write_verilog_blackbox(std::string_view module_name,
                                                                std::span<const LayoutPort> ports,
                                                                std::span<const std::string> template_order);

/// Checks that module `top` of the gate-level netlist `netlist_text` has
/// every power pin of `pins`; the error names the missing pins.
[[nodiscard]] diag::Outcome<diag::Done> check_gl_power_pins(std::string_view netlist_text, std::string_view top,
                                                            std::span<const PowerPin> pins);

}  // namespace hefesto::tapeout::shuttle
