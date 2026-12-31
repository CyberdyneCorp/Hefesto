// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// IR runs on a session (capability reliability-ir-drop, "The irdrop
// command", "Reliability run storage"; design D8, D11).
//
// Owner: IR.

#include <chrono>
#include <cmath>
#include <map>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

#include "hefesto/db/cell.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/reliability/cmd/commands.hpp"
#include "hefesto/reliability/codes.hpp"
#include "hefesto/reliability/not_implemented.hpp"
#include "hefesto/reliability/ir/ir.hpp"
#include "hefesto/reliability/store/store.hpp"
#include "hefesto/sim/result/job_json.hpp"
#include "hefesto/tech/technology.hpp"
#include "hefesto/version.hpp"
#include "reliability/cmd/session.hpp"

namespace hefesto::reliability {

namespace {

using json = nlohmann::json;

/// What the loads came from, for run.json and the staleness record.
struct LoadOrigin {
  std::string job;
  std::string job_digest;
};

diag::Outcome<NetLoads> estimate_for(const IrOptions& o, const AnalysisNetwork& n, const Supply& s) {
  const auto it = o.currents.find(s.net);
  if (it == o.currents.end()) {
    return diag::make_native(codes::kCmdUsage, "irdrop -source estimate: give -current " + s.net + "=<A>");
  }
  return estimate_loads(n, it->second, s.polarity);
}

diag::Outcome<CurrentTable> read_table(const IrOptions& o, platform::FileSystem& files) {
  if (o.table.empty()) {
    return diag::make_native(codes::kCmdUsage, "irdrop -source table: give -table <file>");
  }
  const platform::Path path = o.project / o.table;
  auto text = files.read_at_most(path, o.limits.current_table_bytes + 1);
  if (!text.ok()) {
    return diag::make_native(codes::kCmdFile, "cannot read " + path.generic_string());
  }
  return parse_current_table(text.value(), o.table, o.limits);
}

/// `cosim` (task 9.2): every net's node voltages from the job; no grid is
/// solved.
diag::Status cosim_all(const IrOptions& o, platform::FileSystem& files, std::vector<NetInput>& nets,
                       LoadOrigin& origin) {
  auto job = session::read_job(files, o.project, o.job);
  if (!job.ok()) {
    return job.error();
  }
  origin = LoadOrigin{job.value().id, job.value().digest};
  for (NetInput& in : nets) {
    auto volts = session::cosim_node_volts(*in.network, job.value());
    if (!volts) {
      return diag::make_native(codes::kCmdFile, "irdrop -source cosim: job " + job.value().id +
                                                    " holds no co-simulated network of net " + in.network->net +
                                                    " (no vector " + in.network->net + ".g<k>)");
    }
    in.node_volts = std::move(*volts);
  }
  return diag::Done{};
}

/// The loads of every net from the run's source; `pdk` is the technology's
/// name (it selects the bundled device-current map).
diag::Status load_all(const IrOptions& o, platform::FileSystem& files, std::string_view pdk, std::vector<NetInput>& nets,
                      LoadOrigin& origin) {
  if (o.source == LoadSource::cosim) {
    return cosim_all(o, files, nets, origin);
  }
  std::optional<session::JobData> job;
  std::optional<DeviceCurrentMap> map;
  std::optional<CurrentTable> table;
  if (o.source == LoadSource::sim) {
    auto j = session::read_job(files, o.project, o.job);
    if (!j.ok()) {
      return j.error();
    }
    auto m = session::device_map(files, o.project, pdk, o.limits);
    if (!m.ok()) {
      return m.error();
    }
    origin = LoadOrigin{j.value().id, j.value().digest};
    job = std::move(j).value();
    map = std::move(m).value();
  } else if (o.source == LoadSource::table) {
    auto t = read_table(o, files);
    if (!t.ok()) {
      return t.error();
    }
    table = std::move(t).value();
  }
  for (NetInput& in : nets) {
    auto loads = o.source == LoadSource::sim     ? sim_loads(*in.network, *map, job->vectors)
                 : o.source == LoadSource::table ? diag::Outcome<NetLoads>{table_loads(*in.network, *table)}
                                                 : estimate_for(o, *in.network, in.supply);
    if (!loads.ok()) {
      return loads.error();
    }
    in.loads = std::move(loads).value();
  }
  return diag::Done{};
}

/// The capacitance of each node ("Dynamic analysis"): the network's
/// distributed capacitance plus the setup file's decoupling capacitance.
std::vector<double> node_caps(const AnalysisNetwork& n, const std::optional<SetupFile>& setup) {
  std::vector<double> caps(n.nodes.size(), 0.0);
  for (std::size_t k = 0; k < n.nodes.size(); ++k) {
    caps[k] = n.nodes[k].cap_f;
    if (setup) {
      const auto it = setup->decaps.find(n.nodes[k].name);
      caps[k] += it == setup->decaps.end() ? 0.0 : it->second;
    }
  }
  return caps;
}

AnalysisSettings settings_of(const IrOptions& o, const std::optional<SetupFile>& setup, const std::string& cell,
                             double um_per_unit, CancelToken cancel) {
  AnalysisSettings s;
  s.dynamic = o.dynamic;
  s.t1 = o.t1 ? o.t1 : setup ? setup->t1 : std::nullopt;
  s.t2 = o.t2 ? o.t2 : setup ? setup->t2 : std::nullopt;
  s.step = o.step;
  const bool trap = setup && setup->method == std::optional<std::string>{"trap"};
  s.method = o.method.value_or(trap ? Integration::trapezoidal : Integration::backward_euler);
  s.solver.budget_bytes = o.memory_budget;
  s.solver.cancel = cancel;
  s.limits = o.limits;
  s.cell = cell;
  s.um_per_unit = um_per_unit;
  return s;
}

struct Prepared {
  session::CellContext cell;
  session::SetupData setup;
  std::vector<Supply> supplies;
};

diag::Outcome<Prepared> prepare(const IrOptions& o, editor::EditorState& editor, platform::FileSystem& files) {
  if (o.prepare) {
    return not_implemented("irdrop -source cosim -prepare (the grid writer and the job submission)");
  }
  auto cell = session::open_cell(editor, files, o.cell);
  if (!cell.ok()) {
    return cell.error();
  }
  auto setup = session::read_setup(files, o.project, cell.value().name, o.limits);
  if (!setup.ok()) {
    return setup.error();
  }
  const std::vector<SupplyRequest> from_setup =
      setup.value().setup ? session::setup_requests(*setup.value().setup, editor, cell.value().um_per_unit)
                          : std::vector<SupplyRequest>{};
  auto supplies = resolve_supplies(cell_ports(*cell.value().def), from_setup, o.nets, o.nets_given);
  if (!supplies.ok()) {
    return supplies.error();
  }
  return Prepared{std::move(cell).value(), std::move(setup).value(), std::move(supplies).value()};
}

RectUm to_um(const db::Rect& r, double scale) {
  return RectUm{r.x0 * scale, r.y0 * scale, r.x1 * scale, r.y1 * scale};
}

json supply_json(const SupplyResult& r, const AnalysisNetwork& n, std::size_t sources) {
  return json{{"net", r.net},
              {"polarity", to_string(r.polarity)},
              {"volts", r.volts},
              {"budgetV", r.budget_v},
              {"sources", sources},
              {"maxDropV", r.max_drop_v},
              {"maxNode", r.max_node ? json(n.nodes[*r.max_node].name) : json(nullptr)},
              {"meanLoadDropV", r.mean_load_drop_v},
              {"totalCurrentA", r.total_current_a},
              {"violations", r.violations},
              {"solver", !r.solved ? "none" : r.method == Method::cholesky ? "cholesky" : "cg"}};
}

json request_json(const IrOptions& o) {
  json nets = json::array();
  for (const SupplyRequest& r : o.nets) {
    json n{{"net", r.net}};
    if (r.volts) {
      n["volts"] = *r.volts;
    }
    if (r.polarity) {
      n["polarity"] = to_string(*r.polarity);
    }
    if (r.budget_v) {
      n["budgetV"] = *r.budget_v;
    }
    nets.push_back(std::move(n));
  }
  json currents = json::object();
  for (const auto& [net, a] : o.currents) {
    currents[net] = a;
  }
  return json{{"nets", nets},      {"netsGiven", o.nets_given}, {"currents", currents},
              {"table", o.table},  {"step", o.step ? json(*o.step) : json(nullptr)}};
}

std::string run_json(const IrOptions& o, const IrRun& run, const Prepared& p, const StalenessRecord& record,
                     bool stale, const editor::EditorState& editor, std::chrono::system_clock::time_point start) {
  json supplies = json::array();
  for (std::size_t k = 0; k < run.result.supplies.size(); ++k) {
    supplies.push_back(supply_json(run.result.supplies[k], run.networks[k], p.supplies[k].sources.size()));
  }
  const AnalysisSettings s = settings_of(o, p.setup.setup, run.cell, p.cell.um_per_unit, {});
  json doc{{"id", run.id},
           {"kind", "irdrop"},
           {"cell", run.cell},
           {"staleness", to_json(record)},
           {"stale", stale},
           {"extractStyle", record.extract_style},
           {"pdk", json{{"name", editor.technology->name()}, {"version", nullptr}}},
           {"supplies", supplies},
           {"source", to_string(o.source)},
           {"job", run.job.empty() ? json(nullptr) : json(run.job)},
           {"window", json::array({s.t1 ? json(*s.t1) : json(nullptr), s.t2 ? json(*s.t2) : json(nullptr)})},
           {"mode", o.dynamic ? "dynamic" : "static"},
           {"method", s.method == Integration::trapezoidal ? "trap" : "be"},
           {"request", request_json(o)},
           {"hefestoVersion", std::string{version()}},
           {"platform", std::string{sim::host_platform()}},
           {"started", iso8601_utc(start)},
           {"finished", iso8601_utc(std::chrono::system_clock::now())},
           {"estimated", run.result.estimated}};
  return doc.dump(2) + "\n";
}

void report(const IrOptions& o, const std::string& text) {
  if (o.progress) {
    o.progress(text);
  }
}

diag::Diagnostic cancelled() {
  return diag::make_native(codes::kCmdCancelled, "the IR-drop run was cancelled");
}

diag::Outcome<IrRun> analyse_prepared(const IrOptions& o, editor::EditorState& editor, platform::FileSystem& files,
                                      const Prepared& p, diag::DiagnosticSink& sink, CancelToken cancel) {
  IrRun run;
  run.cell = p.cell.name;
  for (std::size_t k = 0; k < p.supplies.size(); ++k) {
    const Supply& s = p.supplies[k];
    if (cancel.requested()) {
      return cancelled();
    }
    report(o, "building network " + s.net + " (" + std::to_string(k + 1) + "/" + std::to_string(p.supplies.size()) +
                  ")");
    auto n = session::net_network(p.cell, editor, s.net, s.sources, o.limits, cancel);
    if (!n.ok()) {
      return n.error();
    }
    run.networks.push_back(std::move(n).value());
  }
  std::vector<NetInput> nets;
  for (std::size_t k = 0; k < p.supplies.size(); ++k) {
    NetInput in{&run.networks[k], p.supplies[k], {}, {}, node_caps(run.networks[k], p.setup.setup), {}};
    for (const SourcePoint& src : p.supplies[k].sources) {
      in.source_nodes.push_back(find_node(run.networks[k], to_um(src.rect, p.cell.um_per_unit)));
    }
    nets.push_back(std::move(in));
  }
  LoadOrigin origin;
  report(o, "reading load currents (" + std::string{to_string(o.source)} + ")");
  if (diag::Status st = load_all(o, files, editor.technology->name(), nets, origin); !st.ok()) {
    return st.error();
  }
  if (cancel.requested()) {
    return cancelled();
  }
  report(o, o.dynamic ? "solving (dynamic)" : "solving (static)");
  auto result = analyse(nets, settings_of(o, p.setup.setup, p.cell.name, p.cell.um_per_unit, cancel), sink);
  if (!result.ok()) {
    return result.error();
  }
  run.result = std::move(result).value();
  run.job = origin.job;
  run.job_digest = origin.job_digest;
  for (const SupplyResult& r : run.result.supplies) {
    run.violations = run.violations || r.violations > 0;
  }
  return run;
}

}  // namespace

std::string_view to_string(LoadSource source) noexcept {
  switch (source) {
    case LoadSource::sim:
      return "sim";
    case LoadSource::cosim:
      return "cosim";
    case LoadSource::estimate:
      return "estimate";
    case LoadSource::table:
      return "table";
  }
  return "sim";
}

bool run_is_stale(const StoredRun& run, editor::EditorState& editor, platform::FileSystem& files,
                  const platform::Path& project) {
  db::CellDef* def = editor.cells.find(run.cell);
  if (def == nullptr || editor.technology == nullptr) {
    return true;
  }
  const session::HierarchyState state = session::hierarchy_state(*def, editor, files);
  StalenessRecord now{state.cells, session::extract_style(editor), run.staleness.job, {}, {}, {}};
  const auto digest_of = [&](const std::string& id) {
    auto job = id.empty() ? diag::Outcome<session::JobData>{session::JobData{}} : session::read_job(files, project, id);
    return job.ok() ? job.value().digest : std::string{};
  };
  now.job_digest = digest_of(now.job);
  now.signal_job = run.staleness.signal_job;
  now.signal_job_digest = digest_of(now.signal_job);
  auto setup = session::read_setup(files, project, run.cell, Limits{});
  now.setup_sha256 = setup.ok() ? setup.value().sha256 : std::string{"unreadable"};
  if (run.kind == RunKind::em) {
    diag::NullSink quiet;
    auto rules = effective_rules(files, project, editor.technology->name(), *editor.technology, quiet);
    now.rules_sha256 = rules.ok() ? sha256_hex(rules.value().text) : std::string{"unreadable"};
  }
  return is_stale(run.staleness, now, state.unsaved);
}

diag::Outcome<IrRun> analyse_irdrop(const IrOptions& options, editor::EditorState& editor, platform::FileSystem& files,
                                    diag::DiagnosticSink& sink, CancelToken cancel) {
  auto prepared = prepare(options, editor, files);
  if (!prepared.ok()) {
    return prepared.error();
  }
  return analyse_prepared(options, editor, files, prepared.value(), sink, cancel);
}

diag::Outcome<IrRun> run_irdrop(const IrOptions& options, editor::EditorState& editor, platform::FileSystem& files,
                                diag::DiagnosticSink& sink, CancelToken cancel) {
  const auto start = options.start.value_or(std::chrono::system_clock::now());
  auto prepared = prepare(options, editor, files);
  if (!prepared.ok()) {
    return prepared.error();
  }
  auto analysed = analyse_prepared(options, editor, files, prepared.value(), sink, cancel);
  if (!analysed.ok()) {
    return analysed.error();
  }
  IrRun run = std::move(analysed).value();
  if (cancel.requested()) {
    return cancelled();
  }
  report(options, "storing the run");
  auto root = run_root(files, options.project, options.app_storage, sink);
  if (!root.ok()) {
    return root.error();
  }
  run.id = make_run_id(start, run.cell, RunKind::irdrop,
                       [&](const std::string& id) { return files.exists(root.value() / id); });
  run.folder = root.value() / run.id;
  const session::HierarchyState state = session::hierarchy_state(*prepared.value().cell.def, editor, files);
  const StalenessRecord record{state.cells, session::extract_style(editor), run.job, run.job_digest, {},
                               prepared.value().setup.sha256};
  std::vector<const AnalysisNetwork*> nets;
  for (const AnalysisNetwork& n : run.networks) {
    nets.push_back(&n);
  }
  const tech::Technology& technology = *editor.technology;
  const std::map<std::string, std::string> contents{
      {"run.json", run_json(options, run, prepared.value(), record, state.unsaved, editor, start)},
      {"irdrop-nodes.csv", render_nodes_csv(run.result, nets, technology)},
      {"irdrop-devices.csv", render_devices_csv(run.result, nets)},
      {"geometry.csv", render_geometry_csv(nets, technology)}};
  if (diag::Status st = write_run_folder(files, run.folder, contents); !st.ok()) {
    return st.error();
  }
  return run;
}

}  // namespace hefesto::reliability
