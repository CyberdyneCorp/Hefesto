// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The MCP Activity panel's model (mcp_activity_model.hpp). Owner: SHELL.

#include "hefesto/shell/mcp_activity_model.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <tuple>
#include <utility>

#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/json/json.hpp"
#include "hefesto/mcp/limits.hpp"
#include "hefesto/mcp/tools/undo_step.hpp"

namespace hefesto::shell::mcp {

namespace {

using hefesto::mcp::Json;
namespace codes = hefesto::mcp::codes;

std::string str(const Json& j, const char* key) {
  const auto it = j.find(key);
  return it != j.end() && it->is_string() ? it->get<std::string>() : std::string{};
}

std::vector<std::string> strings(const Json& j, const char* key) {
  std::vector<std::string> out;
  const auto it = j.find(key);
  if (it == j.end() || !it->is_array()) return out;
  for (const Json& v : *it) {
    if (v.is_string()) out.push_back(v.get<std::string>());
  }
  return out;
}

std::string client_of(const Json& j) {
  const auto it = j.find("client");
  if (it == j.end() || !it->is_object()) return {};
  const std::string name = str(*it, "name");
  const std::string version = str(*it, "version");
  return version.empty() ? name : name + " " + version;
}

/// Top-level members one per line ("key: value"), values as compact JSON.
std::string pretty_arguments(const Json& args) {
  if (!args.is_object()) return hefesto::mcp::write_json(args);
  std::string out;
  for (const auto& [key, value] : args.items()) out += key + ": " + hefesto::mcp::write_json(value) + "\n";
  if (!out.empty()) out.pop_back();
  return out;
}

bool has(const std::vector<std::string>& v, std::string_view s) {
  return std::find(v.begin(), v.end(), s) != v.end();
}

std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return s;
}

/// The (date, rotation) order of an audit file name: `<date>.jsonl` first,
/// then `<date>.1.jsonl`, `<date>.2.jsonl`, ...
std::pair<std::string, long> file_order(const std::string& name) {
  const std::string base = name.substr(0, name.size() - std::string_view{".jsonl"}.size());
  const std::size_t dot = base.find('.');
  if (dot == std::string::npos) return {base, 0};
  return {base.substr(0, dot), std::strtol(base.substr(dot + 1).c_str(), nullptr, 10)};
}

std::vector<platform::Path> audit_files(platform::FileSystem& fs, const platform::Path& folder, std::size_t max) {
  std::vector<platform::Path> files;
  auto listed = fs.list(folder);
  if (!listed.ok()) return files;
  for (const platform::Path& p : listed.value()) {
    const std::string name = p.filename().string();
    if (name.size() > 6 && name.ends_with(".jsonl")) files.push_back(p);
  }
  std::sort(files.begin(), files.end(), [](const platform::Path& a, const platform::Path& b) {
    return file_order(a.filename().string()) < file_order(b.filename().string());
  });
  if (files.size() > max) files.erase(files.begin(), files.end() - static_cast<std::ptrdiff_t>(max));
  return files;
}

/// Adds the records of one file's text; lines over the limit or malformed are counted.
void read_lines(std::string_view text, const McpActivityLimits& limits, ActivityLoad& load) {
  std::size_t start = 0;
  while (start < text.size()) {
    std::size_t end = text.find('\n', start);
    if (end == std::string_view::npos) end = text.size();
    const std::string_view line = text.substr(start, end - start);
    start = end + 1;
    if (line.empty()) continue;
    std::optional<ActivityRecord> r = line.size() <= limits.max_line ? parse_activity_line(line) : std::nullopt;
    if (!r) {
      ++load.skipped_lines;
      continue;
    }
    load.records.push_back(std::move(*r));
  }
}

void keep_newest(ActivityLoad& load, std::size_t max) {
  if (load.records.size() <= max) return;
  load.records.erase(load.records.begin(), load.records.end() - static_cast<std::ptrdiff_t>(max));
  load.capped = true;
}

StatusKind outcome_kind(const ActivityRecord& r) {
  if (r.approval == "denied" || r.approval == "timed out") return StatusKind::warning;
  if (r.outcome == "ok") return StatusKind::success;
  if (r.outcome == "cancelled") return StatusKind::info;
  return StatusKind::error;
}

std::string outcome_text(const ActivityRecord& r) {
  std::string text = r.approval == "denied" || r.approval == "timed out" ? r.approval : r.outcome;
  if (r.outcome != "ok" && !r.codes.empty()) text += " " + r.codes.front();
  return std::string{status_glyph(outcome_kind(r))} + " " + text;
}

/// Duration, arguments and the truncation flag.
void read_details(const Json& j, ActivityRecord& r) {
  if (const auto it = j.find("duration_ms"); it != j.end()) r.duration_ms = hefesto::mcp::number_as_int64(*it).value_or(0);
  if (const auto it = j.find("arguments"); it != j.end()) r.arguments = pretty_arguments(*it);
  if (const auto it = j.find("truncated"); it != j.end() && it->is_boolean()) r.truncated = it->get<bool>();
}

/// The undo step of an edit or run call that changed cells ("" otherwise).
std::string undo_step_of(const Json& j, const ActivityRecord& r) {
  if (r.outcome != "ok" || r.cells_changed.empty() || (r.cls != "edit" && r.cls != "run")) return {};
  const auto it = j.find("client");
  return hefesto::mcp::tools::undo_step_name(r.tool, it != j.end() && it->is_object() ? str(*it, "name") : "");
}

std::string clock_time(const std::string& iso) {
  const std::size_t t = iso.find('T');
  return t == std::string::npos ? iso : iso.substr(t + 1, 8);
}

}  // namespace

