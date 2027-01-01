// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: SYNC (openspec/changes/m10-diff-collab design D10; see resolve.hpp).

#include "hefesto/collab/merge/resolve.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <numeric>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../diff/diff_detail.hpp"
#include "hefesto/collab/codes.hpp"
#include "hefesto/collab/diff/diff.hpp"
#include "hefesto/collab/regions/region.hpp"
#include "hefesto/collab/snapshot/grid.hpp"
#include "merge_detail.hpp"

namespace hefesto::collab {

namespace {

using Region = std::vector<Box>;
using merge_detail::label_text;

diag::Outcome<Snapshot> read_version(std::string_view text, const char* side, const MergeOptions& options) {
  SnapshotRead read = read_snapshot(text, ReadOptions{options.cell, options.magic_compat, options.limits});
  if (!read.snapshot.partial && !read.snapshot.truncated) {
    return std::move(read.snapshot);
  }
  std::string why;
  for (const diag::Diagnostic& d : read.diagnostics) {
    if (d.severity == diag::Severity::error) {
      why = " (" + d.text + ")";
    }
  }
  return diag::make(codes::kMergeRead,
                    std::string{side} + " of " + options.cell + " cannot be read completely; nothing is resolved" + why);
}

diag::Status to_common_grid(Snapshot& a, Snapshot& b) {
  const std::array<Grid, 2> grids = {a.grid, b.grid};
  const auto grid = common_grid(grids);
  if (!grid.ok()) {
    return grid.error();
  }
  if (auto done = rescale(a, grid.value()); !done.ok()) {
    return done;
  }
  return rescale(b, grid.value());
}

template <typename V, typename Same>
void replace_record(std::vector<V>& records, const std::optional<V>& mine, const std::optional<V>& theirs,
                    const Same& same) {
  const auto at = mine ? std::find_if(records.begin(), records.end(), [&](const V& r) { return same(r, *mine); })
                       : records.end();
  if (at == records.end()) {
    if (theirs) {
      records.push_back(*theirs);
    }
  } else if (theirs) {
    *at = *theirs;
  } else {
    records.erase(at);
  }
}

template <typename V>
void replace_named(std::map<std::string, V, std::less<>>& records, const std::string& name,
                   const std::optional<V>& theirs) {
  if (theirs) {
    records[name] = *theirs;
  } else {
    records.erase(name);
  }
}

// The key of the merge and the diff: ports by text and index, other labels
// by text, type and rectangle.
bool same_label_key(const LabelRec& a, const LabelRec& b) {
  if (a.is_port != b.is_port || a.text != b.text) {
    return false;
  }
  return a.is_port ? a.port_index == b.port_index : a.type == b.type && a.rect == b.rect;
}

// The label equal to `mine`, else the first with its key.
void replace_label(std::vector<LabelRec>& labels, const std::optional<LabelRec>& mine,
                   const std::optional<LabelRec>& theirs) {
  const auto equal = [](const LabelRec& a, const LabelRec& b) { return label_text(a) == label_text(b); };
  const bool exact = mine && std::any_of(labels.begin(), labels.end(), [&](const LabelRec& l) { return equal(l, *mine); });
  if (exact) {
    replace_record(labels, mine, theirs, equal);
  } else {
    replace_record(labels, mine, theirs, same_label_key);
  }
}

const TypePaint& paint_of(const Snapshot& s, const std::string& type) {
  static const TypePaint kNone;
  const auto it = s.paint.find(type);
  return it == s.paint.end() ? kNone : it->second;
}

Region symmetric(const Region& a, const Region& b) {
  return regions::unite(regions::subtract(a, b), regions::subtract(b, a));
}

}  // namespace

void Resolution::apply(const Edit& edit, Snapshot& cell) {
  for (const auto& [type, e] : edit.paint) {
    TypePaint& paint = cell.paint[type];
    paint.rects = regions::unite(regions::subtract(paint.rects, regions::canonical(e.erase)), regions::canonical(e.add));
    std::set<Tri> tris(paint.tris.begin(), paint.tris.end());
    for (const Tri& t : e.erase_tris) {
      tris.erase(t);
    }
    tris.insert(e.add_tris.begin(), e.add_tris.end());
    paint.tris.assign(tris.begin(), tris.end());
  }
  for (const auto& e : edit.uses) {
    replace_record(cell.uses, e.mine, e.theirs, [](const UseRec& a, const UseRec& b) { return a.id == b.id; });
  }
  for (const auto& e : edit.labels) {
    replace_label(cell.labels, e.mine, e.theirs);
  }
  for (const auto& [name, theirs] : edit.properties) {
    replace_named(cell.properties, name, theirs);
  }
  for (const auto& [name, theirs] : edit.elements) {
    replace_named(cell.elements, name, theirs);
  }
}

diag::Outcome<std::string> Resolution::result(std::span<const Take> takes) const {
  const auto open = static_cast<std::size_t>(std::count(takes.begin(), takes.end(), Take::undecided));
  if (takes.size() != choices_.size() || open > 0) {
    return diag::make(codes::kMergeUnresolved,
                      "Resolve every conflict first (" + std::to_string(open) + " left); nothing is written");
  }
  const auto theirs = static_cast<std::size_t>(std::count(takes.begin(), takes.end(), Take::theirs));
  if (theirs == 0) {
    return mine_text_;
  }
  Snapshot cell = mine_;
  for (std::size_t i = 0; i < takes.size(); ++i) {
    if (takes[i] == Take::theirs) {
      if (choices_[i].mine_only) {
        return *choices_[i].mine_only;
      }
      apply(edits_[i], cell);
    }
  }
  if (theirs == takes.size() && theirs_text_) {
    return *theirs_text_;
  }
  if (tech_ == nullptr) {
    return diag::make(codes::kMergeNoTechnology, "Technology " + mine_.tech + " is not available; nothing is written");
  }
  cell.timestamp = std::max(cell.timestamp, theirs_timestamp_);
  if (!theirs_check_.rects.empty() || !theirs_check_.tris.empty()) {
    // A mix of both versions: what either marks stays to be checked.
    TypePaint& check = cell.paint[std::string{kCheckPaint}];
    check.rects = regions::unite(check.rects, theirs_check_.rects);
    std::set<Tri> tris(check.tris.begin(), check.tris.end());
    tris.insert(theirs_check_.tris.begin(), theirs_check_.tris.end());
    check.tris.assign(tris.begin(), tris.end());
  }
  return merge_detail::write_result(cell, *tech_);
}

/// Fills a Resolution; the two entry points below use one each.
class ResolutionBuilder {
 public:
  ResolutionBuilder(std::string_view mine_text, const tech::Technology* tech, const MergeOptions& options)
      : options_(options) {
    out_.mine_text_ = std::string{mine_text};
    out_.tech_ = tech;
  }

