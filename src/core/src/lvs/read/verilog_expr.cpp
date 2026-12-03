// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Structural Verilog reader: constant integer expressions (ranges,
// parameters, generate bounds), connection expressions and literals
// (verilog_reader.hpp). Integer arithmetic wraps at 64 bits; division by
// zero makes the expression non-constant.
//
// Owner: LVSREAD.

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "lvs/read/verilog_reader.hpp"

namespace hefesto::lvs::verilog {

namespace {

using u64 = std::uint64_t;
using i64 = std::int64_t;

struct BinaryOp {
  std::string_view symbol;
  int precedence;
};

constexpr auto kBinaryOps = std::to_array<BinaryOp>({{"||", 1},
                                                    {"&&", 2},
                                                    {"|", 3},
                                                    {"^", 4},
                                                    {"&", 5},
                                                    {"==", 6},
                                                    {"!=", 6},
                                                    {"===", 6},
                                                    {"!==", 6},
                                                    {"<", 7},
                                                    {"<=", 7},
                                                    {">", 7},
                                                    {">=", 7},
                                                    {"<<", 8},
                                                    {">>", 8},
                                                    {"<<<", 8},
                                                    {">>>", 8},
                                                    {"+", 9},
                                                    {"-", 9},
                                                    {"*", 10},
                                                    {"/", 10},
                                                    {"%", 10},
                                                    {"**", 11}});

const BinaryOp* binary_op(const Token& token) noexcept {
  if (token.kind != Token::Kind::symbol) {
    return nullptr;
  }
  const auto* it = std::find_if(kBinaryOps.begin(), kBinaryOps.end(),
                                [&](const BinaryOp& op) { return op.symbol == token.text; });
  return it == kBinaryOps.end() ? nullptr : it;
}

i64 wrap(u64 value) noexcept {
  return static_cast<i64>(value);
}

i64 power(i64 base, i64 exponent) noexcept {
  if (exponent < 0) {
    return base == 1 ? 1 : (base == -1 ? ((exponent % 2) != 0 ? -1 : 1) : 0);
  }
  u64 result = 1;
  u64 b = static_cast<u64>(base);
  for (u64 e = static_cast<u64>(exponent); e != 0; e >>= 1U) {
    result = (e & 1U) != 0 ? result * b : result;
    b *= b;
  }
  return wrap(result);
}

i64 shift(i64 a, i64 b, std::string_view op) noexcept {
  if (b < 0 || b >= 64) {
    return (op == ">>>" && a < 0) ? -1 : 0;
  }
  const auto n = static_cast<unsigned>(b);
  if (op == "<<" || op == "<<<") {
    return wrap(static_cast<u64>(a) << n);
  }
  if (op == ">>>") {
    return a < 0 ? wrap(~(~static_cast<u64>(a) >> n)) : wrap(static_cast<u64>(a) >> n);
  }
  return wrap(static_cast<u64>(a) >> n);
}

std::optional<i64> divide(i64 a, i64 b, bool remainder) noexcept {
  if (b == 0) {
    return std::nullopt;
  }
  if (a == std::numeric_limits<i64>::min() && b == -1) {
    return remainder ? 0 : a;
  }
  return remainder ? a % b : a / b;
}

using Apply = std::optional<i64> (*)(i64, i64);

std::optional<i64> truth(bool value) noexcept {
  return value ? 1 : 0;
}

u64 bits(i64 value) noexcept {
  return static_cast<u64>(value);
}

/// The binary operators: each wraps at 64 bits; division by zero is no
/// constant.
constexpr auto kApply = std::to_array<std::pair<std::string_view, Apply>>({
    {"||", [](i64 a, i64 b) { return truth(a != 0 || b != 0); }},
    {"&&", [](i64 a, i64 b) { return truth(a != 0 && b != 0); }},
    {"|", [](i64 a, i64 b) -> std::optional<i64> { return wrap(bits(a) | bits(b)); }},
    {"^", [](i64 a, i64 b) -> std::optional<i64> { return wrap(bits(a) ^ bits(b)); }},
    {"&", [](i64 a, i64 b) -> std::optional<i64> { return wrap(bits(a) & bits(b)); }},
    {"==", [](i64 a, i64 b) { return truth(a == b); }},
    {"===", [](i64 a, i64 b) { return truth(a == b); }},
    {"!=", [](i64 a, i64 b) { return truth(a != b); }},
    {"!==", [](i64 a, i64 b) { return truth(a != b); }},
    {"<", [](i64 a, i64 b) { return truth(a < b); }},
    {"<=", [](i64 a, i64 b) { return truth(a <= b); }},
    {">", [](i64 a, i64 b) { return truth(a > b); }},
    {">=", [](i64 a, i64 b) { return truth(a >= b); }},
    {"<<", [](i64 a, i64 b) -> std::optional<i64> { return shift(a, b, "<<"); }},
    {"<<<", [](i64 a, i64 b) -> std::optional<i64> { return shift(a, b, "<<<"); }},
    {">>", [](i64 a, i64 b) -> std::optional<i64> { return shift(a, b, ">>"); }},
    {">>>", [](i64 a, i64 b) -> std::optional<i64> { return shift(a, b, ">>>"); }},
    {"+", [](i64 a, i64 b) -> std::optional<i64> { return wrap(bits(a) + bits(b)); }},
    {"-", [](i64 a, i64 b) -> std::optional<i64> { return wrap(bits(a) - bits(b)); }},
    {"*", [](i64 a, i64 b) -> std::optional<i64> { return wrap(bits(a) * bits(b)); }},
    {"/", [](i64 a, i64 b) { return divide(a, b, false); }},
    {"%", [](i64 a, i64 b) { return divide(a, b, true); }},
    {"**", [](i64 a, i64 b) -> std::optional<i64> { return power(a, b); }},
});

std::optional<i64> apply(std::string_view op, i64 a, i64 b) noexcept {
  const auto* it = std::find_if(kApply.begin(), kApply.end(), [&](const auto& entry) { return entry.first == op; });
  return it == kApply.end() ? std::nullopt : it->second(a, b);
}

i64 clog2(i64 value) noexcept {
  i64 bits = 0;
  for (u64 v = value <= 1 ? 0 : static_cast<u64>(value) - 1; v != 0; v >>= 1U) {
    ++bits;
  }
  return bits;
}

/// A literal: its bits ('0', '1', 'x', 'z'), most significant first.
struct Literal {
  std::string bits;
  bool sized = false;
};

int base_of(char c) noexcept {
  switch (c) {
    case 'b':
    case 'B': return 2;
    case 'o':
    case 'O': return 8;
    case 'h':
    case 'H': return 16;
    default: return 10;
  }
}

int digit_value(char c) noexcept {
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

std::string decimal_bits(std::string_view digits) {
  u64 value = 0;
  for (const char c : digits) {
    value = value * 10 + static_cast<u64>(std::max(digit_value(c), 0));
  }
  std::string bits;
  for (int k = 63; k >= 0; --k) {
    bits += ((value >> static_cast<unsigned>(k)) & 1U) != 0 ? '1' : '0';
  }
  return bits;
}

std::string based_bits(std::string_view digits, int base) {
  const int per_digit = base == 2 ? 1 : (base == 8 ? 3 : 4);
  std::string bits;
  for (const char c : digits) {
    const int v = digit_value(c);
    for (int k = per_digit - 1; k >= 0; --k) {
      if (v < 0) {
        bits += (c == 'z' || c == 'Z' || c == '?') ? 'z' : 'x';
      } else {
        bits += ((v >> k) & 1) != 0 ? '1' : '0';
      }
    }
  }
  return bits;
}

/// `text` as a literal of at most `max_width` bits; nullopt for a real
/// number or a size above `max_width` (the caller reports the limit).
std::optional<Literal> parse_literal(std::string text, std::uint64_t& width) {
  std::erase(text, '_');
  const auto quote = text.find('\'');
  if (quote == std::string::npos) {
    if (text.find_first_not_of("0123456789") != std::string::npos) {
      return std::nullopt;  // a real number
    }
    width = 32;
    return Literal{decimal_bits(text)};
  }
  const std::string size = text.substr(0, quote);
  std::size_t at = quote + 1;
  at += (at < text.size() && (text[at] == 's' || text[at] == 'S')) ? 1U : 0U;
  const int base = at < text.size() ? base_of(text[at]) : 10;
  at += (at < text.size() && base != 10) || (at < text.size() && (text[at] == 'd' || text[at] == 'D')) ? 1U : 0U;
  const std::string digits = text.substr(std::min(at, text.size()));
  const bool unknown = digits.find_first_of("xXzZ?") != std::string::npos;
  Literal literal{base == 10 && !unknown ? decimal_bits(digits) : based_bits(digits, base == 10 ? 2 : base)};
  width = 32;
  literal.sized = !size.empty();
  if (literal.sized) {
    width = 0;
    for (const char c : size) {
      width = std::min<std::uint64_t>(width * 10 + static_cast<std::uint64_t>(std::max(digit_value(c), 0)),
                                      std::uint64_t{1} << 40U);
    }
  }
  return literal;
}

/// The literal's bits fitted to `width` (zero- or x/z-extended at the top).
std::string fit(const std::string& bits, std::uint64_t width) {
  if (bits.size() >= width) {
    return bits.substr(bits.size() - width);
  }
  const char pad = (!bits.empty() && (bits.front() == 'x' || bits.front() == 'z')) ? bits.front() : '0';
  return std::string(width - bits.size(), pad) + bits;
}

std::optional<i64> literal_value(const std::string& text) {
  std::uint64_t width = 0;
  const auto literal = parse_literal(text, width);
  if (!literal) {
    return std::nullopt;
  }
  const std::string bits = fit(literal->bits, literal->sized ? std::min<std::uint64_t>(width, 64) : 64);
  u64 value = 0;
  for (const char c : bits) {
    if (c != '0' && c != '1') {
      return std::nullopt;
    }
    value = (value << 1U) | (c == '1' ? 1U : 0U);
  }
  return wrap(value);
}

std::optional<i64> binary(VerilogReader& r, const ModuleState& m, int min_precedence, std::size_t depth);

std::optional<i64> unary(VerilogReader& r, const ModuleState& m, std::size_t depth) {
  if (r.too_deep(depth, r.peek())) {
    return std::nullopt;
  }
  const Token token = r.peek();
  const bool operator_start = token.is("+") || token.is("-") || token.is("!") || token.is("~") || token.is("(");
  if (!operator_start && token.kind != Token::Kind::number && token.kind != Token::Kind::identifier) {
    return std::nullopt;
  }
  (void)r.take();
  if (token.is("+") || token.is("-") || token.is("!") || token.is("~")) {
    const auto value = unary(r, m, depth + 1);
    if (!value) {
      return std::nullopt;
    }
    const u64 v = static_cast<u64>(*value);
    return token.is("+") ? *value : (token.is("-") ? wrap(0 - v) : (token.is("!") ? (v == 0 ? 1 : 0) : wrap(~v)));
  }
  if (token.is("(")) {
    const auto value = r.constant(m, depth + 1);
    return value && r.accept(")") ? value : std::nullopt;
  }
  if (token.kind == Token::Kind::number) {
    return literal_value(token.text);
  }
  if (token.is_word("$clog2")) {
    if (!r.accept("(")) {
      return std::nullopt;
    }
    const auto value = r.constant(m, depth + 1);
    return value && r.accept(")") ? std::optional{clog2(*value)} : std::nullopt;
  }
  if (token.kind == Token::Kind::identifier) {
    const auto it = m.values.find(token.text);
    return it == m.values.end() ? std::nullopt : std::optional{it->second};
  }
  return std::nullopt;
}

std::optional<i64> binary(VerilogReader& r, const ModuleState& m, int min_precedence, std::size_t depth) {
  auto lhs = unary(r, m, depth + 1);
  for (const BinaryOp* op = binary_op(r.peek()); lhs && op != nullptr && op->precedence >= min_precedence;
       op = binary_op(r.peek())) {
    (void)r.take();
    const int next = op->symbol == "**" ? op->precedence : op->precedence + 1;  // ** is right-associative
    const auto rhs = binary(r, m, next, depth + 1);
    lhs = rhs ? apply(op->symbol, *lhs, *rhs) : std::nullopt;
  }
  return lhs;
}

std::string literal_net(char bit) {
  return std::string{"1'b"} + bit;
}

}  // namespace

std::optional<std::int64_t> VerilogReader::constant(const ModuleState& module, std::size_t depth) {
  if (too_deep(depth, peek())) {
    return std::nullopt;
  }
  const auto condition = binary(*this, module, 1, depth);
  if (!condition || !peek().is("?")) {
    return condition;
  }
  (void)take();
  const auto first = constant(module, depth + 1);
  if (!first || !accept(":")) {
    return std::nullopt;
  }
  const auto second = constant(module, depth + 1);
  if (!second) {
    return std::nullopt;
  }
  return *condition != 0 ? first : second;
}

std::optional<Declaration> VerilogReader::range(const ModuleState& module, const Token& where) {
  if (!accept("[")) {
    return std::nullopt;
  }
  const auto msb = constant(module, 0);
  if (!msb || !accept(":")) {
    return std::nullopt;
  }
  const auto lsb = constant(module, 0);
  if (!lsb || !accept("]")) {
    return std::nullopt;
  }
  const u64 span = *msb >= *lsb ? static_cast<u64>(*msb) - static_cast<u64>(*lsb)
                                : static_cast<u64>(*lsb) - static_cast<u64>(*msb);
  if (span >= options_.limits.bus_width) {
    (void)too_wide(std::numeric_limits<std::uint64_t>::max(), where);
    return std::nullopt;
  }
  return Declaration{*msb, *lsb, true};  // the declaration charges its bits
}

namespace {

/// The indices of a select, most significant first.
std::vector<i64> indices(i64 first, i64 last) {
  std::vector<i64> out;
  const i64 step = first >= last ? -1 : 1;
  for (i64 i = first;; i += step) {
    out.push_back(i);
    if (i == last) {
      return out;
    }
  }
}

}  // namespace

std::optional<Bits> VerilogReader::connection(ModuleState& module, std::size_t depth) {
  if (too_deep(depth, peek())) {
    return std::nullopt;
  }
  const Token token = peek();
  const bool starts = token.is("{") || token.kind == Token::Kind::number ||
                      (token.kind == Token::Kind::identifier && !is_keyword(token.text));
  if (!starts) {
    return std::nullopt;
  }
  (void)take();
  if (token.is("{")) {
    return concatenation(module, depth + 1, token);
  }
  if (token.kind == Token::Kind::number) {
    std::uint64_t width = 0;
    const auto literal = parse_literal(token.text, width);
    if (!literal || too_wide(width, token)) {
      return std::nullopt;
    }
    Bits bits;
    for (const char bit : fit(literal->bits, width)) {
      bits.push_back(cell(module.cell).net_named(literal_net(bit)));
    }
    return bits;
  }
  const std::string scoped = resolve(module, token.text);
  if (!peek().is("[")) {
    return bits_of(module, scoped);
  }
  return select(module, scoped, token);
}

std::optional<Bits> VerilogReader::select(ModuleState& module, const std::string& scoped, const Token& where) {
  (void)take();  // [
  const auto first = constant(module, 0);
  if (!first) {
    return std::nullopt;
  }
  i64 msb = *first;
  i64 lsb = *first;
  if (accept(":")) {
    const auto second = constant(module, 0);
    if (!second) {
      return std::nullopt;
    }
    lsb = *second;
  } else if (peek().is("+:") || peek().is("-:")) {
    const bool up = take().is("+:");
    const auto width = constant(module, 0);
    if (!width || *width <= 0) {
      return std::nullopt;
    }
    const u64 extent = static_cast<u64>(*width) - 1;
    msb = up ? wrap(static_cast<u64>(*first) + extent) : *first;
    lsb = up ? *first : wrap(static_cast<u64>(*first) - extent);
  }
  if (!accept("]")) {
    return std::nullopt;
  }
  const u64 span = msb >= lsb ? static_cast<u64>(msb) - static_cast<u64>(lsb)
                              : static_cast<u64>(lsb) - static_cast<u64>(msb);
  if (too_wide(span >= options_.limits.bus_width ? std::numeric_limits<u64>::max() : span + 1, where)) {
    return std::nullopt;
  }
  Bits bits;
  for (const i64 index : indices(msb, lsb)) {
    bits.push_back(bit_net(module, scoped, index));
  }
  return bits;
}

std::optional<Bits> VerilogReader::concatenation(ModuleState& module, std::size_t depth, const Token& where) {
  const std::size_t start = pos_;
  const auto count = constant(module, depth);
  if (count && peek().is("{")) {
    (void)take();
    auto inner = concatenation(module, depth + 1, where);
    if (!inner || !accept("}") || *count < 0) {
      return std::nullopt;
    }
    const bool huge = inner->size() != 0 && static_cast<u64>(*count) > options_.limits.bus_width;
    if (too_wide(huge ? std::numeric_limits<u64>::max() : static_cast<u64>(*count) * inner->size(), where)) {
      return std::nullopt;
    }
    Bits bits;
    for (i64 k = 0; k < *count; ++k) {
      bits.insert(bits.end(), inner->begin(), inner->end());
    }
    return bits;
  }
  pos_ = start;
  Bits bits;
  do {
    auto part = connection(module, depth + 1);
    if (!part) {
      return std::nullopt;
    }
    bits.insert(bits.end(), part->begin(), part->end());
  } while (accept(","));
  if (!accept("}")) {
    return std::nullopt;
  }
  return bits;
}

std::string VerilogReader::expression_text() {
  std::string text;
  std::size_t depth = 0;
  for (const Token* tp = &peek(); tp->kind != Token::Kind::end; tp = &peek()) {
    const Token& t = *tp;
    if (depth == 0 && (t.is(",") || t.is(")") || t.is(";"))) {
      break;
    }
    depth += (t.is("(") || t.is("[") || t.is("{")) ? 1U : 0U;
    depth -= (depth > 0 && (t.is(")") || t.is("]") || t.is("}"))) ? 1U : 0U;
    text += t.kind == Token::Kind::string ? "\"" + t.text + "\"" : t.text;
    (void)take();
  }
  return text;
}

}  // namespace hefesto::lvs::verilog
