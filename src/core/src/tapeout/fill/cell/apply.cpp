// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// apply() and clear_fill() (spec "Fill output and regeneration", "Fill
// staleness"; design D10; tasks.md 7.1). Every change runs with undo
// recording suspended and is then recorded as explicit events of the
// running command's undo step, oldest first:
//   the old fill use removed, the old fill cell and its tiles deleted (their
//   planes moved into the events, no copy), the new tiles and the new fill
//   cell created, the new fill use placed at the origin, HEFESTO_FILL_DIGEST
//   set.
// One `undo` (newest first) therefore takes the new fill out and brings the
// old one and the old property value back; `redo` replays the regeneration.
// The digest is computed on the layout without its fill (Q-TAPEOUT-48), so
// it is the same before and after the fill cell changes.
// Cell creation and deletion reuse the DEF reader's CreatedCellEvent (the
// cell's contents move in and out of the event), as the seal ring wrap does.
//
// Owner: FILLCELL.

#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "def/read/undo.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/db/paint.hpp"
#include "hefesto/db/property.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/tapeout/fill/cell/fill_cell.hpp"
#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/undo/undo_log.hpp"

namespace hefesto::tapeout::fill {

namespace {

using Events = std::vector<std::unique_ptr<undo::Event>>;

// An event run backwards: the deletion of a cell as the inverse of its
// creation.
class InvertedEvent final : public undo::Event {
 public:
  explicit InvertedEvent(std::unique_ptr<undo::Event> inner) : inner_(std::move(inner)) {}
  void undo(editor::EditorState& editor) override { inner_->redo(editor); }
  void redo(editor::EditorState& editor) override { inner_->undo(editor); }
  [[nodiscard]] std::string describe() const override { return "fillgen: deleted " + inner_->describe(); }
  [[nodiscard]] bool references(const db::CellDef& def) const override { return inner_->references(def); }

 private:
  std::unique_ptr<undo::Event> inner_;
};

// The fill use of the top cell, placed (`placed`) or removed. The cells are
// named, not pointed to: undo re-creates them as new definitions.
class FillUseEvent final : public undo::Event {
 public:
  FillUseEvent(const db::CellDef& top, std::string child, std::string id, bool placed)
      : top_(top.name()), child_(std::move(child)), id_(std::move(id)), placed_(placed) {}
  void undo(editor::EditorState& editor) override { apply(editor, !placed_); }
  void redo(editor::EditorState& editor) override { apply(editor, placed_); }
  [[nodiscard]] std::string describe() const override {
    return std::string{"fillgen: "} + (placed_ ? "placed " : "removed ") + child_ + " in " + top_;
  }

 private:
  void apply(editor::EditorState& editor, bool place) const {
    db::CellDef* top = editor.cells.find(top_);
    db::CellDef* child = editor.cells.find(child_);
    if (top == nullptr || !editor.undo.is_live(top)) {
      return;
    }
    if (!place) {
      if (db::CellUse* use = db::find_use(*top, id_); use != nullptr) {
        (void)db::remove_use(*use);
      }
    } else if (child != nullptr && db::find_use(*top, id_) == nullptr) {
      db::PlaceOptions options;
      options.id = id_;
      (void)db::place(*top, *child, options);
    }
    db::update_bounding_boxes(*top, *editor.technology);
  }

  std::string top_;
  std::string child_;
  std::string id_;
  bool placed_;
};

// HEFESTO_FILL_DIGEST before and after (recorded in both magic-compat
// modes: "Undoing a fill regeneration SHALL restore the previous property
// value").
class DigestEvent final : public undo::Event {
 public:
  DigestEvent(const db::CellDef& top, std::optional<db::PropertyValue> before, std::optional<db::PropertyValue> after)
      : top_(top.name()), before_(std::move(before)), after_(std::move(after)) {}
  void undo(editor::EditorState& editor) override { put(editor, before_); }
  void redo(editor::EditorState& editor) override { put(editor, after_); }
  [[nodiscard]] std::string describe() const override { return "fillgen: " + std::string{kFillDigestProperty}; }

