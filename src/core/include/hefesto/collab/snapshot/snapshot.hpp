// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The technology-free snapshot of one cell file (capability
// hefesto-collaboration-and-diff "Structural layout diff", sides and units;
// Q-COLLAB-2, -3; openspec/changes/m10-diff-collab design D4, D5). Every
// side of a diff or merge is cell-file text read into this model: paint per
// written type name, use records, labels and ports, properties, elements and
// the metadata fields. Nothing here touches the database or a technology.
//
// Coordinates are 64-bit integers in the side's own grid (one unit =
// Grid::num / Grid::den lambda) until rescale() (grid.hpp) puts two sides
// on their common grid.
//
// Owner: SNAPSHOT.

#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"

namespace hefesto::collab {

/// One unit of a side's coordinates is `num / den` lambda (the file's
/// `magscale num den`; default 1 1). Always reduced, both positive.
struct Grid {
  std::int64_t num = 1;
  std::int64_t den = 1;
  friend bool operator==(const Grid&, const Grid&) = default;
};

/// A closed-open rectangle [l, r) x [b, t) with l < r and b < t.
struct Box {
  std::int64_t l = 0;
  std::int64_t b = 0;
  std::int64_t r = 0;
  std::int64_t t = 0;
  friend bool operator==(const Box&, const Box&) = default;
  friend auto operator<=>(const Box&, const Box&) = default;
};

/// The corner of a `tri` record's rectangle that holds the right angle.
enum class Corner : std::uint8_t { nw, sw, se, ne };

[[nodiscard]] std::string_view corner_name(Corner corner) noexcept;

/// A `tri` record: the right triangle inside `box` with its right angle at
/// `corner` (cell-file-format "Rectangle and triangle records").
struct Tri {
  Box box;
  Corner corner = Corner::nw;
  friend bool operator==(const Tri&, const Tri&) = default;
  friend auto operator<=>(const Tri&, const Tri&) = default;
};

/// The paint of one written type: its rectangles as a canonical region
/// (disjoint maximal horizontal strips sorted by bottom then left, see
/// regions/region.hpp) and its triangles sorted.
struct TypePaint {
  std::vector<Box> rects;
  std::vector<Tri> tris;
};

/// A use block (cell-file-format "Use block parsing").
struct UseRec {
  std::string id;      // without the lock mark; empty when the file gave none
  std::string child;
  std::string path;    // as written; empty when absent
  bool locked = false;
  std::array<std::int64_t, 6> array{};      // xlo xhi xsep ylo yhi ysep (seps scaled)
  std::array<std::int64_t, 6> transform{};  // a b c d e f (c and f scaled)
  std::int64_t timestamp = 0;
  Box box;                                  // the child's box, child coordinates
  bool has_array = false;
};

/// A label or port record ("Label records", "Port records"). `rect` may be
/// degenerate (a point or line label), so it is kept as written.
struct LabelRec {
  std::string text;
  std::string type;
  std::array<std::int64_t, 4> rect{};  // x1 y1 x2 y2 (scaled)
  int position = 0;
  bool sticky = false;
  std::string font;                    // empty for rlabel / label
  std::int64_t size = 0;               // eighths of a unit (scaled)
  int rotation = 0;
  std::int64_t offset_x = 0;           // eighths of a unit (scaled)
  std::int64_t offset_y = 0;
  bool is_port = false;
  int port_index = 0;
  std::string port_attrs;              // the record's words after the index
};

/// An element record ("Element records"): its kind and the rest of the
/// record with the coordinates scaled.
struct ElementRec {
  std::string kind;  // rectangle, line, text
  std::string styles;
  std::vector<std::int64_t> coords;
  std::string rest;  // text and flags, as written
};

/// A property record ("Properties section records").
struct PropertyRec {
  std::string type;  // string, integer, dimension, double
  std::string value;
  bool scaled = false;  // the value is a list of scaled integers
  std::vector<std::int64_t> numbers;  // the scaled integers when `scaled`
};

/// The type the cell writer gives the areas DRC still has to check. It
/// records DRC's progress, not layout: the diff lists it with the metadata,
/// and it never conflicts (Q-COLLAB-30).
inline constexpr std::string_view kCheckPaint = "checkpaint";

/// One side's cell.
struct Snapshot {
  std::string cell;
  std::string tech;
  bool has_magscale = false;
  Grid grid;
  std::int64_t timestamp = 0;
  std::map<std::string, TypePaint, std::less<>> paint;  // by written type name
  std::vector<UseRec> uses;                             // file order
  std::vector<LabelRec> labels;                         // file order
  std::map<std::string, PropertyRec, std::less<>> properties;
  std::map<std::string, ElementRec, std::less<>> elements;
  bool partial = false;    // a format error ended the read
  bool truncated = false;  // a limit ended the read
};

/// The limits of "Diff and merge input limits" (Q-COLLAB-21), the same in
/// both magic-compat modes. Tests may lower them.
struct Limits {
  std::uint64_t rects_per_cell = std::uint64_t{1} << 22U;      // COLLAB-LIMIT-001
  std::uint64_t changes_per_category = std::uint64_t{1} << 20U;  // COLLAB-LIMIT-002
  std::uint64_t regions = std::uint64_t{1} << 20U;               // COLLAB-LIMIT-003
  std::uint64_t hier_cells = 65536;                              // COLLAB-LIMIT-004
  std::uint64_t sidecar_bytes = std::uint64_t{16} << 20U;        // COLLAB-LIMIT-005
  std::uint64_t git_output_bytes = std::uint64_t{256} << 20U;    // COLLAB-LIMIT-006
  std::uint64_t git_seconds = 30;                                // COLLAB-LIMIT-007
};

struct ReadOptions {
  /// The cell name for messages and the snapshot (the file name without
  /// `.mag`).
  std::string cell;
  /// ON: `rect`/`tri` records use Magic's scanner (a fixed prefix of 4 or 3
  /// characters is skipped, so `rect  1 2 3 4` reads as 0 1 2 3); OFF: the
  /// record's whitespace-separated words, and a short record is a format
  /// error (cell-file-format "Rectangle and triangle records").
  bool magic_compat = true;
  Limits limits;
};

/// The outcome of a read: the snapshot (partial on a format error) and the
/// diagnostics, in order. A side that is not a cell file at all (first
/// line not `magic`) gives an empty snapshot with `partial` set.
struct SnapshotRead {
  Snapshot snapshot;
  std::vector<diag::Diagnostic> diagnostics;
};

/// Reads cell-file text into a snapshot (design D5). Never throws; every
/// limit of `options.limits` is checked while reading.
[[nodiscard]] SnapshotRead read_snapshot(std::string_view mag_text, const ReadOptions& options);

/// The empty side (`/dev/null` in the git driver, a cell missing on one
/// side): no paint, no records.
[[nodiscard]] Snapshot empty_snapshot(std::string cell);

}  // namespace hefesto::collab
