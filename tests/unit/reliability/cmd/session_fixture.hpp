// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// A command session for the IR and EM run tests (openspec/changes/
// m10-reliability tasks 4.3, 5.5, 6.5, 6.6, 8.7, 8.8): a small technology with an `nfet`
// device and resistive `ndiff`, the cell `core` in /w (two transistors
// between the VDD and VSS ports, the internal net `x`), extracted, and
// helpers for stored jobs and project files.
//
// Owner: IR (shared with EM).

#pragma once

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/db/paint.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/sim/result/result_store.hpp"
#include "hefesto/ui/line.hpp"
#include "hefesto/view/window.hpp"

namespace hefesto::test::relrun {

namespace cmd = hefesto::cmd;
namespace diag = hefesto::diag;
namespace platform = hefesto::platform;

/// `device` is the transistor's `device` line without the keyword.
inline std::string tech_text(const std::string& name, const std::string& device = "mosfet nfet nfet ndiff None GND") {
  return "tech\n format 35\n " + name +
         "\nend\n"
         "planes\n active,a\n metal1,m1\nend\n"
         "types\n active ndiff,nd\n active poly,p\n active nfet\n active pc\n metal1 metal1,m1\nend\n"
         "contact\n pc poly metal1\nend\n"
         "styles\n styletype mos\nend\n"
         "compose\nend\n"
         "connect\n poly nfet,pc\n metal1 pc\nend\n"
         "cifoutput\nstyle lambda\n scalefactor 10\n layer CM1 metal1\nend\n"
         "cifinput\nend\ndrc\nend\n"
         "extract\n style relrun\n cscale 1\n rscale 1\n lambda 1\n step 100\n planeorder active 0\n"
         " planeorder metal1 1\n resist ndiff 1000\n resist poly 5000\n resist metal1 100\n"
         " device " +
         device + "\nend\n";
}

/// Two nfets in series: VDD ndiff (0..20), gate g1, net x (22..30), gate
/// g2, VSS ndiff (32..52). VDD is a `use power` port, VSS `use ground`.
inline std::string core_mag(const std::string& tech) {
  return "magic\ntech " + tech +
         "\ntimestamp 0\n"
         "<< ndiff >>\nrect 0 0 20 4\nrect 22 0 30 4\nrect 32 0 52 4\n"
         "<< poly >>\nrect 20 4 22 8\nrect 30 4 32 8\n"
         "<< nfet >>\nrect 20 0 22 4\nrect 30 0 32 4\n"
         "<< labels >>\n"
         "flabel ndiff s 0 0 1 4 0 FreeSans 4 0 0 0 VDD\nport 1 nsew power bidirectional\n"
         "flabel ndiff s 51 0 52 4 0 FreeSans 4 0 0 0 VSS\nport 2 nsew ground bidirectional\n"
         "rlabel ndiff 25 0 26 4 0 x\n"
         "rlabel poly 20 6 22 8 0 g1\n"
         "rlabel poly 30 6 32 8 0 g2\n"
         "<< end >>\n";
}

struct Session {
  platform::PortableServices services{platform::PortableOptions{{}, {}, true, true}};
  hefesto::settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  cmd::CommandRegistry registry;
  hefesto::editor::EditorState editor;
  std::unique_ptr<cmd::Dispatcher> dispatcher;
  diag::CollectingSink printed;

  /// `tasks` (added in R3): the executor commands run their background work
  /// on; nullptr: the services' inline executor.
  explicit Session(const std::string& tech = "relrun", bool extract = true, const std::string& mag = {},
                   platform::TaskExecutor* tasks = nullptr, const std::string& device = "mosfet nfet nfet ndiff None GND") {
    REQUIRE(cmd::register_all_commands(registry));
    const platform::PlatformServices v = services.view();
    const platform::PlatformServices view{v.files,  v.pdks,      v.autosave, v.clock,
                                          v.logger, tasks != nullptr ? *tasks : v.tasks, v.processes, v.workers};
    dispatcher = std::make_unique<cmd::Dispatcher>(registry, view, project, script);
    dispatcher->set_editor(&editor);
    dispatcher->add_sink(printed);
    write("/w/" + tech + ".tech", tech_text(tech, device));
    REQUIRE(run("tech load /w/" + tech + " -noprompt").ok());
    REQUIRE(run("addpath /w").ok());
    write("/w/core.mag", mag.empty() ? core_mag(tech) : mag);
    REQUIRE(run("load core").ok());
    editor.edit_cell = editor.cells.find("core");
    if (editor.windows.current() == nullptr) {
      REQUIRE(editor.windows.open(editor.cells.find("core"), hefesto::view::ScreenRect{0, 0, 99, 99}).ok());
    }
    REQUIRE(run("box 0 0 1 1").ok());
    if (extract) {
      REQUIRE(run("extract").ok());
      REQUIRE(files().exists("/w/core.ext"));
    }
    (void)printed.take();
  }

