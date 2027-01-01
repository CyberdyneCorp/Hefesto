// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Tapeout > "Fill & Density…" (board docs/design/mockups/FillDensity.dc.html;
// openspec/changes/m13-tapeout-fill design.md D14, task 10.2; capability
// tapeout-fill-and-density "Density report", "Fill staleness", "Fill and
// density commands"). The view model of the panel: the PDK's recipes with
// the clamp, GDS layers and keep-tiles options and the `fillgen run` line
// they make; the density rule set and its `density check` line; the fill
// status chip; the run state with progress and Cancel; the rule rows of the
// last report with their bound, result and notes (reference and true-window
// values, unmerged sum, POLY informational, "native (not sign-off)",
// imported KLayout values); and the failing windows of the selected rule,
// where selecting one gives the area to zoom to and its coverage text.
//
// Toolkit-free: the panel (task 10.3) and the iPadOS screens (M14) draw it;
// every action is a command line handed to FillDensityJob. Unit-tested
// headless (tests/unit/shell/fill_density_model_test.cpp).
//
// Owner: SHELL (m13-tapeout-fill design.md D3).

#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/tapeout/fill/api.hpp"
#include "hefesto/tapeout/fill/recipe/catalog.hpp"

namespace hefesto::shell {

/// What the panel reads from the session when it opens or the PDK changes.
struct FillDensityInput {
  std::string pdk_variant;            // "sky130A"
  tapeout::fill::RecipeCatalog catalog;
};

/// One row of the recipe picker.
struct FillRecipeRow {
  std::string id;
  std::string detail;       // "magic-tiled-style · wafflefill · 700 µm tiles"
  bool pdk_default = false;
};

/// A status shown with an icon and text, never by colour alone.
enum class FillTone : std::uint8_t { neutral, success, warning, error };
struct FillChip {
  FillTone tone = FillTone::neutral;
  std::string text;         // "No fill", "Fill current", "Fill stale"
  std::string code;         // "TAPEOUT-FILLGEN-008" when stale, else empty
};

/// One row of the rule table.
struct DensityRuleRow {
  std::string id;
  std::string scope;        // "global", "window", "region"
  std::string value;        // "0.312 ref · 0.318 true", "0.620", "—"
  std::string bound;        // "0.35 – 0.60", "≥ 0.25", "—"
  std::string result;       // "pass", "2 windows fail", "fails", "informational", "not measured", "stopped"
  FillTone tone = FillTone::neutral;
  std::string note;         // the unmerged sum or the limit that stopped the rule
  bool native_not_signoff = false;
  std::optional<std::string> imported;  // the KLayout deck's value; "not in run" when an import has no such rule
  bool imported_differs = false;        // by 0.001 or more
};

/// One failing window of the selected rule.
struct DensityWindowRow {
  std::string corner;       // "(560.000, 630.000) µm", the window's lower-left corner
  std::string value;        // "0.312"
  std::string true_window;  // sky130 only, else empty
  std::string verdict;      // "below 0.35", "above 0.60"
  bool differs = false;     // reference and true window by 0.001 or more
};

/// Where the canvas goes for a selected window, and what its popover says.
struct DensityFocus {
  db::Rect window;          // internal units of the report's top cell
  std::string coverage;     // "MET3 0.312 (true window 0.318), below 0.35"
};

class FillDensityModel {
 public:
  explicit FillDensityModel(FillDensityInput input);