  diag::Outcome<Resolution> versions(std::string_view theirs_text) {
    auto mine = read_version(out_.mine_text_, "My version", options_);
    if (!mine.ok()) {
      return mine.error();
    }
    auto theirs = read_version(theirs_text, "The other version", options_);
    if (!theirs.ok()) {
      return theirs.error();
    }
    out_.mine_ = std::move(mine).value();
    theirs_ = std::move(theirs).value();
    out_.theirs_text_ = std::string{theirs_text};
    out_.theirs_timestamp_ = theirs_.timestamp;
    if (out_.mine_.tech != theirs_.tech) {
      whole_cell("technology", {}, {"mine " + out_.mine_.tech, "theirs " + theirs_.tech});
      return std::move(out_);
    }
    if (auto grid = to_common_grid(out_.mine_, theirs_); !grid.ok()) {
      return grid.error();
    }
    out_.theirs_check_ = paint_of(theirs_, std::string{kCheckPaint});
    const CellReport report = diff_cells(out_.mine_, theirs_);
    if (out_.tech_ == nullptr && differs(report)) {
      whole_cell("no-technology", out_.mine_.tech, {});
      return std::move(out_);
    }
    if (auto done = region_choices(report); !done.ok()) {
      return done.error();
    }
    record_choices(report);
    return std::move(out_);
  }

