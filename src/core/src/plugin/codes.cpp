// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes of the "plugin" area (see diag/area_codes.hpp): one
// PLUGIN-<GROUP>-NNN table assembled from one codes.inc per module, so that
// each workstream edits only its own fragment (openspec/changes/m13-plugins
// design D3: every code group has one owner). The rows are sorted while
// compiling (diag/sorted_codes.hpp). After a change regenerate
// docs/diagnostics/codes/plugin.md with `hefesto-cli --diagnostic-codes=plugin`.
// Later rounds add their module's fragment here, one line each.
//
// Owner: SCAFFOLD.

#include "diag/area_codes.hpp"
#include "diag/sorted_codes.hpp"

namespace hefesto::diag::area_codes {

namespace {

using enum Severity;

#define HEFESTO_PLUGIN_CODE(code, severity, summary) CodeInfo{code, severity, summary},

constexpr CodeInfo kRows[] = {
#include "plugin/abi/codes.inc"
#include "plugin/diag/codes.inc"
#include "plugin/manifest/codes.inc"
#include "plugin/registry/codes.inc"
#include "plugin/loader/codes.inc"
#include "plugin/perm/codes.inc"
#include "plugin/bridge/codes.inc"
#include "plugin/cmd/codes.inc"
#include "plugin/io/codes.inc"
#include "plugin/snapshot/codes.inc"
// Round 2: each module joins when its fragment exists (no edit here needed).
#if __has_include("plugin/fault/codes.inc")
#include "plugin/fault/codes.inc"
#endif
#if __has_include("plugin/thread/codes.inc")
#include "plugin/thread/codes.inc"
#endif
#if __has_include("plugin/script/codes.inc")
#include "plugin/script/codes.inc"
#endif
#if __has_include("plugin/panel/codes.inc")
#include "plugin/panel/codes.inc"
#endif
#if __has_include("plugin/overlay/codes.inc")
#include "plugin/overlay/codes.inc"
#endif
    CodeInfo{"", error, ""},  // end marker (an array needs one element); dropped by sorted_codes
};

#undef HEFESTO_PLUGIN_CODE

constexpr auto kTable = sorted_codes(kRows);
static_assert(unique_codes(kTable), "a PLUGIN- code is declared twice");

}  // namespace

std::span<const CodeInfo> plugin() noexcept {
  return kTable;
}

}  // namespace hefesto::diag::area_codes
