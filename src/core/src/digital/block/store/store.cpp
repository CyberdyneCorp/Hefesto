// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs of the block store (tasks.md 3.3 replaces them).
//
// Owner: BLOCK.

#include "hefesto/digital/block/store/store.hpp"

#include <map>
#include <utility>

#include "hefesto/digital/not_implemented.hpp"
#include "hefesto/editor/editor_state.hpp"

namespace hefesto::digital {

struct BlockStore::Impl {
  platform::LocalFileSystem local;
  platform::FileSystem* fs = nullptr;
  Limits limits;
  platform::Path project;
  bool indexed = false;
  HostPlatform platform = build_platform();
  std::map<std::string, BlockRecord, std::less<>> blocks;
  std::vector<platform::Path> read;
};

BlockStore::BlockStore(platform::FileSystem* fs, Limits limits) : impl_(std::make_unique<Impl>()) {
  impl_->fs = fs != nullptr ? fs : &impl_->local;
  impl_->limits = limits;
}

BlockStore::~BlockStore() = default;

std::vector<diag::Diagnostic> BlockStore::index(const platform::Path& project) {
  impl_->project = project;
  impl_->indexed = true;
  return {not_implemented("digital::BlockStore::index")};
}

const platform::Path& BlockStore::project() const noexcept {
  return impl_->project;
}

bool BlockStore::indexed() const noexcept {
  return impl_->indexed;
}

const BlockRecord* BlockStore::find(std::string_view name) const {
  const auto it = impl_->blocks.find(name);
  return it == impl_->blocks.end() ? nullptr : &it->second;
}

BlockRecord* BlockStore::find(std::string_view name) {
  const auto it = impl_->blocks.find(name);
  return it == impl_->blocks.end() ? nullptr : &it->second;
}

std::vector<std::string> BlockStore::names() const {
  std::vector<std::string> out;
  for (const auto& entry : impl_->blocks) {
    out.push_back(entry.first);
  }
  return out;
}

diag::Status BlockStore::load(editor::EditorState& /*editor*/, std::string_view /*name*/) {
  return not_implemented("digital::BlockStore::load");
}

void BlockStore::put(BlockRecord record) {
  std::string name = record.name;
  impl_->blocks.insert_or_assign(std::move(name), std::move(record));
}

platform::FileSystem& BlockStore::files() noexcept {
  return *impl_->fs;
}

const Limits& BlockStore::limits() const noexcept {
  return impl_->limits;
}

void BlockStore::set_limits(const Limits& limits) {
  impl_->limits = limits;
}

HostPlatform BlockStore::platform() const noexcept {
  return impl_->platform;
}

void BlockStore::set_platform(HostPlatform platform) noexcept {
  impl_->platform = platform;
}

const std::vector<platform::Path>& BlockStore::files_read() const noexcept {
  return impl_->read;
}

void BlockStore::note_read(const platform::Path& path) {
  impl_->read.push_back(path);
}

BlockStore& block_store(editor::EditorState& /*editor*/) {
  // Scaffold: one process-wide store until the H1 resolver keeps it per session.
  static BlockStore store;
  return store;
}

BlockStore* find_block_store(editor::EditorState& /*editor*/) {
  return nullptr;
}

std::vector<diag::Diagnostic> open_project_blocks(editor::EditorState& /*editor*/, const platform::Path& /*project*/,
                                                  platform::FileSystem* /*fs*/) {
  return {not_implemented("digital::open_project_blocks")};
}

platform::Path block_dir(const platform::Path& project, std::string_view name) {
  return project / std::string{kBlocksFolder} / std::string{name};
}

}  // namespace hefesto::digital