  diag::Outcome<Resolution> sidecar(const Sidecar& sidecar, std::optional<std::string> theirs_file) {
    auto merged = read_version(out_.mine_text_, "The merged file", options_);
    if (!merged.ok()) {
      return merged.error();
    }
    out_.mine_ = std::move(merged).value();
    // The merged file and the sidecar's boxes on one grid.
    const std::array<Grid, 2> grids = {out_.mine_.grid, sidecar.scale};
    const auto grid = common_grid(grids);
    if (!grid.ok()) {
      return grid.error();
    }
    if (auto done = rescale(out_.mine_, grid.value()); !done.ok()) {
      return done.error();
    }
    for (const Conflict& c : sidecar.conflicts) {
      if (auto done = conflict_choice(c, sidecar.scale, theirs_file.has_value()); !done.ok()) {
        return done.error();
      }
    }
    // Theirs' file is the result only where nothing of it was merged: a
    // whole-cell conflict, which is then the only one.
    if (sidecar.conflicts.size() == 1 && whole(sidecar.conflicts.front())) {
      out_.theirs_text_ = std::move(theirs_file);
    }
    return std::move(out_);
  }

 private:
  using Edit = Resolution::Edit;

  static bool whole(const Conflict& c) { return c.kind == "technology" || c.kind == "no-technology"; }

  static bool differs(const CellReport& r) {
    return !r.paint.empty() || !r.instances.empty() || !r.labels.empty() || !r.properties.empty() ||
           !r.elements.empty();
  }

  void add(Choice choice, Edit edit) {
    out_.choices_.push_back(std::move(choice));
    out_.edits_.push_back(std::move(edit));
  }

  void whole_cell(std::string kind, std::string where, std::vector<std::string> changes) {
    Choice choice;
    choice.kind = std::move(kind);
    choice.where = std::move(where);
    choice.changes = std::move(changes);
    add(std::move(choice), {});
  }

  // ---- two versions ----

  /// A changed instance: the record on each side and the boxes it covers.
  struct InstanceItem {
    std::string id;
    std::string change;
    Resolution::RecordEdit<UseRec> edit;
  };

  /// One rectangle or triangle of the paint diff.
  struct PaintItem {
    const PaintDiff* diff = nullptr;
    const Box* box = nullptr;  // a rectangle, or
    const Tri* tri = nullptr;  // a triangle
    bool added = false;        // in theirs only
  };

  static std::optional<UseRec> use_of(const Snapshot& s, const std::string& id) {
    const auto at = std::find_if(s.uses.begin(), s.uses.end(), [&](const UseRec& u) { return u.id == id; });
    return at == s.uses.end() ? std::nullopt : std::optional<UseRec>{*at};
  }

  static std::string change_name(const InstanceDiff& d) {
    static constexpr std::array<const char*, 6> kNames = {"only in theirs", "only in mine", "moved",
                                                          "transformed",    "array changed", "renamed"};
    return kNames.at(static_cast<std::size_t>(d.change));
  }

  void add_paint_items(const PaintDiff& d) {
    for (const bool added : {true, false}) {
      for (const Box& b : added ? d.added : d.removed) {
        paint_items_.push_back(PaintItem{&d, &b, nullptr, added});
        boxes_.push_back(b);
      }
      for (const Tri& t : added ? d.added_tris : d.removed_tris) {
        paint_items_.push_back(PaintItem{&d, nullptr, &t, added});
        boxes_.push_back(t.box);
      }
    }
  }

