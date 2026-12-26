// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `--netgen` console's interactive comparison (see console_compare.hpp;
// decision row R13-LVS-2, texts of the NG-ALG-07 and NG-SET-11 captures).
//
// Owner: LVSHIER.

#include "hefesto/lvs/hier/console_compare.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <utility>

#include "hefesto/lvs/report/format.hpp"
#include "lvs/hier/fragments.hpp"
#include "lvs/hier/run_state.hpp"

namespace hefesto::lvs {

namespace {

void print(ConsoleOutput& out, std::string line) {
  out.output.push_back(OutputText{std::move(line) + "\n", false});
}

void print_log(ConsoleOutput& out, const std::vector<LogLine>& lines) {
  for (const auto& line : lines) {
    out.output.push_back(OutputText{line.text + "\n", line.console_only});
  }
}

/// A `Cell <c> (<f>) disconnected node: <port>` log line (prepare.cpp).
bool is_disconnected_node_line(const std::string& text) {
  return text.starts_with("Cell ") && text.find(") disconnected node: ") != std::string::npos &&
         text.ends_with("\n");
}

std::string hex(std::uint64_t value) {
  std::array<char, 24> text{};
  const auto [end, ec] = std::to_chars(text.data(), text.data() + text.size(), value, 16);
  std::string out{text.data(), end};
  std::transform(out.begin(), out.end(), out.begin(), [](char c) { return static_cast<char>(std::toupper(c)); });
  return out;
}

/// One class of `print nodes|elements` (NG-ALG-09's layout; the label and
/// keys are Hefesto's own, R14-LVS-1): `Net class: count = <n>; magic =
/// <label> -- matching group`, then one line per vertex, circuit 1 as
/// `circuit 0`.
void print_class(ConsoleOutput& out, const ListedClass& listed, bool nets) {
  print(out, std::string{nets ? "Net" : "Device"} + " class: count = " + std::to_string(listed.members.size()) +
                 "; magic = " + hex(listed.label) + (listed.legal ? " -- matching group" : " -- illegal group"));
  for (const auto& v : listed.members) {
    std::string name = v.name;
    name.resize(std::max<std::size_t>(name.size(), 20), ' ');
    print(out, "   " + name + " (circuit " + (v.first ? "0" : "1") + ") hash = " + hex(v.key));
  }
}

/// One class of `print -list`: `{a b}` for one vertex of each circuit, else
/// `{{a1 a2} {b1 b2}}` (NG-ALG-09).
std::string listed_class(const ListedClass& listed) {
  std::string side1;
  std::string side2;
  std::size_t count1 = 0;
  for (const auto& v : listed.members) {
    std::string& side = v.first ? side1 : side2;
    side += (side.empty() ? "" : " ") + v.name;
    count1 += v.first ? 1 : 0;
  }
  const bool pair = count1 == 1 && listed.members.size() == 2;
  return pair ? "{" + side1 + " " + side2 + "}" : "{{" + side1 + "} {" + side2 + "}}";
}

std::size_t connected_net_count(const Cell& cell) {
  std::vector<bool> used(cell.nets.size() + 1, false);
  std::size_t count = 0;
  for (const auto& instance : cell.instances) {
    for (const NetId net : instance.connections) {
      if (net != kNoNet && net < used.size() && !used[net]) {
        used[net] = true;
        ++count;
      }
    }
  }
  return count;
}

}  // namespace

std::unique_ptr<ConsoleComparison> ConsoleComparison::start(NetlistDb& db1, CellId cell1, NetlistDb& db2,
                                                            CellId cell2, const RunOptions& options,
                                                            ConsoleOutput& out) {
  LvsResult result;
  result.netgen_compat = options.netgen_compat;
  hier_detail::RunState state{options, db1, db2, result};
  auto comparison = hier_detail::prepare_compared_pair(state, cell1, cell2);
  for (auto& text : result.output) {
    // Without a log, the console prints the `disconnected node` lines on
    // stderr (NG-SET-11).
    if (is_disconnected_node_line(text.text)) {
      text.text.pop_back();
      out.errors.push_back(std::move(text.text));
    } else {
      out.output.push_back(std::move(text));
    }
  }
  for (const auto& d : result.diagnostics) {
    out.errors.push_back(d.text);
  }
  if (comparison == nullptr) {
    return nullptr;
  }
  if (!comparison->initialized()) {
    print_log(out, comparison->result().log);
  }
  std::unique_ptr<ConsoleComparison> console{new ConsoleComparison(db1, cell1, db2, cell2, options.widths)};
  console->comparison_ = std::move(comparison);
  return console;
}

ConsoleOutput ConsoleComparison::uninitialized() const {
  ConsoleOutput out;
  print(out, "Need to initialize data structures first!");
  return out;
}

ConsoleOutput ConsoleComparison::iterate() {
  if (!comparison_->initialized()) {
    return uninitialized();
  }
  ConsoleOutput out;
  print(out, comparison_->iterate() ? "No fractures made: we're done." : "Please iterate again.");
  return out;
}

ConsoleOutput ConsoleComparison::run(std::string_view mode) {
  ConsoleOutput out;
  if (mode == "converge") {
    comparison_->converge();
    return out;
  }
  print_log(out, comparison_->resolve().log);
  return out;
}

void ConsoleComparison::reports(const VerifyOutput& verified, ConsoleOutput& out) {
  if (!verified.net_report && !verified.device_report) {
    return;
  }
  const hier_detail::PairCells cells{&db1_, cell1_, &db2_, cell2_};
  const auto bad = comparison_->verify(VerifyOption::none, true);
  const auto matching = comparison_->matching();
  const std::string& name1 = cells.first().name;
  const std::string& name2 = cells.second().name;
  const auto nets = hier_detail::net_classes(cells, bad, matching);
  const auto devices = hier_detail::device_classes(cells, bad, matching);
  if (verified.net_report && !nets.empty()) {
    out.output.push_back(OutputText{net_report(name1, name2, nets, widths_), false});
  }
  if (verified.device_report && !devices.empty()) {
    out.output.push_back(OutputText{device_report(name1, name2, devices, widths_), false});
  }
}

ConsoleOutput ConsoleComparison::verify(VerifyOption option) {
  ConsoleOutput out;
  const auto verified = comparison_->verify(option, false);
  reports(verified, out);
  print_log(out, verified.lines);
  if (verified.value) {
    out.result = std::to_string(*verified.value);
  }
  return out;
}

ConsoleOutput ConsoleComparison::restart() {
  if (auto message = comparison_->restart()) {
    ConsoleOutput out;
    print(out, *message);
    return out;
  }
  const Cell& first = db1_.cells[cell1_];
  const Cell& second = db2_.cells[cell2_];
  PairReport counts;
  counts.devices1.push_back(DeviceCount{first.name, first.instances.size()});
  counts.devices2.push_back(DeviceCount{second.name, second.instances.size()});
  counts.nets1 = connected_net_count(first);
  counts.nets2 = connected_net_count(second);
  ConsoleOutput out;
  out.output.push_back(OutputText{summary_section(first.name, second.name, {}, counts, widths_), false});
  return out;
}

ConsoleOutput ConsoleComparison::equate(bool nodes, std::string_view a, std::string_view b) {
  const auto equated = nodes ? comparison_->equate_nodes(a, b) : comparison_->equate_elements(a, b);
  ConsoleOutput out;
  if (equated.value == 1) {
    print(out, equated.message);
  } else {
    out.errors.push_back(equated.message);
  }
  out.result = std::to_string(equated.value);
  return out;
}

ConsoleOutput ConsoleComparison::exhaustive(std::optional<bool> on) {
  ConsoleOutput out;
  print(out, comparison_->exhaustive(on));
  return out;
}

ConsoleOutput ConsoleComparison::symmetries() const {
  ConsoleOutput out;
  if (!comparison_->initialized()) {
    return out;
  }
  // NG-ALG-09: device classes first, then net classes, each kind's classes
  // and each class's vertices in reverse order.
  for (const bool nets : {false, true}) {
    const auto classes = comparison_->classes(nets);
    for (auto it = classes.rbegin(); it != classes.rend(); ++it) {
      if (!it->symmetric) {
        continue;
      }
      print(out, std::string{nets ? "Net" : "Device"} + " Automorphism:");
      for (auto v = it->members.rbegin(); v != it->members.rend(); ++v) {
        print(out, std::string{"  Circuit "} + (v->first ? "0" : "1") + ": " + v->name);
      }
      print(out, std::string(18, '-'));
    }
  }
  return out;
}

std::optional<std::string> ConsoleComparison::matching(bool nodes, std::string_view name) const {
  if (!comparison_->initialized()) {
    return std::nullopt;
  }
  for (const auto& listed : comparison_->classes(nodes)) {
    const auto own = std::find_if(listed.members.begin(), listed.members.end(),
                                  [&](const ListedVertex& v) { return v.name == name; });
    if (own == listed.members.end()) {
      continue;
    }
    // NG-ALG-09: the other circuit's last vertex of the class; an element
    // is named with its class's first pin (`nmos:7/drain`).
    const auto other = std::find_if(listed.members.rbegin(), listed.members.rend(),
                                    [&](const ListedVertex& v) { return v.first != own->first; });
    if (other == listed.members.rend()) {
      return std::nullopt;
    }
    return nodes ? other->name : other->name + "/" + first_pin(other->first, other->name);
  }
  return std::nullopt;
}

std::string ConsoleComparison::first_pin(bool first, std::string_view instance) const {
  const NetlistDb& db = first ? db1_ : db2_;
  const Cell& cell = db.cells[first ? cell1_ : cell2_];
  for (const auto& i : cell.instances) {
    if (i.name == instance && i.cell < db.cells.size() && !db.cells[i.cell].ports.empty()) {
      return db.cells[i.cell].ports.front().name;
    }
  }
  return {};
}

ConsoleOutput ConsoleComparison::print_classes(bool nets, bool list) const {
  ConsoleOutput out;
  if (!comparison_->initialized()) {
    return out;
  }
  for (const auto& listed : comparison_->classes(nets)) {
    if (list) {
      out.result += (out.result.empty() ? "" : " ") + listed_class(listed);
      continue;
    }
    print_class(out, listed, nets);
  }
  return out;
}

}  // namespace hefesto::lvs
