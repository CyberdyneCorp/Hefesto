// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The checklist profile (capability tapeout-signoff-checklist "Checklist
// profiles", "KLayout deck invocation and report import" for the `-rd`
// rules, "Sign-off input safety and limits"; openspec/changes/
// m13-tapeout-signoff/design.md D4, Q-TAPEOUT-65, Q-TAPEOUT-61, Q-TAPEOUT-63).
//
// Interim type (Q-TAPEOUT-65, following Q-TAPEOUT-27): the program profile
// model belongs to m13-tapeout-shuttle (hefesto/tapeout/shuttle/profile/
// profile.hpp). Until that header is on main, ChecklistProfile holds only
// the fields the checklist reads, named as in the program profile JSON
// (`pdk`, `top`, `slots`, `layers`, `requires`, `checks`) plus the optional
// fields requested from the shuttle change (`manufacturing_grid_nm`, a
// check's `informational` categories, `seal_ring {marker_layer, cells}`,
// `pin_template`, `cell_names {max_length, prefix}`). A JSON file valid for
// one is valid for the other; unknown keys are ignored, as the shuttle
// reader does. Once the shuttle header is on main this header gains
// `from_program_profile(const shuttle::ProgramProfile&)`; INTEGRATION
// retires the interim reader at the M13 exit.
//
// JSON layout of a check (one element of `checks`, in run order):
//   {"id": "magic-drc", "title": "Magic DRC (full style)",
//    "category": "drc", "severity": "blocking"|"warning",
//    "program_name": "magic_drc", "waivable": true, "optional": false,
//    "external": "<link>", "deck": "libs.tech/klayout/drc/x.drc",
//    "variables": {"name": "value"}, "informational": ["cat.path"]}
// Only `id` is required; the other fields default from the default-order
// table (run/order.hpp) for the stable ids, and `deck`/`variables`/
// `informational` make up the item's DeckSpec.
//
// Contract: published in round 1 for STRUCT, LAYERS, ENGINE, KLAYOUT,
// PROVIDERS, PINS and WAIVE. After the round-1 push it changes only
// additively.
//
// Owner: MODEL.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/gds/stream/io.hpp"
#include "hefesto/tapeout/signoff/model/types.hpp"

