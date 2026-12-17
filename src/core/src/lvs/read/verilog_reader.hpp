// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The structural Verilog reader (lvs-netlist-input "Structural Verilog
// input"). The preprocessed tokens of the whole file are parsed module by
// module: declarations create the nets (bus bits named `name[i]`), `assign`
// and net-declaration assignments record aliases, generate `for`/`if`
// re-parse their body with the genvar bound, and instances are recorded.
// Once every module is read, the instances are bound to their classes
// (named, positional and `.*` connections, LSB aligned per port), a class
// no read defines becomes a placeholder marked as read from Verilog, and
// the aliases are merged.
//
// Every bound is a ReadLimits setting (Q-LVS-36 and the standing rule of
// 2026-11-25; LVS-READ-028): bus width, elaborated bits and generate
// iterations per read, and nesting (expressions, blocks, generate
// constructs, skipped statements).
// Statements the subset does not cover are skipped with LVS-READ-027.
// Private to lvs/read.
//
// Owner: LVSREAD.

#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/lvs/net/netlist_db.hpp"
#include "hefesto/lvs/read/reader.hpp"
#include "lvs/read/read_common.hpp"
#include "lvs/read/verilog_lexer.hpp"

namespace hefesto::lvs::verilog {

/// Generate-loop tokens one elaborated bit or instance pays for (R6-9): a
/// loop iteration is charged only the tokens beyond 64 per item it
/// elaborated.
inline constexpr std::uint64_t kTokensPerElaboratedItem = 64;

/// The nets of one connection expression, most significant bit first;
/// kNoNet for a bit left unconnected.
using Bits = std::vector<NetId>;

/// A declared net or port: its range when it is a vector.
struct Declaration {
  std::int64_t msb = 0;
  std::int64_t lsb = 0;
  bool vector = false;
};

/// A connection list of an instance or a parameter override list.
struct NamedBits {
  std::string name;
  Bits bits;
};

/// An instance recorded while its module is read, bound to its class once
/// every module of the file is known.
struct PendingInstance {
  CellId owner = 0;
  std::string name;
  std::string type;
  Token where;
  std::vector<NamedBits> named;
  std::vector<Bits> positional;
  bool wildcard = false;  // `.*`
  PropertyRecord parameters;                     // `#(.k(v))`
  std::vector<std::string> positional_parameters;  // `#(v, ...)`
};

/// The module being read.
struct ModuleState {
  CellId cell = 0;
  std::vector<std::string> ports;  // header order
  std::map<std::string, Declaration, std::less<>> declarations;  // by scoped name
  std::map<std::string, std::int64_t, std::less<>> values;       // integer parameters and genvars
  std::vector<std::string> scopes;  // generate-block prefixes, innermost last
  std::vector<std::pair<NetId, NetId>> aliases;
  std::size_t generate_blocks = 0;  // genblk<n> numbering of unnamed loop blocks
  bool has_instances = false;
};

/// A generate `for` loop: its variable, initial value and the token
/// positions of its condition, step and body.
struct GenerateLoop {
  std::string variable;
  std::int64_t initial = 0;
  std::size_t condition = 0;
  std::size_t step = 0;
  std::size_t body = 0;
};

class VerilogReader {
 public:
  VerilogReader(NetlistDb& db, const ReadOptions& options, FileNumber file, std::string top_name);

  diag::Outcome<CellId> read_top(std::string_view bytes);

  // --- token stream (verilog_reader.cpp) ---
  [[nodiscard]] const Token& peek(std::size_t ahead = 0) const noexcept;
  /// The current token, then advances. A reference into the token list,
  /// which is complete before parsing starts (R8-14: no copy per token).
  const Token& take() noexcept;
  bool accept(std::string_view symbol);
  bool accept_word(std::string_view word);
  /// Takes `symbol` or warns about the statement at `where` and returns false.
  bool expect(std::string_view symbol, const Token& where);
  void skip_statement();  // to and past the next `;` at bracket depth 0
  /// Skips one procedural statement or block (always/initial bodies, the
  /// branch a generate `if` does not take).
  void skip_item(std::size_t depth);
  /// Skips to and past `end_word` (`endspecify`, `endfunction`, ...).
  void skip_until(std::string_view end_word);
  void warn(const Token& where, std::string text);
  /// Records the first fatal error (a limit); parsing unwinds once set.
  void fail(const Token& where, std::string_view code, std::string text);
  [[nodiscard]] bool failed() const noexcept { return fatal_.has_value(); }
  bool too_deep(std::size_t depth, const Token& where);
  /// Checks one range, replication or literal against the bus width and
  /// charges its bits to the read's elaborated bits.
  bool too_wide(std::uint64_t width, const Token& where);

  // --- expressions (verilog_expr.cpp) ---
  /// A constant integer expression at the cursor (parameters and genvars
  /// of `module`); nullopt when it is not one (nothing is reported).
  std::optional<std::int64_t> constant(const ModuleState& module, std::size_t depth);
  /// `[msb:lsb]` at the cursor.
  std::optional<Declaration> range(const ModuleState& module, const Token& where);
  /// A connection expression at the cursor: names, bit and part selects,
  /// concatenations, replications and literals.
  std::optional<Bits> connection(ModuleState& module, std::size_t depth);
  std::optional<Bits> select(ModuleState& module, const std::string& scoped, const Token& where);
  std::optional<Bits> concatenation(ModuleState& module, std::size_t depth, const Token& where);
  /// The text of the expression at the cursor up to `,` or `)` at depth 0.
  std::string expression_text();

