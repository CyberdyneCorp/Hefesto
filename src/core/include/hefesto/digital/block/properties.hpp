// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Cell properties of blocks (capability digital-flow-block-import
// "Abstract and full representations", "Block update"; capability
// digital-flow-mixed-signal "Supply hookup"; Q-DIGITAL-15, approved
// 2026-12-03) and the value codec of the two parent-cell properties:
//
//   HEFESTO_BLOCK         on a block's top cell: the block name.
//   LEFview               on a block's top cell (both representations,
//                         unless the manifest's extraction is `transistor`):
//                         "TRUE", so extraction and LVS treat it as abstract.
//   GDS_FILE, GDS_START   on full-representation cells: the stored GDS and
//                         the structure's offset, so `gds write` copies the
//                         original structure bytes.
//   no_edit               not a property: db::CellFlags::no_edit, set on
//                         every cell of a block (read-only block cells).
//   HEFESTO_BLOCK_SUPPLY  on a parent cell: a Tcl list of
//                         `{<instance> {<pin> <net> ...}}` elements holding
//                         only the entries that differ from the default
//                         mapping (pin to the parent net of the same name).
//   HEFESTO_BLOCK_STALE   on a parent cell: a Tcl list of instance names
//                         whose connections may have changed after an update.
//
// The codec is deterministic: instances and pins are written in byte order,
// each element quoted as Tcl's `list` would quote it. Decoding is tolerant
// of any valid Tcl list order; a value that is not a Tcl list of the right
// shape fails with DIGITAL-BLOCK-002 naming the property, and a
// HEFESTO_BLOCK_STALE value above its limit (Q-DIGITAL-18: 1 MiB) with
// DIGITAL-BLOCK-018. The codec reads no setting (native feature, design D5).
//
// Owner: SCAFFOLD (BLOCK). PLACE reads and writes HEFESTO_BLOCK_SUPPLY
// through this codec; IMPORT writes HEFESTO_BLOCK_STALE.

#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <string_view>

#include "hefesto/diag/outcome.hpp"

namespace hefesto::digital {

inline constexpr std::string_view kBlockProperty = "HEFESTO_BLOCK";
inline constexpr std::string_view kLefViewProperty = "LEFview";
inline constexpr std::string_view kGdsFileProperty = "GDS_FILE";
inline constexpr std::string_view kGdsStartProperty = "GDS_START";
/// Not a property: the read-only flag (db::CellFlags::no_edit). Named here
/// so that docs and messages use one spelling.
inline constexpr std::string_view kNoEditFlag = "no_edit";
inline constexpr std::string_view kSupplyProperty = "HEFESTO_BLOCK_SUPPLY";
inline constexpr std::string_view kStaleProperty = "HEFESTO_BLOCK_STALE";

/// Supply map of one instance: supply pin -> parent net (non-default entries).
using SupplyMap = std::map<std::string, std::string>;
/// Supply maps of a parent cell: instance name -> its supply map.
using SupplyMaps = std::map<std::string, SupplyMap>;
/// Instances marked by an update ("connection-change warning").
using StaleInstances = std::set<std::string>;

/// HEFESTO_BLOCK_SUPPLY text of `maps`; instances with an empty map are
/// left out, and an empty result means "remove the property".
[[nodiscard]] std::string encode_supply_maps(const SupplyMaps& maps);
/// Parses a HEFESTO_BLOCK_SUPPLY value. A later element for the same
/// instance replaces an earlier one.
[[nodiscard]] diag::Outcome<SupplyMaps> decode_supply_maps(std::string_view text);

/// HEFESTO_BLOCK_STALE text of `instances` (empty: remove the property).
[[nodiscard]] std::string encode_stale(const StaleInstances& instances);
/// Parses a HEFESTO_BLOCK_STALE value of at most `max_bytes` bytes.
[[nodiscard]] diag::Outcome<StaleInstances> decode_stale(std::string_view text,
                                                         std::uint64_t max_bytes = std::uint64_t{1} << 20U);

}  // namespace hefesto::digital
