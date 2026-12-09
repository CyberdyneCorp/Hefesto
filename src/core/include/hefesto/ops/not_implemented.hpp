// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// OPS-NOTIMPL-001: what an operations command, flag or function declared by
// the m13-operations scaffold answers until its workstream lands it
// (openspec/changes/m13-operations tasks.md; none remains at the exit).
//
// Owner: SCAFFOLD.

#pragma once

#include <string_view>

#include "hefesto/diag/diagnostic.hpp"

namespace hefesto::ops {

inline constexpr std::string_view kNotImplemented = "OPS-NOTIMPL-001";

/// OPS-NOTIMPL-001 naming `what` (a command, flag or function).
[[nodiscard]] diag::Diagnostic not_implemented(std::string_view what);

}  // namespace hefesto::ops
