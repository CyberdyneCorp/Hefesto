// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Supply hookup of block instances (capability digital-flow-mixed-signal
// "Supply hookup"; design D4, D7; Q-DIGITAL-15, -31, -34). Supply maps live
// in the parent cell's HEFESTO_BLOCK_SUPPLY property (codec in
// block/properties.hpp), holding only non-default entries; the supply check
// reports unconnected pins, pins on another net and shorts
// (DIGITAL-PLACE-004..006); PDN_MACRO_CONNECTIONS pairs power and ground
// pins by order with the fixed escape set; straps are straight
// (DIGITAL-PLACE-034 for a bend).
//
// Owner: PLACE.

#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/digital/block/properties.hpp"

namespace hefesto::db {
class CellDef;
}
namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::digital {

struct SupplyReport {
  std::vector<diag::Diagnostic> findings;
};

struct StrapRequest {
  std::string instance;
  std::string pin;
  std::string layer;
  std::string x;  // microns, decimal text
  std::string y;
};

[[nodiscard]] SupplyMaps read_supply_maps(const db::CellDef& parent);
[[nodiscard]] diag::Status write_supply_maps(editor::EditorState& editor, db::CellDef& parent,
                                             const SupplyMaps& maps);
[[nodiscard]] diag::Outcome<SupplyReport> supply_check(const editor::EditorState& editor, const db::CellDef& parent);
[[nodiscard]] std::vector<std::string> pdn_macro_connections(const editor::EditorState& editor,
                                                             const db::CellDef& parent);
[[nodiscard]] std::string escape_instance_regex(std::string_view instance);
[[nodiscard]] diag::Status draw_strap(editor::EditorState& editor, const StrapRequest& request);

}  // namespace hefesto::digital
