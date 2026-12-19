// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Measurement definitions, their `meas add` syntax and checks, the
// evaluation of one point (expressions after what they name) with the
// debug-build `.meas` cross-check, and the scaffold contract's
// evaluate_measurements and statistics.
//
// Owner: SIMMEAS (M9 R10, task 15.4).

#include "hefesto/sim/meas/meas.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <functional>
#include <set>
#include <utility>

#include "hefesto/sim/deck/spice_text.hpp"
#include "hefesto/sim/meas/expr.hpp"
#include "hefesto/sim/meas/stats.hpp"

namespace hefesto::sim {

namespace {

constexpr std::array<std::string_view, 22> kKindNames{
    "value_at", "min",   "max",      "avg",  "rms",      "cross", "delay",  "risetime",
    "op",       "min_at", "max_at",  "pp",   "integ",    "deriv_at", "falltime", "when",
    "dcgain",   "ugbw",  "bw3db",    "phase_margin", "gain_margin", "expression"};

constexpr std::array<std::string_view, 5> kPlots{"op", "dc", "ac", "tran", "noise"};

diag::Diagnostic bad(std::string text) {
  return diag::make("SIM-MEAS-001", std::move(text));
}

std::optional<double> number(const std::string& word) {
  return parse_spice_number(word);
}

std::optional<int> direction(std::string_view word) {
  const std::string w = ascii_lower(word);
  if (w == "rise") {
    return 1;
  }
  if (w == "fall") {
    return -1;
  }
  if (w == "either" || w == "cross") {
    return 0;
  }
  return std::nullopt;
}

// `k` (1 .. 1e9) or `last` into `c`.
bool read_k(std::string_view word, CrossSpec& c) {
  if (ascii_lower(word) == "last") {
    c.last = true;
    return true;
  }
  const auto k = parse_spice_number(word);
  if (!k || !(*k >= 1.0 && *k <= 1e9) || *k != std::floor(*k)) {
    return false;
  }
  c.k = static_cast<std::uint32_t>(*k);
  return true;
}

struct Words {
  std::vector<std::string> args;  // positional words after the vector
  std::optional<double> from;
  std::optional<double> to;
  std::optional<double> td;
};

diag::Outcome<Words> split_options(const std::vector<std::string>& words, std::size_t first) {
  Words out;
  for (std::size_t i = first; i < words.size(); ++i) {
    const std::string w = ascii_lower(words[i]);
    if (w != "-from" && w != "-to" && w != "-td") {
      out.args.push_back(words[i]);
      continue;
    }
    const auto v = i + 1 < words.size() ? number(words[i + 1]) : std::nullopt;
    if (!v) {
      return bad("meas: " + w + " needs a number");
    }
    (w == "-from" ? out.from : w == "-to" ? out.to : out.td) = *v;
    ++i;
  }
  return out;
}

bool read_plot(std::string_view word, Measurement& m) {
  const std::string w = ascii_lower(word);
  const std::size_t hash = w.find('#');
  m.plot = w.substr(0, hash);
  if (std::find(kPlots.begin(), kPlots.end(), m.plot) == kPlots.end()) {
    return false;
  }
  if (hash == std::string::npos) {
    return true;
  }
  const auto k = parse_spice_number(w.substr(hash + 1));
  if (!k || !(*k >= 1.0 && *k <= 1e6) || *k != std::floor(*k)) {
    return false;
  }
  m.occurrence = static_cast<std::size_t>(*k);
  return true;
}

// `<level> <k|last> <dir>` (cross, delay) or `<level> <dir> <k|last>` (when).
bool read_crossing(const std::vector<std::string>& a, std::size_t i, bool when, CrossSpec& c) {
  if (a.size() < i + 3) {
    return false;
  }
  const auto level = number(a[i]);
  const auto dir = direction(a[when ? i + 1 : i + 2]);
  if (!level || !dir || !read_k(a[when ? i + 2 : i + 1], c)) {
    return false;
  }
  c.level = *level;
  c.dir = *dir;
  return true;
}

bool read_edge(const std::vector<std::string>& a, Measurement& m) {
  if (a.size() != 2 && a.size() != 4) {
    return false;
  }
  std::array<double, 4> v{0.0, 0.0, m.f_lo, m.f_hi};
  for (std::size_t i = 0; i < a.size(); ++i) {
    const auto x = number(a[i]);
    if (!x) {
      return false;
    }
    v[i] = *x;
  }
  m.lo = v[0];
  m.hi = v[1];
  m.f_lo = v[2];
  m.f_hi = v[3];
  return m.f_lo >= 0.0 && m.f_hi <= 1.0 && m.f_lo < m.f_hi;
}

bool read_args(const std::vector<std::string>& a, Measurement& m) {
  switch (m.kind) {
    case MeasKind::value_at:
    case MeasKind::deriv_at: {
      const auto x = a.size() == 1 ? number(a[0]) : std::nullopt;
      m.at = x;
      return x.has_value();
    }
    case MeasKind::cross: return a.size() == 3 && read_crossing(a, 0, false, m.trig);
    case MeasKind::when: return a.size() == 3 && read_crossing(a, 0, true, m.trig);
    case MeasKind::delay:
      m.trig.vector = m.vector;
      if (a.size() != 7 || !read_crossing(a, 0, false, m.trig) || !read_crossing(a, 4, false, m.targ)) {
        return false;
      }
      m.targ.vector = ascii_lower(a[3]);
      return true;
    case MeasKind::risetime:
    case MeasKind::falltime: return read_edge(a, m);
    default: return a.empty();
  }
}

std::string kind_usage(MeasKind k) {
  switch (k) {
    case MeasKind::value_at:
    case MeasKind::deriv_at: return "<x0>";
    case MeasKind::cross: return "<level> <k|last> <rise|fall|either>";
    case MeasKind::when: return "<level> <rise|fall|either> <k|last>";
    case MeasKind::delay: return "<level> <k|last> <dir> <target vector> <level> <k|last> <dir>";
    case MeasKind::risetime:
    case MeasKind::falltime: return "<lo> <hi> [<f_lo> <f_hi>]";
    default: return "no arguments";
  }
}

std::string crossing_text(const CrossSpec& c, bool when) {
  const std::string k = c.last ? std::string{"last"} : std::to_string(c.k);
  const std::string dir = c.dir > 0 ? "rise" : c.dir < 0 ? "fall" : "either";
  return format_g12(c.level) + " " + (when ? dir + " " + k : k + " " + dir);
}

std::string args_text(const Measurement& m) {
  switch (m.kind) {
    case MeasKind::value_at:
    case MeasKind::deriv_at: return m.at ? " " + format_g12(*m.at) : std::string{};
    case MeasKind::cross: return " " + crossing_text(m.trig, false);
    case MeasKind::when: return " " + crossing_text(m.trig, true);
    case MeasKind::delay:
      return " " + crossing_text(m.trig, false) + " " + m.targ.vector + " " + crossing_text(m.targ, false);
    case MeasKind::risetime:
    case MeasKind::falltime:
      return " " + format_g12(m.lo) + " " + format_g12(m.hi) + " " + format_g12(m.f_lo) + " " + format_g12(m.f_hi);
    default: return {};
  }
}

std::optional<Expression> parsed(const Measurement& m) {
  auto e = Expression::parse(m.expression);
  return e.ok() ? std::optional<Expression>{std::move(e.value())} : std::nullopt;
}

// --- evaluation of one point ---

class PointEvaluator {
 public:
  PointEvaluator(const std::vector<Measurement>& list, const Plots& plots, const DimensionValues& dims)
      : list_(list), plots_(plots), dims_(dims), values_(list.size()), state_(list.size(), 0) {
    for (std::size_t i = 0; i < list.size(); ++i) {
      index_.emplace(ascii_lower(list[i].name), i);
    }
  }

