// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `--netgen` console's interactive comparison (see console_compare.hpp;
// decision row R13-LVS-2, texts of the NG-ALG-07 and NG-SET-11 captures).
//
// Owner: LVSHIER.

#include "hefesto/lvs/hier/console_compare.hpp"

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

}  // namespace hefesto::lvs
