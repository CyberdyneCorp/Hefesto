// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs of layers/ (openspec/changes/m13-tapeout-signoff tasks.md
// 2.1). grid_for() is the built-in table of Q-TAPEOUT-60 (STRUCT's off-grid
// item reads it in round 1); the rest answers CORE-NOTIMPL-011, `not-run`
// or nothing until LAYERS (tasks 8.2-8.4) replaces this file.
//
// Owner: LAYERS (scaffold stubs: SCAFFOLD).

#include <array>

#include "hefesto/tapeout/signoff/not_implemented.hpp"
#include "hefesto/tapeout/signoff/layers/layers.hpp"

namespace hefesto::tapeout::signoff {

diag::Outcome<std::vector<LayerPair>> read_lyp(gds::ByteSource& /*source*/, const LypLimits& /*limits*/) {
  return signoff::not_implemented("signoff read_lyp");
}

std::optional<std::int64_t> grid_for(std::string_view family) noexcept {
  constexpr std::array<std::string_view, 4> kFamilies = {"sky130", "gf180mcu", "ihp-sg13g2", "sg13cmos5l"};
  for (const auto known : kFamilies) {
    if (family == known) {
      return 5;
    }
  }
  return std::nullopt;
}

std::optional<std::string> lyp_path_for(std::string_view /*family*/, std::string_view /*variant*/) {
  return std::nullopt;
}

ItemResult check_layers(const StructureTable& /*records*/, const LayerLists& /*lists*/) {
  ItemResult item;
  item.id = "layers";
  item.result = Result::not_run;
  const auto error = signoff::not_implemented("signoff check_layers");
  item.messages.push_back(Message{error.code, error.text, std::nullopt});
  return item;
}

std::vector<ItemResult> export_findings(const ExportContext& /*context*/) {
  return {};
}

}  // namespace hefesto::tapeout::signoff
