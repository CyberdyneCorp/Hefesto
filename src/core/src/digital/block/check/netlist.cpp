// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Design names and port lists of a block's netlist and DEF views, for
// consistency checks 3 and 5 (block/check/check.hpp). Tolerant scanners:
// Verilog (vh, nl, pnl; comments and preprocessor lines dropped, so ports
// under `ifdef USE_POWER_PINS` count, ANSI and non-ANSI headers, bus ranges
// expanded to name[i]), SPICE/CDL `.subckt` with `+` continuations, and the
// DEF `DESIGN` statement. Anything unreadable yields no name or no ports.
//
// Owner: IMPORT.

#include <algorithm>
#include <cctype>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/digital/block/check/check.hpp"

namespace hefesto::digital {

namespace {

constexpr std::size_t kMaxBusBits = 65536;

bool is_ident(char c) noexcept {
  return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '$';
}

// Verilog text without comments and preprocessor directive lines.
std::string verilog_code(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  bool line_start = true;
  for (std::size_t i = 0; i < text.size(); ++i) {
    const char c = text[i];
    if (text.substr(i, 2) == "//" || (line_start && c == '`')) {
      i = std::min(text.find('\n', i), text.size()) - 1;
      continue;
    }
    if (text.substr(i, 2) == "/*") {
      const std::size_t end = text.find("*/", i + 2);
      i = end == std::string_view::npos ? text.size() : end + 1;
      out += ' ';
      continue;
    }
    line_start = c == '\n' || (line_start && (c == ' ' || c == '\t'));
    out += c;
  }
  return out;
}

// Verilog tokens: identifiers (escaped ones without the escape), numbers,
// and single punctuation characters.
std::vector<std::string> verilog_tokens(std::string_view code) {
  std::vector<std::string> out;
  for (std::size_t i = 0; i < code.size();) {
    const char c = code[i];
    if (std::isspace(static_cast<unsigned char>(c)) != 0) {
      ++i;
    } else if (c == '\\') {
      std::size_t end = i + 1;
      while (end < code.size() && std::isspace(static_cast<unsigned char>(code[end])) == 0) {
        ++end;
      }
      out.emplace_back(code.substr(i + 1, end - i - 1));
      i = end;
    } else if (is_ident(c)) {
      std::size_t end = i;
      while (end < code.size() && (is_ident(code[end]) || code[end] == '\'')) {
        ++end;
      }
      out.emplace_back(code.substr(i, end - i));
      i = end;
    } else {
      out.emplace_back(1, c);
      ++i;
    }
  }
  return out;
}

std::optional<long> number(const std::string& token) {
  if (token.empty() || token.size() > 9 || !std::all_of(token.begin(), token.end(), ::isdigit)) {
    return std::nullopt;
  }
  return std::stol(token);
}

// A `[msb:lsb]` range at tokens[i] ('['): its bounds; `i` moves past `]`.
std::optional<std::pair<long, long>> range_at(const std::vector<std::string>& t, std::size_t& i) {
  if (i + 4 < t.size() && t[i] == "[" && t[i + 2] == ":" && t[i + 4] == "]") {
    const auto msb = number(t[i + 1]);
    const auto lsb = number(t[i + 3]);
    i += 5;
    if (msb && lsb) {
      return std::pair{*msb, *lsb};
    }
  }
  return std::nullopt;
}

void add_port(std::vector<std::string>& out, const std::string& name, std::optional<std::pair<long, long>> range) {
  if (!range) {
    out.push_back(name);
    return;
  }
  const long step = range->first >= range->second ? -1 : 1;
  std::size_t bits = 0;
  for (long b = range->first;; b += step) {
    out.push_back(name + "[" + std::to_string(b) + "]");
    if (b == range->second || ++bits >= kMaxBusBits) {
      break;
    }
  }
}

bool is_direction(const std::string& t) noexcept {
  return t == "input" || t == "output" || t == "inout";
}

bool is_net_qualifier(const std::string& t) noexcept {
  return t == "wire" || t == "reg" || t == "logic" || t == "signed" || t == "unsigned" || t == "tri" || t == "var";
}

// One `input|output|inout [qualifiers] [range] a, b` declaration at t[i];
// records each name's range. `i` moves to the terminating `;`, `)` or the
// next direction keyword.
void declaration(const std::vector<std::string>& t, std::size_t& i,
                 std::vector<std::pair<std::string, std::optional<std::pair<long, long>>>>& decls) {
  ++i;
  while (i < t.size() && is_net_qualifier(t[i])) {
    ++i;
  }
  std::optional<std::pair<long, long>> range;
  if (i < t.size() && t[i] == "[") {
    range = range_at(t, i);
  }
  while (i < t.size() && t[i] != ";" && t[i] != ")" && !is_direction(t[i])) {
    if (t[i] != ",") {
      decls.emplace_back(t[i], range);
    }
    ++i;
  }
}

using Declarations = std::vector<std::pair<std::string, std::optional<std::pair<long, long>>>>;

// Moves `i` past a `#( ... )` parameter list at t[i], if any.
void skip_parameters(const std::vector<std::string>& t, std::size_t& i) {
  if (i >= t.size() || t[i] != "#") {
    return;
  }
  for (int depth = 0; ++i < t.size();) {
    depth += t[i] == "(" ? 1 : t[i] == ")" ? -1 : 0;
    if (depth == 0 && t[i] == ")") {
      ++i;
      return;
    }
  }
}

// The `( ... )` port list at t[i]: plain names into `header`, ANSI
// declarations into `decls`; `i` moves to the closing parenthesis.
void port_list(const std::vector<std::string>& t, std::size_t& i, std::vector<std::string>& header,
               Declarations& decls) {
  if (i >= t.size() || t[i] != "(") {
    return;
  }
  for (++i; i < t.size() && t[i] != ")";) {
    if (is_direction(t[i])) {
      declaration(t, i, decls);
      continue;
    }
    if (t[i] != ",") {
      header.push_back(t[i]);
    }
    ++i;
  }
}

std::vector<std::string> module_ports(const std::vector<std::string>& t, std::size_t i) {
  // t[i] is the module name; the header list follows in parentheses.
  std::vector<std::string> header;
  Declarations decls;
  ++i;
  skip_parameters(t, i);
  port_list(t, i, header, decls);
  for (; i < t.size() && t[i] != "endmodule"; ++i) {
    if (is_direction(t[i])) {
      declaration(t, i, decls);
    }
  }
  std::vector<std::string> out;
  if (header.empty()) {  // ANSI: the declarations are the ports
    for (const auto& [name, range] : decls) {
      add_port(out, name, range);
    }
    return out;
  }
  for (const std::string& name : header) {
    const auto it = std::find_if(decls.begin(), decls.end(), [&](const auto& d) { return d.first == name; });
    add_port(out, name, it == decls.end() ? std::nullopt : it->second);
  }
  return out;
}

// The whitespace-separated words of one line.
std::vector<std::string> line_words(std::string_view line) {
  std::vector<std::string> words;
  const auto space = [](char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; };
  std::size_t i = 0;
  while (i < line.size()) {
    const auto start = std::find_if_not(line.begin() + static_cast<std::ptrdiff_t>(i), line.end(), space);
    const auto end = std::find_if(start, line.end(), space);
    if (start != end) {
      words.emplace_back(start, end);
    }
    i = static_cast<std::size_t>(end - line.begin());
  }
  return words;
}

// SPICE/CDL statements with `+` continuations joined, lower-cased keyword
// detection only.
std::vector<std::vector<std::string>> spice_statements(std::string_view text) {
  std::vector<std::vector<std::string>> out;
  std::size_t pos = 0;
  while (pos < text.size()) {
    const std::size_t eol = std::min(text.find('\n', pos), text.size());
    std::vector<std::string> words = line_words(text.substr(pos, eol - pos));
    pos = eol + 1;
    if (words.empty() || words[0].front() == '*') {
      continue;
    }
    if (words[0] == "+" && !out.empty()) {
      out.back().insert(out.back().end(), words.begin() + 1, words.end());
    } else if (words[0].front() == '+' && !out.empty()) {
      words[0].erase(0, 1);
      out.back().insert(out.back().end(), words.begin(), words.end());
    } else {
      out.push_back(std::move(words));
    }
  }
  return out;
}

bool is_subckt(const std::string& word) {
  std::string lower = word;
  std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return std::tolower(c); });
  return lower == ".subckt";
}

