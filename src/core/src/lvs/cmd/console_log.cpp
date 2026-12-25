// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `log` command of the explicit LVS console (M9 R11; lvs-reports "Log
// and console routing", `log` command; capture NG-REP-05). The log is the
// file `log file <name>` declares; `start` truncates and opens it, `resume`
// opens it for appending, `end` and `suspend` close it, `reset` truncates
// it, `echo on|off` sets whether `put` also prints on the console while
// the log is open, and `put <text>...` writes its words as one line.
// netgen-compat ON copies netgen's console texts `Logging to file "<f>"
// enabled` and `... disabled` when the log opens and closes (as the `lvs`
// command does, decision row R9-CMD-4); OFF prints neither (proposed row
// R11-LVS-2).
//
// Owner: LVSCMD.

#include <array>
#include <optional>
#include <utility>

#include "console_internal.hpp"
#include "hefesto/lvs/cmd/codes.hpp"
#include "hefesto/lvs/session.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::lvs::console_detail {

namespace {

constexpr std::array<std::string_view, 8> kOptions{"start",  "end",  "reset", "suspend",
                                                   "resume", "file", "echo",  "put"};

cmd::CommandResult error(std::string text) {
  return cmd::CommandResult::failure(diag::make(cmd_codes::kOutput, std::move(text)));
}

/// Tcl_GetIndexFromObj's rule: the exact option, else the only option the
/// word is a prefix of.
std::optional<std::string_view> match_option(std::string_view word) {
  std::optional<std::string_view> found;
  for (const auto option : kOptions) {
    if (option == word) {
      return option;
    }
    if (!word.empty() && option.starts_with(word)) {
      if (found) {
        return std::nullopt;
      }
      found = option;
    }
  }
  return found;
}

/// Tcl's text for a failed option match.
std::string bad_option(std::string_view word) {
  std::string text = "bad option \"" + std::string{word} + "\": must be ";
  for (std::size_t i = 0; i < kOptions.size(); ++i) {
    text += kOptions[i];
    if (i + 2 < kOptions.size()) {
      text += ", ";
    } else if (i + 1 < kOptions.size()) {
      text += ", or ";
    }
  }
  return text;
}

bool off_word(std::string_view word) {
  return word == "off" || word == "0" || word == "no" || word == "false";
}

class LogCommand {
 public:
  explicit LogCommand(ConsoleEnvironment& environment) : env_(environment), log_(environment.session.console_log) {}

  cmd::CommandResult run(std::string_view option, const std::vector<std::string>& args) {
    if (option == "start" || option == "resume") {
      return open(option == "start");
    }
    if (option == "end" || option == "suspend") {
      return close();
    }
    if (option == "reset") {
      return reset();
    }
    if (option == "file") {
      return file(args);
    }
    if (option == "echo") {
      return echo(args);
    }
    return put(args);
  }

 private:
  void announce(std::string_view what) {
    if (env_.netgen_compat) {
      print(env_, "Logging to file \"" + log_.file + "\" " + std::string{what});
    }
  }

  cmd::CommandResult open(bool truncate) {
    if (log_.open) {
      return error("Already logging output.");
    }
    if (log_.file.empty()) {
      return error("No log file declared.  Use \"log file <name>\"");
    }
    const platform::Path path{log_.file};
    const bool ok = truncate ? env_.files.write_atomic(path, "").ok() : env_.files.append(path, "").ok();
    if (!ok) {
      return error("Could not open log file.");
    }
    log_.open = true;
    announce("enabled");
    return cmd::CommandResult::success();
  }

  cmd::CommandResult close() {
    if (!log_.open) {
      return error("Not logging data.");
    }
    log_.open = false;
    announce("disabled");
    return cmd::CommandResult::success();
  }

  cmd::CommandResult reset() {
    if (log_.file.empty()) {
      return error("No log file declared.  Use \"log file <name>\"");
    }
    if (!env_.files.write_atomic(platform::Path{log_.file}, "").ok()) {
      return error("Could not open log file.");
    }
    return cmd::CommandResult::success();
  }

  cmd::CommandResult file(const std::vector<std::string>& args) {
    if (args.empty()) {
      return cmd::CommandResult::success(log_.file);
    }
    if (log_.open) {
      log_.open = false;
      if (env_.netgen_compat) {  // review fix (R11-LVS-2): OFF prints nothing, as for start and end
        print(env_, "Closed old log file \"" + log_.file + "\".");
      }
    }
    log_.file = args.front();
    return cmd::CommandResult::success();
  }

  cmd::CommandResult echo(const std::vector<std::string>& args) {
    if (args.empty()) {
      return cmd::CommandResult::success(std::string{log_.echo ? "on" : "off"});
    }
    log_.echo = !off_word(args.front());
    return cmd::CommandResult::success();
  }

  cmd::CommandResult put(const std::vector<std::string>& args) {
    std::string text;
    for (const auto& word : args) {
      text += (text.empty() ? "" : " ") + word;
    }
    if (log_.open && !env_.files.append(platform::Path{log_.file}, text + "\n").ok()) {
      return error("Could not open log file.");
    }
    if (!log_.open || log_.echo) {
      print(env_, text);
    }
    return cmd::CommandResult::success();
  }

  ConsoleEnvironment& env_;
  Session::ConsoleLog& log_;
};

}  // namespace

cmd::CommandResult log_command(ConsoleEnvironment& environment, const std::vector<std::string>& args) {
  const Session::ConsoleLog& log = environment.session.console_log;
  std::string_view option = log.open ? "resume" : "start";
  std::vector<std::string> rest;
  if (!args.empty()) {
    const auto matched = match_option(args.front());
    if (!matched) {
      return error(bad_option(args.front()));
    }
    option = *matched;
    rest.assign(args.begin() + 1, args.end());
  }
  return LogCommand{environment}.run(option, rest);
}

void print(ConsoleEnvironment& environment, std::string text) {
  environment.sink.emit(diag::make(cmd_codes::kOutput, std::move(text)));
}

}  // namespace hefesto::lvs::console_detail
