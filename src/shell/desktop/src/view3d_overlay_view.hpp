// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The 3D tab's overlay controls (hefesto-3d-visualization "Parasitic and
// field overlays"; openspec/changes/m10-3d-view design D12, D16, task 15.1
// shell part; board docs/design/mockups/View3D.dc.html), owned by
// View3dView:
//
// - the side panel's "Overlay" section: the dropdown button (a menu of
//   view3d::overlay::kOverlayKinds; an entry without data is disabled and
//   names the missing file or run), the Opacity stepper (0-100 %), the
//   Coupling threshold stepper (fF) and the Dataset stepper of the field
//   overlays (task 15.4: the bound FieldSource's datasets of the overlay);
// - the legend card floating at the top right of the 3D view (title, unit,
//   colour ramp, ticks, min / max, notice);
// - the resistance network's value labels, painted over the view where
//   they fit (place_edge_labels).
//
// The overlay is loaded off the UI thread (LatestJob, as the mesh worker
// builds meshes): the job copies the search path under the session's
// shared database lock, reads the `.ext` / `.res.ext` without it and takes
// it again only to build the scene's geometry. A change of the rendered
// cell, a data file's mtime, the window mode, the drawn model or the compat
// flag loads it again (OverlayKey); for a field overlay also a new run,
// time point, dataset or source binding (with_field). The field source is
// bound through field_source_factory() when the cell, the session's latest
// finished M9 run, the compat flag or a data file changes. Native: the same
// with magic-compat ON and OFF.
//
// Owner: SHELL (design D3).

#pragma once

#include <array>
#include <chrono>
#include <deque>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/render/mesh3d_renderer.hpp"
#include "hefesto/shell/view3d_overlay.hpp"
#include "hefesto/view3d/client/session.hpp"
#include "raven_ui.hpp"
#include "screen_context.hpp"

namespace hefesto::shell {

class View3dOverlayView {
 public:
  explicit View3dOverlayView(ScreenContext& ctx);
  ~View3dOverlayView();
  View3dOverlayView(const View3dOverlayView&) = delete;
  View3dOverlayView& operator=(const View3dOverlayView&) = delete;

  /// Adds the "Overlay" section (heading, dropdown, steppers) to `box`.
  void build_section(ui::Box& box);
  /// The legend card (an Overlay child of the 3D view, placed top right).
  [[nodiscard]] ui::Widget& legend() noexcept { return *legend_; }
  /// Called when the frame must be drawn again (a load finished, a control changed).
  void on_changed(std::function<void()> callback) { changed_ = std::move(callback); }

  /// After every command: a data file may have appeared (`extract all`).
  void refresh() noexcept { sources_due_ = true; }
  /// Once per frame (UI thread): finds the data files, starts a load when
  /// the key changed, takes a finished load. `model` is the drawn model.
  void update(const view3d::WindowState* window, const view3d::MeshHandle& model, bool magic_compat);
  /// The overlay's part of the frame: heat prisms, edges, alpha, dimming.
  void apply(render::DrawParams& params);
  /// The value labels of the shown edges, over the view (`area` in view
  /// points; `scale` points per pixel of the frame).
  void paint_labels(ui::Painter& p, const view3d::ViewState& view, const render::DrawParams& params,
                    std::pair<int, int> pixels, float scale, const LabelArea& area);
  /// The window closed: back to None, loads dropped.
  void reset();

  /// "hefesto: view3d overlay …" lines for scripted captures (after --input).
  void report() const;
  [[nodiscard]] OverlayKind shown() const noexcept { return shown_; }

 private:
  struct Result {
    std::shared_ptr<const view3d::overlay::OverlayScene> scene;
    std::vector<diag::Diagnostic> diagnostics;
    OverlayKey key;
  };

  enum class Stepper : std::uint8_t { opacity, threshold, dataset };
  [[nodiscard]] OverlayStepperView stepper_view(Stepper which) const;
  [[nodiscard]] static std::string stepper_name(Stepper which);
  void step(Stepper which, int dir);
  void add_stepper(ui::Box& box, Stepper which);
  [[nodiscard]] std::unique_ptr<ui::Painted> make_step_button(Stepper which, int dir);
  void open_menu();
  void choose(OverlayKind overlay);
  void scan_sources(const view3d::WindowState& window, bool magic_compat);
  void bind_fields(const view3d::WindowState& window, bool magic_compat);
  void take_result();
  void paint_legend(ui::Painter& p, float w, float h);
  void paint_dropdown(ui::Painter& p, float w, float h, bool hovered, bool focused);
  void changed();

  ScreenContext& ctx_;
  std::function<void()> changed_;
  std::shared_ptr<int> alive_ = std::make_shared<int>(0);
  OverlayControls controls_;
  OverlaySources sources_;
  OverlayFiles files_;
  OverlayKind shown_ = OverlayKind::none;
  bool sources_due_ = true;
  std::chrono::steady_clock::time_point scanned_{};
  std::string cell_;
  // Task 15.4: the bound field source and what it was bound for.
  std::shared_ptr<const view3d::overlay::FieldSource> fields_;
  std::optional<FieldSourceContext> bound_;
  std::uint64_t binding_ = 0;

  // Loading.
  std::unique_ptr<LatestJob<Result>> loader_;
  std::uint64_t generation_ = 0;
  std::optional<OverlayKey> requested_;  // the key of the latest submission
  LegendView legend_view_;
  std::vector<view3d::DrawHeight> layer_heights_;  // of the last model (report's check)

  // The scene drawn and the renderer's copies (kept alive for DrawParams' spans).
  OverlayFrameData<render::ColoredPrism, render::OverlayEdge> frame_;

  // Widgets.
  std::vector<std::unique_ptr<ui::Painted>> painted_;
  std::deque<ui::Box> boxes_;  // stable addresses
  std::unique_ptr<ui::Painted> dropdown_;
  std::unique_ptr<ui::Painted> legend_;
  ui::PopupMenu menu_;
};

}  // namespace hefesto::shell
