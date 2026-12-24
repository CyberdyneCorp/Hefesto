// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Sign-off panel's marker overlay (capability tapeout-signoff-checklist
// "Sign-off panel"; openspec/changes/m13-tapeout-signoff/design.md D15,
// tasks.md 16.3). Toolkit-free: the overlay is a client of the session's
// highlight layer (view::HighlightLayer, the M2 mechanism the LVS probe
// also uses), so the canvas draws it without a canvas change, and the DRC
// overlay (the feedback client) is untouched.
//
// - The markers of the selected item are drawn as outlines on the window
//   whose root cell is the run's top cell (a window showing another cell
//   draws nothing); the selected marker is drawn as a box on top.
// - A marker's points are in the input's database units (nm at the 0.001
//   µm unit every sign-off input has); the overlay converts them to the
//   session's internal units with the session's µm per internal unit.
// - zoom_command() gives the command line the panel runs to zoom to a
//   marker (`box values ...i; findbox zoom`), so the console shows it.
//
// Owner: SHELL (m13-tapeout-signoff round 3).

#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/tapeout/signoff/model/types.hpp"
#include "hefesto/view/highlights.hpp"

namespace hefesto::db {
class CellDef;
}

namespace hefesto::tapeout::signoff {

inline constexpr std::string_view kSignoffMarkerClient = "signoff-markers";

/// The rectangle of `marker` in internal units: the bounding box of its
/// points (a point or a line grown to one unit), or nullopt without points
/// or with a scale of zero or less. `dbu_um`: µm per database unit of the
/// input (0.001).
[[nodiscard]] std::optional<db::Rect> marker_rect(const Marker& marker, double um_per_unit, double dbu_um = 0.001);

/// `box values <x0>i <y0>i <x1>i <y1>i; findbox zoom`: zooms the window to
/// `area`, grown by a quarter of its larger side on each side so the marker
/// is seen in its surroundings.
[[nodiscard]] std::string zoom_command(const db::Rect& area);

class MarkerOverlay {
 public:
  MarkerOverlay();

  /// Shows `markers` (copied) on windows whose root is named `top`; `selected`
  /// is the index of the highlighted one. Returns the area to redraw (the
  /// union of the old and new markers), if any.
  std::optional<db::Rect> show(std::string top, std::span<const Marker> markers, double um_per_unit,
                               std::optional<std::size_t> selected = std::nullopt);
  /// Highlights marker `index` (nullopt: none); the area to redraw.
  std::optional<db::Rect> select(std::optional<std::size_t> index);
  /// Removes every marker; the area to redraw.
  std::optional<db::Rect> clear();

  [[nodiscard]] const std::vector<db::Rect>& areas() const noexcept;
  [[nodiscard]] std::optional<std::size_t> selected() const noexcept;
  [[nodiscard]] std::optional<db::Rect> selected_area() const;
  [[nodiscard]] const std::string& top() const noexcept;

  /// The highlight client (shares the overlay's state).
  [[nodiscard]] view::HighlightClient client() const;
  /// Registers the client on `layer`; false when the name is taken or the
  /// layer is full.
  bool install(view::HighlightLayer& layer) const;

 private:
  struct State;
  std::shared_ptr<State> state_;
};

}  // namespace hefesto::tapeout::signoff
