// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `shuttle` command stub (openspec/changes/m13-tapeout-shuttle tasks.md
// 2.4): registered once with its final name; every subcommand, and the
// CLI entry run_cli_shuttle, answers CORE-NOTIMPL-011 and writes nothing
// (exit status 2) until CMD lands it. This capability has no magic-compat
// branch: the results are the same in both modes.
//
// Owner: CMD (scaffold tests by SCAFFOLD).

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <memory>
#include <random>
#include <string>
#include <string_view>
#include <utility>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/tapeout/shuttle/cmd/commands.hpp"
#include "hefesto/ui/line.hpp"

namespace cmd = hefesto::cmd;
namespace shuttle = hefesto::tapeout::shuttle;

#define COMMAND_TAGS "[cap:tapeout-shuttle-packages][req:Shuttle export command]"

namespace {

constexpr std::string_view kNotImplemented = "CORE-NOTIMPL-011";

struct Session {
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {}, true, true}};
  hefesto::settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  cmd::CommandRegistry registry;
  hefesto::editor::EditorState editor;
  std::unique_ptr<cmd::Dispatcher> dispatcher;

  explicit Session(bool compat) {
    REQUIRE(cmd::register_all_commands(registry));
    dispatcher = std::make_unique<cmd::Dispatcher>(registry, services.view(), project, script);
    dispatcher->set_editor(&editor);
    project.compat.magic_compat = compat;
  }

  cmd::CommandResult run(std::string_view line) {
    cmd::CommandResult last = cmd::CommandResult::success();
    for (auto& r : hefesto::ui::run_command_line(*dispatcher, line, cmd::Origin::script)) {
      last = std::move(r);
    }
    return last;
  }
};

std::filesystem::path scratch_path() {
  std::random_device rd;
  return std::filesystem::temp_directory_path() / ("hefesto-shuttle-" + std::to_string(rd()) + std::to_string(rd()));
}

}  // namespace

TEST_CASE("the shuttle command is registered once", COMMAND_TAGS) {
  cmd::CommandRegistry registry;
  REQUIRE(shuttle::register_shuttle_command(registry));
  CHECK_FALSE(shuttle::register_shuttle_command(registry));  // duplicate
  CHECK(registry.find("shuttle") != nullptr);
  cmd::CommandRegistry all;
  REQUIRE(cmd::register_all_commands(all));
  CHECK(all.find("shuttle") != nullptr);
}

TEST_CASE("shuttle subcommands answer CORE-NOTIMPL-011 and write nothing", COMMAND_TAGS) {
  const auto folder = scratch_path();
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    Session s{compat};
    for (const std::string& line :
         {std::string{"shuttle profiles"}, "shuttle export tinytapeout-sky130A " + folder.string() + " -draft",
          "shuttle validate tinytapeout-sky130A " + folder.string(),
          "shuttle metadata tinytapeout-sky130A " + folder.string() + " get project.title"}) {
      INFO(line);
      const auto r = s.run(line);
      CHECK_FALSE(r.ok());
      REQUIRE_FALSE(r.diagnostics.empty());
      CHECK(r.diagnostics.back().code == kNotImplemented);
    }
    CHECK_FALSE(std::filesystem::exists(folder));
  }
}

TEST_CASE("run_cli_shuttle answers CORE-NOTIMPL-011 with exit status 2", COMMAND_TAGS) {
  const auto folder = scratch_path();
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    hefesto::editor::EditorState editor;
    hefesto::diag::CollectingSink sink;
    shuttle::CliShuttleOptions options;
    options.profile = "x";
    options.folder = folder;
    options.draft = compat;  // the stub ignores every option
    CHECK(shuttle::run_cli_shuttle(options, editor, sink) == 2);
    const auto diagnostics = sink.snapshot();
    REQUIRE(diagnostics.size() == 1);
    CHECK(diagnostics.front().code == kNotImplemented);
    CHECK_FALSE(std::filesystem::exists(folder));
  }
}
