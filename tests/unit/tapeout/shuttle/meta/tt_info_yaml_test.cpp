// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// tt::InfoYaml and tt::validate (spec "Tiny Tapeout metadata"; tt-support-tools
// @ 9d13ff3e project_info.py and precheck/precheck.py; TAPEOUT-SHUTTLE-05's
// inputs with hand-derived expectations, the CI capture being the oracle).
// Validation takes no compat setting: the same in both magic-compat modes.
//
// Owner: META (openspec/changes/m13-tapeout-shuttle tasks.md 4.3).

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "hefesto/tapeout/shuttle/meta/tinytapeout/info_yaml.hpp"
#include "hefesto/tapeout/shuttle/meta/yaml/yaml.hpp"
#include "meta_fixture.hpp"

namespace shuttle = hefesto::tapeout::shuttle;
namespace tt = hefesto::tapeout::shuttle::tt;
namespace yaml = hefesto::tapeout::shuttle::yaml;
using hefesto::test::shuttle_meta::template_info_yaml;

namespace {

shuttle::ProgramProfile tt_profile() {
  shuttle::ProgramProfile profile;
  profile.id = "tinytapeout-sky130A";
  for (const char* name : {"1x1", "1x2", "2x2", "3x2", "4x2", "6x2", "8x2"}) {
    shuttle::Slot slot;
    slot.name = name;
    profile.slots.push_back(slot);
  }
  return profile;
}

/// The template with the project fields a user fills in.
yaml::Document filled_template() {
  auto doc = yaml::parse(template_info_yaml());
  REQUIRE(doc.ok());
  yaml::Document d = std::move(doc).value();
  REQUIRE(d.set({"project", "title"}, "Hefesto inverter").ok());
  REQUIRE(d.set({"project", "author"}, "L. Forge").ok());
  REQUIRE(d.set({"project", "description"}, "An inverter chain").ok());
  REQUIRE(d.set({"project", "top_module"}, "tt_um_hefesto_inv").ok());
  return d;
}

std::vector<std::string> texts(const std::vector<hefesto::diag::Diagnostic>& diagnostics) {
  std::vector<std::string> out;
  for (const auto& d : diagnostics) {
    out.push_back(d.text);
  }
  return out;
}

std::vector<std::string> validate_text(std::string_view text, const tt::ValidateOptions& options = {}) {
  auto doc = yaml::parse(text);
  REQUIRE(doc.ok());
  return texts(tt::validate(tt::InfoYaml::from(doc.value()), tt_profile(), options));
}

std::string pinout(bool with_ua) {
  std::string out = "pinout:\n";
  for (const char* group : {"ui", "uo", "uio"}) {
    for (int i = 0; i < 8; ++i) {
      out += std::string{"  "} + group + "[" + std::to_string(i) + "]: \"\"\n";
    }
  }
  for (int i = 0; with_ua && i < 6; ++i) {
    out += "  ua[" + std::to_string(i) + "]: \"\"\n";
  }
  return out;
}

std::string project(std::string_view extra) {
  return std::string{"project:\n  title: \"t\"\n  author: \"a\"\n  description: \"d\"\n  language: \"Verilog\"\n"
                     "  clock_hz: 0\n  tiles: \"1x1\"\n  top_module: \"tt_um_x\"\n  source_files:\n    - \"project.v\"\n"} +
         std::string{extra};
}

}  // namespace

TEST_CASE("the filled ttsky template validates and gives its template query",
          "[cap:tapeout-shuttle-packages][req:Tiny Tapeout metadata]") {
  const auto info = tt::InfoYaml::from(filled_template());
  CHECK(info.top_module == "tt_um_hefesto_inv");
  CHECK(info.tiles == "1x1");
  CHECK(info.language == "Verilog");
  CHECK(info.source_files == std::vector<std::string>{"project.v"});
  CHECK(info.yaml_version == 6);
  CHECK(tt::validate(info, tt_profile(), {.gds_file = "gds/tt_um_hefesto_inv.gds"}).empty());
  const shuttle::TtTemplateQuery query = info.template_query();
  CHECK(query.tiles == "1x1");
  CHECK(query.analog_pins == 0);
  CHECK_FALSE(query.uses_vapwr);
  CHECK(query.pdk.empty());
}

TEST_CASE("the unfilled template reports tt-support-tools' empty-field messages",
          "[cap:tapeout-shuttle-packages][req:Tiny Tapeout metadata]") {
  CHECK(validate_text(template_info_yaml()) ==
        std::vector<std::string>{"Project title cannot be empty", "Project author cannot be empty",
                                 "Project description cannot be empty"});
}

