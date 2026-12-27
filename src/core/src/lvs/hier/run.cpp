// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// run_lvs: the hierarchical flow of the `lvs` command (lvs-hierarchy
// "Compare queue construction", "lvs per-pair flow", "Final result",
// "Hierarchy depth limit"; lvs-reports "Subcircuit summary section",
// "Result classification"). Pairs are compared one after the other on the
// calling (worker) thread; each comparison holds its own state (Q-LVS-34).
//
// Owner: LVSHIER.

#include "hefesto/lvs/hier/run.hpp"

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/lvs/hier/codes.hpp"
#include "hefesto/lvs/hier/hierarchy.hpp"
#include "hefesto/lvs/net/names.hpp"
#include "hefesto/lvs/reduce/reduce.hpp"
#include "hefesto/lvs/report/format.hpp"
#include "lvs/hier/fragments.hpp"
#include "lvs/hier/partners.hpp"
#include "lvs/hier/run_state.hpp"

namespace hefesto::lvs {

PairStatus status_of_unique(int unique) noexcept {
  switch (unique) {
    case 1:
      return PairStatus::match;
    case -3:
      return PairStatus::match_property_errors;
    case -2:
      return PairStatus::match_port_errors;
    case -4:
      return PairStatus::match_port_property_errors;
    case 0:
      return PairStatus::symmetric;
    case -1:
      return PairStatus::black_box;
    default:
      return PairStatus::mismatch;
  }
}

namespace hier_detail {

/// netgen's description of a cell (lvs::describe_cell; M9 R11).
std::string describe_text(const NetlistDb& db, CellId id, bool netgen_compat);

namespace {

using Classes = std::vector<std::pair<std::string, std::string>>;

std::string cell_label(const Cell& cell) {
  return cell.name + "(" + std::to_string(cell.file) + ")";
}

/// Distinct nets that reach a device pin.
std::uint64_t connected_nets(const Cell& cell) {
  std::vector<bool> seen(cell.nets.size() + 1, false);
  std::uint64_t n = 0;
  for (const auto& instance : cell.instances) {
    for (const NetId net : instance.connections) {
      if (net != kNoNet && net < seen.size() && !seen[net]) {
        seen[net] = true;
        ++n;
      }
    }
  }
  return n;
}

/// The net counts of a `Contents of circuit N:` block: the cell's nets
/// other than those of disconnected ports, and the disconnected ports
/// (ports whose net reaches no device pin; proxy ports left out). The NG-*
/// captures count a net no device reaches when it is no port (NG-SET-08's
/// `m`, NG-PROP-12's drain left by a parallel merge).
struct NetCounts {
  std::uint64_t nets = 0;
  std::uint64_t loose_pins = 0;
};

NetCounts net_counts(const Cell& cell) {
  std::vector<bool> used(cell.nets.size() + 1, false);
  for (const auto& instance : cell.instances) {
    for (const NetId net : instance.connections) {
      if (net != kNoNet && net < used.size()) {
        used[net] = true;
      }
    }
  }
  NetCounts counts;
  std::vector<bool> loose(cell.nets.size() + 1, false);
  for (const auto& port : cell.ports) {
    if (port.proxy || (port.net != kNoNet && port.net < used.size() && used[port.net])) {
      continue;
    }
    ++counts.loose_pins;
    if (port.net != kNoNet && port.net < loose.size()) {
      loose[port.net] = true;
    }
  }
  const auto loose_nets = static_cast<std::uint64_t>(std::count(loose.begin(), loose.end(), true));
  counts.nets = cell.nets.size() - loose_nets;
  return counts;
}

/// `text` padded with spaces to `width` (longer text is kept whole).
std::string padded(std::string text, std::size_t width) {
  if (text.size() < width) {
    text.append(width - text.size(), ' ');
  }
  return text;
}

/// `n` right-aligned in `width` columns.
std::string right_aligned(std::uint64_t n, std::size_t width) {
  std::string text = std::to_string(n);
  return text.size() < width ? std::string(width - text.size(), ' ') + text : text;
}

/// The console-only `Contents of circuit N:` block (lvs-reports "Log and
/// console routing", scenario "Contents block text"; the column widths and
/// the disconnected-pin count are the NG-* captures', M9 R10).
std::string contents(const NetlistDb& db, CellId id, int circuit, bool netgen_compat) {
  return "Contents of circuit " + std::to_string(circuit) + ":  " + describe_text(db, id, netgen_compat);
}

}  // namespace

std::string describe_text(const NetlistDb& db, CellId id, bool netgen_compat) {
  const Cell& cell = db.cells[id];
  std::string text = "Circuit: '" + cell.name + "'\n";
  text += "Circuit " + cell.name + " contains " + std::to_string(cell.instances.size()) + " device instances.\n";
  for (const auto& entry : class_counts(db, id)) {
    text += "  Class: " + padded(entry.name, 21) + " instances: " + right_aligned(entry.count, 3) + "\n";
  }
  const NetCounts counts = net_counts(cell);
  text += "Circuit contains " + std::to_string(counts.nets) + " nets";
  // No disconnected pins for a black box (NG-HIER-06's `adc` under
  // -blackbox), nor with netgen-compat ON for a cell read from structural
  // Verilog, whose disconnected nodes are not logged either (R6-26).
  const bool quiet = is_black_box(cell) || (netgen_compat && cell.flags.verilog);
  const auto loose = quiet ? 0 : counts.loose_pins;
  if (loose > 0) {
    text += ", and " + std::to_string(loose) + (loose == 1 ? " disconnected pin" : " disconnected pins");
  }
  return text + ".\n";
}

namespace {

/// The two counts of a pair once reduced: `Circuit 1 contains <a> <what>,`
/// then circuit 2's, and ` *** MISMATCH ***` when they differ.
std::string count_line(std::uint64_t a, std::uint64_t b, std::string_view what, std::string_view gap) {
  std::string line = "Circuit 1 contains " + std::to_string(a) + " " + std::string{what} + "," + std::string{gap} +
                     "Circuit 2 contains " + std::to_string(b) + " " + std::string{what} + ".";
  return a == b ? line : line + " *** MISMATCH ***";
}

}  // namespace

void print_contents(RunState& state, CellId cell1, CellId cell2) {
  const bool compat = state.options.netgen_compat;
  state.text("\n" + contents(state.db1, cell1, 1, compat) + contents(state.db2, cell2, 2, compat), true);
}

namespace {

std::string file_name(const NetlistDb& db, CellId cell);

class PairRun {
 public:
  PairRun(RunState& state, CellId cell1, CellId cell2, bool top)
      : state_(state), c1_(cell1), c2_(cell2), top_(top), cells_{&state.db1, cell1, &state.db2, cell2} {}

