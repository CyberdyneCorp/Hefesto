// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `hefesto_git_log_probe <folder> <file>`: the history of a file as the
// desktop's git service lists it, one `<hash> <subject>` line per commit
// (golden case COLLAB-GIT-03; openspec/changes/m10-diff-collab task 10.4).

#include <cstdio>
#include <filesystem>
#include <map>
#include <string>

#include "hefesto/collab/git/git_service.hpp"
#include "hefesto/platform_posix/process_runner.hpp"

extern char** environ;  // NOLINT(readability-redundant-declaration)

int main(int argc, char** argv) {
  if (argc != 3) {
    std::fputs("usage: hefesto_git_log_probe <folder> <file>\n", stderr);
    return 2;
  }
  hefesto::collab::GitOptions options;
  for (char** entry = environ; *entry != nullptr; ++entry) {
    const std::string text{*entry};
    const std::size_t at = text.find('=');
    if (at != std::string::npos) {
      options.environment[text.substr(0, at)] = text.substr(at + 1);
    }
  }
  hefesto::platform_posix::PosixProcessRunner runner;
  const auto git = hefesto::collab::make_git_service(runner, options);
  const auto file = git->locate(std::filesystem::absolute(std::filesystem::path{argv[1]} / argv[2]).string());
  if (!file.ok()) {
    std::fprintf(stderr, "%s: %s\n", file.error().code.c_str(), file.error().text.c_str());
    return 1;
  }
  const auto log = git->log(file.value(), 50);
  if (!log.ok()) {
    std::fprintf(stderr, "%s: %s\n", log.error().code.c_str(), log.error().text.c_str());
    return 1;
  }
  for (const auto& commit : log.value()) {
    std::printf("%s %s\n", commit.hash.c_str(), commit.subject.c_str());
  }
  return 0;
}
