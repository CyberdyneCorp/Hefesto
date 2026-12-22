// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The 3D tab's overlay controls as view models (view3d_overlay.hpp; task
// 15.1 shell part). Owner: SHELL.

#include "hefesto/shell/view3d_overlay.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <iterator>
#include <limits>
#include <mutex>
#include <numeric>

#include "hefesto/editor/editor_state.hpp"
#include "hefesto/view3d/overlay/capacitance.hpp"
#include "hefesto/view3d/overlay/resistance.hpp"
#include "hefesto/view3d/overlay/sim_field.hpp"

namespace hefesto::shell {

namespace {

constexpr std::string_view kSimulationReason = "needs a simulation run (M9)";
constexpr std::string_view kReliabilityReason = "needs a reliability run (M9)";

std::string ext_reason(const OverlaySources& s) {
  return "no extraction data: " + s.cell + ".ext not found; run extract all";
}

std::string res_reason(const OverlaySources& s) {
  return "no resistance network: " + s.cell + ".res.ext not found; run extresist";
}

// The short form a disabled menu entry carries after its label.
std::string short_reason(OverlayKind overlay) {
  switch (overlay) {
    case OverlayKind::node_capacitance:
    case OverlayKind::coupling_capacitance:
      return "no .ext";
    case OverlayKind::resistance_network:
      return "no .res.ext";
    case OverlayKind::current_density:
      return "needs simulation (M9)";
    case OverlayKind::ir_drop:
    case OverlayKind::electromigration:
      return "needs reliability run (M9)";
    case OverlayKind::none:
      break;
  }
  return {};
}

std::string label_of(OverlayKind overlay) {
  return std::string{view3d::overlay::overlay_label(overlay)};
}

// The legend's stops at its positions, else spread evenly from 0 to 1.
std::vector<LegendStopView> legend_stops(const view3d::overlay::Legend& legend) {
  std::vector<LegendStopView> out;
  const std::size_t n = legend.stops.size();
  const bool placed = legend.positions.size() == n;
  for (std::size_t i = 0; i < n; ++i) {
    const float even = n > 1 ? static_cast<float>(i) / static_cast<float>(n - 1) : 0.0F;
    const float t = placed ? static_cast<float>(legend.positions[i]) : even;
    const view3d::overlay::Rgb& c = legend.stops[i];
    out.push_back(LegendStopView{t, {static_cast<float>(c[0]) / 255.0F, static_cast<float>(c[1]) / 255.0F,
                                     static_cast<float>(c[2]) / 255.0F}});
  }
  return out;
}

// The legend's ticks placed by value in [lo, hi] (outside: dropped; a
// single value: at 0).
std::vector<LegendTickView> legend_ticks(const view3d::overlay::Legend& legend, double lo, double hi) {
  std::vector<LegendTickView> out;
  const double span = hi - lo;
  for (const view3d::overlay::LegendTick& tick : legend.ticks) {
    if (!std::isfinite(tick.value) || tick.value < lo || tick.value > hi) continue;
    const double t = span > 0.0 ? (tick.value - lo) / span : 0.0;
    out.push_back(LegendTickView{static_cast<float>(t), tick.label});
  }
  return out;
}

bool boxes_near(const std::array<float, 4>& a, const std::array<float, 4>& b) noexcept {
  return a[0] < b[2] + kEdgeLabelGap && b[0] < a[2] + kEdgeLabelGap && a[1] < b[3] + kEdgeLabelGap &&
         b[1] < a[3] + kEdgeLabelGap;
}

// The label box of `c` (x0, y0, x1, y1), when it lies wholly inside `area`.
std::optional<std::array<float, 4>> label_box(const EdgeLabelCandidate& c, const LabelArea& area) {
  if (!c.anchor || !(c.width > 0.0F) || !(c.height > 0.0F)) return std::nullopt;
  const auto [x, y] = *c.anchor;
  if (!std::isfinite(x) || !std::isfinite(y)) return std::nullopt;
  const std::array<float, 4> box{x - c.width / 2.0F, y - c.height / 2.0F, x + c.width / 2.0F, y + c.height / 2.0F};
  if (box[0] < area.x0 || box[1] < area.y0 || box[2] > area.x1 || box[3] > area.y1) return std::nullopt;
  return box;
}

}  // namespace

std::string overlay_unavailable_reason(OverlayKind overlay, const OverlaySources& sources) {
  switch (overlay) {
    case OverlayKind::node_capacitance:
    case OverlayKind::coupling_capacitance:
      return sources.ext ? std::string{} : ext_reason(sources);
    case OverlayKind::resistance_network:
      return sources.res_ext ? std::string{} : res_reason(sources);
    case OverlayKind::current_density:
      return sources.simulation ? std::string{} : std::string{kSimulationReason};
    case OverlayKind::ir_drop:
    case OverlayKind::electromigration:
      return sources.reliability ? std::string{} : std::string{kReliabilityReason};
    case OverlayKind::none:
      break;
  }
  return {};
}

std::vector<OverlayEntryView> overlay_entries(const OverlaySources& sources, OverlayKind selected) {
  std::vector<OverlayEntryView> out;
  out.reserve(view3d::overlay::kOverlayKinds.size());
  for (const OverlayKind overlay : view3d::overlay::kOverlayKinds) {
    OverlayEntryView e;
    e.overlay = overlay;
    e.reason = overlay_unavailable_reason(overlay, sources);
    e.enabled = e.reason.empty();
    e.selected = overlay == selected && e.enabled;
    const std::string label = label_of(overlay);
    e.label = e.enabled ? label : label + " (" + short_reason(overlay) + ")";
    e.accessible_name = label;
    if (e.selected) e.accessible_name += ", selected";
    if (!e.enabled) e.accessible_name += ", unavailable: " + e.reason;
    out.push_back(std::move(e));
  }
  return out;
}

OverlayKind effective_overlay(OverlayKind requested, const OverlaySources& sources) {
  return overlay_unavailable_reason(requested, sources).empty() ? requested : OverlayKind::none;
}

std::string overlay_button_label(OverlayKind selected) {
  return "Overlay: " + label_of(selected);
}

std::string overlay_button_name(OverlayKind selected) {
  return "Overlay menu, " + label_of(selected);
}

bool overlay_uses_prisms(OverlayKind overlay) noexcept {
  return overlay == OverlayKind::node_capacitance || overlay == OverlayKind::current_density ||
         overlay == OverlayKind::ir_drop || overlay == OverlayKind::electromigration;
}

bool overlay_uses_edges(OverlayKind overlay) noexcept {
  return overlay == OverlayKind::coupling_capacitance || overlay == OverlayKind::resistance_network;
}

double step_threshold(double value_ff, int step) noexcept {
  const auto& ladder = kCouplingThresholdsFf;
  // The step at or just below the value (a value between steps snaps to it first).
  std::size_t i = 0;
  while (i + 1 < ladder.size() && ladder[i + 1] <= value_ff + 1e-12) ++i;
  if (step > 0) return ladder[std::min(i + static_cast<std::size_t>(step), ladder.size() - 1)];
  if (step < 0) {
    if (ladder[i] < value_ff - 1e-12) return ladder[i];  // snapped down
    const std::size_t down = static_cast<std::size_t>(-step);
    return ladder[i >= down ? i - down : 0];
  }
  return value_ff;
}

std::string threshold_text(double value_ff) {
  if (!(value_ff > 0.0)) return "All";
  return "≥ " + view3d::overlay::format_with_unit(value_ff, "fF");
}

std::string threshold_name(double value_ff) {
  if (!(value_ff > 0.0)) return "Coupling threshold, all markers shown";
  return "Coupling threshold, " + view3d::overlay::format_value(value_ff) + " femtofarads";
}

bool passes_threshold(double value_ff, double threshold_ff) noexcept {
  return !(threshold_ff > 0.0) || std::abs(value_ff) >= threshold_ff;
}

int step_opacity(int percent, int step) noexcept {
  const long next = static_cast<long>(percent) + static_cast<long>(step) * kOverlayOpacityStep;
  return static_cast<int>(std::clamp(next, 0L, 100L));
}

std::string opacity_text(int percent) {
  return std::to_string(std::clamp(percent, 0, 100)) + " %";
}

std::string opacity_name(int percent) {
  return "Overlay opacity, " + std::to_string(std::clamp(percent, 0, 100)) + " percent";
}

float opacity_alpha(int percent) noexcept {
  return static_cast<float>(std::clamp(percent, 0, 100)) / 100.0F;
}

OverlayStepperView opacity_stepper(const OverlayControls& controls, OverlayKind shown) {
  OverlayStepperView v;
  v.label = "Opacity";
  v.value = opacity_text(controls.opacity_percent);
  v.accessible_name = opacity_name(controls.opacity_percent);
  const bool on = shown != OverlayKind::none;
  v.down_enabled = on && controls.opacity_percent > 0;
  v.up_enabled = on && controls.opacity_percent < 100;
  v.tooltip = on ? "Overlay opacity, 0 to 100 %" : "Choose an overlay first";
  return v;
}

OverlayStepperView threshold_stepper(const OverlayControls& controls, OverlayKind shown) {
  OverlayStepperView v;
  v.label = "Coupling threshold";
  v.value = threshold_text(controls.threshold_ff);
  v.accessible_name = threshold_name(controls.threshold_ff);
  const bool on = shown == OverlayKind::coupling_capacitance;
  v.down_enabled = on && controls.threshold_ff > 0.0;
  v.up_enabled = on && controls.threshold_ff < kCouplingThresholdsFf.back();
  v.tooltip = "Coupling capacitance overlay only: markers below the threshold are not drawn";
  return v;
}

bool is_field_overlay(OverlayKind overlay) noexcept {
  return overlay == OverlayKind::current_density || overlay == OverlayKind::ir_drop ||
         overlay == OverlayKind::electromigration;
}

view3d::overlay::FieldQuantity field_default_quantity(OverlayKind overlay) noexcept {
  using view3d::overlay::FieldQuantity;
  if (overlay == OverlayKind::ir_drop) return FieldQuantity::ir_drop;
  if (overlay == OverlayKind::electromigration) return FieldQuantity::em_ratio;
  return FieldQuantity::current_density;
}

std::vector<view3d::overlay::FieldQuantity> field_quantities(std::span<const view3d::overlay::FieldQuantity> fields,
                                                             OverlayKind overlay) {
  std::vector<view3d::overlay::FieldQuantity> out;
  if (!is_field_overlay(overlay)) return out;
  for (const view3d::overlay::FieldQuantity q : fields) {
    if (view3d::overlay::overlay_of(q) == overlay && std::find(out.begin(), out.end(), q) == out.end()) {
      out.push_back(q);
    }
  }
  return out;
}

std::optional<view3d::overlay::FieldQuantity> shown_quantity(const OverlayControls& controls,
                                                             const OverlaySources& sources, OverlayKind shown) {
  const std::vector<view3d::overlay::FieldQuantity> listed = field_quantities(sources.fields, shown);
  const auto has = [&listed](view3d::overlay::FieldQuantity q) {
    return std::find(listed.begin(), listed.end(), q) != listed.end();
  };
  if (controls.field_quantity && has(*controls.field_quantity)) return controls.field_quantity;
  if (has(field_default_quantity(shown))) return field_default_quantity(shown);
  if (listed.empty()) return std::nullopt;
  return listed.front();
}

std::optional<view3d::overlay::FieldQuantity> step_quantity(const OverlayControls& controls,
                                                            const OverlaySources& sources, OverlayKind shown,
                                                            int step) {
  const std::optional<view3d::overlay::FieldQuantity> now = shown_quantity(controls, sources, shown);
  if (!now || step == 0) return now;
  const std::vector<view3d::overlay::FieldQuantity> listed = field_quantities(sources.fields, shown);
  const std::ptrdiff_t at = std::find(listed.begin(), listed.end(), *now) - listed.begin();
  const std::ptrdiff_t last = std::ssize(listed) - 1;
  return listed[static_cast<std::size_t>(std::clamp<std::ptrdiff_t>(at + step, 0, last))];
}

OverlayStepperView dataset_stepper(const OverlayControls& controls, const OverlaySources& sources,
                                   OverlayKind shown) {
  OverlayStepperView v;
  v.label = "Dataset";
  const std::optional<view3d::overlay::FieldQuantity> q = shown_quantity(controls, sources, shown);
  v.value = q ? std::string{view3d::overlay::quantity_name(*q)} : std::string{"–"};
  v.accessible_name = q ? "Overlay dataset, " + v.value : std::string{"Overlay dataset, none"};
  const std::vector<view3d::overlay::FieldQuantity> listed = field_quantities(sources.fields, shown);
  if (q && listed.size() > 1) {
    v.down_enabled = *q != listed.front();
    v.up_enabled = *q != listed.back();
  }
  v.tooltip = "Field overlays only: the dataset shown (IR drop: ir.drop, ir.current; "
              "Electromigration: em.ratio, em.density, em.cut)";
  return v;
}

OverlayDrawState overlay_draw_state(const OverlayControls& controls, OverlayKind shown,
                                    std::span<const double> edge_values) {
  OverlayDrawState s;
  if (shown == OverlayKind::none) return s;
  s.alpha = opacity_alpha(controls.opacity_percent);
  s.dim_base = overlay_uses_prisms(shown);
  if (!overlay_uses_edges(shown)) return s;
  const bool filter = shown == OverlayKind::coupling_capacitance;
  for (std::size_t i = 0; i < edge_values.size(); ++i) {
    if (!filter || passes_threshold(edge_values[i], controls.threshold_ff)) s.edges.push_back(i);
  }
  return s;
}

std::array<float, 3> ramp_color(std::span<const LegendStopView> stops, float t) noexcept {
  if (stops.empty()) return {0.0F, 0.0F, 0.0F};
  const float u = std::isfinite(t) ? std::clamp(t, 0.0F, 1.0F) : 0.0F;
  if (u <= stops.front().t) return stops.front().rgb;
  for (std::size_t i = 1; i < stops.size(); ++i) {
    const LegendStopView& a = stops[i - 1];
    const LegendStopView& b = stops[i];
    if (u > b.t) continue;
    const float span = b.t - a.t;
    const float f = span > 0.0F ? (u - a.t) / span : 1.0F;
    return {a.rgb[0] + (b.rgb[0] - a.rgb[0]) * f, a.rgb[1] + (b.rgb[1] - a.rgb[1]) * f,
            a.rgb[2] + (b.rgb[2] - a.rgb[2]) * f};
  }
  return stops.back().rgb;
}

LegendView legend_view(const view3d::overlay::Legend& legend, const std::string& extra_notice) {
  using view3d::overlay::format_value;
  using view3d::overlay::format_with_unit;
  LegendView v;
  v.visible = true;
  v.title = legend.title;
  v.unit = legend.unit;
  v.notice = legend.notice;
  if (!extra_notice.empty() && v.notice.find(extra_notice) == std::string::npos) {
    v.notice += v.notice.empty() ? extra_notice : " " + extra_notice;
  }
  const double lo = std::min(legend.min, legend.max);
  const double hi = std::max(legend.min, legend.max);
  const bool ranged = !legend.ticks.empty();  // no data or no finite range: no range to show
  if (ranged) v.range_text = format_value(lo) + " – " + format_with_unit(hi, legend.unit);
  v.stops = legend_stops(legend);
  v.ticks = legend_ticks(legend, lo, hi);
  v.accessible_name = "Legend: " + legend.title + " in " + legend.unit;
  if (ranged) v.accessible_name += ", from " + format_value(lo) + " to " + format_with_unit(hi, legend.unit);
  if (!v.notice.empty()) v.accessible_name += "; " + v.notice;
  return v;
}

namespace {

// Removes the first `sentence` (and the space before or after it) from `text`.
void drop_sentence(std::string& text, const std::string& sentence) {
  const std::size_t at = text.find(sentence);
  if (at == std::string::npos) return;
  std::size_t from = at;
  std::size_t count = sentence.size();
  if (from > 0 && text[from - 1] == ' ') {
    --from;
    ++count;
  } else if (from + count < text.size() && text[from + count] == ' ') {
    ++count;
  }
  text.erase(from, count);
}

std::string source_line(const view3d::overlay::Dataset& ds) {
  std::string line = ds.run_id.empty() ? std::string{} : "Run " + ds.run_id;
  if (!ds.qualifier.empty()) line += line.empty() ? "Values " + ds.qualifier : ", " + ds.qualifier;
  return line;
}

}  // namespace

LegendView overlay_legend_view(const view3d::overlay::OverlayScene& scene) {
  const view3d::overlay::Dataset& ds = scene.dataset;
  if (ds.run_id.empty() && ds.qualifier.empty()) return legend_view(scene.legend, scene.notice);
  view3d::overlay::Legend legend = scene.legend;
  std::string notice = scene.notice;
  // make_legend's sentences (legend.hpp: the notice carries the run id and
  // the qualifier); the source line shows them instead.
  for (std::string* text : {&legend.notice, &notice}) {
    if (!ds.run_id.empty()) drop_sentence(*text, "Run " + ds.run_id + ".");
    if (!ds.qualifier.empty()) drop_sentence(*text, "Values are " + ds.qualifier + ".");
  }
  LegendView v = legend_view(legend, notice);
  v.source = source_line(ds);
  const std::string tail = v.notice.empty() ? std::string{} : "; " + v.notice;
  v.accessible_name.resize(v.accessible_name.size() - tail.size());
  v.accessible_name += "; " + v.source + tail;
  return v;
}

std::vector<bool> visible_tick_labels(std::span<const TickLabelBox> boxes) {
  std::vector<bool> shown(boxes.size(), false);
  if (boxes.empty()) return shown;
  shown.front() = true;
  shown.back() = true;
  const float last_left = boxes.back().left;
  float drawn_right = boxes.front().left + boxes.front().width;
  for (std::size_t i = 1; i + 1 < boxes.size(); ++i) {
    const TickLabelBox& b = boxes[i];
    if (b.left >= drawn_right + kTickLabelGap && b.left + b.width + kTickLabelGap <= last_left) {
      shown[i] = true;
      drawn_right = b.left + b.width;
    }
  }
  return shown;
}

std::vector<std::size_t> label_candidates(std::span<const double> values, std::size_t keep) {
  const auto magnitude = [&values](std::size_t i) {
    const double v = values[i];
    return std::isfinite(v) ? std::abs(v) : 0.0;
  };
  // A strict total order: decreasing |value|, then increasing index.
  const auto before = [&magnitude](std::size_t a, std::size_t b) {
    const double ma = magnitude(a);
    const double mb = magnitude(b);
    return ma != mb ? ma > mb : a < b;
  };
  std::vector<std::size_t> order(values.size());
  std::iota(order.begin(), order.end(), std::size_t{0});
  const std::size_t n = std::min(keep, order.size());
  const auto cut = order.begin() + static_cast<std::ptrdiff_t>(n);
  std::nth_element(order.begin(), cut, order.end(), before);
  order.resize(n);
  std::sort(order.begin(), order.end(), before);
  return order;
}

bool prisms_within_layers(std::span<const view3d::overlay::ColoredPrism> prisms,
                          std::span<const view3d::DrawHeight> heights, float slack) noexcept {
  if (prisms.empty()) return true;
  float lo = std::numeric_limits<float>::infinity();
  float hi = -std::numeric_limits<float>::infinity();
  for (const view3d::DrawHeight& d : heights) {
    if (d.height == 0.0F && d.thickness == 0.0F) continue;
    lo = std::min(lo, d.height);
    hi = std::max(hi, d.height + d.thickness);
  }
  if (!(hi >= lo)) return false;
  const float margin = (hi - lo) * slack;
  return std::all_of(prisms.begin(), prisms.end(), [&](const view3d::overlay::ColoredPrism& p) {
    return p.z_bottom >= lo - margin && p.z_top <= hi + margin;
  });
}

bool edge_labels_drawn(OverlayKind shown, bool current, const OverlayControls& controls) noexcept {
  return shown == OverlayKind::resistance_network && current && opacity_alpha(controls.opacity_percent) > 0.0F;
}

std::vector<std::size_t> place_edge_labels(std::span<const EdgeLabelCandidate> candidates, const LabelArea& area) {
  std::vector<std::size_t> order(candidates.size());
  std::iota(order.begin(), order.end(), std::size_t{0});
  // A NaN or infinite value sorts as 0 (a strict weak order for any input).
  const auto magnitude = [&candidates](std::size_t i) {
    const double v = candidates[i].value;
    return std::isfinite(v) ? std::abs(v) : 0.0;
  };
  std::stable_sort(order.begin(), order.end(),
                   [&magnitude](std::size_t a, std::size_t b) { return magnitude(a) > magnitude(b); });
  std::vector<std::size_t> kept;
  std::vector<std::array<float, 4>> boxes;
  for (const std::size_t i : order) {
    if (kept.size() >= kMaxEdgeLabels) break;
    const std::optional<std::array<float, 4>> box = label_box(candidates[i], area);
    if (!box) continue;
    const bool clash = std::any_of(boxes.begin(), boxes.end(),
                                   [&box](const std::array<float, 4>& b) { return boxes_near(*box, b); });
    if (clash) continue;
    kept.push_back(i);
    boxes.push_back(*box);
  }
  return kept;
}

// --- binding -------------------------------------------------------------------------

namespace {

namespace ov = view3d::overlay;

bool opens_directly(std::string_view file) noexcept {
  return file.starts_with("/") || file.starts_with("./") || file.starts_with("../");
}

// `file` itself (`~` and `$` expanded) when it exists.
std::optional<std::string> existing(platform::FileSystem& fs, const std::string& file,
                                    const cell::PathVariables& vars) {
  const auto expanded = cell::expand_entry(file, vars);
  return expanded && fs.exists(*expanded) ? expanded : std::nullopt;
}

// extflat's root-file search (PaOpen without the library path): `file`
// itself when it is a path, else the first `<dir>/<file>` of `path` that
// exists.
std::optional<std::string> search(platform::FileSystem& fs, const std::string& file,
                                  const std::vector<std::string>& path, const cell::PathVariables& vars) {
  if (opens_directly(file) || file.starts_with("~") || file.starts_with("$")) return existing(fs, file, vars);
  for (const std::string& entry : path) {
    const auto dir = cell::expand_entry(entry, vars);
    if (!dir) continue;
    std::string candidate = dir->empty() ? file : *dir + "/" + file;
    if (fs.exists(candidate)) return candidate;
  }
  return std::nullopt;
}

std::optional<OverlayFile> find_file(platform::FileSystem& fs, const cell::SearchPaths& paths,
                                     const cell::PathVariables& vars, std::string_view cell, std::string_view suffix) {
  if (cell.empty()) return std::nullopt;
  const std::optional<std::string> path = search(fs, std::string{cell} + std::string{suffix}, paths.path, vars);
  if (!path) return std::nullopt;
  OverlayFile file{*path, 0};
  if (const auto time = fs.modified_time(*path)) {
    // The file clock's rep is long on libstdc++ and __int128 on libc++.
    using Ticks = std::chrono::duration<std::int64_t, std::nano>;
    file.mtime = std::chrono::duration_cast<Ticks>(time->time_since_epoch()).count();
  }
  return file;
}

// The dataset of `load` the source gives: the one asked for while listed,
// else the overlay's default (em.ratio, ir.drop) or first one.
std::optional<ov::FieldQuantity> quantity_for(const OverlayLoad& load) {
  if (!load.fields) return std::nullopt;
  OverlaySources listed;
  listed.fields = load.fields->quantities();
  OverlayControls asked;
  asked.field_quantity = load.quantity;
  return shown_quantity(asked, listed, load.overlay);
}

// What the readers need, copied under the shared lock (the UI thread may
// change the search path between loads).
struct LookupCopy {
  cell::SearchPaths paths;
  cell::PathVariables vars;
};

LookupCopy copy_lookup(const OverlayLoad& load) {
  const db::DatabaseLock::Shared reading(*load.lock);
  return LookupCopy{load.editor->search_paths, load.editor->path_variables};
}

ov::GeometryOptions geometry_options(const OverlayLoad& load) {
  ov::GeometryOptions options;
  options.magic_compat = load.magic_compat;
  return options;
}

ov::OverlayScene capacitance_overlay(const OverlayLoad& load, cell::LookupContext& ctx) {
  ov::CapacitanceOptions options;
  options.magic_compat = load.magic_compat;
  auto data = ov::read_capacitance(ctx, load.cell, options);
  if (!data.ok()) return ov::missing_data_scene(load.overlay, data.error().text);
  const db::DatabaseLock::Shared reading(*load.lock);
  if (load.overlay == OverlayKind::coupling_capacitance) {
    return ov::coupling_scene(*load.mesh, *load.editor, load.window, data.value(), load.threshold_ff,
                              geometry_options(load));
  }
  return ov::capacitance_scene(*load.mesh, *load.editor, load.window, data.value(), geometry_options(load));
}

ov::OverlayScene resistance_overlay(const OverlayLoad& load, cell::LookupContext& ctx) {
  ov::ResistanceOptions options;
  options.magic_compat = load.magic_compat;
  auto network = ov::read_resistance(ctx, load.cell, options);
  if (!network.ok()) return ov::missing_data_scene(load.overlay, network.error().text);
  // The `.ext` nodes place endpoints that are no rnode; optional.
  ov::CapacitanceOptions cap_options;
  cap_options.magic_compat = load.magic_compat;
  const auto nodes = ov::read_capacitance(ctx, load.cell, cap_options);
  const db::DatabaseLock::Shared reading(*load.lock);
  return ov::resistance_scene(*load.mesh, *load.editor, load.window, network.value(),
                              nodes.ok() ? &nodes.value() : nullptr, geometry_options(load));
}

ov::OverlayScene field_overlay(const OverlayLoad& load, diag::DiagnosticSink& sink) {
  const std::optional<ov::FieldQuantity> quantity = quantity_for(load);
  if (!quantity) return ov::missing_data_scene(load.overlay, overlay_unavailable_reason(load.overlay, {}));
  auto set = load.fields->load_reporting(*quantity, sink);
  if (!set.ok()) return ov::missing_data_scene(load.overlay, set.error().text);
  const db::DatabaseLock::Shared reading(*load.lock);
  return ov::field_scene(*load.mesh, *load.editor, load.window, set.value(), geometry_options(load));
}


// The current density of a finished M9 run (15.4). The factory runs on the
// UI thread, so nothing is read there: load() (on the overlay loader's
// thread) reads `<cell>.res.ext` and `<cell>.ext` with copies of the search
// paths and maps the run's edge currents onto the network with CORE's
// SimFieldSource. Nothing in the source changes after construction.
class RunCurrentSource final : public ov::FieldSource {
 public:
  RunCurrentSource(const FieldSourceContext& context, const editor::EditorState& editor)
      : job_(context.run->job),
        time_(context.run->time),
        cell_(context.cell),
        magic_compat_(context.magic_compat),
        paths_(editor.search_paths),
        vars_(editor.path_variables),
        technology_(editor.technology),
        fs_(context.fs) {}

