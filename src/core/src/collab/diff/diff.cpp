// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The diff of two sides (openspec/changes/m10-diff-collab design D6, D14):
// read every cell the scope needs, put all of them on one common grid,
// compare, then add the difference regions and apply the report limits
// (Q-COLLAB-21).
//
// Owner: DIFF.

#include "hefesto/collab/diff/diff.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "diff_detail.hpp"
#include "hefesto/collab/codes.hpp"
#include "hefesto/collab/regions/region.hpp"
#include "hefesto/collab/snapshot/grid.hpp"

namespace hefesto::collab {

namespace {

using CellMap = std::map<std::string, Snapshot, std::less<>>;

// The cells of one side that the scope needs, read in breadth-first order
// from the top (children by name; the first file found for a name wins).
struct SideCells {
  CellMap cells;
  std::string top;
};

class Reader {
 public:
  Reader(const DiffOptions& options, Report& report) : options_(options), report_(report) {}

  Snapshot read(const std::string& cell, const std::string& text) {
    ReadOptions ro;
    ro.cell = cell;
    ro.magic_compat = options_.magic_compat;
    ro.limits = options_.limits;
    SnapshotRead r = read_snapshot(text, ro);
    report_.diagnostics.insert(report_.diagnostics.end(), r.diagnostics.begin(), r.diagnostics.end());
    return std::move(r.snapshot);
  }

  // The top and, for `hier` and `flat`, every reachable child.
  SideCells read_side(const Side& side, std::set<std::string, std::less<>>& names) {
    SideCells out;
    out.top = side.cell;
    if (side.empty) {
      return out;
    }
    std::deque<std::pair<std::string, std::string>> queue;  // cell, location
    out.cells.emplace(side.cell, read(side.cell, side.top.text));
    names.insert(side.cell);
    queue.emplace_back(side.cell, side.top.location);
    while (options_.scope != Scope::cell && !queue.empty() && side.resolve) {
      const auto [cell, location] = queue.front();
      queue.pop_front();
      const std::vector<UseRec> uses = out.cells.at(cell).uses;
      for (const UseRec& use : uses) {
        if (out.cells.contains(use.child) || !admit(use.child, names)) {
          continue;
        }
        if (auto child = side.resolve(location, use)) {
          out.cells.emplace(use.child, read(use.child, child->text));
          queue.emplace_back(use.child, child->location);
        }
      }
    }
    return out;
  }

 private:
  // COLLAB-LIMIT-004: at most `hier_cells` distinct cells over both sides.
  bool admit(const std::string& name, std::set<std::string, std::less<>>& names) {
    if (names.contains(name)) {
      return true;
    }
    if (names.size() >= options_.limits.hier_cells) {
      if (!cells_limited_) {
        report_.diagnostics.push_back(diag::make(
            codes::kLimitCells, "More than " + std::to_string(options_.limits.hier_cells) +
                                    " cells in the diff (limit COLLAB-LIMIT-004, cells in a hier diff, " +
                                    std::to_string(options_.limits.hier_cells) + "); the rest are not read"));
        report_.truncated = true;
        cells_limited_ = true;
      }
      return false;
    }
    names.insert(name);
    return true;
  }

