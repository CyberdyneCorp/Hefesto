// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Option parsing of `irdrop` and `emcheck`.
//
// Owner: IR (`irdrop`), EM (`emcheck`).

#include "reliability/cmd/options.hpp"

#include <algorithm>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>

#include "hefesto/reliability/codes.hpp"
#include "hefesto/reliability/store/format.hpp"

namespace hefesto::reliability::cmdopt {

namespace {

/// The arguments with a cursor; each handler takes its values.
class Cursor {
 public:
  explicit Cursor(const std::vector<std::string>& args) : args_(args) {}

  [[nodiscard]] bool done() const noexcept { return at_ >= args_.size(); }
  [[nodiscard]] const std::string& next() { return args_[at_++]; }
  /// The next value, or nullopt at the end.
  [[nodiscard]] std::optional<std::string> value() {
    return done() ? std::nullopt : std::optional<std::string>{next()};
  }
  [[nodiscard]] std::optional<double> number() {
    const auto v = value();
    return v ? parse_double(*v) : std::nullopt;
  }

 private:
  const std::vector<std::string>& args_;
  std::size_t at_ = 0;
};

using Handler = std::function<bool(Cursor&)>;

diag::Diagnostic usage(std::string_view synopsis, const std::string& what) {
  return diag::make_native(codes::kCmdUsage, what + "; usage: " + std::string{synopsis});
}

/// Runs the handlers over the arguments; the first problem names the option.
std::optional<diag::Diagnostic> run(const std::vector<std::string>& args, const std::map<std::string, Handler>& table,
                                    std::string_view synopsis) {
  Cursor c(args);
  while (!c.done()) {
    const std::string option = c.next();
    const auto it = table.find(option);
    if (it == table.end()) {
      return usage(synopsis, "unknown option \"" + option + "\"");
    }
    if (!it->second(c)) {
      return usage(synopsis, "bad value for " + option);
    }
  }
  return std::nullopt;
}

/// `<name>=<number>`.
std::optional<std::pair<std::string, double>> assignment(const std::optional<std::string>& text) {
  if (!text) {
    return std::nullopt;
  }
  const std::size_t eq = text->find('=');
  if (eq == std::string::npos || eq == 0) {
    return std::nullopt;
  }
  const auto v = parse_double(std::string_view{*text}.substr(eq + 1));
  return v ? std::optional{std::pair{text->substr(0, eq), *v}} : std::nullopt;
}

/// `<name>[=<V>][:power|:ground]` into a request.
bool net_spec(const std::optional<std::string>& text, std::vector<SupplyRequest>& nets) {
  if (!text || text->empty()) {
    return false;
  }
  std::string spec = *text;
  SupplyRequest r;
  for (const auto& [suffix, polarity] : {std::pair{":power", Polarity::power}, std::pair{":ground", Polarity::ground}}) {
    if (spec.size() > std::string_view{suffix}.size() && spec.ends_with(suffix)) {
      r.polarity = polarity;
      spec.resize(spec.size() - std::string_view{suffix}.size());
    }
  }
  const std::size_t eq = spec.find('=');
  if (eq != std::string::npos) {
    const auto v = parse_double(std::string_view{spec}.substr(eq + 1));
    if (!v || eq == 0) {
      return false;
    }
    r.volts = *v;
    spec.resize(eq);
  }
  r.net = spec;
  const auto same = std::find_if(nets.begin(), nets.end(), [&](const SupplyRequest& n) { return n.net == r.net; });
  if (same == nets.end()) {
    nets.push_back(std::move(r));
  } else {
    same->volts = r.volts ? r.volts : same->volts;
    same->polarity = r.polarity ? r.polarity : same->polarity;
  }
  return true;
}

bool budget(Cursor& c, std::vector<SupplyRequest>& budgets) {
  const auto a = assignment(c.value());
  if (!a || a->second < 0.0) {
    return false;
  }
  budgets.push_back(SupplyRequest{a->first, std::nullopt, std::nullopt, a->second, {}});
  return true;
}

template <typename T>
bool choose(const std::optional<std::string>& text, std::initializer_list<std::pair<const char*, T>> names, T& out) {
  for (const auto& [name, value] : names) {
    if (text && *text == name) {
      out = value;
      return true;
    }
  }
  return false;
}

bool window(Cursor& c, std::optional<double>& t1, std::optional<double>& t2) {
  t1 = c.number();
  t2 = c.number();
  return t1 && t2 && *t2 >= *t1;
}

bool text_value(Cursor& c, std::string& out) {
  const auto v = c.value();
  out = v.value_or(std::string{});
  return !out.empty();
}

void merge_budgets(IrOptions& o, const std::vector<SupplyRequest>& budgets) {
  for (const SupplyRequest& b : budgets) {
    auto it = std::find_if(o.nets.begin(), o.nets.end(), [&](const SupplyRequest& n) { return n.net == b.net; });
    if (it == o.nets.end()) {
      o.nets.push_back(b);
    } else {
      it->budget_v = b.budget_v;
    }
  }
}

std::map<std::string, Handler> irdrop_table(Parsed<IrOptions>& p, std::vector<SupplyRequest>& budgets) {
  IrOptions& o = p.options;
  return {
      {"-net", [&](Cursor& c) { return o.nets_given = net_spec(c.value(), o.nets); }},
      {"-source", [&](Cursor& c) {
         return choose<LoadSource>(c.value(), {{"sim", LoadSource::sim}, {"cosim", LoadSource::cosim},
                                               {"estimate", LoadSource::estimate}, {"table", LoadSource::table}},
                                   o.source);
       }},
      {"-job", [&](Cursor& c) { return text_value(c, o.job); }},
      {"-current", [&](Cursor& c) {
         const auto a = assignment(c.value());
         return a && (o.currents[a->first] = a->second, true);
       }},
      {"-table", [&](Cursor& c) { return text_value(c, o.table); }},
      {"-mode", [&](Cursor& c) { return choose<bool>(c.value(), {{"static", false}, {"dynamic", true}}, o.dynamic); }},
      {"-window", [&](Cursor& c) { return window(c, o.t1, o.t2); }},
      {"-step", [&](Cursor& c) { return (o.step = c.number()) && *o.step > 0.0; }},
      {"-method", [&](Cursor& c) {
         Integration m = Integration::backward_euler;
         const bool ok = choose<Integration>(c.value(), {{"be", Integration::backward_euler},
                                                         {"trap", Integration::trapezoidal}}, m);
         o.method = m;
         return ok;
       }},
      {"-budget", [&](Cursor& c) { return budget(c, budgets); }},
      {"-cell", [&](Cursor& c) { return text_value(c, o.cell); }},
      {"--fail-on-violation", [&](Cursor&) { return p.fail_on_violation = true; }},
      {"-prepare", [&](Cursor&) { return o.prepare = true; }},
  };
}

std::map<std::string, Handler> emcheck_table(Parsed<EmOptions>& p) {
  EmOptions& o = p.options;
  return {
      {"-net", [&](Cursor& c) {
         std::string net;
         const bool ok = text_value(c, net);
         o.nets.push_back(net);
         return ok;
       }},
      {"-supplies", [&](Cursor&) { return o.supplies = true; }},
      {"-all", [&](Cursor&) { return o.all = true; }},
      {"-source", [&](Cursor& c) {
         CurrentSource s = CurrentSource::irdrop;
         const bool ok = choose<CurrentSource>(c.value(), {{"irdrop", CurrentSource::irdrop},
                                                           {"cosim", CurrentSource::cosim},
                                                           {"redistribute", CurrentSource::redistribute}}, s);
         o.source = s;
         return ok;
       }},
      {"-run", [&](Cursor& c) { return text_value(c, o.run); }},
      {"-job", [&](Cursor& c) { return text_value(c, o.job); }},
      {"-window", [&](Cursor& c) { return window(c, o.t1, o.t2); }},
      {"-temp", [&](Cursor& c) { return (o.temp_c = c.number()).has_value(); }},
      {"-warn", [&](Cursor& c) {
         const auto r = c.number();
         o.warn_ratio = r.value_or(0.0);
         return r && *r > 0.0 && *r <= 1.0;
       }},
      {"-cell", [&](Cursor& c) { return text_value(c, o.cell); }},
      {"--fail-on-violation", [&](Cursor&) { return p.fail_on_violation = true; }},
  };
}

}  // namespace

diag::Outcome<Parsed<IrOptions>> parse_irdrop(const std::vector<std::string>& args) {
  Parsed<IrOptions> p;
  std::vector<SupplyRequest> budgets;
  if (auto bad = run(args, irdrop_table(p, budgets), kIrdropUsage)) {
    return *bad;
  }
  merge_budgets(p.options, budgets);
  return p;
}

diag::Outcome<Parsed<EmOptions>> parse_emcheck(const std::vector<std::string>& args) {
  Parsed<EmOptions> p;
  if (auto bad = run(args, emcheck_table(p), kEmcheckUsage)) {
    return *bad;
  }
  return p;
}

}  // namespace hefesto::reliability::cmdopt
