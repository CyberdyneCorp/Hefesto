// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Template trees (disk and embedded), load_template and the registry; see
// hefesto/ops/templates/registry.hpp.
//
// Owner: PROJECT.

#include "hefesto/ops/templates/registry.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <system_error>
#include <utility>

#include "hefesto/ops/templates/codes.hpp"

namespace hefesto::ops::templates {

namespace {

namespace fs = std::filesystem;

/// A template folder on disk. Every component from the folder down to the
/// file is checked with lstat (fs::symlink_status), so no symbolic link is
/// followed anywhere on the path (Q-TAPEOUT-148).
class DiskTree final : public TemplateTree {
 public:
  explicit DiskTree(platform::Path folder) : folder_(std::move(folder)) {}

  [[nodiscard]] diag::Outcome<std::uint64_t> size(std::string_view relative) const override {
    auto status = check_chain(relative);
    if (!status) {
      return status.error();
    }
    std::error_code ec;
    const auto bytes = fs::file_size(folder_ / std::string{relative}, ec);
    if (ec) {
      return missing(relative, ec.message());
    }
    return std::uint64_t{bytes};  // no cast: uintmax_t is uint64_t on LP64 Linux (GCC -Wuseless-cast)
  }

  [[nodiscard]] diag::Outcome<std::string> read(std::string_view relative, std::uint64_t max_bytes) const override {
    auto status = check_chain(relative);
    if (!status) {
      return status.error();
    }
    std::ifstream in(folder_ / std::string{relative}, std::ios::binary);
    if (!in) {
      return missing(relative, "cannot open");
    }
    std::string bytes;
    bytes.resize(max_bytes);  // size_t and uint64_t have the same width; no cast (GCC -Wuseless-cast)
    in.read(bytes.data(), static_cast<std::streamsize>(max_bytes));
    bytes.resize(static_cast<std::size_t>(in.gcount()));
    return bytes;
  }

  [[nodiscard]] std::string location() const override { return folder_.string(); }

 private:
  [[nodiscard]] diag::Diagnostic missing(std::string_view relative, const std::string& reason) const {
    return diag::make(codes::kMissingFile, "template " + location() + ": file " + std::string{relative} +
                                               " is missing or not a regular file (" + reason + ")");
  }

  // The folder itself, each directory below it, then the file.
  [[nodiscard]] diag::Status check_chain(std::string_view relative) const {
    platform::Path current = folder_;
    if (auto ok = check_component(current, true, relative); !ok) {
      return ok;
    }
    const fs::path rel{std::string{relative}};
    for (auto it = rel.begin(); it != rel.end(); ++it) {
      current /= *it;
      const bool last = std::next(it) == rel.end();
      if (auto ok = check_component(current, !last, relative); !ok) {
        return ok;
      }
    }
    return diag::Done{};
  }

  [[nodiscard]] diag::Status check_component(const platform::Path& path, bool directory,
                                             std::string_view relative) const {
    std::error_code ec;
    const fs::file_status status = fs::symlink_status(path, ec);
    if (status.type() == fs::file_type::symlink) {
      return diag::make(codes::kSymlink, "template " + location() + ": path " + std::string{relative} +
                                             " passes through the symbolic link " + path.string());
    }
    const bool ok = directory ? status.type() == fs::file_type::directory : status.type() == fs::file_type::regular;
    if (ec || !ok) {
      return missing(relative, directory ? "not a folder: " + path.string() : "not a regular file");
    }
    return diag::Done{};
  }

  platform::Path folder_;
};

/// The files of one built-in template, from the embedded table.
class EmbeddedTree final : public TemplateTree {
 public:
  explicit EmbeddedTree(std::string_view folder) : folder_(folder) {
    for (const auto& file : builtin_files()) {
      if (file.folder == folder) {
        files_.emplace(file.relative, file.bytes);
      }
    }
  }

  [[nodiscard]] diag::Outcome<std::uint64_t> size(std::string_view relative) const override {
    const auto it = files_.find(relative);
    if (it == files_.end()) {
      return missing(relative);
    }
    return std::uint64_t{it->second.size()};
  }

  [[nodiscard]] diag::Outcome<std::string> read(std::string_view relative, std::uint64_t max_bytes) const override {
    const auto it = files_.find(relative);
    if (it == files_.end()) {
      return missing(relative);
    }
    return std::string{it->second.substr(0, max_bytes)};
  }

  [[nodiscard]] std::string location() const override { return "built-in " + std::string{folder_}; }

 private:
  [[nodiscard]] diag::Diagnostic missing(std::string_view relative) const {
    return diag::make(codes::kMissingFile,
                      "template " + location() + ": file " + std::string{relative} + " is missing");
  }

