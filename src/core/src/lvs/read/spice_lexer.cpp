// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// SPICE/CDL lexer (lvs-netlist-input "SPICE lexical structure"). Lines are
// joined without recursion and the joined text is bounded by the logical
// line limit of Q-LVS-36 before it is copied, so no input grows memory past
// the limit. A run of comment lines is scanned for a following continuation
// only after a non-comment line, which keeps the lexer linear.
//
// Owner: LVSREAD.

#include "lvs/read/spice_lexer.hpp"

namespace hefesto::lvs::spice {

namespace {

bool is_separator(char c) noexcept {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

bool is_digit(char c) noexcept {
  return c >= '0' && c <= '9';
}

/// Whether `c` opens a quoted string after the token text `current`, given
/// whether a quote of the same kind follows in the line (lvs-netlist-input
/// "Quotes"): only then (NG-REP-04's `b"q` stays one name), and a single
/// quote directly after a digit opens none; a double quote after a letter
/// does (NG-READ-14's `p=x"1 + 2"`, R14-LVS-9).
bool opens_quote(char c, const std::string& current, bool closed_later) noexcept {
  const char before = current.empty() ? '\0' : current.back();
  const bool kind = c == '"' || (c == '\'' && !is_digit(before));
  return kind && closed_later;
}

}  // namespace

std::string_view Lexer::peek_line(std::size_t pos) const noexcept {
  const auto end = text_.find('\n', pos);
  return text_.substr(pos, (end == std::string_view::npos ? text_.size() : end) - pos);
}

bool Lexer::append_physical(std::string& out) {
  for (;;) {
    const auto end = text_.find('\n', pos_);
    auto segment = peek_line(pos_);
    if (segment.ends_with('\r')) {
      segment.remove_suffix(1);
    }
    const bool joined = segment.ends_with('\\');
    if (joined) {
      segment.remove_suffix(1);
    }
    if (out.size() + segment.size() > max_line_) {
      return false;
    }
    out.append(segment);
    pos_ = end == std::string_view::npos ? text_.size() : end + 1;
    ++line_;
    if (!joined || pos_ >= text_.size()) {
      return true;
    }
  }
}

std::size_t Lexer::continuation_after_comments(std::uint32_t& lines) const noexcept {
  std::size_t pos = pos_;
  std::uint32_t skipped = 0;
  while (pos < text_.size()) {
    const auto line = peek_line(pos);
    if (line.starts_with('+')) {
      lines = skipped;
      return pos;
    }
    if (!line.starts_with('*')) {
      return std::string_view::npos;
    }
    pos += line.size() + 1;
    ++skipped;
  }
  return std::string_view::npos;
}

Lexer::Next Lexer::next(LogicalLine& out) {
  if (pos_ >= text_.size()) {
    return Next::end;
  }
  out.text.clear();
  out.line = line_ + 1;
  if (!append_physical(out.text)) {
    return Next::too_long;
  }
  const bool comment = out.text.starts_with('*');
  for (;;) {
    std::uint32_t skipped = 0;
    std::size_t next_pos = std::string_view::npos;
    if (comment) {
      next_pos = (pos_ < text_.size() && text_[pos_] == '+') ? pos_ : std::string_view::npos;
    } else {
      next_pos = continuation_after_comments(skipped);
    }
    if (next_pos == std::string_view::npos) {
      return Next::line;
    }
    pos_ = next_pos + 1;  // past the '+'
    line_ += skipped;
    if (out.text.size() + 1 > max_line_) {
      return Next::too_long;
    }
    out.text.push_back(' ');
    if (!append_physical(out.text)) {
      return Next::too_long;
    }
  }
}

namespace {

/// The tokens of one logical line ("Quotes": spaces inside a quoted string
/// are dropped, so the string stays in its token).
class Tokenizer {
 public:
  // The last quote of each kind, found once, so a quote's partner is known
  // in constant time (a line of many unclosed quotes stays linear).
  explicit Tokenizer(std::string_view line)
      : line_(line), last_double_(line.rfind('"')), last_single_(line.rfind('\'')) {}

  std::vector<std::string> run() {
    for (std::size_t i = 0; i < line_.size(); ++i) {
      take(line_[i], i);
    }
    end_token();
    return std::move(tokens_);
  }

 private:
  void take(char c, std::size_t i) {
    if (quote_ != 0) {
      if (!is_separator(c)) {
        current_.push_back(c);
      }
      quote_ = c == quote_ ? '\0' : quote_;
      return;
    }
    if (is_separator(c)) {
      end_token();
      return;
    }
    const std::size_t last = c == '"' ? last_double_ : last_single_;
    if (opens_quote(c, current_, last != std::string_view::npos && last > i)) {
      quote_ = c;
    }
    current_.push_back(c);
  }

  void end_token() {
    if (!current_.empty()) {
      tokens_.push_back(std::move(current_));
      current_.clear();
    }
  }

  std::string_view line_;
  std::size_t last_double_;
  std::size_t last_single_;
  std::vector<std::string> tokens_;
  std::string current_;
  char quote_ = 0;
};

}  // namespace

std::vector<std::string> tokenize(std::string_view line) {
  return Tokenizer{line}.run();
}

}  // namespace hefesto::lvs::spice
