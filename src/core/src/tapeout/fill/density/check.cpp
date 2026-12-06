// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// check(): every rule of a rule set over a layout (design D4, D9, D13).
// - A check-density rule set runs the sky130 stepped check (exact,
//   stepped_check()) and reports each layer's windows and whole-chip value.
// - A native rule set (the KLayout-defined decks: IHP density.drc, the
//   gf180mcu deck, the sky130 precheck) is measured natively over the
//   selected boundary: the session's current output style generated flat
//   over the boundary, each rule's layer expression merged from the layers
//   its terms select, global rules on the merged area (and the unmerged
//   sum), window rules on a prefix-sum grid. Every result is labelled
//   "native (not sign-off)" (TAPEOUT-DENSITY-008; Q-TAPEOUT-51).
// The run reads the session only (the caller holds the read lock).
//
// Owner: RULES.

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mask/gen/generate.hpp"
#include "hefesto/tapeout/fill/api.hpp"
#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tapeout/fill/density/coverage.hpp"
#include "hefesto/tapeout/fill/density/rules.hpp"
#include "hefesto/tapeout/fill/density/stepped.hpp"

namespace hefesto::tapeout::fill {

namespace {

constexpr std::string_view kNoStyle = "MASK-GEN-002";

bool session_compat(const editor::EditorState& editor) { return editor.drc.compat_settings().magic_compat; }

std::string format_value(double v) {
  char buf[32];
  std::snprintf(buf, sizeof buf, "%.3f", v);
  return buf;
}

// ---- the sky130 stepped check as a report ---------------------------------

const DensityRule* rule_for(const RuleSet& rules, std::string_view cif_layer, RuleScope scope) {
  const auto it = std::find_if(rules.rules.begin(), rules.rules.end(),
                               [&](const DensityRule& r) { return r.layer == cif_layer && r.scope == scope; });
  return it == rules.rules.end() ? nullptr : &*it;
}

RuleResult stepped_rule(const DensityRule* rule, const SteppedLayer& layer, RuleScope scope) {
  RuleResult out;
  out.rule_id = rule != nullptr ? rule->id : std::string{layer.name} + (scope == RuleScope::global ? ".global" : "");
  out.layer = std::string{layer.cif_layer};
  out.scope = scope;
  out.min = layer.min;
  out.max = layer.max;
  out.blocking = !layer.informational();
  return out;
}

RuleResult stepped_windows(const RuleSet& rules, const SteppedResult& r, std::size_t l) {
  const SteppedLayer& bounds = r.bounds.window[l];
  RuleResult out = stepped_rule(rule_for(rules, bounds.cif_layer, RuleScope::window), bounds, RuleScope::window);
  const SteppedWindows& windows = r.layers[l].windows;
  out.windows.reserve(windows.size());
  for (std::size_t i = 0; i < windows.size(); ++i) {
    const SteppedWindow w = windows[i];
    DensityWindow d;
    d.window = w.area;
    d.value = w.reference;
    d.reference = w.reference;
    d.true_window = w.true_value;
    d.differs = w.differs;
    d.pass = passes(w.check);
    out.pass = out.pass && d.pass;
    out.windows.push_back(d);
  }
  return out;
}

RuleResult stepped_global(const RuleSet& rules, const SteppedResult& r, std::size_t l) {
  const SteppedLayer& bounds = r.bounds.global[l];
  RuleResult out = stepped_rule(rule_for(rules, bounds.cif_layer, RuleScope::global), bounds, RuleScope::global);
  out.global_value = r.layers[l].global.reference;
  out.global_true_window = r.layers[l].global.true_value;
  out.pass = passes(r.layers[l].global.check);
  return out;
}

diag::Outcome<DensityReport> stepped_report(const DensityRequest& request) {
  SteppedRequest sr;
  sr.session = request.session;
  sr.top = request.top;
  sr.magic_compat = session_compat(*request.session);
  sr.rules = request.rules;
  sr.controls = request.controls;
  diag::Outcome<SteppedResult> result = stepped_check(sr);
  if (!result.ok()) {
    return result.error();
  }
  auto stepped = std::make_shared<const SteppedResult>(std::move(result).value());
  DensityReport report;
  report.boundary_source = stepped->fixed_bbox ? "FIXED_BBOX" : "bbox";
  report.boundary = stepped->shape.extent;
  report.um_per_unit = stepped->shape.step_x > 0 ? 70.0 / static_cast<double>(stepped->shape.step_x) : 0.0;
  if (stepped->too_small) {  // Q-TAPEOUT-242: the tiles only; the command then fails
    report.pass = false;
    report.notes.push_back(too_small_error());
    report.stepped = std::move(stepped);
    return report;
  }
  for (std::size_t l = 0; l < kSteppedLayerCount; ++l) {
    report.rules.push_back(stepped_windows(*request.rules, *stepped, l));
  }
  for (std::size_t l = 0; l < kSteppedLayerCount; ++l) {
    report.rules.push_back(stepped_global(*request.rules, *stepped, l));
  }
  report.pass = stepped->pass;
  report.stepped = std::move(stepped);
  return report;
}

// ---- native rule sets ---------------------------------------------------------

/// Mask units are internal units times the style's scale factor; one mask
/// unit is 10 nm / expander (centimicrons, or finer with `units`).
struct Units {
  std::int64_t scale = 1;
  double nm_per_mask = 10.0;

