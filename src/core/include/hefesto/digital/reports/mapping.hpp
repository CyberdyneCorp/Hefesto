// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Mapping report violations onto the opened final layout (capability
// digital-flow-results "Mapping results to layout"; design D11). Micron
// coordinates are converted exactly from their decimal text with the
// technology's output scale and rounded half away from zero; the first
// coordinate off the internal grid of a report gives one DIGITAL-RESULT-002
// warning. Violations located by net name only (antenna, LVS) go through a
// NetLocator (the run's final DEF read with net annotation); without one
// they are listed with no location and one DIGITAL-RESULT-003 note per
// report says the final DEF is needed. The categories keep the order of
// their first violation, with counts and a visibility flag; the cursor
// steps to the next and previous visible violation. Pure: no editor state
// is changed (the shell adds the feedback areas, ui-feedback-and-highlights).
//
// Owner: RESULTS.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/digital/reports/reports.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::digital::reports {

/// Nanometres per internal unit as a fraction (the output style scale).
struct InternalScale {
  std::int64_t nm_per_unit_num = 10;
  std::int64_t nm_per_unit_den = 1;
};

/// The scale of the editor's current output style (place::placement_grid).
[[nodiscard]] InternalScale internal_scale(const editor::EditorState& editor);

/// A micron decimal (optional exponent) in internal units, rounded half
/// away from zero; `off_grid` is set when it was not an exact multiple.
/// nullopt when the text is not a number or the value leaves the plane.
[[nodiscard]] std::optional<db::Coord> microns_to_internal(std::string_view um, const InternalScale& scale,
                                                           bool& off_grid);

/// Finds nets and instance pins in the run's final layout.
class NetLocator {
 public:
  NetLocator() = default;
  NetLocator(const NetLocator&) = delete;
  NetLocator& operator=(const NetLocator&) = delete;
  virtual ~NetLocator() = default;
  [[nodiscard]] virtual std::optional<db::Rect> net_area(std::string_view net) const = 0;
  [[nodiscard]] virtual std::optional<db::Rect> pin_area(std::string_view instance, std::string_view pin) const = 0;
};

struct MappedViolation {
  std::size_t index = 0;  // in Report::violations
  std::string category;
  std::string text;               // "<category>: <description>" (the feedback text)
  std::optional<db::Rect> area;   // internal units; nullopt: listed without a location
  std::vector<db::Point> points;  // polygon, edge and edge-pair points
};

struct CategoryCount {
  std::string category;
  std::size_t count = 0;
  bool visible = true;
  friend bool operator==(const CategoryCount&, const CategoryCount&) = default;
};

struct MappedReport {
  std::vector<MappedViolation> items;
  std::vector<CategoryCount> categories;
  std::vector<diag::Diagnostic> diagnostics;  // DIGITAL-RESULT-002 (once), -003 (once)
};

[[nodiscard]] MappedReport map_violations(const Report& report, const InternalScale& scale,
                                          const NetLocator* nets = nullptr);

/// The center of a mapped area (the view centers and zooms on it).
[[nodiscard]] db::Point center_of(const db::Rect& area) noexcept;

/// Steps through the located, visible violations of a mapped report.
class ViolationCursor {
 public:
  explicit ViolationCursor(MappedReport& report) noexcept : report_(report) {}
  /// Shows or hides a category; false when there is no such category.
  bool set_visible(std::string_view category, bool visible);
  /// Selects item `index` (any item, also without a location).
  void select(std::size_t index) noexcept { current_ = index; }
  /// The next / previous visible located item, wrapping; nullopt when none.
  std::optional<std::size_t> next();
  std::optional<std::size_t> previous();
  [[nodiscard]] std::optional<std::size_t> current() const noexcept { return current_; }

 private:
  [[nodiscard]] bool steppable(std::size_t index) const;
  std::optional<std::size_t> step(bool forward);

  MappedReport& report_;
  std::optional<std::size_t> current_;
};

}  // namespace hefesto::digital::reports
