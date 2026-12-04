// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The project's block store (block/store/store.hpp; Q-DIGITAL-12). The
// session keeps one store inside a cell resolver registered in the cell
// session (hook H1, cell/resolver.hpp), so the store lives exactly as long
// as the session and no EditorState member is needed. index() reads only
// the manifests; the resolver loads a block the first time read_cell asks
// for its name, after warning when a project cell file of that name exists
// on the search path (DIGITAL-BLOCK-012).
//
// Owner: BLOCK.

#include "hefesto/digital/block/store/store.hpp"

#include <map>
#include <optional>
#include <string>
#include <variant>
#include <set>
#include <utility>
#include <vector>

#include "hefesto/app/project_file.hpp"
#include "hefesto/cell/mag_io.hpp"
#include "hefesto/cell/resolver.hpp"
#include "hefesto/cell/search_path.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/digital/block/rep/rep.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/block/properties.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/gds/write/validators.hpp"

namespace hefesto::digital {

namespace {

constexpr std::string_view kResolverId = "digital.blocks";
constexpr std::string_view kWriteValidatorId = "digital.abstract-only-blocks";

platform::Path manifest_path(const platform::Path& dir) {
  return dir / std::string{kManifestFile};
}

std::string relative_manifest(std::string_view name) {
  return std::string{kBlocksFolder} + "/" + std::string{name} + "/" + std::string{kManifestFile};
}

}  // namespace

struct BlockStore::Impl {
  platform::LocalFileSystem local;
  platform::FileSystem* fs = nullptr;
  Limits limits;
  platform::Path project;
  bool indexed = false;
  HostPlatform platform = build_platform();
  std::map<std::string, BlockRecord, std::less<>> blocks;
  std::map<std::string, SubcellOrigin, std::less<>> subcells;
  std::vector<platform::Path> read;

