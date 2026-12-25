// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// M9 R10 (openspec/changes/m9-lvs-simulation design D23, tasks.md 16.2,
// 17.2, Waveforms half; DESIGN board docs/design/mockups/Waveforms.dc.html):
// the main window's simulation shell.
//
//   - the top bar's Simulate button: opens the testbench panel; disabled
//     with `simulation engine unavailable: <reason>` when no worker can
//     start (simulate_button_view). The panel's actions are command lines
//     (`sim run -wait`, `sim run -all -wait`, `schematic simulate -wait`),
//     typed as the user would type them;
//   - the Waveforms tab: the waveform viewer card over the layout canvas.
//     After each command the newest job with vectors (latest_job) is loaded:
//     its vectors (the scale excepted, at most kAutoTraces) become traces;
//     a running job's traces are refreshed and marked live;
//   - cross-probing: selecting a trace highlights its layout net on the M2
//     highlight layer (client `sim-probe`, trace_layout_highlight) in the
//     window rooted at the job's DUT, and its schematic net in the Schematic
//     tab (`schematic hilight net <name>`); Probe adds the trace of the
//     paint under the box (sim::probe_vectors, named on the selected paint's
//     type) or, in the Schematic tab, of `schematic probe -selection`.
//
// M9 R11 (VIEWS, task 17.2):
//   - the viewer hook (sim::Session::viewer): `sim view`, `sim cursor` and
//     `sim probe -selection` act on this window's viewer
//     (waveform_commands.hpp); cleared when the window goes;
//   - live points: each frame polls the job manager while a job is active
//     (poll_sim_jobs) and redraws a running job's traces from its
//     JobRecord::live at most 10 times per second (LiveTraces::due); the
//     viewer subscribes to the engine's per-point data while it is shown;
//   - the Run set card (runset_panel.hpp over runset_view.hpp);
//   - views.json of the current testbench (waveform_views.hpp): restored
//     when the testbench becomes current, written when the viewer changes;
//   - after an --input script, the places of the LVS chip and the Simulate
//     button (CI capture).
//
// Owner: SHELL (M9 R10).

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <sstream>
#include <variant>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/schem/cmd/commands.hpp"
#include "hefesto/shell/runset_view.hpp"
#include "hefesto/shell/sim_simulate.hpp"
#include "hefesto/shell/waveform_commands.hpp"
#include "hefesto/shell/waveform_probe.hpp"
#include "hefesto/shell/waveform_views.hpp"
#include "hefesto/sim/cmd/commands.hpp"
#include "hefesto/sim/cmd/testbench_state.hpp"
#include "main_window.hpp"
#include "screen_paint.hpp"
#include "side_panels.hpp"
#include "waveform_panel.hpp"

