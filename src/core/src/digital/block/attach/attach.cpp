// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Attached views and DEF inspection (hefesto/digital/block/attach/
// attach.hpp; digital-flow-block-import "Attached views", "DEF view
// inspection"; design D6; tasks.md 4.8). detach lives in
// digital/block/rep/detach.cpp.
//
// Owner: PLACE (m10-digital-flow round 1, task 4.8).

#include "hefesto/digital/block/attach/attach.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <regex>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/db/cell.hpp"
#include "hefesto/db/paint.hpp"
#include "hefesto/db/property.hpp"
#include "hefesto/def/read/read.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/digital/block/store/store.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/gds/stream/io.hpp"
#include "hefesto/lef/read/read.hpp"
#include "hefesto/pdk/catalog.hpp"
#include "hefesto/pdk/manager.hpp"
#include "hefesto/pdk/sha256.hpp"

namespace hefesto::digital {

namespace {

constexpr std::array<std::string_view, 4> kLayoutViews{"def", "gds", "lef", "mag"};

void add_files(const BlockRecord& record, const std::string& view, const std::string& corner, const FileList& files,
               std::vector<AttachmentInfo>& out) {
  for (const ViewFile& f : files) {
    out.push_back(AttachmentInfo{view, corner, f.path, record.dir / f.path, f.bytes, f.sha256});
  }
}

std::string hash_of(std::string_view data) {
  pdk::Sha256 sha;
  sha.update(data);
  return sha.finish_hex();
}

diag::Diagnostic read_error(const platform::Path& path, const std::string& why) {
  return diag::make(diag::codes::kPlatformRead, "cannot read " + path.generic_string() + why);
}

// The local file in kAttachmentHashChunk pieces, stopping past `max_bytes`.
diag::Outcome<std::string> streamed_hash(const platform::Path& path, std::uint64_t max_bytes) {
  std::ifstream in{path, std::ios::binary};
  if (!in) {
    return read_error(path, "");
  }
  pdk::Sha256 sha;
  std::vector<char> chunk(kAttachmentHashChunk);
  std::uint64_t total = 0;
  while (in && total <= max_bytes) {
    in.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
    const std::streamsize got = in.gcount();
    if (got > 0) {
      sha.update(std::string_view{chunk.data(), static_cast<std::size_t>(got)});
      total += static_cast<std::uint64_t>(got);
    }
  }
  if (in.bad()) {
    return read_error(path, ": read error");
  }
  if (total > max_bytes) {
    return read_error(path, ": longer than " + std::to_string(max_bytes) + " bytes");
  }
  return sha.finish_hex();
}

std::optional<diag::Diagnostic> verify_one(BlockStore& store, std::string_view block, const AttachmentInfo& a) {
  platform::FileSystem& fs = store.files();
  const std::uint64_t limit = store.limits().view_file_bytes;
  const auto size = fs.size(a.reveal_path);
  if (size && size.value() > limit) {
    return diag::make(codes::kAttachmentHash, "Attachment " + a.path + " of block " + std::string{block} +
                                                  " is larger than the view-file limit; its hash was not checked.");
  }
  const auto hash = attachment_sha256(fs, a.reveal_path, limit);
  if (!hash) {
    return diag::make(codes::kAttachmentHash, "Attachment " + a.path + " of block " + std::string{block} +
                                                  " cannot be read: " + hash.error().text);
  }
  if (hash.value() != a.sha256) {
    return diag::make(codes::kAttachmentHash, "Attachment " + a.path + " of block " + std::string{block} +
                                                  ": its SHA-256 no longer matches the manifest.");
  }
  return std::nullopt;
}

/// The enabled installed variant `variant` of the PDK store, or nullopt.
std::optional<platform::Path> store_variant(platform::FileSystem& fs, std::string_view variant) {
  auto host = pdk::make_local_install_host();
  auto fetcher = pdk::make_unsupported_fetcher();
  pdk::PdkManager manager{fs, *host, *fetcher, pdk::Catalog::builtin()};
  manager.set_root(manager.resolve_root(std::nullopt));
  const auto installed = manager.installed();
  if (!installed) {
    return std::nullopt;
  }
  for (const pdk::InstalledVersion& v : installed.value()) {
    if (v.variant == variant && v.enabled) {
      return v.path;
    }
  }
  return std::nullopt;
}

std::vector<platform::Path> listed(platform::FileSystem& fs, const platform::Path& dir, std::string_view extension) {
  std::vector<platform::Path> out;
  const auto entries = fs.list(dir);
  if (!entries) {
    return out;
  }
  for (const platform::Path& p : entries.value()) {
    if (p.extension() == extension) {
      out.push_back(p);
    }
  }
  return out;
}

/// The DEF text with its DESIGN statement naming `name`.
std::string renamed_design(const std::string& text, const std::string& name) {
  static const std::regex design{R"((^|\n)([ \t]*DESIGN[ \t]+)[^ \t;\r\n]+)"};
  return std::regex_replace(text, design, "$1$2" + name, std::regex_constants::format_first_only);
}

diag::Status read_lefs(editor::EditorState& editor, platform::FileSystem& fs,
                       const std::vector<platform::Path>& lefs) {
  for (const platform::Path& lef_path : lefs) {
    lef::LefReadOptions options;
    options.files = &fs;
    options.typed_name = lef_path.generic_string();
    const cmd::CommandResult r = lef::read(editor, lef_path, options);
    if (!r.ok()) {
      return r.diagnostics.empty() ? diag::make(codes::kNoLef, "Cannot read " + lef_path.generic_string())
                                   : r.diagnostics.back();
    }
  }
  return diag::Done{};
}

struct DefSource {
  platform::Path path;
  std::vector<platform::Path> lefs;
  platform::FileSystem* fs = nullptr;
};

diag::Outcome<DefSource> def_source(BlockStore& store, std::string_view block, const DefViewOptions& options) {
  const BlockRecord* record = store.find(block);
  if (record == nullptr || !record->manifest) {
    return diag::make(codes::kBadName, "No block named \"" + std::string{block} + "\" is available.");
  }
  const ViewEntry* view = record->manifest->view("def");
  const FileList* files = view == nullptr ? nullptr
                          : view->cornered ? (view->corners.empty() ? nullptr : &view->corners.begin()->second)
                                           : &view->files;
  if (files == nullptr || files->empty()) {
    return diag::make(codes::kBadManifest, "Block " + std::string{block} + " has no def view.");
  }
  DefSource out;
  out.fs = options.files != nullptr ? options.files : &store.files();
  out.path = record->dir / files->front().path;
  const std::string scl = options.scl.value_or(record->manifest->pdk.scl.value_or(""));
  const auto variant = options.variant_dir ? options.variant_dir : store_variant(*out.fs, record->manifest->pdk.name);
  if (variant && !scl.empty()) {
    out.lefs = pdk_def_lefs(*out.fs, *variant, scl);
  }
  return out;
}

void unqueue_one(editor::EditorState& editor, db::CellDef& cell, std::set<const db::CellDef*>& seen) {
  if (!seen.insert(&cell).second) {
    return;
  }
  (void)editor.drc.pending.remove(cell);
  const db::PaintRow clear = db::erase_row(*editor.technology, tech::kPlaneDrcCheck, tech::kCheckPaint);
  (void)cell.plane(tech::kPlaneDrcCheck).paint(db::whole_plane(), clear);
  for (const auto& use : cell.uses()) {
    if (use->def->flags().no_edit) {
      unqueue_one(editor, *use->def, seen);
    }
  }
}

}  // namespace

void unqueue_block_cells(editor::EditorState& editor, db::CellDef& block) {
  std::set<const db::CellDef*> seen;
  unqueue_one(editor, block, seen);
}

bool is_layout_view(std::string_view view) noexcept {
  return std::find(kLayoutViews.begin(), kLayoutViews.end(), view) != kLayoutViews.end();
}

std::vector<AttachmentInfo> block_attachments(const BlockStore& store, std::string_view block) {
  std::vector<AttachmentInfo> out;
  const BlockRecord* record = store.find(block);
  if (record == nullptr || !record->manifest) {
    return out;
  }
  for (const auto& [view, entry] : record->manifest->views) {
    if (is_layout_view(view)) {
      continue;
    }
    if (!entry.cornered) {
      add_files(*record, view, {}, entry.files, out);
      continue;
    }
    for (const auto& [corner, files] : entry.corners) {
      add_files(*record, view, corner, files, out);
    }
  }
  return out;
}

diag::Outcome<std::string> attachment_sha256(platform::FileSystem& fs, const platform::Path& path,
                                             std::uint64_t max_bytes) {
  if (dynamic_cast<platform::LocalFileSystem*>(&fs) != nullptr) {
    return streamed_hash(path, max_bytes);
  }
  const auto data = fs.read_at_most(path, max_bytes);
  if (!data) {
    return data.error();
  }
  return hash_of(data.value());
}

std::vector<diag::Diagnostic> verify_block_attachments(BlockStore& store, std::string_view block) {
  std::vector<diag::Diagnostic> out;
  for (const AttachmentInfo& a : block_attachments(store, block)) {
    if (auto problem = verify_one(store, block, a)) {
      out.push_back(std::move(*problem));
    }
  }
  return out;
}

std::vector<diag::Diagnostic> verify_attachments(BlockStore& store) {
  std::vector<diag::Diagnostic> out;
  for (const std::string& name : store.names()) {
    for (diag::Diagnostic& d : verify_block_attachments(store, name)) {
      out.push_back(std::move(d));
    }
  }
  return out;
}

std::string def_view_name(std::string_view block) {
  return std::string{block} + "__def";
}

std::vector<platform::Path> pdk_def_lefs(platform::FileSystem& fs, const platform::Path& variant_dir,
                                         std::string_view scl) {
  const platform::Path lib = variant_dir / "libs.ref" / std::string{scl};
  std::vector<platform::Path> tech = listed(fs, lib / "techlef", ".tlef");
  std::stable_partition(tech.begin(), tech.end(), [](const platform::Path& p) {
    return p.filename().string().find("__nom") != std::string::npos;
  });
  std::vector<platform::Path> out(tech.begin(), tech.begin() + (tech.empty() ? 0 : 1));
  for (platform::Path& p : listed(fs, lib / "lef", ".lef")) {
    out.push_back(std::move(p));
  }
  return out;
}

diag::Outcome<db::CellDef*> open_def_view(editor::EditorState& editor, std::string_view block,
                                          const DefViewOptions& options) {
  const std::string name = def_view_name(block);
  if (db::CellDef* open = editor.cells.find(name)) {
    return open;
  }
  auto source = def_source(block_store(editor), block, options);
  if (!source) {
    return source.error();
  }
  if (auto lefs = read_lefs(editor, *source.value().fs, source.value().lefs); !lefs) {
    return lefs.error();
  }
  auto text = source.value().fs->read(source.value().path);
  if (!text) {
    return text.error();
  }
  const std::string renamed = renamed_design(text.value(), name);
  std::vector<std::byte> bytes(renamed.size());
  std::transform(renamed.begin(), renamed.end(), bytes.begin(), [](char c) { return static_cast<std::byte>(c); });
  gds::MemorySource input{std::move(bytes)};
  def::DefReadOptions read_options;
  read_options.labels = true;
  read_options.typed_name = source.value().path.generic_string();
  const cmd::CommandResult read = def::read(editor, input, read_options.typed_name, read_options);
  db::CellDef* cell = editor.cells.find(name);
  if (!read.ok() || cell == nullptr) {
    return read.diagnostics.empty() ? diag::make(codes::kBadManifest, "The def view of " + std::string{block} +
                                                                          " has no design.")
                                    : read.diagnostics.back();
  }
  db::set_property(*cell, kDefViewProperty, db::PropertyValue{std::string{block}});
  cell->flags().no_edit = true;
  return cell;
}

diag::Outcome<db::CellDef*> open_def_view(editor::EditorState& editor, std::string_view block) {
  return open_def_view(editor, block, DefViewOptions{});
}

}  // namespace hefesto::digital
