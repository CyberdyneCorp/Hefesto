// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The 3D view's view models (hefesto/shell/view3d_models.hpp; m10-3d-view
// tasks 9.1, 9.2, 9.6): the layer stack panel and its sync with `see`, the
// commands of every control, focus routing, gestures and keys, picking
// through a fake resolver, the frame's DrawParams, the MeshWorker inputs,
// the mesh status and the frame-time readout. Headless: no GPU, no Raven.
// The `wind3d` client session is WIND3D's test fixture. Owner: SHELL.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <limits>
#include <iterator>
#include <memory>
#include <mutex>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../view3d/client/client_fixture.hpp"
#include "hefesto/gui/wrapper.hpp"
#include "hefesto/platform/file_picker.hpp"
#include "hefesto/render/mesh3d_renderer.hpp"
#include "hefesto/render/mesh3d_shading.hpp"
#include "hefesto/shell/input_router.hpp"
#include "hefesto/shell/menu_bar_model.hpp"
#include "hefesto/shell/view3d_models.hpp"
#include "hefesto/shell/view3d_overlay.hpp"
#include "hefesto/ui/line.hpp"
#include "hefesto/view/window.hpp"
#include "hefesto/view3d/client/scene.hpp"
#include "hefesto/view3d/overlay/capacitance.hpp"
#include "hefesto/view3d/overlay/field.hpp"
#include "hefesto/view3d/stack/ghost.hpp"

using namespace hefesto::shell;
namespace view3d = hefesto::view3d;
namespace db = hefesto::db;
using view3d::test::ClientSession;

namespace {

const View3dLayerRow* find_row(const std::vector<View3dLayerRow>& rows, std::string_view name) {
  for (const View3dLayerRow& r : rows) {
    if (r.name == name) return &r;
  }
  return nullptr;
}

/// The panel's rows of the open window (layout-layer stack, as the view draws it).
std::vector<View3dLayerRow> panel(ClientSession& s, const std::vector<float>& alpha = {}) {
  const view3d::LayerStack stack = view3d::layout_stack(s.editor, true);
  return layer_rows(stack, s.window(), alpha);
}

/// The display bindings of the fixture's styles (a headless session has none).
void bind_styles(ClientSession& s) {
  s.editor.styles.emplace();
  auto& types = s.editor.styles->types.styles_of_type;
  types.resize(hefesto::tech::kMaxTileTypes);
  types[*s.editor.technology->find_type("poly").id] = {hefesto::display::kFixedStyleCount + 1};
  types[*s.editor.technology->find_type("metal1").id] = {hefesto::display::kFixedStyleCount + 20};
  types[*s.editor.technology->find_type("metal2").id] = {hefesto::display::kFixedStyleCount + 21};
}

/// Evaluates a Tcl line (a toolkit-path command, as the controls run it).
void tcl(ClientSession& s, const std::string& line) {
  const hefesto::cmd::CommandResult r = s.eval(line);
  INFO(line << " -> " << (r.diagnostics.empty() ? std::string{} : r.diagnostics.front().text));
  REQUIRE(r.ok());
}

/// Opens the 3D window on c3d with the fixture's styles bound, in
/// layout-layer mode (it opens in mask-layer mode: an output style is current).
void open(ClientSession& s) {
  bind_styles(s);
  s.ok("specialopen wind3d c3d");
  REQUIRE(s.window().mode == view3d::Mode::mask_layer);
  s.w3d("cif");
  REQUIRE(s.window().mode == view3d::Mode::layout_layer);
}

/// The build inputs of the open window in its mode, as the tab takes them
/// (view3d::window_build).
view3d::BuildInputs tab_inputs(ClientSession& s) {
  hefesto::diag::NullSink quiet;
  return view3d::window_build(s.editor, s.window(), s.project.compat.magic_compat, quiet).inputs;
}

struct FakeResolver final : PickResolver {
  std::optional<view3d::PickTarget> target;
  int selects = 0;
  view3d::HighlightSet net_ids{{7, 8}};
  view3d::HighlightSet selection_ids{{3}};
  std::optional<view3d::PickTarget> resolve(const view3d::MeshModel& /*mesh*/, view3d::PickId id) override {
    return id == 42 ? target : std::nullopt;
  }
  bool select(hefesto::editor::EditorState& /*editor*/, const view3d::PickTarget& /*t*/) override {
    ++selects;
    return true;
  }
  view3d::HighlightSet from_selection(const view3d::MeshModel& /*mesh*/,
                                      const hefesto::editor::EditorState& /*editor*/) override {
    return selection_ids;
  }
  view3d::HighlightSet net(const view3d::MeshModel& /*mesh*/, const hefesto::editor::EditorState& /*editor*/,
                           const view3d::PickTarget& /*seed*/) override {
    return net_ids;
  }
};

}  // namespace

// --- layer stack panel -----------------------------------------------------------

TEST_CASE("the layer stack panel lists layers bottom to top with their micron ranges",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  ClientSession s;
  open(s);
  const std::vector<View3dLayerRow> rows = panel(s);
  REQUIRE(rows.size() == 3);
  CHECK(rows[0].bottom <= rows[1].bottom);
  CHECK(rows[1].bottom <= rows[2].bottom);
  const View3dLayerRow* metal1 = find_row(rows, "metal1");
  REQUIRE(metal1 != nullptr);
  CHECK(metal1->visible);
  CHECK(metal1->alpha == 1.0F);
  CHECK_FALSE(metal1->range_um.empty());
  CHECK(micron_range(view3d::PhysicalHeight{1.38, 0.35}) == "1.38–1.73");
  CHECK(micron_range(std::nullopt).empty());  // no source: blank, never a made-up height
}

TEST_CASE("a layer with no height source shows a blank range",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  view3d::StackLayer flat;
  flat.name = "MET9";
  flat.source = view3d::ValueSource::none;
  const view3d::LayerStack stack{view3d::Mode::mask_layer, {flat}, true, 0.01};
  view3d::WindowState window;
  window.mode = view3d::Mode::mask_layer;
  const std::vector<View3dLayerRow> rows = layer_rows(stack, window);
  REQUIRE(rows.size() == 1);
  CHECK(rows[0].range_um.empty());
}

TEST_CASE("panel visibility and see stay in sync both ways (Q-MISC-71)",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  ClientSession s;
  open(s);
  // `see` from the console hides metal2: the panel shows it hidden.
  tcl(s, ".magic3d see no metal2");
  CHECK_FALSE(find_row(panel(s), "metal2")->visible);
  CHECK(find_row(panel(s), "metal1")->visible);
  // The panel's Show runs `see metal2` on the same set.
  const std::string show = see_command(".magic3d", "metal2", true);
  CHECK(show == ".magic3d see metal2");
  tcl(s, show);
  const hefesto::tech::TileType metal2 = *s.editor.technology->find_type("metal2").id;
  CHECK_FALSE(s.window().visibility.layout_hidden.test(metal2));
  CHECK(find_row(panel(s), "metal2")->visible);
  // The panel's Hide edits `see`'s set too.
  tcl(s, see_command(".magic3d", "metal1", false));
  const hefesto::tech::TileType metal1 = *s.editor.technology->find_type("metal1").id;
  CHECK(s.window().visibility.layout_hidden.test(metal1));
  CHECK_FALSE(find_row(panel(s), "metal1")->visible);
  // And the renderer's hidden flags follow the set.
  const view3d::LayerStack stack = view3d::layout_stack(s.editor, true);
  const std::vector<bool> hidden = hidden_flags(stack, s.window());
  const std::optional<view3d::LayerId> m1 = stack.find(metal1, hefesto::display::kFixedStyleCount + 20);
  REQUIRE(m1);
  CHECK(hidden[*m1]);
}

TEST_CASE("isolate hides every other layer and Show all brings them back",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  ClientSession s;
  open(s);
  const std::vector<std::string> isolate = isolate_commands(".magic3d", "metal1");
  REQUIRE(isolate.size() == 2);
  CHECK(isolate[0] == ".magic3d see no *");
  CHECK(isolate[1] == ".magic3d see metal1");
  for (const std::string& line : isolate) tcl(s, line);
  for (const View3dLayerRow& r : panel(s)) CHECK(r.visible == (r.name == "metal1"));
  tcl(s, show_all_command(".magic3d"));
  for (const View3dLayerRow& r : panel(s)) CHECK(r.visible);
}

TEST_CASE("per-layer transparency is kept outside Magic's state and reaches DrawParams",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  ClientSession s;
  open(s);
  const view3d::LayerStack stack = view3d::layout_stack(s.editor, true);
  View3dOptions options;
  const View3dLayerRow metal1 = *find_row(panel(s), "metal1");
  CHECK(next_alpha(1.0F) == 0.5F);
  CHECK(next_alpha(0.5F) == 0.2F);
  CHECK(next_alpha(0.2F) == 1.0F);
  set_row_alpha(options, metal1, next_alpha(metal1.alpha), stack.size());
  CHECK(find_row(panel(s, options.alpha), "metal1")->alpha == 0.5F);
  CHECK(find_row(panel(s, options.alpha), "metal2")->alpha == 1.0F);
  const hefesto::render::DrawParams params = draw_params(FrameInputs{&s.window(), &stack, nullptr, nullptr, &options});
  REQUIRE(params.alpha.size() == stack.size());
  CHECK(params.alpha[metal1.layers.front()] == 0.5F);
  CHECK(s.window().visibility == view3d::VisibilitySets{});  // `see`'s sets are untouched
}

// --- the parity and view controls ------------------------------------------------

TEST_CASE("camera presets run view with the preset's angles",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  ClientSession s;
  open(s);
  CHECK(preset_command(".magic3d", view3d::Preset::top) == ".magic3d view 0 0 0");
  CHECK(preset_command(".magic3d", view3d::Preset::front) == ".magic3d view -90 0 0");
  CHECK(preset_command(".magic3d", view3d::Preset::side) == ".magic3d view -90 0 -90");
  for (const view3d::Preset p :
       {view3d::Preset::isometric, view3d::Preset::front, view3d::Preset::side, view3d::Preset::top}) {
    tcl(s, preset_command(".magic3d", p));
    const view3d::Angles a = view3d::preset(p);
    CHECK(std::abs(s.window().view.view_x - a.x) < 1e-3F);
    CHECK(std::abs(s.window().view.view_y - a.y) < 1e-3F);
    CHECK(std::abs(s.window().view.view_z - a.z) < 1e-3F);
  }
}

TEST_CASE("the perspective toggle sets the frame's projection only",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  ClientSession s;
  open(s);
  const view3d::LayerStack stack = view3d::layout_stack(s.editor, true);
  View3dOptions options;
  const view3d::ViewState before = s.window().view;
  CHECK(draw_params(FrameInputs{&s.window(), &stack, nullptr, nullptr, &options}).projection.kind ==
        view3d::Projection::orthographic);
  options.perspective = true;
  CHECK(draw_params(FrameInputs{&s.window(), &stack, nullptr, nullptr, &options}).projection.kind ==
        view3d::Projection::perspective);
  CHECK(s.window().view == before);  // not part of Magic's view values
}

TEST_CASE("the level stepper, the mode toggle and the cut box run the window's commands",
          "[cap:hefesto-3d-visualization][req:Magic 3D view parity]") {
  ClientSession s;
  open(s);
  CHECK(level_command(".magic3d", 1) == ".magic3d level up");
  tcl(s, level_command(".magic3d", 1));
  CHECK(s.window().level == 2);
  tcl(s, level_command(".magic3d", -1));
  tcl(s, level_command(".magic3d", -1));
  CHECK(s.window().level == 0);
  CHECK(cutbox_command(".magic3d", true) == ".magic3d cutbox box");
  tcl(s, cutbox_command(".magic3d", true));
  REQUIRE(s.window().cut_box.has_value());
  CHECK(*s.window().cut_box == db::Rect{0, 0, 100, 50});  // the layout box, in the rendered cell
  tcl(s, cutbox_command(".magic3d", false));
  CHECK_FALSE(s.window().cut_box.has_value());
  CHECK(mode_command(".magic3d") == ".magic3d cif");
  tcl(s, mode_command(".magic3d"));
  CHECK(s.window().mode == view3d::Mode::mask_layer);
  tcl(s, mode_command(".magic3d"));
  CHECK(s.window().mode == view3d::Mode::layout_layer);
  CHECK(close_command(".magic3d") == ".magic3d closewindow");
  tcl(s, close_command(".magic3d"));
  CHECK_FALSE(s.editor.view3d.has_window());
}

TEST_CASE("mask-layer mode builds the mask layers in mask units and draws them unscaled",
          "[cap:hefesto-3d-visualization][req:Magic 3D view parity]") {
  // Regression: the tab built the layout-layer stack in both modes and drew
  // it with x and y scaled by f, under a "Mask layers arrive in phase 2"
  // notice; the mask-layer source (MASKSRC) is now what the tab builds.
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    ClientSession s{compat};
    open(s);
    CHECK(visibility_editable(s.window()));
    CHECK(tab_inputs(s).stack->mode() == view3d::Mode::layout_layer);
    tcl(s, ".magic3d cif");  // an output style is current: mask-layer mode
    REQUIRE(s.window().mode == view3d::Mode::mask_layer);
    CHECK_FALSE(visibility_editable(s.window()));
    const view3d::BuildInputs in = build_inputs(s.editor, tab_inputs(s), false);
    REQUIRE(in.stack != nullptr);
    CHECK(in.stack->mode() == view3d::Mode::mask_layer);
    REQUIRE(in.mask.has_value());
    CHECK(in.lock == &s.editor.database_lock);
    view3d::MeshWorker worker;
    worker.build(in);
    REQUIRE(worker.wait_idle(10000));
    REQUIRE(worker.current() != nullptr);
    const view3d::MeshModel& mesh = *worker.current();
    CHECK(mesh.mode == view3d::Mode::mask_layer);
    CHECK(mesh.units_per_root == 10);  // gdsii's scalefactor: the mesh is in mask units
    CHECK(mesh.region.x1 >= 1000);     // c3d's bbox (x1 = 100) in mask units
    CHECK(rectangle_count(mesh) > 0);
    // Drawn as built: no xy scale in either mode.
    const View3dOptions options;
    const std::vector<bool> hidden = view3d::hidden_layers(s.editor, *in.stack, s.window(), compat);
    const hefesto::render::DrawParams params =
        draw_params(FrameInputs{&s.window(), in.stack.get(), nullptr, nullptr, &options, std::nullopt, &hidden});
    CHECK(params.level == s.window().level);
    CHECK(params.stack == in.stack.get());
    CHECK(params.xy_scale == 1.0F);
    CHECK(params.hidden == hidden);
    // An output-style change is a new mask source: a full build.
    const BuildKey key = build_key(tab_inputs(s), false);
    CHECK(key.mode == view3d::Mode::mask_layer);
    CHECK(key.mask_style != nullptr);
    s.ok("cif ostyle coarse");
    CHECK_FALSE(build_key(tab_inputs(s), false) == key);
  }
}

// Review of PR #122 (finding 7): the key held the output style's raw
// address, so a reloaded style allocated at the same address (same layers
// and scale, other rules) compared equal and no full build ran. The key
// now holds the style, so its address cannot be reused while compared.
TEST_CASE("the build key holds the output style it was made from",
          "[cap:hefesto-3d-visualization][req:Magic 3D view parity]") {
  view3d::BuildInputs in;
  in.mask.emplace();
  in.mask->style = std::make_shared<const hefesto::mask::OutputStyle>();
  const std::weak_ptr<const hefesto::mask::OutputStyle> style = in.mask->style;
  const BuildKey key = build_key(in, false);
  in.mask->style.reset();
  CHECK_FALSE(style.expired());
  CHECK(key.mask_style.get() == style.lock().get());
  const BuildKey other = build_key(in, false);
  CHECK_FALSE(other == key);
}

TEST_CASE("a cut line in root coordinates is scaled to the mask-layer mesh's units",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  const view3d::Segment line{db::Point{0, 25}, db::Point{100, 25}};
  CHECK(segment_in_mesh(line, 1).a == line.a);
  CHECK(segment_in_mesh(line, 1).b == line.b);
  const view3d::Segment scaled = segment_in_mesh(line, 10);
  CHECK(scaled.a == db::Point{0, 250});
  CHECK(scaled.b == db::Point{1000, 250});
  // And back from a ground point in mesh units.
  CHECK(ground_to_root(scaled.b, 10.0F) == line.b);
}

TEST_CASE("the header names the cell, mode, level and what opened the tab",
          "[cap:hefesto-design-system][req:Screen patterns follow the reference mockups]") {
  view3d::WindowState w;
  w.cell = "inverter";
  w.toolkit_path = view3d::kRender3dToolkitPath;
  const View3dHeader h = view3d_header(w);
  CHECK(h.title == "inverter · 3D");
  CHECK(h.subtitle == "layout layers · level 1 · render3d opened this tab");
  w.toolkit_path = view3d::kDefaultToolkitPath;
  w.mode = view3d::Mode::mask_layer;
  w.level = 0;
  CHECK(view3d_header(w).subtitle == "mask layers · level 0 · .magic3d");
}

TEST_CASE("Options > 3D Display is enabled", "[cap:ui-gui-managers][req:Wrapper menus]") {
  CHECK(later_milestone("magic::render3d") == std::nullopt);
  const MenuBarView view = menu_bar_view(hefesto::gui::wrapper_menus(".layout1"), {}, {}, {});
  bool found = false;
  for (const MenuBarMenu& m : view.menus) {
    for (const MenuBarItem& i : m.items) {
      if (i.label != "3D Display") continue;
      found = true;
      CHECK(i.enabled);
      CHECK(i.tooltip.empty());
      CHECK(i.script == "magic::render3d");
    }
  }
  CHECK(found);
}

// --- focus routing ---------------------------------------------------------------

TEST_CASE("lines typed while the 3D view has the focus go to the window's path",
          "[cap:hefesto-3d-visualization][req:Magic 3D view parity]") {
  ClientSession s;
  open(s);
  const IsWindowCommand is_w3d = [&s](std::string_view word) {
    return s.registry.find(word, view3d::kWind3dClient) != nullptr;
  };
  const std::optional<std::string> focused = std::string{".magic3d"};
  CHECK(route_typed_line("view 0 0 30", focused, is_w3d) == ".magic3d view 0 0 30");
  CHECK(route_typed_line("  level up", focused, is_w3d) == ".magic3d level up");
  CHECK(route_typed_line("see no metal1", focused, is_w3d) == ".magic3d see no metal1");
  CHECK(route_typed_line("puts hello", focused, is_w3d) == "puts hello");      // Tcl
  CHECK(route_typed_line("paint metal1", focused, is_w3d) == "paint metal1");  // a layout command
  CHECK(route_typed_line("view 0 0 30", std::nullopt, is_w3d) == "view 0 0 30");  // the Layout tab
  // The routed line acts on the 3D window.
  tcl(s, route_typed_line("level 3", focused, is_w3d));
  CHECK(s.window().level == 3);
}

// --- gestures and keys -----------------------------------------------------------

