// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `fillgen` and `density` commands (tasks.md 9.1) through a dispatcher
// over an IHP-named technology (so the bundled ihp.json applies) whose
// `gdsii` style writes m1 as 8/0 and nwell as the 189/0 prBoundary.
//
// Owner: COMMANDS.

#include <catch2/catch_test_macros.hpp>

#include <fstream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "hefesto/app/settings_stack.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/db/paint.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/tapeout/fill/cell/fill_cell.hpp"
#include "hefesto/tapeout/fill/cmd/commands.hpp"
#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tapeout/fill/recipe/limits.hpp"
#include "hefesto/tapeout/fill/recipe/catalog.hpp"
#include "hefesto/tech/technology.hpp"

namespace cmd = hefesto::cmd;
namespace db = hefesto::db;
namespace fill = hefesto::tapeout::fill;
namespace mask = hefesto::mask;
namespace tech = hefesto::tech;

namespace {

constexpr const char* kCommands = "[cap:tapeout-fill-and-density][req:Fill and density commands]";

struct CommandFixture {
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {}, true, true}};
  hefesto::settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  hefesto::editor::EditorState ed;
  cmd::CommandRegistry registry;
  std::unique_ptr<cmd::Dispatcher> dispatcher;
  tech::TileType nwell = 0;
  tech::TileType m1 = 0;
  tech::TileType m2 = 0;
  db::CellDef* top = nullptr;

  CommandFixture() {
    tech::TechnologyBuilder b;
    b.set_name("ihp-sg13g2");
    REQUIRE(b.add_plane("well").ok());
    REQUIRE(b.add_plane("metal1").ok());
    REQUIRE(b.add_plane("metal2").ok());
    nwell = b.add_type("well", "nwell").value();
    m1 = b.add_type("metal1", "m1").value();
    m2 = b.add_type("metal2", "m2").value();
    ed.technology = b.finalize().value();
    mask::OutputStyle s;
    s.name = "gdsii";
    s.scale.scale_factor = 1;
    layer(s, "prBoundary", nwell, 189, 0);
    layer(s, "Metal1", m1, 8, 0);
    layer(s, "Metal2", m2, 10, 0);
    s.radius = s.compute_halo();
    auto shared = std::make_shared<const mask::OutputStyle>(s);
    ed.mask.output_styles.styles = {shared};
    ed.mask.output_styles.base = {shared};
    ed.mask.output_styles.current = 0;
    REQUIRE(fill::register_commands(registry));
    dispatcher = std::make_unique<cmd::Dispatcher>(registry, services.view(), project, script);
    dispatcher->set_editor(&ed);
    auto made = ed.cells.create("chip", ed.technology->plane_count());
    REQUIRE(made.ok());
    top = made.value();
    top->flags().available = true;
    ed.edit_cell = top;
    paint(*top, nwell, db::Rect{0, 0, 100'000, 100'000});  // 1 mm at 10 nm per unit
    paint(*top, m1, db::Rect{0, 0, 40'000, 100'000});
  }

  static void layer(mask::OutputStyle& s, std::string name, tech::TileType type, int l, int d) {
    mask::LayerOp op;
    op.kind = mask::OpKind::op_or;
    op.types.set(type);
    mask::OutputLayer out;
    out.name = std::move(name);
    out.ops = {op};
    out.gds = mask::GdsLayer{l, d};
    s.layers.push_back(std::move(out));
  }

  void paint(db::CellDef& def, tech::TileType type, const db::Rect& r) {
    REQUIRE(db::paint_type(def, *ed.technology, r, type).ok());
    db::recompute_bbox(def);
  }

  cmd::CommandResult run(std::string name, std::vector<std::string> args) {
    cmd::Invocation inv;
    inv.name = std::move(name);
    inv.args = std::move(args);
    return dispatcher->execute(inv);
  }

  std::string read(const std::string& path) {
    auto text = services.view().files.read(path);
    REQUIRE(text.ok());
    return text.value();
  }
};

std::string first_code(const cmd::CommandResult& r) { return r.diagnostics.empty() ? "" : r.diagnostics.front().code; }

}  // namespace

