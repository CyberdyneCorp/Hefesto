// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// panel::Registry: callbacks on the UI thread, replace-whole and
// update-by-variable, removal on disable, and inert panels in headless runs
// (capability plugin-api, Requirements "Panels and views", "Plugins in
// headless runs"; m13-plugins tasks 14.1, 14.3; Q-PLUGIN-63, -64). Every
// case runs with magic-compat ON and OFF. Owner: PANEL.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <atomic>
#include <string>
#include <thread>
#include <vector>

#include "panel/panel_fixture.hpp"

namespace {

using hefesto::plugin::test::panel_text;
using hefesto::plugin::test::PanelFixture;
namespace panel = hefesto::plugin::panel;
namespace codes = hefesto::plugin::panel::codes;

#define PANEL_TAGS "[cap:plugin-api][req:Panels and views]"
#define HEADLESS_TAGS "[cap:plugin-api][req:Plugins in headless runs]"

constexpr std::string_view kPlugin = "org.example.viafix";

/// The panel of scenario "Same panel on both shells".
const std::string kViafixPanel =
    panel_text("[column children [[number-field id pitch_field label Pitch var pitch] "
               "[button id stitch title Stitch command \"viafix::stitch -pitch $pitch\"] "
               "[text-field var note] [toggle var on]]]",
               "[[pitch 0.34] [note \"two words\"] [on #f]]");

}  // namespace

TEST_CASE("Same panel on both shells: the button issues the command with the field's value (core)", PANEL_TAGS) {
  PanelFixture f{GENERATE(true, false)};
  REQUIRE(f.reg(kViafixPanel) == HF_OK);
  CHECK(f.registry.press(kPlugin, "main", "stitch"));
  CHECK(f.events.empty());  // delivered on the UI thread only
  CHECK(f.run_ui() == 1);
  REQUIRE(f.events.size() == 1);
  CHECK(f.events[0].kind == panel::Event::Kind::pressed);
  CHECK(f.events[0].plugin == kPlugin);
  CHECK(f.events[0].panel == "main");
  CHECK(f.events[0].node == "stitch");
  CHECK(f.events[0].command == "viafix::stitch -pitch 0.34");
}

TEST_CASE("Panel field edits update the variable and post a changed callback", PANEL_TAGS) {
  PanelFixture f{GENERATE(true, false)};
  REQUIRE(f.reg(kViafixPanel) == HF_OK);
  CHECK(f.registry.change(kPlugin, "main", "pitch", panel::Scalar{std::int64_t{2}}));  // int into a double variable
  CHECK(f.run_ui() == 1);
  REQUIRE(f.events.size() == 1);
  CHECK(f.events[0].kind == panel::Event::Kind::changed);
  CHECK(f.events[0].variable == "pitch");
  CHECK(f.events[0].node == "pitch_field");
  CHECK(std::get<double>(f.events[0].value) == 2.0);
  CHECK(f.registry.press(kPlugin, "main", "stitch"));
  f.run_ui();
  CHECK(f.events.back().command == "viafix::stitch -pitch 2.0");
  SECTION("a value of another type is not stored") {
    CHECK_FALSE(f.registry.change(kPlugin, "main", "on", panel::Scalar{std::string{"yes"}}));
    CHECK(f.run_ui() == 0);
  }
  SECTION("unknown panel, node or variable posts nothing") {
    CHECK_FALSE(f.registry.press(kPlugin, "other", "stitch"));
    CHECK_FALSE(f.registry.press(kPlugin, "main", "nope"));
    CHECK_FALSE(f.registry.press(kPlugin, "main", "pitch_field"));  // not a button
    CHECK_FALSE(f.registry.change(kPlugin, "main", "nope", panel::Scalar{true}));
    CHECK(f.run_ui() == 0);
  }
}

TEST_CASE("Button command substitutes a string variable as one Tcl word (Q-PLUGIN-63)", PANEL_TAGS) {
  PanelFixture f{GENERATE(true, false)};
  REQUIRE(f.reg(panel_text("[button id b title Go command \"note $note; flag $on $missing $\"]",
                           "[[note \"two words\"] [on #t]]")) == HF_E_INVALID_ARG);  // $missing is undeclared
  REQUIRE(f.reg(panel_text("[button id b title Go command \"note $note; flag $on $ $1\"]",
                           "[[note \"two words\"] [on #t]]")) == HF_OK);
  CHECK(f.registry.press(kPlugin, "main", "b"));
  f.run_ui();
  REQUIRE(f.events.size() == 1);
  CHECK(f.events[0].command == "note {two words}; flag 1 $ $1");
}

