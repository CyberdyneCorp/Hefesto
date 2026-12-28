// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: DIFF (openspec/changes/m10-diff-collab design D4).

#include "hefesto/collab/cmd/sides.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "hefesto/cell/mag_io.hpp"
#include "hefesto/collab/codes.hpp"

namespace hefesto::collab {

namespace {

diag::Outcome<std::string> read_cell_file(platform::FileSystem& fs, const platform::Path& path) {
  auto bytes = fs.read(path);
  if (!bytes.ok()) {
    return diag::make(codes::kDiffSide, "Cannot read cell file " + path.string() + ": " + bytes.error().text);
  }
  auto text = cell::maybe_decompress(std::move(bytes).value());
  if (!text.ok()) {
    return diag::make(codes::kDiffSide, "Cannot read cell file " + path.string() + ": " + text.error().text);
  }
  return std::move(text).value();
}

platform::Path existing(platform::FileSystem& fs, const std::string& path) {
  const platform::Path p{path};
  if (fs.exists(p) || p.extension() == ".mag") {
    return p;
  }
  return platform::Path{path + ".mag"};
}

}  // namespace

std::string cell_name_of(const std::string& path) {
  const std::string file = platform::Path{path}.filename().string();
  std::string_view name = file;
  for (const std::string_view ext : {std::string_view{".gz"}, std::string_view{".mag"}}) {
    if (name.size() > ext.size() && name.ends_with(ext)) {
      name.remove_suffix(ext.size());
    }
  }
  return std::string{name};
}

diag::Outcome<Side> file_side(platform::FileSystem& fs, const std::string& path, std::string label) {
  const platform::Path p = existing(fs, path);
  auto text = read_cell_file(fs, p);
  if (!text.ok()) {
    return text.error();
  }
  Side side;
  side.label = std::move(label);
  side.cell = cell_name_of(p.string());
  side.top = SideCell{std::move(text).value(), p.parent_path().string()};
  side.resolve = file_resolver(fs);
  return side;
}

Side empty_side(std::string cell, std::string label) {
  Side side;
  side.label = std::move(label);
  side.cell = std::move(cell);
  side.empty = true;
  return side;
}

ChildResolver file_resolver(platform::FileSystem& fs) {
  return [&fs](const std::string& parent_location, const UseRec& use) -> std::optional<SideCell> {
    platform::Path dir{parent_location};
    if (!use.path.empty()) {
      const platform::Path p{use.path};
      dir = p.is_absolute() ? p : dir / p;
    }
    for (const std::string_view ext : {".mag", ".mag.gz"}) {
      const platform::Path file = dir / (use.child + std::string{ext});
      if (!fs.exists(file)) {
        continue;
      }
      auto text = read_cell_file(fs, file);
      if (text.ok()) {
        return SideCell{std::move(text).value(), dir.string()};
      }
    }
    return std::nullopt;
  };
}

}  // namespace hefesto::collab
