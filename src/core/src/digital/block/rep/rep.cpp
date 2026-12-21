// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The abstract and full representations of a block (block/rep/rep.hpp;
// Q-DIGITAL-5, -16, -17). Both are built into the one cell named after the
// block, in place, with undo recording suspended; set_representation records
// one undo event that rebuilds the other representation from the stored
// views (block views never change, so a rebuild is exact).
//
// The LEF view is read through the lef-read stream engine with a macro host
// that knows only the block cell: creation mode for the abstract (the
// placeholder cell is cleared and filled, never renamed), annotation mode
// after the GDS read of the full representation. Both readers run with
// magic-compat ON, Magic's frame, whatever the session setting, so the
// representations are the same in both modes (design D5, Q-DIGITAL-43):
// the LEF reader is given the default settings, the GDS read runs inside a
// MagicCompatScope. The readers' console messages are not forwarded (the
// block load reports its own). The view files are checked before the cell
// is cleared; a rebuild that fails after it leaves the cell read-only and
// marked as the block (protect_top), so it is never saved as a .mag file.
//
// Owner: IMPORT.

#include "hefesto/digital/block/rep/rep.hpp"

#include <memory>
#include <string>
#include <utility>

#include "digital/block/rep/held.hpp"
#include "hefesto/compat/compat_settings.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/digital/block/attach/attach.hpp"
#include "hefesto/digital/block/check/check.hpp"
#include "hefesto/digital/block/properties.hpp"
#include "hefesto/digital/block/store/store.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/gds/read/read.hpp"
#include "hefesto/gds/stream/io.hpp"
#include "hefesto/lef/lex/lexer.hpp"
#include "hefesto/lef/lex/statements.hpp"
#include "hefesto/lef/read/macro.hpp"
#include "hefesto/lef/read/session_layers.hpp"
#include "hefesto/lef/read/stream.hpp"
#include "hefesto/lef/read/units.hpp"
#include "hefesto/undo/undo_log.hpp"

namespace hefesto::digital {

namespace {

std::string project_pdk(const editor::EditorState& editor) {
  return editor.technology ? editor.technology->name() : std::string{};
}

const ViewFile* first_file(const Manifest& manifest, std::string_view view) {
  const ViewEntry* entry = manifest.view(view);
  if (entry == nullptr || entry->cornered || entry->files.empty()) {
    return nullptr;
  }
  return &entry->files.front();
}

// DBCellClearDef: paint, labels, instances, properties and elements go.
void clear_cell(db::CellDef& def) {
  const std::size_t planes = def.plane_count();
  def.set_plane_count(0);
  def.set_plane_count(planes);
  def.labels().clear();
  def.elements().clear();
  db::clear_properties(def);
  db::remove_all_uses(def);
  def.clear_use_ids();
}

// The lef-read macro host of one block read: only the block's MACRO is read
// (into the existing cell), every other macro of the file is skipped.
class BlockMacroHost final : public lef::MacroHost {
 public:
  BlockMacroHost(db::CellDef& top, bool annotate) : top_(top), annotate_(annotate) {}

  db::CellDef* find(std::string_view name) override {
    return annotate_ && name == top_.name() ? &top_ : nullptr;
  }
  db::CellDef* create(std::string_view name) override {
    if (annotate_ || name != top_.name() || read_) {
      return nullptr;
    }
    read_ = true;
    top_.flags().available = true;
    return &top_;
  }
  void annotating(db::CellDef& /*cell*/) override { read_ = true; }
  void finished(db::CellDef& /*cell*/, std::optional<db::Rect> /*drc_area*/) override {}

  [[nodiscard]] bool read() const noexcept { return read_; }

