// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// What `gds write` keeps of a layout with fill (Q-TAPEOUT-344). The fill
// digest is a cell property, which a GDS file does not carry, so the
// session remembers the path, size, SHA-256 and fill status of each such
// file, and `signoff run` of a file with the same SHA-256 knows whether its
// fill is current. Nothing is added to the file, and a cell without fill is
// not recorded (its file is not read back).
//
// Owner: FILLCELL.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/fill/api.hpp"

namespace hefesto::tapeout::fill {

struct WrittenLayout {
  platform::Path path;  // as the write command named it
  std::uint64_t size = 0;
  std::string sha256;
  FillStatus status = FillStatus::none;  // of the written cell, at the write
  std::vector<std::string> renamed;      // the write's GDS-WRITE-007 messages
};

/// The newest writes of a session, newest last.
struct WrittenLayouts {
  static constexpr std::size_t kMax = 16;
  std::vector<WrittenLayout> entries;

  /// The newest entry with `sha256`, or nullptr.
  [[nodiscard]] const WrittenLayout* find(std::string_view sha256) const noexcept;
};

/// Records the file `path`, just written from `root`, in
/// `session.written_layouts` when `root` has a fill cell; else drops the
/// path's earlier entry. A file that cannot be read back is not recorded.
void record_written_layout(editor::EditorState& session, const db::CellDef& root, platform::FileSystem& files,
                           const platform::Path& path, std::vector<std::string> renamed = {});

}  // namespace hefesto::tapeout::fill
