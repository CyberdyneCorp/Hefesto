// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `contents` query (lvs-setup-file "Query and output commands
// available to setup files", informative text; M9 R11). The text copies
// netgen's object dump of the NG-READ captures (NG-READ-07, -08, NG-NAME-04,
// NG-SET-12) in both netgen-compat modes, as the text is informative:
// `Circuit: '<c>'`, then one row per port (`port`), per other net
// (`global` or `node`, listed before the pins of the instance that first
// reaches it) and per instance pin (`<instance>/<pin>`, `pin <k>`), each
// with `Net #: <n>`, and a `properties` row after each instance that has
// property values. The nets are numbered in the order the instances
// first reach them, the others after them; a pin with no net is `-1`. The
// first column is two wider than its longest entry, and the two columns
// together are 41 wide.
//
// Owner: LVSSETUP.

#include <algorithm>
#include <string>
#include <vector>

#include "runtime.hpp"

namespace hefesto::lvs::setup {

namespace {

constexpr std::size_t kColumns = 41;

struct Row {
  std::string name;
  std::string kind;
  long long net = 0;
  bool properties = false;
};

/// The net numbers of `cell`: by first use through the instances' pins,
/// then the nets no instance uses, in net order.
std::vector<long long> net_numbers(const Cell& cell) {
  std::vector<long long> numbers(cell.nets.size(), 0);
  long long next = 0;
  const auto number = [&numbers, &next](NetId net) {
    if (net != kNoNet && net <= numbers.size() && numbers[net - 1] == 0) {
      numbers[net - 1] = ++next;
    }
  };
  for (const auto& instance : cell.instances) {
    for (const NetId net : instance.connections) {
      number(net);
    }
  }
  for (NetId net = 1; net <= cell.nets.size(); ++net) {
    number(net);
  }
  return numbers;
}

bool has_values(const Instance& instance) {
  return std::any_of(instance.properties.begin(), instance.properties.end(),
                     [](const PropertyRecord& record) { return !record.empty(); });
}

/// The rows in netgen's object order: the ports, then each instance's pins
/// after the rows of the other nets it reaches first (netgen creates a net
/// when a card first names it), then the nets no instance reaches.
class RowBuilder {
 public:
  RowBuilder(const NetlistDb& db, const Cell& cell)
      : db_(db), cell_(cell), numbers_(net_numbers(cell)), listed_(cell.nets.size() + 1, false) {}

  std::vector<Row> build() {
    for (const auto& port : cell_.ports) {
      rows_.push_back(Row{port.name, "port", number_of(port.net)});
      mark(port.net);
    }
    for (const auto& instance : cell_.instances) {
      add_instance(instance);
    }
    for (NetId net = 1; net <= cell_.nets.size(); ++net) {
      add_net(net);
    }
    return std::move(rows_);
  }

 private:
  [[nodiscard]] long long number_of(NetId net) const { return net == kNoNet ? -1LL : numbers_.at(net - 1); }

  void mark(NetId net) {
    if (net != kNoNet && net < listed_.size()) {
      listed_[net] = true;
    }
  }

  void add_net(NetId net) {
    if (net == kNoNet || net >= listed_.size() || listed_[net]) {
      return;
    }
    listed_[net] = true;
    rows_.push_back(Row{cell_.net(net).name, cell_.net(net).global ? "global" : "node", number_of(net)});
  }

  void add_instance(const Instance& instance) {
    // The nets this instance reaches first, in creation order (R14-LVS-5:
    // a `.sim` record names its nets in field order, gate first, not in pin
    // order; NG-READ-11). A SPICE card creates them in pin order.
    std::vector<NetId> nets = instance.connections;
    std::sort(nets.begin(), nets.end());
    for (const NetId net : nets) {
      add_net(net);
    }
    const Cell& klass = db_.cells.at(instance.cell);
    for (std::size_t pin = 0; pin < klass.ports.size(); ++pin) {
      const NetId net = pin < instance.connections.size() ? instance.connections[pin] : kNoNet;
      rows_.push_back(
          Row{instance.name + "/" + klass.ports[pin].name, "pin " + std::to_string(pin + 1), number_of(net)});
    }
    if (has_values(instance)) {
      rows_.push_back(Row{"properties", "properties", 0, true});
    }
  }

  const NetlistDb& db_;
  const Cell& cell_;
  std::vector<long long> numbers_;
  std::vector<bool> listed_;
  std::vector<Row> rows_;
};

std::string padded(const std::string& text, std::size_t width) {
  return text.size() < width ? text + std::string(width - text.size(), ' ') : text;
}

}  // namespace

std::vector<std::string> contents_lines(const NetlistDb& db, const Cell& cell) {
  const auto rows = RowBuilder{db, cell}.build();
  std::size_t longest = 0;
  for (const auto& row : rows) {
    longest = std::max(longest, row.name.size());
  }
  const std::size_t first = longest + 2;
  const std::size_t second = first < kColumns ? kColumns - first : 1;
  std::vector<std::string> lines{"Circuit: '" + cell.name + "'"};
  for (const auto& row : rows) {
    // A properties row has no net and is one column shorter (the captures').
    std::string line = padded(row.name, first) + padded(row.kind, row.properties ? second - 1 : second);
    if (!row.properties) {
      line += "Net #: " + std::to_string(row.net);
    }
    lines.push_back(std::move(line));
  }
  return lines;
}

}  // namespace hefesto::lvs::setup