  const DiffOptions& options_;
  Report& report_;
  bool cells_limited_ = false;
};

// Puts every cell of both sides on their common grid.
bool to_common_grid(SideCells& a, SideCells& b, Report& report) {
  std::vector<Grid> grids;
  for (const auto* side : {&a, &b}) {
    for (const auto& [name, s] : side->cells) {
      grids.push_back(s.grid);
    }
  }
  auto grid = common_grid(grids);
  if (!grid.ok()) {
    report.diagnostics.push_back(grid.error());
    return false;
  }
  for (auto* side : {&a, &b}) {
    for (auto& [name, s] : side->cells) {
      if (auto done = rescale(s, grid.value()); !done.ok()) {
        report.diagnostics.push_back(done.error());
        return false;
      }
    }
  }
  report.scale = grid.value();
  return true;
}

// --- flat scope ----------------------------------------------------------

using Affine = std::array<std::int64_t, 6>;

Affine compose(const Affine& outer, const Affine& inner) {
  using diff_detail::sat_add;
  using diff_detail::sat_mul;
  const auto dot = [](std::int64_t p, std::int64_t q, std::int64_t r, std::int64_t s) {
    return sat_add(sat_mul(p, q), sat_mul(r, s));
  };
  return {dot(outer[0], inner[0], outer[1], inner[3]),
          dot(outer[0], inner[1], outer[1], inner[4]),
          sat_add(dot(outer[0], inner[2], outer[1], inner[5]), outer[2]),
          dot(outer[3], inner[0], outer[4], inner[3]),
          dot(outer[3], inner[1], outer[4], inner[4]),
          sat_add(dot(outer[3], inner[2], outer[4], inner[5]), outer[5])};
}

Box map_box(const Affine& t, const Box& b) {
  const auto [x0, y0] = diff_detail::apply(t, b.l, b.b);
  const auto [x1, y1] = diff_detail::apply(t, b.r, b.t);
  return Box{std::min(x0, x1), std::min(y0, y1), std::max(x0, x1), std::max(y0, y1)};
}

Tri map_tri(const Affine& t, const Tri& tri) {
  const Box box = map_box(t, tri.box);
  const bool west = tri.corner == Corner::nw || tri.corner == Corner::sw;
  const bool north = tri.corner == Corner::nw || tri.corner == Corner::ne;
  const auto [x, y] = diff_detail::apply(t, west ? tri.box.l : tri.box.r, north ? tri.box.t : tri.box.b);
  const bool new_west = x == box.l;
  const bool new_north = y == box.t;
  const Corner corner = new_north ? (new_west ? Corner::nw : Corner::ne) : (new_west ? Corner::sw : Corner::se);
  return Tri{box, corner};
}

class Flattener {
 public:
  Flattener(const CellMap& cells, const Limits& limits, Report& report)
      : cells_(cells), limits_(limits), report_(report) {}

  std::map<std::string, TypePaint, std::less<>> run(const std::string& top) {
    walk(top, Affine{1, 0, 0, 0, 1, 0});
    for (auto& [type, paint] : out_) {
      paint.rects = regions::canonical(paint.rects);
      std::sort(paint.tris.begin(), paint.tris.end());
      paint.tris.erase(std::unique(paint.tris.begin(), paint.tris.end()), paint.tris.end());
    }
    return std::move(out_);
  }

 private:
  bool count(std::size_t n) {
    records_ += n;
    if (records_ <= limits_.rects_per_cell) {
      return true;
    }
    if (!limited_) {
      report_.diagnostics.push_back(diag::make(
          codes::kLimitRects, "The flattened layout has more than " + std::to_string(limits_.rects_per_cell) +
                                  " rectangles (limit COLLAB-LIMIT-001, rectangles per side per cell, " +
                                  std::to_string(limits_.rects_per_cell) + "); nothing past it is read"));
      report_.truncated = true;
      limited_ = true;
    }
    return false;
  }

  void add_paint(const Snapshot& s, const Affine& t) {
    for (const auto& [type, paint] : s.paint) {
      if (!count(paint.rects.size() + paint.tris.size())) {
        return;
      }
      TypePaint& dst = out_[type];
      for (const Box& b : paint.rects) {
        dst.rects.push_back(map_box(t, b));
      }
      for (const Tri& tri : paint.tris) {
        dst.tris.push_back(map_tri(t, tri));
      }
    }
  }

  // Every array element of `use`; each placement counts toward the
  // rectangle limit, so an empty child in a huge array still stops.
  void place(const UseRec& use, const Affine& t) {
    const auto [nx, ny] = diff_detail::element_counts(use);
    for (std::int64_t j = 0; j < ny && !limited_; ++j) {
      for (std::int64_t i = 0; i < nx && count(1); ++i) {
        const auto [ox, oy] = diff_detail::element_offset(use, i, j);
        walk(use.child, compose(t, Affine{1, 0, ox, 0, 1, oy}));
      }
    }
  }

  void walk(const std::string& name, const Affine& t) {
    const auto it = cells_.find(name);
    if (it == cells_.end() || limited_ || !path_.insert(name).second) {
      return;  // missing child, limit reached, or a circular use
    }
    add_paint(it->second, t);
    for (const UseRec& use : it->second.uses) {
      place(use, compose(t, use.transform));
    }
    path_.erase(name);
  }

