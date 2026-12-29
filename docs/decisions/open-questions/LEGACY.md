# Open Questions — LEGACY area

Area LEGACY covers the routers (`router-channel`, `router-gate-array`, `router-maze`, `router-maze-iroute`, `router-net2ir`), plowing (`plow`), the wiring tool (`wiring-tool`), netlists (`netlist-window`), simulator interface and node naming (`irsim-interface`), and the informative `scheme-interpreter` and `openaccess` capabilities.

On 2026-12-03 the user removed `router-channel`, `router-gate-array`, `router-net2ir`, `netlist-window`, `irsim-interface`, `scheme-interpreter` and `openaccess` from scope (Q-LEGACY-149). Their entries are kept, as this file is append-only; those that concern only removed capabilities carry a `Moot:` line.

Each entry records a Magic behavior (at commit fc5daa9e) that looks accidental, undocumented, or host-specific. The Hefesto team decides whether to replicate or fix it. IDs are stable; gaps in numbering are intentional (ranges are reserved per sub-area: 1–19 channel router, 20–29 gate-array/net2ir, 30–49 maze router, 50–69 plow/wiring, 70–89 netlist/simulator).

### Q-LEGACY-1: Channel decomposition marks bottom edges using the area top
- Kind: bug
- Magic behavior: When initializing boundary flags, a space tile's bottom edge is marked as a channel boundary only if the tile's BOTTOM equals the routing area's TOP (never true inside the area), so bottom edges on the routing-area boundary are not pre-marked.
- Evidence: router/rtrDcmpose.c:516-521 (`if (BOTTOM(tile) == area->r_ytop)`)
- Options: replicate (needed for identical channel sets) | fix (compare with r_ybot)
- Recommendation: replicate for `route` compatibility; the router is legacy and golden comparisons depend on it.
- Moot: capability removed 2026-12-03 (Q-LEGACY-149).

### Q-LEGACY-2: Vertical split copies NE flag into SE slot
- Kind: bug
- Magic behavior: When a space tile is split at a corner x, the new tile's SE flag is set from the old tile, but when the old SE flag is clear the code clears the NE flag of the new tile instead of SE.
- Evidence: router/rtrDcmpose.c:735-738
- Options: replicate | fix (clear SE)
- Recommendation: replicate; affects only decomposition tie cases.
- Moot: capability removed 2026-12-03 (Q-LEGACY-149).

### Q-LEGACY-3: Obstacle map uses grid-up for columns but grid-down for rows
- Kind: quirk
- Magic behavior: The last blocked column is computed with gridUp(xtop + sepUp - 1) while the last blocked row uses gridDown(ytop + sepUp - 1); obstacles are thus treated asymmetrically in x and y.
- Evidence: router/rtrChannel.c:470-485
- Options: replicate | fix (use gridDown for both)
- Recommendation: replicate.
- Moot: capability removed 2026-12-03 (Q-LEGACY-149).

### Q-LEGACY-4: Hazard marking over horizontal obstacle covers only rows bot-1..bot+1
- Kind: bug
- Magic behavior: For left/right hazards the obstacle body is flagged on rows rb-1..rb+1 instead of rb-1..rt+1 (the vertical case uses the full range).
- Evidence: router/rtrHazards.c:520-523
- Options: replicate | fix (use rt+1)
- Recommendation: replicate (changes routing results).
- Moot: capability removed 2026-12-03 (Q-LEGACY-149).

### Q-LEGACY-5: Stem tip search tests the upper candidate with >= instead of <=
- Kind: bug
- Magic behavior: While searching alternate stem tips, the upper candidate is tried only when its coordinate is >= stem_hi (instead of <=), so candidates above the start are effectively skipped until the range is exceeded, and the loop can test one point beyond the range.
- Evidence: router/rtrStem.c:395-400
- Options: replicate | fix
- Recommendation: replicate for identical routes; document as a known Magic defect.
- Moot: capability removed 2026-12-03 (Q-LEGACY-149).

### Q-LEGACY-6: Net ordering ties depend on heap implementation
- Kind: ambiguity
- Status: approved 2026-11-25 (m10-plot-route decision table, `docs/decisions/m10-plot-route-decision-table.md`; approved by the user with the recommended option)
- Magic behavior: Nets are ordered by bounding box half-perimeter via a binary heap; equal keys come out in an order determined by Magic's heap algorithm, not by netlist order.
- Evidence: utils/netlist.c:306-341, utils/heap.c
- Options: replicate Magic's heap exactly | define stable order (netlist order on ties)
- Recommendation: replicate Magic's heap (sift-up/down) to keep golden results; record in implementation notes.
- Resolution: replicate — Hefesto ports Magic's binary heap (`utils/heap.c`: sift-up, sift-down and its lazy ordering), so equal keys come out in Magic's order in both modes; the maze router's heaps use it (`router-maze` "Heap ordering"; approved 2026-11-25).
- Moot: capability removed 2026-12-03 (Q-LEGACY-149).

### Q-LEGACY-7: Global router penalties scaled only once per session
- Kind: quirk
- Magic behavior: Penalty constants are multiplied by the grid spacing the first time global routing runs; later technology reloads or grid changes do not rescale them.
- Evidence: grouter/grouteCrss.c:780-795
- Options: replicate | fix (scale per route)
- Recommendation: fix (compute penalties from current G each run); difference only visible after a tech reload in the same session.
- Moot: capability removed 2026-12-03 (Q-LEGACY-149).

### Q-LEGACY-8: Greedy router column-contact skip condition precedence
- Kind: quirk
- Magic behavior: When trying a vertical run, a track needing a column contact is skipped if NOT (near end and wanted by the net) OR (source ends and nothing found yet) — the second clause makes "source ends" a reason to skip rather than an exception, contrary to the comment.
- Evidence: gcr/gcrUnsplit.c:575-579
- Options: replicate | fix to match the comment
- Recommendation: replicate.
- Moot: capability removed 2026-12-03 (Q-LEGACY-149).

### Q-LEGACY-20: garoute continues routing when the netlist has no nets
- Kind: quirk
- Magic behavior: When the netlist builds zero nets, `No nets to route.` is printed but the caller only aborts on a negative count, so channel initialization and an (empty) routing pass still run and channels are cleared.
- Evidence: garouter/gaMain.c:218-221, garouter/gaMain.c:440-447
- Options: replicate | fix (abort with "Couldn't route at all.")
- Recommendation: fix; observable difference is only that channel definitions are consumed.
- Moot: capability removed 2026-12-03 (Q-LEGACY-149).

### Q-LEGACY-21: Simple-stem terminal-contact check overwritten
- Kind: bug
- Magic behavior: The terminal-contact clearance flag is assigned from the layer-1 check and then unconditionally overwritten by the layer-2 check when the terminal connects to neither routing layer; when the terminal is a contact (connects to both) the flag is never assigned (uninitialized).
- Evidence: garouter/gaSimple.c:455-468
- Options: replicate (AND of checks performed last) | fix (logical AND of both checks; false when unassigned)
- Recommendation: fix to AND of both checks and treat unassigned as "not OK"; document possible routing differences.
- Resolution: fix — compute the terminal-contact clearance flag as the AND of both layer checks and treat an unassigned flag as "not OK", instead of reading an uninitialised value (X-2 tier 1, 2026-11-07).
- Moot: capability removed 2026-12-03 (Q-LEGACY-149).

### Q-LEGACY-22: Channel type keyword matched by first character only
- Kind: quirk
- Magic behavior: `garoute channel ... horse` is accepted as `h`; any word starting with h or v selects a river channel.
- Evidence: router/rtrCmd.c:340-350, router/rtrCmd.c:378-386
- Options: replicate | fix (require h/v or unique prefix of hriver/vriver)
- Recommendation: replicate (harmless, keeps scripts working).
- Moot: capability removed 2026-12-03 (Q-LEGACY-149).

### Q-LEGACY-24: net2ir leaves an unterminated command for a net with one located terminal
- Kind: bug
- Magic behavior: If only the first terminal of a net is located, `:iroute route -slayers ... -sPoint x y ` is written without a newline and the next net's command is appended to the same line.
- Evidence: net2ir/net2ir.c:150-175
- Options: replicate | fix (suppress or terminate the fragment)
- Recommendation: fix (emit nothing for nets with fewer than two located terminals) and warn.
- Moot: capability removed 2026-12-03 (Q-LEGACY-149).

### Q-LEGACY-25: net2ir treats comment lines as terminal names
- Kind: quirk
- Magic behavior: Lines starting with `#` (comments in .net files) are looked up as terminals, producing `No location for terminal #...` diagnostics.
- Evidence: net2ir/net2ir.c:136-150
- Options: replicate | fix (skip comment lines as the netlist reader does)
- Recommendation: fix.
- Moot: capability removed 2026-12-03 (Q-LEGACY-149).

### Q-LEGACY-30: Fence semantics differ from documentation
- Kind: doc-mismatch
- Magic behavior: The route is confined to the same side of fence paint as the first start point (inside if the start is inside fence paint); the command reference says the fence is a boundary "inside of which Magic will not route".
- Evidence: mzrouter/mzMain.c:580-610, doc/html/iroute.html
- Options: replicate code | follow doc
- Recommendation: replicate code behavior; correct the Hefesto documentation.
- Resolution: n/a — spec follows Magic's code; documentation is wrong (X-2 tier 3, 2026-11-07).

### Q-LEGACY-31: Malformed mzrouter contact line leaves a half-registered contact
- Kind: bug
- Status: approved 2026-11-25 (m10-plot-route decision table, `docs/decisions/m10-plot-route-decision-table.md`; approved by the user with the recommended option)
- Magic behavior: A `contact` line whose second layer or cost is invalid has already been added to the first layer's contact list (and the route-type list) before the error, so a partially defined contact can be used by the search.
- Evidence: mzrouter/mzTech.c:725-790
- Options: replicate | fix (validate all fields before registering)
- Recommendation: fix; report the error and ignore the whole line.
- Resolution: fix — every `mzrouter` statement, `contact` included, is validated in full before anything is registered; a failing statement reports Magic's message and defines nothing, in both `magic-compat` settings (X-2 tier 1, with Q-LEGACY-39; approved 2026-11-25).

### Q-LEGACY-32: Maze penalty stored with 0.5 resolution
- Kind: quirk
- Status: approved 2026-11-25 (m10-plot-route decision table, `docs/decisions/m10-plot-route-decision-table.md`; approved by the user with the recommended option)
- Magic behavior: The penalty factor is stored as integer mantissa with exponent 1, i.e. floor(p*2)/2; `search ... 1.3` yields 1.0.
- Evidence: mzrouter/mzTech.c:640-660, irouter/irCommand.c:620-655, mzrouter/mzInternal.h:67-68
- Options: replicate | fix (store as double)
- Recommendation: replicate (affects search order and therefore routes).
- Resolution: replicate — the penalty is stored as the mantissa floor(p × 2) with exponent 1 (0.5 resolution) in both modes, because it decides the search order (approved 2026-11-25).

### Q-LEGACY-33: mzrouter `width` statement is overridden by DRC-derived width
- Kind: quirk
- Status: approved 2026-11-25 (m10-plot-route decision table, `docs/decisions/m10-plot-route-decision-table.md`; approved by the user with the recommended option)
- Magic behavior: Widths/lengths from `width` lines are overwritten when widths are re-derived from DRC rules after the tech file is read, so the statement has no lasting effect.
- Evidence: mzrouter/mzTech.c:150-170, mzrouter/mzTech.c:660-710
- Options: replicate | fix (explicit width overrides DRC like explicit spacing)
- Recommendation: fix with an explicit-override rule, but log a compatibility note; existing PDKs rarely use `width`.
- Resolution: compat — with `magic-compat` ON the DRC-derived width and length replace a `width` statement's values, as in Magic; with it OFF an explicit `width` statement overrides the derived values, as an explicit `spacing` does (J5; branch point `route::tech::apply_width_statements`; approved 2026-11-25).

### Q-LEGACY-34: Documented `iroute route node_name` and `expandDests` do not exist
- Kind: doc-mismatch
- Magic behavior: The command reference documents `iroute route node_name...` and a wizard parameter `expandDests`; the implementation only accepts option flags and names the parameter `expandEndpoints`; the reference also omits the `length` and `overCost` parameters.
- Evidence: doc/html/iroute.html, irouter/irCommand.c:1445-1460, irouter/irCommand.c:2240-2252
- Options: replicate code | add aliases
- Recommendation: replicate code; optionally accept `expandDests` as an alias.
- Resolution: n/a — spec follows Magic's code; documentation is wrong (X-2 tier 3, 2026-11-07).

### Q-LEGACY-35: Spacing listings include undefined type slots
- Kind: bug
- Magic behavior: Spacings are derived for every type index up to the maximum type count; unused indexes get spacing 0, so `iroute spacings` and `saveParameters` print entries for them with a null type name (`(null)` on common C libraries).
- Evidence: mzrouter/mzTech.c:180-186, irouter/irCommand.c:1890-1900, irouter/irCommand.c:2420-2432
- Options: replicate | fix (only defined types)
- Recommendation: fix; emit only defined tile types.
- Resolution: fix — emit spacing entries only for defined tile types, instead of passing a null type name to the output (X-2 tier 1, 2026-11-07).

### Q-LEGACY-36: Displaying a boolean parameter reports an error
- Kind: bug
- Magic behavior: The boolean parameter helper reports `Unrecognized boolean value: "(null)"` whenever it is called only to display a value (no new value), e.g. in `iroute layers`, `iroute wizard estimate` and `saveParameters`.
- Evidence: utils/set.c (SetNoisyBool: result initialised to -2 and checked even when no value given)
- Options: replicate | fix
- Recommendation: fix (suppress the message when no value was supplied).
- Resolution: fix — print no error when the boolean helper is called only to display a value, instead of formatting a null value (X-2 tier 1, 2026-11-07).

### Q-LEGACY-37: The supported PDKs have no `irouter` style
- Kind: platform
- Status: approved 2026-11-25 (raised 2026-11-24 by the m10-plot-route plan, `docs/decisions/m10-plot-route-decision-table.md`; approved by the user with the recommended option)
- Magic behavior: `iroute` needs a maze-router style named `irouter`. The Magic technology files of sky130A, gf180mcuD and ihp-sg13g2 at the pinned commits all have an empty `mzrouter` section, so every `iroute` and every `mazeroute` reports "Need irouter style in mzrouter section of technology file to use irouter." on all three PDKs. The M11 agent's routing tools wrap `iroute` (`agent-schematic-driven-layout`), so without a style they cannot route on any supported PDK.
- Evidence: irouter/irMain.c:136-160 (IRAfterTech, `MZFindStyle("irouter")`), irouter/irCommand.c:2580-2585; sky130A.tech:704-705, gf180mcuD.tech (empty `mzrouter … end`), ihp-sg13g2.tech:643
- Options: (a) none: both modes report Magic's error, and users or PDKs add a style | (b) native only: with `magic-compat` OFF and no `irouter` style, Hefesto derives one from the technology; with it ON Magic's error | (c) Hefesto ships a hand-written `mzrouter` overlay per PDK, read in both modes | (d) the derived style of (b) in both modes
- Recommendation: (b). With `magic-compat` OFF and no style named `irouter`, Hefesto derives one when the technology is loaded: route layers are the types of the `lef` section's `routing` lines in order (bottom first), each active with hCost/vCost 32/64 on even positions and 64/32 on odd ones (scmos's `irouter` costs), jogCost 256, hintCost 1, overCost 1; contacts are the types of the `cut` lines whose two residues are both derived route layers, cost 1024; widths and spacings come from DRC exactly as for a written style (`router-maze` "Width and spacing derivation from DRC"). A technology with fewer than one `routing` line gets no style and keeps Magic's error. The first `iroute` of a session prints `ROUTE-STYLE-001` naming the derived style once. With `magic-compat` ON nothing is derived (golden behaviour on the PDKs is Magic's error). A style named `irouter` in the technology always wins. This makes `iroute` work on all three PDKs for the agent (whose scratch sessions run with `magic-compat` OFF unless the user chooses otherwise) without data that has to track PDK releases.
- Resolution: platform — option (b): with `magic-compat` OFF and no style named `irouter`, Hefesto derives one from the technology's `lef` section (`routing` lines as route layers with scmos's alternating 32/64 costs, `cut` lines whose two residues are both route layers as contacts, widths and spacings from DRC); with it ON nothing is derived and Magic's missing-style error stands; a technology `irouter` style always wins (J2; approved 2026-11-25).

### Q-LEGACY-38: Start points on both sides of a fence leave undo disabled
- Kind: bug
- Status: approved 2026-11-25 (raised 2026-11-24 by the m10-plot-route plan, `docs/decisions/m10-plot-route-decision-table.md`; approved by the user with the recommended option)
- Magic behavior: `MZAddStart` disables undo while it registers a start, and on the path that prints "Start points on both sides of fence. Arbitrarily choosing those %s fence." it returns without re-enabling it. Undo disabling is a counter, so undo stays off for the rest of the session: every later edit is unrecorded.
- Evidence: mzrouter/mzMain.c:590-620 (the early return at 609-615), utils/undo.c:409-436 (UndoDisable/UndoEnable count)
- Options: replicate | fix (re-enable undo on every path)
- Recommendation: fix in both modes (X-2 tier 1: corrupted editor state). The message and the start choice are Magic's; undo is restored on every path, including errors and cancellation. A unit test routes across a fence and then undoes an unrelated edit.
- Resolution: fix — undo recording is restored on every path out of start registration and out of the route (the start-points-on-both-sides-of-a-fence case, errors and cancellation), in both modes; the message and the start choice stay Magic's, and LEG-MZ-29 is a documented deviation (X-2 tier 1; approved 2026-11-25).