  explicit Units(const mask::OutputStyle& style)
      : scale(std::max<std::int64_t>(style.scale.scale_factor, 1)),
        nm_per_mask(10.0 / static_cast<double>(std::max(style.scale.expander, 1))) {}

  [[nodiscard]] db::Coord to_mask(Nm nm) const { return static_cast<db::Coord>(std::llround(static_cast<double>(nm) / nm_per_mask)); }
  [[nodiscard]] db::Rect to_mask(const db::Rect& r) const {
    return db::Rect{static_cast<db::Coord>(r.x0 * scale), static_cast<db::Coord>(r.y0 * scale),
                    static_cast<db::Coord>(r.x1 * scale), static_cast<db::Coord>(r.y1 * scale)};
  }
  [[nodiscard]] db::Rect to_internal(const db::Rect& r) const {
    const auto down = [this](std::int64_t v) { return static_cast<db::Coord>(v / scale); };
    return db::Rect{down(r.x0), down(r.y0), down(r.x1), down(r.y1)};
  }
  [[nodiscard]] Nm to_nm(std::int64_t mask) const { return std::llround(static_cast<double>(mask) * nm_per_mask); }
};

struct ParsedRule {
  const DensityRule* rule = nullptr;
  std::vector<LayerTerm> terms;
  std::vector<std::vector<std::size_t>> layers;  // per term
};

std::string join_names(const mask::OutputStyle& style, const std::vector<bool>& wanted) {
  std::set<std::string> names;
  for (std::size_t i = 0; i < wanted.size(); ++i) {
    if (wanted[i]) {
      names.insert(style.layers[i].name);
    }
  }
  std::string out;
  for (const std::string& n : names) {
    out += (out.empty() ? "" : ",") + n;
  }
  return out;
}

class NativeRun {
 public:
  NativeRun(const DensityRequest& request, std::shared_ptr<const mask::OutputStyle> style)
      : request_(request), editor_(*request.session), style_(std::move(style)), units_(*style_),
        source_(coverage_source(editor_, session_compat(editor_))) {}

  diag::Outcome<DensityReport> run() {
    diag::Status parsed = parse_rules();
    if (!parsed.ok()) {
      return parsed.error();
    }
    const Boundary boundary = select_boundary(*request_.top, *request_.rules,
                                              [this](const BoundaryLayer& b) { return boundary_box(b); });
    report_.boundary = boundary.box;
    report_.boundary_source = boundary.source;
    report_.notes = boundary.notes;
    report_.um_per_unit = units_.nm_per_mask * static_cast<double>(units_.scale) / 1000.0;
    region_ = units_.to_mask(boundary.box);
    generate();
    progress_total_ = progress_total();
    report_.notes.push_back(diag::make(codes::kNativeNotSignoff,
                                       "Rule set " + request_.rules->id +
                                           ": every result is native (not sign-off); the deck runs in the sign-off "
                                           "checklist."));
    for (const ParsedRule& p : parsed_) {
      report_.rules.push_back(evaluate(p));
      if (cancelled()) {  // checked per rule and per window row
        return diag::make(codes::kDensityCancelled, "The density check was cancelled; nothing was reported.");
      }
    }
    finish_verdict();
    return std::move(report_);
  }

 private:
  diag::Status parse_rules() {
    for (const DensityRule& rule : request_.rules->rules) {
      diag::Outcome<std::vector<LayerTerm>> terms = parse_layer_expression(rule.layer);
      if (!terms.ok()) {
        return terms.error();
      }
      ParsedRule p{&rule, std::move(terms).value(), {}};
      p.layers = resolve_terms(p.terms, *style_);
      parsed_.push_back(std::move(p));
    }
    return diag::Done{};
  }

  [[nodiscard]] bool cancelled() const {
    return request_.controls.cancel != nullptr && request_.controls.cancel->load(std::memory_order_relaxed);
  }

  void step() {
    ++progress_done_;
    if (request_.controls.progress) {
      request_.controls.progress(progress_done_, progress_total_);
    }
  }

