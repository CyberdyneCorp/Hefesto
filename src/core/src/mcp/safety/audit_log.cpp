// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The MCP audit log (agent-mcp-server "Audit log and provenance").

#include "hefesto/mcp/safety/audit_log.hpp"

#include <charconv>
#include <ctime>
#include <optional>
#include <utility>

#include "hefesto/mcp/codes.hpp"

namespace hefesto::mcp::safety {

namespace {

using Json = nlohmann::ordered_json;
using Clock = std::chrono::system_clock;

constexpr int kDefaultRetention = 90;
constexpr int kMaxRetention = 36'500;
constexpr std::string_view kSuffix = ".jsonl";

std::tm utc_tm(Clock::time_point time) {
  const std::time_t t = Clock::to_time_t(time);
  std::tm tm{};
#if defined(_WIN32)
  gmtime_s(&tm, &t);
#else
  gmtime_r(&t, &tm);
#endif
  return tm;
}

std::string utc_date(Clock::time_point time) {
  const std::tm tm = utc_tm(time);
  char text[16] = {};
  static_cast<void>(std::strftime(text, sizeof text, "%Y-%m-%d", &tm));
  return text;
}

// Cuts `text` to at most `limit` bytes at a UTF-8 character boundary.
bool cut_string(std::string& text, std::size_t limit) {
  if (text.size() <= limit) {
    return false;
  }
  std::size_t end = limit;
  while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0U) == 0x80U) {
    --end;
  }
  text.resize(end);
  return true;
}

// Cuts every string inside `value`; true when one was cut.
bool cut_strings(Json& value, std::size_t limit) {
  if (value.is_string()) {
    return cut_string(value.get_ref<std::string&>(), limit);
  }
  bool cut = false;
  if (value.is_structured()) {
    for (auto& item : value) {
      cut = cut_strings(item, limit) || cut;
    }
  }
  return cut;
}

std::string dump(const Json& record) {
  return record.dump(-1, ' ', false, Json::error_handler_t::replace);
}

// The record without its bulky fields: what is left when even the record
// without arguments is over the limit.
Json skeleton(const Json& record, std::size_t max_string) {
  Json out = Json::object();
  for (const char* key : {"time", "session", "connection", "method", "tool", "uri", "outcome"}) {
    if (record.contains(key) && record[key].is_primitive()) {
      out[key] = record[key];
    }
  }
  cut_strings(out, max_string);
  out["truncated"] = true;
  return out;
}

// "YYYY-MM-DD" at the start of an audit file name; nullopt for other names.
std::optional<std::string> file_date(const std::string& name) {
  if (name.size() < 10 + kSuffix.size() || !name.ends_with(kSuffix)) {
    return std::nullopt;
  }
  const std::string date = name.substr(0, 10);
  for (std::size_t i = 0; i < date.size(); ++i) {
    const bool dash = i == 4 || i == 7;
    if (dash ? date[i] != '-' : (date[i] < '0' || date[i] > '9')) {
      return std::nullopt;
    }
  }
  return date;
}

void put_if(Json& j, const char* key, const std::string& value) {
  if (!value.empty()) {
    j[key] = value;
  }
}

std::string_view method_of(std::string_view kind) noexcept {
  if (kind == "tool") {
    return "tools/call";
  }
  if (kind == "resource") {
    return "resources/read";
  }
  return kind == "initialize" ? "initialize" : "";
}

}  // namespace

int parse_retention_days(std::string_view text) noexcept {
  int days = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), days);
  if (error != std::errc{} || end != text.data() + text.size() || days < 1 || days > kMaxRetention) {
    return kDefaultRetention;
  }
  return days;
}

std::string AuditLog::utc_time(Clock::time_point time) {
  const std::tm tm = utc_tm(time);
  char text[32] = {};
  static_cast<void>(std::strftime(text, sizeof text, "%Y-%m-%dT%H:%M:%S", &tm));
  const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(time.time_since_epoch()).count() % 1000;
  char millis[8] = {};
  static_cast<void>(std::snprintf(millis, sizeof millis, ".%03dZ", static_cast<int>(ms < 0 ? ms + 1000 : ms)));
  return std::string{text} + millis;
}

std::string AuditLog::render(Json record, const AuditLimits& limits) {
  bool truncated = false;
  if (record.contains("arguments")) {
    truncated = cut_strings(record["arguments"], limits.max_string);
  }
  if (truncated) {
    record["truncated"] = true;
  }
  std::string line = dump(record);
  if (line.size() <= limits.max_record) {
    return line;
  }
  record["arguments"] = nullptr;
  record["truncated"] = true;
  line = dump(record);
  if (line.size() <= limits.max_record) {
    return line;
  }
  return dump(skeleton(record, limits.max_string));
}