  [[nodiscard]] std::vector<ov::FieldQuantity> quantities() const override {
    return {ov::FieldQuantity::current_density};
  }

  [[nodiscard]] diag::Outcome<ov::FieldSet> load(ov::FieldQuantity quantity) const override {
    diag::CollectingSink sink;  // no sink given: the warnings are dropped, failures are the outcome
    return load_reporting(quantity, sink);
  }

  [[nodiscard]] diag::Outcome<ov::FieldSet> load_reporting(ov::FieldQuantity quantity,
                                                           diag::DiagnosticSink& sink) const override {
    platform::LocalFileSystem local;
    cell::LookupContext ctx{fs_ != nullptr ? *fs_ : local, paths_, vars_, sink};
    ov::ResistanceOptions res_options;
    res_options.magic_compat = magic_compat_;
    auto network = ov::read_resistance(ctx, cell_, res_options);
    if (!network.ok()) return network.error();
    ov::CapacitanceOptions cap_options;
    cap_options.magic_compat = magic_compat_;
    // Optional: places non-rnode ends and seeds each edge's net (Q-MISC-119).
    const auto nodes = ov::read_capacitance(ctx, cell_, cap_options);
    ov::SimFieldOptions options;
    options.run_id = job_.id;
    if (time_ > 0.0) options.time = time_;  // an `op` run has no time point (Q-MISC-117)
    const ov::SimFieldSource source(ov::overlay_feed_currents(sim::OverlayFeed{}, job_), network.value(),
                                    technology_.get(), std::move(options), nodes.ok() ? &nodes.value() : nullptr);
    return source.load(quantity);
  }