  // All entries of one id are one record on each side, so one item.
  void add_instance_item(const InstanceDiff& d) {
    if (instances_.empty() || instances_.back().id != d.id) {
      const std::string& theirs = d.change == InstanceChange::renamed ? d.to->id : d.id;
      instances_.push_back(InstanceItem{d.id, change_name(d), {use_of(out_.mine_, d.id), use_of(theirs_, theirs)}});
    } else {
      instances_.back().change += ", " + change_name(d);
    }
    for (const Box& b : d.boxes) {
      box_instance_.push_back(instances_.size() - 1);
      boxes_.push_back(b);
    }
  }

  std::size_t root(std::size_t i) const {
    while (joined_[i] != i) {
      i = joined_[i];
    }
    return i;
  }

  // Regions that hold the same instance are decided together: the record is
  // one thing, whatever it covered before and after a move.
  void join_regions(const std::vector<regions::Component>& components) {
    joined_.resize(components.size());
    std::iota(joined_.begin(), joined_.end(), std::size_t{0});
    std::vector<std::size_t> first(instances_.size(), components.size());
    for (std::size_t c = 0; c < components.size(); ++c) {
      for (const std::size_t m : components[c].members) {
        if (m < paint_items_.size()) {
          continue;
        }
        std::size_t& seen = first[box_instance_[m - paint_items_.size()]];
        if (seen == components.size()) {
          seen = c;
        }
        const std::size_t a = root(seen);
        const std::size_t b = root(c);
        joined_[std::max(a, b)] = std::min(a, b);
      }
    }
  }

  static void add_paint_edit(const PaintItem& item, Edit& edit) {
    Resolution::PaintEdit& e = edit.paint[item.diff->type];
    if (item.box != nullptr) {
      (item.added ? e.add : e.erase).push_back(*item.box);
    } else {
      (item.added ? e.add_tris : e.erase_tris).push_back(*item.tri);
    }
  }

  static std::vector<std::string> paint_changes(const Edit& edit) {
    std::vector<std::string> out;
    for (const auto& [type, e] : edit.paint) {
      const bool mine = !e.erase.empty() || !e.erase_tris.empty();
      const bool theirs = !e.add.empty() || !e.add_tris.empty();
      out.push_back(type + (mine && theirs ? " differs" : (mine ? " only in mine" : " only in theirs")));
    }
    return out;
  }

  static Box hull(const Box& a, const Box& b) {
    return Box{std::min(a.l, b.l), std::min(a.b, b.b), std::max(a.r, b.r), std::max(a.t, b.t)};
  }

  Choice region_choice(const std::vector<regions::Component>& components, const std::vector<std::size_t>& group,
                       Edit& edit) const {
    Choice choice;
    choice.kind = "region";
    choice.regions = group;
    std::set<std::size_t> held;
    for (const std::size_t c : group) {
      choice.box = choice.box ? hull(*choice.box, components[c].box) : components[c].box;
      for (const std::size_t m : components[c].members) {
        if (m < paint_items_.size()) {
          add_paint_edit(paint_items_[m], edit);
        } else {
          held.insert(box_instance_[m - paint_items_.size()]);
        }
      }
    }
    choice.changes = paint_changes(edit);
    for (const std::size_t i : held) {
      choice.changes.push_back(instances_[i].id + " " + instances_[i].change);
      edit.uses.push_back(instances_[i].edit);
    }
    return choice;
  }

  diag::Status region_choices(const CellReport& report) {
    for (const PaintDiff& d : report.paint) {
      add_paint_items(d);
    }
    for (const InstanceDiff& d : report.instances) {
      add_instance_item(d);
    }
    bool truncated = false;
    const auto components = regions::components(boxes_, options_.limits.regions, truncated);
    if (truncated) {
      return diag::make(codes::kLimitRegions, "The versions of " + options_.cell + " differ in more than " +
                                                  std::to_string(options_.limits.regions) +
                                                  " regions (limit COLLAB-LIMIT-003, difference regions, " +
                                                  std::to_string(options_.limits.regions) + "); nothing is resolved");
    }
    join_regions(components);
    std::map<std::size_t, std::vector<std::size_t>> groups;
    for (std::size_t c = 0; c < components.size(); ++c) {
      groups[root(c)].push_back(c);
    }
    for (const auto& [first, group] : groups) {
      Edit edit;
      Choice choice = region_choice(components, group, edit);
      add(std::move(choice), std::move(edit));
    }
    return diag::Done{};
  }

