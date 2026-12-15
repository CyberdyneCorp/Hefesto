// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Black-box LVS integration and sign-off evidence (hefesto/digital/netlist/
// netlist.hpp; digital-flow-mixed-signal "LVS with black-boxed blocks").
// Native: nothing here reads the magic-compat setting (design D5).
//
// Owner: MIXED.

#include "hefesto/digital/netlist/netlist.hpp"

#include <algorithm>
#include <cctype>
#include <map>
#include <set>

#include "digital/reports/text_util.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/digital/block/pins/pins.hpp"
#include "hefesto/digital/block/store/store.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/place/place.hpp"
#include "hefesto/digital/results/metrics.hpp"

namespace hefesto::digital::netlist {

namespace {

using reports::detail::tokens;
using reports::detail::trim;

std::string lower(std::string_view text) {
  std::string out{text};
  std::transform(out.begin(), out.end(), out.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return out;
}

// SPICE lines with `+` continuations joined and comment lines dropped.
std::vector<std::string> spice_lines(std::string_view text) {
  std::vector<std::string> out;
  reports::detail::Lines lines{text};
  std::string_view line;
  while (lines.next(line)) {
    const std::string_view t = trim(line);
    if (t.empty() || t.front() == '*') {
      continue;
    }
    if (t.front() == '+' && !out.empty()) {
      out.back() += " " + std::string{t.substr(1)};
    } else {
      out.emplace_back(t);
    }
  }
  return out;
}

// --- Verilog ------------------------------------------------------------------------

std::string strip_comments(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  for (std::size_t i = 0; i < text.size(); ++i) {
    if (text.substr(i, 2) == "//") {
      i = std::min(text.find('\n', i), text.size()) - 1;
    } else if (text.substr(i, 2) == "/*") {
      const std::size_t end = text.find("*/", i + 2);
      i = end == std::string_view::npos ? text.size() : end + 1;
    } else {
      out.push_back(text[i]);
    }
  }
  return out;
}

bool is_ident_char(char c) noexcept {
  return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '$';
}

// The end of the identifier or number starting at `i`.
std::size_t ident_end(std::string_view text, std::size_t i) noexcept {
  while (i < text.size() && is_ident_char(text[i])) {
    ++i;
  }
  return i;
}

// Verilog tokens: identifiers (escaped ones unescaped), numbers and single punctuation.
std::vector<std::string> verilog_tokens(std::string_view text) {
  std::vector<std::string> out;
  std::size_t i = 0;
  while (i < text.size()) {
    const char c = text[i];
    if (std::isspace(static_cast<unsigned char>(c)) != 0) {
      ++i;
    } else if (c == '\\') {
      const std::size_t end = text.find_first_of(" \t\r\n", i);
      out.emplace_back(text.substr(i + 1, (end == std::string_view::npos ? text.size() : end) - i - 1));
      i = end == std::string_view::npos ? text.size() : end;
    } else if (is_ident_char(c)) {
      const std::size_t start = i;
      i = ident_end(text, i);
      out.emplace_back(text.substr(start, i - start));
    } else {
      out.emplace_back(1, c);
      ++i;
    }
  }
  return out;
}

struct Range {
  long msb = 0;
  long lsb = 0;
};

bool is_number(const std::string& t) {
  return !t.empty() && std::all_of(t.begin(), t.end(), [](char c) { return c >= '0' && c <= '9'; });
}

bool is_keyword(const std::string& t) {
  static const std::set<std::string> kWords = {"input", "output", "inout", "wire", "reg",   "logic",
                                               "signed", "tri",   "wand",  "wor",  "supply0", "supply1"};
  return kWords.contains(t);
}

// `[ msb : lsb ]` at tokens[i]; advances i past it.
std::optional<Range> range_at(const std::vector<std::string>& t, std::size_t& i) {
  if (i + 4 < t.size() && t[i] == "[" && is_number(t[i + 1]) && t[i + 2] == ":" && is_number(t[i + 3]) &&
      t[i + 4] == "]") {
    const Range r{std::stol(t[i + 1]), std::stol(t[i + 3])};
    i += 5;
    return r;
  }
  return std::nullopt;
}

struct ModuleScan {
  std::vector<std::string> order;      // header port names
  std::map<std::string, Range> ranges;  // bus ranges from declarations
};

// Declarations `input [r] a, b` from `i` up to `;` or `)` at depth 0.
void declarations(const std::vector<std::string>& t, std::size_t& i, ModuleScan& scan, bool header) {
  std::optional<Range> range;
  for (; i < t.size() && t[i] != ";" && t[i] != ")"; ++i) {
    if (t[i] == "input" || t[i] == "output" || t[i] == "inout") {
      range.reset();
    } else if (auto r = range_at(t, i)) {
      range = r;
      --i;
    } else if (t[i] != "," && !is_keyword(t[i])) {
      if (header) {
        scan.order.push_back(t[i]);
      }
      if (range) {
        scan.ranges[t[i]] = *range;
      }
    }
  }
}

void expand(const ModuleScan& scan, std::vector<std::string>& out) {
  for (const std::string& name : scan.order) {
    const auto it = scan.ranges.find(name);
    if (it == scan.ranges.end()) {
      out.push_back(name);
      continue;
    }
    const long step = it->second.msb >= it->second.lsb ? -1 : 1;
    for (long b = it->second.msb;; b += step) {
      out.push_back(name + "[" + std::to_string(b) + "]");
      if (b == it->second.lsb) {
        break;
      }
    }
  }
}

// --- block views ---------------------------------------------------------------------

std::optional<std::string> view_text(BlockStore& store, const BlockRecord& record, std::string_view view) {
  if (!record.manifest) {
    return std::nullopt;
  }
  const ViewEntry* entry = record.manifest->view(view);
  if (entry == nullptr || entry->files.empty()) {
    return std::nullopt;
  }
  auto text = store.files().read_at_most(record.dir / entry->files.front().path, std::size_t{256} << 20U);
  return text.ok() ? std::optional{std::move(text).value()} : std::nullopt;
}

std::optional<std::vector<std::string>> lef_pins(BlockStore& store, const BlockRecord& record, bool supply_only) {
  const auto text = view_text(store, record, "lef");
  if (!text) {
    return std::nullopt;
  }
  auto summary = scan_lef(*text, store.limits());
  if (!summary.ok()) {
    return std::nullopt;
  }
  const LefMacro* macro = summary.value().macro(record.name);
  if (macro == nullptr) {
    return std::nullopt;
  }
  std::vector<std::string> out;
  for (const LefPin& pin : macro->pins) {
    if (!supply_only || pin.use == PinUse::power || pin.use == PinUse::ground) {
      out.push_back(pin.name);
    }
  }
  return out;
}

std::optional<BlackBox> from_netlist_views(BlockStore& store, const BlockRecord& record) {
  const std::pair<std::string_view, PortSource> spice_views[] = {{"spice", PortSource::spice},
                                                                 {"cdl", PortSource::cdl}};
  for (const auto& [view, source] : spice_views) {
    if (const auto text = view_text(store, record, view)) {
      if (auto ports = subckt_ports(*text, record.name)) {
        return BlackBox{record.name, std::move(*ports), source, {}};
      }
    }
  }
  if (const auto text = view_text(store, record, "pnl")) {
    if (auto ports = verilog_module_ports(*text, record.name)) {
      return BlackBox{record.name, std::move(*ports), PortSource::pnl, {}};
    }
  }
  return std::nullopt;
}

std::optional<BlackBox> from_nl(BlockStore& store, const BlockRecord& record) {
  const auto text = view_text(store, record, "nl");
  auto ports = text ? verilog_module_ports(*text, record.name) : std::nullopt;
  if (!ports) {
    return std::nullopt;
  }
  for (const std::string& pin : lef_pins(store, record, /*supply_only=*/true).value_or(std::vector<std::string>{})) {
    if (std::find(ports->begin(), ports->end(), pin) == ports->end()) {
      ports->push_back(pin);
    }
  }
  BlackBox box{record.name, std::move(*ports), PortSource::nl_and_lef, {}};
  diag::Diagnostic warning = diag::make(codes::kMismatch, "block " + record.name +
                                                              ": only the unpowered netlist (nl) is available; it "
                                                              "has no supply pins, so they are taken from the LEF.");
  warning.severity = diag::Severity::warning;
  box.warnings.push_back(std::move(warning));
  return box;
}

void collect_blocks(const db::CellDef& cell, std::set<std::string>& blocks, std::set<const db::CellDef*>& seen) {
  if (!seen.insert(&cell).second) {
    return;
  }
  for (const auto& use : cell.uses()) {
    if (use->def == nullptr) {
      continue;
    }
    if (const auto block = block_name_of(*use->def)) {
      blocks.insert(*block);
    } else {
      collect_blocks(*use->def, blocks, seen);
    }
  }
}

std::set<std::string> blocks_under(const db::CellDef& top) {
  std::set<std::string> blocks;
  std::set<const db::CellDef*> seen;
  collect_blocks(top, blocks, seen);
  return blocks;
}

std::set<std::string> defined_subckts(std::string_view spice) {
  std::set<std::string> out;
  for (const std::string& line : spice_lines(spice)) {
    const auto words = tokens(line);
    if (words.size() >= 2 && lower(words[0]) == ".subckt") {
      out.insert(lower(words[1]));
    }
  }
  return out;
}

}  // namespace

std::string_view port_source_name(PortSource source) noexcept {
  switch (source) {
    case PortSource::spice:
      return "spice";
    case PortSource::cdl:
      return "cdl";
    case PortSource::pnl:
      return "pnl";
    case PortSource::nl_and_lef:
      return "nl+lef";
    case PortSource::lef:
      return "lef";
  }
  return "lef";
}

std::optional<std::vector<std::string>> subckt_ports(std::string_view spice, std::string_view name) {
  const std::string wanted = lower(name);
  for (const std::string& line : spice_lines(spice)) {
    const auto words = tokens(line);
    if (words.size() < 2 || lower(words[0]) != ".subckt" || lower(words[1]) != wanted) {
      continue;
    }
    std::vector<std::string> ports;
    for (std::size_t i = 2; i < words.size(); ++i) {
      if (words[i].find('=') != std::string_view::npos || lower(words[i]) == "params:") {
        break;
      }
      ports.emplace_back(words[i]);
    }
    return ports;
  }
  return std::nullopt;
}

std::optional<std::vector<std::string>> verilog_module_ports(std::string_view verilog, std::string_view name) {
  const auto t = verilog_tokens(strip_comments(verilog));
  for (std::size_t i = 0; i + 1 < t.size(); ++i) {
    if (t[i] != "module" || t[i + 1] != name) {
      continue;
    }
    ModuleScan scan;
    i += 2;
    if (i < t.size() && t[i] == "(") {
      ++i;
      declarations(t, i, scan, /*header=*/true);
    }
    for (; i < t.size() && t[i] != "endmodule"; ++i) {
      if (t[i] == "input" || t[i] == "output" || t[i] == "inout") {
        declarations(t, i, scan, /*header=*/false);
      }
    }
    std::vector<std::string> out;
    expand(scan, out);
    return out;
  }
  return std::nullopt;
}

diag::Outcome<BlackBox> blackbox_ports(BlockStore& store, const BlockRecord& record) {
  if (auto box = from_netlist_views(store, record)) {
    return std::move(*box);
  }
  if (auto box = from_nl(store, record)) {
    return std::move(*box);
  }
  if (auto pins = lef_pins(store, record, /*supply_only=*/false)) {
    return BlackBox{record.name, std::move(*pins), PortSource::lef, {}};
  }
  return diag::make(codes::kNoLef, "block " + record.name + " has no netlist view and no readable LEF pins.");
}

std::string blackbox_subckt(const BlackBox& box) {
  std::string out = ".subckt " + box.block;
  for (const std::string& port : box.ports) {
    out += " " + port;
  }
  return out + "\n.ends\n";
}

diag::Outcome<std::string> blackbox_subckts(editor::EditorState& editor, const db::CellDef& top) {
  BlockStore& store = block_store(editor);
  std::string out;
  for (const std::string& name : blocks_under(top)) {
    const BlockRecord* record = store.find(name);
    if (record == nullptr) {
      return diag::make(codes::kBadName, "No block named \"" + name + "\" is available.");
    }
    auto box = blackbox_ports(store, *record);
    if (!box.ok()) {
      return box.error();
    }
    out += blackbox_subckt(box.value());
  }
  return out;
}

diag::Outcome<std::string> schematic_with_blackboxes(editor::EditorState& editor, const db::CellDef& top,
                                                     std::string_view schematic) {
  const std::set<std::string> defined = defined_subckts(schematic);
  BlockStore& store = block_store(editor);
  std::string stubs;
  for (const std::string& name : blocks_under(top)) {
    if (defined.contains(lower(name))) {
      continue;
    }
    const BlockRecord* record = store.find(name);
    if (record == nullptr) {
      return diag::make(codes::kBadName, "No block named \"" + name + "\" is available.");
    }
    auto box = blackbox_ports(store, *record);
    if (!box.ok()) {
      return box.error();
    }
    stubs += "* black box of block " + name + " (" + std::string{port_source_name(box.value().source)} + ")\n" +
             blackbox_subckt(box.value());
  }
  // The stubs go first: defined before their calls, and the user's top stays the file's last cell.
  return stubs + std::string{schematic};
}

std::string Evidence::line() const {
  if (!available) {
    return block + ": no sign-off evidence";
  }
  const auto value = [](const std::optional<std::string>& v) { return v.value_or("not available"); };
  return block + ": design__lvs_error__count " + value(lvs_errors) + ", magic__drc_error__count " +
         value(magic_drc_errors) + ", klayout__drc_error__count " + value(klayout_drc_errors);
}

Evidence signoff_evidence(BlockStore& store, const BlockRecord& record) {
  Evidence evidence;
  evidence.block = record.name;
  const auto text = view_text(store, record, "metrics");
  if (!text) {
    return evidence;
  }
  const results::Metrics metrics = results::read_metrics_json(*text);
  const auto pick = [&metrics](std::string_view name) -> std::optional<std::string> {
    const results::Metric* m = metrics.find(name);
    return m != nullptr ? std::optional{m->text} : std::nullopt;
  };
  evidence.lvs_errors = pick("design__lvs_error__count");
  evidence.magic_drc_errors = pick("magic__drc_error__count");
  evidence.klayout_drc_errors = pick("klayout__drc_error__count");
  evidence.available = evidence.lvs_errors || evidence.magic_drc_errors || evidence.klayout_drc_errors;
  return evidence;
}

std::vector<Evidence> signoff_evidence(editor::EditorState& editor, const db::CellDef& top) {
  BlockStore& store = block_store(editor);
  std::vector<Evidence> out;
  for (const std::string& name : blocks_under(top)) {
    if (const BlockRecord* record = store.find(name)) {
      out.push_back(signoff_evidence(store, *record));
    }
  }
  return out;
}

diag::Outcome<platform::Path> hierarchical_reference(BlockStore& /*store*/, const BlockRecord& record) {
  if (!record.manifest || record.manifest->view("gds") == nullptr) {
    return diag::make(codes::kAbstractOnly,
                      "block " + record.name + " has no GDS view; hierarchical LVS needs its full representation.");
  }
  for (const std::string_view view : {"spice", "cdl", "pnl"}) {
    const ViewEntry* entry = record.manifest->view(view);
    if (entry != nullptr && !entry->files.empty()) {
      return record.dir / entry->files.front().path;
    }
  }
  return diag::make(codes::kAbstractOnly,
                    "block " + record.name + " has no spice, cdl or pnl view to compare its layout against.");
}

}  // namespace hefesto::digital::netlist
