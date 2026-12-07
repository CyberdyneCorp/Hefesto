// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The opaque ABI handles behind hf_istream, hf_ostream, hf_snapshot and
// hf_paint_iter (hefesto/plugin.h), and the hf_cell encoding (a snapshot
// cell index plus one; 0 is no cell). Owner: IO (openspec/changes/
// m13-plugins design D3, D11, D16).

#pragma once

#include <cstdint>
#include <optional>

#include "hefesto/plugin.h"
#include "hefesto/plugin/io/streams.hpp"
#include "hefesto/plugin/snapshot/snapshot.hpp"

struct hf_istream_s {
  hefesto::plugin::io::HostIStream* stream = nullptr;
};

struct hf_ostream_s {
  hefesto::plugin::io::HostOStream* stream = nullptr;
};

struct hf_snapshot_s {
  hefesto::plugin::snapshot::Snapshot snapshot;
};

struct hf_paint_iter_s {
  hefesto::plugin::snapshot::PaintIter iter;
};

namespace hefesto::plugin::io {

[[nodiscard]] inline hf_cell cell_handle(std::uint32_t index) noexcept {
  return reinterpret_cast<hf_cell>(static_cast<std::uintptr_t>(index) + 1U);  // NOLINT
}

[[nodiscard]] inline std::optional<std::uint32_t> cell_index(hf_cell cell) noexcept {
  const auto raw = reinterpret_cast<std::uintptr_t>(cell);  // NOLINT
  if (raw == 0 || raw > UINT32_MAX) {
    return std::nullopt;
  }
  return static_cast<std::uint32_t>(raw - 1U);
}

}  // namespace hefesto::plugin::io
