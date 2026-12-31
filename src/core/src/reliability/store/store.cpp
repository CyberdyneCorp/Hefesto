// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Reliability run folders (capability reliability-ir-drop, "Reliability
// run storage"; design D8, D11; Q-RELIABILITY-17..19): ids, staleness,
// app-storage fallback, run.json read-back.
//
// Owner: IR (writer), VIS (reader).

#include "hefesto/reliability/store/store.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <string>
#include <utility>

#include "hefesto/pdk/sha256.hpp"
#include "hefesto/reliability/codes.hpp"

namespace hefesto::reliability {

namespace {

using json = nlohmann::json;

bool plain_byte(unsigned char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.' ||
         c == '-';
}

std::tm utc_of(std::chrono::system_clock::time_point when) {
  const std::time_t t = std::chrono::system_clock::to_time_t(when);
  std::tm out{};
#if defined(_WIN32)
  gmtime_s(&out, &t);
#else
  gmtime_r(&t, &out);
#endif
  return out;
}

enum class UtcFormat { run_id, iso8601 };

// The formats are literals at the strftime call so -Wformat-nonliteral can check them.
std::string strftime_utc(std::chrono::system_clock::time_point when, UtcFormat format) {
  const std::tm tm = utc_of(when);
  std::array<char, 64> buffer{};
  const std::size_t n = format == UtcFormat::run_id
                            ? std::strftime(buffer.data(), buffer.size(), "%Y%m%d-%H%M%S", &tm)
                            : std::strftime(buffer.data(), buffer.size(), "%Y-%m-%dT%H:%M:%SZ", &tm);
  return std::string(buffer.data(), n);
}

std::string string_member(const json& j, const char* key) {
  const auto it = j.find(key);
  return it != j.end() && it->is_string() ? it->get<std::string>() : std::string{};
}

bool flag_member(const json& j, const char* key) {
  const auto it = j.find(key);
  return it != j.end() && it->is_boolean() && it->get<bool>();
}

diag::Diagnostic unreadable(const platform::Path& folder, const std::string& why) {
  return diag::make_native(codes::kVisUnreadable, "reliability run " + folder.generic_string() + ": " + why);
}

/// The time and suffix of a run id, for newest-first ordering.
std::pair<std::string, int> sort_key(const std::string& id, std::size_t base_length) {
  int suffix = 1;
  if (id.size() > base_length + 1) {
    suffix = std::atoi(id.c_str() + base_length + 1);
  }
  return {id.substr(0, 15), suffix};
}

}  // namespace

std::string_view to_string(RunKind kind) noexcept {
  return kind == RunKind::irdrop ? "irdrop" : "em";
}

std::string escape_cell(std::string_view cell) {
  static constexpr char kHex[] = "0123456789ABCDEF";
  std::string out;
  for (const char ch : cell) {
    const auto c = static_cast<unsigned char>(ch);
    if (plain_byte(c)) {
      out += ch;
    } else {
      out += '%';
      out += kHex[c >> 4U];
      out += kHex[c & 0x0FU];
    }
  }
  return out;
}

std::string make_run_id(std::chrono::system_clock::time_point start, std::string_view cell, RunKind kind,
                        const std::function<bool(const std::string&)>& exists) {
  const std::string base =
      strftime_utc(start, UtcFormat::run_id) + "-" + escape_cell(cell) + "-" + std::string{to_string(kind)};
  if (!exists(base)) {
    return base;
  }
  for (int n = 2;; ++n) {
    std::string id = base + "-" + std::to_string(n);
    if (!exists(id)) {
      return id;
    }
  }
}

std::string iso8601_utc(std::chrono::system_clock::time_point when) {
  return strftime_utc(when, UtcFormat::iso8601);
}

std::string sha256_hex(std::string_view data) {
  pdk::Sha256 sha;
  sha.update(data);
  return sha.finish_hex();
}

json to_json(const StalenessRecord& record) {
  json cells = json::array();
  for (const auto& [name, digest] : record.cells) {
    cells.push_back(json{{"cell", name}, {"sha256", digest}});
  }
  json out{{"cells", cells},
           {"extractStyle", record.extract_style},
           {"job", record.job},
           {"jobDigest", record.job_digest},
           {"rulesSha256", record.rules_sha256},
           {"setupSha256", record.setup_sha256}};
  if (!record.signal_job.empty()) {
    out["signalJob"] = record.signal_job;
    out["signalJobDigest"] = record.signal_job_digest;
  }
  return out;
}

std::optional<StalenessRecord> staleness_from_json(const json& value) {
  if (!value.is_object() || !value.contains("cells") || !value["cells"].is_array()) {
    return std::nullopt;
  }
  StalenessRecord out;
  for (const json& c : value["cells"]) {
    if (!c.is_object()) {
      return std::nullopt;
    }
    out.cells.emplace_back(string_member(c, "cell"), string_member(c, "sha256"));
  }
  out.extract_style = string_member(value, "extractStyle");
  out.job = string_member(value, "job");
  out.job_digest = string_member(value, "jobDigest");
  out.rules_sha256 = string_member(value, "rulesSha256");
  out.setup_sha256 = string_member(value, "setupSha256");
  out.signal_job = string_member(value, "signalJob");
  out.signal_job_digest = string_member(value, "signalJobDigest");
  return out;
}

bool is_stale(const StalenessRecord& stored, const StalenessRecord& current, bool unsaved_edits) noexcept {
  return unsaved_edits || !(stored == current);
}

diag::Outcome<platform::Path> run_root(platform::FileSystem& files, const platform::Path& project,
                                       const platform::Path& app_storage, diag::DiagnosticSink& sink) {
  const platform::Path preferred = project / "reliability";
  const platform::Path probe = preferred / ".write-test";
  if (files.create_directories(preferred).ok() && files.write_atomic(probe, "").ok()) {
    (void)files.remove(probe);
    return preferred;
  }
  const platform::Path fallback = app_storage / "reliability";
  if (!files.create_directories(fallback).ok()) {
    return diag::make_native(codes::kStoreWrite, "cannot create " + preferred.generic_string() + " or " +
                                                     fallback.generic_string());
  }
  sink.emit(diag::make_native(codes::kStoreAppStorage, "the project folder is not writable; the run is stored in " +
                                                           fallback.generic_string()));
  return fallback;
}

diag::Status write_run_folder(platform::FileSystem& files, const platform::Path& folder,
                              const std::map<std::string, std::string>& contents) {
  if (auto st = files.create_directories(folder); !st.ok()) {
    return diag::make_native(codes::kStoreWrite, "cannot create " + folder.generic_string() + ": " + st.error().text);
  }
  for (const auto& [name, text] : contents) {
    if (auto st = files.write_atomic(folder / name, text); !st.ok()) {
      return diag::make_native(codes::kStoreWrite,
                               "cannot write " + (folder / name).generic_string() + ": " + st.error().text);
    }
  }
  return diag::Done{};
}

diag::Outcome<StoredRun> read_run(platform::FileSystem& files, const platform::Path& folder, const Limits& limits) {
  const std::size_t cap = limits.setup_file_bytes * 16;  // run.json holds no rows; 16 MiB is ample
  auto text = files.read_at_most(folder / "run.json", cap + 1);
  if (!text.ok()) {
    return unreadable(folder, "run.json cannot be read");
  }
  if (text.value().size() > cap) {
    return unreadable(folder, "run.json is larger than " + std::to_string(cap) + " bytes");
  }
  json doc = json::parse(text.value(), nullptr, false);
  if (doc.is_discarded() || !doc.is_object()) {
    return unreadable(folder, "run.json is not a JSON object");
  }
  StoredRun run;
  run.id = string_member(doc, "id");
  const std::string kind = string_member(doc, "kind");
  if (run.id.empty() || (kind != "irdrop" && kind != "em")) {
    return unreadable(folder, "run.json has no id or kind");
  }
  run.kind = kind == "irdrop" ? RunKind::irdrop : RunKind::em;
  run.cell = string_member(doc, "cell");
  run.folder = folder;
  const auto record = doc.contains("staleness") ? staleness_from_json(doc["staleness"]) : std::nullopt;
  if (!record) {
    return unreadable(folder, "run.json has no staleness record");
  }
  run.staleness = *record;
  run.estimated = flag_member(doc, "estimated");
  run.approximate = flag_member(doc, "approximate");
  run.stale = flag_member(doc, "stale");
  run.run = std::move(doc);
  return run;
}

std::vector<std::string> list_runs(platform::FileSystem& files, const platform::Path& root, std::string_view cell,
                                   RunKind kind) {
  const std::string tail = "-" + escape_cell(cell) + "-" + std::string{to_string(kind)};
  const std::size_t base_length = 15 + tail.size();
  std::vector<std::string> out;
  auto entries = files.list(root);
  if (!entries.ok()) {
    return out;
  }
  for (const platform::Path& p : entries.value()) {
    const std::string id = p.filename().string();
    const bool ours = id.size() >= base_length && id.compare(15, tail.size(), tail) == 0 &&
                      (id.size() == base_length || id[base_length] == '-');
    if (ours) {
      out.push_back(id);
    }
  }
  std::sort(out.begin(), out.end(), [&](const std::string& a, const std::string& b) {
    return sort_key(b, base_length) < sort_key(a, base_length);
  });
  return out;
}

}  // namespace hefesto::reliability
