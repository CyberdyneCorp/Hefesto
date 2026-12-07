// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Command logging (capability hefesto-architecture, requirement "Single
// command API": every action is loggable and replayable). The log keeps each
// executed command as a Tcl command line; evaluating history_script() in a
// project's interpreter replays the session.

#pragma once

#include <mutex>
#include <string>
#include <vector>

#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/platform/logger.hpp"

namespace hefesto::cmd {

/// While one exists on a thread, the commands that thread runs are written
/// to the logger only, never to the history: they run inside an outer
/// command whose own logged line replays them (a plugin command's nested
/// `run_command` calls, m13-plugins Q-PLUGIN-13). Commands run later from
/// a queue (post_command) are outside any scope and are logged.
class ReplayedByOuterCommand {
 public:
  ReplayedByOuterCommand() noexcept;
  ~ReplayedByOuterCommand();
  ReplayedByOuterCommand(const ReplayedByOuterCommand&) = delete;
  ReplayedByOuterCommand& operator=(const ReplayedByOuterCommand&) = delete;

  /// A scope is open on the calling thread.
  [[nodiscard]] static bool active() noexcept;
};

class CommandLog final : public CommandObserver {
 public:
  /// `logger` may be null; when set, each command is also written to it as
  /// "cmd[<origin>] <line> -> ok|failed". Commands with Origin::internal
  /// are written to the logger only, never to the history.
  explicit CommandLog(platform::Logger* logger = nullptr) : logger_(logger) {}

  void on_command(const Invocation& invocation, const CommandResult& result) override;

  /// Executed commands as script lines, in execution order.
  [[nodiscard]] std::vector<std::string> history() const;
  /// The history as one script (lines joined by '\n').
  [[nodiscard]] std::string history_script() const;

 private:
  platform::Logger* logger_;
  mutable std::mutex mutex_;
  std::vector<std::string> lines_;
};

}  // namespace hefesto::cmd