std::optional<ActivityRecord> parse_activity_line(std::string_view line) {
  hefesto::mcp::JsonLimits limits;
  limits.max_message = line.size() + 1;
  auto parsed = hefesto::mcp::parse_json(line, limits);
  if (!parsed.ok() || !parsed.value().is_object()) return std::nullopt;
  const Json& j = parsed.value();
  ActivityRecord r;
  r.time = str(j, "time");
  r.kind = str(j, "kind");
  r.session = str(j, "session");
  r.client = client_of(j);
  r.id = str(j, "id");
  r.tool = str(j, "tool");
  if (r.tool.empty()) r.tool = str(j, "method");
  r.cls = str(j, "class");
  r.outcome = str(j, "outcome");
  r.codes = strings(j, "codes");
  r.cells_changed = strings(j, "cells_changed");
  read_details(j, r);
  r.approval = str(j, "approval");
  if (r.approval.empty()) r.approval = approval_of(r);
  r.undo_step = undo_step_of(j, r);
  r.line = std::string{line};
  return r;
}

std::string approval_of(const ActivityRecord& record) {
  if (has(record.codes, codes::kDenied)) return "denied";
  if (has(record.codes, codes::kApprovalTimeout)) return "timed out";
  if (record.cls == "read") return "not asked";
  return {};
}

ActivityLoad load_activity(platform::FileSystem& fs, const platform::Path& project, const McpActivityLimits& limits) {
  ActivityLoad load;
  const platform::Path folder = project / ".hefesto" / "mcp" / "audit";
  for (const platform::Path& file : audit_files(fs, folder, limits.max_files)) {
    auto text = fs.read_at_most(file, static_cast<std::size_t>(limits.max_file_bytes));
    if (!text.ok()) continue;
    ++load.files;
    read_lines(text.value(), limits, load);
    if (load.records.size() > 2 * limits.max_records) keep_newest(load, limits.max_records);
  }
  keep_newest(load, limits.max_records);
  return load;
}

std::string duration_text(std::int64_t ms) {
  std::array<char, 48> buf{};
  if (ms < 1000) {
    std::snprintf(buf.data(), buf.size(), "%lld ms", static_cast<long long>(std::max<std::int64_t>(0, ms)));
  } else if (ms < 60'000) {
    std::snprintf(buf.data(), buf.size(), "%.1f s", static_cast<double>(ms) / 1000.0);
  } else {
    std::snprintf(buf.data(), buf.size(), "%lld min %lld s", static_cast<long long>(ms / 60'000),
                  static_cast<long long>((ms % 60'000) / 1000));
  }
  return std::string{buf.data()};
}

void McpActivityModel::set_records(ActivityLoad load) { load_ = std::move(load); }

void McpActivityModel::set_filter(ActivityFilter filter) { filter_ = std::move(filter); }

bool McpActivityModel::matches(const ActivityRecord& r) const {
  if (r.kind != "tool" && r.kind != "resource") return false;
  if (filter_.cls && r.cls != *filter_.cls) return false;
  if (filter_.problems_only && outcome_kind(r) == StatusKind::success) return false;
  if (filter_.text.empty()) return true;
  const std::string needle = lower(filter_.text);
  std::string hay = lower(r.client + " " + r.tool);
  for (const std::string& c : r.codes) hay += " " + lower(c);
  return hay.find(needle) != std::string::npos;
}

std::vector<ActivityRow> McpActivityModel::rows() const {
  std::vector<ActivityRow> out;
  for (std::size_t i = load_.records.size(); i-- > 0;) {
    const ActivityRecord& r = load_.records[i];
    if (!matches(r)) continue;
    out.push_back(ActivityRow{i, clock_time(r.time), r.client, r.tool, r.cls,
                              r.approval.empty() ? std::string{"—"} : r.approval, outcome_text(r), outcome_kind(r),
                              duration_text(r.duration_ms)});
  }
  return out;
}

std::optional<ActivityDetail> McpActivityModel::detail(std::size_t record) const {
  if (record >= load_.records.size()) return std::nullopt;
  const ActivityRecord& r = load_.records[record];
  ActivityDetail d;
  d.title = r.tool + " · " + r.client + " · " + clock_time(r.time);
  d.fields = {{"Time", r.time},          {"Class", r.cls},
              {"Approval", r.approval.empty() ? std::string{"—"} : r.approval},
              {"Outcome", r.outcome},    {"Duration", duration_text(r.duration_ms)},
              {"Undo step", r.undo_step.empty() ? std::string{"—"} : r.undo_step},
              {"Session", r.session},    {"Request id", r.id}};
  if (r.truncated) d.fields.emplace_back("Record", "cut to the audit limits");
  d.arguments = r.arguments;
  d.diagnostics = r.codes;
  d.cells_changed = r.cells_changed;
  return d;
}

std::string McpActivityModel::footer() const {
  std::size_t calls = 0;
  for (const ActivityRecord& r : load_.records) calls += (r.kind == "tool" || r.kind == "resource") ? 1 : 0;
  std::string text = std::to_string(calls) + (calls == 1 ? " call" : " calls");
  if (load_.skipped_lines > 0) text += " · " + std::to_string(load_.skipped_lines) + " lines skipped";
  if (load_.capped) text += " · older records not shown";
  return text;
}

std::string McpActivityModel::export_range(std::string_view from, std::string_view to) const {
  std::string out;
  for (const ActivityRecord& r : load_.records) {
    if (!from.empty() && r.time < from) continue;
    if (!to.empty() && r.time > to) continue;
    out += r.line + "\n";
  }
  return out;
}

}  // namespace hefesto::shell::mcp
