// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The view models of the 3D tab's overlay controls (hefesto-3d-visualization
// "Parasitic and field overlays"; openspec/changes/m10-3d-view design D12,
// D16, task 15.1 shell part; board docs/design/mockups/View3D.dc.html):
// Raven-free and GPU-free, so every control is tested headless.
//
// - The overlay dropdown: None, Capacitance heat map, Coupling capacitance,
//   Resistance network, Current density, IR drop, Electromigration. An entry
//   whose data is missing is disabled with its reason (no `.ext` or no
//   `.res.ext` for the rendered cell; the field datasets need an M9 run).
// - The legend panel: title, unit, colour ramp, min / max, ticks and the
//   notice line (truncation or missing data), from the dataset's legend.
// - The coupling threshold in fF (markers below it are not drawn) and the
//   overlay opacity, 0-100 %.
// - Edge value labels of the resistance network: placed in 2D, only those
//   that fit the view and do not overlap (place_edge_labels).
// - When the overlay is loaded again (OverlayKey: the rendered cell, the
//   data files' mtimes, the window mode, the drawn model's units, the
//   compat flag) and the loader that runs it off the UI thread (LatestJob).
//
// Overlays are native: the same behaviour with magic-compat ON and OFF.
//
// Owner: SHELL (design D3).

#pragma once

#include <array>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "hefesto/cell/search_path.hpp"
#include "hefesto/db/lock.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/view3d/client/session.hpp"
#include "hefesto/view3d/overlay/dataset.hpp"
#include "hefesto/view3d/overlay/field.hpp"
#include "hefesto/view3d/overlay/legend.hpp"
#include "hefesto/view3d/overlay/scene.hpp"
#include "hefesto/view3d/stack/layer_stack.hpp"

namespace hefesto::shell {

// --- the dropdown ----------------------------------------------------------------

/// The dropdown's entries are view3d::overlay::kOverlayKinds, labelled by
/// view3d::overlay::overlay_label ("None", "Capacitance heat map",
/// "Coupling capacitance", "Resistance network", "Current density", "IR
/// drop", "Electromigration").
using view3d::overlay::OverlayKind;

/// What data exists for the rendered cell (found by the tab before it
/// offers the entries; nothing is read here).
struct OverlaySources {
  std::string cell;          // the rendered cell's name
  bool ext = false;          // its `.ext` file was found
  bool res_ext = false;      // its `.res.ext` file was found
  bool simulation = false;   // an imported M9 simulation result is bound
  bool reliability = false;  // a reliability (IR / EM) run is bound
};

/// Why `overlay` cannot be shown with `sources` (scenario "Overlay without
/// extraction data"); empty when it can. None is always available.
[[nodiscard]] std::string overlay_unavailable_reason(OverlayKind overlay, const OverlaySources& sources);

/// One dropdown entry as shown and as a screen reader reads it.
struct OverlayEntryView {
  OverlayKind overlay = OverlayKind::none;
  std::string label;            // menu text; a disabled entry carries its short reason
  std::string accessible_name;  // label, ", selected" when chosen, the full reason when disabled
  bool enabled = true;
  bool selected = false;
  std::string reason;  // overlay_unavailable_reason