TEST_CASE("mouse and trackpad map to camera gestures", "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  using Kind = view3d::Gesture::Kind;
  CHECK(drag_gesture(PointerButton::left, 0, 10.0F, 4.0F, 800, 600)->kind == Kind::orbit);
  CHECK(drag_gesture(PointerButton::left, kModAlt, 10.0F, 4.0F, 800, 600)->kind == Kind::pan);
  CHECK(drag_gesture(PointerButton::left, kModShift, 10.0F, 4.0F, 800, 600)->kind == Kind::pan);
  CHECK(drag_gesture(PointerButton::right, 0, 10.0F, 4.0F, 800, 600)->kind == Kind::pan);
  CHECK(drag_gesture(PointerButton::middle, 0, 10.0F, 4.0F, 800, 600)->kind == Kind::pan);
  CHECK_FALSE(drag_gesture(PointerButton::other, 0, 1.0F, 1.0F, 800, 600).has_value());
  const auto zoom = wheel_gesture(0.0, 1.0, false, 0, 800, 600);
  REQUIRE(zoom);
  CHECK(zoom->kind == Kind::zoom);
  CHECK(zoom->factor > 1.0F);
  CHECK(wheel_gesture(0.0, 1.0, false, kModShift, 800, 600)->zoom_z);
  CHECK(wheel_gesture(1.0, 1.0, true, 0, 800, 600)->kind == Kind::pan);          // two-finger scroll
  CHECK(wheel_gesture(0.0, 1.0, true, kModSuper, 800, 600)->kind == Kind::zoom);  // Command-scroll
  CHECK_FALSE(wheel_gesture(0.0, 0.0, false, 0, 800, 600).has_value());
  CHECK(pinch_gesture(1.25, 0)->factor == 1.25F);
  CHECK_FALSE(pinch_gesture(0.0, 0).has_value());
  // An orbit changes what `view dy 0 dx rel` would: view_x and view_z.
  view3d::ViewState v;
  view3d::apply(v, *drag_gesture(PointerButton::left, 0, 10.0F, 4.0F, 800, 600));
  CHECK(v.view_y == 0.0F);
  CHECK(v.view_x != 0.0F);
  CHECK(v.view_z != 0.0F);
}

TEST_CASE("keys in the 3D view run the wind3d bindings on the window's path",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  ClientSession s;
  open(s);  // W3Dcreate installs the wind3d key macros
  CHECK(key_macro(s.editor.macros, 'L', kModShift) == "level up");
  CHECK(key_macro(s.editor.macros, 'L', 0) == "level down");
  CHECK(key_macro(s.editor.macros, raven_key::kUp, 0) == "scroll 0 -0.25 0 rel");
  CHECK(key_macro(s.editor.macros, 'Z', kModShift) == "zoom 2.0 1 rel");
  CHECK_FALSE(key_macro(s.editor.macros, raven_key::kF1, 0).has_value());
  tcl(s, window_command(".magic3d", *key_macro(s.editor.macros, 'L', kModShift)));
  CHECK(s.window().level == 2);
}

// Review of PR #86 (finding 1): a button in a layout window makes that
// window current (Magic's TxSetPoint on every event), so with magic-compat
// ON its macros reach the layout window again after a command on the 3D
// window's path routed script commands there (N1, Q-MISC-82).
namespace {

void layout_button_after_3d_command(bool magic_compat) {
  ClientSession s(magic_compat);
  tcl(s, "macro Button1 {box 20 10 70 45}");
  s.ok("specialopen wind3d c3d .render.magic");
  tcl(s, ".render.magic level 1");
  InputRouter router(*s.dispatcher, s.editor);
  PointerContext at;
  at.state.point = db::Point{20, 10};
  at.state.pixel_area = db::Rect{20, 10, 20, 10};
  at.pixel = db::Point{20, 10};
  at.window_name = "layout1";
  CHECK(router.button(1, true, 0, at));
  CHECK(s.editor.box == db::Rect{20, 10, 70, 45});
  CHECK_FALSE(s.editor.view3d.script_target_3d);
}

}  // namespace

TEST_CASE("a layout button after a 3D window command reaches the layout window with magic-compat ON",
          "[cap:view-3d][req:3D view commands]") {
  layout_button_after_3d_command(true);
}

TEST_CASE("a layout button after a 3D window command reaches the layout window with magic-compat OFF",
          "[cap:view-3d][req:3D view commands]") {
  layout_button_after_3d_command(false);
}

TEST_CASE("a press that stays within the slop is a click, otherwise a drag",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  PointerTracker t;
  t.press(100.0F, 100.0F, PointerButton::left, 0);
  CHECK_FALSE(t.move(101.0F, 101.0F, 800, 600).has_value());
  const auto click = t.release(101.0F, 101.0F);
  REQUIRE(click);
  CHECK(click->first == 101.0F);
  t.press(100.0F, 100.0F, PointerButton::left, 0);
  const auto g = t.move(120.0F, 100.0F, 800, 600);
  REQUIRE(g);
  CHECK(g->kind == view3d::Gesture::Kind::orbit);
  CHECK_FALSE(t.release(120.0F, 100.0F).has_value());
  t.press(100.0F, 100.0F, PointerButton::right, 0);
  CHECK_FALSE(t.release(100.0F, 100.0F).has_value());  // only the left button picks
}

// --- picking ---------------------------------------------------------------------

TEST_CASE("a click picks a target, selects it in 2D and isolates its net",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  ClientSession s;
  open(s);
  const view3d::LayerStack stack = view3d::layout_stack(s.editor, true);
  const view3d::MeshModel mesh;
  FakeResolver resolver;
  view3d::PickTarget target;
  target.layer = 0;
  target.use_path = {"inv_1"};
  resolver.target = target;
  View3dPicking picking{resolver};
  // Before a pick: the 2D selection's instances are highlighted (2D -> 3D).
  const view3d::HighlightSet* h = picking.highlight(&mesh, s.editor);
  REQUIRE(h != nullptr);
  CHECK(h->ids == std::vector<view3d::PickId>{3});
  CHECK_FALSE(picking.toggle_isolate_net(&mesh, s.editor));  // nothing picked yet
  // The background picks nothing.
  CHECK_FALSE(picking.click(&mesh, view3d::kNoPick, s.editor, stack).has_value());
  CHECK(resolver.selects == 0);
  // A target: selected in 2D (3D -> 2D), with its caption.
  const auto caption = picking.click(&mesh, 42, s.editor, stack);
  REQUIRE(caption);
  CHECK(*caption == stack.layers()[0].name + " · picked in inv_1 · selected in 2D");
  CHECK(picking.selected_in_2d());
  CHECK(resolver.selects == 1);
  // Isolate selected net: the net's instances, until toggled off.
  CHECK(picking.toggle_isolate_net(&mesh, s.editor));
  CHECK(picking.net_isolated());
  CHECK(picking.highlight(&mesh, s.editor)->ids == std::vector<view3d::PickId>{7, 8});
  CHECK(picking.toggle_isolate_net(&mesh, s.editor));
  CHECK_FALSE(picking.net_isolated());
  // A stale id clears the picked target.
  CHECK_FALSE(picking.click(&mesh, 5, s.editor, stack).has_value());
  CHECK_FALSE(picking.picked().has_value());
}

// Review of PR #86 (finding 3): pick ids are model ordinals, so after a
// rebuild the isolated net is recomputed from the picked target against
// the new model instead of keeping the old model's ids.
TEST_CASE("an isolated net follows a rebuilt model's ids",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  ClientSession s;
  open(s);
  const view3d::LayerStack stack = view3d::layout_stack(s.editor, true);
  const view3d::MeshModel first;
  view3d::MeshModel rebuilt;
  rebuilt.chunks.emplace_back();  // an extra chunk before the net's instances
  struct ModelResolver final : PickResolver {
    const view3d::MeshModel* rebuilt_model = nullptr;
    view3d::PickTarget target;
    std::optional<view3d::PickTarget> resolve(const view3d::MeshModel& /*mesh*/, view3d::PickId /*id*/) override {
      return target;
    }
    bool select(hefesto::editor::EditorState& /*e*/, const view3d::PickTarget& /*t*/) override { return true; }
    view3d::HighlightSet net(const view3d::MeshModel& mesh, const hefesto::editor::EditorState& /*e*/,
                             const view3d::PickTarget& /*seed*/) override {
      return &mesh == rebuilt_model ? view3d::HighlightSet{{17, 18}} : view3d::HighlightSet{{7, 8}};
    }
  } resolver;
  resolver.rebuilt_model = &rebuilt;
  View3dPicking picking{resolver};
  REQUIRE(picking.click(&first, 42, s.editor, stack).has_value());
  REQUIRE(picking.toggle_isolate_net(&first, s.editor));
  CHECK(picking.highlight(&first, s.editor)->ids == std::vector<view3d::PickId>{7, 8});
  picking.model_changed();
  CHECK(picking.net_isolated());
  CHECK(picking.highlight(&rebuilt, s.editor)->ids == std::vector<view3d::PickId>{17, 18});
  REQUIRE(picking.picked().has_value());  // the target is a tile, not an id: kept
  // Toggling off still clears the net.
  CHECK(picking.toggle_isolate_net(&rebuilt, s.editor));
  CHECK_FALSE(picking.net_isolated());
}

TEST_CASE("the pick resolver with a scope maps a picked layer back to its tile type in the rendered cell",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  ClientSession s;
  open(s);
  const view3d::BuildInputs in = build_inputs(s.editor, tab_inputs(s), false);
  const std::shared_ptr<const view3d::LayerStack> stack = in.stack;
  view3d::MeshWorker worker;
  worker.build(in);
  REQUIRE(worker.wait_idle(10000));
  const view3d::MeshHandle mesh = worker.current();
  REQUIRE(mesh != nullptr);
  const view3d::PickId id = view3d::encode_pick(*mesh, view3d::PickRef{0, view3d::PickKind::rect, 0});
  REQUIRE(id != view3d::kNoPick);
  PickResolver resolver;
  // Without a scope: the plain resolve, which cannot map the layer to a type.
  const auto plain = resolver.resolve(*mesh, id);
  REQUIRE(plain);
  CHECK(plain->cell == nullptr);
  // With the drawn stack, the rendered cell and the compat flag: INSPECT's overload.
  const view3d::PickContext scope{stack.get(), s.cell, true};
  resolver.set_scope(scope);
  const auto scoped = resolver.resolve(*mesh, id);
  REQUIRE(scoped);
  CHECK(scoped == view3d::resolve(*mesh, scope, id));
  CHECK(scoped->cell == s.cell);
  CHECK(scoped->type.has_value());
}

// Review of PR #122 (finding 1): the caption said "selected in 2D" and the
// view announced a selection change for every click, although a mask-layer
// target has no tile type and link_to_2d selects nothing.
TEST_CASE("a mask-layer pick leaves the 2D selection unchanged and does not say selected in 2D",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    ClientSession s{compat};
    open(s);
    tcl(s, ".magic3d cif");  // an output style is current: mask-layer mode
    REQUIRE(s.window().mode == view3d::Mode::mask_layer);
    const view3d::BuildInputs in = build_inputs(s.editor, tab_inputs(s), false);
    REQUIRE(in.stack != nullptr);
    view3d::MeshWorker worker;
    worker.build(in);
    REQUIRE(worker.wait_idle(10000));
    const view3d::MeshHandle mesh = worker.current();
    REQUIRE(mesh != nullptr);
    const view3d::PickId id = view3d::encode_pick(*mesh, view3d::PickRef{0, view3d::PickKind::rect, 0});
    REQUIRE(id != view3d::kNoPick);
    PickResolver resolver;
    resolver.set_scope(view3d::PickContext{in.stack.get(), s.cell, compat});
    View3dPicking picking{resolver};
    REQUIRE(s.editor.selection.empty());
    const db::CellDef* root_before = s.editor.selection.root();
    const auto caption = picking.click(mesh.get(), id, s.editor, *in.stack);
    REQUIRE(caption.has_value());
    CHECK(caption->find("picked") != std::string::npos);
    CHECK(caption->find("selected in 2D") == std::string::npos);
    CHECK_FALSE(picking.selected_in_2d());
    CHECK(picking.picked().has_value());
    CHECK(s.editor.selection.empty());
    CHECK(s.editor.selection.root() == root_before);
  }
}

// Review of PR #122 (finding 6): a model of an earlier build, posted after
// a mode, style or compat change, was drawn with the new stack when its
// layer count matched; the view now checks the build it came from.
TEST_CASE("a model of an earlier build is not the current one, even with as many layers",
          "[cap:hefesto-3d-visualization][req:Mesh generation from layout]") {
  view3d::MeshModel stale;
  stale.build_id = 3;
  stale.layer_heights.resize(2);
  view3d::MeshModel fresh = stale;
  fresh.build_id = 4;
  CHECK_FALSE(model_is_current(stale, 4));
  CHECK(model_is_current(fresh, 4));
}

TEST_CASE("the frame's highlight is passed as DrawParams::highlight",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  ClientSession s;
  open(s);
  const view3d::LayerStack stack = view3d::layout_stack(s.editor, true);
  const view3d::HighlightSet set{{1, 2}};
  const View3dOptions options;
  CHECK(draw_params(FrameInputs{&s.window(), &stack, nullptr, &set, &options}).highlight == &set);
}

// --- mesh builds -----------------------------------------------------------------

TEST_CASE("the worker builds the window's mesh under the session's lock; the J1 option needs a full build",
          "[cap:hefesto-3d-visualization][req:Mesh generation from layout]") {
  ClientSession s;
  open(s);
  const view3d::BuildInputs in = build_inputs(s.editor, tab_inputs(s), false);
  CHECK(in.lock == &s.editor.database_lock);
  CHECK(in.cell == s.cell);
  CHECK(in.technology == s.editor.technology.get());
  CHECK(in.clip.area == db::Rect{-1, -1, 101, 51});  // the bounding box grown by 1 (Q-MISC-70)
  CHECK_FALSE(in.clip.cut_box);
  view3d::MeshWorker worker;
  worker.build(in);
  REQUIRE(worker.wait_idle(10000));
  REQUIRE(worker.current() != nullptr);
  CHECK(rectangle_count(*worker.current()) > 0);
  // What decides a full build: the J1 option, the clip area, the stack.
  const BuildKey base = build_key(tab_inputs(s), false);
  CHECK(build_key(tab_inputs(s), false) == base);
  CHECK_FALSE(build_key(tab_inputs(s), true) == base);
  CHECK(base.mask_style == nullptr);
  tcl(s, ".magic3d cutbox 0 0 40 20");
  const BuildKey clipped = build_key(tab_inputs(s), false);
  CHECK_FALSE(clipped == base);
  CHECK(clipped.clipped);
  CHECK(clipped.clip == db::Rect{0, 0, 40, 20});
  s.project.compat.magic_compat = false;  // a stack of the other Q-MISC-72 setting
  CHECK_FALSE(build_key(tab_inputs(s), false) == clipped);
}

TEST_CASE("a layout window's change areas for the rendered cell feed the worker",
          "[cap:hefesto-3d-visualization][req:Mesh generation from layout]") {
  ClientSession s;
  hefesto::view::LayoutWindow window{1, s.cell};
  (void)window.take_redisplay();
  CHECK_FALSE(change_areas(window, s.cell).has_value());  // nothing pending
  window.mark_redisplay(db::Rect{10, 10, 20, 20}, false);
  const auto areas = change_areas(window, s.cell);
  REQUIRE(areas);
  CHECK_FALSE(areas->all);
  REQUIRE(areas->areas.size() == 1);
  CHECK(areas->areas[0] == db::Rect{10, 10, 20, 20});
  db::CellDef other{"other", s.editor.technology->plane_count()};
  CHECK_FALSE(change_areas(window, &other).has_value());  // another cell: not this window's root
  window.mark_redisplay_all();
  CHECK(change_areas(window, s.cell)->all);
}

// --- the board look and ghosted layers (Q-MISC-84, Q-MISC-85) ---------------------

namespace {

/// The fixture's technology with a well plane (nwell) and a via contact
/// between metal1 and metal2, so the classifier has conducting planes.
std::string ghost_tech() {
  std::string text{view3d::test::kTech};
  const auto replace = [&text](std::string_view from, std::string_view to) {
    const std::size_t at = text.find(from);
    REQUIRE(at != std::string::npos);
    text.replace(at, from.size(), to);
  };
  replace("planes\n    active,a\n", "planes\n    well,w\n    active,a\n");
  replace("types\n    active  polysilicon,poly\n",
          "types\n    well  nwell\n    active  polysilicon,poly\n    active  polycontact,pc\n    metal1  via1\n");
  replace("contact\nend\n", "contact\n    pc poly metal1\n    via1 metal1 metal2\nend\n");
  return text;
}

/// nwell, poly, metal1, via1 and metal2 bound to styles and painted on c3d.
void paint_ghost(ClientSession& s) {
  bind_styles(s);
  auto& types = s.editor.styles->types.styles_of_type;
  types[*s.editor.technology->find_type("nwell").id] = {hefesto::display::kFixedStyleCount + 5};
  types[*s.editor.technology->find_type("via1").id] = {hefesto::display::kFixedStyleCount + 22};
  s.paint("nwell", db::Rect{-10, -10, 110, 60});
  s.paint("via1", db::Rect{30, 20, 40, 30});
}

/// The window on c3d (paint_ghost) in layout-layer mode.
void open_ghost(ClientSession& s) {
  paint_ghost(s);
  s.ok("specialopen wind3d c3d");
  s.w3d("cif");
  REQUIRE(s.window().mode == view3d::Mode::layout_layer);
}

/// The panel's rows with the classifier's defaults and `options`' overrides.
std::vector<View3dLayerRow> ghost_panel(ClientSession& s, View3dOptions& options) {
  const view3d::LayerStack stack = view3d::layout_stack(s.editor, s.project.compat.magic_compat);
  const std::vector<bool> ghosted = view3d::ghosted_by_default(stack, *s.editor.technology);
  apply_default_alpha(options, stack, ghosted);
  return layer_rows(stack, s.window(), options.alpha, {}, ghosted);
}

}  // namespace

TEST_CASE("Wells ghosted by default: the nwell row starts at 20 % and conducting rows stay opaque, both modes",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    ClientSession s{compat, ghost_tech()};
    open_ghost(s);
    View3dOptions options;
    const std::vector<View3dLayerRow> rows = ghost_panel(s, options);
    const View3dLayerRow* nwell = find_row(rows, "nwell");
    REQUIRE(nwell != nullptr);
    CHECK(nwell->ghosted);
    CHECK(nwell->alpha == kGhostAlpha);
    for (const char* name : {"polysilicon", "metal1", "via1", "metal2"}) {
      const View3dLayerRow* row = find_row(rows, name);
      REQUIRE(row != nullptr);
      CHECK_FALSE(row->ghosted);
      CHECK(row->alpha == 1.0F);
    }
    // The ghosted alpha reaches the renderer; `see`'s sets are untouched.
    const view3d::LayerStack stack = view3d::layout_stack(s.editor, compat);
    const hefesto::render::DrawParams params =
        draw_params(FrameInputs{&s.window(), &stack, nullptr, nullptr, &options});
    REQUIRE(params.alpha.size() == stack.size());
    CHECK(params.alpha[nwell->layers.front()] == kGhostAlpha);
    CHECK(s.window().visibility == view3d::VisibilitySets{});
  }
}

