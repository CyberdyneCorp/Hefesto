// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Placing block instances and the placement halo (hefesto/digital/place/
// place.hpp; digital-flow-mixed-signal "Placing block instances",
// "Placement halo and keep-out"; design D7). Native: nothing here reads the
// magic-compat setting except the connectivity search it calls.
//
// Owner: PLACE.

#include "hefesto/digital/place/place.hpp"

#include <utility>

#include "digital/place/halo_detail.hpp"
#include "digital/place/placement_math.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/db/property.hpp"
#include "hefesto/db/read_only_hook.hpp"
#include "hefesto/digital/block/properties.hpp"
#include "hefesto/digital/block/store/store.hpp"
#include "hefesto/digital/block/rep/rep.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/supply/supply.hpp"
#include "hefesto/drc/commands/reporting.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/lef/session.hpp"
#include "hefesto/mask/style/style.hpp"

namespace hefesto::digital {

namespace {

using place_detail::ExactMicrons;

constexpr std::int64_t kExactPerNm = place_detail::kExactPerMicron / 1000;
constexpr std::string_view kExplainerKey = "digital";
constexpr std::string_view kProviderKey = "digital-halo";

ExactMicrons nm(std::int64_t v) {
  return ExactMicrons{v * kExactPerNm};
}

diag::Diagnostic not_decimal(std::string_view text) {
  return diag::make(codes::kOffGrid, "\"" + std::string{text} + "\" is not a decimal number of microns.");
}

/// The coordinate text of the nearest position on one side: as typed when on
/// the grid, else the neighbour with the grid's decimals.
std::string neighbour_text(const std::string& typed, ExactMicrons v, ExactMicrons grid, bool above) {
  if (place_detail::on_grid(v, grid)) {
    return typed;
  }
  const place_detail::GridNeighbours n = place_detail::grid_neighbours(v, grid);
  return place_detail::format_microns(above ? n.above : n.below, place_detail::fraction_places(grid));
}

diag::Diagnostic off_grid(const DecimalPoint& um, ExactMicrons x, ExactMicrons y, ExactMicrons grid) {
  const std::string below = "(" + neighbour_text(um.x, x, grid, false) + ", " + neighbour_text(um.y, y, grid, false) + ")";
  const std::string above = "(" + neighbour_text(um.x, x, grid, true) + ", " + neighbour_text(um.y, y, grid, true) + ")";
  return diag::make(codes::kOffGrid, "Position (" + um.x + ", " + um.y + ") um is not on the manufacturing grid of " +
                                         place_detail::format_microns(grid, 0) + " um; the nearest positions are " +
                                         below + " and " + above + " um.");
}

/// `v` (on the manufacturing grid, so a whole number of nm) in internal units.
std::optional<db::Coord> internal_of(ExactMicrons v, const PlacementGrid& grid) {
  if (grid.nm_per_unit_num <= 0 || grid.nm_per_unit_den <= 0 || v.value % kExactPerNm != 0) {
    return std::nullopt;
  }
  const std::int64_t scaled = v.value / kExactPerNm * grid.nm_per_unit_den;
  if (scaled % grid.nm_per_unit_num != 0) {
    return std::nullopt;
  }
  return place_detail::to_internal(ExactMicrons{scaled / grid.nm_per_unit_num}, ExactMicrons{1});
}

/// The box def-read places by: FIXED_BBOX when the block has a fixed bounding
/// box of four dimensions, else its bounding box (DefReadLocation).
db::Rect placement_box(const db::CellDef& block) {
  if (block.flags().fixed_bbox) {
    if (const auto* value = block.properties().find("FIXED_BBOX")) {
      const auto* dims = std::get_if<db::DimensionList>(value);
      if (dims != nullptr && dims->values.size() == 4) {
        return db::Rect{dims->values[0], dims->values[1], dims->values[2], dims->values[3]};
      }
    }
  }
  return block.bbox();
}

std::string halo_text(const Finding& f, std::string_view halo) {
  return "Parent paint inside the " + std::string{halo} + "um halo of block instance " + f.instance + " (" +
         std::string{codes::kHaloIntrusion} + ")";
}

/// The routing types of the technology `lef` section; every paint type
/// when the technology has none.
tech::TypeMask routing_types(const editor::EditorState& editor) {
  tech::TypeMask out;
  editor.lefdef.layers.enumerate([&](std::string_view, const lef::LayerRecord& record) {
    if (record.layer_class == lef::LayerClass::route && record.type != tech::kSpace) {
      out.set(record.type);
    }
  });
  if (out.empty()) {
    out = tech::TypeMask::all();
    out.clear_type(tech::kSpace);
  }
  return out;
}

std::optional<diag::Diagnostic> explain_block_cell(const db::CellDef& def) {
  if (const std::optional<std::string> block = block_name_of(def)) {
    return diag::make(codes::kBlockEdit, def.name() + " is a read-only imported block (block " + *block +
                                             "); use \"block detach " + *block +
                                             " <new name>\" for an editable copy.");
  }
  // A subcell of a full representation names the block it was read with.
  const db::PropertyValue* of = def.properties().find(kBlockOfProperty);
  if (of == nullptr) {
    return std::nullopt;
  }
  const std::string block = db::property_text(*of);
  return diag::make(codes::kBlockEdit, def.name() + " is a read-only cell of imported block " + block +
                                           "; use \"block detach " + block + " <new name>\" for an editable copy.");
}

std::vector<drc::SupplementaryFinding> halo_provider(editor::EditorState& editor, const db::CellDef& root,
                                                     const db::Rect& area) {
  std::vector<drc::SupplementaryFinding> out;
  for (Finding& f : halo_findings(editor, root)) {
    if (db::overlap(f.area, area)) {
      out.push_back(drc::SupplementaryFinding{f.diagnostic.code, f.diagnostic.text, f.area});
    }
  }
  return out;
}

}  // namespace

std::optional<DefOrientation> parse_def_orientation(std::string_view text) noexcept {
  const auto index = place_detail::orientation_index(text, false);
  return index ? std::optional{static_cast<DefOrientation>(*index)} : std::nullopt;
}

std::optional<DefOrientation> orientation_from_macros(std::string_view text) noexcept {
  const auto index = place_detail::orientation_index(text, true);
  return index ? std::optional{static_cast<DefOrientation>(*index)} : std::nullopt;
}

std::string_view orientation_name(DefOrientation o) noexcept {
  return place_detail::orientation_name(static_cast<std::size_t>(o));
}

diag::Outcome<db::Transform> placement_transform(const db::Rect& bbox, const DecimalPoint& um,
                                                 DefOrientation orientation, const PlacementGrid& grid) {
  const auto x = place_detail::parse_microns(um.x);
  const auto y = place_detail::parse_microns(um.y);
  if (!x || !y) {
    return not_decimal(!x ? um.x : um.y);
  }
  const ExactMicrons mfg = nm(grid.manufacturing_nm);
  if (!place_detail::on_grid(*x, mfg) || !place_detail::on_grid(*y, mfg)) {
    return off_grid(um, *x, *y, mfg);
  }
  const auto ix = internal_of(*x, grid);
  const auto iy = internal_of(*y, grid);
  if (!ix || !iy) {
    return diag::make(codes::kOffGrid, "Position (" + um.x + ", " + um.y +
                                           ") um is not a whole number of internal units.");
  }
  const auto t = place_detail::lower_left_transform(bbox, static_cast<std::size_t>(orientation), *ix, *iy);
  if (!t) {
    return diag::make(codes::kOffGrid, "Position (" + um.x + ", " + um.y + ") um is outside the layout range.");
  }
  return *t;
}

std::string default_instance_name(const db::CellDef& parent, std::string_view block) {
  return place_detail::default_instance_name(parent, block);
}

std::optional<std::string> block_name_of(const db::CellDef& def) {
  const db::PropertyValue* value = def.properties().find(kBlockProperty);
  if (value == nullptr) {
    return std::nullopt;
  }
  return db::property_text(*value);
}

PlacementGrid placement_grid(const editor::EditorState& editor) {
  PlacementGrid grid;
  grid.nm_per_unit_num = 10;
  const mask::OutputStyle* style = editor.mask.output_styles.current_style();
  if (style == nullptr) {
    return grid;
  }
  const std::int64_t expander = std::max<std::int64_t>(style->scale.expander, 1);
  grid.nm_per_unit_num = std::int64_t{10} * std::max<std::int64_t>(style->scale.scale_factor, 1);
  grid.nm_per_unit_den = expander;
  if (style->grid_limit > 0) {
    // PDK styles write gridlimit in nanometres; the expander may have been
    // reduced since, so the value is taken as written (proposed row, see
    // place.hpp).
    grid.manufacturing_nm = style->grid_limit;
  }
  return grid;
}

diag::Outcome<db::Coord> length_to_internal(std::string_view um, const PlacementGrid& grid) {
  const auto v = place_detail::parse_microns(um);
  if (!v || v->value < 0 || grid.nm_per_unit_num <= 0 || grid.nm_per_unit_den <= 0) {
    return not_decimal(um);
  }
  // units = v * den / (num * 1e6), rounded up; v < 9e18, so divide first.
  const std::int64_t per_unit = grid.nm_per_unit_num * kExactPerNm;
  const std::int64_t whole = v->value / per_unit * grid.nm_per_unit_den;
  const std::int64_t rest = (v->value % per_unit) * grid.nm_per_unit_den;
  const std::int64_t units = whole + rest / per_unit + (rest % per_unit != 0 ? 1 : 0);
  const auto coord = place_detail::to_internal(ExactMicrons{units}, ExactMicrons{1});
  if (!coord) {
    return not_decimal(um);
  }
  return *coord;
}

diag::Outcome<db::CellUse*> place_block(editor::EditorState& editor, db::CellDef& parent, db::CellDef& block,
                                        const DecimalPoint& um, DefOrientation orientation,
                                        const std::optional<std::string>& name) {
  auto transform = placement_transform(placement_box(block), um, orientation, placement_grid(editor));
  if (!transform) {
    return transform.error();
  }
  db::PlaceOptions options;
  options.transform = transform.value();
  options.id = name ? *name : default_instance_name(parent, block_name_of(block).value_or(block.name()));
  auto placed = db::place(parent, block, options);
  if (!placed) {
    return placed.error();
  }
  db::recompute_bbox(parent, editor.drc.compat_settings().magic_compat);
  return placed.value();
}

diag::Outcome<std::vector<db::CellUse*>> place_macro_instances(editor::EditorState& editor, db::CellDef& parent,
                                                               db::CellDef& block,
                                                               const std::vector<MacroPlacement>& list) {
  std::vector<db::CellUse*> out;
  for (const MacroPlacement& inst : list) {
    const auto orientation = orientation_from_macros(inst.orientation.empty() ? "N" : inst.orientation);
    if (!orientation) {
      return diag::make(codes::kBadOrientation, "Unknown orientation \"" + inst.orientation + "\" of instance " +
                                                    inst.name + ".");
    }
    const std::optional<std::string> name = inst.name.empty() ? std::nullopt : std::optional{inst.name};
    auto placed = place_block(editor, parent, block, inst.location, *orientation, name);
    if (!placed) {
      return placed.error();
    }
    out.push_back(placed.value());
  }
  return out;
}

std::string block_halo(editor::EditorState& editor, std::string_view block) {
  const BlockRecord* record = block_store(editor).find(block);
  return record != nullptr && record->manifest ? record->manifest->halo : std::string{"0"};
}

diag::Status set_block_halo(editor::EditorState& editor, std::string_view block, std::string_view um) {
  const auto v = place_detail::parse_microns(um);
  if (!v || v->value < 0) {
    return not_decimal(um);
  }
  BlockStore& store = block_store(editor);
  BlockRecord* record = store.find(block);
  if (record == nullptr || !record->manifest) {
    return diag::make(codes::kBadName, "No block named \"" + std::string{block} + "\" is available.");
  }
  // The manifest on disk is written first; the record changes only after
  // the write succeeded, so memory and disk never disagree.
  Manifest updated = *record->manifest;
  updated.halo = place_detail::format_microns(*v, 0);
  if (!record->dir.empty()) {
    const auto written = store.files().write_atomic(record->dir / std::string{kManifestFile}, write_manifest(updated));
    if (!written) {
      return diag::make(codes::kBadManifest, "Could not write the manifest of block " + std::string{block} + ".");
    }
  }
  record->manifest = std::move(updated);
  return diag::Done{};
}

namespace {

/// The block instances of `parent` with a positive halo, and the halo text of each.
struct HaloSet {
  std::vector<place_detail::HaloInstance> instances;
  std::vector<std::string> halos;
};

// The halo of `block` from an existing store (a DRC provider never creates
// the store or installs its hooks); "0" without one.
std::string existing_halo(const editor::EditorState& editor, const std::string& block) {
  // find_block_store only looks the store up (NOLINT: it takes the session non-const).
  auto& session = const_cast<editor::EditorState&>(editor);  // NOLINT(cppcoreguidelines-pro-type-const-cast)
  const BlockStore* store = find_block_store(session);
  const BlockRecord* record = store != nullptr ? store->find(block) : nullptr;
  return record != nullptr && record->manifest ? record->manifest->halo : std::string{"0"};
}

HaloSet halo_set(const editor::EditorState& editor, const db::CellDef& parent) {
  const PlacementGrid grid = placement_grid(editor);
  HaloSet out;
  for (const auto& use : parent.uses()) {
    const std::optional<std::string> block = block_name_of(*use->def);
    if (!block) {
      continue;
    }
    std::string halo = existing_halo(editor, *block);
    const auto units = length_to_internal(halo, grid);
    if (units && units.value() > 0) {
      const db::Rect box = db::apply(use->transform, placement_box(*use->def));
      out.instances.push_back(place_detail::HaloInstance{use.get(), units.value(), box});
      out.halos.push_back(std::move(halo));
    }
  }
  return out;
}

const std::string& halo_of(const HaloSet& set, std::string_view instance) {
  static const std::string kZero = "0";
  for (std::size_t i = 0; i < set.instances.size(); ++i) {
    if (set.instances[i].use->id == instance) {
      return set.halos[i];
    }
  }
  return kZero;
}

}  // namespace

std::vector<Finding> halo_findings(const editor::EditorState& editor, const db::CellDef& parent) {
  const HaloSet set = halo_set(editor, parent);
  const auto hits = place_detail::halo_hits(parent, *editor.technology, routing_types(editor), set.instances,
                                            editor.drc.compat_settings().magic_compat);
  std::vector<Finding> out;
  for (const place_detail::HaloHit& hit : hits) {
    Finding f{hit.instance, hit.area, {}};
    f.diagnostic = diag::make(codes::kHaloIntrusion, halo_text(f, halo_of(set, hit.instance)));
    out.push_back(std::move(f));
  }
  return out;
}

std::vector<HaloOutline> halo_outlines(const editor::EditorState& editor, const db::CellDef& parent) {
  std::vector<HaloOutline> out;
  for (const place_detail::HaloInstance& inst : halo_set(editor, parent).instances) {
    out.push_back(HaloOutline{inst.use->id, inst.box, place_detail::halo_outline(inst)});
  }
  return out;
}

void install_place_hooks() {
  db::set_read_only_explainer(std::string{kExplainerKey}, explain_block_cell);
  drc::set_supplementary_provider(std::string{kProviderKey}, halo_provider);
  install_supply_hooks();  // hook H6
}

}  // namespace hefesto::digital
