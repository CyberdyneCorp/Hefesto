// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Items 1 to 4 on the structure table: top cell, top name, database unit
// and origin, boundary and size (see
// hefesto/tapeout/signoff/structure/items.hpp).
//
// Owner: STRUCT (openspec/changes/m13-tapeout-signoff design D3, D5).

#include <cmath>
#include <limits>
#include <string>
#include <vector>

#include "hefesto/tapeout/signoff/structure/items.hpp"
#include "hefesto/tapeout/signoff/structure/messages.hpp"
#include "items_internal.hpp"

namespace hefesto::tapeout::signoff::structure {

namespace {

constexpr double kUserUnit = 1e-3;
constexpr double kDbUnit = 1e-9;

bool close_to(double v, double expected) {
  return std::isfinite(v) && std::fabs(v - expected) <= 1e-9 * expected;
}

/// A database-unit coordinate in integer nanometres.
std::int64_t to_nm(const StructureTable& table, std::int64_t v) {
  const double db = table.units.present && table.units.db > 0.0 ? table.units.db : 1e-9;
  const double nm = std::round(static_cast<double>(v) * db * 1e9);
  return std::fabs(nm) < 9.0e18 ? static_cast<std::int64_t>(nm) : (nm < 0 ? std::numeric_limits<std::int64_t>::min() : std::numeric_limits<std::int64_t>::max());
}

/// Whether the top cell holds a boundary-layer rectangle equal to `die`.
bool has_boundary_rectangle(const StructureTable& table, std::uint32_t top, LayerPair layer, const DieArea& die) {
  for (const TrackedRectangle& r : table.rectangles) {
    if (r.structure == top && r.layer == layer && to_nm(table, r.box.x1) == 0 && to_nm(table, r.box.y1) == 0 &&
        to_nm(table, r.box.x2) == die.width_nm && to_nm(table, r.box.y2) == die.height_nm) {
      return true;
    }
  }
  return false;
}

void check_die_box(ItemBuilder& item, const StructureTable& table, const Box& box, const DieArea& die) {
  const std::int64_t x1 = to_nm(table, box.x1);
  const std::int64_t y1 = to_nm(table, box.y1);
  const std::int64_t x2 = to_nm(table, box.x2);
  const std::int64_t y2 = to_nm(table, box.y2);
  if (x1 == 0 && y1 == 0 && x2 == die.width_nm && y2 == die.height_nm) {
    return;
  }
  const bool outside = x1 < 0 || y1 < 0 || x2 > die.width_nm || y2 > die.height_nm;
  if (outside) {
    item.error("TAPEOUT-SIGNOFF-115", std::string(messages::kShapesOutside));
  } else {
    item.error("TAPEOUT-SIGNOFF-116", std::string(messages::kBoundaryNotCovering));
  }
}

}  // namespace

ItemResult check_top_cell(const StructureTable& table, const ChecklistProfile& /*profile*/) {
  ItemBuilder item("top-cell", table.max_listed);
  if (table.tops.empty()) {
    item.error("TAPEOUT-SIGNOFF-110", std::string(messages::kNoTopCell));
  } else if (table.tops.size() > 1) {
    std::vector<std::string> names;
    for (std::size_t k = 0; k < table.tops.size() && k < table.max_listed; ++k) {
      names.push_back(table.structures[table.tops[k]].name);
    }
    item.error("TAPEOUT-SIGNOFF-110", messages::several_top_cells(names, table.tops.size()));
  }
  for (const StructureInfo& s : table.structures) {
    if (s.definitions == 0) {
      item.note("TAPEOUT-SIGNOFF-107", messages::undefined_structure(s.name));
    }
  }
  for (const std::string& cycle : table.cycles) {
    item.note("TAPEOUT-SIGNOFF-106", "Reference cycle " + cycle);
  }
  return std::move(item).done();
}

ItemResult check_top_name(const StructureTable& table, const ChecklistProfile& profile,
                          const StructureInputs& inputs) {
  const TopRule& rule = profile.top;
  if (!rule.literal && !rule.pattern && !rule.equals_file_stem) {
    return not_applicable("top-name", "The profile has no top-cell rule");
  }
  const auto top = single_top(table);
  if (!top) {
    return not_run("top-name", kTopNotRunCode, "not run: top-cell failed");
  }
  const std::string& name = table.structures[*top].name;
  ItemBuilder item("top-name");
  if (rule.literal && name != *rule.literal) {
    item.error("TAPEOUT-SIGNOFF-111", messages::wrong_top_name(*rule.literal, name));
  }
  if (rule.pattern && !glob_match(*rule.pattern, name)) {
    item.error("TAPEOUT-SIGNOFF-111", messages::wrong_top_name(*rule.pattern, name));
  }
  if (rule.equals_file_stem && name != inputs.file_stem) {
    item.error("TAPEOUT-SIGNOFF-112", messages::wrong_top_name(inputs.file_stem, name));
  }
  return std::move(item).done();
}

ItemResult check_units_origin(const StructureTable& table, const ChecklistProfile& profile) {
  const Requirements& req = profile.requirements;
  if (!req.dbu_0_001 && !req.origin_zero) {
    return not_applicable("units-origin", "The profile requires neither the database unit nor the origin");
  }
  ItemBuilder item("units-origin");
  if (req.dbu_0_001 && !table.units.present) {
    item.error("TAPEOUT-SIGNOFF-113", std::string(messages::kNoUnits));
  } else if (req.dbu_0_001 && !(close_to(table.units.user, kUserUnit) && close_to(table.units.db, kDbUnit))) {
    item.error("TAPEOUT-SIGNOFF-113", messages::wrong_units(table.units.user, table.units.db));
  }
  const auto top = single_top(table);
  if (req.origin_zero && top) {
    const std::optional<Box>& box = table.structures[*top].box;
    if (!box) {
      item.error("TAPEOUT-SIGNOFF-114", std::string(messages::kEmptyTop));
    } else if (box->x1 != 0 || box->y1 != 0) {
      item.error("TAPEOUT-SIGNOFF-114", messages::origin_not_zero(to_um(table, box->x1), to_um(table, box->y1)));
    }
  }
  return std::move(item).done();
}

ItemResult check_boundary(const StructureTable& table, const ChecklistProfile& profile,
                          const StructureInputs& inputs) {
  auto area = die_area_for(profile, inputs);
  if (area.ok() && !area.value()) {
    return not_applicable("boundary", "The profile defines no die area");
  }
  ItemBuilder item("boundary");
  if (!area.ok()) {
    item.error(area.error().code, area.error().text);
    return std::move(item).done();
  }
  const DieArea die = *area.value();
  const auto top = single_top(table);
  const std::optional<Box> box = top ? table.structures[*top].box : std::nullopt;
  if (!box) {
    item.error("TAPEOUT-SIGNOFF-114", std::string(messages::kEmptyTop));
    return std::move(item).done();
  }
  check_die_box(item, table, *box, die);
  const auto layer = boundary_layer_for(profile, inputs);
  if (!profile.layers.boundary.empty() && (!layer || !has_boundary_rectangle(table, *top, *layer, die))) {
    item.error("TAPEOUT-SIGNOFF-117",
               messages::no_boundary_rectangle(profile.layers.boundary, table.structures[*top].name));
  }
  return std::move(item).done();
}

}  // namespace hefesto::tapeout::signoff::structure