  const CellMap& cells_;
  const Limits& limits_;
  Report& report_;
  std::map<std::string, TypePaint, std::less<>> out_;
  std::set<std::string, std::less<>> path_;
  std::uint64_t records_ = 0;
  bool limited_ = false;
};

// --- regions and limits ------------------------------------------------

std::size_t paint_entries(const PaintDiff& p) {
  return p.added.size() + p.removed.size() + p.added_tris.size() + p.removed_tris.size();
}

void add_regions(CellReport& cell, const Limits& limits, Report& report) {
  std::vector<Box> items;
  std::size_t paint_items = 0;
  for (const PaintDiff& p : cell.paint) {
    items.insert(items.end(), p.added.begin(), p.added.end());
    items.insert(items.end(), p.removed.begin(), p.removed.end());
    for (const auto* tris : {&p.added_tris, &p.removed_tris}) {
      for (const Tri& tri : *tris) {
        items.push_back(tri.box);
      }
    }
  }
  paint_items = items.size();
  for (const InstanceDiff& d : cell.instances) {
    items.insert(items.end(), d.boxes.begin(), d.boxes.end());
  }
  bool truncated = false;
  for (const regions::Component& c : regions::components(items, limits.regions, truncated)) {
    RegionDiff r{c.box, 0, 0};
    for (const std::size_t m : c.members) {
      ++(m < paint_items ? r.paint : r.instances);
    }
    cell.regions.push_back(r);
  }
  if (truncated) {
    report.truncated = true;
    report.diagnostics.push_back(diag::make(
        codes::kLimitRegions, "Cell " + cell.name + " has more than " + std::to_string(limits.regions) +
                                  " difference regions (limit COLLAB-LIMIT-003, difference regions, " +
                                  std::to_string(limits.regions) + "); the first are listed"));
  }
}

void limit_diagnostic(const CellReport& cell, std::string_view category, const Limits& limits, Report& report) {
  report.truncated = true;
  report.diagnostics.push_back(diag::make(
      codes::kLimitChanges, "Cell " + cell.name + " has more than " + std::to_string(limits.changes_per_category) +
                                " " + std::string{category} + " changes (limit COLLAB-LIMIT-002, reported changes "
                                "per category, " + std::to_string(limits.changes_per_category) +
                                "); the report lists the first " + std::to_string(limits.changes_per_category)));
}

template <typename T>
void limit_list(std::vector<T>& list, CellReport& cell, std::string_view category, const Limits& limits,
                Report& report) {
  if (list.size() > limits.changes_per_category) {
    list.resize(limits.changes_per_category);
    limit_diagnostic(cell, category, limits, report);
  }
}

template <typename T>
void keep_first(std::vector<T>& list, std::size_t& budget) {
  if (list.size() > budget) {
    list.resize(budget);
  }
  budget -= list.size();
}

void limit_paint(CellReport& cell, const Limits& limits, Report& report) {
  std::size_t total = 0;
  for (const PaintDiff& p : cell.paint) {
    total += paint_entries(p);
  }
  if (total <= limits.changes_per_category) {
    return;
  }
  std::size_t budget = limits.changes_per_category;
  for (PaintDiff& p : cell.paint) {
    keep_first(p.added, budget);
    keep_first(p.added_tris, budget);
    keep_first(p.removed, budget);
    keep_first(p.removed_tris, budget);
  }
  std::erase_if(cell.paint, [](const PaintDiff& p) { return paint_entries(p) == 0; });
  limit_diagnostic(cell, "paint", limits, report);
}

void finish_cell(CellReport& cell, const DiffOptions& options, Report& report) {
  add_regions(cell, options.limits, report);
  limit_paint(cell, options.limits, report);
  limit_list(cell.instances, cell, "instance", options.limits, report);
  limit_list(cell.labels, cell, "label", options.limits, report);
  limit_list(cell.properties, cell, "property", options.limits, report);
  limit_list(cell.elements, cell, "element", options.limits, report);
  if (!options.metadata) {
    cell.metadata.clear();
  }
  limit_list(cell.metadata, cell, "metadata", options.limits, report);
}

CellReport one_sided(const std::string& name, CellStatus status) {
  CellReport r;
  r.name = name;
  r.status = status;
  return r;
}

bool any_layout_change(const CellReport& r) {
  return !r.paint.empty() || !r.instances.empty() || !r.labels.empty() || !r.properties.empty() ||
         !r.elements.empty();
}

void compare_cells(const SideCells& a, const SideCells& b, Report& report, const CancelToken& cancelled) {
  std::set<std::string, std::less<>> names;
  for (const auto* side : {&a, &b}) {
    for (const auto& [name, s] : side->cells) {
      names.insert(name);
    }
  }
  for (const std::string& name : names) {
    if (cancelled && cancelled()) {
      return;
    }
    const auto ia = a.cells.find(name);
    const auto ib = b.cells.find(name);
    if (ia == a.cells.end()) {
      report.cells.push_back(one_sided(name, CellStatus::added));
    } else if (ib == b.cells.end()) {
      report.cells.push_back(one_sided(name, CellStatus::removed));
    } else {
      report.cells.push_back(diff_cells(ia->second, ib->second));
    }
  }
}

// Cell scope with an empty side (`/dev/null`): the cell is compared with an
// empty snapshot, so every record is listed as added or removed.
void compare_top(SideCells& a, SideCells& b, Report& report) {
  const std::string name = a.cells.empty() ? b.top : a.top;
  const Snapshot& sa = a.cells.empty() ? (a.cells[name] = empty_snapshot(name)) : a.cells.begin()->second;
  const Snapshot& sb = b.cells.empty() ? (b.cells[name] = empty_snapshot(name)) : b.cells.begin()->second;
  CellReport r = diff_cells(sa, sb);
  r.name = name;
  report.cells.push_back(std::move(r));
}

void compare_flat(const SideCells& a, const SideCells& b, const DiffOptions& options, Report& report) {
  CellReport r;
  r.name = a.cells.empty() ? b.top : a.top;
  const auto pa = Flattener{a.cells, options.limits, report}.run(a.top);
  const auto pb = Flattener{b.cells, options.limits, report}.run(b.top);
  r.paint = diff_detail::diff_paint(pa, pb);
  diff_detail::diff_checkpaint(pa, pb, r.metadata);
  r.status = r.paint.empty() ? CellStatus::same : CellStatus::changed;
  report.cells.push_back(std::move(r));
}

}  // namespace

std::string_view scope_name(Scope scope) noexcept {
  switch (scope) {
    case Scope::cell:
      return "cell";
    case Scope::hier:
      return "hier";
    case Scope::flat:
      return "flat";
  }
  return "cell";
}

CellReport diff_cells(const Snapshot& a, const Snapshot& b) {
  CellReport r;
  r.name = a.cell.empty() ? b.cell : a.cell;
  r.paint = diff_detail::diff_paint(a.paint, b.paint);
  r.instances = diff_detail::diff_instances(a.uses, b.uses);
  r.labels = diff_detail::diff_labels(a.labels, b.labels);
  r.properties = diff_detail::diff_properties(a, b);
  r.elements = diff_detail::diff_elements(a, b);
  r.metadata = diff_detail::diff_metadata(a, b);
  r.status = any_layout_change(r) ? CellStatus::changed : CellStatus::same;
  return r;
}

std::optional<Report> diff(const Side& a, const Side& b, const DiffOptions& options, const CancelToken& cancelled) {
  Report report;
  report.scope = options.scope;
  report.a = a.label;
  report.b = b.label;
  report.metadata = options.metadata;
  std::set<std::string, std::less<>> names;
  Reader reader{options, report};
  SideCells sa = reader.read_side(a, names);
  SideCells sb = reader.read_side(b, names);
  if (cancelled && cancelled()) {
    return std::nullopt;
  }
  if (!to_common_grid(sa, sb, report)) {
    return report;
  }
  if (options.scope == Scope::flat) {
    compare_flat(sa, sb, options, report);
  } else if (options.scope == Scope::hier && !a.empty && !b.empty) {
    compare_cells(sa, sb, report, cancelled);
  } else {
    compare_top(sa, sb, report);
  }
  if (cancelled && cancelled()) {
    return std::nullopt;
  }
  for (CellReport& cell : report.cells) {
    finish_cell(cell, options, report);
  }
  return report;
}

bool Report::has_layout_differences() const noexcept {
  return std::any_of(cells.begin(), cells.end(), [](const CellReport& c) { return c.status != CellStatus::same; });
}

}  // namespace hefesto::collab