### Q-LEGACY-39: Malformed `mzrouter` statements leave half-built route types
- Kind: bug
- Status: approved 2026-11-25 (raised 2026-11-24 by the m10-plot-route plan, `docs/decisions/m10-plot-route-decision-table.md`; approved by the user with the recommended option)
- Magic behavior: (1) a bare `style` line copies `argv[1]`, which is NULL. (2) A `layer` line that fails a check after its route type was created (a duplicate plane, a type on two planes, a non-positive cost) leaves the half-filled route layer in the style's route-type list, as Q-LEGACY-31 describes for `contact`. (3) Copying a style for `iroute` (`MZCopyParms`) keeps a pointer it cannot translate shared with the original, so the copy can reach freed memory after a reload.
- Evidence: mzrouter/mzTech.c:418 (bare `style`), :586-740 (`layer` checks after `mzInitRouteType`), :1136-1215 (`contact`), mzrouter/mzMain.c:243-251 (`ADDR_TBL` keeps untranslated pointers), mzrouter/mzStart.c:337-355 (dereference of the other layer)
- Options: replicate (not possible: crashes) | fix (validate the whole line before registering anything)
- Recommendation: fix in both modes (X-2 tier 1), together with Q-LEGACY-31. Every `mzrouter` statement is validated in full before anything is registered; a failing statement reports Magic's message and is ignored whole. A bare `style` reports `"style" lines need a style name` and the lines up to the next `style` are skipped. Hefesto's styles are values, so copying one shares nothing.
- Resolution: fix — every `mzrouter` statement is validated in full before it takes effect, a bare `style` reports `"style" lines need a style name` and the lines up to the next `style` are skipped, and styles are values so a copy shares nothing, in both modes (X-2 tier 1, with Q-LEGACY-31; approved 2026-11-25).

### Q-LEGACY-40: Choosing among several endpoint nodes when the session cannot ask
- Kind: bug
- Status: approved 2026-11-25 as a conditional verify rule (raised 2026-11-24 by the m10-plot-route plan, `docs/decisions/m10-plot-route-decision-table.md`, design D19; approved by the user with the recommended option); the `Verified` line is added by task 2.7 from the LEG-MZ-28 capture
- Magic behavior: when several route layers or contacts touch the start point (or a destination point), `irChooseEndPtLayers` prints "Multiple nodes present at %s point:" and asks "Connect to %s? [yes] " for each candidate with `TxGetLine`; an empty answer is yes and the last candidate is taken without asking. In a batch run there is no console line to read, so the command blocks or reads whatever stdin holds. An agent session has no console at all.
- Evidence: irouter/irRoute.c:918-1192 (the prompts at 1114 and 1154)
- Options: replicate (block or read stdin) | fix (when the session cannot ask, take the default answer)
- Recommendation: fix in both modes (X-2 tier 1: a hang). A session that can ask (the desktop console, an interactive terminal) prompts as Magic does. A session that cannot ask (a script host, `-dnull` batch, an agent scratch session) prints the same lines and takes the empty answer, yes, so the first candidate is connected, as Q-SCRIPT-48 treats confirmations that cannot be asked. LEG-MZ-28 captures Magic in batch with stdin at end of file, under a `timeout -s KILL 120` guard so a blocked Magic cannot stall the capture job. If Magic also takes the first candidate there, this row is replicate; if it connects another candidate, fails, or hangs (killed by the guard, exit status 137), the fix stands as written.
- Resolution: verify — conditional on LEG-MZ-28 (a batch run with stdin at end of file, under `timeout -s KILL 120`): if Magic connects the first candidate, replicate (a session that cannot ask takes the empty answer, so the first candidate, in both modes); if Magic connects another candidate, if the command fails, or if Magic hangs and the guard kills it (exit status 137), fix in both modes as recommended: a session that cannot ask prints the same prompt lines, takes the empty answer (the first candidate) and never waits for input. A session that can ask prompts as Magic in every branch; an outcome no branch covers goes back to the user before G1-ROUTE (approved 2026-11-25).
- Verified 2026-11-26: LEG-MZ-28, golden-capture run 45817717718 (Magic 8.3.694 @ fc5daa9e, `-dnull`, standard input at end of file, under `timeout -s KILL 120`): exit status 0, no hang. Magic printed `Multiple nodes present at start point:  metal2  metal1` and `Connect to metal2? [yes] `, took the empty answer, printed `Done Routing.` and the Tcl result `Route success`; the collected routed.mag starts the route on metal2 (the first candidate) with an m2contact down to metal1 B. Branch taken: Magic connects the first candidate, so the row is replicate — a session that cannot ask takes the empty answer (the first candidate) in both modes.

### Q-LEGACY-41: `iroute route -timeout` uses wall-clock time and can stay armed
- Kind: bug
- Status: approved 2026-11-25 (raised 2026-11-24 by the m10-plot-route plan, `docs/decisions/m10-plot-route-decision-table.md`; approved by the user with the recommended option)
- Magic behavior: `-timeout n` arms a SIGALRM timer of n seconds that interrupts the search, which then ends as "best before interrupt" or "interrupted". A parse error after `-timeout` jumps past the code that clears the timer, so a later command can be interrupted by it. The result of a timed route depends on machine speed, so `mazeroute` (which always passes `-timeout 3`) can route differently on different machines.
- Evidence: irouter/irCommand.c:1683-1696 and the `leaveClean` path, utils/signals.c:145-198, tcltk/mazeroute.tcl:11-33
- Options: replicate | fix the leak only | fix the leak and add a second, interrupt-style work budget to the engine
- Recommendation: fix the leak only, in both modes (X-2 tier 1: an interrupt of an unrelated command). `-timeout` keeps Magic's syntax, messages and meaning: a wall-clock deadline that ends the search like an interrupt; the deadline lives in the route's cancellation token and dies with the command on every path. No new budget is added: Magic already has a deterministic one, the style's `bloomLimit` (`iroute wizard bloomLimit`, irouter/irCommand.c:584-589, :2242), which stops the search quietly once the bloom count exceeds the limit ("Bloom limit (%d) hit." at verbosity ≥ 1) and keeps the cheapest complete path found (result success, else failure; mzrouter/mzSearch.c:208, :409-418, :688-706). The engine honours it as Magic does, the agent sets it in its request's style copy, and golden cases that need a limit run `iroute wizard bloomLimit N` in both Magic and Hefesto. SCRIPT-AUX-02 replays `mazeroute` with Magic's `-timeout 3`; its routes take milliseconds in both tools, so the clock does not decide them.
- Resolution: fix, the timeout leak only — the `-timeout` deadline lives in the command's cancellation token and is removed on every exit path, option errors included, in both modes; `-timeout` keeps Magic's syntax, messages and wall-clock meaning, and no second work budget is added: the style's `bloomLimit` is the deterministic bound (J4; approved 2026-11-25).

### Q-LEGACY-42: An already-routed endpoint prints "Route Failed."
- Kind: bug
- Status: approved 2026-11-25 (raised 2026-11-24 by the m10-plot-route plan, `docs/decisions/m10-plot-route-decision-table.md`; approved by the user with the recommended option)
- Magic behavior: when the start already connects to the destination, `MZRoute` returns no path with the code "already routed"; `irRoute` sees no path and prints "Route Failed." (an error, shown even at verbosity 0), while the script result is "Route already routed".
- Evidence: mzrouter/mzMain.c:724-875 (`MZ_ALREADY_ROUTED`), irouter/irRoute.c:360-470
- Options: replicate | compat (ON as Magic; OFF prints an accurate message)
- Recommendation: compat (standing rule: printed output differs). With `magic-compat` ON, "Route Failed." is printed as Magic; with it OFF, "Already routed." is printed as information (suppressed at verbosity 0). The script result is "Route already routed" in both modes.
- Resolution: compat — with `magic-compat` ON an already-routed endpoint prints the error `Route Failed.`, as Magic; with it OFF it prints `Already routed.` as information (suppressed at verbosity 0); the script result is `Route already routed` in both settings (branch point `route::iroute::report_already_routed`; approved 2026-11-25).

### Q-LEGACY-43: `saveParameters` writes spacings in internal units that `source` reads as lambda
- Kind: bug
- Status: approved 2026-11-25 (raised 2026-11-24 by the m10-plot-route plan, `docs/decisions/m10-plot-route-decision-table.md`; approved by the user with the recommended option)
- Magic behavior: `iroute saveParameters` writes each spacing as the internal-unit integer, while `iroute spacings` parses values with the standard coordinate parser, which reads a bare number in the current units (lambda by default). After `scalegrid`, or with `units` set to something else, sourcing the file sets different spacings from the ones saved.
- Evidence: irouter/irCommand.c:2420-2432 (write), :1856-2120 (`cmdParseCoord` on read)
- Options: replicate | compat (ON as Magic; OFF write the value with the `i` suffix, so it reads back in internal units under any `units` setting)
- Recommendation: compat (standing rule: the file is a compatibility surface). With `magic-compat` ON the bare integer is written, as Magic; with it OFF the value carries the `i` suffix (`:iroute spacings metal2 metal2 4i`), as `feedback save` does (Q-UI-24). Both read back unchanged in Hefesto when internal units equal lambda.
- Resolution: compat — with `magic-compat` ON `saveParameters` writes each spacing as the bare internal-unit integer, as Magic; with it OFF the value carries the `i` suffix (precedent Q-UI-24) (branch point `route::iroute::format_saved_spacing`; approved 2026-11-25).

