// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The tokens and the preprocessor of the structural Verilog reader
// (lvs-netlist-input "Structural Verilog input"): comments and attributes
// are dropped; `define (object-like and with arguments), `undef,
// `include, `ifdef/`ifndef/`elsif/`else/`endif and macro uses are
// handled; every other directive is skipped with the rest of its line.
//
// Bounded on every input (Q-LVS-36, standing rule of 2026-11-25): each
// token is at most ReadLimits::name_length bytes (LVS-READ-021); includes
// stop at the include depth (LVS-READ-019) and after kMaxIncludes reads or
// 64 x logical_line bytes (LVS-READ-025); macro expansions nest at most
// ReadLimits::nesting deep and all of a read's expansions together count
// against the same 64 x logical_line bytes (LVS-READ-028).
// Private to lvs/read.
//
// Owner: LVSREAD.

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/lvs/read/reader.hpp"

namespace hefesto::lvs::verilog {

struct Token {
  enum class Kind : std::uint8_t { identifier, number, string, symbol, directive, end };
  Kind kind = Kind::end;
  std::string text;  // an escaped identifier keeps its backslash and one trailing space
  std::uint32_t line = 0;
  std::uint32_t file = 0;  // index into Preprocessor::file_name()

  [[nodiscard]] bool is(std::string_view symbol) const noexcept {
    return kind == Kind::symbol && text == symbol;
  }
  [[nodiscard]] bool is_word(std::string_view word) const noexcept {
    return kind == Kind::identifier && text == word;
  }
};

/// Splits one text into tokens. Never reads past the text.
class Scanner {
 public:
  explicit Scanner(std::string_view text) noexcept : text_(text) {}

  /// The next token (kind `end` at the end of the text). `line` is set.
  Token next();
  /// The rest of the current line (a backslash before the line end joins
  /// the next line), consumed; for directive arguments.
  std::string rest_of_line();
  [[nodiscard]] std::uint32_t line() const noexcept { return line_; }
  /// Whether the next byte is `(` with no blank before it.
  [[nodiscard]] bool at_open_paren() const noexcept { return pos_ < text_.size() && text_[pos_] == '('; }

 private:
  void skip_blanks_and_comments();
  bool skip_comment();
  Token identifier();
  Token escaped();
  Token number();
  Token string_literal();
  Token symbol();
  [[nodiscard]] char at(std::size_t offset) const noexcept {
    return pos_ + offset < text_.size() ? text_[pos_ + offset] : '\0';
  }

  std::string_view text_;
  std::size_t pos_ = 0;
  std::uint32_t line_ = 1;
};

/// Hands out the tokens of a file after preprocessing.
class Preprocessor {
 public:
  using Warn = std::function<void(const Token& where, std::string text)>;

  Preprocessor(const ReadOptions& options, std::string top_name, Warn warn);

  /// The next token after preprocessing; kind `end` at the end of the top
  /// file. An error stops the read.
  diag::Outcome<Token> next();
  /// Reads a whole macro-argument or directive context: start with the top
  /// file's bytes (kept by the caller for the whole read).
  void start(std::string_view bytes);
  [[nodiscard]] const std::string& file_name(std::uint32_t file) const { return files_.at(file); }
  [[nodiscard]] diag::Diagnostic error(const Token& where, std::string_view code, std::string text) const;

 private:
  struct Macro {
    std::vector<std::string> parameters;
    bool function_like = false;
    std::vector<Token> body;
  };
  /// One input on the stack: a file (scanner over owned or caller bytes)
  /// or a macro expansion (a token list).
  struct Frame {
    std::unique_ptr<std::string> owned;
    std::optional<Scanner> scanner;
    std::vector<Token> tokens;
    std::size_t pos = 0;
    std::uint32_t file = 0;
    bool macro = false;
  };
  struct Condition {
    bool parent_active = true;
    bool active = true;
    bool taken = false;
  };

  diag::Outcome<Token> raw_next();
  diag::Status directive(const Token& token);
  diag::Status conditional(const Token& token, Scanner* scanner);
  diag::Status define(Scanner& scanner, const Token& where);
  diag::Status include(Scanner& scanner, const Token& where);
  diag::Status expand(const Macro& macro, const Token& where);
  diag::Outcome<std::vector<std::vector<Token>>> macro_arguments(const Token& where);
  diag::Status charge(const Token& where, std::uint64_t bytes, bool include_read);
  [[nodiscard]] bool active() const noexcept { return conditions_.empty() || conditions_.back().active; }
  [[nodiscard]] std::size_t macro_depth() const noexcept;
  [[nodiscard]] std::size_t file_depth() const noexcept;

  const ReadOptions& options_;
  Warn warn_;
  std::vector<std::string> files_;
  std::vector<Frame> stack_;
  std::map<std::string, Macro, std::less<>> macros_;
  std::vector<Condition> conditions_;
  std::uint64_t bytes_ = 0;  // included bytes and macro expansions (kIncludeBytesPerLogicalLine)
  std::size_t includes_ = 0;
};

}  // namespace hefesto::lvs::verilog