  [[nodiscard]] platform::FileSystem& files() { return services.view().files; }

  void write(const std::string& path, const std::string& text) {
    (void)files().create_directories(platform::Path{path}.parent_path());
    REQUIRE(files().write_atomic(path, text).ok());
  }

  [[nodiscard]] std::string read(const std::string& path) {
    auto text = files().read(path);
    REQUIRE(text.ok());
    return text.value();
  }

  cmd::CommandResult run(std::string_view line) {
    cmd::CommandResult last = cmd::CommandResult::success();
    for (auto& r : hefesto::ui::run_command_line(*dispatcher, line, cmd::Origin::script)) {
      if (!r.ok()) {
        const std::string why = r.diagnostics.empty() ? std::string{} : r.diagnostics.front().text;
        UNSCOPED_INFO(std::string{line} + ": " + why);
        return std::move(r);
      }
      last = std::move(r);
    }
    return last;
  }

  /// An edit of `core`: ndiff painted at (0, 10)-(4, 14), the cell marked
  /// modified.
  void edit() {
    hefesto::db::CellDef* core = editor.cells.find("core");
    const auto ndiff = editor.technology->find_type("ndiff");
    REQUIRE(hefesto::db::paint(*core, *editor.technology, hefesto::db::Rect{0, 10, 4, 14}, *ndiff.id).ok());
    hefesto::db::mark_modified(*core);
  }

  std::vector<diag::Diagnostic> take() { return printed.take(); }

  /// A completed job `id` under /w/sim with `vectors` (time first).
  void job(const std::string& id, const std::vector<hefesto::sim::Vector>& vectors) {
    hefesto::sim::ResultStore store{&files(), "sim"};
    REQUIRE(files().create_directories("sim/" + id).ok());
    REQUIRE(store.write_raw(id, hefesto::sim::Plot{"tran1", vectors}).ok());
    write("sim/" + id + "/job.json", "{\"id\": \"" + id + "\", \"state\": \"completed\"}\n");
  }

  /// The device-current map of `nfet` in the project.
  void device_map() {
    write("reliability/device-currents.json",
          R"({"schema": 1, "devices": {"nfet": {"terminals": {"s": {"vector": "@m.{inst}[is]"},)"
          R"( "d": {"vector": "@m.{inst}[id]"}}}}})");
  }
};

/// A transient job of the two nfets carrying i_ma mA (2 i_ma at 1 ns) from
/// VDD to VSS, at 0, 1 and 2 ns, and the net voltages. The netlist of `core`
/// is `M1000 VSS g2 x` and `M1001 x g1 VDD`: the supply end of M1001 is its
/// source and the ground end of M1000 its drain, so the current enters both
/// at the source (`[is]` positive) and leaves at the drain.
inline std::vector<hefesto::sim::Vector> nfet_job(double i_ma) {
  const std::vector<double> t{0.0, 1e-9, 2e-9};
  std::vector<hefesto::sim::Vector> v{{"time", "time", false, t, {}, {}}};
  for (const char* dev : {"m1000", "m1001"}) {
    v.push_back({std::string{"@m.xdut."} + dev + "[id]", "current", false, {-i_ma * 1e-3, -i_ma * 2e-3, -i_ma * 1e-3}, {}, {}});
    v.push_back({std::string{"@m.xdut."} + dev + "[is]", "current", false, {i_ma * 1e-3, i_ma * 2e-3, i_ma * 1e-3}, {}, {}});
  }
  v.push_back({"v(xdut.x)", "voltage", false, {0.0, 0.5, 1.0}, {}, {}});
  return v;
}

inline bool has_code(const std::vector<diag::Diagnostic>& ds, std::string_view code) {
  for (const diag::Diagnostic& d : ds) {
    if (d.code == code) {
      return true;
    }
  }
  return false;
}

}  // namespace hefesto::test::relrun
