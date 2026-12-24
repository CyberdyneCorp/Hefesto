// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Tapeout > "Seal Ring…" (board docs/design/mockups/SealRing.dc.html;
// openspec/changes/m13-tapeout-sealring design.md D10; capability
// tapeout-seal-ring "Seal Ring dialog", "Seal ring input limits";
// Q-TAPEOUT-40, -41, -74). The view model of the dialog: the recipe (the
// loaded technology's), the width and height with `outer` (sky130) and the
// extra separation (ihp-sg13g2), "Use chip boundary", the output folder and
// "Wrap chip after generating"; inline validation with the nearest valid
// size; the enabled state of Generate; the `sealring` command lines it
// issues (the only thing it runs, echoed in the console); the "Replace?"
// flow (outputs that exist are listed, then the line gets `-force`); the
// program-profile state (a program that supplies its own ring: a statement
// and no generation); and the preview job, computed off the UI thread by
// the view with recipe::preview and cancelled by the next edit.
//
// With "Wrap chip after generating" the dialog issues one `sealring wrap
// <recipe>`, which generates the ring for the top cell's boundary itself
// (Q-TAPEOUT-74, as the board draws it): the sizes come from the boundary
// and the folder is the working folder.
//
// Toolkit-free and unit-tested (tests/unit/shell/sealring_dialog_test.cpp).
//
// Owner: SHELL (m13-tapeout-sealring design.md D3).

#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/sealring/recipe/recipe.hpp"

namespace hefesto::shell {

namespace sealring = tapeout::sealring;

/// What the dialog reads from the session when it opens.
struct SealRingDialogInput {
  std::vector<sealring::Recipe> recipes;       // the loaded technology's
  sealring::ProgramSealPolicy policy;          // the program profile's
  std::optional<sealring::Decimal> boundary_width, boundary_height;  // the top cell's boundary, µm
  std::string folder;                          // the working folder
};

/// A field's inline error: the code, its text and the nearest valid size
/// the dialog offers ("Use 1000.005"), when there is one.
struct SealRingFieldError {
  std::string code;
  std::string text;
  std::optional<std::string> nearest;
};

/// A preview computation the view runs on the worker host: the validated
/// request and its recipe, and the flag the next edit sets.
struct SealRingPreviewJob {
  sealring::Recipe recipe;
  sealring::RingRequest request;
  std::shared_ptr<std::atomic<bool>> cancel;

  /// recipe::preview with this job's token (cancelled() once edited).
  [[nodiscard]] diag::Outcome<sealring::RingGeometry> run() const;
};

/// The finished preview handed from the worker to the UI thread. offer()
/// keeps a result only when it is for an edit at least as new as the one it
/// holds, so a late result of an older edit never replaces a newer one;
/// take() hands it over once it is for `current`, the newest edit.
class SealRingPreviewSlot {
 public:
  void offer(std::uint64_t edit, sealring::RingGeometry geometry);
  [[nodiscard]] std::optional<sealring::RingGeometry> take(std::uint64_t current);

 private:
  std::mutex mutex_;
  std::optional<sealring::RingGeometry> geometry_;
  std::uint64_t done_ = 0;  // the edit `geometry_` belongs to
};

class SealRingDialogModel {
 public:
  explicit SealRingDialogModel(SealRingDialogInput input);

  // --- fields ---------------------------------------------------------------
  void set_recipe(std::size_t index);
  void set_width(std::string text);
  void set_height(std::string text);
  void set_outer(bool on);
  void set_separation(std::string text);
  void set_folder(std::string folder);
  void set_wrap(bool on);
  /// "Magic cell assembly" (ihp-sg13g2 `-magic`; the PCell is the default ring).
  void set_magic(bool on);
  /// "Use chip boundary": the sizes from the top cell's boundary (no-op
  /// without one), `outer` off.
  void use_chip_boundary();
  /// Takes the nearest valid size a field offers.
  void accept_nearest_width();
  void accept_nearest_height();

