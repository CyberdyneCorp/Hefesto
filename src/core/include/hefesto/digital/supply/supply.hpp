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

#include <optional>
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

// --- PLACE additions (round 1) ------------------------------------------------

/// The supply pins of block cell `block` in LEF (port index) order.
struct BlockSupplyPins {
  std::vector<std::string> power;   // USE POWER
  std::vector<std::string> ground;  // USE GROUND
};
[[nodiscard]] BlockSupplyPins block_supply_pins(const db::CellDef& block);

/// The effective map of instance `instance` of `parent`: every supply pin of
/// its block, mapped by HEFESTO_BLOCK_SUPPLY or, by default, to the parent
/// net of the pin's name. Empty when `instance` is not a block instance.
[[nodiscard]] SupplyMap effective_supply_map(const db::CellDef& parent, std::string_view instance);

/// Sets pins of one instance (`block supply map <instance> <pin> <net> ...`):
/// unknown pins are refused (DIGITAL-BLOCK-005 naming the pin); entries
/// equal to the default are dropped from the property.
[[nodiscard]] diag::Status set_supply_pins(editor::EditorState& editor, db::CellDef& parent, std::string_view instance,
                                           const SupplyMap& pins);

/// Instance renamed / deleted in `parent`: the property follows in the same
/// undo step (the caller's command). Nothing when the instance had no entry.
/// Commands need not call these: the H6 observer (install_supply_hooks)
/// does the same for every rename and removal.
[[nodiscard]] diag::Status rename_supply_instance(editor::EditorState& editor, db::CellDef& parent,
                                                  std::string_view old_name, std::string_view new_name);
[[nodiscard]] diag::Status drop_supply_instance(editor::EditorState& editor, db::CellDef& parent,
                                                std::string_view instance);

/// At cell load: drops the entries of instances `parent` no longer has (no
/// use of that name) and returns the information note naming them (nullopt
/// when none was stale). The H6 observer runs it after every `.mag` read.
[[nodiscard]] std::optional<diag::Diagnostic> prune_supply_maps(db::CellDef& parent);

/// Registers the supply maps' hook H6 observer (idempotent): an instance
/// renamed or removed by any command moves or drops its HEFESTO_BLOCK_SUPPLY
/// entry in the same undo step, in both magic-compat modes, and a `.mag`
/// read prunes the entries of missing instances with an information note.
void install_supply_hooks();

/// PDN_MACRO_CONNECTIONS entries and the DIGITAL-PLACE-031 warnings.
struct PdnOutput {
  std::vector<std::string> entries;
  std::vector<diag::Diagnostic> warnings;
};
[[nodiscard]] PdnOutput pdn_output(const editor::EditorState& editor, const db::CellDef& parent);

/// A drawn strap: its box (parent coordinates) and the DRC report of the
/// box after drawing (one diagnostic per why group).
struct StrapOutcome {
  db::Rect area;
  std::vector<diag::Diagnostic> drc;
};
/// draw_strap with its outcome: the strap is painted on the edit cell as
/// one edit of the command's undo step, then the strap box is DRC-checked.
[[nodiscard]] diag::Outcome<StrapOutcome> run_strap(editor::EditorState& editor, const StrapRequest& request);

}  // namespace hefesto::digital
