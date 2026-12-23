// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Viewer state persistence (see waveform_views.hpp).
//
// Owner: SHELL (M9 R11, VIEWS).

#include "hefesto/shell/waveform_views.hpp"

#include <algorithm>
#include <utility>

#include <nlohmann/json.hpp>

namespace hefesto::shell {

namespace {

constexpr std::string_view kFileError = "SIM-CMD-014";
constexpr int kVersion = 1;

using Json = nlohmann::json;

std::string mode_text(const WaveformTrace& t) {
  if (t.mode == ComplexMode::phase && t.unwrap) return "phase-unwrap";
  return std::string{complex_mode_name(t.mode)};
}

Json optional_number(const std::optional<double>& v) {
  return v ? Json(*v) : Json(nullptr);
}

diag::Diagnostic refused(std::string_view why) {
  return diag::make(kFileError, "views.json is refused: " + std::string{why});
}

// The optional number at `key` of object `j`: nullopt for null or absent;
// false when present with another type.
bool read_optional(const Json& j, std::string_view key, std::optional<double>& out) {
  const auto it = j.find(key);
  if (it == j.end() || it->is_null()) return true;
  if (!it->is_number()) return false;
  out = it->get<double>();
  return true;
}

// The axis scale at `key` of object `j`: lin when absent; false when present
// and not a string (nlohmann's value() would throw type_error there).
bool read_scale(const Json& j, std::string_view key, bool& log) {
  const auto it = j.find(key);
  if (it == j.end()) return true;
  if (!it->is_string()) return false;
  log = it->get_ref<const std::string&>() == "log";
  return true;
}

bool read_axes(const Json& doc, ViewState& out) {
  const auto it = doc.find("axes");
  if (it == doc.end()) return true;
  if (!it->is_object() || !read_scale(*it, "x", out.x_log) || !read_scale(*it, "y", out.y_log)) return false;
  const auto range = it->find("range");
  if (range == it->end() || range->is_null()) return true;
  if (!range->is_array() || range->size() != 2 || !(*range)[0].is_number() || !(*range)[1].is_number()) return false;
  out.x_range = std::pair{(*range)[0].get<double>(), (*range)[1].get<double>()};
  return true;
}

bool read_trace(const Json& j, std::size_t panels, ViewTraceState& out) {
  if (!j.is_object()) return false;
  for (const char* key : {"job", "plot", "vector"}) {
    if (!j.contains(key) || !j[key].is_string()) return false;
  }
  out.job = j["job"].get<std::string>();
  out.plot = j["plot"].get<std::string>();
  out.vector = j["vector"].get<std::string>();
  const Json panel = j.value("panel", Json(0U));
  if (!panel.is_number_unsigned() || panel.get<std::size_t>() >= panels) return false;
  out.panel = panel.get<std::size_t>();
  const Json mode = j.value("mode", Json("db"));
  if (!mode.is_string()) return false;
  out.mode = mode.get<std::string>();
  return true;
}

diag::Outcome<ViewState> read_state(const Json& doc) {
  ViewState out;
  const Json panels = doc.value("panels", Json(1U));
  if (!panels.is_number_unsigned() || panels.get<std::size_t>() == 0 || panels.get<std::size_t>() > kMaxViewPanels) {
    return refused("panels must be 1 to " + std::to_string(kMaxViewPanels));
  }
  out.panels = panels.get<std::size_t>();
  const Json cursors = doc.value("cursors", Json::object());
  const bool cursors_ok = cursors.is_object() && read_optional(cursors, "a", out.cursor_a) &&
                          read_optional(cursors, "b", out.cursor_b);
  if (!cursors_ok || !read_axes(doc, out)) return refused("bad axes or cursors");
  const Json traces = doc.value("traces", Json::array());
  if (!traces.is_array() || traces.size() > kMaxViewTraces) {
    return refused("traces must be a list of at most " + std::to_string(kMaxViewTraces));
  }
  for (const Json& t : traces) {
    if (!read_trace(t, out.panels, out.traces.emplace_back())) return refused("bad trace");
  }
  return out;
}

void apply_mode(WaveformViewer& viewer, std::size_t index, const std::string& mode) {
  const bool unwrap = mode == "phase-unwrap";
  if (const std::optional<ComplexMode> m = unwrap ? ComplexMode::phase : complex_mode_from(mode)) {
    (void)viewer.set_mode(index, *m, unwrap);
  }
}

// One trace of `state`; true when it was a placeholder.
bool restore_trace(WaveformViewer& viewer, const ViewTraceState& t, const ViewerJobs& jobs) {
  const std::vector<sim::Vector>* vectors = jobs.vectors ? jobs.vectors(t.job) : nullptr;
  if (vectors != nullptr && plot_name_of(*vectors) == t.plot) {
    const std::string corner = jobs.corner ? jobs.corner(t.job) : std::string{};
    const WaveformViewer::Added added = viewer.add(t.job, corner, *vectors, t.vector);
    if (added.index) {
      (void)viewer.move_trace(*added.index, t.panel);
      apply_mode(viewer, *added.index, t.mode);
      return false;
    }
  }
  (void)viewer.add_missing(t.job, t.plot, t.vector, t.panel);
  return true;
}

}  // namespace

ViewState capture_view_state(const WaveformViewer& viewer) {
  ViewState out;
  out.panels = viewer.panels();
  for (const WaveformTrace& t : viewer.traces()) {
    out.traces.push_back(ViewTraceState{t.job, t.plot, t.vector, t.panel, mode_text(t)});
  }
  out.x_log = viewer.range().log;
  out.y_log = viewer.y_log();
  if (!viewer.traces().empty()) out.x_range = std::pair{viewer.range().lo, viewer.range().hi};
  out.cursor_a = viewer.cursor_a();
  out.cursor_b = viewer.cursor_b();
  return out;
}

std::string view_state_json(const ViewState& state) {
  Json traces = Json::array();
  for (const ViewTraceState& t : state.traces) {
    traces.push_back(
        Json{{"job", t.job}, {"plot", t.plot}, {"vector", t.vector}, {"panel", t.panel}, {"mode", t.mode}});
  }
  const Json range = state.x_range ? Json::array({state.x_range->first, state.x_range->second}) : Json(nullptr);
  const Json doc{
      {"version", kVersion},
      {"panels", state.panels},
      {"axes", {{"x", state.x_log ? "log" : "lin"}, {"y", state.y_log ? "log" : "lin"}, {"range", range}}},
      {"cursors", {{"a", optional_number(state.cursor_a)}, {"b", optional_number(state.cursor_b)}}},
      {"traces", std::move(traces)},
  };
  return doc.dump(2) + "\n";
}

diag::Outcome<ViewState> parse_view_state(std::string_view text) {
  if (text.size() > kMaxViewsBytes) return refused("larger than " + std::to_string(kMaxViewsBytes) + " bytes");
  const Json doc = Json::parse(text, nullptr, false);
  if (doc.is_discarded() || !doc.is_object()) return refused("not a JSON object");
  return read_state(doc);
}

platform::Path views_path(std::string_view testbench) {
  return platform::Path{"simulations"} / std::string{testbench} / "views.json";
}

diag::Status save_view_state(platform::FileSystem& files, std::string_view testbench, const ViewState& state) {
  const platform::Path path = views_path(testbench);
  if (auto status = files.create_directories(path.parent_path()); !status.ok()) return status;
  if (auto status = files.write_atomic(path, view_state_json(state)); !status.ok()) {
    return diag::make(kFileError, "cannot write " + path.string() + ": " + status.error().text);
  }
  return diag::Done{};
}

diag::Outcome<std::optional<ViewState>> load_view_state(platform::FileSystem& files, std::string_view testbench) {
  const platform::Path path = views_path(testbench);
  if (!files.exists(path)) return std::optional<ViewState>{};
  // One byte past the limit tells a file at the limit from a larger one.
  const auto text = files.read_at_most(path, kMaxViewsBytes + 1);
  if (!text.ok()) return diag::make(kFileError, "cannot read " + path.string() + ": " + text.error().text);
  auto state = parse_view_state(text.value());
  if (!state.ok()) return state.error();
  return std::optional<ViewState>{std::move(state.value())};
}

std::size_t restore_view_state(WaveformViewer& viewer, const ViewState& state, const ViewerJobs& jobs) {
  viewer.clear();
  while (viewer.panels() < state.panels) (void)viewer.add_panel(viewer.panels());
  std::size_t missing = 0;
  for (const ViewTraceState& t : state.traces) {
    if (restore_trace(viewer, t, jobs)) ++missing;
  }
  XRange range = viewer.range();
  if (state.x_range) {
    range.lo = state.x_range->first;
    range.hi = state.x_range->second;
  }
  range.log = state.x_log;
  viewer.set_range(range);
  viewer.set_y_log(state.y_log);
  viewer.set_cursor_a(state.cursor_a);
  viewer.set_cursor_b(state.cursor_b);
  return missing;
}

}  // namespace hefesto::shell