### Q-LEGACY-44: Sourcing a `saveParameters` file in a Tcl session
- Kind: ambiguity
- Status: approved 2026-11-25 as a conditional verify rule (raised 2026-11-24 by the m10-plot-route plan, `docs/decisions/m10-plot-route-decision-table.md`, design D19; approved by the user with the recommended option); the `Verified` line is added by task 2.7 from the LEG-MZ-11 capture
- Magic behavior: every command line of the file starts with `:` (`:iroute verbosity 0`). Magic's own command reader strips a leading `:`, so Magic's `source` of the file works; whether a Tcl-level `source` (Magic's Tcl build, Hefesto's scripting layer) accepts a command named `:iroute` is not visible from the C source and was not run.
- Evidence: textio/txCommands.c:1414-1416 (leading `:` stripped), irouter/irCommand.c:2356-2500
- Options: verify (LEG-MZ-11 captures `source p.ir` in Magic's Tcl build)
- Recommendation: verify: if the capture shows the parameters restored, Hefesto's `source` accepts a leading `:` on a command line in both modes (replicate); if Magic's Tcl `source` fails, replicate the failure with `magic-compat` ON and accept the `:` with it OFF (compat). The file content stays Magic's in both cases.
- Resolution: verify — conditional on LEG-MZ-11 (`source p.ir` in Magic's Tcl build): if Magic's Tcl `source` fails on the leading `:` of the `saveParameters` lines, compat — with `magic-compat` ON Hefesto's `source` fails as Magic does, and with it OFF `script::source_line_prefix` accepts the leading `:`; otherwise (Magic restores the parameters) replicate — the leading `:` is accepted in both modes. The file content stays Magic's in every branch (approved 2026-11-25).
- Verified 2026-11-26: LEG-MZ-11, golden-capture run 45817717718 (Magic 8.3.694 @ fc5daa9e, Tcl build, `-dnull`): `source p.ir` returned `1 {invalid command name ":iroute"}` and the following `iroute layers` still showed the reloaded technology's values (metal1 hCost 64, not the saved 7). Branch taken: Magic's Tcl `source` fails on the leading `:`, so the row is compat — with `magic-compat` ON Hefesto's `source` fails the same way, and with it OFF `script::source_line_prefix` accepts the leading `:`.

### Q-LEGACY-45: `iroute route` coordinates reject unit suffixes and `-dRect` is not normalised
- Kind: quirk
- Status: approved 2026-11-25 (raised 2026-11-24 by the m10-plot-route plan, `docs/decisions/m10-plot-route-decision-table.md`; approved by the user with the recommended option; round-3 amendment approved 2026-12-01)
- Magic behavior: each `-sPoint` and `-dRect` value must pass a plain-number test before the coordinate parser sees it, so `10um` or `5i` is rejected ("Nonnumeric coordinate: %s"; the first `-dRect` field says "Non coordinate: %s"), although every other command accepts suffixed coordinates. `-dRect` takes the corners as given, so `-dRect 10 10 0 0` gives an inverted destination rectangle.
- Evidence: irouter/irCommand.c:1580-1650 (`StrIsNumeric` before `cmdParseCoord`), irouter/irRoute.c:629-750
- Options: replicate | compat (ON as Magic; OFF accept every coordinate form and normalise the rectangle)
- Recommendation: compat (standing rule: the command's result differs). With `magic-compat` ON the values are rejected as Magic and the rectangle is used as given; with it OFF any value the standard coordinate parser accepts is taken and `-dRect` is normalised (lower-left, upper-right). The agent's typed wrapper always passes plain internal-unit integers, so it behaves the same in both modes.
- Resolution: compat — with `magic-compat` ON `-sPoint` and `-dRect` values must be plain numbers and the rectangle is used as given, as Magic; with it OFF every coordinate form the standard parser accepts is taken and `-dRect` is normalised (branch point `route::iroute::parse_route_coord`; approved 2026-11-25).
- Amendment (round 3, 2026-12-01; confirmed by the user 2026-12-01): reading Magic's code showed two parts of this row's ON description to be wrong, so the implementation follows Magic instead: `StrIsNumeric` only checks that strtod reads a number at the start of the word, so `1um` or `4i` passes with `magic-compat` ON and `cmdParseCoord` converts the suffix (Q-LEGACY-126, LEG-MZ-24); and `GeoTransRect` orders the `-dRect` corners, so the rectangle is normalised in both modes (Q-LEGACY-123). OFF is unchanged. The user approved this amendment of the approved resolution on 2026-12-01.

### Q-LEGACY-46: `iroute` parameter and message quirks
- Kind: quirk
- Status: approved 2026-11-25 (raised 2026-11-24 by the m10-plot-route plan, `docs/decisions/m10-plot-route-decision-table.md`; approved by the user with the recommended option)
- Magic behavior: (1) values given to `iroute layers`/`contacts` with `*` wrap around the list, then warn. (2) `iroute spacings` stops at a value below −1 but skips other bad values, so a set can apply in part; an odd argument count prints a usage line naming `*iroute spacing`. (3) `iroute layers <type>` reports a non-route type with the contact wording, and the error for an unknown layer says "route layer or contact". (4) `iroute help route` omits `-timeout`. (5) Repeated `-sLayers`/`-dLayers` append duplicates. (6) The comment of `irSetNoisyAutoInt` promises a `(FILE*)1` mode that only the layer and contact setters have. (7) The `-list` option of `layers`/`contacts` is honoured only by the all-types form.
- Evidence: irouter/irCommand.c:795-799 (NEXTVALUE), :1856-2120 (spacings), :1177-1428 (layers), :1072-1130 (help), :1500-1560 (layer lists), :99-196 (irSetNoisyAutoInt)
- Options: replicate | compat | fix
- Recommendation: replicate in both modes. These are Magic's texts and parameter semantics that scripts and saved files depend on; none is a crash or corrupt output, and duplicates in a layer list do not change the route. (6) has no observable effect.
- Resolution: replicate — the seven `iroute` parameter and message quirks are kept as Magic's in both modes (approved 2026-11-25).

### Q-LEGACY-47: The maze-router penalty is unchecked
- Kind: bug
- Status: approved 2026-11-25 (raised 2026-11-24 by the m10-plot-route plan, `docs/decisions/m10-plot-route-decision-table.md`; approved by the user with the recommended option)
- Magic behavior: the penalty is stored as an integer mantissa floor(p × 2) with exponent 1 (Q-LEGACY-32). `iroute wizard penalty` has no range check: a negative penalty makes the adjusted cost grow as paths approach the destination, and a value whose mantissa does not fit in an `int` is an undefined float-to-int conversion. The technology statement `search <rate> <width> <penalty>` rejects negative values ("Bad penalty value") but makes the same unchecked `(int)(value * 2)` conversion for large ones.
- Evidence: irouter/irCommand.c:620-656, mzrouter/mzTech.c:987-1008, mzrouter/mzSearch.c:519-524
- Options: replicate | fix the overflow only | fix both
- Recommendation: fix the overflow in both modes (X-2 tier 1), at both entry points: a value with |p × 2| ≥ 2^31 is rejected with "Penalty value out of range: %s" and the penalty is unchanged (for `search`, the whole statement defines nothing, by the whole-statement validation of Q-LEGACY-31 and -39). Replicate negative values for `wizard penalty` in both modes (they are legal in Magic and only change the search order; the adjusted-cost arithmetic is saturating, Q-LEGACY-90); the `search` statement keeps Magic's rejection of negative values.
- Resolution: fix, for `iroute wizard penalty` and the technology `search` statement — at both entry points a penalty whose mantissa |p × 2| is 2^31 or more is rejected with `Penalty value out of range: %s` and the penalty is unchanged (a `search` statement with it defines nothing), in both modes; negative values stay as Magic: accepted by `wizard penalty`, rejected by `search` (X-2 tier 1; approved 2026-11-25).

### Q-LEGACY-48: Maze search memory is unbounded
- Kind: platform
- Status: approved 2026-11-25 (raised 2026-11-24 by the m10-plot-route plan, `docs/decisions/m10-plot-route-decision-table.md`; approved by the user with the recommended option)
- Magic behavior: the search allocates path records, hash entries and blockage tiles until it finishes or the user interrupts; with `bloomLimit 0` (the default) a long route over a large, congested area can exhaust memory and abort Magic.
- Evidence: mzrouter/mzSearch.c:182-720, mzrouter/mzMain.c:724-875, mzrouter/mzBlock.c
- Options: (a) a memory budget per route that ends the search like an interrupt | (b) no limit, as Magic
- Recommendation: (a), in both modes. A route whose search memory exceeds the budget (setting `router.max-search-memory`, default 1 GiB; 256 MiB on iPadOS) ends as an interrupt does ("Search Interrupted!" with the best complete path, otherwise "Route Interrupted!"), and prints `ROUTE-MZ-002` naming the budget. Golden routes stay far below it.
- Resolution: platform — option (a): a per-route search memory limit, setting `router.max-search-memory` (1 GiB on desktop, 256 MiB on iPadOS), ends the search as an interrupt does and reports `ROUTE-MZ-002`, in both modes (approved 2026-11-25).

### Q-LEGACY-49: The maze helper routes a net with fewer than two pins
- Kind: bug
- Status: approved 2026-11-25 (raised 2026-11-24 by the m10-plot-route plan, `docs/decisions/m10-plot-route-decision-table.md`; approved by the user with the recommended option)
- Magic behavior: the maze helper's Route action (`routenet` in `mazeroute.tcl`) routes each selected net as a chain over its pins. For a net with one pin the chain loop does not run, so the variable that holds the route result is never set, and the next test stops the helper with Tcl's "can't read "rresult": no such variable" (if an earlier net set it, that net's result is reused instead). `scripting-auxiliary-tools` "Netlist maze-routing script" says the helper is reproduced but does not mention this case.
- Evidence: tcltk/mazeroute.tcl:477-541 (the loop at 500-517, the test at 520)
- Options: replicate (stop with the error) | fix (a net with fewer than two pins is left in the unrouted list, with a note in the console, and the next selected net is routed)
- Recommendation: fix in both modes. A Tcl error that aborts the action, or a result carried over from another net, is a defect of the helper with no behaviour to keep. The `mazeroute` command (the golden surface, SCRIPT-AUX-02) is not affected: its chain over one terminal routes nothing, as Magic's. The m10-plot-route change carries the rule as a MODIFIED delta of `scripting-auxiliary-tools` "Netlist maze-routing script", synced only if this row is approved.
- Resolution: fix — in the maze helper, a net with fewer than two pins stays in the unrouted list with a console note and the next selected net is routed, in both modes; the `mazeroute` command is unchanged (approved 2026-11-25).

### Q-LEGACY-50: Plowing of non-Manhattan (split) tiles
- Kind: ambiguity
- Magic behavior: The plow algorithm works on corner-stitched edges and was written before split (diagonal) tiles existed; its handling of split tiles is not specified by Magic and is untested.
- Evidence: plow/PlowMain.c (no split-tile handling), plow/TODO
- Options: replicate whatever Magic does (requires golden capture) | refuse to plow areas with non-Manhattan geometry | treat diagonals by bounding tiles
- Recommendation: capture golden cases first (LEG-PL-08); until then refuse with a clear message.
- Plan recommendation (m12-plowing, 2026-12-25): verify with a conditional rule settled by LEG-PL-08. Until the capture, Hefesto refuses (the safe branch).
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m12-plowing`, `docs/decisions/m12-plowing-decision-table.md`)
- Resolution: verify (conditional rule). If LEG-PL-08 shows Magic finishing with every triangle kept as a triangle of the same shape, moved as a unit, and identical in the three capture runs: replicate in both modes (the engine treats a split tile as Magic does, documented in "Plowing limitations" from the capture). Otherwise (a crash, a triangle lost, squared or reshaped, or runs that differ): fix in both modes (always-fixed class, data loss): a plow or straighten whose working area holds non-Manhattan paint fails with `PLOW-SPLIT-001` and changes nothing; LEG-PL-08 becomes a decided deviation. Until the capture is read, the refusal is implemented. Task 2.6 adds the `Verified` line.
- Verified 2026-12-29: LEG-PL-08, golden-capture runs 52512354879, 52512372696 and 52512390658 (Magic 8.3.694 @ fc5daa9e, `-dnull`; the three identical under the case masks): Magic exits 139 (segmentation fault) in every run on `plow right` over the metal1 triangle painted with `splitpaint ne metal1`; nothing is saved. Branch taken: fix in both modes (always-fixed class): a plow or straighten whose working area holds non-Manhattan paint fails with `PLOW-SPLIT-001` and changes nothing; LEG-PL-08 is a decided deviation (its `deviations.toml` entry names this row).

### Q-LEGACY-51: Initial wiring type is not "none"
- Kind: bug
- Magic behavior: The current wiring type is initialised to the type number just below the first selectable type (an internal DRC type), while the "no wiring material selected" check tests for type 0, so `wire leg` before any `wire type` does not report the error and attempts to paint that internal type.
- Evidence: wiring/wireOps.c:48, wiring/wireOps.c:328, wiring/wireOps.c:574, database/database.h.in:130-136
- Options: replicate | fix (initialise to "none" and report the error)
- Recommendation: fix.
- Resolution: fix — evidence corrected (the initialiser is wiring/wireOps.c:48, `TT_SELECTBASE-1` = 5 = `TT_ERROR_PS`, and the type-0 checks are at wiring/wireOps.c:328 and :574), so before any `wire type` Magic tries to paint a DRC error type into the edit cell, a meaningless result that no script can rely on; Hefesto starts with no wiring type and reports `no wiring material selected` (verified against wiring/wireOps.c:WireAddLeg on 2026-11-09; approved 2026-11-09).

### Q-LEGACY-52: Wiring operations dereference a missing window
- Kind: bug
- Magic behavior: After painting a leg or contact, the code looks up a window showing the edit cell's root and dereferences it without checking for NULL (crash when no such window exists, e.g. headless scripting).
- Evidence: wiring/wireOps.c:385-392, wiring/wireOps.c:845-850
- Options: replicate (crash) | fix (skip selection when no window)
- Recommendation: fix; also required for headless/iPadOS operation.
- Resolution: fix — skip the redisplay when no window shows the edit cell's root, instead of dereferencing a missing window (X-2 tier 1, 2026-11-07).

### Q-LEGACY-53: wire segment usage message lists coordinates in the wrong order
- Kind: doc-mismatch
- Magic behavior: The usage message says `x1 x2 y1 y2` but the arguments are parsed as `x1 y1 x2 y2 ...`.
- Evidence: commands/CmdTZ.c:2036-2037 (usage text), commands/CmdTZ.c:1718 (help table, correct order)
- Options: replicate text | fix text
- Recommendation: fix the message (informative text).
- Resolution: fix — evidence corrected (the usage text is at commands/CmdTZ.c:2036-2037; the `wire help` table at commands/CmdTZ.c:1718 already says `x1 y1 x2 y2`), and the message is informative text that no script parses (verified against commands/CmdTZ.c:CmdWire on 2026-11-09; approved 2026-11-09).

### Q-LEGACY-54: The maze helper's parameter window cannot open
- Kind: bug
- Status: approved 2026-11-25 (raised 2026-11-24 by the m10-plot-route plan, `docs/decisions/m10-plot-route-decision-table.md`; approved by the user with the recommended option)
- Magic behavior: the maze helper's Params button runs `genmazeparams`, which fills each route-layer row from `$contact`, a variable not yet set in that loop (Tcl error), and creates its Active cells with `checkbox`, which is not a Tk widget (`checkbutton` is). The window therefore fails before it shows anything, and it has no apply action even if it opened. `scripting-auxiliary-tools` "Netlist maze-routing script" lists the helper's lists and actions but not this window.
- Evidence: tcltk/mazeroute.tcl:65 (the button), :101-145 (`genmazeparams`: `$contact` at 129, `checkbox` at 127 and 140)
- Options: (a) not provided: the helper has no Params button; the route parameters stay reachable through `iroute layers`, `iroute contacts`, `iroute spacings` and `iroute wizard` | (b) a working parameter panel showing `iroute layers -list` and `iroute contacts -list` and applying edits through those commands
- Recommendation: (a). Magic's window never worked, so there is no behaviour to reproduce, and a new parameter editor is native UI that belongs with the M11 routing UI if it is wanted. The m10-plot-route delta of "Netlist maze-routing script" states that the helper has no parameter window.
- Resolution: other — option (a): the maze helper has no parameter window; route parameters stay on `iroute layers`, `iroute contacts`, `iroute spacings` and `iroute wizard` (approved 2026-11-25).

### Q-LEGACY-70: Netlist write order depends on platform word size and char signedness
- Kind: quirk
- Magic behavior: Net and terminal order in written `.net` files (and the routers' net order) follows Magic's string hash table, whose hash uses `unsigned long` arithmetic (64-bit on LP64 hosts, 32-bit elsewhere) and plain `char` (signed on x86, unsigned on ARM) for non-ASCII bytes; the same netlist can therefore be written in different orders on different builds.
- Evidence: utils/hash.c:218-262, netmenu/NMnetlist.c:470-575, utils/netlist.c:60-80
- Options: replicate the LP64/signed-char variant exactly | write nets in a stable order (e.g. file order)
- Recommendation: replicate the 64-bit, signed-char behaviour (the common Linux x86-64 build) so golden files match; document that order is otherwise not semantically significant.
- Resolution: compat — the `.net` netlist order is name-keyed hash order and is reproduced exactly with Magic's string hash table and signed key bytes on every platform (X-1 "Name-keyed hash-table order", as amended by D-1, 2026-11-07).
- Moot: capability removed 2026-12-03 (Q-LEGACY-149).

### Q-LEGACY-71: [platform] Simulator and helper processes on iPadOS
- Kind: platform
- Magic behavior: `rsim`/`startrsim` fork/exec the simulator and talk over pipes (path from `RSIM` env var or install dir); the Tcl build loads IRSIM as a Tcl package; the Scheme interpreter offers `spawn`. iPadOS forbids fork/exec and has no Tcl.
- Evidence: sim/SimRsim.c:140-280, doc/html/irsim.html, lisp/lispIO.c
- Options: platform alternative — link a simulator engine in-process (e.g. IRSIM core as a library) or connect to a remote simulation service; on Linux/macOS a child-process backend may also be offered
- Recommendation: define a simulator-backend interface in Hefesto; ship an in-process backend for iPadOS and allow a child-process backend on desktop. Node naming (exact) is shared by all backends.
- Resolution: decided by X-4 and P-13 (2026-11-06). IRSIM and the Scheme interpreter are desktop-only; on iPadOS embedded ngspice (P-7) provides simulation. Tcl is available on every platform (X-3), but sandboxed, so no process is spawned from scripts.
- Moot: capability removed 2026-12-03 (Q-LEGACY-149).

### Q-LEGACY-72: verify/cull short-circuit feedback text ends with a newline
- Kind: quirk
- Magic behavior: The feedback text for shorts is formatted with a trailing `\n` (`Net "a" shorted to net "b".\n`), unlike all other feedback messages; it appears in `feedback why` output and saved feedback files.
- Evidence: netmenu/NMwiring.c:986-990, netmenu/NMwiring.c:1162-1165
- Options: replicate | fix (drop the newline)
- Recommendation: fix in UI text; feedback text is informative.
- Moot: capability removed 2026-12-03 (Q-LEGACY-149).

### Q-LEGACY-73: getnode documentation vs. option words
- Kind: doc-mismatch
- Magic behavior: The reference documents `getnode globals`, while the code accepts any word beginning with `global`; `getnode alias`/`global` with one argument only print the current setting, and `abort` with no name clears the list — none of which is documented.
- Evidence: commands/CmdFI.c:1160-1230, doc/html/getnode.html
- Options: replicate | tighten parsing
- Recommendation: replicate (lenient parsing) and document.
- Resolution: n/a — spec follows Magic's code; documentation is wrong (X-2 tier 3, 2026-11-07).
- Moot: capability removed 2026-12-03 (Q-LEGACY-149).

### Q-LEGACY-74: Greedy router collapse evaluation reuses a stale split-distance cache
- Kind: bug
- Magic behavior: The tie-break between collapse/uncollapse patterns with equal freed-track counts compares "distance of the n-th uncollapsed split net from the channel edge" against a cache computed for the current best pattern. The cache is reset only once per channel, not when a new best is adopted on a freed-count win nor between columns, and the n-th entry is computed from the loop index rather than from the previous split position. Patterns are therefore compared against values belonging to earlier patterns/columns.
- Evidence: gcr/gcrColl.c:142-290 (gcrInitCollapse, gcrEvalPat, gcrNextSplit), gcr/gcrRoute.c:95
- Options: replicate | fix (recompute the best pattern's split distances on every comparison)
- Recommendation: replicate for golden compatibility; record the cache as explicit router state.
- Moot: capability removed 2026-12-03 (Q-LEGACY-149).

### Q-LEGACY-75: Reduce-range downward scan tests the wrong track for "clear"
- Kind: bug
- Magic behavior: When moving the highest track of a split net downward, the "source track is free of obstacles" test reads the flags of the low-side loop index i instead of the track being moved (W+1-i).
- Evidence: gcr/gcrColl.c:368-372
- Options: replicate | fix (test track W+1-i)
- Recommendation: replicate (changes jog choices near obstacles).
- Moot: capability removed 2026-12-03 (Q-LEGACY-149).

### Q-LEGACY-76: Vacate step uses a different "near the end" definition
- Kind: quirk
- Magic behavior: Everywhere else a column c is near the end when L+1-c <= E; the vacate step uses L-c <= E, i.e. one more column counts as near the end there.
- Evidence: gcr/gcrUnsplit.c:73, gcr/gcr.h:239
- Options: replicate | fix (use the common definition)
- Recommendation: replicate.
- Moot: capability removed 2026-12-03 (Q-LEGACY-149).

### Q-LEGACY-77: Right-edge wanted tracks never marked when E > L
- Kind: quirk
- Magic behavior: Right-pin tracks are marked "wanted" at near-end columns only if E < L or the previous column was not near the end. When E >= L+1, column 0 already counts as near the end, so the marking is never performed (only the per-net wanted marking at feasible connections and the first column applies).
- Evidence: gcr/gcrRoute.c:171-173
- Options: replicate | fix (always mark at the first near-end column)
- Recommendation: replicate; large end constants on short channels change results.
- Moot: capability removed 2026-12-03 (Q-LEGACY-149).

### Q-LEGACY-78: Downward corner distance one unit longer in channel decomposition
- Kind: bug
- Magic behavior: When measuring the vertical distance from a cell corner downward, a stop caused by a tile whose edge coincides with the corner x leaves the measured position one unit below the bottom of the last good tile, so the downward distance is one unit larger than the equivalent upward distance. This affects the `xDist < yDist` choice on ties.
- Evidence: router/rtrDcmpose.c:849-940 (rtrYDist)
- Options: replicate | fix (reset to the tile bottom as for the other stop reasons)
- Recommendation: replicate (channel shapes are golden-tested).
- Moot: capability removed 2026-12-03 (Q-LEGACY-149).

### Q-LEGACY-79: River tiles blocked only when both sides are full
- Kind: doc-mismatch
- Magic behavior: The comment says a river tile whose pins are completely blocked on one side becomes blocked; the code blocks it only when no usable pin exists on either side.
- Evidence: grouter/grouteChan.c:1025-1065 (glChanRiverBlock)
- Options: replicate | fix (block when either side is full)
- Recommendation: replicate.
- Resolution: n/a — spec follows Magic's code; the source comment is wrong (X-2 tier 3, 2026-11-07).
- Moot: capability removed 2026-12-03 (Q-LEGACY-149).

### Q-LEGACY-80: Density-blockage scan reads one entry past the density vector
- Kind: bug
- Magic behavior: The run-extension loop reads density[hi] before checking hi < size, reading one element past the end when a saturated run reaches the last column/row. The bounds check still stops the loop, so geometry is unaffected unless the read faults.
- Evidence: grouter/grouteChan.c:667-760 (glChanBlockDens)
- Options: fix (check the bound first)
- Recommendation: fix; no observable change.
- Resolution: fix — check the index bound before reading the density vector; geometry is unchanged (X-2 tier 1, 2026-11-07).
- Moot: capability removed 2026-12-03 (Q-LEGACY-149).

### Q-LEGACY-81: Uncollapse "connect to existing track" jog uses the wrong net
- Kind: bug
- Magic behavior: For an empty wanted track i, when the scan finds a track `to` already holding the wanted net, the jog is made with no net argument, so the net is taken from want[to], which may be empty or a different net; the vertical wiring may then be recorded with no net.
- Evidence: gcr/gcrEdge.c:235-240, gcr/gcrLib.c:115-118
- Options: replicate | fix (pass want[i])
- Recommendation: replicate pending golden evidence; flag in tests.
- Moot: capability removed 2026-12-03 (Q-LEGACY-149).

### Q-LEGACY-82: Top/bottom conflict priority differs from "shorter connection wins"
- Kind: quirk
- Magic behavior: When top and bottom pins of a column compete, the top pin wins if botTarget > W - topTarget - 1, i.e. unless the bottom jog is at least two tracks shorter than the top jog (W+1-topTarget). Equal or one-shorter bottom connections lose.
- Evidence: gcr/gcrFeas.c:145-160
- Options: replicate | fix (compare jog lengths directly)
- Recommendation: replicate.
- Moot: capability removed 2026-12-03 (Q-LEGACY-149).

### Q-LEGACY-83: Vacate search accepts occupied tracks above
- Kind: quirk
- Magic behavior: When looking for a track to vacate to, downward candidates must be empty, but upward candidates only need to be free of conflicting vertical wiring/obstacles and not wanted by another net; an occupied upper track can be returned, after which the vacate run fails because the full run cannot reach it.
- Evidence: gcr/gcrUnsplit.c:145-260 (gcrLook)
- Options: replicate | fix (require empty upward candidates)
- Recommendation: replicate.
- Moot: capability removed 2026-12-03 (Q-LEGACY-149).

### Q-LEGACY-84: Global search recursion into split pieces uses the original tile for crossings
- Kind: quirk
- Magic behavior: When a channel is split into several map tiles by density blockage, expansion recurses through the channel's own pieces; crossings into another channel found from a piece are enumerated using the shared edge between the ORIGINAL tile of the search point and the far tile, which may not be adjacent (the shared range can be empty or wrong).
- Evidence: grouter/grouteMaze.c:365-470 (glMazeTile), grouter/grouteCrss.c:292-370 (glCrossEnum)
- Options: replicate | fix (use the piece adjacent to the far tile)
- Recommendation: replicate; only matters for density-saturated channels.
- Moot: capability removed 2026-12-03 (Q-LEGACY-149).

### Q-LEGACY-85: Initial LR contact uses an inverted length test
- Kind: bug
- Status: approved 2026-11-25 (m10-plot-route decision table, `docs/decisions/m10-plot-route-decision-table.md`; approved by the user with the recommended option)
- Magic behavior: When creating initial paths, an LR (horizontal-plane) contact at the start point is offered only when the free run to the right is NOT long enough (`xtop - x <= length - width`); the UD (vertical) variant uses the correct test (`ytop - y > length - width`). The in-search contact extension uses the correct test for both.
- Evidence: mzrouter/mzStart.c:330-350 vs mzrouter/mzStart.c:355-370, mzrouter/mzSearch.c:880-885
- Options: replicate | fix (use `>` like the other three sites)
- Recommendation: replicate for golden compatibility; consider a fix behind a compatibility flag.
- Resolution: compat — with `magic-compat` ON the initial left-right contact is offered when `xtop − x <= length − width`, as Magic; with it OFF when `xtop − x > length − width`, as at the other three sites (J5; branch point `route::maze::initial_lr_contact_fits`; approved 2026-11-25).

### Q-LEGACY-86: Same-node zero-cost rule overwrites the parent path's estimated total
- Kind: quirk
- Status: approved 2026-11-25 (m10-plot-route decision table, `docs/decisions/m10-plot-route-decision-table.md`; approved by the user with the recommended option)
- Magic behavior: After choosing an extension end point that lies in same-node area, if the origin path has no predecessor or its predecessor's estimated total is 0, the origin path's stored estimated total (cost so far + estimate) is overwritten with 0. The new path's total is then computed from 0 minus the origin's estimate-to-go, and the origin's hash entry now holds total 0, so any later path to that key is rejected.
- Evidence: mzrouter/mzXtndRght.c:555-560, mzXtndLeft.c:560-565, mzXtndUp.c:553-558, mzXtndDown.c:557-562, mzSearch.c:1290-1310
- Options: replicate | fix (track a separate "cost so far" and zero only that)
- Recommendation: replicate; it determines which start-node point routes leave from.
- Resolution: replicate — the same-node zero-cost rule overwrites the origin path's estimated total as Magic does, in both modes; it decides which start-node point routes leave from (approved 2026-11-25).

### Q-LEGACY-87: Upward extension ignores closer stop points in the free case
- Kind: bug
- Status: approved 2026-11-25 (m10-plot-route decision table, `docs/decisions/m10-plot-route-decision-table.md`; approved by the user with the recommended option)
- Magic behavior: In the upward extension, when the next blockage tile is free and space is not constricting, the end point is unconditionally set to that tile's bottom after pruning, overriding a closer bounds edge, without updating the reason set. Right/left/down do not do this.
- Evidence: mzrouter/mzXtndUp.c:230-236
- Options: replicate | fix (remove the unconditional assignment)
- Recommendation: replicate; it changes routes and can run past generated blockage.
- Resolution: compat — with `magic-compat` ON the upward extension sets the end point to the free tile's bottom unconditionally, as Magic; with it OFF the end point is the nearest pruned candidate, as in the other three directions (J5; branch point `route::maze::extend_up_end_point`; approved 2026-11-25).

### Q-LEGACY-88: Same-node paint of a contact onto its own route type blocks half of it
- Kind: quirk
- Status: approved 2026-11-25 (m10-plot-route decision table, `docs/decisions/m10-plot-route-decision-table.md`; approved by the user with the recommended option)
- Magic behavior: When start/destination material of a contact type c is painted as same-node into route type c itself, the first of the two same-node rectangles is painted same-node but the second is painted `blocked`.
- Evidence: mzrouter/mzBlock.c:410-450
- Options: replicate | fix (paint both same-node)
- Recommendation: replicate; document as Magic behavior.
- Resolution: replicate — the second same-node rectangle of a contact painted onto its own route type is painted blocked, as Magic, in both modes (approved 2026-11-25).

### Q-LEGACY-89: Contact same-node exemption tests the wrong tile
- Kind: bug
- Status: approved 2026-11-25 (m10-plot-route decision table, `docs/decisions/m10-plot-route-decision-table.md`; approved by the user with the recommended option)
- Magic behavior: When painting blocked material into a contact route type over same-node area, the code looks up the layer plane tile but tests the contact plane tile again, so the exemption applies whenever the material type is either layer of the first contact (contact order) of that type, regardless of the layer plane.
- Evidence: mzrouter/mzBlock.c:380-405
- Options: replicate | fix (test the layer plane tile)
- Recommendation: replicate the effective rule (as specified).
- Resolution: compat — with `magic-compat` ON the exemption tests the contact-plane tile (Magic's effective rule, as specified); with it OFF it tests the layer-plane tile (J5; branch point `route::maze::contact_same_node_exempt`; approved 2026-11-25).

### Q-LEGACY-90: Integer overflow in estimate and adjusted-cost arithmetic
- Kind: bug
- Magic behavior: Dijkstra edge weights and dominance tests multiply two 32-bit ints before widening (`rate * distance`, `hcost * |dx|`), which overflows for distances above ~2^31 / cost; the adjusted-cost key multiplies the 64-bit estimate-to-go by the penalty mantissa, which overflows when the estimate is COST_MAX (unreachable point).
- Evidence: mzrouter/mzEstimate.c:1680, 1740, 1300-1310; mzrouter/mzSearch.c:519-524
- Options: replicate (wraparound) | fix (64-bit/ saturating arithmetic)
- Recommendation: fix with saturating 64-bit arithmetic; results are identical for realistic layouts.
- Resolution: fix — use saturating 64-bit arithmetic for edge weights, dominance tests and the adjusted-cost key; results are identical for realistic layouts (X-2 tier 1, 2026-11-07).

### Q-LEGACY-91: Contact-to-contact spacing checked only within one contact class
- Kind: quirk
- Status: approved 2026-11-25 (m10-plot-route decision table, `docs/decisions/m10-plot-route-decision-table.md`; approved by the user with the recommended option)
- Magic behavior: LR contact placement checks spacing only against the most recent LR contact ('O') and UD placement only against the most recent UD contact ('X'); interesting-point pruning also considers inactive contacts of the layer.
- Evidence: mzrouter/mzSearch.c:830-845, 1060-1075; mzrouter/mzXtndRght.c:425-445
- Options: replicate | fix (check the most recent contact of either class; skip inactive)
- Recommendation: replicate.
- Resolution: replicate — contact-to-contact spacing is checked only against the most recent contact of the same class, as Magic, in both modes (approved 2026-11-25).

### Q-LEGACY-92: Start point is the lower-left of the first enumerated start tile
- Kind: quirk
- Status: approved 2026-11-25 (m10-plot-route decision table, `docs/decisions/m10-plot-route-decision-table.md`; approved by the user with the recommended option)
- Magic behavior: The initial point of a start term is the lower-left corner of the first same-node/walk/destination tile found in the layer's horizontal blockage plane within the term rectangle grown by 1 at left/bottom; that corner can lie outside the term (merged tiles) and depends on corner-stitched enumeration order (upper-left first).
- Evidence: mzrouter/mzStart.c:60-66, 160-180
- Options: replicate (including tile enumeration order) | define a canonical point
- Recommendation: replicate; specify enumeration order in the tile-plane capability.
- Resolution: replicate — the start point is the lower-left corner of the first enumerated start tile, with the canonical tile enumeration order of `layout-geometry-model`, in both modes (approved 2026-11-25).

### Q-LEGACY-93: Destination contact-walk passes run with an invalid argument
- Kind: bug
- Status: approved 2026-11-25 (m10-plot-route decision table, `docs/decisions/m10-plot-route-decision-table.md`; approved by the user with the recommended option)
- Magic behavior: Destination-area building runs the LR/UD contact-walk callbacks once directly over the destination-area cell with a tree-search context in place of the route type; no route type ever matches so the passes are no-ops. The effective contact walks come from the nested pass.
- Evidence: mzrouter/mzBlock.c:870-880, 1291-1330
- Options: replicate (no-op) | remove
- Recommendation: remove; no observable effect.
- Resolution: fix (remove) — the destination contact-walk passes with the invalid argument are not written; they have no observable effect (approved 2026-11-25).

### Q-LEGACY-94: Vertical extensions use horizontal-strip contact blockage
- Kind: quirk
- Status: approved 2026-11-25 (m10-plot-route decision table, `docs/decisions/m10-plot-route-decision-table.md`; approved by the user with the recommended option)
- Magic behavior: Contact-related interesting points are computed from each contact's horizontal-strip blockage plane in all four directions, so vertical moves stop at every horizontal strip boundary of contact blockage; layer planes use the strip form perpendicular to the move.
- Evidence: mzrouter/mzXtndUp.c:434, mzXtndDown.c:437
- Options: replicate | fix (use vertical-strip plane for vertical moves)
- Recommendation: replicate; it affects the set of interesting points and thus routes.
- Resolution: replicate — vertical extensions use the horizontal-strip contact blockage, as Magic, in both modes (approved 2026-11-25).

### Q-LEGACY-95: Stale paths still consume blooms
- Kind: quirk
- Status: approved 2026-11-25 (m10-plot-route decision table, `docs/decisions/m10-plot-route-decision-table.md`; approved by the user with the recommended option)
- Magic behavior: A path taken from a heap to start a bloom increments the bloom counter (which drives the window offset) before the hashed-best check; if it is stale it is then discarded with no extension.
- Evidence: mzrouter/mzSearch.c:595-680, 166-200, 700-712
- Options: replicate | fix (check staleness before blooming)
- Recommendation: replicate; the window position depends on the bloom count.
- Resolution: replicate — a stale path consumes a bloom before the hashed-best check, as Magic, in both modes; the window position depends on the bloom count (approved 2026-11-25).

### Q-LEGACY-96: Straight-shot estimators follow corner-neighbour chains only
- Kind: quirk
- Status: approved 2026-11-25 (m10-plot-route decision table, `docs/decisions/m10-plot-route-decision-table.md`; approved by the user with the recommended option)
- Magic behavior: A straight-shot estimator looks for a destination only along the chain of neighbours at one corner of the tile (e.g. right neighbours at the top-right corner), so a destination reachable straight across from another part of the edge is missed.
- Evidence: mzrouter/mzEstimate.c:1080-1200
- Options: replicate | fix (search the whole edge)
- Recommendation: replicate; estimates steer the search order.
- Resolution: replicate — straight-shot estimators follow the corner-neighbour chains only, as Magic, in both modes; estimates steer the search order (approved 2026-11-25).

### Q-LEGACY-106: Explicit router spacings are dropped after a rescale
- Kind: quirk
- Status: approved 2026-11-30 (user decision, recommended option) (raised 2026-11-26 by the M10 plot/route round 0 review; implemented per the standing rule: magic-compat ON copies Magic, OFF does the intended thing)
- Magic behavior: `MZAfterTech` applies each style's explicit `spacing` statements and then frees the list. It runs at every technology load and again after every rescale (`scalegrid`, a `.mag` read on a finer grid, a CIF or GDS read that redefines the grid), so after a rescale the explicit spacings are gone and every spacing comes from the rescaled DRC rules. The explicit values are never scaled: at a technology load on a non-1:1 grid they are applied in tech-file units.
- Evidence: mzrouter/mzTech.c:235-302 (ListDeallocC at :298-300), commands/CmdRS.c:335-351, database/DBio.c:795-812, cif/CIFrdutils.c:240-290, utils/tech.c:814-848
- Options: replicate | compat (ON drops them after a rescale; OFF rescales the explicit `spacing` and `width` values as DRC distances, rounded up, and applies them again) | fix (both modes as OFF)
- Recommendation: compat (standing rule: `iroute spacings` prints the values and the route depends on them). Implemented in round 0's fix pass: `route::refresh_session_styles(editor, sink, StyleRescale)` (branch point), tests in `tests/unit/route/iroute/session_test.cpp`; requirement router-maze "Width and spacing derivation from DRC" states both modes. Not cited from the spec while pending, so it does not block M10's readiness check.
- Resolution: compat — with `magic-compat` ON the explicit `spacing` statements are dropped after a rescale, as Magic; with it OFF the explicit `spacing` and `width` values are rescaled as DRC distances (rounded up) and applied again. Branch point `route::refresh_session_styles`; tests in `tests/unit/route/iroute/session_test.cpp`. Approved 2026-11-30.

### Q-LEGACY-107: Two maze styles with the same name
- Kind: quirk
- Status: approved 2026-11-30 (user decision, recommended option) (raised 2026-11-26 by the M10 plot/route round 0 review; implemented as Magic in both modes, standing rule for a lookup with no defect)
- Magic behavior: `mzTechStyle` prepends each new style to `mzStyles` and `MZFindStyle` searches from the head, so with two `style irouter` blocks `IRAfterTech` copies the last one in the file. The earlier block is still parsed (its messages are printed) but never used.
- Evidence: mzrouter/mzTech.c:415-428, mzrouter/mzMain.c:410-430, irouter/irMain.c:136-160
- Options: replicate (the last style of a name wins) | fix (the first wins, or a redefinition is reported)
- Recommendation: replicate in both modes; a later redefinition overriding an earlier one is also the natural reading of a technology file. Implemented in `route::find_style` (searched from the back); test in `tests/unit/route/tech/reader_test.cpp`.
- Resolution: replicate — the last style of a name in the technology file is used, in both modes. Implemented in `route::find_style`; test in `tests/unit/route/tech/reader_test.cpp`. Confirmed 2026-11-30.

### Q-LEGACY-110: Unexpanded subcells never reach the blockage planes
- Kind: bug
- Status: approved 2026-11-30 (user decision, recommended option) (raised 2026-11-29 by the M10 plot/route round 2 MAZE workstream; implemented per the standing rule: magic-compat ON copies Magic, OFF does the intended thing)
- Magic behavior: `mzPaintBlockType` skips a route type unless `DBTypePlaneMaskTbl[type]` shares a plane with it. For an unexpanded subcell the type is `TT_SUBCELL` (= `TT_MAXTYPES`), one entry past the end of the table; the capture build reads no plane there, so a subcell's bounding box is never painted into any blockage plane (neither blocked nor, for a destination subcell, same-node). LEG-MZ-14 routes straight through an opaque unexpanded subcell while the estimate plane still treats it as opaque.
- Evidence: mzrouter/mzBlock.c:300-302, database/DBtcontact.c:50, database/database.h.in:148; tests/golden/LEGACY/cases/LEG-MZ-14/expected/r1.mag
- Options: replicate | compat (ON as the capture; OFF a subcell interacts with every route type, as the SUBCELL spacing column intends) | fix (both modes as OFF)
- Recommendation: compat. Branch point `route::maze::subcell_blocks_route_types`; tests in `tests/unit/route/maze/compat_test.cpp`.
- Resolution: compat — with `magic-compat` ON an unexpanded subcell's bounding box blocks no route type, as the capture (LEG-MZ-14 routes through the subcell); with it OFF the bounding box, bloated by each route type's SUBCELL spacing, is painted into every route type's blockage planes. Branch point `route::maze::subcell_blocks_route_types`; tests in `tests/unit/route/maze/compat_test.cpp`. Approved 2026-11-30.

### Q-LEGACY-111: Destination contact walks crash Magic
- Kind: bug
- Status: approved 2026-11-30 (user decision, recommended option) (raised 2026-11-29 by the M10 plot/route round 2 MAZE workstream; a crash, fixed in both modes)
- Magic behavior: `mzCWalksFunc2(tile, cdarg)` is declared with two parameters but `DBSrPaintArea` calls it with three (tile, split info, data), so its data pointer is the split information (0) and the first contact walk it is asked to build dereferences a null pointer. It runs whenever an active contact fits over a destination tile (a destination larger than the contact, e.g. LEG-MZ-15: exit 139).
- Evidence: mzrouter/mzBlock.c:1330-1470, database/DBtiles.c:606; related to Q-LEGACY-93 (the outer pass with the invalid argument, removed), this is the nested pass that does run
- Options: fix (paint the walk the function builds, as the code intends) | fix (no contact walks)
- Recommendation: fix in both modes by painting the contact walks (requirement "Destination areas" already describes them). Implemented in `route/maze/dest.cpp`; regression test `tests/unit/route/maze/golden_engine_test.cpp` (LEG-MZ-15).
- Resolution: fix in both modes — the nested contact-walk pass paints the walks it builds (requirement "Destination areas"), where Magic dereferences a null pointer (LEG-MZ-15, exit 139). Implemented in `route/maze/dest.cpp`; regression test `tests/unit/route/maze/golden_engine_test.cpp` (LEG-MZ-15). Confirmed 2026-11-30.

### Q-LEGACY-112: Endpoint expansion off adds no start term
- Kind: bug
- Status: approved 2026-11-30 (user decision, recommended option) (raised 2026-11-29 by the M10 plot/route round 2 MAZE workstream; implemented per the standing rule)
- Magic behavior: with `expandEndpoints` off, `MZAddStart` marks connected tiles with the "none" mark, which only re-marks tiles already marked by an earlier search, and only the "start" mark adds start terms; so no start term is ever added and the route fails (Magic's own TO-DO note at the call says the tiles under the point should still be added).
- Evidence: mzrouter/mzMain.c:640-655, mzrouter/mzSubrs.c:418-452
- Options: replicate | compat (ON no start term; OFF the tiles of connecting types under the start point are the start terms) | fix (both as OFF)
- Recommendation: compat. Implemented in `route/maze/start.cpp`; tests in `tests/unit/route/maze/compat_test.cpp`.
- Resolution: compat — with endpoint expansion off and `magic-compat` ON no start term is added and the route fails, as Magic; with it OFF the layout tiles of types connecting to the start type under the start point are the start terms. Implemented in `route/maze/start.cpp`; tests in `tests/unit/route/maze/compat_test.cpp`. Approved 2026-11-30.

### Q-LEGACY-113: Connected-tile marks outlive the route
- Kind: bug
- Status: approved 2026-11-30 (user decision, recommended option) (raised 2026-11-29 by the M10 plot/route round 2 MAZE workstream; fixed in both modes)
- Magic behavior: `mzMarkConnectedTiles` marks layout tiles through their client field and `MZClean` never clears the tile marks (only the subcell marks), so a later route skips tiles an earlier route marked with the same mark until the tile is repainted.
- Evidence: mzrouter/mzSubrs.c:418-430, mzrouter/mzMain.c:1257-1310
- Options: replicate (persistent session state) | fix (marks live in the route call)
- Recommendation: fix in both modes: the engine keeps no state between calls (requirement "Maze router engine interface"). Implemented in `route/maze/start.cpp`.
- Resolution: fix in both modes — the connected-tile marks live in one route call and the engine keeps no state between calls (requirement "Maze router engine interface"), so a later route sees the layout as the first did. Implemented in `route/maze/start.cpp`; test in `tests/unit/route/maze/interface_test.cpp` (marks per call). Confirmed 2026-11-30.

### Q-LEGACY-114: Bounds increment below 1
- Kind: bug
- Status: approved 2026-11-29 (standing rule)
- Magic behavior: a style bounds increment of 0 (or a negative value other than AUTOMATIC) makes every blockage generation paint an empty area, so the extenders' coverage loop and the search never end.
- Evidence: mzrouter/mzBlock.c:700-740, mzrouter/mzXtndRght.c:105-160
- Options: clamp the increment to at least 1 in both modes | reject the value
- Recommendation: clamp to 1 in both modes.
- Resolution: clamp — the engine uses max(bounds increment, 1) in both modes (standing rule for crafted-input resource limits, approved 2026-11-29).

### Q-LEGACY-120: `iroute` integer parameters that do not fit in an int
- Kind: bug
- Status: approved 2026-11-30 (user decision, recommended option) (raised 2026-11-29 by the M10 plot/route round 2 IROUTE workstream; implemented as the fix in both modes)
- Magic behavior: `SetNoisyInt`, `SetNoisyDI`, `irSetNoisyAutoInt`, `iroute verbosity` and `iroute wizard window` accept any `StrIsInt` word and convert it with `atoi`, which on glibc wraps a value outside the int range (`99999999999` becomes 1215752191) and is undefined by the C standard.
- Evidence: utils/set.c:66-80, :170-185, irouter/irCommand.c:99-196, :690-705, :2148-2160
- Options: replicate (glibc's wrap) | fix (refuse the value with the message of a bad value of that parameter)
- Recommendation: fix in both modes: a value outside the int range is refused with that parameter's own error (`Noninteger value for integer parameter ("%.20s") ignored.`, `Bad value: ...`, `Bad argument: ...`) and the parameter keeps its value.
- Resolution: fix in both modes — an `iroute` integer parameter outside the int range is refused with that parameter's own error (`Noninteger value for integer parameter ("%.20s") ignored.`, `Bad value: ...`, `Bad argument: ...`) and the parameter keeps its value. Implemented in `route/iroute/text.cpp` `magic_int`; test "an integer that does not fit an int is refused" (`tests/unit/route/iroute/commands_test.cpp`). Confirmed 2026-11-30.

### Q-LEGACY-121: A route after a failed label lookup crashes Magic
- Kind: bug
- Status: approved 2026-12-01 (user decision with the recommended option; proposed 2026-11-30, raised by M10 round 3 IROUTE; implemented as recommended)
- Magic behavior: in LEG-MZ-10 the third probe (`iroute route -slabel A -dlabel B` on a cell where A and B are already joined, after `iroute route -foo` and a `-slabel nosuch` lookup that aborted) ends Magic with exit status 139 before any result is printed. The aborted route leaves the mzrouter's global state (start list, marked tiles, estimate plane) to the next `MZInitRoute`; the crash site is not visible from the source alone.
- Evidence: tests/golden/LEGACY/cases/LEG-MZ-10/expected/exit.txt (139); irouter/irRoute.c:463-480 (the `abort` path), mzrouter/mzMain.c:724-875 (`MZ_ALREADY_ROUTED`), mzrouter/mzStart.c:275
- Options: fix (each route owns its engine state; the probe reports the already-routed result) | replicate (not possible: a crash)
- Recommendation: not reproduced in Hefesto, both modes; no code change. Every `route::maze::route` call already owned its state (requirement "Maze router engine interface", Q-LEGACY-113, round 2), so the third probe reports `Zero length route!` and `Route Failed.` (magic-compat ON) or `Already routed.` (OFF), result `Route already routed`. Covered by the behaviour test `LEG-MZ-10's probes after a failed label lookup report the already-routed result` (tests/unit/route/iroute/route_test.cpp, both modes); LEG-MZ-10 is a documented deviation.
- Resolution: approved 2026-12-01 as recommended, as implemented: not reproduced in Hefesto, both modes; no code change. Every `route::maze::route` call already owned its state (requirement "Maze router engine interface", Q-LEGACY-113, round 2), so the third probe reports `Zero length route!` and `Route Failed.` (magic-compat ON) or `Already routed.` (OFF), result `Route already routed`. Covered by the behaviour test `LEG-MZ-10's probes after a failed label lookup report the already-routed result` (tests/unit/route/iroute/route_test.cpp, both modes); LEG-MZ-10 is a documented deviation.


### Q-LEGACY-122: `iroute route` coordinates beyond the usable plane
- Kind: bug
- Status: approved 2026-11-30 (standing rule of 2026-11-25 for crafted-input resource limits; raised by M10 round 3 IROUTE)
- Magic behavior: `-sPoint` and `-dRect` words pass `StrIsNumeric` (strtod reads a number) and `cmdParseCoord` converts them to `int`, so `1e300` or `inf` overflow (undefined behaviour in C; Hefesto's coordinate parser wraps to 32 bits) and the router gets a point anywhere in the plane, or beyond the area its blockage planes can hold.
- Evidence: irouter/irCommand.c:1545-1660, commands/CmdSubrs.c:123-342 (`cmdScaleCoord`, `cmdParseCoord`), utils/strdup.c:154-165
- Options: refuse a number whose magnitude exceeds the usable plane, or that is not finite | replicate the wrap
- Recommendation: refuse in both modes with Magic's `Nonnumeric coordinate: <v>` (the first `-dRect` field: `Non coordinate: <v>`); nothing is routed.
- Resolution: refuse in both modes — a `-sPoint`/`-dRect` word whose leading number is not finite or exceeds the usable plane (kPlaneMax), or whose value (an expression such as `1000000000*5`, or a unit conversion such as `40000000um`) leaves 32 bits before the plane check (`cmd::distance_overflows`, round 3 review fix), is reported as a nonnumeric coordinate and nothing is routed (branch point `route::iroute::parse_route_coord`; test `regression: a route coordinate outside the usable plane is refused`, tests/unit/route/iroute/route_test.cpp). Approved 2026-11-30 under the standing rule.

### Q-LEGACY-123: `-dRect` corners are ordered by Magic too
- Kind: ambiguity
- Status: approved 2026-12-01 (user decision with the recommended option; proposed 2026-11-30, raised by M10 round 3 IROUTE; implemented as recommended)
- Magic behavior: Q-LEGACY-45 assumed `-dRect 10 10 0 0` gives an inverted destination; but `irGetDestRect` passes the rectangle through `GeoTransRect(&EditToRootTransform, ...)`, which orders the corners, so Magic routes to the normalised rectangle.
- Evidence: irouter/irRoute.c:641-646, utils/geometry.c:205-240
- Options: replicate (normalise in both modes) | keep Q-LEGACY-45's ON wording (inverted rectangle)
- Recommendation: replicate: the rectangle is normalised in both modes, so the `-dRect` half of Q-LEGACY-45 has no ON/OFF difference. Test `an inverted -dRect is ordered in both modes`.
- Resolution: approved 2026-12-01 as recommended, as implemented: replicate: the rectangle is normalised in both modes, so the `-dRect` half of Q-LEGACY-45 has no ON/OFF difference. Test `an inverted -dRect is ordered in both modes`.


### Q-LEGACY-124: `*mzroute dumpEstimates` after a route
- Kind: quirk
- Status: approved 2026-12-01 (user decision with the recommended option; proposed 2026-11-30, raised by M10 round 3 IROUTE; implemented as recommended)
- Magic behavior: `MZClean` frees the estimate plane after every route, so `*mzroute dumpEstimates` prints `No estimate plane!` (LEG-MZ-13) unless `*iroute debug noclean true` was set, which skips `MZClean`; the dump names each tile by its address (`tile %p`).
- Evidence: irouter/irRoute.c:474-477, mzrouter/mzEstimate.c:1936-1955, :1979-2020; tests/golden/LEGACY/cases/LEG-MZ-13/expected/stdout.txt
- Options: replicate the plane lifetime and name tiles by their 1-based position (a memory address is not reproducible) | keep the plane after every route with magic-compat OFF
- Recommendation: keep Magic's lifetime in both modes (the plane is kept, `RunControls::keep_estimates`, only while `noclean` is set; without it Magic's two lines) and name each tile by its 1-based position in the plane's enumeration order, printed with Magic's `%lx` format (hexadecimal without `0x`: `tile 1` … `tile 9`, `tile a`). Tests in tests/unit/route/diag/diag_test.cpp (ON: `No estimate plane!`; OFF with `noclean`: the tiles).
- Resolution: approved 2026-12-01 as recommended, as implemented: keep Magic's lifetime in both modes (the plane is kept, `RunControls::keep_estimates`, only while `noclean` is set; without it Magic's two lines) and name each tile by its 1-based position in the plane's enumeration order, printed with Magic's `%lx` format (hexadecimal without `0x`: `tile 1` … `tile 9`, `tile a`). Tests in tests/unit/route/diag/diag_test.cpp (ON: `No estimate plane!`; OFF with `noclean`: the tiles).


### Q-LEGACY-125: `*iroute parms` and `*mzroute parms` details
- Kind: quirk
- Status: approved 2026-12-01 (user decision with the recommended option; proposed 2026-11-30, raised by M10 round 3 IROUTE; implemented as recommended)
- Magic behavior: `mzPrintRT` prints a spacing for every type slot below TT_MAXTYPES, the unnamed ones as `(null)`; the bloat and effective-width values are recomputed by each route; `TxMore` waits for RETURN; `*mzroute plane` shows a `__BLOCK` cell's blockage plane and `dumpTags` walks the last route's tiles.
- Evidence: mzrouter/mzDebug.c:138-146, :227-260, :285-292; mzrouter/mzTestCmd.c; tests/golden/LEGACY/cases/LEG-MZ-31/expected/stdout.txt
- Options: list the defined types only, as Q-LEGACY-35 for `iroute spacings`; print the pager line without waiting; nothing to show for `plane`/`dumpTags` (the engine keeps no state between calls, design D4) | replicate
- Recommendation: the first option in both modes. LEG-MZ-31 is a documented deviation (its spacing lines only).
- Amendment (round 3 review, 2026-12-01): the effective-width and bloat lines are not covered by Q-LEGACY-35, so they follow the default rule: with `magic-compat` ON they are Magic's (`effWidth = 0` and every defined type at `(0)` until a route derives them for the irouter copy, then `rt_effWidth`, `rt_bloatBot`, `rt_bloatTop` as `mzComputeDerivedParms` sets them); with it OFF the derived values are shown always. Only the type columns stay limited to the defined types in both modes. Tests `*iroute parms with magic-compat on shows effWidth 0 until a route derives it` and `... off shows the derived values before any route` (tests/unit/route/diag/diag_test.cpp). `*mzroute plane`'s usage keeps Magic's trailing blank partial line on stderr.
- Resolution: approved 2026-12-01 as recommended, as implemented: the first option in both modes. LEG-MZ-31 is a documented deviation (its spacing lines only). With the round-3 amendment below (ON prints Magic's effWidth and bloats until a route derives them; OFF the derived values).


### Q-LEGACY-126: What `iroute route` coordinates Magic actually accepts
- Kind: ambiguity
- Status: approved 2026-12-01 (user decision with the recommended option; proposed 2026-11-30, raised by M10 round 3 IROUTE; implemented as recommended)
- Magic behavior: Q-LEGACY-45 said Magic rejects suffixed coordinates; `StrIsNumeric` only asks strtod to read a number at the start of the word, so `1um` or `4i` passes and `cmdParseCoord` converts the suffix (LEG-MZ-24 probes `-spoint 1um 1um` and gets `Can not use box for dest:  No Box.`). Only words strtod cannot start (`x`, `(2+3)`) are refused, and a word cmdParseCoord cannot read after its number is taken as 0 with a warning.
- Evidence: utils/strdup.c:154-165, irouter/irCommand.c:1545-1660, tests/golden/LEGACY/cases/LEG-MZ-24/expected/stderr.txt
- Options: keep Q-LEGACY-45 compat as Magic reads it: ON StrIsNumeric then cmdParseCoord; OFF the standard coordinate parser must read the whole word | treat ON as rejecting every suffix
- Recommendation: the first option; the spec scenario "Suffixed coordinates in both settings" is corrected (with ON `1um` is accepted, as LEG-MZ-24 shows). Tests `route coordinates with magic-compat on/off ...`.
- Resolution: approved 2026-12-01 as recommended, as implemented: the first option; the spec scenario "Suffixed coordinates in both settings" is corrected (with ON `1um` is accepted, as LEG-MZ-24 shows). Tests `route coordinates with magic-compat on/off ...`.


### Q-LEGACY-127: The engine's `Zero length route!` with magic-compat OFF
- Kind: quirk
- Status: approved 2026-12-01 (user decision with the recommended option; proposed 2026-11-30, raised by M10 round 3 IROUTE; implemented as recommended)
- Magic behavior: an already-routed start prints the mzrouter's `Zero length route!` error, then irRoute's `Route Failed.`.
- Evidence: mzrouter/mzStart.c:275, irouter/irRoute.c:456-462
- Options: OFF prints only Q-LEGACY-42's information `Already routed.` | OFF prints `Zero length route!` and `Already routed.`
- Recommendation: the first option: with magic-compat OFF no error is reported for a start that already connects; ON keeps both of Magic's lines. Tests `already routed with magic-compat on/off ...`.
- Resolution: approved 2026-12-01 as recommended, as implemented: the first option: with magic-compat OFF no error is reported for a start that already connects; ON keeps both of Magic's lines. Tests `already routed with magic-compat on/off ...`.


### Q-LEGACY-130: A walled-in destination never ends the maze search
- Kind: bug (hang; standing rule of 2026-11-25)
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation; raised by M10 round 4 MZFIX; implemented as recommended under the standing rule for hangs)
- Magic behavior: the estimate plane is built from subcells, fences and destination tiles only, so a destination enclosed by other mask data has a finite estimate. Without a bloom limit the search keeps generating blockage at new bounds edges about once per bloom and never ends short of an interrupt. Seen in LEG-MZ-25's A to C with fresh marks; Magic's own capture shows instead the stale-mark result of Q-LEGACY-113.
- Evidence: mzrouter/mzEstimate.c:201-330 (mzBuildEstimate), mzrouter/mzSearch.c:409-418, mzrouter/mzBlock.c (mzExtendBlockBounds)
- Options: (a) flood the blockage planes from the destination areas (unblocked layer tiles inside the routing bounds, joined where they touch and across active contacts) and end the search as exhausted when the flood reaches no initial path: before the first bloom over the blockage generated so far, and, when that flood reaches ungenerated area and so gives no answer, again after 1024 blooms and each time the bloom count doubles on a copy of the planes that is generated over the flood's frontier | (b) a default bloom limit | (c) leave it to the memory limit, `-timeout` and the interrupt key
- Recommendation: (a), in both modes. Routes that can complete are unchanged; the output is that of an exhausted search (Initial Cost Estimate, `Blms:0(0)` statistics, `Route Failed.`, result `Route failure`). Branch point: none (`Engine::check_enclosure`, `Engine::destination_reach`, `src/core/src/route/maze/enclosure.cpp`). Tests `regression: a walled-in destination ends the search without a bloom limit`, `a destination with an opening in its wall is still routed`, `a walled-in start still ends as an exhausted search` (`tests/unit/route/maze/enclosure_test.cpp`) and `regression: iroute route to a walled-in destination ends without a bloom limit` (`tests/unit/route/iroute/route_test.cpp`).
- Amendment (round 4 review fix pass, 2026-12-02): the first check alone gave no answer when the flood reached ungenerated blockage (a `boundsIncrement` of 1, or a ring wider than about 60 pitches around the destination), and was never run again, so those searches still hung. The later check generates blockage only on a copy (`Engine(const Engine&, BlockageCopy)`), so the search's own blockage, bounds edges and paths are unchanged; it gives no answer only when the route is cancelled or the copy would pass the search-memory limit (the search then ends at that limit as before). A flood that reaches an initial path is open and the check stops. Tests `regression: a walled-in destination past the first blockage ends the search` and `an open destination past the first blockage is still routed` (both modes, 10 s deadline).
- Resolution: approved 2026-12-02 as recommended, as implemented: (a) in both modes, with the round-4 amendment (the later check on a generated copy of the planes).


### Q-LEGACY-138: The maze helper's Save failed overwrites the netlist
- Kind: bug (data loss)
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation; proposed 2026-12-02, raised by M10 round 4 SHELL; implemented as recommended)
- Magic behavior: `savefailed` sets `netfile` to the netlist label's text, works out `<name>.failed` and never uses it: it opens `$netfile` for writing, which overwrites the loaded `.net` netlist (relative to the working directory) with the failed list.
- Evidence: tcltk/mazeroute.tcl:447-471
- Options: (a) Save failed… opens a save dialog that proposes `<netlist rootname>.failed` and writes the file the user picks, in both modes | (b) copy Magic with magic-compat ON
- Recommendation: (a), in both modes: Magic's behaviour loses data and the desktop asks for the file anyway. Branch point: none (`MazeHelperModel::default_failed_file` / `save_failed`, `MazeHelperPanel::save_failed`). Test `Save failed… and Load failed… write and read the unrouted nets` (`tests/unit/shell/maze_helper_model_test.cpp`).
- Resolution: approved 2026-12-02 as recommended, as implemented: (a) in both modes: Save failed… proposes `<netlist>.failed` and writes the chosen file.


### Q-LEGACY-139: The maze helper's Interrupt control
- Kind: native
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation; proposed 2026-12-02, raised by M10 round 4 SHELL; implemented as recommended)
- Magic behavior: Magic's helper has no Interrupt control; during `routenet` the interrupt key stops only the route that is running, because each Tcl command clears the interrupt.
- Evidence: tcltk/mazeroute.tcl:498-531
- Options: (a) the panel's Interrupt (board MazeHelper pin 2) sets the interrupt token and ends the run after the current route; that net is judged by `routenet`'s acceptance when it was its last route and otherwise stays as it was and is deselected; nets not yet tried stay selected; both modes | (b) the same, but with magic-compat ON the run continues with the next net
- Recommendation: (a), in both modes. Branch point: none (`MazeHelperModel::route_chain` / `route_net`, `MazeHelperPanel::route_or_interrupt`). Test `the panel's Interrupt ends the run after the current route` (`tests/unit/shell/maze_helper_model_test.cpp`).
- Resolution: approved 2026-12-02 as recommended, as implemented: (a) in both modes: the panel's Interrupt ends the run after the current route. The desktop panel cannot yet take the click while a run goes (the run is synchronous on the UI thread; tasks.md 13.3, open SHELL item); the model behaviour is implemented and tested.


### Q-LEGACY-140: The maze helper's endpoint-obstruction flag survives a new netlist
- Kind: quirk
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation; proposed 2026-12-02, raised by M10 round 4 SHELL; implemented as recommended)
- Magic behavior: `loadnetlist` runs `set $Opts(preproutes) 0`, which sets the variable named by the flag's value rather than the flag, so the endpoint-obstruction flag survives loading a new netlist and the new nets' endpoints are never obstructed.
- Evidence: tcltk/mazeroute.tcl:170
- Options: (a) magic-compat ON keeps the flag (Magic); OFF clears it on load | (b) clear it in both modes
- Recommendation: (a), compat. Branch point `MazeHelperModel::load_netlist_text`. Tests `a new netlist keeps the obstruction flag with magic-compat ON` and `... clears ... OFF` (`tests/unit/shell/maze_helper_model_test.cpp`).
- Resolution: approved 2026-12-02 as recommended, as implemented: (a), compat: magic-compat ON keeps the flag on a new netlist, OFF clears it.