TEST_CASE("User makes a ghosted layer opaque: the choice survives a rebuild of the stack and see is unaffected",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  ClientSession s{true, ghost_tech()};
  open_ghost(s);
  View3dOptions options;
  const view3d::LayerStack stack = view3d::layout_stack(s.editor, true);
  const View3dLayerRow nwell = *find_row(ghost_panel(s, options), "nwell");
  set_row_alpha(options, nwell, 1.0F, stack.size());
  CHECK(options.alpha_override.at("nwell") == 1.0F);
  // A rebuild (a new stack object, the defaults applied again) keeps it.
  s.paint("metal1", db::Rect{100, 0, 120, 20});
  CHECK(find_row(ghost_panel(s, options), "nwell")->alpha == 1.0F);
  // Hide and Solo still run `see`; the transparency stays.
  tcl(s, see_command(".magic3d", "nwell", false));
  const std::vector<View3dLayerRow> after = ghost_panel(s, options);
  const View3dLayerRow* hidden = find_row(after, "nwell");
  REQUIRE(hidden != nullptr);
  CHECK_FALSE(hidden->visible);
  CHECK(hidden->alpha == 1.0F);
  // A user's 20 % on an opaque layer is kept too.
  set_row_alpha(options, *find_row(ghost_panel(s, options), "metal1"), 0.2F, stack.size());
  CHECK(find_row(ghost_panel(s, options), "metal1")->alpha == 0.2F);
}

TEST_CASE("mask-layer mode draws the mask-layer stack, which ghosts nothing",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  // The P1 tab drew the layout-layer stack in both window modes, so its
  // wells were ghosted in mask-layer mode too; the tab now builds the mask
  // layers there (MASKSRC), and no layer of a mask-layer stack is ghosted.
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    ClientSession s{compat, ghost_tech()};
    paint_ghost(s);
    s.ok("specialopen wind3d c3d");
    REQUIRE(s.window().mode == view3d::Mode::mask_layer);  // an output style is current
    const std::shared_ptr<const view3d::LayerStack> stack = tab_inputs(s).stack;
    REQUIRE(stack != nullptr);
    CHECK(stack->mode() == view3d::Mode::mask_layer);
    const std::vector<bool> ghosted = view3d::ghosted_by_default(*stack, *s.editor.technology);
    View3dOptions options;
    apply_default_alpha(options, *stack, ghosted);
    for (const bool g : ghosted) CHECK_FALSE(g);
    for (const float a : options.alpha) CHECK(a == 1.0F);
  }
}

TEST_CASE("a mask-layer stack (phase 2) has no ghosted defaults",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  std::vector<view3d::StackLayer> masks(2);
  masks[0].name = "NWELL";
  masks[0].mask_layer = 0;
  masks[1].name = "MET1";
  masks[1].mask_layer = 1;
  const view3d::LayerStack stack{view3d::Mode::mask_layer, masks, true, 0.01};
  ClientSession s{true, ghost_tech()};
  View3dOptions options;
  apply_default_alpha(options, stack, view3d::ghosted_by_default(stack, *s.editor.technology));
  CHECK(options.alpha == std::vector<float>{1.0F, 1.0F});
}

TEST_CASE("ghost alphas follow the drawn stack while a new stack is built",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  // Regression: the defaults were applied for the stack being built while
  // the frames and rows still used the drawn stack, whose layer ids differ.
  const auto named = [](const std::vector<std::string>& names) {
    std::vector<view3d::StackLayer> layers(names.size());
    for (std::size_t i = 0; i < names.size(); ++i) layers[i].name = names[i];
    return view3d::LayerStack{view3d::Mode::mask_layer, layers, true, 0.01};
  };
  const view3d::LayerStack first = named({"nwell", "metal1"});
  const view3d::LayerStack second = named({"metal1", "poly", "nwell"});
  View3dOptions options;
  GhostDefaults ghost;
  ghost.building(first, {true, false}, false, options);  // nothing drawn yet: at once
  CHECK(options.alpha == std::vector<float>{kGhostAlpha, 1.0F});
  CHECK(ghost.ghosted() == std::vector<bool>{true, false});
  ghost.drawn(first, options);
  ghost.building(second, {false, false, true}, true, options);  // `first` still drawn
  CHECK(options.alpha == std::vector<float>{kGhostAlpha, 1.0F});
  CHECK(ghost.ghosted() == std::vector<bool>{true, false});
  ghost.drawn(second, options);
  CHECK(options.alpha == std::vector<float>{1.0F, 1.0F, kGhostAlpha});
  CHECK(ghost.ghosted() == std::vector<bool>{false, false, true});
  ghost.clear();
  CHECK(ghost.ghosted().empty());
}

TEST_CASE("ghosted rows announce their transparency to screen readers",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  ClientSession s{true, ghost_tech()};
  open_ghost(s);
  View3dOptions options;
  const std::vector<View3dLayerRow> rows = ghost_panel(s, options);
  const View3dLayerRow& nwell = *find_row(rows, "nwell");
  CHECK(row_accessible_name(nwell).find(", shown, ghosted, 20 percent opaque") != std::string::npos);
  CHECK(alpha_button_name(nwell) == "Transparency of nwell, 20 percent, ghosted by default");
  const View3dLayerRow& metal1 = *find_row(rows, "metal1");
  CHECK(row_accessible_name(metal1).find("percent") == std::string::npos);
  CHECK(alpha_button_name(metal1) == "Transparency of metal1, 100 percent");
}

TEST_CASE("Background from the theme: the frame clears to the canvas token in both themes",
          "[cap:view-3d][req:Viewing transform and shading]") {
  ClientSession s;
  open(s);
  const view3d::LayerStack stack = view3d::layout_stack(s.editor, true);
  const View3dOptions options;
  for (const ThemeMode mode : {ThemeMode::dark, ThemeMode::light}) {
    const Rgba& canvas = theme_tokens(mode).canvas;
    const std::array<float, 3> expected{canvas.r, canvas.g, canvas.b};
    CHECK(view3d_background(mode) == expected);
    FrameInputs in{&s.window(), &stack, nullptr, nullptr, &options};
    in.background = view3d_background(mode);
    const hefesto::render::DrawParams params = draw_params(in);
    REQUIRE(params.background.has_value());
    CHECK(*params.background == expected);
  }
}

namespace {

/// The desktop frame of the open window and the face factors the
/// renderer's board light gives it (top, -x side, -y side, bottom).
struct BoardFrame {
  hefesto::render::DrawParams params;
  std::array<float, 4> factors{};
};
BoardFrame board_frame(ClientSession& s, const view3d::LayerStack& stack, const View3dOptions& options) {
  FrameInputs in{&s.window(), &stack, nullptr, nullptr, &options};
  in.background = view3d_background(ThemeMode::dark);
  BoardFrame f{draw_params(in), {}};
  const std::array<float, 3> light = hefesto::render::board_light(s.window().view.view_z);
  const std::array<std::array<float, 3>, 4> normals{{{0, 0, 1}, {-1, 0, 0}, {0, -1, 0}, {0, 0, -1}}};
  for (std::size_t i = 0; i < normals.size(); ++i) {
    f.factors[i] = hefesto::render::light_intensity(f.params.lighting, light, normals[i]);
  }
  return f;
}

/// The board look's per-face rule (view-3d "Viewing transform and shading"):
/// tops at the largest factor, each side at least 0.15 below it and the two
/// sides distinct, bottoms at the ambient, the canvas background.
void check_board_look(const BoardFrame& f) {
  REQUIRE(f.params.background.has_value());
  CHECK(*f.params.background == view3d_background(ThemeMode::dark));
  CHECK(f.factors[0] == 1.0F);
  CHECK(f.factors[1] <= f.factors[0] - 0.15F);
  CHECK(f.factors[2] <= f.factors[0] - 0.15F);
  CHECK(f.factors[1] != f.factors[2]);
  CHECK(f.factors[3] == hefesto::render::kBoardAmbient);
}

}  // namespace

// render::Lighting has only the board value since round 4, so no mode can
// select Magic's lighting; these check that each mode's desktop frame gets
// the board's face factors and the theme background, and that the two
// modes' frames match.
TEST_CASE("Board look with magic-compat ON: per-face board shading and the canvas background",
          "[cap:view-3d][req:Viewing transform and shading]") {
  ClientSession s{true};
  open(s);
  tcl(s, preset_command(".magic3d", view3d::Preset::isometric));
  const view3d::LayerStack stack = *tab_inputs(s).stack;
  REQUIRE(stack.magic_compat());
  const View3dOptions options;
  check_board_look(board_frame(s, stack, options));
}

TEST_CASE("Board look with magic-compat OFF: the same frame as with it ON",
          "[cap:view-3d][req:Viewing transform and shading]") {
  ClientSession on{true};
  ClientSession off{false};
  open(on);
  open(off);
  tcl(on, preset_command(".magic3d", view3d::Preset::isometric));
  tcl(off, preset_command(".magic3d", view3d::Preset::isometric));
  const view3d::LayerStack on_stack = *tab_inputs(on).stack;
  const view3d::LayerStack off_stack = *tab_inputs(off).stack;
  REQUIRE_FALSE(off_stack.magic_compat());
  const View3dOptions options;
  const BoardFrame a = board_frame(on, on_stack, options);
  const BoardFrame b = board_frame(off, off_stack, options);
  check_board_look(b);
  CHECK(a.factors == b.factors);
  CHECK(a.params.background == b.params.background);
  CHECK(a.params.lighting == b.params.lighting);
  CHECK(a.params.xy_scale == b.params.xy_scale);
}

namespace {

/// The mesh of the open window, built as the tab builds it.
struct DrawnMesh {
  std::shared_ptr<const view3d::LayerStack> stack;
  view3d::MeshHandle mesh;
};
DrawnMesh build_mesh(ClientSession& s) {
  DrawnMesh d;
  view3d::BuildInputs in = build_inputs(s.editor, tab_inputs(s), false);
  d.stack = in.stack;
  view3d::MeshWorker worker;
  worker.build(std::move(in));
  REQUIRE(worker.wait_idle(10000));
  d.mesh = worker.current();
  REQUIRE(d.mesh != nullptr);
  return d;
}

CameraFrame frame_of(ClientSession& s, const DrawnMesh& d) {
  return CameraFrame{&s.window(), d.mesh.get(), d.stack.get(), {}, 800, 600};
}

/// Opens c3d through `render3d`, as the 3D tab and Options > 3D Display do.
void open_from_desktop(ClientSession& s) {
  bind_styles(s);
  CHECK(s.value("magic::render3d c3d").empty());
  REQUIRE(s.window().toolkit_path == view3d::kRender3dToolkitPath);
}

void check_isometric(const view3d::ViewState& v) {
  const view3d::Angles iso = view3d::preset(view3d::Preset::isometric);
  CHECK(v.view_x == iso.x);
  CHECK(v.view_y == iso.y);
  CHECK(v.view_z == iso.z);
}

}  // namespace

TEST_CASE("Isometric default from above: a window the desktop opens gets the framed isometric preset at s_z = 1",
          "[cap:view-3d][req:Default view]") {
  ClientSession s;
  open_from_desktop(s);
  s.w3d("cif");
  REQUIRE(s.window().mode == view3d::Mode::layout_layer);
  const DrawnMesh d = build_mesh(s);
  const CameraFrame frame = frame_of(s, d);
  const std::vector<std::string> lines = default_camera_commands(frame);
  REQUIRE(lines.size() == 3);
  CHECK(lines[0].rfind(".render.magic view ", 0) == 0);
  CHECK(lines[1].rfind(".render.magic scroll ", 0) == 0);
  CHECK(lines[2].rfind(".render.magic zoom ", 0) == 0);
  // What frame_view gives for the drawn layers at the board z scale.
  view3d::ViewState expected = s.window().view;
  const view3d::Angles iso = view3d::preset(view3d::Preset::isometric);
  expected.view_x = iso.x;
  expected.view_y = iso.y;
  expected.view_z = iso.z;
  expected.scale_z = kBoardScaleZ;
  const view3d::Extent3 box = stack_extent(d.mesh->region, *d.stack, layers_present(*d.mesh, d.stack->size()));
  expected = view3d::frame_view(expected, box, frame.width_px, frame.height_px);
  for (const std::string& line : lines) tcl(s, line);
  // `view`, `scroll` and `zoom` report what the user sees.
  check_isometric(s.window().view);
  CHECK(s.window().view.view_x != 0.0F);  // tilted, not the top view
  CHECK(s.window().view.scale_z == kBoardScaleZ);
  CHECK(s.window().view.scale_xy == expected.scale_xy);
  CHECK(s.window().view.trans_x == expected.trans_x);
  CHECK(s.window().view.trans_z == expected.trans_z);
}

TEST_CASE("Isometric default in mask-layer mode keeps the heights in proportion: s_z = f",
          "[cap:view-3d][req:Default view]") {
  // Regression: the opening camera set s_z = 1 in mask-layer mode, where x
  // and y are drawn scaled by f, so the stack was drawn f times flatter
  // than in layout-layer mode (sky130A opens in mask-layer mode). With
  // magic-compat OFF the heights are converted to internal units, so f is
  // the whole board scale (round 6: ON also divides by µm per unit, below).
  ClientSession s{false};
  open_from_desktop(s);
  REQUIRE(s.window().mode == view3d::Mode::mask_layer);
  const float f = s.window().applied_factor;
  REQUIRE(f > 1.0F);
  CHECK(board_scale_z(s.window()) == kBoardScaleZ * f);
  const DrawnMesh d = build_mesh(s);
  for (const std::string& line : default_camera_commands(frame_of(s, d))) tcl(s, line);
  check_isometric(s.window().view);
  CHECK(s.window().view.scale_z == kBoardScaleZ * f);
  view3d::WindowState layout = s.window();
  layout.mode = view3d::Mode::layout_layer;
  CHECK(board_scale_z(layout) == kBoardScaleZ);
}

namespace {

/// MET1's displayed bottom and top (its draw height and thickness times
/// s_z): the fixture's one mask layer with a `render` height.
std::pair<double, double> drawn_z(const DrawnMesh& d, float scale_z) {
  const auto s = static_cast<double>(scale_z);
  for (view3d::LayerId id = 0; id < d.stack->size(); ++id) {
    if (d.stack->layers()[id].name != "MET1") continue;
    const view3d::DrawHeight h = d.stack->draw_height(id);
    REQUIRE(h.height > 0.0F);
    return {static_cast<double>(h.height) * s, static_cast<double>(h.height + h.thickness) * s};
  }
  FAIL("no MET1 in the mask-layer stack");
  return {};
}

/// Opens c3d from the desktop in mask-layer mode, builds its mesh and runs
/// the default camera; returns the mesh.
DrawnMesh open_mask_board(ClientSession& s) {
  open_from_desktop(s);
  REQUIRE(s.window().mode == view3d::Mode::mask_layer);
  // MET1's `render` height in the metal1 style the fixture binds (the
  // tech file names a style this headless session does not have).
  s.w3d("render MET1 1.376 0.36 " +
        std::to_string(view3d::render_style_position(hefesto::display::kFixedStyleCount + 20)));
  DrawnMesh d = build_mesh(s);
  REQUIRE(d.stack->mode() == view3d::Mode::mask_layer);
  for (const std::string& line : default_camera_commands(frame_of(s, d))) tcl(s, line);
  check_isometric(s.window().view);
  return d;
}

}  // namespace

TEST_CASE("Mask-layer board view in proportion with magic-compat ON",
          "[cap:view-3d][req:Viewing transform and shading]") {
  // Task 17.2 (approved 2026-11-26). With magic-compat ON the mask-layer
  // heights are the `render` values as stored (µm, Q-MISC-72) while x and y
  // are in mask units, so s_z = f drew sky130A's stack almost flat. The
  // desktop tab's opening s_z is also divided by µm per internal unit.
  ClientSession on{true};
  const DrawnMesh d_on = open_mask_board(on);
  const float f = on.window().applied_factor;
  const double microns = d_on.stack->microns_per_unit();
  REQUIRE(f > 1.0F);
  REQUIRE(microns > 0.0);
  REQUIRE(microns != 1.0);
  const float expected = static_cast<float>(static_cast<double>(kBoardScaleZ * f) / microns);
  CHECK(board_scale_z(on.window(), *d_on.stack) == expected);
  CHECK(on.window().view.scale_z == Catch::Approx(expected).epsilon(1e-6));  // `zoom` reports it
  CHECK(on.window().view.scale_z != Catch::Approx(kBoardScaleZ * f));     // not the round-5 value
  // The drawn stack's heights are those of the magic-compat OFF picture.
  ClientSession off{false};
  const DrawnMesh d_off = open_mask_board(off);
  const auto [on_z0, on_z1] = drawn_z(d_on, on.window().view.scale_z);
  const auto [off_z0, off_z1] = drawn_z(d_off, off.window().view.scale_z);
  REQUIRE(off_z1 - off_z0 > 0.0);
  CHECK(on_z1 - on_z0 == Catch::Approx(off_z1 - off_z0).epsilon(1e-4));
  CHECK(on_z1 == Catch::Approx(off_z1).epsilon(1e-4));
  // MET1 (1.376 µm up, 0.36 µm thick) is drawn at its µm values in mask units,
  // so the height-to-width ratio is the OFF picture's, and physical.
  const double mask_unit_um = microns / static_cast<double>(f);
  CHECK(on_z0 * mask_unit_um == Catch::Approx(1.376).epsilon(1e-4));
  CHECK(on_z1 * mask_unit_um == Catch::Approx(1.736).epsilon(1e-4));
  CHECK(off_z0 * mask_unit_um == Catch::Approx(1.376).epsilon(1e-4));
  // Magic's own s_z is untouched: `defaults` returns to 25 x f.
  tcl(on, ".render.magic defaults");
  CHECK(on.window().view.scale_z == Catch::Approx(25.0F * f));
}

TEST_CASE("Mask-layer board view with magic-compat OFF",
          "[cap:view-3d][req:Viewing transform and shading]") {
  // OFF converts the heights to internal units already: s_z stays f.
  ClientSession off{false};
  const DrawnMesh d = open_mask_board(off);
  const float f = off.window().applied_factor;
  CHECK(board_scale_z(off.window(), *d.stack) == kBoardScaleZ * f);
  CHECK(off.window().view.scale_z == kBoardScaleZ * f);
  // Layout-layer mode keeps s_z = 1 in both settings.
  for (const bool compat : {true, false}) {
    ClientSession s{compat};
    open_from_desktop(s);
    s.w3d("cif");
    REQUIRE(s.window().mode == view3d::Mode::layout_layer);
    const DrawnMesh layout = build_mesh(s);
    CHECK(board_scale_z(s.window(), *layout.stack) == kBoardScaleZ);
  }
}

