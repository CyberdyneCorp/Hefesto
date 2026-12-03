// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The element-event interface of the sign-off structural pass (capability
// tapeout-signoff-checklist "Sign-off run isolation and execution",
// "Sign-off input identity and freshness"; openspec/changes/m13-tapeout-signoff
// design D5, Q-TAPEOUT-53, Q-TAPEOUT-58).
//
// The GDS record scanner and the OASIS scanner (structure/scan.hpp) both
// report what they read through one ElementSink, so that every structural
// item runs on the same events whether the input is `.gds`, `.gds.gz` or
// `.oas`. Nothing is imported into the database. Coordinates are 64-bit
// database units (OASIS coordinates are 64-bit in the file; GDS ones fit).
//
// Owner: STRUCT (design D3).

#pragma once

#include <compare>
#include <cstdint>
#include <span>
#include <string_view>

#include "hefesto/diag/outcome.hpp"

namespace hefesto::tapeout::signoff::structure {

/// A point in database units.
struct Point {
  std::int64_t x = 0;
  std::int64_t y = 0;

  friend bool operator==(const Point&, const Point&) = default;
  friend auto operator<=>(const Point&, const Point&) = default;
};

/// A GDS (layer, datatype) or (layer, texttype) pair; for OASIS the
/// (layer, datatype) or (textlayer, texttype) of the element.
struct LayerPair {
  std::uint64_t layer = 0;
  std::uint64_t type = 0;

  friend bool operator==(const LayerPair&, const LayerPair&) = default;
  friend auto operator<=>(const LayerPair&, const LayerPair&) = default;
};

/// A reference transform as GDS STRANS/MAG/ANGLE and OASIS PLACEMENT give
/// it: reflect about the x axis, then magnify, then rotate counterclockwise
/// by `angle` degrees, then translate by `origin`.
struct Transform {
  bool reflect_x = false;
  double magnification = 1.0;
  double angle = 0.0;
  Point origin;

  friend bool operator==(const Transform&, const Transform&) = default;
};

/// The lattice of an array reference: `columns` x `rows` instances at
/// origin + i * column_step + j * row_step. A plain reference is 1 x 1.
struct Lattice {
  std::uint64_t columns = 1;
  std::uint64_t rows = 1;
  Point column_step;
  Point row_step;

  friend bool operator==(const Lattice&, const Lattice&) = default;
};

/// The outline parameters of a path: half its width and the extensions at
/// its first and last point (pathtype 0: 0, 1 and 2: the half-width, 4:
/// BGNEXTN/ENDEXTN; OASIS: the decoded extensions).
struct PathShape {
  std::int64_t half_width = 0;
  std::int64_t begin_extension = 0;
  std::int64_t end_extension = 0;

  friend bool operator==(const PathShape&, const PathShape&) = default;
};

/// What the structural pass reads. Every call may stop the scan by
/// returning an error (a cap, for example); the scanner returns it as is.
/// Points of a boundary are as recorded (a GDS BOUNDARY repeats its first
/// point at the end; an OASIS polygon or rectangle outline does not).
class ElementSink {
 public:
  ElementSink() = default;
  ElementSink(const ElementSink&) = delete;
  ElementSink& operator=(const ElementSink&) = delete;
  virtual ~ElementSink() = default;

  /// The library units: `user` is the database unit in user units (GDS
  /// UNITS first value, e.g. 0.001), `db` the database unit in metres
  /// (e.g. 1e-9). An OASIS START unit u (database units per micron) gives
  /// user = 1/u and db = 1e-6/u.
  [[nodiscard]] virtual diag::Status units(double user, double db) = 0;
  [[nodiscard]] virtual diag::Status begin_structure(std::string_view name) = 0;
  [[nodiscard]] virtual diag::Status reference(std::string_view name, const Transform& transform,
                                               const Lattice& lattice) = 0;
  [[nodiscard]] virtual diag::Status boundary(LayerPair layer, std::span<const Point> points) = 0;
  [[nodiscard]] virtual diag::Status box(LayerPair layer, std::span<const Point> points) = 0;
  [[nodiscard]] virtual diag::Status path(LayerPair layer, std::span<const Point> points, const PathShape& shape) = 0;
  [[nodiscard]] virtual diag::Status text(LayerPair layer, Point position) = 0;
  [[nodiscard]] virtual diag::Status end_structure() = 0;
};

}  // namespace hefesto::tapeout::signoff::structure