### Q-LEGACY-141: The maze helper's Sort moves the box as Magic's merge sort does
- Kind: compat
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation; raised by the M10 round 4 review fix pass; implemented as recommended)
- Magic behavior: `sortnets` runs `lsort -command routecomp`; `routecomp` compares pin counts and, only when they tie, runs `getnetleft` on both nets, which runs `goto` on every pin (moving the box) each time two tied nets are compared, in the order of Tcl's bottom-up merge sort (`tclCmdIL.c` `MergeLists`). The panel ran `goto` on every pin of every net once, before sorting: the order matched, the console lines and the final box did not.
- Evidence: tcltk/mazeroute.tcl:309-350; Tcl 8.6 generic/tclCmdIL.c (Tcl_LsortObjCmd, MergeLists)
- Options: (a) magic-compat ON: Tcl's merge sort with `routecomp`, so the `goto` lines and the final box are Magic's; OFF: look up each net that shares its pin count with another once, sort stably, and restore the box (`pushbox`/`popbox`) | (b) Magic's sequence in both modes | (c) keep the up-front lookups (a native row)
- Recommendation: (a). Branch point `MazeHelperModel::sort` (`TclMergeSort`, `routecomp`, `native_sort_order`). Tests `Sort puts nets with more pins first, then the leftmost` (both modes) and `regression: Sort with magic-compat ON looks nets up in Tcl's merge order` (`tests/unit/shell/maze_helper_model_test.cpp`).
- Resolution: approved 2026-12-02 as recommended, as implemented: (a).

