## Context

M12 "Legacy tools" listed eight capabilities: `router-channel`, `router-gate-array`, `router-net2ir`, `plow`, `netlist-window`, `irsim-interface`, `scheme-interpreter` and `openaccess`. None was implemented. Two pieces had already been brought forward, because working features depend on them:

- The hierarchical node naming of `irsim-interface` ("Hierarchical node names", "Node name preference order"). M9's probes and net-name map use it, through `sim::node_name`.
- The `.net` format, which `mazeroute` and the maze helper (M10) read with their own line rules.

The technology loader keeps every `router` section as a raw section. `plot` reads the section's `layer1`/`layer2` widths for the PostScript label offset (`plot/cmd/commands.cpp`). The rest of the section was not checked.

Several commands were already registered as stubs: the layout `netlist` command and the netlist client's 19 commands answered UI-CLIENT-002, and `specialopen netlist` answered VIEW-CLIENT-001. The Tcl `irsim` helper printed SCRIPT-BIND-005. `route`, `channels`, `garoute`, `getnode`, `*garoute`, `*groute` and `*seeflags` were not registered, unlike in Magic's Tcl build.

## Goals / Non-Goals

**Goals:**
- Record the user decision of 2026-12-03 and remove the seven capabilities from scope.
- Break nothing that works today: technology files, `mazeroute`, probing, the net-name map, `straighten`, and the `magic::<cmd>` registration rules.
- Give every Magic command of a removed capability one predictable failure, the same in both magic-compat modes.

**Non-Goals:**
- Implementing any part of the removed tools.
- Changing `plow` or `straighten`. Plowing stays in M12, which is renamed "Plowing" and scheduled after M11.
- Rewriting `docs/reference/magic/*`, which stays as an informative description of Magic.

## Decisions

### D1. Scope cut (Q-LEGACY-149, user decision 2026-12-03)

The seven capabilities are removed, together with their open questions, golden cases and roadmap lines. Nothing is lost:

| Removed | Covered by |
|---|---|
| channel router `route`, `channels`; gate-array router `garoute` | M10 digital flow (LibreLane/OpenROAD) for digital place-and-route; `router-maze`, `router-maze-iroute` and `mazeroute` for analog and netlist routing |
| `net2ir` | `mazeroute`, which routes a `.net` netlist with `iroute` directly |
| netlist window and netlist tool | `mazeroute` and its maze helper for routing a netlist; LVS (`lvs-*`) for checking the wiring |
| IRSIM interface (`rsim`, `startrsim`, `simcmd`, `irsim`) | M9 embedded ngspice (`simulation-*`) |
| `getnode` | the probe naming of `simulation-ui-and-crossprobe` |
| Scheme interpreter, OpenAccess | nothing: both were informative, and Hefesto never planned to implement them |

Alternative considered: keep the capabilities as "informative" stubs. Rejected, because each would still need golden cases, decisions and roadmap entries that buy nothing.

### D2. What is preserved, and where it moves

1. **`router` technology section (Q-LEGACY-150).** "Router technology section grammar" moves to `tech-file-format`, which owns section syntax (the per-section readers of `mzrouter`, `plowing` and `wiring` stay with their tools, but the router has no tool left). `tech/router_section.cpp` checks each line as Magic's RtrTechLine does:
   - It reports the same messages as TECH-ROUTER-001.
   - Name lookups use the loader's usual TECH-LINE-001 message.
   - It never rejects the line, in both modes.

   The lines stay in the raw section for `plot`. RtrTechFinal's derived values (contact offset, paint and subcell separations, and their rescaling) are dropped: only `route tech` printed them. The PDK tech files have empty `router` sections, and the generated `scmos.tech` has a valid one. A unit test loads all of them in both modes with no router message.