  // The layers' planes generated flat over `area_internal` (mask units).
  mask::LayerPlanes generate_layers(const std::vector<bool>& wanted, const db::Rect& area_internal) {
    const std::string names = join_names(*style_, wanted);
    if (names.empty() || area_internal.x1 <= area_internal.x0 || area_internal.y1 <= area_internal.y0) {
      return {};
    }
    diag::Outcome<mask::LayerSelection> sel = mask::select_layers(*style_, names);
    if (!sel.ok()) {
      return {};
    }
    mask::GenerateOptions options;
    options.layers = sel.value().depend;
    options.report_errors = false;
    return mask::generate_flat(source_, *request_.top, area_internal, *style_, ctx_, options);
  }

  std::optional<db::Rect> boundary_box(const BoundaryLayer& layer) {
    std::vector<bool> wanted(style_->layers.size(), false);
    for (std::size_t i = 0; i < style_->layers.size(); ++i) {
      const mask::OutputLayer& l = style_->layers[i];
      wanted[i] = !l.temporary && l.gds && l.gds->layer == layer.gds.layer && l.gds->datatype == layer.gds.datatype;
    }
    db::Rect area = request_.top->bbox();
    if (const std::optional<db::Rect> fixed = fixed_bbox(*request_.top)) {
      area = db::include(area, *fixed);
    }
    const mask::LayerPlanes planes = generate_layers(wanted, area);
    std::optional<db::Rect> box;
    for (std::size_t i = 0; i < wanted.size(); ++i) {
      if (!wanted[i] || planes[i] == nullptr) {
        continue;
      }
      for (const db::Rect& r : planes[i]->solid_rects()) {
        box = box ? db::include(*box, r) : r;
      }
    }
    return box ? std::optional{units_.to_internal(*box)} : std::nullopt;
  }

  void generate() {
    std::vector<bool> wanted(style_->layers.size(), false);
    for (const ParsedRule& p : parsed_) {
      for (const auto& term : p.layers) {
        for (const std::size_t i : term) {
          wanted[i] = true;
        }
      }
    }
    planes_ = generate_layers(wanted, report_.boundary);
  }

  [[nodiscard]] std::uint64_t progress_total() const {
    std::uint64_t total = 0;
    for (const ParsedRule& p : parsed_) {
      total += p.rule->scope == RuleScope::window
                   ? axis_origins(region_.y0, region_.y1, units_.to_mask(p.rule->window),
                                  units_.to_mask(p.rule->step), true)
                         .size()
                   : 1;
    }
    return total;
  }

  // The rule's merged plane: terms applied left to right.
  void merge(const ParsedRule& p, mask::MaskPlane& merged) const {
    for (std::size_t t = 0; t < p.terms.size(); ++t) {
      for (const std::size_t i : p.layers[t]) {
        if (planes_[i] == nullptr) {
          continue;
        }
        (void)(p.terms[t].subtract ? merged.subtract(*planes_[i]) : merged.unite(*planes_[i]));
      }
    }
  }

  // The unmerged sum: each added layer's area outside the subtracted ones.
  [[nodiscard]] double unmerged_area(const ParsedRule& p) const {
    mask::MaskPlane minus;
    for (std::size_t t = 0; t < p.terms.size(); ++t) {
      for (const std::size_t i : p.layers[t]) {
        if (p.terms[t].subtract && planes_[i] != nullptr) {
          (void)minus.unite(*planes_[i]);
        }
      }
    }
    double sum = 0.0;
    for (std::size_t t = 0; t < p.terms.size(); ++t) {
      for (const std::size_t i : p.layers[t]) {
        if (p.terms[t].subtract || planes_[i] == nullptr) {
          continue;
        }
        mask::MaskPlane copy;
        copy.copy_from(*planes_[i]);
        (void)copy.subtract(minus);
        sum += copy.solid_area();
      }
    }
    return sum;
  }

  RuleResult base_result(const DensityRule& rule) const {
    RuleResult out;
    out.rule_id = rule.id;
    out.layer = rule.layer;
    out.scope = rule.scope;
    out.min = rule.min;
    out.max = rule.max;
    out.native_not_signoff = true;
    out.blocking = rule.blocking;
    return out;
  }

  RuleResult evaluate(const ParsedRule& p) {
    RuleResult out = base_result(*p.rule);
    if (p.rule->scope == RuleScope::region) {
      out.checked = false;  // Q-TAPEOUT-135
      step();
      return out;
    }
    mask::MaskPlane merged;
    merge(p, merged);
    if (p.rule->scope == RuleScope::global) {
      evaluate_global(p, merged, out);
      step();
    } else {
      evaluate_windows(*p.rule, merged, out);
    }
    return out;
  }

