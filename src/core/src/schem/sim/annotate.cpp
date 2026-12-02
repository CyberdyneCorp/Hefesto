// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Operating-point annotation (hefesto/schem/sim/annotate.hpp).
//
// Added in M9 R7 (SCHEMSIM, task 16.2). Owner: SCHEMSIM.

#include "hefesto/schem/sim/annotate.hpp"

#include <array>
#include <charconv>
#include <cmath>
#include <utility>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/schem/net/expr.hpp"
#include "schem/sim/text.hpp"

namespace hefesto::schem {

namespace {

constexpr std::string_view kRawCode = "SCHEM-SIM-006";
constexpr std::string_view kSpiceGet = "spice_get_";
constexpr std::string_view kMissing = "-";

std::size_t point_count(const sim::Plot& plot) {
  return plot.vectors.empty() ? 0 : plot.vectors.front().real.size();
}

// The index of the scale value nearest to `x` (the first on a tie).
std::size_t nearest_point(const std::vector<double>& scale, double x) {
  std::size_t best = 0;
  for (std::size_t i = 1; i < scale.size(); ++i) {
    if (std::fabs(scale[i] - x) < std::fabs(scale[best] - x)) best = i;
  }
  return best;
}

// `text` between `open` and a final `)`: `voltage(out)` with `voltage(`
// gives `out`; nullopt when it is not of that form.
std::optional<std::string_view> argument(std::string_view text, std::string_view open) {
  if (!text.starts_with(open) || !text.ends_with(')') || text.size() < open.size() + 1) return std::nullopt;
  return text.substr(open.size(), text.size() - open.size() - 1);
}

std::string without_backslashes(std::string_view text) {
  std::string out;
  for (const char c : text) {
    if (c != '\\') out.push_back(c);
  }
  return out;
}

// The last component of a dotted device name (`x1.m1` gives `m1`).
std::string_view leaf(std::string_view name) {
  const std::size_t dot = name.rfind('.');
  return dot == std::string_view::npos ? name : name.substr(dot + 1);
}

class Annotator {
 public:
  Annotator(const OpValues* values, const SpiceGetScope& scope, int precision)
      : values_(values), scope_(scope), precision_(precision) {}

  // `rest`: the token after `spice_get_`.
  std::string resolve(std::string_view rest) const {
    if (values_ == nullptr) return {};
    if (rest == "voltage") return voltage(pin(0));
    if (auto net = argument(rest, "voltage(")) return scoped_voltage(sim_text::lower(*net));
    if (rest == "diff_voltage") return diff_voltage();
    if (rest == "current") return current(scope_.device, "");
    if (auto device = argument(rest, "current(")) return current(scoped(*device), "");
    if (rest.starts_with("current_")) return parameter(rest.substr(8));
    if (rest.starts_with("node")) return node(sim_text::trim(rest.substr(4)));
    return {};
  }

  std::string pin_voltage(std::size_t n) const { return values_ == nullptr ? std::string{} : voltage(pin(n)); }

 private:
  [[nodiscard]] std::string pin(std::size_t n) const {
    return n < scope_.pin_nets.size() ? scope_.pin_nets[n] : std::string{};
  }

  // A device name in the instance's scope when the results hold it there.
  [[nodiscard]] std::string scoped(std::string_view name) const {
    const std::string inside = scope_.inside + sim_text::lower(name);
    return find_current(inside, "") ? inside : sim_text::lower(name);
  }

  [[nodiscard]] std::string format(double value) const { return format_engineering(value, precision_); }

  [[nodiscard]] std::optional<double> node_voltage(const std::string& net) const {
    if (net.empty()) return std::nullopt;
    if (auto value = op_value(*values_, "v(" + net + ")")) return value;
    return op_value(*values_, net);
  }

  [[nodiscard]] static bool is_ground(std::string_view net) { return net == "0" || net == "gnd"; }

  [[nodiscard]] std::string voltage(const std::string& net) const {
    if (is_ground(net)) return "0.0";
    const auto value = node_voltage(net);
    return value ? format(*value) : std::string{kMissing};
  }

  [[nodiscard]] std::string scoped_voltage(const std::string& net) const {
    if (is_ground(net)) return "0.0";
    if (const auto value = node_voltage(scope_.inside + net)) return format(*value);
    return voltage(net);
  }

  [[nodiscard]] std::string diff_voltage() const {
    const auto value = [&](const std::string& net) { return is_ground(net) ? std::optional{0.0} : node_voltage(net); };
    const auto a = value(pin(0));
    const auto b = value(pin(1));
    return a && b ? format(*a - *b) : std::string{kMissing};
  }