  /// The whole per-pair flow; false when the run was cancelled.
  bool run(std::optional<Comparison>& top_comparison, int& top_unique);
  /// M9 R13: the flow up to the comparison, for the console's `compare`
  /// (preparation, reduction and the summary); nullptr when halted.
  std::unique_ptr<Comparison> prepare_console();

 private:
  [[nodiscard]] const Cell& first() const { return state_.db1.cells[c1_]; }
  [[nodiscard]] const Cell& second() const { return state_.db2.cells[c2_]; }

  bool reduce_pair();
  void summary();
  [[nodiscard]] CompareOptions compare_options() const;
  void compare(Comparison& comparison);
  void keep_folded_records(const Comparison& comparison);
  void mismatch_reports(Comparison& comparison);
  void not_equivalent_reports();
  bool mismatched() const { return !equivalent_ || unique_ == 0 || unique_ == -2 || unique_ == -4; }
  void decide_flattening();
  void pins(const Comparison& comparison);
  void flatten_pair();
  void console_files(const std::string& what);
  void fill_references();
  void add_reference(int circuit, ObjectReference::Kind kind, const std::string& name);
  template <typename Fragment>
  void add_fragment_references(const std::vector<MismatchClass<Fragment>>& classes, ObjectReference::Kind kind);

  RunState& state_;
  CellId c1_;
  CellId c2_;
  bool top_;
  PairCells cells_;
  PairReport report_;
  PairResult pair_;
  bool equivalent_ = true;
  int unique_ = -1;
  bool to_flatten_ = false;
  bool black_box_pair_ = false;
};

bool PairRun::reduce_pair() {
  const ReduceOptions options{state_.options.netgen_compat, state_.options.parallel_open, state_.options.cancel};
  bool modified = false;
  for (const bool one : {true, false}) {
    const auto summary = reduce(state_.db(one), one ? c1_ : c2_, options);
    for (const auto& line : summary.log) {
      state_.log(line);
    }
    for (const auto& d : summary.diagnostics) {
      state_.result.diagnostics.push_back(d);
    }
    if (summary.cancelled) {
      return false;
    }
    modified = modified || summary.modified();
  }
  // A pair with an empty circuit stops at the comparison's `Circuit <c>
  // contains no devices.` (lvs-comparison-algorithm "Comparison graph"),
  // which the console shows after an empty line (NG-HIER-16).
  if (first().instances.empty() || second().instances.empty()) {
    if (!black_box_pair_) {
      state_.console("");
    }
    return true;
  }
  if (modified) {
    state_.text("\nCircuit was modified by parallel/series device merging.\nNew circuit summary:\n", true);
    print_contents(state_, c1_, c2_);
  }
  state_.text("\n" + count_line(first().instances.size(), second().instances.size(), "devices", " ") + "\n" +
                  count_line(connected_nets(first()), connected_nets(second()), "nets", "    ") + "\n\n",
              true);
  return true;
}

void PairRun::summary() {
  const auto entries1 = class_counts(state_.db1, c1_);
  const auto entries2 = class_counts(state_.db2, c2_);
  const auto identity = state_.identity();
  std::vector<bool> used(entries2.size(), false);
  std::vector<SummaryRow> rows;
  for (const auto& e1 : entries1) {
    std::size_t j = 0;
    while (j < entries2.size() && (used[j] || !identity.same(e1.name, entries2[j].name))) {
      ++j;
    }
    report_.devices1.push_back(DeviceCount{e1.name, e1.count});
    if (j == entries2.size()) {
      rows.push_back(SummaryRow{format_class_count(e1), "(no matching element)"});
      report_.devices2.push_back(DeviceCount{"(no matching element)", 0});
      continue;
    }
    used[j] = true;
    const auto& e2 = entries2[j];
    rows.push_back(SummaryRow{format_class_count(e1),
                              format_class_count(e2) + (e1.count == e2.count ? "" : " **Mismatch**")});
    report_.devices2.push_back(DeviceCount{e2.name, e2.count});
  }
  for (std::size_t j = 0; j < entries2.size(); ++j) {
    if (!used[j]) {
      rows.push_back(SummaryRow{"(no matching element)", format_class_count(entries2[j])});
      report_.devices1.push_back(DeviceCount{"(no matching element)", 0});
      report_.devices2.push_back(DeviceCount{entries2[j].name, entries2[j].count});
    }
  }
  report_.nets1 = connected_nets(first());
  report_.nets2 = connected_nets(second());
  if (first().instances.empty() || second().instances.empty()) {
    // lvs-reports "Pairs without devices": no summary when either circuit
    // holds no devices (NG-PROP-08 both, NG-HIER-16 circuit 2 alone).
    return;
  }
  state_.text(summary_section(first().name, second().name, rows, report_, state_.options.widths), false);
}

void PairRun::mismatch_reports(Comparison& comparison) {
  const auto bad = comparison.verify(VerifyOption::none, true);
  const auto matching = comparison.matching();
  report_.bad_nets = net_classes(cells_, bad, matching);
  report_.bad_elements = device_classes(cells_, bad, matching);
}

/// The reports of `verify` (no option) for a pair that is not equivalent;
/// a report with no fragments is not written (NG-PIN-05).
void PairRun::not_equivalent_reports() {
  const auto& widths = state_.options.widths;
  if (!report_.bad_nets.empty()) {
    state_.text(net_report(first().name, second().name, report_.bad_nets, widths), false);
  }
  if (!report_.bad_elements.empty()) {
    state_.text(device_report(first().name, second().name, report_.bad_elements, widths), false);
  }
  state_.log("Netlists do not match.");
  // R6-18 (both modes; NG-PIN-05, NG-HIER-11, -12, NG-PIN-07).
  state_.log("Port matching may fail to disambiguate symmetries.");
}

void PairRun::compare(Comparison& comparison) {
  comparison.converge();
  const auto equivalent = comparison.verify(VerifyOption::equivalent, false);
  equivalent_ = equivalent.value.value_or(-1) != 0;
  report_.converged = comparison.initialized();
  if (equivalent_) {
    pair_ = comparison.resolve();
    unique_ = comparison.verify(VerifyOption::unique, false).value.value_or(-1);
  } else {
    pair_ = comparison.result();
  }
  if (report_.converged) {
    mismatch_reports(comparison);
  }
  for (const auto& line : pair_.log) {
    line.console_only ? state_.console(line.text) : state_.log(line.text);
  }
  const auto& widths = state_.options.widths;
  if (!equivalent_) {
    not_equivalent_reports();
    return;
  }
  if (unique_ == 0) {
    state_.log("   Networks match locally but not globally.");
    state_.log("   Probably connections are swapped.");
    state_.log("   Check the end of logfile " + state_.options.log_name + " for implicated nodes.");
    if (comparison.verify(VerifyOption::nodes, false).net_report) {
      state_.text(net_report(first().name, second().name, report_.bad_nets, widths), false);
    }
  }
  if (unique_ == -3 || unique_ == -4) {
    state_.result.property_error_cells.push_back(first().name);
    state_.result.property_errors.insert(state_.result.property_errors.end(), pair_.property_errors.begin(),
                                         pair_.property_errors.end());
  }
  report_.properties = property_pairs(cells_, pair_.property_errors);
}

/// R16-LVS-3: with netgen-compat ON an equivalent pair leaves its devices
/// with the property records its checks combined, passed or failed, so a
/// later `lvs` on the console's kept databases sees one record with the
/// combined values (NG-PROP-05: circuit 1's two W=1u fingers are one W=2u
/// device in the second run; probes NG-PROP-P1 and -P3: also after a failed
/// check). They are written when the run ends (write_folded_records), so
/// this run's later checks see the records reduction left. OFF keeps those
/// records, so each run combines them under its own setup.
void PairRun::keep_folded_records(const Comparison& comparison) {
  if (!state_.options.netgen_compat || !equivalent_) {
    return;
  }
  for (auto& folded : comparison.folded_records()) {
    state_.folded.push_back(FoldedWrite{folded.first ? c1_ : c2_, std::move(folded)});
  }
}

void PairRun::decide_flattening() {
  if (!mismatched() || top_) {
    return;
  }
  auto& p1 = state_.prohibited1;
  auto& p2 = state_.prohibited2;
  if (!state_.listed1[c1_] && !state_.listed2[c2_]) {
    to_flatten_ = true;  // R6-8 ON: a cell a pattern prohibited is not flattened (may_flatten)
    return;
  }
  state_.echo("  Continuing with black-boxed subcircuits " + first().name + " " + second().name);
  console_files("Will not flatten instances of ");
  state_.result.failed_subcells.push_back(cell_label(first()));
  state_.result.failed_subcells.push_back(cell_label(second()));
  p1[c1_] = true;
  p2[c2_] = true;
  state_.listed1[c1_] = true;
  state_.listed2[c2_] = true;
  report_.black_boxed = true;
}

/// netgen-compat ON (M9 R11, NG-REP-01; row R11-LVS-8): the pin
/// pairs of the `-list` result in netgen's order, by the order in which
/// circuit 1's instances first reach each pin's net (ports whose net no
/// instance reaches keep their order after them); each pair stays paired.
void netgen_pin_order(const Cell& cell, std::vector<std::string>& pins1, std::vector<std::string>& pins2) {
  if (pins1.size() != cell.ports.size() || pins2.size() != pins1.size()) {
    return;
  }
  std::vector<std::size_t> first_use(cell.nets.size() + 1, SIZE_MAX);
  std::size_t next = 0;
  for (const auto& instance : cell.instances) {
    for (const NetId net : instance.connections) {
      if (net != kNoNet && net < first_use.size() && first_use[net] == SIZE_MAX) {
        first_use[net] = next++;
      }
    }
  }
  std::vector<std::size_t> order(pins1.size());
  for (std::size_t i = 0; i < order.size(); ++i) {
    order[i] = i;
  }
  const auto rank = [&](std::size_t i) {
    const NetId net = cell.ports[i].net;
    return net != kNoNet && net < first_use.size() ? first_use[net] : SIZE_MAX;
  };
  std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return rank(a) < rank(b); });
  std::vector<std::string> sorted1;
  std::vector<std::string> sorted2;
  for (const std::size_t i : order) {
    sorted1.push_back(pins1[i]);
    sorted2.push_back(pins2[i]);
  }
  pins1 = std::move(sorted1);
  pins2 = std::move(sorted2);
}

void PairRun::pins(const Comparison& comparison) {
  const bool black_box = equivalent_ && unique_ == -1;
  if (!(top_ || (equivalent_ && unique_ != 0) || report_.black_boxed)) {
    return;
  }
  const auto matching = comparison.matching();
  PinMatchInput input;
  // A black-boxed pair is matched as a pair of placeholders: no partition
  // (NG-HIER-11, NG-PIN-07 write the placeholder warning for it; row
  // R6-19).
  if (report_.black_boxed) {
    state_.db1.cells[c1_].flags.placeholder = true;
    state_.db2.cells[c2_].flags.placeholder = true;
  }
  input.matching = comparison.initialized() && !report_.black_boxed ? &matching : nullptr;
  // R13-LVS-3: a pair that is not equivalent pairs the ports of its net
  // classes (NG-PIN-02, NG-PIN-05).
  const auto classes = input.matching != nullptr && !equivalent_ ? comparison.illegal_net_classes()
                                                                 : std::vector<PartitionClass>{};
  input.classes = classes.empty() ? nullptr : &classes;
  input.empty_table = state_.options.netgen_compat && input.matching != nullptr && !equivalent_ &&
                      report_.nets1 > report_.nets2;
  input.forced = black_box || report_.black_boxed;
  input.top = top_;
  input.netgen_compat = state_.options.netgen_compat;
  input.blackbox = state_.options.blackbox;
  input.case_insensitive = state_.case_insensitive;
  auto result = match_pins(state_.db1, c1_, state_.db2, c2_, input, state_.options.widths);
  for (auto& text : result.output) {
    state_.result.output.push_back(std::move(text));
  }
  if (result.result != 2) {
    if (state_.options.netgen_compat) {
      netgen_pin_order(first(), result.pins1, result.pins2);
    }
    report_.pins = std::make_pair(result.pins1, result.pins2);
  }
  if (result.result >= 0) {
    state_.equated.emplace_back(first().name, second().name);
    state_.log("Device classes " + first().name + " and " + second().name + " are equivalent.");
  }
  if (top_) {
    state_.result.top_pin_result = result.result;
    state_.result.top_pin_mismatch = result.result == 0;
  } else if (result.result >= 0) {
    to_flatten_ = false;
  }
}

/// After an empty line, `<what><cell> in file <file>` for each circuit
/// (console only; the NG-HIER-04, NG-PIN-07 captures, M9 R10).
void PairRun::console_files(const std::string& what) {
  state_.console("");
  state_.console(what + first().name + " in file " + file_name(state_.db1, c1_));
  state_.console(what + second().name + " in file " + file_name(state_.db2, c2_));
}

void PairRun::flatten_pair() {
  if (!to_flatten_) {
    return;
  }
  state_.echo("  Flattening non-matched subcircuits " + first().name + " " + second().name);
  console_files("Flattening instances of ");
  for (const bool one : {true, false}) {
    const NetlistDb& db = state_.db(one);
    for (CellId parent = 0; parent < db.cells.size() && !state_.halted(); ++parent) {
      (void)flatten_bounded(state_, one, parent, one ? c1_ : c2_);
    }
  }
  report_.flattened = true;
}

void PairRun::add_reference(int circuit, ObjectReference::Kind kind, const std::string& name) {
  if (auto ref = state_.options.references(circuit, kind, name)) {
    report_.references.push_back(std::move(*ref));
  }
}

template <typename Fragment>
void PairRun::add_fragment_references(const std::vector<MismatchClass<Fragment>>& classes,
                                      ObjectReference::Kind kind) {
  for (const auto& cls : classes) {
    for (const auto& f : cls.first) {
      add_reference(1, kind, f.name);
    }
    for (const auto& f : cls.second) {
      add_reference(2, kind, f.name);
    }
  }
}

void PairRun::fill_references() {
  if (!state_.options.references) {
    return;
  }
  add_fragment_references(report_.bad_nets, ObjectReference::Kind::net);
  add_fragment_references(report_.bad_elements, ObjectReference::Kind::device);
  if (report_.pins) {
    for (const auto& pin : report_.pins->first) {
      add_reference(1, ObjectReference::Kind::pin, pin);
    }
    for (const auto& pin : report_.pins->second) {
      add_reference(2, ObjectReference::Kind::pin, pin);
    }
  }
}

CompareOptions PairRun::compare_options() const {
  CompareOptions options;
  options.seed = state_.options.seed;
  options.netgen_compat = state_.options.netgen_compat;
  options.cancel = state_.options.cancel;
  options.strict_topology = state_.options.strict_topology;
  options.equated_classes = state_.equated;
  options.equated = state_.options.equated;
  return options;
}

std::unique_ptr<Comparison> PairRun::prepare_console() {
  black_box_pair_ = prepare_pair(state_, c1_, c2_, top_);
  if (state_.halted() || !reduce_pair()) {
    return nullptr;
  }
  summary();
  return std::make_unique<Comparison>(state_.db1, c1_, state_.db2, c2_, compare_options());
}

bool PairRun::run(std::optional<Comparison>& top_comparison, int& top_unique) {
  black_box_pair_ = prepare_pair(state_, c1_, c2_, top_);
  if (state_.halted()) {
    return false;
  }
  report_.cell1 = first().name;
  report_.cell2 = second().name;
  report_.file1 = first().file;
  report_.file2 = second().file;
  if (!reduce_pair()) {
    return false;
  }
  summary();
  Comparison comparison{state_.db1, c1_, state_.db2, c2_, compare_options()};
  report_.has_devices = comparison.initialized();
  compare(comparison);
  fill_partners(state_.db1, c1_, state_.db2, c2_, pair_.matching, report_);  // M9 R9 (LVSCMD): cross-probing
  pair_.status = equivalent_ ? status_of_unique(unique_) : PairStatus::mismatch;
  if (pair_.cancelled) {
    state_.result.pairs.push_back(std::move(pair_));
    state_.result.reports.push_back(std::move(report_));
    return false;
  }
  keep_folded_records(comparison);
  decide_flattening();
  pins(comparison);
  flatten_pair();
  fill_references();
  state_.result.pairs.push_back(std::move(pair_));
  state_.result.reports.push_back(std::move(report_));
  if (top_) {
    top_unique = equivalent_ ? unique_ : 0;
    top_comparison.emplace(std::move(comparison));
  }
  return true;
}

/// The name of the netlist file that `cell` of `db` was read from (the cell
/// name when no file record has its number).
std::string file_name(const NetlistDb& db, CellId cell) {
  for (const auto& file : db.files) {
    if (file.number == db.cells[cell].file) {
      return file.name;
    }
  }
  return db.cells[cell].name;
}

/// A text that the `lvs` command writes with `log put`: logged, and
/// followed on the console by a console-only line end (lvs-reports "Log and
/// console routing", `put`; the NG-* captures show `Final result: ` on a
/// line of its own; M9 R10).
void put(RunState& state, const std::string& text) {
  state.text(text, false);
  state.console("");
}

/// `verify only` on the top pair after `Final result: `. A console-only
/// first line (the symmetry verdict with netgen-compat ON, Q-LVS-20) leaves
/// the log ending with `Final result: `.
void write_verdict(RunState& state, Comparison& top, const std::string& title, CellId top2) {
  if (!top.initialized() && state.options.netgen_compat) {
    // A top pair with no devices or nets: netgen names the current cell,
    // which after the reads is circuit 2's netlist file (NG-PROP-10,
    // NG-SET-08, NG-PIN-04; row R6-24). Compat OFF names the cell
    // (lvs/cmp's text).
    put(state, title);
    state.text("Verify:  cell " + file_name(state.db2, top2) + " has no elements and/or nodes.  Not checked.\n", false);
    return;
  }
  const auto verify = top.verify(VerifyOption::only, false);
  put(state, title);
  for (const auto& line : verify.lines) {
    state.text(line.text + "\n", line.console_only);
  }
}

/// The `<name>(<f>)` entries of the failed-subcell list as the log writes
/// them: netgen-compat ON writes `<name>\"(<f>)\"` with the backslashes and
/// quotes (NG-HIER-11, NG-PIN-07), OFF the entry itself (row
/// R6-20).
std::vector<std::string> failed_subcell_text(const std::vector<std::string>& labels, bool netgen_compat) {
  if (!netgen_compat) {
    return labels;
  }
  std::vector<std::string> out;
  out.reserve(labels.size());
  for (const auto& label : labels) {
    const auto open = label.rfind('(');
    out.push_back(open == std::string::npos ? label
                                            : label.substr(0, open) + "\\\"" + label.substr(open) + "\\\"");
  }
  return out;
}

/// "Final result" and the classification of "Result classification".
void final_result(RunState& state, Comparison& top, int top_unique, CellId top2) {
  LvsResult& result = state.result;
  result.final_output = result.output.size();
  const std::string title = "\nFinal result: ";
  if (result.top_pin_mismatch || !result.failed_subcells.empty()) {
    put(state, title);
    if (!result.failed_subcells.empty()) {
      put(state, "Subcell(s) failed matching.\n");
    }
    if (result.top_pin_mismatch) {
      put(state, "Top level cell failed pin matching.\n");
    }
  } else {
    write_verdict(state, top, title, top2);
  }
  const auto list = [&state](const std::string& heading, const std::vector<std::string>& names) {
    std::string body = "\n" + heading + "\n ";
    for (std::size_t i = 0; i < names.size(); ++i) {
      body += (i == 0 ? "" : "\n ") + names[i];
    }
    put(state, body + "\n");
  };
  if (!result.property_error_cells.empty()) {
    list("The following cells had property errors:", result.property_error_cells);
  }
  if (!result.failed_subcells.empty()) {
    list("The following subcells failed to match:", failed_subcell_text(result.failed_subcells,
                                                                        state.options.netgen_compat));
  }
  state.console("LVS Done.");
  result.clean = !result.top_pin_mismatch && result.failed_subcells.empty() &&
                 result.property_error_cells.empty() && top_unique == 1;
}

/// The cells of `db` that `-noflatten` prohibits from flattening (R6-8,
/// approved 2026-12-01, option (A)): each entry is matched as `^<entry>$`;
/// with `netgen-compat` ON only the first matching cell in the netlist's
/// cell read order (Q-LVS-2: cell id order; netgen's hash order cannot be
/// copied) is prohibited, with OFF every matching cell.
void prohibit_noflatten(const NetlistDb& db, const RunOptions& options, std::vector<bool>& prohibited) {
  for (const auto& pattern : options.noflatten) {
    for (std::size_t id = 0; id < db.cells.size(); ++id) {
      if (pattern_matches(pattern, db.cells[id].name)) {
        prohibited[id] = true;
        if (options.netgen_compat) {
          break;
        }
      }
    }
  }
}

/// The cells of `db` named by `flatten prohibit` (`names`).
std::vector<bool> named_cells(const NetlistDb& db, const std::vector<std::string>& names) {
  std::vector<bool> named(db.cells.size(), false);
  for (std::size_t id = 0; id < db.cells.size(); ++id) {
    const Cell& cell = db.cells[id];
    named[id] = std::any_of(names.begin(), names.end(), [&cell](const std::string& name) {
      return names_equal(name, cell.name, cell.flags.case_insensitive);
    });
  }
  return named;
}

/// The cells of `db` that `options` prohibits from flattening.
std::vector<bool> prohibited_cells(const NetlistDb& db, const RunOptions& options,
                                   const std::vector<std::string>& names) {
  auto prohibited = named_cells(db, names);
  prohibit_noflatten(db, options, prohibited);
  return prohibited;
}

/// The cells of `db` that the per-pair check of a mismatched pair finds in
/// the no-flatten list (lvs-hierarchy "lvs per-pair flow"; R6-8 (A)). ON:
/// the `flatten prohibit` cells and the cells whose name equals a
/// `-noflatten` entry as a plain string, as netgen checks; OFF: the
/// prohibited cells, the entries applied as the same anchored patterns.
std::vector<bool> listed_cells(const NetlistDb& db, const RunOptions& options, const std::vector<std::string>& names,
                               const std::vector<bool>& prohibited) {
  if (!options.netgen_compat) {
    return prohibited;
  }
  auto listed = named_cells(db, names);
  for (std::size_t id = 0; id < db.cells.size(); ++id) {
    const std::string& name = db.cells[id].name;
    listed[id] = listed[id] || std::find(options.noflatten.begin(), options.noflatten.end(), name) !=
                                   options.noflatten.end();
  }
  return listed;
}

/// Whether `pattern` names a cell of `db` by its literal name, and whether
/// it matches one as a pattern.
std::pair<bool, bool> pattern_hits(const NetlistDb& db, const std::string& pattern) {
  bool literal = false;
  bool matched = false;
  for (const Cell& cell : db.cells) {
    literal = literal || names_equal(pattern, cell.name, cell.flags.case_insensitive);
    matched = matched || pattern_matches(pattern, cell.name);
  }
  return {literal, matched};
}

/// netgen-compat ON: netgen looks a matched `-noflatten` entry up as a cell
/// name, so an entry that matches a cell only as a pattern ends `lvs` with
/// `No such cell or bad file number!` (NG-HIER-10: `{nand.*}`; NG-HIER-12:
/// `{and2}` matches nothing and the run goes on). OFF: the pattern applies
/// (R6-21, approved 2026-12-01). Composed with R6-8 (A): this check runs
/// first, so with ON a surviving entry names a cell of either netlist
/// literally or matches nothing; its first match in read order may still
/// be another cell when the entry holds pattern characters.
}  // namespace
}  // namespace hier_detail

