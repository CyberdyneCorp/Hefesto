// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The structure table of the sign-off structural pass (capability
// tapeout-signoff-checklist "Sign-off run isolation and execution",
// "Zero-area and off-grid geometry", "Sign-off input safety and limits";
// openspec/changes/m13-tapeout-signoff design D5, Q-TAPEOUT-58,
// Q-TAPEOUT-63).
//
// TableBuilder is the ElementSink that keeps, per structure: its name and
// STRNAME count, its references with transforms and lattices, its local
// bounding box (own shapes and text positions, int64 database units), the
// layer pairs it uses and a content hash. The hash is order-independent
// (the wrapping sum of one hash per element; a boundary's closing point is
// dropped and its vertices are hashed as a set), so the same layout written
// as GDS and as OASIS has the same hashes. Its memory grows with the number
// of structures, references and distinct layer pairs, never with the
// number of shapes. The per-element checks that need the shapes (zero-area
// elements, degenerate paths, off-grid vertices) run while scanning and
// keep at most ScanLimits::max_offenders offenders per list; the rest are
// counted.
//
// finish() closes the table: top cells are the defined structures no other
// structure references (a self-reference does not count), and each
// structure's bounding box is the transform closure of the local boxes
// below it, computed once per structure in an iterative post-order walk (no
// flattening; a reference that closes a cycle is left out and recorded).
// A Manhattan transform with an integral magnification is applied exactly;
// any other uses doubles, rounded outward.
//
// Owner: STRUCT (design D3).

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/signoff/structure/elements.hpp"
#include "hefesto/tapeout/signoff/structure/scan.hpp"

namespace hefesto::gds {
class ByteSource;
}

namespace hefesto::tapeout::signoff::structure {

/// A closed rectangle in database units (x1 <= x2, y1 <= y2).
struct Box {
  std::int64_t x1 = 0;
  std::int64_t y1 = 0;
  std::int64_t x2 = 0;
  std::int64_t y2 = 0;

  friend bool operator==(const Box&, const Box&) = default;
};

/// The library units as the sink received them; `present` is false when
/// the input had no UNITS record.
struct Units {
  double user = 0.0;
  double db = 0.0;
  bool present = false;

  friend bool operator==(const Units&, const Units&) = default;
};

struct Reference {
  std::uint32_t child = 0;  // index into StructureTable::structures
  Transform transform;
  Lattice lattice;

  friend bool operator==(const Reference&, const Reference&) = default;
};

enum class OffenderKind : std::uint8_t { zero_area_boundary, zero_area_box, degenerate_path, off_grid };

/// One offending element or vertex: the structure, the element's layer
/// pair and the coordinates (the offending vertex, or the element's first
/// point).
struct Offender {
  std::uint32_t structure = 0;
  LayerPair layer;
  Point at;
  OffenderKind kind = OffenderKind::zero_area_boundary;

  friend bool operator==(const Offender&, const Offender&) = default;
};

/// At most ScanLimits::max_offenders listed, in file order; `total` counts
/// every one.
struct OffenderList {
  std::vector<Offender> listed;
  std::uint64_t total = 0;

  [[nodiscard]] bool capped() const noexcept { return total > listed.size(); }

  friend bool operator==(const OffenderList&, const OffenderList&) = default;
};

struct StructureInfo {
  std::string name;
  std::uint32_t definitions = 0;  // STRNAME records with this name (0: referenced, never defined)
  std::optional<Box> local_box;   // own shapes and text positions
  std::optional<Box> box;         // transform closure, set by finish()
  std::vector<Reference> references;
  std::set<LayerPair> layers;       // BOUNDARY, BOX and PATH (layer, datatype)
  std::set<LayerPair> text_layers;  // TEXT (layer, texttype)
  std::uint64_t content_hash = 0;
  std::uint32_t referenced_by = 0;  // references from other structures

  friend bool operator==(const StructureInfo&, const StructureInfo&) = default;
};

/// How the per-element checks run.
struct TableOptions {
  ScanLimits limits;
  /// The manufacturing grid in nanometres for the off-grid list (0: no
  /// off-grid check).
  double grid_nm = 5.0;
  /// Layers whose axis-aligned rectangles are kept (the boundary layer),
  /// at most ScanLimits::max_offenders of them.
  std::vector<LayerPair> rectangle_layers;
};

/// An axis-aligned rectangle on one of TableOptions::rectangle_layers.
struct TrackedRectangle {
  std::uint32_t structure = 0;
  LayerPair layer;
  Box box;