  std::string_view folder_;
  std::map<std::string_view, std::string_view, std::less<>> files_;
};

diag::Status check_files(const LoadedTemplate& loaded, const TemplateLimits& limits) {
  std::uint64_t total = 0;
  for (const auto& file : loaded.manifest.files) {
    auto size = loaded.tree->size(file.source);
    if (!size) {
      return size.error();
    }
    total += size.value();
    if (total > limits.max_total_bytes) {
      return diag::make(codes::kTotalSize, "template " + loaded.location() + ": the listed files exceed the limit of " +
                                               std::to_string(limits.max_total_bytes) + " bytes in all");
    }
  }
  return diag::Done{};
}

bool shares_variant(const Template& a, const Template& b) {
  return std::any_of(a.pdk_variants.begin(), a.pdk_variants.end(),
                     [&](const std::string& variant) { return b.serves(variant); });
}

}  // namespace

diag::Outcome<LoadedTemplate> load_template(std::shared_ptr<const TemplateTree> tree, const TemplateLimits& limits,
                                            bool builtin) {
  const std::string where = tree->location();
  auto size = tree->size(kManifestName);
  if (!size) {
    return size.error();
  }
  if (size.value() > limits.max_manifest_bytes) {
    return diag::make(codes::kManifestSize, "template " + where + ": template.json is " +
                                                std::to_string(size.value()) + " bytes, over the limit of " +
                                                std::to_string(limits.max_manifest_bytes) + " bytes");
  }
  auto text = tree->read(kManifestName, limits.max_manifest_bytes + 1);
  if (!text) {
    return text.error();
  }
  auto manifest = parse_template(text.value(), limits, where);
  if (!manifest) {
    return manifest.error();
  }
  LoadedTemplate loaded{std::move(manifest).value(), std::move(tree), builtin};
  if (auto ok = check_files(loaded, limits); !ok) {
    return ok.error();
  }
  return loaded;
}

diag::Outcome<LoadedTemplate> read_template(const platform::Path& folder, const TemplateLimits& limits) {
  return load_template(std::make_shared<DiskTree>(folder), limits, false);
}

Registry Registry::builtin(const TemplateLimits& limits) {
  Registry registry;
  std::vector<std::string_view> folders;
  for (const auto& file : builtin_files()) {
    if (folders.empty() || folders.back() != file.folder) {
      folders.push_back(file.folder);
    }
  }
  for (const auto folder : folders) {
    auto loaded = load_template(std::make_shared<EmbeddedTree>(folder), limits, true);
    auto added = loaded ? registry.add(std::move(loaded).value()) : diag::Status{loaded.error()};
    if (!added) {
      registry.refused_.push_back(RefusedTemplate{"built-in " + std::string{folder}, added.error()});
    }
  }
  return registry;
}

void Registry::add_user_folder(const platform::Path& folder, const TemplateLimits& limits) {
  std::error_code ec;
  if (fs::symlink_status(folder, ec).type() != fs::file_type::directory) {
    return;
  }
  std::vector<platform::Path> children;
  for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
    children.push_back(it->path());
  }
  std::sort(children.begin(), children.end());
  for (const auto& child : children) {
    auto loaded = read_template(child, limits);
    auto added = loaded ? add(std::move(loaded).value()) : diag::Status{loaded.error()};
    if (!added) {
      refused_.push_back(RefusedTemplate{child.string(), added.error()});
    }
  }
}

diag::Status Registry::add(LoadedTemplate loaded) {
  for (const auto& existing : templates_) {
    if (existing.manifest.id == loaded.manifest.id && shares_variant(existing.manifest, loaded.manifest)) {
      return diag::make(codes::kDuplicateId, "template " + loaded.location() + ": id " + loaded.manifest.id +
                                                 " is already used by " + existing.location());
    }
  }
  templates_.push_back(std::move(loaded));
  return diag::Done{};
}

std::vector<const LoadedTemplate*> Registry::list(std::string_view variant) const {
  std::vector<const LoadedTemplate*> out;
  for (const auto& loaded : templates_) {
    if (loaded.manifest.serves(variant)) {
      out.push_back(&loaded);
    }
  }
  std::stable_sort(out.begin(), out.end(), [](const LoadedTemplate* a, const LoadedTemplate* b) {
    if (a->builtin != b->builtin) {
      return a->builtin;
    }
    return a->manifest.id < b->manifest.id;
  });
  return out;
}

const LoadedTemplate* Registry::find(std::string_view id, std::string_view variant) const {
  for (const auto& loaded : templates_) {
    if (loaded.manifest.id == id && loaded.manifest.serves(variant)) {
      return &loaded;
    }
  }
  return nullptr;
}

std::vector<diag::Diagnostic> Registry::refusal_warnings() const {
  std::vector<diag::Diagnostic> out;
  out.reserve(refused_.size());
  for (const auto& refused : refused_) {
    out.push_back(diag::make(codes::kRefused, "template " + refused.location + " is not offered: " +
                                                  refused.reason.code + " " + refused.reason.text));
  }
  return out;
}

}  // namespace hefesto::ops::templates