  // --- fill options ------------------------------------------------------------
  [[nodiscard]] const std::vector<FillRecipeRow>& recipes() const noexcept { return rows_; }
  [[nodiscard]] std::optional<std::size_t> recipe_index() const noexcept { return recipe_; }
  /// Selects a recipe; its own options become the current ones.
  bool select_recipe(std::size_t index);
  /// The Clamp segment: shown when the PDK has a tiled recipe per clamp;
  /// choosing one selects that recipe. False when there is none.
  [[nodiscard]] bool clamp_applies() const;
  [[nodiscard]] tapeout::fill::Clamp clamp() const;
  bool set_clamp(tapeout::fill::Clamp clamp);
  /// x/99 or x/28: recipes with a remap table only (Q-TAPEOUT-9, -79).
  [[nodiscard]] bool gds_layers_apply() const;
  [[nodiscard]] tapeout::fill::GdsLayers gds_layers() const noexcept { return gds_layers_; }
  void set_gds_layers(tapeout::fill::GdsLayers layers);
  /// "Keep tile files": the tiled recipes only (Q-TAPEOUT-47).
  [[nodiscard]] bool keep_applies() const;
  [[nodiscard]] bool keep() const noexcept { return keep_; }
  void set_keep(bool on);

  // --- density options ---------------------------------------------------------
  [[nodiscard]] std::vector<std::string> rule_sets() const;
  [[nodiscard]] std::optional<std::size_t> rule_set_index() const noexcept { return rule_set_; }
  bool select_rule_set(std::size_t index);

  /// The console lines the buttons issue; empty when there is no recipe or
  /// rule set for the PDK.
  [[nodiscard]] std::string fill_command() const;
  [[nodiscard]] std::string density_command() const;

  // --- status ------------------------------------------------------------------
  void set_fill_status(tapeout::fill::FillStatus status) noexcept { status_ = status; }
  [[nodiscard]] FillChip status_chip() const;
  /// The stale banner ("Fill is stale…" with Regenerate fill).
  [[nodiscard]] bool stale_banner() const noexcept { return status_ == tapeout::fill::FillStatus::stale; }

  // --- results -----------------------------------------------------------------
  /// Takes the report of a finished run; the selection is cleared.
  void set_report(std::shared_ptr<const tapeout::fill::DensityReport> report);
  /// Values by rule id of the KLayout deck run imported from the sign-off
  /// checklist (Q-TAPEOUT-51); an empty map removes them.
  void set_imported(std::map<std::string, double> values);
  [[nodiscard]] bool has_report() const noexcept { return report_ != nullptr; }
  /// "prBoundary · 1000.000 × 1000.000 µm".
  [[nodiscard]] std::string boundary_text() const;
  /// Blocking rules that fail.
  [[nodiscard]] std::size_t failing_rules() const;
  [[nodiscard]] std::vector<DensityRuleRow> rule_rows() const;

  /// Selects a rule row; its failing windows are listed.
  bool select_rule(std::size_t index);
  [[nodiscard]] std::optional<std::size_t> selected_rule() const noexcept { return rule_; }
  [[nodiscard]] std::vector<DensityWindowRow> failing_windows() const;
  /// "Navigate to failing window": selects row `index` of failing_windows()
  /// and gives the area the view zooms to with its coverage; nullopt for no
  /// such row.
  std::optional<DensityFocus> select_window(std::size_t index);
  [[nodiscard]] std::optional<std::size_t> selected_window() const noexcept { return window_; }

 private:
  [[nodiscard]] const tapeout::fill::Recipe* recipe() const;
  [[nodiscard]] std::vector<const tapeout::fill::DensityWindow*> failing() const;
  [[nodiscard]] DensityRuleRow rule_row(const tapeout::fill::RuleResult& rule) const;
  void add_imported(const tapeout::fill::RuleResult& rule, DensityRuleRow& row) const;

  FillDensityInput input_;
  std::vector<FillRecipeRow> rows_;
  std::optional<std::size_t> recipe_;
  tapeout::fill::GdsLayers gds_layers_ = tapeout::fill::GdsLayers::x99;
  bool keep_ = false;
  std::optional<std::size_t> rule_set_;
  tapeout::fill::FillStatus status_ = tapeout::fill::FillStatus::none;
  std::shared_ptr<const tapeout::fill::DensityReport> report_;
  std::map<std::string, double> imported_;
  std::optional<std::size_t> rule_;
  std::optional<std::size_t> window_;
};

}  // namespace hefesto::shell
