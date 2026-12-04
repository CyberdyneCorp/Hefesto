// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Hook H3 of openspec/changes/m10-digital-flow (design D3): explainers of
// why a read-only (`no_edit`) cell refuses an edit. An area that makes
// cells read-only for its own reasons (the digital area's imported blocks,
// digital-flow-block-import "Read-only block cells") registers one; the
// edit refusals (`edit`, the paint target) ask them first and fall back to
// their own text when none answers. With nothing registered, or no
// explainer answering for a cell, every refusal is unchanged.
//
// Owner: MODEL (the list); each explainer belongs to the area that
// registers it.

#pragma once

#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include "hefesto/diag/diagnostic.hpp"

namespace hefesto::db {

class CellDef;

/// The diagnostic for an edit refused on read-only `def`, or nullopt when
/// the explainer has nothing to say about it.
using ReadOnlyExplainer = std::function<std::optional<diag::Diagnostic>(const CellDef& def)>;

/// Registers `explainer` under `key`, replacing an earlier one of that key
/// (registration is idempotent). Thread-safe.
void set_read_only_explainer(std::string key, ReadOnlyExplainer explainer);

/// Removes the explainer of `key` (tests). Thread-safe.
void clear_read_only_explainer(std::string_view key);

/// The first answer of the registered explainers, in key byte order, for
/// `def`; nullopt when none answers (or `def` is editable).
[[nodiscard]] std::optional<diag::Diagnostic> explain_read_only(const CellDef& def);

}  // namespace hefesto::db
