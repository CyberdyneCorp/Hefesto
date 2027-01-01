// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// EM runs on a session (capability reliability-em-check, "The emcheck
// command", "Branch current sources", "EM report file"; design D9). Items
// are checked one after the other and rows are written after a stable
// sort, so the output does not depend on any thread count (REL-EM-11).
//
// Owner: EM.

#include "hefesto/reliability/em/run.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

#include "hefesto/editor/editor_state.hpp"
#include "hefesto/reliability/cmd/commands.hpp"
#include "hefesto/reliability/codes.hpp"
#include "hefesto/reliability/ir/ir.hpp"
#include "hefesto/reliability/store/store.hpp"
#include "hefesto/sim/result/job_json.hpp"
#include "hefesto/tech/technology.hpp"
#include "hefesto/version.hpp"
#include "reliability/cmd/session.hpp"
#include "reliability/em/parallel.hpp"

namespace hefesto::reliability {

namespace {

using json = nlohmann::json;

/// The branch currents of one net, with how they were obtained.
struct NetCurrents {
  const AnalysisNetwork* network = nullptr;
  std::vector<Waveform> branch;  // per resistor (network order)
  CurrentSource source = CurrentSource::irdrop;
  bool approximate = false;
  bool estimated = false;
};

struct Context {
  const EmOptions& options;
  editor::EditorState& editor;
  platform::FileSystem& files;
  diag::DiagnosticSink& sink;
  CancelToken cancel;
  session::CellContext cell;
  session::SetupData setup;
  /// Added in R3 (task 8.8): the window, from the options, else the setup
  /// file ("Values not given on the command line SHALL be taken from the
  /// cell's setup file").
  std::optional<double> t1;
  std::optional<double> t2;
};

void report(const Context& c, const std::string& text) {
  if (c.options.progress) {
    c.options.progress(text);
  }
}

diag::Diagnostic cancelled() {
  return diag::make_native(codes::kCmdCancelled, "the EM run was cancelled");
}

std::optional<double> number_or_null(const json& j, const char* key) {
  const auto it = j.find(key);
  return it != j.end() && it->is_number() ? std::optional<double>{it->get<double>()} : std::nullopt;
}

/// The load source of a stored IR run (to_string(LoadSource) read back).
LoadSource load_source(std::string_view name) {
  for (const LoadSource s : {LoadSource::cosim, LoadSource::estimate, LoadSource::table}) {
    if (name == to_string(s)) {
      return s;
    }
  }
  return LoadSource::sim;
}

/// The IrOptions a stored IR run was made with (its `request`).
IrOptions replay_options(const StoredRun& stored, const EmOptions& o) {
  IrOptions ir;
  const json& doc = stored.run;
  const json request = doc.value("request", json::object());
  ir.cell = stored.cell;
  ir.nets_given = request.value("netsGiven", false);
  for (const json& n : request.value("nets", json::array())) {
    SupplyRequest r;
    r.net = n.value("net", std::string{});
    r.volts = number_or_null(n, "volts");
    r.budget_v = number_or_null(n, "budgetV");
    if (n.contains("polarity")) {
      r.polarity = n["polarity"] == "ground" ? Polarity::ground : Polarity::power;
    }
    ir.nets.push_back(std::move(r));
  }
  const json currents = request.value("currents", json::object());
  for (const auto& [net, a] : currents.items()) {
    if (a.is_number()) {
      ir.currents[net] = a.get<double>();
    }
  }
  ir.source = load_source(doc.value("source", std::string{"sim"}));
  ir.table = request.value("table", std::string{});
  ir.step = number_or_null(request, "step");
  const auto job = doc.find("job");
  ir.job = job != doc.end() && job->is_string() ? job->get<std::string>() : std::string{};
  ir.dynamic = doc.value("mode", std::string{}) == "dynamic";
  const json window = doc.value("window", json::array());
  if (window.is_array() && window.size() == 2) {
    ir.t1 = window[0].is_number() ? std::optional<double>{window[0].get<double>()} : std::nullopt;
    ir.t2 = window[1].is_number() ? std::optional<double>{window[1].get<double>()} : std::nullopt;
  }
  ir.method = doc.value("method", std::string{}) == "trap" ? Integration::trapezoidal : Integration::backward_euler;
  ir.project = o.project;
  ir.memory_budget = o.memory_budget;
  ir.limits = o.limits;
  return ir;
}

/// A usable IR run: the named one, or a non-stale one.
bool usable(const Context& c, const diag::Outcome<StoredRun>& run) {
  if (!run.ok() || run.value().kind != RunKind::irdrop) {
    return false;
  }
  return !c.options.run.empty() || !run_is_stale(run.value(), c.editor, c.files, c.options.project);
}

diag::Outcome<StoredRun> find_ir_run(const Context& c) {
  const std::vector<platform::Path> roots{c.options.project / "reliability", c.options.app_storage / "reliability"};
  for (const platform::Path& root : roots) {
    const std::vector<std::string> ids =
        c.options.run.empty() ? list_runs(c.files, root, c.cell.name, RunKind::irdrop) : std::vector{c.options.run};
    for (const std::string& id : ids) {
      auto run = read_run(c.files, root / id, c.options.limits);
      if (usable(c, run)) {
        return run;
      }
    }
  }
  const std::string which =
      c.options.run.empty() ? "non-stale IR-drop run of " + c.cell.name : "IR-drop run " + c.options.run;
  return diag::make_native(codes::kCmdFile, "emcheck: there is no " + which + "; run irdrop first");
}

Waveform series(const SupplyResult& r, std::size_t resistor) {
  Waveform w;
  w.i = r.branch[resistor];
  if (r.times.size() > 1) {
    w.t = r.times;
  }
  return w;
}

/// The supply nets' currents from an IR run (replayed from its request).
diag::Status irdrop_currents(Context& c, const std::set<std::string>& supply_nets, IrRun& ir,
                             std::map<std::string, NetCurrents>& out) {
  auto stored = find_ir_run(c);
  if (!stored.ok()) {
    return stored.error();
  }
  IrOptions replay = replay_options(stored.value(), c.options);
  diag::CollectingSink quiet;  // the IR run's own diagnostics were reported when it ran
  auto analysed = analyse_irdrop(replay, c.editor, c.files, quiet, c.cancel);
  if (!analysed.ok()) {
    return analysed.error();
  }
  ir = std::move(analysed).value();
  ir.id = stored.value().id;
  for (std::size_t k = 0; k < ir.result.supplies.size(); ++k) {
    const SupplyResult& r = ir.result.supplies[k];
    if (!supply_nets.contains(r.net)) {
      continue;
    }
    NetCurrents nc{&ir.networks[k], {}, CurrentSource::irdrop, false, ir.result.estimated};
    for (std::size_t res = 0; res < r.branch.size(); ++res) {
      nc.branch.push_back(series(r, res));
    }
    out[r.net] = std::move(nc);
  }
  for (const std::string& net : supply_nets) {
    if (!out.contains(net)) {
      return diag::make_native(codes::kCmdFile, "emcheck: IR-drop run " + ir.id + " does not hold supply net " + net);
    }
  }
  return diag::Done{};
}

/// `cosim`: the branch currents from the job's node vectors `<net>.g<k>`
/// (session::cosim_node_volts); nullopt when the job does not hold the
/// net's network.
std::optional<std::vector<Waveform>> cosim_branches(const AnalysisNetwork& n, const session::JobData& job) {
  const auto nodes = session::cosim_node_volts(n, job);
  if (!nodes) {
    return std::nullopt;
  }
  std::vector<std::vector<double>> volts;
  volts.reserve(nodes->size());
  for (const Waveform& w : *nodes) {
    volts.push_back(w.i);
  }
  const std::vector<double>* t = session::time_vector(job.vectors);
  return branch_currents(n, t ? *t : std::vector<double>{}, volts);
}

diag::Outcome<std::vector<Waveform>> redistributed(Context& c, const AnalysisNetwork& n, const session::JobData& job) {
  auto map = session::device_map(c.files, c.options.project, c.editor.technology->name(), c.options.limits);
  if (!map.ok()) {
    return map.error();
  }
  auto loads = sim_loads(n, map.value(), job.vectors);
  if (!loads.ok()) {
    return loads.error();
  }
  const std::vector<double>* t = session::time_vector(job.vectors);
  const std::vector<double> times = t ? *t : std::vector<double>{0.0};
  const sim::Vector* v = session::find_dut_vector(job.vectors, n.net);
  const std::vector<double> dvdt = v && t ? derivative(*t, v->real) : std::vector<double>(times.size(), 0.0);
  std::vector<RedistributionSample> samples(times.size());
  for (std::size_t s = 0; s < times.size(); ++s) {
    samples[s].injection_a.assign(n.nodes.size(), 0.0);
    samples[s].dvdt = s < dvdt.size() ? dvdt[s] : 0.0;
    for (std::size_t k = 0; k < n.loads.size(); ++k) {
      const Waveform& w = loads.value().per_load[k];
      samples[s].injection_a[n.loads[k].node] -= w.i.empty() ? 0.0 : w.i[std::min(s, w.i.size() - 1)];
    }
  }
  SolverOptions so;
  so.budget_bytes = c.options.memory_budget;
  so.cancel = c.cancel;
  std::vector<double> node_cap;
  node_cap.reserve(n.nodes.size());
  for (const AnalysisNode& node : n.nodes) {
    node_cap.push_back(node.cap_f);
  }
  return redistribute(n, node_cap, 0, times, samples, so, c.sink);
}

/// The job the signal nets' currents came from (R4: recorded in the run).
struct SignalJob {
  std::string id;
  std::string digest;
};

diag::Status signal_currents(Context& c, const std::string& net, std::vector<AnalysisNetwork>& store,
                             std::map<std::string, NetCurrents>& out, SignalJob& used) {
  auto network = session::net_network(c.cell, c.editor, net, {}, c.options.limits, c.cancel);
  if (!network.ok()) {
    return network.error();
  }
  store.push_back(std::move(network).value());
  const AnalysisNetwork& n = store.back();
  auto job = session::read_job(c.files, c.options.project, c.options.job);
  if (!job.ok()) {
    return job.error();
  }
  used = SignalJob{job.value().id, job.value().digest};
  std::optional<std::vector<Waveform>> cosim;
  if (c.options.source != CurrentSource::redistribute) {
    cosim = cosim_branches(n, job.value());
  }
  const CurrentSource source = choose_source(false, c.options.source, cosim.has_value());
  if (source == CurrentSource::cosim) {
    if (!cosim) {
      return diag::make_native(codes::kCmdFile, "emcheck: job " + job.value().id + " holds no network of net " + net);
    }
    out[net] = NetCurrents{&n, std::move(*cosim), CurrentSource::cosim, false, false};
    return diag::Done{};
  }
  auto branches = redistributed(c, n, job.value());
  if (!branches.ok()) {
    return branches.error();
  }
  out[net] = NetCurrents{&n, std::move(branches).value(), CurrentSource::redistribute, true, false};
  return diag::Done{};
}

std::set<std::string> supply_net_names(const Context& c) {
  std::set<std::string> out;
  if (c.setup.setup) {
    for (const SetupSupply& s : c.setup.setup->supplies) {
      out.insert(s.net);
    }
  }
  for (const PortInfo& p : cell_ports(*c.cell.def)) {
    if (p.use == db::PortUse::power || p.use == db::PortUse::ground) {
      out.insert(p.net);
    }
  }
  return out;
}

std::set<std::string> selected_nets(const Context& c, const std::set<std::string>& supplies) {
  std::set<std::string> out(c.options.nets.begin(), c.options.nets.end());
  const bool default_supplies = c.options.nets.empty() && !c.options.all;
  if (c.options.supplies || default_supplies) {
    out.insert(supplies.begin(), supplies.end());
  }
  if (c.options.all) {
    for (const extresist::InputNode& node : c.cell.input.nodes) {
      out.insert(node.name);
    }
  }
  return out;
}

/// The items of every net with their metrics (or the error computing them),
/// in net then item order.
struct Pending {
  EmItem item;
  const NetCurrents* currents = nullptr;
  std::optional<diag::Outcome<Metrics>> metrics;  // nullopt: no current (`no-resistance`)
};

void measure(Pending& p, const Context& c) {
  const NetCurrents& nc = *p.currents;
  if (p.item.no_resistance || p.item.resistor >= nc.branch.size()) {
    return;
  }
  p.metrics = compute_metrics(nc.branch[p.item.resistor], c.t1, c.t2);
}

ItemResult check_one(const Pending& p, const RuleSet& rules, const Context& c, std::optional<double> temp) {
  const NetCurrents& nc = *p.currents;
  ItemResult r{p.item, {}, nc.source, nc.approximate, nc.estimated};
  r.check = p.metrics ? check_item(p.item, p.metrics->value(), rules, temp, c.options.warn_ratio, c.sink)
                      : unchecked_item("no-resistance");
  return r;
}

json counts_json(const std::vector<ItemResult>& items, const std::string& net, const NetCurrents& nc) {
  std::map<std::string, std::size_t> counts{{"pass", 0}, {"warn", 0}, {"fail", 0}, {"unchecked", 0}};
  for (const ItemResult& r : items) {
    if (r.item.net == net) {
      ++counts[std::string{to_string(r.check.status)}];
    }
  }
  return json{{"net", net},
              {"source", to_string(nc.source)},
              {"approximate", nc.approximate},
              {"estimated", nc.estimated},
              {"counts", counts}};
}

std::string run_json(const Context& c, const EmRun& run, const std::map<std::string, NetCurrents>& currents,
                     const EffectiveRules& rules, const StalenessRecord& record, bool stale, const SeriesFile& series,
                     const std::string& ir_run,
                     std::chrono::system_clock::time_point start) {
  json nets = json::array();
  bool approximate = false;
  bool estimated = false;
  for (const auto& [net, nc] : currents) {
    nets.push_back(counts_json(run.items, net, nc));
    approximate = approximate || nc.approximate;
    estimated = estimated || nc.estimated;
  }
  json doc{{"id", run.id},
           {"kind", "em"},
           {"cell", run.cell},
           {"staleness", to_json(record)},
           {"stale", stale},
           {"extractStyle", record.extract_style},
           {"pdk", json{{"name", c.editor.technology->name()}, {"version", nullptr}}},
           {"ruleSource", json{{"path", rules.set.source_path()}, {"rules", rules.set.has_rules()}}},
           {"nets", nets},
           {"irRun", ir_run.empty() ? json(nullptr) : json(ir_run)},
           {"job", record.job.empty() ? json(nullptr) : json(record.job)},
           {"window", json::array({c.t1 ? json(*c.t1) : json(nullptr), c.t2 ? json(*c.t2) : json(nullptr)})},
           {"temperatureC", run.temp_c ? json(*run.temp_c) : json(nullptr)},
           {"warnRatio", c.options.warn_ratio},
           {"limitations", em_limitations()},
           {"series", series_json(series)},
           {"hefestoVersion", std::string{version()}},
           {"platform", std::string{sim::host_platform()}},
           {"started", iso8601_utc(start)},
           {"finished", iso8601_utc(std::chrono::system_clock::now())},
           {"estimated", estimated},
           {"approximate", approximate}};
  return doc.dump(2) + "\n";
}

diag::Outcome<Context> open(const EmOptions& o, editor::EditorState& editor, platform::FileSystem& files,
                            diag::DiagnosticSink& sink, CancelToken cancel) {
  auto cell = session::open_cell(editor, files, o.cell);
  if (!cell.ok()) {
    return cell.error();
  }
  auto setup = session::read_setup(files, o.project, cell.value().name, o.limits);
  if (!setup.ok()) {
    return setup.error();
  }
  Context c{o, editor, files, sink, cancel, std::move(cell).value(), std::move(setup).value(), o.t1, o.t2};
  if (c.setup.setup && !o.t1 && !o.t2) {
    c.t1 = c.setup.setup->t1;
    c.t2 = c.setup.setup->t2;
  }
  return c;
}

/// Every selected net's branch currents.
struct Gathered {
  IrRun ir;
  std::map<std::string, NetCurrents> currents;
  std::vector<AnalysisNetwork> signal_networks;
  SignalJob signal_job;
};

diag::Status gather_currents(Context& c, Gathered& g) {
  const std::set<std::string> supplies = supply_net_names(c);
  const std::set<std::string> nets = selected_nets(c, supplies);
  std::set<std::string> supply_nets;
  for (const std::string& n : nets) {
    if (supplies.contains(n) && c.options.source.value_or(CurrentSource::irdrop) == CurrentSource::irdrop) {
      supply_nets.insert(n);
    }
  }
  if (!supply_nets.empty()) {
    report(c, "branch currents of the supply nets from an IR-drop run");
    if (diag::Status st = irdrop_currents(c, supply_nets, g.ir, g.currents); !st.ok()) {
      return st;
    }
  }
  g.signal_networks.reserve(nets.size());
  for (const std::string& n : nets) {
    if (g.currents.contains(n)) {
      continue;
    }
    if (c.cancel.requested()) {
      return cancelled();
    }
    report(c, "branch currents of " + n);
    if (diag::Status st = signal_currents(c, n, g.signal_networks, g.currents, g.signal_job); !st.ok()) {
      return st;
    }
  }
  return diag::Done{};
}

/// The metrics are computed by index range on the executor (design D9);
/// the limits are then compared one item after the other in item order (the
/// rule set reports REL-EMR-010 once per rule), so neither the rows nor the
/// diagnostics depend on the thread count (REL-EM-11).
diag::Status check_all(const Context& c, const Gathered& g, const RuleSet& rules, EmRun& run) {
  std::vector<Pending> pending;
  for (const auto& [net, nc] : g.currents) {
    for (EmItem& item : build_items(*nc.network, *c.editor.technology)) {
      pending.push_back(Pending{std::move(item), &nc, std::nullopt});
    }
  }
  report(c, "computing the metrics of " + std::to_string(pending.size()) + " items");
  constexpr std::size_t kItemsPerRange = 256;
  for_ranges(c.options.tasks, pending.size(), kItemsPerRange, [&](std::size_t begin, std::size_t end) {
    for (std::size_t k = begin; k < end && !c.cancel.requested(); ++k) {
      measure(pending[k], c);
    }
  });
  if (c.cancel.requested()) {
    return cancelled();
  }
  for (const Pending& p : pending) {
    if (p.metrics && !p.metrics->ok()) {
      return p.metrics->error();
    }
    run.items.push_back(check_one(p, rules, c, run.temp_c));
    run.failures = run.failures || run.items.back().check.status == ItemStatus::fail;
  }
  return diag::Done{};
}

diag::Status store(const Context& c, const Gathered& g, const EffectiveRules& rules,
                   std::chrono::system_clock::time_point start, EmRun& run) {
  auto root = run_root(c.files, c.options.project, c.options.app_storage, c.sink);
  if (!root.ok()) {
    return root.error();
  }
  run.id = make_run_id(start, run.cell, RunKind::em,
                       [&](const std::string& id) { return c.files.exists(root.value() / id); });
  run.folder = root.value() / run.id;
  const session::HierarchyState state = session::hierarchy_state(*c.cell.def, c.editor, c.files);
  StalenessRecord record{state.cells, session::extract_style(c.editor), g.ir.job, g.ir.job_digest,
                         sha256_hex(rules.text), c.setup.sha256};
  if (record.job.empty()) {
    record.job = g.signal_job.id;
    record.job_digest = g.signal_job.digest;
  } else if (record.job != g.signal_job.id) {
    record.signal_job = g.signal_job.id;
    record.signal_job_digest = g.signal_job.digest;
  }
  std::vector<const AnalysisNetwork*> networks;
  std::vector<ItemSeries> redistributed;  // stored: no other file holds these currents
  for (const auto& [net, nc] : g.currents) {
    networks.push_back(nc.network);
    if (nc.source == CurrentSource::redistribute) {
      redistributed.push_back(ItemSeries{nc.network, &nc.branch});
    }
  }
  SeriesFile series = redistributed.empty() ? SeriesFile{{}, 0, "no net of the run was redistributed"}
                                            : render_item_series(redistributed, c.options.limits);
  const tech::Technology& technology = *c.editor.technology;
  std::map<std::string, std::string> contents{
      {"run.json", run_json(c, run, g.currents, rules, record, state.unsaved, series, g.ir.id, start)},
      {"em-items.csv", render_em_csv(run.items, technology)},
      {"geometry.csv", render_geometry_csv(networks, technology)}};
  if (!series.text.empty()) {
    contents["em-series.csv"] = std::move(series.text);
  }
  return write_run_folder(c.files, run.folder, contents);
}

}  // namespace

diag::Outcome<EmRun> run_emcheck(const EmOptions& options, editor::EditorState& editor, platform::FileSystem& files,
                                 diag::DiagnosticSink& sink, CancelToken cancel) {
  const auto start = options.start.value_or(std::chrono::system_clock::now());
  auto opened = open(options, editor, files, sink, cancel);
  if (!opened.ok()) {
    return opened.error();
  }
  Context& c = opened.value();
  const tech::Technology& technology = *editor.technology;
  auto rules = effective_rules(files, options.project, technology.name(), technology, sink, options.limits);
  if (!rules.ok()) {
    return rules.error();
  }
  Gathered g;
  if (diag::Status st = gather_currents(c, g); !st.ok()) {
    return st.error();
  }
  EmRun run;
  run.cell = c.cell.name;
  run.temp_c = options.temp_c ? options.temp_c : c.setup.setup ? c.setup.setup->em_temp_c : std::nullopt;
  if (diag::Status st = check_all(c, g, rules.value().set, run); !st.ok()) {
    return st.error();
  }
  for (const diag::Diagnostic& d : group_diagnostics(run.items, technology, run.cell, c.cell.um_per_unit)) {
    sink.emit(d);
  }
  if (c.cancel.requested()) {
    return cancelled();
  }
  report(c, "storing the run");
  if (diag::Status st = store(c, g, rules.value(), start, run); !st.ok()) {
    return st.error();
  }
  return run;
}

}  // namespace hefesto::reliability