// Regression: an output style whose µm per unit is zero or not finite gave
// a NaN or infinite s_z (and a `zoom` with it) with magic-compat ON.
TEST_CASE("the mask-layer board z scale ignores a µm per unit that is zero or not finite",
          "[cap:view-3d][req:Viewing transform and shading]") {
  view3d::WindowState window;
  window.mode = view3d::Mode::mask_layer;
  window.applied_factor = 10.0F;
  view3d::StackLayer met1;
  met1.name = "MET1";
  met1.height = 1.38F;
  met1.thickness = 0.36F;
  met1.source = view3d::ValueSource::render;
  for (const double microns : {0.0, -0.1, std::nan(""), std::numeric_limits<double>::infinity(), 1.0e-300}) {
    INFO("microns per unit " << microns);
    const view3d::LayerStack stack{view3d::Mode::mask_layer, {met1}, true, microns};
    const float z = board_scale_z(window, stack);
    CHECK(std::isfinite(z));
    CHECK(z == kBoardScaleZ * 10.0F);
  }
  const view3d::LayerStack good{view3d::Mode::mask_layer, {met1}, true, 0.1};
  CHECK(board_scale_z(window, good) == Catch::Approx(100.0F));
  // A layout-layer window keeps kBoardScaleZ whatever stack it is given.
  const view3d::WindowState layout;
  CHECK(board_scale_z(layout, good) == kBoardScaleZ);
}

TEST_CASE("Magic's z scale unchanged outside the desktop tab in mask-layer mode",
          "[cap:view-3d][req:Viewing transform and shading]") {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    // A window opened by specialopen keeps Magic's s_z = 25 x f.
    ClientSession s{compat};
    bind_styles(s);
    s.ok("specialopen wind3d c3d");
    REQUIRE(s.window().mode == view3d::Mode::mask_layer);
    const float f = s.window().applied_factor;
    const DrawnMesh d = build_mesh(s);
    CHECK(default_camera_commands(frame_of(s, d)).empty());
    CHECK(s.window().view.scale_z == Catch::Approx(25.0F * f));
    // `defaults` in a desktop-opened window returns to Magic's value.
    ClientSession desk{compat};
    const DrawnMesh dd = open_mask_board(desk);
    REQUIRE(desk.window().view.scale_z == Catch::Approx(board_scale_z(desk.window(), *dd.stack)));
    tcl(desk, ".render.magic defaults");
    CHECK(desk.window().view.scale_z == Catch::Approx(25.0F * f));
  }
}

TEST_CASE("the default camera applies once per opened window",
          "[cap:view-3d][req:Default view]") {
  ClientSession s;
  open_from_desktop(s);
  DefaultCameraLatch latch;
  REQUIRE(latch.take(true));
  // A later sync keeps the user's camera.
  tcl(s, ".render.magic view 10 0 20");
  CHECK_FALSE(latch.take(true));
  CHECK(s.window().view.view_x == 10.0F);
  // closewindow re-arms it: a reopened window gets the default again.
  tcl(s, close_command(".render.magic"));
  CHECK_FALSE(latch.take(s.editor.view3d.has_window()));
  open_from_desktop(s);
  CHECK(latch.take(true));
}

TEST_CASE("presets frame the drawn layers: view, scroll and zoom report frame_view's camera",
          "[cap:view-3d][req:Viewing transform and shading]") {
  ClientSession s;
  open(s);
  const view3d::BuildInputs in = build_inputs(s.editor, tab_inputs(s), false);
  const std::shared_ptr<const view3d::LayerStack> shared = in.stack;
  const view3d::LayerStack& stack = *shared;
  view3d::MeshWorker worker;
  worker.build(in);
  REQUIRE(worker.wait_idle(10000));
  REQUIRE(worker.current() != nullptr);
  const view3d::MeshModel& mesh = *worker.current();
  const std::vector<bool> present = layers_present(mesh, stack.size());
  // Only metal1 and metal2 are painted: poly is not framed.
  const view3d::Extent3 box = stack_extent(mesh.region, stack, present);
  const view3d::DrawHeight m1 = stack.draw_height(*stack.find(*s.editor.technology->find_type("metal1").id,
                                                              hefesto::display::kFixedStyleCount + 20));
  const view3d::DrawHeight m2 = stack.draw_height(*stack.find(*s.editor.technology->find_type("metal2").id,
                                                              hefesto::display::kFixedStyleCount + 21));
  CHECK(box.z0 == std::min(static_cast<double>(m1.height), static_cast<double>(m2.height)));
  CHECK(box.z1 == std::max(static_cast<double>(m1.height) + static_cast<double>(m1.thickness),
                           static_cast<double>(m2.height) + static_cast<double>(m2.thickness)));
  CHECK(box.x0 == -1.0);
  CHECK(box.x1 == 101.0);
  view3d::ViewState camera = s.window().view;
  const view3d::Angles iso = view3d::preset(view3d::Preset::isometric);
  camera.view_x = iso.x;
  camera.view_y = iso.y;
  camera.view_z = iso.z;
  camera.scale_z = kBoardScaleZ;
  const view3d::ViewState framed = view3d::frame_view(camera, box, 800, 600);
  for (const std::string& line : camera_commands(".magic3d", framed)) tcl(s, line);
  CHECK(s.window().view.view_x == framed.view_x);
  CHECK(s.window().view.view_z == framed.view_z);
  CHECK(s.window().view.trans_x == framed.trans_x);
  CHECK(s.window().view.trans_z == framed.trans_z);
  CHECK(s.window().view.scale_xy == framed.scale_xy);
  CHECK(s.window().view.scale_z == kBoardScaleZ);
}

TEST_CASE("a script-opened window keeps the top-down default view outside the desktop tab",
          "[cap:view-3d][req:Default view]") {
  // Regression: the tab applied the isometric camera to any window, also
  // one a script opened with `specialopen wind3d`.
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    ClientSession s{compat};
    open(s);  // specialopen wind3d c3d: the default path .magic3d
    CHECK_FALSE(desktop_opened(s.window()));
    const DrawnMesh d = build_mesh(s);
    REQUIRE(frame_ready(frame_of(s, d)));
    CHECK(default_camera_commands(frame_of(s, d)).empty());
    CHECK(s.window().view.view_x == 0.0F);
    CHECK(s.window().view.view_y == 0.0F);
    CHECK(s.window().view.view_z == 0.0F);
    // The presets still frame it when the user asks.
    CHECK(preset_camera_commands(frame_of(s, d), view3d::Preset::front).size() == 3);
  }
}

TEST_CASE("the axis gizmo follows the view's rotation",
          "[cap:view-3d][req:Viewing transform and shading]") {
  const auto near = [](float a, float b) { return std::abs(a - b) < 1e-4F; };
  view3d::ViewState top;  // (0, 0, 0): x right, y up, z toward the viewer
  const std::array<AxisArrow, 3> t = axis_gizmo(top);
  CHECK(t[0].name == 'x');
  CHECK((near(t[0].dx, 1.0F) && near(t[0].dy, 0.0F)));
  CHECK((near(t[1].dx, 0.0F) && near(t[1].dy, -1.0F)));
  CHECK((near(t[2].dx, 0.0F) && near(t[2].dy, 0.0F)));
  // Scale and translation do not change it.
  view3d::ViewState scaled = top;
  scaled.scale_xy = 0.01F;
  scaled.trans_x = 500.0F;
  CHECK((near(axis_gizmo(scaled)[0].dx, 1.0F) && near(axis_gizmo(scaled)[1].dy, -1.0F)));
  // The isometric preset is seen from above: z points up the screen and x
  // and y spread to either side.
  view3d::ViewState iso;
  const view3d::Angles a = view3d::preset(view3d::Preset::isometric);
  iso.view_x = a.x;
  iso.view_y = a.y;
  iso.view_z = a.z;
  const std::array<AxisArrow, 3> g = axis_gizmo(iso);
  CHECK(g[2].dy < -0.5F);
  CHECK(std::abs(g[2].dx) < 1e-3F);
  CHECK(g[0].dx * g[1].dx < 0.0F);
}

TEST_CASE("the mesh status and the frame-time readout",
          "[cap:hefesto-design-system][req:Screen patterns follow the reference mockups]") {
  CHECK(grouped(1248) == "1,248");
  CHECK(grouped(1004944) == "1,004,944");
  CHECK(grouped(12) == "12");
  CHECK(mesh_status_text(MeshStatus{}) == "No mesh");
  CHECK(mesh_status_text(MeshStatus{true, 0.42, 0, false}) == "Building mesh · 42 %");
  CHECK(mesh_status_text(MeshStatus{false, 1.0, 1248, true}) == "Mesh ready · 1,248 rectangles");
  CHECK(mesh_status_text(MeshStatus{false, 1.0, 1, true}) == "Mesh ready · 1 rectangle");
  CHECK(mesh_status_text(MeshStatus{false, 1.0, 1248, true, true}) ==
        "Mesh ready · 1,248 rectangles · net overlay cut at 65,536 boxes");
  FrameTimer timer;
  CHECK(timer.text() == "—");
  timer.add(10.0);
  timer.add(30.0);
  CHECK(timer.average_ms() == 20.0);
  CHECK(timer.text() == "20.0 ms · 50 fps");
  for (int i = 0; i < 40; ++i) timer.add(5.0);
  CHECK(timer.samples() == FrameTimer::kWindow);
  CHECK(timer.average_ms() == 5.0);
}

// --- round 5: controls, layout at 1280 px, P2 actions (tasks 9.6, 11.5) ------------

namespace {

const View3dControl kAllControls[] = {
    View3dControl::cross_section, View3dControl::export_model,    View3dControl::orthographic,
    View3dControl::perspective,   View3dControl::isometric,       View3dControl::top,
    View3dControl::front,         View3dControl::side,            View3dControl::substrate,
    View3dControl::isolate_net,   View3dControl::span_connected_layers, View3dControl::frame_time,
    View3dControl::close_view,    View3dControl::show_all_layers, View3dControl::mask_layers,
    View3dControl::layout_layers, View3dControl::level_down,      View3dControl::level_up,
    View3dControl::cut_box,       View3dControl::separate_window};
static_assert(std::size(kAllControls) == kView3dControlCount);

bool ends_with(const std::string& s, std::string_view tail) {
  return s.size() >= tail.size() && s.compare(s.size() - tail.size(), tail.size(), tail) == 0;
}

/// Two mask layers with `render` heights in µm (mask-layer mode: physical = as
/// stored) and one with no height.
view3d::LayerStack two_layer_stack() {
  view3d::StackLayer poly;
  poly.name = "POLY";
  poly.height = 0.33F;
  poly.thickness = 0.18F;
  poly.source = view3d::ValueSource::render;
  view3d::StackLayer met1;
  met1.name = "MET1";
  met1.height = 1.38F;
  met1.thickness = 0.36F;
  met1.source = view3d::ValueSource::render;
  view3d::StackLayer flat;
  flat.name = "NOHEIGHT";
  return view3d::LayerStack{view3d::Mode::mask_layer, {poly, met1, flat}, true, 0.01};
}

}  // namespace

TEST_CASE("every 3D tab control has a screen-reader name and toggles announce their state",
          "[cap:hefesto-app-ux][req:Accessibility and localization]") {
  for (const bool on : {false, true}) {
    View3dControlState s;
    s.window_open = true;
    s.mask_mode = on;
    s.cut_box = on;
    s.perspective = on;
    s.span_connected_layers = on;
    s.frame_time = on;
    s.picked = true;
    s.net_isolated = on;
    s.section_on = on;
    s.substrate_on = on;
    s.substrate_available = true;
    s.export_available = true;
    s.separate_window = on;
    s.separate_window_available = true;
    for (const View3dControl c : kAllControls) {
      const View3dControlView v = control_view(c, s);
      INFO("control " << static_cast<int>(c) << " label " << v.label);
      CHECK_FALSE(v.label.empty());
      CHECK_FALSE(v.accessible_name.empty());
      CHECK_FALSE(v.tooltip.empty());
      if (v.on) {
        CHECK(v.accessible_name == view3d_toggle_name(v.label, *v.on));
      } else {
        CHECK_FALSE((ends_with(v.accessible_name, ", on") || ends_with(v.accessible_name, ", off")));
      }
    }
  }
  View3dControlState s;
  s.window_open = true;
  s.section_on = true;
  CHECK(control_view(View3dControl::cross_section, s).accessible_name == "Cross-section, on");
  CHECK(control_view(View3dControl::level_down, s).accessible_name == "Level down");  // the label is "−"
  CHECK(control_view(View3dControl::level_up, s).accessible_name == "Level up");
  CHECK(control_view(View3dControl::layout_layers, s).accessible_name == "Layout layers, on");
  CHECK(control_view(View3dControl::mask_layers, s).accessible_name == "Mask layers, off");
  CHECK(level_text(2) == "Level 2");
}

TEST_CASE("controls are disabled, and exposed so, when they cannot act",
          "[cap:hefesto-app-ux][req:Accessibility and localization]") {
  const View3dControlState closed;  // no window
  for (const View3dControl c : {View3dControl::cross_section, View3dControl::export_model, View3dControl::isometric,
                                View3dControl::side, View3dControl::close_view, View3dControl::cut_box,
                                View3dControl::level_up, View3dControl::mask_layers}) {
    CHECK_FALSE(control_view(c, closed).enabled);
  }
  View3dControlState open;
  open.window_open = true;
  CHECK_FALSE(control_view(View3dControl::export_model, open).enabled);  // export3d not registered
  open.export_available = true;
  CHECK(control_view(View3dControl::export_model, open).enabled);
  CHECK_FALSE(control_view(View3dControl::isolate_net, open).enabled);  // nothing picked
  // Without the renderer's substrate slab the toggle is off and disabled.
  CHECK_FALSE(control_view(View3dControl::substrate, open).enabled);
  CHECK(control_view(View3dControl::substrate, open).accessible_name == "Substrate, off");
  open.substrate_available = true;
  CHECK(control_view(View3dControl::substrate, open).accessible_name == "Substrate, on");  // default on
  open.visibility_editable = false;
  CHECK_FALSE(control_view(View3dControl::show_all_layers, open).enabled);
}

// Regression (round-4 Linux X11 capture at 1280 x 800, also seen on macOS):
// the four presets in one row ran past the side panel ("Side" clipped), and
// the toolbar strip was wider than the view (Cut box and the status cut off).
TEST_CASE("the side panel's button grid and the floating toolbar fit a 1280-px-wide window",
          "[cap:hefesto-design-system][req:Screen patterns follow the reference mockups]") {
  // Side panel: two columns, as the board's camera grid.
  constexpr float kGap = 6.0F;
  const float cell = grid_cell_width(side_content_width(), 2, kGap);
  CHECK(2.0F * cell + kGap <= side_content_width());
  // Widths measured in the round-4 1280 x 800 captures (logical px): the
  // four presets in one row with 4 px gaps took 264 px of the 248 available.
  CHECK(86.0F + 52.0F + 61.0F + 53.0F + 3.0F * 4.0F > side_content_width());
  for (const float label : {86.0F, 52.0F, 61.0F, 53.0F, 100.0F /* Orthographic */, 105.0F /* Close 3D view */}) {
    CHECK(label <= cell);
  }
  // Toolbar groups (mode pair, level stepper, cut box, status), measured in
  // the same captures; the 3D view of a 1280-px window is 430 px wide.
  const std::vector<float> groups{218.0F, 130.0F, 80.0F, 214.0F};
  constexpr float kStageAt1280 = 430.0F;
  const float available = kStageAt1280 - 2.0F * kView3dToolbarMargin;
  CHECK(218.0F + 130.0F + 80.0F + 214.0F + 3.0F * kView3dToolbarSpacing > available);  // one strip did not fit
  const std::vector<std::size_t> rows = flow_rows(groups, available, kView3dToolbarSpacing);
  CHECK(flow_width(groups, rows, kView3dToolbarSpacing) <= available);
  CHECK(rows == std::vector<std::size_t>{0, 0, 1, 1});
  // One row at 1600 px (the view is about 750 px wide).
  CHECK(flow_rows(groups, 750.0F - 2.0F * kView3dToolbarMargin, kView3dToolbarSpacing) ==
        std::vector<std::size_t>{0, 0, 0, 0});
  // A group wider than the view takes a row of its own.
  CHECK(flow_rows(std::vector<float>{50.0F, 500.0F, 50.0F}, 300.0F, 8.0F) == std::vector<std::size_t>{0, 1, 2});
  CHECK(flow_rows(std::vector<float>{}, 300.0F, 8.0F).empty());
}

TEST_CASE("Export glTF asks for a file and runs export3d on the window",
          "[cap:hefesto-3d-visualization][req:3D export]") {
  view3d::WindowState window;
  window.cell = "inv_1";
  const hefesto::platform::FilePickerRequest request = export_request(window);
  CHECK(request.mode == hefesto::platform::FilePickerRequest::Mode::save);
  CHECK(request.initial_file == "inv_1.gltf");
  REQUIRE(request.file_types.size() == 3);
  CHECK(request.file_types[0].second == "*.gltf");
  CHECK(request.file_types[1].second == "*.glb");
  CHECK(request.file_types[2].second == "*.stl");
  CHECK(export_command(".render.magic", "/tmp/inv.glb", true) == ".render.magic export3d /tmp/inv.glb");
  CHECK(export_command(".render.magic", "/tmp/inv.glb", false) == "export3d /tmp/inv.glb");
  // A path with spaces or Tcl characters stays one word.
  CHECK(export_command(".render.magic", "/tmp/my cells/inv [1].gltf", true) ==
        ".render.magic export3d {/tmp/my cells/inv [1].gltf}");
  // The picker answers through the shell's plumbing (platform::FilePicker).
  hefesto::platform::ScriptedFilePicker picker;
  picker.push_answer(hefesto::platform::Path{"/tmp/out.stl"});
  const auto file = picker.pick(request);
  REQUIRE(file);
  CHECK(export_command(".render.magic", file->string(), true) == ".render.magic export3d /tmp/out.stl");
}

TEST_CASE("the cut line follows the layout box's long axis and two clicks make an axis-aligned line",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  const view3d::Segment wide = box_cut_line(db::Rect{0, 0, 100, 40});
  CHECK(wide.a == db::Point{0, 20});
  CHECK(wide.b == db::Point{100, 20});
  const view3d::Segment tall = box_cut_line(db::Rect{-10, -30, 10, 70});
  CHECK(tall.a == db::Point{0, -30});
  CHECK(tall.b == db::Point{0, 70});
  const view3d::Segment line = axis_aligned_line(db::Point{5, 5}, db::Point{60, 12});
  CHECK(line.a == db::Point{5, 5});
  CHECK(line.b == db::Point{60, 5});
  CHECK(axis_aligned_line(db::Point{5, 5}, db::Point{8, -40}).b == db::Point{5, -40});
}

TEST_CASE("the cross-section cuts the layout box in the rendered cell, else the cell",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  ClientSession s;
  open(s);
  REQUIRE(s.editor.box);  // the fixture boxes c3d
  const std::optional<db::Rect> boxed = section_area(s.editor, s.window());
  REQUIRE(boxed);
  CHECK(*boxed == *s.editor.box);
  s.editor.box.reset();
  s.window().cut_box.reset();
  const std::optional<db::Rect> whole = section_area(s.editor, s.window());
  REQUIRE(whole);
  CHECK(*whole == s.editor.cells.find(s.window().cell)->bbox());
}

