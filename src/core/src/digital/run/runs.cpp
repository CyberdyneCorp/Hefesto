// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The runs of a design, deletion and cleanup (run/runs.hpp).
//
// Owner: RUN.

#include "hefesto/digital/run/runs.hpp"

#include <algorithm>
#include <functional>
#include <system_error>

#include "digital/run/json_detail.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/run/launch.hpp"

namespace hefesto::digital::run {

namespace {

bool is_link(const platform::Path& path) {
  std::error_code ec;
  return std::filesystem::is_symlink(std::filesystem::symlink_status(path, ec));
}

RunSummary summary_of(platform::FileSystem& fs, const platform::Path& design_dir, const platform::Path& dir,
                      const DesignData& data, const RunLimits& limits) {
  RunSummary s;
  s.tag = dir.filename().string();
  s.label = data.label(s.tag).value_or("");
  s.kept = data.kept(s.tag);
  s.modified = fs.modified_time(dir);
  s.status = "unknown";
  if (const auto record = read_record(fs, design_dir, s.tag, limits)) {
    const RunRecord& r = record.value();
    s.status = r.status.empty() ? "unknown" : r.status;
    s.started = r.started;
    s.ended = r.ended;
    s.version = r.version;
    s.pdk = r.pdk.variant;
  }
  return s;
}

/// Visits the tree below `dir` depth first, children before their folder.
diag::Status walk(platform::FileSystem& fs, const platform::Path& dir, std::size_t& budget,
                  const std::function<diag::Status(const platform::Path&, bool)>& visit, const RunLimits& limits) {
  if (budget == 0) {
    return detail::limit_reached(dir.string(), "entries", limits.tree_entries);
  }
  --budget;
  const auto entries = is_link(dir) ? diag::Outcome<std::vector<platform::Path>>{diag::make(codes::kRunLimit, "a symbolic link")} : fs.list(dir);
  const bool folder = entries.ok();
  if (folder) {
    for (const platform::Path& child : entries.value()) {
      if (auto done = walk(fs, child, budget, visit, limits); !done) {
        return done;
      }
    }
  }
  return visit(dir, folder);
}

}  // namespace

diag::Outcome<std::vector<RunSummary>> list_runs(platform::FileSystem& fs, const platform::Path& design_dir,
                                                 const RunLimits& limits) {
  std::vector<RunSummary> out;
  const auto entries = fs.list(design_dir / "runs");
  if (!entries) {
    return out;  // no runs yet
  }
  const DesignData data = DesignData::load(fs, design_dir, limits);
  for (const platform::Path& dir : entries.value()) {
    if (!valid_tag(dir.filename().string()) || is_link(dir) || !fs.list(dir).ok()) {
      continue;
    }
    if (out.size() >= limits.runs_listed) {
      return detail::limit_reached(design_dir.string() + "/runs", "runs", limits.runs_listed);
    }
    out.push_back(summary_of(fs, design_dir, dir, data, limits));
  }
  std::stable_sort(out.begin(), out.end(), [](const RunSummary& a, const RunSummary& b) {
    if (a.modified != b.modified) {
      return a.modified > b.modified;
    }
    return a.tag > b.tag;
  });
  return out;
}

diag::Outcome<std::uint64_t> run_disk_usage(platform::FileSystem& fs, const platform::Path& dir,
                                            const RunLimits& limits) {
  std::uint64_t total = 0;
  std::size_t budget = limits.tree_entries;
  auto done = walk(
      fs, dir, budget,
      [&](const platform::Path& path, bool folder) -> diag::Status {
        if (!folder && !is_link(path)) {
          const auto size = fs.size(path);
          total += size ? size.value() : 0;
        }
        return diag::Done{};
      },
      limits);
  if (!done) {
    return done.error();
  }
  return total;
}

diag::Status delete_run(platform::FileSystem& fs, const platform::Path& design_dir, std::string_view tag,
                        const RunLimits& limits) {
  if (!valid_tag(tag)) {
    return diag::make(codes::kRunLimit, "'" + std::string{tag} + "' is not a run tag.");
  }
  const auto remove = [&](const platform::Path& path, bool) { return fs.remove(path); };
  for (const platform::Path& root : {run_dir(design_dir, tag), data_dir(design_dir, tag)}) {
    std::size_t budget = limits.tree_entries;
    if (fs.exists(root) || is_link(root)) {
      if (auto done = walk(fs, root, budget, remove, limits); !done) {
        return done;
      }
    }
  }
  DesignData data = DesignData::load(fs, design_dir, limits);
  if (data.label(tag) || data.kept(tag)) {
    data.forget(tag);
    return data.save(fs, design_dir);
  }
  return diag::Done{};
}

std::vector<std::string> cleanup_candidates(const std::vector<RunSummary>& runs, int days,
                                            std::filesystem::file_time_type now) {
  std::vector<std::string> out;
  const int clamped = std::clamp(days, 0, kMaxCleanupDays);
  const auto age =
      std::chrono::duration_cast<std::filesystem::file_time_type::duration>(std::chrono::hours{24} * clamped);
  for (const RunSummary& run : runs) {
    if (run.kept || run.status == "running" || !run.modified) {
      continue;
    }
    if (now - *run.modified > age) {
      out.push_back(run.tag);
    }
  }
  return out;
}

}  // namespace hefesto::digital::run
