// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Attached views, DEF inspection and detach (capability
// digital-flow-block-import "Attached views", "DEF view inspection",
// "Read-only block cells"; design D6; tasks.md 4.6, 4.8).
//   verify_attachments  SHA-256 of every attachment against the manifest at
//                       project open (off the UI thread); a mismatch is a
//                       warning DIGITAL-BLOCK-009 naming the file, and the
//                       block still loads
//   open_def_view       the read-only inspection cell `<name>__def` read with
//                       def::read and net annotation, never written to GDS
//   detach              an editable copy of the block under a new name; the
//                       block stays read-only and unchanged
//
// Owner: PLACE workstream (tasks 4.6, 4.8 of round 1); SCAFFOLD declared the
// contract.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::db {
class CellDef;
}
namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::digital {

class BlockStore;

[[nodiscard]] std::vector<diag::Diagnostic> verify_attachments(BlockStore& store);
[[nodiscard]] diag::Outcome<db::CellDef*> open_def_view(editor::EditorState& editor, std::string_view block);
[[nodiscard]] diag::Status detach(editor::EditorState& editor, std::string_view block, std::string_view new_name);

// --- PLACE additions (round 1, tasks 4.6 and 4.8) -------------------------------

/// "Block cells are not queued for DRC" (spec "Read-only block cells", as
/// gds-read's read-only cells): removes `block` and every read-only cell
/// below it from the DRC pending list and erases their check-plane paint.
/// The block builders call it after a representation is read (the LEF
/// reader queues the cells it creates); parents stay queued, so the
/// interactions with parent paint are still checked.
void unqueue_block_cells(editor::EditorState& editor, db::CellDef& block);

/// The view ids a block's layouts are built or inspected from (lef, gds,
/// def, mag); every other view (lib, spef, sdf, sdc, odb, json_h, nl, vh,
/// metrics, pnl, spice, cdl, secondary GDS variants) is an attachment.
[[nodiscard]] bool is_layout_view(std::string_view view) noexcept;

/// One attachment as the block inspector lists it.
struct AttachmentInfo {
  std::string view;
  std::string corner;          // "" for a view without corners
  std::string path;            // relative to the block folder
  platform::Path reveal_path;  // the stored file, for "reveal"
  std::uint64_t bytes = 0;
  std::string sha256;          // as recorded in the manifest

  friend bool operator==(const AttachmentInfo&, const AttachmentInfo&) = default;
};

/// The attachments of block `block` in manifest order (views in byte order,
/// corners in byte order, files in order); empty when it is unavailable.
[[nodiscard]] std::vector<AttachmentInfo> block_attachments(const BlockStore& store, std::string_view block);

/// The piece size of the attachment hash: a file on the local disk is
/// hashed in pieces of this size, so verifying a large attachment (a GDS
/// or SPEF of hundreds of megabytes) holds one piece in memory.
inline constexpr std::size_t kAttachmentHashChunk = std::size_t{64} << 10U;

/// SHA-256 (64 lower-case hex digits) of the file `path` of at most
/// `max_bytes` bytes. On the local file system the file is read in
/// kAttachmentHashChunk pieces; any other file system (an in-memory one,
/// which already holds the bytes) reads it whole. PLATFORM-IO-001 when it
/// cannot be read or is longer than `max_bytes`.
[[nodiscard]] diag::Outcome<std::string> attachment_sha256(platform::FileSystem& fs, const platform::Path& path,
                                                           std::uint64_t max_bytes);

/// verify_attachments for one block. Reads only (no store change), so the
/// desktop job host runs it off the UI thread. A file over the view-file
/// limit is not read; it is reported as not verified. Files are hashed
/// with attachment_sha256 (bounded memory).
[[nodiscard]] std::vector<diag::Diagnostic> verify_block_attachments(BlockStore& store, std::string_view block);

/// Where the DEF inspection finds the PDK's LEFs: the PDK variant folder
/// (`<root>/ciel/<family>/versions/<id>/<variant>`) and the standard-cell
/// library. `variant_dir` nullopt: the enabled installed version of the
/// block's PDK in the PDK store (PDK_ROOT, else ~/.ciel).
struct DefViewOptions {
  std::optional<platform::Path> variant_dir;
  std::optional<std::string> scl;         // nullopt: the manifest's pdk.scl
  platform::FileSystem* files = nullptr;  // nullptr: the store's
};

/// The name of a block's DEF inspection cell, `<block>__def`.
[[nodiscard]] std::string def_view_name(std::string_view block);

/// The LEFs of `variant_dir` for `scl`: the technology LEF
/// (`libs.ref/<scl>/techlef/*.tlef`, a `__nom` one first) then every
/// `libs.ref/<scl>/lef/*.lef`, each list in path order.
[[nodiscard]] std::vector<platform::Path> pdk_def_lefs(platform::FileSystem& fs, const platform::Path& variant_dir,
                                                       std::string_view scl);

/// open_def_view with explicit sources: reads the PDK LEFs, then the
/// block's `def` view with net labels into `<block>__def` (the DESIGN name
/// is replaced, so the block cell is never touched), and marks the cell
/// read-only with kDefViewProperty. An open inspection cell is returned
/// as it is.
[[nodiscard]] diag::Outcome<db::CellDef*> open_def_view(editor::EditorState& editor, std::string_view block,
                                                        const DefViewOptions& options);

/// The property of an inspection cell: the block it shows. The cell is
/// never saved (hook H2, cell::kBlockDefCellProperty) and never written to
/// GDS (open item for hook H4).
inline constexpr std::string_view kDefViewProperty = "HEFESTO_BLOCK_DEF";

}  // namespace hefesto::digital
