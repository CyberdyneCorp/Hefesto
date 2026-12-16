// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The adapter of DigitalBlockService over the landed core (openspec/changes/
// m10-digital-flow tasks 4.8 desktop part, 7.2, 7.3; design D4, D13). It is
// the only shell code that includes hefesto/digital/**:
//
//   reads (UI thread)   list_blocks, block_info, instances, supply_map,
//                       parent_nets, default_instance_name read the
//                       session's BlockStore and the edit cell directly
//   planning (worker)   plan_import calls digital::plan_import over a
//                       snapshot of the project view taken on the UI thread
//                       (refresh_project), so the worker never reads the
//                       editor; the core plan is kept for commit_import
//   edits (UI thread)   set_representation, place, set_supply_map,
//                       draw_strap run the `block ...` command line through
//                       `run` (the window's script action: echoed in the
//                       console, logged, one undo group per line);
//                       commit_import commits the kept core plan
//
// The attachment hash check at project open (spec "Attached views",
// DIGITAL-BLOCK-009) is check_attachment_hashes, a pure step for the
// DigitalJobHost: it indexes a private BlockStore over the project folder
// (manifests only) and verifies every block's attachments, so it shares no
// state with the UI thread; its mismatches go back through
// set_hash_findings and show in the panel's warning count and the
// inspector's hash column.
//
// Toolkit-free; tested against a real session in
// tests/unit/digital/shell/digital_core_service_test.cpp. Owner: SHELL.

#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/shell/digital_block_service.hpp"
#include "hefesto/shell/digital_halo_overlay.hpp"

namespace hefesto::cmd {
struct CommandResult;
}
namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::shell::digital {

/// One attachment whose SHA-256 no longer matches its manifest.
struct HashMismatch {
  std::string block;
  std::string path;  // relative to the block folder
  Finding finding;   // DIGITAL-BLOCK-009 as the core worded it
};

/// The project-open attachment check (worker thread): indexes a private
/// store over `project` and verifies each block's attachments; progress
/// counts blocks; stops between blocks when `cancel` is set.
[[nodiscard]] std::vector<HashMismatch> check_attachment_hashes(const std::filesystem::path& project,
                                                                const ProgressSink& progress,
                                                                const std::atomic<bool>& cancel);

/// `units` internal units in microns as exact decimal text, the scale being
/// `num / den` nanometres per unit ("1.005", "-0.5", "12"); at most six
/// decimals (rounded half away from zero) when the value does not terminate.
[[nodiscard]] std::string microns_text(std::int64_t units, std::int64_t num, std::int64_t den);

/// "(x, y) and (x, y)" of DIGITAL-PLACE-001's text: the nearest grid
/// positions below and above, in microns; empty when the text has none.
[[nodiscard]] std::vector<std::pair<std::string, std::string>> nearest_positions(const std::string& text);

class CoreDigitalBlockService final : public DigitalBlockService {
 public:
  /// Runs one command line in the session (the window's script action).
  using RunLine = std::function<cmd::CommandResult(const std::string& line)>;

  CoreDigitalBlockService(editor::EditorState& editor, RunLine run);
  ~CoreDigitalBlockService() override;
  CoreDigitalBlockService(const CoreDigitalBlockService&) = delete;
  CoreDigitalBlockService& operator=(const CoreDigitalBlockService&) = delete;

  /// Project open: indexes `<project>/blocks` in the session's store
  /// (digital::open_project_blocks) and takes the project snapshot.
  std::vector<Finding> open_project(const std::filesystem::path& project);
  /// UI thread: re-takes the snapshot plan_import uses (PDK, grid, folder).
  void refresh_project();
  /// The indexed project folder; nullopt before open_project.
  [[nodiscard]] std::optional<std::filesystem::path> project() const;
  /// The result of check_attachment_hashes (UI thread).
  void set_hash_findings(std::vector<HashMismatch> mismatches);

  [[nodiscard]] std::vector<BlockSummary> list_blocks() override;
  [[nodiscard]] std::optional<BlockDetail> block_info(const std::string& name) override;
  [[nodiscard]] PlanOutcome plan_import(const ImportRequest& request, const ProgressSink& progress,
                                        const std::atomic<bool>& cancel) override;
  ServiceResult commit_import(const ImportPlanView& plan) override;
  ServiceResult set_representation(const std::string& block, Representation representation) override;
  [[nodiscard]] std::string default_instance_name(const std::string& block) override;
  PlacementResult place(const PlacementRequest& request) override;
  [[nodiscard]] std::vector<std::string> instances() override;
  [[nodiscard]] std::vector<SupplyEntry> supply_map(const std::string& instance) override;
  [[nodiscard]] std::vector<std::string> parent_nets() override;
  ServiceResult set_supply_map(const SupplyEdit& edit) override;
  [[nodiscard]] std::vector<Finding> supply_check() override;
  ServiceResult draw_strap(const StrapRequest& request) override;
  // Round 3 (tasks 4.8 desktop part, 7.2, 7.3): `block pdn` entries, the canvas
  // picks (selected block instance, the box centre), Reveal file, Open DEF view.
  [[nodiscard]] std::vector<std::string> pdn_entries(std::vector<Finding>& findings) override;
  [[nodiscard]] std::optional<std::string> selected_instance() override;
  [[nodiscard]] std::optional<std::pair<std::string, std::string>> box_center_um() override;
  [[nodiscard]] std::string stored_path(const std::string& block, const std::string& relative) override;
  ServiceResult open_def_view(const std::string& block) override;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

/// The core's halo outlines of the window's root cell as the overlay's
/// provider (digital_halo_overlay.hpp); registered by the main window.
[[nodiscard]] HaloProvider core_halo_provider(editor::EditorState& editor);

}  // namespace hefesto::shell::digital
