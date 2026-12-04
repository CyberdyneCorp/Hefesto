// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Import Block sheet's view model (board docs/design/mockups/
// DigitalBlocks.dc.html pins 3-6; openspec/changes/m10-digital-flow task 7.2,
// design D13, D14; capability digital-flow-block-import, requirements
// "Import sources", "Name and geometry consistency checks", "Platform
// availability"):
//
//   - the source picker (run final/, MACROS entry, loose files) and its
//     fields build an ImportRequest; command() is the exact `block import`
//     line the sheet echoes;
//   - plan() runs the core's plan_import on the DigitalJobHost off the UI
//     thread with progress and cancel; correcting a file's view
//     (correct_view) re-plans with the override, so the view rows, the
//     checks and the warnings follow the corrected plan;
//   - checks 1 and 2 stop (Import disabled; check 1 with several macros
//     offers the choice); checks 3 to 5 are warnings and Import says how
//     many; a plan with a LEF but no GDS shows the abstract-only notice
//     (DIGITAL-BLOCK-004, Q-DIGITAL-5);
//   - cancel() stops the plan: the sheet goes back to the state it had
//     before plan() (the previous plan, if any, is kept) and nothing is
//     committed, since planning writes nothing (design D6);
//   - on iPadOS import is unavailable (DIGITAL-BLOCK-011): plan() and
//     commit() refuse and the sheet shows the reason.
//
// Toolkit-free and unit-tested. Owner: SHELL.

#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/shell/digital_block_service.hpp"
#include "hefesto/shell/digital_job_host.hpp"

namespace hefesto::shell::digital {

enum class ImportPhase : std::uint8_t { editing, planning, planned, refused };

struct ImportViewRow {
  std::string file;
  std::string inferred;  // "–" when unknown
  std::string view;      // effective view id or "skip"
  std::string corner;
  bool corrected = false;
};

/// The text DIGITAL-BLOCK-011 shows where import is unavailable.
[[nodiscard]] std::string desktop_only_import_text();

/// The view ids the View picker offers, then "skip".
[[nodiscard]] const std::vector<std::string>& view_choices();

class DigitalImportModel {
 public:
  /// `ipad`: the platform is iPadOS (import and update unavailable).
  DigitalImportModel(DigitalBlockService& service, DigitalJobHost& host, bool ipad = false);
  /// Cancels and waits for a running plan (its end callback refers to the model).
  ~DigitalImportModel();
  DigitalImportModel(const DigitalImportModel&) = delete;
  DigitalImportModel& operator=(const DigitalImportModel&) = delete;

  // --- source ---
  void set_source(ImportSourceKind kind);
  void set_path(std::string path);
  void set_macro_key(std::string key);
  void set_files(std::vector<std::string> files);
  void set_name(std::string name);
  void choose_lef_macro(std::string macro);
  [[nodiscard]] const ImportRequest& request() const noexcept { return request_; }
  /// `block import <source> [-macro <key>] [-view <file> <id>]... [-name <n>]`
  /// (`-name` mirrors hefesto-cli's --name; open item for the core command).
  [[nodiscard]] std::string command() const;

  // --- planning ---
  [[nodiscard]] bool available() const noexcept { return !ipad_; }
  /// Starts planning on the job host; false when unavailable, busy or the
  /// source is incomplete.
  bool plan();
  /// Corrects the view of `file` ("skip" leaves it out) and re-plans.
  bool correct_view(const std::string& file, const std::string& view);
  bool cancel();
  [[nodiscard]] ImportPhase phase() const noexcept { return phase_; }
  /// The progress card text while planning ("" otherwise).
  [[nodiscard]] std::string progress_line() const;
  [[nodiscard]] const std::optional<Progress>& progress() const noexcept { return progress_; }

  // --- results ---
  [[nodiscard]] std::vector<ImportViewRow> view_rows() const;
  /// "● 1 …" for passed checks, "▲ 3 …" warnings, "■ 1 …" errors.
  [[nodiscard]] std::vector<std::string> check_lines() const;
  /// Finding lines of the plan or of the refusal (the abstract-only notice first).
  [[nodiscard]] std::vector<std::string> finding_lines() const;
  [[nodiscard]] std::optional<std::string> abstract_only_notice() const;
  /// The LEF macros to choose from (check 1); empty otherwise.
  [[nodiscard]] std::vector<std::string> lef_macro_choices() const;
  [[nodiscard]] std::size_t warning_count() const;
  [[nodiscard]] bool can_import() const;
  /// "Import", "Import with 2 warnings".
  [[nodiscard]] std::string import_label() const;
  /// Commits the plan (UI thread, one undo group in the core).
  ServiceResult commit();
  /// The sheet's banner text when import is unavailable ("" otherwise).
  [[nodiscard]] std::string unavailable_text() const;

 private:
  [[nodiscard]] bool source_complete() const;
  [[nodiscard]] bool blocked() const;
  void plan_ended(bool cancelled, PlanOutcome outcome);

  DigitalBlockService& service_;
  DigitalJobHost& host_;
  bool ipad_ = false;
  ImportRequest request_;
  ImportRequest request_before_;  // restored by a cancelled plan
  ImportPhase phase_ = ImportPhase::editing;
  ImportPhase phase_before_ = ImportPhase::editing;
  std::optional<ImportPlanView> plan_;
  std::vector<Finding> refusal_;
  std::optional<Progress> progress_;
  std::shared_ptr<PlanOutcome> pending_;
};

}  // namespace hefesto::shell::digital
