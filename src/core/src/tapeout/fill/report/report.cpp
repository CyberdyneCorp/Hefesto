// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Density reports (design D11; Q-TAPEOUT-50, Q-TAPEOUT-78):
// - JSON `hefesto.density/1`: fixed key order, windows y then x, every value
//   rounded to three decimals with the raw value beside it as the shortest
//   decimal that reads back to the same double (deterministic,
//   capability hefesto-output-determinism);
// - the table, for people;
// - for check-density rule sets, check_density.py's text: the script's
//   first line, the data lines Magic prints for it (XTILES ... and the
//   per-tile coverage values as Python prints a float), Magic's exit line
//   and the report part byte for byte (open_pdks c6df28c1
//   sky130/custom/scripts/check_density.py:270-860, Apache-2.0,
//   THIRD_PARTY_NOTICES.md). Magic's own console lines (banner, start-up
//   messages) are not reproduced; the density-text comparator compares them
//   as a multiset (Q-TAPEOUT-78).
// Files are written atomically through platform::FileSystem.
//
// Owner: REPORT.

#include "hefesto/tapeout/fill/report/report.hpp"

#include <array>
#include <charconv>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tapeout/fill/density/stepped.hpp"

namespace hefesto::tapeout::fill {

namespace {

std::string fixed3(double v) {
  std::array<char, 48> buf{};
  std::snprintf(buf.data(), buf.size(), "%.3f", v);
  return buf.data();
}

}  // namespace

std::string json_quote(std::string_view s) {
  std::string out = "\"";
  for (const char c : s) {
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if (static_cast<unsigned char>(c) < 0x20) {
      std::array<char, 8> buf{};
      std::snprintf(buf.data(), buf.size(), "\\u%04x", static_cast<unsigned>(static_cast<unsigned char>(c)));
      out += buf.data();
    } else {
      out += c;
    }
  }
  return out + "\"";
}

namespace {

std::string json_string(std::string_view s) { return json_quote(s); }

// A JSON number: finite values only (NaN and infinities become null).
std::string json_number(double v) { return std::isfinite(v) ? python_repr(v) : std::string{"null"}; }

std::string scope_name(RuleScope scope) {
  switch (scope) {
    case RuleScope::window:
      return "window";
    case RuleScope::region:
      return "region";
    case RuleScope::global:
      break;
  }
  return "global";
}

// One object written key by key in the order given.
class JsonObject {
 public:
  explicit JsonObject(std::string indent) : indent_(std::move(indent)) {}
  JsonObject& raw(std::string_view key, const std::string& value) {
    body_ += (body_.empty() ? "" : ",\n") + indent_ + "  " + json_string(key) + ": " + value;
    return *this;
  }
  JsonObject& str(std::string_view key, std::string_view value) { return raw(key, json_string(value)); }
  JsonObject& boolean(std::string_view key, bool value) { return raw(key, value ? "true" : "false"); }
  JsonObject& value(std::string_view key, double v) {
    raw(key, std::isfinite(v) ? fixed3(v) : std::string{"null"});
    return raw(std::string{key} + "_raw", json_number(v));
  }
  JsonObject& optional(std::string_view key, const std::optional<double>& v) {
    return v ? value(key, *v) : *this;
  }
  [[nodiscard]] std::string done() const { return "{\n" + body_ + "\n" + indent_ + "}"; }

