// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: SIMPROBE.

#include "hefesto/sim/probe/net_name_map.hpp"

#include <algorithm>
#include <numeric>
#include <tuple>
#include <utility>

namespace hefesto::sim {

namespace {

bool spice_less(const NetNameEntry& a, const NetNameEntry& b) {
  return std::tie(a.spice_name, a.rnode) < std::tie(b.spice_name, b.rnode);
}

constexpr std::string_view kDutPrefix = "xdut.";

char lower(char c) {
  return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

/// True for an entry of a node of the DUT subcircuit itself: `xdut.` and
/// its spice name (ignoring case, ngspice lowers node names), or a
/// testbench node (port, global, ground).
bool dut_node(const NetNameEntry& entry) {
  const std::string_view sim = entry.sim_name;
  if (!sim.starts_with(kDutPrefix)) {
    return true;
  }
  const std::string_view local = sim.substr(kDutPrefix.size());
  return local.size() == entry.spice_name.size() &&
         std::equal(local.begin(), local.end(), entry.spice_name.begin(),
                    [](char l, char s) { return lower(l) == lower(s); });
}

}  // namespace

NetNameMap::NetNameMap(std::vector<NetNameEntry> entries, std::vector<ResistorSegment> segments)
    : entries_(std::move(entries)), segments_(std::move(segments)) {
  std::stable_sort(segments_.begin(), segments_.end(),
                   [](const ResistorSegment& a, const ResistorSegment& b) { return a.name < b.name; });
  std::stable_sort(entries_.begin(), entries_.end(), spice_less);
  by_layout_name_.resize(entries_.size());
  std::iota(by_layout_name_.begin(), by_layout_name_.end(), std::size_t{0});
  std::stable_sort(by_layout_name_.begin(), by_layout_name_.end(), [this](std::size_t a, std::size_t b) {
    return std::tie(entries_[a].layout_name, entries_[a].rnode) < std::tie(entries_[b].layout_name, entries_[b].rnode);
  });
  for (std::size_t i = 0; i < entries_.size(); ++i) {
    if (dut_node(entries_[i])) {
      dut_nodes_.push_back(i);
    }
  }
}

const NetNameEntry* NetNameMap::find_dut_node(std::string_view name) const {
  const auto it = std::lower_bound(dut_nodes_.begin(), dut_nodes_.end(), name,
                                   [this](std::size_t index, std::string_view key) {
                                     return entries_[index].spice_name < key;
                                   });
  if (it == dut_nodes_.end() || entries_[*it].spice_name != name) {
    return nullptr;
  }
  return &entries_[*it];
}

const ResistorSegment* NetNameMap::find_segment(std::string_view name) const {
  const auto it = std::lower_bound(segments_.begin(), segments_.end(), name,
                                   [](const ResistorSegment& s, std::string_view key) { return s.name < key; });
  return it == segments_.end() || it->name != name ? nullptr : &*it;
}

const NetNameEntry* NetNameMap::find_layout_name(std::string_view name) const {
  const auto it = std::lower_bound(by_layout_name_.begin(), by_layout_name_.end(), name,
                                   [this](std::size_t index, std::string_view key) {
                                     return entries_[index].layout_name < key;
                                   });
  if (it == by_layout_name_.end() || entries_[*it].layout_name != name) {
    return nullptr;
  }
  return &entries_[*it];
}

const NetNameEntry* NetNameMap::find_spice_name(std::string_view name) const {
  const auto it = std::lower_bound(entries_.begin(), entries_.end(), name,
                                   [](const NetNameEntry& entry, std::string_view key) {
                                     return entry.spice_name < key;
                                   });
  if (it == entries_.end() || it->spice_name != name) {
    return nullptr;
  }
  return &*it;
}

}  // namespace hefesto::sim