 private:
  void put(editor::EditorState& editor, const std::optional<db::PropertyValue>& value) const {
    if (db::CellDef* top = editor.cells.find(top_); top != nullptr && editor.undo.is_live(top)) {
      db::set_property(*top, kFillDigestProperty, value);
    }
  }

  std::string top_;
  std::optional<db::PropertyValue> before_;
  std::optional<db::PropertyValue> after_;
};

std::optional<db::PropertyValue> property_of(const db::CellDef& def, std::string_view name) {
  const db::PropertyValue* v = def.properties().find(name);
  return v != nullptr ? std::optional<db::PropertyValue>{*v} : std::nullopt;
}

// Removes the fill use of `top` and deletes the fill cell and every cell
// only it holds (its tiles), recording each step in `events`.
diag::Status remove_fill(editor::EditorState& editor, db::CellDef& top, Events& events) {
  db::CellUse* use = nullptr;
  for (const auto& u : top.uses()) {
    if (u->def != nullptr && is_fill_cell(top, *u->def)) {
      use = u.get();
      break;
    }
  }
  if (use == nullptr) {
    return diag::Done{};
  }
  db::CellDef& fill = *use->def;
  std::vector<db::CellDef*> tiles;
  for (const auto& t : fill.uses()) {
    if (t->def != nullptr && std::find(tiles.begin(), tiles.end(), t->def) == tiles.end()) {
      tiles.push_back(t->def);
    }
  }
  events.push_back(std::make_unique<FillUseEvent>(top, fill.name(), use->id, false));
  (void)db::remove_use(*use);
  auto created_fill = std::make_unique<def::detail::CreatedCellEvent>(fill);
  created_fill->undo(editor);
  events.push_back(std::make_unique<InvertedEvent>(std::move(created_fill)));
  for (db::CellDef* tile : tiles) {
    if (!editor.cells.check_removable(*tile).ok()) {
      continue;  // used elsewhere too: it stays
    }
    auto created = std::make_unique<def::detail::CreatedCellEvent>(*tile);
    created->undo(editor);
    events.push_back(std::make_unique<InvertedEvent>(std::move(created)));
  }
  db::update_bounding_boxes(top, *editor.technology);
  return diag::Done{};
}

diag::Outcome<db::CellDef*> new_cell(editor::EditorState& editor, const std::string& name) {
  if (editor.cells.find(name) != nullptr) {
    return diag::make(codes::kFillWrite, "fillgen: a cell named " + name + " already exists and is not the fill.");
  }
  diag::Outcome<db::CellDef*> made = editor.cells.create(name, editor.technology->plane_count());
  if (made.ok()) {
    made.value()->flags().available = true;
  }
  return made;
}

diag::Outcome<tech::TileType> type_named(const tech::Technology& tech, const std::string& name) {
  const tech::Lookup<tech::TileType> found = tech.find_type(name);
  if (!found.ok()) {
    return diag::make(codes::kFillWrite, "fillgen: the technology has no layer '" + name + "' to paint fill as.");
  }
  return *found.id;
}

// One fill type with the paint rows of its planes. A native fill has
// millions of shapes of a few types, and db::paint_type looks the rows and
// the contact images up again for each of them.
struct FillPaint {
  tech::TileType type = 0;
  std::vector<std::pair<tech::PlaneId, db::PaintRow>> rows;  // empty: a contact, painted by db::paint_type
};

FillPaint fill_paint(const tech::Technology& tech, const db::CellDef& fill, tech::TileType type) {
  FillPaint out{type, {}};
  if (tech.is_contact(type)) {
    return out;
  }
  for (std::size_t p = 1; p < fill.plane_count(); ++p) {
    if ((tech.paint_planes(type) & (tech::PlaneMask{1} << p)) != 0) {
      const auto id = static_cast<tech::PlaneId>(p);
      out.rows.emplace_back(id, db::paint_row(tech, id, type));
    }
  }
  return out;
}

diag::Status paint_shape(db::CellDef& fill, const tech::Technology& tech, const db::Rect& rect,
                         const FillPaint& paint) {
  if (paint.rows.empty()) {
    return db::paint_type(fill, tech, rect, paint.type);
  }
  for (const auto& [plane, row] : paint.rows) {
    if (diag::Status ok = fill.plane(plane).paint(rect, row, db::PaintMerge::none); !ok.ok()) {
      return ok;
    }
  }
  return diag::Done{};
}

// The painted shapes of the paint and native flows, in a new cell: it holds
// no contact whose image a fill type could change, and its creation is the
// undo event, so nothing is recorded per shape.
diag::Status paint_shapes(editor::EditorState& editor, db::CellDef& fill, const FillCellPlan& plan) {
  const tech::Technology& tech = *editor.technology;
  std::map<std::string, FillPaint, std::less<>> paints;
  for (const FillShape& shape : plan.shapes) {
    const std::string& name = shape.type.empty() ? shape.layer : shape.type;
    auto found = paints.find(name);
    if (found == paints.end()) {
      diag::Outcome<tech::TileType> type = type_named(tech, name);
      if (!type.ok()) {
        return type.error();
      }
      found = paints.emplace(name, fill_paint(tech, fill, type.value())).first;
    }
    if (diag::Status ok = paint_shape(fill, tech, shape.rect, found->second); !ok.ok()) {
      return ok;
    }
  }
  if (!plan.shapes.empty()) {
    db::mark_modified(fill);
  }
  db::recompute_bbox(fill, editor.drc.compat_settings().magic_compat);
  return diag::Done{};
}

db::PropertyValue rect_value(const db::Rect& r) {
  return db::DimensionList{{r.x0, r.y0, r.x1, r.y1}};
}

// One sky130 tile as the reference's final session holds it: a read-only
// abstract with its COMMENT box, FIXED_BBOX and the copy span of its
// structure in the written output.
diag::Status make_tile(editor::EditorState& editor, db::CellDef& tile, const PlannedTile& planned,
                       const std::string& gds_file) {
  if (tech::Lookup<tech::TileType> comment = editor.technology->find_type("comment"); comment.ok()) {
    (void)db::paint_type(tile, *editor.technology, planned.fixed_bbox, *comment.id);
  }
  db::set_property(tile, "FIXED_BBOX", rect_value(planned.fixed_bbox));
  db::set_property(tile, "GDS_FILE", db::PropertyValue{gds_file});
  db::set_property(tile, "GDS_START", db::PropertyValue{db::DoubleList{{static_cast<std::int64_t>(planned.gds_start)}}});
  db::set_property(tile, "GDS_END", db::PropertyValue{db::DoubleList{{static_cast<std::int64_t>(planned.gds_end)}}});
  tile.flags().vendor_gds = true;
  db::recompute_bbox(tile, editor.drc.compat_settings().magic_compat);
  return diag::Done{};
}

diag::Status place_at_origin(db::CellDef& parent, db::CellDef& child) {
  db::PlaceOptions options;
  return db::place(parent, child, options).ok()
             ? diag::Done{}
             : diag::Status{diag::make(codes::kFillWrite, "fillgen: cannot place " + child.name() + ".")};
}

// The new fill cell with its tiles, each recorded as created.
diag::Outcome<db::CellDef*> build_fill(editor::EditorState& editor, const FillCellPlan& plan, Events& events) {
  std::vector<db::CellDef*> tiles;
  for (const PlannedTile& planned : plan.tiles) {
    diag::Outcome<db::CellDef*> tile = new_cell(editor, planned.name);
    if (!tile.ok()) {
      return tile.error();
    }
    (void)make_tile(editor, *tile.value(), planned, plan.gds_file);
    events.push_back(std::make_unique<def::detail::CreatedCellEvent>(*tile.value()));
    tiles.push_back(tile.value());
  }
  diag::Outcome<db::CellDef*> fill = new_cell(editor, plan.cell_name);
  if (!fill.ok()) {
    return fill.error();
  }
  // Recorded before it is filled: a failed paint or place rolls the cell
  // back too (its undo moves out whatever it holds by then), so no orphan
  // fill cell blocks the next run.
  events.push_back(std::make_unique<def::detail::CreatedCellEvent>(*fill.value()));
  if (diag::Status ok = paint_shapes(editor, *fill.value(), plan); !ok.ok()) {
    return ok.error();
  }
  for (db::CellDef* tile : tiles) {
    if (diag::Status ok = place_at_origin(*fill.value(), *tile); !ok.ok()) {
      return ok.error();
    }
  }
  db::update_bounding_boxes(*fill.value(), *editor.technology);
  return fill.value();
}

void roll_back(editor::EditorState& editor, Events& events) {
  for (auto it = events.rbegin(); it != events.rend(); ++it) {
    (*it)->undo(editor);
  }
  events.clear();
}

void record(editor::EditorState& editor, Events& events) {
  for (auto& event : events) {
    editor.undo.record(std::move(event));
  }
  events.clear();
}

diag::Status apply_steps(editor::EditorState& editor, db::CellDef& top, const FillResult& result, Events& events) {
  if (diag::Status removed = remove_fill(editor, top, events); !removed.ok()) {
    return removed;
  }
  diag::Outcome<db::CellDef*> fill = build_fill(editor, result.plan, events);
  if (!fill.ok()) {
    return fill.error();
  }
  db::PlaceOptions options;
  diag::Outcome<db::CellUse*> use = db::place(top, *fill.value(), options);
  if (!use.ok()) {
    return use.error();
  }
  events.push_back(std::make_unique<FillUseEvent>(top, fill.value()->name(), use.value()->id, true));
  db::update_bounding_boxes(top, *editor.technology);
  const std::string value = digest_property_value(fill_digest(editor, top), result.plan.recipe_id);
  if (diag::Status cap = check_property_value(kFillDigestProperty, value.size(), Limits{}); !cap.ok()) {
    return cap;
  }
  std::optional<db::PropertyValue> before = property_of(top, kFillDigestProperty);
  db::set_property(top, kFillDigestProperty, db::PropertyValue{value});
  events.push_back(std::make_unique<DigestEvent>(top, std::move(before), db::PropertyValue{value}));
  top.flags().modified = true;
  return diag::Done{};
}

}  // namespace

diag::Status apply(editor::EditorState& session, db::CellDef& top, FillResult&& result) {
  Events events;
  diag::Status ok = diag::Done{};
  {
    const undo::ScopedSuspend quiet{session.undo};
    ok = apply_steps(session, top, result, events);
    if (!ok.ok()) {
      roll_back(session, events);
    }
  }
  if (ok.ok()) {
    record(session, events);
  }
  return ok;
}

diag::Status clear_fill(editor::EditorState& session, db::CellDef& top) {
  Events events;
  {
    const undo::ScopedSuspend quiet{session.undo};
    if (diag::Status ok = remove_fill(session, top, events); !ok.ok()) {
      roll_back(session, events);
      return ok;
    }
    if (const std::optional<db::PropertyValue> before = property_of(top, kFillDigestProperty); before) {
      db::set_property(top, kFillDigestProperty, std::nullopt);
      events.push_back(std::make_unique<DigestEvent>(top, before, std::nullopt));
    }
    if (!events.empty()) {
      top.flags().modified = true;
    }
  }
  record(session, events);
  return diag::Done{};
}

}  // namespace hefesto::tapeout::fill
