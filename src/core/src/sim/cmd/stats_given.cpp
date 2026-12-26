// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `sim stats given` (M9 R14, decision row R14-SIM-2): the statistics of
// simulation-measurements-and-statistics ("Specifications", "Descriptive
// statistics", "Yield", "Process capability", "Histograms", "Correlation")
// and the early stop of simulation-monte-carlo ("Failed samples and early
// stopping") on values given in the call, so a script reaches the library
// functions without a run set:
//
//   sim stats given values <list> [<limit...> [-scale <x>]]
//   sim stats given spec <value> <limit...> [-scale <x>]
//   sim stats given yield <passes> <counted>
//   sim stats given corr <list x> <list y> [-spearman]
//   sim stats given stop <samples> <h> <failed indices> [-exclude]
//
// A list item or value `-` is "no value". Results are key-value pairs, an
// undefined value being the empty string, as `sim stats <run set>` gives.
//
// Owner: SIMMEAS.

#include <cmath>
#include <initializer_list>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/sim/cmd/commands.hpp"
#include "hefesto/sim/meas/stats.hpp"
#include "hefesto/sim/runset/montecarlo.hpp"
#include "sim/cmd/sim_command.hpp"

namespace hefesto::sim::cmdimpl {

namespace {

using Values = std::vector<std::optional<double>>;

cmd::Value real_or_empty(const std::optional<double>& v) {
  return v ? cmd::Value{*v} : cmd::Value{std::string{}};
}

diag::Diagnostic bad(const std::string& text) {
  return diag::make("SIM-MEAS-006", "sim stats given: " + text);
}

/// One given value: `-` is no value, anything else a number.
diag::Outcome<std::optional<double>> given_value(const std::string& word) {
  if (word == "-") {
    return std::optional<double>{};
  }
  auto v = parse_sim_number(word);
  if (!v.ok()) {
    return v.error();
  }
  return std::optional<double>{v.value()};
}

diag::Outcome<Values> given_values(const std::string& word) {
  auto words = split_list(word);
  if (!words.ok()) {
    return words.error();
  }
  Values out;
  out.reserve(words.value().size());
  for (const std::string& w : words.value()) {
    auto v = given_value(w);
    if (!v.ok()) {
      return v.error();
    }
    out.push_back(v.value());
  }
  return out;
}

/// A whole number in [0, max] (counts and sample indices).
diag::Outcome<std::size_t> given_count(const std::string& word, double max) {
  auto v = parse_sim_number(word);
  if (!v.ok()) {
    return v.error();
  }
  const double x = v.value();
  if (x != std::floor(x) || x < 0.0 || x > max) {
    return bad("\"" + word + "\" must be a whole number from 0 to " + format_g17(max));
  }
  return static_cast<std::size_t>(x);
}

/// The limit from word `i` and its `-scale`; nullopt when there are no more words.
diag::Outcome<std::optional<Limit>> given_limit(const Args& a, std::size_t i) {
  if (i >= a.size()) {
    return std::optional<Limit>{};
  }
  std::size_t next = 0;
  auto limit = read_limit(a, i, next);
  if (!limit.ok()) {
    return limit.error();
  }
  const auto opts = parse_options(a, next, {"scale"}, {});
  if (!opts || !opts->positional.empty()) {
    return bad("unknown words after the limit");
  }
  Limit l = limit.value();
  if (const std::string* scale = opts->get("scale")) {
    auto v = parse_sim_number(*scale);
    if (!v.ok() || v.value() <= 0.0) {
      return bad("-scale needs a positive number");
    }
    l.scale = v.value();
  }
  return std::optional<Limit>{l};
}

using Field = std::pair<const char*, std::optional<double>>;

void add_pairs(cmd::Value::List& out, std::initializer_list<Field> fields) {
  for (const auto& [key, v] : fields) {
    out.emplace_back(key);
    out.push_back(real_or_empty(v));
  }
}

/// The passes of `values` against `limit` (no value fails), as yield.
YieldInterval values_yield(const Values& values, const Limit& limit) {
  std::size_t passes = 0;
  for (const std::optional<double>& v : values) {
    passes += evaluate_spec(limit, MeasValue{v, {}}).result == SpecResult::pass ? 1U : 0U;
  }
  return wilson_yield(passes, values.size());
}

Result values_given(Call& call) {
  const Args& a = call.args;
  if (a.size() < 3) {
    return call.usage();
  }
  auto values = given_values(a[2]);
  auto limit = given_limit(a, 3);
  if (!values.ok() || !limit.ok()) {
    return Call::fail(values.ok() ? limit.error() : values.error());
  }
  const Descriptive d = describe(values.value());
  cmd::Value::List out{cmd::Value{"n"}, cmd::Value{static_cast<std::int64_t>(d.n)}, cmd::Value{"excluded"},
                       cmd::Value{static_cast<std::int64_t>(d.excluded)}};
  add_pairs(out, {{"mean", d.mean}, {"std", d.stddev}, {"min", d.min}, {"p25", d.p25}, {"median", d.median},
                  {"p75", d.p75}, {"max", d.max}});
  Capability cap;
  YieldInterval y;
  if (const auto& l = limit.value()) {
    cap = capability(values.value(), *l);
    y = values_yield(values.value(), *l);
  }
  add_pairs(out, {{"lsl", cap.lsl}, {"usl", cap.usl}, {"cp", cap.cp}, {"cpk", cap.cpk}, {"yield", y.yield},
                  {"yield_lo", y.lo}, {"yield_hi", y.hi}});
  out.emplace_back("bins");
  out.emplace_back(static_cast<std::int64_t>(d.n == 0 ? 0 : sturges_bins(d.n)));
  return Result::success(cmd::Value{std::move(out)});
}

Result spec_given(Call& call) {
  const Args& a = call.args;
  if (a.size() < 4) {
    return call.usage();
  }
  auto value = given_value(a[2]);
  auto limit = given_limit(a, 3);
  if (!value.ok() || !limit.ok()) {
    return Call::fail(value.ok() ? limit.error() : value.error());
  }
  const SpecOutcome o = evaluate_spec(*limit.value(), MeasValue{value.value(), {}});
  cmd::Value::List out{cmd::Value{"result"}, cmd::Value{std::string{spec_result_name(o.result)}}};
  add_pairs(out, {{"margin", o.margin}});
  return Result::success(cmd::Value{std::move(out)});
}

Result yield_given(Call& call) {
  const Args& a = call.args;
  if (a.size() != 4) {
    return call.usage();
  }
  auto counted = given_count(a[3], static_cast<double>(kMaxListItems));
  if (!counted.ok()) {
    return Call::fail(counted.error());
  }
  auto passes = given_count(a[2], static_cast<double>(counted.value()));
  if (!passes.ok()) {
    return Call::fail(passes.error());
  }
  const YieldInterval y = wilson_yield(passes.value(), counted.value());
  cmd::Value::List out;
  add_pairs(out, {{"yield", y.yield}, {"lo", y.lo}, {"hi", y.hi},
                  {"half", wilson_half_width(passes.value(), counted.value())}});
  return Result::success(cmd::Value{std::move(out)});
}

Result corr_given(Call& call) {
  const auto opts = parse_options(call.args, 2, {}, {"spearman"});
  if (!opts || opts->positional.size() != 2) {
    return call.usage();
  }
  auto x = given_values(opts->positional[0]);
  auto y = given_values(opts->positional[1]);
  if (!x.ok() || !y.ok()) {
    return Call::fail(x.ok() ? y.error() : x.error());
  }
  if (x.value().size() != y.value().size()) {
    return Call::fail(bad("corr needs two lists of the same length"));
  }
  const auto r = opts->has("spearman") ? spearman(x.value(), y.value()) : pearson(x.value(), y.value());
  return Result::success(real_or_empty(r));
}

Result stop_given(Call& call) {
  const auto opts = parse_options(call.args, 2, {}, {"exclude"});
  if (!opts || opts->positional.size() != 3) {
    return call.usage();
  }
  const auto& p = opts->positional;
  auto n = given_count(p[0], static_cast<double>(kMaxListItems));
  auto h = parse_sim_number(p[1]);
  auto failed = split_list(p[2]);
  if (!n.ok() || !h.ok() || !failed.ok()) {
    return Call::fail(!n.ok() ? n.error() : !h.ok() ? h.error() : failed.error());
  }
  if (!(h.value() > 0.0) || n.value() == 0) {
    return Call::fail(bad("stop needs at least one sample and a positive half-width"));
  }
  std::vector<SampleOutcome> samples(n.value(), SampleOutcome{true, true, false});
  for (const std::string& word : failed.value()) {
    auto i = given_count(word, static_cast<double>(n.value() - 1));
    if (!i.ok()) {
      return Call::fail(i.error());
    }
    samples[i.value()] = SampleOutcome{true, false, true};
  }
  const auto stopped = early_stop(samples, h.value(), opts->has("exclude"));
  return Result::success(cmd::Value{cmd::Value::List{
      cmd::Value{"stopped"},
      stopped ? cmd::Value{static_cast<std::int64_t>(*stopped)} : cmd::Value{std::string{}}}});
}

}  // namespace

Result stats_given(Call& call) {
  const auto k = Call::keyword(call.args[1], {"values", "spec", "yield", "corr", "stop"});
  if (!k) {
    return call.usage();
  }
  switch (*k) {
    case 0: return values_given(call);
    case 1: return spec_given(call);
    case 2: return yield_given(call);
    case 3: return corr_given(call);
    default: return stop_given(call);
  }
}

}  // namespace hefesto::sim::cmdimpl
