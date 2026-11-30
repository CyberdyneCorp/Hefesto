// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The PostScript writer against a Magic capture whose output
// tests/golden/deviations.toml masks as a whole (capability plot-output;
// tasks.md 6.3). MISC-PLOT-03's c.ps differs from Magic's only in the
// escaped '(' of one label (Q-MISC-42, fixed in both modes); every other
// byte is compared here.
//
// Owner: PS.

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <string_view>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/ui/line.hpp"
#include "hefesto/view/window.hpp"

namespace fs = std::filesystem;

namespace {

std::string read_file(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  std::ostringstream s;
  s << in.rdbuf();
  return s.str();
}

fs::path case_dir(std::string_view id) {
  return fs::path{HEFESTO_SOURCE_DIR} / "tests/golden/MISC/cases" / std::string{id};
}

/// A session that ran the setup lines of a MISC-PLOT case script, with a
/// scratch directory for the plot.
struct CaseSession {
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {}, false, true}};
  hefesto::settings::ProjectSettings project;
  hefesto::cmd::ScriptSession script{project};
  hefesto::cmd::CommandRegistry registry;
  hefesto::editor::EditorState editor;
  std::unique_ptr<hefesto::cmd::Dispatcher> dispatcher;
  fs::path input;
  fs::path dir;

  CaseSession(std::string_view id, std::string_view tech, bool magic_compat) : input(case_dir(id) / "input") {
    std::random_device rd;
    dir = fs::temp_directory_path() / ("hefesto-psgold-" + std::to_string(rd()) + std::to_string(rd()));
    fs::create_directories(dir);
    project.compat.magic_compat = magic_compat;
    REQUIRE(hefesto::cmd::register_all_commands(registry));
    dispatcher = std::make_unique<hefesto::cmd::Dispatcher>(registry, services.view(), project, script);
    dispatcher->set_editor(&editor);
    ok("addpath " + input.string());
    ok("tech load " + (input / std::string{tech}).string() + " -noprompt");
    ok("load top");
    if (editor.windows.size() == 0) {
      hefesto::db::CellDef* top = editor.cells.find("top");
      REQUIRE(top != nullptr);
      REQUIRE(editor.windows.open(top, hefesto::view::ScreenRect{0, 0, 511, 483}).ok());
    }
  }
  CaseSession(const CaseSession&) = delete;
  CaseSession& operator=(const CaseSession&) = delete;
  ~CaseSession() {
    std::error_code ec;
    fs::remove_all(dir, ec);
  }

  void ok(const std::string& line) {
    for (const auto& r : hefesto::ui::run_command_line(*dispatcher, line, hefesto::cmd::Origin::script)) {
      INFO(line << " -> " << (r.diagnostics.empty() ? std::string{} : r.diagnostics.back().text));
      REQUIRE(r.ok());
    }
  }
};

/// `text` with every `\(` written as Magic writes it, `(`.
std::string unescape_parens(std::string text) {
  for (std::size_t at = text.find("\\("); at != std::string::npos; at = text.find("\\(", at)) {
    text.erase(at, 1);
  }
  return text;
}

}  // namespace

TEST_CASE("PostScript writer matches MISC-PLOT-03 apart from the escaped label parenthesis",
          "[cap:plot-output][req:PostScript labels]") {
  const std::string expected = read_file(case_dir("MISC-PLOT-03") / "expected" / "c.ps");
  REQUIRE_FALSE(expected.empty());
  // magic-compat ON, as the golden replay runs (OFF moves the label margins
  // and so the BoundingBox and the translation, Q-MISC-43).
  CaseSession s("MISC-PLOT-03", "plottest", true);
  s.ok("box 90 90 210 200");
  s.ok("plot postscript " + (s.dir / "c.ps").string());
  const std::string actual = read_file(s.dir / "c.ps");
  CHECK(actual.find("(lab\\(1) ") != std::string::npos);  // Q-MISC-42: the '(' is escaped
  CHECK(unescape_parens(actual) == expected);
}