  static std::string record_change(RecordChange change) {
    return change == RecordChange::changed ? "differs"
                                           : (change == RecordChange::added ? "only in theirs" : "only in mine");
  }

  void record_choices(const CellReport& report) {
    for (const LabelDiff& d : report.labels) {
      const LabelRec& l = d.from ? *d.from : *d.to;
      Choice choice;
      choice.kind = l.is_port ? "port" : "label";
      choice.where = l.is_port ? l.text + " " + std::to_string(l.port_index) : l.text;
      choice.box = Box{l.rect[0], l.rect[1], l.rect[2], l.rect[3]};
      choice.changes = {l.text + " " + record_change(d.change)};
      Edit edit;
      edit.labels.push_back({d.from, d.to});
      add(std::move(choice), std::move(edit));
    }
    for (const NamedDiff& d : report.properties) {
      Edit edit;
      edit.properties.emplace_back(d.name, named(theirs_.properties, d.name));
      add(named_choice("property", d), std::move(edit));
    }
    for (const NamedDiff& d : report.elements) {
      Edit edit;
      edit.elements.emplace_back(d.name, named(theirs_.elements, d.name));
      add(named_choice("element", d), std::move(edit));
    }
  }

  static Choice named_choice(std::string kind, const NamedDiff& d) {
    Choice choice;
    choice.kind = std::move(kind);
    choice.where = d.name;
    choice.changes = {d.name + " " + record_change(d.change)};
    return choice;
  }

  template <typename V>
  static std::optional<V> named(const std::map<std::string, V, std::less<>>& records, const std::string& name) {
    const auto at = records.find(name);
    return at == records.end() ? std::nullopt : std::optional<V>{at->second};
  }

  // ---- a sidecar ----

  diag::Status conflict_choice(const Conflict& c, const Grid& scale, bool have_theirs) {
    Choice choice;
    choice.kind = c.kind;
    choice.where = c.where;
    Edit edit;
    if (whole(c)) {
      choice.changes = {"mine " + c.ours.record.value_or(""), "theirs " + c.theirs.record.value_or("")};
      if (!have_theirs) {
        choice.mine_only = cannot_take(c, "their file is no longer available");
      }
    } else if (c.kind == "paint") {
      if (auto done = paint_conflict(c, scale, choice, edit); !done.ok()) {
        return done;
      }
    } else if (auto done = record_conflict(c, scale, edit); !done.ok()) {
      return done;
    }
    if (c.box) {
      Snapshot frame = on_scale(scale);
      frame.labels.push_back(LabelRec{});
      frame.labels.back().rect = {c.box->l, c.box->b, c.box->r, c.box->t};
      if (auto done = rescale(frame, out_.mine_.grid); !done.ok()) {
        return done;
      }
      const auto& r = frame.labels.back().rect;
      choice.box = Box{r[0], r[1], r[2], r[3]};
    }
    add(std::move(choice), std::move(edit));
    return diag::Done{};
  }

  static Snapshot on_scale(const Grid& scale) {
    Snapshot s;
    s.grid = scale;
    return s;
  }

  static diag::Diagnostic cannot_take(const Conflict& c, const std::string& why) {
    return diag::make(codes::kMergeUnresolved,
                      "Theirs cannot be taken for conflict " + c.kind + (c.where.empty() ? "" : " " + c.where) + ": " + why);
  }

  static diag::Outcome<Snapshot> paint_side(const ConflictSide& side, const Grid& scale) {
    Snapshot s = on_scale(scale);
    for (const auto& [type, boxes] : side.paint) {
      if (std::any_of(boxes.begin(), boxes.end(), [](const Box& b) { return b.l >= b.r || b.b >= b.t; })) {
        return diag::make(codes::kMergeSidecar, "The conflict sidecar is not schema 1: an empty " + type + " rectangle");
      }
      s.paint[type].rects = regions::canonical(boxes);
    }
    for (const auto& [type, tris] : side.tris) {
      s.paint[type].tris = tris;
    }
    return s;
  }

