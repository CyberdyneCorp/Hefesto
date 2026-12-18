// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The project's block store (capability digital-flow-block-import "Block
// discovery and loading", "Block storage and manifest"; design D6;
// Q-DIGITAL-12, approved 2026-12-03). When a project opens, index() reads
// only `blocks/*/block.json`; a manifest that fails to read leaves that block
// unavailable with its diagnostic and the rest of the project opens. The
// store registers a cell resolver (hook H1, cell/resolver.hpp) in the
// session, consulted before the cell search path, so the first lookup of a
// block's name loads its views (load()); a project cell file with a block's
// name is then ignored with DIGITAL-BLOCK-012 naming both files.
//
// The store reads no magic-compat setting (design D5).
//
// Owner: BLOCK.

#pragma once

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/digital/block/manifest/manifest.hpp"
#include "hefesto/digital/limits.hpp"
#include "hefesto/digital/platform.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::db {
class CellDef;
}
namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::digital {

/// The cell contents of a block's full representation, held while the block
/// is shown abstract (block/rep/held.hpp); defined by block/rep.
struct HeldFull;

/// One indexed block.
struct BlockRecord {
  std::string name;                       // the folder name under blocks/
  platform::Path dir;                     // <project>/blocks/<name>
  std::optional<Manifest> manifest;       // nullopt: unavailable (see error)
  std::optional<diag::Diagnostic> error;  // why the block is unavailable
  bool loaded = false;                    // views read into the session
  /// The representation in the session (the manifest's, or abstract after a
  /// subcell clash, Q-DIGITAL-16).
  Representation active = Representation::abstract;
  std::vector<diag::Diagnostic> notes;    // load warnings shown by the inspector
  /// The full representation's contents while the abstract one is shown
  /// (null otherwise): switching back to full restores them instead of
  /// reading the GDS view again (design D18). Shared only by copies of the
  /// record; the representation builder replaces or drops it.
  std::shared_ptr<HeldFull> held_full;
};

class BlockStore {
 public:
  /// A store over `fs` (nullptr: the local disk), which must outlive it.
  explicit BlockStore(platform::FileSystem* fs = nullptr, Limits limits = {});
  ~BlockStore();
  BlockStore(const BlockStore&) = delete;
  BlockStore& operator=(const BlockStore&) = delete;

  /// Indexes `<project>/blocks/*/block.json` (manifests only), replacing any
  /// earlier index. Returns the diagnostics of unavailable blocks.
  std::vector<diag::Diagnostic> index(const platform::Path& project);
  [[nodiscard]] const platform::Path& project() const noexcept;
  [[nodiscard]] bool indexed() const noexcept;

  /// The block named `name`, or nullptr.
  [[nodiscard]] const BlockRecord* find(std::string_view name) const;
  [[nodiscard]] BlockRecord* find(std::string_view name);
  /// Every indexed block name, in byte order.
  [[nodiscard]] std::vector<std::string> names() const;

  /// Reads the block's views into `editor` in its active representation
  /// (the representation builder of block/rep). Fails with the block's
  /// diagnostic when it is unavailable.
  [[nodiscard]] diag::Status load(editor::EditorState& editor, std::string_view name);

  /// Adds or replaces the record of a block just written by import or update.
  void put(BlockRecord record);

  [[nodiscard]] platform::FileSystem& files() noexcept;
  [[nodiscard]] const Limits& limits() const noexcept;
  void set_limits(const Limits& limits);
  [[nodiscard]] HostPlatform platform() const noexcept;
  void set_platform(HostPlatform platform) noexcept;

  /// Where a subcell loaded by a block came from (Q-DIGITAL-16 sharing).
  struct SubcellOrigin {
    std::string sha256;    // of its GDS structure records
    std::string gds_file;  // the block GDS it was read from
    std::string block;
  };
  [[nodiscard]] const SubcellOrigin* subcell(std::string_view name) const;
  void note_subcell(const std::string& name, SubcellOrigin origin);

  /// Every view file the store opened, in order (tests check that a block
  /// that is never used is never read: "Block loaded on first use").
  [[nodiscard]] const std::vector<platform::Path>& files_read() const noexcept;
  void note_read(const platform::Path& path);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

/// The session's block store, created and registered as the H1 resolver on
/// first use.
[[nodiscard]] BlockStore& block_store(editor::EditorState& editor);
/// The session's block store, or nullptr when none was created.
[[nodiscard]] BlockStore* find_block_store(editor::EditorState& editor);
/// The top cell of block `name`, loaded on first use (also over a
/// placeholder cell of that name). The block's load notes (the Q-DIGITAL-17
/// version warning, DIGITAL-BLOCK-004, -016) are appended to `notes` when
/// given. Fails with the load's diagnostic (DIGITAL-BLOCK-017 for another
/// PDK, ...) or, when no block of that name exists, DIGITAL-BLOCK-013.
[[nodiscard]] diag::Outcome<db::CellDef*> loaded_block_cell(editor::EditorState& editor, std::string_view name,
                                                            std::vector<diag::Diagnostic>* notes = nullptr);
/// Project open: indexes `<project>/blocks` in the session's store (over
/// `fs`, nullptr for the local disk) and registers its resolver.
std::vector<diag::Diagnostic> open_project_blocks(editor::EditorState& editor, const platform::Path& project,
                                                  platform::FileSystem* fs = nullptr);

/// The project's PDK version recorded in imported manifests and compared at
/// load (Q-DIGITAL-17, -38): the opened project's `hefesto.project` pin when
/// it pins the technology's variant (the PDK store's commit hash), else the
/// technology's first `version` line; empty without a technology.
[[nodiscard]] std::string project_pdk_version(editor::EditorState& editor);

/// The GDS pre-write check (hook H4, Q-DIGITAL-5, -45): refuses the write
/// while a block without a GDS view, a block with one shown abstract, or a
/// DEF inspection cell is in `root`'s hierarchy (DIGITAL-BLOCK-004 or -008
/// as an error naming the block). Registered with gds::register_pre_write_validator
/// when a session first creates its store.
[[nodiscard]] diag::Status check_gds_write(editor::EditorState& editor, const db::CellDef& root);

/// The `blocks/<name>` folder of `project`.
[[nodiscard]] platform::Path block_dir(const platform::Path& project, std::string_view name);

}  // namespace hefesto::digital
