# Router: Interactive Maze Router Command (iroute)

## Purpose

Defines the `iroute` command: point-to-point routing with the maze router (capability `router-maze`), start/destination specification, endpoint layer selection, result codes, painting and selection of the route, all parameter subcommands (`contacts`, `layers`, `search`, `spacings`, `verbosity`, `version`, `wizard`), and the exact `saveParameters` file format, which is a sourceable command script and therefore a compatibility surface.

## Requirements

### Requirement: iroute availability and dispatch
The `iroute` command SHALL require a maze router style named `irouter`; without it every invocation SHALL report `Need irouter style in mzrouter section of technology file to use irouter.` and do nothing. With `magic-compat` OFF, a technology without a style named `irouter` gets the derived style of requirement "Derived irouter style", so the command is available; with it ON nothing is derived. With no argument it SHALL route from the cursor to the box. Otherwise the first argument is matched case-insensitively as a unique prefix (exact match wins) against: `contacts`, `help`, `layers`, `route`, `saveParameters`, `search`, `spacings`, `verbosity`, `version`, `wizard`. Ambiguous: `Ambiguous iroute subcommand: "%s"`; unknown: `Unrecognized iroute subcommand: "%s"` followed by `Valid iroute irSubcommands are:  ` and the list. When verbosity is 0 all informational output of the command is suppressed (errors still shown). The interactive router parameters are a session copy of the `irouter` style, re-initialised whenever the technology is reloaded or the grid is rescaled (Magic's `IRAfterTech`).

Compatibility: behavioral
(Magic ref: irouter/irCommand.c:2573-2670, irouter/irMain.c:120-160) (See Q-LEGACY-37.)

#### Scenario: Missing style
- **GIVEN** a technology without an `irouter` mzrouter style, and `magic-compat` ON
- **WHEN** `iroute` is executed
- **THEN** `Need irouter style in mzrouter section of technology file to use irouter.` is reported

#### Scenario: Prefix match
- **WHEN** `iroute sa out.ir` is executed
- **THEN** it is interpreted as `iroute saveParameters out.ir`

### Requirement: iroute route options
`iroute route [options]` SHALL accept, each matched case-insensitively as a unique prefix of the option names (which include the leading `-`):

| Option | Args | Meaning |
|---|---|---|
| `-dbox` | – | destination = box (default) |
| `-dlabel` | name | destination = label `name` |
| `-dlayers` | layer-list | restrict destination layers to the active route layers in the list |
| `-drect` | xl yl xh yh | destination rectangle (edit-cell coordinates, standard coordinate parsing) |
| `-dselection` | – | destination = selected paint |
| `-scursor` | – | start at the cursor (default) |
| `-slabel` | name | start at label `name` |
| `-slayers` | layer-list | restrict start layers |
| `-spoint` | x y | start point (edit-cell coordinates) |
| `-timeout` | seconds | interrupt the search after the given integer time |

Errors: `Bad option to 'iroute route':  '%s'`, `Ambiguous option to 'iroute route':  '%s'`, `Missing label.`, `Missing layer list.`, `No active route layers in destination list!` / `... start list!`, `Incomplete coordinates.`, `Nonnumeric coordinate: %s` (the first `-drect` field reports `Non coordinate: %s`), `No timeout value given.`, `Noninteger timeout value: %s`. Any error aborts the command without routing. When multiple start/destination options are given the last one wins. A `-spoint`/`-drect` number that is not finite or lies beyond the usable plane, or a word whose expression or unit conversion does not fit in 32 bits (which Magic's `cmdParseCoord` would wrap into the plane), is reported as a nonnumeric coordinate in both `magic-compat` settings (Q-LEGACY-122). The `-drect` rectangle is normalised in both settings, as Magic's `GeoTransRect` does (Q-LEGACY-123). The documented form `iroute route node_name...` is not implemented (see Q-LEGACY-34).

Compatibility: behavioral
(Magic ref: irouter/irCommand.c:1445-1725)

#### Scenario: Route between labels
- **GIVEN** labels `A` and `B` on metal1 in the edit cell and an `irouter` style with metal1 active
- **WHEN** `iroute route -slabel A -dlabel B` is executed
- **THEN** a route is painted into the edit cell, selected, and `Done Routing.` is printed

#### Scenario: Bad option
- **WHEN** `iroute route -foo` is executed
- **THEN** `Bad option to 'iroute route':  '-foo'` is reported and nothing is routed

#### Scenario: Coordinate beyond the usable plane
- **WHEN** `iroute route -spoint 1e300 0 -dlabel B` is executed, with `magic-compat` ON or OFF
- **THEN** `Nonnumeric coordinate: 1e300` is reported and nothing is routed (Q-LEGACY-122)

#### Scenario: Coordinate expression that wraps 32 bits
- **WHEN** `iroute route -sPoint 1000000000*5 0 -dlabel B` is executed, with `magic-compat` ON or OFF
- **THEN** `Nonnumeric coordinate: 1000000000*5` is reported and nothing is routed, although the wrapped value lies inside the plane (Q-LEGACY-122)

#### Scenario: Inverted destination rectangle
- **WHEN** `iroute route -sPoint 2 2 -dRect 104 4 100 0` is executed, with `magic-compat` ON or OFF
- **THEN** the route ends in the rectangle (100, 0)-(104, 4) (Q-LEGACY-123)

### Requirement: Route context and endpoints
Routing SHALL use as reference window the window set by `wizard window` (if its id exists; otherwise `Couldn't find route window (%d),using command window as reference.`) or the command window; without a layout window: `Point to a layout window first.`; if the edit cell is not being edited in that window's root: `Nothing being edited in route window.`. Everything visible (expanded) in that window is seen by the router, the result is painted into the edit cell.

Start: `-spoint` coordinates transformed from edit to root coordinates; cursor point (must be in a layout window showing the route cell: `Can not use cursor as start:  cursor not in layout window.` / `...cursor not in routecell.`); label: searched first among selected labels, then all labels in the route cell hierarchy (`Warning: Start label '%s' not unique.`, `Start label '%s' not found.`), the start point is the label rectangle's lower-left corner and the start layer is the first active route layer connected to the label's type.

Destination: box (`Can not use box for dest:  No Box.`, `...box not in route cell.`), rectangle, label (same search, rectangle = label rectangle, analogous messages with `Destination`), or selection (a destination area for each selected tile of a type connecting to each permitted active layer). For a label destination only the first active route layer connected to the label type is used; otherwise every permitted active layer.

Start layers when not determined by a label: from the permitted active layers, find route contacts (both layers active) and layers touching the start point. No layer present → all permitted active layers; exactly one layer → that layer; exactly one contact → its two layers; otherwise print `Multiple nodes present at start point:` with the candidates and ask `Connect to %s? [yes] ` for each (empty answer = yes; the last candidate is taken automatically). A session that cannot ask (a script host, a headless batch run, an agent session) SHALL print the same lines and take the empty answer, in both `magic-compat` settings, so the first candidate is connected and the command never waits for input (see Q-LEGACY-40: a conditional rule settled by the LEG-MZ-28 capture; this behaviour holds in every approved branch, as a replicate if Magic also connects the first candidate, as a fix otherwise).

Compatibility: behavioral
(Magic ref: irouter/irRoute.c:95-480, irouter/irRoute.c:500-862, irouter/irRoute.c:884-1192) (See Q-LEGACY-40.)

#### Scenario: Label not found
- **WHEN** `iroute route -slabel nosuch` is executed
- **THEN** `Start label 'nosuch' not found.` is reported and nothing is painted

#### Scenario: Several nodes in a batch run
- **GIVEN** a headless batch session and a start point touched by metal1 and metal2 and by the contact between them, all active
- **WHEN** `iroute route -spoint 10 10 -dbox` is executed
- **THEN** `Multiple nodes present at start point:` and the first `Connect to` prompt are printed, the first candidate is connected, and the command finishes without reading input

### Requirement: Route results
After the search the command SHALL: if a path was found, copy its paint into the edit cell (one undoable operation), replace the selection with the route, request redisplay and DRC re-check of the changed area, and print `Done Routing.`; if the search was interrupted after a complete path was found, print `Search Interrupted!` and `Using best path found prior to interrupt.` and paint that path; if no path: `Route Failed.`; if interrupted: `Route Interrupted!`. The scripting result (when available) SHALL be one of `Route success`, `Route best before interrupt`, `Route failure`, `Route unroutable`, `Route interrupted`, `Route already routed`.

With `magic-compat` OFF and verbosity 2 or more, after the engine's statistics and before the result lines, the command SHALL print `  Search memory peak: N bytes` (N: the most memory the route counted against the search-memory limit, capability `router-maze` "Maze search safety and limits"), the figure route-bench gates the agent route's memory with. Magic prints no such line, so with `magic-compat` ON the output stays Magic's.

Compatibility: behavioral
(Magic ref: irouter/irRoute.c:360-480, irouter/irCommand.c:1694-1725)

#### Scenario: Search-memory peak with magic-compat off
- **GIVEN** `iroute verbosity 2` and `magic-compat` OFF
- **WHEN** a route between two labels succeeds
- **THEN** `  Search memory peak: N bytes` with N > 0 is printed before `Done Routing.`; with `magic-compat` ON, or at verbosity 1, the line is not printed

#### Scenario: Already connected
- **GIVEN** the start point lies on material already connected to the destination
- **WHEN** `iroute` runs
- **THEN** nothing is painted and the result is `Route already routed`

#### Scenario: One undo group
- **GIVEN** a route from label `A` to label `B` that paints metal1, metal2 and contacts
- **WHEN** `undo` is executed after it
- **THEN** all of the route's paint is removed at once

#### Scenario: Probes after a failed label lookup
- **GIVEN** labels `A` and `B` already joined by metal1
- **WHEN** `iroute route -foo`, `iroute route -slabel nosuch -dlabel B` and `iroute route -slabel A -dlabel B` are executed in turn, with `magic-compat` ON or OFF
- **THEN** the third reports the already-routed result and the session goes on (Magic exits with status 139 there; Q-LEGACY-121)

#### Scenario: Walled-in destination
- **GIVEN** LEG-MZ-25's layout, verbosity 2 and no bloom limit
- **WHEN** `iroute route -slabel A -dlabel C` is executed (C is walled in by metal1 under a metal2 cover), in either `magic-compat` setting
- **THEN** it prints the initial estimate and the statistics of a search with no bloom (`Blms:0(0)`), `Route Failed.`, the result is `Route failure` and nothing is painted (capability `router-maze`, "Maze search safety and limits", Q-LEGACY-130)

#### Scenario: Routes after earlier routes
- **GIVEN** LEG-MZ-25's layout after the routes A to B, A to C and D to B
- **WHEN** `iroute route -slabel A -dlabel E` is executed (A and E are joined)
- **THEN** the result is `Route already routed` with Q-LEGACY-127's report for the mode; Magic reports `No reachable destination area!` and `Route unroutable` only because the marks of the earlier routes are still on E's tiles (Q-LEGACY-113)

#### Scenario: No routable destination area
- **GIVEN** a destination whose only type has no active route layer
- **WHEN** a route to it is executed
- **THEN** `No reachable destination area!` is printed and the result is `Route unroutable`

### Requirement: Layer and contact parameter tables
`iroute layers` and `iroute contacts` SHALL show or set route-type parameters. Layer parameters (in order): `active`, `width`, `length`, `hCost`, `vCost`, `jogCost`, `hintCost`, `overCost`. Contact parameters: `active`, `width`, `length`, `cost`. Argument forms (`T` = type or `*`, `P` = parameter or `*`):

- no args, `*`, or `* *` [values...]: table of all parameters for all types;
- `T` or `T *` [values...]: all parameters for type T;
- `* P` [values...]: parameter P for all types;
- `T P` [value...]: one parameter.

Values given after the parameter selection are consumed in table order (wrapping around); if their count does not come out even: `Warning:  Number of parameter values didn't match number of parameters.`. Tables print a heading `%-12.12s ` (`layer` or `contact`) then `%8.8s ` per parameter name, a dash line of the same widths, then per type `%-12.12s ` long type name followed by the values. Booleans print as `%8.8s ` of `YES`/`NO` (see Q-LEGACY-36 for a spurious error printed when only displaying); integers as `%8d `. Booleans accept unique prefixes of `yes no true false 1 0 on off`. Non-integer integers report `Noninteger value for integer parameter ("%.20s") ignored.`. Unknown type: `Unrecognized layer (type): "%.20s"`; type not a route layer/contact: `Unrecognized route layer or contact: "%.20s"` / `Unrecognized route-contact: "%.20s"`.

Compatibility: exact
(Magic ref: irouter/irCommand.c:200-520, irouter/irCommand.c:780-1070, irouter/irCommand.c:1177-1440, utils/set.c)

#### Scenario: Layer table row
- **GIVEN** route layer metal2 active, width 3, length 3, costs 32 64 256 1 1
- **WHEN** `iroute layers metal2` is executed
- **THEN** the row reads `metal2       ` followed by `     YES        3        3       32       64      256        1        1 `

### Requirement: Search, verbosity, version and wizard parameters
The command SHALL support:
- `iroute search [rate|width] [value]`: window rate and width (integers; printed `  %s=` then `%.0f `).
- `iroute verbosity [n]`: n >= 0; prints `\t1 (Brief messages)` for 1, `\t%d (Lots of statistics)` for >= 2, nothing for 0. Default 1.
- `iroute version`: prints `\tIrouter version 1.0`.
- `iroute wizard [param [value]]` with params (in order) `bloom` (bloom delta cost, integer), `bloomLimit` (integer; 0 = none), `boundsIncrement` (non-negative integer or a prefix of `AUTOMATIC`), `estimate` (boolean), `expandEndpoints` (boolean), `penalty` (decimal; stored with 0.5 resolution, printed `%f`; a value whose mantissa does not fit in 32 bits is rejected with `Penalty value out of range: %s`, capability `router-maze` "Maze search safety and limits", Q-LEGACY-47), `penetration` (max walk length; integer or `AUTOMATIC`), `window` (route window: non-negative window id, `COMMAND` = the command's window, or `.` = the window the command applies to: the one under the pointer, or a session's only layout window, as in a headless run; with neither, `Point to a layout window first!` and nothing changes). Each prints `  %s=` followed by the value; a setter that rejects its value without printing it (`boundsIncrement`, `penetration`, `window`) leaves `  %s=` followed by an empty value.

Compatibility: behavioral
(Magic ref: irouter/irCommand.c:530-780, irouter/irCommand.c:1756-1856, irouter/irCommand.c:2135-2331)

#### Scenario: Penalty resolution
- **WHEN** `iroute wizard penalty 1.3` is executed
- **THEN** `  penalty=1.000000` is printed (1.3 × 2 truncated to 2, divided by 2)

#### Scenario: Penalty out of range
- **GIVEN** the default penalty 1024
- **WHEN** `iroute wizard penalty 1e10` is executed, with `magic-compat` ON or OFF
- **THEN** `Penalty value out of range: 1e10` is reported, `  penalty=1024.000000` is printed and the penalty is unchanged

#### Scenario: Window dot in a headless session
- **GIVEN** a headless session with one layout window, id 0
- **WHEN** `iroute wizard window .` is executed
- **THEN** `  window=0` is printed; with no layout window `Point to a layout window first!` is reported, `  window=` is printed and the setting is unchanged

### Requirement: Spacings subcommand
`iroute spacings` SHALL: with no argument print, for each route type, `%s:  ` followed by `%s=%d ` for every type with spacing >= 0 and `SUBCELL=%d ` when set, then a blank line; with `CLEAR` set all spacings (including SUBCELL) to -1; with a route type print that type's line; with a route type and another type (or a prefix of `subcell`) print `\t%d` or `\tNIL`; with additional `type value` pairs set them, values being non-negative integers, `-1`, or prefixes of `n`, `nil`, `none`, `null` (all = NIL), echoing ` %s=%d` / ` %s=NIL`. Odd pair counts report `Type and value args don't pair evenly.`.

Compatibility: behavioral
(Magic ref: irouter/irCommand.c:1856-2130)

#### Scenario: Clear spacings
- **WHEN** `iroute spacings CLEAR` then `iroute spacings metal1` are executed
- **THEN** the second command prints `metal1:  ` with no spacing entries followed by a blank line

#### Scenario: Spacing value in internal units
- **GIVEN** `scalegrid 1 2` (one lambda is two internal units)
- **WHEN** `iroute spacings metal2 metal1 3i` and then `iroute spacings metal2 metal1 3` are executed
- **THEN** the first echoes ` metal1=3` and the second ` metal1=6`: values are read with the standard coordinate parser, so the `i` suffix that `saveParameters` writes with `magic-compat` OFF (Q-LEGACY-43) reads back in internal units

### Requirement: saveParameters file format
`iroute saveParameters <file>` SHALL write a command script that restores all interactive-router parameters when sourced. With no file: `Must specify save file!`; with extra args: `Too many args on ':iroute saveParameter'`; unopenable: `Could not open file '%s' for writing.`. The file content is, exactly:

```ebnf
save_file   = header , "\n" , ":iroute verbosity 0\n" , { contact_line } , { layer_line } ,
              search_lines , ":iroute spacings CLEAR\n" , { spacing_line } , wizard_lines ,
              ":iroute verbosity " , int , "\n" ;
header      = "# Irouter version 1.0\n" , "#\n" ,
              "# This is a Magic command file generated by the Magic command\n" ,
              "#\t:iroute saveParameters\n" ,
              "# To restore these parameter settings, use the Magic `:source' command.\n" ;
contact_line = ":iroute contact " , longname , " * " , bool , int8 , int8 , int8 , "\n" ;   (* active width length cost *)
layer_line   = ":iroute layer " , longname , " * " , bool , int8 , int8 , int8 , int8 , int8 , int8 , int8 , "\n" ;
               (* active width length hCost vCost jogCost hintCost overCost *)
search_lines = ":iroute search rate " , dl , "\n" , ":iroute search width " , dl , "\n" ;
spacing_line = ":iroute spacings " , longname , " " , ( longname | "SUBCELL" ) , " " , int , "\n" ;
wizard_lines = ":iroute wizard bloom " , dl , "\n" , ":iroute wizard bloomLimit " , int8 , "\n" ,
               ":iroute wizard boundsIncrement " , auto , "\n" , ":iroute wizard estimate " , bool , "\n" ,
               ":iroute wizard expandEndpoints " , bool , "\n" , ":iroute wizard penalty " , float6 , "\n" ,
               ":iroute wizard penetration " , auto , "\n" , ":iroute wizard window " , ( "COMMAND" | int ) , "\n" ;
bool   = printf("%8.8s ", "YES"|"NO") ;   int8 = printf("%8d ") ;   dl = printf("%.0f ") ;
auto   = "AUTOMATIC" | int8 ;              float6 = printf("%f") ;
```

Contacts and layers appear in technology-file order; spacing lines are emitted per route type (route-type order) for every type index with spacing >= 0 in increasing type number, then the SUBCELL line (see Q-LEGACY-35). The literal subcommand words `contact` and `layer` are written (they prefix-match `contacts`/`layers`).

Example (scmos `irouter`, widths/spacings from DRC, abridged):

```
# Irouter version 1.0
#
# This is a Magic command file generated by the Magic command
#	:iroute saveParameters
# To restore these parameter settings, use the Magic `:source' command.

:iroute verbosity 0
:iroute contact m2contact *      YES        4        4     1024 
:iroute layer metal2 *      YES        3        3       32       64      256        1        1 
:iroute search rate 500 
:iroute search width 10000 
:iroute spacings CLEAR
:iroute spacings metal2 metal2 4
:iroute wizard bloom 1 
:iroute wizard bloomLimit        0 
:iroute wizard boundsIncrement AUTOMATIC
:iroute wizard estimate      YES 
:iroute wizard expandEndpoints      YES 
:iroute wizard penalty 1024.000000
:iroute wizard penetration AUTOMATIC
:iroute wizard window COMMAND
:iroute verbosity 1
```

Compatibility: exact
(Magic ref: irouter/irCommand.c:2356-2478, irouter/irInternal.h:40, utils/set.c)

#### Scenario: Round trip
- **GIVEN** `iroute layers metal2 hCost 40` was executed
- **WHEN** `iroute saveParameters p.ir` is run, the technology is reloaded, and `source p.ir` is executed
- **THEN** `iroute layers metal2 hCost` prints `      40 `

### Requirement: iroute help
`iroute help` SHALL print `\niroute - route from cursor to box\n\n`, then `iroute %s - %s` for each subcommand with its description, then `\niroute help <subcmd> - print usage info for subcommand.\n\n`; `iroute help <subcmd>` prints the description and `\nusage:\niroute %s\n` with the usage text.

Compatibility: informative
(Magic ref: irouter/irCommand.c:1072-1176, irouter/irCommand.c:2480-2570)

#### Scenario: Help for route
- **WHEN** `iroute help route` is executed
- **THEN** the route usage lists `-sLayers`, `-sCursor`, `-sLabel`, `-sPoint`, `-dLayers`, `-dBox`, `-dLabel`, `-dRect` and `-dSelection`

### Requirement: Interactive router diagnostics
The wizard commands `*iroute` (subcommands `debug`, `help`, `parms`) and `*mzroute` (`debug`, `dumpEstimates`, `dumpTags`, `help`, `numberLine`, `parms`, `plane`, `version`) SHALL be treated as developer diagnostics: they print Magic's texts, set the session's debug flags and never change the layout. In both `magic-compat` settings: the estimate plane of a route is kept for `*mzroute dumpEstimates` only while `*iroute debug noclean` is set, otherwise `No estimate plane!` is printed as Magic (LEG-MZ-13), and a dumped tile is named by its 1-based position printed with Magic's `%lx` format (hexadecimal without `0x`), not its address (Q-LEGACY-124); `parms` lists spacing and bloat columns for the defined types only, its ` --more--` line never waits, and `plane` and `dumpTags` have no engine state to show (Q-LEGACY-125). The effective width and bloats of `parms` are Magic's with `magic-compat` ON (`effWidth = 0` and zero bloats until a route derives them for the irouter copy) and the derived values at all times with it OFF (Q-LEGACY-125). `*iroute debug endpts true` prints the endpoint layer lists of each route, as Magic.

Compatibility: informative
(Magic ref: irouter/irTestCmd.c:215-314, mzrouter/mzTestCmd.c, mzrouter/mzDebug.c:138-292, mzrouter/mzEstimate.c:1925-2020) (See Q-LEGACY-124, Q-LEGACY-125.)

#### Scenario: Diagnostics have no layout effect
- **WHEN** `*iroute parms` is executed
- **THEN** the parameters are printed and the layout is unchanged

#### Scenario: Derived route values in parms with magic-compat on
- **GIVEN** `magic-compat` ON and a technology just loaded
- **WHEN** `*iroute parms` is executed before and after a route
- **THEN** each route type shows `effWidth = 0` before the route and its derived effective width after it, as Magic

#### Scenario: Derived route values in parms with magic-compat off
- **GIVEN** `magic-compat` OFF and a technology just loaded
- **WHEN** `*iroute parms` is executed before any route
- **THEN** each route type shows its derived effective width and bloats

#### Scenario: Estimates after a route with magic-compat on
- **GIVEN** `magic-compat` ON and a route just made
- **WHEN** `*mzroute dumpEstimates` is executed with a box
- **THEN** `No estimate plane!` and `(Must ``:*ir deb noclean true'' and do a route first.)` are printed, as Magic

#### Scenario: Estimates kept by noclean with magic-compat off
- **GIVEN** `magic-compat` OFF, `*iroute debug noclean true`, and a route just made
- **WHEN** `*mzroute dumpEstimates` is executed with a box
- **THEN** the estimate tiles under the box are printed, numbered in hexadecimal without `0x` (`tile 1` … `tile 9`, `tile a`, ...); after `*iroute debug noclean false` and another route `No estimate plane!` is printed again

### Requirement: Derived irouter style
With `magic-compat` OFF and no style named `irouter` in the technology's `mzrouter` section, Hefesto SHALL derive one when the technology is loaded or the grid is rescaled:
- route layers: the types named by the `routing` lines of the technology's `lef` section, in order, the first line lowest; at even positions (0, 2, …) hCost 32 and vCost 64, at odd positions hCost 64 and vCost 32; jogCost 256, hintCost 1, overCost 1; all active;
- route contacts: the types named by the `cut` lines of the `lef` section whose two residue types are both derived route layers, in order, cost 1024, active;
- widths, lengths and spacings: derived from DRC exactly as for a written style (capability `router-maze`, "Width and spacing derivation from DRC");
- search window: the default window rate and width (500 and 10000) multiplied by the smallest positive pitch (width + own spacing) of the active route layers divided by 6, the pitch of scmos's `irouter` style whose costs the derived style copies, rounded to the nearest integer and at least 1 (Q-LEGACY-147); for sky130A (metal1 pitch 56) the factor is 9, rate 4500 and width 90000. The pitch is summed without overflow: a width saturated at the largest int by a rescale still gives its own factor. The factor is recomputed whenever the style is derived again (technology load, grid rescale); a written `irouter` style keeps Magic's defaults;
- every other parameter: the style defaults (capability `router-maze`, "Style defaults and lookup").

A technology with no `routing` line gets no derived style and keeps the missing-style error. The first `iroute` of a session that uses the derived style prints, once, `Using the irouter style derived from the technology's lef section.` (suppressed at verbosity 0). `saveParameters` writes the derived style's parameters like any other; sourcing that file in a session with `magic-compat` ON fails with the missing-style error. A style named `irouter` in the technology always takes precedence.

Compatibility: native

(Hefesto decisions: docs/decisions/cross-cutting.md#X-2, docs/decisions/product.md#P-13) (See Q-LEGACY-37, Q-LEGACY-147.)

#### Scenario: Derived window at the technology's pitch
- **GIVEN** a technology whose derived `irouter` style has metal1 width 3 and spacing 3, and `magic-compat` OFF
- **WHEN** the style is derived, and again after `scalegrid 1 10`
- **THEN** `iroute search` shows rate 500 and width 10000 first, then rate 5000 and width 100000; a written `irouter` style keeps 500 and 10000 after the rescale

#### Scenario: Derived window with a width near the int limit
- **GIVEN** a derived style whose only active route layer has width 2147483645 and spacing 10
- **WHEN** the window factor is computed
- **THEN** it is (2147483655 + 3) / 6, not 1 from an overflowed, negative pitch

#### Scenario: Agent route with the derived window
- **GIVEN** the `agent-route` workload of route-bench (sky130A `block`, labels 200 µm apart, derived style, `magic-compat` OFF)
- **WHEN** the route runs at verbosity 2
- **THEN** it ends with `Done Routing.` after about 350 blooms (about 3000 with Magic's default window) and a search-memory peak under 256 MiB

#### Scenario: sky130A with magic-compat off
- **GIVEN** the sky130A technology, whose `mzrouter` section is empty, and `magic-compat` OFF
- **WHEN** `iroute layers` is run
- **THEN** the table lists li, metal1 to metal5 and the `lef` section's remaining routing types in that order, metal1 with hCost 64 and vCost 32, and widths equal to the DRC minimum widths

#### Scenario: sky130A with magic-compat on
- **GIVEN** the sky130A technology and `magic-compat` ON
- **WHEN** `iroute layers` is run
- **THEN** `Need irouter style in mzrouter section of technology file to use irouter.` is reported

### Requirement: Route timeout
`iroute route -timeout <n>` SHALL end the search after n seconds of wall-clock time as an interrupt does (the results of requirement "Route results" for an interrupt). The deadline SHALL belong to the one command: it is removed when the command ends on any path, including an option error after `-timeout` (Magic leaves its timer armed there; see Q-LEGACY-41), so no later command is interrupted by it. Only this leak is fixed: `-timeout` keeps Magic's syntax, messages and wall-clock meaning, and no other work budget is added. Golden cases and tests whose result would otherwise depend on the clock set `iroute wizard bloomLimit <n>` (in Magic and in Hefesto alike), whose stop is deterministic (capability `router-maze`, "Maze router engine interface"); `mazeroute` keeps Magic's `-timeout 3`, and its golden case (SCRIPT-AUX-02) routes so little that the deadline is never reached.

Compatibility: behavioral

(Magic ref: irouter/irCommand.c:1664-1678, irouter/irCommand.c:1695, irouter/irCommand.c:1721-1725, utils/signals.c:124-199) (See Q-LEGACY-41.)

#### Scenario: Option error after a timeout
- **GIVEN** `iroute route -timeout 1 -foo`
- **WHEN** it is executed and a 5-second `drc check` of a large cell is run next
- **THEN** `Bad option to 'iroute route':  '-foo'` is reported and the DRC check is not interrupted

### Requirement: iroute behaviour with magic-compat off
With `magic-compat` OFF, `iroute` SHALL differ from Magic in exactly these points; with it ON, each is as the other requirements of this capability state:
- **Already routed (Q-LEGACY-42, Q-LEGACY-127).** When the start already connects to the destination, `Already routed.` is printed as information instead of the errors `Zero length route!` and `Route Failed.`; the scripting result is `Route already routed` in both settings.
- **Saved spacings (Q-LEGACY-43).** `saveParameters` writes each spacing value with the `i` suffix (internal units), e.g. `:iroute spacings metal2 metal2 4i`, so the file restores the same spacings under any `units` setting and after `scalegrid`.
- **Coordinates (Q-LEGACY-45, Q-LEGACY-126).** `-spoint` and `-drect` take a word only when the standard coordinate parser reads all of it (unit suffixes and expressions that start with a number included). With `magic-compat` ON the word must pass Magic's StrIsNumeric (strtod reads a number at its start, so `1um` passes, LEG-MZ-24) and is then read by cmdParseCoord, which takes what it cannot parse as 0 with its warning. The `-drect` rectangle is normalised in both settings (Q-LEGACY-123).
- **Sourcing saved files (Q-LEGACY-44, compat, verified by LEG-MZ-11).** A sourced Tcl script line whose command word has one leading `:` (`:iroute verbosity 0`) runs the command without it (`ui::source_line_prefix`, called by the scripting layer's `unknown` handler only while a script is being sourced); with `magic-compat` ON the line fails with `invalid command name ":iroute"`, as Magic's Tcl `source`. The interactive console's own `:` stripping is unchanged.

Compatibility: native

(Hefesto decision: docs/decisions/cross-cutting.md#X-2) (See Q-LEGACY-42, Q-LEGACY-43, Q-LEGACY-44, Q-LEGACY-45, Q-LEGACY-126, Q-LEGACY-127.)

#### Scenario: Suffixed coordinates in both settings
- **GIVEN** an `irouter` style
- **WHEN** `iroute route -spoint 4i 4i -drect 104i 4i 100i 0i` is executed
- **THEN** in both settings the route starts at (4, 4) and ends in the rectangle (100, 0)-(104, 4) (Magic's StrIsNumeric reads the number before the suffix, LEG-MZ-24); a word that does not start with a number (`x`, `(2+3)`) is reported as `Nonnumeric coordinate` with `magic-compat` ON

#### Scenario: Saved spacings after scalegrid with magic-compat off
- **GIVEN** `magic-compat` OFF, `scalegrid 1 2`, and a metal2-to-metal2 spacing of 8 internal units
- **WHEN** `iroute saveParameters p.ir` is run, the technology is reloaded with the same grid, and `source p.ir` is executed
- **THEN** `iroute spacings metal2 metal2` prints `	8`

#### Scenario: Saved spacings with magic-compat on
- **GIVEN** `magic-compat` ON and a metal2-to-metal2 spacing of 4 internal units
- **WHEN** `iroute saveParameters p.ir` is run
- **THEN** the file contains the line `:iroute spacings metal2 metal2 4`, the bare integer, as Magic; with `magic-compat` OFF the line is `:iroute spacings metal2 metal2 4i`

#### Scenario: Already routed with magic-compat off
- **GIVEN** `magic-compat` OFF, verbosity 1, and a start point on material already connected to the destination
- **WHEN** `iroute route -slabel a -dlabel b` is executed
- **THEN** `Already routed.` is printed as information, nothing is painted, and the scripting result is `Route already routed`

#### Scenario: Already routed with magic-compat on
- **GIVEN** `magic-compat` ON and the same layout
- **WHEN** `iroute route -slabel a -dlabel b` is executed
- **THEN** the error `Route Failed.` is reported, as Magic, nothing is painted, and the scripting result is `Route already routed`

#### Scenario: Sourcing a saved file with magic-compat off
- **GIVEN** `magic-compat` OFF and a file written by `iroute saveParameters p.ir`
- **WHEN** `source p.ir` is executed in a Tcl session
- **THEN** every `:iroute` line is run and the parameters are restored

#### Scenario: Sourcing a saved file with magic-compat on
- **GIVEN** `magic-compat` ON and a file written by `iroute saveParameters p.ir`
- **WHEN** the technology is reloaded and `source p.ir` is executed in a Tcl session
- **THEN** `source` fails with `invalid command name ":iroute"` and the reloaded values stay, as LEG-MZ-11 records
