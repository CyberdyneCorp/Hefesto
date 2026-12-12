// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The span-keeping JSON reader of the configuration editor (readers.hpp;
// Q-DIGITAL-28): strict RFC 8259 over UTF-8 text, recursive descent with the
// nesting-depth and key-count limits of Q-DIGITAL-18 checked as it reads.
// Every value and key records its byte span so the writer can copy untouched
// text byte for byte (Q-DIGITAL-8).
//
// Owner: CONFIG.

#include <cstdint>
#include <string>
#include <utility>

#include "digital/config/readers.hpp"
#include "hefesto/digital/codes.hpp"

namespace hefesto::digital::config::detail {

namespace {

// The length of the UTF-8 sequence starting at text[i] (0 when invalid).
std::size_t utf8_length(std::string_view text, std::size_t i) noexcept {
  const auto byte = [&](std::size_t k) { return static_cast<unsigned char>(text[k]); };
  const unsigned char c = byte(i);
  std::size_t n = 0;
  std::uint32_t min = 0;
  if (c < 0x80) {
    return 1;
  }
  if ((c & 0xE0) == 0xC0) {
    n = 2;
    min = 0x80;
  } else if ((c & 0xF0) == 0xE0) {
    n = 3;
    min = 0x800;
  } else if ((c & 0xF8) == 0xF0) {
    n = 4;
    min = 0x10000;
  } else {
    return 0;
  }
  if (i + n > text.size()) {
    return 0;
  }
  std::uint32_t cp = c & (0x7F >> n);
  for (std::size_t k = 1; k < n; ++k) {
    if ((byte(i + k) & 0xC0) != 0x80) {
      return 0;
    }
    cp = (cp << 6) | (byte(i + k) & 0x3F);
  }
  const bool surrogate = cp >= 0xD800 && cp <= 0xDFFF;
  return cp < min || cp > 0x10FFFF || surrogate ? 0 : n;
}

// The offset of the first invalid UTF-8 byte, or npos.
std::size_t invalid_utf8(std::string_view text) noexcept {
  for (std::size_t i = 0; i < text.size();) {
    const std::size_t n = utf8_length(text, i);
    if (n == 0) {
      return i;
    }
    i += n;
  }
  return std::string_view::npos;
}

void append_utf8(std::string& out, std::uint32_t cp) {
  if (cp < 0x80) {
    out += static_cast<char>(cp);
  } else if (cp < 0x800) {
    out += static_cast<char>(0xC0 | (cp >> 6));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
    out += static_cast<char>(0xE0 | (cp >> 12));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else {
    out += static_cast<char>(0xF0 | (cp >> 18));
    out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  }
}

int hex_value(char c) noexcept {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'a' && c <= 'f') {
    return c - 'a' + 10;
  }
  if (c >= 'A' && c <= 'F') {
    return c - 'A' + 10;
  }
  return -1;
}

char simple_escape(char c) noexcept {
  switch (c) {
    case '"': return '"';
    case '\\': return '\\';
    case '/': return '/';
    case 'b': return '\b';
    case 'f': return '\f';
    case 'n': return '\n';
    case 'r': return '\r';
    case 't': return '\t';
    default: return 0;
  }
}

class JsonReader {
 public:
  JsonReader(std::string_view text, const ConfigLimits& limits) : text_(text), limits_(limits) {}

  diag::Outcome<ReadResult> document() {
    if (const std::size_t bad = invalid_utf8(text_); bad != std::string_view::npos) {
      return error_at(bad, "invalid UTF-8");
    }
    ReadResult result;
    if (auto ok = value(result.root, 1); !ok) {
      return ok.error();
    }
    skip_space();
    if (pos_ != text_.size()) {
      return error_at(pos_, "unexpected text after the top-level value");
    }
    return result;
  }

 private:
  diag::Diagnostic error_at(std::size_t offset, const std::string& what) const {
    return parse_error(line_of(text_, offset), what);
  }

  void skip_space() noexcept {
    while (pos_ < text_.size() && (text_[pos_] == ' ' || text_[pos_] == '\t' || text_[pos_] == '\n' ||
                                   text_[pos_] == '\r')) {
      ++pos_;
    }
  }

  diag::Status value(ConfigNode& node, std::size_t depth) {
    skip_space();
    if (pos_ >= text_.size()) {
      return error_at(pos_, "unexpected end of the text");
    }
    node.sourced = true;
    node.line = line_of(text_, pos_);
    node.span.begin = pos_;
    diag::Status status = dispatch(node, depth);
    node.span.end = pos_;
    return status;
  }

  diag::Status dispatch(ConfigNode& node, std::size_t depth) {
    const char c = text_[pos_];
    if (c == '{' || c == '[') {
      if (depth > limits_.depth) {
        return limit_error(limits_, "nesting depth", depth, limits_.depth);
      }
      return c == '{' ? object(node, depth) : array(node, depth);
    }
    if (c == '"') {
      node.kind = NodeKind::string;
      return string(node.text);
    }
    return literal(node);
  }

  diag::Status literal(ConfigNode& node) {
    for (const auto& [word, kind] : {std::pair{std::string_view{"true"}, NodeKind::boolean},
                                     std::pair{std::string_view{"false"}, NodeKind::boolean},
                                     std::pair{std::string_view{"null"}, NodeKind::null}}) {
      if (text_.substr(pos_, word.size()) == word) {
        node.kind = kind;
        node.text = std::string{word};
        pos_ += word.size();
        return diag::Done{};
      }
    }
    std::size_t end = pos_;
    while (end < text_.size() && std::string_view{"+-.0123456789eE"}.find(text_[end]) != std::string_view::npos) {
      ++end;
    }
    const std::string_view spelling = text_.substr(pos_, end - pos_);
    if (spelling.empty() || !is_json_number(spelling)) {
      return error_at(pos_, "expected a JSON value");
    }
    node.kind = NodeKind::number;
    node.text = std::string{spelling};
    pos_ = end;
    return diag::Done{};
  }