std::optional<diag::Diagnostic> noflatten_lookup_error(const NetlistDb& db1, const NetlistDb& db2,
                                                       const RunOptions& options) {
  using hier_detail::pattern_hits;
  if (!options.netgen_compat) {
    return std::nullopt;
  }
  for (const auto& pattern : options.noflatten) {
    const auto [literal1, matched1] = pattern_hits(db1, pattern);
    const auto [literal2, matched2] = pattern_hits(db2, pattern);
    if ((matched1 || matched2) && !literal1 && !literal2) {
      return diag::make(hier_codes::kNoSuchCell, "No such cell or bad file number!");
    }
  }
  return std::nullopt;
}

std::vector<NoFlattenHit> noflatten_hits(const NetlistDb& db1, const NetlistDb& db2, const RunOptions& options) {
  std::vector<NoFlattenHit> hits;
  for (const auto& pattern : options.noflatten) {
    RunOptions one = options;
    one.noflatten = {pattern};
    for (const int circuit : {1, 2}) {
      const NetlistDb& db = circuit == 1 ? db1 : db2;
      std::vector<bool> prohibited(db.cells.size(), false);
      hier_detail::prohibit_noflatten(db, one, prohibited);
      for (CellId id = 0; id < prohibited.size(); ++id) {
        if (prohibited[id]) {
          hits.push_back(NoFlattenHit{circuit, db.cells[id].name, hier_detail::file_name(db, id)});
        }
      }
    }
  }
  return hits;
}