2. **`.net` netlists.** `scripting-auxiliary-tools` already specifies how `mazeroute` reads them. A new requirement, "Netlist file format for maze routing", states the format in one place, so the removal of `netlist-window`'s "Netlist file grammar" leaves no format unspecified. `hefesto-output-determinism` no longer lists `.net` files under name-keyed hash order: Hefesto writes no `.net` file, and the maze helper's "Save failed…" writes Tcl lists in its own order.
3. **Node naming (Q-LEGACY-152).** "Hierarchical node names" and "Node name preference order" move to `simulation-ui-and-crossprobe`. The alias output and the `getnode` wording are dropped, because they belong to the command. `getnode` is not implemented (`sim/probe/probe.hpp` says so), so it is removed like the other commands, and "Fast node names" and "Abort names" go with it. Test tags `[cap:irsim-interface]` become `[cap:simulation-ui-and-crossprobe]`.

### D3. One error for every removed command (Q-LEGACY-151)

Magic's Tcl build registers these commands:

| Client | Commands |
|---|---|
| `layout` (DBWcommands.c) | `*garoute`, `*groute`, `*seeflags`, `channels`, `garoute`, `getnode`, `netlist` (the netlist tool's actions), `route` |
| `netlist` (NMinit) | `add`, `cleanup`, `cull`, `dnet`, `dterm`, `extract`, `find`, `flush`, `joinnets`, `netlist`, `print`, `pushbutton`, `ripup`, `savenetlist`, `shownet`, `showterms`, `trace`, `verify`, `writeall` |
| window type | `specialopen netlist`, `send netlist …` |
| Tcl helper (magic.tcl) | `irsim` |

Hefesto keeps them all registered, which preserves the scripting-api rule that every Magic command has a `magic::<cmd>`. Each one fails with UI-SCOPE-001 in both modes:

`<cmd>: not supported in Hefesto (removed from scope 2026-12-03; see docs/roadmap.md M12)`

`<cmd>` is the command as the user names it, for example `route`, `specialopen netlist` or `irsim`.

- A failed layout command follows the dispatch rules: it is reported, and it raises a script error only in strict mode. The `irsim` helper behaves the same way.
- From a layout window, a netlist-client command such as `magic::shownet` keeps Magic's quiet dispatch failure: an error with an empty result (scripting-api "Command status and error signalling"; golden SCRIPT-API-06). It is not a layout command, so it never runs there. Its UI-SCOPE-001 handler is reached only through the netlist client, which cannot be opened.
- `rsim`, `startrsim` and `simcmd` exist only in Magic's non-Tcl build (`--disable-rsim` is forced with Tcl), so Hefesto does not register them. Doing so would add commands that Magic's `info commands magic::*` does not list.
- The netlist tool (`tool netlist`) stays, as in Magic's Tcl build. Its buttons run `netlist select|join|terminal`, which report UI-SCOPE-001.
- VIEW-CLIENT-001 (only `specialopen netlist` used it) and SCRIPT-BIND-005 (the `irsim` helper) are retired and never reused. UI-CLIENT-002 remains for M4's partial `ext2spice`.

Alternative considered: unregister the commands. Rejected: Magic scripts that call them would get "invalid command name" instead of a clear message, and `info commands magic::*` would move further from Magic's list.

### D4. Records are append-only

Open-question entries that concern only removed capabilities are not deleted. Each gets a line `- Moot: capability removed 2026-12-03 (Q-LEGACY-149).` Entries that also govern a kept feature stay as they are. The retired golden ids stay in `tests/golden/LEGACY/CASES.md`, marked retired, and are never reused.

## Risks / Trade-offs

- [The `help` output changes: the re-registered commands now appear with Magic's help strings] → This brings it closer to Magic. UI-G-005's deferral now names only `plow`.
- [A user script that relied on `getnode` gets an error instead of node names] → The message names the decision. Probing gives the same names in the simulation UI.
- [Unknown type names in a `router` section now print a message where Hefesto printed nothing] → Magic prints the same message, and none of the reference technology files triggers it.