namespace hefesto::tapeout::signoff {

/// A KLayout deck item's invocation data (Q-TAPEOUT-61, -62).
struct DeckSpec {
  std::string deck_path;  // relative to the pinned PDK root
  /// The profile's `-rd` variables in file order. Names match
  /// [A-Za-z_][A-Za-z0-9_]*, values hold no NUL or newline, and `input`,
  /// `report`, `topcell` are reserved (load_profile refuses them).
  std::vector<std::pair<std::string, std::string>> variables;
  /// `.lyrdb` category paths reported without failing the item.
  std::vector<std::string> informational;
  friend bool operator==(const DeckSpec&, const DeckSpec&) = default;
};

/// One checklist item of a profile.
struct ItemSpec {
  std::string id;  // stable id, `klayout:<deck-id>` for a deck item
  std::string title;
  Category category = Category::structure;
  Severity severity = Severity::blocking;
  std::string program_name;
  bool waivable = true;
  bool optional = false;
  std::string external;          // link to the program's own check, if any
  std::optional<DeckSpec> deck;  // set for KLayout deck items
  friend bool operator==(const ItemSpec&, const ItemSpec&) = default;
};

/// `pdk`: the family and allowed variants.
struct PdkRule {
  std::string family;
  std::vector<std::string> variants;
  std::optional<std::string> version_hash;
  std::optional<std::string> min_version_hash;
  friend bool operator==(const PdkRule&, const PdkRule&) = default;
};

/// One element of `slots`: a die area in µm.
struct Slot {
  std::string name;
  double width_um = 0;
  double height_um = 0;
  std::string generator;  // a generator rule instead of a fixed size (e.g. "waferspace")
  friend bool operator==(const Slot&, const Slot&) = default;
};

/// `top`: one of the three naming rules, or none (generic profiles).
struct TopRule {
  std::optional<std::string> literal;
  std::optional<std::string> pattern;  // glob, e.g. tt_um_*
  bool equals_file_stem = false;
  std::optional<std::string> from_field;
  friend bool operator==(const TopRule&, const TopRule&) = default;
};

/// `layers`: names or "layer/datatype" strings, resolved through the PDK
/// `.lyp` by LAYERS.
struct LayerRules {
  std::vector<std::string> valid;
  std::vector<std::string> forbidden;
  std::string boundary;
  std::vector<std::string> pin_layers;
  std::vector<std::string> power_pins;
  friend bool operator==(const LayerRules&, const LayerRules&) = default;
};

/// `requires`.
struct Requirements {
  bool seal_ring = false;
  bool fill = false;
  bool lvs = false;
  bool origin_zero = false;
  bool dbu_0_001 = false;
  std::string seal_ring_cell;  // name pattern (Q-TAPEOUT-26)
  std::string fill_cell;       // name pattern (Q-TAPEOUT-26)
  friend bool operator==(const Requirements&, const Requirements&) = default;
};

/// Optional `seal_ring` (requested from the shuttle change).
struct SealRingSpec {
  std::optional<LayerPair> marker_layer;  // e.g. gf180mcu GUARD_RING_MK 167/5
  std::vector<std::string> cells;         // extra recipe top-cell names
  friend bool operator==(const SealRingSpec&, const SealRingSpec&) = default;
};

/// Optional `cell_names` (requested from the shuttle change): the classic
/// 32-character limit and the submission-unique prefix rule.
struct CellNameRules {
  std::optional<std::uint32_t> max_length;  // 32 for the classic GDS limit
  /// "top" for `<top>_`, any other text for that literal prefix; unset: no prefix rule.
  std::optional<std::string> prefix;
  friend bool operator==(const CellNameRules&, const CellNameRules&) = default;
};

/// The interim checklist profile (Q-TAPEOUT-65).
struct ChecklistProfile {
  std::string id;
  std::uint32_t version = 0;
  std::string title;
  PdkRule pdk;
  std::vector<Slot> slots;
  TopRule top;
  LayerRules layers;
  Requirements requirements;  // JSON key `requires`
  std::vector<ItemSpec> checks;  // run order
  std::optional<std::int64_t> manufacturing_grid_nm;
  std::optional<SealRingSpec> seal_ring;
  std::optional<std::string> pin_template;  // DEF path, relative to the PDK or program template
  std::optional<CellNameRules> cell_names;
  friend bool operator==(const ChecklistProfile&, const ChecklistProfile&) = default;
};

/// Input limits of a profile file (Q-TAPEOUT-63).
struct ProfileLimits {
  std::size_t max_bytes = std::size_t{4} << 20U;  // 4 MiB
};

/// The `-rd` names a profile may not set (Q-TAPEOUT-61).
inline constexpr std::string_view kReservedDeckVariables[] = {"input", "report", "topcell"};

/// True when `name` matches [A-Za-z_][A-Za-z0-9_]*.
[[nodiscard]] bool is_valid_variable_name(std::string_view name) noexcept;
/// True when `value` holds no NUL, CR or LF.
[[nodiscard]] bool is_valid_variable_value(std::string_view value) noexcept;

/// The built-in generic profile of a PDK family (`sky130`, `gf180mcu`,
/// `ihp-sg13g2`), from the data embedded at configure time
/// (assets/tapeout/signoff/profiles/generic-<family>.json); nullopt for any
/// other family.
[[nodiscard]] std::optional<ChecklistProfile> generic_profile(std::string_view family);

/// The ids of the generic profiles, sorted.
[[nodiscard]] std::vector<std::string> generic_profile_ids();

/// Reads and validates a profile from JSON bytes. Refused, with the code
/// of the failure: over `limits.max_bytes` (TAPEOUT-SIGNOFF-002), not JSON
/// (-003), a schema error (-004), a reserved `-rd` name (-005), an invalid
/// `-rd` name or value (-006), or a failure of validate().
[[nodiscard]] diag::Outcome<ChecklistProfile> load_profile(gds::ByteSource& source, const ProfileLimits& limits = {});
/// load_profile() over text already in memory.
[[nodiscard]] diag::Outcome<ChecklistProfile> parse_profile(std::string_view json, const ProfileLimits& limits = {});

/// The semantic checks of a profile: a non-empty id, a family, unique check
/// ids, deck items with a deck path, the `-rd` rules (TAPEOUT-SIGNOFF-004..007).
[[nodiscard]] diag::Status validate(const ChecklistProfile& profile);

}  // namespace hefesto::tapeout::signoff
