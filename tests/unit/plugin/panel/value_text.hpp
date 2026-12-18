// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// hf_value trees written as text, for the panel and overlay tests and their
// fuzz targets (tests/fuzz/fuzz_plugin_panel_tree.cpp,
// fuzz_plugin_overlay_dataset.cpp include this file by relative path):
//
//   [ ... ]      a LIST
//   "..."        a STRING; escapes \" \\ \n and \xHH (any byte)
//   #t #f        BOOL
//   #n           NONE
//   -12          INT (digits with an optional sign)
//   1.5 -2e3 nan inf -inf   DOUBLE (anything strtod reads whole with a '.',
//                'e', "nan" or "inf")
//   word         any other bare token is a STRING
//
// The tree owns its memory; root() stays valid while the ValueText lives.
// Parsing is bounded (depth and item count), so arbitrary bytes are safe.
// Owner: PANEL.

#pragma once

#include <cstdint>
#include <cstdlib>
#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/plugin.h"

namespace hefesto::plugin::test {

class ValueText {
 public:
  static constexpr std::size_t kMaxDepth = 512;
  static constexpr std::size_t kMaxItems = std::size_t{1} << 22;

  /// The tree of `text`, or nullopt when it is not one value.
  static std::optional<ValueText> parse(std::string_view text) {
    ValueText out;
    Parser p{text, out};
    auto root = p.value(0);
    p.skip_space();
    if (!root || p.pos != text.size()) {
      return std::nullopt;
    }
    out.root_ = *root;
    return out;
  }

  // Move-only: root_ points into strings_ and lists_, so a copy would point
  // into the original's storage. (libstdc++'s deque move constructor is not
  // noexcept, so a copyable ValueText was copied, not moved, when a
  // std::vector<ValueText> grew, leaving the copies' trees dangling.)
  ValueText() = default;
  ValueText(const ValueText&) = delete;
  ValueText& operator=(const ValueText&) = delete;
  ValueText(ValueText&&) = default;
  ValueText& operator=(ValueText&&) = default;
  ~ValueText() = default;

  [[nodiscard]] const hf_value* root() const noexcept { return &root_; }

  static hf_value make(std::int32_t kind) noexcept {
    hf_value v{};
    v.struct_size = sizeof(hf_value);
    v.kind = kind;
    return v;
  }

  // Owning builders for trees too large to write as text.
  hf_value str(std::string text) {
    const std::string& s = strings_.emplace_back(std::move(text));
    hf_value v = make(HF_VALUE_STRING);
    v.s = hf_str{s.data(), s.size()};
    return v;
  }
  hf_value list(std::vector<hf_value> items) {
    const std::vector<hf_value>& l = lists_.emplace_back(std::move(items));
    hf_value v = make(HF_VALUE_LIST);
    v.items = l.data();
    v.count = l.size();
    return v;
  }
  static hf_value integer(std::int64_t i) noexcept {
    hf_value v = make(HF_VALUE_INT);
    v.i = i;
    return v;
  }
  static hf_value real(double d) noexcept {
    hf_value v = make(HF_VALUE_DOUBLE);
    v.d = d;
    return v;
  }
  void set_root(hf_value v) noexcept { root_ = v; }

 private:
  struct Parser {
    std::string_view text;
    ValueText& out;
    std::size_t pos = 0;
    std::size_t items = 0;

    void skip_space() {
      while (pos < text.size() && (text[pos] == ' ' || text[pos] == '\n' || text[pos] == '\t' || text[pos] == '\r')) {
        ++pos;
      }
    }

    std::optional<hf_value> value(std::size_t depth) {
      skip_space();
      if (pos >= text.size() || depth > kMaxDepth || ++items > kMaxItems) {
        return std::nullopt;
      }
      if (text[pos] == '[') {
        ++pos;
        return list(depth);
      }
      if (text[pos] == '"') {
        ++pos;
        return quoted();
      }
      return bare();
    }

    std::optional<hf_value> list(std::size_t depth) {
      std::vector<hf_value> elements;
      for (;;) {
        skip_space();
        if (pos >= text.size()) {
          return std::nullopt;
        }
        if (text[pos] == ']') {
          ++pos;
          return out.list(std::move(elements));
        }
        auto v = value(depth + 1);
        if (!v) {
          return std::nullopt;
        }
        elements.push_back(*v);
      }
    }

    static int hex(char c) {
      if (c >= '0' && c <= '9') {
        return c - '0';
      }
      if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
      }
      return (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
    }

    std::optional<hf_value> quoted() {
      std::string s;
      while (pos < text.size() && text[pos] != '"') {
        char c = text[pos++];
        if (c == '\\' && pos < text.size()) {
          const char e = text[pos++];
          if (e == 'n') {
            c = '\n';
          } else if (e == 'x' && pos + 1 < text.size() && hex(text[pos]) >= 0 && hex(text[pos + 1]) >= 0) {
            c = static_cast<char>(hex(text[pos]) * 16 + hex(text[pos + 1]));
            pos += 2;
          } else {
            c = e;
          }
        }
        s.push_back(c);
      }
      if (pos >= text.size()) {
        return std::nullopt;
      }
      ++pos;
      return out.str(std::move(s));
    }

    std::optional<hf_value> bare() {
      const std::size_t start = pos;
      while (pos < text.size() && text[pos] != ' ' && text[pos] != '\n' && text[pos] != '\t' && text[pos] != '\r' &&
             text[pos] != '[' && text[pos] != ']' && text[pos] != '"') {
        ++pos;
      }
      const std::string token{text.substr(start, pos - start)};
      if (token.empty()) {
        return std::nullopt;
      }
      if (token == "#t" || token == "#f") {
        hf_value v = make(HF_VALUE_BOOL);
        v.i = token == "#t" ? 1 : 0;
        return v;
      }
      if (token == "#n") {
        return make(HF_VALUE_NONE);
      }
      return number(token);
    }

    std::optional<hf_value> number(const std::string& token) {
      const bool sign = token[0] == '-' || token[0] == '+';
      const bool digits = token.size() > (sign ? 1U : 0U) &&
                          token.find_first_not_of("0123456789", sign ? 1 : 0) == std::string::npos;
      if (digits && token.size() <= 18) {
        return integer(std::strtoll(token.c_str(), nullptr, 10));
      }
      const bool floaty = token.find_first_of(".eE") != std::string::npos || token.find("nan") != std::string::npos ||
                          token.find("inf") != std::string::npos;
      char* end = nullptr;
      const double d = std::strtod(token.c_str(), &end);
      if (floaty && end == token.c_str() + token.size()) {
        return real(d);
      }
      return out.str(token);
    }
  };

  std::deque<std::string> strings_;
  std::deque<std::vector<hf_value>> lists_;
  hf_value root_ = make(HF_VALUE_NONE);
};

}  // namespace hefesto::plugin::test
