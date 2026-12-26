// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `--netgen` console's interactive comparison (see console_compare.hpp;
// decision row R13-LVS-2, texts of the NG-ALG-07 and NG-SET-11 captures).
//
// Owner: LVSHIER.

#include "hefesto/lvs/hier/console_compare.hpp"

#include <algorithm>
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

/// One class of `print`: its kind, legality and members (`(1)` circuit 1,
/// `(2)` circuit 2), or with `list` its names appended as one Tcl list.
void print_class(ConsoleOutput& out, const ListedClass& listed, bool nets, std::string* list) {
  if (list != nullptr) {
    std::string group;
    for (const auto* side : {&listed.first, &listed.second}) {
      for (const auto& name : *side) {
        group += (group.empty() ? "" : " ") + name;
      }
    }
    *list += (list->empty() ? "{" : " {") + group + "}";
    return;
  }
  print(out, std::string{nets ? "Net" : "Element"} + " class (" + (listed.legal ? "legal" : "illegal") + "):");
  for (const auto& name : listed.first) {
    print(out, "  (1) " + name);
  }
  for (const auto& name : listed.second) {
    print(out, "  (2) " + name);
  }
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
  if (!comparison_->initialized()) {
    return uninitialized();
  }
  ConsoleOutput out;
  const auto classes = comparison_->symmetries();
  if (classes.empty()) {
    print(out, "No symmetries found.");
    return out;
  }
  for (std::size_t c = 0; c < classes.size(); ++c) {
    print(out, "Symmetry group " + std::to_string(c + 1) + ":");
    for (const auto& member : classes[c]) {
      print(out, "  " + member);
    }
  }
  return out;
}

std::optional<std::string> ConsoleComparison::partner(bool nodes, std::string_view name) const {
  const Cell& first = db1_.cells[cell1_];
  const Cell& second = db2_.cells[cell2_];
  const Matching matched = comparison_->matching();
  if (nodes) {
    for (const auto& [a, b] : matched.nets) {
      if (first.net(a).name == name) {
        return second.net(b).name;
      }
      if (second.net(b).name == name) {
        return first.net(a).name;
      }
    }
    return std::nullopt;
  }
  for (const auto& [a, b] : matched.devices) {
    if (first.instances[a].name == name) {
      return second.instances[b].name;
    }
    if (second.instances[b].name == name) {
      return first.instances[a].name;
    }
  }
  return std::nullopt;
}

ConsoleOutput ConsoleComparison::matching(std::optional<bool> nodes, std::string_view name) const {
  ConsoleOutput out;
  std::optional<std::string> found;
  for (const bool kind : {true, false}) {
    if (!found && nodes.value_or(kind) == kind) {
      found = partner(kind, name);
    }
  }
  if (!found) {
    out.errors.push_back("No matching node or element for " + std::string{name} + ".");
    return out;
  }
  out.result = *found;
  return out;
}

ConsoleOutput ConsoleComparison::print_classes(const std::vector<std::string>& args) const {
  if (!comparison_->initialized()) {
    return uninitialized();
  }
  const auto has = [&](std::string_view word) { return std::find(args.begin(), args.end(), word) != args.end(); };
  const bool list = has("-list");
  ConsoleOutput out;
  if (has("queue")) {
    return out;  // the console's pair is the last one: the queue is empty
  }
  for (const bool nets : {false, true}) {
    if ((nets && has("elements")) || (!nets && has("nodes"))) {
      continue;
    }
    std::string words;
    for (const auto& listed : comparison_->classes(nets)) {
      if ((has("legal") && !listed.legal) || (has("illegal") && listed.legal)) {
        continue;
      }
      print_class(out, listed, nets, list ? &words : nullptr);
    }
    if (list) {
      out.result += (out.result.empty() || words.empty() ? "" : " ") + words;
    }
  }
  return out;
}

}  // namespace hefesto::lvs