  std::vector<MeasValue> run() {
    for (std::size_t i = 0; i < list_.size(); ++i) {
      (void)value_of(i);
    }
    return std::move(values_);
  }

 private:
  const MeasValue& value_of(std::size_t i) {
    if (state_[i] == 2) {
      return values_[i];
    }
    if (state_[i] == 1) {  // a cycle check_measurements refuses; guard anyway
      values_[i] = MeasValue{std::nullopt, "Measure " + list_[i].name + ": circular reference"};
      return values_[i];
    }
    state_[i] = 1;
    values_[i] = list_[i].kind == MeasKind::expression ? expression_value(list_[i]) : measure(plots_, list_[i]);
    state_[i] = 2;
    return values_[i];
  }

  MeasValue expression_value(const Measurement& m) {
    const auto e = parsed(m);
    if (!e) {
      return MeasValue{std::nullopt, "bad expression"};
    }
    std::string reason;
    const auto v = e->evaluate(
        [&](const std::string& name, std::string& why) -> std::optional<double> {
          if (const auto it = index_.find(name); it != index_.end()) {
            const MeasValue& mv = value_of(it->second);
            if (!mv.value) {
              why = name + " has no value";
            }
            return mv.value;
          }
          if (const auto it = dims_.find(name); it != dims_.end()) {
            return it->second;
          }
          why = "unknown name " + name;
          return std::nullopt;
        },
        reason);
    return MeasValue{v, v ? std::string{} : reason};
  }

