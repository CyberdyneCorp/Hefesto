// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The adapter of MacroExportService over the core MIXED modules
// (openspec/changes/m10-digital-flow task 13.4; design D12): the plan is
// macro::plan_macro_export on the named cell (writes nothing; the SPICE
// file is read for the plan as `block export -spice` reads it), the write is
// the `block export …` line through the window's script action (echoed in
// the console and logged), the evidence is netlist::signoff_evidence of the
// blocks under the cell. UI thread only (the plan reads the session).
//
// Toolkit-free; tested against a real session in
// tests/unit/digital/shell/digital_export_test.cpp. Owner: SHELL.

#pragma once

#include <functional>
#include <string>
#include <vector>

#include "hefesto/shell/digital_export_model.hpp"

namespace hefesto::cmd {
struct CommandResult;
}
namespace hefesto::editor {
struct EditorState;
}
namespace hefesto::platform {
class FileSystem;
}

namespace hefesto::shell::digital {

class CoreMacroExportService final : public MacroExportService {
 public:
  using RunLine = std::function<cmd::CommandResult(const std::string& line)>;

  CoreMacroExportService(editor::EditorState& editor, platform::FileSystem& files, RunLine run);

  [[nodiscard]] std::string edit_cell() override;
  [[nodiscard]] MacroExportPlan plan(const MacroExportRequest& request) override;
  ServiceResult write(const MacroExportRequest& request) override;
  [[nodiscard]] std::vector<std::string> evidence(const std::string& top) override;

 private:
  editor::EditorState& editor_;
  platform::FileSystem& files_;
  RunLine run_;
};

}  // namespace hefesto::shell::digital
