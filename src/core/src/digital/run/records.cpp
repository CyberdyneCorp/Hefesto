// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// hefesto-run.json, process.json and digital.json (run/records.hpp).
//
// Owner: RUN.

#include "hefesto/digital/run/records.hpp"

#include <array>
#include <ctime>

#include "digital/run/json_detail.hpp"
#include "hefesto/digital/codes.hpp"

namespace hefesto::digital::run {

namespace {

using detail::Json;

constexpr std::string_view kRecordFile = "hefesto-run.json";

Json optional_text(const std::optional<std::string>& value) {
  return value ? Json(*value) : Json(nullptr);
}

std::optional<std::string> optional_member(const Json& object, std::string_view key) {
  const auto it = object.find(key);
  return it != object.end() && it->is_string() ? std::optional<std::string>{it->get<std::string>()} : std::nullopt;
}

Json installation_json(const RunRecord& r) {
  Json inst{{"mode", std::string{install::mode_name(r.mode)}}, {"version", r.version}};
  inst[r.mode == install::LaunchMode::nix ? "flake" : "executable"] = r.target;
  return inst;
}

Json pdk_json(const PdkChoice& pdk) {
  return Json{{"expected_commit", optional_text(pdk.expected_commit)},
              {"family", pdk.family},
              {"root", pdk.store_root},
              {"scl", pdk.scl},
              {"store_commit", pdk.store_commit},
              {"variant", pdk.variant}};
}

PdkChoice pdk_from(const Json& pdk) {
  PdkChoice out;
  out.family = detail::string_member(pdk, "family");
  out.store_root = detail::string_member(pdk, "root");
  out.scl = detail::string_member(pdk, "scl");
  out.store_commit = detail::string_member(pdk, "store_commit");
  out.variant = detail::string_member(pdk, "variant");
  out.expected_commit = optional_member(pdk, "expected_commit");
  return out;
}

std::vector<std::string> strings_of(const Json& array) {
  std::vector<std::string> out;
  if (array.is_array()) {
    for (const Json& v : array) {
      if (v.is_string()) {
        out.push_back(v.get<std::string>());
      }
    }
  }
  return out;
}

void read_installation(const Json& inst, RunRecord& r) {
  r.mode = install::parse_mode(detail::string_member(inst, "mode")).value_or(install::LaunchMode::native);
  r.version = detail::string_member(inst, "version");
  r.target = detail::string_member(inst, r.mode == install::LaunchMode::nix ? "flake" : "executable");
}

void read_inputs(const Json& root, RunRecord& r) {
  const Json& inputs = root.contains("inputs") ? root["inputs"] : Json::object();
  if (inputs.is_object()) {
    for (const auto& item : inputs.items()) {
      if (item.value().is_string()) {
        r.inputs.files.emplace(item.key(), item.value().get<std::string>());
      }
    }
  }
  r.inputs.skipped = strings_of(root.contains("skipped") ? root["skipped"] : Json::array());
}

diag::Diagnostic bad_record(std::string_view what) {
  return diag::make(codes::kRunLimit, "hefesto-run.json is not a version-1 record: " + std::string{what} + ".");
}

void append_input_differences(std::vector<std::string>& out, const InputHashes& was, const InputHashes& now) {
  for (const auto& [path, sha] : was.files) {
    const auto it = now.files.find(path);
    if (it == now.files.end()) {
      out.push_back("input " + path + " was removed");
    } else if (it->second != sha) {
      out.push_back("input " + path + " changed");
    }
  }
  for (const auto& [path, sha] : now.files) {
    if (!was.files.contains(path)) {
      out.push_back("input " + path + " was added");
    }
  }
}

}  // namespace

platform::Path run_dir(const platform::Path& design_dir, std::string_view tag) {
  return design_dir / "runs" / std::string{tag};
}

platform::Path data_dir(const platform::Path& design_dir, std::string_view tag) {
  return design_dir / ".hefesto" / "runs" / std::string{tag};
}

platform::Path record_path(const platform::Path& design_dir, std::string_view tag) {
  return run_dir(design_dir, tag) / std::string{kRecordFile};
}

platform::Path stdout_log_path(const platform::Path& design_dir, std::string_view tag) {
  return data_dir(design_dir, tag) / "hefesto-stdout.log";
}

platform::Path process_path(const platform::Path& design_dir, std::string_view tag) {
  return data_dir(design_dir, tag) / "process.json";
}

platform::Path design_data_path(const platform::Path& design_dir) {
  return design_dir / ".hefesto" / "digital.json";
}

std::string record_json(const RunRecord& r) {
  Json inputs = Json::object();
  for (const auto& [path, sha] : r.inputs.files) {
    inputs[path] = sha;
  }
  Json root{{"argv", r.argv},
            {"config", Json{{"path", r.config_path}, {"sha256", r.config_sha256}}},
            {"ended", r.ended.empty() ? Json(nullptr) : Json(r.ended)},
            {"exit_status", r.exit_status ? Json(*r.exit_status) : Json(nullptr)},
            {"hefesto_run", r.format},
            {"hefesto_version", r.hefesto_version},
            {"inputs", inputs},
            {"installation", installation_json(r)},
            {"pdk", pdk_json(r.pdk)},
            {"skipped", r.inputs.skipped},
            {"started", r.started},
            {"status", r.status},
            {"tag", r.tag}};
  return detail::pretty(root);
}

diag::Outcome<RunRecord> parse_record(std::string_view text, const RunLimits& limits) {
  if (text.size() > limits.run_json_bytes) {
    return detail::limit_reached(kRecordFile, "bytes", limits.run_json_bytes);
  }
  auto parsed = detail::parse_json(text, limits.json_depth, codes::kRunLimit, kRecordFile);
  if (!parsed) {
    return parsed.error();
  }
  const Json& root = parsed.value();
  if (!root.is_object() || !root.contains("hefesto_run") || root["hefesto_run"] != 1) {
    return bad_record("no \"hefesto_run\": 1");
  }
  RunRecord r;
  r.hefesto_version = detail::string_member(root, "hefesto_version");
  r.tag = detail::string_member(root, "tag");
  read_installation(root.value("installation", Json::object()), r);
  r.argv = strings_of(root.value("argv", Json::array()));
  r.pdk = pdk_from(root.value("pdk", Json::object()));
  const Json config = root.value("config", Json::object());
  r.config_path = detail::string_member(config, "path");
  r.config_sha256 = detail::string_member(config, "sha256");
  read_inputs(root, r);
  r.status = detail::string_member(root, "status");
  if (const auto it = root.find("exit_status"); it != root.end() && it->is_number_integer()) {
    r.exit_status = it->get<int>();
  }
  r.started = detail::string_member(root, "started");
  r.ended = detail::string_member(root, "ended");
  return r;
}

diag::Status write_record(platform::FileSystem& fs, const platform::Path& design_dir, const RunRecord& record) {
  const platform::Path path = record_path(design_dir, record.tag);
  if (auto made = fs.create_directories(path.parent_path()); !made) {
    return made.error();
  }
  return fs.write_atomic(path, record_json(record));
}

diag::Outcome<RunRecord> read_record(platform::FileSystem& fs, const platform::Path& design_dir, std::string_view tag,
                                     const RunLimits& limits) {
  const platform::Path path = record_path(design_dir, tag);
  const auto size = fs.size(path);
  if (!size) {
    return size.error();
  }
  if (size.value() > limits.run_json_bytes) {
    return detail::limit_reached(path.string(), "bytes", limits.run_json_bytes);
  }
  const auto text = fs.read_at_most(path, static_cast<std::size_t>(limits.run_json_bytes) + 1);
  if (!text) {
    return text.error();
  }
  return parse_record(text.value(), limits);
}

std::vector<std::string> rerun_differences(const RunRecord& recorded, std::string_view version,
                                           std::string_view store_commit, std::string_view config_sha256,
                                           const InputHashes& inputs) {
  std::vector<std::string> out;
  if (recorded.version != version) {
    out.push_back("LibreLane version " + recorded.version + " -> " + std::string{version});
  }
  if (recorded.pdk.store_commit != store_commit) {
    out.push_back("PDK commit " + recorded.pdk.store_commit + " -> " + std::string{store_commit});
  }
  if (recorded.config_sha256 != config_sha256) {
    out.push_back("configuration " + recorded.config_path + " changed");
  }
  append_input_differences(out, recorded.inputs, inputs);
  return out;
}

std::string process_json(const ProcessRecord& record) {
  return detail::pretty(Json{{"launched", record.launched},
                             {"pgid", record.pgid},
                             {"pid", record.pid},
                             {"start_time", record.start_time}});
}

diag::Outcome<ProcessRecord> parse_process(std::string_view text, const RunLimits& limits) {
  if (text.size() > limits.process_json_bytes) {
    return detail::limit_reached("process.json", "bytes", limits.process_json_bytes);
  }
  auto parsed = detail::parse_json(text, limits.json_depth, codes::kRunLimit, "process.json");
  if (!parsed) {
    return parsed.error();
  }
  const Json& root = parsed.value();
  const auto integer = [&](std::string_view key) -> std::int64_t {
    const auto it = root.is_object() ? root.find(key) : root.end();
    return it != root.end() && it->is_number_integer() ? it->get<std::int64_t>() : 0;
  };
  ProcessRecord record{integer("pid"), integer("pgid"), detail::string_member(root, "start_time"),
                       detail::string_member(root, "launched")};
  if (record.pid <= 1 || record.pgid <= 1 || record.start_time.empty()) {
    return diag::make(codes::kRunLimit, "process.json does not name a process (pid, pgid and start_time).");
  }
  return record;
}

diag::Outcome<ProcessRecord> read_process(platform::FileSystem& fs, const platform::Path& design_dir,
                                          std::string_view tag, const RunLimits& limits) {
  const auto text = fs.read_at_most(process_path(design_dir, tag), static_cast<std::size_t>(limits.process_json_bytes) + 1);
  if (!text) {
    return text.error();
  }
  return parse_process(text.value(), limits);
}

DesignData DesignData::load(platform::FileSystem& fs, const platform::Path& design_dir, const RunLimits& limits) {
  const platform::Path path = design_data_path(design_dir);
  if (!fs.exists(path)) {
    return {};
  }
  const auto text = fs.read_at_most(path, static_cast<std::size_t>(limits.run_json_bytes) + 1);
  auto parsed = text ? parse(text.value(), limits) : diag::Outcome<DesignData>{text.error()};
  if (parsed) {
    return std::move(parsed).value();
  }
  DesignData empty;
  diag::Diagnostic warning = parsed.error();
  warning.severity = diag::Severity::warning;
  warning.text = path.string() + " cannot be read (" + warning.text + "); the defaults are used.";
  empty.notes.push_back(std::move(warning));
  return empty;
}

diag::Outcome<DesignData> DesignData::parse(std::string_view text, const RunLimits& limits) {
  if (text.size() > limits.run_json_bytes) {
    return detail::limit_reached("digital.json", "bytes", limits.run_json_bytes);
  }
  auto parsed = detail::parse_json(text, limits.json_depth, codes::kRunLimit, "digital.json");
  if (!parsed) {
    return parsed.error();
  }
  Json root = std::move(parsed).value();
  if (!root.is_object()) {
    return diag::make(codes::kRunLimit, "digital.json is not a JSON object.");
  }
  DesignData data;
  if (const auto labels = root.find("labels"); labels != root.end() && labels->is_object()) {
    for (const auto& item : labels->items()) {
      if (item.value().is_string()) {
        data.labels_.emplace(item.key(), item.value().get<std::string>());
      }
    }
  }
  for (const std::string& tag : strings_of(root.value("kept", Json::array()))) {
    data.kept_.insert(tag);
  }
  root.erase("labels");
  root.erase("kept");
  data.others_ = detail::compact(root);
  return data;
}

std::optional<std::string> DesignData::label(std::string_view tag) const {
  const auto it = labels_.find(std::string{tag});
  return it == labels_.end() ? std::nullopt : std::optional<std::string>{it->second};
}

bool DesignData::kept(std::string_view tag) const {
  return kept_.contains(std::string{tag});
}

void DesignData::set_label(std::string_view tag, std::string_view label) {
  if (label.empty()) {
    labels_.erase(std::string{tag});
  } else {
    labels_[std::string{tag}] = std::string{label};
  }
}

void DesignData::set_kept(std::string_view tag, bool kept) {
  if (kept) {
    kept_.insert(std::string{tag});
  } else {
    kept_.erase(std::string{tag});
  }
}

void DesignData::forget(std::string_view tag) {
  labels_.erase(std::string{tag});
  kept_.erase(std::string{tag});
}

std::string DesignData::text() const {
  Json root = Json::parse(others_, nullptr, false);
  if (!root.is_object()) {
    root = Json::object();
  }
  if (!labels_.empty()) {
    root["labels"] = labels_;
  }
  if (!kept_.empty()) {
    root["kept"] = kept_;
  }
  return detail::pretty(root);
}

diag::Status DesignData::save(platform::FileSystem& fs, const platform::Path& design_dir) const {
  const platform::Path path = design_data_path(design_dir);
  if (auto made = fs.create_directories(path.parent_path()); !made) {
    return made.error();
  }
  return fs.write_atomic(path, text());
}

std::string iso_local(std::chrono::system_clock::time_point time) {
  const std::time_t t = std::chrono::system_clock::to_time_t(time);
  std::tm local{};
#if defined(_WIN32)
  localtime_s(&local, &t);
#else
  localtime_r(&t, &local);
#endif
  std::array<char, 64> buf{};
  std::size_t n = std::strftime(buf.data(), buf.size(), "%Y-%m-%dT%H:%M:%S%z", &local);
  std::string out{buf.data(), n};
  if (out.size() >= 5) {
    out.insert(out.size() - 2, ":");  // +0100 -> +01:00
  }
  return out;
}

}  // namespace hefesto::digital::run