  // The four hex digits at `at` as a number, or -1.
  [[nodiscard]] int hex4(std::size_t at) const {
    if (at + 4 > text_.size()) {
      return -1;
    }
    int v = 0;
    for (std::size_t k = 0; k < 4; ++k) {
      const int h = hex_value(text_[at + k]);
      if (h < 0) {
        return -1;
      }
      v = v * 16 + h;
    }
    return v;
  }

  diag::Status unicode_escape(std::string& out) {
    const int first = hex4(pos_);
    if (first < 0) {
      return error_at(pos_, "malformed \\u escape");
    }
    pos_ += 4;
    std::uint32_t cp = static_cast<std::uint32_t>(first);
    if (cp >= 0xD800 && cp <= 0xDBFF) {
      const int second = text_.substr(pos_, 2) == "\\u" ? hex4(pos_ + 2) : -1;
      if (second < 0xDC00 || second > 0xDFFF) {
        return error_at(pos_, "unpaired surrogate in a \\u escape");
      }
      cp = 0x10000 + ((cp - 0xD800) << 10) + (static_cast<std::uint32_t>(second) - 0xDC00);
      pos_ += 6;
    } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
      return error_at(pos_, "unpaired surrogate in a \\u escape");
    }
    append_utf8(out, cp);
    return diag::Done{};
  }

  diag::Status escape(std::string& out) {
    if (pos_ >= text_.size()) {
      return error_at(pos_, "unterminated string");
    }
    const char e = text_[pos_++];
    if (e == 'u') {
      return unicode_escape(out);
    }
    const char simple = simple_escape(e);
    if (simple == 0) {
      return error_at(pos_ - 1, "invalid escape in a string");
    }
    out += simple;
    return diag::Done{};
  }

  diag::Status string(std::string& out) {
    ++pos_;  // opening quote
    while (pos_ < text_.size()) {
      const char c = text_[pos_++];
      if (c == '"') {
        return diag::Done{};
      }
      if (static_cast<unsigned char>(c) < 0x20) {
        return error_at(pos_ - 1, "control character in a string");
      }
      if (c != '\\') {
        out += c;
      } else if (auto ok = escape(out); !ok) {
        return ok;
      }
    }
    return error_at(pos_, "unterminated string");
  }

  // After an item or member: `,` (true) or the closing bracket (false).
  diag::Outcome<bool> separator(char close) {
    skip_space();
    if (pos_ < text_.size() && text_[pos_] == ',') {
      ++pos_;
      return true;
    }
    if (pos_ < text_.size() && text_[pos_] == close) {
      ++pos_;
      return false;
    }
    return error_at(pos_, std::string{"expected ',' or '"} + close + "'");
  }

  // True (and past it) when the container closes at once.
  bool empty_container(char close) noexcept {
    skip_space();
    if (pos_ < text_.size() && text_[pos_] == close) {
      ++pos_;
      return true;
    }
    return false;
  }

  diag::Status array(ConfigNode& node, std::size_t depth) {
    node.kind = NodeKind::list;
    ++pos_;
    if (empty_container(']')) {
      return diag::Done{};
    }
    for (bool more = true; more;) {
      ConfigNode item;
      if (auto ok = value(item, depth + 1); !ok) {
        return ok;
      }
      node.items.push_back(std::move(item));
      auto next = separator(']');
      if (!next) {
        return next.error();
      }
      more = next.value();
    }
    return diag::Done{};
  }

  diag::Status member(ConfigNode& node, std::size_t depth) {
    skip_space();
    if (pos_ >= text_.size() || text_[pos_] != '"') {
      return error_at(pos_, "expected a key string");
    }
    if (++keys_ > limits_.keys) {
      return limit_error(limits_, "key count", keys_, limits_.keys);
    }
    ConfigNode child;
    child.key_span.begin = pos_;
    if (auto ok = string(child.key); !ok) {
      return ok;
    }
    child.key_span.end = pos_;
    skip_space();
    if (pos_ >= text_.size() || text_[pos_] != ':') {
      return error_at(pos_, "expected ':' after a key");
    }
    child.after_key = ++pos_;
    if (auto ok = value(child, depth + 1); !ok) {
      return ok;
    }
    node.items.push_back(std::move(child));
    return diag::Done{};
  }

  diag::Status object(ConfigNode& node, std::size_t depth) {
    node.kind = NodeKind::mapping;
    ++pos_;
    if (empty_container('}')) {
      return diag::Done{};
    }
    for (bool more = true; more;) {
      if (auto ok = member(node, depth); !ok) {
        return ok;
      }
      auto next = separator('}');
      if (!next) {
        return next.error();
      }
      more = next.value();
    }
    return diag::Done{};
  }

  std::string_view text_;
  const ConfigLimits& limits_;
  std::size_t pos_ = 0;
  std::size_t keys_ = 0;
};

}  // namespace

diag::Outcome<ReadResult> read_json(std::string_view text, const ConfigLimits& limits) {
  return JsonReader{text, limits}.document();
}

}  // namespace hefesto::digital::config::detail
