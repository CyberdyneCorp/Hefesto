// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: DIFF (openspec/changes/m10-diff-collab design D4).

#include "hefesto/collab/cmd/sides.hpp"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "hefesto/cell/mag_io.hpp"
#include "hefesto/collab/codes.hpp"
#include "hefesto/collab/git/git_service.hpp"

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

bool has_cell_extension(std::string_view path) {
  return path.ends_with(".mag") || path.ends_with(".mag.gz");
}

/// `path` relative to `folder` when it lies inside it (both normal).
std::optional<std::string> inside(const platform::Path& folder, const platform::Path& path) {
  const platform::Path relative = path.lexically_relative(folder);
  if (relative.empty() || *relative.begin() == "..") {
    return std::nullopt;
  }
  return relative.generic_string();
}

/// Reads the cell files of one revision of one repository.
class RevisionReader {
 public:
  RevisionReader(GitService& git, std::string toplevel, std::string revision)
      : git_(&git), toplevel_(std::move(toplevel)), revision_(std::move(revision)) {}

  diag::Outcome<std::string> read(const std::string& path) const {
    auto bytes = git_->show(revision_, GitFile{toplevel_, path});
    return bytes.ok() ? cell::maybe_decompress(std::move(bytes).value()) : bytes;
  }

  /// The child `use` of a parent in the repository folder `location`.
  std::optional<SideCell> child(platform::FileSystem& fs, const std::string& location, const UseRec& use,
                                GitProblems& problems) const {
    const platform::Path top{toplevel_};
    const platform::Path folder = (top / location / use.path).lexically_normal();  // an absolute use.path replaces
    const auto relative = inside(top, folder / (use.child + ".mag"));
    if (!relative) {
      return platform::Path{use.path}.is_absolute() ? file_resolver(fs)({}, use) : std::nullopt;
    }
    for (const std::string_view ext : {"", ".gz"}) {
      auto text = read(*relative + std::string{ext});
      if (text.ok()) {
        return SideCell{std::move(text).value(), platform::Path{*relative}.parent_path().generic_string()};
      }
      if (text.error().code != codes::kGitFailed) {
        problems.push_back(text.error());
        return std::nullopt;
      }
    }
    return std::nullopt;
  }

 private:
  GitService* git_;
  std::string toplevel_;
  std::string revision_;
};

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

diag::Outcome<GitSpecifier> parse_git_specifier(std::string_view word) {
  constexpr std::string_view kPrefix = "git:";
  const std::string_view rest = word.starts_with(kPrefix) ? word.substr(kPrefix.size()) : std::string_view{};
  const std::size_t colon = rest.find(':');
  if (colon == std::string_view::npos || colon == 0 || colon + 1 == rest.size()) {
    return diag::make(codes::kDiffUsage, "\"" + std::string{word} + "\" is not git:<revision>:<path>");
  }
  return GitSpecifier{std::string{rest.substr(0, colon)}, std::string{rest.substr(colon + 1)}};
}

diag::Outcome<Side> git_side(GitService& git, platform::FileSystem& fs, const std::string& revision,
                             const std::string& path, std::string label, std::shared_ptr<GitProblems> problems) {
  auto file = git.locate(has_cell_extension(path) ? path : path + ".mag");
  if (!file.ok()) {
    return file.error();
  }
  const RevisionReader reader{git, file.value().toplevel, revision};
  auto text = reader.read(file.value().path);
  if (!text.ok()) {
    const bool missing = text.error().code == codes::kGitFailed;
    return missing ? diag::make(codes::kDiffSide, "Side not found: " + label + " (" + text.error().text + ")")
                   : text.error();
  }
  Side side;
  side.label = std::move(label);
  side.cell = cell_name_of(file.value().path);
  side.top = SideCell{std::move(text).value(), platform::Path{file.value().path}.parent_path().generic_string()};
  side.resolve = [reader, &fs, problems = std::move(problems)](const std::string& location, const UseRec& use) {
    return reader.child(fs, location, use, *problems);
  };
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
