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

The scaffold (tasks.md 3.1) declared no code. Until a workstream landed its
part, `iroute`, `*iroute`, `*mzroute` and the area-contract functions
reported `CORE-NOTIMPL-010` ([../codes.md](../codes.md)), retired at the M10 exit.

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
`magic-compat` settings, except ROUTE-MZ-001, -002 and -009, which are Hefesto's.

| Code | Messages |
|---|---|
| `ROUTE-MZ-001` | `No layout, technology or route type to route with.` (Hefesto: a request without a root cell, a technology or a route type) |
| `ROUTE-MZ-002` | `Search memory limit (<bytes> bytes) reached.` (Hefesto, both settings: the search reached `router.max-search-memory` and ends as an interrupt; Q-LEGACY-48) |
| `ROUTE-MZ-003` | `Start points on both sides of fence.  Arbitrarily choosing those inside\|outside fence.` (the start is ignored; undo is never touched, Q-LEGACY-38) |
| `ROUTE-MZ-004` | `Zero length route!` (a start point is already in a destination area; result already routed) |
| `ROUTE-MZ-005` | `No reachable destination area!` (result unroutable) |
| `ROUTE-MZ-006` | `Bloom limit (<n>) hit.` (verbosity 1 or more; the cheapest complete path found is used) |
| `ROUTE-MZ-007` | Verbosity 2: `Initial Cost Estimate:   <cost>`, `  Blms:<n>(<n>)  Wndw:<cost>(<pct>%)  Pts:<n>(<n>)  Blkgen: <n>x<area>(<area>/icst)`, `PATH #<n>  cst:<cost>, (<est)\|overrun: <pct>%` (a destination walled in by blockage ends the search before its first bloom, both settings, proposed Q-LEGACY-130: the report shows `Blms:0(0)` and the route fails, where Magic's search never ends) |
| `ROUTE-MZ-008` | `Diagnostic:  Overlapping contacts (<h>:<v>) at <x> <y>`, `Diagnostic:  Contacts too close (<h>:<v>) at <x> <y>`, `Diagnostic:  Path needs fix for type <case> DRC error at (<x>, <y>) dist <d>` (path cleanup; Magic prints them unconditionally) |
| `ROUTE-MZ-009` | `Blockage generation limit (<n>) reached.` (Hefesto, both settings: the search ran `RunControls::blockage_generation_limit` lazy blockage generations, 65,536 by default, and ends as an interrupt — `Search Interrupted!` with the best complete path, otherwise `Route Interrupted!`; a style whose initial estimate is many bounds increments of a cheap direction long, such as an hCost of 6234256 with a vCost of 1, otherwise walked one straight run across the plane; Q-LEGACY-153) |

## IROUTE

Codes of `iroute`, its parameters, `saveParameters` and endpoints
(`route/iroute/`), and of the `*iroute` and `*mzroute` diagnostics
(`route/diag/`; the router-maze-iroute requirements). The texts are Magic's
(`irouter/irCommand.c`, `utils/set.c`) in both `magic-compat` settings. As
in Magic the command returns normally after its own errors (TxError text on
standard error, an empty result). `iroute route` and the bare `iroute`
(round 3, task 11.2) report their option, setup and result errors with
ROUTE-IROUTE-010..013, after the maze engine's own lines (ROUTE-MZ-*);
`*iroute` and `*mzroute` (task 11.3) print with ROUTE-DIAG-001 and report
their errors with ROUTE-DIAG-002.

| Code | Messages |
|---|---|
| `ROUTE-IROUTE-001` | the report text (tables, values, help, version, verbosity; `Using the irouter style derived from the technology's lef section.`), dropped when the verbosity was 0 as the command started (Magic's TxPrintOff) |
| `ROUTE-IROUTE-002` | `Need irouter style in mzrouter section of technology file to use irouter.` |
| `ROUTE-IROUTE-003` | `Ambiguous iroute subcommand: "<s>"`, `Unrecognized iroute subcommand: "<s>"` + `Valid iroute irSubcommands are:   contacts help ...`, `Too many args on 'iroute search'` / `'iroute version'` / `'iroute wizard'`, `'iroute verbosity' only takes one arg!`, `Type and value args don't pair evenly.` + `Usage:  *iroute spacing [routeType] ...` (Q-LEGACY-46 (2)) |
| `ROUTE-IROUTE-004` | `Unrecognized layer (type): "<t>"`, `Unrecognized route layer or contact: "<t>"`, `Unrecognized layer: "<t>"`, `Unrecognized route-contact: "<t>"` (Q-LEGACY-46 (3)), `Ambiguous parameter: "<p>"`, `Unrecognized parameter: <p>` + `Valid <kind> parameters are:   ...` |
| `ROUTE-IROUTE-005` | `Noninteger value for integer parameter ("<v>") ignored.` (also for a value outside the int range, Q-LEGACY-120), `Unrecognized boolean value: "<v>"` + `Valid values are:   yes no true false 1 0 on off` (never for a value only shown, Q-LEGACY-36), `Ambiguous boolean value: "<v>"`, `Bad value: "<v>"` / `Ambiguous value: '<v>'` + `Value must be 'AUTOMATIC', or a nonnegative integer`, `Bad argument: "<v>"` + `Argument must be a nonnegative integer` / `Argument must be 'COMMAND', '.', or a nonneg. integer`, `Bad penalty value: <v>`, `Bad spacing value: <v>` + `Valid spacing values are:  <a nonnegative integer> -1 n nil none null` |
| `ROUTE-IROUTE-006` | `Warning:  Number of parameter values didn't match number of parameters.` (Q-LEGACY-46 (1)) |
| `ROUTE-IROUTE-007` | `Must specify save file!`, `Too many args on ':iroute saveParameter'`, `Could not open file '<f>' for writing.` |
| `ROUTE-IROUTE-008` | `Penalty value out of range: <v>` (Hefesto, both settings: the mantissa \|p × 2\| is 2^31 or more, or not a number; Q-LEGACY-47) |
| `ROUTE-IROUTE-009` | `Point to a layout window first!` (`iroute wizard window .` with no window under the pointer and not exactly one layout window) |
| `ROUTE-IROUTE-010` | `Bad option to 'iroute route':  '<o>'`, `Ambiguous option to 'iroute route':  '<o>'`, `Missing label.`, `Missing layer list.`, `No active route layers in start list!` / `... destination list!`, `Incomplete coordinates.`, `Non coordinate: <v>` (the first `-dRect` field), `Nonnumeric coordinate: <v>` (also a number beyond the usable plane, Q-LEGACY-122), `No timeout value given.`, `Noninteger timeout value: <v>` |
| `ROUTE-IROUTE-011` | `Point to a layout window first.`, `Nothing being edited in route window.`, `Couldn't find route window (<n>),using command window as reference.`, `Can not use cursor as start:  cursor not in layout window.` / `...cursor not in routecell.`, `Can not use box for dest:  No Box.` / `...box not in route cell.`, `Start label '<l>' not found.`, `Destination label '<l>' not found.`, `Warning: Start label '<l>' not unique.` / `Warning: Destination label ...` |
| `ROUTE-IROUTE-012` | `Route Failed.` (no path; also an already-routed start with magic-compat ON, Q-LEGACY-42), `Route Interrupted!`, `Search Interrupted!` (followed by `Using best path found prior to interrupt.` as report text) |
| `ROUTE-IROUTE-013` | `Already routed.` (magic-compat OFF, Q-LEGACY-42; information, dropped at verbosity 0; the engine's `Zero length route!` is not printed then, Q-LEGACY-127) |
| `ROUTE-DIAG-001` | the report text of `*iroute` (`debug`, `help`, `parms`) and `*mzroute` (`debug`, `dumpEstimates`, `dumpTags`, `help`, `numberLine`, `parms`, `plane`, `version`), Magic's texts with the differences of Q-LEGACY-124 and -125; the ` --more-- (Hit <RETURN> to continue)` line never waits |
| `ROUTE-DIAG-002` | `Ambiguous subcommand: "<s>"`, `Unrecognized subcommand: "<s>"` + `Valid subcommands: ...`, `Unrecognized flag '<f>' for client 'irouter'\|'mzrouter' (ignored)` + `Valid flags are:  ...`, `Unknown boolean value <f>`, `Bad boolean value <v>---try true or false.`, `No Box.`, `Usage:  *mzroute plane route-layermakes corresponding blockage plane visible)` |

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
| `ROUTE-DIAG-001` | info | Report text of `*iroute` and `*mzroute` (help, parameters, debug flags, estimates, number line); informative, no layout effect. |
| `ROUTE-DIAG-002` | error | Unknown or ambiguous `*iroute`/`*mzroute` subcommand, debug flag or value, or a missing box or route type. |
| `ROUTE-IROUTE-001` | info | Report text of `iroute` (tables, parameter values, help, version, verbosity); suppressed at verbosity 0. |
| `ROUTE-IROUTE-002` | error | `iroute` needs a maze-router style named irouter; the command does nothing. |
| `ROUTE-IROUTE-003` | error | Unknown or ambiguous `iroute` subcommand, or a wrong argument count for one. |
| `ROUTE-IROUTE-004` | error | Unknown route type, layer or parameter name in an `iroute` parameter subcommand. |
| `ROUTE-IROUTE-005` | error | Bad value for an `iroute` parameter; the parameter keeps its value. |
| `ROUTE-IROUTE-006` | warning | `iroute layers`/`contacts`: the number of values did not match the number of parameters. |
| `ROUTE-IROUTE-007` | error | `iroute saveParameters` has no file name or too many, or the file cannot be written. |
| `ROUTE-IROUTE-008` | error | `iroute wizard penalty` value whose mantissa does not fit in 32 bits (Q-LEGACY-47); the penalty is unchanged. |
| `ROUTE-IROUTE-009` | error | `iroute wizard window .` with no layout window to point at. |
| `ROUTE-IROUTE-010` | error | Bad, ambiguous or incomplete `iroute route` option; nothing is routed. |
| `ROUTE-IROUTE-011` | error | `iroute route` cannot set up the route: no layout window or edit cell, or an endpoint (cursor, box, label) is missing. |
| `ROUTE-IROUTE-012` | error | `iroute route` found no path, or the search was interrupted (Magic's `Route Failed.`, `Route Interrupted!`, `Search Interrupted!`). |
| `ROUTE-IROUTE-013` | info | `iroute route` with magic-compat OFF: the start already connects to the destination (`Already routed.`, Q-LEGACY-42). |
| `ROUTE-MZ-001` | error | The route request has no layout, technology or route type. |
| `ROUTE-MZ-002` | warning | The maze search reached router.max-search-memory and ends as an interrupt. |
| `ROUTE-MZ-003` | info | Start points on both sides of a fence; those on the first start's side are used. |
| `ROUTE-MZ-004` | error | Zero length route: a start point is already on the destination. |
| `ROUTE-MZ-005` | info | No reachable destination area. |
| `ROUTE-MZ-006` | info | The style's bloom limit was hit; the cheapest complete path found is used. |
| `ROUTE-MZ-007` | info | Maze search statistics (verbosity 2). |
| `ROUTE-MZ-008` | info | Path cleanup diagnostic for close contacts or a bend near a contact. |
| `ROUTE-MZ-009` | warning | The maze search reached its lazy blockage generation limit and ends as an interrupt. |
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
