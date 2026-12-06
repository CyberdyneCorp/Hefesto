// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Measurement expressions (capability simulation-measurements-and-statistics
// "Measurement expressions"): the grammar of the spec, `^` right-associative
// above unary signs (`-2^2` = -4), names resolved case-insensitively,
// binary64 evaluation with "no value" reasons.
//
// Owner: SIMMEAS (M9 R10, task 15.4).

#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"

namespace hefesto::sim {

/// A parsed expression (an immutable tree).
class Expression {
 public:
  struct Node;

  /// Parses `text` (SIM-MEAS-004 on a syntax error, SIM-MEAS-010 above
  /// kMaxExpressionBytes or kMaxExpressionDepth).
  [[nodiscard]] static diag::Outcome<Expression> parse(std::string_view text);

  /// The names the expression reads, lower-cased, in first-use order.
  [[nodiscard]] std::vector<std::string> names() const;

  /// A name's value: the number, or "no value" with the reason (nullopt
  /// value and the reason in `reason`).
  using Resolver = std::function<std::optional<double>(const std::string& lower_name, std::string& reason)>;

  /// The value, or nullopt with the reason ("division by zero", ...).
  [[nodiscard]] std::optional<double> evaluate(const Resolver& resolve, std::string& reason) const;

 private:
  std::shared_ptr<const Node> root_;
};

/// True for the function names of the grammar (abs, sqrt, exp, ln, log10,
/// db, min, max, pow), case-insensitively.
[[nodiscard]] bool is_expression_function(std::string_view name) noexcept;

}  // namespace hefesto::sim
