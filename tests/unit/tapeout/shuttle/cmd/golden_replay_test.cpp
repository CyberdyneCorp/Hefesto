// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Replays of the TAPEOUT-SHUTTLE golden cases captured in CI whose oracle
// Hefesto reproduces in-process (openspec/changes/m13-tapeout-shuttle tasks
// 3.7 and 7.3; design D13). They run with the unit tests on the three CI
// platforms against the same expected files:
// - TAPEOUT-SHUTTLE-03: the template tt-support-tools' precheck.py selects
//   for each input info.yaml (expected/program/selection.json) is the one
//   select_tt_template returns;
// - TAPEOUT-SHUTTLE-06: the LEF of the package Hefesto exports for the
//   case's layout is Magic's `lef write` of the same top
//   (expected/magic/<top>.lef), compared as the `lef-text` comparator does
//   (the informative `Diagnostic:` lines removed), with magic-compat ON and
//   OFF.
//
// Owner: GOLDEN.

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/tapeout/shuttle/meta/tinytapeout/info_yaml.hpp"
#include "hefesto/tapeout/shuttle/meta/yaml/yaml.hpp"
#include "hefesto/tapeout/shuttle/profile/sources/source.hpp"
#include "hefesto/tapeout/shuttle/profile/tt_template.hpp"
#include "hefesto/ui/line.hpp"

namespace cmd = hefesto::cmd;
namespace shuttle = hefesto::tapeout::shuttle;
namespace fs = std::filesystem;

namespace {

const fs::path kCases = fs::path{HEFESTO_SOURCE_DIR} / "tests/golden/TAPEOUT/cases";

std::string read_file(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  return out.str();
}

shuttle::ProgramProfile builtin_for(const std::string& tech) {
  const shuttle::BuiltinProfileSource source;
  auto loaded = source.load("tinytapeout-" + tech);
  REQUIRE(loaded.ok());
  return loaded.value();
}

/// The lef-text canonical form: every `Diagnostic:  ...` line removed.
std::string lef_text(const std::string& text) {
  std::istringstream in(text);
  std::string out;
  std::string line;
  while (std::getline(in, line)) {
    if (!line.starts_with("Diagnostic:  ")) {
      out += line + "\n";
    }
  }
  return out;
}

struct Scratch {
  fs::path root;
  Scratch() {
    std::random_device rd;
    root = fs::temp_directory_path() / ("hefesto-shuttle-replay-" + std::to_string(rd()) + std::to_string(rd()));
    fs::create_directories(root);
  }
  Scratch(const Scratch&) = delete;
  Scratch& operator=(const Scratch&) = delete;
  ~Scratch() {
    std::error_code ec;
    fs::remove_all(root, ec);
  }
};

/// A console session on the local disk.
struct Session {
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {}, false, true}};
  hefesto::settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  cmd::CommandRegistry registry;
  hefesto::editor::EditorState editor;
  std::unique_ptr<cmd::Dispatcher> dispatcher;

  explicit Session(bool magic_compat) {
    REQUIRE(cmd::register_all_commands(registry));
    project.compat.magic_compat = magic_compat;
    dispatcher = std::make_unique<cmd::Dispatcher>(registry, services.view(), project, script);
    dispatcher->set_editor(&editor);
  }

  cmd::CommandResult run(std::string_view line) {
    cmd::CommandResult last = cmd::CommandResult::success();
    for (auto& r : hefesto::ui::run_command_line(*dispatcher, line, cmd::Origin::script)) {
      last = std::move(r);
    }
    return last;
  }
};

std::string first_error(const cmd::CommandResult& r) {
  for (const auto& d : r.diagnostics) {
    if (d.severity == hefesto::diag::Severity::error) {
      return d.code + ": " + d.text;
    }
  }
  return {};
}

}  // namespace

TEST_CASE("TAPEOUT-SHUTTLE-03 replay", "[cap:tapeout-shuttle-packages][req:Tiny Tapeout pin template selection]") {
  const fs::path dir = kCases / "TAPEOUT-SHUTTLE-03";
  const auto expected = nlohmann::json::parse(read_file(dir / "expected/program/selection.json"));
  REQUIRE(expected.size() == 6);
  for (const auto& row : expected) {
    const std::string name = row.at("name").get<std::string>();
    const std::string tech = row.at("tech").get<std::string>();
    INFO(name);
    auto document = shuttle::yaml::parse(read_file(dir / "input/selection" / name / "info.yaml"));
    REQUIRE(document.ok());
    shuttle::TtTemplateQuery query = shuttle::tt::InfoYaml::from(document.value()).template_query();
    query.pdk = tech;
    const auto selected = shuttle::select_tt_template(builtin_for(tech), query);
    REQUIRE(selected.ok());
    CHECK(selected.value() == row.at("template_def").get<std::string>());
    CHECK(row.at("exists").get<bool>());
  }
}

TEST_CASE("TAPEOUT-SHUTTLE-06 LEF replay", "[cap:tapeout-shuttle-packages][req:Generated companion views]") {
  const fs::path input = kCases / "TAPEOUT-SHUTTLE-06/input";
  const std::string expected = lef_text(read_file(kCases / "TAPEOUT-SHUTTLE-06/expected/magic/tt_um_hefesto_inv.lef"));
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    const Scratch s;
    fs::create_directories(s.root / "proj/docs");
    fs::copy_file(input / "info.yaml", s.root / "proj/info.yaml");
    std::ofstream(s.root / "proj/docs/info.md") << "# Inverter chain\n";
    Session session{compat};
    REQUIRE(session.run("tech load " + (input / "shuttle130.tech").string() + " -noprompt").ok());
    REQUIRE(session.run("addpath " + input.string()).ok());
    const auto loaded = session.run("load tt_um_hefesto_inv");
    INFO(first_error(loaded));
    REQUIRE(loaded.ok());
    const auto exported = session.run("shuttle export tinytapeout-sky130A " + (s.root / "out").string() +
                                      " -top tt_um_hefesto_inv -project " + (s.root / "proj").string());
    INFO(first_error(exported));
    REQUIRE(exported.ok());
    CHECK(lef_text(read_file(s.root / "out/lef/tt_um_hefesto_inv.lef")) == expected);
  }
}
