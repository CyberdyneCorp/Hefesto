// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `hefesto-cli git setup` (openspec/changes/m10-diff-collab task 5.8,
// Q-COLLAB-16).
//
// Owner: MERGE.

#include "collab_git_setup.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "hefesto/collab/codes.hpp"
#include "hefesto/diag/format.hpp"
#include "hefesto/platform_posix/process_runner.hpp"

namespace hefesto::cli {

namespace {

constexpr int kDone = 0;
constexpr int kError = 2;

constexpr std::string_view kUsage = "usage: hefesto-cli git setup [--global]";
constexpr std::string_view kAttributesLine = "*.mag diff=hefesto merge=hefesto";
constexpr std::string_view kIgnoreLine = ".hefesto/workspace.json";

struct Entry {
  const char* key;
  const char* value;
};

constexpr std::array<Entry, 3> kEntries = {{
    {"diff.hefesto.command", "hefesto-cli diff --git-driver"},
    {"merge.hefesto.name", "Hefesto layout merge"},
    {"merge.hefesto.driver", "hefesto-cli merge %O %A %B %P"},
}};

void put(std::FILE* f, std::string_view text) {
  std::fwrite(text.data(), 1, text.size(), f);
}

std::string trimmed(std::string_view s) {
  const auto first = s.find_first_not_of(" \t\r\n");
  if (first == std::string_view::npos) {
    return {};
  }
  const auto last = s.find_last_not_of(" \t\r\n");
  return std::string{s.substr(first, last - first + 1)};
}

class Setup {
 public:
  Setup(platform::ProcessRunner& runner, platform::FileSystem& fs, platform::Path folder, bool global, std::FILE* out)
      : runner_(runner), fs_(fs), folder_(std::move(folder)), global_(global), out_(out) {}

  [[nodiscard]] bool changed() const noexcept { return changed_; }

  /// The repository root, or nullopt outside a repository.
  std::optional<platform::Path> toplevel() {
    auto r = git({"rev-parse", "--show-toplevel"});
    if (!r.ok() || r.value().exit_code != 0) {
      return std::nullopt;
    }
    return platform::Path{trimmed(r.value().stdout_data)};
  }

  /// Appends `line` to `file` unless a line of it already says so.
  diag::Status ensure_line(const platform::Path& file, std::string_view line) {
    std::string text;
    if (fs_.exists(file)) {
      auto read = fs_.read(file);
      if (!read.ok()) {
        return read.error();
      }
      text = std::move(read.value());
    }
    if (has_line(text, line)) {
      return diag::Done{};
    }
    if (!text.empty() && text.back() != '\n') {
      text += '\n';
    }
    text += std::string{line} + "\n";
    if (auto written = fs_.write_atomic(file, text); !written.ok()) {
      return written.error();
    }
    report(file.filename().string() + ": added \"" + std::string{line} + "\"");
    return diag::Done{};
  }

  /// Sets one driver entry unless it already has the value.
  diag::Status ensure_entry(const Entry& entry) {
    const char* scope = global_ ? "--global" : "--local";
    auto current = git({"config", scope, "--get", entry.key});
    if (current.ok() && current.value().exit_code == 0 && trimmed(current.value().stdout_data) == entry.value) {
      return diag::Done{};
    }
    auto set = git({"config", scope, entry.key, entry.value});
    if (!set.ok()) {
      return set.error();
    }
    if (set.value().exit_code != 0) {
      return diag::make(collab::codes::kMergeGitSetup,
                        "git config " + std::string{entry.key} + " failed: " + trimmed(set.value().stderr_data));
    }
    report(std::string{"git config "} + scope + ": " + entry.key + " = " + entry.value);
    return diag::Done{};
  }

 private:
  static bool has_line(std::string_view text, std::string_view line) {
    std::size_t start = 0;
    while (start < text.size()) {
      const std::size_t end = std::min(text.find('\n', start), text.size());
      if (trimmed(text.substr(start, end - start)) == line) {
        return true;
      }
      start = end + 1;
    }
    return false;
  }

  diag::Outcome<platform::ProcessOutput> git(std::vector<std::string> args) {
    std::vector<std::string> argv = {"-c", "core.fsmonitor=false"};
    argv.insert(argv.end(), args.begin(), args.end());
    return runner_.run(platform::ProcessRequest{"git", std::move(argv), folder_, {}});
  }

  void report(const std::string& line) {
    put(out_, line + "\n");
    changed_ = true;
  }

  platform::ProcessRunner& runner_;
  platform::FileSystem& fs_;
  platform::Path folder_;
  bool global_;
  std::FILE* out_;
  bool changed_ = false;
};

int fail(std::FILE* err, const diag::Diagnostic& d) {
  put(err, diag::format_text(d) + "\n");
  return kError;
}

int usage(std::FILE* err, std::string_view what) {
  put(err, "error: " + std::string{collab::codes::kMergeUsage} + ": " + std::string{what} + "\n" +
               std::string{kUsage} + "\n");
  return kError;
}

diag::Status repository_files(Setup& setup, const platform::Path& root) {
  if (auto s = setup.ensure_line(root / ".gitattributes", kAttributesLine); !s.ok()) {
    return s;
  }
  return setup.ensure_line(root / ".gitignore", kIgnoreLine);
}

int setup(bool global, std::FILE* out, std::FILE* err, platform::ProcessRunner& runner, platform::FileSystem& fs,
          const platform::Path& folder) {
  Setup s{runner, fs, folder, global, out};
  const auto root = s.toplevel();
  if (!root && !global) {
    return fail(err, diag::make(collab::codes::kMergeGitSetup,
                                "Not in a git repository (or git is not installed): " + folder.string()));
  }
  if (root) {
    if (auto files = repository_files(s, *root); !files.ok()) {
      return fail(err, diag::make(collab::codes::kMergeGitSetup, files.error().text));
    }
  } else {
    put(out, "not in a git repository: .gitattributes and .gitignore not changed\n");
  }
  for (const Entry& entry : kEntries) {
    if (auto set = s.ensure_entry(entry); !set.ok()) {
      return fail(err, diag::make(collab::codes::kMergeGitSetup, set.error().text));
    }
  }
  if (!s.changed()) {
    put(out, "git setup: nothing to change\n");
  }
  return kDone;
}

}  // namespace

bool is_git_command(std::span<const std::string_view> args) noexcept {
  return !args.empty() && args.front() == "git";
}

int run_git(std::span<const std::string_view> args, std::FILE* out, std::FILE* err, platform::ProcessRunner& runner,
            platform::FileSystem& fs, const platform::Path& folder) {
  if (args.empty() || args.front() != "setup") {
    return usage(err, "unknown git subcommand");
  }
  bool global = false;
  for (const std::string_view a : args.subspan(1)) {
    if (a != "--global") {
      return usage(err, "unknown argument \"" + std::string{a} + "\"");
    }
    global = true;
  }
  return setup(global, out, err, runner, fs, folder);
}

int run_git(std::span<const std::string_view> args, std::FILE* out, std::FILE* err) {
  platform_posix::PosixProcessRunner runner;
  platform::LocalFileSystem fs;
  std::error_code ec;
  const platform::Path folder = std::filesystem::current_path(ec);
  return run_git(args, out, err, runner, fs, folder);
}

}  // namespace hefesto::cli
