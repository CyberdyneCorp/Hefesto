// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The query and output commands of setup files (lvs-setup-file "Query and
// output commands available to setup files"): `format`, `cells`, `ports`
// and the diagnostic commands, whose text is informative. Q-LVS-16 (fix,
// both netgen-compat modes): a width of zero or less is rejected and the
// widths are left unchanged. R4-3 (A), approved 2026-12-01, both modes:
// `cells` without `list` prints netgen's header and `Cell:` lines in the
// Q-LVS-2 order. R4-2 (B): `readnet` and `readlib` read (read.cpp);
// `writenet` is refused.
//
// Owner: LVSSETUP.

#include <algorithm>
#include <array>
#include <set>

#include "hefesto/lvs/hier/run.hpp"
#include "runtime.hpp"

namespace hefesto::lvs::setup {

namespace {

constexpr std::array<std::string_view, 12> kDiagnostic{"nodes",   "elements", "instances", "contents",
                                                       "describe", "leaves",   "log",       "readnet",
                                                       "readlib",  "writenet", "canonical", "help"};

/// Whether `out` already covers the database file of `netlist` (a read into
/// an existing number adds a second entry for it).
bool covered(const std::vector<const Netlist*>& out, const Netlist& netlist) {
  return std::any_of(out.begin(), out.end(), [&netlist](const Netlist* n) {
    return n->circuit == netlist.circuit && n->local == netlist.local;
  });
}

/// The netlists a `cells` query covers: those of `reference`, or all.
diag::Outcome<std::vector<const Netlist*>> netlists_of(Runtime& runtime, const std::string* reference) {
  std::vector<const Netlist*> out;
  if (reference == nullptr) {
    for (const auto& netlist : runtime.netlists()) {
      if (!covered(out, netlist)) {
        out.push_back(&netlist);
      }
    }
    return out;
  }
  auto cells = runtime.resolve(*reference);
  if (!cells) {
    return cells.error();
  }
  for (const auto& target : cells.value().targets) {
    const Netlist* netlist = runtime.netlist_of(*target.circuit, target.cell);
    if (netlist != nullptr && !covered(out, *netlist)) {
      out.push_back(netlist);
    }
  }
  return out;
}

struct CellsQuery {
  bool list = false;
  bool all = false;
  bool top = false;
  const std::string* reference = nullptr;
};

/// One cell of a `cells` query.
struct CellEntry {
  std::string name;
  std::uint64_t instanced = 0;
  bool primitive = false;
  bool top = false;
};

/// The instances of each cell of `db` in the cells of file `file`.
std::vector<std::uint64_t> instance_counts(const NetlistDb& db, FileNumber file) {
  std::vector<std::uint64_t> counts(db.cells.size(), 0);
  for (const Cell& cell : db.cells) {
    if (cell.file != file) {
      continue;
    }
    for (const auto& instance : cell.instances) {
      ++counts.at(instance.cell);
    }
  }
  return counts;
}

/// The cells of `netlist` in the order of Q-LVS-2 (R4-3): the cell named
/// after the file first, then the others in the order they were read (the
/// SPICE reader makes the file's cell last). With netgen-compat ON the
/// calls made before a placeholder was defined are not counted (R8-5).
std::vector<CellEntry> netlist_cells(const Netlist& netlist, bool netgen_compat) {
  const auto& db = netlist.circuit->db;
  const auto counts = instance_counts(db, netlist.local);
  std::vector<CellEntry> entries;
  for (CellId id = 0; id < db.cells.size(); ++id) {
    const Cell& cell = db.cells[id];
    if (cell.file != netlist.local) {
      continue;
    }
    const std::uint64_t before = netgen_compat ? std::min(cell.calls_before_definition, counts[id]) : 0;
    entries.push_back(CellEntry{cell.name, counts[id] - before, is_primitive(cell.device_class),
                                cell.flags.top || id == netlist.top});
  }
  std::stable_partition(entries.begin(), entries.end(),
                        [&netlist](const CellEntry& entry) { return entry.name == netlist.name; });
  return entries;
}

bool selected(const CellEntry& entry, const CellsQuery& query) noexcept {
  return (!query.top || entry.top) && (query.all || !entry.primitive);
}

/// R4-3 (A), approved 2026-12-01, both modes: netgen's header. netgen
/// counts the bins of its hash table that hold a cell; Hefesto keeps no
/// such table and takes one cell per bin, `min(n, 1000)` bins (row
/// R8-2; NG-READ-03 and NG-READ-07 have no collision).
std::string hash_header(std::size_t total) {
  constexpr std::size_t kBins = 1000;
  const std::size_t used = std::min(total, kBins);
  // n/u with two decimals, rounded half up, independent of the C locale.
  const std::size_t hundredths = used == 0 ? 0 : (total * 200 + used) / (2 * used);
  const std::string cents = std::to_string(100 + hundredths % 100).substr(1);
  return "Hash table: " + std::to_string(used) + " of " + std::to_string(kBins) + " bins used; " +
         std::to_string(total) + " cells total (" + std::to_string(hundredths / 100) + "." + cents + " per bin)";
}

/// The words of `cells`; false when there are two cell references.
bool parse_cells_query(const Words& words, CellsQuery& query) {
  for (const auto& word : words) {
    if (word == "list") {
      query.list = true;
    } else if (word == "-all") {
      query.all = true;
    } else if (word == "-top") {
      query.top = true;
    } else if (query.reference == nullptr) {
      query.reference = &word;
    } else {
      return false;
    }
  }
  return true;
}

/// R4-3: the header counts every cell, primitives included; the lines name
/// the cells the options select.
void print_cells(Runtime& runtime, const std::vector<CellEntry>& entries, const CellsQuery& query) {
  runtime.print(hash_header(entries.size()));
  for (const auto& entry : entries) {
    if (selected(entry, query)) {
      runtime.print("Cell: " + entry.name + " (instanced " + std::to_string(entry.instanced) + " times)");
    }
  }
}

diag::Outcome<Target> one_cell(Runtime& runtime, const Words& words, std::string_view usage) {
  if (words.size() != 1) {
    return wrong_args(usage).diagnostics.front();
  }
  auto cells = runtime.resolve(words[0]);
  if (!cells) {
    return cells.error();
  }
  return cells.value().targets.front();
}

cmd::CommandResult print_lines(Runtime& runtime, const std::vector<std::string>& lines) {
  for (const auto& line : lines) {
    runtime.print(line);
  }
  return cmd::CommandResult::success();
}

/// M9 R11: netgen's description (NG-READ-03), the text of the console's
/// contents block (lvs/hier describe_cell).
std::vector<std::string> describe(const NetlistDb& db, const Cell& cell) {
  const auto id = static_cast<CellId>(&cell - db.cells.data());
  std::vector<std::string> lines;
  const std::string text = describe_cell(db, id, true);
  std::size_t start = 0;
  while (start < text.size()) {
    const auto end = text.find('\n', start);
    lines.push_back(text.substr(start, end - start));
    start = end + 1;
  }
  return lines;
}

/// One line per instance of `cell`, as `line` writes it.
template <typename Line>
std::vector<std::string> instance_lines(const Cell& cell, Line line) {
  std::vector<std::string> lines;
  lines.reserve(cell.instances.size());
  for (const auto& instance : cell.instances) {
    lines.push_back(line(instance));
  }
  return lines;
}

/// The sorted names of the primitive classes `cell` instantiates.
std::vector<std::string> leaf_lines(const NetlistDb& db, const Cell& cell) {
  std::set<std::string> leaves;
  for (const auto& instance : cell.instances) {
    if (is_primitive(db.cells.at(instance.cell).device_class)) {
      leaves.insert(db.cells.at(instance.cell).name);
    }
  }
  return {leaves.begin(), leaves.end()};
}

std::vector<std::string> cell_lines(const NetlistDb& db, const Cell& cell, std::string_view name) {
  if (name == "nodes") {
    std::vector<std::string> lines;
    for (const auto& net : cell.nets) {
      lines.push_back(net.name);
    }
    return lines;
  }
  if (name == "elements" || name == "instances") {
    return instance_lines(cell, [](const Instance& instance) { return instance.name; });
  }
  if (name == "contents") {
    return contents_lines(db, cell);
  }
  return name == "leaves" ? leaf_lines(db, cell) : describe(db, cell);
}

}  // namespace

std::span<const std::string_view> diagnostic_command_names() noexcept {
  return kDiagnostic;
}

cmd::CommandResult format_command(Runtime& runtime, const Words& words) {
  SetupState& state = runtime.state();
  if (words.empty()) {
    return cmd::CommandResult::success(cmd::Value::List{state.column_left, state.column_right});
  }
  if (words.size() > 2) {
    return wrong_args("format [<width1> [<width2>]]");
  }
  const auto left = parse_integer(words[0]);
  const auto right = words.size() == 2 ? parse_integer(words[1]) : left;
  if (!left || !right) {
    return command_error("expected integer but got \"" + (left ? words[1] : words[0]) + "\"");
  }
  if (*left <= 0 || *right <= 0) {
    return cmd::CommandResult::success("Column width cannot be zero or less");  // Q-LVS-16: not applied
  }
  constexpr std::int64_t kMaxWidth = 4096;  // a report line stays bounded
  state.column_left = static_cast<int>(std::min(*left, kMaxWidth));
  state.column_right = static_cast<int>(std::min(*right, kMaxWidth));
  return cmd::CommandResult::success();
}

cmd::CommandResult cells_command(Runtime& runtime, const Words& words) {
  CellsQuery query;
  if (!parse_cells_query(words, query)) {
    return wrong_args("cells [list] [-all] [-top] [<valid_cellname>]");
  }
  auto netlists = netlists_of(runtime, query.reference);
  if (!netlists) {
    return command_error(netlists.error().text);
  }
  std::vector<CellEntry> entries;
  for (const Netlist* netlist : netlists.value()) {
    auto more = netlist_cells(*netlist, runtime.context().netgen_compat);
    entries.insert(entries.end(), more.begin(), more.end());
  }
  if (query.list) {
    cmd::Value::List out;
    for (const auto& entry : entries) {
      if (selected(entry, query)) {
        out.emplace_back(entry.name);
      }
    }
    return cmd::CommandResult::success(std::move(out));
  }
  print_cells(runtime, entries, query);
  return cmd::CommandResult::success();
}

cmd::CommandResult ports_command(Runtime& runtime, const Words& words) {
  auto target = one_cell(runtime, words, "ports <valid_cellname>");
  if (!target) {
    return command_error(target.error().text);
  }
  std::vector<std::string> names;
  const Cell& cell = target.value().get();
  // R13-LVS-1 (both modes): the unnamed port of a cell defined without
  // ports prints as `(no pins)` (NG-READ-04).
  for (const auto& port : cell.ports) {
    names.push_back(port.name.empty() ? std::string{"(no pins)"} : port.name);
  }
  names.push_back("Cell " + cell.name + " contains " + std::to_string(cell.ports.size()) + " ports.");
  return print_lines(runtime, names);
}

cmd::CommandResult diagnostic_command(Runtime& runtime, std::string_view name, const Words& words) {
  if (name == "log") {
    return cmd::CommandResult::success();  // the report log starts with the comparison (lvs-reports)
  }
  if (name == "help") {
    return print_lines(runtime, std::vector<std::string>(kDiagnostic.begin(), kDiagnostic.end()));
  }
  if (name == "readnet" || name == "readlib") {
    return read_command(runtime, name == "readlib", words);
  }
  if (name == "writenet") {
    // R4-2 (B), approved 2026-12-01: a decision deviation, both modes.
    return command_error("writenet: not available while a setup file is evaluated");
  }
  if (name == "nodes" && words.size() == 1 && runtime.context().console_command) {
    // M9 R11: netgen's top-level `nodes` takes an element and a separate
    // cell and file, so one cell reference is a usage error (NG-READ-08).
    return wrong_args("nodes ?element? ?cell file?");
  }
  auto target = one_cell(runtime, words, std::string{name} + " <valid_cellname>");
  if (!target) {
    return command_error(target.error().text);
  }
  const Target& t = target.value();
  if (name == "canonical") {
    return cmd::CommandResult::success(cmd::Value::List{t.get().name, static_cast<std::int64_t>(t.number)});
  }
  return print_lines(runtime, cell_lines(t.circuit->db, t.get(), name));
}

}  // namespace hefesto::lvs::setup