namespace hier_detail {
namespace {

/// The cell to compare of `circuit`, or LVS-HIER-002.
diag::Outcome<CellId> top_cell(const Circuit& circuit, int index) {
  if (circuit.top && *circuit.top < circuit.db.cells.size()) {
    return *circuit.top;
  }
  for (const auto& file : circuit.db.files) {
    if (circuit.cell.empty() || names_equal(circuit.db.cells[file.top].name, circuit.cell, true)) {
      return file.top;
    }
  }
  return diag::make(hier_codes::kNoTop, "Circuit " + std::to_string(index) + " has no cell to compare" +
                                            (circuit.cell.empty() ? std::string{"."} : ": " + circuit.cell + "."));
}

diag::Status validate(const RunOptions& options) {
  if (options.hierarchy_depth == 0 || options.hierarchy_depth > kMaxHierarchyDepth) {
    return diag::make(hier_codes::kBadDepthSetting, "The hierarchy depth limit must be between 1 and " +
                                                        std::to_string(kMaxHierarchyDepth) + " (got " +
                                                        std::to_string(options.hierarchy_depth) + ").");
  }
  return validate_widths(options.widths);
}

LvsResult input_error(LvsResult result, diag::Diagnostic error) {
  result.input_error = true;
  result.diagnostics.push_back(std::move(error));
  return result;
}

/// Compares the queue's pairs in order, then writes the final result;
/// false when the run was cancelled.
/// R16-LVS-3 (netgen-compat ON): writes the records the run's checks
/// combined into the instances, once the final result is written.
void write_folded_records(RunState& state) {
  for (auto& write : state.folded) {
    Cell& cell = state.db(write.records.first).cells.at(write.cell);
    cell.instances.at(write.records.instance).properties = std::move(write.records.records);
  }
  state.folded.clear();
}

bool run_pairs(RunState& state, const std::vector<std::pair<CellId, CellId>>& queue, ProgressSink& progress) {
  std::optional<Comparison> top;
  int top_unique = 0;
  for (std::size_t k = 0; k < queue.size(); ++k) {
    const auto [c1, c2] = queue[k];
    progress.pair_started(state.db1.cells[c1].name, state.db2.cells[c2].name, k, queue.size());
    if (state.halted() || !PairRun{state, c1, c2, k + 1 == queue.size()}.run(top, top_unique)) {
      return false;
    }
  }
  final_result(state, *top, top_unique, queue.back().second);
  write_folded_records(state);
  return true;
}

/// The two top cells and their hierarchy depths, or the input error.
struct Tops {
  CellId top1 = 0;
  CellId top2 = 0;
  std::size_t depth1 = 0;
  std::size_t depth2 = 0;
};

diag::Outcome<Tops> find_tops(const Circuit& first, const Circuit& second, const RunOptions& options) {
  if (auto status = validate(options); !status) {
    return status.error();
  }
  const auto top1 = top_cell(first, 1);
  const auto top2 = top_cell(second, 2);
  if (!top1 || !top2) {
    return !top1 ? top1.error() : top2.error();
  }
  const auto depth1 = hierarchy_depth(first.db, top1.value(), options.hierarchy_depth);
  const auto depth2 = hierarchy_depth(second.db, top2.value(), options.hierarchy_depth);
  if (!depth1 || !depth2) {
    return !depth1 ? depth1.error() : depth2.error();
  }
  return Tops{top1.value(), top2.value(), depth1.value(), depth2.value()};
}

}  // namespace
}  // namespace hier_detail

