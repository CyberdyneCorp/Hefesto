// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Cross-probing from an LVS result (capability lvs-command "Cross-probing",
// "Result browser"; schematic-simulation-integration "Schematic to layout
// cross-probing"; design D16). Core only: it returns the layout and
// schematic places of a net or device and of its matched partner; the
// desktop shell draws them with the highlight layer (task 17.2).
//
// - find_partner(): the matched partner of a net or device of one pair,
//   from PairReport::net_pairs / device_pairs (and the pin table for pins).
// - probe(): the places of an object and of its partner through the two
//   sides' name maps. A hierarchical name with flattening prefixes
//   (`/x1/n3`, `inv:1/n3`) is resolved instance by instance through the
//   subcircuit calls of the map, so the layout use path of `x1` comes
//   first. A device merged by reduction gives the places of every original
//   device. No layout place: LVS-CMD-011 `no layout counterpart`.
//
// Added in M9 R9 (LVSCMD); ObjectRef and LayoutRef moved here from
// commands.hpp, which includes this header (source compatible).
//
// Owner: LVSCMD (implementation team of the LVS clean room, design D2).

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/netlist/name_map.hpp"

namespace hefesto::lvs {

struct LvsResult;  // hefesto/lvs/hier/run.hpp

/// An object of a structured result to cross-probe from.
struct ObjectRef {
  enum class Kind : std::uint8_t { net, device, pin };
  Kind kind = Kind::net;
  std::size_t pair = 0;  // index in LvsResult::pairs
  int circuit = 1;       // 1 or 2
  std::string name;
};

/// A place in the layout: the use path from `cell` (empty: the root cell of
/// the run's layout side) and a point on the object in the coordinates of
/// the innermost cell of that path. `cell` and `type` were added in M9 R9.
struct LayoutRef {
  std::vector<std::string> use_path;
  db::Point point;
  /// The cell the use path starts from: empty for the run's top cell, else
  /// the layout cell of a subcell pair.
  std::string cell;
  /// The tile type at `point` (the name map's), empty when unknown.
  std::string type;

  friend bool operator==(const LayoutRef&, const LayoutRef&) = default;
};

/// The matched partner of an object: the other circuit's cell of the pair
/// and the name there.
struct Partner {
  std::string cell;
  std::string name;

  friend bool operator==(const Partner&, const Partner&) = default;
};

/// Whether the device `db_name` of an LVS database (`<model>:<n>`,
/// `/<n>` or the netlist word itself) is the netlist device `map_name` of a
/// name map (`M1000`): equal names (exact or without case), or `map_name`
/// without its first letter equal to the part of `db_name` after its last
/// `:` (or its leading `/`), without case. `nfet:1000` and `/1000` match
/// `M1000`. Added in M9 R10 so the schematic side (SCHEM) shares the rule.
[[nodiscard]] bool device_name_matches(std::string_view map_name, std::string_view db_name);

/// The pair (index in LvsResult::reports) whose circuit-`circuit` cell is
/// `cell`; an empty `cell` names the top pair (the last one compared).
[[nodiscard]] std::optional<std::size_t> find_pair(const LvsResult& result, int circuit, std::string_view cell);

/// The partner of net, device or pin `name` of `cell` in circuit `circuit`
/// (1 or 2) in the other circuit; nullopt when the comparison matched it to
/// nothing. A device merged into another one finds the partner of the
/// device it was merged into. Names compare exactly, then without case.
/// SCHEM's LvsPartnerLookup (schem/sim/crossprobe.hpp) adapts this.
[[nodiscard]] std::optional<Partner> find_partner(const LvsResult& result, int circuit, ObjectRef::Kind kind,
                                                  std::string_view cell, std::string_view name);

/// What `lvs probe net|device <circuit> <name> [<cell>]` asks for.
struct ProbeRequest {
  ObjectRef::Kind kind = ObjectRef::Kind::net;
  int circuit = 1;
  std::string name;
  std::string cell;  // the pair's cell in `circuit`; empty: the top pair

  friend bool operator==(const ProbeRequest&, const ProbeRequest&) = default;
};

/// The places of a probed object and of its partner.
struct ProbeResult {
  ProbeRequest request;
  std::optional<Partner> partner;
  /// For a device: the original devices of the probed side (the device and
  /// those reduction merged into it); for a net: the net.
  std::vector<std::string> members;
  std::vector<LayoutRef> layout;
  std::vector<netlist::SchematicRef> schematic;
  /// `no schematic counterpart` when one side is a schematic and neither
  /// the object nor its partner has a schematic place; else empty.
  std::string note;
  /// The run's top layout cell, which a LayoutRef with an empty `cell`
  /// starts from: the top pair's cell of the probed circuit when its side
  /// is a layout, else of the other circuit; empty when neither side has
  /// layout places (M9 R9 review: the shell draws top-pair places only on
  /// that cell).
  std::string layout_top;

  friend bool operator==(const ProbeResult&, const ProbeResult&) = default;
};

/// The name maps of the run's two sides (nullptr for a netlist file).
struct ProbeMaps {
  const netlist::NameMap* first = nullptr;
  const netlist::NameMap* second = nullptr;
};

/// The places of `request` and of its partner. LVS-CMD-011 `no layout
/// counterpart` when no layout place and no schematic place is found (no
/// layout side, an object without a place); a schematic object without a
/// matched partner gives its schematic places with the note `no layout
/// counterpart` (M9 R10); LVS-CMD-002 for a pair or circuit that does not
/// exist.
[[nodiscard]] diag::Outcome<ProbeResult> probe(const LvsResult& result, const ProbeMaps& maps,
                                               const ProbeRequest& request);

/// Crafted-input limit (both netgen-compat modes, row R9-CMD-5): past this
/// many hierarchy levels of a probed name, the rest of the name is looked
/// up as a plain name only, so the probe normally fails with LVS-CMD-011
/// `no layout counterpart`.
inline constexpr std::size_t kMaxProbeLevels = 512;

}  // namespace hefesto::lvs