TEST_CASE("Cross-section: the section panel draws each interval from bottom to top in microns",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  const view3d::LayerStack stack = two_layer_stack();
  view3d::CrossSection cs;
  cs.intervals = {{0, 0.5, 1.0, 0.33, 0.51}, {1, 0.0, 2.0, 1.38, 1.74}, {0, 1.5, 2.0, 0.33, 0.51}};
  cs.no_height = {2};
  const SectionPanel panel = section_panel(cs, stack, 2.0, 200.0F, 87.0F);
  REQUIRE(panel.bars.size() == 3);
  // x: 100 px per µm; y: 87 px for the highest top, 1.74 µm (50 px per µm).
  CHECK(panel.bars[0].layer == 0);
  CHECK(panel.bars[0].x == Catch::Approx(50.0F));
  CHECK(panel.bars[0].w == Catch::Approx(50.0F));
  CHECK(panel.bars[0].h == Catch::Approx(0.18F * 50.0F).margin(1e-3));
  CHECK(panel.bars[0].y + panel.bars[0].h == Catch::Approx(87.0F - 0.33F * 50.0F).margin(1e-3));
  CHECK(panel.bars[1].y == Catch::Approx(0.0F).margin(1e-3));  // metal1's top is the panel's top
  CHECK(panel.no_height == std::vector<std::string>{"NOHEIGHT"});
  CHECK(panel.summary == "A–A′ 2.00 µm · 2 layers");
  CHECK(panel.accessible_name ==
        "Cross-section A–A′, 2.00 µm long; POLY 0.33–0.51 µm, 2 intervals; MET1 1.38–1.74 µm, 1 interval; "
        "no height: NOHEIGHT");
  // A hidden layer is left out of the panel.
  const SectionPanel hidden = section_panel(cs, stack, 2.0, 200.0F, 87.0F, {false, true, false});
  CHECK(hidden.bars.size() == 2);
  CHECK(hidden.top_um == Catch::Approx(0.51));
  // Nothing crosses the line and no µm scale.
  const SectionPanel empty = section_panel(view3d::CrossSection{}, stack, 0.0, 200.0F, 87.0F);
  CHECK(empty.bars.empty());
  CHECK(empty.summary == "A–A′ no µm scale · 0 layers");
  CHECK(empty.accessible_name == "Cross-section A–A′, length unknown, no layer crosses the line");
}

TEST_CASE("the cut line's clipping plane keeps the side away from the isometric viewer",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  const hefesto::render::SectionPlane along_x = section_clip_plane(box_cut_line(db::Rect{0, 0, 100, 40}));
  CHECK(along_x.axis == hefesto::render::SectionPlane::Axis::y);
  CHECK(along_x.position == 20.0);
  CHECK(along_x.keep_greater);
  const hefesto::render::SectionPlane along_y = section_clip_plane(box_cut_line(db::Rect{-10, -30, 10, 70}));
  CHECK(along_y.axis == hefesto::render::SectionPlane::Axis::x);
  CHECK(along_y.position == 0.0);
  CHECK(along_y.keep_greater);
}

TEST_CASE("a ground point in mask-layer mode is divided back to root coordinates",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  CHECK(ground_to_root(db::Point{100, -40}, 1.0F) == db::Point{100, -40});
  CHECK(ground_to_root(db::Point{100, -40}, 10.0F) == db::Point{10, -4});
  CHECK(ground_to_root(db::Point{100, -40}, 0.0F) == db::Point{100, -40});  // not a valid factor: unchanged
}

TEST_CASE("Cross-section on the tab's mesh: the panel shows the layers the line crosses",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  // A real section (view3d::section, SECTION) of a one-layer model.
  view3d::StackLayer met1;
  met1.name = "MET1";
  met1.height = 1.38F;
  met1.thickness = 0.36F;
  met1.source = view3d::ValueSource::render;
  const view3d::LayerStack stack{view3d::Mode::mask_layer, {met1}, true, 0.01};
  view3d::MeshModel mesh;
  mesh.region = db::Rect{0, 0, 200, 100};
  view3d::Chunk chunk;
  chunk.area = mesh.region;
  chunk.rects.push_back(view3d::RectInstance{50.0F, 0.0F, 150.0F, 100.0F, 0});
  mesh.chunks.push_back(chunk);
  const view3d::Segment line = box_cut_line(mesh.region);
  const view3d::CrossSection cs = view3d::section(mesh, stack, line);
  REQUIRE(cs.intervals.size() == 1);
  const SectionPanel panel = section_panel(cs, stack, cs.length_um, 200.0F, 60.0F);
  REQUIRE(panel.bars.size() == 1);
  CHECK(panel.bars[0].x == Catch::Approx(50.0F).margin(1e-3));
  CHECK(panel.bars[0].w == Catch::Approx(100.0F).margin(1e-3));
  CHECK(panel.summary == "A–A′ 2.00 µm · 1 layer");
}

// --- round 6: export formats, row text, separate window (tasks 9.6, 11.5) -----------

TEST_CASE("Export offers glTF, GLB and STL per layer or merged as export3d's -format and -merged",
          "[cap:hefesto-3d-visualization][req:3D export]") {
  view3d::WindowState window;
  window.cell = "inv_1";
  REQUIRE(kView3dExportFormats.size() == 4);
  struct Expected {
    View3dExportFormat format;
    const char* file;
    const char* pattern;
    const char* command;
  };
  const Expected expected[] = {
      {View3dExportFormat::gltf, "inv_1.gltf", "*.gltf", ".render.magic export3d /tmp/inv.gltf -format gltf"},
      {View3dExportFormat::glb, "inv_1.glb", "*.glb", ".render.magic export3d /tmp/inv.gltf -format glb"},
      {View3dExportFormat::stl_per_layer, "inv_1.stl", "*.stl", ".render.magic export3d /tmp/inv.gltf -format stl"},
      {View3dExportFormat::stl_merged, "inv_1.stl", "*.stl",
       ".render.magic export3d /tmp/inv.gltf -format stl -merged"},
  };
  for (const Expected& e : expected) {
    INFO(export_format_label(e.format));
    CHECK_FALSE(export_format_label(e.format).empty());
    const hefesto::platform::FilePickerRequest request = export_request(window, e.format);
    CHECK(request.mode == hefesto::platform::FilePickerRequest::Mode::save);
    CHECK(request.initial_file == e.file);
    REQUIRE(request.file_types.size() == 1);
    CHECK(request.file_types[0].second == e.pattern);
    // The format is explicit, so the file's own extension does not choose it.
    CHECK(export_command(".render.magic", "/tmp/inv.gltf", true, e.format) == e.command);
  }
  CHECK(export_format_label(View3dExportFormat::stl_merged) != export_format_label(View3dExportFormat::stl_per_layer));
  CHECK(export_command(".render.magic", "/tmp/my cells/a.stl", false, View3dExportFormat::stl_merged) ==
        "export3d {/tmp/my cells/a.stl} -format stl -merged");
}

TEST_CASE("Export from the tab runs export3d with the chosen format and writes it",
          "[cap:hefesto-3d-visualization][req:3D export]") {
  // The command lines the Export menu runs, evaluated in the session
  // (EXPORT's export3d): one merged STL file, and a GLB whatever the name.
  ClientSession s;
  open(s);
  auto& files = s.services.view().files;
  // As the shell runs it (a typed line, not a sandboxed script).
  const auto typed = [&s](const std::string& line) {
    for (const hefesto::cmd::CommandResult& r :
         hefesto::ui::run_command_line(*s.dispatcher, line, hefesto::cmd::Origin::cli)) {
      INFO(line << " -> " << (r.diagnostics.empty() ? std::string{} : r.diagnostics.back().text));
      REQUIRE(r.ok());
    }
  };
  typed(export_command(s.window().toolkit_path, "/t/merged.stl", false, View3dExportFormat::stl_merged));
  CHECK(files.exists("/t/merged.stl"));
  typed(export_command(s.window().toolkit_path, "/t/model.data", false, View3dExportFormat::glb));
  CHECK(files.exists("/t/model.data"));  // an unknown extension, written as GLB
}

TEST_CASE("long layer names are ellipsized to the row and keep their full name for tooltips and screen readers",
          "[cap:hefesto-design-system][req:Screen patterns follow the reference mockups]") {
  // Regression (round-5 1280 x 800 captures): "mrdlcontact" and its µm range
  // were cut off by the row's three buttons.
  const TextMeasure seven_px = [](std::string_view t) {
    // Characters, not bytes (… and µ take two or three bytes).
    float n = 0.0F;
    for (const char c : t) n += ((static_cast<unsigned char>(c) & 0xC0U) == 0x80U) ? 0.0F : 1.0F;
    return 7.0F * n;
  };
  const float width = row_text_width();
  CHECK(width > 0.0F);
  CHECK(width + kView3dRowTextX + 3.0F * (kView3dRowButtonWidth + kView3dRowSpacing) + kView3dScrollBarRoom <=
        side_content_width());
  const std::string name = "mrdlcontact_extended_name";
  REQUIRE(seven_px(name) > width);
  const std::string shown = ellipsize(name, width, seven_px);
  CHECK(seven_px(shown) <= width);
  CHECK(shown.size() < name.size());
  CHECK(shown.substr(shown.size() - 3) == "\u2026");
  CHECK(name.rfind(shown.substr(0, shown.size() - 3), 0) == 0);  // a prefix of the name
  CHECK(ellipsize("met1", width, seven_px) == "met1");            // fits: unchanged
  CHECK(ellipsize("abc", 1.0F, seven_px) == "\u2026");           // nothing fits
  // A multi-byte character is never cut in half.
  CHECK(ellipsize("\u00b5\u00b5\u00b5\u00b5", 7.0F * 3.0F, seven_px) == "\u00b5\u00b5\u2026");
  View3dLayerRow row;
  row.name = name;
  row.range_um = "6.63\u20137.26";
  CHECK(row_tooltip(row) == name + ", 6.63\u20137.26 \u00b5m");
  CHECK(row_accessible_name(row).rfind(name + ", 6.63\u20137.26 \u00b5m", 0) == 0);
}

TEST_CASE("Open in separate window is a toggle, disabled with a reason where the host cannot open one",
          "[cap:hefesto-app-ux][req:Accessibility and localization]") {
  View3dControlState s;
  s.window_open = true;
  View3dControlView v = control_view(View3dControl::separate_window, s);
  CHECK_FALSE(v.enabled);
  CHECK(v.tooltip.find("not available") != std::string::npos);
  s.separate_window_available = true;
  v = control_view(View3dControl::separate_window, s);
  CHECK(v.enabled);
  CHECK(v.accessible_name == "Detach view, off");  // the label fits its grid cell at 1280 px
  s.separate_window = true;
  CHECK(control_view(View3dControl::separate_window, s).accessible_name == "Detach view, on");
  s.window_open = false;
  CHECK_FALSE(control_view(View3dControl::separate_window, s).enabled);
}

// --- round 6: span option as window state, net overlay (tasks 17.3, 10.4) -----------

TEST_CASE("the Span connected layers toggle sets the window's flag, which the build and export3d read",
          "[cap:hefesto-3d-visualization][req:3D export]") {
  // Task 17.3 (decision B17, approved 2026-11-26): the toggle used to set
  // only View3dOptions, so `export3d` from the tab exported unspanned.
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    ClientSession s{compat};
    open_from_desktop(s);
    s.w3d("cif");
    REQUIRE(s.window().mode == view3d::Mode::layout_layer);
    const BuildKey before = build_key(tab_inputs(s), s.window().span_connected_layers);
    REQUIRE_FALSE(s.window().span_connected_layers);
    CHECK(toggle_span_connected_layers(s.editor.view3d, s.window().toolkit_path) == std::optional<bool>{true});
    CHECK(s.window().span_connected_layers);
    // The build key follows it: a full build.
    const view3d::BuildInputs in = tab_inputs(s);
    CHECK(in.span_connected_layers);  // window_build, which export3d's build_scene uses too
    const BuildKey after = build_key(in, s.window().span_connected_layers);
    CHECK_FALSE(after == before);
    CHECK(build_inputs(s.editor, in, after.span_connected_layers).span_connected_layers);
    // export3d (the Export menu's command) builds the window as shown.
    hefesto::diag::NullSink quiet;
    view3d::BuildContext ctx;
    const view3d::Scene scene = view3d::build_scene(s.editor, s.window(), compat, ctx);
    REQUIRE(scene.mesh != nullptr);
    for (const hefesto::cmd::CommandResult& r : hefesto::ui::run_command_line(
             *s.dispatcher, export_command(s.window().toolkit_path, "/t/span.glb", false, View3dExportFormat::glb),
             hefesto::cmd::Origin::cli)) {
      REQUIRE(r.ok());
    }
    CHECK(s.services.view().files.exists("/t/span.glb"));
    // Toggling again turns it off; another path or no window changes nothing.
    CHECK(toggle_span_connected_layers(s.editor.view3d, s.window().toolkit_path) == std::optional<bool>{false});
    CHECK_FALSE(toggle_span_connected_layers(s.editor.view3d, ".other").has_value());
    CHECK_FALSE(s.window().span_connected_layers);
    // The control reads the window's flag.
    View3dControlState state;
    state.window_open = true;
    state.span_connected_layers = true;
    CHECK(control_view(View3dControl::span_connected_layers, state).accessible_name == "Span connected layers, on");
  }
  view3d::Session none;
  CHECK_FALSE(toggle_span_connected_layers(none, ".render.magic").has_value());
}

namespace {

struct TestPrism {
  float x0 = 0.0F;
  float y0 = 0.0F;
  float x1 = 0.0F;
  float y1 = 0.0F;
  float z_bottom = 0.0F;
  float z_top = 0.0F;
};

void check_net_overlay(bool compat) {
  INFO("magic-compat " << compat);
  ClientSession s{compat};
  open_from_desktop(s);
  REQUIRE(s.window().mode == view3d::Mode::mask_layer);
  const DrawnMesh d = build_mesh(s);
  REQUIRE(d.mesh->mode == view3d::Mode::mask_layer);
  const auto f = static_cast<float>(d.mesh->units_per_root);
  REQUIRE(f > 1.0F);
  // Nothing selected: no overlay.
  CHECK(mask_net_overlay(d.mesh.get(), s.editor, s.window(), compat).empty());
  // The user selects the metal1 net in 2D: it is drawn over the mask layers.
  s.ok("select area metal1");
  const view3d::NetOverlay overlay = mask_net_overlay(d.mesh.get(), s.editor, s.window(), compat);
  REQUIRE_FALSE(overlay.empty());
  double x1 = 0.0;
  for (const view3d::NetOverlayPrism& p : overlay.prisms) {
    CHECK(p.z_top >= p.z_bottom);
    x1 = std::max(x1, overlay.origin_x + static_cast<double>(p.x1));
  }
  CHECK(x1 == Catch::Approx(100.0 * static_cast<double>(f)));  // metal1 (0,0)-(100,50) in the mesh's mask units
  // Field by field into the renderer's prism type.
  const std::vector<TestPrism> prisms = overlay_prisms<TestPrism>(overlay);
  REQUIRE(prisms.size() == overlay.prisms.size());
  CHECK(prisms.front().x0 == overlay.prisms.front().x0);
  CHECK(prisms.front().y1 == overlay.prisms.front().y1);
  CHECK(prisms.front().z_top == overlay.prisms.front().z_top);
  // No mesh drawn yet: no overlay.
  CHECK(mask_net_overlay(nullptr, s.editor, s.window(), compat).empty());
  // Layout-layer mode keeps the instance highlight: no overlay, also for
  // the stale mask-layer model still drawn while the new one builds.
  s.w3d("cif");
  REQUIRE(s.window().mode == view3d::Mode::layout_layer);
  CHECK(mask_net_overlay(d.mesh.get(), s.editor, s.window(), compat).empty());
  const DrawnMesh layout = build_mesh(s);
  CHECK(mask_net_overlay(layout.mesh.get(), s.editor, s.window(), compat).empty());
}

}  // namespace

TEST_CASE("Net highlighted over mask-layer geometry with magic-compat ON",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  check_net_overlay(true);
}

TEST_CASE("Net highlighted over mask-layer geometry with magic-compat OFF",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  check_net_overlay(false);
}

namespace {

// A technology whose output style cuts contacts too large for any metal1
// area: generating its CUT layer reports "no room for contacts in area!"
// (MASK-OPER-004), as in CORE's mask_errors_test.cpp.
constexpr std::string_view kGenErrTech = R"(tech
    format 35
    v3derr
end
planes
    metal1,m1
    metal2,m2
end
types
    metal1  metal1,m1
    metal2  metal2,m2
end
styles
    styletype mos
    metal1 20
    metal2 21
end
contact
end
compose
end
connect
    metal1  metal1
    metal2  metal2
end
cifoutput
style gdsii
    scalefactor 10
    layer MET1 m1
        calma 68 20
    layer CUT m1
        squares 0 100000 100
        calma 70 20
    render MET1 metal1 1.0 0.5
end
cifinput
end
drc
end
extract
style default
    lambda 1
    step 100
    sidehalo 0
    planeorder metal1 0
    planeorder metal2 1
    height metal1 0.5 0.3
end
)";

std::size_t no_room_count(const std::vector<hefesto::diag::Diagnostic>& ds) {
  return static_cast<std::size_t>(std::count_if(
      ds.begin(), ds.end(), [](const hefesto::diag::Diagnostic& d) { return d.code == "MASK-OPER-004"; }));
}

/// The steps of the tab's error relay (BuildErrorRelay, as start_build and
/// take_model use it) on the mask-layer window: the MASK-OPER-004 count
/// reported for each step.
struct RelaySteps {
  std::size_t first = 0;         // the first model of a full build
  std::size_t again = 0;         // the same model delivered again
  std::size_t stale = 0;         // a model of an earlier build
  std::size_t same_key = 0;      // a second full build with the same key (the tab's double build on opening)
  std::size_t rebuilt = 0;       // an incremental rebuild of that build
  std::size_t other_key = 0;     // a full build with another key
  std::size_t sinks_after = 0;   // sinks left once idle
};

RelaySteps tab_relay_steps(bool compat) {
  ClientSession s(compat, kGenErrTech);
  s.ok("specialopen wind3d c3d");
  REQUIRE(s.window().mode == view3d::Mode::mask_layer);
  BuildErrorRelay relay;
  view3d::MeshWorker worker;
  std::uint64_t id = 0;
  const auto build = [&](const view3d::BuildInputs& window_inputs) {
    view3d::BuildInputs in = build_inputs(s.editor, window_inputs, false);
    in.build_id = ++id;
    in.max_chunk_tiles = 2;
    relay.attach(in, build_key(window_inputs, false));
    REQUIRE(in.sink != nullptr);  // start_build passes the build its sink
    worker.build(in);
    REQUIRE(worker.wait_idle(20000));
    REQUIRE(worker.current());
    return worker.current();
  };
  RelaySteps out;
  const view3d::MeshHandle one = build(tab_inputs(s));
  out.first = no_room_count(relay.deliver(one.get(), id, true));
  out.again = relay.deliver(one.get(), id, true).size();
  const view3d::MeshHandle two = build(tab_inputs(s));
  out.stale = relay.deliver(one.get(), id, true).size();
  out.same_key = no_room_count(relay.deliver(two.get(), id, true));
  const std::array<hefesto::db::Rect, 1> dirty{hefesto::db::Rect{70, 5, 90, 20}};
  worker.changed(dirty);
  REQUIRE(worker.wait_idle(20000));
  REQUIRE(worker.current() != two);
  out.rebuilt = no_room_count(relay.deliver(worker.current().get(), id, true));
  REQUIRE(s.w3d("cutbox 0 0 60 50").ok());
  const view3d::MeshHandle three = build(tab_inputs(s));
  out.other_key = no_room_count(relay.deliver(three.get(), id, true));
  out.sinks_after = relay.size();
  CHECK(relay.deliver(nullptr, id, true).empty());
  CHECK(s.editor.feedback.size() == 0);  // never as feedback
  return out;
}

}  // namespace

