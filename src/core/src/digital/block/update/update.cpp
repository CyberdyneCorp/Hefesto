// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Block update (block/update/update.hpp; Q-DIGITAL-15). The new views are
// planned from the recorded source with the import planner (a stopping
// check stops the update with DIGITAL-BLOCK-014, nothing changed), written
// to `blocks/.<name>.new/` and swapped in, keeping the old folder as
// `blocks/.<name>.undo/` until the next update (Q-DIGITAL-47). One undo
// event swaps the folders back, rebuilds the block and restores the
// parents' HEFESTO_BLOCK_STALE values, only when both folders hold the
// versions it expects; instance transforms and names are never touched (the
// cell is rebuilt in place). A rebuild that fails after the swap puts the
// old folder back.
//
// Owner: IMPORT.

#include "hefesto/digital/block/update/update.hpp"

#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>

#include "hefesto/db/cell.hpp"
#include "hefesto/digital/block/properties.hpp"
#include "hefesto/digital/block/rep/rep.hpp"
#include "hefesto/digital/block/store/store.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/undo/undo_log.hpp"

namespace hefesto::digital {

namespace {

diag::Diagnostic stopped(const std::string& block, const std::string& why) {
  return diag::make(codes::kUpdateStopped, "block " + block + " update stopped, the block is unchanged: " + why);
}

// The import source an update re-plans from: a run's final/ folder or a
// MACROS entry. A block imported from loose files records only its first
// file (`origin`), not where each file came from, so it cannot be updated
// (proposed Q-DIGITAL-55): it is imported again instead.
diag::Outcome<ImportSource> source_of(const BlockRecord& record) {
  const Manifest& m = *record.manifest;
  if (m.source.kind == SourceKind::files) {
    return stopped(record.name, "it was imported from loose files, whose source paths are not recorded; import "
                                "the new files again with block import after removing the block");
  }
  ImportSource source;
  source.name = record.name;
  source.replace = true;
  source.librelane_version = m.source.librelane_version;
  source.run_tag = m.source.run_tag;
  source.path = platform::Path{m.source.origin};
  source.kind = m.source.kind == SourceKind::run ? ImportKind::run_final : ImportKind::macro;
  if (source.kind == ImportKind::macro) {
    source.macro_key = record.name;
  }
  return source;
}

// The LEF macro `name` of a LEF view, read within the inflated-LEF limit.
std::optional<LefMacro> macro_of(platform::FileSystem& fs, const platform::Path& path, const std::string& name,
                                 const Limits& limits) {
  auto text = read_view_text(fs, path, limits.lef_text_bytes);
  auto summary = text ? scan_lef(text.value(), limits) : diag::Outcome<LefSummary>{text.error()};
  if (!summary) {
    return std::nullopt;
  }
  const LefMacro* macro = summary.value().macro(name);
  return macro != nullptr ? std::optional<LefMacro>{*macro} : std::nullopt;
}

bool same_files(const ViewEntry& a, const ViewEntry& b) {
  const auto hashes = [](const ViewEntry& e) {
    std::vector<std::pair<std::string, std::string>> out;
    for (const ViewFile& f : e.files) {
      out.emplace_back(f.path, f.sha256);
    }
    for (const auto& corner : e.corners) {
      for (const ViewFile& f : corner.second) {
        out.emplace_back(f.path, f.sha256);
      }
    }
    return out;
  };
  return hashes(a) == hashes(b);
}

void diff_views(const Manifest& before, const Manifest& after, UpdatePlan& plan) {
  for (const auto& [id, entry] : after.views) {
    const ViewEntry* old = before.view(id);
    if (old == nullptr) {
      plan.views_added.push_back(id);
    } else if (!same_files(*old, entry)) {
      plan.views_changed.push_back(id);
    }
  }
  for (const auto& entry : before.views) {
    if (after.view(entry.first) == nullptr) {
      plan.views_removed.push_back(entry.first);
    }
  }
}

platform::Path sibling(const BlockRecord& record, std::string_view suffix) {
  return record.dir.parent_path() / ("." + record.name + std::string{suffix});
}

void remove_tree(platform::FileSystem& fs, const platform::Path& path) {
  if (auto children = fs.list(path); children) {
    for (const platform::Path& child : children.value()) {
      remove_tree(fs, child);
    }
  }
  (void)fs.remove(path);
}

// The identity of a stored block version: every view file's path and
// SHA-256 (the representation and halo members may change in between).
std::string version_key(const Manifest& manifest) {
  std::string key;
  for (const ViewFile* f : manifest.all_files()) {
    key += f->path + " " + f->sha256 + "\n";
  }
  return key;
}

// The version key of the block stored in `dir`; empty when unreadable.
std::string stored_version(BlockStore& store, const platform::Path& dir) {
  auto text = store.files().read_at_most(dir / std::string{kManifestFile}, store.limits().manifest.manifest_bytes + 1);
  auto manifest = text ? parse_manifest(text.value(), store.limits().manifest) : diag::Outcome<Manifest>{text.error()};
  return manifest ? version_key(manifest.value()) : std::string{};
}

// Swaps the block folder with `blocks/.<name>.undo/` (both ways).
diag::Status swap_folders(platform::FileSystem& fs, const BlockRecord& record) {
  const platform::Path undo = sibling(record, ".undo");
  const platform::Path spare = sibling(record, ".swap");
  auto status = fs.rename(record.dir, spare);
  if (status) {
    status = fs.rename(undo, record.dir);
  }
  if (status) {
    status = fs.rename(spare, undo);
  }
  return status;
}

using StaleValues = std::map<db::CellDef*, std::optional<std::string>>;

// The instances already marked in `parent` (its value as stored, or as
// already updated in `after`); a malformed (DIGITAL-BLOCK-002) or oversized
// (DIGITAL-BLOCK-018) value is reported in `notes` and ignored (Q-DIGITAL-46).
StaleInstances current_stale(const db::CellDef& parent, const std::optional<std::string>& updated,
                             std::uint64_t max_bytes, std::vector<diag::Diagnostic>& notes) {
  if (updated) {
    auto names = decode_stale(*updated, max_bytes);
    return names ? names.value() : StaleInstances{};
  }
  const auto* value = parent.properties().find(kStaleProperty);
  const std::string* text = value != nullptr ? std::get_if<std::string>(value) : nullptr;
  auto names = decode_stale(text != nullptr ? *text : std::string{}, max_bytes);
  if (names) {
    return names.value();
  }
  diag::Diagnostic note = names.error();
  note.severity = diag::Severity::warning;
  note.text = "cell " + parent.name() + ": " + std::string{kStaleProperty} + " ignored: " + note.text;
  notes.push_back(std::move(note));
  return {};
}

// The parents' HEFESTO_BLOCK_STALE values, with every instance of `block`
// added; `before` receives the old values.
StaleValues marked_stale(editor::EditorState& editor, const std::string& block, StaleValues& before,
                         std::uint64_t max_bytes, std::vector<diag::Diagnostic>& notes) {
  StaleValues after;
  db::CellDef* def = editor.cells.find(block);
  if (def == nullptr) {
    return after;
  }
  for (const db::CellUse* use : def->instances()) {
    if (use->parent == nullptr) {
      continue;
    }
    db::CellDef* parent = use->parent;
    const auto* value = parent->properties().find(kStaleProperty);
    const std::string* text = value != nullptr ? std::get_if<std::string>(value) : nullptr;
    before.try_emplace(parent, text != nullptr ? std::optional<std::string>{*text} : std::nullopt);
    auto& slot = after[parent];
    StaleInstances names = current_stale(*parent, slot, max_bytes, notes);
    names.insert(use->id);
    slot = encode_stale(names);
  }
  return after;
}

void apply_stale(const StaleValues& values) {
  for (const auto& [parent, text] : values) {
    db::set_property(*parent, kStaleProperty,
                     text && !text->empty() ? std::optional<db::PropertyValue>{db::PropertyValue{*text}} : std::nullopt);
  }
}

void rebuild(editor::EditorState& editor, const std::string& block) {
  BlockStore& store = block_store(editor);
  BlockRecord* record = store.find(block);
  if (record == nullptr) {
    return;
  }
  auto text = store.files().read(record->dir / std::string{kManifestFile});
  auto manifest = text ? parse_manifest(text.value(), store.limits().manifest) : diag::Outcome<Manifest>{text.error()};
  if (manifest) {
    record->manifest = std::move(manifest).value();
    (void)build_representation(editor, *record, record->active);
  }
}

// The two block versions an update event swaps: the one it replaced and
// the one it wrote.
struct UpdateVersions {
  std::string replaced;
  std::string written;
};

// One update, undone and redone by swapping the block folder with
// `blocks/.<name>.undo/`. The folder is kept only until the next update of
// the block (Q-DIGITAL-47), so the swap is made only when both folders hold
// the versions this update expects; otherwise (an earlier update, whose
// kept version a later update replaced) nothing changes and the block's
// notes say why.
class UpdateEvent final : public undo::Event {
 public:
  UpdateEvent(std::string block, UpdateVersions versions, StaleValues before, StaleValues after)
      : block_(std::move(block)), versions_(std::move(versions)), before_(std::move(before)), after_(std::move(after)) {}