LvsResult run_lvs(Circuit first, Circuit second, const SetupState& setup, const RunOptions& options,
                  ProgressSink& progress) {
  return run_lvs_in_place(first, second, setup, options, progress);
}

LvsResult run_lvs_in_place(Circuit& first, Circuit& second, const SetupState& /*setup*/, const RunOptions& options,
                           ProgressSink& progress) {
  // The setup file's state reaches the run through `options` (lvs/cmd maps
  // SetupState onto RunOptions) and through the databases it wrote into.
  LvsResult result;
  result.netgen_compat = options.netgen_compat;
  const auto tops = hier_detail::find_tops(first, second, options);
  if (!tops) {
    return hier_detail::input_error(std::move(result), tops.error());
  }
  if (auto error = noflatten_lookup_error(first.db, second.db, options)) {
    return hier_detail::input_error(std::move(result), std::move(*error));
  }
  const auto& t = tops.value();
  hier_detail::RunState state{options, first.db, second.db, result};
  state.case_insensitive = compare_case_insensitive(first.db.cells[t.top1], second.db.cells[t.top2]);
  state.equated = options.equated_classes;
  state.prohibited1 = hier_detail::prohibited_cells(first.db, options, options.prohibited1);
  state.prohibited2 = hier_detail::prohibited_cells(second.db, options, options.prohibited2);
  state.listed1 = hier_detail::listed_cells(first.db, options, options.prohibited1, state.prohibited1);
  state.listed2 = hier_detail::listed_cells(second.db, options, options.prohibited2, state.prohibited2);
  state.kept1 = hier_detail::matched_cells(first.db);
  state.kept2 = hier_detail::matched_cells(second.db);
  const auto queue = build_compare_queue(
      QueueInput{&first.db, t.top1, t.depth1, &second.db, t.top2, t.depth2, state.identity()});
  for (const auto& [c1, c2] : queue) {
    result.queue.emplace_back(first.db.cells[c1].name, second.db.cells[c2].name);
  }
  if (!hier_detail::run_pairs(state, queue, progress)) {
    if (state.stop) {
      return hier_detail::input_error(std::move(result), *state.stop);
    }
    result.cancelled = true;
    result.diagnostics.push_back(diag::make(hier_codes::kCancelled, "LVS run cancelled."));
  }
  return result;
}

namespace hier_detail {

std::unique_ptr<Comparison> prepare_compared_pair(RunState& state, CellId cell1, CellId cell2) {
  const RunOptions& options = state.options;
  state.case_insensitive = compare_case_insensitive(state.db1.cells[cell1], state.db2.cells[cell2]);
  state.equated = options.equated_classes;
  state.prohibited1 = prohibited_cells(state.db1, options, options.prohibited1);
  state.prohibited2 = prohibited_cells(state.db2, options, options.prohibited2);
  state.listed1 = listed_cells(state.db1, options, options.prohibited1, state.prohibited1);
  state.listed2 = listed_cells(state.db2, options, options.prohibited2, state.prohibited2);
  return PairRun{state, cell1, cell2, true}.prepare_console();
}

}  // namespace hier_detail

std::string describe_cell(const NetlistDb& db, CellId id, bool netgen_compat) {
  return hier_detail::describe_text(db, id, netgen_compat);
}

}  // namespace hefesto::lvs