### Q-LEGACY-146: Automatic bounds increment with an active route layer of pitch 0
- Kind: fix (hang; both modes)
- Status: approved 2026-12-03 (user's standing rule: follow the recommendation; raised by the M10 round 5 AGENT workstream; implemented as recommended)
- Magic behavior: `mzComputeDerivedParms` takes min(width + spacing[own type]) over the active route layers, so a layer with no DRC width or spacing rule gives a minimum pitch of 0 and an automatic `mzBoundsIncrement` of 30 x 0 = 0. `mzExtendBlockBounds` then extends by 2 x 0, paints a zero-area window and generates nothing, so the coverage loop of every extension never ends.
- Evidence: mzrouter/mzSubrs.c:197-217, mzrouter/mzBlock.c:660-670, mzrouter/mzXtndUp.c:111-165 (and the other three directions). The derived sky130A irouter style (magic-compat OFF) has metalrdl active with width 0 and spacing 0; with Q-LEGACY-114's clamp to 1 the 200 um agent route needed millions of lazy generations (548,249 in 40 s). Unit case: 100,517 generations against 21.
- Options: (a) keep max(increment, 1) (Q-LEGACY-114 only): it ends in principle but takes hours on a block | (b) leave active layers of pitch <= 0 out of the minimum, and use 100 (Magic's value with no active layer) when none has a positive pitch, in both modes | (c) reject such styles with an error
- Recommendation: (b). Any style it changes hangs Magic, so no ON-mode golden can differ; the LEG-MZ replay is unchanged (22 pass, 11 documented deviations, 0 fail).
- Resolution: approved 2026-12-03 as recommended, as implemented: (b), `Engine::automatic_bounds_increment` (src/core/src/route/maze/setup.cpp); tests in tests/unit/route/maze/agent_route_test.cpp ("automatic bounds increment skips a route layer of pitch 0", "agent route over a block with a pitch-0 layer with magic-compat on/off"); fuzz seed fuzz_maze_route/zero_pitch_layer.txt; spec router-maze "Derived search quantities" and "Lazy blockage generation".

### Q-LEGACY-147: Search window of the derived irouter style at the technology's scale
- Kind: native (magic-compat OFF only; Magic never derives a style)
- Status: approved 2026-12-03 (user's standing rule: follow the recommendation; raised by the M10 round 5 AGENT workstream; implemented as recommended)
- Magic behavior: the window defaults are DEF_WINDOW_RATE 500 and DEF_WINDOW_WIDTH 10000, tuned for the scmos irouter style (active pitch 6).
- Evidence: mzrouter/mzInternal.h:71-74, mzrouter/mzTech.c:526-527, scmos/scmos.tech.in:930-937. The derived style copies scmos's per-unit costs; at sky130A's pitch of 56 the window moves about 15 units per bloom, and the agent route took 2989 blooms, 5.1 M paths, a 568 MB search-memory peak and 11.4 s. With the factor 9 it takes 350 blooms, 0.95 M paths, 91 MB and 0.9 s, ending with Done Routing.
- Options: (a) Magic's defaults (fails the 256 MiB agent-route gate) | (b) multiply rate and width by round(smallest positive active pitch / 6), at least 1, each time the style is derived | (c) scale by internal units per micron
- Recommendation: (b).
- Resolution: approved 2026-12-03 as recommended, as implemented: (b), in `IrouteSession::reset_from` (src/core/src/route/iroute/session.cpp, `route::derived_window_scale`); `iroute search` shows the scaled values and written styles are untouched. With magic-compat OFF, `iroute verbosity 2` also prints "  Search memory peak: N bytes" (Magic prints no such line, so ON output is unchanged). Tests in tests/unit/route/iroute/commands_test.cpp and route_test.cpp; spec router-maze-iroute "Derived irouter style" and "Route results".


### Q-LEGACY-97: Plowed subcells use a truncated "unset move" sentinel
- Kind: bug
- Magic behavior: A use's plow move starts as the 64-bit client sentinel `-(2^62 - 4)`. When a cell edge is processed, the move is compared after truncation to `int`, which on 64-bit hosts yields 4, so a cell moves only if its required move exceeds 4 the first time. The "find cells" rule (paint pushing or dragging cells) and the cell rule never queue a use whose move is still the sentinel, so paint never pushes a cell that has not already been moved by the plow itself. Write-back skips uses whose move is the sentinel or 0.
- Evidence: plow/PlowMain.c:1548, plow/PlowRules2.c:1089-1091, plow/PlowYank.c:462, database/DBcellname.c:2095, tiles/tile.h:171-172, utils/magic.h:81
- Options: replicate (cells move only when move > 4 initially; paint never pushes unmoved cells) | fix (unset = "not moved": any positive move counts, paint pushes cells)
- Recommendation: capture LEG-PL-20 first; if confirmed, fix (treat unset as 0) and record the deviation, since the behavior depends on host word size.
- Plan recommendation (m12-plowing, 2026-12-25): compat (judgement J1: Magic bugs that change plowed geometry are compat), confirmed by LEG-PL-20.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m12-plowing`, `docs/decisions/m12-plowing-decision-table.md`)
- Resolution: compat. With `magic-compat` ON Hefesto copies Magic on 64-bit hosts: an unset move compares as 4 when a cell edge is processed, and the find-cells and cell rules never queue a use whose move is unset. With it OFF an unset move means "not moved" (0): any positive move counts and paint pushes or drags unmoved cells. Branch point `plow::engine::unset_move` (design D6). If LEG-PL-20 does not show the truncation (a use moves by 4, or paint pushes an unmoved use), the spec is corrected to what Magic does and the row becomes replicate in both modes; task 2.6 adds the `Verified` line.
- Verified 2026-12-29: LEG-PL-20, golden-capture runs 52512354879, 52512372696 and 52512390658 (Magic 8.3.694 @ fc5daa9e, `-dnull`; the three identical under the case masks): the use of `blk` (bbox (10,0)-(20,10)) stays at x 10 under the box (5,0)-(14,10) (required move 4), moves to x 15 under the box (5,0)-(15,10) (move 5), and the metal1 wire plowed from x 0..3 to 5..8 leaves the unmoved use at x 10. Branch taken: compat as resolved (ON: an unset move compares as 4, and paint never pushes an unmoved use).

### Q-LEGACY-98: Box plow clamps edges to box width + 1
- Kind: quirk
- Magic behavior: The plow rectangle is widened by 1 to the left to catch edges under the plow's left side, and the queue's per-edge distance clamp is taken from the widened rectangle, so an edge may move up to (box width + 1) instead of the box width.
- Evidence: plow/PlowMain.c:690-694, plow/PlowMain.c:751, plow/PlowQueue.c:170-180
- Options: replicate | fix (clamp to box width)
- Recommendation: replicate; it only matters when the layout already violates rules.
- Plan recommendation (m12-plowing, 2026-12-25): compat (J1). The intended clamp is the box width.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m12-plowing`, `docs/decisions/m12-plowing-decision-table.md`)
- Resolution: compat. ON: the plow distance of a box plow is the box width plus 1, as Magic. OFF: it is the box width. Branch point `plow::engine::box_plow_distance`.

### Q-LEGACY-99: Boundary overshoot for edges left of the boundary
- Kind: bug
- Magic behavior: For a moving edge whose original x is left of the boundary, the recorded overshoot is `max(newx, boundary.xbot) - x`, which is positive (at least the distance to the boundary) even when the edge never reaches the boundary. Any such move therefore shrinks the plow and forces another pass, possibly repeatedly.
- Evidence: plow/PlowMain.c:1380-1385
- Options: replicate | fix (`max(0, newx - boundary.xbot)` or "edges left of the boundary may not move")
- Recommendation: capture a golden case (LEG-PL-19) before deciding; document the chosen semantics.
- Plan recommendation (m12-plowing, 2026-12-25): compat (J1). The tutorial (`doc/latexfiles/tut3.tex`: "subsequent plows will only affect the area inside this boundary") says material outside the boundary must not move, so the overshoot of an edge left of the boundary is its whole move.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m12-plowing`, `docs/decisions/m12-plowing-decision-table.md`)
- Resolution: compat. ON: an edge left of the boundary records `max(newx, Bd.xbot) - x`, as Magic. OFF: it records `newx - x`. LEG-PL-19 confirms the ON value; task 2.6 adds the `Verified` line. Branch point `plow::engine::boundary_overshoot`.
- Verified 2026-12-29: LEG-PL-19, golden-capture runs 52512354879, 52512372696 and 52512390658 (Magic 8.3.694 @ fc5daa9e, `-dnull`; the three identical under the case masks): with the boundary (10,0)-(40,20) and the box (0,0)-(20,20), Magic prints `Reduced plow size to stay within the boundary.`, the box ends at (0,0)-(2,20) and neither wire moves: the metal1 edge at x = 2, left of the boundary, records an overshoot of 18, which shrinks the plow to width 2. This matches the ON formula `max(newx, Bd.xbot) - x`; here newx (20) is past Bd.xbot, so the OFF formula gives the same 18 and the case does not separate the modes. Branch kept: compat as resolved.

### Q-LEGACY-100: Penumbra-only rules are applied in the umbra
- Kind: quirk
- Magic behavior: Edge rules whose corner types differ from their right types generate an extra rule flagged "penumbra only", but the flag is checked only by the inside-sliver rule; umbra, penumbra and sliver rules apply these rules everywhere, so plowing is more conservative than the DRC rule.
- Evidence: plow/PlowTech.c:536-547, plow/PlowRules3.c:218, plow/PlowMain.c:1700-1735
- Options: replicate | fix (skip penumbra-only rules in the umbra)
- Recommendation: replicate for geometric compatibility.
- Plan recommendation (m12-plowing, 2026-12-25): compat (J1). The flag's name and the inside-sliver rule's use of it state the intent.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m12-plowing`, `docs/decisions/m12-plowing-decision-table.md`)
- Resolution: compat. ON: only the inside-sliver rule honours the penumbra-only flag, as Magic. OFF: the umbra width and umbra spacing rules (rules 2 and 3) also skip penumbra-only rules; the penumbra and sliver rules are unchanged. Branch point `plow::rules::umbra_rule_filter`.

### Q-LEGACY-101: touching_illegal spacing rule uses the wrong outline set
- Kind: bug
- Magic behavior: For `spacing A B d touching_illegal`, the forward rules (LHS in A) get outline types `T(q) ∩ B` instead of `T(q) ∩ A` (both directions use the complement of the reverse right-hand set), so the penumbra and sliver outlines are traced around the wrong material.
- Evidence: plow/PlowTech.c:380-395
- Options: replicate | fix (use A for the forward rules)
- Recommendation: replicate; compatibility of plowed geometry depends on it.
- Plan recommendation (m12-plowing, 2026-12-25): compat (J1).
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m12-plowing`, `docs/decisions/m12-plowing-decision-table.md`)
- Resolution: compat. ON: the forward rules of `spacing A B d touching_illegal` get outline types `T(q) ∩ B`, as Magic. OFF: they get `T(q) ∩ A`. The `*plow techshow` dump (Q-LEGACY-59) shows the difference. Branch point `plow::tech::touching_illegal_outline`.

### Q-LEGACY-102: Inside-sliver rule searches original, not final, coordinates
- Kind: quirk
- Magic behavior: The search for violating material in the inside-sliver rule is named a "final area" search but uses the original tile coordinates, ignoring moves already recorded.
- Evidence: plow/PlowRules3.c:393-401
- Options: replicate | fix (search using trail/lead coordinates)
- Recommendation: replicate.
- Plan recommendation (m12-plowing, 2026-12-25): compat (J1). The search is named a final-area search in Magic's source.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m12-plowing`, `docs/decisions/m12-plowing-decision-table.md`)
- Resolution: compat. ON: the search uses original tile coordinates, as Magic. OFF: it uses final coordinates (a tile qualifies when `[trail, lead] × [bottom, top]` overlaps `X × Y`, and the test is `trail(T') >= X.xbot`); the atomized area is unchanged. Branch point `plow::rules::inside_sliver_coords`.

