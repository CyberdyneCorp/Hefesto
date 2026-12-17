// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// One private session of the tiled fill (see session.hpp).
//
// Owner: SKYFILL.

#include "tapeout/fill/sky130/session.hpp"

#include <utility>

#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tech/commands.hpp"

namespace hefesto::tapeout::fill::sky130_detail {

namespace {

diag::Diagnostic step_failed(const std::string& step, const diag::Diagnostic& inner) {
  return diag::make(codes::kFillWrite, "sky130 fill step '" + step + "' failed: " + inner.code + ": " + inner.text);
}

std::string step_text(const std::string& name, const std::vector<std::string>& args) {
  std::string out = name;
  for (const std::string& a : args) {
    out += " " + a;
  }
  return out;
}

}  // namespace

FillSession::FillSession(const FillHost& host, platform::FileSystem& files)
    : services_{files,
                host.services->pdks,
                host.services->autosave,
                host.services->clock,
                host.services->logger,
                host.services->tasks,
                host.services->processes,
                host.services->workers},
      script_{project_},
      dispatcher_{*host.registry, services_, project_, script_} {
  project_.compat.magic_compat = host.magic_compat;
  dispatcher_.set_editor(&editor_);
  dispatcher_.set_typed_abbreviations(false);
}

diag::Status FillSession::load_technology(const platform::Path& tech_file) {
  tech::SessionLoadOptions options;
  options.magic_compat = project_.compat.magic_compat;
  diag::CollectingSink sink;
  const diag::Status loaded =
      tech::load_session_technology(editor_, services_, tech_file.string(), options, sink);
  if (!loaded.ok()) {
    return step_failed("tech load " + tech_file.string(), loaded.error());
  }
  (void)editor_.windows.open_frame(nullptr);  // magic -dnull's layout window
  return diag::Done{};
}

cmd::CommandResult FillSession::execute(std::string name, std::vector<std::string> args) {
  cmd::Invocation invocation;
  invocation.name = std::move(name);
  invocation.args = std::move(args);
  invocation.origin = cmd::Origin::script;
  return dispatcher_.execute(invocation);
}

diag::Status FillSession::run(std::string name, std::vector<std::string> args) {
  const std::string step = step_text(name, args);
  const cmd::CommandResult result = execute(std::move(name), std::move(args));
  if (result.ok()) {
    return diag::Done{};
  }
  for (const diag::Diagnostic& d : result.diagnostics) {
    if (d.severity == diag::Severity::error) {
      return step_failed(step, d);
    }
  }
  return diag::make(codes::kFillWrite, "sky130 fill step '" + step + "' failed.");
}

std::optional<cmd::Value> FillSession::try_run(std::string name, std::vector<std::string> args) {
  cmd::CommandResult result = execute(std::move(name), std::move(args));
  if (!result.ok()) {
    return std::nullopt;
  }
  return std::move(result.value);
}

}  // namespace hefesto::tapeout::fill::sky130_detail
