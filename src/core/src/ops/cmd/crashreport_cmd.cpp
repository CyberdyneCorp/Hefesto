// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `crashreport` and `hefesto-cli --crash-reports` (capability
// hefesto-product-operations "Crash report storage and preview";
// openspec/changes/m13-operations design D6, Q-TAPEOUT-131): list, show,
// delete <id>|all on <app state>/CrashReports. `send` answers
// OPS-NOTIMPL-001 until the NET transport lands (round 2). Never prompts.
//
// Owner: CRASH.

#include <functional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/cmd/command.hpp"
#include "hefesto/ops/cmd/cli.hpp"
#include "hefesto/ops/cmd/commands.hpp"
#include "hefesto/ops/crash/codes.hpp"
#include "hefesto/ops/crash/store.hpp"
#include "hefesto/ops/not_implemented.hpp"
#include "hefesto/ops/state.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::ops::cmd {

namespace {

using Lines = std::vector<std::string>;

/// One run: its status (kCliOk, kCliFailure, kCliUsage), output lines and diagnostics.
struct CrashRun {
  int status = kCliOk;
  Lines lines;
  std::vector<diag::Diagnostic> diagnostics;
};

CrashRun usage() {
  return {kCliUsage, {}, {diag::make(crash::codes::kUsage, "usage: crashreport list | show <id> | send <id> | delete <id>|all")}};
}

CrashRun failed(diag::Diagnostic error) {
  return {kCliFailure, {}, {std::move(error)}};
}

CrashRun list(crash::Store& store) {
  auto reports = store.list();
  if (!reports) {
    return failed(reports.error());
  }
  CrashRun run;
  for (const auto& r : reports.value()) {
    run.lines.push_back(r.id + " " + r.time + " " + r.process + " " + r.signal);
  }
  return run;
}

CrashRun show(crash::Store& store, const std::string& id) {
  auto text = store.show(id);
  if (!text) {
    return failed(text.error());
  }
  return {kCliOk, {std::move(text).value()}, {}};
}

CrashRun remove(crash::Store& store, const std::string& id) {
  const auto status = id == "all" ? store.remove_all() : store.remove(id);
  return status ? CrashRun{} : failed(status.error());
}

CrashRun run_crashreport(std::span<const std::string> args) {
  if (args.empty()) {
    return usage();
  }
  platform::LocalFileSystem fs;
  crash::Store store{fs, crash_reports_dir(state_dir())};
  const std::string& sub = args[0];
  if (sub == "list" && args.size() == 1) {
    return list(store);
  }
  if (args.size() != 2) {
    return usage();
  }
  if (sub == "show") {
    return show(store, args[1]);
  }
  if (sub == "delete") {
    return remove(store, args[1]);
  }
  if (sub == "send") {
    return {kCliUsage, {}, {not_implemented("crashreport send")}};
  }
  return usage();
}

std::string joined(const Lines& lines) {
  std::string text;
  for (const auto& line : lines) {
    text += text.empty() ? "" : "\n";
    text += line;
  }
  return text;
}

}  // namespace

bool register_crashreport_command(hefesto::cmd::CommandRegistry& registry) {
  hefesto::cmd::CommandSpec spec{
      "crashreport", "crashreport list|show <id>|send <id>|delete <id>|all",
      "Lists, shows, sends or deletes the pending crash reports (capability hefesto-product-operations).",
      [](hefesto::cmd::CommandContext& /*context*/, const hefesto::cmd::Invocation& invocation) {
        CrashRun run = run_crashreport(invocation.args);
        if (run.status != kCliOk) {
          return hefesto::cmd::CommandResult::failure(std::move(run.diagnostics.front()));
        }
        return hefesto::cmd::CommandResult::success(joined(run.lines));
      }};
  return !registry.add(std::move(spec), hefesto::cmd::kScriptClient).has_value();
}

int run_crash_reports_cli(std::span<const std::string> args, const CliIo& io) {
  const CrashRun run = run_crashreport(args);
  for (const auto& line : run.lines) {
    io.out(line);
  }
  for (const auto& d : run.diagnostics) {
    io.sink.emit(d);
  }
  return run.status;
}

}  // namespace hefesto::ops::cmd
