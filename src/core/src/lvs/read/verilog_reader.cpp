// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Structural Verilog reader: the token stream, the file loop, the binding
// of instances to their classes and the merging of aliases
// (verilog_reader.hpp).
//
// Owner: LVSREAD.

#include "lvs/read/verilog_reader.hpp"

#include <algorithm>
#include <array>
#include <utility>

#include "hefesto/lvs/net/codes.hpp"
#include "hefesto/lvs/net/names.hpp"
#include "hefesto/lvs/read/codes.hpp"
#include "lvs/read/readers.hpp"

namespace hefesto::lvs::verilog {

namespace codes = read_codes;

namespace {

/// The ports of a class grouped by base name (`a[3]` ... `a[0]` form `a`),
/// in port order; a proxy port forms no group.
struct PortGroup {
  std::string name;
  std::vector<std::size_t> ports;  // MSB first, as the class lists them
};

std::string_view base_name(std::string_view port) {
  if (port.empty() || port.back() != ']') {
    return port;
  }
  const auto open = port.rfind('[');
  if (open == std::string_view::npos || open == 0) {
    return port;
  }
  const auto index = port.substr(open + 1, port.size() - open - 2);
  const bool digits = !index.empty() && std::all_of(index.begin(), index.end(), [](char c) {
    return (c >= '0' && c <= '9') || c == '-';
  });
  return digits ? port.substr(0, open) : port;
}

std::vector<PortGroup> port_groups(const Cell& target) {
  std::vector<PortGroup> groups;
  for (std::size_t i = 0; i < target.ports.size(); ++i) {
    const Port& port = target.ports[i];
    if (port.proxy) {
      continue;
    }
    const std::string base{base_name(port.name)};
    if (groups.empty() || groups.back().name != base) {
      groups.push_back(PortGroup{base, {}});
    }
    groups.back().ports.push_back(i);
  }
  return groups;
}

/// Copies `bits` onto `ports` aligned at the least significant bit: extra
/// high bits of either side stay unconnected or are dropped.
void place(std::vector<NetId>& connections, const std::vector<std::size_t>& ports, const Bits& bits) {
  const std::size_t n = std::min(ports.size(), bits.size());
  for (std::size_t k = 0; k < n; ++k) {
    connections[ports[ports.size() - 1 - k]] = bits[bits.size() - 1 - k];
  }
}

/// The placeholder port names of one named connection of width `width`.
std::vector<std::string> placeholder_ports(const std::string& name, std::size_t width) {
  if (width <= 1) {
    return {name};
  }
  std::vector<std::string> names;
  for (std::size_t k = width; k-- > 0;) {
    names.push_back(name + "[" + std::to_string(k) + "]");
  }
  return names;
}

constexpr auto kKeywords = std::to_array<std::string_view>({
    "module",   "endmodule", "macromodule", "input",     "output",   "inout",     "wire",      "tri",
    "wand",     "wor",       "tri0",        "tri1",      "triand",   "trior",     "trireg",    "uwire",
    "supply0",  "supply1",   "logic",       "real",      "realtime", "reg",       "integer",   "time",
    "genvar",   "parameter", "localparam",  "defparam",  "assign",   "always",    "always_comb", "always_ff",
    "always_latch", "initial", "final",     "specify",   "function", "task",      "generate",  "endgenerate",
    "for",      "if",        "else",        "begin",     "end",      "case",      "casex",     "casez",
    "endcase",  "primitive", "endprimitive", "import",   "signed",   "unsigned",  "bit",       "byte",
    "int",      "var"});

}  // namespace

bool is_keyword(std::string_view word) noexcept {
  return std::find(kKeywords.begin(), kKeywords.end(), word) != kKeywords.end();
}

VerilogReader::VerilogReader(NetlistDb& db, const ReadOptions& options, FileNumber file, std::string top_name)
    : db_(db),
      options_(options),
      file_(file),
      top_name_(std::move(top_name)),
      warnings_(options, top_name_),
      preprocessor_(options, top_name_,
                    [this](const Token& where, std::string text) { warn(where, std::move(text)); }),
      devices_(db.instance_count()),
      first_new_cell_(static_cast<CellId>(db.cells.size())) {
  // Structural Verilog is matched case-sensitively. netgen-compat ON copies
  // the NG-READ-01 capture: after a case-insensitive (SPICE) read, and with
  // no case-sensitive read before it, the file is matched
  // case-insensitively with a warning (row R6-10).
  case_insensitive_ = options.netgen_compat && db.case_insensitive_read && !db.case_sensitive_read;
}

// --- token stream ----------------------------------------------------------

const Token& VerilogReader::peek(std::size_t ahead) const noexcept {
  return tokens_[std::min(pos_ + ahead, tokens_.size() - 1)];
}

const Token& VerilogReader::take() noexcept {
  const Token& token = peek();
  pos_ += pos_ + 1 < tokens_.size() ? 1U : 0U;
  generate_work_ += generate_depth_ != 0 ? 1U : 0U;
  return token;
}

bool VerilogReader::accept(std::string_view symbol) {
  if (!peek().is(symbol)) {
    return false;
  }
  (void)take();
  return true;
}

bool VerilogReader::accept_word(std::string_view word) {
  if (!peek().is_word(word)) {
    return false;
  }
  (void)take();
  return true;
}

bool VerilogReader::expect(std::string_view symbol, const Token& where) {
  if (accept(symbol)) {
    return true;
  }
  warn(where, "Verilog syntax error: expected '" + std::string{symbol} + "' before '" + peek().text +
                  "'; statement skipped");
  return false;
}

void VerilogReader::skip_statement() {
  std::size_t depth = 0;
  for (const Token* tp = &peek(); tp->kind != Token::Kind::end; tp = &peek()) {
    const Token& t = *tp;
    if (depth == 0 && (t.is_word("endmodule") || t.is_word("end"))) {
      return;  // never skip past the end of the enclosing module or block
    }
    (void)take();
    if (depth == 0 && t.is(";")) {
      return;
    }
    depth += (t.is("(") || t.is("[") || t.is("{")) ? 1U : 0U;
    depth -= (depth > 0 && (t.is(")") || t.is("]") || t.is("}"))) ? 1U : 0U;
  }
}

void VerilogReader::skip_until(std::string_view end_word) {
  for (const Token* tp = &peek(); tp->kind != Token::Kind::end && !tp->is_word("endmodule"); tp = &peek()) {
    const Token& t = *tp;
    (void)take();
    if (t.is_word(end_word)) {
      return;
    }
  }
}

void VerilogReader::warn(const Token& where, std::string text) {
  const std::string& file = preprocessor_.file_name(where.file);
  warnings_.warn(codes::kVerilogSkipped, std::move(text), where.line, &file);
}

void VerilogReader::fail(const Token& where, std::string_view code, std::string text) {
  if (!fatal_) {
    const std::string& file = preprocessor_.file_name(where.file);
    fatal_ = warnings_.error(code, std::move(text) + " in " + file + " line " + std::to_string(where.line),
                             where.line, &file);
  }
}

bool VerilogReader::too_deep(std::size_t depth, const Token& where) {
  if (depth < options_.limits.nesting) {
    return false;
  }
  fail(where, codes::kVerilogLimit, "Verilog nesting limit of " + std::to_string(options_.limits.nesting) +
                                        " exceeded");
  return true;
}

bool VerilogReader::too_wide(std::uint64_t width, const Token& where) {
  if (width > options_.limits.bus_width) {
    fail(where, codes::kVerilogLimit,
         "Verilog bus width limit of " + std::to_string(options_.limits.bus_width) + " bits exceeded");
    return true;
  }
  elaborated_ += width;
  if (elaborated_ > options_.limits.elaborated_bits) {
    fail(where, codes::kVerilogLimit,
         "Verilog limit of " + std::to_string(options_.limits.elaborated_bits) + " elaborated bits per read exceeded");
    return true;
  }
  return false;
}

// --- the file -------------------------------------------------------------

diag::Outcome<CellId> VerilogReader::read_top(std::string_view bytes) {
  if (case_insensitive_) {
    warnings_.note(codes::kCaseSensitive,
                   "Warning:  A case-insensitive file has been read and so the\tverilog file must be treated "
                   "case-insensitive to match.",
                   0);
  } else {
    db_.case_sensitive_read = true;
  }
  preprocessor_.start(bytes);
  for (;;) {
    auto token = preprocessor_.next();
    if (!token) {
      return token.error();
    }
    const bool end = token.value().kind == Token::Kind::end;
    tokens_.push_back(std::move(token).value());
    if (end) {
      break;
    }
  }
  top_level();
  if (fatal_) {
    return *fatal_;
  }
  bind_all();
  if (fatal_) {
    return *fatal_;
  }
  for (const auto& [id, aliases] : aliases_) {
    read::merge_nets(cell(id), aliases);
  }
  finish_instances();
  warnings_.summary();
  return top_cell();
}

void VerilogReader::top_level() {
  while (peek().kind != Token::Kind::end && !failed()) {
    const Token token = take();
    if (token.is_word("module") || token.is_word("macromodule")) {
      module(token);
    } else if (token.is_word("primitive")) {
      skip_until("endprimitive");
    } else if (!token.is(";")) {
      warn(token, "Verilog: '" + token.text + "' outside a module skipped");
      while (peek().kind != Token::Kind::end && !peek().is_word("module") && !peek().is_word("macromodule") &&
             !peek().is_word("primitive")) {
        (void)take();
      }
    }
  }
}

// --- binding ----------------------------------------------------------------

void VerilogReader::bind_all() {
  for (auto& pending : pending_) {
    bind(pending);
    if (failed()) {
      return;
    }
  }
}

CellId VerilogReader::placeholder_for(const PendingInstance& pending) {
  const std::string& file = preprocessor_.file_name(pending.where.file);
  if (options_.netgen_compat) {
    // R14-LVS-7 (NG-READ-09): one uncounted line on stdout, so the read
    // prints no warning summary.
    warnings_.note(codes::kUndefinedCell, "Creating placeholder cell definition for module " + pending.type + ".",
                   pending.where.line, &file);
  } else {
    warnings_.warn(codes::kUndefinedCell, "Call to undefined subcircuit " + pending.type, pending.where.line, &file);
    warnings_.warn(codes::kUndefinedCell, "Creating placeholder cell definition.", pending.where.line, &file);
  }
  const CellId id = read::add_cell(db_, pending.type, file_, DeviceClass::module, case_insensitive_);
  cell(id).flags.placeholder = true;
  cell(id).flags.verilog = true;
  return id;
}

void VerilogReader::extend_placeholder(Cell& placeholder, const PendingInstance& pending) {
  const auto add_port = [&placeholder](const std::string& name) {
    const bool known = std::any_of(placeholder.ports.begin(), placeholder.ports.end(), [&](const Port& p) {
      return names_equal(p.name, name, placeholder.flags.case_insensitive);
    });
    if (!known) {
      placeholder.ports.push_back(Port{name, placeholder.add_net(name), false});
    }
  };
  for (const auto& named : pending.named) {
    for (const auto& port : placeholder_ports(named.name, named.bits.size())) {
      add_port(port);
    }
  }
  std::size_t positional = 0;
  for (const auto& bits : pending.positional) {
    positional += std::max<std::size_t>(bits.size(), 1);
  }
  for (std::size_t k = 1; k <= positional; ++k) {
    add_port(std::to_string(k));
  }
  for (const auto& parameter : pending.parameters) {
    if (placeholder.find_property_def(parameter.key) == nullptr) {
      placeholder.properties.push_back(PropertyDef{parameter.key, PropertyType::string, 0.0, {}});
    }
  }
}

std::vector<NetId> VerilogReader::connections_for(const PendingInstance& pending, const Cell& target) {
  std::vector<NetId> connections(target.ports.size(), kNoNet);
  const auto groups = port_groups(target);
  const bool ci = target.flags.case_insensitive && case_insensitive_;
  std::size_t group = 0;
  for (const auto& bits : pending.positional) {
    if (group < groups.size()) {
      place(connections, groups[group].ports, bits);
    }
    ++group;
  }
  if (group > groups.size()) {
    warn(pending.where, "Verilog: too many connections to " + pending.type + " in instance " + pending.name);
  }
  for (const auto& named : pending.named) {
    const auto it = std::find_if(groups.begin(), groups.end(),
                                 [&](const PortGroup& g) { return names_equal(g.name, named.name, ci); });
    if (it == groups.end()) {
      warn(pending.where, "Verilog: module " + pending.type + " has no port " + named.name + " (instance " +
                              pending.name + ")");
      continue;
    }
    place(connections, it->ports, named.bits);
  }
  if (pending.wildcard) {
    Cell& owner = cell(pending.owner);
    for (std::size_t i = 0; i < target.ports.size(); ++i) {
      if (connections[i] == kNoNet && !target.ports[i].proxy) {
        connections[i] = owner.find_net(target.ports[i].name);
      }
    }
  }
  return connections;
}

void VerilogReader::bind(PendingInstance& pending) {
  Bits all;
  for (const auto& named : pending.named) {
    all.insert(all.end(), named.bits.begin(), named.bits.end());
  }
  for (const auto& bits : pending.positional) {
    all.insert(all.end(), bits.begin(), bits.end());
  }
  if (const auto note = read::ignored_call(options_, pending.type, all, case_insensitive_)) {
    const std::string& file = preprocessor_.file_name(pending.where.file);
    warnings_.note(codes::kIgnoredCall, *note, pending.where.line, &file);
    return;
  }
  auto target = db_.find_cell(pending.type, file_);
  if (target && *target == pending.owner) {
    warn(pending.where, "Verilog: module " + pending.type + " is instanced inside of itself; instance " +
                            pending.name + " skipped");
    return;
  }
  if (!target) {
    target = placeholder_for(pending);
  }
  if (cell(*target).flags.placeholder) {
    extend_placeholder(cell(*target), pending);
    // a placeholder from positional connections numbers one port per bit
    if (!pending.positional.empty() && pending.named.empty()) {
      Bits flat;
      for (const auto& bits : pending.positional) {
        flat.insert(flat.end(), bits.begin(), bits.end());
        flat.resize(flat.size() + (bits.empty() ? 1 : 0), kNoNet);
      }
      pending.positional = {};
      for (NetId net : flat) {
        pending.positional.push_back(Bits{net});
      }
    }
  }
  Instance instance;
  instance.cell = *target;
  instance.name = pending.name;
  instance.connections = connections_for(pending, cell(*target));
  PropertyRecord record = std::move(pending.parameters);
  const Cell& klass = cell(*target);
  std::size_t k = 0;
  for (auto& value : pending.positional_parameters) {
    while (k < klass.properties.size() && klass.properties[k].key == "M") {
      ++k;
    }
    if (k >= klass.properties.size()) {
      warn(pending.where, "Verilog: too many parameter values for " + pending.type + " in instance " + pending.name);
      break;
    }
    record.push_back(Property{klass.properties[k++].key, std::move(value)});
  }
  instance.properties.push_back(std::move(record));
  cell(pending.owner).instances.push_back(std::move(instance));
}

void VerilogReader::finish_instances() {
  for (std::size_t id = first_new_cell_; id < db_.cells.size(); ++id) {
    for (auto& instance : db_.cells[id].instances) {
      instance.connections.resize(db_.cells.at(instance.cell).ports.size(), kNoNet);
    }
  }
  for (const auto& replacement : replacements_) {
    replacement.finish(db_);
  }
  // instances of earlier reads whose placeholder gained ports here
  for (auto& owner : db_.cells) {
    for (auto& instance : owner.instances) {
      instance.connections.resize(db_.cells.at(instance.cell).ports.size(), kNoNet);
    }
  }
}

CellId VerilogReader::top_cell() {
  if (last_module_) {
    return *last_module_;
  }
  auto named = db_.find_cell_exact(top_name_, file_);
  if (!named) {
    named = read::add_cell(db_, top_name_, file_, DeviceClass::subcircuit, case_insensitive_);
    cell(*named).flags.top = true;
  }
  return *named;
}

}  // namespace hefesto::lvs::verilog

namespace hefesto::lvs::read {

diag::Outcome<CellId> read_verilog(NetlistDb& db, const ReadOptions& options, FileNumber file,
                                   const std::string& name, std::string_view bytes) {
  verilog::VerilogReader reader{db, options, file, name};
  return reader.read_top(bytes);
}

}  // namespace hefesto::lvs::read
