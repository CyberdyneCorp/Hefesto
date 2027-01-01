// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The desktop's read-only git service (capability
// hefesto-collaboration-and-diff "Git-friendly workflow", desktop git, and
// "Diff and merge input limits"; Q-COLLAB-15, -21;
// openspec/changes/m10-diff-collab design D4, D9). It runs the user's git
// as argument vectors through platform::ProcessRunner (never a shell); the
// core starts no process itself, so on a host without process execution
// every call fails with COLLAB-GIT-004.
//
// A repository is untrusted: its configuration can name programs that git
// runs. Every call therefore
//   - overrides the settings that name one (fsmonitor, hooks, external
//     diff, pager, signature check) with `-c`, and passes --no-textconv and
//     --no-ext-diff where git takes them;
//   - allows no transport (`protocol.allow=never`, an empty
//     GIT_ALLOW_PROTOCOL, GIT_NO_LAZY_FETCH), so that a partial clone's
//     missing object is an error instead of a fetch through the
//     repository's own remote programs;
//   - gets an environment without the host's GIT_* variables that point git
//     at another repository or program, and with no terminal prompt;
//   - is killed, with what it started, past 30 s or 256 MiB of output.
// Only these subcommands are used: version, rev-parse, log, show.
//
// Owner: GIT.

#pragma once

#include <cstddef>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/collab/snapshot/snapshot.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/process_runner.hpp"

namespace hefesto::collab {

/// One commit of a cell's history (`log --format=%H%x00%an%x00%aI%x00%s`).
struct GitCommit {
  std::string hash;
  std::string author;
  std::string date;  // ISO 8601
  std::string subject;
  friend bool operator==(const GitCommit&, const GitCommit&) = default;
};

/// A file of a repository's work tree.
struct GitFile {
  std::string toplevel;  // the work tree's root folder
  std::string path;      // relative to it, with '/'
  friend bool operator==(const GitFile&, const GitFile&) = default;
};

class GitService {
 public:
  GitService() = default;
  GitService(const GitService&) = delete;
  GitService& operator=(const GitService&) = delete;
  GitService(GitService&&) = delete;
  GitService& operator=(GitService&&) = delete;
  virtual ~GitService() = default;

  /// `git version` as "2.43.0". COLLAB-GIT-001 below 2.25, COLLAB-GIT-004
  /// when git cannot be run.
  [[nodiscard]] virtual diag::Outcome<std::string> version() = 0;
  /// The repository of the file at the absolute path `path` (`rev-parse
  /// --show-toplevel --show-prefix` in its folder, which must exist; the
  /// file itself need not). COLLAB-GIT-004 outside a repository.
  [[nodiscard]] virtual diag::Outcome<GitFile> locate(const std::string& path) = 0;
  /// The last `max` commits that touched `file`, newest first.
  [[nodiscard]] virtual diag::Outcome<std::vector<GitCommit>> log(const GitFile& file, std::size_t max) = 0;
  /// The bytes of `file` at `revision` (`show <revision>:<path>`).
  /// COLLAB-GIT-006 for a revision check_revision() refuses, COLLAB-GIT-005
  /// when git does not find the revision or the file in it.
  [[nodiscard]] virtual diag::Outcome<std::string> show(const std::string& revision, const GitFile& file) = 0;
};

struct GitOptions {
  /// "git", looked up on the PATH of `environment`, or the path set in the
  /// settings.
  std::string program = "git";
  /// The user's login environment (Q-DIGITAL-24).
  std::map<std::string, std::string> environment;
  /// An empty folder private to the app, for core.hooksPath; empty:
  /// /dev/null, which holds no hook either.
  std::string hooks_dir;
  Limits limits;  // git_output_bytes and git_seconds
};

/// The service over `runner`, which must outlive it.
[[nodiscard]] std::unique_ptr<GitService> make_git_service(platform::ProcessRunner& runner, GitOptions options);

// ---- the parts, public for their tests and the fuzz target ----

/// The oldest git supported (Q-COLLAB-15).
inline constexpr int kGitMinMajor = 2;
inline constexpr int kGitMinMinor = 25;

/// The arguments of one call in `folder`: the overrides above, then `sub`.
[[nodiscard]] std::vector<std::string> git_arguments(const std::string& folder, const std::string& hooks_dir,
                                                     std::vector<std::string> sub);

/// The environment of every call, made from the login environment.
[[nodiscard]] std::map<std::string, std::string> git_environment(std::map<std::string, std::string> login);

/// A revision that git can only read as one: 1 to 256 printable ASCII
/// characters with no space and no ':', not starting with '-' (an option)
/// or '^' (an exclusion), without "..". COLLAB-GIT-006 otherwise.
[[nodiscard]] diag::Status check_revision(std::string_view revision);

/// "git version 2.39.3 (Apple Git-146)" as "2.39.3"; COLLAB-GIT-005 when
/// it is not a version line, COLLAB-GIT-001 below 2.25.
[[nodiscard]] diag::Outcome<std::string> parse_git_version(std::string_view output);

/// The output of `log`, at most `max` commits; COLLAB-GIT-005 for a line
/// that is not hash, author, date and subject.
[[nodiscard]] diag::Outcome<std::vector<GitCommit>> parse_git_log(std::string_view output, std::size_t max);

/// The output of `rev-parse --show-toplevel --show-prefix` and the file's
/// name; COLLAB-GIT-005 when it is anything else.
[[nodiscard]] diag::Outcome<GitFile> parse_git_location(std::string_view output, std::string_view file_name);

}  // namespace hefesto::collab