TEST_CASE("the 3D tab reports a mask-layer build's generation errors once with magic-compat ON",
          "[cap:view-3d][req:Rendered geometry]") {
  // Regressions: the tab passed no BuildInputs::sink, so with magic-compat
  // ON the desktop never reported the errors (Q-MISC-89); the tab's second
  // full build on opening (same key) printed every error twice.
  const RelaySteps r = tab_relay_steps(true);
  CHECK(r.first == 1);
  CHECK(r.again == 0);
  CHECK(r.stale == 0);
  CHECK(r.same_key == 0);
  CHECK(r.rebuilt == 1);    // an incremental rebuild is a build: its area's errors once
  CHECK(r.other_key == 1);  // a full build of other inputs reports again
  CHECK(r.sinks_after == 1);
}

TEST_CASE("the 3D tab reports no mask-layer generation errors with magic-compat OFF",
          "[cap:view-3d][req:Rendered geometry]") {
  const RelaySteps r = tab_relay_steps(false);
  CHECK(r.first == 0);
  CHECK(r.same_key == 0);
  CHECK(r.rebuilt == 0);
  CHECK(r.other_key == 0);
}

TEST_CASE("only the viewport that shows the 3D frames takes input",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  // Regression: with "Detach view" on, clicks on the tab's blank stage
  // reached the 3D input handler, which read the pick image at the
  // separate window's pixel and could change the 2D selection.
  CHECK(viewport_takes_input(false, false));       // the tab, nothing detached
  CHECK_FALSE(viewport_takes_input(false, true));  // the tab while detached
  CHECK(viewport_takes_input(true, true));         // the separate window
  CHECK_FALSE(viewport_takes_input(true, false));  // a separate viewport being closed
}

TEST_CASE("Span connected layers needs no new build in mask-layer mode",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  // Regression: the build key held the J1 flag in mask-layer mode, which
  // ignores it, so toggling it regenerated the masks (and, with
  // magic-compat ON, reported their errors again).
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    ClientSession s{compat};
    bind_styles(s);
    s.ok("specialopen wind3d c3d");
    REQUIRE(s.window().mode == view3d::Mode::mask_layer);
    CHECK(build_key(tab_inputs(s), true) == build_key(tab_inputs(s), false));
    s.w3d("cif");
    REQUIRE(s.window().mode == view3d::Mode::layout_layer);
    CHECK_FALSE(build_key(tab_inputs(s), true) == build_key(tab_inputs(s), false));
  }
}

TEST_CASE("the net overlay is searched again only when the selection, the model or the layout changed",
          "[cap:hefesto-3d-visualization][req:Interactive 3D inspection]") {
  // Regression: every command's refresh searched every selected net again
  // on the UI thread (a block's power net: a hang per command).
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    ClientSession s{compat};
    open_from_desktop(s);
    const DrawnMesh d = build_mesh(s);
    NetOverlayCache cache;
    CHECK(cache.overlay(d.mesh.get(), s.editor, s.window(), compat).empty());
    CHECK(cache.computations() == 1);
    s.ok("select area metal1");
    cache.selection_maybe_changed(s.editor.selection);
    const std::size_t prisms = cache.overlay(d.mesh.get(), s.editor, s.window(), compat).prisms.size();
    CHECK(prisms > 0);
    CHECK(cache.computations() == 2);
    // A command that leaves the selection as it was: no new search.
    const std::uint64_t before = selection_fingerprint(s.editor.selection);
    s.ok("select area metal1");
    CHECK(selection_fingerprint(s.editor.selection) == before);
    cache.selection_maybe_changed(s.editor.selection);
    (void)cache.overlay(d.mesh.get(), s.editor, s.window(), compat);
    CHECK(cache.computations() == 2);
    // A new model or a layout change: searched again.
    cache.invalidate();
    CHECK(cache.overlay(d.mesh.get(), s.editor, s.window(), compat).prisms.size() == prisms);
    CHECK(cache.computations() == 3);
    // Nothing selected any more: searched again, empty.
    s.ok("select clear");
    CHECK(selection_fingerprint(s.editor.selection) != before);
    cache.selection_maybe_changed(s.editor.selection);
    CHECK(cache.overlay(d.mesh.get(), s.editor, s.window(), compat).empty());
    CHECK(cache.computations() == 4);
  }
}

// --- overlays (task 15.1, shell part; design D16) ------------------------------------
//
// The overlay controls are native (Magic has no 3D overlays): the view models
// below take no compat flag; the loading tests further down run both modes.

TEST_CASE("Overlay without extraction data: extraction entries disabled with the missing file named",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  OverlaySources none;
  none.cell = "inv_1";
  const std::vector<OverlayEntryView> entries = overlay_entries(none, OverlayKind::none);
  REQUIRE(entries.size() == 7);
  std::vector<std::string> labels;
  for (const OverlayEntryView& e : entries) labels.push_back(std::string{hefesto::view3d::overlay::overlay_label(e.overlay)});
  CHECK(labels == std::vector<std::string>{"None", "Capacitance heat map", "Coupling capacitance",
                                           "Resistance network", "Current density", "IR drop", "Electromigration"});
  CHECK(entries[0].enabled);
  CHECK(entries[0].selected);
  CHECK(entries[0].accessible_name == "None, selected");
  for (std::size_t i = 1; i < entries.size(); ++i) {
    INFO(entries[i].label);
    CHECK_FALSE(entries[i].enabled);
    CHECK_FALSE(entries[i].selected);
  }
  CHECK(entries[1].label == "Capacitance heat map (no .ext)");
  CHECK(entries[1].reason == "no extraction data: inv_1.ext not found; run extract all");
  CHECK(entries[1].accessible_name ==
        "Capacitance heat map, unavailable: no extraction data: inv_1.ext not found; run extract all");
  CHECK(entries[2].reason == entries[1].reason);
  CHECK(entries[3].label == "Resistance network (no .res.ext)");
  CHECK(entries[3].reason == "no resistance network: inv_1.res.ext not found; run extresist");
  CHECK(entries[4].reason == "needs a simulation run (M9)");
  CHECK(entries[5].reason == "needs a reliability run (M9)");
  CHECK(entries[6].reason == "needs a reliability run (M9)");
  // A requested overlay without data falls back to None: nothing else changes.
  CHECK(effective_overlay(OverlayKind::node_capacitance, none) == OverlayKind::none);

  OverlaySources extracted;
  extracted.cell = "inv_1";
  extracted.ext = true;
  const std::vector<OverlayEntryView> after = overlay_entries(extracted, OverlayKind::node_capacitance);
  CHECK(after[1].enabled);
  CHECK(after[1].selected);
  CHECK(after[1].label == "Capacitance heat map");
  CHECK(after[1].accessible_name == "Capacitance heat map, selected");
  CHECK(after[2].enabled);
  CHECK_FALSE(after[3].enabled);  // no .res.ext yet
  CHECK(effective_overlay(OverlayKind::node_capacitance, extracted) == OverlayKind::node_capacitance);
  extracted.res_ext = extracted.simulation = extracted.reliability = true;
  for (const OverlayEntryView& e : overlay_entries(extracted, OverlayKind::none)) CHECK(e.enabled);
  CHECK(overlay_button_label(OverlayKind::node_capacitance) == "Overlay: Capacitance heat map");
  CHECK(overlay_button_name(OverlayKind::none) == "Overlay menu, None");
}

TEST_CASE("Overlay legend shows units and range",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  // The scenario's dataset: shown values from 0.5 to 12 fF.
  namespace ov = hefesto::view3d::overlay;
  ov::Dataset ds;
  ds.name = "Total node capacitance";
  ds.unit = "fF";
  REQUIRE(ov::add_value(ds, "a", 0.5));
  REQUIRE(ov::add_value(ds, "b", 12.0));
  REQUIRE(ov::fit_range(ds));
  ov::Legend legend = ov::make_legend(ds, ov::heat_map(), 5);
  legend.ticks.push_back({40.0, "40.0"});  // outside the range: not placed
  const LegendView v = legend_view(legend);
  CHECK(v.visible);
  CHECK(v.title == "Total node capacitance");
  CHECK(v.unit == "fF");
  CHECK(v.range_text == "0.500 – 12.0 fF");
  REQUIRE(v.stops.size() == ov::heat_map().stops.size());
  CHECK(v.stops.front().t == 0.0F);
  CHECK(v.stops.back().t == 1.0F);
  REQUIRE(v.ticks.size() == 5);  // between 2 and 11 ticks
  CHECK(v.ticks.front().t == Catch::Approx(0.0));
  CHECK(v.ticks.back().t == Catch::Approx(1.0));
  CHECK(v.ticks.front().label == legend.ticks.front().label);
  CHECK(v.notice.empty());
  CHECK(v.accessible_name == "Legend: Total node capacitance in fF, from 0.500 to 12.0 fF");
  // The scene's notice (a cap reached) follows the legend's own.
  CHECK(legend_view(legend, "Overlay cut at 1048576 prisms.").accessible_name ==
        "Legend: Total node capacitance in fF, from 0.500 to 12.0 fF; Overlay cut at 1048576 prisms.");
  // A single value: its tick at the start of the ramp, no division by zero.
  ov::Dataset one;
  one.unit = "fF";
  REQUIRE(ov::add_value(one, "a", 2.0));
  REQUIRE(ov::fit_range(one));
  const LegendView single = legend_view(ov::make_legend(one, ov::heat_map(), 5));
  REQUIRE(single.ticks.size() == 1);
  CHECK(single.ticks[0].t == 0.0F);
}

TEST_CASE("Coupling markers filtered by threshold: the threshold control's steps and text",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  CHECK(threshold_text(0.0) == "All");
  CHECK(threshold_name(0.0) == "Coupling threshold, all markers shown");
  CHECK(step_threshold(0.0, 1) == Catch::Approx(0.01));
  CHECK(step_threshold(0.05, 1) == Catch::Approx(0.1));
  CHECK(step_threshold(0.1, -1) == Catch::Approx(0.05));
  CHECK(step_threshold(0.0, -1) == 0.0);
  CHECK(step_threshold(100.0, 1) == Catch::Approx(100.0));
  CHECK(step_threshold(0.07, -1) == Catch::Approx(0.05));  // between steps: snaps down first
  CHECK(step_threshold(0.07, 1) == Catch::Approx(0.1));
  CHECK(threshold_text(0.1) == "≥ 0.100 fF");
  CHECK(threshold_name(0.1) == "Coupling threshold, 0.100 femtofarads");
  // The scenario's two capacitors at a threshold of 0.1 fF.
  CHECK(passes_threshold(0.2, 0.1));
  CHECK_FALSE(passes_threshold(0.05, 0.1));
  CHECK(passes_threshold(0.05, 0.0));
}

TEST_CASE("Coupling markers filtered by threshold: the threshold and opacity change what the frame draws",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  OverlayControls c;
  c.overlay = OverlayKind::coupling_capacitance;
  const std::vector<double> coupling{0.05, 0.2};  // the scenario's two capacitors, fF
  OverlayDrawState s = overlay_draw_state(c, OverlayKind::coupling_capacitance, coupling);
  CHECK(s.edges == std::vector<std::size_t>{0, 1});  // threshold 0: every marker
  CHECK(s.alpha == Catch::Approx(0.8));
  CHECK_FALSE(s.dim_base);  // markers only, the layers stay as they are
  c.threshold_ff = 0.1;
  s = overlay_draw_state(c, OverlayKind::coupling_capacitance, coupling);
  CHECK(s.edges == std::vector<std::size_t>{1});  // only the 0.2 fF marker
  c.opacity_percent = 30;
  CHECK(overlay_draw_state(c, OverlayKind::coupling_capacitance, coupling).alpha == Catch::Approx(0.3));
  // The threshold does not filter the resistance network's edges.
  CHECK(overlay_draw_state(c, OverlayKind::resistance_network, coupling).edges.size() == 2);
  // The heat map dims the layers under it and draws no edges.
  const OverlayDrawState heat = overlay_draw_state(c, OverlayKind::node_capacitance, coupling);
  CHECK(heat.dim_base);
  CHECK(heat.edges.empty());
  // None: nothing drawn.
  const OverlayDrawState none = overlay_draw_state(c, OverlayKind::none, coupling);
  CHECK(none.alpha == 0.0F);
  CHECK(none.edges.empty());

  // The steppers act only where they apply.
  CHECK_FALSE(threshold_stepper(c, OverlayKind::node_capacitance).up_enabled);
  const OverlayStepperView t = threshold_stepper(c, OverlayKind::coupling_capacitance);
  CHECK(t.up_enabled);
  CHECK(t.down_enabled);
  CHECK(t.value == "≥ 0.100 fF");
  CHECK(t.accessible_name == "Coupling threshold, 0.100 femtofarads");
  const OverlayStepperView o = opacity_stepper(c, OverlayKind::none);
  CHECK_FALSE(o.up_enabled);
  CHECK_FALSE(o.down_enabled);
  CHECK(o.tooltip == "Choose an overlay first");
  c.opacity_percent = 100;
  const OverlayStepperView full = opacity_stepper(c, OverlayKind::node_capacitance);
  CHECK_FALSE(full.up_enabled);
  CHECK(full.down_enabled);
  CHECK(full.accessible_name == "Overlay opacity, 100 percent");
}

TEST_CASE("Overlay legend shows units and range: the painted ramp interpolates the dataset's stops",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  const std::vector<LegendStopView> stops{{0.0F, {0.0F, 0.0F, 1.0F}}, {1.0F, {1.0F, 0.0F, 0.0F}}};
  CHECK(ramp_color(stops, 0.0F) == std::array<float, 3>{0.0F, 0.0F, 1.0F});
  CHECK(ramp_color(stops, 1.0F) == std::array<float, 3>{1.0F, 0.0F, 0.0F});
  CHECK(ramp_color(stops, 0.5F)[0] == Catch::Approx(0.5));
  CHECK(ramp_color(stops, 7.0F) == std::array<float, 3>{1.0F, 0.0F, 0.0F});
  CHECK(ramp_color(stops, std::numeric_limits<float>::quiet_NaN()) == std::array<float, 3>{0.0F, 0.0F, 1.0F});
  CHECK(ramp_color({}, 0.5F) == std::array<float, 3>{0.0F, 0.0F, 0.0F});
}

TEST_CASE("the overlay opacity runs from 0 to 100 percent in steps of 10",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  const OverlayControls c;
  CHECK(c.opacity_percent == 80);
  CHECK(step_opacity(80, 1) == 90);
  CHECK(step_opacity(100, 1) == 100);
  CHECK(step_opacity(0, -1) == 0);
  CHECK(step_opacity(10, -1) == 0);
  CHECK(opacity_text(80) == "80 %");
  CHECK(opacity_name(80) == "Overlay opacity, 80 percent");
  CHECK(opacity_alpha(0) == 0.0F);
  CHECK(opacity_alpha(100) == 1.0F);
  CHECK(opacity_alpha(250) == 1.0F);
}

TEST_CASE("Resistance network edges with values: labels placed only where they fit, without overlap",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  const LabelArea area{0.0F, 0.0F, 200.0F, 100.0F};
  using A = std::array<float, 2>;
  const std::vector<EdgeLabelCandidate> c{
      {A{50.0F, 50.0F}, 40.0F, 16.0F, 10.0},    // 0: overlaps 1, which has the larger value
      {A{60.0F, 52.0F}, 40.0F, 16.0F, 200.0},   // 1: kept
      {A{150.0F, 50.0F}, 40.0F, 16.0F, 5.0},    // 2: kept
      {A{195.0F, 50.0F}, 40.0F, 16.0F, 900.0},  // 3: runs past the right edge
      {std::nullopt, 40.0F, 16.0F, 1000.0},     // 4: behind the camera
      {A{150.0F, 80.0F}, 40.0F, 16.0F, std::numeric_limits<double>::quiet_NaN()},  // 5: NaN sorts as 0
  };
  const std::vector<std::size_t> kept = place_edge_labels(c, area);
  CHECK(kept == std::vector<std::size_t>{1, 2, 5});
  // Never more than kMaxEdgeLabels, however many fit.
  std::vector<EdgeLabelCandidate> many;
  for (int i = 0; i < 1000; ++i) many.push_back({A{static_cast<float>(i) * 10.0F + 5.0F, 5.0F}, 4.0F, 4.0F, 1.0});
  CHECK(place_edge_labels(many, LabelArea{0.0F, 0.0F, 1.0e5F, 10.0F}).size() == kMaxEdgeLabels);
}

// Regression (round 7 CI capture): the legend drew every tick label of a
// five-tick legend, so "0.291 fF", "0.335 fF", ... ran into each other.
TEST_CASE("Overlay legend shows units and range: tick labels that would overlap are not drawn",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  // Five 50 px labels on a 130 px ramp (the capture's case): only the ends fit.
  const std::vector<TickLabelBox> crowded{{0.0F, 50.0F}, {20.0F, 50.0F}, {40.0F, 50.0F}, {60.0F, 50.0F},
                                          {80.0F, 50.0F}};
  CHECK(visible_tick_labels(crowded) == std::vector<bool>{true, false, false, false, true});
  // Room for the middle one: kept, with kTickLabelGap on both sides.
  const std::vector<TickLabelBox> roomy{{0.0F, 40.0F}, {100.0F, 40.0F}, {200.0F, 40.0F}};
  CHECK(visible_tick_labels(roomy) == std::vector<bool>{true, true, true});
  // A middle label kept blocks the next one that runs into it.
  const std::vector<TickLabelBox> run{{0.0F, 20.0F}, {30.0F, 40.0F}, {60.0F, 40.0F}, {140.0F, 20.0F}};
  CHECK(visible_tick_labels(run) == std::vector<bool>{true, true, false, true});
  CHECK(visible_tick_labels({}).empty());
  CHECK(visible_tick_labels(std::vector<TickLabelBox>{{0.0F, 10.0F}}) == std::vector<bool>{true});
}

TEST_CASE("the overlay loader keeps only the latest submission's result",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  std::mutex m;
  std::condition_variable cv;
  bool release = false;
  LatestJob<int> job;
  job.submit(1, [&] {
    std::unique_lock lock(m);
    cv.wait(lock, [&] { return release; });
    return 1;
  });
  job.submit(2, [] { return 2; });  // 1 runs; 2 waits
  job.submit(3, [] { return 3; });  // replaces 2
  {
    const std::lock_guard lock(m);
    release = true;
  }
  cv.notify_all();
  job.wait_idle();
  CHECK(job.take() == std::optional<int>{3});
  CHECK_FALSE(job.take().has_value());  // once
  job.submit(4, [] { return 4; });
  job.wait_idle();
  job.cancel();  // the window closed: the result is dropped
  CHECK_FALSE(job.take().has_value());
}

