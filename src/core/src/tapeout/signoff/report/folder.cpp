// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Run folders, run ids, atomic report files and latest.json (spec "Run
// folders and report details", "Sign-off input safety and limits"; design
// D11, Q-TAPEOUT-55, -63).
//
// Owner: REPORT.

#include <algorithm>
#include <cstdio>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/tapeout/signoff/report/report.hpp"
#include "hefesto/tapeout/signoff/run/run.hpp"
#include "tapeout/signoff/model/json_text.hpp"
#include "tapeout/signoff/report/codes.hpp"

namespace hefesto::tapeout::signoff {

namespace {

struct CivilDate {
  long long year;
  unsigned month;
  unsigned day;
};

// Howard Hinnant's days-to-civil algorithm (proleptic Gregorian, UTC).
CivilDate civil_from_days(long long z) noexcept {
  z += 719468;
  const long long era = (z >= 0 ? z : z - 146096) / 146097;
  const auto doe = static_cast<unsigned>(z - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  const unsigned d = doy - (153 * mp + 2) / 5 + 1;
  const unsigned m = mp < 10 ? mp + 3 : mp - 9;
  return {static_cast<long long>(yoe) + era * 400 + (m <= 2 ? 1 : 0), m, d};
}

bool is_id_char(char c) noexcept {
  return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '-';
}

diag::Diagnostic write_error(const platform::Path& path, const diag::Diagnostic& cause) {
  return diag::make(report_codes::kWrite, "cannot write " + path.generic_string() + ": " + cause.text);
}

}  // namespace

std::string make_run_id(std::chrono::system_clock::time_point utc, std::string_view input_sha256) {
  using namespace std::chrono;
  const auto secs = floor<seconds>(utc).time_since_epoch().count();
  const long long days = (secs >= 0 ? secs : secs - 86399) / 86400;
  const long long in_day = secs - days * 86400;
  const CivilDate date = civil_from_days(days);
  char stamp[64];
  std::snprintf(stamp, sizeof stamp, "%04lld%02u%02uT%02lld%02lld%02lldZ", date.year, date.month, date.day,
                in_day / 3600, in_day / 60 % 60, in_day % 60);
  return std::string{stamp} + "-" + std::string{input_sha256.substr(0, 12)};
}

bool is_valid_run_id(std::string_view id) noexcept {
  return !id.empty() && id.size() <= kMaxRunIdLength && std::all_of(id.begin(), id.end(), is_id_char);
}

RunFolder::RunFolder(platform::FileSystem& files, platform::Path base, std::string id)
    : files_(&files), base_(std::move(base)), id_(std::move(id)), path_(base_ / id_) {}

diag::Outcome<RunFolder> RunFolder::create(platform::FileSystem& files, const platform::Path& base,
                                           const RunKey& key, platform::Clock& clock) {
  const std::string stem = make_run_id(clock.wall_now(), key.input_sha256);
  if (!is_valid_run_id(stem)) {
    return diag::make(report_codes::kRunId, "invalid run id \"" + stem + "\"");
  }
  for (int suffix = 1; suffix <= kMaxRunIdClash; ++suffix) {
    std::string id = suffix == 1 ? stem : stem + "-" + std::to_string(suffix);
    // An exclusive create: a folder another run made meanwhile (the panel and
    // the command in the same second) answers false and takes the next
    // suffix, so two runs never share a folder (Q-TAPEOUT-55).
    auto made = files.create_directory_new(base / id);
    if (!made.ok()) {
      return write_error(base / id, made.error());
    }
    if (made.value()) {
      return RunFolder{files, base, std::move(id)};
    }
  }
  return diag::make(report_codes::kNoFreeId, "no free run id for " + stem + " in " + base.generic_string());
}

diag::Status RunFolder::write_atomic(std::string_view name, std::string_view data) const {
  return write_file_atomic(*files_, path_ / std::string{name}, data);
}

diag::Status write_file_atomic(platform::FileSystem& files, const platform::Path& path, std::string_view data) {
  platform::Path temp = path;
  temp += ".tmp";
  auto written = files.write_atomic(temp, data);
  if (!written.ok()) {
    (void)files.remove(temp);
    return write_error(path, written.error());
  }
  auto renamed = files.rename(temp, path);
  if (!renamed.ok()) {
    (void)files.remove(temp);
    return write_error(path, renamed.error());
  }
  return diag::Done{};
}

diag::Status write_latest(platform::FileSystem& files, const platform::Path& base, const RunResult& run) {
  if (run.state != RunState::complete) {
    return diag::Done{};  // an incomplete run never becomes the current one
  }
  nlohmann::ordered_json doc;
  doc["schema"] = 1;
  doc["run_id"] = run.run_id;
  doc["input_sha256"] = run.key.input_sha256;
  return write_file_atomic(files, base / "latest.json",
                           doc.dump(2, ' ', false, nlohmann::json::error_handler_t::replace) + "\n");
}

diag::Outcome<LatestRecord> read_latest_json(std::string_view json, const ResultsLimits& limits) {
  if (json.size() > limits.max_bytes) {
    return diag::make(report_codes::kTooLarge, "latest.json is over the limit of " +
                                                   std::to_string(limits.max_bytes) + " bytes");
  }
  const auto refused = [](std::string_view why) {
    return diag::make(report_codes::kLatest, "latest.json: " + std::string{why});
  };
  if (detail::json_too_deep(json)) {
    return refused("nests too deep");
  }
  const auto doc = nlohmann::json::parse(json, nullptr, false);
  if (doc.is_discarded() || !doc.is_object()) {
    return refused("not a JSON object");
  }
  const auto schema = doc.find("schema");
  const auto id = doc.find("run_id");
  const auto sha = doc.find("input_sha256");
  if (schema == doc.end() || *schema != 1) {
    return refused("schema is not 1");
  }
  if (id == doc.end() || !id->is_string() || !is_valid_run_id(id->get<std::string>())) {
    return refused("invalid run_id");
  }
  if (sha == doc.end() || !sha->is_string()) {
    return refused("invalid input_sha256");
  }
  return LatestRecord{id->get<std::string>(), sha->get<std::string>()};
}

diag::Outcome<std::optional<LatestRecord>> read_latest(platform::FileSystem& files, const platform::Path& base,
                                                       const ResultsLimits& limits) {
  const platform::Path path = base / "latest.json";
  if (!files.exists(path)) {
    return std::optional<LatestRecord>{};
  }
  auto text = files.read_at_most(path, limits.max_bytes + 1);
  if (!text.ok()) {
    return text.error();
  }
  auto record = read_latest_json(text.value(), limits);
  if (!record.ok()) {
    return record.error();
  }
  return std::optional{std::move(record).value()};
}

}  // namespace hefesto::tapeout::signoff