  const std::vector<Measurement>& list_;
  const Plots& plots_;
  const DimensionValues& dims_;
  std::vector<MeasValue> values_;
  std::vector<int> state_;  // 0 new, 1 in progress, 2 done
  std::map<std::string, std::size_t> index_;
};

// Depth-first cycle search over expression references.
bool has_cycle(std::size_t i, const std::vector<std::vector<std::size_t>>& edges, std::vector<int>& state) {
  if (state[i] != 0) {
    return state[i] == 1;
  }
  state[i] = 1;
  for (const std::size_t j : edges[i]) {
    if (has_cycle(j, edges, state)) {
      return true;
    }
  }
  state[i] = 2;
  return false;
}

diag::Status check_names(const std::vector<Measurement>& list, std::map<std::string, std::size_t>& index) {
  if (list.size() > kMaxMeasurements) {
    return diag::make("SIM-MEAS-010", "more than " + std::to_string(kMaxMeasurements) + " measurements");
  }
  for (std::size_t i = 0; i < list.size(); ++i) {
    if (!is_measurement_name(list[i].name)) {
      return bad("Measure " + list[i].name + ": invalid name");
    }
    if (!index.emplace(ascii_lower(list[i].name), i).second) {
      return bad("Measure " + list[i].name + ": duplicate name");
    }
  }
  return diag::Done{};
}

// The measurements an expression measurement names (none for the others).
diag::Status expression_edges(const Measurement& m, const std::map<std::string, std::size_t>& index,
                              const std::set<std::string>& dims, std::vector<std::size_t>& edges) {
  if (m.kind != MeasKind::expression) {
    return diag::Done{};
  }
  auto e = Expression::parse(m.expression);
  if (!e.ok()) {
    return diag::make(e.error().code, "Measure " + m.name + ": " + e.error().text);
  }
  for (const std::string& n : e.value().names()) {
    if (const auto it = index.find(n); it != index.end()) {
      edges.push_back(it->second);
    } else if (dims.count(n) == 0) {
      return diag::make("SIM-MEAS-002", "Measure " + m.name + ": unknown name " + n);
    }
  }
  return diag::Done{};
}

}  // namespace

std::string_view meas_kind_name(MeasKind kind) noexcept {
  return kKindNames[static_cast<std::size_t>(kind)];
}

std::optional<MeasKind> meas_kind(std::string_view name) noexcept {
  for (std::size_t i = 0; i < kKindNames.size(); ++i) {
    if (kKindNames[i] == name) {
      return static_cast<MeasKind>(i);
    }
  }
  return std::nullopt;
}

bool is_measurement_name(std::string_view name) noexcept {
  if (name.empty() || name.size() > 256 || (std::isalpha(static_cast<unsigned char>(name[0])) == 0 && name[0] != '_')) {
    return false;
  }
  const bool chars = std::all_of(name.begin(), name.end(), [](char c) {
    return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_';
  });
  return chars && !is_expression_function(name);
}

diag::Outcome<Measurement> parse_measurement(const std::vector<std::string>& words) {
  if (words.size() < 4) {
    return bad("meas add: needs <name> <plot> <kind> <vector>");
  }
  Measurement m;
  m.name = words[0];
  if (!is_measurement_name(m.name)) {
    return bad("Measure " + m.name + ": invalid name");
  }
  if (!read_plot(words[1], m)) {
    return bad("Measure " + m.name + ": unknown plot " + words[1]);
  }
  const auto kind = meas_kind(ascii_lower(words[2]));
  if (!kind || *kind == MeasKind::expression) {
    return bad("Measure " + m.name + ": unknown kind " + words[2]);
  }
  m.kind = *kind;
  m.vector = ascii_lower(words[3]);
  auto opts = split_options(words, 4);
  if (!opts.ok()) {
    return opts.error();
  }
  m.from = opts.value().from;
  m.to = opts.value().to;
  if (!read_args(opts.value().args, m)) {
    return bad("Measure " + m.name + ": " + std::string{meas_kind_name(m.kind)} + " takes " + kind_usage(m.kind));
  }
  if (opts.value().td) {
    m.trig.td = opts.value().td;
  }
  if (m.from && m.to && !(*m.to >= *m.from)) {
    return bad("Measure " + m.name + ": the window needs from <= to");
  }
  return m;
}

std::string measurement_text(const Measurement& m) {
  if (m.kind == MeasKind::expression) {
    return m.name + " = " + m.expression;
  }
  std::string plot = m.plot + (m.occurrence > 1 ? "#" + std::to_string(m.occurrence) : std::string{});
  std::string text = m.name + " " + plot + " " + std::string{meas_kind_name(m.kind)} + " " + m.vector + args_text(m);
  if (m.from) {
    text += " -from " + format_g12(*m.from);
  }
  if (m.to) {
    text += " -to " + format_g12(*m.to);
  }
  if (m.trig.td) {
    text += " -td " + format_g12(*m.trig.td);
  }
  return text;
}

std::vector<std::string> referenced_vectors(const Measurement& m) {
  std::vector<std::string> out;
  const auto add = [&](const std::string& v) {
    if (!v.empty() && std::find(out.begin(), out.end(), v) == out.end()) {
      out.push_back(v);
    }
  };
  if (m.kind != MeasKind::expression) {
    add(m.vector);
    add(m.trig.vector);
    add(m.targ.vector);
    if (m.at_when) {
      add(m.at_when->vector);
    }
  }
  return out;
}

diag::Status check_measurements(const std::vector<Measurement>& list, const std::vector<std::string>& dimensions) {
  std::map<std::string, std::size_t> index;
  if (auto s = check_names(list, index); !s.ok()) {
    return s;
  }
  std::set<std::string> dims;
  for (const std::string& d : dimensions) {
    dims.insert(ascii_lower(d));
  }
  std::vector<std::vector<std::size_t>> edges(list.size());
  for (std::size_t i = 0; i < list.size(); ++i) {
    if (auto s = expression_edges(list[i], index, dims, edges[i]); !s.ok()) {
      return s;
    }
  }
  std::vector<int> state(list.size(), 0);
  for (std::size_t i = 0; i < list.size(); ++i) {
    if (has_cycle(i, edges, state)) {
      return diag::make("SIM-MEAS-003", "Measure " + list[i].name + ": circular reference");
    }
  }
  return diag::Done{};
}

std::vector<MeasValue> evaluate_point(const std::vector<Measurement>& list, const Plots& plots,
                                      const DimensionValues& dimensions, const std::vector<std::string>& ngspice_log,
                                      std::vector<diag::Diagnostic>* warnings) {
  std::vector<MeasValue> values = PointEvaluator{list, plots, dimensions}.run();
  if constexpr (kMeasCrossCheck) {
    if (warnings != nullptr && !ngspice_log.empty()) {
      const auto printed = ngspice_measure_values(ngspice_log);
      for (std::size_t i = 0; i < list.size(); ++i) {
        const auto it = printed.find(ascii_lower(list[i].name));
        if (auto w = cross_check(list[i], values[i], it == printed.end() ? std::nullopt
                                                                         : std::optional<double>{it->second})) {
          warnings->push_back(std::move(*w));
        }
      }
    }
  }
  return values;
}

std::map<std::string, double> ngspice_measure_values(const std::vector<std::string>& log) {
  std::map<std::string, double> out;
  for (const std::string& line : log) {
    const std::size_t eq = line.find('=');
    if (eq == std::string::npos) {
      continue;
    }
    std::string name = line.substr(0, eq);
    name.erase(name.find_last_not_of(" \t") + 1);
    name.erase(0, name.find_first_not_of(" \t"));
    if (!is_measurement_name(name)) {
      continue;
    }
    std::string rest = line.substr(eq + 1);
    rest.erase(0, rest.find_first_not_of(" \t"));
    const std::size_t end = rest.find_first_of(" \t");
    const std::string word = rest.substr(0, end);
    char* stop = nullptr;
    const double v = std::strtod(word.c_str(), &stop);
    if (!word.empty() && stop != nullptr && *stop == '\0' && std::isfinite(v)) {
      out[ascii_lower(name)] = v;
    }
  }
  return out;
}

std::optional<diag::Diagnostic> cross_check(const Measurement& m, const MeasValue& hefesto,
                                            std::optional<double> ngspice) {
  if (!hefesto.value || !ngspice) {
    return std::nullopt;
  }
  const double a = *hefesto.value;
  const double b = *ngspice;
  const double limit = std::max(1e-15, m.tolerance * std::max(std::fabs(a), std::fabs(b)));
  if (std::fabs(a - b) <= limit) {
    return std::nullopt;
  }
  return diag::make("SIM-MEAS-008", "Measure " + m.name + ": Hefesto " + format_g12(a) + " and ngspice " +
                                        format_g12(b) + " differ by more than the tolerance; Hefesto's value is used");
}

Plots plots_of(const std::vector<Vector>& vectors) {
  Plots plots;
  if (vectors.empty()) {
    return plots;
  }
  const std::string type = ascii_lower(vectors.front().type);
  std::string name = "op1";
  if (type == "time") {
    name = "tran1";
  } else if (type == "frequency") {
    const bool noise = std::any_of(vectors.begin(), vectors.end(), [](const Vector& v) {
      return ascii_lower(v.name).find("noise") != std::string::npos;
    });
    name = noise ? "noise1" : "ac1";
  } else if (vectors.front().real.size() > 1) {
    name = "dc1";
  }
  plots.push_back(Plot{name, vectors});
  return plots;
}

// --- scaffold contract ---

namespace {

diag::Outcome<Measurement> definition_measurement(const MeasDefinition& d) {
  const std::vector<std::string> words = [&] {
    std::vector<std::string> w{d.name};
    std::string word;
    for (const char c : d.expression) {
      if (std::isspace(static_cast<unsigned char>(c)) != 0) {
        if (!word.empty()) {
          w.push_back(std::move(word));
          word.clear();
        }
      } else {
        word.push_back(c);
      }
    }
    if (!word.empty()) {
      w.push_back(std::move(word));
    }
    return w;
  }();
  Measurement probe;
  if (words.size() >= 4 && read_plot(words[1], probe) && meas_kind(ascii_lower(words[2]))) {
    return parse_measurement(words);
  }
  Measurement m;
  m.name = d.name;
  m.kind = MeasKind::expression;
  m.expression = d.expression;
  return m;
}

}  // namespace

diag::Outcome<MeasTable> evaluate_measurements(const ResultStore& store, const MeasSet& set) {
  std::vector<Measurement> list;
  MeasTable table;
  for (const MeasDefinition& d : set.definitions) {
    auto m = definition_measurement(d);
    if (!m.ok()) {
      return m.error();
    }
    list.push_back(std::move(m.value()));
    table.columns.push_back(d.name);
  }
  if (auto s = check_measurements(list); !s.ok()) {
    return s.error();
  }
  for (const JobId& job : set.jobs) {
    if (store.files == nullptr) {
      return diag::make("SIM-MEAS-007", "no result store");
    }
    auto plot = store.read_raw(store.root / job / "result.raw");
    std::vector<std::optional<double>> row;
    if (plot.ok()) {
      for (const MeasValue& v : evaluate_point(list, Plots{plot.value()})) {
        row.push_back(v.value);
      }
    } else {
      row.assign(list.size(), std::nullopt);
    }
    table.rows.push_back(std::move(row));
  }
  return table;
}

namespace {

std::optional<Limit> limit_of(const Specs& specs, const std::string& measurement) {
  const auto it = std::find_if(specs.limits.begin(), specs.limits.end(),
                               [&](const SpecLimit& l) { return l.measurement == measurement; });
  if (it == specs.limits.end() || (!it->min && !it->max)) {
    return std::nullopt;
  }
  if (it->min && it->max) {
    return Limit{Limit::Kind::range, *it->min, *it->max, std::nullopt};
  }
  return it->min ? Limit{Limit::Kind::min, *it->min, 0.0, std::nullopt}
                 : Limit{Limit::Kind::max, *it->max, 0.0, std::nullopt};
}

ColumnStatistics column_statistics(const std::string& name, const std::vector<std::optional<double>>& column,
                                   const std::optional<Limit>& limit) {
  const Descriptive d = describe(column);
  ColumnStatistics s;
  s.measurement = name;
  s.mean = d.mean.value_or(0.0);
  s.stddev = d.stddev.value_or(0.0);
  s.min = d.min.value_or(0.0);
  s.max = d.max.value_or(0.0);
  if (limit && !column.empty()) {
    const auto k = std::count_if(column.begin(), column.end(),
                                 [&](const std::optional<double>& v) { return check_limit(*limit, v) == SpecResult::pass; });
    s.yield = static_cast<double>(k) / static_cast<double>(column.size());
    s.cpk = capability(column, *limit).cpk;
  }
  return s;
}

}  // namespace

diag::Outcome<StatsReport> statistics(const MeasTable& table, const Specs& specs) {
  StatsReport report;
  for (std::size_t c = 0; c < table.columns.size(); ++c) {
    std::vector<std::optional<double>> column;
    for (const auto& row : table.rows) {
      column.push_back(c < row.size() ? row[c] : std::nullopt);
    }
    report.columns.push_back(column_statistics(table.columns[c], column, limit_of(specs, table.columns[c])));
  }
  return report;
}

}  // namespace hefesto::sim
