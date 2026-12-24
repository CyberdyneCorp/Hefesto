// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The desktop's sign-off tool runner and host (see signoff_tool_runner.hpp;
// design D8, tasks.md 15.2).
//
// Owner: HOSTS (m13-tapeout-signoff round 3).

#include "signoff_tool_runner.hpp"

#include <utility>

#include "../../../cli/external_tool_runner_posix.hpp"

namespace hefesto::shell {

std::unique_ptr<tapeout::signoff::ExternalToolRunner> make_desktop_tool_runner() {
  return std::make_unique<cli::PosixExternalToolRunner>();
}

DesktopSignoffHost::DesktopSignoffHost(tapeout::signoff::KlayoutSettings klayout) : runner_(make_desktop_tool_runner()) {
  host_.tool_runner = runner_.get();
  host_.klayout = std::move(klayout);
  tapeout::signoff::set_signoff_host(&host_);
}

DesktopSignoffHost::~DesktopSignoffHost() {
  if (&tapeout::signoff::signoff_host() == &host_) {
    tapeout::signoff::set_signoff_host(nullptr);
  }
}

}  // namespace hefesto::shell
