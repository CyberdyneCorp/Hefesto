// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Test session of the plot command tests (plot/cmd, plot/ps): every command
// registered, the golden plot technology (tools/golden/authoring/
// plottest.tech) and a scratch directory on the local disk for the plot
// files, which the plot writers create there through plot::AtomicFile.
//
// Owner: PLOTCMD.

#pragma once

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/tech/loader.hpp"
#include "hefesto/tech/technology.hpp"
#include "hefesto/ui/line.hpp"
#include "hefesto/view/window.hpp"

namespace hefesto::plot::test {

inline std::string read_file(const std::filesystem::path& p) {
  std::ifstream in(p, std::ios::binary);
  std::ostringstream s;
  s << in.rdbuf();
  return s.str();
}

/// The golden plot technology, optionally with its `plot` section replaced
/// by `plot_section` (whole text from "plot" to "end").
inline std::shared_ptr<const tech::Technology> plot_tech(std::string_view replace_plot = {}) {
  std::string text = read_file(std::string{HEFESTO_SOURCE_DIR} + "/tools/golden/authoring/plottest.tech");
  REQUIRE_FALSE(text.empty());
  if (!replace_plot.empty()) {
    const auto begin = text.find("\nplot\n");
    REQUIRE(begin != std::string::npos);
    const auto end = text.find("\nend\n", begin + 1);
    text.replace(begin + 1, end + 4 - begin, std::string{replace_plot});
  }
  platform::MemoryFileSystem fs;
  diag::CollectingSink sink;
  auto loaded = tech::load_technology_text(text, "/t/plottest.tech", fs, tech::LoadOptions{}, sink);
  REQUIRE(loaded.ok());
  return loaded.value();
}

struct Session {
  platform::PortableServices services{platform::PortableOptions{{}, {}, true, true}};
  settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  cmd::CommandRegistry registry;
  editor::EditorState editor;
  std::unique_ptr<cmd::Dispatcher> dispatcher;
  std::filesystem::path dir;

  explicit Session(std::shared_ptr<const tech::Technology> technology = plot_tech()) {
    REQUIRE(cmd::register_all_commands(registry));
    dispatcher = std::make_unique<cmd::Dispatcher>(registry, services.view(), project, script);
    dispatcher->set_editor(&editor);
    dispatcher->set_typed_abbreviations(false);
    editor.technology = std::move(technology);
    std::random_device rd;
    dir = std::filesystem::temp_directory_path() / ("hefesto-plot-" + std::to_string(rd()) + std::to_string(rd()));
    std::filesystem::create_directories(dir);
  }
  Session(const Session&) = delete;
  Session& operator=(const Session&) = delete;
  ~Session() {
    std::error_code ignored;
    std::filesystem::remove_all(dir, ignored);
  }

  void compat(bool on) { project.compat.magic_compat = on; }

  /// Runs a command line; the result of its last command.
  cmd::CommandResult run(std::string_view line) {
    cmd::CommandResult last = cmd::CommandResult::success();
    for (auto& r : ui::run_command_line(*dispatcher, line, cmd::Origin::script)) {
      last = std::move(r);
    }
    return last;
  }

  void ok(std::string_view line) {
    const auto r = run(line);
    INFO(line << " -> " << (r.diagnostics.empty() ? std::string{} : r.diagnostics.back().text));
    REQUIRE(r.ok());
  }

  /// A cell `name` shown in a new layout window, made the edit cell.
  db::CellDef* cell_in_window(const std::string& name) {
    db::CellDef* def = editor.cells.create(name, editor.technology->plane_count()).value();
    def->flags().available = true;
    editor.edit_cell = def;
    REQUIRE(editor.windows.open(def, view::ScreenRect{0, 0, 511, 483}).ok());
    ok("snap internal");
    return def;
  }

  [[nodiscard]] std::string path(std::string_view file) const { return (dir / std::string{file}).string(); }
  [[nodiscard]] std::string file(std::string_view name) const { return read_file(dir / std::string{name}); }
};

/// The texts of the diagnostics of `result` whose code starts with `prefix`.
inline std::vector<std::string> texts(const cmd::CommandResult& result, std::string_view prefix) {
  std::vector<std::string> out;
  for (const auto& d : result.diagnostics) {
    if (d.code.starts_with(prefix)) {
      out.push_back(d.text);
    }
  }
  return out;
}

/// The lines of `text`.
inline std::vector<std::string> lines(const std::string& text) {
  std::vector<std::string> out;
  std::istringstream in(text);
  for (std::string line; std::getline(in, line);) {
    out.push_back(line);
  }
  return out;
}

/// The lines of a PostScript file after the page setup (`sp` and a blank
/// line) up to `grestore`: the paint, outline and label marker section.
inline std::vector<std::string> body(const std::string& ps) {
  const auto all = lines(ps);
  std::vector<std::string> out;
  bool in = false;
  for (std::size_t i = 0; i < all.size(); ++i) {
    if (!in && all[i] == "sp" && i + 1 < all.size() && all[i + 1].empty()) {
      in = true;
      ++i;
      continue;
    }
    if (in && all[i] == "grestore") {
      break;
    }
    if (in) {
      out.push_back(all[i]);
    }
  }
  return out;
}

}  // namespace hefesto::plot::test