 private:
  sim::Job job_;
  double time_;
  std::string cell_;
  bool magic_compat_;
  cell::SearchPaths paths_;
  cell::PathVariables vars_;
  std::shared_ptr<const tech::Technology> technology_;
  platform::FileSystem* fs_;  // the loader's (outlives the source); null: the local one
};

std::mutex& factory_mutex() {
  static std::mutex m;
  return m;
}

FieldSourceFactory& factory_slot() {
  static FieldSourceFactory factory;
  return factory;
}

bool same_file(const std::optional<OverlayFile>& a, const std::optional<OverlayFile>& b) {
  if (a.has_value() != b.has_value()) return false;
  return !a || (a->path == b->path && a->mtime == b->mtime);
}

}  // namespace

OverlayFiles find_overlay_files(platform::FileSystem& fs, const cell::SearchPaths& paths,
                                const cell::PathVariables& vars, std::string_view cell) {
  return OverlayFiles{find_file(fs, paths, vars, cell, ".ext"), find_file(fs, paths, vars, cell, ".res.ext")};
}

OverlaySources overlay_sources(std::string cell, const OverlayFiles& files, const ov::FieldSource* fields) {
  OverlaySources s;
  s.cell = std::move(cell);
  s.ext = files.ext.has_value();
  s.res_ext = files.res_ext.has_value();
  if (fields != nullptr) s.fields = fields->quantities();
  s.simulation = !field_quantities(s.fields, OverlayKind::current_density).empty();
  s.reliability = !field_quantities(s.fields, OverlayKind::ir_drop).empty() ||
                  !field_quantities(s.fields, OverlayKind::electromigration).empty();
  return s;
}

OverlayKey overlay_key(OverlayKind shown, const std::string& cell, const OverlayFiles& files, bool mask_mode,
                       std::uint64_t model_build, bool magic_compat, double threshold_ff) {
  OverlayKey key;
  key.overlay = shown;
  key.cell = cell;
  if (files.ext) {
    key.ext_path = files.ext->path;
    key.ext_mtime = files.ext->mtime;
  }
  if (files.res_ext) {
    key.res_path = files.res_ext->path;
    key.res_mtime = files.res_ext->mtime;
  }
  key.mask_mode = mask_mode;
  key.model_build = model_build;
  key.magic_compat = magic_compat;
  key.threshold_ff = shown == OverlayKind::coupling_capacitance ? threshold_ff : 0.0;
  return key;
}

double field_time_point(const sim::JobRecord& record) noexcept {
  const std::vector<sim::Vector>& vectors = sim::result_vectors(record);
  if (vectors.empty() || vectors.front().real.empty()) return 0.0;
  if (vectors.front().type != "time") return 0.0;  // `op`, `ac`, `dc`: no time point
  const double t = vectors.front().real.back();
  return std::isfinite(t) ? t : 0.0;
}

std::optional<FinishedRun> latest_finished_run(const sim::JobManager& jobs, std::string_view cell) {
  const std::vector<sim::JobId> ids = jobs.ids();  // submission order
  std::vector<const sim::JobRecord*> records;
  records.reserve(ids.size());
  for (const sim::JobId& id : ids) records.push_back(jobs.record(id));
  return latest_finished_run(records, cell);
}

std::optional<FinishedRun> latest_finished_run(std::span<const sim::JobRecord* const> records, std::string_view cell) {
  for (auto it = records.rbegin(); it != records.rend(); ++it) {
    const sim::JobRecord* record = *it;
    if (record == nullptr || record->job.state != sim::JobState::completed) continue;
    // A run of another cell, or of a raw, SPICE, schematic or imported deck
    // (no DUT cell, no net-name map: the feed answers SIM-PROBE-007).
    if (record->job.dut != cell) continue;
    return FinishedRun{record->job, field_time_point(*record)};
  }
  return std::nullopt;
}

FieldRun field_run(const FieldSourceContext& context) {
  if (!context.run) return FieldRun{};
  return FieldRun{context.run->job.id, context.run->time};
}

bool field_binding_changed(const FieldSourceContext& a, const FieldSourceContext& b) {
  return a.cell != b.cell || !(field_run(a) == field_run(b)) || a.magic_compat != b.magic_compat ||
         !same_file(a.files.ext, b.files.ext) || !same_file(a.files.res_ext, b.files.res_ext);
}

std::shared_ptr<const ov::FieldSource> default_field_source(const FieldSourceContext& context) {
  // Without a finished run the field entries stay disabled, the missing run
  // named. With one, Current density is bound to M9's sim::OverlayFeed; a
  // feed failure shows VIEW3D-OVERLAY-005 naming the run. The IR-drop and
  // EM producers (reliability-visualization) bind later through
  // view3d::overlay::DatasetFieldSource.
  if (!context.run || context.editor == nullptr) return nullptr;
  return std::make_shared<const RunCurrentSource>(context, *context.editor);
}

void set_field_source_factory(FieldSourceFactory factory) {
  const std::lock_guard lock(factory_mutex());
  factory_slot() = std::move(factory);
}

FieldSourceFactory field_source_factory() {
  const std::lock_guard lock(factory_mutex());
  if (factory_slot()) return factory_slot();
  return [](const FieldSourceContext& context) { return default_field_source(context); };
}

OverlayKey with_field(OverlayKey key, const FieldRun& run, std::optional<ov::FieldQuantity> quantity,
                      std::uint64_t source) {
  if (!is_field_overlay(key.overlay)) return key;
  key.run_id = run.id;
  key.time = run.time;
  key.quantity = quantity ? std::string{ov::quantity_name(*quantity)} : std::string{};
  key.source = source;
  return key;
}

ov::OverlayScene load_overlay(const OverlayLoad& load, diag::DiagnosticSink& sink) {
  if (load.overlay == OverlayKind::none) return ov::OverlayScene{};
  if (!load.mesh || load.editor == nullptr || load.lock == nullptr || load.fs == nullptr) {
    return ov::missing_data_scene(load.overlay, "no model drawn");
  }
  try {
    if (is_field_overlay(load.overlay)) return field_overlay(load, sink);
    const LookupCopy lookup = copy_lookup(load);
    cell::LookupContext ctx{*load.fs, lookup.paths, lookup.vars, sink};
    return load.overlay == OverlayKind::resistance_network ? resistance_overlay(load, ctx)
                                                            : capacitance_overlay(load, ctx);
  } catch (const std::exception& e) {
    // An allocation failure on a crafted file: the overlay fails, the view keeps drawing.
    return ov::missing_data_scene(load.overlay, std::string{"overlay load failed: "} + e.what());
  }
}

std::vector<double> edge_values(const ov::OverlayScene& scene) {
  std::vector<double> out;
  out.reserve(scene.edges.size());
  for (const ov::OverlayEdge& e : scene.edges) out.push_back(e.value);
  return out;
}

std::array<double, 2> scene_origin(const ov::OverlayScene& scene) {
  double x = std::numeric_limits<double>::infinity();
  double y = x;
  const auto take = [&x, &y](float px, float py) {
    if (std::isfinite(px)) x = std::min(x, static_cast<double>(px));
    if (std::isfinite(py)) y = std::min(y, static_cast<double>(py));
  };
  for (const ov::ColoredPrism& p : scene.prisms) take(std::min(p.x0, p.x1), std::min(p.y0, p.y1));
  for (const ov::OverlayEdge& e : scene.edges) take(std::min(e.x0, e.x1), std::min(e.y0, e.y1));
  return {std::isfinite(x) ? x : 0.0, std::isfinite(y) ? y : 0.0};
}

}  // namespace hefesto::shell