 private:
  db::CellDef& top_;
  bool annotate_;
  bool read_ = false;
};

diag::Status read_lef_view(editor::EditorState& editor, BlockStore& store, const BlockRecord& record, db::CellDef& top,
                           bool annotate) {
  const ViewFile* lef = first_file(*record.manifest, "lef");
  if (lef == nullptr) {
    return diag::make(codes::kNoLef, "block " + record.name + " has no LEF view");
  }
  const platform::Path path = record.dir / lef->path;
  store.note_read(path);
  auto source = gds::open_source(store.files(), path);
  if (!source) {
    return source.error();
  }
  const auto size = store.files().size(path);
  lef::Lexer lexer{*source.value(), size.ok() ? size.value() : 0};
  lef::MessageCounter counter;
  diag::CollectingSink console;
  const lef::MessageTarget messages{counter, console, lexer};
  lef::LefSession& lefdef = editor.lefdef;
  lef::SessionLayers layers{lefdef.layers, lefdef.vias, *editor.technology, editor.drc.rules.get()};
  BlockMacroHost host{top, annotate};
  lef::StreamTarget target{layers, lefdef.vias, lefdef.rules, &lefdef.layers, &host};
  const mask::OutputStyle* style = editor.mask.output_styles.current_style();
  const lef::StreamOptions options{*editor.technology, lef::lef_scale(style), compat::CompatSettings{}, style,
                                   lef::MacroReadOptions{annotate, lefdef.datestamp}};
  (void)lef::read_stream(lexer, messages, options, target);
  if (!host.read()) {
    return diag::make(codes::kNoLefMacro, "block " + record.name + ": the LEF view has no MACRO " + record.name);
  }
  return diag::Done{};
}

// True when subcell `name` of `gds` clashes with a loaded cell of other
// content; a cell loaded by a block from identical bytes is shared.
bool clashes(editor::EditorState& editor, const BlockStore& store, const GdsSummary& gds, const std::string& name) {
  const db::CellDef* existing = editor.cells.find(name);
  if (existing == nullptr || !existing->flags().available) {
    return false;
  }
  const BlockStore::SubcellOrigin* origin = store.subcell(name);
  return origin == nullptr || origin->sha256 != gds.find(name)->sha256;
}

// Where the loaded cell `name` came from: a block GDS, its file, or the project.
std::string clash_source(editor::EditorState& editor, const BlockStore& store, const std::string& name) {
  if (const BlockStore::SubcellOrigin* origin = store.subcell(name)) {
    return origin->gds_file;
  }
  const std::string file = editor.cells.find(name)->file_path().generic_string();
  return file.empty() ? std::string{"a project cell"} : file;
}

void append_once(std::string& list, const std::string& item) {
  if (list.find(item) == std::string::npos) {
    list += (list.empty() ? "" : ", ") + item;
  }
}

// The DIGITAL-BLOCK-016 note when a subcell of `gds` clashes with a cell
// already in the session (Q-DIGITAL-16); nullopt when every one is shared.
std::optional<diag::Diagnostic> subcell_clash(editor::EditorState& editor, const BlockStore& store,
                                              const BlockRecord& record, const GdsSummary& gds,
                                              const std::string& gds_file) {
  std::string cells;
  std::string others;
  for (const std::string& name : gds.hierarchy(record.name)) {
    if (name != record.name && clashes(editor, store, gds, name)) {
      cells += (cells.empty() ? "" : ", ") + name;
      append_once(others, clash_source(editor, store, name));
    }
  }
  if (cells.empty()) {
    return std::nullopt;
  }
  return diag::make(codes::kSubcellClash, "block " + record.name + " stays abstract: subcells " + cells + " of " +
                                              gds_file + " differ from the cells already loaded from " + others);
}

gds::GdsReadOptions block_gds_options(const editor::EditorState& editor, BlockStore& store,
                                      const platform::Path& path) {
  gds::GdsReadOptions options;
  options.stream_read = editor.mask.stream_read;
  options.stream_read.readonly = true;  // vendor views: GDS_FILE / GDS_START, copied on write
  options.settings = editor.mask.gds;
  options.rescale_allowed = editor.mask.rescale_allowed;
  options.warnings = editor.mask.warnings;
  options.typed_name = path.generic_string();
  options.files = &store.files();
  options.time_zone = editor.mask.time_zone;
  options.gds_file = path.generic_string();
  return options;
}

// Magic's frame for the GDS read of a block (Q-DIGITAL-43, design D5): the
// GDS reader takes magic-compat from the session's DRC settings, so they are
// replaced by the defaults (magic-compat ON) for the read and restored after.
class MagicCompatScope {
 public:
  explicit MagicCompatScope(editor::EditorState& editor) : editor_(editor), saved_(editor.drc.compat) {
    editor_.drc.compat = &magic_;
  }
  ~MagicCompatScope() { editor_.drc.compat = saved_; }
  MagicCompatScope(const MagicCompatScope&) = delete;
  MagicCompatScope& operator=(const MagicCompatScope&) = delete;