TEST_CASE("an overlay is loaded again when the cell, a data file's mtime, the mode or the model change",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  const OverlayKey a{OverlayKind::node_capacitance, "inv_1", "/w/inv_1.ext", 100, "", 0, false, 1, true, 0.0,
                     "", 0.0, "", 0};
  OverlayKey b = a;
  CHECK(a == b);
  b.ext_mtime = 101;
  CHECK_FALSE(a == b);
  b = a;
  b.cell = "dfxtp_1";
  CHECK_FALSE(a == b);
  b = a;
  b.mask_mode = true;
  CHECK_FALSE(a == b);
  b = a;
  b.model_build = 2;  // a new model (an edit, a rebuild)
  CHECK_FALSE(a == b);
}

namespace {

namespace ov = hefesto::view3d::overlay;
using Frame = OverlayFrameData<hefesto::render::ColoredPrism, hefesto::render::OverlayEdge>;

// One overlay load of the open window's cell, as the tab submits it.
ov::OverlayScene load_of(ClientSession& s, OverlayKind overlay, double threshold_ff = 0.0) {
  OverlayLoad load;
  load.overlay = overlay;
  load.cell = s.window().cell;
  load.threshold_ff = threshold_ff;
  load.magic_compat = s.project.compat.magic_compat;
  auto mesh = std::make_shared<view3d::MeshModel>();
  mesh->units_per_root = 1;
  load.mesh = mesh;
  load.window = s.window();
  load.editor = &s.editor;
  load.lock = &s.editor.database_lock;
  load.fs = &s.services.view().files;
  hefesto::diag::CollectingSink sink;
  return load_overlay(load, sink);
}

// The fixture cell's `.ext`: metal1 (0,0)-(100,50) and metal2 (20,10)-(60,40),
// not connected, with their capacitance to ground in aF and a coupling cap.
constexpr std::string_view kC3dExt = R"(timestamp 0
version 8.3
tech v3d
style default
scale 1000 1 1
resistclasses 1000
node "m1" 0 1500 1 1 metal1 0 0
node "m2" 0 400 21 11 metal2 0 0
cap "m1" "m2" 250
)";

// A scene of two prisms and three edges at absolute coordinates.
std::shared_ptr<const ov::OverlayScene> synthetic_scene() {
  auto scene = std::make_shared<ov::OverlayScene>();
  scene->prisms.push_back({100.0F, 200.0F, 110.0F, 210.0F, 0.0F, 1.0F, {255, 0, 0}});
  scene->prisms.push_back({120.0F, 205.0F, 130.0F, 215.0F, 1.0F, 2.0F, {0, 0, 255}});
  for (const double v : {0.05, 0.2, 3.0}) {
    ov::OverlayEdge e;
    e.x0 = 100.0F;
    e.y0 = 200.0F;
    e.x1 = 130.0F;
    e.y1 = 215.0F;
    e.value = v;
    e.label = std::to_string(v);
    scene->edges.push_back(e);
  }
  return scene;
}

}  // namespace

TEST_CASE("Capacitance heat map: an extracted cell's nets drawn as heat prisms, magic-compat ON and OFF",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    ClientSession s(compat);
    open(s);
    auto& files = s.services.view().files;
    // Before extraction: the entry names the missing file, the load says why.
    OverlayFiles found = find_overlay_files(files, s.editor.search_paths, s.editor.path_variables, "c3d");
    CHECK_FALSE(found.ext.has_value());
    CHECK_FALSE(overlay_sources("c3d", found).ext);
    // The fixture's session has no layout window to run `extract all` in:
    // c3d.ext as the extractor writes it, one node on each metal (the
    // window test extracts a sky130 cell for real).
    REQUIRE(files.write_atomic("c3d.ext", kC3dExt).ok());
    found = find_overlay_files(files, s.editor.search_paths, s.editor.path_variables, "c3d");
    REQUIRE(found.ext.has_value());
    CHECK_FALSE(found.res_ext.has_value());
    const OverlaySources sources = overlay_sources("c3d", found);
    CHECK(sources.ext);
    CHECK(effective_overlay(OverlayKind::node_capacitance, sources) == OverlayKind::node_capacitance);
    CHECK(effective_overlay(OverlayKind::resistance_network, sources) == OverlayKind::none);

    const ov::OverlayScene scene = load_of(s, OverlayKind::node_capacitance);
    CHECK_FALSE(scene.prisms.empty());  // the metal1 and metal2 nets
    CHECK(scene.edges.empty());
    const LegendView legend = legend_view(scene.legend, scene.notice);
    CHECK(legend.unit == "fF");
    CHECK(legend.title == "Total node capacitance");
    CHECK_FALSE(legend.stops.empty());
    // Each net's `.ext` total: 0.4 + 0.25 and 1.5 + 0.25 fF.
    CHECK(scene.legend.min == Catch::Approx(0.65));
    CHECK(scene.legend.max == Catch::Approx(1.75));
    // Coupling capacitance: one marker of 0.25 fF, hidden at 0.5 fF.
    const ov::OverlayScene coupling = load_of(s, OverlayKind::coupling_capacitance);
    REQUIRE(coupling.edges.size() == 1);
    CHECK(coupling.edges[0].value == Catch::Approx(0.25));
    CHECK(load_of(s, OverlayKind::coupling_capacitance, 0.5).edges.empty());

    // The frame: prisms copied field by field, the layers dimmed, alpha = opacity.
    Frame frame;
    frame.set_scene(std::make_shared<const ov::OverlayScene>(scene), OverlayKind::node_capacitance);
    hefesto::render::DrawParams params;
    OverlayControls controls;
    controls.overlay = OverlayKind::node_capacitance;
    REQUIRE(frame.apply(params, OverlayKind::node_capacitance, controls));
    REQUIRE(params.heat_prisms.size() == scene.prisms.size());
    const std::array<double, 2> origin = scene_origin(scene);
    CHECK(params.overlay_origin == origin);
    CHECK(params.heat_prisms[0].x0 == Catch::Approx(static_cast<double>(scene.prisms[0].x0) - origin[0]));
    CHECK(params.heat_prisms[0].z_top == scene.prisms[0].z_top);
    CHECK(params.heat_prisms[0].rgb == scene.prisms[0].rgb);
    CHECK(params.heat_alpha == Catch::Approx(0.8));
    CHECK(params.dim_base);
    CHECK(params.overlay_edges.empty());
  }
}

TEST_CASE("Overlay without extraction data: the load of a missing file gives an empty scene with the reason",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    ClientSession s(compat);
    open(s);
    for (const OverlayKind kind : {OverlayKind::node_capacitance, OverlayKind::resistance_network}) {
      const ov::OverlayScene scene = load_of(s, kind);
      CHECK(scene.prisms.empty());
      CHECK(scene.edges.empty());
      CHECK_FALSE(scene.notice.empty());
    }
    // The field datasets without an M9 source.
    const ov::OverlayScene field = load_of(s, OverlayKind::current_density);
    CHECK(field.prisms.empty());
    CHECK(field.notice.find("M9") != std::string::npos);
    // Nothing to draw: the frame leaves DrawParams alone.
    Frame frame;
    frame.set_scene(std::make_shared<const ov::OverlayScene>(field), OverlayKind::current_density);
    hefesto::render::DrawParams params;
    CHECK_FALSE(frame.apply(params, OverlayKind::none, OverlayControls{}));
    CHECK(params.heat_prisms.empty());
    CHECK_FALSE(params.dim_base);
  }
}

TEST_CASE("Coupling markers filtered by threshold: the threshold and opacity reach DrawParams",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  Frame frame;
  frame.set_scene(synthetic_scene(), OverlayKind::coupling_capacitance);
  OverlayControls c;
  c.overlay = OverlayKind::coupling_capacitance;
  hefesto::render::DrawParams params;
  REQUIRE(frame.apply(params, OverlayKind::coupling_capacitance, c));
  CHECK(params.overlay_edges.size() == 3);
  CHECK(params.heat_prisms.empty());  // markers only
  CHECK_FALSE(params.dim_base);
  CHECK(params.overlay_edges[0].x0 == Catch::Approx(0.0));  // relative to the scene's corner
  CHECK(params.overlay_edges[0].y1 == Catch::Approx(15.0));
  c.threshold_ff = 0.1;
  REQUIRE(frame.apply(params, OverlayKind::coupling_capacitance, c));
  CHECK(params.overlay_edges.size() == 2);
  CHECK(frame.shown_edges() == std::vector<std::size_t>{1, 2});
  c.opacity_percent = 0;  // hidden: edges carry no alpha
  REQUIRE(frame.apply(params, OverlayKind::coupling_capacitance, c));
  CHECK(params.overlay_edges.empty());
  CHECK(params.heat_alpha == 0.0F);
  // A load of another overlay is not drawn while it is not the one shown.
  hefesto::render::DrawParams other;
  CHECK_FALSE(frame.apply(other, OverlayKind::node_capacitance, c));
  CHECK(other.overlay_edges.empty());
}

TEST_CASE("Resistance network edges with values: every edge drawn, labels of the shown edges",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  Frame frame;
  frame.set_scene(synthetic_scene(), OverlayKind::resistance_network);
  OverlayControls c;
  c.overlay = OverlayKind::resistance_network;
  c.threshold_ff = 50.0;  // the coupling threshold does not apply
  hefesto::render::DrawParams params;
  // A net overlay in the frame: its origin is shared.
  const std::vector<hefesto::render::OverlayPrism> net(1);
  params.net_overlay = net;
  params.overlay_origin = {90.0, 190.0};
  REQUIRE(frame.apply(params, OverlayKind::resistance_network, c));
  CHECK(params.overlay_origin == std::array<double, 2>{90.0, 190.0});
  REQUIRE(params.overlay_edges.size() == 3);
  CHECK(params.overlay_edges[0].x0 == Catch::Approx(10.0));
  CHECK(frame.shown_edges() == std::vector<std::size_t>{0, 1, 2});
  CHECK(frame.origin() == std::array<double, 2>{90.0, 190.0});
  CHECK(params.heat_prisms.empty());
}

// Regression (round 7 review): the em.ratio legend spread three band colours
// evenly over the data's range and the ramp blended them, so a dataset from 0
// to 0.5 showed red at 0.5 while every prism was neutral.
TEST_CASE("Field dataset shown unrecomputed: the em.ratio legend shows the prisms' band colours",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  const auto to_float = [](const ov::Rgb& c) {
    return std::array<float, 3>{static_cast<float>(c[0]) / 255.0F, static_cast<float>(c[1]) / 255.0F,
                                static_cast<float>(c[2]) / 255.0F};
  };
  for (const std::vector<double>& values : {std::vector<double>{0.0, 0.5}, std::vector<double>{0.2, 0.9, 1.6}}) {
    ov::FieldSet set;
    set.quantity = ov::FieldQuantity::em_ratio;
    for (const double v : values) set.samples.push_back({hefesto::db::Rect{0, 0, 1, 1}, std::nullopt, "w", v});
    // field_scene's legend (no technology: no prisms, the legend only).
    hefesto::editor::EditorState none;
    const ov::Legend legend = ov::field_scene(hefesto::view3d::MeshModel{}, none, hefesto::view3d::WindowState{}, set).legend;
    const LegendView v = legend_view(legend);
    REQUIRE_FALSE(v.ticks.empty());
    for (std::size_t i = 0; i < v.ticks.size(); ++i) {
      INFO("tick " << legend.ticks[i].value);
      const std::array<float, 3> shown = ramp_color(v.stops, v.ticks[i].t);
      const std::array<float, 3> want = to_float(ov::ratio_color(legend.ticks[i].value, set.warn_ratio));
      for (std::size_t k = 0; k < 3; ++k) CHECK(shown[k] == Catch::Approx(want[k]).margin(1.0e-6));
    }
  }
}

// Regression (round 7 review): a scene without data showed "0.00 – 0.00 fF"
// next to "No extraction data".
TEST_CASE("Overlay without extraction data: the legend shows no range",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  const ov::OverlayScene scene = ov::missing_data_scene(OverlayKind::node_capacitance, "No extraction data.");
  const LegendView v = legend_view(scene.legend, scene.notice);
  CHECK(v.visible);
  CHECK(v.range_text.empty());
  CHECK(v.ticks.empty());
  CHECK(v.notice == "No extraction data.");
  CHECK(v.accessible_name == "Legend: Capacitance heat map in fF; No extraction data.");
}

// Regression (round 7 review): the value labels were drawn at 0 % opacity,
// where no edge is drawn.
TEST_CASE("Resistance network edges with values: no labels at 0 percent opacity",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  OverlayControls c;
  c.overlay = OverlayKind::resistance_network;
  CHECK(edge_labels_drawn(OverlayKind::resistance_network, true, c));
  CHECK_FALSE(edge_labels_drawn(OverlayKind::resistance_network, false, c));
  CHECK_FALSE(edge_labels_drawn(OverlayKind::coupling_capacitance, true, c));
  c.opacity_percent = 0;
  CHECK_FALSE(edge_labels_drawn(OverlayKind::resistance_network, true, c));
  c.opacity_percent = 10;
  CHECK(edge_labels_drawn(OverlayKind::resistance_network, true, c));
}

// Regression (round 7 review): every repaint measured and projected every
// shown edge and sorted them all (E7 capped only the labels placed).
TEST_CASE("Resistance network edges with values: only the largest values are label candidates",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  const std::vector<double> values{1.0, -9.0, 3.0, std::numeric_limits<double>::quiet_NaN(), 9.0, 2.0};
  CHECK(label_candidates(values, 3) == std::vector<std::size_t>{1, 4, 2});  // |-9| = |9|: lower index first
  CHECK(label_candidates(values, 100) == std::vector<std::size_t>{1, 4, 2, 5, 0, 3});
  CHECK(label_candidates({}, 3).empty());
  std::vector<double> many(1u << 20, 1.0);
  many[777777] = 5.0;
  const std::vector<std::size_t> picked = label_candidates(many);
  REQUIRE(picked.size() == kMaxEdgeLabelCandidates);
  CHECK(picked.front() == 777777);
  CHECK(picked[1] == 0);
}

// Regression (round 7 review): the capture checked only the prism count, so
// prisms drawn far above the cell (mask-layer mode, magic-compat ON) passed.
TEST_CASE("Capacitance heat map: the capture's check that the prisms lie on the drawn layers",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  const std::vector<hefesto::view3d::DrawHeight> heights{{0.0F, 0.0F}, {0.5F, 0.2F}, {1.0F, 0.4F}};
  const auto prism = [](float bottom, float top) { return ov::ColoredPrism{0.0F, 0.0F, 1.0F, 1.0F, bottom, top, {}}; };
  CHECK(prisms_within_layers(std::vector<ov::ColoredPrism>{prism(0.5F, 0.7F), prism(1.0F, 1.4F)}, heights));
  CHECK(prisms_within_layers(std::vector<ov::ColoredPrism>{prism(0.3F, 1.6F)}, heights));  // within the slack
  CHECK_FALSE(prisms_within_layers(std::vector<ov::ColoredPrism>{prism(100.0F, 140.0F)}, heights));
  CHECK(prisms_within_layers({}, heights));
  CHECK_FALSE(prisms_within_layers(std::vector<ov::ColoredPrism>{prism(0.5F, 0.7F)}, {}));
}

// --- task 15.4: field overlays bound through a FieldSource ---------------------------

namespace {

constexpr std::string_view kRun = "20261130-101500-inv_tb-tt";

/// A fake M9 source: the quantities it lists, each loaded as two samples on
/// the fixture cell's metal (or a failure with `error`).
class FakeFieldSource final : public ov::FieldSource {
 public:
  explicit FakeFieldSource(std::vector<ov::FieldQuantity> listed, std::string error = {})
      : listed_(std::move(listed)), error_(std::move(error)) {}

  [[nodiscard]] std::vector<ov::FieldQuantity> quantities() const override { return listed_; }

  [[nodiscard]] hefesto::diag::Outcome<ov::FieldSet> load(ov::FieldQuantity q) const override {
    if (!error_.empty()) {
      hefesto::diag::Diagnostic d;
      d.code = "VIEW3D-OVERLAY-005";
      d.severity = hefesto::diag::Severity::warning;
      d.text = error_;
      return d;
    }
    ov::FieldSet set;
    set.quantity = q;
    set.run_id = std::string{kRun};
    set.qualifier = q == ov::FieldQuantity::current_density ? "approximate" : "estimated";
    set.unit = q == ov::FieldQuantity::current_density ? "mA/um" : "";  // as M9 gives it, else the default
    const bool ratio = q == ov::FieldQuantity::em_ratio;
    set.samples = {{db::Rect{0, 0, 50, 50}, std::nullopt, "w1", ratio ? 0.5 : 0.125},
                   {db::Rect{50, 0, 100, 50}, std::nullopt, "w2", ratio ? 1.25 : 3.456789}};
    return set;
  }

 private:
  std::vector<ov::FieldQuantity> listed_;
  std::string error_;
};

/// A source whose load throws (an allocation failure in M9's reader).
class ThrowingFieldSource final : public ov::FieldSource {
 public:
  [[nodiscard]] std::vector<ov::FieldQuantity> quantities() const override {
    return {ov::FieldQuantity::current_density};
  }
  [[nodiscard]] hefesto::diag::Outcome<ov::FieldSet> load(ov::FieldQuantity /*q*/) const override {
    throw std::bad_alloc();
  }
};

// One field load of the open window's cell from `source`, as the tab submits it.
ov::OverlayScene load_field(ClientSession& s, OverlayKind overlay, std::shared_ptr<const ov::FieldSource> source,
                            std::optional<ov::FieldQuantity> quantity = std::nullopt) {
  OverlayLoad load;
  load.overlay = overlay;
  load.cell = s.window().cell;
  load.magic_compat = s.project.compat.magic_compat;
  auto mesh = std::make_shared<view3d::MeshModel>();
  mesh->units_per_root = 1;
  load.mesh = mesh;
  load.window = s.window();
  load.editor = &s.editor;
  load.lock = &s.editor.database_lock;
  load.fs = &s.services.view().files;
  load.fields = std::move(source);
  load.quantity = quantity;
  hefesto::diag::CollectingSink sink;
  return load_overlay(load, sink);
}

/// Restores the product's factory when a test that set its own ends.
struct FactoryGuard {
  FactoryGuard() = default;
  FactoryGuard(const FactoryGuard&) = delete;
  FactoryGuard& operator=(const FactoryGuard&) = delete;
  ~FactoryGuard() { set_field_source_factory(nullptr); }
};

}  // namespace

