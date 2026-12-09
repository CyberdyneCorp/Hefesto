// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Run-folder helpers of the `signoff` command (see
// hefesto/tapeout/signoff/cmd/support.hpp).
//
// Owner: CMD.

#include "hefesto/tapeout/signoff/cmd/support.hpp"

#include <algorithm>
#include <filesystem>
#include <sstream>
#include <string>
#include <utility>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/gds/stream/io.hpp"
#include "hefesto/tapeout/signoff/report/report.hpp"
#include "tapeout/signoff/cmd/codes.hpp"

namespace hefesto::tapeout::signoff {

namespace {

// A symbolic link on the local disk: removed itself, never descended into
// (LocalFileSystem::list follows a link to a directory). An in-memory file
// system has no links.
bool is_local_link(platform::FileSystem& files, const platform::Path& path) {
  if (dynamic_cast<platform::LocalFileSystem*>(&files) == nullptr) {
    return false;
  }
  std::error_code ec;
  return std::filesystem::is_symlink(std::filesystem::symlink_status(path, ec));
}

diag::Status remove_tree(platform::FileSystem& files, const platform::Path& path, int depth) {
  if (is_local_link(files, path)) {
    return files.remove(path);
  }
  auto listed = files.list(path);
  if (listed.ok() && depth < 16) {
    for (const platform::Path& child : listed.value()) {
      const platform::Path full = child.is_absolute() || child.has_parent_path() ? child : path / child;
      if (auto s = remove_tree(files, full, depth + 1); !s.ok()) {
        return s;
      }
    }
  }
  return files.remove(path);
}

}  // namespace

diag::Outcome<StoredRun> load_run(platform::FileSystem& files, const platform::Path& base,
                                  const std::optional<std::string>& run_id) {
  std::string id;
  if (run_id) {
    id = *run_id;
  } else {
    auto latest = read_latest(files, base);
    if (!latest.ok()) {
      return latest.error();
    }
    if (!latest.value()) {
      return diag::make(cmd_codes::kNoRun, "no completed sign-off run in " + base.generic_string());
    }
    id = latest.value()->run_id;
  }
  if (!is_valid_run_id(id)) {
    return diag::make("TAPEOUT-SIGNOFF-551", "invalid run id " + id.substr(0, 80));
  }
  const platform::Path folder = base / id;
  auto results = load_results_json(files, folder / "results.json");
  if (!results.ok()) {
    return results.error();
  }
  auto text = files.read_at_most(folder / "profile.json", ProfileLimits{}.max_bytes + 1);
  if (!text.ok()) {
    return diag::make(cmd_codes::kNoRun, "run " + id + " has no profile.json");
  }
  auto profile = parse_profile(text.value());
  if (!profile.ok()) {
    return profile.error();
  }
  return StoredRun{folder, std::move(results.value().run), std::move(profile).value()};
}

diag::Outcome<WaiverStore> load_waivers(platform::FileSystem& files, const platform::Path& base) {
  const platform::Path path = base / "waivers.json";
  if (!files.exists(path)) {
    return WaiverStore{};
  }
  auto source = gds::open_source(files, path);
  if (!source.ok()) {
    return source.error();
  }
  return WaiverStore::load(*source.value());
}

diag::Status rewrite_reports(platform::FileSystem& files, const platform::Path& folder, const RunResult& run,
                             const ChecklistProfile& profile, const WaiverEvaluation& waivers) {
  std::ostringstream json;
  std::ostringstream md;
  std::ostringstream xml;
  write_results_json(run, profile, waivers, json);
  write_results_md(run, profile, waivers, md);
  write_results_xml(run, profile, waivers, xml);
  for (const auto& [name, text] : {std::pair{"results.json", json.str()}, std::pair{"results.md", md.str()},
                                   std::pair{"results.xml", xml.str()}}) {
    if (auto s = write_file_atomic(files, folder / name, text); !s.ok()) {
      return s;
    }
  }
  return diag::Done{};
}

std::vector<std::string> list_runs(platform::FileSystem& files, const platform::Path& base) {
  std::vector<std::string> ids;
  auto listed = files.list(base);
  if (!listed.ok()) {
    return ids;
  }
  for (const platform::Path& p : listed.value()) {
    const std::string name = p.filename().generic_string();
    if (is_valid_run_id(name) && files.exists(base / name / "results.json")) {
      ids.push_back(name);
    }
  }
  std::sort(ids.begin(), ids.end());
  return ids;
}

diag::Diagnostic rewrite_warning(std::string_view what, const diag::Diagnostic& why) {
  return diag::make(cmd_codes::kRewrite, "cannot write " + std::string{what} + " of the sign-off run; the results "
                                         "files may be stale: " + why.text);
}

diag::Status delete_run(platform::FileSystem& files, const platform::Path& base, std::string_view run_id) {
  if (!is_valid_run_id(run_id) || !files.exists(base / std::string{run_id} / "results.json")) {
    return diag::make(cmd_codes::kNoRun, "no sign-off run " + std::string{run_id.substr(0, 80)});
  }
  if (auto s = remove_tree(files, base / std::string{run_id}, 0); !s.ok()) {
    return diag::make(cmd_codes::kDelete, "cannot delete run " + std::string{run_id} + ": " + s.error().text);
  }
  return diag::Done{};
}

}  // namespace hefesto::tapeout::signoff
