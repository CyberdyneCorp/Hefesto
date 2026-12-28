// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `plow` command scaffold (capability plow, "plow command";
// m12-plowing tasks.md 3.2): registered in the layout client with Magic's
// option table and Lookup(), `plow help`, the missing, ambiguous and invalid
// option errors, and CORE-NOTIMPL-015 for every option and direction whose
// workstream has not landed yet. PlowSettings starts at Magic's defaults.
// Owner: CMD.

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/plow/cmd/commands.hpp"
#include "hefesto/plow/settings.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/ui/line.hpp"

namespace cmd = hefesto::cmd;
namespace diag = hefesto::diag;
namespace plow = hefesto::plow;

#define CMD_TAGS "[cap:plow][req:plow command]"

namespace {

struct Session {
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {}, true, true}};
  hefesto::settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  cmd::CommandRegistry registry;
  hefesto::editor::EditorState editor;
  std::unique_ptr<cmd::Dispatcher> dispatcher;
  diag::CollectingSink printed;

  Session() {
    REQUIRE(cmd::register_all_commands(registry));
    dispatcher = std::make_unique<cmd::Dispatcher>(registry, services.view(), project, script);
    dispatcher->set_editor(&editor);
    dispatcher->add_sink(printed);
  }

  cmd::CommandResult run(std::string_view line) {
    cmd::CommandResult last = cmd::CommandResult::success();
    for (auto& r : hefesto::ui::run_command_line(*dispatcher, line, cmd::Origin::script)) {
      last = std::move(r);
    }
    return last;
  }

  /// (code, text) of every diagnostic since the last call.
  std::vector<std::pair<std::string, std::string>> take() {
    std::vector<std::pair<std::string, std::string>> out;
    for (const auto& d : printed.take()) {
      out.emplace_back(d.code, d.text);
    }
    return out;
  }
};

using Lines = std::vector<std::pair<std::string, std::string>>;

}  // namespace

TEST_CASE("plow is registered with Magic's option table", CMD_TAGS) {
  Session s;
  CHECK(s.registry.find("plow", cmd::kLayoutClient) != nullptr);
  const auto options = plow::plow_options();
  REQUIRE(options.size() == 9);
  CHECK(options.front().starts_with("boundary"));
  CHECK(options.back().starts_with("nostraighten"));
  CHECK(s.editor.plow == plow::PlowSettings{});
  CHECK(s.editor.plow.jog_horizon == 0);
  CHECK_FALSE(s.editor.plow.straighten);
  CHECK_FALSE(s.editor.plow.boundary);
}

TEST_CASE("plow help", CMD_TAGS) {
  Session s;
  REQUIRE(s.run("plow help").ok());
  const Lines lines = s.take();
  REQUIRE(lines.size() == 1);
  CHECK(lines[0].first == "PLOW-CMD-001");
  CHECK(lines[0].second ==
        "Plow commands have the form \"plow option\",\nwhere option is one of:\n\n"
        "  boundary\tset boundary around area plowing may affect\n"
        "  help\t\tprint this help information\n"
        "  horizon n\tset the horizon for jog introduction to n lambda\n"
        "  jogs\t\treenable jog insertion (set horizon to 0)\n"
        "  selection [direction [amount]]\n\t\tplow the selection\n"
        "  straighten\tautomatically straighten jogs after each plow\n"
        "  noboundary\tremove boundary around area plowing may affect\n"
        "  nojogs\t\tdisable jog insertion (infinite jog horizon)\n"
        "  nostraighten\tdon't automatically straighten jogs after each plow\n"
        "\nOption may also be any Manhattan direction, which\ncauses the plow to be moved in that direction.");
}

TEST_CASE("plow with no option", CMD_TAGS) {
  Session s;
  REQUIRE(s.run("plow").ok());
  CHECK(s.take() == Lines{{"PLOW-CMD-002", "  Type \"plow help\" for help."}});
}

TEST_CASE("Ambiguous option", CMD_TAGS) {
  Session s;
  REQUIRE(s.run("plow no").ok());
  CHECK(s.take() == Lines{{"PLOW-CMD-002", "Ambiguous plowing option: \"no\""},
                          {"PLOW-CMD-002", "  Type \"plow help\" for help."}});
}

TEST_CASE("Invalid option on one line", CMD_TAGS) {
  Session s;
  REQUIRE(s.run("plow bogus").ok());
  CHECK(s.take() == Lines{{"PLOW-CMD-002", "\"bogus\" isn't a valid plow option.  Type \"plow help\" for help."}});
  // A non-Manhattan position is not a plow direction either.
  REQUIRE(s.run("plow ne").ok());
  CHECK(s.take() == Lines{{"PLOW-CMD-002", "\"ne\" isn't a valid plow option.  Type \"plow help\" for help."}});
}

TEST_CASE("options not landed yet answer CORE-NOTIMPL-015", CMD_TAGS) {
  Session s;
  for (const std::string_view line : {"plow jogs", "plow horizon 10", "plow nojogs", "plow straighten",
                                      "plow selection", "plow boundary", "plow right", "plow up metal1"}) {
    INFO(line);
    const cmd::CommandResult r = s.run(line);
    CHECK_FALSE(r.ok());
    REQUIRE_FALSE(r.diagnostics.empty());
    CHECK(r.diagnostics.front().code == "CORE-NOTIMPL-015");
  }
  CHECK(s.editor.plow == plow::PlowSettings{});  // nothing changed
}