TEST_CASE("Field overlays: the entries are enabled exactly for the quantities the source lists",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  using Q = ov::FieldQuantity;
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    ClientSession s(compat);
    open(s);
    const FactoryGuard guard;
    FieldSourceContext context;
    context.cell = s.window().cell;
    context.magic_compat = compat;
    context.editor = &s.editor;
    // Without a finished run the product's factory binds nothing: the entries name the missing run.
    CHECK(field_source_factory()(context) == nullptr);
    CHECK(default_field_source(context) == nullptr);
    const OverlaySources none = overlay_sources("c3d", OverlayFiles{}, nullptr);
    CHECK(none.fields.empty());
    std::vector<OverlayEntryView> entries = overlay_entries(none, OverlayKind::none);
    CHECK_FALSE(entries[4].enabled);
    CHECK(entries[4].reason == "needs a simulation run (M9)");
    CHECK(entries[4].label == "Current density (needs simulation (M9))");
    CHECK_FALSE(entries[5].enabled);
    CHECK_FALSE(entries[6].enabled);
    CHECK(effective_overlay(OverlayKind::current_density, none) == OverlayKind::none);

    // A factory that binds a current-density source.
    set_field_source_factory([](const FieldSourceContext&) -> std::shared_ptr<const ov::FieldSource> {
      return std::make_shared<FakeFieldSource>(std::vector<Q>{Q::current_density});
    });
    const std::shared_ptr<const ov::FieldSource> current = field_source_factory()(context);
    REQUIRE(current != nullptr);
    const OverlaySources cd = overlay_sources("c3d", OverlayFiles{}, current.get());
    CHECK(cd.fields == std::vector<Q>{Q::current_density});
    entries = overlay_entries(cd, OverlayKind::current_density);
    CHECK(entries[4].enabled);
    CHECK(entries[4].selected);
    CHECK(entries[4].label == "Current density");
    CHECK_FALSE(entries[5].enabled);
    CHECK(entries[5].reason == "needs a reliability run (M9)");
    CHECK_FALSE(entries[6].enabled);
    CHECK_FALSE(entries[1].enabled);  // the extraction entries still follow the files
    CHECK(effective_overlay(OverlayKind::current_density, cd) == OverlayKind::current_density);

    // A reliability source: IR drop and Electromigration, not Current density.
    const FakeFieldSource reliability({Q::ir_drop, Q::em_ratio});
    const OverlaySources rel = overlay_sources("c3d", OverlayFiles{}, &reliability);
    entries = overlay_entries(rel, OverlayKind::none);
    CHECK_FALSE(entries[4].enabled);
    CHECK(entries[4].reason == "needs a simulation run (M9)");
    CHECK(entries[5].enabled);
    CHECK(entries[6].enabled);
    CHECK(effective_overlay(OverlayKind::current_density, rel) == OverlayKind::none);

    // An empty function restores the product's factory.
    set_field_source_factory(nullptr);
    CHECK(field_source_factory()(context) == nullptr);
  }
}

TEST_CASE("Field overlays: the legend shows the FieldSet's own values, unit and range unchanged",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  using Q = ov::FieldQuantity;
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    ClientSession s(compat);
    open(s);
    const auto source = std::make_shared<FakeFieldSource>(std::vector<Q>{Q::current_density});
    const ov::OverlayScene scene = load_field(s, OverlayKind::current_density, source);
    CHECK(scene.kind == OverlayKind::current_density);
    CHECK(scene.prisms.size() == 2);
    REQUIRE(scene.dataset.values.size() == 2);
    CHECK(scene.dataset.values[1].value == 3.456789);  // as given, not rounded or rescaled
    const LegendView v = overlay_legend_view(scene);
    CHECK(v.visible);
    CHECK(v.title == "current.density");
    CHECK(v.unit == "mA/um");  // the unit as M9 gives it
    CHECK(v.range_text == "0.125 – 3.46 mA/um");
    CHECK(v.source == "Run " + std::string{kRun} + ", approximate");
    CHECK(v.notice.find("Run ") == std::string::npos);  // on the source line, not twice
    CHECK(v.accessible_name ==
          "Legend: current.density in mA/um, from 0.125 to 3.46 mA/um; Run " + std::string{kRun} + ", approximate");

    // The frame draws the scene's prisms with the scene's colours.
    Frame frame;
    frame.set_scene(std::make_shared<const ov::OverlayScene>(scene), OverlayKind::current_density);
    hefesto::render::DrawParams params;
    OverlayControls controls;
    controls.overlay = OverlayKind::current_density;
    REQUIRE(frame.apply(params, OverlayKind::current_density, controls));
    REQUIRE(params.heat_prisms.size() == 2);
    CHECK(params.heat_prisms[1].rgb == scene.prisms[1].rgb);
    CHECK(params.dim_base);

    // Electromigration: em.ratio by default with its band legend; the
    // default units when M9 gives none.
    const auto em = std::make_shared<FakeFieldSource>(std::vector<Q>{Q::ir_drop, Q::em_density, Q::em_ratio});
    const ov::OverlayScene ratio = load_field(s, OverlayKind::electromigration, em);
    CHECK(ratio.dataset.name == "em.ratio");
    CHECK(ratio.dataset.unit.empty());
    const LegendView rv = overlay_legend_view(ratio);
    CHECK(rv.title == "em.ratio");
    CHECK(rv.source == "Run " + std::string{kRun} + ", estimated");
    CHECK(rv.notice.find("r_warn 0.800 and 1.0") != std::string::npos);
    CHECK(rv.stops.size() == ratio.legend.positions.size());  // the band steps
    CHECK(load_field(s, OverlayKind::electromigration, em, Q::em_density).dataset.unit == "mA/µm");
    CHECK(load_field(s, OverlayKind::ir_drop, em).dataset.unit == "mV");
  }
}

TEST_CASE("Field overlays: a legend without a run or qualifier is the plain legend",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  const ov::OverlayScene scene = ov::missing_data_scene(OverlayKind::current_density, "no vectors");
  const LegendView a = overlay_legend_view(scene);
  const LegendView b = legend_view(scene.legend, scene.notice);
  CHECK(a.source.empty());
  CHECK(a.notice == b.notice);
  CHECK(a.accessible_name == b.accessible_name);
}

TEST_CASE("Field overlays: the Dataset stepper picks among the source's datasets of the overlay",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  using Q = ov::FieldQuantity;
  const FakeFieldSource source({Q::em_density, Q::ir_current, Q::em_ratio, Q::em_cut, Q::ir_drop});
  const OverlaySources sources = overlay_sources("c3d", OverlayFiles{}, &source);
  OverlayControls c;
  c.overlay = OverlayKind::electromigration;
  CHECK(field_quantities(sources.fields, OverlayKind::electromigration) ==
        std::vector<Q>{Q::em_density, Q::em_ratio, Q::em_cut});
  CHECK(shown_quantity(c, sources, OverlayKind::electromigration) == Q::em_ratio);  // the default
  OverlayStepperView v = dataset_stepper(c, sources, OverlayKind::electromigration);
  CHECK(v.label == "Dataset");
  CHECK(v.value == "em.ratio");
  CHECK(v.accessible_name == "Overlay dataset, em.ratio");
  CHECK(v.down_enabled);
  CHECK(v.up_enabled);
  c.field_quantity = step_quantity(c, sources, OverlayKind::electromigration, 1);
  CHECK(c.field_quantity == Q::em_cut);
  CHECK_FALSE(dataset_stepper(c, sources, OverlayKind::electromigration).up_enabled);
  CHECK(step_quantity(c, sources, OverlayKind::electromigration, 1) == Q::em_cut);  // clamped
  c.field_quantity = step_quantity(c, sources, OverlayKind::electromigration, -2);
  CHECK(c.field_quantity == Q::em_density);
  // IR drop: ir.drop by default; a choice of another overlay's dataset is ignored.
  CHECK(shown_quantity(c, sources, OverlayKind::ir_drop) == Q::ir_drop);
  // One dataset only, or no field overlay shown: the stepper does not act.
  const FakeFieldSource one({Q::current_density});
  const OverlaySources single = overlay_sources("c3d", OverlayFiles{}, &one);
  v = dataset_stepper(OverlayControls{}, single, OverlayKind::current_density);
  CHECK(v.value == "current.density");
  CHECK_FALSE(v.down_enabled);
  CHECK_FALSE(v.up_enabled);
  v = dataset_stepper(OverlayControls{}, sources, OverlayKind::node_capacitance);
  CHECK(v.value == "–");
  CHECK_FALSE(v.up_enabled);
  CHECK_FALSE(shown_quantity(OverlayControls{}, single, OverlayKind::ir_drop).has_value());
}

TEST_CASE("Field overlays: a source whose load fails shows the notice and the layout keeps drawing",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  using Q = ov::FieldQuantity;
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    ClientSession s(compat);
    open(s);
    const auto good = std::make_shared<FakeFieldSource>(std::vector<Q>{Q::current_density});
    const auto bad = std::make_shared<FakeFieldSource>(std::vector<Q>{Q::current_density},
                                                       "simulation feed failed: no vectors for the run");
    Frame frame;
    frame.set_scene(std::make_shared<const ov::OverlayScene>(load_field(s, OverlayKind::current_density, good)),
                    OverlayKind::current_density);
    const ov::OverlayScene failed = load_field(s, OverlayKind::current_density, bad);
    CHECK(failed.prisms.empty());
    const LegendView v = overlay_legend_view(failed);
    CHECK(v.notice.find("simulation feed failed: no vectors for the run") != std::string::npos);
    CHECK(v.range_text.empty());
    // The failed load replaces the scene: the legend shows its notice, no
    // heat prism is drawn and the layout's layers are drawn as they were, undimmed.
    frame.set_scene(std::make_shared<const ov::OverlayScene>(failed), OverlayKind::current_density);
    hefesto::render::DrawParams params;
    params.alpha = {1.0F, 0.2F};
    params.hidden = {false, true};
    OverlayControls controls;
    controls.overlay = OverlayKind::current_density;
    CHECK(frame.apply(params, OverlayKind::current_density, controls));  // the legend stays
    CHECK(params.heat_prisms.empty());
    CHECK_FALSE(params.dim_base);
    CHECK(params.alpha == std::vector<float>{1.0F, 0.2F});
    CHECK(params.hidden == std::vector<bool>{false, true});
    // A source that throws is a failed load too.
    const ov::OverlayScene thrown =
        load_field(s, OverlayKind::current_density, std::make_shared<ThrowingFieldSource>());
    CHECK(thrown.prisms.empty());
    CHECK(thrown.notice.find("overlay load failed") != std::string::npos);
  }
}

TEST_CASE("Field overlays: the overlay key changes when the run id, its time or the binding changes",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  using Q = ov::FieldQuantity;
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    const OverlayKey base = overlay_key(OverlayKind::current_density, "inv_1", OverlayFiles{}, false, 3, compat, 0.0);
    const OverlayKey a = with_field(base, FieldRun{"run-1", 1.0e-9}, Q::current_density, 1);
    CHECK(a.run_id == "run-1");
    CHECK(a.time == 1.0e-9);
    CHECK(a.quantity == "current.density");
    CHECK(a == with_field(base, FieldRun{"run-1", 1.0e-9}, Q::current_density, 1));
    CHECK_FALSE(a == with_field(base, FieldRun{"run-2", 1.0e-9}, Q::current_density, 1));  // another run
    CHECK_FALSE(a == with_field(base, FieldRun{"run-1", 2.0e-9}, Q::current_density, 1));  // another time
    CHECK_FALSE(a == with_field(base, FieldRun{"run-1", 1.0e-9}, Q::current_density, 2));  // bound again
    const OverlayKey em = overlay_key(OverlayKind::electromigration, "inv_1", OverlayFiles{}, false, 3, compat, 0.0);
    CHECK_FALSE(with_field(em, FieldRun{"run-1", 0.0}, Q::em_ratio, 1) ==
                with_field(em, FieldRun{"run-1", 0.0}, Q::em_density, 1));  // another dataset
    // The extraction overlays do not load again when a run finishes.
    const OverlayKey cap = overlay_key(OverlayKind::node_capacitance, "inv_1", OverlayFiles{}, false, 3, compat, 0.0);
    CHECK(with_field(cap, FieldRun{"run-9", 5.0}, std::nullopt, 7) == cap);

    // The binding: a new run, time, mode or data file binds the source again.
    FieldSourceContext x;
    x.cell = "inv_1";
    x.magic_compat = compat;
    x.run = FinishedRun{hefesto::sim::Job{"run-1", hefesto::sim::JobState::completed, "inv_1", nullptr}, 1.0e-9};
    FieldSourceContext y = x;
    CHECK_FALSE(field_binding_changed(x, y));
    CHECK(field_run(x) == FieldRun{"run-1", 1.0e-9});
    y.run->time = 2.0e-9;
    CHECK(field_binding_changed(x, y));
    y = x;
    y.run->job.id = "run-2";
    CHECK(field_binding_changed(x, y));
    y = x;
    y.run.reset();
    CHECK(field_binding_changed(x, y));
    CHECK(field_run(y) == FieldRun{});
    y = x;
    y.cell = "dfxtp_1";
    CHECK(field_binding_changed(x, y));
    y = x;
    y.magic_compat = !compat;
    CHECK(field_binding_changed(x, y));
    y = x;
    y.files.res_ext = OverlayFile{"inv_1.res.ext", 5};
    CHECK(field_binding_changed(x, y));
    const hefesto::editor::EditorState other;
    y = x;
    y.editor = &other;  // valid during the factory call only: not part of the binding
    CHECK_FALSE(field_binding_changed(x, y));
  }
}

TEST_CASE("Field overlays: without a finished M9 job there is no run to bind",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  const hefesto::sim::JobManager jobs;
  CHECK_FALSE(latest_finished_run(jobs, "wire").has_value());
}

TEST_CASE("Field overlays: a finished run of another cell is not bound",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  // Regression (round 8 review): the last completed job was bound whatever
  // its DUT, so a run of cell A drew its edge currents on cell B (`.res.ext`
  // node names such as `out.t0` are not unique across cells).
  using hefesto::sim::JobState;
  const auto record = [](std::string id, JobState state, std::string dut) {
    hefesto::sim::JobRecord r;
    r.job = hefesto::sim::Job{std::move(id), state, std::move(dut), nullptr};
    return r;
  };
  const hefesto::sim::JobRecord a = record("run-a", JobState::completed, "inv_1");
  const hefesto::sim::JobRecord b = record("run-b", JobState::completed, "wire");
  const hefesto::sim::JobRecord failed = record("run-f", JobState::failed, "inv_1");
  const hefesto::sim::JobRecord raw = record("run-raw", JobState::completed, "");
  std::vector<const hefesto::sim::JobRecord*> records{&a, &b, &failed, nullptr};
  REQUIRE(latest_finished_run(records, "inv_1").has_value());
  CHECK(latest_finished_run(records, "inv_1").value().job.id == "run-a");  // b was submitted later, on another cell
  CHECK(latest_finished_run(records, "wire").value().job.id == "run-b");
  CHECK_FALSE(latest_finished_run(records, "dfxtp_1").has_value());
  // A raw, SPICE, schematic or imported deck names no DUT cell and has no
  // net-name map (the feed answers SIM-PROBE-007). Regression (M10 3D task
  // 15.4, after M9 R5 set Job::dut): such a run was bound to any cell, so a
  // later SPICE run hid the cell's own layout run behind a notice.
  records.push_back(&raw);
  CHECK(latest_finished_run(records, "inv_1").value().job.id == "run-a");
  CHECK(latest_finished_run(records, "wire").value().job.id == "run-b");
  CHECK_FALSE(latest_finished_run(records, "dfxtp_1").has_value());
}

TEST_CASE("Field overlays: the run's source reads with the loader's file system and reports the readers' warnings",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  // Regression (round 8 review): RunCurrentSource read with its own
  // LocalFileSystem and a CollectingSink it never forwarded, so the
  // `.res.ext` reader's VIEW3D-OVERLAY-004 was lost for current density
  // while the resistance overlay reported it.
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    hefesto::platform::MemoryFileSystem fs;
    const std::string res_ext =
        "scale x 1 1\nrnode \"a\" 0 1 1 2 0\nrnode \"b\" 0 1 3 2 0\nresist \"a\" \"b\" 5\nresist \"a\"\n";
    REQUIRE(fs.write_atomic("/mem/wire.res.ext", res_ext).ok());  // one malformed `resist`
    hefesto::editor::EditorState editor;
    editor.search_paths.path = {"/mem"};
    FieldSourceContext context;
    context.cell = "wire";
    context.magic_compat = compat;
    context.editor = &editor;
    context.fs = &fs;
    context.run = FinishedRun{hefesto::sim::Job{"run-7", hefesto::sim::JobState::completed, "wire", nullptr}, 0.0};
    const std::shared_ptr<const ov::FieldSource> source = default_field_source(context);
    REQUIRE(source != nullptr);
    hefesto::diag::CollectingSink sink;
    const auto set = source->load_reporting(ov::FieldQuantity::current_density, sink);
    REQUIRE_FALSE(set.ok());
    CHECK(set.error().code == "VIEW3D-OVERLAY-005");  // the file was found in `fs`; the feed fails after (no map)
    bool reported = false;
    for (const auto& d : sink.snapshot()) reported = reported || d.code == "VIEW3D-OVERLAY-004";
    CHECK(reported);
  }
}

TEST_CASE("Field overlays: the time point is the last point of a time scale, none for an op plot",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  // Regression (round 8 integration): the last value of the first vector
  // was taken as the time even when that vector was no time scale, so an
  // `op` plot's first node voltage became the legend's "At t = ..." time.
  hefesto::sim::JobRecord record;
  CHECK(field_time_point(record) == 0.0);
  record.vectors.push_back(hefesto::sim::Vector{"time", "time", false, {0.0, 1.0e-9, 2.5e-9}, {}});
  record.vectors.push_back(hefesto::sim::Vector{"v(out)", "voltage", false, {0.0, 0.9, 1.8}, {}});
  CHECK(field_time_point(record) == 2.5e-9);
  record.vectors.erase(record.vectors.begin());  // an op plot: node voltages only
  CHECK(field_time_point(record) == 0.0);
  record.vectors = {hefesto::sim::Vector{"time", "time", false, {std::numeric_limits<double>::infinity()}, {}}};
  CHECK(field_time_point(record) == 0.0);
}

TEST_CASE("Field overlays: a finished run binds current density, and a run without a net name map is shown as a notice",
          "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]") {
  // Scenario "Current density without feed data": the product's factory
  // binds Current density for a finished run; this run has no net name
  // map (sim::OverlayFeed answers SIM-PROBE-007, M9 R5), so the load fails
  // with VIEW3D-OVERLAY-005 naming the run, and a cell without `.res.ext`
  // names the missing file.
  using Q = ov::FieldQuantity;
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    hefesto::editor::EditorState editor;
    editor.search_paths.path = {std::string{HEFESTO_SOURCE_DIR} +
                                "/tests/golden/NETLIST/cases/NL-RES-01/expected/collected"};
    FieldSourceContext context;
    context.cell = "wire";
    context.magic_compat = compat;
    context.editor = &editor;
    CHECK(default_field_source(context) == nullptr);  // no run
    context.run =
        FinishedRun{hefesto::sim::Job{"run-7", hefesto::sim::JobState::completed, "wire", nullptr}, 2.5e-9};
    const std::shared_ptr<const ov::FieldSource> source = default_field_source(context);
    REQUIRE(source != nullptr);
    CHECK(source->quantities() == std::vector<Q>{Q::current_density});
    CHECK(overlay_entries(overlay_sources("wire", OverlayFiles{}, source.get()), OverlayKind::none)[4].enabled);

    const auto stub = source->load(Q::current_density);
    REQUIRE_FALSE(stub.ok());
    CHECK(stub.error().code == "VIEW3D-OVERLAY-005");
    CHECK(stub.error().text.find("run-7") != std::string::npos);
    CHECK(stub.error().text.find("SIM-PROBE-007") != std::string::npos);

    context.cell = "no_such_cell";
    const auto missing = default_field_source(context)->load(Q::current_density);
    REQUIRE_FALSE(missing.ok());
    CHECK(missing.error().code == "VIEW3D-OVERLAY-002");
  }
}
