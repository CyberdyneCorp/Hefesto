// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The 3D tab's overlay controls as view models (view3d_overlay.hpp; task
// 15.1 shell part). Owner: SHELL.

#include "hefesto/shell/view3d_overlay.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numeric>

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
std::string short_reason(View3dOverlay overlay) {
  switch (overlay) {
    case View3dOverlay::capacitance:
    case View3dOverlay::coupling:
      return "no .ext";
    case View3dOverlay::resistance:
      return "no .res.ext";
    case View3dOverlay::current_density:
      return "needs simulation (M9)";
    case View3dOverlay::ir_drop:
    case View3dOverlay::electromigration:
      return "needs reliability run (M9)";
    case View3dOverlay::none:
      break;
  }
  return {};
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

std::string overlay_entry_label(View3dOverlay overlay) {
  switch (overlay) {
    case View3dOverlay::none:
      return "None";
    case View3dOverlay::capacitance:
      return "Capacitance heat map";
    case View3dOverlay::coupling:
      return "Coupling capacitance";
    case View3dOverlay::resistance:
      return "Resistance network";
    case View3dOverlay::current_density:
      return "Current density";
    case View3dOverlay::ir_drop:
      return "IR drop";
    case View3dOverlay::electromigration:
      return "Electromigration";
  }
  return {};
}

std::string overlay_unavailable_reason(View3dOverlay overlay, const OverlaySources& sources) {
  switch (overlay) {
    case View3dOverlay::capacitance:
    case View3dOverlay::coupling:
      return sources.ext ? std::string{} : ext_reason(sources);
    case View3dOverlay::resistance:
      return sources.res_ext ? std::string{} : res_reason(sources);
    case View3dOverlay::current_density:
      return sources.simulation ? std::string{} : std::string{kSimulationReason};
    case View3dOverlay::ir_drop:
    case View3dOverlay::electromigration:
      return sources.reliability ? std::string{} : std::string{kReliabilityReason};
    case View3dOverlay::none:
      break;
  }
  return {};
}

std::vector<OverlayEntryView> overlay_entries(const OverlaySources& sources, View3dOverlay selected) {
  std::vector<OverlayEntryView> out;
  out.reserve(kView3dOverlays.size());
  for (const View3dOverlay overlay : kView3dOverlays) {
    OverlayEntryView e;
    e.overlay = overlay;
    e.reason = overlay_unavailable_reason(overlay, sources);
    e.enabled = e.reason.empty();
    e.selected = overlay == selected && e.enabled;
    const std::string label = overlay_entry_label(overlay);
    e.label = e.enabled ? label : label + " (" + short_reason(overlay) + ")";
    e.accessible_name = label;
    if (e.selected) e.accessible_name += ", selected";
    if (!e.enabled) e.accessible_name += ", unavailable: " + e.reason;
    out.push_back(std::move(e));
  }
  return out;
}

View3dOverlay effective_overlay(View3dOverlay requested, const OverlaySources& sources) {
  return overlay_unavailable_reason(requested, sources).empty() ? requested : View3dOverlay::none;
}

std::string overlay_button_label(View3dOverlay selected) {
  return "Overlay: " + overlay_entry_label(selected);
}

std::string overlay_button_name(View3dOverlay selected) {
  return "Overlay menu, " + overlay_entry_label(selected);
}

bool overlay_uses_prisms(View3dOverlay overlay) noexcept {
  return overlay == View3dOverlay::capacitance || overlay == View3dOverlay::current_density ||
         overlay == View3dOverlay::ir_drop || overlay == View3dOverlay::electromigration;
}

bool overlay_uses_edges(View3dOverlay overlay) noexcept {
  return overlay == View3dOverlay::coupling || overlay == View3dOverlay::resistance;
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
  return "≥ " + format_value(value_ff, "fF");
}

std::string threshold_name(double value_ff) {
  if (!(value_ff > 0.0)) return "Coupling threshold, all markers shown";
  char buf[48];
  std::snprintf(buf, sizeof buf, "%.3g", value_ff);
  return std::string{"Coupling threshold, "} + buf + " femtofarads";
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

OverlayStepperView opacity_stepper(const OverlayControls& controls, View3dOverlay shown) {
  OverlayStepperView v;
  v.label = "Opacity";
  v.value = opacity_text(controls.opacity_percent);
  v.accessible_name = opacity_name(controls.opacity_percent);
  const bool on = shown != View3dOverlay::none;
  v.down_enabled = on && controls.opacity_percent > 0;
  v.up_enabled = on && controls.opacity_percent < 100;
  v.tooltip = on ? "Overlay opacity, 0 to 100 %" : "Choose an overlay first";
  return v;
}

OverlayStepperView threshold_stepper(const OverlayControls& controls, View3dOverlay shown) {
  OverlayStepperView v;
  v.label = "Coupling threshold";
  v.value = threshold_text(controls.threshold_ff);
  v.accessible_name = threshold_name(controls.threshold_ff);
  const bool on = shown == View3dOverlay::coupling;
  v.down_enabled = on && controls.threshold_ff > 0.0;
  v.up_enabled = on && controls.threshold_ff < kCouplingThresholdsFf.back();
  v.tooltip = "Coupling capacitance overlay only: markers below the threshold are not drawn";
  return v;
}

OverlayDrawState overlay_draw_state(const OverlayControls& controls, View3dOverlay shown,
                                    std::span<const double> edge_values) {
  OverlayDrawState s;
  if (shown == View3dOverlay::none) return s;
  s.alpha = opacity_alpha(controls.opacity_percent);
  s.dim_base = overlay_uses_prisms(shown);
  if (!overlay_uses_edges(shown)) return s;
  const bool filter = shown == View3dOverlay::coupling;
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

std::string format_value(double value, std::string_view unit) {
  char buf[48];
  if (!std::isfinite(value)) {
    std::snprintf(buf, sizeof buf, "%s", value != value ? "nan" : (value > 0 ? "inf" : "-inf"));
  } else {
    std::snprintf(buf, sizeof buf, "%.3g", value);
  }
  std::string out = buf;
  if (!unit.empty()) out += " " + std::string{unit};
  return out;
}

LegendView legend_view(const LegendData& data) {
  LegendView v;
  v.visible = true;
  v.title = data.title;
  v.unit = data.unit;
  v.notice = data.notice;
  const double lo = std::min(data.min, data.max);
  const double hi = std::max(data.min, data.max);
  const double span = hi - lo;
  v.range_text = format_value(lo, {}) + " – " + format_value(hi, data.unit);
  for (const LegendStopView& s : data.stops) {
    v.stops.push_back(LegendStopView{std::clamp(std::isfinite(s.t) ? s.t : 0.0F, 0.0F, 1.0F), s.rgb});
  }
  std::stable_sort(v.stops.begin(), v.stops.end(),
                   [](const LegendStopView& a, const LegendStopView& b) { return a.t < b.t; });
  for (const auto& [value, label] : data.ticks) {
    if (!std::isfinite(value) || value < lo || value > hi) continue;
    const double t = span > 0.0 ? (value - lo) / span : 0.0;
    v.ticks.push_back(LegendTickView{static_cast<float>(t), label});
  }
  v.accessible_name = "Legend: " + data.title + " in " + data.unit + ", from " + format_value(lo, {}) + " to " +
                      format_value(hi, data.unit);
  if (!v.notice.empty()) v.accessible_name += "; " + v.notice;
  return v;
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

}  // namespace hefesto::shell
