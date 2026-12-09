// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// "Measurement expressions": a recursive-descent parser over the spec's
// grammar and a tree evaluator. Owner: SIMMEAS (M9 R10). See expr.hpp.

#include "hefesto/sim/meas/expr.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <utility>

#include "hefesto/sim/deck/spice_text.hpp"
#include "hefesto/sim/meas/meas.hpp"

namespace hefesto::sim {

struct Expression::Node {
  enum class Kind : std::uint8_t { number, name, negate, binary, call };
  Kind kind = Kind::number;
  double number = 0.0;
  std::string text;  // name (lower-cased), function name, or the operator
  std::vector<std::shared_ptr<const Node>> args;
};

namespace {

using Node = Expression::Node;
using NodePtr = std::shared_ptr<const Node>;

constexpr std::array<std::string_view, 9> kFunctions{"abs", "sqrt", "exp", "ln", "log10", "db", "min", "max", "pow"};

bool is_name_start(char c) {
  return std::isalpha(static_cast<unsigned char>(c)) != 0 || c == '_';
}

bool is_name_char(char c) {
  return is_name_start(c) || std::isdigit(static_cast<unsigned char>(c)) != 0;
}

bool is_digit(char c) {
  return std::isdigit(static_cast<unsigned char>(c)) != 0;
}

NodePtr make_node(Node node) {
  return std::make_shared<const Node>(std::move(node));
}

class Parser {
 public:
  explicit Parser(std::string_view text) : text_(text) {}

  diag::Outcome<NodePtr> parse() {
    NodePtr root = expr();
    skip_space();
    if (error_.empty() && pos_ < text_.size()) {
      fail("unexpected '" + std::string{text_[pos_]} + "'");
    }
    if (!error_.empty()) {
      return diag::make(depth_error_ ? "SIM-MEAS-010" : "SIM-MEAS-004", error_);
    }
    return root;
  }

 private:
  void fail(std::string text) {
    if (error_.empty()) {
      error_ = "expression syntax: " + std::move(text) + " at offset " + std::to_string(pos_);
    }
  }

  void skip_space() {
    while (pos_ < text_.size() && std::isspace(static_cast<unsigned char>(text_[pos_])) != 0) {
      ++pos_;
    }
  }

  bool accept(char c) {
    skip_space();
    if (pos_ < text_.size() && text_[pos_] == c) {
      ++pos_;
      return true;
    }
    return false;
  }

  // Depth guard of every recursive production (kMaxExpressionDepth).
  bool enter() {
    if (++depth_ > kMaxExpressionDepth) {
      if (error_.empty()) {
        error_ = "expression nested deeper than " + std::to_string(kMaxExpressionDepth) + " levels";
        depth_error_ = true;
      }
      return false;
    }
    return true;
  }

  NodePtr binary(char op, NodePtr a, NodePtr b) {
    Node n;
    n.kind = Node::Kind::binary;
    n.text = std::string{op};
    n.args = {std::move(a), std::move(b)};
    return make_node(std::move(n));
  }

  NodePtr expr() {
    NodePtr left = term();
    while (error_.empty()) {
      if (accept('+')) {
        left = binary('+', left, term());
      } else if (accept('-')) {
        left = binary('-', left, term());
      } else {
        break;
      }
    }
    return left;
  }

  NodePtr term() {
    NodePtr left = unary();
    while (error_.empty()) {
      if (accept('*')) {
        left = binary('*', left, unary());
      } else if (accept('/')) {
        left = binary('/', left, unary());
      } else {
        break;
      }
    }
    return left;
  }

  NodePtr unary() {
    if (!enter()) {
      return nullptr;
    }
    NodePtr result;
    if (accept('+')) {
      result = unary();
    } else if (accept('-')) {
      Node n;
      n.kind = Node::Kind::negate;
      n.args = {unary()};
      result = make_node(std::move(n));
    } else {
      result = power();
    }
    --depth_;
    return result;
  }

  NodePtr power() {
    NodePtr base = primary();
    if (error_.empty() && accept('^')) {
      return binary('^', base, unary());
    }
    return base;
  }

  NodePtr number() {
    const std::size_t start = pos_;
    while (pos_ < text_.size() && (is_digit(text_[pos_]) || text_[pos_] == '.')) {
      ++pos_;
    }
    const bool exponent = pos_ < text_.size() && (text_[pos_] == 'e' || text_[pos_] == 'E') &&
                          pos_ + 1 < text_.size() &&
                          (is_digit(text_[pos_ + 1]) ||
                           ((text_[pos_ + 1] == '+' || text_[pos_ + 1] == '-') && pos_ + 2 < text_.size() &&
                            is_digit(text_[pos_ + 2])));
    if (exponent) {
      pos_ += 2;
      while (pos_ < text_.size() && is_digit(text_[pos_])) {
        ++pos_;
      }
    }
    while (pos_ < text_.size() && std::isalpha(static_cast<unsigned char>(text_[pos_])) != 0) {
      ++pos_;  // scale suffix and unit letters
    }
    const auto value = parse_spice_number(text_.substr(start, pos_ - start));
    if (!value) {
      fail("bad number '" + std::string{text_.substr(start, pos_ - start)} + "'");
      return nullptr;
    }
    Node n;
    n.number = *value;
    return make_node(std::move(n));
  }

  NodePtr call(std::string name) {
    Node n;
    n.kind = Node::Kind::call;
    n.text = std::move(name);
    do {
      n.args.push_back(expr());
    } while (error_.empty() && accept(','));
    if (error_.empty() && !accept(')')) {
      fail("missing ')'");
    }
    const std::size_t want = n.text == "pow" ? 2 : (n.text == "min" || n.text == "max") ? 0 : 1;
    if (error_.empty() && ((want != 0 && n.args.size() != want) || n.args.size() > 1000)) {
      fail(n.text + " takes " + std::to_string(want) + " argument" + (want == 1 ? "" : "s"));
    }
    return make_node(std::move(n));
  }

