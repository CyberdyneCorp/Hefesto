// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The waveform viewer's commands (see waveform_commands.hpp).
//
// Owner: SHELL (M9 R11, VIEWS).

#include "hefesto/shell/waveform_commands.hpp"

#include <algorithm>
#include <cstdio>
#include <optional>
#include <utility>

#include "hefesto/shell/waveform_views.hpp"
#include "hefesto/sim/deck/spice_text.hpp"
#include "hefesto/sim/result/raw.hpp"

namespace hefesto::shell {

namespace {

constexpr std::string_view kUsage = "SIM-CMD-001";
constexpr std::string_view kBadNumber = "SIM-CMD-004";
constexpr std::string_view kNoJob = "SIM-CMD-006";

constexpr std::string_view kViewSyntax =
    "Usage: sim view panel add|remove <k> | view trace add|remove <job> <plot> <vector> [-panel <k>] [-mode <m>] | "
    "view axis x|y lin|log | view fit";
constexpr std::string_view kCursorSyntax = "Usage: sim cursor a|b [<x>]";

using Args = std::vector<std::string>;

diag::Diagnostic usage(std::string_view syntax) {
  return diag::make(kUsage, std::string{syntax});
}

std::string g17(double value) {
  char buffer[40];
  const int n = std::snprintf(buffer, sizeof buffer, "%.17g", value);
  return std::string(buffer, static_cast<std::size_t>(std::max(n, 0)));
}

// A 1-based panel number `text` in 1 .. `last`; the 0-based index.
diag::Outcome<std::size_t> panel_number(std::string_view text, std::size_t last) {
  const std::optional<double> k = sim::parse_spice_number(text);
  const bool whole = k && *k >= 1.0 && *k <= static_cast<double>(last) && *k == static_cast<double>(static_cast<long>(*k));
  if (!whole) {
    return diag::make(kBadNumber, "sim view: panel " + std::string{text} + " is not a panel number from 1 to " +
                                      std::to_string(last));
  }
  return static_cast<std::size_t>(*k) - 1;
}

ViewerAnswer panel_cmd(WaveformViewer& viewer, const Args& args) {
  if (args.size() != 3 || (args[1] != "add" && args[1] != "remove")) return usage(kViewSyntax);
  const bool add = args[1] == "add";
  // Review fix (R11-SHELL-1): views.json refuses more than kMaxViewPanels
  // panels, so the viewer does not make a view it could not load again.
  if (add && viewer.panels() >= kMaxViewPanels) {
    return diag::make(kUsage, "sim view: at most " + std::to_string(kMaxViewPanels) + " panels");
  }
  const auto k = panel_number(args[2], viewer.panels() + (add ? 1 : 0));
  if (!k.ok()) return k.error();
  const bool done = add ? viewer.add_panel(k.value()) : viewer.remove_panel(k.value());
  if (!done) return diag::make(kUsage, "sim view: the last panel cannot be removed");
  return Args{std::to_string(viewer.panels())};
}

struct TraceOptions {
  std::size_t panel = 0;
  std::optional<ComplexMode> mode;
  bool unwrap = false;
};

diag::Status apply_option(const WaveformViewer& viewer, std::string_view name, std::string_view value,
                          TraceOptions& out) {
  if (name == "-panel") {
    const auto k = panel_number(value, viewer.panels());
    if (!k.ok()) return k.error();
    out.panel = k.value();
    return diag::Done{};
  }
  out.unwrap = value == "phase-unwrap";
  out.mode = out.unwrap ? ComplexMode::phase : complex_mode_from(value);
  if (name != "-mode" || !out.mode) return usage(kViewSyntax);
  return diag::Done{};
}

diag::Outcome<TraceOptions> trace_options(const WaveformViewer& viewer, const Args& args) {
  TraceOptions out;
  if ((args.size() - 5) % 2 != 0) return usage(kViewSyntax);
  for (std::size_t i = 5; i + 1 < args.size(); i += 2) {
    if (auto status = apply_option(viewer, args[i], args[i + 1], out); !status.ok()) return status.error();
  }
  return out;
}

// The trace of `job`'s `plot` named `vector` (vector or display name).
std::optional<std::size_t> find_trace(const WaveformViewer& viewer, const std::string& job, const std::string& plot,
                                      const std::string& vector) {
  const std::string wanted = sim::ascii_lower(vector);
  const auto& traces = viewer.traces();
  for (std::size_t i = 0; i < traces.size(); ++i) {
    const WaveformTrace& t = traces[i];
    const bool named = sim::ascii_lower(t.vector) == wanted || sim::ascii_lower(t.display) == wanted;
    if (t.job == job && t.plot == plot && named) return i;
  }
  return std::nullopt;
}

// The vector named `name` (its name or display name, ignoring case).
const sim::Vector* vector_named(const std::vector<sim::Vector>& vectors, const std::string& name) {
  const std::string wanted = sim::ascii_lower(name);
  for (const sim::Vector& v : vectors) {
    if (sim::ascii_lower(v.name) == wanted || sim::ascii_lower(sim::display_name(v)) == wanted) return &v;
  }
  return nullptr;
}

ViewerAnswer trace_add(WaveformViewer& viewer, const ViewerJobs& jobs, const Args& args) {
  const auto options = trace_options(viewer, args);
  if (!options.ok()) return options.error();
  const std::vector<sim::Vector>* vectors = jobs.vectors ? jobs.vectors(args[2]) : nullptr;
  if (vectors == nullptr) return diag::make(kNoJob, "sim view: no job " + args[2]);
  if (plot_name_of(*vectors) != args[3]) {
    return diag::make(kNoJob, "sim view: no plot " + args[3] + " in job " + args[2]);
  }
  const sim::Vector* named = vector_named(*vectors, args[4]);
  if (options.value().mode && named != nullptr && !named->complex) {
    return diag::make(kUsage, "sim view: -mode applies to complex vectors only");
  }
  // Review fix (R11-SHELL-1): at most kMaxViewTraces traces, as views.json
  // allows; replacing a trace already shown is not a new one.
  if (viewer.size() >= kMaxViewTraces && !find_trace(viewer, args[2], args[3], args[4])) {
    return diag::make(kUsage, "sim view: at most " + std::to_string(kMaxViewTraces) + " traces");
  }
  const std::string corner = jobs.corner ? jobs.corner(args[2]) : std::string{};
  const WaveformViewer::Added added = viewer.add(args[2], corner, *vectors, args[4]);
  if (!added.index) return diag::make(kNoJob, "sim view: " + added.error);
  (void)viewer.move_trace(*added.index, options.value().panel);
  if (options.value().mode) (void)viewer.set_mode(*added.index, *options.value().mode, options.value().unwrap);
  return Args{viewer.legend(*added.index)};
}

ViewerAnswer trace_cmd(WaveformViewer& viewer, const ViewerJobs& jobs, const Args& args) {
  if (args.size() < 5 || (args[1] != "add" && args[1] != "remove")) return usage(kViewSyntax);
  if (args[1] == "add") return trace_add(viewer, jobs, args);
  if (args.size() != 5) return usage(kViewSyntax);
  const std::optional<std::size_t> trace = find_trace(viewer, args[2], args[3], args[4]);
  if (!trace) return diag::make(kNoJob, "sim view: no trace " + args[4] + " of " + args[2] + " " + args[3]);
  viewer.remove(*trace);
  return Args{std::to_string(viewer.size())};
}

ViewerAnswer axis_cmd(WaveformViewer& viewer, const Args& args) {
  const bool valid = args.size() == 3 && (args[1] == "x" || args[1] == "y") && (args[2] == "lin" || args[2] == "log");
  if (!valid) return usage(kViewSyntax);
  const bool log = args[2] == "log";
  if (args[1] == "y") {
    viewer.set_y_log(log);
  } else {
    XRange range = viewer.range();
    range.log = log;
    viewer.set_range(range);
  }
  return Args{args[2]};
}

}  // namespace

ViewerAnswer view_command(WaveformViewer& viewer, const ViewerJobs& jobs, const std::vector<std::string>& args) {
  const std::string what = args.empty() ? std::string{} : args[0];
  if (what == "panel") return panel_cmd(viewer, args);
  if (what == "trace") return trace_cmd(viewer, jobs, args);
  if (what == "axis") return axis_cmd(viewer, args);
  if (what == "fit" && args.size() == 1) {
    viewer.fit();
    return Args{g17(viewer.range().lo), g17(viewer.range().hi)};
  }
  return usage(kViewSyntax);
}

ViewerAnswer cursor_command(WaveformViewer& viewer, const std::vector<std::string>& args) {
  const bool valid = (args.size() == 1 || args.size() == 2) && (args[0] == "a" || args[0] == "b");
  if (!valid) return usage(kCursorSyntax);
  const bool b = args[0] == "b";
  if (args.size() == 2) {
    const std::optional<double> x = sim::parse_spice_number(args[1]);
    if (!x) return diag::make(kBadNumber, "sim cursor: " + args[1] + " is not a number");
    if (b) {
      viewer.set_cursor_b(x);
    } else {
      viewer.set_cursor_a(x);
    }
  }
  const std::optional<double> at = b ? viewer.cursor_b() : viewer.cursor_a();
  return at ? Args{g17(*at)} : Args{};
}

ViewerJobs session_viewer_jobs(const sim::Session& session,
                               std::shared_ptr<std::map<std::string, std::vector<sim::Vector>>> cache) {
  ViewerJobs jobs;
  jobs.vectors = [&session, cache](const std::string& job) -> const std::vector<sim::Vector>* {
    if (const sim::JobRecord* rec = session.jobs.record(job)) return &sim::result_vectors(*rec);
    if (const auto it = cache->find(job); it != cache->end()) return &it->second;
    const sim::ResultStore& store = session.results;
    if (store.files == nullptr || !sim::is_safe_job_id(job)) return nullptr;
    const platform::Path path = store.root / job / "result.raw";
    if (!store.files->exists(path)) return nullptr;
    auto plot = store.read_raw(path);
    if (!plot.ok()) return nullptr;
    return &cache->emplace(job, std::move(plot.value().vectors)).first->second;
  };
  jobs.corner = [&session](const std::string& job) {
    const sim::JobRecord* rec = session.jobs.record(job);
    return rec != nullptr ? rec->options.corner : std::string{};
  };
  return jobs;
}

sim::ViewerHook viewer_hook(ViewerHookParts parts) {
  return [parts = std::move(parts)](std::string_view option, const std::vector<std::string>& args) -> ViewerAnswer {
    if (parts.viewer == nullptr) return diag::make("SIM-CMD-008", "sim " + std::string{option} +
                                                                      ": requires a layout or waveform window");
    ViewerAnswer answer = option == "view"     ? view_command(*parts.viewer, parts.jobs, args)
                          : option == "cursor" ? cursor_command(*parts.viewer, args)
                          : parts.probe_selection ? parts.probe_selection()
                                                  : ViewerAnswer{Args{}};
    if (answer.ok() && parts.changed) parts.changed();
    return answer;
  };
}

}  // namespace hefesto::shell
