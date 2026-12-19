// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Seal Ring dialog, Tapeout > "Seal Ring…" (board
// docs/design/mockups/SealRing.dc.html; view model sealring_dialog_model.hpp;
// openspec/changes/m13-tapeout-sealring task 11.2, design D10). A non-modal
// utility window kept above the layout window, as the Export Image dialog.
// Its fields drive SealRingDialogModel; each edit cancels the running
// preview and starts another on the session's task executor (off the UI
// thread, Q-TAPEOUT-41), whose ring outline the preview canvas draws over the
// chip outline when it arrives. Generate issues the model's console line
// through `run` (echoed in the console and logged), after "Replace?" when
// outputs exist; the generation runs under the session's job host (the M5
// progress card with its Cancel). A program that supplies its own ring shows
// its statement and no Generate. Raven-free: built from the raven_ui wrappers.
//
// Owner: SHELL (openspec/changes/m13-tapeout-sealring/design.md D3).

#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/cmd/command.hpp"
#include "raven_ui.hpp"
#include "screen_context.hpp"
#include "sealring_dialog_model.hpp"

namespace hefesto::shell {

/// The dialog's input from the session: the technology's recipes, the
/// program policy, the edit cell's boundary in µm and the working folder.
[[nodiscard]] SealRingDialogInput seal_ring_input(const editor::EditorState& editor);

class SealRingDialog {
 public:
  using Run = std::function<cmd::CommandResult(const std::string& line)>;

  SealRingDialog(ScreenContext& ctx, Run run);
  ~SealRingDialog();
  SealRingDialog(const SealRingDialog&) = delete;
  SealRingDialog& operator=(const SealRingDialog&) = delete;

  /// Opens the dialog for the session's technology and edit cell (or raises it).
  void open();
  /// Between frames: takes a finished preview and closes the window when asked to.
  void sync();
  [[nodiscard]] bool is_open() const noexcept { return window_ != nullptr; }
  [[nodiscard]] const ui::Window* window() const noexcept { return window_.get(); }

 private:
  struct Preview {
    std::mutex mutex;
    std::optional<tapeout::sealring::RingGeometry> geometry;  // the last finished preview
    std::uint64_t done = 0;                                    // the edit it belongs to
  };

  void build();
  void add_recipe_row(ui::Box& column);
  void add_size_rows(ui::Box& column);
  void add_option_rows(ui::Box& column);
  void add_folder_row(ui::Box& column);
  void add_preview(ui::Box& column);
  void add_buttons(ui::Box& column);
  void update();
  void refresh_fields();
  void edited();
  void generate();
  void paint_preview(ui::Painter& p, float width, float height) const;
  void request_close();
  [[nodiscard]] ui::Label row_key(std::string_view text) const;
  [[nodiscard]] ui::Label note() const;

  ScreenContext& ctx_;
  Run run_;
  std::unique_ptr<ui::Window> window_;
  std::optional<SealRingDialogModel> model_;
  std::shared_ptr<Preview> preview_ = std::make_shared<Preview>();
  std::optional<tapeout::sealring::RingGeometry> shown_;  // the geometry the canvas draws
  bool stale_ = false;            // the fields changed since `shown_`
  bool confirm_replace_ = false;  // Generate asked "Replace?"
  bool close_requested_ = false;
  std::string status_;

  std::vector<std::unique_ptr<ui::Button>> recipe_buttons_;
  std::unique_ptr<ui::TextInput> width_, height_, separation_, folder_;
  std::unique_ptr<ui::CheckBox> outer_, magic_, wrap_;
  std::unique_ptr<ui::Button> boundary_, nearest_, generate_, close_;
  std::unique_ptr<ui::Painted> canvas_;
  std::optional<ui::Label> width_error_, height_error_, separation_error_, program_, status_label_;
  std::optional<ui::Box> outer_row_, separation_row_, magic_row_;
  std::vector<ui::Label> labels_;
};

}  // namespace hefesto::shell
