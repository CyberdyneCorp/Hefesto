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
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace hefesto::shell {

// --- the dropdown ----------------------------------------------------------------

/// The entries of the overlay dropdown, in menu order.
enum class View3dOverlay : std::uint8_t {
  none,
  capacitance,       // node capacitance per net, from the .ext (15.2)
  coupling,          // coupling capacitance markers between nets, from the .ext (15.2)
  resistance,        // resistance network edges, from the .res.ext (15.3)
  current_density,   // M9 simulation results (15.4)
  ir_drop,           // reliability-visualization (15.4)
  electromigration,  // reliability-visualization (15.4)
};
inline constexpr std::array<View3dOverlay, 7> kView3dOverlays{
    View3dOverlay::none,     View3dOverlay::capacitance,     View3dOverlay::coupling, View3dOverlay::resistance,
    View3dOverlay::current_density, View3dOverlay::ir_drop, View3dOverlay::electromigration};

/// "None", "Capacitance heat map", "Coupling capacitance", "Resistance
/// network", "Current density", "IR drop", "Electromigration".
[[nodiscard]] std::string overlay_entry_label(View3dOverlay overlay);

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
[[nodiscard]] std::string overlay_unavailable_reason(View3dOverlay overlay, const OverlaySources& sources);

/// One dropdown entry as shown and as a screen reader reads it.
struct OverlayEntryView {
  View3dOverlay overlay = View3dOverlay::none;
  std::string label;            // menu text; a disabled entry carries its short reason
  std::string accessible_name;  // label, ", selected" when chosen, the full reason when disabled
  bool enabled = true;
  bool selected = false;
  std::string reason;  // overlay_unavailable_reason

  friend bool operator==(const OverlayEntryView&, const OverlayEntryView&) = default;
};
[[nodiscard]] std::vector<OverlayEntryView> overlay_entries(const OverlaySources& sources, View3dOverlay selected);

/// The overlay to show: `requested` while its data exists, else None (the
/// rendered cell changed to one without data, or its file was removed).
[[nodiscard]] View3dOverlay effective_overlay(View3dOverlay requested, const OverlaySources& sources);

/// The dropdown button: "Overlay: None"; its screen-reader name adds
/// "overlay menu".
[[nodiscard]] std::string overlay_button_label(View3dOverlay selected);
[[nodiscard]] std::string overlay_button_name(View3dOverlay selected);

/// The entries whose geometry is net prisms coloured by value (the heat
/// map pass) and those drawn as edges (markers or network edges).
[[nodiscard]] bool overlay_uses_prisms(View3dOverlay overlay) noexcept;
[[nodiscard]] bool overlay_uses_edges(View3dOverlay overlay) noexcept;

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
  View3dOverlay overlay = View3dOverlay::none;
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
[[nodiscard]] OverlayStepperView opacity_stepper(const OverlayControls& controls, View3dOverlay shown);
/// The threshold acts only while Coupling capacitance is shown.
[[nodiscard]] OverlayStepperView threshold_stepper(const OverlayControls& controls, View3dOverlay shown);

/// What the frame draws of a loaded overlay: the heat-map alpha (opacity),
/// whether the layers under it are dimmed, and which edges pass the
/// coupling threshold (every edge for the resistance network).
struct OverlayDrawState {
  float alpha = 0.0F;
  bool dim_base = false;
  std::vector<std::size_t> edges;  // indices into the scene's edges
};
/// `edge_values` are the scene's edge values in its unit (fF for coupling).
[[nodiscard]] OverlayDrawState overlay_draw_state(const OverlayControls& controls, View3dOverlay shown,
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

/// The data of a legend (filled from the dataset's legend by the tab).
struct LegendData {
  std::string title;
  std::string unit;
  double min = 0.0;
  double max = 0.0;
  std::vector<LegendStopView> stops;  // positions 0..1
  std::vector<std::pair<double, std::string>> ticks;  // value, label
  std::string notice;
};
/// The legend panel of `data`: ticks placed by value in [min, max] (ticks
/// outside the range dropped; a degenerate range puts them at 0), stops
/// clamped to 0..1 and sorted, the range text with the unit.
[[nodiscard]] LegendView legend_view(const LegendData& data);
/// A value with three significant digits and its unit: "0.123 fF", "12.3 Ω".
[[nodiscard]] std::string format_value(double value, std::string_view unit);
/// The ramp's colour at `t` (0..1), linear between the sorted stops of a
/// legend_view (the painted ramp is drawn as slices of it); black without stops.
[[nodiscard]] std::array<float, 3> ramp_color(std::span<const LegendStopView> stops, float t) noexcept;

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

// --- loading ---------------------------------------------------------------------

/// What an overlay was loaded from: a change of any field loads it again.
struct OverlayKey {
  View3dOverlay overlay = View3dOverlay::none;
  std::string cell;
  std::string ext_path;
  std::int64_t ext_mtime = 0;
  std::string res_path;
  std::int64_t res_mtime = 0;
  bool mask_mode = false;
  std::int32_t units_per_root = 1;
  bool magic_compat = false;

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

}  // namespace hefesto::shell
