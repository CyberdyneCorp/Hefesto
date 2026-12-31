// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The git service over a ProcessRunner (openspec/changes/m10-diff-collab
// design D9; hefesto/collab/git/git_service.hpp).
//
// Owner: GIT.

#include "hefesto/collab/git/git_service.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/collab/codes.hpp"

namespace hefesto::collab {

namespace {

using platform::ProcessOutput;
using platform::ProcessStop;

std::string first_line(std::string_view text) {
  return std::string{text.substr(0, text.find_first_of("\r\n"))};
}

class ProcessGitService final : public GitService {
 public:
  ProcessGitService(platform::ProcessRunner& runner, GitOptions options)
      : runner_(runner), options_(std::move(options)), environment_(git_environment(options_.environment)) {}

  diag::Outcome<std::string> version() override {
    if (!version_) {
      auto out = run("/", {"version"});
      if (!out.ok()) {
        return out.error();
      }
      auto parsed = parse_git_version(out.value().stdout_data);
      if (!parsed.ok()) {
        return parsed.error();
      }
      version_ = std::move(parsed).value();
    }
    return *version_;
  }

  diag::Outcome<GitFile> locate(const std::string& path) override {
    if (auto known = version(); !known.ok()) {
      return known.error();
    }
    const std::filesystem::path file = std::filesystem::path{path}.lexically_normal();
    if (!file.is_absolute() || !file.has_filename()) {
      return diag::make(codes::kGitUnavailable, "Not the absolute path of a file: " + path);
    }
    auto out = run(file.parent_path().string(), {"rev-parse", "--show-toplevel", "--show-prefix"});
    if (!out.ok()) {
      return out.error();
    }
    if (out.value().exit_code != 0) {
      return diag::make(codes::kGitUnavailable,
                        path + " is not in a git repository Hefesto can read: " + first_line(out.value().stderr_data));
    }
    return parse_git_location(out.value().stdout_data, file.filename().string());
  }

  diag::Outcome<std::vector<GitCommit>> log(const GitFile& file, std::size_t max) override {
    if (auto known = version(); !known.ok()) {
      return known.error();
    }
    auto out = succeed(file.toplevel, {"log", "--no-textconv", "--no-ext-diff", "--format=%H%x00%an%x00%aI%x00%s",
                                       "-n", std::to_string(max), "--", file.path});
    if (!out.ok()) {
      return out.error();
    }
    return parse_git_log(out.value(), max);
  }

  diag::Outcome<std::string> show(const std::string& revision, const GitFile& file) override {
    if (auto checked = check_revision(revision); !checked.ok()) {
      return checked.error();
    }
    if (auto known = version(); !known.ok()) {
      return known.error();
    }
    return succeed(file.toplevel,
                   {"show", "--no-textconv", "--no-ext-diff", "--end-of-options", revision + ":" + file.path});
  }

 private:
  diag::Outcome<ProcessOutput> run(const std::string& folder, std::vector<std::string> sub) {
    const std::string name = "git " + sub.front();
    platform::ProcessRequest request;
    request.program = options_.program;
    request.args = git_arguments(folder, options_.hooks_dir, std::move(sub));
    request.environment = environment_;
    request.timeout = std::chrono::seconds{options_.limits.git_seconds};
    request.max_output_bytes = options_.limits.git_output_bytes;
    auto out = runner_.run(request);
    if (!out.ok()) {
      return diag::make(codes::kGitUnavailable, "git cannot be run: " + out.error().text);
    }
    if (out.value().stopped == ProcessStop::output_limit) {
      return diag::make(codes::kLimitGitOutput,
                        name + " wrote more than " + std::to_string(options_.limits.git_output_bytes) +
                            " bytes (limit COLLAB-LIMIT-006, output of one git call); it was stopped");
    }
    if (out.value().stopped == ProcessStop::timeout) {
      return diag::make(codes::kLimitGitDuration,
                        name + " ran longer than " + std::to_string(options_.limits.git_seconds) +
                            " s (limit COLLAB-LIMIT-007, duration of one git call); it was stopped");
    }
    return out;
  }

  /// The standard output of a call that must exit 0.
  diag::Outcome<std::string> succeed(const std::string& folder, std::vector<std::string> sub) {
    const std::string name = "git " + sub.front();
    auto out = run(folder, std::move(sub));
    if (!out.ok()) {
      return out.error();
    }
    if (out.value().exit_code != 0) {
      return diag::make(codes::kGitFailed, name + " failed: " + first_line(out.value().stderr_data));
    }
    return std::move(out.value().stdout_data);
  }

  platform::ProcessRunner& runner_;
  GitOptions options_;
  std::map<std::string, std::string> environment_;
  std::optional<std::string> version_;  // once read and new enough
};

}  // namespace

std::unique_ptr<GitService> make_git_service(platform::ProcessRunner& runner, GitOptions options) {
  return std::make_unique<ProcessGitService>(runner, std::move(options));
}

}  // namespace hefesto::collab