TEST_CASE("Fill status in a script", kCommands) {
  // Spec scenario: fill generated, then a met2 wire painted: `stale`.
  CommandFixture f;
  CHECK(f.run("fillgen", {"status"}).value.to_string() == "none");
  auto fill_cell = f.ed.cells.create("chip_fill", f.ed.technology->plane_count());
  REQUIRE(fill_cell.ok());
  fill_cell.value()->flags().available = true;
  REQUIRE(db::place(*f.top, *fill_cell.value(), db::PlaceOptions{}).ok());
  db::set_property(*f.top, fill::kFillDigestProperty,
                   fill::digest_property_value(fill::fill_digest(f.ed, *f.top), "ihp-native"));
  CHECK(f.run("fillgen", {"status"}).value.to_string() == "current");
  f.paint(*f.top, f.m2, db::Rect{0, 0, 10, 1000});
  CHECK(f.run("fillgen", {"status"}).value.to_string() == "stale");
  CHECK(first_code(f.run("fillgen", {"status", "extra"})) == hefesto::diag::codes::kCmdUsage);
}

TEST_CASE("Headless density failure", kCommands) {
  // Spec scenario, the command part: a failing rule gives `fail`, the
  // reports are written and the headless status is 10.
  CommandFixture f;
  const auto result = f.run("density", {"check", "-o", "/out"});
  INFO(first_code(result));
  REQUIRE(result.ok());
  CHECK(result.value.to_string() == "fail");  // no Activ, GatPoly, Metal2..5
  CHECK(fill::cli_status(result) == fill::kCliRuleFailure);
  const auto json = nlohmann::json::parse(f.read("/out/chip.json"));
  CHECK(json["schema"] == "hefesto.density/1");
  CHECK(json["rule_set"] == "ihp-density");
  CHECK(json["boundary_source"] == "prBoundary");
  bool saw_m1 = false;
  for (const auto& rule : json["rules"]) {
    if (rule["id"] == "M1.j") {
      saw_m1 = true;
      CHECK(rule["value"].get<double>() == 0.4);
      CHECK(rule["pass"] == true);
      CHECK(rule["label"] == "native (not sign-off)");
    }
  }
  CHECK(saw_m1);
  CHECK(f.read("/out/chip.txt").find("Verdict: FAIL") != std::string::npos);
  // `density report` prints the last report.
  const auto text = f.run("density", {"report"});
  REQUIRE(text.ok());
  CHECK(text.value.to_string().find("M1.j") != std::string::npos);
  const auto as_json = f.run("density", {"report", "json"});
  REQUIRE(as_json.ok());
  CHECK(nlohmann::json::parse(as_json.value.to_string())["rule_set"] == "ihp-density");
  CHECK(fill::cli_status(cmd::CommandResult::success(cmd::Value{"pass"})) == fill::kCliPass);
}

TEST_CASE("density check with an unknown rule set or option fails", kCommands) {
  CommandFixture f;
  CHECK(first_code(f.run("density", {"check", "-rules", "nope"})) == fill::codes::kNoRuleSet);
  CHECK(first_code(f.run("density", {"check", "-bogus"})) == hefesto::diag::codes::kCmdUsage);
  CHECK(first_code(f.run("density", {"report", "xml"})) == hefesto::diag::codes::kCmdUsage);
  CHECK(first_code(f.run("density", {})) == hefesto::diag::codes::kCmdUsage);
}

TEST_CASE("density report belongs to its session", kCommands) {
  // Regression: the reports were kept by the session's address, so a new
  // session at the address of a closed one printed the old report.
  auto first = std::make_unique<std::optional<CommandFixture>>();
  for (int round = 0; round < 2; ++round) {
    CommandFixture& f = first->emplace();
    CHECK(first_code(f.run("density", {"report"})) == fill::codes::kNoRuleSet);  // nothing run yet
    REQUIRE(f.run("density", {"check", "-o", "/out"}).ok());
    CHECK(f.run("density", {"report"}).ok());
  }
}