AuditLog::AuditLog(platform::FileSystem& fs, AuditOptions options)
    : fs_(fs), options_(std::move(options)), folder_(options_.project / ".hefesto" / "mcp" / "audit") {}

diag::Outcome<std::unique_ptr<AuditLog>> AuditLog::open(platform::FileSystem& fs, AuditOptions options) {
  std::unique_ptr<AuditLog> log{new AuditLog(fs, std::move(options))};
  if (auto made = fs.create_directories(log->folder_); !made) {
    return diag::make(codes::kAuditNotWritable,
                      "the MCP audit log cannot be written in " + log->folder_.string() + ": " + made.error().text);
  }
  log->prune();
  Json start = Json::object();
  start["event"] = "session-start";
  start["transport"] = log->options_.transport;
  start["retention_days"] = log->options_.retention_days;
  if (!log->append_json(std::move(start))) {
    return diag::make(codes::kAuditNotWritable,
                      "the MCP audit log cannot be written in " + log->folder_.string());
  }
  return log;
}

Clock::time_point AuditLog::now() const {
  return options_.now ? options_.now() : Clock::now();
}

platform::Path AuditLog::current_file() {
  const std::string date = utc_date(now());
  const auto name = [&](int n) {
    return folder_ / (date + (n == 0 ? std::string{} : "." + std::to_string(n)) + std::string{kSuffix});
  };
  int n = 0;
  while (fs_.exists(name(n + 1))) {
    ++n;
  }
  return name(n);
}

bool AuditLog::append_json(Json record) {
  Json ordered = Json::object();
  ordered["time"] = utc_time(now());
  ordered["session"] = options_.session_id;
  for (auto& [key, value] : record.items()) {
    ordered[key] = std::move(value);
  }
  const std::string line = render(std::move(ordered), options_.limits) + "\n";
  const std::scoped_lock lock{mutex_};
  platform::Path file = current_file();
  const auto size = fs_.size(file);
  if (size && size.value() > 0 && size.value() + line.size() > options_.limits.max_file) {
    const std::string stem = file.filename().string();
    const std::string date = stem.substr(0, 10);
    const std::string rest = stem.substr(10, stem.size() - 10 - kSuffix.size());  // "" or ".n"
    const int n = rest.empty() ? 0 : std::stoi(rest.substr(1));
    file = folder_ / (date + "." + std::to_string(n + 1) + std::string{kSuffix});
  }
  if (!fs_.append(file, line)) {
    failed_ = true;
    return false;
  }
  return true;
}

void AuditLog::prune() {
  const auto listed = fs_.list(folder_);
  if (!listed) {
    return;
  }
  const std::string oldest_kept = utc_date(now() - std::chrono::hours{24} * options_.retention_days);
  for (const auto& path : listed.value()) {
    const auto date = file_date(path.filename().string());
    if (date && *date < oldest_kept) {
      static_cast<void>(fs_.remove(path));
    }
  }
}

bool AuditLog::writable() const {
  const std::scoped_lock lock{mutex_};
  return !failed_;
}

diag::Status AuditLog::append(const AuditRecord& record) {
  if (append_json(audit_json(record, options_.transport))) {
    return diag::Done{};
  }
  return diag::make(codes::kAuditNotWritable,
                    "The audit log cannot be written in " + folder_.string() + "; edit and run calls are refused.");
}

Json audit_json(const AuditRecord& record, std::string_view transport) {
  Json j = Json::object();
  if (!record.session_id.empty()) {
    j["session"] = record.session_id;
  }
  j["kind"] = record.kind;
  if (const std::string_view method = method_of(record.kind); !method.empty()) {
    j["method"] = std::string{method};
  }
  j["transport"] = std::string{transport};
  Json client = Json::object();
  client["name"] = record.client;
  if (record.extra.is_object() && record.extra.contains("clientVersion")) {
    client["version"] = record.extra["clientVersion"];
  }
  j["client"] = std::move(client);
  put_if(j, "id", record.request_id);
  put_if(j, "tool", record.tool);
  put_if(j, "class", record.tool_class);
  if (!record.arguments.is_null()) {
    j["arguments"] = record.arguments;
  }
  put_if(j, "outcome", record.outcome);
  j["codes"] = record.codes;
  j["cells_changed"] = record.cells_changed;
  j["duration_ms"] = record.duration.count();
  if (record.extra.is_object()) {
    for (const auto& [key, value] : record.extra.items()) {
      if (key != "clientVersion" && !j.contains(key)) {
        j[key] = value;
      }
    }
  }
  return j;
}

}  // namespace hefesto::mcp::safety
