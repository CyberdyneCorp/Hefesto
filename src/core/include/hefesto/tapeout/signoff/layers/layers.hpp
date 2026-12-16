// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `.lyp` reader, manufacturing grid and `.lyp` path table, the layer item
// and the export-dependent findings (capability tapeout-signoff-checklist
// "Layer-map sanity", "Export-dependent findings", "Checklist profiles";
// openspec/changes/m13-tapeout-signoff/design.md D9, Q-TAPEOUT-59, -60).
//
// - read_lyp_entries collects every `<properties>` entry with a `<source>`
//   of the form `<name> <layer>/<datatype>@<n>` or `<layer>/<datatype>@<n>`
//   (group members included); wildcard sources (`*/*@*`) are skipped. The
//   entry name is the source's name, else the `<name>` element's first
//   word. At most 16 MiB (TAPEOUT-SIGNOFF-211) and 10 000 entries (-212).
// - resolve_layer_lists turns the profile's `layers.valid`/`forbidden`
//   texts ("l/d", a name, or a glob over names such as `met5.*`; a bare
//   name also matches its `<name>.<purpose>` entries) into pairs.
// - check_layers fails on every used pair (data and text types) outside the
//   valid list (TAPEOUT-SIGNOFF-220) and, separately, on every used pair in
//   the forbidden list (-221); both sorted.
// - export_findings gives the three findings of Q-TAPEOUT-59 as
//   `layers:dropped-types`, `cell-names:renamed` and
//   `magic-drc:unread-layers`; a finding without its source is
//   `not-applicable` with the reason (TAPEOUT-SIGNOFF-225).
//
// Owner: LAYERS.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/gds/stream/io.hpp"
#include "hefesto/tapeout/signoff/model/types.hpp"
#include "hefesto/tapeout/signoff/profile/profile.hpp"

namespace hefesto::tapeout::signoff {

namespace structure {
struct StructureTable;  // structure/table.hpp (STRUCT)
}  // namespace structure

struct ExportRecord;  // run/run.hpp

struct LypLimits {
  std::size_t max_bytes = std::size_t{16} << 20U;
  std::size_t max_entries = 10'000;
};

/// One `.lyp` entry with a numeric source.
struct LypEntry {
  std::string name;
  LayerPair pair;
  friend bool operator==(const LypEntry&, const LypEntry&) = default;
};

/// Every `<source>` entry of a `.lyp` file, in file order.
[[nodiscard]] diag::Outcome<std::vector<LypEntry>> read_lyp_entries(gds::ByteSource& source,
                                                                    const LypLimits& limits = {});
/// read_lyp_entries over text in memory.
[[nodiscard]] diag::Outcome<std::vector<LypEntry>> parse_lyp(std::string_view text, const LypLimits& limits = {});

/// Every `<source>` layer/datatype pair of a `.lyp` file, sorted and unique.
[[nodiscard]] diag::Outcome<std::vector<LayerPair>> read_lyp(gds::ByteSource& source, const LypLimits& limits = {});

/// The built-in manufacturing grid of a PDK family in nm (5 for sky130,
/// gf180mcu, ihp-sg13g2 and sg13cmos5l); nullopt for another family.
[[nodiscard]] std::optional<std::int64_t> grid_for(std::string_view family) noexcept;

/// The `.lyp` path of a PDK variant, relative to the variant's directory
/// in the PDK root (`<pdk_root>/<variant>/<this>`); nullopt for an unknown family.
[[nodiscard]] std::optional<std::string> lyp_path_for(std::string_view family, std::string_view variant);

/// The valid and forbidden pairs after the profile's additions.
struct LayerLists {
  std::vector<LayerPair> valid;
  std::vector<LayerPair> forbidden;
  /// A display name per pair (from the `.lyp` or the profile text).
  std::vector<LypEntry> names;
};

/// The pairs `text` names: "l/d", or the entries whose name matches.
[[nodiscard]] std::vector<LypEntry> resolve_layer_text(std::string_view text, const std::vector<LypEntry>& entries);

/// The `.lyp` pairs plus `rules.valid`, and `rules.forbidden`.
[[nodiscard]] LayerLists resolve_layer_lists(const std::vector<LypEntry>& entries, const LayerRules& rules);

[[nodiscard]] ItemResult check_layers(const structure::StructureTable& records, const LayerLists& lists);

/// What the export-dependent findings can read (Q-TAPEOUT-59).
struct ExportContext {
  const ExportRecord* export_record = nullptr;  // same-session export whose hash matches the input
  bool top_cell_loaded = false;                 // the caller's session has the checked top cell
  std::vector<std::string> dropped_types;       // computed by the caller when top_cell_loaded
  bool read_back = false;                       // ENGINE read the input back
  std::vector<std::string> unread_layers;       // from ENGINE's read-back
};

[[nodiscard]] std::vector<ItemResult> export_findings(const ExportContext& context);

/// The reasons of Q-TAPEOUT-59.
inline constexpr std::string_view kNotExportedHere = "file not exported in this session";
inline constexpr std::string_view kNoLayoutLoaded = "no layout loaded";
inline constexpr std::string_view kNoReadBack = "the input was not read back";

}  // namespace hefesto::tapeout::signoff