TEST_CASE("VAPWR without analog pins", "[cap:tapeout-shuttle-packages][req:Tiny Tapeout metadata]") {
  // Spec scenario "VAPWR without analog pins"; TAPEOUT-SHUTTLE-05 input 1.
  auto doc = filled_template();
  REQUIRE(doc.set({"project", "uses_vapwr"}, yaml::Scalar::of(true)).ok());
  REQUIRE(doc.set({"project", "analog_pins"}, yaml::Scalar::of(std::int64_t{0})).ok());
  const auto info = tt::InfoYaml::from(doc);
  CHECK(info.uses_vapwr);
  const auto diagnostics = tt::validate(info, tt_profile());
  REQUIRE(diagnostics.size() == 1);
  CHECK(diagnostics[0].code == "TAPEOUT-SHUTTLE-232");
  CHECK(diagnostics[0].text == "Projects with VAPWR power need at least one analog pin");
  // The legacy key name uses_3v3 counts too.
  CHECK(validate_text(project("  uses_3v3: true\n") + pinout(false) + "yaml_version: 6\n") ==
        std::vector<std::string>{"Projects with VAPWR power need at least one analog pin"});
  // With analog pins and the six ua keys, VAPWR is fine.
  CHECK(validate_text(project("  analog_pins: 1\n  uses_vapwr: true\n") + pinout(true) + "yaml_version: 6\n").empty());
}

TEST_CASE("a missing pinout key is reported with tt-support-tools' message",
          "[cap:tapeout-shuttle-packages][req:Tiny Tapeout metadata]") {
  // TAPEOUT-SHUTTLE-05 input 2.
  std::string pins = pinout(false);
  pins.erase(pins.find("  uo[3]: \"\"\n"), 12);
  CHECK(validate_text(project("") + pins + "yaml_version: 6\n") ==
        std::vector<std::string>{"Missing 'uo[3]' in 'pinout' section"});
  // An empty value counts as missing and stays an invalid key (PinoutSection).
  pins = pinout(false);
  pins.replace(pins.find("  ui[0]: \"\""), 11, "  ui[0]:");
  CHECK(validate_text(project("") + pins + "yaml_version: 6\n") ==
        std::vector<std::string>{"Missing 'ui[0]' in 'pinout' section",
                                 "Invalid keys ['ui[0]'] in 'pinout' section. Please remove them."});
  CHECK(validate_text(project("") + pinout(false) + "  extra: \"x\"\nyaml_version: 6\n") ==
        std::vector<std::string>{"Invalid keys ['extra'] in 'pinout' section. Please remove them."});
}

TEST_CASE("analog pins need the six ua pinout keys", "[cap:tapeout-shuttle-packages][req:Tiny Tapeout metadata]") {
  const auto errors = validate_text(project("  analog_pins: 2\n") + pinout(false) + "yaml_version: 6\n");
  REQUIRE(errors.size() == 6);
  CHECK(errors[0] == "Missing 'ua[0]' in 'pinout' section");
  CHECK(errors[5] == "Missing 'ua[5]' in 'pinout' section");
  // Without analog pins the ua keys are optional, as in tt-support-tools.
  CHECK(validate_text(project("") + pinout(true) + "yaml_version: 6\n").empty());
  CHECK(validate_text(project("  analog_pins: 7\n") + pinout(false) + "yaml_version: 6\n") ==
        std::vector<std::string>{"Invalid value for 'analog_pins' in 'project' section, must be between 0 and 6"});
  CHECK(validate_text(project("  analog_pins: \"2\"\n") + pinout(false) + "yaml_version: 6\n") ==
        std::vector<std::string>{"Invalid value for 'analog_pins' in 'project' section, must be an integer"});
}

TEST_CASE("top_module must start with tt_um_ and equal the GDS stem",
          "[cap:tapeout-shuttle-packages][req:Tiny Tapeout metadata]") {
  // TAPEOUT-SHUTTLE-05 input 3.
  auto doc = filled_template();
  REQUIRE(doc.set({"project", "top_module"}, "inverter").ok());
  const auto diagnostics = tt::validate(tt::InfoYaml::from(doc), tt_profile());
  REQUIRE(diagnostics.size() == 1);
  CHECK(diagnostics[0].code == "TAPEOUT-SHUTTLE-231");
  CHECK(diagnostics[0].text == "Top module must start with 'tt_um_' (e.g. tt_um_my_project)");

  const auto info = tt::InfoYaml::from(filled_template());
  const auto stem = tt::validate(info, tt_profile(), {.gds_file = "runs/wokwi/final/gds/inv_top.gds"});
  REQUIRE(stem.size() == 1);
  CHECK(stem[0].code == "TAPEOUT-SHUTTLE-235");
  CHECK(stem[0].text == "The GDS file stem 'inv_top' must equal top_module 'tt_um_hefesto_inv'");
  CHECK(tt::validate(info, tt_profile(), {.gds_file = "tt_um_hefesto_inv.oas"}).empty());
  CHECK(tt::validate(info, tt_profile(), {.gds_file = "gds/tt_um_hefesto_inv.gds.gz"}).empty());
}

TEST_CASE("yaml_version must be 6", "[cap:tapeout-shuttle-packages][req:Tiny Tapeout metadata]") {
  CHECK(validate_text(project("") + pinout(false)) == std::vector<std::string>{"Missing 'yaml_version'"});
  CHECK(validate_text(project("") + pinout(false) + "yaml_version: 5\n") ==
        std::vector<std::string>{"Unsupported YAML version: 5, expected 6"});
  CHECK(validate_text(project("") + pinout(false) + "yaml_version: \"6\"\n") ==
        std::vector<std::string>{"Unsupported YAML version: 6, expected 6"});
}

