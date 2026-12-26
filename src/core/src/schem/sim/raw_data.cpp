// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The results loaded for the `xschem` command and the `xschem raw` queries
// (hefesto/schem/sim/raw_data.hpp).
//
// Added in M9 R5 (SCHEMSIM, task 16.1). Owner: SCHEMSIM.

#include "hefesto/schem/sim/raw_data.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <utility>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/sim/result/raw.hpp"
#include "schem/sim/text.hpp"

namespace hefesto::schem {

namespace {

constexpr std::string_view kRawCode = "SCHEM-SIM-006";
constexpr std::string_view kUsageCode = "SCHEM-CMD-002";

using Args = std::span<const std::string>;
using Result = diag::Outcome<cmd::Value>;

diag::Diagnostic raw_error(std::string text) {
  return diag::make(kRawCode, std::move(text));
}

diag::Diagnostic wrong_args(std::string_view what) {
  return diag::make(kUsageCode, "xschem raw " + std::string{what} + ": wrong number of arguments");
}

// The analysis a plot name gives, by its leading word; empty when unknown.
std::string type_from_name(std::string_view name) {
  struct Entry {
    std::string_view prefix;
    std::string_view type;
  };
  static constexpr std::array<Entry, 12> kNames{{{"tran", "tran"},
                                                 {"transient", "tran"},
                                                 {"op", "op"},
                                                 {"operating", "op"},
                                                 {"dc", "dc"},
                                                 {"ac", "ac"},
                                                 {"noise", "noise"},
                                                 {"sp", "sp"},
                                                 {"s-parameter", "sp"},
                                                 {"tf", "tf"},
                                                 {"transfer", "tf"},
                                                 {"pz", "pz"}}};
  const std::string lower = sim_text::lower(name);
  std::size_t end = 0;
  while (end < lower.size() && ((lower[end] >= 'a' && lower[end] <= 'z') || lower[end] == '-')) ++end;
  const std::string_view word = std::string_view{lower}.substr(0, end);
  for (const Entry& entry : kNames) {
    if (word == entry.prefix) return std::string{entry.type};
  }
  return {};
}

std::optional<std::size_t> parse_index(std::string_view text) {
  std::size_t value = 0;
  const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (ec != std::errc{} || end != text.data() + text.size()) return std::nullopt;
  return value;
}

// A vector name lower-cased, a node voltage `v(<node>)` as its node.
std::string bare_name(std::string_view name) {
  std::string lower = sim_text::lower(name);
  if (lower.size() > 3 && lower.starts_with("v(") && lower.back() == ')') return lower.substr(2, lower.size() - 3);
  return lower;
}

}  // namespace

std::optional<std::size_t> raw_vector_index(const sim::Plot& plot, std::string_view name) {
  const std::string wanted = bare_name(name);
  for (std::size_t i = 0; i < plot.vectors.size(); ++i) {
    const sim::Vector& v = plot.vectors[i];
    if (bare_name(v.name) == wanted || bare_name(sim::display_name(v)) == wanted) return i;
  }
  return std::nullopt;
}

namespace {

std::optional<std::size_t> vector_index(const sim::Plot& plot, std::string_view name) {
  return raw_vector_index(plot, name);
}

std::size_t point_count(const sim::Plot& plot) {
  return plot.vectors.empty() ? 0 : plot.vectors.front().real.size();
}

// The points [first, last) of dataset `n`, or of every point without one.
struct Span {
  std::size_t first = 0;
  std::size_t last = 0;
};

diag::Outcome<Span> dataset_span(const RawResults& raw, std::optional<std::string_view> dataset) {
  const std::size_t total = point_count(raw.plot);
  if (!dataset) return Span{0, total};
  const auto n = parse_index(*dataset);
  if (!n || *n >= raw.dataset_starts.size()) {
    return raw_error("xschem raw: no dataset " + std::string{*dataset} + " in the loaded results");
  }
  const std::size_t last = *n + 1 < raw.dataset_starts.size() ? raw.dataset_starts[*n + 1] : total;
  return Span{raw.dataset_starts[*n], last};
}

std::optional<std::string_view> arg(Args args, std::size_t i) {
  return i < args.size() ? std::optional<std::string_view>{args[i]} : std::nullopt;
}

// The vector `name` of the loaded results.
diag::Outcome<const sim::Vector*> loaded_vector(const std::optional<RawResults>& loaded, std::string_view name) {
  if (!loaded) return raw_error("xschem raw: no simulation results loaded");
  const auto index = vector_index(loaded->plot, name);
  if (!index) return raw_error("xschem raw: no vector " + std::string{name} + " in the loaded results");
  return &loaded->plot.vectors[*index];
}

Result query_values(const std::optional<RawResults>& loaded, Args args) {
  if (args.size() < 2 || args.size() > 3) return wrong_args("values");
  const auto vector = loaded_vector(loaded, args[1]);
  if (!vector.ok()) return vector.error();
  const auto span = dataset_span(*loaded, arg(args, 2));
  if (!span.ok()) return span.error();
  cmd::Value::List values;
  for (std::size_t i = span.value().first; i < span.value().last; ++i) values.emplace_back(vector.value()->real[i]);
  return cmd::Value{std::move(values)};
}

Result query_value(const std::optional<RawResults>& loaded, Args args) {
  if (args.size() < 3 || args.size() > 4) return wrong_args("value");
  const auto vector = loaded_vector(loaded, args[1]);
  if (!vector.ok()) return vector.error();
  const auto span = dataset_span(*loaded, arg(args, 3));
  if (!span.ok()) return span.error();
  const auto point = parse_index(args[2]);
  if (!point || *point >= span.value().last - span.value().first) {
    return raw_error("xschem raw value: no point " + args[2] + " in the loaded results");
  }
  return cmd::Value{vector.value()->real[span.value().first + *point]};
}

Result query_points(const std::optional<RawResults>& loaded, Args args) {
  if (args.size() > 2) return wrong_args("points");
  if (!loaded) return cmd::Value{0};
  const auto span = dataset_span(*loaded, arg(args, 1));
  if (!span.ok()) return span.error();
  return cmd::Value{static_cast<std::int64_t>(span.value().last - span.value().first)};
}

Result query_index(const std::optional<RawResults>& loaded, Args args) {
  if (args.size() != 2) return wrong_args("index");
  const auto index = loaded ? vector_index(loaded->plot, args[1]) : std::nullopt;
  return cmd::Value{index ? static_cast<std::int64_t>(*index) : std::int64_t{-1}};
}

// `raw list`: the variable names, a list; with xschem's texts (R7-GOLDEN-3,
// xschem-compat ON) one name per line, as SCHEM-SIM-01/-08 capture it (M9 R13).
Result query_list(const RawResults& raw, const RawFormats& formats) {
  if (formats.xschem_texts) {
    std::string lines;
    for (std::size_t i = 0; i < raw.plot.vectors.size(); ++i) lines += (i == 0 ? "" : "\n") + raw.plot.vectors[i].name;
    return cmd::Value{std::move(lines)};
  }
  cmd::Value::List names;
  for (const sim::Vector& v : raw.plot.vectors) names.emplace_back(v.name);
  return cmd::Value{std::move(names)};
}

// The queries without arguments.
std::optional<cmd::Value> simple_query(const RawResults& raw, std::string_view what, const RawFormats& formats) {
  const auto count = [](std::size_t n) { return cmd::Value{static_cast<std::int64_t>(n)}; };
  if (what == "loaded") return cmd::Value{formats.loaded};
  if (what == "rawfile") return cmd::Value{raw.rawfile};
  if (what == "sim_type") return cmd::Value{raw_sim_type(raw.plot)};
  if (what == "vars") return count(raw.plot.vectors.size());
  if (what == "datasets") return count(raw.dataset_starts.size());
  if (what == "list") return query_list(raw, formats).value();
  return std::nullopt;
}

// The same queries with nothing loaded.
std::optional<cmd::Value> empty_query(std::string_view what, const RawFormats& formats) {
  if (what == "loaded") return cmd::Value{formats.not_loaded};
  if (what == "rawfile" || what == "sim_type") return cmd::Value{std::string{}};
  if (what == "vars" || what == "datasets") return cmd::Value{0};
  if (what == "list") return cmd::Value{cmd::Value::List{}};
  return std::nullopt;
}

}  // namespace

std::string raw_sim_type(const sim::Plot& plot) {
  if (std::string type = type_from_name(plot.name); !type.empty()) return type;
  if (plot.vectors.empty()) return {};
  const std::string scale = sim_text::lower(plot.vectors.front().name);
  if (scale == "time") return "tran";
  if (scale == "frequency") return "ac";
  return point_count(plot) <= 1 ? "op" : "dc";
}

std::vector<std::size_t> raw_dataset_starts(const sim::Plot& plot) {
  if (point_count(plot) == 0) return {};
  std::vector<std::size_t> starts{0};
  const std::vector<double>& scale = plot.vectors.front().real;
  double direction = 0.0;  // the sign of the current dataset's steps; 0 until known
  for (std::size_t i = 1; i < scale.size(); ++i) {
    const double step = scale[i] - scale[i - 1];
    if (direction != 0.0 && step * direction < 0.0) {
      starts.push_back(i);
      direction = 0.0;
      continue;
    }
    if (direction == 0.0 && step != 0.0) direction = step;
  }
  return starts;
}

RawResults raw_results(std::string rawfile, sim::Plot plot) {
  RawResults raw{std::move(rawfile), std::move(plot), {}};
  raw.dataset_starts = raw_dataset_starts(raw.plot);
  return raw;
}

diag::Outcome<RawResults> read_raw_results(platform::FileSystem& files, const platform::Path& path,
                                           std::string_view type) {
  const std::string name = path.generic_string();
  if (auto size = files.size(path); size.ok() && size.value() > sim::kMaxRawImportBytes) {
    return raw_error("xschem raw_read: " + name + " is larger than the raw import limit of " +
                     std::to_string(sim::kMaxRawImportBytes) + " bytes");
  }
  auto data = files.read_at_most(path, static_cast<std::size_t>(sim::kMaxRawImportBytes));
  if (!data.ok()) return raw_error("xschem raw_read: cannot read " + name + ": " + data.error().text);
  auto plots = sim::parse_raw(data.value(), path.filename().generic_string());
  if (!plots.ok()) return raw_error("xschem raw_read: " + name + ": " + plots.error().text);
  for (sim::Plot& plot : plots.value()) {
    if (type.empty() || raw_sim_type(plot) == sim_text::lower(type)) return raw_results(name, std::move(plot));
  }
  return raw_error("xschem raw_read: no " + std::string{type} + " plot in " + name);
}

diag::Status write_raw_results(platform::FileSystem& files, const platform::Path& path, const RawResults& loaded,
                               bool ascii) {
  sim::RawWriteOptions options;
  options.binary = !ascii;
  options.title = loaded.rawfile;
  options.date = "Thu Jan  1 00:00:00 1970";  // deterministic: the results carry no date
  auto text = sim::render_raw({loaded.plot}, options);
  if (!text.ok()) return raw_error("raw write: " + text.error().text);
  if (auto written = files.write_atomic(path, text.value()); !written.ok()) {
    return raw_error("raw write: cannot write " + path.generic_string() + ": " + written.error().text);
  }
  return diag::Done{};
}

// ---- xschem-compat ON: the SCHEM-SIM-01/-08 formats (M9 R10, R7-GOLDEN-3) --------------------

namespace {

// `%.16g` (`raw values`) or `%.8g` (`raw value`).
std::string printed(double value, bool full) {
  std::array<char, 64> buffer{};
  const int n = full ? std::snprintf(buffer.data(), buffer.size(), "%.16g", value)
                     : std::snprintf(buffer.data(), buffer.size(), "%.8g", value);
  return n > 0 ? std::string{buffer.data(), static_cast<std::size_t>(std::min<int>(n, 63))} : std::string{};
}

// One dataset per plot: dataset 0 is every point; -1 too where `all` allows it.
bool whole_plot(std::optional<std::string_view> dataset, bool all) {
  if (!dataset || *dataset == "0") return true;
  return all && *dataset == "-1";
}

const sim::Vector* xschem_vector(const RawResults& raw, std::string_view name) {
  const auto index = vector_index(raw.plot, name);
  return index ? &raw.plot.vectors[*index] : nullptr;
}

Result xschem_points(const RawResults& raw, Args args) {
  if (args.size() > 2) return wrong_args("points");
  if (!whole_plot(arg(args, 1), false)) return cmd::Value{std::string{}};
  return cmd::Value{static_cast<std::int64_t>(point_count(raw.plot))};
}

Result xschem_values(const RawResults& raw, Args args) {
  if (args.size() < 2 || args.size() > 3) return wrong_args("values");
  const sim::Vector* vector = xschem_vector(raw, args[1]);
  if (vector == nullptr || !whole_plot(arg(args, 2), true)) return cmd::Value{std::string{}};
  std::string text;
  for (const double v : vector->real) text += printed(v, true) + ' ';
  return cmd::Value{std::move(text)};
}

Result xschem_value(const RawResults& raw, Args args) {
  if (args.size() < 3 || args.size() > 4) return wrong_args("value");
  const sim::Vector* vector = xschem_vector(raw, args[1]);
  if (vector == nullptr) return cmd::Value{std::string{}};
  const auto point = parse_index(args[2]);
  if (!whole_plot(arg(args, 3), false) || !point || *point >= vector->real.size()) return cmd::Value{std::string{"0"}};
  return cmd::Value{printed(vector->real[*point], false)};
}

Result xschem_query(const std::optional<RawResults>& loaded, Args args, const RawFormats& formats) {
  static constexpr std::array<std::string_view, 10> kQueries{"loaded", "rawfile", "sim_type", "vars",  "datasets",
                                                             "list",   "points",  "values",   "value", "index"};
  const std::string_view what = args.front();
  if (std::find(kQueries.begin(), kQueries.end(), what) == kQueries.end()) return raw_error("Wrong command");
  if (what == "loaded") {
    if (args.size() != 1) return wrong_args(what);
    return cmd::Value{loaded ? formats.loaded : formats.not_loaded};
  }
  if (!loaded) return raw_error("No raw file loaded");
  if (what == "datasets") return args.size() == 1 ? Result{cmd::Value{1}} : Result{wrong_args(what)};
  if (auto value = simple_query(*loaded, what, formats)) {
    if (args.size() != 1) return wrong_args(what);
    return *value;
  }
  if (what == "points") return xschem_points(*loaded, args);
  if (what == "values") return xschem_values(*loaded, args);
  if (what == "value") return xschem_value(*loaded, args);
  return query_index(loaded, args);
}

}  // namespace

std::string raw_load_lines(const RawResults& loaded, const RawFormats& formats) {
  if (!formats.xschem_texts) return {};
  const std::size_t datasets = point_count(loaded.plot) == 0 ? 0 : 1;
  return "Raw file data read: " + loaded.rawfile + "\npoints=" + std::to_string(point_count(loaded.plot)) +
         ", vars=" + std::to_string(loaded.plot.vectors.size()) + ", datasets=" + std::to_string(datasets) +
         " sim_type=" + raw_sim_type(loaded.plot) + "\n";
}

RawFormats raw_formats(bool xschem_compat) {
  // R7-GOLDEN-3 (approved 2026-12-02, M9 R10): ON copies the captures' formats.
  RawFormats formats;
  formats.xschem_texts = xschem_compat;
  return formats;
}

diag::Outcome<cmd::Value> raw_query(const std::optional<RawResults>& loaded, Args args, const RawFormats& formats) {
  if (args.empty()) return diag::make(kUsageCode, "xschem raw: a query is required");
  if (formats.xschem_texts) return xschem_query(loaded, args, formats);
  const std::string_view what = args.front();
  if (auto value = loaded ? simple_query(*loaded, what, formats) : empty_query(what, formats)) {
    if (args.size() != 1) return wrong_args(what);
    return *value;
  }
  if (what == "value") return query_value(loaded, args);
  if (what == "values") return query_values(loaded, args);
  if (what == "points") return query_points(loaded, args);
  if (what == "index") return query_index(loaded, args);
  return diag::make(kUsageCode, "xschem raw: unknown query \"" + std::string{what} + "\"");
}

}  // namespace hefesto::schem