### Q-LEGACY-103: Jog horizon extends to the horizon on a tile boundary
- Kind: quirk
- Magic behavior: The upward jog-horizon walk stops when the next left tile starts at or beyond the horizon; if a left tile ends exactly at the horizon the edge is extended to the horizon even though the boundary continues straight there, which creates a jog at the horizon. Whether this happens depends on where the canonical tiling splits the left-hand material.
- Evidence: plow/PlowMain.c:1205-1240
- Options: replicate | fix (extend only to real jogs)
- Recommendation: replicate.
- Plan recommendation (m12-plowing, 2026-12-25): compat (J1). The horizon exists to reach a real jog, so a walk stopped only by the horizon should not extend the edge.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m12-plowing`, `docs/decisions/m12-plowing-decision-table.md`)
- Resolution: compat. ON: as Magic. OFF: an end of the edge is extended only when the walk stopped at a real jog of the LHS outline (a tile that does not continue the boundary); a walk stopped only by the horizon leaves that end unextended. Branch point `plow::engine::jog_horizon_end`.

### Q-LEGACY-104: Labels are not moved by straightening
- Kind: quirk
- Magic behavior: `straighten` (and automatic straightening after a plow) repaints the changed paint but never moves labels, so labels on straightened material can end up off their paint. Magic's TODO lists "Move labels with straighten".
- Evidence: plow/PlowMain.c:332-436, plow/TODO
- Options: replicate | fix (apply the plow label rule to straightened tiles)
- Recommendation: fix (UI-visible defect with no data-format impact), recorded as a deviation.
- Plan recommendation (m12-plowing, 2026-12-25): compat (J1), replacing the entry's "fix in both modes": label positions are saved in the `.mag`, so they are output values and ON keeps Magic's.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m12-plowing`, `docs/decisions/m12-plowing-decision-table.md`)
- Resolution: compat. ON: straightening (the command and the pass after a plow) never moves labels, as Magic. OFF: labels on straightened tiles are moved by the plow's label rule ("Result write-back" step 3) and then re-attached by label adjustment. Branch point `plow::jogs::move_labels`.

