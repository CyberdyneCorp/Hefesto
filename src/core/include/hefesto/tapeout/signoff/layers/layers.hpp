// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `.lyp` reader, manufacturing grid and `.lyp` path table, the layer item
// and the export-dependent findings (capability tapeout-signoff-checklist
// "Layer-map sanity", "Export-dependent findings", "Checklist profiles";
// openspec/changes/m13-tapeout-signoff/design.md D9, Q-TAPEOUT-59, -60).
// Area contract published by the round-1 scaffold. grid_for() already
// answers the built-in 5 nm table (STRUCT's off-grid item needs it in
// round 1); the other functions answer CORE-NOTIMPL-011 or an empty result
// until LAYERS (round 2).
//
// Owner: LAYERS (scaffold stubs: SCAFFOLD).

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

namespace hefesto::tapeout::signoff {

struct StructureTable;  // structure/ (STRUCT)
struct ExportRecord;    // run/run.hpp

struct LypLimits {
  std::size_t max_bytes = std::size_t{16} << 20U;
  std::size_t max_entries = 10'000;
};

/// Every `<source>` layer/datatype pair of a `.lyp` file.
[[nodiscard]] diag::Outcome<std::vector<LayerPair>> read_lyp(gds::ByteSource& source, const LypLimits& limits = {});

/// The built-in manufacturing grid of a PDK family in nm (5 for sky130,
/// gf180mcu, ihp-sg13g2 and sg13cmos5l); nullopt for another family.
[[nodiscard]] std::optional<std::int64_t> grid_for(std::string_view family) noexcept;

/// The `.lyp` path of a PDK variant, relative to the PDK root.
[[nodiscard]] std::optional<std::string> lyp_path_for(std::string_view family, std::string_view variant);

/// The valid and forbidden pairs after the profile's additions.
struct LayerLists {
  std::vector<LayerPair> valid;
  std::vector<LayerPair> forbidden;
};

[[nodiscard]] ItemResult check_layers(const StructureTable& records, const LayerLists& lists);

/// What the export-dependent findings can read (Q-TAPEOUT-59).
struct ExportContext {
  const ExportRecord* export_record = nullptr;  // same-session export whose hash matches
  bool top_cell_loaded = false;
  std::vector<std::string> unread_layers;       // from ENGINE's read-back
};

[[nodiscard]] std::vector<ItemResult> export_findings(const ExportContext& context);

}  // namespace hefesto::tapeout::signoff