TEST_CASE("density rules lists the rule sets and writes the gf180mcu rules of TAPEOUT-FILL-DEN-10", kCommands) {
  CommandFixture f;
  const auto rows = f.run("density", {"rules"});
  REQUIRE(rows.ok());
  CHECK(rows.value.to_string().find("ihp-density native 1") != std::string::npos);
  // The Hefesto side of TAPEOUT-FILL-DEN-10: every rule the deck capture
  // lists, with its scope and bounds (the density-json:tol projection).
  const auto written = f.run("density", {"rules", "gf180mcuD", "-json", "/out/rules.json"});
  INFO(first_code(written));
  REQUIRE(written.ok());
  const auto actual = nlohmann::json::parse(f.read("/out/rules.json"));
  std::ifstream in(std::string{HEFESTO_SOURCE_DIR} +
                   "/tests/golden/TAPEOUT/cases/TAPEOUT-FILL-DEN-10/expected/rules.json");
  std::stringstream text;
  text << in.rdbuf();
  const auto expected = nlohmann::json::parse(text.str());
  CHECK(actual["schema"] == expected["schema"]);
  for (const auto& want : expected["rules"]) {
    INFO(want["id"].get<std::string>());
    const auto got = std::find_if(actual["rules"].begin(), actual["rules"].end(),
                                  [&](const auto& r) { return r["id"] == want["id"]; });
    REQUIRE(got != actual["rules"].end());
    CHECK((*got)["scope"] == want["scope"]);
    for (const char* bound : {"min", "max"}) {
      if (want.contains(bound)) {
        CHECK(std::abs((*got)[bound].get<double>() - want[bound].get<double>()) <= 0.001);
      }
    }
  }
}

TEST_CASE("fillgen recipe list and show", kCommands) {
  CommandFixture f;
  const auto list = f.run("fillgen", {"recipe", "list"});
  REQUIRE(list.ok());
  CHECK(list.value.to_string().find("ihp-native native") != std::string::npos);
  const auto gf = f.run("fillgen", {"recipe", "list", "gf180mcuD"});
  REQUIRE(gf.ok());
  CHECK(gf.value.to_string().find("gf180mcu-metfill magic-paint-style") != std::string::npos);
  const auto show = f.run("fillgen", {"recipe", "show", "ihp-native"});
  REQUIRE(show.ok());
  CHECK(show.value.to_string().find("rule_set ihp-density") != std::string::npos);
  CHECK(first_code(f.run("fillgen", {"recipe", "show", "nope"})) == fill::codes::kNoRecipe);
  CHECK(first_code(f.run("fillgen", {"recipe"})) == hefesto::diag::codes::kCmdUsage);
}

TEST_CASE("fillgen nofill marks uses on the root cell", "[cap:tapeout-fill-and-density][req:Fill blockage and protected regions]") {
  CommandFixture f;
  auto block = f.ed.cells.create("analog", f.ed.technology->plane_count());
  REQUIRE(block.ok());
  block.value()->flags().available = true;
  db::PlaceOptions at;
  at.id = "u1";
  REQUIRE(db::place(*f.top, *block.value(), at).ok());
  const auto added = f.run("fillgen", {"nofill", "add", "u1"});
  REQUIRE(added.ok());
  CHECK(added.value.to_string() == "u1");
  CHECK(f.run("fillgen", {"nofill", "list"}).value.to_string() == "u1");
  CHECK(first_code(f.run("fillgen", {"nofill", "add", "ghost"})) == fill::codes::kNoFillUse);
  CHECK(first_code(f.run("fillgen", {"nofill", "add"})) == fill::codes::kNoFillUse);  // none current
  REQUIRE(f.run("fillgen", {"nofill", "remove", "u1"}).ok());
  CHECK(f.run("fillgen", {"nofill", "list"}).value.to_string().empty());
}

