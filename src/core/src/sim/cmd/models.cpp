// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The model lines the `sim` command gives a testbench with a PDK
// (simulation-netlist-preparation "Simulation model descriptor in the PDK
// store", "Model library resolution", Q-SIM-13; design D11 "Model
// descriptors"). Since M9 R7 they come from the bundled descriptor
// (ModelDescriptor::load, sim/deck/descriptor.cpp):
//   - sky130A/B: `.lib <root>/<variant>/libs.tech/combined/sky130.lib.spice <proc>`
//     (the continuous models, Q-SIMADV-2);
//   - gf180mcuC/D: `.include .../libs.tech/ngspice/design.ngspice`, then
//     `.lib .../sm141064.ngspice <mos>`;
//   - ihp-sg13g2 (sg13g2): `.lib .../libs.tech/ngspice/models/cornerMOSlv.lib <mos>`
//     (the OSDI modules are built into the worker, NGBUILD 5.2).
// M9 R14 (R14-SIM-3): an optional variable's `.lib` line (gf180mcu's `<res>`,
// sg13g2's `<res>`, `<cap>`, ...) when the prepared deck names a device its
// section defines (optional_model_lines_at).
// The section word is the corner's word of each always-used variable. The
// lines are written only when their files exist under one of the PDK roots,
// so a deck never names a library the PDK store does not hold; the root found
// becomes DeckContext::pdk_store (`.lib` files outside it are refused,
// SIM-DECK-016).
//
// Owner: SIMCMD.

#include <string>
#include <string_view>
#include <vector>

#include "hefesto/sim/deck/deck.hpp"
#include "sim/cmd/sim_command.hpp"

namespace hefesto::sim::cmdimpl {

std::vector<std::string> descriptor_model_lines(platform::FileSystem& files, std::string_view pdk,
                                                std::string_view corner, const std::vector<std::string>& roots,
                                                std::string& store) {
  const auto descriptor = ModelDescriptor::load(pdk);
  if (!descriptor.ok()) {
    return {};
  }
  for (const std::string& root : roots) {
    auto lines = model_lines_at(descriptor.value(), files, root, corner);
    if (!lines.empty()) {
      store = root;
      return lines;
    }
  }
  return {};
}

std::vector<OptionalModelLine> descriptor_optional_lines(platform::FileSystem& files, std::string_view pdk,
                                                         std::string_view corner, const std::string& store) {
  const auto descriptor = ModelDescriptor::load(pdk);
  if (!descriptor.ok() || store.empty()) {
    return {};
  }
  return optional_model_lines_at(descriptor.value(), files, store, corner);
}

}  // namespace hefesto::sim::cmdimpl