  friend bool operator==(const OverlayEntryView&, const OverlayEntryView&) = default;
};
[[nodiscard]] std::vector<OverlayEntryView> overlay_entries(const OverlaySources& sources, OverlayKind selected);

/// The overlay to show: `requested` while its data exists, else None (the
/// rendered cell changed to one without data, or its file was removed).
[[nodiscard]] OverlayKind effective_overlay(OverlayKind requested, const OverlaySources& sources);

/// The dropdown button: "Overlay: None"; its screen-reader name adds
/// "overlay menu".
[[nodiscard]] std::string overlay_button_label(OverlayKind selected);
[[nodiscard]] std::string overlay_button_name(OverlayKind selected);

/// The entries whose geometry is net prisms coloured by value (the heat
/// map pass) and those drawn as edges (markers or network edges).
[[nodiscard]] bool overlay_uses_prisms(OverlayKind overlay) noexcept;
[[nodiscard]] bool overlay_uses_edges(OverlayKind overlay) noexcept;

// --- threshold and opacity --------------------------------------------------------

/// The coupling threshold's steps in fF (scenario "Coupling markers
/// filtered by threshold"): a marker whose coupling is below the threshold
/// is not drawn. 0 (the default) draws every marker.
inline constexpr std::array<double, 14> kCouplingThresholdsFf{0.0, 0.01, 0.02, 0.05, 0.1, 0.2, 0.5,
                                                              1.0, 2.0,  5.0,  10.0, 20.0, 50.0, 100.0};
/// The next step up (`step` > 0) or down from `value` (clamped to the ladder).
[[nodiscard]] double step_threshold(double value_ff, int step) noexcept;
/// "≥ 0.05 fF"; "All" at 0.
[[nodiscard]] std::string threshold_text(double value_ff);
/// "Coupling threshold, 0.05 femtofarads" (screen readers).
[[nodiscard]] std::string threshold_name(double value_ff);
/// Whether a coupling of `value_ff` passes the threshold.
[[nodiscard]] bool passes_threshold(double value_ff, double threshold_ff) noexcept;

/// The overlay opacity, 0-100 % in steps of 10 (reliability-visualization:
/// adjustable from 0 to 100 %); 80 % by default.
inline constexpr int kOverlayOpacityDefault = 80;
inline constexpr int kOverlayOpacityStep = 10;
[[nodiscard]] int step_opacity(int percent, int step) noexcept;
/// "80 %" and "Overlay opacity, 80 percent".
[[nodiscard]] std::string opacity_text(int percent);
[[nodiscard]] std::string opacity_name(int percent);
/// The renderer's alpha for `percent` (0..1).
[[nodiscard]] float opacity_alpha(int percent) noexcept;

/// The overlay controls' state (Hefesto state, outside Magic's; kept while
/// the window is open, reset when it closes).
struct OverlayControls {
  OverlayKind overlay = OverlayKind::none;
  double threshold_ff = 0.0;
  int opacity_percent = kOverlayOpacityDefault;
};

/// A stepper (Opacity, Coupling threshold) as painted and read: its value
/// text, its group's screen-reader name, whether its buttons act and why not.
struct OverlayStepperView {
  std::string label;            // "Opacity", "Coupling threshold"
  std::string value;            // "80 %", "≥ 0.1 fF"
  std::string accessible_name;  // opacity_name / threshold_name
  bool down_enabled = false;
  bool up_enabled = false;
  std::string tooltip;

  friend bool operator==(const OverlayStepperView&, const OverlayStepperView&) = default;
};
/// Opacity acts while an overlay is shown (`shown`, effective_overlay).
[[nodiscard]] OverlayStepperView opacity_stepper(const OverlayControls& controls, OverlayKind shown);
/// The threshold acts only while Coupling capacitance is shown.
[[nodiscard]] OverlayStepperView threshold_stepper(const OverlayControls& controls, OverlayKind shown);

/// What the frame draws of a loaded overlay: the heat-map alpha (opacity),
/// whether the layers under it are dimmed, and which edges pass the
/// coupling threshold (every edge for the resistance network).
struct OverlayDrawState {
  float alpha = 0.0F;
  bool dim_base = false;
  std::vector<std::size_t> edges;  // indices into the scene's edges
};
/// `edge_values` are the scene's edge values in its unit (fF for coupling).
[[nodiscard]] OverlayDrawState overlay_draw_state(const OverlayControls& controls, OverlayKind shown,
                                                  std::span<const double> edge_values);

// --- legend ----------------------------------------------------------------------

/// One colour stop of the ramp: position 0 (min) .. 1 (max).
struct LegendStopView {
  float t = 0.0F;
  std::array<float, 3> rgb{0.0F, 0.0F, 0.0F};

  friend bool operator==(const LegendStopView&, const LegendStopView&) = default;
};
/// One tick: position 0..1 along the ramp and its text.
struct LegendTickView {
  float t = 0.0F;
  std::string label;

