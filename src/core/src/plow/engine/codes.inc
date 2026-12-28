// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes PLOW-LOCK-* and PLOW-SPLIT-* of the plow area, included
// by src/core/src/plow/codes.cpp (rows are sorted there). One line per code:
//   HEFESTO_PLOW_CODE("PLOW-LOCK-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; regenerate the table of
// docs/diagnostics/codes/plow.md with `hefesto-cli --diagnostic-codes=plow`.
//
// Owner: ENGINE (openspec/changes/m12-plowing design D3, D12).
HEFESTO_PLOW_CODE("PLOW-LOCK-001", error, "magic-compat OFF: the plow would move a locked cell use of the edit cell (the first in use-id order is named); nothing was changed (Q-LEGACY-57).")
HEFESTO_PLOW_CODE("PLOW-SPLIT-001", error, "The plowed area holds non-Manhattan (split) paint, which plowing does not support; nothing was changed (Q-LEGACY-50).")