  // Reads and checks one block folder's manifest into `record`.
  void read_manifest(BlockRecord& record) const {
    const platform::Path path = manifest_path(record.dir);
    auto size = fs->size(path);
    if (size.ok() && size.value() > limits.manifest.manifest_bytes) {
      record.error = diag::make(codes::kBlockLimit, "block " + record.name + ": " + relative_manifest(record.name) +
                                                        " of " + std::to_string(size.value()) +
                                                        " bytes exceeds the limit of " +
                                                        std::to_string(limits.manifest.manifest_bytes / kMiB) + " MiB");
      return;
    }
    auto text = fs->read_at_most(path, limits.manifest.manifest_bytes + 1);
    if (!text) {
      record.error = text.error();
      return;
    }
    auto manifest = parse_manifest(text.value(), limits.manifest);
    if (!manifest) {
      record.error = manifest.error();
      record.error->text = "block " + record.name + ": " + record.error->text;
      return;
    }
    if (manifest.value().name != record.name) {
      record.error = diag::make(codes::kBadManifest, "block folder " + record.name + " holds a manifest named \"" +
                                                         manifest.value().name + "\"");
      return;
    }
    if (auto paths = check_manifest_paths(manifest.value(), record.dir); !paths) {
      record.error = paths.error();
      return;
    }
    record.active = manifest.value().representation;
    record.manifest = std::move(manifest).value();
  }
};

BlockStore::BlockStore(platform::FileSystem* fs, Limits limits) : impl_(std::make_unique<Impl>()) {
  impl_->fs = fs != nullptr ? fs : &impl_->local;
  impl_->limits = limits;
}

BlockStore::~BlockStore() = default;

std::vector<diag::Diagnostic> BlockStore::index(const platform::Path& project) {
  impl_->project = project;
  impl_->indexed = true;
  impl_->blocks.clear();
  std::vector<diag::Diagnostic> problems;
  const platform::Path root = project / std::string{kBlocksFolder};
  if (!impl_->fs->exists(root)) {
    return problems;
  }
  auto children = impl_->fs->list(root);
  if (!children) {
    problems.push_back(children.error());
    return problems;
  }
  for (const platform::Path& child : children.value()) {
    const std::string name = child.filename().string();
    if (name.empty() || name.front() == '.' || !impl_->fs->exists(manifest_path(child))) {
      continue;  // temporary and undo folders (`.<name>.tmp`, `.<name>.undo`), stray files
    }
    BlockRecord record;
    record.name = name;
    record.dir = child;
    impl_->read_manifest(record);
    if (record.error) {
      problems.push_back(*record.error);
    }
    impl_->blocks.insert_or_assign(name, std::move(record));
  }
  return problems;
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
  out.reserve(impl_->blocks.size());
  for (const auto& entry : impl_->blocks) {
    out.push_back(entry.first);
  }
  return out;
}

diag::Status BlockStore::load(editor::EditorState& editor, std::string_view name) {
  BlockRecord* record = find(name);
  if (record == nullptr) {
    return diag::make(codes::kBadName, "no block named " + std::string{name} + " in the project");
  }
  if (record->error) {
    return *record->error;
  }
  if (record->loaded) {
    return diag::Done{};
  }
  auto built = build_representation(editor, *record, record->active);
  if (built) {
    record->loaded = true;
  }
  return built;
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

const BlockStore::SubcellOrigin* BlockStore::subcell(std::string_view name) const {
  const auto it = impl_->subcells.find(name);
  return it == impl_->subcells.end() ? nullptr : &it->second;
}

void BlockStore::note_subcell(const std::string& name, SubcellOrigin origin) {
  impl_->subcells.insert_or_assign(name, std::move(origin));
}

namespace {

// The H1 resolver: owns the session's store.
class BlockResolver final : public cell::CellResolver {
 public:
  BlockResolver(editor::EditorState& editor, platform::FileSystem* fs) : editor_(editor), store_(fs) {}

  [[nodiscard]] std::string_view id() const noexcept override { return kResolverId; }

  std::optional<diag::Status> resolve(cell::CellIoContext& ctx, db::CellDef& def,
                                      const cell::ReadOptions& /*options*/) override {
    if (store_.find(def.name()) == nullptr) {
      return std::nullopt;
    }
    warn_shadowed(ctx, def.name());
    diag::Status loaded = store_.load(editor_, def.name());
    if (const BlockRecord* record = store_.find(def.name()); loaded && record != nullptr) {
      for (const diag::Diagnostic& note : record->notes) {
        ctx.sink.emit(note);  // Q-DIGITAL-17 version warning, DIGITAL-BLOCK-004, -016
      }
    }
    return loaded;
  }

  BlockStore& store() noexcept { return store_; }

 private:
  // "Cell file shadowed by a block": a cell file of the block's name on the
  // cell search path or in the project folder.
  void warn_shadowed(cell::CellIoContext& ctx, const std::string& name) const {
    diag::CollectingSink quiet;
    cell::LookupContext lookup{ctx.fs, ctx.paths, ctx.vars, quiet};
    std::optional<platform::Path> path;
    if (const auto found = cell::find_cell_file(lookup, name, "", false)) {
      path = found->path;
    } else if (const platform::Path in_project = store_.project() / (name + ".mag");
               !store_.project().empty() && ctx.fs.exists(in_project)) {
      path = in_project;
    }
    if (path) {
      ctx.sink.emit(diag::make(codes::kShadowed, "cell file " + path->filename().generic_string() +
                                                     " is ignored: " + name + " is the block " +
                                                     relative_manifest(name)));
    }
  }

  editor::EditorState& editor_;
  BlockStore store_;
};

BlockResolver* find_resolver(editor::EditorState& editor) {
  return dynamic_cast<BlockResolver*>(cell::find_resolver(editor.cell_session.resolvers, kResolverId));
}

BlockResolver& install_resolver(editor::EditorState& editor, platform::FileSystem* fs) {
  gds::register_pre_write_validator(std::string{kWriteValidatorId}, check_gds_write);  // hook H4
  auto& resolvers = editor.cell_session.resolvers;
  std::erase_if(resolvers, [](const auto& r) { return r && r->id() == kResolverId; });
  auto made = std::make_shared<BlockResolver>(editor, fs);
  BlockResolver& out = *made;
  resolvers.insert(resolvers.begin(), std::move(made));  // blocks come before any other resolver
  return out;
}

}  // namespace

BlockStore& block_store(editor::EditorState& editor) {
  if (BlockResolver* existing = find_resolver(editor)) {
    return existing->store();
  }
  return install_resolver(editor, nullptr).store();
}

BlockStore* find_block_store(editor::EditorState& editor) {
  BlockResolver* existing = find_resolver(editor);
  return existing != nullptr ? &existing->store() : nullptr;
}

diag::Outcome<db::CellDef*> loaded_block_cell(editor::EditorState& editor, std::string_view name,
                                              std::vector<diag::Diagnostic>* notes) {
  BlockStore& store = block_store(editor);
  if (const BlockRecord* record = store.find(name)) {
    if (auto loaded = store.load(editor, name); !loaded) {
      return loaded.error();
    }
    if (notes != nullptr) {
      notes->insert(notes->end(), record->notes.begin(), record->notes.end());
    }
  }
  db::CellDef* def = editor.cells.find(name);
  if (def == nullptr || def->properties().find(kBlockProperty) == nullptr) {
    return diag::make(codes::kBadName, "No block named \"" + std::string{name} + "\" is loaded.");
  }
  return def;
}

std::vector<diag::Diagnostic> open_project_blocks(editor::EditorState& editor, const platform::Path& project,
                                                  platform::FileSystem* fs) {
  BlockResolver* existing = find_resolver(editor);
  const bool same_files = existing != nullptr && (fs == nullptr || &existing->store().files() == fs);
  BlockStore& store = same_files ? existing->store() : install_resolver(editor, fs).store();
  return store.index(project);
}

namespace {

diag::Diagnostic write_refusal(std::string_view code, const std::string& text) {
  diag::Diagnostic refusal = diag::make(code, "GDS output refused: " + text);
  refusal.severity = diag::Severity::error;
  return refusal;
}

// Why `def` may not be written: an abstract-only block (Q-DIGITAL-5), a block
// with a GDS view shown abstract, whose cell holds only LEF geometry
// (Q-DIGITAL-45), or a DEF inspection cell (DEF view inspection).
std::optional<diag::Diagnostic> write_refusal_for(const BlockStore& store, const db::CellDef& def) {
  if (const db::PropertyValue* of = def.properties().find(cell::kBlockDefCellProperty)) {
    const std::string* block = std::get_if<std::string>(of);
    return write_refusal(codes::kBlockEdit, def.name() + " is the DEF inspection cell of block " +
                                                (block != nullptr ? *block : std::string{"?"}) +
                                                " and is never written to GDS");
  }
  const BlockRecord* record = def.properties().find(kBlockProperty) != nullptr ? store.find(def.name()) : nullptr;
  if (record == nullptr || !record->manifest) {
    return std::nullopt;
  }
  if (record->manifest->view("gds") == nullptr) {
    return write_refusal(codes::kAbstractOnly,
                         "block " + record->name + " in the written hierarchy has no GDS view (abstract-only)");
  }
  if (record->active == Representation::abstract) {
    return write_refusal(codes::kAbstractOnly, "block " + record->name +
                                                   " in the written hierarchy is shown abstract; use \"block "
                                                   "representation " +
                                                   record->name + " full\" first");
  }
  return std::nullopt;
}

}  // namespace

diag::Status check_gds_write(editor::EditorState& editor, const db::CellDef& root) {
  BlockStore* store = find_block_store(editor);
  if (store == nullptr) {
    return diag::Done{};
  }
  std::set<const db::CellDef*> seen;
  std::vector<const db::CellDef*> stack{&root};
  while (!stack.empty()) {
    const db::CellDef* def = stack.back();
    stack.pop_back();
    if (!seen.insert(def).second) {
      continue;
    }
    if (auto refusal = write_refusal_for(*store, *def)) {
      return *std::move(refusal);
    }
    for (const auto& use : def->uses()) {
      stack.push_back(use->def);
    }
  }
  return diag::Done{};
}

std::string project_pdk_version(editor::EditorState& editor) {
  if (!editor.technology) {
    return {};
  }
  if (BlockStore* store = find_block_store(editor); store != nullptr && !store->project().empty()) {
    auto file = app::load_project(store->files(), store->project());
    if (file.ok() && file.value().pdk && file.value().pdk->variant == editor.technology->name()) {
      return file.value().pdk->version;
    }
  }
  const auto& lines = editor.technology->version().version_lines;
  return lines.empty() ? std::string{} : lines.front();
}

platform::Path block_dir(const platform::Path& project, std::string_view name) {
  return project / std::string{kBlocksFolder} / std::string{name};
}

}  // namespace hefesto::digital
