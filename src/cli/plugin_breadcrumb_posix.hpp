// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The crash breadcrumb file of hefesto-cli and the desktop (capability
// plugin-api, Requirement "Fault counter and breadcrumbs"; Q-PLUGIN-21;
// openspec/changes/m13-plugins design D15, task 12.4): a 4 KiB file
// `<app state>/plugins/breadcrumb` (ops::state_dir(): HEFESTO_STATE_DIR, else
// the platform's app storage folder) mapped once, MAP_SHARED, so the
// records the core writes into it survive a crash of the process. One
// session at a time writes it: the store holds an exclusive flock(2) on the
// file while it lives, so a second session started meanwhile (another
// hefesto-cli, a parallel test) neither reports the first one's open record
// as a crash nor overwrites it; that session keeps its breadcrumbs in memory.
// The lock goes with the process, so a crash leaves no stale lock. The core
// cannot map files (scripts/check_core_includes.py); it sees the span
// through plugin::BreadcrumbStore.
//
// Owner: FAULT (m13-plugins design D3).

#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>

#include "hefesto/plugin/fault/breadcrumb.hpp"

namespace hefesto::cli {

/// `<app state>/plugins/breadcrumb`.
[[nodiscard]] std::filesystem::path breadcrumb_path();

class PosixBreadcrumbStore final : public plugin::BreadcrumbStore {
 public:
  struct Opened {
    std::unique_ptr<PosixBreadcrumbStore> store;  // null: busy or failed
    bool busy = false;                            // another session holds the file
    std::string error;                            // why it failed (not busy)
  };
  /// Maps `path` (created with its folder, sized to 4 KiB) and locks it.
  [[nodiscard]] static Opened open(const std::filesystem::path& path);
  /// The file's content when it exists, has the breadcrumb size and no
  /// session holds it, read without creating or mapping anything (a session
  /// that loads no plugin still reports the previous one).
  [[nodiscard]] static std::unique_ptr<plugin::MemoryBreadcrumbStore> read(const std::filesystem::path& path);

  ~PosixBreadcrumbStore() override;
  PosixBreadcrumbStore(const PosixBreadcrumbStore&) = delete;
  PosixBreadcrumbStore& operator=(const PosixBreadcrumbStore&) = delete;
  PosixBreadcrumbStore(PosixBreadcrumbStore&&) = delete;
  PosixBreadcrumbStore& operator=(PosixBreadcrumbStore&&) = delete;

  [[nodiscard]] std::span<std::byte> bytes() noexcept override { return {base_, plugin::kBreadcrumbBytes}; }

 private:
  PosixBreadcrumbStore(std::byte* base, int fd) noexcept : base_(base), fd_(fd) {}
  std::byte* base_;
  int fd_;  // open while the store lives: it holds the lock
};

}  // namespace hefesto::cli