### Q-LEGACY-105: Incremental loading may hide material from the plow
- Kind: ambiguity
- Magic behavior: Plowing works on a lazily grown copy of the edit cell. Growth is triggered by heuristic margins (1 unit around rule areas, H around edges); searches that reach beyond the loaded area without triggering growth see space. The real-width search extends to the cell's bounding box and is retried after growth.
- Evidence: plow/PlowYank.c:107-220, plow/PlowMain.c:1745-1790
- Options: replicate the loading heuristics exactly | load the whole cell
- Recommendation: load the whole cell, and use golden cases with distant material (LEG-PL-21) to detect any divergence.
- Plan recommendation (m12-plowing, 2026-12-25): platform, with a conditional branch settled by the captures.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m12-plowing`, `docs/decisions/m12-plowing-decision-table.md`)
- Resolution: platform. Hefesto loads the whole edit cell (its bounding box grown by H) into the working planes, in both modes. If a capture (LEG-PL-21 or any other) shows Magic's lazy loading hiding material and so changing the result, the row becomes compat: ON emulates Magic's loading and growth rules (`plow::plane::magic_yank_policy`), OFF keeps the whole cell. Task 2.6 records what the captures show.
- Verified 2026-12-29 (pending): golden-capture runs 52512354879, 52512372696 and 52512390658 (Magic 8.3.694 @ fc5daa9e, `-dnull`; the three identical under the case masks) captured every LEG-PL case; whether Magic's lazy loading hid material shows only when Hefesto's whole-cell engine replays them, so the row is judged by task 8.2's replays (a replay that differs only through loaded area makes the row compat as resolved).

### Q-LEGACY-148: Route distances past int range in the maze engine
- Kind: bug (crafted input)
- Status: approved 2026-12-03 (standing rule of 2026-11-25 for crafted-input resource limits; raised by the M10 round 5 review fix pass; implemented as recommended)
- Magic behavior: the mzrouter adds and multiplies route-type widths, spacings and the minimum pitch (bloats, the bounds halo, `30 * min_pitch`, the context radius) in `int`; a crafted style with huge values overflows (undefined behaviour in C).
- Evidence: mzrouter/mzTech.c, mzrouter/mzInit.c (bounds increment), mzrouter/mzBlock.c (bloats)
- Options: (a) cap each width, length and spacing once when the style is loaded | (b) saturate every sum in the engine | (c) replicate
- Recommendation: (a) with `kMaxRouteDistance` = 2^25 (a `static_assert` checks that 30 x the pitch fits an int); (b) costs about 16k instructions per route and broke the instruction gate on LEG-MZ-07 and -29.
- Resolution: approved 2026-12-03 as recommended: (a), in `load_style` (src/core/src/route/maze/), both magic-compat modes; `route::derived_window_scale` sums the pitch in 64 bits. Regression tests in tests/unit/route/maze/ fail without the fix.

### Q-LEGACY-149: M12 scope cut: remove the legacy tools no Hefesto feature needs
- Kind: scope
- Status: approved 2026-12-03 (user decision)
- Magic behavior: Magic 8.3.694 ships a channel router (`route`, `channels`), a gate-array router (`garoute`), the `net2ir` converter, a netlist window and tool, an IRSIM/rsim interface (`getnode`, `rsim`, `irsim`), an optional Scheme interpreter and an OpenAccess stub. Roadmap M12 "Legacy tools" planned all of them with `plow`.
- Evidence: router/, garouter/, grouter/, gcr/, net2ir/, netmenu/, sim/, lisp/, oa/; `docs/roadmap.md` M12 (before 2026-12-03)
- Options: (a) remove `router-channel`, `router-gate-array`, `router-net2ir`, `netlist-window`, `irsim-interface`, `scheme-interpreter` and `openaccess` from scope, keep `plow`, and move the parts working features use to the specs that own them | (b) keep M12 as planned
- Recommendation: (a). Nothing is lost: digital place-and-route comes from M10's digital flow (LibreLane/OpenROAD); analog and netlist routing from the maze router, `iroute` and the `mazeroute` netlist script; simulation from M9's ngspice; netlist checking from LVS.
- Resolution: approved 2026-12-03 (user decision): (a). M12 becomes "Plowing" only, with lower priority, scheduled after M11; `straighten` is unchanged. OpenSpec change `m12-legacy-scope` deletes the seven capabilities, retires golden cases LEG-CH-01..26, LEG-GA-01..07, LEG-N2I-01..02, LEG-NL-01..10 and LEG-SIM-01..07 (ids never reused) and marks the entries above that concern only removed capabilities `Moot`. The `.net` format that `mazeroute` reads is specified in `scripting-auxiliary-tools` ("Netlist file format for maze routing"). `docs/reference/magic/*` stays as informative reference.

### Q-LEGACY-150: The `router` technology section without the channel router
- Kind: scope
- Status: approved 2026-12-03 (user decision)
- Magic behavior: RtrTechLine checks every `router` line and reports malformed ones without failing the load; RtrTechFinal then derives the contact offset and the paint and subcell separations, which only the router and `route tech` use. Plot reads the `layer1`/`layer2` widths for the PostScript label offset.
- Evidence: router/rtrTech.c:70-445, plot/plotPS.c (RtrMetalWidth, RtrPolyWidth)
- Options: (a) keep parsing and checking the section with Magic's messages in both modes, keep the raw lines, drop the derived values | (b) keep the derived values too | (c) skip the section silently
- Recommendation: (a): technology files keep loading with the same messages, and nothing reads the derived values once `route tech` is gone.
- Resolution: approved 2026-12-03 (user decision): (a). "Router technology section grammar" moves to `tech-file-format`; `src/core/src/tech/router_section.cpp` reports TECH-ROUTER-001 (and the type-name lookup's TECH-LINE-001) and never rejects a line, in both magic-compat modes. Test `tests/unit/tech/router_section_test.cpp` (messages, both modes, the reference PDK tech files and `scmos.tech`).

### Q-LEGACY-151: Magic commands of the removed capabilities
- Kind: scope
- Status: approved 2026-12-03 (user decision)
- Magic behavior: Magic's Tcl build registers `route`, `channels`, `garoute`, `getnode`, `netlist`, `*garoute`, `*groute` and `*seeflags` in the layout client, 19 commands in the netlist client (`add` … `writeall`), opens a netlist window with `specialopen netlist`, and defines the Tcl `irsim` helper. `rsim`, `startrsim` and `simcmd` exist only in the non-Tcl build (`--disable-rsim` is forced with Tcl).
- Evidence: dbwind/DBWcommands.c:398, 613-627, 671-699; netmenu/NMmain.c:480-548; tcltk/magic.tcl.in:94-106; scripts/configure.in:1288-1303
- Options: (a) keep every Tcl-build command registered and fail with one new code and one message in both modes | (b) unregister them | (c) keep the earlier per-command stubs (UI-CLIENT-002, VIEW-CLIENT-001, SCRIPT-BIND-005)
- Recommendation: (a): scripts find the commands, `magic::<cmd>` registration stays as in Magic, and the message names the decision.
- Resolution: approved 2026-12-03 (user decision): (a). UI-SCOPE-001, `<cmd>: not supported in Hefesto (removed from scope 2026-12-03; see docs/roadmap.md M12)`, for the eight layout commands, the netlist client's 19 commands, `specialopen netlist`, `send netlist` and `irsim`; `rsim`, `startrsim` and `simcmd` are not registered. A netlist-client command run from a layout window keeps Magic's quiet dispatch failure (scripting-api, SCRIPT-API-06). VIEW-CLIENT-001 and SCRIPT-BIND-005 are retired. Requirement `ui-command-dispatch` "Commands of removed capabilities"; tests `tests/unit/ui/removed_commands_test.cpp` and the updated `redisplay_test`, `tools_test`, `output_test`.

### Q-LEGACY-152: Node naming without the IRSIM interface
- Kind: scope
- Status: approved 2026-12-03 (user decision)
- Magic behavior: `getnode` prints the hierarchical node names of the selected paint (SimGetNodeName, efPreferredName); Hefesto's simulation probes and net-name map use the same naming rule (Q-SIM-24), but `getnode` itself was never implemented.
- Evidence: sim/SimExtract.c:723-846, sim/SimDBstuff.c:431-540, commands/CmdFI.c:1152-1270; `src/core/include/hefesto/sim/probe/probe.hpp`
- Options: (a) move "Hierarchical node names" and "Node name preference order" to `simulation-ui-and-crossprobe` and remove `getnode` with the rest of `irsim-interface` | (b) keep `getnode` and move it too
- Recommendation: (a): `getnode` is not implemented, so removing it breaks nothing; the naming that probes use is kept as specified.
- Resolution: approved 2026-12-03 (user decision): (a). The two requirements move to `simulation-ui-and-crossprobe` (without the alias output and the `getnode` command wording); "Fast node names", "Abort names" and the `getnode` command are removed, and `getnode` fails with UI-SCOPE-001 (Q-LEGACY-151). The `sim::node_name` tests are retagged.

### Q-LEGACY-153: Lazy blockage generations of one maze route are unbounded
- Kind: bug (crafted input)
- Status: approved 2026-12-28 (user's standing rule of 2026-12-02: follow the recommendation; raised by the nightly fuzz run 52043769485, fuzz_maze_route timeout; input limits are pre-approved with the recommended value)
- Magic behavior: a bloom's straight extension continues while the path cost stays below the bloom's maximum, which for the first bloom is the initial estimate. With one route layer whose hCost is huge and whose vCost is 1 (the fuzz input: `layer m1 6234256 1`, terminals 100 apart), the estimate is 100 x 6234256 and the run heads down the plane two cost units per unit of length; it stops at every bounds edge to generate blockage one bounds increment further (`mzExtendBlockBounds`), so it makes about 1.7 million lazy generations before reaching the plane's edge. Magic has no bound but the user's interrupt; Hefesto's search-memory limit (Q-LEGACY-48) ends it only after the path records fill the budget: 262,069 generations and 10+ s per route in the fuzz harness at 32 MiB, minutes at the 1 GiB default.
- Evidence: mzrouter/mzSearch.c (straight stack, `mzBloomMaxCost`), mzrouter/mzBlock.c:660-670 (mzExtendBlockBounds), mzrouter/mzXtndUp.c:111-165; nightly run 52043769485, artifact fuzz_maze_route-timeout-2c98bb279358
- Options: (a) a per-route limit on lazy blockage generations, `RunControls::blockage_generation_limit` (default 65,536 = 2^16, 0 = no limit), checked after each generation; reaching it ends the search as an interrupt (as Q-LEGACY-48) and reports `ROUTE-MZ-009`, in both modes | (b) cap the length of one straight run | (c) no limit, as Magic (the memory limit only)
- Recommendation: (a) with 65,536. Golden LEG-MZ routes make at most 23 generations and the agent block route about 20 (`agent_route_test`), so no route that completes in Magic within minutes is affected and the ON-mode goldens are unchanged; the check is one comparison per generation (no cost on LEG-MZ-07). (b) would change where paths stop and thus Magic's results.
- Resolution: approved 2026-12-28 as recommended: (a), `Engine::check_generations` (src/core/src/route/maze/search.cpp), `EndReason::generation_limit`, `ROUTE-MZ-009` (`Blockage generation limit (<n>) reached.`), both magic-compat modes; fuzz_maze_route sets 8,192 as it sets its bloom and memory limits. Tests in tests/unit/route/maze/interface_test.cpp; fuzz seed fuzz_maze_route/regress-timeout-2c98bb27935819d86f7314660fd644a252527e16; spec router-maze "Maze search safety and limits".

Rows Q-LEGACY-55 to Q-LEGACY-65 were raised on 2026-12-25 by `openspec/changes/m12-plowing` for plowing behaviour the spec leaves undecided or describes wrongly. Each was approved on 2026-12-25 with its recommended option under the user's standing rule of 2026-12-02 (follow the recommendation); the input-limit row (Q-LEGACY-56) is also pre-approved with the recommended values. The decision table is `docs/decisions/m12-plowing-decision-table.md`.

### Q-LEGACY-55: `plow selection` takes its direction in root coordinates
- Kind: bug
- Magic behavior: the box form of `plow` maps its direction from root to edit-cell orientation, but `plow selection DIR [AMOUNT]` and the box-to-point form pass the direction unmapped to the selection plow, which works in edit-cell coordinates. When the edit cell is rotated or mirrored in the root (editing a subcell in place), the selection is plowed in another direction than the one named, while the box is moved in the named root direction.
- Evidence: plow/PlowCmd.c:139-147 (box plow: `GeoTransPos(&RootToEditTransform, dir)`), plow/PlowCmd.c:226-290 (selection: no transform), plow/PlowMain.c:448-470 (`plowSetTrans(direction)` on edit-cell geometry)
- Options: (a) compat: ON copies Magic, OFF maps the direction to edit-cell orientation as the box plow does | (b) fix in both modes | (c) replicate
- Recommendation: (a). The captured case LEG-PL-26 (a subcell rotated 90° and edited in place, `plow selection right 4`) confirms the ON behaviour.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m12-plowing`)
- Resolution: compat. ON: the selection plow's direction is used unmapped, as Magic. OFF: it is mapped from root to edit-cell orientation, as the box plow's is; the box still moves in the named root direction. Branch point `plow::cmd::selection_direction`. If LEG-PL-26 shows Magic mapping the direction, the row becomes replicate (no branch) and the `Verified` line says so.
- Verified 2026-12-29 (inconclusive): LEG-PL-26, golden-capture runs 52512354879, 52512372696 and 52512390658 (Magic 8.3.694 @ fc5daa9e, `-dnull`; the three identical under the case masks): `plow selection right 4` in the rotated use edited in place moved the box to (51,0)-(54,20) (root direction, as specified) but left `sub` unchanged, so the capture shows neither the unmapped nor the mapped plow of the wire. The approved branch stays as resolved (ON unmapped, OFF mapped); LEG-PL-26 is re-authored and captured again with task 10.1 (selection plow) before the row is confirmed.

### Q-LEGACY-56: Plow input limits
- Kind: bug (crafted input)
- Magic behavior: `plow horizon N` stores any integer; the jog-horizon walk computes `ytop + N` and `ybot - N` in `int`, which overflows for N near 2^31 (undefined behaviour). `plow selection DIR AMOUNT` adds the amount and the halo to the loaded area in `int` with the same risk. Negative horizons are stored and act as 0.
- Evidence: plow/PlowCmd.c:179-186, plow/PlowMain.c:1192-1196, plow/PlowMain.c:876-880
- Options: (a) clamp the horizon to infinity (`2^30 - 4`) when larger, keep negative values (they act as 0, as Magic), and refuse a selection distance or box whose plowed area would leave the usable plane (`|coordinate| <= 2^30 - 4`) with `PLOW-LIMIT-001` and no change, in both modes | (b) saturate every sum in the engine | (c) replicate
- Recommendation: (a). One check at the command boundary keeps the engine's arithmetic in range; (b) costs a check per edge.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; input limits are also pre-approved with the recommended values; planned by `openspec/changes/m12-plowing`)
- Resolution: fix in both modes, option (a): a horizon above `2^30 - 4` is stored as infinity and printed as `Jog horizon set to infinity.`; a plow whose loaded or plowed area would leave the usable plane fails with `PLOW-LIMIT-001` (`plow: the plowed area would leave the usable coordinate range`) and changes nothing. Requirement "Plow input limits" (ADDED by the change).

### Q-LEGACY-57: Plowing moves locked cell uses
- Kind: bug
- Magic behavior: a locked use "cannot be moved, copied, edited, rotated". Selection already skips locked uses, but the box plow's initial cell edges, the find-cells rule and the cell rule move any use, locked or not.
- Evidence: database/database.h.in:496-499 (CU_LOCKED), select/selOps.c:245 and :1120 (selection skips locked uses), plow/ (no test of the flag)
- Options: (a) compat: ON moves locked uses as Magic; OFF fails a plow that would move a locked use with `PLOW-LOCK-001` naming the use, and changes nothing | (b) compat with OFF treating a locked use's move as a boundary overshoot (the plow is reduced until no locked use moves) | (c) replicate
- Recommendation: (a). The check is one test at write-back time and the outcome is plain; (b) would reuse the boundary loop but print a misleading "boundary" message or need a new one.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m12-plowing`)
- Resolution: compat, option (a). ON: locked uses move like others, as Magic (LEG-PL-27). OFF: if the result would move a locked use, the plow (or the selection plow) fails with `PLOW-LOCK-001` (`plow: the plow would move locked cell use <id>; nothing was changed`) and the layout is unchanged. Branch point `plow::engine::locked_use_check`. Requirement "Locked cell uses in plowing" (ADDED).

### Q-LEGACY-58: Interrupting a plow or a straighten, and undo
- Kind: platform
- Magic behavior: an interrupt during a plow drains the edge queue without processing it and skips the write-back, so the layout is unchanged; the straightening pass after it is skipped. `straighten` (and the pass after a plow) never tests for an interrupt. A plow, with its straightening pass, is one undo event of the command.
- Evidence: plow/PlowMain.c:567-568, :628, :769, :941; plow/PlowJogs.c (no interrupt test)
- Options: (a) the session's interrupt flag is polled per popped edge and per straightening attempt; an interrupted plow or straighten changes nothing (the straightening pass of an interrupted plow does not run, and an interrupt during that pass keeps the plow and drops the pass), the command ends with `[Interrupted]`; a plow with its pass is one undo step; both modes | (b) as Magic: straighten not interruptible
- Recommendation: (a). It only changes timing and what a user can stop, never a result that completes.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m12-plowing`)
- Resolution: platform, option (a), both modes. Requirement "Plow interruption and undo" (ADDED).

### Q-LEGACY-59: The `*plow` wizard command
- Kind: ambiguity
- Magic behavior: `*plow` has 22 debugging subcommands (`techshow`, `shadow`, `outline`, `trail`, `split`, `random`, ...). `*plow techshow [file]` prints the derived width and spacing rule tables (`plowTechShow`), the only text dump of them. LEG-PL-10 needs that dump; Hefesto registers `*plow` as unavailable.
- Evidence: plow/PlowTest.c:100-130, :246-261; plow/PlowTech.c:983-1045
- Options: (a) implement `*plow techshow [file]` with Magic's exact text, keep every other subcommand unavailable (DB-CMD-008), both modes | (b) keep `*plow` unavailable and test the tables through unit tests only | (c) implement all subcommands
- Recommendation: (a). The dump makes the rule derivation (the base of every plow result) comparable with Magic on scmos and the three PDKs at little cost; the other subcommands are tile-level debugging with no user value.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m12-plowing`)
- Resolution: option (a). "Plow diagnostics" is MODIFIED: `*plow techshow` is exact; LEG-PL-10 is re-authored to use it and LEG-PL-28..30 run it on sky130A, gf180mcuD and ihp-sg13g2. A file argument follows the file-write rules of other commands (iPadOS sandbox, plugin class `denied` for `*` commands).

### Q-LEGACY-60: `Type ":plow help" for help.` after a wrong argument count
- Kind: doc-mismatch
- Magic behavior: every other `plow` error ends with `  Type "plow help" for help.`; the wrong-argument-count error alone prints `Type ":plow help" for help.` (a leftover of the old `:` command prefix). The spec omitted that line.
- Evidence: plow/PlowCmd.c:168-173
- Options: (a) compat: ON prints Magic's line, OFF prints `Type "plow help" for help.` | (b) replicate | (c) fix in both modes
- Recommendation: (a), following the standing compat rule for text that scripts may match.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m12-plowing`)
- Resolution: compat, option (a). "plow command" is MODIFIED to list the line. Branch point `plow::cmd::help_hint`. LEG-PL-09 and LEG-PL-31 capture it.

### Q-LEGACY-61: Rule reduction compares the rules' origin flags
- Kind: quirk
- Magic behavior: plow rules carry, besides the width and penumbra-only flags, three debugging flags naming their origin (`edge`, `edge4way`, the backward part of `edge4way`). The bin reduction deletes a rule only when the flags are equal, debugging flags included, so an `edge` rule and an equal `spacing` rule both stay. The spec said "equal flags" with only width and penumbra-only defined.
- Evidence: plow/plowInt.h:197-202, plow/PlowTech.c:517, :533, :546, :609, :710-720, :1000-1015
- Options: (a) replicate: the origin flags are part of a rule and of the equality test, in both modes | (b) compare only the width and penumbra-only flags
- Recommendation: (a). Two rules that differ only in origin flags act identically, so the plowed geometry does not depend on the choice; (a) keeps the `*plow techshow` dump identical to Magic's.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m12-plowing`)
- Resolution: replicate in both modes. "Plowing rules derived from DRC" is MODIFIED to define the origin flags and their printing.

### Q-LEGACY-62: Technologies whose `plowing` section lists nothing
- Kind: ambiguity
- Magic behavior: the pinned sky130A, gf180mcuD and ihp-sg13g2 technologies have an empty `plowing` section, so only contacts are fixed: plowing through a transistor stretches its gate, and no type drags or stays covered. Magic says nothing.
- Evidence: plow/PlowTech.c:769-895; sky130A.tech, gf180mcuD.tech, ihp-sg13g2.tech `plowing` sections at the pins of `scripts/fetch_pdk.py`
- Options: (a) use the technology as it is in both modes; with `magic-compat` OFF, the first plow or straighten of a session in such a technology prints one note, `plow: this technology's plowing section marks no type fixed, covered or drag; devices may be stretched` | (b) ship Hefesto overlays for the three PDKs that mark device types fixed, covered and drag | (c) as Magic, no note
- Recommendation: (a). Plowing stays a function of the technology file, as in Magic, and OFF tells the user why a device stretched; (b) would make Hefesto results differ from Magic on PDKs and needs a per-PDK review of device types.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m12-plowing`)
- Resolution: option (a). The note (`PLOW-TECH-002`, a note, not an error) prints with `magic-compat` OFF only. Branch point `plow::cmd::empty_section_note`. `docs/guides/plowing.md` explains the limitation.

### Q-LEGACY-63: Desktop entry points for plowing
- Kind: ambiguity
- Magic behavior: Magic's Tcl wrapper has no menu entry, button or default key binding for `plow` or `straighten`; users type the commands. The plow boundary is drawn as a dotted highlight.
- Evidence: tcltk/wrapper.tcl (no plow entries), plow/PlowMain.c:189-330 (boundary highlight)
- Options: (a) no new menu entries: the commands, macros the user binds, the boundary highlight and the MCP tool of Q-LEGACY-64 | (b) an Edit > Plow submenu (directions, selection, straighten, boundary, jogs) that runs the commands | (c) a Plow panel
- Recommendation: (a). The wrapper menus mirror Magic's (`gui::wrapper_menus`), plowing is a lower-priority milestone, and (b) can be added later without changing the engine.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m12-plowing`)
- Resolution: option (a). The desktop draws the plow boundary highlight (`ui-feedback-and-highlights` registration order); no board or menu change.

### Q-LEGACY-64: An MCP tool for plowing
- Kind: ambiguity
- Magic behavior: none (Hefesto feature). The M11 MCP server exposes curated tools (`paint`, `erase`, `route`, ...), not raw commands, so external agents cannot plow until a tool exists.
- Evidence: `src/core/src/mcp/tools/catalogue/edit.cpp`, `run.cpp`; capability `agent-mcp-server`
- Options: (a) one edit-class tool `plow` with `rect` (µm), `direction`, optional `layers`, optional `mode` (`box`, default, or `straighten`), running `box values <rect>; plow <direction> [<layers>]` or `straighten <direction>` and returning the changed area and any reduction message | (b) no tool in M12 | (c) also `plow selection` and the boundary
- Recommendation: (a). It lets an agent open space or compact a region with one approved edit, the user's MCP goal; selection and boundary need state the agent cannot see well, so they stay out.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m12-plowing`)
- Resolution: option (a). `agent-mcp-server` gains the requirement "Plow tool" (ADDED by the change); golden MCP-TOOL-38 and -39 replay it.

### Q-LEGACY-65: Plow performance targets
- Kind: ambiguity
- Magic behavior: none specified; roadmap M13 asks that batch runs be no slower than Magic.
- Evidence: `docs/roadmap.md` M13 Performance; `hefesto-performance`
- Options: (a) a `plow-bench` job in `perf.yml` on three workloads (LEG-PL-21's 40-wire chain plowed right, the tutorial cell tut3d compacted right, a 20-cell sky130_fd_sc_hd row compacted left), as the plot and maze-route gates do: on the Linux x86_64 runner each workload takes at most Magic 8.3.694's callgrind instruction count for the same commands, measured by subtraction (the script with the plow minus the same script without it); once Hefesto's count is recorded as the baseline, at most the baseline + 2 %; wall times reported for information | (b) no gate | (c) a wall-time gate against Magic on the runner
- Recommendation: (a). It is the established gate of `hefesto-performance` ("Plot and maze-route throughput") and meets the roadmap's "no slower than Magic"; wall time on shared runners is too noisy to gate on.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m12-plowing`)
- Resolution: option (a). `hefesto-performance` gains "Plow throughput" (ADDED by the change).

### Q-LEGACY-154: Plow rule distances ignore the DRC style's `scalefactor`, and maxDist drifts on a rescale
- Kind: quirk
- Magic behavior: the plow rules are built from the raw distances of the `drc` lines (`atoi`); `drcTechFinalStyle` divides the DRC distances by the style's `scalefactor`, but nothing scales the plow distances, so with `scalefactor N` (sky130A and ihp-sg13g2 use 10, gf180mcuD 50) every plow distance is N times the DRC distance it comes from. `DRCTechScale` then "reverts" the plow distances with the style factor (up by N, down by D) although they were never scaled, and multiplies `plowMaxDist` by the new absolute factor D'/N' on every rescale (never reverted), so after `scalegrid 1 2` then `scalegrid 2 1` maxDist is twice the largest rule distance. maxDist bounds several search areas of the engine, so both change plowed geometry.
- Evidence: plow/PlowTech.c:180-640 (`atoi` distances), :643-669 (`PlowDRCFinal`), :898-977 (`plowScaleUp`, `plowScaleDown`, `DRCPlowScale`); drc/DRCtech.c:4221-4230 (`drcTechFinalStyle`), :4550-4590 (`DRCTechScale`); found by m12-plowing round 1 (task 4.3) while porting the rescale.
- Options: (a) compat: ON as Magic; OFF the plow distances get the style factor at compile time exactly as the DRC distances do (scaled up by D, down by N, rounded up, with the remainder kept), so Magic's revert step becomes exact, and maxDist is recomputed from the rule distances after every rescale | (b) replicate in both modes | (c) fix in both modes
- Recommendation: (a). It follows J1 (compat for Magic quirks that change plowed geometry); OFF makes a plow keep the DRC distances it is derived from, which is the intended behaviour, and LEG-PL-28..30 still dump Magic's tables with magic-compat ON.
- Status: approved 2026-12-27 (user's standing rule of 2026-12-02: follow the recommendation; raised by `openspec/changes/m12-plowing` round 1)
- Resolution: compat, option (a). Branch points: `StyleCompiler::finish` (the OFF scaling, `drc/rules/compiler.cpp`) and `plow::PlowRuleTables::recompute_max_dist` (called by `drc/rules/style.cpp` `rescaled_plow` with magic-compat OFF). "Plowing rules derived from DRC" amended.

### Q-LEGACY-155: Plow rule tables take the lines of every DRC style and variant
- Kind: quirk
- Magic behavior: the plowing client of the `drc` section (`PlowDRCLine`) is registered on the whole section and sees every line, whatever `style` or `variant` the DRC reader is loading, so the plow tables are the union of the rules of every style (sky130A has `drc(fast)`, `drc(full)`, `drc(routing)` variants); a rule of a style that is not loaded still constrains plowing.
- Evidence: utils/main.c:680-684 (two clients on `drc`), plow/PlowTech.c:180-213 (`PlowDRCLine` ignores styles), drc/DRCtech.c (`DRCTechLine` filters by style); found by m12-plowing round 1 (task 4.2).
- Options: (a) compat: ON every line of the section; OFF only the rule lines of the DRC style being compiled, so `drc style` switches the plow tables with the DRC rules | (b) replicate in both modes | (c) fix in both modes
- Recommendation: (a). J1 again: the union changes plowed geometry, and design J3 already keeps one table per DRC style, which OFF makes meaningful.
- Status: approved 2026-12-27 (user's standing rule of 2026-12-02: follow the recommendation; raised by `openspec/changes/m12-plowing` round 1)
- Resolution: compat, option (a). Branch point: `StyleCompiler::line` (`drc/rules/compiler.cpp`: `plow_line` runs for every line with magic-compat ON, for the lines `drc_line` handed to the style's rules with it OFF). "Plowing rules derived from DRC" amended.

### Q-LEGACY-156: The real-width rule list holds at most 100 rules
- Kind: limit
- Magic behavior: `plowBuildWidthRules` copies the width bin of an edge into a static array of `MAXRULES` (100) entries and stops copying at the hundredth, so the width rules of a bin beyond the first 100 (in list order) are never applied by the umbra and penumbra width rules (2, 4, 6). After bin reduction only a crafted technology (more than 100 `width` lines with distinct type sets over one type pair) reaches it.
- Evidence: plow/PlowMain.c:1754-1781 (`widthRuleList[MAXRULES]`, the copy loop), plow/plowInt.h:56 (`MAXRULES 100`); found by m12-plowing round 2 (task 6.3).
- Options: (a) keep the cap of 100 in both modes (an input limit) | (b) compat: ON as Magic, OFF no cap
- Recommendation: (a). It is a bound on crafted input that no real technology reaches, so it belongs with the input limits of Q-LEGACY-56 rather than a magic-compat branch.
- Status: approved 2026-12-29 (user's standing rule of 2026-12-02: follow the recommendation; crafted-input limits are pre-approved at the recommended value in both modes; raised by `openspec/changes/m12-plowing` round 2)
- Resolution: option (a). `plow::kMaxRealWidthRules` (100) in `plow::real_width_rules`, both modes. No spec change: "Real width" describes the list, and the cap is not reachable by a technology with fewer than 101 width rules on one type pair.

### Q-LEGACY-157: The "Contact couples planes" scenario names rule 23 for a contact on the LHS
- Kind: spec erratum (spec team)
- Magic behavior: for an edge `m2contact | space` whose contact is on the left, Magic applies `prContactLHS` (rule 22, "LHS is contact"), not `prContactRHS` (rule 23, "RHS is contact"); the scenario's outcome (the metal2 edge at x = 14 queued to 20) is what rule 22 produces. The scenario text says "rules 19 and 23".
- Evidence: plow/PlowMain.c:2185-2190 (the two contact rows of the rule table), plow/PlowRules2.c:320-348; `openspec/specs/plow/spec.md` "Covered, fixed, drag and contact rules", scenario "Contact couples planes"; found by m12-plowing round 2 (task 7.3).
- Options: (a) the spec owner amends the scenario to "rules 19 and 22"; the implementation tests rules 19 and 22 meanwhile | (b) leave the text
- Recommendation: (a). The outcome stated by the scenario is right; only the rule number is wrong.
- Status: approved 2026-12-29 (user's standing rule of 2026-12-02: follow the recommendation; raised by `openspec/changes/m12-plowing` round 2)
- Resolution: option (a). Open for the spec owner: the scenario text is not changed by the implementation round; `tests/unit/plow/search_rules_test.cpp` "Contact couples planes" runs rules 19 and 22.
