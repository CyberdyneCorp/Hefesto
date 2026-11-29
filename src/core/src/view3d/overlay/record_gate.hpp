// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// E2's record and token caps of a `.res.ext` read, checked on the file's
// text before extflat::read_res_overlay tokenizes it (that reader keeps
// every record in memory and has no record cap of its own while extflat is
// frozen; a crafted file of short lines would take tens of GB before the
// count could be checked afterwards).
//
// Owner: OVERLAY (round 7).

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/platform/file_system.hpp"

namespace hefesto::view3d::overlay::detail {

/// Upper bounds of what efReadLine makes of a text: records counts the
/// physical lines with a non-blank character that do not start with `#`
/// (every record starts on one), tokens the starts of a run of non-blank
/// characters (every token starts one; a quoted blank only adds runs).
struct RecordCount {
  std::uint64_t records = 0;
  std::uint64_t tokens = 0;
};

[[nodiscard]] RecordCount count_records(std::string_view text) noexcept;

struct RecordBounds {
  std::uint64_t max_records = 0;
  std::uint64_t max_tokens = 0;
};

/// Passes every access to `base`; a read whose text is over `bounds`
/// fails instead (refused() then says why), so the reader never tokenizes
/// it.
class RecordGate final : public platform::FileSystem {
 public:
  RecordGate(platform::FileSystem& base, RecordBounds bounds) : base_(base), bounds_(bounds) {}

  diag::Outcome<std::string> read(const platform::Path& path) override;
  diag::Outcome<std::string> read_at_most(const platform::Path& path, std::size_t max_bytes) override;
  platform::StreamRead read_stream(const platform::Path& path) override;
  diag::Status write_atomic(const platform::Path& path, std::string_view data) override;
  diag::Status append(const platform::Path& path, std::string_view data) override;
  bool exists(const platform::Path& path) override;
  diag::Outcome<std::uint64_t> size(const platform::Path& path) override;
  diag::Outcome<std::vector<platform::Path>> list(const platform::Path& directory) override;
  diag::Status create_directories(const platform::Path& directory) override;
  diag::Status rename(const platform::Path& from, const platform::Path& to) override;
  diag::Status remove(const platform::Path& path) override;
  std::optional<std::filesystem::file_time_type> modified_time(const platform::Path& path) override;

  /// Why a read was refused ("more than N records"), nullopt when none was.
  [[nodiscard]] const std::optional<std::string>& refused() const noexcept { return refused_; }

 private:
  /// Whether `text` is within the bounds; records the reason when not.
  bool admit(std::string_view text);

  platform::FileSystem& base_;
  RecordBounds bounds_;
  std::optional<std::string> refused_;
};

}  // namespace hefesto::view3d::overlay::detail
