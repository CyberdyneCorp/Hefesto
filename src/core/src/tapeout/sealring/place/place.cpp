// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Placement and recognition of seal rings ("sky130 seal ring placement",
// "Wrap chip for every recipe", "Seal ring recognition"; design D8, D11;
// Q-TAPEOUT-38, -39, -42). The chip is sealed with the session's own
// commands, as the reference flow does in Magic (TAPEOUT-SEAL-05: load the
// ring, `getcell` it and the chip into `<top>_sealed`): `cellname create`,
// `load`, then `getcell ... child <refpoint> parent <point>` for the ring
// at the origin and the chip at the recipe's inner offset. `wrap_chip`
// runs them as `seal_into` does (undo recording suspended) and records one
// undo step that deletes the cells it made (def::detail::CreatedCellEvent,
// shared with the DEF reader and the digital detach). With -force the ring
// is generated first; only then is the old `<top>_sealed` deleted, as an
// inverted CreatedCellEvent of the same step, so one undo brings it back.
// A wrap that fails takes back what it did: the session is left unchanged.
// Owner: WRAP.

#include "hefesto/tapeout/sealring/place/place.hpp"

#include <cmath>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "def/read/undo.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/db/transform.hpp"
#include "hefesto/editor/coordinate_units.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/tapeout/sealring/codes.hpp"
#include "hefesto/tapeout/sealring/gf180/gf180.hpp"
#include "hefesto/tapeout/sealring/ihp/ihp.hpp"
#include "hefesto/tech/technology.hpp"
#include "tapeout/sealring/recipe/geometry.hpp"

namespace hefesto::tapeout::sealring::place {

namespace {

constexpr db::Coord kSky130BandNm = 6000;
constexpr db::Coord kGf180DrawnBandNm = 16000;

db::Rect inset(const db::Rect& r, db::Coord d) {
  return db::Rect{r.x0 + d, r.y0 + d, r.x1 - d, r.y1 - d};
}

std::optional<db::Rect> fixed_bbox(const db::CellDef& def) {
  const db::PropertyValue* value = def.properties().find("FIXED_BBOX");
  if (value == nullptr) {
    return std::nullopt;
  }
  const auto* dims = std::get_if<db::DimensionList>(value);
  if (dims == nullptr || dims->values.size() != 4) {
    return std::nullopt;
  }
  const auto& v = dims->values;
  return db::Rect{v[0], v[1], v[2], v[3]};
}

db::Coord units(double nm, double per_unit) {
  return static_cast<db::Coord>(std::llround(nm / per_unit));
}

// One command through its handler: its effects join the running command's
// undo step (the dispatcher closes a step only after a top-level command).
diag::Status run(cmd::CommandContext& ctx, std::string name, std::vector<std::string> args) {
  const cmd::CommandSpec* spec = ctx.registry().find(name);
  if (spec == nullptr) {
    return diag::make(codes::kWriteFailed, "seal ring wrap: the " + name + " command is not available");
  }
  const cmd::Invocation call{name, std::move(args), cmd::Origin::script, std::nullopt};
  const cmd::CommandResult result = spec->handler(ctx, call);
  if (result.ok()) {
    return diag::Done{};
  }
  for (const diag::Diagnostic& d : result.diagnostics) {
    if (d.severity == diag::Severity::error) {
      return diag::make(codes::kWriteFailed, "seal ring wrap: " + name + ": " + d.code + ": " + d.text);
    }
  }
  return diag::make(codes::kWriteFailed, "seal ring wrap: " + name + " failed");
}

std::string coord(db::Coord value) {
  return std::to_string(value) + "i";
}

// An event run backwards: undo replays the inner event's redo. It records
// the deletion of a cell as the inverse of its creation.
class InvertedEvent final : public undo::Event {
 public:
  explicit InvertedEvent(std::unique_ptr<undo::Event> inner) : inner_(std::move(inner)) {}
  void undo(editor::EditorState& editor) override { inner_->redo(editor); }
  void redo(editor::EditorState& editor) override { inner_->undo(editor); }
  [[nodiscard]] std::string describe() const override { return "sealring wrap -force: " + inner_->describe(); }
  [[nodiscard]] bool references(const db::CellDef& def) const override { return inner_->references(def); }

