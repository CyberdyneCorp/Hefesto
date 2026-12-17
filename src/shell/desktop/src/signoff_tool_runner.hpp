// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The desktop's ExternalToolRunner for the sign-off KLayout decks
// (capability tapeout-signoff-checklist "KLayout deck invocation and report
// import"; openspec/changes/m13-tapeout-signoff/design.md D8, tasks.md
// 15.2; Q-TAPEOUT-61, -63, -196). It is the CLI's POSIX runner
// (src/cli/external_tool_runner_posix.cpp), compiled into the desktop
// target as the same source file: hefesto_cli_lib cannot be linked into the
// desktop (it carries the CLI's own main loop, MCP and plugin hosts), and
// one implementation keeps the process handling (process group, SIGTERM
// then SIGKILL after 5 s, 1 MiB log tails) identical in both hosts.
//
// DesktopSignoffHost installs the runner and the KLayout settings as the
// process's SignoffHost, so `signoff run` in the desktop (console, panel,
// scripts) runs the decks, and carries the panel's `signoff panel` hook.
//
// Owner: HOSTS (m13-tapeout-signoff round 3).

#pragma once

#include <functional>
#include <memory>
#include <utility>

#include "hefesto/tapeout/signoff/cmd/command.hpp"
#include "hefesto/tapeout/signoff/klayout/klayout.hpp"

namespace hefesto::shell {

/// The desktop's runner (the POSIX runner of the CLI).
[[nodiscard]] std::unique_ptr<tapeout::signoff::ExternalToolRunner> make_desktop_tool_runner();

/// Owns the runner and the SignoffHost the desktop installs; uninstalls it
/// on destruction.
class DesktopSignoffHost {
 public:
  explicit DesktopSignoffHost(tapeout::signoff::KlayoutSettings klayout);
  ~DesktopSignoffHost();
  DesktopSignoffHost(const DesktopSignoffHost&) = delete;
  DesktopSignoffHost& operator=(const DesktopSignoffHost&) = delete;

  [[nodiscard]] const tapeout::signoff::SignoffHost& host() const noexcept { return host_; }
  [[nodiscard]] tapeout::signoff::ExternalToolRunner& runner() noexcept { return *runner_; }
  /// What `signoff panel` calls (Q-TAPEOUT-324).
  void set_open_panel(std::function<void()> open) { host_.open_panel = std::move(open); }

 private:
  std::unique_ptr<tapeout::signoff::ExternalToolRunner> runner_;
  tapeout::signoff::SignoffHost host_;
};

}  // namespace hefesto::shell
