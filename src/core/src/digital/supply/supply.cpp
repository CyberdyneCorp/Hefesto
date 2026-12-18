// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Supply hookup of block instances (hefesto/digital/supply/supply.hpp;
// digital-flow-mixed-signal "Supply hookup"; design D7; Q-DIGITAL-15, -31,
// -34). Native: no magic-compat difference (the PDN strings, the maps and
// the strap geometry read no setting).
//
// Owner: PLACE.

#include "hefesto/digital/supply/supply.hpp"

#include <memory>
#include <utility>

#include "digital/place/placement_math.hpp"
#include "digital/supply/check_detail.hpp"
#include "digital/supply/pdn_detail.hpp"
#include "digital/supply/strap_detail.hpp"
#include "hefesto/db/diag_codes.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/db/label.hpp"
#include "hefesto/db/paint.hpp"
#include "hefesto/db/property.hpp"
#include "hefesto/db/read_only_hook.hpp"
#include "hefesto/db/use_observer.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/place/place.hpp"
#include "hefesto/drc/commands/reporting.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/lef/session.hpp"
#include "hefesto/undo/db_recorder.hpp"
#include "hefesto/undo/undo_log.hpp"

namespace hefesto::digital {

namespace {

constexpr std::string_view kDrcReport = "DRC-CMD-001";  // drc why's report lines
constexpr std::string_view kUseObserverKey = "digital.supply";  // hook H6

const db::CellUse* block_use(const db::CellDef& parent, std::string_view instance) {
  const db::CellUse* use = db::find_use(parent, instance);
  return use != nullptr && block_name_of(*use->def) ? use : nullptr;
}

/// Keeps only the non-default entries of instances `parent` has.
SupplyMaps normalized(const db::CellDef& parent, SupplyMaps maps) {
  SupplyMaps out;
  for (auto& [instance, map] : maps) {
    if (block_use(parent, instance) == nullptr) {
      continue;
    }
    SupplyMap kept;
    for (auto& [pin, net] : map) {
      if (pin != net) {
        kept.emplace(pin, std::move(net));
      }
    }
    if (!kept.empty()) {
      out.emplace(instance, std::move(kept));
    }
  }
  return out;
}

/// HEFESTO_BLOCK_SUPPLY changed by a command. The database recorder keeps
/// property changes only with magic-compat OFF (Magic does not undo
/// properties); the supply map is a native feature whose edits, renames
/// and deletions undo with their command in both settings, so this event
/// covers magic-compat ON.
class SupplyPropertyEvent final : public undo::Event {
 public:
  SupplyPropertyEvent(db::CellDef& def, std::optional<db::PropertyValue> old_value,
                      std::optional<db::PropertyValue> new_value)
      : def_(&def), old_(std::move(old_value)), new_(std::move(new_value)) {}

  void undo(editor::EditorState& editor) override { apply(editor, old_); }
  void redo(editor::EditorState& editor) override { apply(editor, new_); }
  [[nodiscard]] std::string describe() const override {
    return std::string{kSupplyProperty} + " of " + def_->name();
  }
  [[nodiscard]] bool references(const db::CellDef& def) const override { return &def == def_; }

 private:
  void apply(editor::EditorState& editor, const std::optional<db::PropertyValue>& value) {
    if (!editor.undo.is_live(def_)) {
      return;
    }
    db::set_property(*def_, kSupplyProperty, value);
    db::mark_modified(*def_);
    editor.undo.note_changed(*def_, db::Rect{});
  }

