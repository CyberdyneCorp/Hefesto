// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The tile streams of the sky130 tiled fill (capability
// tapeout-fill-and-density "In-process execution on every platform";
// Q-TAPEOUT-47; design D6): a file system the flow's private sessions write
// their per-tile GDS files to. Files under the store's folder (the project
// cache, <project>/.hefesto/cache/tapeout-fill/) are held in memory until
// together they would pass the spill threshold (512 MiB); later ones are
// written to that folder on the base file system. Every other path goes to
// the base file system unchanged, so the sessions read the technology and
// the input layout and write the final output as usual. clear() removes the
// spilled files; take() hands one file's bytes out (for `-keep`).
// Thread-safe: the flow's workers write to one store.
//
// Owner: SKYFILL.

#pragma once

#include <cstdint>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/platform/file_system.hpp"

namespace hefesto::tapeout::fill {

class TileStore final : public platform::FileSystem {
 public:
  /// `folder` is where the tile files live; `spill_bytes` the memory they
  /// may take before the next one goes to `base` under `folder`.
  TileStore(platform::FileSystem& base, platform::Path folder, std::uint64_t spill_bytes);
  ~TileStore() override;
  TileStore(const TileStore&) = delete;
  TileStore& operator=(const TileStore&) = delete;

  [[nodiscard]] const platform::Path& folder() const noexcept { return folder_; }
  /// The bytes held in memory now.
  [[nodiscard]] std::uint64_t memory_bytes() const;
  /// The files written to the base file system (spilled), sorted.
  [[nodiscard]] std::vector<platform::Path> spilled() const;
  /// Removes every spilled file from the base file system and forgets
  /// every file of the store.
  void clear();

  diag::Outcome<std::string> read(const platform::Path& path) override;
  diag::Status write_atomic(const platform::Path& path, std::string_view data) override;
  diag::Status append(const platform::Path& path, std::string_view data) override;
  bool exists(const platform::Path& path) override;
  diag::Outcome<std::uint64_t> size(const platform::Path& path) override;
  diag::Outcome<std::vector<platform::Path>> list(const platform::Path& directory) override;
  diag::Status create_directories(const platform::Path& directory) override;
  diag::Status rename(const platform::Path& from, const platform::Path& to) override;
  diag::Status remove(const platform::Path& path) override;

 private:
  [[nodiscard]] bool owns(const platform::Path& path) const;
  [[nodiscard]] platform::Path key(const platform::Path& path) const;

  platform::FileSystem& base_;
  platform::Path folder_;
  std::uint64_t spill_bytes_;
  mutable std::mutex mutex_;
  std::map<platform::Path, std::string> memory_;
  std::set<platform::Path> spilled_;
  std::uint64_t memory_total_ = 0;
};

}  // namespace hefesto::tapeout::fill