  friend bool operator==(const TrackedRectangle&, const TrackedRectangle&) = default;
};

struct StructureTable {
  Units units;
  std::vector<StructureInfo> structures;  // by first appearance (definition or reference)
  std::vector<std::uint32_t> tops;        // defined and unreferenced, in table order
  std::vector<std::string> cycles;        // "parent -> child" of each reference left out
  OffenderList zero_area;                 // zero-area BOUNDARY/BOX and degenerate PATH
  OffenderList off_grid;
  std::vector<TrackedRectangle> rectangles;  // on TableOptions::rectangle_layers
  double grid_nm = 0.0;  // the grid the off-grid list was computed for
  /// The most messages an item lists (ScanLimits::max_offenders); the rest
  /// are counted in one TAPEOUT-SIGNOFF-103 note.
  std::size_t max_listed = 100'000;

  /// The index of the structure named `name` (exact bytes).
  [[nodiscard]] std::optional<std::uint32_t> find(std::string_view name) const;
  /// Whether structure `index` is reachable from `root` (root included),
  /// per structure.
  [[nodiscard]] std::vector<bool> reachable_from(std::uint32_t root) const;
  /// An estimate of the bytes the table holds (tests: no growth per shape).
  [[nodiscard]] std::size_t footprint() const;

  std::unordered_map<std::string, std::uint32_t> index;
};

class TableBuilder final : public ElementSink {
 public:
  explicit TableBuilder(TableOptions options = {});

  [[nodiscard]] diag::Status units(double user, double db) override;
  [[nodiscard]] diag::Status begin_structure(std::string_view name) override;
  [[nodiscard]] diag::Status reference(std::string_view name, const Transform& transform,
                                       const Lattice& lattice) override;
  [[nodiscard]] diag::Status boundary(LayerPair layer, std::span<const Point> points) override;
  [[nodiscard]] diag::Status box(LayerPair layer, std::span<const Point> points) override;
  [[nodiscard]] diag::Status path(LayerPair layer, std::span<const Point> points, const PathShape& shape) override;
  [[nodiscard]] diag::Status text(LayerPair layer, Point position) override;
  [[nodiscard]] diag::Status end_structure() override;

  /// Closes the table (tops, closure boxes); the builder is spent.
  [[nodiscard]] StructureTable finish();

 private:
  /// The index of `name`, added when new; TAPEOUT-SIGNOFF-101 when a new
  /// name would pass ScanLimits::max_structures.
  [[nodiscard]] diag::Outcome<std::uint32_t> intern(std::string_view name);
  void shape(LayerPair layer, std::span<const Point> points, OffenderKind zero_kind);
  void grid_check(LayerPair layer, std::span<const Point> points);
  void track_rectangle(LayerPair layer, std::span<const Point> ring);
  void add_offender(OffenderList& list, Offender offender) const;
  void extend(const Box& box);
  StructureInfo& current();

  TableOptions options_;
  StructureTable table_;
  std::optional<std::uint32_t> current_;
  std::int64_t grid_dbu_ = 0;  // > 0: integral grid in database units
  double grid_ratio_ = 0.0;    // database units per grid step when not integral
};

/// scan_input into a TableBuilder, then finish().
[[nodiscard]] diag::Outcome<StructureTable> build_structure_table(gds::ByteSource& source,
                                                                  const TableOptions& options = {});

/// The bounding box of `box` under `transform` (rounded outward).
[[nodiscard]] Box transform_box(const Box& box, const Transform& transform);
/// The bounding box of `box` repeated over `lattice`.
[[nodiscard]] Box lattice_box(const Box& box, const Lattice& lattice);
/// The bounding box of a path outline: Manhattan segments exactly (an
/// interior join extends by the half-width), others rounded outward.
[[nodiscard]] std::optional<Box> path_box(std::span<const Point> points, const PathShape& shape);

}  // namespace hefesto::tapeout::signoff::structure