 private:
  std::string indent_;
  std::string body_;
};

std::string json_list(const std::vector<std::string>& items, const std::string& indent) {
  if (items.empty()) {
    return "[]";
  }
  std::string out = "[\n";
  for (std::size_t i = 0; i < items.size(); ++i) {
    out += indent + "  " + items[i] + (i + 1 < items.size() ? ",\n" : "\n");
  }
  return out + indent + "]";
}

std::string um_pair(double a, double b) { return "[" + json_number(a) + ", " + json_number(b) + "]"; }

std::string window_json(const DensityWindow& w, double um, const std::string& indent) {
  JsonObject o(indent);
  o.raw("origin", um_pair(w.window.x0 * um, w.window.y0 * um));
  o.raw("size", um_pair(static_cast<double>(w.window.width()) * um, static_cast<double>(w.window.height()) * um));
  o.value("value", w.value);
  o.optional("reference", w.reference);
  o.optional("true_window", w.true_window);
  if (w.reference) {
    o.boolean("differs", w.differs);
  }
  o.boolean("pass", w.pass);
  return o.done();
}

std::string diagnostic_json(const diag::Diagnostic& d, const std::string& indent) {
  JsonObject o(indent);
  o.str("code", d.code);
  o.str("severity", diag::severity_name(d.severity));
  o.str("message", d.text);
  return o.done();
}

std::string rule_json(const RuleResult& r, double um, const std::string& indent) {
  JsonObject o(indent);
  o.str("id", r.rule_id);
  o.str("layer", r.layer);
  o.str("scope", scope_name(r.scope));
  if (r.min) {
    o.raw("min", json_number(*r.min));
  }
  if (r.max) {
    o.raw("max", json_number(*r.max));
  }
  o.str("label", r.native_not_signoff ? "native (not sign-off)" : "exact");
  if (r.exclusive) {
    o.boolean("exclusive", true);
  }
  o.boolean("checked", r.checked);
  o.boolean("blocking", r.blocking);
  o.optional("value", r.global_value);
  o.optional("true_window", r.global_true_window);
  o.optional("unmerged", r.unmerged_value);
  if (r.checked) {
    o.boolean("pass", r.pass);
  } else {
    o.str("result", "not measured");  // no verdict: never a `pass` (Q-TAPEOUT-248)
  }
  if (r.stopped) {
    o.raw("stopped", diagnostic_json(*r.stopped, indent + "  "));
  }
  if (r.scope == RuleScope::window) {
    std::vector<std::string> windows;
    windows.reserve(r.windows.size());
    for (const DensityWindow& w : r.windows) {
      windows.push_back(window_json(w, um, indent + "    "));
    }
    o.raw("windows", json_list(windows, indent + "  "));
  }
  return o.done();
}

std::string bound_text(const std::optional<double>& v) { return v ? fixed3(*v) : std::string{"-"}; }

std::string padded(std::string s, std::size_t width) {
  if (s.size() < width) {
    s.append(width - s.size(), ' ');
  }
  return s;
}

std::string table_result(const RuleResult& r) {
  if (!r.checked) {
    return "not measured (region rule)";
  }
  if (r.stopped) {
    return "stopped: " + r.stopped->code;
  }
  std::string out = r.pass ? "pass" : "FAIL";
  if (r.scope == RuleScope::window) {
    std::size_t failing = 0;
    for (const DensityWindow& w : r.windows) {
      failing += w.pass ? 0 : 1;
    }
    out += " (" + std::to_string(r.windows.size()) + " windows, " + std::to_string(failing) + " failing)";
  }
  if (!r.blocking) {
    out += " informational";
  }
  return out;
}

std::string table_value(const RuleResult& r) {
  if (r.global_value) {
    return fixed3(*r.global_value);
  }
  if (r.windows.empty()) {
    return "-";
  }
  double lo = r.windows.front().value;
  double hi = lo;
  for (const DensityWindow& w : r.windows) {
    lo = std::min(lo, w.value);
    hi = std::max(hi, w.value);
  }
  return fixed3(lo) + ".." + fixed3(hi);
}

// ---- check_density.py's text -------------------------------------------------

/// The name check_density.py's Tcl prints per tile (`LI1`, not `LI`).
std::string_view tile_name(std::size_t layer) {
  return layer == 2 ? std::string_view{"LI1"} : stepped_layers()[layer].name;
}

void run_part(const SteppedResult& r, std::string& out) {
  out += "XTILES: " + std::to_string(r.shape.xtiles) + "\n";
  out += "YTILES: " + std::to_string(r.shape.ytiles) + "\n";
  out += "XFRAC: " + python_repr(r.shape.xfrac) + "\n";
  out += "YFRAC: " + python_repr(r.shape.yfrac) + "\n";
  out += "CIF output style is now \"density\"\n";
  for (std::int64_t y = 0; y < r.shape.ytiles; ++y) {
    for (std::int64_t x = 0; x < r.shape.xtiles; ++x) {
      out += "Density results for tile x=" + std::to_string(x) + " y=" + std::to_string(y) + "\n";
      const auto index = static_cast<std::size_t>(y * r.shape.xtiles + x);
      for (std::size_t l = 0; l < kSteppedLayerCount && index < r.tiles.size(); ++l) {
        out += std::string{tile_name(l)} + ": " + python_repr(r.tiles[index].reference[l]) + "\n";
      }
    }
  }
}

void windows_part(const SteppedResult& r, std::size_t l, std::string& out) {
  const SteppedLayer& layer = r.bounds.window[l];
  out += "\n" + std::string{stepped_layers()[l].name} + " Density:\n";
  const SteppedWindows& windows = r.layers[l].windows;
  for (std::size_t i = 0; i < windows.size(); ++i) {
    const SteppedWindow w = windows[i];
    out += "Tile (" + std::to_string(w.x) + ", " + std::to_string(w.y) + "):   " + fixed3(w.reference) + "\n";
    const std::string error = stepped_error_line(layer, w.check);
    if (!error.empty()) {
      out += error + "\n";
    }
  }
}

void global_part(const SteppedResult& r, std::size_t l, std::string& out) {
  const SteppedGlobal& g = r.layers[l].global;
  out += "\n" + std::string{stepped_layers()[l].name} + " Density: " + fixed3(g.reference) + "\n";
  const std::string error = stepped_error_line(r.bounds.global[l], g.check);
  if (!error.empty()) {
    out += error + "\n";
  }
}

}  // namespace

std::string python_repr(double v) {
  if (std::isnan(v)) {
    return "nan";
  }
  if (std::isinf(v)) {
    return v < 0 ? "-inf" : "inf";
  }
  std::array<char, 64> buf{};
  const auto res = std::to_chars(buf.data(), buf.data() + buf.size(), v, std::chars_format::scientific);
  const std::string_view sci(buf.data(), static_cast<std::size_t>(res.ptr - buf.data()));
  const bool negative = sci.front() == '-';
  const std::size_t e = sci.find('e');
  std::string digits;
  for (const char c : sci.substr(negative ? 1 : 0, e - (negative ? 1 : 0))) {
    if (c != '.') {
      digits += c;
    }
  }
  const int exponent = std::atoi(std::string{sci.substr(e + 1)}.c_str());
  std::string out = negative ? "-" : "";
  if (exponent < -4 || exponent >= 16) {
    std::array<char, 16> exp{};  // "e-" plus up to 10 digits: GCC -Wformat-truncation sizes it for any int
    std::snprintf(exp.data(), exp.size(), "e%c%02d", exponent < 0 ? '-' : '+', std::abs(exponent));
    return out + digits.substr(0, 1) + (digits.size() > 1 ? "." + digits.substr(1) : "") + exp.data();
  }
  if (exponent < 0) {
    return out + "0." + std::string(static_cast<std::size_t>(-exponent - 1), '0') + digits;
  }
  const auto whole = static_cast<std::size_t>(exponent) + 1;
  if (digits.size() <= whole) {
    return out + digits + std::string(whole - digits.size(), '0') + ".0";
  }
  return out + digits.substr(0, whole) + "." + digits.substr(whole);
}

std::string unmeasured_rules(const DensityReport& report) {
  std::string out;
  for (const RuleResult& r : report.rules) {
    if (!r.checked) {
      out += (out.empty() ? "" : ", ") + r.rule_id;
    }
  }
  return out;
}

std::string to_json(const DensityReport& report) {
  JsonObject o("");
  o.str("schema", kDensitySchema);
  o.str("pdk", report.pdk);
  o.str("version", report.version);
  o.str("rule_set", report.rule_set);
  o.str("rule_set_origin", report.rule_set_origin);
  o.str("boundary_source", report.boundary_source);
  const double um = report.um_per_unit;
  o.raw("boundary", "[" + json_number(report.boundary.x0 * um) + ", " + json_number(report.boundary.y0 * um) + ", " +
                        json_number(report.boundary.x1 * um) + ", " + json_number(report.boundary.y1 * um) + "]");
  o.boolean("pass", report.pass);
  std::vector<std::string> notes;
  for (const diag::Diagnostic& d : report.notes) {
    notes.push_back(diagnostic_json(d, "    "));
  }
  o.raw("notes", json_list(notes, "  "));
  std::vector<std::string> rules;
  for (const RuleResult& r : report.rules) {
    rules.push_back(rule_json(r, um, "    "));
  }
  o.raw("rules", json_list(rules, "  "));
  return o.done() + "\n";
}

std::string to_table(const DensityReport& report) {
  const double um = report.um_per_unit;
  std::string out = "Density report: rule set " + report.rule_set + " (" + report.rule_set_origin + "), PDK " +
                    report.pdk + "\n";
  out += "Boundary: " + report.boundary_source + " (" + fixed3(report.boundary.x0 * um) + " " +
         fixed3(report.boundary.y0 * um) + " " + fixed3(report.boundary.x1 * um) + " " +
         fixed3(report.boundary.y1 * um) + " um)\n\n";
  out += padded("rule", 14) + padded("scope", 8) + padded("value", 14) + padded("min", 7) + padded("max", 7) +
         "result\n";
  for (const RuleResult& r : report.rules) {
    out += padded(r.rule_id, 14) + padded(scope_name(r.scope), 8) + padded(table_value(r), 14) +
           padded(bound_text(r.min), 7) + padded(bound_text(r.max), 7) + table_result(r) +
           (r.native_not_signoff ? "  native (not sign-off)" : "") + "\n";
  }
  for (const diag::Diagnostic& d : report.notes) {
    out += d.code + ": " + d.text + "\n";
  }
  const std::string unmeasured = unmeasured_rules(report);
  out += std::string{"\nVerdict: "} + (report.pass ? "PASS" : "FAIL") +
         (unmeasured.empty() ? "" : " of the measured rules; not measured: " + unmeasured) + "\n";
  return out;
}

std::string to_reference_text(const DensityReport& report) {
  if (report.stepped == nullptr) {
    return {};
  }
  const SteppedResult& r = *report.stepped;
  std::string out = "Running density checks on file " + report.layout_file + "\n\n";
  if (!r.fixed_bbox) {
    out += "Property name \"FIXED_BBOX\" is not defined\n";
  }
  run_part(r, out);
  out += "Magic exited with status 0\n";
  if (r.too_small) {  // the script's size check runs after Magic (Q-TAPEOUT-247)
    return out + too_small_error().text + "\n";
  }
  out += "\n";
  out += "Stepped area density results (total tiles = " + std::to_string(r.shape.window_count()) + "):\n";
  out += "Side adjustment = " + fixed3(r.shape.xfrac) + "\n";
  out += "Top adjustment = " + fixed3(r.shape.yfrac) + "\n";
  for (std::size_t l = 0; l < kSteppedLayerCount; ++l) {
    windows_part(r, l, out);
  }
  out += "\nWhole-chip (global) density results:\n";
  for (std::size_t l = 0; l < kSteppedLayerCount; ++l) {
    global_part(r, l, out);
  }
  out += "\nDone!\n";
  return out;
}

diag::Status write_reports(const DensityReport& report, const ReportPaths& paths) {
  platform::LocalFileSystem local;
  platform::FileSystem& fs = paths.fs != nullptr ? *paths.fs : local;
  const diag::Status dir = fs.create_directories(paths.directory);
  if (!dir.ok()) {
    return diag::make(codes::kDensityWrite, "Cannot create the density report directory " + paths.directory.string() +
                                             ": " + dir.error().text);
  }
  const std::string base = paths.top.empty() ? std::string{"density"} : paths.top;
  std::vector<std::pair<std::string, std::string>> files;
  if (report.stepped == nullptr || !report.stepped->too_small) {  // a too-small run writes its log only
    files = {{base + ".json", to_json(report)}, {base + ".txt", to_table(report)}};
  }
  if (report.stepped != nullptr) {
    files.emplace_back(base + ".check_density.log", to_reference_text(report));
  }
  for (const auto& [name, text] : files) {
    const diag::Status written = fs.write_atomic(paths.directory / name, text);
    if (!written.ok()) {
      return diag::make(codes::kDensityWrite,
                        "Cannot write " + (paths.directory / name).string() + ": " + written.error().text);
    }
  }
  return diag::Done{};
}

}  // namespace hefesto::tapeout::fill
