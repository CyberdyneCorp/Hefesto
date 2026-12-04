// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The compiled rule table of Q-AGENT-2 (capability agent-mcp-server,
// requirement "Tool catalogue", `tech_rules`; resource `hefesto://tech/rules`;
// capability agent-architecture "Grounding context"): the loaded DRC style
// read back as one row per layer and rule kind.
//
//   - width:     the minimum width of a layer (DRCGetDefaultLayerWidth's rule);
//   - spacing:   the minimum spacing of a layer to the layers named in
//                `other` (the layer itself for a self spacing);
//   - enclosure: the distance by which the layers in `other` must surround
//                `layer`;
//   - area:      the minimum area of a layer (value in µm²);
//   - every other primitive rule by its kind (maxwidth, rect_only, angles,
//     offgrid, edge, conditional), with its layers, value and why-text.
//
// Values are exact decimals in microns (µm² for areas) from the internal
// units of the rule set (exact_microns), never through a double. One
// function serves the tool and the resource (design D11).
//
// Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server design D3, D9).

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cmd/coordinates.hpp"
#include "hefesto/tech/types.hpp"

namespace hefesto::tech {
class Technology;
}

namespace hefesto::drc {
class RuleSet;
}

namespace hefesto::mcp::read {

struct RuleRow {
  std::string kind;   // width, spacing, enclosure, area, maxwidth, rect_only, angles, offgrid, edge, conditional
  std::string layer;  // the layer the rule is about
  std::string other;  // the second layer list (spacing, enclosure, edge), else empty
  std::int64_t value_iu = 0;  // internal units (internal units squared for an area)
  std::string why;            // the rule's why-text as written in the tech file

  friend bool operator==(const RuleRow&, const RuleRow&) = default;
};

struct RuleTable {
  std::string style;  // the DRC style name
  std::vector<RuleRow> rows;
};

/// The rule table of `rules` over `technology`. `layers` (resolved types)
/// restricts the rows to rules whose `layer` is one of them; empty: all.
[[nodiscard]] RuleTable compile_rule_table(const drc::RuleSet& rules, const tech::Technology& technology,
                                           std::span<const tech::TileType> layers = {});

/// `value` internal units (squared when `area`) as an exact decimal number of
/// microns (µm²), from the CIF output scale of `units` (µm per internal unit
/// = s / (100 e)). Nullopt when the technology has no output style (no
/// micron scale) or the value has no finite decimal form.
[[nodiscard]] std::optional<std::string> exact_microns(std::int64_t value, const cmd::CoordinateUnits& units,
                                                       bool area = false);

/// The table as TSV: a header line `kind\tlayer\tother\tvalue_um\twhy`, then
/// one line per row; the value is exact_microns() or, without a micron
/// scale, the internal value followed by `i`.
[[nodiscard]] std::string rule_table_tsv(const RuleTable& table, const cmd::CoordinateUnits& units);

}  // namespace hefesto::mcp::read
