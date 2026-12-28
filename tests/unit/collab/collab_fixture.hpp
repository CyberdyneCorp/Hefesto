// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Shared helpers of the collab tests (openspec/changes/m10-diff-collab):
// cell-file text builders, a diff of two texts, and a command session on a
// memory file system with the tiny test technology.

#pragma once

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/collab/diff/diff.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/tech/loader.hpp"
#include "hefesto/ui/line.hpp"

namespace hefesto::collab::test {

inline std::string slurp(const std::filesystem::path& p) {
  std::ifstream in(p, std::ios::binary);
  std::ostringstream s;
  s << in.rdbuf();
  return s.str();
}

/// A cell file: header lines, then `body`, then `<< end >>`.
inline std::string mag(std::string_view body, std::string_view header = "tech tiny\ntimestamp 100\n") {
  return "magic\n" + std::string{header} + std::string{body} + "<< end >>\n";
}

inline Side text_side(std::string cell, std::string text, std::string label = {}) {
  Side side;
  side.label = label.empty() ? cell : std::move(label);
  side.cell = std::move(cell);
  side.top = SideCell{std::move(text), {}};
  return side;
}

inline Report diff_texts(const std::string& a, const std::string& b, DiffOptions options = {}) {
  auto report = diff(text_side("c", a, "a"), text_side("c", b, "b"), options);
  REQUIRE(report.has_value());
  return *report;
}

inline const CellReport& only_cell(const Report& r) {
  REQUIRE(r.cells.size() == 1);
  return r.cells.front();
}

inline bool has_code(const Report& r, std::string_view code) {
  for (const auto& d : r.diagnostics) {
    if (d.code == code) {
      return true;
    }
  }
  return false;
}

inline std::shared_ptr<const tech::Technology> tiny_tech() {
  platform::LocalFileSystem local;
  diag::CollectingSink sink;
  auto loaded = tech::load_technology(local, std::string{HEFESTO_SOURCE_DIR} + "/tests/data/tech/tiny.tech",
                                      tech::LoadOptions{}, sink);
  REQUIRE(loaded.ok());
  return loaded.value();
}

/// A dispatcher with an editor on a memory file system.
struct Session {
  platform::PortableServices services{platform::PortableOptions{{}, {}, true, true}};
  settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  cmd::CommandRegistry registry;
  editor::EditorState editor;
  std::unique_ptr<cmd::Dispatcher> dispatcher;

  Session() {
    REQUIRE(cmd::register_all_commands(registry));
    dispatcher = std::make_unique<cmd::Dispatcher>(registry, services.view(), project, script);
    dispatcher->set_editor(&editor);
    dispatcher->set_typed_abbreviations(false);
    editor.technology = tiny_tech();
  }

  platform::FileSystem& files() { return services.view().files; }

  void write(const std::string& path, std::string_view text) { REQUIRE(files().write_atomic(path, text).ok()); }

  cmd::CommandResult run(std::string_view line, cmd::Origin origin = cmd::Origin::script) {
    cmd::CommandResult last = cmd::CommandResult::success();
    for (auto& r : ui::run_command_line(*dispatcher, line, origin)) {
      last = std::move(r);
    }
    return last;
  }

  /// The texts of the result's diagnostics with `code`.
  static std::vector<std::string> texts(const cmd::CommandResult& r, std::string_view code) {
    std::vector<std::string> out;
    for (const auto& d : r.diagnostics) {
      if (d.code == code) {
        out.push_back(d.text);
      }
    }
    return out;
  }
};

}  // namespace hefesto::collab::test
