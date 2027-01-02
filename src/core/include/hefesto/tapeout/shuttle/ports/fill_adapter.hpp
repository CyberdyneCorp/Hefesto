// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The FillPort adapter onto the fill generator of m13-tapeout-fill
// (capability tapeout-shuttle-packages "Final layout assembly", step 3;
// openspec/changes/m13-tapeout-shuttle/design.md D4, D7; Q-TAPEOUT-26).
//
// FillSessionPort works in the running command's session: ensure() keeps a
// current fill, else generates the PDK's default recipe over the assembled
// top (the user's design cell below it is not changed) and applies the
// fill cell to the top. sky130 fill goes on the datatypes the program
// accepts: x/28 when its layer list has the remapped pairs and not the
// recipe's x/99 ones (Q-TAPEOUT-9). Nothing is recorded for undo: the
// assembled top is a scratch cell. The fill API is used read-only.
//
// Owner: INTEGRATION (m13-tapeout-shuttle design D3).

#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "hefesto/tapeout/shuttle/ports/fill_port.hpp"

namespace hefesto::cmd {
class CommandContext;
}

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::tapeout::shuttle {

class FillSessionPort final : public FillPort {
 public:
  /// `ctx` and `editor` are the running command's; the port lives no longer
  /// than that command. The sky130 flow's output file goes to a private
  /// folder of this port, `<fill_root>/run-<random>`, made when it is first
  /// needed. The destructor removes that folder and the fill cells the port
  /// made once nothing uses them (the scratch top is gone by then).
  FillSessionPort(cmd::CommandContext& ctx, editor::EditorState& editor, std::filesystem::path fill_root);
  ~FillSessionPort() override;
  FillSessionPort(const FillSessionPort&) = delete;
  FillSessionPort& operator=(const FillSessionPort&) = delete;
  FillSessionPort(FillSessionPort&&) = delete;
  FillSessionPort& operator=(FillSessionPort&&) = delete;

  /// True when the session's PDK has a fill recipe.
  [[nodiscard]] bool available() const override;
  /// A window that stays below its minimum is a warning here
  /// (TAPEOUT-FILLGEN-007): the sign-off density check decides.
  [[nodiscard]] diag::Outcome<FillState> ensure(db::CellDef& top, const ProgramProfile& profile) override;

 private:
  cmd::CommandContext& ctx_;
  editor::EditorState& editor_;
  std::filesystem::path fill_root_;
  std::filesystem::path run_dir_;
  std::vector<std::string> cells_;  // made by ensure(), users before the cells they use
};

}  // namespace hefesto::tapeout::shuttle
