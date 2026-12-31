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

#include "hefesto/reliability/codes.hpp"
#include "hefesto/reliability/store/format.hpp"
#include "hefesto/reliability/vis/vis.hpp"
#include "hefesto/sim/deck/deck.hpp"
#include "reliability/cmd/session.hpp"

namespace hefesto::reliability {

namespace {

using json = nlohmann::json;

diag::Diagnostic no_target(std::string_view target, std::string_view item) {
  return diag::make_native(codes::kVisNoTarget, "No " + std::string{target} + " for " + std::string{item});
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
      return CurrentTrace{id, "I(" + key + ")", std::move(*current), lines_of(*row), window_end(data.run.run, 0),
                          window_end(data.run.run, 1)};
    }
  }
  return no_target("current trace", key);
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