bool is_verilog(std::string_view view) noexcept {
  return view == "vh" || view == "nl" || view == "pnl";
}

bool is_spice(std::string_view view) noexcept {
  return view == "spice" || view == "cdl";
}

}  // namespace

std::optional<std::string> declared_design(std::string_view view, std::string_view text) {
  if (is_verilog(view)) {
    const auto t = verilog_tokens(verilog_code(text));
    const auto it = std::find(t.begin(), t.end(), "module");
    return it != t.end() && it + 1 != t.end() ? std::optional<std::string>{*(it + 1)} : std::nullopt;
  }
  if (is_spice(view)) {
    for (const auto& words : spice_statements(text)) {
      if (words.size() > 1 && is_subckt(words[0])) {
        return words[1];
      }
    }
    return std::nullopt;
  }
  if (view == "def") {
    const auto t = verilog_tokens(text);
    const auto it = std::find(t.begin(), t.end(), "DESIGN");
    return it != t.end() && it + 1 != t.end() ? std::optional<std::string>{*(it + 1)} : std::nullopt;
  }
  return std::nullopt;
}

namespace {

// The port list of Verilog module `name`.
std::vector<std::string> verilog_ports(std::string_view text, std::string_view name) {
  const auto t = verilog_tokens(verilog_code(text));
  for (std::size_t i = 0; i + 1 < t.size(); ++i) {
    if (t[i] == "module" && t[i + 1] == name) {
      return module_ports(t, i + 1);
    }
  }
  return {};
}

// The nodes of `.subckt name` up to its first parameter.
std::vector<std::string> spice_ports(std::string_view text, std::string_view name) {
  std::vector<std::string> out;
  for (const auto& words : spice_statements(text)) {
    if (words.size() > 1 && is_subckt(words[0]) && words[1] == name) {
      const auto params = std::find_if(words.begin() + 2, words.end(),
                                       [](const std::string& w) { return w.find('=') != std::string::npos; });
      out.assign(words.begin() + 2, params);
      break;
    }
  }
  return out;
}

}  // namespace

std::vector<std::string> netlist_ports(std::string_view view, std::string_view text, std::string_view name) {
  std::vector<std::string> out;
  if (is_verilog(view)) {
    out = verilog_ports(text, name);
  } else if (is_spice(view)) {
    out = spice_ports(text, name);
  }
  for (std::string& port : out) {
    port = canonical_pin_name(port);
  }
  return out;
}

}  // namespace hefesto::digital
