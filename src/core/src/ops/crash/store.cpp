// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: CRASH.

#include "hefesto/ops/crash/store.hpp"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <optional>
#include <utility>

#include <nlohmann/json.hpp>

#include "hefesto/ops/crash/codes.hpp"
#include "hefesto/ops/crash/raw_record.hpp"
#include "ops/crash/utc.hpp"

namespace hefesto::ops::crash {

namespace {

constexpr std::string_view kRawSuffix = ".raw";
constexpr std::string_view kJsonSuffix = ".json";
constexpr std::string_view kRetrySuffix = ".retry";

diag::Diagnostic no_such_report(std::string_view id) {
  return diag::make(codes::kNoSuchReport, "no pending crash report '" + std::string{id} + "'");
}

/// The pending files with `suffix`, as (id, path); a missing folder is empty.
std::vector<std::pair<std::string, platform::Path>> files_with(platform::FileSystem& fs, const platform::Path& dir,
                                                               std::string_view suffix) {
  std::vector<std::pair<std::string, platform::Path>> out;
  auto entries = fs.list(dir);
  if (!entries) {
    return out;
  }
  for (const auto& path : entries.value()) {
    const std::string name = path.filename().string();
    if (name.size() > suffix.size() && name.ends_with(suffix)) {
      std::string id = name.substr(0, name.size() - suffix.size());
      if (is_report_id(id)) {
        out.emplace_back(std::move(id), path);
      }
    }
  }
  return out;
}

/// A string member, or empty when missing or of another type (json.value()
/// would throw on a wrong-typed member).
std::string string_or_empty(const nlohmann::json& json, std::string_view key) {
  const auto it = json.find(key);
  return it != json.end() && it->is_string() ? it->get<std::string>() : std::string{};
}

ReportSummary summary_of(std::string id, const diag::Outcome<std::string>& text) {
  ReportSummary s{std::move(id), {}, {}, {}};
  if (!text) {
    return s;
  }
  const auto json = nlohmann::json::parse(text.value(), nullptr, false);
  if (json.is_object()) {
    s.time = string_or_empty(json, "time");
    s.process = string_or_empty(json, "process");
    s.signal = string_or_empty(json, "signal");
  }
  return s;
}

std::int64_t unix_seconds(std::chrono::system_clock::time_point t) {
  return std::chrono::duration_cast<std::chrono::seconds>(t.time_since_epoch()).count();
}

/// The well-formed sent.log lines, oldest first; with `today`, only those
/// younger than the retention.
std::vector<std::string> fresh_lines(std::string_view text, std::optional<std::int64_t> today) {
  std::vector<std::string> kept;
  while (!text.empty()) {
    const auto end = text.find('\n');
    const std::string_view line = text.substr(0, end);
    text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
    const auto space = line.find(' ');
    if (space == std::string_view::npos || !is_report_id(line.substr(0, space))) {
      continue;
    }
    const auto day = detail::days_of_date(line.substr(space + 1));
    if (day && (!today || *today - *day <= kSentRetentionDays)) {
      kept.emplace_back(line);
    }
  }
  return kept;
}

}  // namespace

bool is_report_id(std::string_view id) noexcept {
  return id.size() == 32 &&
         std::all_of(id.begin(), id.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

Store::Store(platform::FileSystem& fs, platform::Path crash_dir) : fs_(fs), dir_(std::move(crash_dir)) {}

platform::Path Store::pending_dir() const {
  return dir_ / "pending";
}

void Store::set_in_use(InUse in_use) {
  in_use_ = std::move(in_use);
}

void Store::remove_if_stale(const platform::Path& path) {
  // Reached only for a record no live process holds (in_use_): an empty one
  // a day old was left by a process killed without a crash. The day also
  // covers records of builds that did not lock them.
  const auto modified = fs_.modified_time(path);
  if (modified && std::filesystem::file_time_type::clock::now() - *modified > std::chrono::hours{24}) {
    (void)fs_.remove(path);
  }
}

platform::Path Store::report_path(std::string_view id) const {
  return pending_dir() / (std::string{id} + std::string{kJsonSuffix});
}

void Store::process_one(const std::string& id, const platform::Path& path, const BuildInfo& build,
                        const Symbolizer& symbolizer, std::vector<diag::Diagnostic>& out) {
  if (in_use_ && in_use_(path)) {
    return;  // a live process holds it: still running, or writing its crash right now
  }
  const auto bytes = fs_.read_at_most(path, kRawRecordSize + 1);
  if (!bytes || bytes.value().empty()) {
    remove_if_stale(path);  // a process killed without a crash
    return;
  }
  const auto record = validate_raw(std::as_bytes(std::span{bytes.value().data(), bytes.value().size()}));
  if (!record) {
    out.push_back(record.error());
    (void)fs_.remove(path);
    return;
  }
  const platform::Path retry = pending_dir() / (id + std::string{kRetrySuffix});
  auto report = build_report(record.value(), build, symbolizer, id);
  if (!report) {
    out.push_back(report.error());
    if (fs_.exists(retry)) {  // kept for one more launch already
      (void)fs_.remove(path);
      (void)fs_.remove(retry);
    } else {
      (void)fs_.write_atomic(retry, "");
    }
    return;
  }
  if (auto written = fs_.write_atomic(report_path(id), report.value()); !written) {
    out.push_back(diag::make(codes::kStoreIo, "crash report not written: " + written.error().text));
    return;
  }
  (void)fs_.remove(path);
  (void)fs_.remove(retry);
}

std::vector<diag::Diagnostic> Store::process_pending(const BuildInfo& build, const Symbolizer& symbolizer,
                                                     std::string_view own_id) {
  std::vector<diag::Diagnostic> out;
  for (const auto& [id, path] : files_with(fs_, pending_dir(), kRawSuffix)) {
    if (id != own_id) {
      process_one(id, path, build, symbolizer, out);
    }
  }
  auto capped = enforce_cap();
  out.insert(out.end(), capped.begin(), capped.end());
  return out;
}

std::vector<diag::Diagnostic> Store::add(std::string_view id, std::string_view json) {
  if (!is_report_id(id)) {
    return {no_such_report(id)};
  }
  if (auto made = fs_.create_directories(pending_dir()); !made) {
    return {diag::make(codes::kStoreIo, "crash report folder: " + made.error().text)};
  }
  if (auto written = fs_.write_atomic(report_path(id), json); !written) {
    return {diag::make(codes::kStoreIo, "crash report not written: " + written.error().text)};
  }
  return enforce_cap();
}

diag::Outcome<std::vector<ReportSummary>> Store::summaries() {
  std::vector<ReportSummary> out;
  for (const auto& [id, path] : files_with(fs_, pending_dir(), kJsonSuffix)) {
    out.push_back(summary_of(id, fs_.read_at_most(path, kReportLimit + 1)));
  }
  std::sort(out.begin(), out.end(), [](const ReportSummary& a, const ReportSummary& b) {
    return a.time != b.time ? a.time < b.time : a.id < b.id;
  });
  return out;
}

std::vector<diag::Diagnostic> Store::enforce_cap() {
  auto all = summaries();
  if (!all || all.value().size() <= kPendingCap) {
    return {};
  }
  const std::size_t excess = all.value().size() - kPendingCap;
  for (std::size_t i = 0; i < excess; ++i) {
    (void)fs_.remove(report_path(all.value()[i].id));
  }
  return {diag::make(codes::kPendingCapped, std::to_string(excess) +
                                                " oldest crash report(s) deleted; at most 20 reports are kept")};
}

diag::Outcome<std::vector<ReportSummary>> Store::list() {
  return summaries();
}

diag::Outcome<std::string> Store::show(std::string_view id) {
  if (!is_report_id(id) || !fs_.exists(report_path(id))) {
    return no_such_report(id);
  }
  auto text = fs_.read_at_most(report_path(id), kReportLimit);
  if (!text) {
    return diag::make(codes::kStoreIo, "crash report not readable: " + text.error().text);
  }
  return text;
}

diag::Status Store::remove(std::string_view id) {
  if (!is_report_id(id) || !fs_.exists(report_path(id))) {
    return no_such_report(id);
  }
  if (auto removed = fs_.remove(report_path(id)); !removed) {
    return diag::make(codes::kStoreIo, "crash report not deleted: " + removed.error().text);
  }
  return diag::Done{};
}

diag::Status Store::remove_all() {
  for (const auto& [id, path] : files_with(fs_, pending_dir(), kJsonSuffix)) {
    if (auto removed = fs_.remove(path); !removed) {
      return diag::make(codes::kStoreIo, "crash report not deleted: " + removed.error().text);
    }
  }
  return diag::Done{};
}

diag::Status Store::mark_sent(std::string_view id, std::chrono::system_clock::time_point now) {
  if (auto removed = remove(id); !removed) {
    return removed;
  }
  const std::string line = std::string{id} + " " + detail::utc_date(unix_seconds(now)) + "\n";
  if (auto appended = fs_.append(dir_ / "sent.log", line); !appended) {
    return diag::make(codes::kStoreIo, "sent.log not written: " + appended.error().text);
  }
  (void)prune(now);
  return diag::Done{};
}

std::vector<std::string> Store::sent_ids() {
  std::vector<std::string> ids;
  const auto text = fs_.read_at_most(dir_ / "sent.log", kSentLogLimit);
  if (!text) {
    return ids;
  }
  for (const auto& line : fresh_lines(text.value(), std::nullopt)) {
    ids.push_back(line.substr(0, 32));
  }
  return ids;
}

std::vector<diag::Diagnostic> Store::prune(std::chrono::system_clock::time_point now) {
  const platform::Path log = dir_ / "sent.log";
  // Read at most four times the cap: a longer file keeps only its first
  // part's fresh lines, never an unbounded read.
  const auto text = fs_.read_at_most(log, 4 * kSentLogLimit);
  if (!text) {
    return {};
  }
  const std::int64_t today = unix_seconds(now) / 86400;
  std::vector<std::string> kept = fresh_lines(text.value(), today);
  std::size_t total = 0;
  std::size_t first = kept.size();
  while (first > 0 && total + kept[first - 1].size() + 1 <= kSentLogLimit) {
    total += kept[first - 1].size() + 1;
    --first;
  }
  std::vector<diag::Diagnostic> out;
  if (first > 0) {
    out.push_back(diag::make(codes::kSentLogTruncated, "sent.log truncated to its newest lines; the limit is 1 MiB"));
  }
  std::string rewritten;
  for (std::size_t i = first; i < kept.size(); ++i) {
    rewritten += kept[i];
    rewritten += '\n';
  }
  if (rewritten != text.value()) {
    (void)fs_.write_atomic(log, rewritten);
  }
  return out;
}

}  // namespace hefesto::ops::crash