namespace hefesto::shell {

namespace {

/// Traces added when a job is loaded (the others are probed).
constexpr std::size_t kAutoTraces = 8;

/// The words of a command's result (a list, or a string of words).
std::vector<std::string> result_words(const cmd::Value& value) {
  std::vector<std::string> out;
  if (const auto* list = std::get_if<cmd::Value::List>(&value.data())) {
    for (const cmd::Value& v : *list) out.push_back(v.to_string());
    return out;
  }
  std::istringstream in{value.to_string()};
  for (std::string word; in >> word;) out.push_back(word);
  return out;
}

bool running(const sim::JobRecord& record) {
  const sim::JobState s = record.job.state;
  return s == sim::JobState::running || s == sim::JobState::paused || s == sim::JobState::loading;
}

/// A running job's streamed points once it has some, else its result.
const std::vector<sim::Vector>& shown_vectors(const sim::JobRecord& record) {
  if (running(record) && !record.live.vectors.empty()) return record.live.vectors;
  return sim::result_vectors(record);
}

const sim::Testbench* current_testbench(const sim::Session& session) {
  for (const sim::Testbench& tb : session.testbenches) {
    if (sim::extras_of(tb).current) return &tb;
  }
  return nullptr;
}

std::string latest_shown_job(const sim::Session& session) {
  if (const auto id = latest_job(session)) return *id;
  return latest_stored_job(session).value_or(std::string{});
}

}  // namespace

void MainWindow::build_waveforms() {
  waveform_viewer_ = std::make_unique<WaveformViewer>();
  WaveformPanelActions actions;
  actions.select = [this](std::size_t trace) { select_waveform_trace(trace); };
  actions.probe = [this] { probe_waveform_net(); };
  actions.clear = [this] { clear_waveforms(); };
  actions.close = [this] { show_waveforms(false); };
  actions.runset = [this] { show_runset_panel(!runset_visible_); };
  waveform_panel_ = std::make_unique<WaveformPanel>(ctx_, *waveform_viewer_, std::move(actions));
  canvas_->add_overlay(waveform_panel_->widget());
  waveform_panel_->widget().place_top_right(static_cast<float>(kCanvasInset), static_cast<float>(kRulerSize + 52));
  waveform_panel_->widget().set_visible(false);
  TestbenchPanelActions bench;
  bench.run = [this](const std::string& command) {
    run_typed_line(command + " -wait");
    show_testbench_panel(false);
    show_waveforms(true);
  };
  bench.close = [this] { show_testbench_panel(false); };
  testbench_panel_ = std::make_unique<TestbenchPanel>(ctx_, std::move(bench));
  canvas_->add_overlay(testbench_panel_->widget());
  testbench_panel_->widget().place_top_right(static_cast<float>(kCanvasInset), static_cast<float>(kRulerSize + 52));
  testbench_panel_->widget().set_visible(false);
  runset_panel_ = std::make_unique<RunSetPanel>(ctx_, [this] { show_runset_panel(false); });
  canvas_->add_overlay(runset_panel_->widget());
  runset_panel_->widget().place_top_right(static_cast<float>(kCanvasInset) + 648.0F, static_cast<float>(kRulerSize + 52));
  runset_panel_->widget().set_visible(false);
  ViewerHookParts hook;
  hook.viewer = waveform_viewer_.get();
  hook.jobs = session_viewer_jobs(ctx_.editor().sim, waveform_cache_);
  hook.probe_selection = [this] { return probe_selection_vectors(); };
  hook.changed = [this] {
    // A viewer command shows the viewer; the newest job stays the one
    // shown, so the next refresh does not replace the command's traces.
    if (waveform_job_.empty()) waveform_job_ = latest_shown_job(ctx_.editor().sim);
    waveforms_visible_ = true;
    waveform_panel_->widget().set_visible(true);
  };
  ctx_.editor().sim.viewer = viewer_hook(std::move(hook));
  sim_highlight_ = std::make_unique<LvsLayoutHighlight>();
  (void)ctx_.editor().highlights.add_client(std::string{kSimProbeClient}, sim_highlight_->client());
  hefesto::ui::state(ctx_.editor()).update_handlers.emplace_back([this](editor::EditorState&) {
    if (simulate_button_ != nullptr) {
      const SimulateButtonView view = simulate_button_view(ctx_.editor().sim);
      simulate_button_->set_enabled(view.enabled);
      simulate_button_->set_tooltip(view.tooltip);
      simulate_button_->invalidate();
    }
    refresh_waveforms();
  });
}

MainWindow::TopButton MainWindow::add_simulate_button(ui::Box& row, std::string_view label) {
  const std::string text{label};
  auto button = make_interactive(ctx_, [this, text](ui::Painter& p, float w, float h, const ThemeTokens& t, bool hov,
                                                    bool foc) {
    const bool enabled = simulate_button_view(ctx_.editor().sim).enabled;
    paint::button(p, w, h, text, "", paint::ButtonStyle::secondary,
                  paint::WidgetState{hov && enabled, foc, enabled, false}, t);
  });
  const float width = paint::button_width(ctx_.runtime, label, false);
  button->set_size(width, static_cast<float>(kButtonHeight));
  button->set_role(ui::Role::button);
  button->set_accessible_name(label);
  const SimulateButtonView view = simulate_button_view(ctx_.editor().sim);
  button->set_tooltip(view.tooltip);
  button->set_enabled(view.enabled);
  button->on_click([this](float, float) {
    if (simulate_button_view(ctx_.editor().sim).enabled) show_testbench_panel(!testbench_visible_);
  });
  row.add_centered(*button);
  simulate_button_ = button.get();
  painted_.push_back(std::move(button));
  return TopButton{simulate_button_, width};
}

void MainWindow::show_testbench_panel(bool on) {
  testbench_visible_ = on;
  if (on) {
    const bool schematic_open = schem::active_document(ctx_.editor().schem) != nullptr;
    testbench_panel_->refresh(testbench_panel_view(ctx_.editor().sim, schematic_open));
    show_waveforms(false);
  }
  testbench_panel_->widget().set_visible(on);
  window_.request_redraw();
}

void MainWindow::show_waveforms(bool on) {
  if (!waveform_panel_) return;
  waveforms_visible_ = on;
  // M9 R11: the engine streams per-point data while a viewer is shown.
  if (on != waveform_subscribed_) {
    if (on) {
      sim::subscribe_live_data(ctx_.editor().sim);
    } else {
      sim::unsubscribe_live_data(ctx_.editor().sim);
    }
    waveform_subscribed_ = on;
  }
  if (on && testbench_visible_) show_testbench_panel(false);
  waveform_panel_->widget().set_visible(on);
  if (on) refresh_waveforms();
  if (view_tabs_widget_ != nullptr) view_tabs_widget_->invalidate();
  window_.request_redraw();
}

// A stored job (`sim import`, or one of an earlier session) when the job
// manager holds none: its vectors are read once from the result store.
void MainWindow::load_stored_job() {
  const sim::Session& session = ctx_.editor().sim;
  const std::optional<sim::JobId> id = latest_stored_job(session);
  if (!id || *id == waveform_job_ || session.results.files == nullptr) return;
  const auto plot = session.results.read_raw(session.results.root / *id / "result.raw");
  waveform_job_ = *id;
  waveform_viewer_->clear();
  waveform_stored_ = plot.ok() ? plot.value().vectors : std::vector<sim::Vector>{};
  waveform_notice_ = plot.ok() ? "Stored results" : plot.error().text;
  for (std::size_t i = 1; i < waveform_stored_.size() && waveform_viewer_->size() < kAutoTraces; ++i) {
    (void)waveform_viewer_->add(*id, "", waveform_stored_, waveform_stored_[i].name);
  }
}

void MainWindow::load_latest_job() {
  const sim::Session& session = ctx_.editor().sim;
  const std::optional<sim::JobId> id = latest_job(session);
  if (!id) {
    load_stored_job();
    return;
  }
  const sim::JobRecord* record = session.jobs.record(*id);
  const bool live = running(*record);
  const std::vector<sim::Vector>& vectors = shown_vectors(*record);
  if (*id == waveform_job_) {
    if (waveform_viewer_->update_job(*id, vectors, !live) > 0) waveform_notice_ = live ? "Running" : "";
    // M9 R11: a trace the final vectors do not name (streamed under another
    // name) would stay live: reload the job's traces from its result.
    const auto& traces = waveform_viewer_->traces();
    const bool stale = !live && std::any_of(traces.begin(), traces.end(), [&](const WaveformTrace& t) {
      return t.job == *id && t.live;
    });
    if (!stale) return;
  }
  waveform_job_ = *id;
  waveform_live_.reset();
  waveform_viewer_->clear();
  waveform_notice_ = live ? "Running: live traces" : "";
  for (std::size_t i = 1; i < vectors.size() && waveform_viewer_->size() < kAutoTraces; ++i) {
    (void)waveform_viewer_->add(*id, record->options.corner, vectors, vectors[i].name);
  }
  (void)waveform_viewer_->update_job(*id, vectors, !live);
}

void MainWindow::refresh_waveforms() {
  if (!waveform_panel_) return;
  load_latest_job();
  if (testbench_visible_) {
    const bool schematic_open = schem::active_document(ctx_.editor().schem) != nullptr;
    testbench_panel_->refresh(testbench_panel_view(ctx_.editor().sim, schematic_open));
  }
  sync_waveform_views();
  if (runset_visible_) runset_panel_->refresh(runset_view(ctx_.editor().sim));
  if (!waveforms_visible_) return;
  const std::string notice = waveform_job_.empty() ? "No simulation results: Simulate runs the testbench"
                                                   : waveform_notice_;
  waveform_panel_->refresh(waveform_job_, notice);
}

void MainWindow::select_waveform_trace(std::size_t trace) {
  editor::EditorState& ed = ctx_.editor();
  if (trace >= waveform_viewer_->size()) return;
  const WaveformTrace& t = waveform_viewer_->traces()[trace];
  const sim::JobRecord* record = ed.sim.jobs.record(t.job);
  const view::LayoutWindow* win = ed.windows.current();
  if (record == nullptr) {
    set_message(StatusKind::warning, "No layout net for " + t.vector + " (stored results have no net-name map)");
    return;
  }
  if (win == nullptr || win->root() == nullptr || ed.technology == nullptr) return;
  const TraceHighlight h = trace_layout_highlight(record->job, t.vector, *win->root(), *ed.technology,
                                                  ed.drc.compat_settings().magic_compat);
  const db::CellDef* old_root = sim_highlight_->root();
  if (const auto redraw = sim_highlight_->clear(); redraw && old_root != nullptr) {
    ed.highlights.request(old_root, *redraw, true);
  }
  if (const auto redraw = h.areas.empty() ? std::nullopt : sim_highlight_->set(win->root(), h.areas)) {
    ed.highlights.request(win->root(), *redraw, true);
  }
  waveform_notice_ = h.message;
  set_message(h.warning ? StatusKind::warning : StatusKind::info, h.message);
  if (const schem::OpenDocument* doc = schem::active_document(ed.schem)) {
    for (const std::string& line : trace_schematic_lines(ed.schem, doc->document, t.vector)) run_line(line);
  }
  refresh_waveforms();
}

void MainWindow::add_probed_vectors(const std::vector<std::string>& vectors) {
  const sim::JobRecord* record = ctx_.editor().sim.jobs.record(waveform_job_);
  const std::vector<sim::Vector>& plot = record != nullptr ? sim::result_vectors(*record) : waveform_stored_;
  const std::string corner = record != nullptr ? record->options.corner : std::string{};
  for (const std::string& v : vectors) {
    const WaveformViewer::Added added = waveform_viewer_->add(waveform_job_, corner, plot, v);
    waveform_notice_ = added.index ? "Probed " + v : added.error;
  }
  refresh_waveforms();
}

// M9 R11: also `sim probe -selection` (the viewer hook): the vector names
// added, or why none was.
diag::Outcome<std::vector<std::string>> MainWindow::probe_selection_vectors() {
  editor::EditorState& ed = ctx_.editor();
  if (waveform_job_.empty()) {
    return diag::make("SIM-CMD-006", "Probe: no simulation results (Simulate runs the testbench)");
  }
  if (schematic_tab_) {
    const cmd::CommandResult r = run_script_action(std::string{kSchematicProbeLine});
    if (!r.ok()) {
      return r.diagnostics.empty() ? diag::make("SIM-CMD-006", "Probe: no schematic net selected") : r.diagnostics.front();
    }
    std::vector<std::string> names = result_words(r.value);
    add_probed_vectors(names);
    return names;
  }
  const sim::JobRecord* record = ed.sim.jobs.record(waveform_job_);
  const view::LayoutWindow* win = ed.windows.current();
  if (record == nullptr || win == nullptr || win->root() == nullptr || !ed.box || ed.technology == nullptr) {
    return diag::make("SIM-CMD-006", "Probe: put the box on the net's paint in the layout window");
  }
  const db::Point centre{(ed.box->x0 + ed.box->x1) / 2, (ed.box->y0 + ed.box->y1) / 2};
  const db::CellDef* selection = ed.selection.def();
  std::string type = selection != nullptr ? selected_paint_type(*selection, centre, *ed.technology) : std::string{};
  sim::NodeNaming naming;
  naming.technology = ed.technology.get();
  naming.magic_compat = ed.drc.compat_settings().magic_compat;
  const auto found = sim::probe_vectors(record->job, layout_probe_target(*win->root(), *ed.box, std::move(type), naming));
  if (!found.ok()) return found.error();
  add_probed_vectors(found.value().vectors);
  return found.value().vectors;
}

void MainWindow::probe_waveform_net() {
  const auto probed = probe_selection_vectors();
  if (probed.ok()) return;
  waveform_notice_ = probed.error().text;
  set_message(StatusKind::warning, probed.error().text);
  refresh_waveforms();
}

void MainWindow::clear_waveforms() {
  waveform_viewer_->clear();
  editor::EditorState& ed = ctx_.editor();
  const db::CellDef* root = sim_highlight_->root();
  if (const auto redraw = sim_highlight_->clear(); redraw && root != nullptr) {
    ed.highlights.request(root, *redraw, true);
  }
  waveform_notice_.clear();
  refresh_waveforms();
}

// ---- M9 R11 (VIEWS) ------------------------------------------------------------------------

void MainWindow::teardown_waveforms() {
  sim::Session& session = ctx_.editor().sim;
  session.viewer = {};  // the hook points into this window
  if (waveform_subscribed_) sim::unsubscribe_live_data(session);
  waveform_subscribed_ = false;
}

// Each frame while a job loads or runs: applies the engine's events (the
// running job's live points among them), stores the jobs that ended, and
// redraws the shown job's traces at most 10 times per second.
void MainWindow::poll_sim_jobs() {
  if (in_command_ || !waveform_panel_) return;
  sim::Session& session = ctx_.editor().sim;
  if (session.jobs.active() == 0 && session.jobs.loading() == 0) return;
  (void)session.jobs.poll();
  sim::store_finished_jobs(session);
  window_.request_redraw();  // keep frames coming while the job runs
  const std::optional<sim::JobId> id = latest_job(session);
  const sim::JobRecord* record = id ? session.jobs.record(*id) : nullptr;
  if (record == nullptr) return;
  if (running(*record) && !waveform_live_.due(record->live, LiveTraces::Clock::now())) return;
  refresh_waveforms();
}

void MainWindow::show_runset_panel(bool on) {
  if (!runset_panel_) return;
  runset_visible_ = on;
  if (on) runset_panel_->refresh(runset_view(ctx_.editor().sim));
  runset_panel_->widget().set_visible(on);
  window_.request_redraw();
}

// views.json of the current testbench: restored when it becomes current,
// written whenever the viewer's state differs from the file.
void MainWindow::sync_waveform_views() {
  sim::Session& session = ctx_.editor().sim;
  const sim::Testbench* tb = current_testbench(session);
  if (tb == nullptr) {
    waveform_testbench_.clear();
    return;
  }
  platform::FileSystem& files = ctx_.core.files();
  if (tb->name != waveform_testbench_) {
    waveform_testbench_ = tb->name;
    waveform_saved_.clear();
    const auto loaded = load_view_state(files, tb->name);
    if (!loaded.ok()) set_message(StatusKind::warning, loaded.error().text);
    if (loaded.ok() && loaded.value()) {
      (void)restore_view_state(*waveform_viewer_, *loaded.value(), session_viewer_jobs(session, waveform_cache_));
      waveform_saved_ = view_state_json(*loaded.value());
      waveform_job_ = latest_shown_job(session);
      return;
    }
  }
  const ViewState state = capture_view_state(*waveform_viewer_);
  const std::string text = view_state_json(state);
  if (text == waveform_saved_ || (waveform_saved_.empty() && state == ViewState{})) return;
  if (const auto saved = save_view_state(files, tb->name, state); !saved.ok()) {
    set_message(StatusKind::warning, saved.error().text);
  }
  waveform_saved_ = text;  // not retried after a failed write
}

// After an --input script: "hefesto: lvs chip at X Y W H" and "hefesto:
// simulate button at X Y W H" (window points) when shown, so a capture
// script can click them.
void MainWindow::report_sim_controls() const {
  const auto report = [](const char* name, const ui::Painted* widget) {
    const ui::Rect r = widget != nullptr ? widget->rect() : ui::Rect{};
    if (r.width <= 0.0F) return;  // hidden at narrow widths
    std::printf("hefesto: %s at %.0f %.0f %.0f %.0f\n", name, static_cast<double>(r.x), static_cast<double>(r.y),
                static_cast<double>(r.width), static_cast<double>(r.height));
  };
  report("lvs chip", lvs_chip_);
  report("simulate button", simulate_button_);
  std::fflush(stdout);
}

}  // namespace hefesto::shell
