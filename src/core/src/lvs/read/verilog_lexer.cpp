// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scanner and preprocessor of the structural Verilog reader
// (verilog_lexer.hpp).
//
// Owner: LVSREAD.

#include "lvs/read/verilog_lexer.hpp"

#include <algorithm>
#include <array>
#include <utility>

#include "hefesto/lvs/read/codes.hpp"
#include "hefesto/platform/file_system.hpp"
#include "lvs/read/read_common.hpp"
#include "lvs/read/spice_reader.hpp"

namespace hefesto::lvs::verilog {

namespace codes = read_codes;

namespace {

bool is_blank(char c) noexcept {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v';
}

bool is_letter(char c) noexcept {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

bool is_digit(char c) noexcept {
  return c >= '0' && c <= '9';
}

bool is_word_char(char c) noexcept {
  return is_letter(c) || is_digit(c) || c == '$';
}

bool is_base(char c) noexcept {
  return c == 'b' || c == 'B' || c == 'o' || c == 'O' || c == 'd' || c == 'D' || c == 'h' || c == 'H';
}

bool is_based_digit(char c) noexcept {
  return is_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F') || c == 'x' || c == 'X' || c == 'z' ||
         c == 'Z' || c == '?' || c == '_';
}

constexpr std::array<std::string_view, 19> kMultiSymbols{"<<<", ">>>", "===", "!==", "**", "<=", ">=", "==", "!=",
                                                         "&&", "||", "<<", ">>", "+:", "-:", "::", "->", "~&", "~|"};

/// Directives that take no arguments: only the word is skipped.
constexpr std::array<std::string_view, 7> kBareDirectives{"celldefine",       "endcelldefine", "resetall",
                                                          "nounconnected_drive", "end_keywords", "endprotect",
                                                          "protect"};

}  // namespace

// --- Scanner -------------------------------------------------------------

bool Scanner::skip_comment() {
  if (at(0) == '/' && at(1) == '/') {
    while (pos_ < text_.size() && text_[pos_] != '\n') {
      ++pos_;
    }
    return true;
  }
  const bool block = at(0) == '/' && at(1) == '*';
  const bool attribute = at(0) == '(' && at(1) == '*' && at(2) != ')';
  if (!block && !attribute) {
    return false;
  }
  pos_ += 2;
  while (pos_ < text_.size() && !(text_[pos_] == '*' && at(1) == (block ? '/' : ')'))) {
    line_ += text_[pos_] == '\n' ? 1U : 0U;
    ++pos_;
  }
  pos_ = std::min(pos_ + 2, text_.size());
  return true;
}

void Scanner::skip_blanks_and_comments() {
  for (;;) {
    while (pos_ < text_.size() && is_blank(text_[pos_])) {
      line_ += text_[pos_] == '\n' ? 1U : 0U;
      ++pos_;
    }
    if (!skip_comment()) {
      return;
    }
  }
}

Token Scanner::identifier() {
  const std::size_t start = pos_;
  while (pos_ < text_.size() && is_word_char(text_[pos_])) {
    ++pos_;
  }
  return Token{Token::Kind::identifier, std::string{text_.substr(start, pos_ - start)}, line_, 0};
}

Token Scanner::escaped() {
  const std::size_t start = pos_;
  ++pos_;
  while (pos_ < text_.size() && !is_blank(text_[pos_])) {
    ++pos_;
  }
  return Token{Token::Kind::identifier, std::string{text_.substr(start, pos_ - start)} + " ", line_, 0};
}

Token Scanner::number() {
  const std::size_t start = pos_;
  while (pos_ < text_.size() && (is_digit(text_[pos_]) || text_[pos_] == '_')) {
    ++pos_;
  }
  if (at(0) == '.' && is_digit(at(1))) {
    ++pos_;
    while (pos_ < text_.size() && (is_digit(text_[pos_]) || text_[pos_] == '_')) {
      ++pos_;
    }
  }
  if ((at(0) == 'e' || at(0) == 'E') && (is_digit(at(1)) || ((at(1) == '-' || at(1) == '+') && is_digit(at(2))))) {
    pos_ += 2;
    while (pos_ < text_.size() && is_digit(text_[pos_])) {
      ++pos_;
    }
  }
  std::size_t look = pos_;
  while (look < text_.size() && (text_[look] == ' ' || text_[look] == '\t')) {
    ++look;
  }
  if (look < text_.size() && text_[look] == '\'') {
    pos_ = look;
  }
  if (at(0) == '\'') {
    ++pos_;
    pos_ += (at(0) == 's' || at(0) == 'S') ? 1U : 0U;
    pos_ += is_base(at(0)) ? 1U : 0U;
    while (pos_ < text_.size() && (text_[pos_] == ' ' || text_[pos_] == '\t')) {
      ++pos_;
    }
    while (pos_ < text_.size() && is_based_digit(text_[pos_])) {
      ++pos_;
    }
  }
  std::string text{text_.substr(start, pos_ - start)};
  std::erase_if(text, [](char c) { return c == ' ' || c == '\t'; });
  return Token{Token::Kind::number, std::move(text), line_, 0};
}

Token Scanner::string_literal() {
  const std::size_t start = ++pos_;
  while (pos_ < text_.size() && text_[pos_] != '"' && text_[pos_] != '\n') {
    pos_ += (text_[pos_] == '\\' && pos_ + 1 < text_.size()) ? 2U : 1U;
  }
  Token token{Token::Kind::string, std::string{text_.substr(start, std::min(pos_, text_.size()) - start)}, line_, 0};
  pos_ = std::min(pos_ + 1, text_.size());
  return token;
}

Token Scanner::symbol() {
  for (const auto symbol : kMultiSymbols) {
    if (text_.substr(pos_, symbol.size()) == symbol) {
      pos_ += symbol.size();
      return Token{Token::Kind::symbol, std::string{symbol}, line_, 0};
    }
  }
  return Token{Token::Kind::symbol, std::string(1, text_[pos_++]), line_, 0};
}

Token Scanner::next() {
  skip_blanks_and_comments();
  if (pos_ >= text_.size()) {
    return Token{Token::Kind::end, {}, line_, 0};
  }
  const char c = text_[pos_];
  if (is_letter(c) || c == '$') {
    return identifier();
  }
  if (c == '\\') {
    return escaped();
  }
  if (is_digit(c) || (c == '\'' && (is_base(at(1)) || at(1) == 's' || at(1) == 'S' || is_based_digit(at(1))))) {
    return number();
  }
  if (c == '"') {
    return string_literal();
  }
  if (c == '`' && is_letter(at(1))) {
    ++pos_;
    Token token = identifier();
    token.kind = Token::Kind::directive;
    return token;
  }
  return symbol();
}

std::string Scanner::rest_of_line() {
  std::string out;
  while (pos_ < text_.size() && text_[pos_] != '\n') {
    if (text_[pos_] == '\\' && at(1) == '\n') {
      out += '\n';
      pos_ += 2;
      ++line_;
      continue;
    }
    if (text_[pos_] == '/' && at(1) == '/') {
      while (pos_ < text_.size() && text_[pos_] != '\n') {
        ++pos_;
      }
      break;
    }
    out += text_[pos_++];
  }
  return out;
}

// --- Preprocessor --------------------------------------------------------

Preprocessor::Preprocessor(const ReadOptions& options, std::string top_name, Warn warn)
    : options_(options), warn_(std::move(warn)), files_{std::move(top_name)} {}

void Preprocessor::start(std::string_view bytes) {
  Frame frame;
  frame.scanner.emplace(bytes);
  stack_.push_back(std::move(frame));
}

diag::Diagnostic Preprocessor::error(const Token& where, std::string_view code, std::string text) const {
  return diag::make(code, std::move(text), diag::SourceLocation{files_.at(where.file), where.line});
}

std::size_t Preprocessor::macro_depth() const noexcept {
  return static_cast<std::size_t>(std::count_if(stack_.begin(), stack_.end(), [](const Frame& f) { return f.macro; }));
}

std::size_t Preprocessor::file_depth() const noexcept {
  return stack_.size() - macro_depth();
}

diag::Status Preprocessor::charge(const Token& where, std::uint64_t bytes, bool include_read) {
  const std::uint64_t limit = spice::kIncludeBytesPerLogicalLine * options_.limits.logical_line;
  bytes_ += bytes;
  if (bytes_ <= limit) {
    return diag::Done{};
  }
  const auto& code = include_read ? codes::kIncludeCount : codes::kVerilogLimit;
  return error(where, code,
               "more than " + std::to_string(limit) + " bytes of include files and macro expansions in one netlist at " +
                   files_.at(where.file) + " line " + std::to_string(where.line));
}

diag::Outcome<Token> Preprocessor::raw_next() {
  while (!stack_.empty()) {
    Frame& frame = stack_.back();
    if (frame.macro) {
      if (frame.pos < frame.tokens.size()) {
        return frame.tokens[frame.pos++];
      }
      stack_.pop_back();
      continue;
    }
    Token token = frame.scanner->next();
    token.file = frame.file;
    if (token.kind != Token::Kind::end) {
      return token;
    }
    if (stack_.size() == 1) {
      return token;
    }
    stack_.pop_back();
  }
  return Token{};
}

diag::Outcome<Token> Preprocessor::next() {
  for (;;) {
    auto token = raw_next();
    if (!token) {
      return token;
    }
    Token& t = token.value();
    if (t.text.size() > options_.limits.name_length) {
      return error(t, codes::kNameLength,
                   "token of " + std::to_string(t.text.size()) + " bytes exceeds the name-length limit of " +
                       std::to_string(options_.limits.name_length) + " bytes in " + files_.at(t.file) + " line " +
                       std::to_string(t.line));
    }
    if (t.kind == Token::Kind::directive) {
      if (auto status = directive(t); !status) {
        return status.error();
      }
      continue;
    }
    if (t.kind == Token::Kind::end || active()) {
      return token;
    }
  }
}

diag::Status Preprocessor::conditional(const Token& token, Scanner* scanner) {
  const std::string& word = token.text;
  auto name = [&]() -> std::string {
    if (scanner == nullptr) {
      return {};
    }
    const Token next = scanner->next();
    return next.text;
  };
  if (word == "ifdef" || word == "ifndef") {
    const bool defined = macros_.contains(name());
    const bool parent = active();
    const bool value = (word == "ifdef") == defined;
    conditions_.push_back(Condition{parent, parent && value, value});
    return diag::Done{};
  }
  if (conditions_.empty()) {
    warn_(token, "`" + word + " without `ifdef");
    return diag::Done{};
  }
  Condition& top = conditions_.back();
  if (word == "elsif") {
    const bool value = macros_.contains(name());
    top.active = top.parent_active && !top.taken && value;
    top.taken = top.taken || value;
  } else if (word == "else") {
    top.active = top.parent_active && !top.taken;
    top.taken = true;
  } else {
    conditions_.pop_back();
  }
  return diag::Done{};
}

diag::Status Preprocessor::directive(const Token& token) {
  const std::string& word = token.text;
  Frame& frame = stack_.back();
  Scanner* scanner = frame.macro ? nullptr : &*frame.scanner;
  if (word == "ifdef" || word == "ifndef" || word == "elsif" || word == "else" || word == "endif") {
    return conditional(token, scanner);
  }
  if (!active()) {
    return diag::Done{};
  }
  if (const auto macro = macros_.find(word); macro != macros_.end()) {
    return expand(macro->second, token);
  }
  if (scanner == nullptr) {
    warn_(token, "directive `" + word + " inside a macro is ignored");
    return diag::Done{};
  }
  if (word == "define") {
    return define(*scanner, token);
  }
  if (word == "include") {
    return include(*scanner, token);
  }
  if (word == "undef") {
    macros_.erase(scanner->next().text);
    return diag::Done{};
  }
  if (std::find(kBareDirectives.begin(), kBareDirectives.end(), word) == kBareDirectives.end()) {
    (void)scanner->rest_of_line();  // `timescale, `default_nettype, unknown macros, ...
  }
  return diag::Done{};
}

diag::Status Preprocessor::define(Scanner& scanner, const Token& where) {
  const Token name = scanner.next();
  if (name.kind != Token::Kind::identifier) {
    warn_(where, "`define without a macro name");
    (void)scanner.rest_of_line();
    return diag::Done{};
  }
  Macro macro;
  if (scanner.at_open_paren()) {
    macro.function_like = true;
    (void)scanner.next();
    for (Token t = scanner.next(); t.kind != Token::Kind::end && !t.is(")"); t = scanner.next()) {
      if (t.kind == Token::Kind::identifier) {
        macro.parameters.push_back(t.text);
      }
    }
  }
  const std::string body = scanner.rest_of_line();
  Scanner body_scanner{body};
  for (Token t = body_scanner.next(); t.kind != Token::Kind::end; t = body_scanner.next()) {
    t.line = where.line;
    t.file = where.file;
    macro.body.push_back(std::move(t));
  }
  macros_[name.text] = std::move(macro);
  return diag::Done{};
}

diag::Outcome<std::vector<std::vector<Token>>> Preprocessor::macro_arguments(const Token& where) {
  std::vector<std::vector<Token>> arguments;
  auto open = raw_next();
  if (!open || !open.value().is("(")) {
    return arguments;  // a function-like macro used without arguments
  }
  arguments.emplace_back();
  std::size_t depth = 0;
  for (;;) {
    auto token = raw_next();
    if (!token) {
      return token.error();
    }
    const Token& t = token.value();
    if (t.kind == Token::Kind::end) {
      return error(where, codes::kVerilogLimit, "unterminated arguments of a macro use");
    }
    if (depth == 0 && t.is(")")) {
      return arguments;
    }
    if (depth == 0 && t.is(",")) {
      arguments.emplace_back();
      continue;
    }
    depth += (t.is("(") || t.is("{") || t.is("[")) ? 1U : 0U;
    depth -= (depth > 0 && (t.is(")") || t.is("}") || t.is("]"))) ? 1U : 0U;
    arguments.back().push_back(t);
  }
}

diag::Status Preprocessor::expand(const Macro& macro, const Token& where) {
  if (macro_depth() >= options_.limits.nesting) {
    return error(where, codes::kVerilogLimit,
                 "macro expansion nesting limit of " + std::to_string(options_.limits.nesting) + " exceeded at `" +
                     where.text);
  }
  std::vector<std::vector<Token>> arguments;
  if (macro.function_like) {
    auto parsed = macro_arguments(where);
    if (!parsed) {
      return parsed.error();
    }
    arguments = std::move(parsed).value();
  }
  Frame frame;
  frame.macro = true;
  frame.file = where.file;
  std::uint64_t bytes = 64;  // each expansion costs at least this much
  for (const Token& t : macro.body) {
    const auto parameter = std::find(macro.parameters.begin(), macro.parameters.end(), t.text);
    const auto index = static_cast<std::size_t>(parameter - macro.parameters.begin());
    if (t.kind == Token::Kind::identifier && parameter != macro.parameters.end() && index < arguments.size()) {
      frame.tokens.insert(frame.tokens.end(), arguments[index].begin(), arguments[index].end());
    } else {
      frame.tokens.push_back(t);
    }
  }
  for (auto& t : frame.tokens) {
    t.line = where.line;
    bytes += t.text.size();
  }
  if (auto status = charge(where, bytes, false); !status) {
    return status;
  }
  stack_.push_back(std::move(frame));
  return diag::Done{};
}

diag::Status Preprocessor::include(Scanner& scanner, const Token& where) {
  std::string argument = scanner.rest_of_line();
  const auto first = argument.find_first_of("\"<");
  const auto last = argument.find_last_of("\">");
  if (first == std::string::npos || last == std::string::npos || last <= first) {
    warn_(where, "`include without a file name");
    return diag::Done{};
  }
  argument = argument.substr(first + 1, last - first - 1);
  if (file_depth() >= options_.limits.include_depth) {
    return error(where, codes::kIncludeDepth,
                 "include depth limit of " + std::to_string(options_.limits.include_depth) + " exceeded in " +
                     files_.at(where.file) + " line " + std::to_string(where.line));
  }
  if (++includes_ > spice::kMaxIncludes) {
    return error(where, codes::kIncludeCount,
                 "more than " + std::to_string(spice::kMaxIncludes) + " include reads in one netlist at " +
                     files_.at(where.file) + " line " + std::to_string(where.line));
  }
  auto path = read::include_path(options_, files_.at(where.file), where.line, argument);
  if (!path) {
    return path.error();
  }
  if (options_.files == nullptr) {
    return error(where, codes::kPathUnreadable, "no file service to read include file '" + path.value() + "'");
  }
  auto bytes = options_.files->read(path.value());
  if (!bytes) {
    warn_(where, "Error in Verilog file include: No file " + path.value());
    return diag::Done{};
  }
  if (auto status = charge(where, bytes.value().size(), true); !status) {
    return status;
  }
  Frame frame;
  frame.owned = std::make_unique<std::string>(std::move(bytes).value());
  frame.scanner.emplace(*frame.owned);
  frame.file = static_cast<std::uint32_t>(files_.size());
  files_.push_back(std::move(path).value());
  stack_.push_back(std::move(frame));
  return diag::Done{};
}

}  // namespace hefesto::lvs::verilog
