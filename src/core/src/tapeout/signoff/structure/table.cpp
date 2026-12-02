// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The structure table and its builder (see
// hefesto/tapeout/signoff/structure/table.hpp).
//
// Owner: STRUCT (openspec/changes/m13-tapeout-signoff design D3, D5,
// Q-TAPEOUT-58).

#include "hefesto/tapeout/signoff/structure/table.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "hefesto/gds/stream/io.hpp"
#include "scan_internal.hpp"

namespace hefesto::tapeout::signoff::structure {

namespace {

constexpr std::uint64_t kSeed = 0x9e3779b97f4a7c15ULL;

__extension__ typedef __int128 Wide;  // NOLINT(modernize-use-using): __extension__ needs the typedef form

/// One 64-bit mixing step (the splitmix64 finaliser over h ^ v).
std::uint64_t mix(std::uint64_t h, std::uint64_t v) {
  std::uint64_t z = h ^ (v + kSeed + (h << 6U) + (h >> 2U));
  z = (z ^ (z >> 30U)) * 0xbf58476d1ce4e5b9ULL;
  z = (z ^ (z >> 27U)) * 0x94d049bb133111ebULL;
  return z ^ (z >> 31U);
}

std::uint64_t mix_point(std::uint64_t h, Point p) {
  return mix(mix(h, static_cast<std::uint64_t>(p.x)), static_cast<std::uint64_t>(p.y));
}

std::uint64_t mix_text(std::uint64_t h, std::string_view text) {
  for (const char c : text) {
    h = mix(h, static_cast<unsigned char>(c));
  }
  return mix(h, text.size());
}

std::uint64_t mix_double(std::uint64_t h, double v) {
  return mix(h, static_cast<std::uint64_t>(std::llround(v * 1e9)));
}

/// The vertices of a boundary without its closing point.
std::span<const Point> open_ring(std::span<const Point> points) {
  if (points.size() > 1 && points.front() == points.back()) {
    return points.first(points.size() - 1);
  }
  return points;
}

/// The hash of a closed shape, independent of vertex order and start.
std::uint64_t ring_hash(LayerPair layer, std::span<const Point> ring) {
  std::uint64_t sum = 0;
  for (const Point& p : ring) {
    sum += mix_point(1, p);
  }
  return mix(mix(mix(mix(2, layer.layer), layer.type), ring.size()), sum);
}

/// Whether a ring encloses no area: fewer than three vertices or a zero
/// shoelace sum (int128; an overflowing sum is not zero).
bool zero_area(std::span<const Point> ring) {
  if (ring.size() < 3) {
    return true;
  }
  Wide twice = 0;
  for (std::size_t i = 0; i < ring.size(); ++i) {
    const Point a = ring[i];
    const Point b = ring[(i + 1) % ring.size()];
    const Wide term = static_cast<Wide>(a.x) * b.y - static_cast<Wide>(b.x) * a.y;
    if (__builtin_add_overflow(twice, term, &twice)) {
      return false;
    }
  }
  return twice == 0;
}

bool all_equal(std::span<const Point> points) {
  return std::all_of(points.begin(), points.end(), [&](const Point& p) { return p == points.front(); });
}

Box bounds(std::span<const Point> points) {
  Box b{points.front().x, points.front().y, points.front().x, points.front().y};
  for (const Point& p : points) {
    b.x1 = std::min(b.x1, p.x);
    b.y1 = std::min(b.y1, p.y);
    b.x2 = std::max(b.x2, p.x);
    b.y2 = std::max(b.y2, p.y);
  }
  return b;
}

void merge(std::optional<Box>& into, const Box& b) {
  if (!into) {
    into = b;
    return;
  }
  into->x1 = std::min(into->x1, b.x1);
  into->y1 = std::min(into->y1, b.y1);
  into->x2 = std::max(into->x2, b.x2);
  into->y2 = std::max(into->y2, b.y2);
}

/// The closure boxes and the cycle list, by an iterative post-order walk.
class Closure {
 public:
  explicit Closure(StructureTable& table) : table_(table), state_(table.structures.size(), State::fresh) {}

  void run() {
    for (std::uint32_t i = 0; i < table_.structures.size(); ++i) {
      if (state_[i] == State::fresh) {
        walk(i);
      }
    }
  }

 private:
  enum class State : std::uint8_t { fresh, active, done };

  struct Frame {
    std::uint32_t structure;
    std::size_t next = 0;
  };

  void walk(std::uint32_t root) {
    std::vector<Frame> stack{Frame{root}};
    state_[root] = State::active;
    while (!stack.empty()) {
      Frame& top = stack.back();
      const StructureInfo& s = table_.structures[top.structure];
      if (top.next == s.references.size()) {
        close(top.structure);
        stack.pop_back();
        continue;
      }
      const std::uint32_t child = s.references[top.next++].child;
      if (state_[child] == State::fresh) {
        state_[child] = State::active;
        stack.push_back(Frame{child});
      }
    }
  }