// Regression (review of PR #198): cmd::Value's list quoting leaves vertical
// tab and form feed bare, and Tcl splits words on them, so the button's
// command got extra arguments.
TEST_CASE("Button command keeps a value with a vertical tab or form feed as one Tcl word (Q-PLUGIN-63)",
          PANEL_TAGS) {
  PanelFixture f{GENERATE(true, false)};
  REQUIRE(f.reg(panel_text("[column children [[text-field id field var note] "
                           "[button id b title Go command \"note $note\"]]]",
                           "[[note \"x\"]]")) == HF_OK);
  struct Row {
    std::string value;
    std::string word;
  };
  for (const Row& row : {Row{"a\fb", "{a\fb}"}, Row{"x\v-flag", "{x\v-flag}"}, Row{"two\fwords here", "{two\fwords here}"},
                         Row{"q\\\f", "q\\\\\\f"}, Row{"}\v", "\\}\\v"}}) {
    INFO(row.value);
    REQUIRE(f.registry.change(kPlugin, "main", "note", panel::Scalar{row.value}));
    REQUIRE(f.registry.press(kPlugin, "main", "b"));
    f.events.clear();
    f.run_ui();
    REQUIRE_FALSE(f.events.empty());
    CHECK(f.events.back().command == "note " + row.word);
  }
}

TEST_CASE("Panel set: variables updated all or nothing (Q-PLUGIN-64)", PANEL_TAGS) {
  PanelFixture f{GENERATE(true, false)};
  REQUIRE(f.reg(kViafixPanel) == HF_OK);
  f.slot->in_init = false;  // updates are accepted at any time
  CHECK(f.set("[set panel main values [[pitch 0.5] [on #t]]]") == HF_OK);
  auto state = f.registry.panel(kPlugin, "main");
  REQUIRE(state.has_value());
  CHECK(std::get<double>(state->values[0]) == 0.5);
  CHECK(std::get<bool>(state->values[2]));
  CHECK(f.set("[set panel main values [[pitch 0.9] [on 3]]]") == HF_E_INVALID_ARG);
  CHECK(f.last_code() == codes::kMalformed);
  CHECK(f.set("[set panel main values [[pitch 0.9] [nope 1]]]") == HF_E_NOT_FOUND);
  CHECK(f.last_code() == codes::kUnknown);
  CHECK(f.set("[set panel other values [[pitch 1.0]]]") == HF_E_NOT_FOUND);
  CHECK(f.set("[set panel main values [[pitch [1]]]]") == HF_E_INVALID_ARG);
  CHECK(f.set("[set panel main]") == HF_E_INVALID_ARG);
  CHECK(f.set("[reset panel main values []]") == HF_E_INVALID_ARG);
  CHECK(f.set("[]") == HF_E_INVALID_ARG);
  state = f.registry.panel(kPlugin, "main");
  CHECK(std::get<double>(state->values[0]) == 0.5);  // unchanged by the refused updates
  CHECK(f.run_ui() == 0);                            // plugin updates post no callback
}

TEST_CASE("Panel replaced whole: the new tree with its initial values (Q-PLUGIN-64)", PANEL_TAGS) {
  PanelFixture f{GENERATE(true, false)};
  REQUIRE(f.reg(kViafixPanel) == HF_OK);
  REQUIRE(f.set("[set panel main values [[pitch 0.5]]]") == HF_OK);
  const auto before = f.registry.revision();
  f.slot->in_init = false;
  CHECK(f.set(panel_text("[label text replaced]", "[[pitch 1]]")) == HF_OK);
  const auto state = f.registry.panel(kPlugin, "main");
  REQUIRE(state.has_value());
  CHECK(state->tree->root().text == "replaced");
  CHECK(std::get<std::int64_t>(state->values[0]) == 1);
  CHECK(f.registry.revision() > before);
  CHECK(f.set(panel_text("[label]", "[]", "unknown")) == HF_E_NOT_FOUND);
  CHECK(f.last_code() == codes::kUnknown);
  CHECK(f.set(panel_text("[canvas]")) == HF_E_INVALID_ARG);
  CHECK(f.registry.panel(kPlugin, "main")->tree->root().text == "replaced");
  CHECK(f.slot->registrations[hefesto::plugin::abi::ExtensionKind::panel] == 1);
}