  friend bool operator==(const LegendTickView&, const LegendTickView&) = default;
};
/// The legend panel as painted and read.
struct LegendView {
  bool visible = false;
  std::string title;       // "Node capacitance"
  std::string unit;        // "fF"
  std::string range_text;  // "0.12 – 3.40 fF"
  std::vector<LegendStopView> stops;
  std::vector<LegendTickView> ticks;
  std::string notice;           // truncation or missing data; empty otherwise
  std::string accessible_name;  // "Legend: Node capacitance in fF, from 0.12 to 3.40; …"
};

/// The legend panel of the dataset's legend (view3d::overlay::make_legend):
/// its stops at the legend's positions (Legend::positions: em.ratio's hard
/// band steps), else spread evenly from 0 to 1, its ticks placed by value in
/// [min, max] (ticks outside the range dropped; a single value puts them at
/// 0), the range text with the unit in the legend's number format
/// (view3d::overlay::format_with_unit; empty, and no range in the
/// accessible name, when the legend has no ticks: no data or a range that
/// is not finite), and `extra_notice` (the scene's notice, when the
/// legend's own does not say it) after the legend's notice.
[[nodiscard]] LegendView legend_view(const view3d::overlay::Legend& legend, const std::string& extra_notice = {});
/// The ramp's colour at `t` (0..1), linear between the sorted stops of a
/// legend_view (the painted ramp is drawn as slices of it); black without stops.
[[nodiscard]] std::array<float, 3> ramp_color(std::span<const LegendStopView> stops, float t) noexcept;
/// A tick label's box under the ramp, in pixels: its left edge and width.
struct TickLabelBox {
  float left = 0.0F;
  float width = 0.0F;
};
/// The gap kept between two drawn tick labels.
inline constexpr float kTickLabelGap = 6.0F;
/// Which tick labels to draw (one flag per box, boxes in ramp order): the
/// first and the last always; a middle one only when it keeps kTickLabelGap
/// from the label drawn before it and from the last label.
[[nodiscard]] std::vector<bool> visible_tick_labels(std::span<const TickLabelBox> boxes);

// --- edge labels ------------------------------------------------------------------

/// A resistance-network edge's label candidate, in view pixels: the
/// projected midpoint of the edge (nullopt when it is behind the camera),
/// the label's box size, and its value (larger values win).
struct EdgeLabelCandidate {
  std::optional<std::array<float, 2>> anchor;
  float width = 0.0F;
  float height = 0.0F;
  double value = 0.0;
};
/// The view area labels may use (pixels; the bottom toolbar excluded).
struct LabelArea {
  float x0 = 0.0F;
  float y0 = 0.0F;
  float x1 = 0.0F;
  float y1 = 0.0F;
};
/// The most labels drawn per frame.
inline constexpr std::size_t kMaxEdgeLabels = 256;
/// The gap kept between two labels.
inline constexpr float kEdgeLabelGap = 2.0F;
/// The labels to draw (indices into `candidates`, in drawing order). Rule:
/// candidates in order of decreasing |value| (ties: lower index first); a
/// label is kept when its box, centred on the anchor, lies wholly inside
/// `area` and does not come within kEdgeLabelGap of a label kept before it;
/// at most kMaxEdgeLabels. A label behind the camera is never kept.
[[nodiscard]] std::vector<std::size_t> place_edge_labels(std::span<const EdgeLabelCandidate> candidates,
                                                         const LabelArea& area);
/// The edges measured and projected for labels per frame (E7: the work per
/// repaint is bounded, not only the labels placed).
inline constexpr std::size_t kMaxEdgeLabelCandidates = 4 * kMaxEdgeLabels;
/// The `keep` values of largest |value| (indices into `values`, a NaN or
/// infinite value as 0), in place_edge_labels' order: decreasing |value|,
/// ties lower index first. Linear in values.size() plus keep log keep.
[[nodiscard]] std::vector<std::size_t> label_candidates(std::span<const double> values,
                                                        std::size_t keep = kMaxEdgeLabelCandidates);
/// Whether every prism lies within the drawn layers' heights (`heights`:
/// MeshModel::layer_heights; the lowest h to the highest h + t of the
/// layers with a height or thickness), widened by `slack` times that range
/// on both sides: the scripted capture's check that the heat map is drawn
/// on the layers, not above them. True without prisms; false without a
/// layer height.
[[nodiscard]] bool prisms_within_layers(std::span<const view3d::overlay::ColoredPrism> prisms,
                                        std::span<const view3d::DrawHeight> heights, float slack = 0.25F) noexcept;
/// Whether the resistance network's value labels are drawn: it is the
/// overlay shown, its scene is `current`, and the opacity is above 0 %
/// (at 0 % no edge is drawn, so neither is a label).
[[nodiscard]] bool edge_labels_drawn(OverlayKind shown, bool current, const OverlayControls& controls) noexcept;

// --- loading ---------------------------------------------------------------------

/// What an overlay was loaded from: a change of any field loads it again
/// (the rendered cell, a data file's path or mtime, the window mode, the
/// drawn model, whose units and geometry the scene is built against, the
/// compat flag the readers and searches take, and for Coupling capacitance
/// the threshold, so the legend's range is that of the shown markers).
struct OverlayKey {
  OverlayKind overlay = OverlayKind::none;
  std::string cell;
  std::string ext_path;
  std::int64_t ext_mtime = 0;
  std::string res_path;
  std::int64_t res_mtime = 0;
  bool mask_mode = false;
  std::uint64_t model_build = 0;  // MeshModel::build_id of the drawn model
  bool magic_compat = false;
  double threshold_ff = 0.0;  // coupling only; 0 for the other overlays

