// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes ROUTE-IROUTE-* of the route area, included by
// src/core/src/route/codes.cpp (rows are sorted there). One line per code:
//   HEFESTO_ROUTE_CODE("ROUTE-IROUTE-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; regenerate the table of
// docs/diagnostics/codes/route.md with `hefesto-cli --diagnostic-codes=route`
// and describe the codes in its IROUTE section.
//
// Owner: IROUTE (openspec/changes/m10-plot-route/design.md D3).
HEFESTO_ROUTE_CODE("ROUTE-IROUTE-001", info, "Report text of `iroute` (tables, parameter values, help, version, verbosity); suppressed at verbosity 0.")
HEFESTO_ROUTE_CODE("ROUTE-IROUTE-002", error, "`iroute` needs a maze-router style named irouter; the command does nothing.")
HEFESTO_ROUTE_CODE("ROUTE-IROUTE-003", error, "Unknown or ambiguous `iroute` subcommand, or a wrong argument count for one.")
HEFESTO_ROUTE_CODE("ROUTE-IROUTE-004", error, "Unknown route type, layer or parameter name in an `iroute` parameter subcommand.")
HEFESTO_ROUTE_CODE("ROUTE-IROUTE-005", error, "Bad value for an `iroute` parameter; the parameter keeps its value.")
HEFESTO_ROUTE_CODE("ROUTE-IROUTE-006", warning, "`iroute layers`/`contacts`: the number of values did not match the number of parameters.")
HEFESTO_ROUTE_CODE("ROUTE-IROUTE-007", error, "`iroute saveParameters` has no file name or too many, or the file cannot be written.")
HEFESTO_ROUTE_CODE("ROUTE-IROUTE-008", error, "`iroute wizard penalty` value whose mantissa does not fit in 32 bits (Q-LEGACY-47); the penalty is unchanged.")
HEFESTO_ROUTE_CODE("ROUTE-IROUTE-009", error, "`iroute wizard window .` with no layout window to point at.")
HEFESTO_ROUTE_CODE("ROUTE-IROUTE-010", error, "Bad, ambiguous or incomplete `iroute route` option; nothing is routed.")
HEFESTO_ROUTE_CODE("ROUTE-IROUTE-011", error, "`iroute route` cannot set up the route: no layout window or edit cell, or an endpoint (cursor, box, label) is missing.")
HEFESTO_ROUTE_CODE("ROUTE-IROUTE-012", error, "`iroute route` found no path, or the search was interrupted (Magic's `Route Failed.`, `Route Interrupted!`, `Search Interrupted!`).")
HEFESTO_ROUTE_CODE("ROUTE-IROUTE-013", info, "`iroute route` with magic-compat OFF: the start already connects to the destination (`Already routed.`, Q-LEGACY-42).")