  static Region change(const Snapshot& a, const Snapshot& b, const std::set<std::string>& types) {
    Region out;
    for (const std::string& type : types) {
      const TypePaint& pa = paint_of(a, type);
      const TypePaint& pb = paint_of(b, type);
      out = regions::unite(out, symmetric(pa.rects, pb.rects));
      Region boxes;
      std::vector<Tri> only;
      const std::set<Tri> sa(pa.tris.begin(), pa.tris.end());
      const std::set<Tri> sb(pb.tris.begin(), pb.tris.end());
      std::set_symmetric_difference(sa.begin(), sa.end(), sb.begin(), sb.end(), std::back_inserter(only));
      for (const Tri& t : only) {
        boxes.push_back(t.box);
      }
      out = regions::unite(out, regions::canonical(boxes));
    }
    return out;
  }

  /// The merge's conflict region (paint_merge.cpp) from what the sidecar
  /// keeps of the three sides: the component whose box is the conflict's.
  /// Only one can have it: two components that both span the box would
  /// cross, and be one.
  static std::optional<Region> conflict_region(const Snapshot& base, const Snapshot& ours, const Snapshot& theirs,
                                               const std::set<std::string>& types, const Box& box) {
    const Region both = regions::intersect(regions::intersect(change(ours, base, types), change(theirs, base, types)),
                                           regions::intersect(change(ours, theirs, types), Region{box}));
    bool truncated = false;
    for (const regions::Component& c :
         regions::components(both, std::numeric_limits<std::size_t>::max(), truncated)) {
      if (c.box == box) {
        Region region;
        for (const std::size_t m : c.members) {
          region.push_back(both[m]);
        }
        return regions::canonical(region);
      }
    }
    return std::nullopt;
  }

  static bool overlaps(const Region& region, const Box& box) {
    return !regions::intersect(region, Region{box}).empty();
  }

  static bool holds(const Region& region, const Box& box) {
    return regions::subtract(Region{box}, region).empty();
  }

  diag::Status paint_conflict(const Conflict& c, const Grid& scale, Choice& choice, Edit& edit) {
    std::array<Snapshot, 3> sides;
    const std::array<const ConflictSide*, 3> from = {&c.base, &c.ours, &c.theirs};
    std::set<std::string> types;
    for (std::size_t i = 0; i < sides.size(); ++i) {
      auto side = paint_side(*from[i], scale);
      if (!side.ok()) {
        return side.error();
      }
      sides[i] = std::move(side).value();
      for (const auto& [type, paint] : sides[i].paint) {
        types.insert(type);
      }
    }
    std::optional<Region> region;
    if (c.box && c.box->l < c.box->r && c.box->b < c.box->t) {
      region = conflict_region(sides[0], sides[1], sides[2], types, *c.box);
    }
    if (!region) {
      choice.mine_only = cannot_take(c, "the sidecar does not describe its region");
      return diag::Done{};
    }
    Snapshot area = on_scale(scale);
    area.paint["region"].rects = *region;
    for (Snapshot* s : {&area, &sides[2]}) {
      if (auto done = rescale(*s, out_.mine_.grid); !done.ok()) {
        return done;
      }
    }
    fill_paint_edit(area.paint["region"].rects, sides[2], types, c, choice, edit);
    choice.changes = paint_changes(edit);
    return diag::Done{};
  }

