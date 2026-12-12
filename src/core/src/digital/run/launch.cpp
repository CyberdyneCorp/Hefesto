// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// PDK selection, run tags and the argument vector (run/launch.hpp).
//
// Owner: RUN.

#include "hefesto/digital/run/launch.hpp"

#include <algorithm>
#include <array>
#include <ctime>

#include "digital/run/json_detail.hpp"
#include "hefesto/digital/codes.hpp"

namespace hefesto::digital::run {

namespace {

const PdkVariantEntry* find_entry(const PdkInventory& store, std::string_view variant, std::string_view commit) {
  for (const PdkVariantEntry& e : store.entries) {
    if (e.variant == variant && (commit.empty() ? e.enabled : e.commit.starts_with(commit))) {
      return &e;
    }
  }
  return nullptr;
}

bool variant_installed(const PdkInventory& store, std::string_view variant) {
  return std::any_of(store.entries.begin(), store.entries.end(),
                     [&](const PdkVariantEntry& e) { return e.variant == variant; });
}

/// The family's commit in pdk_hashes.yaml: by family name, then by variant.
std::optional<std::string> expected_for(const std::map<std::string, std::string>& hashes, const PdkVariantEntry& e) {
  for (const std::string& key : {e.family, e.variant}) {
    if (const auto it = hashes.find(key); it != hashes.end()) {
      return it->second;
    }
  }
  return std::nullopt;
}

bool same_commit(std::string_view a, std::string_view b) {
  const std::size_t n = std::min(a.size(), b.size());
  return n >= 7 && a.substr(0, n) == b.substr(0, n);
}

diag::Diagnostic not_installed(std::string_view what) {
  return diag::make(codes::kPdkMissing, std::string{what} +
                                            " is not installed in the PDK store; install it through the PDK manager "
                                            "(`pdk install`) before launching. No run was started.");
}

void add_pdk_options(std::vector<std::string>& argv, const PdkChoice& pdk) {
  argv.insert(argv.end(), {"--manual-pdk", "--pdk-root", pdk.store_root, "--pdk", pdk.variant});
  if (!pdk.scl.empty()) {
    argv.insert(argv.end(), {"--scl", pdk.scl});
  }
}

void add_step_options(std::vector<std::string>& argv, const StepRestriction& steps) {
  if (steps.from) {
    argv.insert(argv.end(), {"--from", *steps.from});
  }
  if (steps.to) {
    argv.insert(argv.end(), {"--to", *steps.to});
  }
  for (const std::string& skip : steps.skip) {
    argv.insert(argv.end(), {"--skip", skip});
  }
  if (steps.only) {
    argv.insert(argv.end(), {"--only", *steps.only});
  }
}

bool inside(const platform::Path& dir, const platform::Path& root) {
  const platform::Path rel = dir.lexically_normal().lexically_relative(root.lexically_normal());
  return !rel.empty() && *rel.begin() != "..";
}

}  // namespace

diag::Outcome<PdkSelection> select_pdk(const PdkInventory& store, std::string_view variant, std::string_view scl,
                                       std::string_view commit,
                                       const std::optional<std::map<std::string, std::string>>& hashes) {
  if (!variant_installed(store, variant)) {
    return not_installed("PDK " + std::string{variant});
  }
  const PdkVariantEntry* entry = find_entry(store, variant, commit);
  const PdkVariantEntry* enabled = find_entry(store, variant, {});
  if (entry == nullptr || enabled == nullptr || entry != enabled) {
    return diag::make(codes::kPdkNotEnabled,
                      "PDK " + std::string{variant} + (commit.empty() ? std::string{} : " at " + std::string{commit}) +
                          " is not the version the PDK store has enabled; enable it (`pdk enable`) before launching. "
                          "No run was started.");
  }
  if (!scl.empty() && std::find(entry->libraries.begin(), entry->libraries.end(), scl) == entry->libraries.end()) {
    return not_installed("Standard-cell library " + std::string{scl} + " of " + std::string{variant});
  }
  PdkSelection out;
  out.choice = PdkChoice{store.root.string(), entry->family, entry->variant, std::string{scl}, entry->commit, {}};
  if (hashes) {
    out.choice.expected_commit = expected_for(*hashes, *entry);
  }
  if (!out.choice.expected_commit) {
    out.notes.push_back(diag::make(
        codes::kPdkCommit, "The open_pdks commit LibreLane expects is unknown (pdk_hashes.yaml not found or without " +
                               entry->family + "); it is recorded as unknown."));
    out.notes.back().severity = diag::Severity::info;  // an information note, no confirmation (Q-DIGITAL-25)
  } else if (!same_commit(*out.choice.expected_commit, entry->commit)) {
    out.confirm.push_back(diag::make(
        codes::kPdkCommit, "PDK " + entry->variant + " in the store is at open_pdks commit " + entry->commit +
                               ", but this LibreLane version expects " + *out.choice.expected_commit +
                               "; both commits are recorded with the run."));
  }
  return out;
}

std::vector<std::string> container_mounts(const RunRequest& request, const PdkChoice& pdk) {
  std::vector<std::string> mounts;
  const auto add = [&](const std::string& dir) {
    if (!dir.empty() && std::find(mounts.begin(), mounts.end(), dir) == mounts.end()) {
      mounts.push_back(dir);
    }
  };
  add(request.design_dir.string());
  add(pdk.store_root);
  for (const std::string& dir : request.macro_dirs) {
    if (!inside(platform::Path{dir}, request.design_dir)) {
      add(dir);
    }
  }
  return mounts;
}

diag::Outcome<FlowLaunch> build_launch(const install::Installation& installation, const RunRequest& request,
                                       const PdkChoice& pdk, const Environment& environment) {
  if (!valid_tag(request.tag)) {
    return diag::make(codes::kRunLimit, "The run tag '" + request.tag + "' is not one path component of letters, "
                                        "digits, '.', '_' and '-'.");
  }
  FlowLaunch launch;
  const std::vector<std::string> mounts =
      installation.mode == install::LaunchMode::container ? container_mounts(request, pdk) : std::vector<std::string>{};
  launch.argv = install::launch_prefix(installation, mounts);
  add_pdk_options(launch.argv, pdk);
  launch.argv.insert(launch.argv.end(), {"--run-tag", request.tag});
  if (request.flow) {
    launch.argv.insert(launch.argv.end(), {"--flow", *request.flow});
  }
  add_step_options(launch.argv, request.steps);
  if (request.jobs) {
    launch.argv.insert(launch.argv.end(), {"-j", std::to_string(*request.jobs)});
  }
  launch.argv.push_back(request.config_file.string());
  launch.working_directory = request.design_dir;
  launch.environment = environment;
  for (const auto& [name, value] : installation.overrides) {
    launch.environment[name] = value;
  }
  launch.environment["PDK_ROOT"] = pdk.store_root;
  launch.environment["PDK"] = pdk.variant;
  return launch;
}

std::string format_tag(std::chrono::system_clock::time_point time) {
  const std::time_t t = std::chrono::system_clock::to_time_t(time);
  std::tm local{};
#if defined(_WIN32)
  localtime_s(&local, &t);
#else
  localtime_r(&t, &local);
#endif
  std::array<char, 64> buf{};
  const std::size_t n = std::strftime(buf.data(), buf.size(), "RUN_%Y-%m-%d_%H-%M-%S", &local);
  return std::string{buf.data(), n};
}

diag::Outcome<std::string> next_tag(platform::Clock& clock, const platform::Path& runs_dir, platform::FileSystem& fs,
                                    const RunLimits& limits) {
  const std::string base = format_tag(clock.wall_now());
  if (!fs.exists(runs_dir / base)) {
    return base;
  }
  for (std::size_t n = 2; n <= limits.tag_suffixes + 1; ++n) {
    std::string tag = base + "_" + std::to_string(n);
    if (!fs.exists(runs_dir / tag)) {
      return tag;
    }
  }
  return detail::limit_reached("run tag " + base, "collision suffixes", limits.tag_suffixes);
}

bool valid_tag(std::string_view tag) noexcept {
  if (tag.empty() || tag.size() > 255 || tag.front() == '.') {
    return false;
  }
  return std::all_of(tag.begin(), tag.end(), [](char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_' ||
           c == '-';
  });
}

}  // namespace hefesto::digital::run