  friend bool operator==(const OverlayKey&, const OverlayKey&) = default;
};

/// Runs the latest submitted job on a thread of its own and keeps its
/// result for the UI thread (as view3d::MeshWorker does for meshes): a job
/// submitted while another runs replaces any job still waiting; take()
/// returns a result only when it belongs to the latest submission, so a
/// stale load never reaches the screen. `on_done` runs on the worker thread
/// after each job (the tab posts a repaint).
template <typename T>
class LatestJob {
 public:
  LatestJob() = default;
  explicit LatestJob(std::function<void()> on_done) : on_done_(std::move(on_done)) {}
  ~LatestJob() { stop(); }
  LatestJob(const LatestJob&) = delete;
  LatestJob& operator=(const LatestJob&) = delete;

  /// Queues `job` as submission `generation` (generations increase).
  void submit(std::uint64_t generation, std::function<T()> job) {
    {
      const std::lock_guard lock(mutex_);
      latest_ = generation;
      pending_ = std::move(job);
      pending_generation_ = generation;
      if (!thread_.joinable()) thread_ = std::thread([this] { loop(); });
    }
    wake_.notify_all();
  }
  /// Forgets every submission (a closed window): later results are dropped.
  void cancel() {
    const std::lock_guard lock(mutex_);
    pending_ = nullptr;
    ++latest_;
    result_.reset();
  }
  /// The latest submission's result, once (nullopt while it runs).
  [[nodiscard]] std::optional<T> take() {
    const std::lock_guard lock(mutex_);
    if (!result_ || result_->first != latest_) return std::nullopt;
    std::optional<T> out = std::move(result_->second);
    result_.reset();
    return out;
  }
  [[nodiscard]] bool busy() const {
    const std::lock_guard lock(mutex_);
    return running_ || pending_ != nullptr;
  }
  /// Blocks until no job is waiting or running (tests).
  void wait_idle() {
    std::unique_lock lock(mutex_);
    idle_.wait(lock, [this] { return !running_ && pending_ == nullptr; });
  }

 private:
  void loop() {
    std::unique_lock lock(mutex_);
    while (true) {
      wake_.wait(lock, [this] { return stopping_ || pending_ != nullptr; });
      if (stopping_) return;
      std::function<T()> job = std::move(pending_);
      pending_ = nullptr;
      const std::uint64_t generation = pending_generation_;
      running_ = true;
      lock.unlock();
      T value = job();
      lock.lock();
      running_ = false;
      if (generation == latest_) result_.emplace(generation, std::move(value));
      const std::function<void()> done = on_done_;
      lock.unlock();
      if (done) done();
      idle_.notify_all();
      lock.lock();
    }
  }
  void stop() {
    {
      const std::lock_guard lock(mutex_);
      stopping_ = true;
      pending_ = nullptr;
    }
    wake_.notify_all();
    if (thread_.joinable()) thread_.join();
  }

