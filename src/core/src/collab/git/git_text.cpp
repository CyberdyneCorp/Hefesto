// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// What the git service passes to git and reads from it: the argument
// vectors, the environment, the revision check and the output parsers
// (openspec/changes/m10-diff-collab design D9; hefesto/collab/git/
// git_service.hpp says why each override is there).
//
// Owner: GIT.

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/collab/codes.hpp"
#include "hefesto/collab/git/git_service.hpp"

namespace hefesto::collab {

namespace {

constexpr std::size_t kMaxRevision = 256;

/// GIT_* variables of the user that say how git runs, not on what.
constexpr std::array<std::string_view, 6> kKeptVariables = {
    "GIT_CEILING_DIRECTORIES", "GIT_CONFIG_GLOBAL",   "GIT_CONFIG_NOSYSTEM",
    "GIT_CONFIG_SYSTEM",       "GIT_DISCOVERY_ACROSS_FILESYSTEM", "GIT_EXEC_PATH"};

diag::Diagnostic unexpected(std::string_view what) {
  return diag::make(codes::kGitFailed, "git answered " + std::string{what} + " in a form Hefesto does not know");
}

/// The text up to `end`, removed from `rest` with the separator; nullopt
/// without one.
std::optional<std::string_view> take_until(std::string_view& rest, char end) {
  const std::size_t at = rest.find(end);
  if (at == std::string_view::npos) {
    return std::nullopt;
  }
  const std::string_view field = rest.substr(0, at);
  rest.remove_prefix(at + 1);
  return field;
}

bool is_hash(std::string_view text) {
  return (text.size() == 40 || text.size() == 64) &&
         std::all_of(text.begin(), text.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

std::optional<GitCommit> parse_commit(std::string_view line) {
  const auto hash = take_until(line, '\0');
  const auto author = take_until(line, '\0');
  const auto date = take_until(line, '\0');
  if (!hash || !author || !date || !is_hash(*hash)) {
    return std::nullopt;
  }
  return GitCommit{std::string{*hash}, std::string{*author}, std::string{*date}, std::string{line}};
}

/// A decimal number at the start of `text`, removed from it.
std::optional<int> take_number(std::string_view& text) {
  int value = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (error != std::errc{} || value < 0) {
    return std::nullopt;
  }
  text.remove_prefix(static_cast<std::size_t>(end - text.data()));
  return value;
}

}  // namespace

std::vector<std::string> git_arguments(const std::string& folder, const std::string& hooks_dir,
                                       std::vector<std::string> sub) {
  std::vector<std::string> args = {"-C",
                                   folder,
                                   "-c",
                                   "core.fsmonitor=false",
                                   "-c",
                                   "core.hooksPath=" + (hooks_dir.empty() ? std::string{"/dev/null"} : hooks_dir),
                                   "-c",
                                   "diff.external=",
                                   "-c",
                                   "core.pager=cat",
                                   "-c",
                                   "log.showSignature=false",
                                   "-c",
                                   "protocol.allow=never"};
  args.insert(args.end(), std::make_move_iterator(sub.begin()), std::make_move_iterator(sub.end()));
  return args;
}

std::map<std::string, std::string> git_environment(std::map<std::string, std::string> login) {
  std::erase_if(login, [](const auto& variable) {
    return variable.first.starts_with("GIT_") &&
           std::find(kKeptVariables.begin(), kKeptVariables.end(), variable.first) == kKeptVariables.end();
  });
  login["GIT_ALLOW_PROTOCOL"] = "";  // set and empty: no transport is allowed
  login["GIT_LITERAL_PATHSPECS"] = "1";
  login["GIT_NO_LAZY_FETCH"] = "1";
  login["GIT_OPTIONAL_LOCKS"] = "0";
  login["GIT_TERMINAL_PROMPT"] = "0";
  login["LC_ALL"] = "C";
  return login;
}

diag::Status check_revision(std::string_view revision) {
  const bool printable =
      std::all_of(revision.begin(), revision.end(), [](char c) { return c > ' ' && c <= '~' && c != ':'; });
  if (revision.empty() || revision.size() > kMaxRevision || !printable || revision.front() == '-' ||
      revision.front() == '^' || revision.find("..") != std::string_view::npos) {
    return diag::make(codes::kGitRevision, "Not a git revision Hefesto passes on (a commit, tag or branch name, at most " +
                                               std::to_string(kMaxRevision) + " characters)");
  }
  return diag::Done{};
}

diag::Outcome<std::string> parse_git_version(std::string_view output) {
  constexpr std::string_view kPrefix = "git version ";
  if (!output.starts_with(kPrefix)) {
    return unexpected("`git version`");
  }
  output.remove_prefix(kPrefix.size());
  const std::string word{output.substr(0, output.find_first_of(" \r\n"))};
  std::string_view rest = word;
  const auto major = take_number(rest);
  if (!major || !rest.starts_with('.')) {
    return unexpected("`git version`");
  }
  rest.remove_prefix(1);
  const auto minor = take_number(rest);
  if (!minor) {
    return unexpected("`git version`");
  }
  if (*major < kGitMinMajor || (*major == kGitMinMajor && *minor < kGitMinMinor)) {
    return diag::make(codes::kGitVersion, "git " + word + " is too old; git revisions need git " +
                                              std::to_string(kGitMinMajor) + "." + std::to_string(kGitMinMinor) +
                                              " or later");
  }
  return word;
}

diag::Outcome<std::vector<GitCommit>> parse_git_log(std::string_view output, std::size_t max) {
  std::vector<GitCommit> commits;
  while (!output.empty() && commits.size() < max) {
    const std::string_view line = output.substr(0, output.find('\n'));
    output.remove_prefix(std::min(line.size() + 1, output.size()));
    auto commit = parse_commit(line);
    if (!commit) {
      return unexpected("`git log`");
    }
    commits.push_back(std::move(*commit));
  }
  return commits;
}

diag::Outcome<GitFile> parse_git_location(std::string_view output, std::string_view file_name) {
  // The prefix line is empty at the top. A folder name with a newline gives
  // more than two lines, which is refused rather than guessed.
  const auto toplevel = take_until(output, '\n');
  const auto prefix = take_until(output, '\n');
  const bool prefix_ok = prefix && (prefix->empty() || prefix->ends_with('/'));
  if (!toplevel || !toplevel->starts_with('/') || !prefix_ok || !output.empty()) {
    return unexpected("`git rev-parse`");
  }
  return GitFile{std::string{*toplevel}, std::string{*prefix} + std::string{file_name}};
}

}  // namespace hefesto::collab
