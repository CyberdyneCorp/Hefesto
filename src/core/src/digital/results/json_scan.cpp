// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The source-keeping JSON scanner (digital/results/json_scan.hpp).
//
// Owner: RESULTS.

#include "digital/results/json_scan.hpp"

#include <cmath>
#include <utility>

#include <nlohmann/json.hpp>

namespace hefesto::digital::results::detail {

namespace {

bool is_digit(char c) noexcept {
  return c >= '0' && c <= '9';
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

void append_utf8(std::string& out, std::uint32_t cp) {
  if (cp < 0x80) {
    out.push_back(static_cast<char>(cp));
  } else if (cp < 0x800) {
    out.push_back(static_cast<char>(0xC0U | (cp >> 6U)));
    out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
  } else if (cp < 0x10000) {
    out.push_back(static_cast<char>(0xE0U | (cp >> 12U)));
    out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
    out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
  } else {
    out.push_back(static_cast<char>(0xF0U | (cp >> 18U)));
    out.push_back(static_cast<char>(0x80U | ((cp >> 12U) & 0x3FU)));
    out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
    out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
  }
}

class Scanner {
 public:
  Scanner(std::string_view text, std::size_t pos, std::size_t max_depth) noexcept
      : text_(text), pos_(pos), max_depth_(max_depth) {}

  bool object(std::size_t depth, const std::function<bool(RawMember&&)>* member) {
    if (depth > max_depth_) {
      return fail("nesting deeper than " + std::to_string(max_depth_));
    }
    if (!eat('{')) {
      return fail("expected an object");
    }
    ws();
    if (eat('}')) {
      return true;
    }
    for (;;) {
      if (!one_member(depth, member)) {
        return false;
      }
      ws();
      if (eat('}')) {
        return true;
      }
      if (!eat(',')) {
        return fail("expected ',' or '}'");
      }
      ws();
    }
  }

  [[nodiscard]] std::size_t pos() const noexcept { return pos_; }
  [[nodiscard]] const std::string& error() const noexcept { return error_; }
  [[nodiscard]] bool stopped() const noexcept { return stopped_; }

 private:
  bool one_member(std::size_t depth, const std::function<bool(RawMember&&)>* member) {
    RawMember m;
    if (!string(&m.key)) {
      return false;
    }
    ws();
    if (!eat(':')) {
      return fail("expected ':'");
    }
    ws();
    const std::size_t start = pos_;
    if (!value(depth, m.kind, &m.string)) {
      return false;
    }
    m.text = text_.substr(start, pos_ - start);
    if (m.kind != JsonKind::string) {
      m.string.clear();
    }
    if (member != nullptr && !(*member)(std::move(m))) {
      stopped_ = true;
      return fail("");
    }
    return true;
  }

  bool value(std::size_t depth, JsonKind& kind, std::string* decoded) {
    if (pos_ >= text_.size()) {
      return fail("unexpected end");
    }
    const char c = text_[pos_];
    if (c == '{') {
      kind = JsonKind::object;
      return object(depth + 1, nullptr);
    }
    if (c == '[') {
      kind = JsonKind::array;
      return array(depth + 1);
    }
    if (c == '"') {
      kind = JsonKind::string;
      return string(decoded);
    }
    return literal_or_number(kind);
  }

  bool literal_or_number(JsonKind& kind) {
    // Infinity, -Infinity and NaN are not JSON, but Python's json module writes them and LibreLane's
    // metrics hold them (timing__setup_r2r__ws is Infinity without register paths): read as numbers
    // without a value, the text kept (Q-DIGITAL-80).
    constexpr std::pair<std::string_view, JsonKind> kLiterals[] = {
        {"true", JsonKind::boolean},     {"false", JsonKind::boolean},     {"null", JsonKind::null},
        {"Infinity", JsonKind::number}, {"-Infinity", JsonKind::number}, {"NaN", JsonKind::number}};
    for (const auto& [word, k] : kLiterals) {
      if (text_.substr(pos_, word.size()) == word) {
        pos_ += word.size();
        kind = k;
        return true;
      }
    }
    kind = JsonKind::number;
    return number();
  }

  bool array(std::size_t depth) {
    if (depth > max_depth_) {
      return fail("nesting deeper than " + std::to_string(max_depth_));
    }
    ++pos_;  // '['
    ws();
    if (eat(']')) {
      return true;
    }
    for (;;) {
      JsonKind kind = JsonKind::null;
      std::string ignored;
      if (!value(depth, kind, &ignored)) {
        return false;
      }
      ws();
      if (eat(']')) {
        return true;
      }
      if (!eat(',')) {
        return fail("expected ',' or ']'");
      }
      ws();
    }
  }

  std::size_t digits() noexcept {
    const std::size_t start = pos_;
    while (pos_ < text_.size() && is_digit(text_[pos_])) {
      ++pos_;
    }
    return pos_ - start;
  }

  bool number() {
    eat('-');
    if (eat('0')) {
      // a leading zero stands alone
    } else if (digits() == 0) {
      return fail("expected a value");
    }
    if (eat('.') && digits() == 0) {
      return fail("expected fraction digits");
    }
    if (eat('e') || eat('E')) {
      if (!eat('+')) {
        eat('-');
      }
      if (digits() == 0) {
        return fail("expected exponent digits");
      }
    }
    return true;
  }

  bool unicode_escape(std::string* out) {
    std::uint32_t cp = 0;
    if (!hex4(cp)) {
      return false;
    }
    if (cp >= 0xD800 && cp <= 0xDBFF) {
      std::uint32_t low = 0;
      if (!eat('\\') || !eat('u') || !hex4(low) || low < 0xDC00 || low > 0xDFFF) {
        return fail("unpaired surrogate");
      }
      cp = 0x10000 + ((cp - 0xD800) << 10U) + (low - 0xDC00);
    } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
      return fail("unpaired surrogate");
    }
    if (out != nullptr) {
      append_utf8(*out, cp);
    }
    return true;
  }

  bool hex4(std::uint32_t& cp) {
    if (pos_ + 4 > text_.size()) {
      return fail("short \\u escape");
    }
    for (int i = 0; i < 4; ++i) {
      const int h = hex_value(text_[pos_++]);
      if (h < 0) {
        return fail("bad \\u escape");
      }
      cp = cp * 16 + static_cast<std::uint32_t>(h);
    }
    return true;
  }

  bool escape(std::string* out) {
    if (pos_ >= text_.size()) {
      return fail("unterminated string");
    }
    const char c = text_[pos_++];
    if (c == 'u') {
      return unicode_escape(out);
    }
    constexpr std::pair<char, char> kSimple[] = {{'"', '"'}, {'\\', '\\'}, {'/', '/'}, {'b', '\b'},
                                                 {'f', '\f'}, {'n', '\n'},  {'r', '\r'}, {'t', '\t'}};
    for (const auto& [from, to] : kSimple) {
      if (c == from) {
        if (out != nullptr) {
          out->push_back(to);
        }
        return true;
      }
    }
    return fail("bad escape");
  }

  bool string(std::string* out) {
    if (!eat('"')) {
      return fail("expected a string");
    }
    while (pos_ < text_.size()) {
      const char c = text_[pos_++];
      if (c == '"') {
        return true;
      }
      if (static_cast<unsigned char>(c) < 0x20) {
        return fail("control character in a string");
      }
      if (c == '\\') {
        if (!escape(out)) {
          return false;
        }
      } else if (out != nullptr) {
        out->push_back(c);
      }
    }
    return fail("unterminated string");
  }

  void ws() noexcept {
    while (pos_ < text_.size() &&
           (text_[pos_] == ' ' || text_[pos_] == '\t' || text_[pos_] == '\n' || text_[pos_] == '\r')) {
      ++pos_;
    }
  }

  bool eat(char c) noexcept {
    if (pos_ < text_.size() && text_[pos_] == c) {
      ++pos_;
      return true;
    }
    return false;
  }

  bool fail(std::string what) {
    if (error_.empty() && !stopped_) {
      error_ = std::move(what);
    }
    return false;
  }

 public:
  void skip_ws() noexcept { ws(); }

 private:
  std::string_view text_;
  std::size_t pos_;
  std::size_t max_depth_;
  std::string error_;
  bool stopped_ = false;
};

}  // namespace

bool scan_object(std::string_view text, std::size_t& pos, std::size_t max_depth,
                 const std::function<bool(RawMember&&)>& member, std::string& error) {
  Scanner scanner{text, pos, max_depth};
  scanner.skip_ws();
  const bool ok = scanner.object(1, &member);
  pos = scanner.pos();
  if (!ok && scanner.stopped()) {
    return true;
  }
  error = scanner.error();
  return ok;
}

std::string_view top_level_member(std::string_view text, std::string_view key, std::size_t max_depth) {
  std::string_view found;
  std::size_t pos = 0;
  std::string error;
  const bool ok = scan_object(
      text, pos, max_depth,
      [&](RawMember&& m) {
        if (m.key != key) {
          return true;
        }
        found = m.text;
        return false;
      },
      error);
  return ok ? found : std::string_view{};
}

bool number_value(std::string_view text, double& out) {
  const nlohmann::json json = nlohmann::json::parse(text, nullptr, /*allow_exceptions=*/false);
  if (!json.is_number()) {
    return false;
  }
  out = json.get<double>();
  return std::isfinite(out);
}

}  // namespace hefesto::digital::results::detail