  /// The closure box of `index`, once every child is done.
  void close(std::uint32_t index) {
    StructureInfo& s = table_.structures[index];
    std::optional<Box> box = s.local_box;
    for (const Reference& r : s.references) {
      const StructureInfo& child = table_.structures[r.child];
      if (state_[r.child] != State::done) {
        table_.cycles.push_back(s.name + " -> " + child.name);
        continue;
      }
      if (child.box) {
        merge(box, lattice_box(transform_box(*child.box, r.transform), r.lattice));
      }
    }
    s.box = box;
    state_[index] = State::done;
  }

  StructureTable& table_;
  std::vector<State> state_;
};

}  // namespace

std::optional<std::uint32_t> StructureTable::find(std::string_view name) const {
  const auto found = index.find(std::string(name));
  return found != index.end() ? std::optional<std::uint32_t>{found->second} : std::nullopt;
}

std::vector<bool> StructureTable::reachable_from(std::uint32_t root) const {
  std::vector<bool> seen(structures.size(), false);
  if (root >= structures.size()) {
    return seen;
  }
  std::vector<std::uint32_t> stack{root};
  seen[root] = true;
  while (!stack.empty()) {
    const std::uint32_t at = stack.back();
    stack.pop_back();
    for (const Reference& r : structures[at].references) {
      if (!seen[r.child]) {
        seen[r.child] = true;
        stack.push_back(r.child);
      }
    }
  }
  return seen;
}

std::size_t StructureTable::footprint() const {
  constexpr std::size_t kSetNode = 48;  // a red-black node holding a LayerPair
  constexpr std::size_t kMapNode = 64;  // a hash node holding a name and an index
  std::size_t bytes = sizeof(StructureTable) + structures.capacity() * sizeof(StructureInfo);
  for (const StructureInfo& s : structures) {
    bytes += s.name.capacity() + s.references.capacity() * sizeof(Reference);
    bytes += (s.layers.size() + s.text_layers.size()) * kSetNode;
  }
  for (const auto& [name, i] : index) {
    bytes += kMapNode + name.capacity();
  }
  bytes += tops.capacity() * sizeof(std::uint32_t);
  bytes += (zero_area.listed.capacity() + off_grid.listed.capacity()) * sizeof(Offender);
  bytes += rectangles.capacity() * sizeof(TrackedRectangle);
  return bytes;
}

TableBuilder::TableBuilder(TableOptions options) : options_(options) {
  table_.grid_nm = options_.grid_nm;
  table_.max_listed = options_.limits.max_offenders;
}

diag::Status TableBuilder::units(double user, double db) {
  table_.units = Units{user, db, true};
  grid_dbu_ = 0;
  grid_ratio_ = 0.0;
  if (options_.grid_nm > 0.0 && std::isfinite(db) && db > 0.0) {
    const double ratio = options_.grid_nm * 1e-9 / db;  // database units per grid step
    const double whole = std::round(ratio);
    if (whole >= 1.0 && whole < 1e15 && std::fabs(ratio - whole) <= 1e-9 * ratio) {
      grid_dbu_ = static_cast<std::int64_t>(whole);
    } else if (std::isfinite(ratio) && ratio > 0.0) {
      grid_ratio_ = ratio;
    }
  }
  return diag::Done{};
}

diag::Outcome<std::uint32_t> TableBuilder::intern(std::string_view name) {
  std::string key(name);
  if (const auto found = table_.index.find(key); found != table_.index.end()) {
    return found->second;
  }
  // A name only a reference introduces is a table entry too, so it counts
  // against the structure cap (Q-TAPEOUT-95).
  if (table_.structures.size() >= options_.limits.max_structures) {
    return structure_cap(options_.limits.max_structures);
  }
  const auto index = static_cast<std::uint32_t>(table_.structures.size());
  table_.structures.push_back(StructureInfo{});
  table_.structures.back().name = key;
  table_.index.emplace(std::move(key), index);
  return index;
}

StructureInfo& TableBuilder::current() {
  return table_.structures[*current_];
}

diag::Status TableBuilder::begin_structure(std::string_view name) {
  auto index = intern(name);
  if (!index.ok()) {
    return index.error();
  }
  current_ = index.value();
  ++current().definitions;
  return diag::Done{};
}

diag::Status TableBuilder::end_structure() {
  current_.reset();
  return diag::Done{};
}

diag::Status TableBuilder::reference(std::string_view name, const Transform& transform, const Lattice& lattice) {
  if (!current_) {
    return diag::Done{};
  }
  const std::uint32_t parent = *current_;
  auto interned = intern(name);
  if (!interned.ok()) {
    return interned.error();
  }
  const std::uint32_t child = interned.value();
  StructureInfo& s = table_.structures[parent];
  s.references.push_back(Reference{child, transform, lattice});
  if (child != parent) {
    ++table_.structures[child].referenced_by;
  }
  std::uint64_t h = mix_text(mix(3, transform.reflect_x ? 1U : 0U), name);
  h = mix_double(mix_double(mix_point(h, transform.origin), transform.magnification), transform.angle);
  h = mix_point(mix_point(mix(mix(h, lattice.columns), lattice.rows), lattice.column_step), lattice.row_step);
  s.content_hash += h;
  return diag::Done{};
}

void TableBuilder::add_offender(OffenderList& list, Offender offender) const {
  ++list.total;
  if (list.listed.size() < options_.limits.max_offenders) {
    list.listed.push_back(offender);
  }
}

void TableBuilder::extend(const Box& box) {
  merge(current().local_box, box);
}

void TableBuilder::grid_check(LayerPair layer, std::span<const Point> points) {
  if (grid_dbu_ == 0 && grid_ratio_ == 0.0) {
    return;
  }
  const auto on_grid = [&](std::int64_t v) {
    if (grid_dbu_ > 0) {
      return v % grid_dbu_ == 0;
    }
    const double steps = static_cast<double>(v) / grid_ratio_;
    return std::fabs(steps - std::round(steps)) <= 1e-6;
  };
  for (const Point& p : points) {
    if (!on_grid(p.x) || !on_grid(p.y)) {
      add_offender(table_.off_grid, Offender{*current_, layer, p, OffenderKind::off_grid});
    }
  }
}

namespace {

/// Whether `ring` is an axis-aligned rectangle (four vertices, two x and
/// two y values, consecutive vertices sharing one coordinate).
bool is_rectangle(std::span<const Point> ring) {
  if (ring.size() != 4) {
    return false;
  }
  for (std::size_t i = 0; i < 4; ++i) {
    const Point a = ring[i];
    const Point b = ring[(i + 1) % 4];
    if ((a.x == b.x) == (a.y == b.y)) {
      return false;  // diagonal, or a repeated vertex
    }
  }
  return true;
}

}  // namespace

void TableBuilder::track_rectangle(LayerPair layer, std::span<const Point> ring) {
  const auto& tracked = options_.rectangle_layers;
  if (std::find(tracked.begin(), tracked.end(), layer) == tracked.end() || !is_rectangle(ring) ||
      table_.rectangles.size() >= options_.limits.max_offenders) {
    return;
  }
  table_.rectangles.push_back(TrackedRectangle{*current_, layer, bounds(ring)});
}

void TableBuilder::shape(LayerPair layer, std::span<const Point> points, OffenderKind zero_kind) {
  StructureInfo& s = current();
  s.layers.insert(layer);
  const std::span<const Point> ring = open_ring(points);
  s.content_hash += ring_hash(layer, ring);
  if (zero_area(ring)) {
    add_offender(table_.zero_area, Offender{*current_, layer, points.empty() ? Point{} : points.front(), zero_kind});
  }
  if (!ring.empty()) {
    extend(bounds(ring));
  }
  grid_check(layer, ring);
  track_rectangle(layer, ring);
}

diag::Status TableBuilder::boundary(LayerPair layer, std::span<const Point> points) {
  if (current_) {
    shape(layer, points, OffenderKind::zero_area_boundary);
  }
  return diag::Done{};
}

diag::Status TableBuilder::box(LayerPair layer, std::span<const Point> points) {
  if (current_) {
    shape(layer, points, OffenderKind::zero_area_box);
  }
  return diag::Done{};
}

diag::Status TableBuilder::path(LayerPair layer, std::span<const Point> points, const PathShape& shape) {
  if (!current_) {
    return diag::Done{};
  }
  StructureInfo& s = current();
  s.layers.insert(layer);
  std::uint64_t h = mix(mix(mix(mix(mix(4, layer.layer), layer.type), static_cast<std::uint64_t>(shape.half_width)),
                            static_cast<std::uint64_t>(shape.begin_extension)),
                        static_cast<std::uint64_t>(shape.end_extension));
  for (const Point& p : points) {
    h = mix_point(h, p);
  }
  s.content_hash += h;
  if (all_equal(points)) {
    add_offender(table_.zero_area,
                 Offender{*current_, layer, points.empty() ? Point{} : points.front(), OffenderKind::degenerate_path});
  }
  if (const auto b = path_box(points, shape)) {
    extend(*b);
  }
  grid_check(layer, points);
  return diag::Done{};
}

diag::Status TableBuilder::text(LayerPair layer, Point position) {
  if (!current_) {
    return diag::Done{};
  }
  StructureInfo& s = current();
  s.text_layers.insert(layer);
  s.content_hash += mix_point(mix(mix(5, layer.layer), layer.type), position);
  extend(Box{position.x, position.y, position.x, position.y});
  return diag::Done{};
}

StructureTable TableBuilder::finish() {
  Closure(table_).run();
  for (std::uint32_t i = 0; i < table_.structures.size(); ++i) {
    const StructureInfo& s = table_.structures[i];
    if (s.definitions > 0 && s.referenced_by == 0) {
      table_.tops.push_back(i);
    }
  }
  return std::move(table_);
}

diag::Outcome<StructureTable> build_structure_table(gds::ByteSource& source, const TableOptions& options) {
  TableBuilder builder(options);
  auto status = scan_input(source, options.limits, builder);
  if (!status.ok()) {
    return status.error();
  }
  return builder.finish();
}

}  // namespace hefesto::tapeout::signoff::structure
