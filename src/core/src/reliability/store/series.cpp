// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The branch currents and the decimated series of a run (capability
// reliability-ir-drop, "Reliability run storage"; Q-RELIABILITY-41):
// `irdrop-branches.csv`, `irdrop-series.csv` and `em-series.csv`.
//
// Owner: IR (store).

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/reliability/store/format.hpp"
#include "hefesto/reliability/store/store.hpp"

namespace hefesto::reliability {

namespace {

/// One series to store.
struct Source {
  const std::string* net = nullptr;
  const char* kind = "";  // `node` or `item`
  std::string name;
  const std::vector<double>* t = nullptr;  // empty: one value, at time 0
  const std::vector<double>* v = nullptr;
};

bool storable(const std::vector<double>& t, const std::vector<double>& v) {
  return !v.empty() && (t.size() == v.size() || (t.empty() && v.size() == 1)) &&
         std::all_of(v.begin(), v.end(), [](double x) { return std::isfinite(x); });
}

void add(std::vector<Source>& out, Source s) {
  if (storable(*s.t, *s.v)) {
    out.push_back(std::move(s));
  }
}

/// The nets' indices in net-name order.
template <typename NameOf>
std::vector<std::size_t> by_name(std::size_t count, const NameOf& name_of) {
  std::vector<std::size_t> out(count);
  for (std::size_t k = 0; k < count; ++k) {
    out[k] = k;
  }
  std::stable_sort(out.begin(), out.end(), [&](std::size_t a, std::size_t b) { return name_of(a) < name_of(b); });
  return out;
}

void add_row(const Source& s, std::size_t k, std::string& out) {
  out += *s.net;
  out += ',';
  out += s.kind;
  out += ',';
  out += s.name;
  out += ',';
  out += format_e6(s.t->empty() ? 0.0 : (*s.t)[k]);
  out += ',';
  out += format_e6((*s.v)[k]);
  out += '\n';
}

std::string too_many(std::size_t series, const Limits& limits) {
  return series <= limits.run_file_rows / 2 ? std::string{}
                                            : std::to_string(series) + " series do not fit in the limit of " +
                                                  std::to_string(limits.run_file_rows) + " rows";
}

SeriesFile render(const std::vector<Source>& sources, const Limits& limits) {
  SeriesFile out;
  if (sources.empty()) {
    out.omitted = "the run has no series";
    return out;
  }
  out.omitted = too_many(sources.size(), limits);
  if (!out.omitted.empty()) {
    return out;
  }
  out.samples = std::min(kSeriesSamples, limits.run_file_rows / sources.size());
  out.text = "net,kind,name,time_s,value\n";
  for (const Source& s : sources) {
    for (const std::size_t k : decimate_min_max(*s.v, out.samples)) {
      add_row(s, k, out.text);
    }
  }
  return out;
}

/// The value of the largest magnitude, the first of equal ones; nullptr
/// when the branch has no finite current.
const double* largest(const std::vector<double>& samples) {
  const double* best = nullptr;
  for (const double& i : samples) {
    if (std::isfinite(i) && (best == nullptr || std::abs(i) > std::abs(*best))) {
      best = &i;
    }
  }
  return best;
}

}  // namespace

std::string render_branches_csv(const IrResult& result, const RunNetworks& networks) {
  std::string out = "net,item,current_A\n";
  const std::size_t count = std::min(result.supplies.size(), networks.size());
  for (const std::size_t s : by_name(count, [&](std::size_t k) { return networks[k]->net; })) {
    const SupplyResult& r = result.supplies[s];
    const std::vector<std::size_t> order = canonical_resistors(*networks[s]);
    for (std::size_t item = 0; item < order.size(); ++item) {
      const double* i = order[item] < r.branch.size() ? largest(r.branch[order[item]]) : nullptr;
      if (i != nullptr) {
        out += r.net + ",R" + std::to_string(item) + "," + format_e6(*i) + "\n";
      }
    }
  }
  return out;
}

std::string series_do_not_fit(const RunNetworks& networks, const Limits& limits) {
  std::size_t series = 0;
  for (const AnalysisNetwork* n : networks) {
    series += n->nodes.size() + n->resistors.size();
  }
  return too_many(series, limits);
}

SeriesFile render_ir_series(const IrResult& result, const RunNetworks& networks, const Limits& limits) {
  if (std::string why = series_do_not_fit(networks, limits); !why.empty()) {
    return SeriesFile{{}, 0, std::move(why)};
  }
  std::vector<Source> sources;
  const std::size_t count = std::min(result.supplies.size(), networks.size());
  for (const std::size_t s : by_name(count, [&](std::size_t k) { return networks[k]->net; })) {
    const SupplyResult& r = result.supplies[s];
    const AnalysisNetwork& n = *networks[s];
    if (r.drop_series.empty()) {
      continue;  // a static run
    }
    const std::vector<std::size_t> nodes =
        by_name(std::min(n.nodes.size(), r.drop_series.size()), [&](std::size_t k) { return n.nodes[k].name; });
    for (const std::size_t k : nodes) {
      add(sources, Source{&r.net, "node", n.nodes[k].name, &r.times, &r.drop_series[k]});
    }
    const std::vector<std::size_t> order = canonical_resistors(n);
    for (std::size_t item = 0; item < order.size() && item < r.branch.size(); ++item) {
      add(sources, Source{&r.net, "item", "R" + std::to_string(item), &r.times, &r.branch[order[item]]});
    }
  }
  return render(sources, limits);
}

nlohmann::json series_json(const SeriesFile& series) {
  return series.text.empty() ? nlohmann::json{{"stored", false}, {"reason", series.omitted}}
                             : nlohmann::json{{"stored", true}, {"maxSamples", series.samples}};
}

SeriesFile render_item_series(const std::vector<ItemSeries>& nets, const Limits& limits) {
  std::vector<Source> sources;
  for (const std::size_t n : by_name(nets.size(), [&](std::size_t k) { return nets[k].network->net; })) {
    const std::vector<std::size_t> order = canonical_resistors(*nets[n].network);
    const std::vector<Waveform>& branch = *nets[n].branch;
    for (std::size_t item = 0; item < order.size() && item < branch.size(); ++item) {
      const Waveform& w = branch[order[item]];
      add(sources, Source{&nets[n].network->net, "item", "R" + std::to_string(item), &w.t, &w.i});
    }
  }
  return render(sources, limits);
}

}  // namespace hefesto::reliability
