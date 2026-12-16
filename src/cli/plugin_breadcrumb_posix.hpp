// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The crash breadcrumb file of hefesto-cli and the desktop (capability
// plugin-api, Requirement "Fault counter and breadcrumbs"; Q-PLUGIN-21;
// openspec/changes/m13-plugins design D15, task 12.4): a 4 KiB file
// `<app state>/plugins/breadcrumb` (ops::state_dir(): HEFESTO_STATE_DIR, else
// the platform's app storage folder) mapped once, MAP_SHARED, so the
// records the core writes into it survive a crash of the process. The core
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
  /// Maps `path` (created with its folder, sized to 4 KiB). nullptr and
  /// `error` set when the file cannot be created or mapped.
  [[nodiscard]] static std::unique_ptr<PosixBreadcrumbStore> open(const std::filesystem::path& path, std::string& error);
  /// The file's content when it exists and has the breadcrumb size, read
  /// without creating or mapping anything (a session that loads no plugin
  /// still reports the previous one).
  [[nodiscard]] static std::unique_ptr<plugin::MemoryBreadcrumbStore> read(const std::filesystem::path& path);

  ~PosixBreadcrumbStore() override;
  PosixBreadcrumbStore(const PosixBreadcrumbStore&) = delete;
  PosixBreadcrumbStore& operator=(const PosixBreadcrumbStore&) = delete;
  PosixBreadcrumbStore(PosixBreadcrumbStore&&) = delete;
  PosixBreadcrumbStore& operator=(PosixBreadcrumbStore&&) = delete;

  [[nodiscard]] std::span<std::byte> bytes() noexcept override { return {base_, plugin::kBreadcrumbBytes}; }

 private:
  explicit PosixBreadcrumbStore(std::byte* base) noexcept : base_(base) {}
  std::byte* base_;
};

}  // namespace hefesto::cli
