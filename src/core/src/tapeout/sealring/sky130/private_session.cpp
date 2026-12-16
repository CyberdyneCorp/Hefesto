// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The private generation session (see private_session.hpp).
// Owner: SKY.

#include "tapeout/sealring/sky130/private_session.hpp"

#include <utility>

#include "hefesto/diag/sink.hpp"
#include "hefesto/tapeout/sealring/codes.hpp"
#include "hefesto/tech/commands.hpp"

namespace hefesto::tapeout::sealring::sky130 {

diag::Diagnostic generation_failed(std::string_view what, const diag::Diagnostic& inner) {
  return diag::make(codes::kWriteFailed, std::string{what} + " failed: " + inner.code + ": " + inner.text);
}

PrivateSession::PrivateSession(GenerationHost& host, platform::FileSystem& files, std::string what)
    : what_{std::move(what)},
      services_{files,           host.services.pdks,  host.services.autosave, host.services.clock,
                host.services.logger, host.services.tasks, host.services.processes, host.services.workers},
      script_{project_},
      dispatcher_{host.registry, services_, project_, script_} {
  project_.compat.magic_compat = host.magic_compat;
  dispatcher_.set_editor(&editor_);
  dispatcher_.set_typed_abbreviations(false);
}

diag::Status PrivateSession::load_technology(const platform::Path& tech_file) {
  tech::SessionLoadOptions options;
  options.magic_compat = project_.compat.magic_compat;
  diag::CollectingSink sink;
  auto loaded = tech::load_session_technology(editor_, services_, tech_file.string(), options, sink);
  if (!loaded) {
    // The load's own report names the file and line; keep its first error.
    for (const diag::Diagnostic& d : sink.take()) {
      if (d.severity == diag::Severity::error) {
        diag::Diagnostic first = loaded.error();
        first.text += ": " + d.code + ": " + d.text;
        return generation_failed(what_, first);
      }
    }
    return generation_failed(what_, loaded.error());
  }
  (void)editor_.windows.open_frame(nullptr);  // magic -dnull's layout window
  return diag::Done{};
}

diag::Status PrivateSession::run(std::string name, std::vector<std::string> args) {
  cmd::Invocation invocation;
  invocation.name = std::move(name);
  invocation.args = std::move(args);
  const cmd::CommandResult result = dispatcher_.execute(invocation);
  if (result.ok()) {
    return diag::Done{};
  }
  for (const diag::Diagnostic& d : result.diagnostics) {
    if (d.severity == diag::Severity::error) {
      return generation_failed(what_, d);
    }
  }
  return diag::make(codes::kWriteFailed, what_ + " failed: " + invocation.name);
}

}  // namespace hefesto::tapeout::sealring::sky130
