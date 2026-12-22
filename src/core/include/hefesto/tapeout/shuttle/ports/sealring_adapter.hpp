// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The SealRingPort adapter onto the seal-ring generator of
// m13-tapeout-sealring (capability tapeout-shuttle-packages "Final layout
// assembly", step 2; openspec/changes/m13-tapeout-shuttle/design.md D4, D7,
// task 11.1; Q-TAPEOUT-26, -332).
//
// SealRingSessionPort works in the running command's session: place()
// makes the assembled top the edit cell, runs
// tapeout::sealring::place::seal_into() (ring generated for the top's
// boundary, written to a scratch folder, `<top>_sealed` holding the ring
// at the origin and the top at the recipe's inner offset), then moves the
// result into the assembled top itself, as the port's contract says: the
// top's instances are shifted by the inner offset, the ring is placed at
// the origin, `<top>_sealed` is removed and the previous edit cell is
// loaded again. The seal-ring API is used read-only.
//
// available() is true when the session technology has a seal-ring recipe
// whose generator this build can run: sky130 and ihp-sg13g2 with the PDK's
// `libs.tech/magic` folder, and gf180mcu, whose native generator
// (m13-tapeout-sealring task 7.1, round 3) needs no PDK files (Q-TAPEOUT-332).
//
// Owner: INTEGRATION (m13-tapeout-shuttle design D3).

#pragma once

#include <filesystem>

#include "hefesto/tapeout/shuttle/ports/sealring_port.hpp"

namespace hefesto::cmd {
class CommandContext;
}

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::tapeout::shuttle {

class SealRingSessionPort final : public SealRingPort {
 public:
  /// `ctx` and `editor` are the running command's; the port lives no longer
  /// than that command. The generated ring files go to a folder of this
  /// port's own, `<ring_root>/run-<random>`, made on the first place() by
  /// FileSystem::create_private_directory (an exclusive mkdir, mode 0700, on the local
  /// disk: never one another export or user made) and removed with its
  /// files when the port is destroyed.
  SealRingSessionPort(cmd::CommandContext& ctx, editor::EditorState& editor, std::filesystem::path ring_root);
  ~SealRingSessionPort() override;
  SealRingSessionPort(const SealRingSessionPort&) = delete;
  SealRingSessionPort& operator=(const SealRingSessionPort&) = delete;
  SealRingSessionPort(SealRingSessionPort&&) = delete;
  SealRingSessionPort& operator=(SealRingSessionPort&&) = delete;

  /// This port's ring folder; empty before the first place().
  [[nodiscard]] const std::filesystem::path& run_folder() const noexcept { return run_dir_; }

  [[nodiscard]] bool available() const override;
  [[nodiscard]] diag::Outcome<diag::Done> place(db::CellDef& top, const ProgramProfile& profile,
                                                const Slot& slot) override;

 private:
  [[nodiscard]] diag::Status make_run_folder();

  cmd::CommandContext& ctx_;
  editor::EditorState& editor_;
  std::filesystem::path ring_root_;
  std::filesystem::path run_dir_;
};

}  // namespace hefesto::tapeout::shuttle