  // The current vector of `device` (`param` empty: its current), by the
  // rule of the header comment.
  [[nodiscard]] std::optional<double> find_current(const std::string& device, std::string_view param) const {
    if (device.empty()) return std::nullopt;
    const std::string letter{leaf(device).substr(0, 1)};
    const std::string flat = letter + "." + device;
    std::vector<std::string> names;
    if (param.empty()) {
      names = {"i(" + device + ")", device + "#branch", "@" + device + "[id]", "@" + device + "[i]",
               "@" + flat + "[id]", "@" + flat + "[i]", flat + "#branch"};
    } else {
      names = {"@" + device + "[" + std::string{param} + "]", "@" + flat + "[" + std::string{param} + "]"};
    }
    for (const std::string& name : names) {
      if (auto value = op_value(*values_, name)) return value;
    }
    return std::nullopt;
  }

  [[nodiscard]] std::string current(const std::string& device, std::string_view param) const {
    const auto value = find_current(device, param);
    return value ? format(*value) : std::string{kMissing};
  }

  // `current_<param>` or `current_<param>(<device>)`.
  [[nodiscard]] std::string parameter(std::string_view rest) const {
    const std::size_t open = rest.find('(');
    const std::string param = sim_text::lower(rest.substr(0, open));
    if (open == std::string_view::npos) return current(scope_.device, param);
    const auto device = argument(rest.substr(open), "(");
    if (!device) return std::string{kMissing};
    const std::string inside = scope_.inside + sim_text::lower(*device);
    return current(find_current(inside, param) ? inside : sim_text::lower(*device), param);
  }

  // `node <expr> [<unit>]`: one vector, then the unit text.
  [[nodiscard]] std::string node(std::string_view text) const {
    const std::vector<std::string_view> words = sim_text::words(text);
    if (words.empty()) return std::string{kMissing};
    const std::string expr = sim_text::lower(without_backslashes(words[0]));
    std::optional<double> value;
    if (auto net = argument(expr, "v(")) {
      value = is_ground(*net) ? std::optional{0.0} : node_voltage(std::string{*net});
    } else if (auto vector = argument(expr, "i(")) {
      value = op_value(*values_, *vector);
      if (!value) value = op_value(*values_, expr);
    } else {
      value = op_value(*values_, expr);
    }
    if (!value) return std::string{kMissing};
    return words.size() > 1 ? format(*value) + std::string{words[1]} : format(*value);
  }

  const OpValues* values_;
  const SpiceGetScope& scope_;
  int precision_;
};

std::optional<std::size_t> parse_digits(std::string_view text) {
  std::size_t value = 0;
  const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (text.empty() || ec != std::errc{} || end != text.data() + text.size()) return std::nullopt;
  return value;
}

}  // namespace

diag::Outcome<OpValues> op_values(RawResults results, std::optional<double> cursor_b) {
  const std::size_t points = point_count(results.plot);
  if (points == 0) return diag::make(kRawCode, "annotation: the loaded results have no points");
  if (raw_sim_type(results.plot) == "op") return OpValues{std::move(results), 0};
  if (!cursor_b) {
    return diag::make(kRawCode, "annotation: the loaded " + raw_sim_type(results.plot) +
                                    " results need cursor B to annotate a point");
  }
  const std::size_t point = nearest_point(results.plot.vectors.front().real, *cursor_b);
  return OpValues{std::move(results), point};
}

std::optional<double> op_value(const OpValues& values, std::string_view name) {
  const auto index = raw_vector_index(values.results.plot, name);
  if (!index) return std::nullopt;
  const std::vector<double>& real = values.results.plot.vectors[*index].real;
  if (values.point >= real.size()) return std::nullopt;
  return real[values.point];
}

std::optional<std::string> spice_get_text(const OpValues* values, std::string_view name, const SpiceGetScope& scope,
                                          int precision) {
  const Annotator annotator(values, scope, precision);
  if (name.starts_with('#')) {
    // `#<n>:spice_get_voltage`: the net on pin n (in pin order).
    const std::size_t colon = name.find(':');
    if (colon == std::string_view::npos || name.substr(colon + 1) != "spice_get_voltage") return std::nullopt;
    const auto n = parse_digits(name.substr(1, colon - 1));
    if (!n) return std::nullopt;
    return annotator.pin_voltage(*n);
  }
  if (!name.starts_with(kSpiceGet)) return std::nullopt;
  return annotator.resolve(name.substr(kSpiceGet.size()));
}

}  // namespace hefesto::schem