  // --- module items (verilog_module.cpp) ---
  void module(const Token& keyword);
  /// The cell a module definition fills: a placeholder it replaces, else a
  /// new cell (an existing definition is renamed as a duplicate).
  CellId define_cell(const Token& name);
  void header(ModuleState& module);
  void port_names(ModuleState& module);
  void ansi_ports(ModuleState& module);
  void parameter_ports(ModuleState& module);
  bool parameter(ModuleState& module, bool local);
  void parameters(ModuleState& module, bool local);
  void declaration(ModuleState& module, const Token& keyword);
  bool alias(ModuleState& module, const Bits& left, const Token& where);
  void assign(ModuleState& module, const Token& keyword);
  void instances(ModuleState& module);
  bool instance(ModuleState& module, const PendingInstance& base, const Token& type);
  bool instance_connections(ModuleState& module, PendingInstance& pending);
  bool named_connection(ModuleState& module, PendingInstance& pending);
  bool connection_item(ModuleState& module, PendingInstance& pending);
  void overrides(PendingInstance& pending);
  void module_items(ModuleState& module, std::size_t depth, bool in_block);
  void module_item(ModuleState& module, std::size_t depth);
  bool declaration_item(ModuleState& module, const Token& t);
  bool structure_item(ModuleState& module, std::size_t depth, const Token& t);
  void block(ModuleState& module, std::size_t depth, const std::string& prefix);
  void generate_body_block(ModuleState& module, std::size_t depth, const std::string& unnamed,
                           const std::string& index);
  void generate_body(ModuleState& module, std::size_t depth, const std::string& unnamed, const std::string& index);
  void generate_if(ModuleState& module, std::size_t depth);
  std::optional<GenerateLoop> loop_header(ModuleState& module);
  std::optional<std::int64_t> loop_step(ModuleState& module, const GenerateLoop& loop);
  void generate_for(ModuleState& module, std::size_t depth);
  /// Evaluates the loop condition and counts the iteration; false when the
  /// loop ends (condition 0, not constant, or a limit failed the read).
  bool loop_enters(ModuleState& module, const GenerateLoop& loop, const Token& where);
  /// Counts one generate-loop iteration against the read's iteration limit
  /// (LVS-READ-028); false after failing the read.
  bool count_iteration(const Token& where);
  /// Checks the tokens taken inside generate loops so far against the
  /// read's limit (LVS-F1, LVS-READ-028); false after failing the read.
  bool within_generate_work(const Token& where);
  /// Charges the tokens one iteration visited (its condition, step and
  /// body) against the read's generate-token limit, less
  /// kTokensPerElaboratedItem for each bit or instance it elaborated
  /// (`produced`), so only loops that elaborate little for what they visit
  /// spend it (R6-9); false after failing the read.
  bool charge_tokens(const Token& where, std::uint64_t tokens, std::uint64_t produced);
  /// Bits and instances the read has elaborated so far.
  [[nodiscard]] std::uint64_t produced_items() const noexcept { return elaborated_ + devices_; }
  void finish_module(ModuleState& module);
  void skip_type_words();
  void skip_parenthesized_rest();  // after a `(`: to and past its `)`
  void skip_controls();            // `@(...)`, `@*`, `#d` before a statement

  // --- names and nets ---
  /// The scoped name a reference `name` resolves to (innermost declaring
  /// scope, else the module scope).
  [[nodiscard]] std::string resolve(const ModuleState& module, const std::string& name) const;
  void declare(ModuleState& module, const std::string& name, std::optional<Declaration> range);
  Bits bits_of(ModuleState& module, const std::string& scoped);
  NetId bit_net(ModuleState& module, const std::string& scoped, std::int64_t index);
  [[nodiscard]] Cell& cell(CellId id) { return db_.cells.at(id); }

 private:
  // --- binding (verilog_reader.cpp) ---
  void top_level();
  void bind_all();
  void bind(PendingInstance& pending);
  CellId placeholder_for(const PendingInstance& pending);
  void extend_placeholder(Cell& placeholder, const PendingInstance& pending);
  std::vector<NetId> connections_for(const PendingInstance& pending, const Cell& target);
  void finish_instances();
  CellId top_cell();

  NetlistDb& db_;
  const ReadOptions& options_;
  FileNumber file_;
  std::string top_name_;
  bool case_insensitive_ = false;
  read::WarningCounter warnings_;
  Preprocessor preprocessor_;
  std::vector<Token> tokens_;
  std::size_t pos_ = 0;
  std::optional<diag::Diagnostic> fatal_;
  std::uint64_t devices_ = 0;
  std::uint64_t iterations_ = 0;  // generate-loop iterations of the read
  std::uint64_t generate_tokens_ = 0;  // tokens those iterations visit
  std::size_t generate_depth_ = 0;     // generate loops being expanded
  std::uint64_t generate_work_ = 0;    // tokens taken inside them (LVS-F1)
  std::uint64_t elaborated_ = 0;  // bits of nets and connections elaborated by the read
  std::vector<PendingInstance> pending_;
  std::vector<std::pair<CellId, std::vector<std::pair<NetId, NetId>>>> aliases_;
  std::vector<read::PlaceholderReplacement> replacements_;
  std::optional<CellId> last_module_;
  CellId first_new_cell_ = 0;
};

/// Words that start a module item, a declaration or a statement: never an
/// instance's class.
[[nodiscard]] bool is_keyword(std::string_view word) noexcept;

}  // namespace hefesto::lvs::verilog
