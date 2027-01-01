// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The diff report and its two forms (capability
// hefesto-collaboration-and-diff "Structural layout diff", output;
// Q-COLLAB-6, -7; openspec/changes/m10-diff-collab design D6): JSON schema 1
// (keys in a fixed order, two-space indentation, LF, no trailing spaces,
// byte-identical on every platform) and the text form (one line per change,
// `<cell>: <category> <change> <detail>`, in the JSON order). The same tree
// gives the Tcl return value of `diff` (cmd/).
//
// Coordinates in the JSON form are integers of the common grid (`scale`:
// one unit = num/den lambda); the text form gives lambda, as an exact
// decimal, or as a reduced fraction p/q when the value has no finite
// decimal form (Q-COLLAB-24). Areas are exact: a triangle's area may end in
// .5 (Q-COLLAB-23).
//
// Owner: DIFF.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/collab/snapshot/snapshot.hpp"
#include "hefesto/diag/diagnostic.hpp"

namespace hefesto::collab {

/// Q-COLLAB-1.
enum class Scope : std::uint8_t { cell, hier, flat };

[[nodiscard]] std::string_view scope_name(Scope scope) noexcept;

/// The paint differences of one written type.
struct PaintDiff {
  std::string type;
  std::vector<Box> added;
  std::vector<Box> removed;
  std::vector<Tri> added_tris;
  std::vector<Tri> removed_tris;
  std::int64_t added_area2 = 0;    // twice the added area (exact with triangles)
  std::int64_t removed_area2 = 0;  // twice the removed area
};

/// What the report says about one side's instance.
struct InstanceState {
  std::string id;
  std::string child;
  std::array<std::int64_t, 6> transform{};
  std::array<std::int64_t, 6> array{};
  bool has_array = false;
};

enum class InstanceChange : std::uint8_t { added, removed, moved, transformed, array, renamed };

struct InstanceDiff {
  std::string id;
  InstanceChange change = InstanceChange::added;
  std::optional<InstanceState> from;
  std::optional<InstanceState> to;
  std::vector<Box> boxes;  // the changed instance's boxes in the cell's coordinates (for regions)
};

enum class RecordChange : std::uint8_t { added, removed, changed };

struct LabelDiff {
  RecordChange change = RecordChange::added;
  std::optional<LabelRec> from;
  std::optional<LabelRec> to;
};

/// A property or element difference; the values are their text forms.
struct NamedDiff {
  std::string name;
  RecordChange change = RecordChange::added;
  std::optional<std::string> from;
  std::optional<std::string> to;
};

/// A metadata difference (Q-COLLAB-6): `item` is `timestamp`, `magscale`,
/// `use <id> timestamp|box|path|locked`, or `checkpaint added|removed`
/// with the area (Q-COLLAB-30).
struct MetadataDiff {
  std::string item;
  std::string from;
  std::string to;
};

/// One difference region ("Visual diff"): its box and how many paint and
/// instance changes it holds.
struct RegionDiff {
  Box box;
  std::size_t paint = 0;
  std::size_t instances = 0;
};

enum class CellStatus : std::uint8_t { same, changed, added, removed };

struct CellReport {
  std::string name;
  CellStatus status = CellStatus::same;
  std::vector<PaintDiff> paint;  // sorted by type
  std::vector<InstanceDiff> instances;
  std::vector<LabelDiff> labels;
  std::vector<NamedDiff> properties;
  std::vector<NamedDiff> elements;
  std::vector<MetadataDiff> metadata;  // listed only when the report shows metadata
  std::vector<RegionDiff> regions;     // reading order
};

struct Report {
  Scope scope = Scope::cell;
  Grid scale;
  std::string a;
  std::string b;
  bool truncated = false;
  bool metadata = false;  // `-metadata`: the metadata lists are part of the report
  std::vector<CellReport> cells;  // sorted by name
  /// Read diagnostics of both sides and limit diagnostics, in order.
  std::vector<diag::Diagnostic> diagnostics;

  /// True when a cell is not `same` (metadata never counts, Q-COLLAB-6).
  [[nodiscard]] bool has_layout_differences() const noexcept;
};

struct NodeField;

/// A JSON-like tree in the report's key order: the source of the JSON
/// form and of the Tcl return value.
struct Node {
  enum class Kind : std::uint8_t { object, array, string, number, boolean, null };
  Kind kind = Kind::null;
  std::string text;  // string value, number text, "true"/"false"
  // NodeField, not std::pair<std::string, Node>: a pair needs Node complete
  // here, which libstdc++ checks (Clang with libstdc++ refuses it).
  std::vector<NodeField> fields;
  std::vector<Node> items;
};

/// One member of an object node.
struct NodeField {
  std::string key;
  Node value;
};

[[nodiscard]] Node to_node(const Report& report);
[[nodiscard]] std::string to_json(const Report& report);
/// The text form; empty when there is no layout difference and no listed
/// metadata.
[[nodiscard]] std::string to_text(const Report& report);

/// `v` units of `grid` in lambda: an exact decimal, else p/q.
[[nodiscard]] std::string lambda_text(std::int64_t v, const Grid& grid);

/// Twice-an-area as the exact number it stands for (`12`, `12.5`).
[[nodiscard]] std::string half_text(std::int64_t twice);

}  // namespace hefesto::collab
