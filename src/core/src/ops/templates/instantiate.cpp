// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Placeholder substitution, planning and writing of template files; see
// hefesto/ops/templates/instantiate.hpp.
//
// Owner: PROJECT.

#include "hefesto/ops/templates/instantiate.hpp"

#include <algorithm>
#include <array>
#include <filesystem>
#include <set>
#include <system_error>
#include <utility>

#include "hefesto/ops/templates/codes.hpp"

namespace hefesto::ops::templates {

namespace {

namespace fs = std::filesystem;

diag::Status refuse_link(const platform::Path& path) {
  return diag::make(codes::kSymlink, "project path " + path.string() + " is a symbolic link; nothing is written "
                                     "through it");
}

/// lstat on `folder` and on every component of `relative` below it that
/// exists; a missing component is fine (it is created next).
diag::Status check_target(const platform::Path& folder, std::string_view relative) {
  std::error_code ec;
  if (fs::symlink_status(folder, ec).type() == fs::file_type::symlink) {
    return refuse_link(folder);
  }
  platform::Path current = folder;
  for (const auto& part : fs::path{std::string{relative}}) {
    current /= part;
    if (fs::symlink_status(current, ec).type() == fs::file_type::symlink) {
      return refuse_link(current);
    }
  }
  return diag::Done{};
}

}  // namespace

std::string substitute(std::string_view text, const Substitution& values) {
  const std::array<std::pair<std::string_view, std::string_view>, 3> keys = {{
      {"{name}", values.name},
      {"{pdk}", values.pdk},
      {"{pdk_version}", values.pdk_version},
  }};
  std::string out;
  out.reserve(text.size());
  std::size_t i = 0;
  while (i < text.size()) {
    const std::size_t open = text.find('{', i);
    if (open == std::string_view::npos) {
      break;
    }
    out.append(text.substr(i, open - i));
    i = open + 1;
    bool replaced = false;
    for (const auto& [key, value] : keys) {
      if (text.substr(open, key.size()) == key) {
        out.append(value);
        i = open + key.size();
        replaced = true;
        break;
      }
    }
    if (!replaced) {
      out.push_back('{');
    }
  }
  out.append(text.substr(std::min(i, text.size())));
  return out;
}

diag::Outcome<std::vector<PlannedFile>> plan_files(const LoadedTemplate& loaded, const Substitution& values,
                                                   const TemplateLimits& limits) {
  std::vector<PlannedFile> out;
  std::set<std::string> seen;
  const std::string where = loaded.location();
  for (const auto& file : loaded.manifest.files) {
    std::string dest = substitute(file.dest, values);
    if (auto ok = check_relative_path(dest, limits, "destination", where); !ok) {
      return ok.error();
    }
    if (dest == "hefesto.project" || !seen.insert(dest).second) {
      return diag::make(codes::kDestination, "template " + where + ": destination " + dest +
                                                 " is reserved or written twice");
    }
    auto size = loaded.tree->size(file.source);
    if (!size) {
      return size.error();
    }
    auto bytes = loaded.tree->read(file.source, size.value());
    if (!bytes) {
      return bytes.error();
    }
    out.push_back(PlannedFile{std::move(dest), file.substitute ? substitute(bytes.value(), values)
                                                               : std::move(bytes).value()});
  }
  return out;
}

diag::Status write_files(const std::vector<PlannedFile>& files, platform::FileSystem& fs,
                         const platform::Path& folder) {
  for (const auto& file : files) {
    if (auto ok = check_target(folder, file.dest); !ok) {
      return ok;
    }
    const platform::Path target = folder / file.dest;
    if (auto made = fs.create_directories(target.parent_path()); !made) {
      return made;
    }
    if (auto written = fs.write_atomic(target, file.bytes); !written) {
      return written;
    }
  }
  return diag::Done{};
}

}  // namespace hefesto::ops::templates
