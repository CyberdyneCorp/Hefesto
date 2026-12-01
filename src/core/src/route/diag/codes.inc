// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes ROUTE-DIAG-* of the route area, included by
// src/core/src/route/codes.cpp (rows are sorted there). One line per code:
//   HEFESTO_ROUTE_CODE("ROUTE-DIAG-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; regenerate the table of
// docs/diagnostics/codes/route.md with `hefesto-cli --diagnostic-codes=route`
// and describe the codes in its IROUTE section.
//
// Owner: IROUTE (openspec/changes/m10-plot-route/design.md D3).
HEFESTO_ROUTE_CODE("ROUTE-DIAG-001", info, "Report text of `*iroute` and `*mzroute` (help, parameters, debug flags, estimates, number line); informative, no layout effect.")
HEFESTO_ROUTE_CODE("ROUTE-DIAG-002", error, "Unknown or ambiguous `*iroute`/`*mzroute` subcommand, debug flag or value, or a missing box or route type.")
