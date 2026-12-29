// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Supply definitions (capability reliability-ir-drop, "Supply
// definitions"; design D8).
//
// Owner: IR.

#include "hefesto/reliability/ir/supply.hpp"

#include <algorithm>
#include <set>
#include <string>
#include <utility>

#include "hefesto/db/cell.hpp"
#include "hefesto/reliability/codes.hpp"

namespace hefesto::reliability {

namespace {

const SupplyRequest* find_request(const std::vector<SupplyRequest>& list, std::string_view net) {
  const auto it = std::find_if(list.begin(), list.end(), [&](const SupplyRequest& r) { return r.net == net; });
  return it == list.end() ? nullptr : &*it;
}

std::set<std::string> selected_nets(const std::vector<PortInfo>& ports, const std::vector<SupplyRequest>& setup,
                                    const std::vector<SupplyRequest>& options, bool options_select) {
  std::set<std::string> nets;
  const std::vector<SupplyRequest>* list = options_select ? &options : !setup.empty() ? &setup : nullptr;
  if (list != nullptr) {
    for (const SupplyRequest& r : *list) {
      nets.insert(r.net);
    }
    return nets;
  }
  for (const PortInfo& p : ports) {
    if (p.use == db::PortUse::power || p.use == db::PortUse::ground) {
      nets.insert(p.net);
    }
  }
  return nets;
}

std::optional<Polarity> port_polarity(const std::vector<PortInfo>& ports, std::string_view net) {
  for (const PortInfo& p : ports) {
    if (p.net == net && (p.use == db::PortUse::power || p.use == db::PortUse::ground)) {
      return p.use == db::PortUse::power ? Polarity::power : Polarity::ground;
    }
  }
  return std::nullopt;
}

template <typename T, typename Member>
std::optional<T> first_set(const SupplyRequest* option, const SupplyRequest* setup, Member member) {
  if (option != nullptr && (option->*member).has_value()) {
    return option->*member;
  }
  if (setup != nullptr && (setup->*member).has_value()) {
    return setup->*member;
  }
  return std::nullopt;
}

std::vector<SourcePoint> sources_of(const std::vector<PortInfo>& ports, const SupplyRequest* option,
                                    const SupplyRequest* setup, std::string_view net) {
  for (const SupplyRequest* r : {option, setup}) {
    if (r != nullptr && !r->sources.empty()) {
      return r->sources;
    }
  }
  std::vector<SourcePoint> out;
  for (const PortInfo& p : ports) {
    if (p.net == net) {
      out.push_back(SourcePoint{p.net, p.rect, p.type, 0.0});
    }
  }
  return out;
}

diag::Outcome<Supply> resolve_one(const std::string& net, const std::vector<PortInfo>& ports,
                                  const SupplyRequest* option, const SupplyRequest* setup) {
  Supply s;
  s.net = net;
  std::optional<Polarity> polarity = first_set<Polarity>(option, setup, &SupplyRequest::polarity);
  if (!polarity) {
    polarity = port_polarity(ports, net);
  }
  if (!polarity) {
    return diag::make_native(codes::kCmdUsage, "supply " + net + ": choose :power or :ground (the port has no use)");
  }
  s.polarity = *polarity;
  const std::optional<double> volts = first_set<double>(option, setup, &SupplyRequest::volts);
  if (!volts && s.polarity == Polarity::power) {
    return diag::make_native(codes::kCmdUsage, "supply " + net + ": give its nominal voltage (-net " + net + "=<V>)");
  }
  s.volts = volts.value_or(0.0);
  s.budget_v = first_set<double>(option, setup, &SupplyRequest::budget_v);
  s.sources = sources_of(ports, option, setup, net);
  if (s.sources.empty()) {
    return diag::make_native(codes::kIrNoSource, "supply " + net + " has no source point");
  }
  return s;
}

}  // namespace

std::string_view to_string(Polarity polarity) noexcept {
  return polarity == Polarity::power ? "power" : "ground";
}

std::vector<PortInfo> cell_ports(const db::CellDef& cell) {
  std::vector<PortInfo> out;
  for (const db::Label& label : cell.labels()) {
    if (label.is_port()) {
      out.push_back(PortInfo{label.text, label.port_use, label.rect, label.type});
    }
  }
  return out;
}

diag::Outcome<std::vector<Supply>> resolve_supplies(const std::vector<PortInfo>& ports,
                                                    const std::vector<SupplyRequest>& setup,
                                                    const std::vector<SupplyRequest>& options, bool options_select) {
  std::vector<Supply> out;
  for (const std::string& net : selected_nets(ports, setup, options, options_select)) {
    auto supply = resolve_one(net, ports, find_request(options, net), find_request(setup, net));
    if (!supply.ok()) {
      return supply.error();
    }
    out.push_back(std::move(supply).value());
  }
  return out;
}

}  // namespace hefesto::reliability