TEST_CASE("missing sections and keys use tt-support-tools' texts", "[cap:tapeout-shuttle-packages][req:Tiny Tapeout metadata]") {
  CHECK(validate_text("yaml_version: 6\n") == std::vector<std::string>{"Missing 'project' section"});
  CHECK(validate_text("project:\n  x: 1\nyaml_version: 6\n") ==
        std::vector<std::string>{"Missing key 'title' in 'project' section", "Missing key 'author' in 'project' section",
                                 "Missing key 'description' in 'project' section",
                                 "Missing key 'tiles' in 'project' section", "Missing key 'language' in 'project' section",
                                 "Missing key 'clock_hz' in 'project' section", "Missing 'pinout' section"});
  CHECK(validate_text(project("") + pinout(false) + "yaml_version: 6\n").empty());
  std::string bad = project("") + pinout(false) + "yaml_version: 6\n";
  bad.replace(bad.find("tiles: \"1x1\""), 12, "tiles: \"5x5\"");
  bad.replace(bad.find("clock_hz: 0"), 11, "clock_hz: fast");
  CHECK(validate_text(bad) ==
        std::vector<std::string>{"Invalid value for 'tiles' in 'project' section: 5x5",
                                 "Invalid value for 'clock_hz' in 'project' section, must be an integer"});
  std::string no_sources = project("") + pinout(false) + "yaml_version: 6\n";
  no_sources.replace(no_sources.find("  source_files:\n    - \"project.v\"\n"), 34, "  source_files: []\n");
  CHECK(validate_text(no_sources) == std::vector<std::string>{"No source files specified"});
}

TEST_CASE("a Wokwi project derives its top module", "[cap:tapeout-shuttle-packages][req:Tiny Tapeout metadata]") {
  const std::string text = "project:\n  title: t\n  author: a\n  description: d\n  language: Wokwi\n  wokwi_id: 1234\n"
                           "  clock_hz: 0\n  tiles: 1x1\n" +
                           pinout(false) + "yaml_version: 6\n";
  auto doc = yaml::parse(text);
  REQUIRE(doc.ok());
  const auto info = tt::InfoYaml::from(doc.value());
  CHECK(info.top_module == "tt_um_wokwi_1234");
  CHECK(tt::validate(info, tt_profile(), {.gds_file = "tt_um_wokwi_1234.gds"}).empty());
  std::string zero = text;
  zero.replace(zero.find("wokwi_id: 1234"), 14, "wokwi_id: \"0\"");
  CHECK(validate_text(zero) == std::vector<std::string>{"Please provide a valid Wokwi project ID"});
}

// Regression (round-1 review): the GDS stem of a Wokwi project was always
// compared with tt_um_wokwi_<id>; precheck.py uses top_module when present.
TEST_CASE("Wokwi project with a top_module key: the GDS stem follows top_module",
          "[cap:tapeout-shuttle-packages][req:Tiny Tapeout metadata]") {
  const std::string text = "project:\n  title: t\n  author: a\n  description: d\n  language: Wokwi\n  wokwi_id: 1234\n"
                           "  top_module: \"tt_um_custom\"\n  clock_hz: 0\n  tiles: 1x1\n" +
                           pinout(false) + "yaml_version: 6\n";
  auto doc = yaml::parse(text);
  REQUIRE(doc.ok());
  const auto info = tt::InfoYaml::from(doc.value());
  CHECK(info.top_module == "tt_um_wokwi_1234");  // project_info.py's top module
  CHECK(tt::validate(info, tt_profile(), {.gds_file = "gds/tt_um_custom.gds"}).empty());
  const auto stem = tt::validate(info, tt_profile(), {.gds_file = "gds/tt_um_wokwi_1234.gds"});
  REQUIRE(stem.size() == 1);
  CHECK(stem[0].text == "The GDS file stem 'tt_um_wokwi_1234' must equal top_module 'tt_um_custom'");
}

TEST_CASE("unknown keys are preserved through validation and edits",
          "[cap:tapeout-shuttle-packages][req:Tiny Tapeout metadata]") {
  const std::string text = project("  doc_link: \"https://example.org\"\n  custom: {}\n") + pinout(false) +
                           "yaml_version: 6\n# trailing comment\nhefesto_extra: 1\n";
  auto doc = yaml::parse(text);
  REQUIRE(doc.ok());
  auto info = tt::InfoYaml::from(doc.value());
  CHECK(tt::validate(info, tt_profile()).empty());
  REQUIRE(info.document.set({"project", "tiles"}, "2x2").ok());
  const std::string written = yaml::write(info.document);
  CHECK(written.find("  custom: {}\n") != std::string::npos);
  CHECK(written.ends_with("yaml_version: 6\n# trailing comment\nhefesto_extra: 1\n"));
  CHECK(tt::InfoYaml::from(info.document).tiles == "2x2");
}