  db::CellDef* def_;
  std::optional<db::PropertyValue> old_;
  std::optional<db::PropertyValue> new_;
};

/// Puts `maps` as the property of editable `parent`, in the open undo step
/// of `recorder` (the session's database recorder; nullptr: unrecorded).
void put_maps(db::CellDef& parent, const SupplyMaps& maps, undo::DbRecorder* recorder) {
  const std::string text = encode_supply_maps(maps);
  std::optional<db::PropertyValue> value;
  if (!text.empty()) {
    value = db::PropertyValue{text};
  }
  const db::PropertyValue* found = parent.properties().find(kSupplyProperty);
  std::optional<db::PropertyValue> old_value = found != nullptr ? std::optional{*found} : std::nullopt;
  if (old_value == value) {
    return;
  }
  if (recorder != nullptr && recorder->magic_compat() && recorder->log().recording()) {
    recorder->log().record(std::make_unique<SupplyPropertyEvent>(parent, old_value, value));
  }
  (void)db::change_property(parent, kSupplyProperty, std::move(value));
  db::mark_modified(parent);
}

diag::Status store_maps(editor::EditorState& editor, db::CellDef& parent, const SupplyMaps& maps) {
  if (parent.flags().no_edit) {
    if (auto explained = db::explain_read_only(parent)) {
      return std::move(*explained);
    }
    return diag::make(db::codes::kNoEditCell, "Cell " + parent.name() + " is not editable.");
  }
  put_maps(parent, maps, editor.undo_recorder.get());
  return diag::Done{};
}

/// Hook H6: an instance of `change.parent` was renamed or removed by any
/// command (or its undo/redo); its supply map entry follows in the same
/// undo step, recorded through the parent's database recorder. A read-only
/// parent keeps the entry until its next load prunes it.
void follow_use_edit(const db::UseChange& change) {
  db::CellDef& parent = *change.parent;
  const db::PropertyValue* value = parent.properties().find(kSupplyProperty);
  if (value == nullptr || parent.flags().no_edit) {
    return;
  }
  auto maps = decode_supply_maps(db::property_text(*value));
  if (!maps) {
    return;
  }
  const auto it = maps.value().find(std::string{change.old_id});
  if (it == maps.value().end()) {
    return;
  }
  SupplyMap entry = std::move(it->second);
  maps.value().erase(it);
  if (change.kind == db::UseChange::Kind::renamed) {
    maps.value()[std::string{change.new_id}] = std::move(entry);
  }
  put_maps(parent, maps.value(), dynamic_cast<undo::DbRecorder*>(parent.recorder()));
}

std::optional<diag::Diagnostic> supply_use_observer(const db::UseChange& change) {
  if (change.parent == nullptr) {
    return std::nullopt;
  }
  if (change.kind != db::UseChange::Kind::read) {
    follow_use_edit(change);
    return std::nullopt;
  }
  auto note = prune_supply_maps(*change.parent);
  if (note && note->severity == diag::Severity::error) {
    note->severity = diag::Severity::warning;  // a malformed map does not fail the cell read
  }
  return note;
}

supply_detail::InstanceSupply instance_supply(const db::CellDef& parent, const db::CellUse& use) {
  supply_detail::InstanceSupply out;
  out.use = &use;
  out.pins = supply_detail::supply_pins(*use.def);
  for (const auto& [pin, net] : effective_supply_map(parent, use.id)) {
    out.nets.emplace(pin, net);
  }
  return out;
}

std::vector<supply_detail::InstanceSupply> block_instances(const db::CellDef& parent) {
  std::vector<supply_detail::InstanceSupply> out;
  for (const auto& use : parent.uses()) {
    if (block_name_of(*use->def)) {
      out.push_back(instance_supply(parent, *use));
    }
  }
  return out;
}

/// The port geometry of `pin` on `type` (or connected to it), else its
/// first port rectangle; in parent coordinates.
std::optional<db::Rect> pin_rect(const db::CellUse& use, std::string_view pin, const tech::Technology& tech,
                                 tech::TileType type) {
  std::optional<db::Rect> first;
  for (const db::Label& l : use.def->labels()) {
    if (!l.is_port() || l.text != pin) {
      continue;
    }
    const db::Rect r = db::apply(use.transform, l.rect);
    if (l.type == type || (l.type != tech::kSpace && tech.connects_to(l.type).test(type))) {
      return r;
    }
    first = first ? first : std::optional{r};
  }
  return first;
}

db::Coord min_width(const editor::EditorState& editor, tech::TileType type) {
  const lef::LayerRecord* record = editor.lefdef.layers.magic_to_lef(type);
  return record != nullptr && record->width && *record->width > 0 ? *record->width : 0;
}

diag::Outcome<db::Point> strap_point(const editor::EditorState& editor, const StrapRequest& request) {
  const PlacementGrid grid = placement_grid(editor);
  auto t = placement_transform(db::Rect{0, 0, 0, 0}, DecimalPoint{request.x, request.y}, DefOrientation::n, grid);
  if (!t) {
    return t.error();
  }
  return db::Point{t.value().c, t.value().f};
}

struct StrapTarget {
  db::CellDef* parent = nullptr;
  const db::CellUse* use = nullptr;
  tech::TileType type = tech::kSpace;
};

diag::Outcome<StrapTarget> strap_target(editor::EditorState& editor, const StrapRequest& request) {
  db::CellDef* parent = editor.edit_cell;
  if (parent == nullptr || parent->flags().no_edit) {
    return diag::make(db::codes::kNoEditCell, "No editable cell to draw the strap in.");
  }
  const db::CellUse* use = block_use(*parent, request.instance);
  if (use == nullptr) {
    return diag::make(codes::kBadName, "No block instance named \"" + request.instance + "\" in " +
                                           parent->name() + ".");
  }
  const auto found = editor.technology->find_type(request.layer);
  if (!found.ok() || !found.id) {
    return diag::make(db::codes::kNoEditCell, "Unknown layer \"" + request.layer + "\".");
  }
  return StrapTarget{parent, use, *found.id};
}

std::vector<diag::Diagnostic> drc_of(editor::EditorState& editor, const db::CellDef& parent, const db::Rect& area) {
  std::vector<diag::Diagnostic> out;
  for (const drc::WhyGroup& g : drc::why_errors(editor, parent, area)) {
    diag::Diagnostic d = diag::make(kDrcReport, "DRC at the strap: " + g.text);
    d.severity = diag::Severity::warning;
    out.push_back(std::move(d));
  }
  return out;
}

}  // namespace

SupplyMaps read_supply_maps(const db::CellDef& parent) {
  const db::PropertyValue* value = parent.properties().find(kSupplyProperty);
  if (value == nullptr) {
    return {};
  }
  auto maps = decode_supply_maps(db::property_text(*value));
  return maps ? normalized(parent, std::move(maps.value())) : SupplyMaps{};
}

diag::Status write_supply_maps(editor::EditorState& editor, db::CellDef& parent, const SupplyMaps& maps) {
  return store_maps(editor, parent, normalized(parent, maps));
}

BlockSupplyPins block_supply_pins(const db::CellDef& block) {
  supply_detail::SupplyPins pins = supply_detail::supply_pins(block);
  return BlockSupplyPins{std::move(pins.power), std::move(pins.ground)};
}

SupplyMap effective_supply_map(const db::CellDef& parent, std::string_view instance) {
  const db::CellUse* use = block_use(parent, instance);
  if (use == nullptr) {
    return {};
  }
  const SupplyMaps stored = read_supply_maps(parent);
  const auto own = stored.find(std::string{instance});
  const supply_detail::SupplyPins pins = supply_detail::supply_pins(*use->def);
  const SupplyMap none;
  const SupplyMap& entries = own != stored.end() ? own->second : none;
  SupplyMap out;
  for (const auto* kind : {&pins.power, &pins.ground}) {
    for (const std::string& pin : *kind) {
      const auto it = entries.find(pin);
      out[pin] = it != entries.end() ? it->second : pin;
    }
  }
  return out;
}

diag::Status set_supply_pins(editor::EditorState& editor, db::CellDef& parent, std::string_view instance,
                             const SupplyMap& pins) {
  const db::CellUse* use = block_use(parent, instance);
  if (use == nullptr) {
    return diag::make(codes::kBadName, "No block instance named \"" + std::string{instance} + "\" in " +
                                           parent.name() + ".");
  }
  const supply_detail::SupplyPins supply = supply_detail::supply_pins(*use->def);
  SupplyMaps maps = read_supply_maps(parent);
  SupplyMap& map = maps[std::string{instance}];
  for (const auto& [pin, net] : pins) {
    if (!supply.contains(pin)) {
      return diag::make(codes::kNoLefMacro, "Block instance " + std::string{instance} + " has no supply pin \"" +
                                                pin + "\".");
    }
    map[pin] = net;
  }
  return write_supply_maps(editor, parent, maps);
}

diag::Status rename_supply_instance(editor::EditorState& editor, db::CellDef& parent, std::string_view old_name,
                                    std::string_view new_name) {
  const db::PropertyValue* value = parent.properties().find(kSupplyProperty);
  auto maps = value != nullptr ? decode_supply_maps(db::property_text(*value)) : diag::Outcome<SupplyMaps>{SupplyMaps{}};
  if (!maps) {
    return maps.error();
  }
  const auto it = maps.value().find(std::string{old_name});
  if (it == maps.value().end()) {
    return diag::Done{};
  }
  SupplyMap moved = std::move(it->second);
  maps.value().erase(it);
  maps.value()[std::string{new_name}] = std::move(moved);
  return write_supply_maps(editor, parent, maps.value());
}

diag::Status drop_supply_instance(editor::EditorState& editor, db::CellDef& parent, std::string_view instance) {
  const db::PropertyValue* value = parent.properties().find(kSupplyProperty);
  if (value == nullptr) {
    return diag::Done{};
  }
  auto maps = decode_supply_maps(db::property_text(*value));
  if (!maps) {
    return maps.error();
  }
  if (maps.value().erase(std::string{instance}) == 0) {
    return diag::Done{};
  }
  return write_supply_maps(editor, parent, maps.value());
}

std::optional<diag::Diagnostic> prune_supply_maps(db::CellDef& parent) {
  const db::PropertyValue* value = parent.properties().find(kSupplyProperty);
  if (value == nullptr) {
    return std::nullopt;
  }
  auto maps = decode_supply_maps(db::property_text(*value));
  if (!maps) {
    return maps.error();
  }
  // Stale: no use of that name at all. The block cells of the parent's uses
  // may not be read yet when this runs at load, so a use is not asked to be
  // a block instance here (read_supply_maps does that).
  std::string stale;
  for (auto it = maps.value().begin(); it != maps.value().end();) {
    if (db::find_use(parent, it->first) == nullptr) {
      stale += (stale.empty() ? "" : " ") + it->first;
      it = maps.value().erase(it);
    } else {
      ++it;
    }
  }
  if (stale.empty()) {
    return std::nullopt;
  }
  const bool no_edit = parent.flags().no_edit;
  parent.flags().no_edit = false;  // a load-time repair, as properties are stored on read-only cells
  const std::string text = encode_supply_maps(maps.value());
  db::set_property(parent, kSupplyProperty, text.empty() ? std::nullopt : std::optional{db::PropertyValue{text}});
  parent.flags().no_edit = no_edit;
  diag::Diagnostic note = diag::make(codes::kConnectionsChanged, "Supply map entries of " + parent.name() +
                                                                     " for missing instances dropped: " + stale);
  note.severity = diag::Severity::info;
  return note;
}

diag::Outcome<SupplyReport> supply_check(const editor::EditorState& editor, const db::CellDef& parent) {
  SupplyReport report;
  const auto issues = supply_detail::check_supplies(parent, *editor.technology, block_instances(parent),
                                                    editor.drc.compat_settings().magic_compat);
  for (const supply_detail::SupplyIssue& issue : issues) {
    diag::Diagnostic d = diag::make(supply_detail::issue_code(issue.kind), supply_detail::issue_text(issue));
    d.location = diag::LayoutLocation{parent.name(), issue.area.x0, issue.area.y0};
    report.findings.push_back(std::move(d));
  }
  return report;
}

PdnOutput pdn_output(const editor::EditorState& /*editor*/, const db::CellDef& parent) {
  std::vector<supply_detail::PdnInstance> instances;
  for (const supply_detail::InstanceSupply& inst : block_instances(parent)) {
    instances.push_back(supply_detail::PdnInstance{inst.use->id, inst.pins, inst.nets});
  }
  PdnOutput out;
  out.entries = supply_detail::pdn_entries(std::move(instances), out.warnings);
  for (diag::Diagnostic& d : out.warnings) {
    d.severity = diag::Severity::warning;  // spec: "warning DIGITAL-PLACE-031"
  }
  return out;
}

std::vector<std::string> pdn_macro_connections(const editor::EditorState& editor, const db::CellDef& parent) {
  return pdn_output(editor, parent).entries;
}

std::string escape_instance_regex(std::string_view instance) {
  return supply_detail::escape_instance_regex(instance);
}

void install_supply_hooks() {
  db::set_use_observer(std::string{kUseObserverKey}, supply_use_observer);
}

diag::Outcome<StrapOutcome> run_strap(editor::EditorState& editor, const StrapRequest& request) {
  auto target = strap_target(editor, request);
  if (!target) {
    return target.error();
  }
  auto point = strap_point(editor, request);
  if (!point) {
    return point.error();
  }
  const StrapTarget& t = target.value();
  const auto pin = pin_rect(*t.use, request.pin, *editor.technology, t.type);
  if (!pin) {
    return diag::make(codes::kNoLefMacro, "Block instance " + request.instance + " has no pin \"" + request.pin +
                                              "\".");
  }
  const supply_detail::StrapShape shape = supply_detail::strap_shape(*pin, point.value(), min_width(editor, t.type));
  if (!shape.rect) {
    const char* why = shape.refusal == supply_detail::StrapRefusal::inside_pin ? "lies inside the pin"
                                                                               : "would need a bend";
    return diag::make(codes::kStrapBend, "A strap from " + request.instance + "/" + request.pin + " to (" +
                                             request.x + ", " + request.y + ") um " + why +
                                             "; only straight straps are drawn.");
  }
  if (auto painted = db::paint(*t.parent, *editor.technology, *shape.rect, t.type); !painted) {
    return painted.error();
  }
  db::recompute_bbox(*t.parent, editor.drc.compat_settings().magic_compat);
  return StrapOutcome{*shape.rect, drc_of(editor, *t.parent, *shape.rect)};
}

diag::Status draw_strap(editor::EditorState& editor, const StrapRequest& request) {
  auto done = run_strap(editor, request);
  if (!done) {
    return done.error();
  }
  return diag::Done{};
}

}  // namespace hefesto::digital
