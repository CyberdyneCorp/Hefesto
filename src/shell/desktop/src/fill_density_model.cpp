// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Fill & Density panel's view model (see fill_density_model.hpp).
//
// Owner: SHELL (m13-tapeout-fill design.md D3).

#include "fill_density_model.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <utility>

#include "hefesto/tapeout/fill/codes.hpp"

namespace hefesto::shell {

namespace fill = tapeout::fill;

namespace {

constexpr double kDiffers = 0.001;  // Q-TAPEOUT-5, Q-TAPEOUT-51
constexpr const char* kNone = "—";

std::string fixed(double value, int digits) {
  char text[64];
  std::snprintf(text, sizeof text, "%.*f", digits, value);
  return text;
}

// A bound as the rule set writes it: two digits, more when it has them.
std::string bound_value(double value) {
  const std::string two = fixed(value, 2);
  return std::abs(std::stod(two) - value) < 1e-9 ? two : fixed(value, 4);
}

std::string bound_text(const fill::RuleResult& rule) {
  if (rule.exclusive && rule.min.has_value() != rule.max.has_value()) {
    return rule.min ? "> " + bound_value(*rule.min) : "< " + bound_value(*rule.max);
  }
  if (rule.min && rule.max) {
    return bound_value(*rule.min) + " – " + bound_value(*rule.max);
  }
  if (rule.min) {
    return "≥ " + bound_value(*rule.min);
  }
  return rule.max ? "≤ " + bound_value(*rule.max) : std::string{kNone};
}

const char* scope_name(fill::RuleScope scope) {
  switch (scope) {
    case fill::RuleScope::window:
      return "window";
    case fill::RuleScope::region:
      return "region";
    case fill::RuleScope::global:
      break;
  }
  return "global";
}

std::string kind_name(const fill::Recipe& r) {
  switch (r.kind) {
    case fill::RecipeKind::magic_tiled_style:
      return "tiled · " + r.style + " · " + fixed(static_cast<double>(r.tile) / 1000.0, 0) + " µm tiles";
    case fill::RecipeKind::magic_paint_style:
      return "paint · " + r.style;
    case fill::RecipeKind::native:
      break;
  }
  return "native lattice · " + fixed(static_cast<double>(r.window) / 1000.0, 0) + " µm windows";
}

// Whether an exclusive rule fails `value` for being a bound (Q-TAPEOUT-341).
bool at_exclusive_bound(const fill::RuleResult& rule, double value) {
  return rule.exclusive && ((rule.min && value == *rule.min) || (rule.max && value == *rule.max));
}

// How far a value is outside its rule's bounds: 0 inside them (or at one).
double excess(const fill::RuleResult& rule, double value) {
  if (rule.min && value < *rule.min) {
    return *rule.min - value;
  }
  return rule.max && value > *rule.max ? value - *rule.max : 0.0;
}

// The window a window rule is shown by: the one farthest outside its
// bounds, else the first lowest one.
const fill::DensityWindow* shown_window(const fill::RuleResult& rule) {
  const auto worse = [&rule](const fill::DensityWindow& a, const fill::DensityWindow& b) {
    const double ea = excess(rule, a.value);
    const double eb = excess(rule, b.value);
    if (ea != eb) {
      return ea > eb;
    }
    return a.pass != b.pass ? !a.pass : a.value < b.value;  // a failing one at an exclusive bound first
  };
  const auto it = std::min_element(rule.windows.begin(), rule.windows.end(), worse);
  return it == rule.windows.end() ? nullptr : &*it;
}

std::string both_values(double value, const std::optional<double>& true_window) {
  return true_window ? fixed(value, 3) + " ref · " + fixed(*true_window, 3) + " true" : fixed(value, 3);
}

std::string value_text(const fill::RuleResult& rule) {
  if (rule.global_value) {
    return both_values(*rule.global_value, rule.global_true_window);
  }
  const fill::DensityWindow* w = shown_window(rule);
  return w != nullptr ? both_values(w->value, w->true_window) : std::string{kNone};
}

std::optional<double> single_value(const fill::RuleResult& rule) {
  if (rule.global_value) {
    return rule.global_value;
  }
  const fill::DensityWindow* w = shown_window(rule);
  return w != nullptr ? std::optional{w->value} : std::nullopt;
}

std::size_t failing_count(const fill::RuleResult& rule) {
  return static_cast<std::size_t>(
      std::count_if(rule.windows.begin(), rule.windows.end(), [](const auto& w) { return !w.pass; }));
}

struct Verdict {
  std::string text;
  FillTone tone = FillTone::neutral;
};

Verdict verdict(const fill::RuleResult& rule) {
  if (rule.stopped) {
    return {"stopped", FillTone::error};
  }
  if (!rule.checked) {
    return {"not measured", FillTone::neutral};
  }
  if (!rule.min && !rule.max) {
    return {"informational", FillTone::neutral};
  }
  if (rule.pass) {
    return {"pass", FillTone::success};
  }
  const std::size_t count = failing_count(rule);
  const FillTone tone = rule.blocking ? FillTone::error : FillTone::warning;
  return {count == 0 ? "fails" : std::to_string(count) + (count == 1 ? " window fails" : " windows fail"), tone};
}

std::string window_verdict(const fill::RuleResult& rule, double value) {
  if (at_exclusive_bound(rule, value)) {
    return "at " + bound_value(value);
  }
  if (rule.min && value < *rule.min) {
    return "below " + bound_value(*rule.min);
  }
  return rule.max ? "above " + bound_value(*rule.max) : std::string{};
}

}  // namespace

FillDensityModel::FillDensityModel(FillDensityInput input) : input_(std::move(input)) {
  const fill::Recipe* preferred = fill::default_recipe(input_.catalog, input_.pdk_variant);
  for (const fill::Recipe& r : input_.catalog.recipes) {
    rows_.push_back(FillRecipeRow{r.id, kind_name(r), &r == preferred});
  }
  const auto row = std::find_if(rows_.begin(), rows_.end(), [](const FillRecipeRow& r) { return r.pdk_default; });
  if (row != rows_.end()) {
    (void)select_recipe(static_cast<std::size_t>(std::distance(rows_.begin(), row)));
  }
  const fill::RuleSet* rules = fill::default_rule_set(input_.catalog, input_.pdk_variant);
  if (rules != nullptr) {
    rule_set_ = static_cast<std::size_t>(rules - input_.catalog.rule_sets.data());
  }
}

const fill::Recipe* FillDensityModel::recipe() const {
  return recipe_ ? &input_.catalog.recipes[*recipe_] : nullptr;
}

bool FillDensityModel::select_recipe(std::size_t index) {
  if (index >= input_.catalog.recipes.size()) {
    return false;
  }
  recipe_ = index;
  gds_layers_ = recipe()->options.gds_layers;
  keep_ = recipe()->options.keep_tiles;
  return true;
}

bool FillDensityModel::clamp_applies() const {
  const auto has = [this](fill::Clamp clamp) {
    return std::any_of(input_.catalog.recipes.begin(), input_.catalog.recipes.end(), [&](const fill::Recipe& r) {
      return r.kind == fill::RecipeKind::magic_tiled_style && r.options.clamp == clamp;
    });
  };
  return has(fill::Clamp::reference) && has(fill::Clamp::extent);
}

fill::Clamp FillDensityModel::clamp() const {
  return recipe() != nullptr ? recipe()->options.clamp : fill::Clamp::reference;
}

bool FillDensityModel::set_clamp(fill::Clamp clamp) {
  const auto& all = input_.catalog.recipes;
  const auto it = std::find_if(all.begin(), all.end(), [&](const fill::Recipe& r) {
    return r.kind == fill::RecipeKind::magic_tiled_style && r.options.clamp == clamp;
  });
  if (it == all.end()) {
    return false;
  }
  const fill::GdsLayers layers = gds_layers_;  // the other options stay as the user set them
  const bool keep = keep_;
  (void)select_recipe(static_cast<std::size_t>(std::distance(all.begin(), it)));
  set_gds_layers(layers);
  set_keep(keep);
  return true;
}

bool FillDensityModel::gds_layers_apply() const { return recipe() != nullptr && !recipe()->x28_map.empty(); }

void FillDensityModel::set_gds_layers(fill::GdsLayers layers) {
  if (gds_layers_apply()) {
    gds_layers_ = layers;
  }
}

bool FillDensityModel::keep_applies() const {
  return recipe() != nullptr && recipe()->kind == fill::RecipeKind::magic_tiled_style;
}

void FillDensityModel::set_keep(bool on) { keep_ = on && keep_applies(); }

std::vector<std::string> FillDensityModel::rule_sets() const {
  std::vector<std::string> out;
  for (const fill::RuleSet& set : input_.catalog.rule_sets) {
    out.push_back(set.id);
  }
  return out;
}

bool FillDensityModel::select_rule_set(std::size_t index) {
  if (index >= input_.catalog.rule_sets.size()) {
    return false;
  }
  rule_set_ = index;
  return true;
}

std::string FillDensityModel::fill_command() const {
  if (recipe() == nullptr) {
    return {};
  }
  std::string line = "fillgen run -recipe " + recipe()->id;
  if (gds_layers_ != recipe()->options.gds_layers) {
    line += gds_layers_ == fill::GdsLayers::x28 ? " -gds_layers x28" : " -gds_layers x99";
  }
  return line + (keep_ ? " -keep" : "");
}

std::string FillDensityModel::density_command() const {
  return rule_set_ ? "density check -rules " + input_.catalog.rule_sets[*rule_set_].id : std::string{};
}

FillChip FillDensityModel::status_chip() const {
  switch (status_) {
    case fill::FillStatus::current:
      return {FillTone::success, "Fill current", {}};
    case fill::FillStatus::stale:
      return {FillTone::warning, "Fill stale", std::string{fill::codes::kFillStale}};
    case fill::FillStatus::none:
      break;
  }
  return {FillTone::neutral, "No fill", {}};
}

void FillDensityModel::set_report(std::shared_ptr<const fill::DensityReport> report) {
  report_ = std::move(report);
  rule_.reset();
  window_.reset();
}

void FillDensityModel::set_imported(std::map<std::string, double> values) { imported_ = std::move(values); }

std::string FillDensityModel::boundary_text() const {
  if (report_ == nullptr) {
    return {};
  }
  const double um = report_->um_per_unit;
  return report_->boundary_source + " · " + fixed(static_cast<double>(report_->boundary.width()) * um, 3) + " × " +
         fixed(static_cast<double>(report_->boundary.height()) * um, 3) + " µm";
}

std::size_t FillDensityModel::failing_rules() const {
  if (report_ == nullptr) {
    return 0;
  }
  return static_cast<std::size_t>(std::count_if(report_->rules.begin(), report_->rules.end(),
                                                [](const auto& r) { return r.blocking && !r.pass; }));
}

void FillDensityModel::add_imported(const fill::RuleResult& rule, DensityRuleRow& row) const {
  if (imported_.empty() || !rule.native_not_signoff) {
    return;
  }
  const auto it = imported_.find(rule.rule_id);
  if (it == imported_.end()) {
    row.imported = "not in run";
    return;
  }
  row.imported = fixed(it->second, 3);
  const std::optional<double> native = single_value(rule);
  row.imported_differs = native && std::abs(*native - it->second) >= kDiffers;
}

DensityRuleRow FillDensityModel::rule_row(const fill::RuleResult& rule) const {
  DensityRuleRow row;
  row.id = rule.rule_id;
  row.scope = scope_name(rule.scope);
  row.value = value_text(rule);
  row.bound = bound_text(rule);
  Verdict v = verdict(rule);
  row.result = std::move(v.text);
  row.tone = v.tone;
  row.native_not_signoff = rule.native_not_signoff;
  if (rule.stopped) {
    row.note = rule.stopped->code + ": " + rule.stopped->text;
  } else if (rule.unmerged_value) {
    const double unmerged = *rule.unmerged_value;
    const bool changes = (excess(rule, unmerged) == 0.0 && !at_exclusive_bound(rule, unmerged)) != rule.pass;
    row.note = "unmerged sum " + fixed(*rule.unmerged_value, 3);
    if (changes) {
      row.note += std::string{rule.pass ? " would fail (" : " would pass ("} +
                  std::string{fill::codes::kUnmergedVerdict} + "); merged area decides";
    }
  }
  add_imported(rule, row);
  return row;
}

std::vector<DensityRuleRow> FillDensityModel::rule_rows() const {
  std::vector<DensityRuleRow> out;
  if (report_ != nullptr) {
    for (const fill::RuleResult& rule : report_->rules) {
      out.push_back(rule_row(rule));
    }
  }
  return out;
}

bool FillDensityModel::select_rule(std::size_t index) {
  if (report_ == nullptr || index >= report_->rules.size()) {
    return false;
  }
  rule_ = index;
  window_.reset();
  return true;
}

std::vector<const fill::DensityWindow*> FillDensityModel::failing() const {
  std::vector<const fill::DensityWindow*> out;
  if (rule_) {
    for (const fill::DensityWindow& w : report_->rules[*rule_].windows) {
      if (!w.pass) {
        out.push_back(&w);
      }
    }
  }
  return out;
}

std::vector<DensityWindowRow> FillDensityModel::failing_windows() const {
  std::vector<DensityWindowRow> out;
  for (const fill::DensityWindow* w : failing()) {
    const double um = report_->um_per_unit;
    DensityWindowRow row;
    row.corner = "(" + fixed(w->window.x0 * um, 3) + ", " + fixed(w->window.y0 * um, 3) + ") µm";
    row.value = fixed(w->value, 3);
    row.true_window = w->true_window ? fixed(*w->true_window, 3) : std::string{};
    row.verdict = window_verdict(report_->rules[*rule_], w->value);
    row.differs = w->differs;
    out.push_back(std::move(row));
  }
  return out;
}

std::optional<DensityFocus> FillDensityModel::select_window(std::size_t index) {
  const std::vector<const fill::DensityWindow*> windows = failing();
  if (index >= windows.size()) {
    return std::nullopt;
  }
  window_ = index;
  const fill::DensityWindow& w = *windows[index];
  const fill::RuleResult& rule = report_->rules[*rule_];
  std::string text = rule.rule_id + " " + fixed(w.value, 3);
  if (w.true_window) {
    text += " (true window " + fixed(*w.true_window, 3) + ")";
  }
  return DensityFocus{w.window, text + ", " + window_verdict(rule, w.value)};
}

}  // namespace hefesto::shell