 private:
  editor::EditorState& editor_;
  const compat::CompatSettings* saved_;
  const compat::CompatSettings magic_{};
};

// The structure scan of the block's GDS view, which must define the block.
diag::Outcome<GdsSummary> scan_block_gds(BlockStore& store, const BlockRecord& record, const platform::Path& path) {
  store.note_read(path);
  auto source = gds::open_source(store.files(), path);
  if (!source) {
    return source.error();
  }
  auto summary = scan_gds(*source.value(), store.limits().gds_references);
  if (summary && summary.value().find(record.name) == nullptr) {
    return diag::make(codes::kNoGdsTop, "block " + record.name + ": the GDS view has no structure " + record.name);
  }
  return summary;
}

// Read-only cells ignore property writes (db::set_property): the block's
// cells are writable while they are rebuilt, and read-only again after
// (the top is finished by finish_top, or by protect_top after a failure).
void set_no_edit(editor::EditorState& editor, const std::vector<std::string>& cells, const std::string& top,
                 bool no_edit) {
  for (const std::string& name : cells) {
    db::CellDef* cell = editor.cells.find(name);
    if (cell != nullptr && (!no_edit || name != top)) {
      cell->flags().no_edit = no_edit;
    }
  }
}

// HEFESTO_BLOCK_OF on the subcells of `top`'s full representation (hook
// H3 names the block when one is edited); a subcell shared with an earlier
// block keeps that block's name.
void tag_subcells(editor::EditorState& editor, const std::vector<std::string>& cells, const std::string& top) {
  for (const std::string& name : cells) {
    db::CellDef* cell = editor.cells.find(name);
    if (cell != nullptr && name != top && cell->properties().find(kBlockOfProperty) == nullptr) {
      db::set_property(*cell, kBlockOfProperty, db::PropertyValue{top});
    }
  }
}

// The GDS read (in Magic's frame) and the LEF annotation of the full representation.
diag::Status read_full(editor::EditorState& editor, BlockStore& store, const BlockRecord& record, db::CellDef& top,
                       const platform::Path& path) {
  clear_cell(top);
  const cmd::CommandResult read = [&] {
    const MagicCompatScope magic{editor};
    return gds::read(editor, path, block_gds_options(editor, store, path));
  }();
  if (!read.ok() || !top.flags().available) {
    std::string why;
    for (const diag::Diagnostic& d : read.diagnostics) {
      if (d.severity == diag::Severity::error) {
        why += "; " + d.code + ": " + d.text;
      }
    }
    return diag::make(codes::kNoGdsTop, "block " + record.name + ": the GDS read of " + path.generic_string() +
                                            " did not define " + record.name + why);
  }
  return read_lef_view(editor, store, record, top, /*annotate=*/true);
}

// The full representation; false when a subcell clash keeps it abstract.
// The contents held since the last switch to abstract come back when they
// were built from the same views (rep_detail::restore_full).
diag::Outcome<bool> build_full(editor::EditorState& editor, BlockStore& store, BlockRecord& record, db::CellDef& top) {
  if (rep_detail::restore_full(editor, store, record, top, rep_detail::held_key(record))) {
    return true;
  }
  const platform::Path path = record.dir / first_file(*record.manifest, "gds")->path;
  auto summary = scan_block_gds(store, record, path);
  if (!summary) {
    return summary.error();
  }
  if (auto clash = subcell_clash(editor, store, record, summary.value(), path.generic_string())) {
    record.notes.push_back(*clash);
    return false;
  }
  const std::vector<std::string> cells = summary.value().hierarchy(record.name);
  set_no_edit(editor, cells, record.name, false);
  const diag::Status read = read_full(editor, store, record, top, path);
  if (read) {
    tag_subcells(editor, cells, record.name);
  }
  set_no_edit(editor, cells, record.name, true);
  if (!read) {
    return read.error();
  }
  for (const std::string& name : cells) {
    if (name != record.name && editor.cells.find(name) != nullptr) {
      store.note_subcell(name, {summary.value().find(name)->sha256, path.generic_string(), record.name});
    }
  }
  return true;
}

// LEFview on the top cell unless it is extracted at transistor level.
void put_lef_view(const BlockRecord& record, db::CellDef& top, Representation active) {
  const bool transistor = active == Representation::full && record.manifest->extraction == Extraction::transistor;
  db::set_property(top, kLefViewProperty,
                   transistor ? std::nullopt : std::optional<db::PropertyValue>{db::PropertyValue{std::string{"TRUE"}}});
}

void finish_top(editor::EditorState& editor, const BlockRecord& record, db::CellDef& top, Representation active) {
  db::set_property(top, kBlockProperty, db::PropertyValue{record.name});
  put_lef_view(record, top, active);
  top.flags().available = true;
  top.flags().no_edit = true;
  db::recompute_bbox(top, true);
  unqueue_block_cells(editor, top);  // block cells are never checked (task 4.6)
  editor.windows.area_changed(top, top.bbox(), std::nullopt);
}

// The block's cell: the placeholder of the lookup, or a new cell.
diag::Outcome<db::CellDef*> top_cell(editor::EditorState& editor, const std::string& name) {
  if (db::CellDef* existing = editor.cells.find(name)) {
    return existing;
  }
  return editor.cells.create(name, editor.technology->plane_count());
}

// `want`, or abstract (with the DIGITAL-BLOCK-004 note) without a GDS view.
Representation available_representation(BlockRecord& record, Representation want) {
  if (want == Representation::full && first_file(*record.manifest, "gds") == nullptr) {
    record.notes.push_back(diag::make(codes::kAbstractOnly, "block " + record.name +
                                                                " has no GDS view: abstract only; GDS and macro "
                                                                "export are refused while it is present"));
    return Representation::abstract;
  }
  return want;
}

// Records the active representation as the manifest's (the block folder's
// block.json is rewritten atomically; other members keep their text).
diag::Status persist_representation(BlockStore& store, BlockRecord& record) {
  if (record.manifest->representation == record.active) {
    return diag::Done{};
  }
  Manifest updated = *record.manifest;
  updated.representation = record.active;
  auto written = store.files().write_atomic(record.dir / std::string{kManifestFile}, write_manifest(updated));
  if (written) {
    record.manifest = std::move(updated);
  }
  return written;
}

// Rebuilds a block in the other representation (undo and redo).
class RepresentationEvent final : public undo::Event {
 public:
  RepresentationEvent(std::string block, Representation before, Representation after)
      : block_(std::move(block)), before_(before), after_(after) {}

