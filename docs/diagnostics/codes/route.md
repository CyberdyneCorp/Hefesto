# Diagnostic codes: route area

Codes `ROUTE-<TOPIC>-<NNN>` emitted by `src/core/src/route/` (the maze
router: the technology `mzrouter` section and styles, the maze engine,
`iroute` and the `*iroute` / `*mzroute` diagnostics; capabilities
router-maze and router-maze-iroute; `openspec/changes/m10-plot-route/design.md`
D3). Conventions and the renderings are described in
[../codes.md](../codes.md).

The area's table is assembled by `src/core/src/route/codes.cpp` (owner:
SCAFFOLD) from one fragment per workstream, each owned by that workstream.
The rows are sorted while compiling (`src/core/src/diag/sorted_codes.hpp`):

| Fragment | Topics | Owner |
|---|---|---|
| `src/core/src/route/tech/codes.inc` | `ROUTE-TECH-*` | MZTECH |
| `src/core/src/route/maze/codes.inc` | `ROUTE-MZ-*` | MZ |
| `src/core/src/route/iroute/codes.inc` | `ROUTE-IROUTE-*` | IROUTE |
| `src/core/src/route/diag/codes.inc` | `ROUTE-DIAG-*` | IROUTE |

The scaffold (tasks.md 3.1) declared no code. Until a workstream lands its
part, `iroute`, `*iroute`, `*mzroute` and the area-contract functions
report `CORE-NOTIMPL-010` ([../codes.md](../codes.md)).

## MZTECH