  std::function<void()> on_done_;
  mutable std::mutex mutex_;
  std::condition_variable wake_;
  std::condition_variable idle_;
  std::function<T()> pending_;
  std::uint64_t pending_generation_ = 0;
  std::uint64_t latest_ = 0;
  bool running_ = false;
  bool stopping_ = false;
  std::optional<std::pair<std::uint64_t, T>> result_;
  std::thread thread_;
};

// --- binding: CORE's readers and scenes (view3d::overlay) ------------------------

/// A data file of the rendered cell and its modification time (the file
/// clock's ticks; 0 when unknown).
struct OverlayFile {
  std::string path;
  std::int64_t mtime = 0;
};
struct OverlayFiles {
  std::optional<OverlayFile> ext;      // <cell>.ext
  std::optional<OverlayFile> res_ext;  // <cell>.res.ext
};
/// `<cell>.ext` and `<cell>.res.ext` where the overlay readers look for
/// them (view3d::overlay::read_capacitance and read_resistance read through
/// extflat, which searches the cell search path `paths.path` for the root
/// cell's file; an absolute or ./ name opens directly). Nothing is read.
[[nodiscard]] OverlayFiles find_overlay_files(platform::FileSystem& fs, const cell::SearchPaths& paths,
                                              const cell::PathVariables& vars, std::string_view cell);
/// The dropdown's sources for `cell` (the M9 field datasets are not bound
/// yet: their entries stay disabled until a FieldSource is given, 15.4).
[[nodiscard]] OverlaySources overlay_sources(std::string cell, const OverlayFiles& files,
                                             const view3d::overlay::FieldSource* fields = nullptr);
/// The key of `shown` for the drawn model.
[[nodiscard]] OverlayKey overlay_key(OverlayKind shown, const std::string& cell, const OverlayFiles& files,
                                     bool mask_mode, std::uint64_t model_build, bool magic_compat,
                                     double threshold_ff);

/// What one overlay load reads. `editor` and `lock` belong to the session;
/// the job copies the search paths under the shared lock, reads the files
/// without it, and takes it again only to build the scene's geometry
/// against `mesh` (kept alive by the handle) and the copied `window`.
struct OverlayLoad {
  OverlayKind overlay = OverlayKind::none;
  std::string cell;
  double threshold_ff = 0.0;
  bool magic_compat = true;
  view3d::MeshHandle mesh;
  view3d::WindowState window;
  const editor::EditorState* editor = nullptr;
  db::DatabaseLock* lock = nullptr;
  platform::FileSystem* fs = nullptr;
  /// The M9 datasets (15.4: the data-binding interface; null until M9's
  /// results are bound by the desktop).
  std::shared_ptr<const view3d::overlay::FieldSource> fields;
};
/// The scene of `load` (never throws; a missing file or a cap reached
/// gives view3d::overlay::missing_data_scene with the reason). The readers'
/// diagnostics go to `sink` (thread-safe; the tab reports them once).
[[nodiscard]] view3d::overlay::OverlayScene load_overlay(const OverlayLoad& load, diag::DiagnosticSink& sink);

/// The scene's edge values (OverlayEdge::value), for overlay_draw_state.
[[nodiscard]] std::vector<double> edge_values(const view3d::overlay::OverlayScene& scene);

/// The point the renderer's overlay coordinates are relative to
/// (DrawParams::overlay_origin): the lower-left corner of the scene's
/// prisms and edges, so the floats copied stay small; (0, 0) when empty.
[[nodiscard]] std::array<double, 2> scene_origin(const view3d::overlay::OverlayScene& scene);

/// The scene's prisms in the renderer's type (render::ColoredPrism, the
/// same fields), copied field by field, relative to `origin`.
template <typename Prism>
[[nodiscard]] std::vector<Prism> heat_prisms(const view3d::overlay::OverlayScene& scene,
                                             const std::array<double, 2>& origin) {
  std::vector<Prism> out;
  out.reserve(scene.prisms.size());
  const auto ox = static_cast<float>(origin[0]);
  const auto oy = static_cast<float>(origin[1]);
  for (const view3d::overlay::ColoredPrism& p : scene.prisms) {
    Prism q{};
    q.x0 = p.x0 - ox;
    q.y0 = p.y0 - oy;
    q.x1 = p.x1 - ox;
    q.y1 = p.y1 - oy;
    q.z_bottom = p.z_bottom;
    q.z_top = p.z_top;
    q.rgb = p.rgb;
    out.push_back(q);
  }
  return out;
}

/// The scene's edges `shown` (overlay_draw_state's indices) in the
/// renderer's type (render::OverlayEdge: the geometry and colour, without
/// the value and label), relative to `origin`.
template <typename Edge>
[[nodiscard]] std::vector<Edge> overlay_edges(const view3d::overlay::OverlayScene& scene,
                                              std::span<const std::size_t> shown,
                                              const std::array<double, 2>& origin) {
  std::vector<Edge> out;
  out.reserve(shown.size());
  const auto ox = static_cast<float>(origin[0]);
  const auto oy = static_cast<float>(origin[1]);
  for (const std::size_t i : shown) {
    if (i >= scene.edges.size()) continue;
    const view3d::overlay::OverlayEdge& e = scene.edges[i];
    Edge q{};
    q.x0 = e.x0 - ox;
    q.y0 = e.y0 - oy;
    q.z0 = e.z0;
    q.x1 = e.x1 - ox;
    q.y1 = e.y1 - oy;
    q.z1 = e.z1;
    q.rgb = e.rgb;
    out.push_back(q);
  }
  return out;
}

/// The loaded overlay's part of each frame, in the renderer's types
/// (render::ColoredPrism, render::OverlayEdge, render::DrawParams): the
/// copies are made once per scene, origin, shown overlay and threshold and
/// kept alive for DrawParams' spans. Rules of apply():
/// - nothing is drawn while no scene is set, None is shown, or the scene
///   belongs to another overlay than the one shown (a load in flight);
/// - the coordinates are relative to the net overlay's origin when the
///   frame has a net overlay (one DrawParams::overlay_origin), else to the
///   scene's lower-left corner (scene_origin);
/// - heat_alpha is the opacity (opacity_alpha); dim_base is set while heat
///   prisms are drawn; the edges are the threshold's (overlay_draw_state);
///   at 0 % opacity no edge is drawn either (edges carry no alpha).
template <typename Prism, typename Edge>
class OverlayFrameData {
 public:
  /// A finished load of `kind` (replaces the copies).
  void set_scene(std::shared_ptr<const view3d::overlay::OverlayScene> scene, OverlayKind kind) {
    scene_ = std::move(scene);
    kind_ = kind;
    values_ = scene_ ? edge_values(*scene_) : std::vector<double>{};
    converted_.reset();
  }
  void clear() { set_scene(nullptr, OverlayKind::none); }