  void undo(editor::EditorState& editor) override { apply(editor, before_); }
  void redo(editor::EditorState& editor) override { apply(editor, after_); }
  [[nodiscard]] std::string describe() const override {
    return "block representation " + block_ + " " + std::string{representation_name(after_)};
  }

 private:
  void apply(editor::EditorState& editor, Representation want) const {
    BlockStore& store = block_store(editor);
    if (BlockRecord* record = store.find(block_); record != nullptr && record->manifest) {
      if (build_representation(editor, *record, want)) {
        (void)persist_representation(store, *record);
      }
    }
  }

  std::string block_;
  Representation before_;
  Representation after_;
};

}  // namespace

diag::Outcome<std::vector<diag::Diagnostic>> check_pdk(const PdkInfo& block, std::string_view project_pdk_name,
                                                       std::string_view project_version) {
  if (project_pdk_name.empty() || project_pdk_name == "minimum") {
    return diag::make(codes::kOtherPdk, "block hardened for " + block.name +
                                            " cannot be used in a project without a PDK");
  }
  if (block.name != project_pdk_name) {
    return diag::make(codes::kOtherPdk, "block hardened for " + block.name + " cannot be used in a " +
                                            std::string{project_pdk_name} + " project");
  }
  std::vector<diag::Diagnostic> warnings;
  if (!project_version.empty() && !block.version.empty() && block.version != project_version) {
    diag::Diagnostic warning = diag::make(codes::kOtherPdk, "block hardened for " + block.name + " version " +
                                                                block.version + "; the project uses version " +
                                                                std::string{project_version});
    warning.severity = diag::Severity::warning;
    warnings.push_back(std::move(warning));
  }
  return warnings;
}

namespace {

// A failed rebuild leaves the block's cell read-only and marked as the
// block, whatever it holds, so hook H2 never saves it.
void protect_top(const BlockRecord& record, db::CellDef& top) {
  top.flags().no_edit = false;
  db::set_property(top, kBlockProperty, db::PropertyValue{record.name});
  top.flags().available = true;
  top.flags().no_edit = true;
}

// The view files `active` reads exist; checked before the cell is cleared,
// so a missing file leaves the current representation in place.
diag::Status check_view_files(BlockStore& store, const BlockRecord& record, Representation active) {
  const ViewFile* lef = first_file(*record.manifest, "lef");
  if (lef == nullptr) {
    return diag::make(codes::kNoLef, "block " + record.name + " has no LEF view");
  }
  const ViewFile* gds = active == Representation::full ? first_file(*record.manifest, "gds") : nullptr;
  for (const ViewFile* file : {lef, gds}) {
    if (file != nullptr && !store.files().exists(record.dir / file->path)) {
      return diag::make(codes::kUpdateStopped, "block " + record.name + " is unchanged: its stored view " +
                                                   (record.dir / file->path).generic_string() + " is missing");
    }
  }
  return diag::Done{};
}

// Builds the cells of `want` (abstract after a subcell clash or without a
// GDS view); the representation built.
diag::Outcome<Representation> build_cells(editor::EditorState& editor, BlockStore& store, BlockRecord& record,
                                          db::CellDef& top, Representation want) {
  Representation active = available_representation(record, want);
  if (auto files = check_view_files(store, record, active); !files) {
    return files.error();
  }
  if (active == Representation::full) {
    auto full = build_full(editor, store, record, top);
    if (!full) {
      return full.error();
    }
    active = full.value() ? Representation::full : Representation::abstract;
  }
  if (active == Representation::abstract) {
    if (record.loaded && record.active == Representation::full) {
      rep_detail::hold_full(record, top, rep_detail::held_key(record));  // for the switch back (design D18)
    }
    clear_cell(top);
    if (auto lef = read_lef_view(editor, store, record, top, /*annotate=*/false); !lef) {
      return lef.error();
    }
  }
  return active;
}

}  // namespace

diag::Status build_representation(editor::EditorState& editor, BlockRecord& record, Representation want) {
  if (!record.manifest) {
    return record.error ? *record.error : diag::make(codes::kBadManifest, "block " + record.name + " is unavailable");
  }
  auto pdk = check_pdk(record.manifest->pdk, project_pdk(editor), project_pdk_version(editor));
  if (!pdk) {
    return pdk.error();
  }
  record.notes = std::move(pdk).value();
  BlockStore& store = block_store(editor);
  auto made = top_cell(editor, record.name);
  if (!made) {
    return made.error();
  }
  db::CellDef* top = made.value();
  top->flags().no_edit = false;  // set again by finish_top or protect_top
  const undo::ScopedSuspend unrecorded(&editor.undo);
  auto active = build_cells(editor, store, record, *top, want);
  if (!active) {
    protect_top(record, *top);
    return active.error();
  }
  finish_top(editor, record, *top, active.value());
  record.active = active.value();
  return diag::Done{};
}

namespace {

// The manifest of `record` with `extraction`, written before the record changes.
diag::Status persist_extraction(BlockStore& store, BlockRecord& record, Extraction extraction) {
  if (record.manifest->extraction == extraction) {
    return diag::Done{};
  }
  Manifest updated = *record.manifest;
  updated.extraction = extraction;
  if (!record.dir.empty()) {
    if (auto written = store.files().write_atomic(record.dir / std::string{kManifestFile}, write_manifest(updated));
        !written) {
      return diag::make(codes::kBadManifest, "Could not write the manifest of block " + record.name + ".");
    }
  }
  record.manifest = std::move(updated);
  return diag::Done{};
}

// LEFview of a loaded block's top cell after its extraction changed.
void refresh_lef_view(editor::EditorState& editor, const BlockRecord& record) {
  db::CellDef* top = editor.cells.find(record.name);
  if (top == nullptr) {
    return;
  }
  const bool no_edit = top->flags().no_edit;
  top->flags().no_edit = false;  // set_property ignores read-only cells
  put_lef_view(record, *top, record.active);
  top->flags().no_edit = no_edit;
}

}  // namespace

diag::Status set_extraction(editor::EditorState& editor, std::string_view block, Extraction extraction) {
  BlockStore& store = block_store(editor);
  BlockRecord* record = store.find(block);
  if (record == nullptr || !record->manifest) {
    return record != nullptr && record->error
               ? *record->error
               : diag::make(codes::kBadName, "no block named " + std::string{block} + " in the project");
  }
  if (extraction == Extraction::transistor && first_file(*record->manifest, "gds") == nullptr) {
    diag::Diagnostic refused = diag::make(codes::kAbstractOnly,
                                          "block " + record->name +
                                              " has no GDS view: transistor-level extraction needs the full "
                                              "representation, so the block stays an abstract black box");
    refused.severity = diag::Severity::error;  // a refusal (Q-DIGITAL-99); the code's default is a warning
    return refused;
  }
  if (auto persisted = persist_extraction(store, *record, extraction); !persisted) {
    return persisted;
  }
  if (!record->loaded) {
    return diag::Done{};  // the load builds the top cell with the new setting
  }
  if (extraction == Extraction::transistor && record->active != Representation::full) {
    return set_representation(editor, block, Representation::full);
  }
  refresh_lef_view(editor, *record);
  return diag::Done{};
}

diag::Status set_representation(editor::EditorState& editor, std::string_view block, Representation representation) {
  BlockStore& store = block_store(editor);
  BlockRecord* record = store.find(block);
  if (record == nullptr) {
    return diag::make(codes::kBadName, "no block named " + std::string{block} + " in the project");
  }
  if (record->error) {
    return *record->error;
  }
  if (!record->loaded) {
    if (auto loaded = store.load(editor, block); !loaded) {
      return loaded;
    }
  }
  const Representation before = record->active;
  if (auto built = build_representation(editor, *record, representation); !built) {
    return built;
  }
  if (record->active != before) {
    editor.undo.record(std::make_unique<RepresentationEvent>(record->name, before, record->active));
  }
  return record->active == representation ? persist_representation(store, *record) : diag::Status{diag::Done{}};
}

}  // namespace hefesto::digital
