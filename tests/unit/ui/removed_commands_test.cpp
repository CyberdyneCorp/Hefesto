// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The commands of the capabilities removed from scope on 2026-12-03
// (ui-command-dispatch "Commands of removed capabilities"; Q-LEGACY-151):
// each one stays registered where Magic's Tcl build registers it and fails
// with UI-SCOPE-001 and one message, in both magic-compat modes.
// Owner: DISPATCH.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <string_view>
#include <vector>

#include "hefesto/ui/removed_scope.hpp"
#include "ui_fixture.hpp"

using hefesto::test::UiSession;
namespace ui = hefesto::ui;

namespace {

std::string expected(std::string_view command) {
  return "UI-SCOPE-001: " + std::string{command} +
         ": not supported in Hefesto (removed from scope 2026-12-03; see docs/roadmap.md M12)";
}

}  // namespace

TEST_CASE("the layout commands of removed capabilities fail with UI-SCOPE-001",
          "[cap:ui-command-dispatch][req:Commands of removed capabilities]") {
  for (const bool compat : {true, false}) {
    UiSession s;
    s.project.compat.magic_compat = compat;
    for (const std::string_view name : ui::removed_layout_commands()) {
      CAPTURE(compat, name);
      REQUIRE(s.registry.find(name, "layout") != nullptr);
      const auto result = s.run(std::string{name} + " help");
      CHECK_FALSE(result.ok());
      CHECK(UiSession::first_error(result) == expected(name));
    }
  }
}

TEST_CASE("the exact list of removed layout commands", "[cap:ui-command-dispatch][req:Commands of removed capabilities]") {
  const auto names = ui::removed_layout_commands();
  CHECK(std::vector<std::string_view>(names.begin(), names.end()) ==
        std::vector<std::string_view>{"*garoute", "*groute", "*seeflags", "channels", "garoute", "getnode", "netlist",
                                      "route"});
  CHECK(ui::removed_netlist_commands().size() == 19);
}

TEST_CASE("the netlist client's commands fail with UI-SCOPE-001 when sent there",
          "[cap:ui-command-dispatch][req:Commands of removed capabilities]") {
  for (const bool compat : {true, false}) {
    UiSession s;
    s.project.compat.magic_compat = compat;
    for (const std::string_view name : ui::removed_netlist_commands()) {
      CAPTURE(compat, name);
      CHECK(s.registry.find(name, "netlist") != nullptr);
    }
    // The netlist window type is listed but cannot be used.
    CHECK(UiSession::first_error(s.run("send netlist shownet")) == expected("send netlist"));
  }
}

TEST_CASE("removed_from_scope names the command as typed", "[cap:ui-command-dispatch][req:Commands of removed capabilities]") {
  const auto d = ui::removed_from_scope("specialopen netlist");
  CHECK(d.code == "UI-SCOPE-001");
  CHECK(d.severity == hefesto::diag::Severity::error);
  CHECK(d.text == "specialopen netlist: not supported in Hefesto (removed from scope 2026-12-03; see docs/roadmap.md M12)");
}