  NodePtr name_or_call() {
    const std::size_t start = pos_;
    while (pos_ < text_.size() && is_name_char(text_[pos_])) {
      ++pos_;
    }
    std::string name = ascii_lower(text_.substr(start, pos_ - start));
    if (accept('(')) {
      if (!is_expression_function(name)) {
        fail("unknown function '" + name + "'");
        return nullptr;
      }
      return call(std::move(name));
    }
    Node n;
    n.kind = Node::Kind::name;
    n.text = std::move(name);
    return make_node(std::move(n));
  }

  NodePtr primary() {
    if (!enter()) {
      return nullptr;
    }
    skip_space();
    NodePtr result;
    if (pos_ >= text_.size()) {
      fail("unexpected end");
    } else if (accept('(')) {
      result = expr();
      if (error_.empty() && !accept(')')) {
        fail("missing ')'");
      }
    } else if (is_digit(text_[pos_]) || text_[pos_] == '.') {
      result = number();
    } else if (is_name_start(text_[pos_])) {
      result = name_or_call();
    } else {
      fail("unexpected '" + std::string{text_[pos_]} + "'");
    }
    --depth_;
    return result;
  }

  std::string_view text_;
  std::size_t pos_ = 0;
  std::size_t depth_ = 0;
  bool depth_error_ = false;
  std::string error_;
};

void collect_names(const Node& n, std::vector<std::string>& out) {
  if (n.kind == Node::Kind::name && std::find(out.begin(), out.end(), n.text) == out.end()) {
    out.push_back(n.text);
  }
  for (const NodePtr& a : n.args) {
    collect_names(*a, out);
  }
}

std::optional<double> fail_with(std::string& reason, std::string text) {
  reason = std::move(text);
  return std::nullopt;
}

std::optional<double> apply_binary(char op, double a, double b, std::string& reason) {
  switch (op) {
    case '+': return a + b;
    case '-': return a - b;
    case '*': return a * b;
    case '/': return b == 0.0 ? fail_with(reason, "division by zero") : std::optional<double>{a / b};
    default: return std::pow(a, b);
  }
}

std::optional<double> apply_unary_function(const std::string& f, double x, std::string& reason) {
  if (f == "sqrt") {
    return x < 0.0 ? fail_with(reason, "sqrt of a negative number") : std::optional<double>{std::sqrt(x)};
  }
  if (f == "ln" || f == "log10") {
    if (x <= 0.0) {
      return fail_with(reason, f + " of a number <= 0");
    }
    return f == "ln" ? std::log(x) : std::log10(x);
  }
  if (f == "db") {
    return x == 0.0 ? fail_with(reason, "db of 0") : std::optional<double>{20.0 * std::log10(std::fabs(x))};
  }
  if (f == "exp") {
    return std::exp(x);
  }
  return std::fabs(x);  // abs
}

std::optional<double> apply_function(const std::string& f, const std::vector<double>& v, std::string& reason) {
  if (f == "min") {
    return *std::min_element(v.begin(), v.end());
  }
  if (f == "max") {
    return *std::max_element(v.begin(), v.end());
  }
  if (f == "pow") {
    return std::pow(v[0], v[1]);
  }
  return apply_unary_function(f, v[0], reason);
}

std::optional<double> eval(const Node& n, const Expression::Resolver& resolve, std::string& reason);

std::optional<std::vector<double>> eval_args(const Node& n, const Expression::Resolver& resolve,
                                             std::string& reason) {
  std::vector<double> values;
  values.reserve(n.args.size());
  for (const NodePtr& a : n.args) {
    const auto v = eval(*a, resolve, reason);
    if (!v) {
      return std::nullopt;
    }
    values.push_back(*v);
  }
  return values;
}

std::optional<double> eval(const Node& n, const Expression::Resolver& resolve, std::string& reason) {
  switch (n.kind) {
    case Node::Kind::number: return n.number;
    case Node::Kind::name: return resolve(n.text, reason);
    case Node::Kind::negate: {
      const auto v = eval(*n.args[0], resolve, reason);
      return v ? std::optional<double>{-*v} : std::nullopt;
    }
    default: break;
  }
  const auto values = eval_args(n, resolve, reason);
  if (!values) {
    return std::nullopt;
  }
  return n.kind == Node::Kind::binary ? apply_binary(n.text[0], (*values)[0], (*values)[1], reason)
                                      : apply_function(n.text, *values, reason);
}

}  // namespace

bool is_expression_function(std::string_view name) noexcept {
  const std::string lower = ascii_lower(name);
  return std::find(kFunctions.begin(), kFunctions.end(), lower) != kFunctions.end();
}

diag::Outcome<Expression> Expression::parse(std::string_view text) {
  if (text.size() > kMaxExpressionBytes) {
    return diag::make("SIM-MEAS-010", "expression longer than " + std::to_string(kMaxExpressionBytes) + " bytes");
  }
  auto root = Parser{text}.parse();
  if (!root.ok()) {
    return root.error();
  }
  Expression e;
  e.root_ = std::move(root.value());
  return e;
}

std::vector<std::string> Expression::names() const {
  std::vector<std::string> out;
  if (root_) {
    collect_names(*root_, out);
  }
  return out;
}

std::optional<double> Expression::evaluate(const Resolver& resolve, std::string& reason) const {
  if (!root_) {
    return fail_with(reason, "empty expression");
  }
  const auto v = eval(*root_, resolve, reason);
  if (v && !std::isfinite(*v)) {
    return fail_with(reason, "non-finite result");
  }
  return v;
}

}  // namespace hefesto::sim
