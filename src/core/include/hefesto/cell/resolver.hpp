// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Cell resolvers consulted before the cell search path (hook H1 of
// openspec/changes/m10-digital-flow/design.md D3; capability
// digital-flow-block-import "Block discovery and loading", Q-DIGITAL-12).
// read_cell() asks each resolver of CellIoContext::resolvers, in order,
// before find_cell_file(); the first that claims the cell reads it and its
// outcome is the read's. The list lives in the session's CellSession and is
// empty unless an area registers one (the digital block store), so no
// existing behaviour changes without blocks.
//
// Owner: CELL (the hook); each resolver is owned by its area.

#pragma once

#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"

namespace hefesto::db {
class CellDef;
}

namespace hefesto::cell {

struct CellIoContext;
struct ReadOptions;

class CellResolver {
 public:
  CellResolver() = default;
  CellResolver(const CellResolver&) = delete;
  CellResolver& operator=(const CellResolver&) = delete;
  virtual ~CellResolver() = default;

  /// A stable name, to find the resolver again (e.g. "digital.blocks").
  [[nodiscard]] virtual std::string_view id() const noexcept = 0;
  /// nullopt: `def` is not this resolver's and the lookup continues;
  /// otherwise the outcome of reading `def` (the search path is skipped).
  [[nodiscard]] virtual std::optional<diag::Status> resolve(CellIoContext& ctx, db::CellDef& def,
                                                            const ReadOptions& options) = 0;
};

using CellResolvers = std::vector<std::shared_ptr<CellResolver>>;

/// The resolver of `resolvers` whose id() is `id`, or nullptr.
[[nodiscard]] CellResolver* find_resolver(const CellResolvers& resolvers, std::string_view id) noexcept;

}  // namespace hefesto::cell