  void fill_paint_edit(const Region& region, const Snapshot& theirs, const std::set<std::string>& types,
                       const Conflict& c, Choice& choice, Edit& edit) const {
    for (const std::string& type : types) {
      Resolution::PaintEdit& e = edit.paint[type];
      e.erase = regions::intersect(paint_of(out_.mine_, type).rects, region);
      e.add = regions::intersect(paint_of(theirs, type).rects, region);
      for (const Tri& t : paint_of(out_.mine_, type).tris) {
        if (!overlaps(region, t.box)) {
          continue;
        }
        if (!holds(region, t.box)) {
          choice.mine_only = cannot_take(c, "a " + type + " triangle lies partly outside the conflict");
        }
        e.erase_tris.push_back(t);
      }
      for (const Tri& t : paint_of(theirs, type).tris) {
        if (overlaps(region, t.box)) {
          e.add_tris.push_back(t);
        }
      }
    }
  }

  /// The one record of `side`, read back from its cell-file text.
  diag::Outcome<Snapshot> record_side(const Conflict& c, const ConflictSide& side, const Grid& scale) const {
    std::string text = "magic\ntech conflict\nmagscale " + std::to_string(scale.num) + " " + std::to_string(scale.den) + "\n";
    if (side.record) {
      if (c.kind == "label" || c.kind == "port") {
        text += "<< labels >>\n";
      } else if (c.kind == "property") {
        text += "<< properties >>\n";
      } else if (c.kind == "element") {
        text += "<< elements >>\n";
      }
      text += *side.record + "\n";
    }
    SnapshotRead read = read_snapshot(text + "<< end >>\n", ReadOptions{options_.cell, options_.magic_compat, options_.limits});
    Snapshot& s = read.snapshot;
    const std::size_t records = s.uses.size() + s.labels.size() + s.properties.size() + s.elements.size();
    if (s.partial || s.truncated || !s.paint.empty() || records != (side.record ? 1U : 0U)) {
      return diag::make(codes::kMergeSidecar, "The conflict sidecar is not schema 1: conflict " + c.kind + " " +
                                                  c.where + " does not hold one record");
    }
    if (auto done = rescale(s, out_.mine_.grid); !done.ok()) {
      return done.error();
    }
    return std::move(read.snapshot);
  }

  template <typename V>
  static std::optional<V> front(const std::vector<V>& records) {
    return records.empty() ? std::nullopt : std::optional<V>{records.front()};
  }

  diag::Status record_conflict(const Conflict& c, const Grid& scale, Edit& edit) const {
    auto ours = record_side(c, c.ours, scale);
    if (!ours.ok()) {
      return ours.error();
    }
    auto theirs = record_side(c, c.theirs, scale);
    if (!theirs.ok()) {
      return theirs.error();
    }
    const Snapshot& o = ours.value();
    const Snapshot& t = theirs.value();
    if (c.kind == "instance") {
      edit.uses.push_back({front(o.uses), front(t.uses)});
    } else if (c.kind == "label" || c.kind == "port") {
      edit.labels.push_back({front(o.labels), front(t.labels)});
    } else if (c.kind == "property") {
      edit.properties.emplace_back(c.where, named(t.properties, c.where));
    } else {
      edit.elements.emplace_back(c.where, named(t.elements, c.where));
    }
    return diag::Done{};
  }

  const MergeOptions& options_;
  Resolution out_;
  Snapshot theirs_;
  std::vector<Box> boxes_;  // paint items, then instance boxes
  std::vector<PaintItem> paint_items_;
  std::vector<InstanceItem> instances_;
  std::vector<std::size_t> box_instance_;  // the instance of each instance box
  std::vector<std::size_t> joined_;        // region -> an earlier region decided with it
};

diag::Outcome<Resolution> resolve_versions(std::string_view mine, std::string_view theirs,
                                           const tech::Technology* tech, const MergeOptions& options) {
  return ResolutionBuilder{mine, tech, options}.versions(theirs);
}

diag::Outcome<Resolution> resolve_sidecar(std::string_view merged, const Sidecar& sidecar,
                                          std::optional<std::string> theirs_file, const tech::Technology* tech,
                                          const MergeOptions& options) {
  return ResolutionBuilder{merged, tech, options}.sidecar(sidecar, std::move(theirs_file));
}

}  // namespace hefesto::collab
