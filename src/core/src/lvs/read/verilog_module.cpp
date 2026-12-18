// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Structural Verilog reader: modules, their headers and items
// (declarations, parameters, `assign`, instances, generate `for`/`if`
// and blocks) and the statements the subset skips (verilog_reader.hpp).
//
// Owner: LVSREAD.

#include <algorithm>
#include <array>
#include <string>
#include <utility>

#include "hefesto/lvs/net/codes.hpp"
#include "hefesto/lvs/read/codes.hpp"
#include "lvs/read/verilog_reader.hpp"

namespace hefesto::lvs::verilog {

namespace codes = read_codes;

namespace {

constexpr auto kDirections = std::to_array<std::string_view>({"input", "output", "inout"});

/// Net and variable types a declaration may name; `reg` and the variable
/// types only declare nets here (their procedural use is skipped).
constexpr auto kNetTypes = std::to_array<std::string_view>(
    {"wire", "tri", "wand", "wor", "tri0", "tri1", "triand", "trior", "trireg", "uwire", "supply0", "supply1",
     "logic", "real", "realtime", "reg", "var", "bit"});

/// Words between a declaration keyword and its range or names.
constexpr auto kTypeModifiers = std::to_array<std::string_view>(
    {"signed", "unsigned", "scalared", "vectored", "integer", "int", "string", "time", "byte", "shortint", "longint"});

constexpr auto kProcedural = std::to_array<std::string_view>(
    {"always", "always_comb", "always_ff", "always_latch", "initial", "final"});

template <std::size_t N>
bool is_one_of(const Token& token, const std::array<std::string_view, N>& words) noexcept {
  return token.kind == Token::Kind::identifier && std::find(words.begin(), words.end(), token.text) != words.end();
}

/// The words a module item skips to its closing word.
struct SkippedBlock {
  std::string_view open;
  std::string_view close;
};

constexpr auto kSkippedBlocks = std::to_array<SkippedBlock>({{"specify", "endspecify"},
                                                             {"function", "endfunction"},
                                                             {"task", "endtask"},
                                                             {"case", "endcase"},
                                                             {"casex", "endcase"},
                                                             {"casez", "endcase"}});

const SkippedBlock* skipped_block(const Token& token) noexcept {
  const auto* it = std::find_if(kSkippedBlocks.begin(), kSkippedBlocks.end(),
                                [&](const SkippedBlock& b) { return token.is_word(b.open); });
  return it == kSkippedBlocks.end() ? nullptr : it;
}

std::string prefix_of(const ModuleState& module) {
  return module.scopes.empty() ? std::string{} : module.scopes.back();
}

}  // namespace

// --- names and nets ---------------------------------------------------------

std::string VerilogReader::resolve(const ModuleState& module, const std::string& name) const {
  for (auto scope = module.scopes.rbegin(); scope != module.scopes.rend(); ++scope) {
    std::string scoped = *scope + name;
    if (module.declarations.contains(scoped)) {
      return scoped;
    }
  }
  return name;
}

void VerilogReader::declare(ModuleState& module, const std::string& name, std::optional<Declaration> range) {
  const std::string scoped = prefix_of(module) + name;
  auto& declaration = module.declarations[scoped];
  if (range) {
    declaration = *range;
  }
  (void)bits_of(module, scoped);  // creates the nets in declaration order
}

Bits VerilogReader::bits_of(ModuleState& module, const std::string& scoped) {
  const auto it = module.declarations.find(scoped);
  if (it == module.declarations.end() || !it->second.vector) {
    return too_wide(1, peek()) ? Bits{} : Bits{cell(module.cell).net_named(scoped)};
  }
  const Declaration d = it->second;
  const std::uint64_t span = d.msb >= d.lsb ? static_cast<std::uint64_t>(d.msb) - static_cast<std::uint64_t>(d.lsb)
                                            : static_cast<std::uint64_t>(d.lsb) - static_cast<std::uint64_t>(d.msb);
  if (too_wide(span + 1, peek())) {
    return {};
  }
  Bits bits;
  const std::int64_t step = d.msb >= d.lsb ? -1 : 1;
  for (std::int64_t i = d.msb;; i += step) {
    bits.push_back(bit_net(module, scoped, i));
    if (i == d.lsb) {
      return bits;
    }
  }
}

NetId VerilogReader::bit_net(ModuleState& module, const std::string& scoped, std::int64_t index) {
  return cell(module.cell).net_named(scoped + "[" + std::to_string(index) + "]");
}

// --- modules ------------------------------------------------------------------

void VerilogReader::module(const Token& keyword) {
  const Token name = take();
  if (name.kind != Token::Kind::identifier) {
    warn(keyword, "Verilog: module without a name skipped");
    skip_until("endmodule");
    return;
  }
  ModuleState state;
  state.cell = define_cell(name);
  header(state);
  module_items(state, 0, false);
  if (!accept_word("endmodule") && !failed()) {
    warn(name, "Verilog: missing endmodule for module " + name.text);
  }
  finish_module(state);
  last_module_ = state.cell;
}

CellId VerilogReader::define_cell(const Token& name) {
  const auto existing = db_.find_cell(name.text, file_);
  if (existing && cell(*existing).flags.placeholder) {
    replacements_.emplace_back(db_, *existing);
    Cell& placeholder = cell(*existing);
    read::clear_definition(placeholder);
    placeholder.flags.verilog = true;
    placeholder.flags.case_insensitive = case_insensitive_;
    placeholder.device_class = DeviceClass::subcircuit;
    return *existing;
  }
  if (existing) {
    const std::string renamed = read::duplicate_name(db_, cell(*existing).name, file_);
    const std::string& file = preprocessor_.file_name(name.file);
    warnings_.warn(codes::kDuplicateCell, "Duplicate cell " + cell(*existing).name + " in file", name.line, &file);
    warnings_.warn(codes::kDuplicateCell, "Renaming original cell to " + renamed, name.line, &file);
    db_.rename_cell(*existing, renamed);
    cell(*existing).flags.duplicate = true;
  }
  const CellId id = read::add_cell(db_, name.text, file_, DeviceClass::subcircuit, case_insensitive_);
  cell(id).flags.verilog = true;  // "read from Verilog" (lvs-netlist-input "Netlist database model")
  return id;
}

void VerilogReader::header(ModuleState& module) {
  const Token where = peek();
  if (accept("#")) {
    parameter_ports(module);
  }
  if (accept("(")) {
    if (is_one_of(peek(), kDirections)) {
      ansi_ports(module);
    } else {
      port_names(module);
    }
  }
  if (!expect(";", where)) {
    skip_statement();
  }
}

void VerilogReader::port_names(ModuleState& module) {
  while (!failed() && !accept(")")) {
    const Token token = take();
    if (token.kind == Token::Kind::end) {
      return;
    }
    if (token.kind == Token::Kind::identifier) {
      module.ports.push_back(token.text);
    } else if (!token.is(",")) {
      warn(token, "Verilog: port expression in a module header skipped");
      skip_parenthesized_rest();
      return;
    }
  }
}

void VerilogReader::skip_parenthesized_rest() {
  std::size_t depth = 1;
  for (const Token* tp = &peek(); tp->kind != Token::Kind::end && depth > 0; tp = &peek()) {
    const Token& t = *tp;
    (void)take();
    depth += t.is("(") ? 1U : 0U;
    depth -= t.is(")") ? 1U : 0U;
  }
}

void VerilogReader::ansi_ports(ModuleState& module) {
  std::optional<Declaration> range;
  while (!failed()) {
    const Token where = peek();
    if (accept(")")) {
      return;
    }
    if (is_one_of(where, kDirections)) {
      (void)take();
      range.reset();
    }
    skip_type_words();
    if (peek().is("[")) {
      range = this->range(module, where);
    }
    const Token name = take();
    if (name.kind != Token::Kind::identifier || failed()) {
      warn(where, "Verilog: malformed ANSI port list; rest of the header skipped");
      skip_parenthesized_rest();
      return;
    }
    declare(module, name.text, range);
    module.ports.push_back(name.text);
    if (!accept(",") && !peek().is(")")) {
      warn(where, "Verilog: malformed ANSI port list; rest of the header skipped");
      skip_parenthesized_rest();
      return;
    }
  }
}

void VerilogReader::skip_type_words() {
  while (is_one_of(peek(), kNetTypes) || is_one_of(peek(), kTypeModifiers)) {
    (void)take();
  }
}

void VerilogReader::parameter_ports(ModuleState& module) {
  if (!accept("(")) {
    return;
  }
  bool local = false;
  while (!failed() && !accept(")")) {
    if (peek().is_word("parameter") || peek().is_word("localparam")) {
      local = take().is_word("localparam");
      continue;
    }
    if (!parameter(module, local)) {
      skip_parenthesized_rest();
      return;
    }
    (void)accept(",");
  }
}

bool VerilogReader::parameter(ModuleState& module, bool local) {
  const Token where = peek();
  skip_type_words();
  if (peek().is("[")) {
    (void)range(module, where);
  }
  const Token name = take();
  if (name.kind != Token::Kind::identifier || !accept("=")) {
    warn(where, "Verilog: malformed parameter declaration skipped");
    return false;
  }
  const std::size_t start = pos_;
  const std::string text = expression_text();
  const std::size_t end = pos_;
  pos_ = start;
  const auto value = constant(module, 0);
  if (value && pos_ == end) {
    module.values[name.text] = *value;
  }
  pos_ = end;
  Cell& owner = cell(module.cell);
  if (!local && owner.find_property_def(name.text) == nullptr) {
    owner.properties.push_back(PropertyDef{name.text, PropertyType::string, 0.0, text});
  }
  return true;
}

void VerilogReader::parameters(ModuleState& module, bool local) {
  do {
    if (!parameter(module, local)) {
      skip_statement();
      return;
    }
  } while (accept(","));
  if (!expect(";", peek())) {
    skip_statement();
  }
}

void VerilogReader::declaration(ModuleState& module, const Token& keyword) {
  skip_type_words();
  if (accept("#")) {
    (void)take();  // a delay
  }
  std::optional<Declaration> range;
  if (peek().is("[")) {
    range = this->range(module, keyword);
    if (!range) {
      warn(keyword, "Verilog: malformed range; declaration skipped");
      skip_statement();
      return;
    }
  }
  do {
    const Token name = take();
    if (name.kind != Token::Kind::identifier || peek().is("[")) {
      warn(keyword, "Verilog: unsupported declaration (" + name.text + ") skipped");
      skip_statement();
      return;
    }
    declare(module, name.text, range);
    if (accept("=") && !alias(module, bits_of(module, resolve(module, name.text)), keyword)) {
      return;
    }
  } while (accept(","));
  if (!expect(";", keyword)) {
    skip_statement();
  }
}

bool VerilogReader::alias(ModuleState& module, const Bits& left, const Token& where) {
  const auto right = connection(module, 0);
  if (!right) {
    warn(where, "Verilog: unsupported expression in an assignment; statement skipped");
    skip_statement();
    return false;
  }
  const std::size_t n = std::min(left.size(), right->size());
  for (std::size_t k = 1; k <= n; ++k) {
    module.aliases.emplace_back(left[left.size() - k], (*right)[right->size() - k]);
  }
  return true;
}

void VerilogReader::assign(ModuleState& module, const Token& keyword) {
  if (peek().is("(")) {
    (void)take();
    skip_parenthesized_rest();  // drive strength
  }
  if (accept("#")) {
    (void)take();  // a delay
  }
  do {
    const auto left = connection(module, 0);
    if (!left || !accept("=")) {
      warn(keyword, "Verilog: unsupported assignment target; statement skipped");
      skip_statement();
      return;
    }
    if (!alias(module, *left, keyword)) {
      return;
    }
  } while (accept(","));
  if (!expect(";", keyword)) {
    skip_statement();
  }
}

// --- instances ----------------------------------------------------------------

void VerilogReader::instances(ModuleState& module) {
  const Token type = take();
  PendingInstance base;
  base.owner = module.cell;
  base.type = type.text;
  if (accept("#")) {
    if (peek().is("(")) {
      overrides(base);
    } else {
      (void)take();  // a gate delay
    }
  }
  do {
    if (!instance(module, base, type)) {
      return;
    }
  } while (accept(","));
  if (!expect(";", type)) {
    skip_statement();
  }
}

bool VerilogReader::instance(ModuleState& module, const PendingInstance& base, const Token& type) {
  PendingInstance pending = base;
  pending.where = peek();
  if (peek().kind == Token::Kind::identifier) {
    pending.name = prefix_of(module) + take().text;
  } else {
    pending.name = prefix_of(module) + type.text + "_" + std::to_string(pending_.size() + 1);
  }
  if (peek().is("[")) {
    warn(type, "Verilog: instance array " + pending.name + " skipped");
    skip_statement();
    return false;
  }
  if (!expect("(", type) || !instance_connections(module, pending)) {
    skip_statement();
    return false;
  }
  if (++devices_ > options_.limits.devices) {
    fail(type, net_codes::kDeviceLimit,
         "the device limit of " + std::to_string(options_.limits.devices) + " per netlist database is exceeded");
    return false;
  }
  module.has_instances = true;
  pending_.push_back(std::move(pending));
  return true;
}

bool VerilogReader::named_connection(ModuleState& module, PendingInstance& pending) {
  if (accept("*")) {
    pending.wildcard = true;
    return true;
  }
  const Token name = take();
  if (name.kind != Token::Kind::identifier) {
    return false;
  }
  if (!accept("(")) {
    pending.named.push_back(NamedBits{name.text, bits_of(module, resolve(module, name.text))});
    return true;
  }
  if (accept(")")) {
    pending.named.push_back(NamedBits{name.text, {}});
    return true;
  }
  auto bits = connection(module, 0);
  if (!bits || !accept(")")) {
    return false;
  }
  pending.named.push_back(NamedBits{name.text, std::move(*bits)});
  return true;
}

bool VerilogReader::connection_item(ModuleState& module, PendingInstance& pending) {
  if (peek().is(",") || peek().is(")")) {
    pending.positional.emplace_back();  // an empty positional connection
    return true;
  }
  if (accept(".")) {
    return named_connection(module, pending);
  }
  auto bits = connection(module, 0);
  if (!bits) {
    return false;
  }
  pending.positional.push_back(std::move(*bits));
  return true;
}

bool VerilogReader::instance_connections(ModuleState& module, PendingInstance& pending) {
  if (accept(")")) {
    return true;
  }
  while (connection_item(module, pending)) {
    if (accept(")")) {
      return true;
    }
    if (!accept(",")) {
      break;
    }
  }
  if (!failed()) {
    warn(pending.where, "Verilog: unsupported connection in instance " + pending.name + "; statement skipped");
  }
  return false;
}

void VerilogReader::overrides(PendingInstance& pending) {
  (void)take();  // (
  while (!failed() && !accept(")")) {
    if (accept(".")) {
      const Token name = take();
      if (!accept("(")) {
        skip_parenthesized_rest();
        return;
      }
      pending.parameters.push_back(Property{name.text, expression_text()});
      (void)accept(")");
    } else {
      pending.positional_parameters.push_back(expression_text());
    }
    if (!accept(",") && !peek().is(")")) {
      skip_parenthesized_rest();
      return;
    }
  }
}

// --- module items -------------------------------------------------------------

void VerilogReader::module_items(ModuleState& module, std::size_t depth, bool in_block) {
  for (const Token* tp = &peek(); !failed() && tp->kind != Token::Kind::end && !tp->is_word("endmodule");
       tp = &peek()) {
    const Token& t = *tp;
    if (t.is_word("end")) {
      if (in_block) {
        return;
      }
      warn(t, "Verilog: 'end' without 'begin' skipped");
      (void)take();
      continue;
    }
    module_item(module, depth);
  }
}

void VerilogReader::module_item(ModuleState& module, std::size_t depth) {
  const Token t = peek();
  if (too_deep(depth, t) || accept(";")) {
    return;
  }
  if (t.kind == Token::Kind::identifier && declaration_item(module, t)) {
    return;
  }
  if (t.kind == Token::Kind::identifier && structure_item(module, depth, t)) {
    return;
  }
  const bool instance = t.kind == Token::Kind::identifier && !is_keyword(t.text) &&
                        (peek(1).kind == Token::Kind::identifier || peek(1).is("#") || peek(1).is("("));
  if (instance) {
    instances(module);
    return;
  }
  warn(t, "Verilog: unsupported statement starting with '" + t.text + "' skipped");
  (void)take();
  skip_statement();
}

bool VerilogReader::declaration_item(ModuleState& module, const Token& t) {
  if (is_one_of(t, kDirections) || is_one_of(t, kNetTypes)) {
    (void)take();
    declaration(module, t);
    return true;
  }
  if (t.is_word("parameter") || t.is_word("localparam")) {
    (void)take();
    parameters(module, t.is_word("localparam"));
    return true;
  }
  if (t.is_word("assign")) {
    (void)take();
    assign(module, t);
    return true;
  }
  const bool skipped = t.is_word("integer") || t.is_word("genvar") || t.is_word("time") || t.is_word("import") ||
                       t.is_word("defparam");
  if (skipped) {
    (void)take();
    skip_statement();
    return true;
  }
  return false;
}

bool VerilogReader::structure_item(ModuleState& module, std::size_t depth, const Token& t) {
  if (is_one_of(t, kProcedural)) {
    (void)take();
    skip_item(depth + 1);
    return true;
  }
  if (const auto* block = skipped_block(t)) {
    (void)take();
    skip_until(block->close);
    return true;
  }
  if (t.is_word("generate") || t.is_word("endgenerate")) {
    (void)take();
    return true;
  }
  if (t.is_word("for")) {
    (void)take();
    generate_for(module, depth + 1);
    return true;
  }
  if (t.is_word("if")) {
    (void)take();
    generate_if(module, depth + 1);
    return true;
  }
  if (t.is_word("begin")) {
    (void)take();
    generate_body_block(module, depth + 1, {}, {});
    return true;
  }
  return false;
}

// --- generate -----------------------------------------------------------------

void VerilogReader::block(ModuleState& module, std::size_t depth, const std::string& prefix) {
  if (!prefix.empty()) {
    module.scopes.push_back(prefix);
  }
  module_items(module, depth, true);
  if (!prefix.empty()) {
    module.scopes.pop_back();
  }
  if (accept_word("end") && accept(":")) {
    (void)take();  // the block label repeated
  }
}

void VerilogReader::generate_body_block(ModuleState& module, std::size_t depth, const std::string& unnamed,
                                        const std::string& index) {
  std::string label = unnamed;
  if (accept(":")) {
    label = take().text;
  }
  block(module, depth, label.empty() ? std::string{} : prefix_of(module) + label + index + ".");
}

void VerilogReader::generate_body(ModuleState& module, std::size_t depth, const std::string& unnamed,
                                  const std::string& index) {
  if (accept_word("begin")) {
    generate_body_block(module, depth, unnamed, index);
    return;
  }
  const std::string prefix = unnamed.empty() ? std::string{} : prefix_of(module) + unnamed + index + ".";
  if (!prefix.empty()) {
    module.scopes.push_back(prefix);
  }
  module_item(module, depth);
  if (!prefix.empty()) {
    module.scopes.pop_back();
  }
}

void VerilogReader::generate_if(ModuleState& module, std::size_t depth) {
  const Token where = peek();
  std::optional<std::int64_t> condition;
  if (accept("(")) {
    condition = constant(module, 0);
  }
  if (!condition || !accept(")")) {
    warn(where, "Verilog: generate if with a non-constant condition skipped");
    skip_item(depth);
    if (accept_word("else")) {
      skip_item(depth);
    }
    return;
  }
  if (*condition != 0) {
    generate_body(module, depth, {}, {});
  } else {
    skip_item(depth);
  }
  if (!accept_word("else")) {
    return;
  }
  if (*condition != 0) {
    skip_item(depth);
  } else {
    generate_body(module, depth, {}, {});
  }
}

std::optional<GenerateLoop> VerilogReader::loop_header(ModuleState& module) {
  GenerateLoop loop;
  if (!accept("(")) {
    return std::nullopt;
  }
  (void)accept_word("genvar");
  loop.variable = take().text;
  const auto init = accept("=") ? constant(module, 0) : std::nullopt;
  if (!init || !accept(";")) {
    return std::nullopt;
  }
  loop.initial = *init;
  loop.condition = pos_;
  while (peek().kind != Token::Kind::end && !peek().is(";")) {
    (void)take();
  }
  if (!accept(";")) {
    return std::nullopt;
  }
  loop.step = pos_;
  std::size_t parens = 0;
  while (peek().kind != Token::Kind::end && !(parens == 0 && peek().is(")"))) {
    parens += peek().is("(") ? 1U : 0U;
    parens -= (parens > 0 && peek().is(")")) ? 1U : 0U;
    (void)take();
  }
  if (!accept(")")) {
    return std::nullopt;
  }
  loop.body = pos_;
  return loop;
}

std::optional<std::int64_t> VerilogReader::loop_step(ModuleState& module, const GenerateLoop& loop) {
  pos_ = loop.step;
  if (!accept_word(loop.variable)) {
    return std::nullopt;
  }
  const std::int64_t current = module.values[loop.variable];
  const auto wrap_add = [](std::int64_t a, std::int64_t b) {
    return static_cast<std::int64_t>(static_cast<std::uint64_t>(a) + static_cast<std::uint64_t>(b));
  };
  if (accept("=")) {
    return constant(module, 0);
  }
  const bool up = peek().is("+");
  if (!accept("+") && !accept("-")) {
    return std::nullopt;
  }
  if (accept(up ? "+" : "-")) {
    return wrap_add(current, up ? 1 : -1);
  }
  const auto amount = accept("=") ? constant(module, 0) : std::nullopt;
  if (!amount) {
    return std::nullopt;
  }
  return up ? wrap_add(current, *amount)
            : static_cast<std::int64_t>(static_cast<std::uint64_t>(current) - static_cast<std::uint64_t>(*amount));
}

bool VerilogReader::count_iteration(const Token& where) {
  if (++iterations_ > options_.limits.generate_iterations) {
    fail(where, codes::kVerilogLimit,
         "Verilog limit of " + std::to_string(options_.limits.generate_iterations) +
             " generate-loop iterations per read exceeded");
    return false;
  }
  return true;
}

bool VerilogReader::within_generate_work(const Token& where) {
  // LVS-F1: every token taken inside a generate loop counts once, however
  // deeply the loops nest and whatever the iterations elaborate, so a loop
  // that never ends, a huge trip count or nested loops stop well under a
  // second even in a sanitizer build.
  if (generate_work_ > options_.limits.generate_work) {
    fail(where, codes::kVerilogLimit,
         "Verilog limit of " + std::to_string(options_.limits.generate_work) +
             " tokens read inside generate loops per read exceeded");
    return false;
  }
  return true;
}

bool VerilogReader::charge_tokens(const Token& where, std::uint64_t tokens, std::uint64_t produced) {
  // An item pays for up to kTokensPerElaboratedItem tokens of its iteration
  // (R6-9, fix pass): an ordinary netlist loop (a few bits per instance)
  // costs nothing, and the tokens a loop can visit stay bounded by the
  // elaborated-bit and device limits.
  const std::uint64_t credit =
      produced > tokens / kTokensPerElaboratedItem ? tokens : produced * kTokensPerElaboratedItem;
  generate_tokens_ += std::max<std::uint64_t>(produced == 0 ? 1 : 0, tokens - credit);
  if (generate_tokens_ > options_.limits.generate_tokens) {
    fail(where, codes::kVerilogLimit,
         "Verilog limit of " + std::to_string(options_.limits.generate_tokens) +
             " generate-loop tokens per read exceeded");
    return false;
  }
  return true;
}

bool VerilogReader::loop_enters(ModuleState& module, const GenerateLoop& loop, const Token& where) {
  pos_ = loop.condition;
  const auto condition = constant(module, 0);
  if (!condition || !accept(";")) {
    warn(where, "Verilog: generate for loop with a non-constant condition stopped");
    return false;
  }
  return *condition != 0 && count_iteration(where) && within_generate_work(where);
}

void VerilogReader::generate_for(ModuleState& module, std::size_t depth) {
  const Token where = peek();
  const auto loop = loop_header(module);
  if (!loop) {
    warn(where, "Verilog: malformed generate for loop skipped");
    skip_statement();
    return;
  }
  pos_ = loop->body;
  skip_item(depth);
  const std::size_t after = pos_;
  const std::string unnamed = "genblk" + std::to_string(++module.generate_blocks);
  const auto saved = module.values.find(loop->variable) == module.values.end()
                         ? std::nullopt
                         : std::optional{module.values[loop->variable]};
  module.values[loop->variable] = loop->initial;
  ++generate_depth_;
  while (!failed() && loop_enters(module, *loop, where)) {
    const std::uint64_t before = produced_items();
    pos_ = loop->body;
    generate_body(module, depth, unnamed, "[" + std::to_string(module.values[loop->variable]) + "]");
    if (!charge_tokens(where, after - loop->condition, produced_items() - before)) {
      break;
    }
    const auto next = loop_step(module, *loop);
    if (!next) {
      warn(where, "Verilog: generate for loop with an unsupported step stopped");
      break;
    }
    if (*next == module.values[loop->variable]) {
      // The condition reads only the loop variable and constants, so a step
      // that leaves the variable unchanged would run up to the limit (both
      // modes; a fuzz input took minutes at the default limit).
      fail(where, codes::kVerilogLimit, "Verilog generate for loop does not advance its variable");
      break;
    }
    module.values[loop->variable] = *next;
  }
  --generate_depth_;
  if (saved) {
    module.values[loop->variable] = *saved;
  } else {
    module.values.erase(loop->variable);
  }
  pos_ = after;
}

// --- skipping -----------------------------------------------------------------

void VerilogReader::skip_controls() {
  while (peek().is("@") || peek().is("#")) {
    (void)take();
    if (accept("(")) {
      skip_parenthesized_rest();
    } else {
      (void)take();  // `@*`, `@clk`, `#5`
    }
  }
}

void VerilogReader::skip_item(std::size_t depth) {
  if (too_deep(depth, peek())) {
    return;
  }
  skip_controls();
  if (accept_word("begin") || accept_word("fork")) {
    if (accept(":")) {
      (void)take();
    }
    while (!failed() && peek().kind != Token::Kind::end && !peek().is_word("endmodule") &&
           !accept_word("end") && !accept_word("join")) {
      skip_item(depth + 1);
    }
    return;
  }
  if (const auto* block = skipped_block(peek())) {
    (void)take();
    skip_until(block->close);
    return;
  }
  const bool control = peek().is_word("if") || peek().is_word("for") || peek().is_word("while") ||
                       peek().is_word("repeat") || peek().is_word("forever");
  if (!control) {
    skip_statement();
    return;
  }
  const bool conditional = take().is_word("if");
  if (accept("(")) {
    skip_parenthesized_rest();
  }
  skip_item(depth + 1);
  if (conditional && accept_word("else")) {
    skip_item(depth + 1);
  }
}

// --- the end of a module ------------------------------------------------------

void VerilogReader::finish_module(ModuleState& module) {
  std::vector<Port> ports;
  for (const auto& name : module.ports) {
    for (const NetId net : bits_of(module, name)) {
      ports.push_back(Port{cell(module.cell).net(net).name, net, false});
    }
  }
  Cell& definition = cell(module.cell);
  if (ports.empty()) {
    ports.push_back(Port{"", definition.add_net(""), true});
  }
  definition.ports = std::move(ports);
  if (options_.auto_blackbox && !module.has_instances) {
    definition.device_class = DeviceClass::module;
  }
  aliases_.emplace_back(module.cell, std::move(module.aliases));
}

}  // namespace hefesto::lvs::verilog