Codes of the technology `mzrouter` section reader, the style derivation
from DRC and the derived `irouter` style (`route/tech/`; "mzrouter section
grammar", "Style defaults and lookup", "Width and spacing derivation from
DRC", "Derived irouter style"). Every message is Magic's text from
`mzrouter/mzTech.c` (the same in both `magic-compat` settings), printed
with the technology line context (TechError) except the two penalty codes,
which Magic prints with TxError. A statement that reports any of them
defines nothing, in both settings (Q-LEGACY-31, -39, -47); unknown type
names are reported by the technology reader's own type-name codes.

| Code | Messages |
|---|---|
| `ROUTE-TECH-001` | `Missing style line.` |
| `ROUTE-TECH-002` | `"style" lines need a style name` (Hefesto: Magic copies a missing name; Q-LEGACY-39) |
| `ROUTE-TECH-003` | `Unrecognized keyword: "<keyword>"` |
| `ROUTE-TECH-004` | `Malformed "layer" line, should be:  "layer name hCost vCost [jogCost [hintCost [overCost]]]"`, `Attempt to define two route layers on same plane:  <type> and <type>`, `Type "<name>" appears on more than one plane`, `Cost arguments to "layer" line must be numeric`, `<hCost\|vCost\|jogCost\|hintCost\|overCost> must be > 0` |
| `ROUTE-TECH-005` | `Malformed "contact" line, should be:  contact layer layer1 layer2 cost`, `route layer must be declared before used in contact.`, `Cost argument to "contact" line must be numeric`, `Cost must be > 0` |
| `ROUTE-TECH-006` | `Bad form on mzroute notactive.` + `Usage: notactive routeType1 ... [routeTypen]`, `Unrecognized route type: "<name>"` |
| `ROUTE-TECH-007` | `Bad form on mzroute spacing.` + `Usage: spacing routeType type1 spacing1 ... [typen spacingn]`, `Unrecognized route type: "<name>"`, `Unrecognized layer (type): "<name>"`, `Bad spacing value: <v>` + `Valid values are nonnegative integers and "NIL".` |
| `ROUTE-TECH-008` | `Bad form on search.` + `Usage: search <rate> <width> <penalty>`, `Bad rate: <v>` + `Rate must be a positive integer.`, `Bad width: <v>` + `Width must be a positive integer.` |
| `ROUTE-TECH-009` | `Bad penalty value: <v>` + `Penalty must be non-negative decimal.` |
| `ROUTE-TECH-010` | `Penalty value out of range: <v>` (Hefesto, both settings: the stored mantissa floor(p × 2) does not fit in 32 bits; Q-LEGACY-47) |
| `ROUTE-TECH-011` | `Bad form on mzroute width.` + `Usage: width <routeType> <width> [<length>]`, `Unrecognized route type: "<name>"`, `Bad width: <v>` + `Width must be a positive integer.`, `Bad minimum length: <v>` + `Length must be a positive integer.` |

## MZ

Codes of the maze engine (`route/maze/`; the other router-maze
requirements). `route::maze::route` returns them in `RouteResult::messages`
in the order Magic prints the lines; the caller (`iroute`, R3) prints
them. The texts are Magic's (`mzrouter/mzMain.c`, `mzSearch.c`) in both
`magic-compat` settings, except ROUTE-MZ-001 and -002, which are Hefesto's.

| Code | Messages |
|---|---|
| `ROUTE-MZ-001` | `No layout, technology or route type to route with.` (Hefesto: a request without a root cell, a technology or a route type) |
| `ROUTE-MZ-002` | `Search memory limit (<bytes> bytes) reached.` (Hefesto, both settings: the search reached `router.max-search-memory` and ends as an interrupt; Q-LEGACY-48) |
| `ROUTE-MZ-003` | `Start points on both sides of fence.  Arbitrarily choosing those inside\|outside fence.` (the start is ignored; undo is never touched, Q-LEGACY-38) |
| `ROUTE-MZ-004` | `Zero length route!` (a start point is already in a destination area; result already routed) |
| `ROUTE-MZ-005` | `No reachable destination area!` (result unroutable) |
| `ROUTE-MZ-006` | `Bloom limit (<n>) hit.` (verbosity 1 or more; the cheapest complete path found is used) |
| `ROUTE-MZ-007` | Verbosity 2: `Initial Cost Estimate:   <cost>`, `  Blms:<n>(<n>)  Wndw:<cost>(<pct>%)  Pts:<n>(<n>)  Blkgen: <n>x<area>(<area>/icst)`, `PATH #<n>  cst:<cost>, (<est)\|overrun: <pct>%` |
| `ROUTE-MZ-008` | `Diagnostic:  Overlapping contacts (<h>:<v>) at <x> <y>`, `Diagnostic:  Contacts too close (<h>:<v>) at <x> <y>`, `Diagnostic:  Path needs fix for type <case> DRC error at (<x>, <y>) dist <d>` (path cleanup; Magic prints them unconditionally) |

## IROUTE

Codes of `iroute`, its parameters, `saveParameters` and endpoints
(`route/iroute/`), and of the `*iroute` and `*mzroute` diagnostics
(`route/diag/`; the router-maze-iroute requirements). None yet.

## Table

The table below is generated from the fragments:

```sh
hefesto-cli --diagnostic-codes=route
```

The unit test `each area's code table matches its document and prefix`
fails when the two disagree.

<!-- BEGIN DIAGNOSTIC CODES (generated by `hefesto-cli --diagnostic-codes=route`) -->
| Code | Default severity | Meaning |
|---|---|---|
| `ROUTE-MZ-001` | error | The route request has no layout, technology or route type. |
| `ROUTE-MZ-002` | warning | The maze search reached router.max-search-memory and ends as an interrupt. |
| `ROUTE-MZ-003` | info | Start points on both sides of a fence; those on the first start's side are used. |
| `ROUTE-MZ-004` | error | Zero length route: a start point is already on the destination. |
| `ROUTE-MZ-005` | info | No reachable destination area. |
| `ROUTE-MZ-006` | info | The style's bloom limit was hit; the cheapest complete path found is used. |
| `ROUTE-MZ-007` | info | Maze search statistics (verbosity 2). |
| `ROUTE-MZ-008` | info | Path cleanup diagnostic for close contacts or a bend near a contact. |
| `ROUTE-TECH-001` | error | An mzrouter statement comes before any style line. |
| `ROUTE-TECH-002` | error | An mzrouter style line has no name; the lines up to the next style are skipped. |
| `ROUTE-TECH-003` | error | Unrecognized keyword in the mzrouter section. |
| `ROUTE-TECH-004` | error | Bad mzrouter layer statement; the layer is not defined. |
| `ROUTE-TECH-005` | error | Bad mzrouter contact statement; the contact is not defined. |
| `ROUTE-TECH-006` | error | Bad mzrouter notactive statement; nothing is marked inactive. |
| `ROUTE-TECH-007` | error | Bad mzrouter spacing statement; none of its spacings is set. |
| `ROUTE-TECH-008` | error | Bad mzrouter search statement; the search parameters are unchanged. |
| `ROUTE-TECH-009` | error | Bad search penalty value; it must be a non-negative decimal. |
| `ROUTE-TECH-010` | error | Search penalty value out of range; the statement is ignored. |
| `ROUTE-TECH-011` | error | Bad mzrouter width statement; the width is not recorded. |
<!-- END DIAGNOSTIC CODES -->
