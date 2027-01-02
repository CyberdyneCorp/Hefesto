// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The reader of a run's CSV files (vis/run_files.hpp).
//
// Owner: VIS.

#include "hefesto/reliability/vis/run_files.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <set>
#include <span>
#include <tuple>
#include <utility>

#include "hefesto/reliability/codes.hpp"
#include "hefesto/reliability/store/format.hpp"

namespace hefesto::reliability {

namespace {

using Fields = std::span<const std::string_view>;

/// A row is refused above this length; a file is read up to the row limit
/// times it.
constexpr std::size_t kMaxRowBytes = 1024;

diag::Diagnostic unreadable(std::string_view file, std::size_t line, const std::string& why) {
  return diag::make_native(codes::kVisUnreadable, std::string{file} + " line " + std::to_string(line) + ": " + why);
}

/// Splits `line` at commas into `out`; the number of fields (one more than
/// `out` holds when there are more).
template <std::size_t N>
std::size_t split(std::string_view line, std::array<std::string_view, N>& out) {
  std::size_t count = 0;
  while (count < N) {
    const std::size_t comma = line.find(',');
    out[count++] = line.substr(0, comma);
    if (comma == std::string_view::npos) {
      return count;
    }
    line.remove_prefix(comma + 1);
  }
  return N + 1;
}

/// The next line of `text` without its line end.
std::string_view take_line(std::string_view& text) {
  const std::size_t nl = text.find('\n');
  std::string_view line = text.substr(0, nl);
  text.remove_prefix(nl == std::string_view::npos ? text.size() : nl + 1);
  if (!line.empty() && line.back() == '\r') {
    line.remove_suffix(1);
  }
  return line;
}

/// Reads the `N`-column file `name` with header `header`; `read(fields,
/// row)` is false for a malformed row.
template <std::size_t N, typename Row, typename Read>
diag::Outcome<Rows<Row>> parse_rows(std::string_view text, std::string_view name, std::string_view header,
                                    const Limits& limits, const Read& read) {
  if (take_line(text) != header) {
    return unreadable(name, 1, "expected the header `" + std::string{header} + "`");
  }
  Rows<Row> out;
  std::size_t line_no = 1;
  while (!text.empty()) {
    const std::string_view line = take_line(text);
    ++line_no;
    if (line.empty()) {
      continue;
    }
    if (out.rows.size() == limits.run_file_rows) {
      out.truncated = true;
      break;
    }
    std::array<std::string_view, N> fields;
    Row row;
    if (line.size() > kMaxRowBytes || split(line, fields) != N || !read(Fields{fields}, row)) {
      return unreadable(name, line_no, "malformed row");
    }
    out.rows.push_back(std::move(row));
  }
  return out;
}

bool number(std::string_view text, double& out) {
  const auto value = parse_double(text);
  out = value.value_or(0.0);
  return value.has_value();
}

/// An optional number: empty gives nullopt; false when it is malformed.
bool optional_number(std::string_view text, std::optional<double>& out) {
  out = parse_double(text);
  return out.has_value() || text.empty();
}

bool kind(std::string_view text, bool& cut) {
  cut = text == "cut";
  return cut || text == "wire";
}

bool rect(Fields f, RectUm& out) {
  return number(f[0], out.x1) && number(f[1], out.y1) && number(f[2], out.x2) && number(f[3], out.y2);
}

bool read_node(Fields f, NodeRow& r) {
  r.net = f[0];
  r.node = f[1];
  r.layer = f[4];
  return number(f[2], r.x_um) && number(f[3], r.y_um) && number(f[5], r.drop_v) && number(f[6], r.time_s);
}

bool read_device(Fields f, DeviceRow& r) {
  r.net = f[0];
  r.device = f[1];
  r.node = f[2];
  r.violation = f[5] == "1";
  const bool floating = f[3] == "nan" || f[3] == "-inf";
  return (floating || (optional_number(f[3], r.drop_v) && r.drop_v)) && number(f[4], r.budget_v) &&
         (r.violation || f[5] == "0");
}

bool read_geometry(Fields f, GeometryRow& r) {
  r.net = f[0];
  r.item = f[1];
  r.layer = f[3];
  r.node_a = f[8];
  r.node_b = f[9];
  return kind(f[2], r.cut) && rect(f.subspan(4, 4), r.rect);
}

bool read_branch(Fields f, BranchRow& r) {
  r.net = f[0];
  r.item = f[1];
  return number(f[2], r.current_a);
}

/// One sample of a series file.
struct SeriesRow {
  std::string_view net;
  bool node = false;
  std::string_view name;
  double t = 0.0;
  double value = 0.0;
};

bool read_sample(Fields f, SeriesRow& r) {
  r.net = f[0];
  r.node = f[1] == "node";
  r.name = f[2];
  return (r.node || f[1] == "item") && number(f[3], r.t) && number(f[4], r.value);
}

bool same_series(const StoredSeries& s, const SeriesRow& r) {
  return s.node == r.node && s.name == r.name && s.net == r.net;
}

/// An `inf` ratio (a zero limit) is the largest double.
bool ratio(std::string_view text, std::optional<double>& out) {
  if (text == "inf") {
    out = std::numeric_limits<double>::max();
    return true;
  }
  return optional_number(text, out);
}

bool known_status(std::string_view s) {
  return s == "pass" || s == "warn" || s == "fail" || s == "unchecked";
}

bool read_em_values(Fields f, EmRow& r) {
  const bool numbers = optional_number(f[8], r.width_um) && optional_number(f[9], r.cuts) &&
                       optional_number(f[12], r.value_ma) && optional_number(f[13], r.limit_ma) &&
                       ratio(f[14], r.ratio) && optional_number(f[17], r.temp_c);
  const bool checked = r.status != "unchecked";
  return numbers && (!checked || (r.value_ma && r.limit_ma && r.ratio));
}

bool read_em(Fields f, EmRow& r) {
  r.net = f[0];
  r.item = f[1];
  r.layer = f[3];
  r.direction = f[10];
  r.metric = f[11];
  r.status = f[15];
  r.rule_id = f[16];
  r.source = f[18];
  if (!kind(f[2], r.cut) || !rect(f.subspan(4, 4), r.rect)) {
    return false;
  }
  r.has_rect = r.rect.x1 != r.rect.x2 || r.rect.y1 != r.rect.y2;
  return known_status(r.status) && read_em_values(f, r);
}

/// One file of the run folder. The first `run_file_rows` rows always fit in
/// the bytes read (a row is at most kMaxRowBytes long).
diag::Outcome<std::string> read_file(platform::FileSystem& files, const platform::Path& path, const Limits& limits) {
  const std::size_t cap = (limits.run_file_rows + 2) * kMaxRowBytes;
  auto text = files.read_at_most(path, cap);
  if (!text.ok()) {
    return diag::make_native(codes::kVisUnreadable, "cannot read " + path.generic_string());
  }
  return text;
}

/// What run.json says about the files of Q-RELIABILITY-41.
bool declares(const StoredRun& run, const char* key) {
  const nlohmann::json value = run.run.value(key, nlohmann::json(false));
  const nlohmann::json stored = value.is_object() ? value.value("stored", nlohmann::json(false)) : value;
  return stored.is_boolean() && stored.get<bool>();
}

template <typename Row, typename Parse>
diag::Status load(platform::FileSystem& files, RunData& data, const char* name, const Limits& limits,
                  diag::DiagnosticSink& sink, std::vector<Row>& into, const Parse& parse) {
  const platform::Path path = data.run.folder / name;
  auto text = read_file(files, path, limits);
  if (!text.ok()) {
    return text.error();
  }
  auto rows = parse(text.value(), limits);
  if (!rows.ok()) {
    return diag::make_native(codes::kVisUnreadable, "run " + data.run.id + ": " + rows.error().text);
  }
  if (rows.value().truncated) {
    data.truncated = true;
    sink.emit(diag::make_native(codes::kLimitRunFile, path.generic_string() + " has more than " +
                                                          std::to_string(limits.run_file_rows) +
                                                          " rows; the views show the first ones"));
  }
  into = std::move(rows.value().rows);
  return diag::Done{};
}

/// A file run.json must declare to be there; `into` stays nullopt otherwise.
template <typename Row, typename Parse>
diag::Status load_declared(platform::FileSystem& files, RunData& data, const char* key, const char* name,
                           const Limits& limits, diag::DiagnosticSink& sink, std::optional<std::vector<Row>>& into,
                           const Parse& parse) {
  into.reset();
  if (!declares(data.run, key)) {
    return diag::Done{};
  }
  std::vector<Row> rows;
  if (diag::Status st = load(files, data, name, limits, sink, rows, parse); !st.ok()) {
    return st;
  }
  into = std::move(rows);
  return diag::Done{};
}

}  // namespace

diag::Outcome<Rows<BranchRow>> parse_branches_csv(std::string_view text, const Limits& limits) {
  return parse_rows<3, BranchRow>(text, "irdrop-branches.csv", "net,item,current_A", limits, read_branch);
}

diag::Outcome<Rows<StoredSeries>> parse_series_csv(std::string_view text, const Limits& limits) {
  constexpr std::string_view kName = "series file";
  auto rows = parse_rows<5, SeriesRow>(text, kName, "net,kind,name,time_s,value", limits, read_sample);
  if (!rows.ok()) {
    return rows.error();
  }
  Rows<StoredSeries> out;
  out.truncated = rows.value().truncated;
  std::set<std::tuple<std::string_view, bool, std::string_view>> seen;
  for (const SeriesRow& r : rows.value().rows) {
    if (out.rows.empty() || !same_series(out.rows.back(), r)) {
      if (!seen.emplace(r.net, r.node, r.name).second) {
        return diag::make_native(codes::kVisUnreadable, std::string{kName} + ": the samples of " + std::string{r.net} +
                                                            " " + std::string{r.name} + " are not together");
      }
      out.rows.push_back(StoredSeries{std::string{r.net}, r.node, std::string{r.name}, {}});
    }
    Waveform& w = out.rows.back().values;
    if (!w.t.empty() && r.t < w.t.back()) {
      return diag::make_native(codes::kVisUnreadable, std::string{kName} + ": the samples of " + std::string{r.net} +
                                                          " " + std::string{r.name} + " go back in time");
    }
    w.t.push_back(r.t);
    w.i.push_back(r.value);
  }
  return out;
}

diag::Status load_currents(platform::FileSystem& files, RunData& data, diag::DiagnosticSink& sink,
                           const Limits& limits) {
  const bool em = data.run.kind == RunKind::em;
  if (!em) {
    if (diag::Status st = load_declared(files, data, "branchCurrents", "irdrop-branches.csv", limits, sink,
                                        data.branches, parse_branches_csv);
        !st.ok()) {
      return st;
    }
  }
  return load_declared(files, data, "series", em ? "em-series.csv" : "irdrop-series.csv", limits, sink, data.series,
                       parse_series_csv);
}

diag::Outcome<Rows<NodeRow>> parse_nodes_csv(std::string_view text, const Limits& limits) {
  return parse_rows<7, NodeRow>(text, "irdrop-nodes.csv", "net,node,x_um,y_um,layer,drop_V,time_s", limits, read_node);
}

diag::Outcome<Rows<DeviceRow>> parse_devices_csv(std::string_view text, const Limits& limits) {
  return parse_rows<6, DeviceRow>(text, "irdrop-devices.csv", "net,device,node,drop_V,budget_V,violation", limits,
                                  read_device);
}

diag::Outcome<Rows<GeometryRow>> parse_geometry_csv(std::string_view text, const Limits& limits) {
  return parse_rows<10, GeometryRow>(text, "geometry.csv",
                                     "net,item,kind,layer,x1_um,y1_um,x2_um,y2_um,node_a,node_b", limits,
                                     read_geometry);
}

diag::Outcome<Rows<EmRow>> parse_em_items_csv(std::string_view text, const Limits& limits) {
  return parse_rows<19, EmRow>(text, "em-items.csv",
                               "net,item,kind,layer,x1_um,y1_um,x2_um,y2_um,width_um,cuts,direction,metric,value_mA,"
                               "limit_mA,ratio,status,rule_id,temperature_C,source",
                               limits, read_em);
}

diag::Outcome<RunData> load_run_data(platform::FileSystem& files, StoredRun run, diag::DiagnosticSink& sink,
                                     const Limits& limits) {
  RunData out;
  out.stale = run.stale;
  out.run = std::move(run);
  if (diag::Status st = load(files, out, "geometry.csv", limits, sink, out.geometry, parse_geometry_csv); !st.ok()) {
    return st.error();
  }
  if (diag::Status st = load_currents(files, out, sink, limits); !st.ok()) {
    return st.error();
  }
  if (out.run.kind == RunKind::em) {
    diag::Status st = load(files, out, "em-items.csv", limits, sink, out.em, parse_em_items_csv);
    return st.ok() ? diag::Outcome<RunData>{std::move(out)} : diag::Outcome<RunData>{st.error()};
  }
  if (diag::Status st = load(files, out, "irdrop-nodes.csv", limits, sink, out.nodes, parse_nodes_csv); !st.ok()) {
    return st.error();
  }
  if (diag::Status st = load(files, out, "irdrop-devices.csv", limits, sink, out.devices, parse_devices_csv);
      !st.ok()) {
    return st.error();
  }
  return out;
}

std::string qualifier_of(const StoredRun& run) {
  std::string out = run.estimated ? "estimated" : "";
  if (run.approximate) {
    out += out.empty() ? "approximate" : ", approximate";
  }
  return out;
}

}  // namespace hefesto::reliability