TEST_CASE("fillgen run checks its options and the session's recipe", kCommands) {
  CommandFixture f;
  CHECK(first_code(f.run("fillgen", {"run", "-gds_layers", "x77"})) == hefesto::diag::codes::kCmdUsage);
  CHECK(first_code(f.run("fillgen", {"run", "a.gds", "b.gds"})) == hefesto::diag::codes::kCmdUsage);
  CHECK(first_code(f.run("fillgen", {"clear", "a.gds"})) == hefesto::diag::codes::kCmdUsage);
  // The fixture's PDK (ihp-sg13g2) fills with the native recipe, which needs a GDS output style of the
  // technology (the fixture has none); an unknown recipe id is TAPEOUT-FILLGEN-001 too.
  CHECK(first_code(f.run("fillgen", {"run", "-gds_layers", "x28", "-keep"})) == fill::codes::kNoRecipe);
  CHECK(first_code(f.run("fillgen", {"run", "-recipe", "no-such-recipe"})) == fill::codes::kNoRecipe);
  CHECK(fill::cli_fill_words(fill::CliFillOptions{"chip.gds", std::nullopt, true, "x28", std::nullopt}) ==
        std::vector<std::string>{"fillgen", "run", "chip.gds", "-gds_layers", "x28", "-keep"});
  CHECK(fill::cli_density_words(fill::CliDensityOptions{"chip.gds", "ihp-density", std::nullopt}) ==
        std::vector<std::string>{"density", "check", "chip.gds", "-rules", "ihp-density"});
}

TEST_CASE("the setting tapeout.fill.recipes names the project's data file",
          "[cap:tapeout-fill-and-density][req:Fill recipe and rule-set data]") {
  CommandFixture f;
  const auto rows = [&f] { return f.run("fillgen", {"recipe", "list"}).value.to_string(); };
  const std::string bundled = rows();
  f.ed.settings.set(hefesto::app::SettingLayer::project, fill::kRecipesSetting, "/proj/fill.json");
  // A missing or invalid file is reported and the bundled recipes stay.
  const auto missing = f.run("fillgen", {"recipe", "list"});
  REQUIRE(missing.ok());
  CHECK(missing.value.to_string() == bundled);
  CHECK(first_code(missing) == hefesto::diag::codes::kPlatformNotFound);
  REQUIRE(f.services.view().files.create_directories("/proj").ok());
  REQUIRE(f.services.view().files.write_atomic("/proj/fill.json", R"({"schema": 1, "recipe": []})").ok());
  const auto invalid = f.run("fillgen", {"recipe", "list"});
  CHECK(invalid.value.to_string() == bundled);
  CHECK(first_code(invalid) == fill::codes::kInvalidRecipeFile);
  CHECK(first_code(f.run("density", {"rules"})) == fill::codes::kInvalidRecipeFile);
  std::string text{fill::bundled_file("ihp").value()};
  const std::string id = fill::load_catalog({nullptr, "ihp-sg13g2", {}, {}}, {}).value().recipes.front().id;
  text.replace(text.find('"' + id + '"'), id.size() + 2, "\"my-recipe\"");
  REQUIRE(f.services.view().files.write_atomic("/proj/fill.json", text).ok());
  CHECK(rows().starts_with("{my-recipe"));
  CHECK(rows().find("/proj/fill.json") != std::string::npos);
  CHECK(f.run("fillgen", {"recipe", "show", "my-recipe"}).ok());
  CHECK(f.run("fillgen", {"recipe", "show", id}).ok());  // the bundled file still adds its own ids
}

TEST_CASE("the setting tapeout.fill.max-shapes caps a run", "[cap:tapeout-fill-and-density][req:Fill and density input limits]") {
  CHECK(fill::parse_max_shapes("1").value() == 1);
  CHECK(fill::parse_max_shapes("1000000000").value() == 1'000'000'000);
  for (const char* bad : {"", "0", "-1", "1000000001", "99999999999999999999999", "5x", " 5", "1e6"}) {
    INFO(bad);
    REQUIRE_FALSE(fill::parse_max_shapes(bad).ok());
    CHECK(fill::parse_max_shapes(bad).error().code == fill::codes::kFillLimit);
  }
  CommandFixture f;
  f.ed.settings.set(hefesto::app::SettingLayer::project, fill::kMaxShapesSetting, "lots");
  CHECK(first_code(f.run("fillgen", {"run"})) == fill::codes::kFillLimit);
}
