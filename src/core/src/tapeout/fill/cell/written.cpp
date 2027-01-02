// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The session's record of written layouts with fill (see
// hefesto/tapeout/fill/cell/written.hpp; Q-TAPEOUT-344).
//
// Owner: FILLCELL.

#include "hefesto/tapeout/fill/cell/written.hpp"

#include <algorithm>
#include <memory>
#include <optional>
#include <utility>

#include "hefesto/editor/editor_state.hpp"
#include "hefesto/pdk/sha256.hpp"

namespace hefesto::tapeout::fill {

namespace {

// Sets the size and SHA-256 of `out` from the file, in chunks where the
// file system can read them; false when it cannot be read.
bool hash_file(platform::FileSystem& files, WrittenLayout& out) {
  pdk::Sha256 hash;
  if (!files.ranged_reads()) {
    const auto text = files.read(out.path);
    if (!text.ok()) {
      return false;
    }
    hash.update(text.value());
    out.size = text.value().size();
    out.sha256 = hash.finish_hex();
    return true;
  }
  std::vector<std::byte> chunk(std::size_t{4} << 20);
  for (;;) {
    const auto got = files.read_range(out.path, out.size, chunk);
    if (!got.ok()) {
      return false;
    }
    if (got.value() == 0) {
      break;
    }
    hash.update(std::string_view{reinterpret_cast<const char*>(chunk.data()), got.value()});  // NOLINT(*-reinterpret-cast)
    out.size += got.value();
  }
  out.sha256 = hash.finish_hex();
  return true;
}

}  // namespace

const WrittenLayout* WrittenLayouts::find(std::string_view sha256) const noexcept {
  const auto it = std::find_if(entries.rbegin(), entries.rend(), [&](const WrittenLayout& e) { return e.sha256 == sha256; });
  return it == entries.rend() ? nullptr : &*it;
}

void record_written_layout(editor::EditorState& session, const db::CellDef& root, platform::FileSystem& files,
                           const platform::Path& path, std::vector<std::string> renamed) {
  WrittenLayout made{path, 0, {}, status(session, root), std::move(renamed)};
  const bool record = made.status != FillStatus::none && hash_file(files, made);
  if (!record && session.written_layouts == nullptr) {
    return;
  }
  auto next = session.written_layouts != nullptr ? std::make_shared<WrittenLayouts>(*session.written_layouts)
                                                 : std::make_shared<WrittenLayouts>();
  std::erase_if(next->entries, [&](const WrittenLayout& e) { return e.path == path; });
  if (record) {
    if (next->entries.size() >= WrittenLayouts::kMax) {
      next->entries.erase(next->entries.begin());
    }
    next->entries.push_back(std::move(made));
  }
  session.written_layouts = std::move(next);
}

}  // namespace hefesto::tapeout::fill
