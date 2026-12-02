// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Items 7 and 8 (zero-area and off-grid geometry) and the record-based
// fill and seal ring presence of Q-TAPEOUT-64 (see
// hefesto/tapeout/signoff/structure/items.hpp).
//
// Seal ring recognition (tapeout-seal-ring "Seal ring recognition",
// Q-TAPEOUT-42): an instance in the top cell of a recipe top cell
// (advSeal_6um_gen, sealring_complete), of a cell in the profile's seal
// ring list or matching its seal_ring_cell pattern; or shapes on the
// marker layer (the profile's, else GUARD_RING_MK 167/5 on gf180mcu)
// anywhere in the top hierarchy. Fill presence: an instance in the top
// cell of `<top>_fill_pattern`, `<top>_fill` or the profile's fill_cell
// pattern; freshness is a warning until a fill provider reports it.
//
// Owner: STRUCT (openspec/changes/m13-tapeout-signoff design D3, D5, D6).

#include <algorithm>
#include <string>

#include "hefesto/tapeout/signoff/structure/items.hpp"
#include "hefesto/tapeout/signoff/structure/messages.hpp"
#include "items_internal.hpp"

namespace hefesto::tapeout::signoff::structure {

namespace {

std::string_view element_name(OffenderKind kind) {
  switch (kind) {
    case OffenderKind::zero_area_box:
      return "Zero-area BOX";
    case OffenderKind::degenerate_path:
      return "Zero-length PATH";
    case OffenderKind::off_grid:
      return "Off-grid vertex";
    default:
      return "Zero-area BOUNDARY";
  }
}

std::string_view rule_name(OffenderKind kind) {
  switch (kind) {
    case OffenderKind::zero_area_box:
    case OffenderKind::zero_area_boundary:
      return "zero-area";
    case OffenderKind::degenerate_path:
      return "degenerate-path";
    default:
      return "off-grid";
  }
}

std::string_view code_of(OffenderKind kind) {
  switch (kind) {
    case OffenderKind::degenerate_path:
      return "TAPEOUT-SIGNOFF-131";
    case OffenderKind::off_grid:
      return "TAPEOUT-SIGNOFF-132";
    default:
      return "TAPEOUT-SIGNOFF-130";
  }
}

std::string offender_text(const StructureTable& table, const Offender& o) {
  const std::string& cell = table.structures[o.structure].name;
  const std::string layer = messages::layer_text(o.layer.layer, o.layer.type);
  if (o.kind == OffenderKind::off_grid) {
    return messages::off_grid(cell, layer, to_um(table, o.at.x), to_um(table, o.at.y), table.grid_nm);
  }
  return messages::zero_area(element_name(o.kind), cell, layer, to_um(table, o.at.x), to_um(table, o.at.y));
}

ItemResult offender_item(std::string_view id, const StructureTable& table, const OffenderList& list) {
  ItemBuilder item(id);
  for (const Offender& o : list.listed) {
    const std::string& cell = table.structures[o.structure].name;
    item.error(code_of(o.kind), offender_text(table, o), MessageLocation{cell, model_point(o.at)});
    item.marker(Marker{std::string(rule_name(o.kind)), cell, model_layer(o.layer),
                       Geometry{GeometryKind::point, {model_point(o.at)}, 0, {}}});
  }
  if (list.capped()) {
    const std::uint64_t unlisted = list.total - list.listed.size();
    item.unlisted(unlisted);
    item.note("TAPEOUT-SIGNOFF-103", messages::more_offenders(unlisted, list.listed.size()));
  }
  return std::move(item).done();
}

/// The first child of `top` whose name `accept` takes.
template <typename Accept>
std::optional<std::uint32_t> placed_child(const StructureTable& table, std::uint32_t top, Accept accept) {
  for (const Reference& r : table.structures[top].references) {
    if (accept(table.structures[r.child].name)) {
      return r.child;
    }
  }
  return std::nullopt;
}

/// A structure in the top hierarchy with shapes on `marker`.
std::optional<std::uint32_t> marker_holder(const StructureTable& table, std::uint32_t top, LayerPair marker) {
  const std::vector<bool> reachable = table.reachable_from(top);
  for (std::uint32_t i = 0; i < table.structures.size(); ++i) {
    if (reachable[i] && table.structures[i].layers.contains(marker)) {
      return i;
    }
  }
  return std::nullopt;
}

std::optional<LayerPair> seal_marker(const ChecklistProfile& profile) {
  if (profile.seal_ring && profile.seal_ring->marker_layer) {
    const signoff::LayerPair p = *profile.seal_ring->marker_layer;
    return LayerPair{static_cast<std::uint64_t>(std::max(p.layer, 0)),
                     static_cast<std::uint64_t>(std::max(p.datatype, 0))};
  }
  return profile.pdk.family == "gf180mcu" ? std::optional<LayerPair>{kGf180SealMarker} : std::nullopt;
}

bool is_seal_cell(std::string_view name, const ChecklistProfile& profile) {
  const auto listed = [&](const auto& names) {
    return std::any_of(std::begin(names), std::end(names), [&](const auto& n) { return name == n; });
  };
  const std::string& pattern = profile.requirements.seal_ring_cell;
  return listed(kSealRingCells) || (profile.seal_ring && listed(profile.seal_ring->cells)) ||
         (!pattern.empty() && glob_match(pattern, name));
}

}  // namespace

ItemResult check_zero_area(const StructureTable& table, const ChecklistProfile& /*profile*/) {
  return offender_item("zero-area", table, table.zero_area);
}

ItemResult check_off_grid(const StructureTable& table, const ChecklistProfile& profile) {
  if (table.grid_nm <= 0.0) {
    ItemResult r;
    r.id = "off-grid";
    r.messages.push_back(Message{"", "not run: no manufacturing grid for PDK family " + profile.pdk.family,
                                 std::nullopt});
    return r;  // not_run
  }
  return offender_item("off-grid", table, table.off_grid);
}

ItemResult check_fill_presence(const StructureTable& table, const ChecklistProfile& profile) {
  if (!profile.requirements.fill) {
    return not_applicable("fill", "The profile does not require fill");
  }
  ItemBuilder item("fill");
  const auto top = single_top(table);
  if (!top) {
    item.error("TAPEOUT-SIGNOFF-140", messages::no_fill_cell("(no top cell)"));
    return std::move(item).done();
  }
  const std::string& top_name = table.structures[*top].name;
  const std::string& pattern = profile.requirements.fill_cell;
  const auto fill = placed_child(table, *top, [&](const std::string& n) {
    return n == top_name + "_fill_pattern" || n == top_name + "_fill" || (!pattern.empty() && glob_match(pattern, n));
  });
  if (!fill) {
    item.error("TAPEOUT-SIGNOFF-140", messages::no_fill_cell(top_name));
    return std::move(item).done();
  }
  item.note("TAPEOUT-SIGNOFF-143", messages::fill_found(table.structures[*fill].name));
  item.warn("TAPEOUT-SIGNOFF-141", std::string(messages::kFillFreshnessUnknown));
  return std::move(item).done();
}

ItemResult check_seal_ring_presence(const StructureTable& table, const ChecklistProfile& profile) {
  if (!profile.requirements.seal_ring) {
    return not_applicable("seal-ring", "The profile does not require a seal ring");
  }
  ItemBuilder item("seal-ring");
  const auto top = single_top(table);
  if (!top) {
    item.error("TAPEOUT-SIGNOFF-142", messages::no_seal_ring("(no top cell)"));
    return std::move(item).done();
  }
  if (const auto cell = placed_child(table, *top, [&](const std::string& n) { return is_seal_cell(n, profile); })) {
    item.note("TAPEOUT-SIGNOFF-143", messages::seal_ring_cell(table.structures[*cell].name));
    return std::move(item).done();
  }
  const auto marker = seal_marker(profile);
  if (const auto holder = marker ? marker_holder(table, *top, *marker) : std::nullopt) {
    item.note("TAPEOUT-SIGNOFF-143", messages::seal_ring_marker(table.structures[*holder].name, messages::layer_text(marker->layer, marker->type)));
    return std::move(item).done();
  }
  item.error("TAPEOUT-SIGNOFF-142", messages::no_seal_ring(table.structures[*top].name));
  return std::move(item).done();
}

}  // namespace hefesto::tapeout::signoff::structure