  void undo(editor::EditorState& editor) override { swap(editor, versions_.written, versions_.replaced, before_); }
  void redo(editor::EditorState& editor) override { swap(editor, versions_.replaced, versions_.written, after_); }
  [[nodiscard]] std::string describe() const override { return "block update " + block_; }

 private:
  void swap(editor::EditorState& editor, const std::string& current, const std::string& kept,
            const StaleValues& stale) const {
    BlockStore& store = block_store(editor);
    BlockRecord* record = store.find(block_);
    if (record == nullptr) {
      return;
    }
    if (stored_version(store, record->dir) != current || stored_version(store, sibling(*record, ".undo")) != kept) {
      record->notes.push_back(stopped(block_, "the version this undo step restores was replaced by a later "
                                              "update; the block keeps its current version"));
      return;
    }
    if (swap_folders(store.files(), *record)) {
      rebuild(editor, block_);
    }
    apply_stale(stale);
  }

  std::string block_;
  UpdateVersions versions_;
  StaleValues before_;
  StaleValues after_;
};

// Undoes a written update whose rebuild failed: the old folder and manifest
// come back and the old representation is rebuilt.
void roll_back(editor::EditorState& editor, BlockRecord& record, const Manifest& old, const platform::Path& staged) {
  platform::FileSystem& fs = block_store(editor).files();
  if (fs.rename(record.dir, staged)) {
    (void)fs.rename(sibling(record, ".undo"), record.dir);
  }
  remove_tree(fs, staged);
  record.manifest = old;
  (void)build_representation(editor, record, record.active);
}

}  // namespace

PinDiff diff_pins(const LefMacro& before, const LefMacro& after) {
  PinDiff diff;
  std::set<std::string> renamed_old;
  std::set<std::string> renamed_new;
  for (std::size_t i = 0; i < std::min(before.pins.size(), after.pins.size()); ++i) {
    const std::string& old_name = before.pins[i].name;
    const std::string& new_name = after.pins[i].name;
    if (old_name != new_name && after.pin(old_name) == nullptr && before.pin(new_name) == nullptr) {
      diff.renamed.emplace_back(old_name, new_name);
      renamed_old.insert(old_name);
      renamed_new.insert(new_name);
    }
  }
  for (const LefPin& pin : after.pins) {
    const LefPin* old = before.pin(pin.name);
    if (old == nullptr && renamed_new.count(pin.name) == 0) {
      diff.added.push_back(pin.name);
    } else if (old != nullptr && old->ports != pin.ports) {
      diff.moved.push_back(pin.name);
    }
  }
  for (const LefPin& pin : before.pins) {
    if (after.pin(pin.name) == nullptr && renamed_old.count(pin.name) == 0) {
      diff.removed.push_back(pin.name);
    }
  }
  return diff;
}

diag::Outcome<UpdatePlan> plan_update(editor::EditorState& editor, std::string_view block) {
  BlockStore& store = block_store(editor);
  if (store.platform() != HostPlatform::desktop) {
    return diag::make(codes::kDesktopOnly, "block update is available only in the desktop app");
  }
  BlockRecord* record = store.find(block);
  if (record == nullptr || !record->manifest) {
    return record != nullptr && record->error ? *record->error
                                              : diag::make(codes::kBadName, "no block named " + std::string{block});
  }
  auto found = source_of(*record);
  if (!found) {
    return found.error();
  }
  const ImportSource& source = found.value();
  if (!source.path.empty() && !store.files().exists(source.path)) {
    return stopped(record->name, "its source " + source.path.generic_string() + " is not reachable");
  }
  auto planned = plan_import(source, project_view(editor, store.files()), store.limits());
  if (!planned) {
    return stopped(record->name, planned.error().code + ": " + planned.error().text);
  }
  UpdatePlan plan;
  plan.name = record->name;
  plan.import = std::move(planned).value();
  plan.import.manifest.representation = record->manifest->representation;
  plan.import.manifest.halo = record->manifest->halo;
  plan.import.manifest.extraction = record->manifest->extraction;
  diff_views(*record->manifest, plan.import.manifest, plan);
  const ViewFile* old_lef = record->manifest->view("lef") ? &record->manifest->view("lef")->files.front() : nullptr;
  const auto before = old_lef ? macro_of(store.files(), record->dir / old_lef->path, plan.name, store.limits())
                              : std::nullopt;
  const auto after = macro_of(store.files(), plan.import.views.at("lef").files.front().source, plan.name,
                              store.limits());
  if (before && after) {
    plan.pins = diff_pins(*before, *after);
  }
  return plan;
}

diag::Outcome<std::vector<diag::Diagnostic>> commit_update(editor::EditorState& editor, const UpdatePlan& plan) {
  BlockStore& store = block_store(editor);
  BlockRecord* record = store.find(plan.name);
  if (record == nullptr || !record->manifest) {
    return diag::make(codes::kBadName, "no block named " + plan.name);
  }
  platform::FileSystem& fs = store.files();
  ImportPlan staged = plan.import;
  staged.block_dir = sibling(*record, ".new");
  remove_tree(fs, staged.block_dir);
  remove_tree(fs, sibling(*record, ".undo"));
  if (auto written = write_block(fs, staged); !written) {
    return written.error();
  }
  // The new folder becomes the block; the old one is kept for undo.
  auto moved = fs.rename(record->dir, sibling(*record, ".undo"));
  if (moved) {
    moved = fs.rename(staged.block_dir, record->dir);
  }
  if (!moved) {
    (void)fs.rename(sibling(*record, ".undo"), record->dir);
    remove_tree(fs, staged.block_dir);
    return moved.error();
  }
  const Manifest old = *record->manifest;
  StaleValues before;
  StaleValues after;
  std::vector<diag::Diagnostic> notes;
  {
    const undo::ScopedSuspend unrecorded(&editor.undo);
    record->manifest = plan.import.manifest;
    if (auto built = record->loaded ? build_representation(editor, *record, record->active) : diag::Status{diag::Done{}};
        !built) {
      roll_back(editor, *record, old, staged.block_dir);
      return stopped(plan.name, built.error().code + ": " + built.error().text);
    }
    notes = record->notes;
    if (plan.pins.changes_connections()) {
      after = marked_stale(editor, plan.name, before, store.limits().stale_property_bytes, notes);
      apply_stale(after);
    }
  }
  UpdateVersions versions{version_key(old), version_key(plan.import.manifest)};
  editor.undo.record(std::make_unique<UpdateEvent>(plan.name, std::move(versions), std::move(before), std::move(after)));
  return notes;
}

}  // namespace hefesto::digital
