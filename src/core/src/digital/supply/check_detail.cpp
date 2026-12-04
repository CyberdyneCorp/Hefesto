// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The supply check (digital/supply/check_detail.hpp).
//
// Owner: PLACE (m10-digital-flow round 1, task 5.3).

#include "digital/supply/check_detail.hpp"

#include <set>

#include "hefesto/connect/search.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/db/label.hpp"
#include "hefesto/db/transform.hpp"
#include "hefesto/tech/technology.hpp"

namespace hefesto::digital::supply_detail {

namespace {

/// The parent tiles of one net.
class TileCollector final : public connect::NetVisitor {
 public:
  explicit TileCollector(std::vector<db::TileView>& out) : out_(out) {}
  bool on_tile(const connect::NetTile& tile) override {
    out_.push_back(tile.tile);
    return true;
  }

 private:
  std::vector<db::TileView>& out_;
};

/// One supply pin traced in the parent.
struct TracedPin {
  std::size_t instance = 0;
  std::string pin;
  std::string mapped;
  std::vector<db::Rect> ports;     // parent coordinates
  std::vector<db::TileView> net;   // parent tiles connected to the ports
  std::set<std::string> names;     // parent labels on the net
};

tech::TypeMask start_types(const tech::Technology& tech, tech::TileType type) {
  if (type == tech::kSpace) {
    tech::TypeMask all = tech::TypeMask::all();
    all.clear_type(tech::kSpace);
    return all;
  }
  return tech.connects_to(type);
}

void trace_port(const db::CellDef& parent, const tech::Technology& tech, const db::Label& port,
                const db::Transform& to_parent, bool magic_compat, TracedPin& out) {
  db::Rect area = db::apply(to_parent, port.rect);
  out.ports.push_back(area);
  if (area.is_null()) {
    area = db::expand(area, 1);
  }
  connect::SearchOptions options;
  options.magic_compat = magic_compat;
  TileCollector collect{out.net};
  (void)connect::search_flat(parent, tech, connect::SearchStart{area, start_types(tech, port.type)}, options,
                             collect);
}

bool label_on_net(const tech::Technology& tech, const db::Label& label, const std::vector<db::TileView>& net) {
  for (const db::TileView& t : net) {
    if (db::touch(label.rect, t.area) && (label.type == tech::kSpace || tech.connects_to(label.type).test(t.type))) {
      return true;
    }
  }
  return false;
}

void name_net(const db::CellDef& parent, const tech::Technology& tech, TracedPin& pin) {
  for (const db::Label& l : parent.labels()) {
    if (label_on_net(tech, l, pin.net)) {
      pin.names.insert(l.text);
    }
  }
}

TracedPin trace_pin(const db::CellDef& parent, const tech::Technology& tech, const InstanceSupply& inst,
                    std::size_t index, const std::string& pin, bool magic_compat) {
  TracedPin out;
  out.instance = index;
  out.pin = pin;
  const auto mapped = inst.nets.find(pin);
  out.mapped = mapped != inst.nets.end() ? mapped->second : pin;
  for (const db::Label& l : inst.use->def->labels()) {
    if (l.is_port() && l.text == pin) {
      trace_port(parent, tech, l, inst.use->transform, magic_compat, out);
    }
  }
  name_net(parent, tech, out);
  return out;
}

bool touches_net(const TracedPin& a, const TracedPin& b) {
  for (const db::Rect& port : b.ports) {
    for (const db::TileView& t : a.net) {
      if (db::touch(port, t.area)) {
        return true;
      }
    }
  }
  return false;
}

db::Rect first_port(const TracedPin& p) {
  return p.ports.empty() ? db::Rect{} : p.ports.front();
}

std::string pin_path(const std::vector<InstanceSupply>& instances, const TracedPin& p) {
  return instances[p.instance].use->id + "/" + p.pin;
}

void report_own(const std::vector<InstanceSupply>& instances, const TracedPin& p, std::vector<SupplyIssue>& out) {
  const std::string& id = instances[p.instance].use->id;
  if (p.net.empty()) {
    out.push_back(SupplyIssue{IssueKind::unconnected, id, p.pin, p.mapped, {}, first_port(p)});
    return;
  }
  if (!p.names.empty() && !p.names.contains(p.mapped)) {
    out.push_back(SupplyIssue{IssueKind::wrong_net, id, p.pin, p.mapped, *p.names.begin(), first_port(p)});
  }
}

void report_shorts(const std::vector<InstanceSupply>& instances, const std::vector<TracedPin>& pins, std::size_t i,
                   std::vector<SupplyIssue>& out) {
  const TracedPin& a = pins[i];
  for (std::size_t j = i + 1; j < pins.size(); ++j) {
    const TracedPin& b = pins[j];
    if (a.mapped != b.mapped && !a.net.empty() && touches_net(a, b)) {
      out.push_back(SupplyIssue{IssueKind::short_circuit, instances[a.instance].use->id, a.pin, a.mapped,
                                pin_path(instances, b), first_port(a)});
    }
  }
}

}  // namespace

std::vector<SupplyIssue> check_supplies(const db::CellDef& parent, const tech::Technology& tech,
                                        const std::vector<InstanceSupply>& instances, bool magic_compat) {
  std::vector<TracedPin> pins;
  for (std::size_t i = 0; i < instances.size(); ++i) {
    const InstanceSupply& inst = instances[i];
    for (const auto* kind : {&inst.pins.power, &inst.pins.ground}) {
      for (const std::string& pin : *kind) {
        pins.push_back(trace_pin(parent, tech, inst, i, pin, magic_compat));
      }
    }
  }
  std::vector<SupplyIssue> out;
  for (std::size_t i = 0; i < pins.size(); ++i) {
    report_own(instances, pins[i], out);
    report_shorts(instances, pins, i, out);
  }
  return out;
}

std::string_view issue_code(IssueKind kind) {
  switch (kind) {
    case IssueKind::unconnected:
      return "DIGITAL-PLACE-004";
    case IssueKind::wrong_net:
      return "DIGITAL-PLACE-005";
    case IssueKind::short_circuit:
      return "DIGITAL-PLACE-006";
  }
  return "DIGITAL-PLACE-004";
}

std::string issue_text(const SupplyIssue& issue) {
  const std::string pin = issue.instance + "/" + issue.pin;
  switch (issue.kind) {
    case IssueKind::unconnected:
      return pin + " is not connected to any parent geometry (mapped to " + issue.mapped + ").";
    case IssueKind::wrong_net:
      return pin + " is connected to " + issue.found + " instead of " + issue.mapped + ".";
    case IssueKind::short_circuit:
      return pin + " (" + issue.mapped + ") is shorted to " + issue.found + ".";
  }
  return pin;
}

}  // namespace hefesto::digital::supply_detail
