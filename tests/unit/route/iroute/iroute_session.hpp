// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// A command session for the `iroute route` and `*iroute` / `*mzroute`
// tests: the route test technology (route_tech_fixture.hpp) with an
// `irouter` style, a cell loaded with the real `load` command and made the
// edit cell, one layout window on it, and the report text (stdout,
// info diagnostics) and TxError text (stderr) of each command line. With
// `with_tcl` the project's Tcl interpreter is opened and every command
// bound, so scripts can `source` files.
//
// Owner: IROUTE.

#pragma once

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "../tech/route_tech_fixture.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/script/binding/bind.hpp"
#include "hefesto/script/project.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/tech/technology.hpp"
#include "hefesto/ui/line.hpp"

namespace hefesto::route::test {

// DRC of the fixture: metal1 and metal2 width 3, metal1 spacing 3, metal2
// spacing 4, m2c width 2.
inline constexpr std::string_view kIrouteStyle =
    "style irouter\n"
    "layer m2 32 64 256 1\n"
    "layer m1 64 32 256 1\n"
    "contact m2c metal1 metal2 1024\n";

/// Two metal1 terminals A and B 100 apart (LEG-MZ-03's layout).
inline constexpr std::string_view kTwoLabels =
    "magic\ntech routetest\ntimestamp 0\n"
    "<< metal1 >>\nrect 0 0 4 4\nrect 100 0 104 4\nrect 100 40 104 44\n"
    "<< labels >>\nrlabel metal1 0 0 4 4 0 A\nrlabel metal1 100 0 104 4 0 B\n<< end >>\n";

/// A and B already joined by metal1 (LEG-MZ-10's layout).
inline constexpr std::string_view kConnected =
    "magic\ntech routetest\ntimestamp 0\n"
    "<< metal1 >>\nrect 0 0 104 4\n"
    "<< labels >>\nrlabel metal1 0 0 4 4 0 A\nrlabel metal1 100 0 104 4 0 B\n<< end >>\n";

/// metal1 and metal2 of two unconnected nodes under (2, 2) (LEG-MZ-28's layout).
inline constexpr std::string_view kTwoNodes =
    "magic\ntech routetest\ntimestamp 0\n"
    "<< metal1 >>\nrect 0 0 4 4\nrect 100 0 104 4\n<< metal2 >>\nrect 0 0 4 4\n"
    "<< labels >>\nrlabel metal1 100 0 104 4 0 B\n<< end >>\n";

/// What one command line printed.
struct Printed {
  std::string out;
  std::string err;
  std::vector<cmd::CommandResult> results;

  /// The scripting result of the last command.
  [[nodiscard]] std::string value() const { return results.empty() ? std::string{} : results.back().value.to_string(); }
};

struct IrouteSession {
  platform::PortableServices services{platform::PortableOptions{{}, {}, true, true}};
  settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  cmd::CommandRegistry registry;
  editor::EditorState editor;
  std::unique_ptr<cmd::Dispatcher> dispatcher;
  db::CellDef* top = nullptr;

  explicit IrouteSession(bool magic_compat = true) {
    project.compat.magic_compat = magic_compat;
    REQUIRE(cmd::register_all_commands(registry));
    dispatcher = std::make_unique<cmd::Dispatcher>(registry, services.view(), project, script);
    dispatcher->set_editor(&editor);
    REQUIRE(services.view().files.write_atomic("/t/route.tech", tech_text(kIrouteStyle)).ok());
    const Printed loaded = run("tech load /t/route.tech -noprompt");
    for (const cmd::CommandResult& r : loaded.results) {
      REQUIRE(r.ok());
    }
  }
  ~IrouteSession() { script::close_project_interpreter(editor); }
  IrouteSession(const IrouteSession&) = delete;
  IrouteSession& operator=(const IrouteSession&) = delete;

  Printed run(std::string_view line) {
    Printed p;
    p.results = ui::run_command_line(*dispatcher, line, cmd::Origin::script);
    for (const auto& r : p.results) {
      for (const auto& d : r.diagnostics) {
        if (d.severity == diag::Severity::info) {
          p.out += d.text + (d.no_newline ? "" : "\n");
        } else {
          p.err += d.text + "\n";
        }
      }
    }
    return p;
  }

  /// Loads `mag` as cell `name`, makes it the edit cell and shows it in
  /// the only layout window.
  void load(std::string_view mag, std::string_view name = "top") {
    REQUIRE(services.view().files.write_atomic("/t/" + std::string{name} + ".mag", std::string{mag}).ok());
    run("load /t/" + std::string{name});
    top = editor.cells.find(name);
    REQUIRE(top != nullptr);
    top->flags().no_edit = false;
    editor.edit_cell = top;
    editor.edit_root = top;
    editor.edit_transform = db::kIdentity;
    if (editor.windows.size() == 0) {
      REQUIRE(editor.windows.open_frame(top).ok());
    }
  }

  /// The project's Tcl interpreter with every command bound; `source`
  /// may read the temporary directory.
  script::Interpreter& tcl() {
    if (editor.script.interp == nullptr) {
      script::SandboxPolicy policy;
      policy.granted_roots.push_back(std::filesystem::weakly_canonical(std::filesystem::temp_directory_path()));
      script::Interpreter& opened = script::open_project_interpreter(editor, policy);
      REQUIRE(script::bind_registry(opened, registry, *dispatcher).ok());
    }
    return *editor.script.interp;
  }

  /// The area of `type` painted on its home plane of the edit cell.
  [[nodiscard]] std::int64_t area(std::string_view type) const {
    const tech::Technology& t = *editor.technology;
    const auto id = t.find_type(type);
    REQUIRE(id.ok());
    std::int64_t total = 0;
    const tech::PlaneId plane = t.home_plane(*id.id).value();
    top->plane(plane).enumerate(db::whole_plane(), tech::TypeMask::of(*id.id), [&](const db::TileView& v) {
      total += static_cast<std::int64_t>(v.area.x1 - v.area.x0) * (v.area.y1 - v.area.y0);
      return true;
    });
    return total;
  }

  [[nodiscard]] MazeStyle& style() {
    REQUIRE(editor.iroute.irouter.has_value());
    return *editor.iroute.irouter;
  }
};

/// A scratch file under the temporary directory.
inline std::filesystem::path scratch_file(std::string_view name) {
  const std::filesystem::path dir = std::filesystem::temp_directory_path() / "hefesto_iroute_route_test";
  std::filesystem::create_directories(dir);
  return dir / std::string{name};
}

}  // namespace hefesto::route::test
