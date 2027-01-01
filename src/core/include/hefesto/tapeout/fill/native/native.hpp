// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Native lattice fill for KLayout-only PDKs (capability
// tapeout-fill-and-density "Native fill for KLayout-only PDKs";
// Q-TAPEOUT-8, Q-TAPEOUT-52; design D8 and "Area contracts" NATIVE).
//
// Each fill layer has a square lattice anchored at the lower-left corner of
// the chip boundary: one pitch square per site, the fill cell centred in
// it, so two layers of the same pitch have concentric cells and the outer
// cells keep half a space to the boundary. A site is legal when its cell,
// grown by the spacing, misses every obstruction. The density windows of
// the recipe (row-major, with the backup row and column) are topped up in
// turn: sites are visited row-major and placed until the window reaches the
// target. Integer arithmetic, internal units, one thread: the result
// depends on the layout and the recipe only.
//
// Owner: NATIVE.

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/fill/api.hpp"

namespace hefesto::tapeout::fill {

/// The sites of one layer's lattice over a region and what became of them.
class SiteGrid {
 public:
  /// A lattice of `cell` squares every `pitch` (0 < cell <= pitch) over
  /// `region`; only cells inside the region are sites.
  SiteGrid(const db::Rect& region, db::Coord cell, db::Coord pitch);

  /// The sites a grid of these sizes would have (checked against
  /// Limits::max_lattice_sites before one is built).
  [[nodiscard]] static std::uint64_t site_count(const db::Rect& region, db::Coord cell, db::Coord pitch) noexcept;

  [[nodiscard]] std::size_t columns() const noexcept { return nx_; }
  [[nodiscard]] std::size_t rows() const noexcept { return ny_; }
  [[nodiscard]] db::Rect cell(std::size_t ix, std::size_t iy) const noexcept;
  [[nodiscard]] bool legal(std::size_t ix, std::size_t iy) const noexcept { return at(ix, iy) != State::blocked; }
  [[nodiscard]] bool placed(std::size_t ix, std::size_t iy) const noexcept { return at(ix, iy) == State::placed; }
  [[nodiscard]] std::uint64_t placed_count() const noexcept { return placed_; }
  /// The placed cells, row-major.
  [[nodiscard]] std::vector<db::Rect> placed_cells() const;

  /// Makes every site whose cell comes closer than `spacing` to `rect`
  /// illegal (a cell at exactly `spacing` stays legal; with 0, touching is
  /// not overlap).
  void block(const db::Rect& rect, db::Coord spacing);
  /// Makes every site illegal where `base` (same region and pitch) placed
  /// nothing.
  void keep_on(const SiteGrid& base);

  /// The area of the placed cells inside `window`.
  [[nodiscard]] std::int64_t placed_area(const db::Rect& window) const;
  /// Places free sites whose lower-left corner is in `window`, row-major,
  /// until the placed area inside the window reaches `needed`; returns that
  /// area.
  std::int64_t fill_window(const db::Rect& window, std::int64_t needed);

 private:
  enum class State : std::uint8_t { free, blocked, placed };
  /// Sites [first, last) along one axis.
  struct Range {
    std::size_t first = 0;
    std::size_t last = 0;
  };
  [[nodiscard]] State at(std::size_t ix, std::size_t iy) const noexcept { return states_[iy * nx_ + ix]; }
  /// The sites whose cell overlaps the open interval (lo, hi).
  [[nodiscard]] Range overlapping(std::int64_t lo, std::int64_t hi, std::int64_t origin, std::size_t count) const;
  /// The sites whose cell starts in [lo, hi).
  [[nodiscard]] Range starting(std::int64_t lo, std::int64_t hi, std::int64_t origin, std::size_t count) const;
  [[nodiscard]] std::int64_t area_in(const db::Rect& window, std::size_t ix, std::size_t iy) const;

  std::int64_t x0_ = 0;  // the lower-left corner of site (0, 0)'s cell
  std::int64_t y0_ = 0;
  db::Coord cell_ = 0;
  db::Coord pitch_ = 1;
  std::size_t nx_ = 0;
  std::size_t ny_ = 0;
  std::uint64_t placed_ = 0;
  std::vector<State> states_;
};

/// The cells' total area once a window was topped up.
struct WindowFill {
  std::int64_t area = 0;         // drawn plus placed, in the window
  bool reached_target = false;
};

/// The area that is `fraction` of `window`, rounded up (fractions count to
/// the millionth).
[[nodiscard]] std::int64_t area_of(const db::Rect& window, double fraction) noexcept;

/// Tops `window` up to `target`: `drawn` is the layer's own area in it.
WindowFill place_window(SiteGrid& sites, const db::Rect& window, double target, std::int64_t drawn);

/// The native flow over the layout's drawn geometry, as the session's
/// current output style writes it to GDS. Layers the technology or the
/// style lacks are skipped; TAPEOUT-FILLGEN-001 when none is left.
[[nodiscard]] diag::Outcome<FillResult> generate_native(const FillRequest& request);

}  // namespace hefesto::tapeout::fill
