// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for the desktop's git service (capability
// hefesto-collaboration-and-diff "Git-friendly workflow", desktop git;
// openspec/changes/m10-diff-collab task 13.1, design D9). The input is lines
// up to a line `--`, then git's answer: a revision, a path and a folder, as
// a `git:` side or a file name may give them. The service runs over a
// recording runner that returns the answer to every call. Whatever the
// input is:
//   - every call starts with the overrides that keep the repository's
//     programs from running, and with nothing of the input but the folder
//     before them;
//   - a path is passed only after `--`, a revision only after
//     --end-of-options, and no revision that starts with `-`;
//   - the environment holds no redirection of git;
//   - the answer is read or refused, never more than asked for.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/collab/cmd/sides.hpp"
#include "hefesto/collab/git/git_service.hpp"

namespace {

namespace collab = hefesto::collab;
namespace platform = hefesto::platform;

using Words = std::vector<std::string>;

void require(bool held) {
  if (!held) {
    std::abort();
  }
}

class Recorder final : public platform::ProcessRunner {
 public:
  explicit Recorder(std::string_view answer) : answer_(answer) {}
  [[nodiscard]] bool supported() const noexcept override { return true; }
  hefesto::diag::Outcome<platform::ProcessOutput> run(const platform::ProcessRequest& request) override {
    check(request);
    return platform::ProcessOutput{0, request.args.back() == "version" ? "git version 2.43.0\n" : std::string{answer_}, {}};
  }

 private:
  static void check(const platform::ProcessRequest& request) {
    static const Words kSubcommands = {"version", "rev-parse", "log", "show"};
    const Words overrides = collab::git_arguments("/", "", {});
    const Words& args = request.args;
    require(request.program == "git" && args.size() > overrides.size());
    require(args[0] == "-C" && args[1].starts_with('/'));
    require(std::equal(overrides.begin() + 2, overrides.end(), args.begin() + 2));
    const std::string& sub = args[overrides.size()];
    require(std::find(kSubcommands.begin(), kSubcommands.end(), sub) != kSubcommands.end());
    if (sub == "log") {
      require(args[args.size() - 2] == "--");
    } else if (sub == "show") {
      require(args[args.size() - 2] == "--end-of-options" && !args.back().starts_with('-'));
    }
    require(request.environment.has_value() && !request.environment->contains("GIT_DIR"));
    require(request.environment->at("GIT_ALLOW_PROTOCOL").empty());
    require(request.timeout.count() > 0 && request.max_output_bytes > 0);
  }

  std::string_view answer_;
};

std::string_view line(std::string_view& rest) {
  const std::size_t at = rest.find('\n');
  const std::string_view out = rest.substr(0, at);
  rest = at == std::string_view::npos ? std::string_view{} : rest.substr(at + 1);
  return out;
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  std::string_view rest{reinterpret_cast<const char*>(data), size};
  const std::string revision{line(rest)};
  const std::string path{line(rest)};
  const std::string folder{line(rest)};
  if (rest.starts_with("--\n")) {
    rest.remove_prefix(3);
  }
  Recorder runner(rest);
  collab::GitOptions options;
  options.environment = {{"GIT_DIR", folder}, {"GIT_ALLOW_PROTOCOL", folder}, {"PATH", "/usr/bin"}};
  const auto git = collab::make_git_service(runner, options);
  (void)git->locate("/" + folder + "/" + path);
  (void)git->locate(path);
  const auto log = git->log({"/" + folder, path}, 3);
  require(!log.ok() || log.value().size() <= 3);
  (void)git->show(revision, {"/" + folder, path});
  (void)collab::parse_git_version(rest);
  const auto specifier = collab::parse_git_specifier("git:" + revision + ":" + path);
  require(!specifier.ok() || (!specifier.value().revision.empty() && !specifier.value().path.empty()));
  return 0;
}