TEST_CASE("Disable at runtime closes the plugin's panels (registry part)", "[cap:plugin-api][req:Plugin lifecycle]") {
  PanelFixture f{GENERATE(true, false)};
  REQUIRE(f.reg(kViafixPanel) == HF_OK);
  REQUIRE(f.reg(panel_text("[label]", "[]", "second")) == HF_OK);
  CHECK(f.registry.list().size() == 2);
  f.registry.remove_plugin(kPlugin);
  CHECK(f.registry.count(kPlugin) == 0);
  CHECK(f.registry.list().empty());
  CHECK_FALSE(f.registry.press(kPlugin, "main", "stitch"));
}

TEST_CASE("Headless runs accept panel registrations and keep panels inert", HEADLESS_TAGS) {
  PanelFixture f{GENERATE(true, false), /*headless=*/true};
  CHECK(f.registry.headless());
  REQUIRE(f.reg(kViafixPanel) == HF_OK);
  CHECK(f.registry.count(kPlugin) == 1);
  f.slot->in_init = false;
  CHECK(f.set("[set panel main values [[pitch 0.5]]]") == HF_OK);  // still computable
  CHECK(std::get<double>(f.registry.panel(kPlugin, "main")->values[0]) == 0.5);
  CHECK_FALSE(f.registry.press(kPlugin, "main", "stitch"));
  CHECK_FALSE(f.registry.change(kPlugin, "main", "pitch", panel::Scalar{1.0}));
  CHECK(f.ui.tasks.empty());
  CHECK(f.events.empty());
  CHECK(std::get<double>(f.registry.panel(kPlugin, "main")->values[0]) == 0.5);
}

TEST_CASE("Panel registry is safe to read from the UI thread while the plugin updates", PANEL_TAGS) {
  PanelFixture f{GENERATE(true, false)};
  REQUIRE(f.reg(kViafixPanel) == HF_OK);
  f.slot->in_init = false;
  std::vector<hefesto::plugin::test::ValueText> updates;
  for (int k = 0; k < 200; ++k) {
    updates.push_back(PanelFixture::parse("[set panel main values [[pitch " + std::to_string(k) + "]]]"));
  }
  std::atomic<int> failures{0};
  std::thread writer{[&f, &updates, &failures] {
    for (const auto& u : updates) {
      failures += panel::set_from_value(f.registry, *f.slot, u.root()) == HF_OK ? 0 : 1;
    }
  }};
  for (int k = 0; k < 200; ++k) {
    const auto state = f.registry.panel(kPlugin, "main");
    failures += state && std::holds_alternative<double>(state->values[0]) ? 0 : 1;
  }
  writer.join();
  CHECK(failures == 0);
  CHECK(std::get<double>(f.registry.panel(kPlugin, "main")->values[0]) == 199.0);
}

TEST_CASE("Panel choice variable holds only one of its values", PANEL_TAGS) {
  PanelFixture f{GENERATE(true, false)};
  REQUIRE(f.reg(panel_text("[choice id c var mode values [fast exact]]", "[[mode fast]]")) == HF_OK);
  CHECK(f.set("[set panel main values [[mode exact]]]") == HF_OK);
  CHECK(f.set("[set panel main values [[mode slow]]]") == HF_E_INVALID_ARG);
  CHECK(f.last_code() == codes::kMalformed);
  CHECK_FALSE(f.registry.change(kPlugin, "main", "mode", panel::Scalar{std::string{"slow"}}));
  CHECK(f.registry.change(kPlugin, "main", "mode", panel::Scalar{std::string{"fast"}}));
  CHECK(f.run_ui() == 1);
  REQUIRE(f.events.size() == 1);
  CHECK(f.events[0].node == "c");
  CHECK(std::get<std::string>(f.registry.panel(kPlugin, "main")->values[0]) == "fast");
}