 private:
  std::unique_ptr<undo::Event> inner_;
};

// What a wrap did, oldest first: undone newest first when it fails,
// recorded as the command's undo step when it succeeds.
using Events = std::vector<std::unique_ptr<undo::Event>>;

void roll_back(editor::EditorState& editor, Events& events) {
  for (auto it = events.rbegin(); it != events.rend(); ++it) {
    (*it)->undo(editor);
  }
  events.clear();
}

// Refuses an existing `<top>_sealed` unless forced.
diag::Status check_sealed(const editor::EditorState& editor, const std::string& sealed, bool force) {
  if (editor.cells.find(sealed) == nullptr || force) {
    return diag::Done{};
  }
  return diag::make(codes::kSealedExists, "cell " + sealed + " already exists; use -force to replace it");
}

// Deletes the old `<top>_sealed` (forced), keeping what undo needs.
diag::Status delete_sealed(editor::EditorState& editor, const std::string& sealed, Events& events) {
  db::CellDef* old = editor.cells.find(sealed);
  if (old == nullptr) {
    return diag::Done{};
  }
  if (auto removable = editor.cells.check_removable(*old); !removable.ok()) {
    return diag::make(codes::kWriteFailed, "seal ring wrap: cannot replace " + sealed + ": " + removable.error().text);
  }
  auto created = std::make_unique<def::detail::CreatedCellEvent>(*old);
  created->undo(editor);
  if (editor.cells.find(sealed) != nullptr) {
    return diag::make(codes::kWriteFailed, "seal ring wrap: cannot delete " + sealed);
  }
  events.push_back(std::make_unique<InvertedEvent>(std::move(created)));
  return diag::Done{};
}

// The ring cell's file argument for `getcell`: <dir>/<top> (no extension).
std::string ring_path(const RingRequest& request, const GeneratedRing& ring) {
  return (request.dir / ring.top_cell).generic_string();
}

struct Placement {
  std::string sealed;
  std::string ring;
  std::string top;
  db::Rect boundary;
  db::Coord offset = 0;  // internal units
};

diag::Status place_cells(cmd::CommandContext& ctx, const Placement& p) {
  const std::vector<std::pair<std::string, std::vector<std::string>>> steps = {
      {"cellname", {"create", p.sealed}},
      {"load", {p.sealed}},
      {"getcell", {p.ring, "child", "0", "0", "parent", "0", "0"}},
      {"getcell", {p.top, "child", coord(p.boundary.x0), coord(p.boundary.y0), "parent", coord(p.offset),
                   coord(p.offset)}},
  };
  for (const auto& [name, args] : steps) {
    if (auto ran = run(ctx, name, args); !ran) {
      return ran.error();
    }
  }
  return diag::Done{};
}

std::set<std::string> cell_names(const editor::EditorState& editor) {
  std::set<std::string> names;
  editor.cells.for_each([&](db::CellDef& def) { names.insert(def.name()); });
  return names;
}

// The cells made since `before`, children before parents.
void post_order(db::CellDef& def, const std::set<std::string>& before, std::set<const db::CellDef*>& seen,
                std::vector<db::CellDef*>& out) {
  if (before.contains(def.name()) || !seen.insert(&def).second) {
    return;
  }
  for (const auto& use : std::as_const(def).uses()) {
    if (use->def != nullptr) {
      post_order(*use->def, before, seen, out);
    }
  }
  out.push_back(&def);
}

void record_created(editor::EditorState& editor, const std::set<std::string>& before, Events& events) {
  std::vector<db::CellDef*> made;
  std::set<const db::CellDef*> seen;
  editor.cells.for_each([&](db::CellDef& def) { post_order(def, before, seen, made); });
  for (db::CellDef* def : made) {
    events.push_back(std::make_unique<def::detail::CreatedCellEvent>(*def));
  }
}

diag::Outcome<WrapResult> placed_result(const editor::EditorState& editor, const std::string& sealed,
                                        const GeneratedRing& ring) {
  const db::CellDef* cell = editor.cells.find(sealed);
  auto found = cell == nullptr ? std::nullopt : find_seal_ring(editor, *cell);
  if (!found) {
    return diag::make(codes::kWriteFailed, "seal ring wrap: " + sealed + " holds no " + ring.top_cell);
  }
  return WrapResult{sealed, *found};
}

// The wrap with recording suspended; `events` holds what it did.
diag::Outcome<WrapResult> seal_steps(cmd::CommandContext& ctx, editor::EditorState& editor, const Recipe& recipe,
                                     const RingRequest& request, const CancelToken& cancel, Events& events) {
  if (editor.edit_cell == nullptr) {
    return diag::make(codes::kUsage, "sealring wrap: no edit cell");
  }
  const std::string top = editor.edit_cell->name();
  const std::string sealed = top + "_sealed";
  const db::Rect boundary = chip_boundary(*editor.edit_cell);
  if (auto refused = check_sealed(editor, sealed, request.force); !refused) {
    return refused.error();
  }
  std::set<std::string> before = cell_names(editor);
  sky130::GenerationHost host{ctx.registry(), ctx.services(), ctx.project().compat.magic_compat};
  auto ring = generate_ring(recipe, request, editor, host, cancel);
  if (!ring) {
    return ring.error();
  }
  if (auto deleted = delete_sealed(editor, sealed, events); !deleted) {
    return deleted.error();
  }
  before.merge(cell_names(editor));  // a window left on "(UNNAMED)" by the deletion
  before.erase(sealed);
  const Placement p{sealed, ring_path(request, ring.value()), top, boundary,
                    units(inner_offset_nm(recipe, request), nm_per_unit(editor))};
  const diag::Status placed = place_cells(ctx, p);
  record_created(editor, before, events);
  if (!placed) {
    return placed.error();
  }
  return placed_result(editor, sealed, ring.value());
}

}  // namespace

db::Coord ring_band_nm(const Recipe& recipe) noexcept {
  switch (recipe.kind) {
    case Kind::sky130_quadrant:
      return kSky130BandNm;
    case Kind::ihp_side_corner:
      return static_cast<db::Coord>(kIhpBand * 5);
    case Kind::native_gf180:
      return kGf180DrawnBandNm;
  }
  return 0;
}

std::optional<db::Coord> ring_cell_band_nm(const Recipe& recipe, std::string_view cell) {
  // ihp-sg13g2 has two rings: the default PCell (`sealring`, task 6.4) and
  // the Magic assembly (`sealring_complete`, -magic).
  if (recipe.kind == Kind::ihp_side_corner && cell == ihp::kTop) {
    return static_cast<db::Coord>(kIhpBand * 5);
  }
  if (recipe.kind == Kind::ihp_side_corner && cell == ihp::kPcellTop) {
    return ihp::kPcellBandNm;
  }
  if (cell == recipe.top_cell) {
    return ring_band_nm(recipe);
  }
  return std::nullopt;
}

double nm_per_unit(const editor::EditorState& editor) {
  // The metric unit suffixes' rule (cmd-coordinates-and-units "Unit
  // suffixes"): 10*s/e nm per internal unit with the CIF output style's
  // scale factor s and expander e, kept rescaled with the session's grid.
  const cmd::CoordinateUnits u = editor::coordinate_units(editor);
  if (!u.cif_scale || (*u.cif_scale)[1] == 0) {
    return 10.0 * static_cast<double>(editor.grid.lambda) / static_cast<double>(editor.grid.internal);
  }
  return 10.0 * static_cast<double>((*u.cif_scale)[0]) / static_cast<double>((*u.cif_scale)[1]);
}

db::Rect chip_boundary(const db::CellDef& top) {
  return fixed_bbox(top).value_or(top.bbox());
}

db::Coord inner_offset_nm(const Recipe& recipe, const RingRequest& request) {
  switch (recipe.kind) {
    case Kind::sky130_quadrant:
      return kSky130BandNm;
    case Kind::ihp_side_corner:
      // The Magic assembly (-magic) puts the padframe at its own offset; the
      // PCell die is the padframe plus 82.2 µm and 2·E (task 6.4).
      return request.magic_assembly ? static_cast<db::Coord>(ihp::padframe_offset(request) * 5)
                                    : ihp::kPcellFrameOffsetNm + static_cast<db::Coord>(request.separation.micro / 1000);
    case Kind::native_gf180:
      return recipe.ring_per_side_nm;
  }
  return 0;
}

diag::Outcome<GeneratedRing> generate_ring(const Recipe& recipe, const RingRequest& request,
                                           const editor::EditorState& editor, sky130::GenerationHost& host,
                                           const CancelToken& cancel) {
  if (recipe.kind == Kind::native_gf180) {
    // The die from this recipe's band (a program profile may have set it).
    RingRequest die = request;
    die.outer = true;
    die.width = outer_side(recipe, request, request.width);
    die.height = outer_side(recipe, request, request.height);
    return gf180::generate_gf180(die, *editor.technology, host, cancel);
  }
  if (recipe.kind == Kind::ihp_side_corner && !request.magic_assembly) {
    // Q-TAPEOUT-13 Verified (task 6.4): the PCell geometry is the default.
    return ihp::generate_ihp_pcell(request, editor.technology->name(), host, cancel);
  }
  const sky130::PdkPaths pdk = sky130::pdk_paths_for(*editor.technology);
  if (pdk.magic_dir.empty()) {
    return diag::make(codes::kTemplateMissing, "seal ring templates not found: the technology " + pdk.variant +
                                                   " was not loaded from a PDK's libs.tech/magic folder");
  }
  if (recipe.kind == Kind::ihp_side_corner) {
    return ihp::generate_ihp(request, pdk, host, nullptr, cancel);
  }
  return sky130::generate_sky130(request, pdk, host, cancel);
}

diag::Outcome<WrapResult> seal_into(cmd::CommandContext& ctx, editor::EditorState& editor, const Recipe& recipe,
                                    const RingRequest& request, const CancelToken& cancel) {
  const undo::ScopedSuspend quiet{editor.undo};
  Events events;
  auto out = seal_steps(ctx, editor, recipe, request, cancel, events);
  if (!out) {
    roll_back(editor, events);
  }
  return out;
}

diag::Outcome<WrapResult> wrap_chip(cmd::CommandContext& ctx, editor::EditorState& editor, const Recipe& recipe,
                                    const RingRequest& request, const CancelToken& cancel) {
  Events events;
  diag::Outcome<WrapResult> out = [&]() -> diag::Outcome<WrapResult> {
    const undo::ScopedSuspend quiet{editor.undo};
    return seal_steps(ctx, editor, recipe, request, cancel, events);
  }();
  if (!out) {
    const undo::ScopedSuspend quiet{editor.undo};
    roll_back(editor, events);
    return out;
  }
  // One undo step ("Undo a wrap"): the old `<top>_sealed` deleted (forced),
  // then every cell the wrap made, children first, so an undo (newest
  // first) removes the new `<top>_sealed` before the ring it holds and then
  // brings the old one back, and a redo (oldest first) replays them in
  // order. The files stay on disk.
  for (auto& event : events) {
    editor.undo.record(std::move(event));
  }
  return out;
}

std::optional<SealRingInfo> find_seal_ring(const editor::EditorState& editor, const db::CellDef& top) {
  const std::vector<Recipe> recipes = recipes_for(*editor.technology);
  for (const auto& use : top.uses()) {
    for (const Recipe& recipe : recipes) {
      const std::optional<db::Coord> band_nm = use->def == nullptr ? std::nullopt : ring_cell_band_nm(recipe, use->def->name());
      if (!band_nm) {
        continue;
      }
      const db::Rect outer = db::apply(use->transform, fixed_bbox(*use->def).value_or(use->def->bbox()));
      const db::Coord band = units(*band_nm, nm_per_unit(editor));
      return SealRingInfo{recipe.name, use->id, outer, inset(outer, band)};
    }
  }
  return std::nullopt;
}

}  // namespace hefesto::tapeout::sealring::place
