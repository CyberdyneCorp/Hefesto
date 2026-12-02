// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// sim::OverlayFeed (task 14.2 "the 3D overlay feed"; M9 R5): the net
// voltages and resistor-edge currents of a completed layout-DUT job at a
// time, read from Job::vectors and Job::resistors (sampling.hpp). Nothing is
// re-simulated and nothing is cached: each call reads the job's immutable
// shared data, so it may run on any thread (the M10 overlay loader).
//
// Owner: SIMPROBE.

#include "hefesto/sim/probe/overlay_feed.hpp"

#include <cmath>
#include <optional>
#include <utility>

#include "sim/probe/sampling.hpp"

namespace hefesto::sim {

namespace {

namespace pd = probe_detail;

constexpr double kAmpsToMilliamps = 1e3;

/// The 3D network's name of a map entry: its `extresist` rnode, else the
/// net's layout name.
const std::string& network_name(const NetNameEntry& entry) {
  return entry.rnode.empty() ? entry.layout_name : entry.rnode;
}

/// The voltage of `node` (a node of the DUT subcircuit itself, never one of
/// an instance below it: find_dut_node) at `at`; nullopt when the node is
/// not in the map or its vector was not saved.
std::optional<double> node_volts(const NetNameMap& map, const pd::VectorIndex& index, const std::string& node,
                                 pd::SamplePoint at, const NetNameEntry** entry) {
  *entry = map.find_dut_node(node);
  if (*entry == nullptr) {
    return std::nullopt;
  }
  const Vector* v = index.find((*entry)->sim_name);
  return v == nullptr ? std::nullopt : std::optional<double>{pd::value_at(*v, at)};
}

std::optional<EdgeCurrent> edge_current(const ResistorEdge& r, const NetNameMap& map, const pd::VectorIndex& index,
                                        pd::SamplePoint at) {
  const NetNameEntry* a = nullptr;
  const NetNameEntry* b = nullptr;
  const std::optional<double> v1 = node_volts(map, index, r.node1, at, &a);
  const std::optional<double> v2 = node_volts(map, index, r.node2, at, &b);
  if (!v1 || !v2) {
    return std::nullopt;  // both node vectors must have been saved
  }
  EdgeCurrent out{a->layout_name, network_name(*a), network_name(*b), (*v1 - *v2) / r.ohms,
                  std::nullopt, std::nullopt};
  const double milliamps = std::fabs(out.amps) * kAmpsToMilliamps;
  if (r.width_um && *r.width_um > 0.0) {
    out.linear_density = milliamps / *r.width_um;
    if (r.thickness_um && *r.thickness_um > 0.0) {
      out.volumetric_density = milliamps / (*r.width_um * *r.thickness_um);
    }
  }
  return out;
}

struct Inputs {
  const NetNameMap* map = nullptr;
  const std::vector<Vector>* vectors = nullptr;
  pd::SamplePoint at;
};

diag::Outcome<Inputs> inputs(const Job& job, double time) {
  auto map = pd::name_map(job);
  if (!map.ok()) {
    return map.error();
  }
  auto vectors = pd::completed_vectors(job);
  if (!vectors.ok()) {
    return vectors.error();
  }
  auto at = pd::locate(*vectors.value(), time);
  if (!at.ok()) {
    return at.error();
  }
  return Inputs{map.value(), vectors.value(), at.value()};
}

}  // namespace

diag::Outcome<std::vector<NetVoltage>> OverlayFeed::voltages(const Job& job, double time) const {
  auto in = inputs(job, time);
  if (!in.ok()) {
    return in.error();
  }
  const pd::VectorIndex index(*in.value().vectors);
  std::vector<NetVoltage> out;
  for (const NetNameEntry& entry : in.value().map->entries()) {
    if (!pd::net_value_entry(*in.value().map, entry)) {
      continue;  // one value per net (M9 R7: a killed net's first rnode)
    }
    if (const Vector* v = index.find(entry.sim_name)) {
      out.push_back(NetVoltage{entry.layout_name, pd::value_at(*v, in.value().at)});
    }
  }
  return out;
}

diag::Outcome<std::vector<EdgeCurrent>> OverlayFeed::currents(const Job& job, double time) const {
  auto in = inputs(job, time);
  if (!in.ok()) {
    return in.error();
  }
  std::vector<EdgeCurrent> out;
  if (job.resistors == nullptr) {
    return out;  // not parasitic mode `rc`
  }
  const pd::VectorIndex index(*in.value().vectors);
  for (const ResistorEdge& r : *job.resistors) {
    if (auto edge = edge_current(r, *in.value().map, index, in.value().at)) {
      out.push_back(std::move(*edge));
    }
  }
  return out;
}

}  // namespace hefesto::sim
