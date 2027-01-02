// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Cross-probe targets (vis/cross_probe.hpp).
//
// Owner: VIS.

#include "hefesto/reliability/vis/cross_probe.hpp"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <sstream>
#include <utility>

#include <nlohmann/json.hpp>

#include "hefesto/diag/sink.hpp"
#include "hefesto/reliability/codes.hpp"
#include "hefesto/reliability/store/format.hpp"
#include "hefesto/reliability/vis/vis.hpp"
#include "hefesto/sim/deck/deck.hpp"
#include "reliability/cmd/session.hpp"

namespace hefesto::reliability {

namespace {

using json = nlohmann::json;

diag::Diagnostic no_target(std::string_view target, std::string_view item, std::string_view why = {}) {
  return diag::make_native(codes::kVisNoTarget, "No " + std::string{target} + " for " + std::string{item} +
                                                    (why.empty() ? "" : ": ") + std::string{why});
}

std::string lower(std::string_view text) {
  std::string out{text};
  std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return out;
}

/// The resistor card of a network item in a deck.
struct Card {
  std::string a;
  std::string b;
  double ohms = 0.0;
};

std::optional<Card> read_card(const std::string& line, const std::string& name) {
  std::istringstream words{line};
  std::string first;
  std::string value;
  Card card;
  if (!(words >> first >> card.a >> card.b >> value) || lower(first) != name) {
    return std::nullopt;
  }
  const auto ohms = parse_double(value);
  card.ohms = ohms.value_or(0.0);
  return card.ohms > 0.0 ? std::optional{card} : std::nullopt;
}

std::optional<Card> find_card(platform::FileSystem& files, const platform::Path& deck, const std::string& name) {
  auto text = files.read_at_most(deck, sim::kMaxPreparedDeckBytes);
  if (!text.ok()) {
    return std::nullopt;
  }
  std::istringstream lines{text.value()};
  for (std::string line; std::getline(lines, line);) {
    if (line.size() > name.size() && (line.front() == 'R' || line.front() == 'r')) {
      if (auto card = read_card(line, name)) {
        return card;
      }
    }
  }
  return std::nullopt;
}

/// The jobs an EM run may have taken the net's currents from: the signal
/// nets' job first.
std::vector<std::string> jobs_of(const StoredRun& run) {
  std::vector<std::string> out;
  for (const std::string& id : {run.staleness.signal_job, run.staleness.job}) {
    if (!id.empty()) {
      out.push_back(id);
    }
  }
  return out;
}

/// (V(a) - V(b)) / R of the card in the job; nullopt when the job lacks one
/// of the vectors.
std::optional<Waveform> card_current(const session::JobData& job, const Card& card) {
  const sim::Vector* a = session::find_dut_vector(job.vectors, card.a);
  const sim::Vector* b = session::find_dut_vector(job.vectors, card.b);
  if (a == nullptr || b == nullptr || a->real.empty() || a->real.size() != b->real.size()) {
    return std::nullopt;
  }
  Waveform w;
  const std::vector<double>* t = session::time_vector(job.vectors);
  if (t != nullptr && t->size() == a->real.size() && t->size() > 1) {
    w.t = *t;
  }
  for (std::size_t k = 0; k < a->real.size(); ++k) {
    w.i.push_back((a->real[k] - b->real[k]) / card.ohms);
  }
  return w;
}

std::optional<double> window_end(const json& run, std::size_t k) {
  const auto window = run.find("window");
  if (window == run.end() || !window->is_array() || window->size() != 2 || !(*window)[k].is_number()) {
    return std::nullopt;
  }
  return (*window)[k].get<double>();
}

const EmRow* find_row(const RunData& data, std::string_view net, std::string_view item, std::string_view metric) {
  const auto it = std::find_if(data.em.begin(), data.em.end(), [&](const EmRow& r) {
    return r.net == net && r.item == item && (metric.empty() || r.metric == metric);
  });
  return it == data.em.end() ? nullptr : &*it;
}

std::vector<TraceLine> lines_of(const EmRow& row) {
  std::vector<TraceLine> out;
  const double factor = 1e-3 * (row.cut ? std::max(1.0, row.cuts.value_or(1.0)) : 1.0);  // mA per cut -> A
  if (row.value_ma && row.limit_ma) {
    out.push_back({row.metric, *row.value_ma * factor});
    out.push_back({"limit", *row.limit_ma * factor});
  }
  return out;
}

std::optional<Waveform> stored_series(const RunData& data, std::string_view net, std::string_view item) {
  if (!data.series) {
    return std::nullopt;
  }
  const auto it = std::find_if(data.series->begin(), data.series->end(),
                               [&](const StoredSeries& s) { return !s.node && s.net == net && s.name == item; });
  return it == data.series->end() ? std::nullopt : std::optional{it->values};
}

bool is_static(const StoredRun& run) {
  const auto mode = run.run.find("mode");
  return mode != run.run.end() && *mode == "static";
}

std::optional<Waveform> static_current(const RunData& data, std::string_view net, std::string_view item) {
  if (!data.branches || !is_static(data.run)) {
    return std::nullopt;
  }
  const auto it = std::find_if(data.branches->begin(), data.branches->end(),
                               [&](const BranchRow& b) { return b.net == net && b.item == item; });
  return it == data.branches->end() ? std::nullopt : std::optional{Waveform{{}, {it->current_a}}};
}

/// Whether `ir` was made from what the EM run was made from: its items are
/// then the EM run's items.
bool same_design(const StoredRun& em, const StoredRun& ir) {
  const StalenessRecord& a = em.staleness;
  const StalenessRecord& b = ir.staleness;
  return a.cells == b.cells && a.extract_style == b.extract_style && a.setup_sha256 == b.setup_sha256 &&
         a.job == b.job && a.job_digest == b.job_digest;
}

/// The IR run the EM run's supply nets came from, with its currents.
std::optional<RunData> ir_run_of(platform::FileSystem& files, const platform::Path& project, const StoredRun& em) {
  const auto id = em.run.find("irRun");
  if (id == em.run.end() || !id->is_string()) {
    return std::nullopt;
  }
  const std::string name = id->get<std::string>();
  if (name.find_first_of("/\\") != std::string::npos || name.starts_with(".")) {
    return std::nullopt;  // not a run id
  }
  for (const platform::Path& root : {em.folder.parent_path(), project / "reliability"}) {
    auto stored = read_run(files, root / name);
    if (!stored.ok() || stored.value().kind != RunKind::irdrop || !same_design(em, stored.value())) {
      continue;
    }
    RunData data;
    data.run = std::move(stored).value();
    diag::NullSink quiet;
    if (load_currents(files, data, quiet).ok()) {
      return data;
    }
  }
  return std::nullopt;
}

/// A stored current and the job it came from.
struct Stored {
  std::string job;
  Waveform current;
};

std::optional<Stored> stored_current(platform::FileSystem& files, const platform::Path& project, const RunData& data,
                                     const EmRow& row) {
  if (auto own = stored_series(data, row.net, row.item)) {
    const std::vector<std::string> jobs = jobs_of(data.run);
    return Stored{jobs.empty() ? std::string{} : jobs.front(), std::move(*own)};
  }
  const auto ir = row.source.starts_with("irdrop") ? ir_run_of(files, project, data.run) : std::nullopt;
  if (!ir) {
    return std::nullopt;
  }
  auto current = stored_series(*ir, row.net, row.item);
  if (!current) {
    current = static_current(*ir, row.net, row.item);
  }
  return current ? std::optional{Stored{ir->run.staleness.job, std::move(*current)}} : std::nullopt;
}

CurrentTrace trace_of(std::string job, Waveform current, const EmRow& row, const StoredRun& run) {
  return CurrentTrace{std::move(job),          "I(" + item_key(row.net, row.item) + ")",
                      std::move(current),      lines_of(row),
                      window_end(run.run, 0), window_end(run.run, 1)};
}

void add_net_results(const RunData& data, const std::string& net, SelectionResults& out) {
  for (const NodeRow& n : data.nodes) {
    if (n.net == net) {
      out.max_drop_mv = std::max(out.max_drop_mv.value_or(n.drop_v * 1e3), n.drop_v * 1e3);
    }
  }
  std::copy_if(data.em.begin(), data.em.end(), std::back_inserter(out.em), [&](const EmRow& r) { return r.net == net; });
  std::copy_if(data.devices.begin(), data.devices.end(), std::back_inserter(out.devices),
               [&](const DeviceRow& d) { return d.net == net; });
}

void add_device_results(const RunData& data, const std::string& device, SelectionResults& out) {
  for (const DeviceRow& d : data.devices) {
    if (d.device != device) {
      continue;
    }
    out.devices.push_back(d);
    if (d.drop_v) {
      out.max_drop_mv = std::max(out.max_drop_mv.value_or(*d.drop_v * 1e3), *d.drop_v * 1e3);
    }
  }
}

}  // namespace

std::string grid_card_name(std::string_view net, std::string_view item) {
  const std::string_view index = item.starts_with('R') ? item.substr(1) : item;
  return "Rgrid_" + std::string{net} + "_" + std::string{index};
}

diag::Outcome<CurrentTrace> current_trace(platform::FileSystem& files, const platform::Path& project,
                                          const RunData& data, std::string_view net, std::string_view item,
                                          std::string_view metric) {
  const std::string key = item_key(net, item);
  const EmRow* row = find_row(data, net, item, metric);
  if (row == nullptr) {
    return no_target("current trace", key);
  }
  const std::string name = lower(grid_card_name(net, item));
  for (const std::string& id : jobs_of(data.run)) {
    const auto card = find_card(files, project / "sim" / id / "deck.spice", name);
    auto job = card ? session::read_job(files, project, id)
                    : diag::Outcome<session::JobData>{no_target("current trace", key)};
    auto current = job.ok() ? card_current(job.value(), *card) : std::nullopt;
    if (current) {
      return trace_of(id, std::move(*current), *row, data.run);
    }
  }
  if (auto stored = stored_current(files, project, data, *row)) {
    return trace_of(std::move(stored->job), std::move(stored->current), *row, data.run);
  }
  return no_target("current trace", key, "run " + data.run.id + " does not store it");
}

diag::Outcome<SchematicTarget> schematic_target(const BrowserRow& row, const SchematicLookup& lookup) {
  const bool instance = !row.device.empty();
  const auto& find = instance ? lookup.instance : lookup.net;
  const std::string& name = instance ? row.device : row.net;
  auto found = find ? find(name) : std::nullopt;
  if (!found) {
    return no_target(instance ? "schematic instance" : "schematic net", name);
  }
  return SchematicTarget{instance, std::move(*found)};
}

diag::Outcome<SelectionResults> results_for(const RunData& data, const LayoutSelection& selection) {
  SelectionResults out;
  if (!selection.device.empty()) {
    out.filter.where = selection.device;
    add_device_results(data, selection.device, out);
  } else {
    out.filter.net = selection.net;
    add_net_results(data, selection.net, out);
  }
  if (out.em.empty() && out.devices.empty() && !out.max_drop_mv) {
    return no_target("reliability result", selection.device.empty() ? selection.net : selection.device);
  }
  return out;
}

}  // namespace hefesto::reliability
