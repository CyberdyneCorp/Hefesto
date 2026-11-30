// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The 3D tab's overlay controls (view3d_overlay_view.hpp; task 15.1 shell
// part). Owner: SHELL.

#include "view3d_overlay_view.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/file_system.hpp"
#include "screen_paint.hpp"
#include "side_panels.hpp"

namespace hefesto::shell {

namespace {

constexpr float kControlHeight = 28.0F;
constexpr float kStepWidth = 28.0F;
constexpr float kLegendWidth = 232.0F;
constexpr float kLegendHeight = 112.0F;
constexpr float kSourceLineHeight = 18.0F;  // the field legend's run line
constexpr float kLegendPad = 12.0F;
constexpr int kRampSlices = 64;
constexpr auto kRescanPeriod = std::chrono::seconds(1);

Rgba rgb_of(const std::array<float, 3>& c) {
  return Rgba{c[0], c[1], c[2], 1.0F};
}

Rgba alpha_of(Rgba c, float a) {
  c.a *= a;
  return c;
}

platform::FileSystem& local_files() {
  static platform::LocalFileSystem files;
  return files;
}

// The field overlay's report line: its dataset and legend (scripted captures).
void report_field(std::optional<view3d::overlay::FieldQuantity> quantity, const LegendView& legend) {
  const std::string name = quantity ? std::string{view3d::overlay::quantity_name(*quantity)} : "none";
  std::printf("hefesto: view3d overlay dataset %s; legend %s, %s; source %s\n", name.c_str(), legend.unit.c_str(),
              legend.range_text.c_str(), legend.source.c_str());
}

// Whether a stepper's button in direction `dir` acts.
bool can_step(const OverlayStepperView& v, int dir) noexcept {
  return dir < 0 ? v.down_enabled : v.up_enabled;
}

}  // namespace

View3dOverlayView::View3dOverlayView(ScreenContext& ctx) : ctx_(ctx) {
  std::weak_ptr<int> alive = alive_;
  loader_ = std::make_unique<LatestJob<Result>>([alive, this] {
    ui::post_task([alive, this] {
      if (alive.lock()) changed();
    });
  });
  legend_ = make_painted(ctx_, [this](ui::Painter& p, float w, float h, const ThemeTokens&) { paint_legend(p, w, h); });
  legend_->set_size(kLegendWidth, kLegendHeight);
  legend_->set_role(ui::Role::image);
  legend_->set_hit_testable(false);
  legend_->set_accessible_name("Overlay legend");
  legend_->set_visible(false);
}

View3dOverlayView::~View3dOverlayView() {
  alive_.reset();
  loader_.reset();  // joins: no load runs after this
}

// --- widgets -------------------------------------------------------------------------

void View3dOverlayView::build_section(ui::Box& box) {
  auto heading = make_painted(ctx_, [](ui::Painter& p, float, float h, const ThemeTokens& t) {
    paint::section_label(p, 0.0F, h - 16.0F, "Overlay", t);
  });
  heading->set_size(-1.0F, 24.0F);
  heading->set_role(ui::Role::heading);
  heading->set_accessible_name("Overlay");
  box.add(*heading);
  painted_.push_back(std::move(heading));

  dropdown_ = make_interactive(ctx_, [this](ui::Painter& p, float w, float h, const ThemeTokens&, bool hov, bool foc) {
    paint_dropdown(p, w, h, hov, foc);
  });
  dropdown_->set_size(-1.0F, kControlHeight);
  dropdown_->set_role(ui::Role::button);
  dropdown_->set_accessible_name(overlay_button_name(controls_.overlay));
  dropdown_->set_tooltip("Parasitic and field overlays: values read from .ext, .res.ext and M9 results, "
                         "never recomputed");
  dropdown_->on_click([this](float, float) { open_menu(); });
  box.add(*dropdown_);
  add_stepper(box, Stepper::opacity);
  add_stepper(box, Stepper::threshold);
  add_stepper(box, Stepper::dataset);
}

OverlayStepperView View3dOverlayView::stepper_view(Stepper which) const {
  switch (which) {
    case Stepper::threshold:
      return threshold_stepper(controls_, shown_);
    case Stepper::dataset:
      return dataset_stepper(controls_, sources_, shown_);
    case Stepper::opacity:
      break;
  }
  return opacity_stepper(controls_, shown_);
}

std::string View3dOverlayView::stepper_name(Stepper which) {
  switch (which) {
    case Stepper::threshold:
      return "Coupling threshold";
    case Stepper::dataset:
      return "Overlay dataset";
    case Stepper::opacity:
      break;
  }
  return "Overlay opacity";
}

void View3dOverlayView::step(Stepper which, int dir) {
  switch (which) {
    case Stepper::threshold:
      controls_.threshold_ff = step_threshold(controls_.threshold_ff, dir);
      break;
    case Stepper::dataset:
      controls_.field_quantity = step_quantity(controls_, sources_, shown_, dir);
      break;
    case Stepper::opacity:
      controls_.opacity_percent = step_opacity(controls_.opacity_percent, dir);
      break;
  }
}

void View3dOverlayView::add_stepper(ui::Box& box, Stepper which) {
  ui::Box& row = boxes_.emplace_back(ui::Box::horizontal());
  row.set_spacing(4.0F);
  ui::set_container_role(row, ui::Role::group);
  auto value = make_painted(ctx_, [this, which](ui::Painter& p, float w, float h, const ThemeTokens& t) {
    const OverlayStepperView v = stepper_view(which);
    const Rgba color = v.up_enabled || v.down_enabled ? t.text_primary : t.text_tertiary;
    p.text_centered_y(TextRole::small, 0.0F, h / 2.0F, v.label, color);
    const float tw = p.text_width(TextRole::mono_small, v.value);
    p.text_centered_y(TextRole::mono_small, w - tw - 4.0F, h / 2.0F, v.value, color);
  });
  value->set_size(-1.0F, kControlHeight);
  value->set_role(ui::Role::text);
  const OverlayStepperView initial = stepper_view(which);
  row.set_accessible_name(initial.accessible_name);
  value->set_accessible_name(initial.accessible_name);
  row.add(*value, 1.0F);
  for (const int dir : {-1, 1}) {
    std::unique_ptr<ui::Painted> button = make_step_button(which, dir);
    button->set_tooltip(initial.tooltip);
    button->on_click([this, which, dir, value_widget = value.get(), &row](float, float) {
      if (!can_step(stepper_view(which), dir)) return;
      step(which, dir);
      const OverlayStepperView v = stepper_view(which);
      value_widget->set_accessible_name(v.accessible_name);
      row.set_accessible_name(v.accessible_name);
      ui::announce(v.accessible_name, false);
      changed();
    });
    row.add(*button);
    painted_.push_back(std::move(button));
  }
  box.add(row);
  painted_.push_back(std::move(value));
}

std::unique_ptr<ui::Painted> View3dOverlayView::make_step_button(Stepper which, int dir) {
  auto button = make_interactive(ctx_, [this, which, dir](ui::Painter& p, float w, float h, const ThemeTokens& t,
                                                          bool hov, bool foc) {
    paint::button(p, w, h, dir < 0 ? "−" : "+", "", paint::ButtonStyle::secondary,
                  paint::WidgetState{hov, foc, can_step(stepper_view(which), dir), false}, t);
  });
  button->set_size(kStepWidth, kControlHeight);
  button->set_role(ui::Role::button);
  button->set_accessible_name(stepper_name(which) + (dir < 0 ? " down" : " up"));
  return button;
}

void View3dOverlayView::open_menu() {
  const std::vector<OverlayEntryView> entries = overlay_entries(sources_, controls_.overlay);
  std::vector<ui::MenuItem> items;
  items.reserve(entries.size());
  for (const OverlayEntryView& e : entries) items.push_back({e.label, e.selected, e.enabled});
  menu_.set_items("Overlay", items, [this, entries](std::size_t index) {
    if (index < entries.size() && entries[index].enabled) choose(entries[index].overlay);
  });
  if (dropdown_ != nullptr) (void)menu_.open_below(*dropdown_);
}

void View3dOverlayView::choose(OverlayKind overlay) {
  if (overlay != controls_.overlay) controls_.field_quantity.reset();
  controls_.overlay = overlay;
  if (dropdown_ != nullptr) dropdown_->set_accessible_name(overlay_button_name(overlay));
  ui::announce(overlay_button_name(overlay), false);
  changed();
}

void View3dOverlayView::changed() {
  if (dropdown_ != nullptr) dropdown_->invalidate();
  for (const auto& w : painted_) w->invalidate();
  legend_->invalidate();
  if (changed_) changed_();
}

// --- loading -------------------------------------------------------------------------

void View3dOverlayView::bind_fields(const view3d::WindowState& window, bool magic_compat) {
  const editor::EditorState& editor = ctx_.editor();
  FieldSourceContext context;
  context.cell = window.cell;
  context.run = latest_finished_run(editor.sim.jobs, window.cell);
  context.magic_compat = magic_compat;
  context.files = files_;
  if (bound_ && !field_binding_changed(*bound_, context)) return;
  context.editor = &editor;
  context.fs = &local_files();
  fields_ = field_source_factory()(context);
  context.editor = nullptr;  // valid during the call only
  bound_ = std::move(context);
  ++binding_;
}

void View3dOverlayView::scan_sources(const view3d::WindowState& window, bool magic_compat) {
  const auto now = std::chrono::steady_clock::now();
  const bool cell_changed = window.cell != cell_;
  if (!sources_due_ && !cell_changed && now - scanned_ < kRescanPeriod) return;
  sources_due_ = false;
  scanned_ = now;
  cell_ = window.cell;
  const editor::EditorState& editor = ctx_.editor();
  files_ = find_overlay_files(local_files(), editor.search_paths, editor.path_variables, window.cell);
  bind_fields(window, magic_compat);
  OverlaySources next = overlay_sources(window.cell, files_, fields_.get());
  if (!(next == sources_)) {
    sources_ = std::move(next);
    changed();
  }
}

void View3dOverlayView::update(const view3d::WindowState* window, const view3d::MeshHandle& model,
                               bool magic_compat) {
  if (window == nullptr) return;
  scan_sources(*window, magic_compat);
  const OverlayKind shown = effective_overlay(controls_.overlay, sources_);
  if (shown != shown_) {
    shown_ = shown;
    changed();
  }
  take_result();
  if (shown == OverlayKind::none || !model) {
    requested_.reset();
    return;
  }
  layer_heights_ = model->layer_heights;
  const std::optional<view3d::overlay::FieldQuantity> quantity = shown_quantity(controls_, sources_, shown);
  const FieldRun run = bound_ ? field_run(*bound_) : FieldRun{};
  const OverlayKey key = with_field(overlay_key(shown, window->cell, files_, window->mode == view3d::Mode::mask_layer,
                                                model->build_id, magic_compat, controls_.threshold_ff),
                                    run, quantity, binding_);
  if (requested_ && *requested_ == key) return;
  requested_ = key;
  OverlayLoad load;
  load.overlay = shown;
  load.cell = window->cell;
  load.threshold_ff = controls_.threshold_ff;
  load.magic_compat = magic_compat;
  load.mesh = model;
  load.window = *window;
  load.editor = &ctx_.editor();
  load.lock = &ctx_.editor().database_lock;
  load.fs = &local_files();
  if (is_field_overlay(shown)) {
    load.fields = fields_;
    load.quantity = quantity;
  }
  loader_->submit(++generation_, [load = std::move(load), key] {
    diag::CollectingSink sink;
    Result r;
    r.scene = std::make_shared<const view3d::overlay::OverlayScene>(load_overlay(load, sink));
    r.diagnostics = sink.take();
    r.key = key;
    return r;
  });
}

void View3dOverlayView::take_result() {
  std::optional<Result> r = loader_->take();
  if (!r) return;
  for (const diag::Diagnostic& d : r->diagnostics) ctx_.core.dispatcher().report(d);
  legend_view_ = overlay_legend_view(*r->scene);
  legend_->set_size(kLegendWidth, kLegendHeight + (legend_view_.source.empty() ? 0.0F : kSourceLineHeight));
  frame_.set_scene(r->scene, r->key.overlay);
  legend_->set_accessible_name(legend_view_.accessible_name);
  changed();
}

void View3dOverlayView::apply(render::DrawParams& params) {
  legend_->set_visible(frame_.apply(params, shown_, controls_));
}

void View3dOverlayView::reset() {
  loader_->cancel();
  controls_ = OverlayControls{};
  shown_ = OverlayKind::none;
  requested_.reset();
  frame_.clear();
  cell_.clear();
  sources_ = OverlaySources{};
  sources_due_ = true;
  fields_.reset();
  bound_.reset();
  legend_->set_visible(false);
  if (dropdown_ != nullptr) dropdown_->set_accessible_name(overlay_button_name(OverlayKind::none));
}

// --- painting ------------------------------------------------------------------------

void View3dOverlayView::paint_dropdown(ui::Painter& p, float w, float h, bool hovered, bool focused) {
  const ThemeTokens& t = ctx_.tokens();
  const std::string label = overlay_button_label(controls_.overlay);
  paint::button(p, w, h, "", "", paint::ButtonStyle::secondary, paint::WidgetState{hovered, focused, true, false}, t);
  p.push_clip(0.0F, 0.0F, std::max(0.0F, w - 22.0F), h);
  p.text_centered_y(TextRole::small, 10.0F, h / 2.0F, label, t.text_primary);
  p.pop_clip();
  // The chevron.
  const float cx = w - 14.0F;
  const float cy = h / 2.0F;
  p.line(cx - 4.0F, cy - 2.0F, cx, cy + 2.0F, 1.4F, t.text_secondary);
  p.line(cx, cy + 2.0F, cx + 4.0F, cy - 2.0F, 1.4F, t.text_secondary);
}

void View3dOverlayView::paint_legend(ui::Painter& p, float w, float h) {
  const ThemeTokens& t = ctx_.tokens();
  const LegendView& v = legend_view_;
  p.fill(0.0F, 0.0F, w, h, 8.0F, alpha_of(t.surface0, 0.92F));
  p.stroke(0.0F, 0.0F, w, h, 8.0F, 1.0F, t.border);
  const float x0 = kLegendPad;
  const float x1 = w - kLegendPad;
  p.text(TextRole::body_strong, x0, 8.0F, v.title, t.text_primary);
  const float uw = p.text_width(TextRole::mono_small, v.unit);
  p.text(TextRole::mono_small, x1 - uw, 10.0F, v.unit, t.text_secondary);
  // The ramp, as slices of the stops.
  const float ry = 32.0F;
  const float rh = 10.0F;
  const float slice = (x1 - x0) / static_cast<float>(kRampSlices);
  for (int i = 0; i < kRampSlices; ++i) {
    const float u = (static_cast<float>(i) + 0.5F) / static_cast<float>(kRampSlices);
    p.fill(x0 + slice * static_cast<float>(i), ry, slice + 0.5F, rh, 0.0F, rgb_of(ramp_color(v.stops, u)));
  }
  // Ticks under the ramp: the first left-aligned, the last right-aligned;
  // a middle label only where it does not run into its neighbours.
  std::vector<TickLabelBox> boxes;
  boxes.reserve(v.ticks.size());
  for (const LegendTickView& tick : v.ticks) {
    const float x = x0 + tick.t * (x1 - x0);
    p.line(x, ry + rh, x, ry + rh + 3.0F, 1.0F, t.text_tertiary);
    const float tw = p.text_width(TextRole::mono_small, tick.label);
    boxes.push_back(TickLabelBox{std::clamp(x - tw / 2.0F, x0, std::max(x0, x1 - tw)), tw});
  }
  const std::vector<bool> shown = visible_tick_labels(boxes);
  for (std::size_t i = 0; i < boxes.size(); ++i) {
    if (shown[i]) p.text(TextRole::mono_small, boxes[i].left, ry + rh + 4.0F, v.ticks[i].label, t.text_tertiary);
  }
  p.text(TextRole::mono_small, x0, 66.0F, v.range_text, t.text_primary);
  float y = 86.0F;
  if (!v.source.empty()) {
    p.push_clip(x0, y - 2.0F, x1 - x0, kSourceLineHeight);
    p.text(TextRole::meta, x0, y, v.source, t.text_secondary);
    p.pop_clip();
    y += kSourceLineHeight;
  }
  if (!v.notice.empty()) {
    p.push_clip(x0, y - 2.0F, x1 - x0, h - y - 2.0F);
    p.text(TextRole::meta, x0, y, v.notice, t.warning_text);
    p.pop_clip();
  }
}

void View3dOverlayView::paint_labels(ui::Painter& p, const view3d::ViewState& view, const render::DrawParams& params,
                                     std::pair<int, int> pixels, float scale, const LabelArea& area) {
  const view3d::overlay::OverlayScene* drawn = frame_.scene();
  const std::vector<std::size_t>& shown_edges = frame_.shown_edges();
  if (!edge_labels_drawn(shown_, frame_.current(shown_), controls_) || shown_edges.empty()) return;
  const ThemeTokens& t = ctx_.tokens();
  const view3d::overlay::OverlayScene& scene = *drawn;
  const std::array<double, 2> origin = frame_.origin();
  // Only the edges of largest |value| are measured and projected (E7).
  std::vector<double> values;
  values.reserve(shown_edges.size());
  for (const std::size_t i : shown_edges) values.push_back(scene.edges[i].value);
  const std::vector<std::size_t> picked = label_candidates(values);
  std::vector<EdgeLabelCandidate> candidates;
  candidates.reserve(picked.size());
  const float th = p.line_height(TextRole::mono_small) + 4.0F;
  for (const std::size_t k : picked) {
    const view3d::overlay::OverlayEdge& e = scene.edges[shown_edges[k]];
    EdgeLabelCandidate c;
    c.width = p.text_width(TextRole::mono_small, e.label) + 8.0F;
    c.height = th;
    c.value = e.value;
    const auto a = render::project_to_window(view, params, pixels.first, pixels.second,
                                             0.5 * (static_cast<double>(e.x0 + e.x1)) - origin[0],
                                             0.5 * (static_cast<double>(e.y0 + e.y1)) - origin[1],
                                             0.5 * static_cast<double>(e.z0 + e.z1));
    if (a) c.anchor = std::array<float, 2>{static_cast<float>(a->x) * scale, static_cast<float>(a->y) * scale};
    candidates.push_back(std::move(c));
  }
  for (const std::size_t k : place_edge_labels(candidates, area)) {
    const EdgeLabelCandidate& c = candidates[k];
    const std::string& label = scene.edges[shown_edges[picked[k]]].label;
    const float x = (*c.anchor)[0] - c.width / 2.0F;
    const float y = (*c.anchor)[1] - c.height / 2.0F;
    p.fill(x, y, c.width, c.height, 4.0F, alpha_of(t.surface0, 0.85F));
    p.text_centered_y(TextRole::mono_small, x + 4.0F, y + c.height / 2.0F, label, t.text_primary);
  }
}

// --- scripted captures ---------------------------------------------------------------

void View3dOverlayView::report() const {
  const ui::Rect r = dropdown_ != nullptr ? dropdown_->rect() : ui::Rect{};
  std::printf("hefesto: view3d overlay button at %.0f %.0f %.0f %.0f\n", static_cast<double>(r.x),
              static_cast<double>(r.y), static_cast<double>(r.width), static_cast<double>(r.height));
  for (const OverlayEntryView& e : overlay_entries(sources_, controls_.overlay)) {
    std::printf("hefesto: view3d overlay entry %s%s\n", e.accessible_name.c_str(), e.enabled ? "" : " (disabled)");
  }
  const view3d::overlay::OverlayScene* scene = frame_.current(shown_) ? frame_.scene() : nullptr;
  const std::size_t prisms = scene != nullptr ? scene->prisms.size() : 0;
  const std::size_t edges = scene != nullptr ? scene->edges.size() : 0;
  std::printf("hefesto: view3d overlay shown %s, %zu prisms, %zu edges; %s\n",
              std::string{view3d::overlay::overlay_label(shown_)}.c_str(), prisms, edges,
              legend_view_.accessible_name.c_str());
  if (is_field_overlay(shown_)) report_field(shown_quantity(controls_, sources_, shown_), legend_view_);
  if (scene != nullptr && prisms > 0) {
    std::printf("hefesto: view3d overlay prisms %s the drawn layers' heights\n",
                prisms_within_layers(scene->prisms, layer_heights_) ? "within" : "outside");
  }
  std::fflush(stdout);
}

}  // namespace hefesto::shell
