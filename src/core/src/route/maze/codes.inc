// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes ROUTE-MZ-* of the route area, included by
// src/core/src/route/codes.cpp (rows are sorted there). One line per code:
//   HEFESTO_ROUTE_CODE("ROUTE-MZ-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; regenerate the table of
// docs/diagnostics/codes/route.md with `hefesto-cli --diagnostic-codes=route`
// and describe the codes in its MZ section.
//
// Owner: MZ (openspec/changes/m10-plot-route/design.md D3).

HEFESTO_ROUTE_CODE("ROUTE-MZ-001", error, "The route request has no layout, technology or route type.")
HEFESTO_ROUTE_CODE("ROUTE-MZ-002", warning, "The maze search reached router.max-search-memory and ends as an interrupt.")
HEFESTO_ROUTE_CODE("ROUTE-MZ-003", info, "Start points on both sides of a fence; those on the first start's side are used.")
HEFESTO_ROUTE_CODE("ROUTE-MZ-004", error, "Zero length route: a start point is already on the destination.")
HEFESTO_ROUTE_CODE("ROUTE-MZ-005", info, "No reachable destination area.")
HEFESTO_ROUTE_CODE("ROUTE-MZ-006", info, "The style's bloom limit was hit; the cheapest complete path found is used.")
HEFESTO_ROUTE_CODE("ROUTE-MZ-007", info, "Maze search statistics (verbosity 2).")
HEFESTO_ROUTE_CODE("ROUTE-MZ-008", info, "Path cleanup diagnostic for close contacts or a bend near a contact.")
HEFESTO_ROUTE_CODE("ROUTE-MZ-009", warning, "The maze search reached its lazy blockage generation limit and ends as an interrupt.")