  /// Fills `params`' overlay fields for `shown`; false when nothing is drawn.
  template <typename Params>
  bool apply(Params& params, OverlayKind shown, const OverlayControls& controls) {
    if (!current(shown)) return false;
    const std::array<double, 2> origin = params.net_overlay.empty() ? scene_origin(*scene_) : params.overlay_origin;
    const ConvertKey key{origin, shown, controls.threshold_ff};
    if (!converted_ || !(*converted_ == key)) convert(key, controls);
    const OverlayDrawState draw = overlay_draw_state(controls, shown, values_);
    params.overlay_origin = origin;
    params.heat_prisms = heat_;
    params.heat_alpha = draw.alpha;
    params.dim_base = draw.dim_base && !heat_.empty();
    params.overlay_edges = draw.alpha > 0.0F ? std::span<const Edge>(edges_) : std::span<const Edge>{};
    return true;
  }

  /// Whether the scene set is that of `shown` (the legend shows then).
  [[nodiscard]] bool current(OverlayKind shown) const noexcept {
    return scene_ != nullptr && shown != OverlayKind::none && kind_ == shown;
  }
  [[nodiscard]] const view3d::overlay::OverlayScene* scene() const noexcept { return scene_.get(); }
  /// The scene's edges drawn (indices into scene()->edges) and the origin
  /// of the last apply().
  [[nodiscard]] const std::vector<std::size_t>& shown_edges() const noexcept { return shown_edges_; }
  [[nodiscard]] std::array<double, 2> origin() const noexcept {
    return converted_ ? converted_->origin : std::array<double, 2>{0.0, 0.0};
  }

 private:
  struct ConvertKey {
    std::array<double, 2> origin{0.0, 0.0};
    OverlayKind shown = OverlayKind::none;
    double threshold_ff = 0.0;
    friend bool operator==(const ConvertKey&, const ConvertKey&) = default;
  };

  void convert(const ConvertKey& key, const OverlayControls& controls) {
    shown_edges_ = overlay_draw_state(controls, key.shown, values_).edges;
    heat_ = overlay_uses_prisms(key.shown) ? heat_prisms<Prism>(*scene_, key.origin) : std::vector<Prism>{};
    edges_ = overlay_edges<Edge>(*scene_, shown_edges_, key.origin);
    converted_ = key;
  }

  std::shared_ptr<const view3d::overlay::OverlayScene> scene_;
  OverlayKind kind_ = OverlayKind::none;
  std::vector<double> values_;
  std::optional<ConvertKey> converted_;
  std::vector<Prism> heat_;
  std::vector<Edge> edges_;
  std::vector<std::size_t> shown_edges_;
};

}  // namespace hefesto::shell
