// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Embedded graphs (hefesto/schem/sim/graph.hpp).
//
// Added in M9 R7 (SCHEMSIM, task 16.2). Owner: SCHEMSIM.

#include "hefesto/schem/sim/graph.hpp"

#include <charconv>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <utility>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/schem/file/properties.hpp"
#include "schem/sim/text.hpp"

namespace hefesto::schem {

namespace {

constexpr int kGraphLayer = 2;
constexpr int kDefaultColor = 4;

bool is_separator(char c) noexcept {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

std::optional<double> number(std::string_view props, std::string_view key) {
  const auto text = get_token(props, key);
  if (!text || text->empty()) return std::nullopt;
  char* end = nullptr;
  const double value = std::strtod(text->c_str(), &end);
  if (end == text->c_str()) return std::nullopt;
  return value;
}

int integer(std::string_view props, std::string_view key, int fallback) {
  const auto value = number(props, key);
  // A crafted value (inf, nan, 1e300) must not reach an out-of-range cast.
  const bool in_range = value && std::isfinite(*value) &&
                        *value >= static_cast<double>(std::numeric_limits<int>::min()) &&
                        *value <= static_cast<double>(std::numeric_limits<int>::max());
  return in_range ? static_cast<int>(*value) : fallback;
}

bool flag(std::string_view props, std::string_view key) {
  const auto value = get_token(props, key);
  return value && is_true(*value);
}

std::vector<int> colors(std::string_view props) {
  std::vector<int> out;
  // The token's text must outlive the loop: words() views into it.
  const std::string text = get_token(props, "color").value_or(std::string{});
  for (const std::string_view word : sim_text::words(text)) {
    int value = 0;
    const auto [end, ec] = std::from_chars(word.data(), word.data() + word.size(), value);
    if (ec == std::errc{} && end == word.data() + word.size()) out.push_back(value);
  }
  return out;
}

// The file name of a results name (a path or a bare name).
std::string file_name(std::string_view name) {
  return platform::Path{std::string{name}}.filename().generic_string();
}

bool matches_results(const GraphModel& graph, const RawResults& loaded) {
  if (!graph.sim_type.empty() && sim_text::lower(graph.sim_type) != raw_sim_type(loaded.plot)) return false;
  return graph.rawfile.empty() || file_name(graph.rawfile) == file_name(loaded.rawfile);
}

// The points [first, last) of the graph's dataset; empty when it is out of
// range.
std::pair<std::size_t, std::size_t> dataset_points(const RawResults& loaded, int dataset) {
  const std::size_t total = loaded.plot.vectors.empty() ? 0 : loaded.plot.vectors.front().real.size();
  if (dataset < 0) return {0, total};
  const auto n = static_cast<std::size_t>(dataset);
  if (n >= loaded.dataset_starts.size()) return {0, 0};
  const std::size_t last = n + 1 < loaded.dataset_starts.size() ? loaded.dataset_starts[n + 1] : total;
  return {loaded.dataset_starts[n], last};
}

void fill_trace(GraphTrace& trace, const RawResults& loaded, std::pair<std::size_t, std::size_t> points) {
  const auto index = raw_vector_index(loaded.plot, trace.expr);
  if (!index || loaded.plot.vectors.empty()) return;
  trace.found = true;
  const std::vector<double>& scale = loaded.plot.vectors.front().real;
  const std::vector<double>& values = loaded.plot.vectors[*index].real;
  for (std::size_t i = points.first; i < points.second && i < values.size() && i < scale.size(); ++i) {
    trace.x.push_back(scale[i]);
    trace.y.push_back(values[i]);
  }
}

GraphTrace make_trace(std::string_view entry, int color) {
  GraphTrace trace;
  trace.color = color;
  const std::size_t semicolon = entry.find(';');
  trace.expr = std::string{sim_text::trim(semicolon == std::string_view::npos ? entry : entry.substr(semicolon + 1))};
  trace.label = semicolon == std::string_view::npos ? trace.expr : std::string{entry.substr(0, semicolon)};
  return trace;
}

}  // namespace

bool is_graph_box(int layer, std::string_view props) {
  if (layer != kGraphLayer) return false;
  const auto flags = get_token(props, "flags");
  return flags && flags->find("graph") != std::string::npos;
}

std::vector<std::string> graph_nodes(std::string_view node) {
  std::vector<std::string> out;
  std::size_t at = 0;
  while (at < node.size()) {
    if (is_separator(node[at])) {
      ++at;
      continue;
    }
    if (node[at] == '"') {
      const std::size_t close = node.find('"', at + 1);
      const std::size_t end = close == std::string_view::npos ? node.size() : close;
      out.emplace_back(node.substr(at + 1, end - at - 1));
      at = end + 1;
      continue;
    }
    std::size_t end = at;
    while (end < node.size() && !is_separator(node[end])) ++end;
    out.emplace_back(node.substr(at, end - at));
    at = end;
  }
  return out;
}

GraphModel graph_model(std::string_view props, const RawResults* loaded) {
  GraphModel graph;
  graph.sim_type = get_token(props, "sim_type").value_or(std::string{});
  graph.rawfile = get_token(props, "rawfile").value_or(std::string{});
  graph.autoload = flag(props, "autoload");
  graph.dataset = integer(props, "dataset", -1);
  graph.x1 = number(props, "x1");
  graph.x2 = number(props, "x2");
  graph.y1 = number(props, "y1");
  graph.y2 = number(props, "y2");
  graph.logx = flag(props, "logx");
  graph.logy = flag(props, "logy");
  graph.unitx = get_token(props, "unitx").value_or(std::string{});
  graph.unity = get_token(props, "unity").value_or(std::string{});
  const std::vector<int> layers = colors(props);
  int color = kDefaultColor;
  const std::vector<std::string> nodes = graph_nodes(get_token(props, "node").value_or(std::string{}));
  for (std::size_t i = 0; i < nodes.size(); ++i) {
    if (i < layers.size()) color = layers[i];
    graph.traces.push_back(make_trace(nodes[i], color));
  }
  graph.shows_results = loaded != nullptr && matches_results(graph, *loaded);
  if (!graph.shows_results) return graph;
  const auto points = dataset_points(*loaded, graph.dataset);
  for (GraphTrace& trace : graph.traces) fill_trace(trace, *loaded, points);
  return graph;
}

}  // namespace hefesto::schem
