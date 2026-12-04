// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Shared helpers of the digital-area unit tests: a command session over the
// full command set, the printed text of a result, scratch folders, and the
// hand-made fixtures under tests/unit/digital/data (HEFESTO_DIGITAL_DATA_DIR).
//
// Owner: SCAFFOLD.

#pragma once

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/ui/line.hpp"

namespace hefesto::digital::test {

/// A dispatcher with every command registered and an editor attached.
struct Session {
  platform::PortableServices services;
  settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  cmd::CommandRegistry registry;
  editor::EditorState editor;
  std::unique_ptr<cmd::Dispatcher> dispatcher;

  /// `in_memory`: the PLACE tests run on an in-memory file system; the block
  /// tests read the hand-made fixtures from disk.
  explicit Session(bool magic_compat = true, bool in_memory = false)
      : services{platform::PortableOptions{{}, {}, in_memory, /*inline_tasks=*/true}} {
    REQUIRE(cmd::register_all_commands(registry));
    dispatcher = std::make_unique<cmd::Dispatcher>(registry, services.view(), project, script);
    dispatcher->set_editor(&editor);
    project.compat.magic_compat = magic_compat;
  }

  cmd::CommandResult run(std::string_view line) {
    cmd::CommandResult last = cmd::CommandResult::success();
    for (auto& r : ui::run_command_line(*dispatcher, line, cmd::Origin::script)) {
      last = std::move(r);
    }
    return last;
  }
};

/// The info-severity text of a result (what the console printed).
inline std::string printed(const cmd::CommandResult& r) {
  std::string out;
  for (const auto& d : r.diagnostics) {
    if (d.severity == diag::Severity::info) {
      out += (out.empty() ? "" : "\n") + d.text;
    }
  }
  return out;
}

/// The code of the first error of a result ("" when none).
inline std::string first_error_code(const cmd::CommandResult& r) {
  for (const auto& d : r.diagnostics) {
    if (d.severity == diag::Severity::error) {
      return d.code;
    }
  }
  return {};
}

/// A fresh scratch folder, removed by the destructor.
struct Scratch {
  std::filesystem::path dir;

  Scratch() {
    std::random_device rd;
    dir = std::filesystem::temp_directory_path() / ("hefesto-digital-" + std::to_string(rd()) + std::to_string(rd()));
    std::filesystem::create_directories(dir);
  }
  ~Scratch() {
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
  }
  Scratch(const Scratch&) = delete;
  Scratch& operator=(const Scratch&) = delete;
};

#ifdef HEFESTO_DIGITAL_DATA_DIR
/// A hand-made fixture under tests/unit/digital/data.
inline std::filesystem::path data(std::string_view relative) {
  return std::filesystem::path{HEFESTO_DIGITAL_DATA_DIR} / std::string{relative};
}
#endif

inline std::string read_file(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  std::stringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

inline void write_file(const std::filesystem::path& path, std::string_view text) {
  std::filesystem::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::binary);
  out << text;
}

}  // namespace hefesto::digital::test