  [[nodiscard]] const std::vector<sealring::Recipe>& recipes() const noexcept { return input_.recipes; }
  [[nodiscard]] std::size_t recipe_index() const noexcept { return recipe_; }
  [[nodiscard]] const std::string& width() const noexcept { return width_; }
  [[nodiscard]] const std::string& height() const noexcept { return height_; }
  [[nodiscard]] const std::string& separation() const noexcept { return separation_; }
  [[nodiscard]] const std::string& folder() const noexcept { return folder_; }
  [[nodiscard]] bool outer() const noexcept { return outer_; }
  [[nodiscard]] bool wrap() const noexcept { return wrap_; }
  [[nodiscard]] bool magic() const noexcept { return magic_; }

  // --- which controls apply ------------------------------------------------
  [[nodiscard]] bool outer_applies() const;       // sky130
  [[nodiscard]] bool separation_applies() const;  // ihp-sg13g2
  [[nodiscard]] bool magic_applies() const;       // ihp-sg13g2 (task 6.4)
  [[nodiscard]] bool boundary_available() const noexcept;
  /// The size fields follow the boundary while Wrap is on.
  [[nodiscard]] bool sizes_editable() const noexcept { return !wrap_; }

  // --- program profile -----------------------------------------------------
  /// False when the program supplies its own ring (or there is no recipe).
  [[nodiscard]] bool generation_offered() const noexcept;
  /// "The <program> program supplies the seal ring (TAPEOUT-SEALRING-030)",
  /// or empty.
  [[nodiscard]] std::string program_statement() const;

  // --- validation ----------------------------------------------------------
  [[nodiscard]] const std::optional<SealRingFieldError>& width_error() const noexcept { return width_error_; }
  [[nodiscard]] const std::optional<SealRingFieldError>& height_error() const noexcept { return height_error_; }
  [[nodiscard]] const std::optional<SealRingFieldError>& separation_error() const noexcept {
    return separation_error_;
  }
  /// The checked request (snapped as `sealring generate` would), when every
  /// field is valid.
  [[nodiscard]] const std::optional<sealring::RingRequest>& request() const noexcept { return request_; }
  [[nodiscard]] bool generate_enabled() const noexcept;

  // --- running ---------------------------------------------------------------
  /// The console line the dialog issues (`sealring generate …` or
  /// `sealring wrap …`), with `-force` after "Replace". Empty when Generate
  /// is disabled.
  [[nodiscard]] std::string command_line(bool force = false) const;
  /// The target files that exist: Generate asks "Replace?" first when this
  /// is not empty (the sky130 and IHP generators' outputs).
  [[nodiscard]] std::vector<platform::Path> existing_outputs(platform::FileSystem& fs) const;

  // --- preview -----------------------------------------------------------------
  /// The preview of the current fields; nullopt while a field is invalid
  /// (the view keeps the last ring, marked stale). Starting a job cancels
  /// the previous one, as every edit does.
  [[nodiscard]] std::optional<SealRingPreviewJob> start_preview();
  /// Edits made since the dialog opened (each one cancels the preview).
  [[nodiscard]] std::uint64_t edits() const noexcept { return edits_; }

 private:
  [[nodiscard]] const sealring::Recipe* current() const;
  void edited();
  void revalidate();
  void validate_sizes(const sealring::Recipe& recipe);
  [[nodiscard]] static std::optional<SealRingFieldError> side_error(const sealring::Recipe& recipe,
                                                                    sealring::RingRequest request,
                                                                    const sealring::Decimal& side);
  [[nodiscard]] std::string size_words() const;

  SealRingDialogInput input_;
  std::size_t recipe_ = 0;
  std::string width_, height_, separation_ = "0", folder_;
  bool outer_ = false, wrap_ = false, magic_ = false;
  std::optional<SealRingFieldError> width_error_, height_error_, separation_error_;
  std::optional<sealring::RingRequest> request_;
  std::shared_ptr<std::atomic<bool>> preview_cancel_;
  std::uint64_t edits_ = 0;
};

}  // namespace hefesto::shell