  void evaluate_global(const ParsedRule& p, const mask::MaskPlane& merged, RuleResult& out) {
    const double region_area = static_cast<double>(region_.width()) * static_cast<double>(region_.height());
    const GlobalValue g = global_value(*p.rule, merged.solid_area(), unmerged_area(p), region_area);
    out.global_value = g.value;
    out.unmerged_value = g.unmerged;
    out.pass = g.pass;
    if (g.unmerged_changes_verdict) {
      report_.notes.push_back(diag::make(codes::kUnmergedVerdict,
                                         "Rule " + p.rule->id + ": the unmerged sum " + format_value(*g.unmerged) +
                                             " would " + (g.pass ? "fail" : "pass") + " where the merged value " +
                                             format_value(g.value) + " " + (g.pass ? "passes" : "fails") +
                                             "; the merged value is authoritative."));
    }
  }

  void evaluate_windows(const DensityRule& rule, const mask::MaskPlane& merged, RuleResult& out) {
    const diag::Status cap = check_rule_windows(rule.id, units_.to_nm(region_.width()), units_.to_nm(region_.height()),
                                                rule.window, rule.step, request_.controls.limits);
    if (!cap.ok()) {
      out.stopped = cap.error();
      out.pass = false;
      report_.notes.push_back(cap.error());
      return;
    }
    const db::Coord size = units_.to_mask(rule.window);
    const db::Coord step_size = units_.to_mask(rule.step);
    const std::vector<db::Coord> xs = axis_origins(region_.x0, region_.x1, size, step_size, true);
    const std::vector<db::Coord> ys = axis_origins(region_.y0, region_.y1, size, step_size, true);
    AreaGrid grid(edges(xs, size, region_.x1), edges(ys, size, region_.y1));
    for (const db::TileView& t : merged.solid_tiles()) {
      grid.add(t);
    }
    grid.finish();
    for (const db::Coord y : ys) {
      if (cancelled()) {
        return;  // run() reports the cancellation
      }
      for (const db::Coord x : xs) {
        out.windows.push_back(window(rule, grid, x, y, size));
        out.pass = out.pass && out.windows.back().pass;
      }
      step();
    }
  }

  static std::vector<db::Coord> edges(const std::vector<db::Coord>& origins, db::Coord size, db::Coord hi) {
    std::vector<db::Coord> out;
    out.reserve(origins.size() * 2);
    for (const db::Coord o : origins) {
      out.push_back(o);
      out.push_back(static_cast<db::Coord>(std::min<std::int64_t>(std::int64_t{o} + size, hi)));
    }
    return out;
  }

  DensityWindow window(const DensityRule& rule, const AreaGrid& grid, db::Coord x, db::Coord y,
                       db::Coord size) const {
    const db::Rect w{x, y, static_cast<db::Coord>(std::min<std::int64_t>(std::int64_t{x} + size, region_.x1)),
                     static_cast<db::Coord>(std::min<std::int64_t>(std::int64_t{y} + size, region_.y1))};
    DensityWindow out;
    out.window = units_.to_internal(w);
    const double area = static_cast<double>(w.width()) * static_cast<double>(w.height());
    out.value = area > 0.0 ? grid.area(w) / area : 0.0;
    out.pass = within_bounds(rule, out.value);
    return out;
  }

  void finish_verdict() {
    report_.pass = true;
    for (const RuleResult& r : report_.rules) {
      if (r.blocking && !r.pass) {
        report_.pass = false;
        report_.notes.push_back(diag::make(codes::kDensityViolation, "Density rule " + r.rule_id + " fails."));
      }
    }
  }

  const DensityRequest& request_;
  const editor::EditorState& editor_;
  std::shared_ptr<const mask::OutputStyle> style_;
  Units units_;
  mask::GenerationSource source_;
  mask::GenerationContext ctx_;
  std::vector<ParsedRule> parsed_;
  mask::LayerPlanes planes_;
  db::Rect region_{0, 0, 0, 0};
  DensityReport report_;
  std::uint64_t progress_done_ = 0;
  std::uint64_t progress_total_ = 0;
};

}  // namespace

diag::Outcome<DensityReport> check(const DensityRequest& request) {
  if (request.session == nullptr || request.top == nullptr || request.rules == nullptr) {
    return diag::make(codes::kNoRuleSet, "density check: no layout or no rule set");
  }
  diag::Outcome<DensityReport> report = [&]() -> diag::Outcome<DensityReport> {
    if (request.rules->kind == RuleSetKind::check_density) {
      return stepped_report(request);
    }
    std::shared_ptr<const mask::OutputStyle> style = request.session->mask.output_styles.current_shared();
    if (style == nullptr) {
      return diag::make(kNoStyle, "No CIF output style set!");
    }
    return NativeRun(request, std::move(style)).run();
  }();
  if (report.ok()) {
    DensityReport& r = report.value();
    r.rule_set = request.rules->id;
    r.rule_set_origin = request.rules->origin;
    if (r.pdk.empty() && !request.rules->pdks.empty()) {
      r.pdk = request.rules->pdks.front();
    }
  }
  return report;
}

}  // namespace hefesto::tapeout::fill
