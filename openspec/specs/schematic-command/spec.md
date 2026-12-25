# Schematic Command

## Purpose
Defines the `schematic` command: the command-API surface (capability `hefesto-architecture`, Requirement "Single command API") through which the GUI, touch gestures, key bindings, scripts and the headless CLI do everything related to schematics and symbols (decision P-12). It also defines the `xschem` compatibility command that lets xschem Tcl snippets found in PDK libraries and testbenches run unchanged in the sandboxed Tcl interpreter (capability `hefesto-scripting`).

The behaviour behind each subcommand is specified in capabilities `schematic-file-format`, `schematic-symbols-and-libraries`, `schematic-editing`, `schematic-netlisting` and `schematic-simulation-integration`. This capability fixes only syntax, return values and errors.

**Compatibility adaptation.** This capability is about xschem, not Magic. The compatibility classes in `docs/spec-conventions.md` therefore apply relative to **xschem** (`StefanSchippers/xschem` @ `4142e6d6f1eb5cd0e271bb183f14202af374ce27`, version `3.4.8RC`):
- `exact`: same arguments and results as xschem's `xschem <subcommand>` Tcl command
- `behavioral`: same effect; syntax or result format MAY differ
- `informative`: xschem detail that Hefesto MAY differ from
- `native`: Hefesto-only, and cites `(Hefesto decision: docs/decisions/product.md#P-12)` or another decision

Traces use `(xschem ref: path/file.c:line)`, relative to the xschem `src/` directory. They exist for traceability only. Implementers SHALL work from this spec and SHALL NOT consult the GPL sources (capability `hefesto-licensing`).

Open questions are in `docs/decisions/open-questions/SCHEM.md` (Q-SCHEM-n).

## Requirements

### Requirement: Command and option matching
The command SHALL be `schematic <option> [args…]`. `<option>` and every keyword argument SHALL be matched case-insensitively with unique-prefix matching, as other Hefesto commands are. These cases SHALL fail without side effects:

| Case | Error |
|---|---|
| Ambiguous prefix | `schematic: ambiguous option "<w>"` |
| Unknown word | `schematic: unknown option "<w>". Use "schematic help".` |
| Missing or extra arguments | `Usage: schematic <option> <syntax>` with the syntax from Requirement "Subcommand table" |
| No schematic document active, for options that need one | `schematic: no schematic is open` |

`schematic` with no option, and `schematic help`, SHALL print one line per option in the table's order. File names, instance names, net names and attribute keys are not keywords and SHALL be matched exactly.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-12)

#### Scenario: Prefix match
- **WHEN** `schematic netl` is executed
- **THEN** it SHALL act as `schematic netlist`

#### Scenario: Ambiguous prefix
- **WHEN** `schematic s` is executed
- **THEN** `schematic: ambiguous option "s"` SHALL be reported

### Requirement: Subcommand table
The `schematic` options SHALL be:

| Option | Syntax | Effect / result |
|---|---|---|
| `open` | `open <file> [-window new\|tab\|current]` | Open a `.sch` or `.sym`. Return the document id. |
| `new` | `new schematic\|symbol [<file>]` | New empty document. Return the document id. |
| `save` | `save [<file>] [-force]` | Save (capability `schematic-file-format`, Requirements "Canonical write order" and "Safe saving"). Return the absolute path. |
| `close` | `close [-discard]` | Close the active document; fail with `schematic: unsaved changes` unless saved or `-discard`. Closing ends the document's selection, undo history and launcher confirmation. |
| `reload` | `reload` \| `reload_symbols` | Re-read the file, or the symbol files, from disk. `reload` also drops the document's selection, the net highlights made in it, its undo and redo history and its launcher confirmation (capability `schematic-symbols-and-libraries`, Requirement "Script execution permission"), and re-reads the cached symbol files that changed on disk since they were read (modification time or size) |
| `path` | `path [list\|set <paths>\|prepend <dir>]` | Show or change the library search path (capability `schematic-symbols-and-libraries`). Return the list. |
| `resolve` | `resolve <reference>` | Return the absolute path of a symbol reference, or empty |
| `place` | `place <symbol> <x> <y> [-rot 0..3] [-flip 0\|1] [-props <string>]` | Place an instance. Return its name. |
| `wire` | `wire <x1> <y1> <x2> <y2> [-props <string>]` | Add one wire. Return its index. |
| `line` / `box` / `arc` / `polygon` / `text` | geometric arguments as in the file records, `-layer <n>`, `-props <string>` | Add graphics. Return the index. |
| `label` | `label <x> <y> <net> [-kind pin\|wire\|ipin\|opin\|iopin] [-rot r] [-flip f]` | Place a label or port instance |
| `select` | `select instance\|wire\|text\|box\|all\|connected\|area <args> [-remove]` \| `select connected [-stopjunction]` \| `select clear` | Change the selection: an object or area is added to it, or removed from it with `-remove` (an instance by its name, a wire, text or box by its index, as `selection` lists them); `connected` adds the wires, labels and ports on the nets of the selected objects, across junctions, or up to the first wire junction with `-stopjunction` (capability `schematic-editing`, Requirement "Selection"). With `-remove` the objects the same form would select are taken out of the selection (for `connected`, every object it reaches from the selection, the starting objects among them); `select clear -remove` and `-stopjunction` on another form are usage errors, and a form that fails leaves the selection unchanged. Return the selected objects. |
| `selection` | `selection` | Return the selected objects as a list of `<kind> <index-or-name>` |
| `delete` / `move` / `copy` / `rotate` / `flip` / `flipv` | `move <dx> <dy> [-stretch] [-insertwires]`; `copy <dx> <dy>`; `rotate [-inplace] [<x> <y>]`; `flip [-inplace] [<x> <y>]` | Edit the selection (capability `schematic-editing`) |
| `align` | `align` | Snap the selection to the grid |
| `snap` | `snap [<value>\|half\|double]` | Return the snap value of the active document's editor, or set it to a positive value, half or double of it (capability `schematic-editing`, Requirement "Snap and grid"; default 10). Not an undo step. |
| `layer` | `layer [<n>]` | Return the current layer for new graphics, or set it (0 to 21; default 4; capability `schematic-editing`, Requirement "Graphics and text"). With lines, boxes, arcs or polygons selected, setting it also moves them to layer `<n>` (one undo step; refused on a read-only document). Otherwise setting it changes only the session's layer: no undo step, allowed on a read-only document. |
| `cut` | `cut <x> <y> [-nosnap]` | Split the wire under (x, y) at that point, snapped unless `-nosnap` (capability `schematic-editing`, Requirement "Wires", "Cut wire"). Return the indices of the two wires; fail with `schematic: no wire at <x> <y>` when no wire passes through the point. |
| `break` | `break` | Split the selected wires at every point where another wire's endpoint or an instance pin touches their interior ("Break wires"). Return the selected objects. |
| `trim` | `trim [auto [on\|off]]` | Merge collinear wires that overlap or touch end to end, and split wires at T junctions, over the whole document (the operation the "Auto-trim" setting runs after each wire placed). Return the number of wires. `trim auto` returns the Auto-trim setting (1 on, 0 off; default 0) and `trim auto on\|off` sets it: session state, no undo step, allowed on a read-only document. With Auto-trim on, `wire` returns the index of the first wire on the placed wire's line that holds its first point. |
| `attach` | `attach [-prefix <text>]` | For the selected instances, place one `lab_pin` at each unconnected pin, named after the pin with the optional prefix (capability `schematic-editing`, Requirement "Labels and ports", "Attach labels to instance"). Return the names of the placed labels. |
| `order` | `order <index>` | Move the selected objects of each kind, as one block in their order, to position `<index>` (from 0) of their kind's list, or to its end when `<index>` is past it (capability `schematic-editing`, Requirement "Object order"). Return the selected objects. |
| `clipboard` | `clipboard [copy\|set <text>]` | Without an argument, return the clipboard text; `copy` puts the selected objects on the clipboard and returns the text (with nothing selected the clipboard is unchanged and the result empty); `set` replaces the clipboard text (capability `schematic-editing`, Requirement "Clipboard"). Needs no open document, except `copy`. |
| `paste` | `paste <x> <y>` | Insert the clipboard's objects with the anchor at (x, y), make instance names unique and select them. Return the selected objects. Fail with `schematic: the clipboard holds no schematic objects` when it holds none. |
| `merge` | `merge <file> [<x> <y>]` | Insert the objects of a schematic file as `paste` does, moved by (x, y) (default 0 0). Return the selected objects. |
| `getprop` | `getprop instance <name> [<key>]` \| `getprop symbol <name> [<key>]` \| `getprop wire <n> [<key>]` \| `getprop schematic [K\|G\|V\|S\|F\|E]` | Return a property string or one decoded value |
| `setprop` | `setprop instance <name> <key> [<value>]` \| `setprop wire <n> <key> [<value>]` \| `setprop box <layer> <n> <key> [<value>]` \| `setprop selection <key> [<value>]` \| `setprop schematic [<tag>] <text>` | Set or remove (no value) an attribute (capability `schematic-file-format`, Requirement "Property strings"). `box` addresses box `<n>` of layer `<layer>` (the step behind `xschem setprop rect`). `schematic` without a tag sets the header text, which `getprop schematic` without a tag reads. Each is one undo step, and none when nothing changes (the value is the same). `selection` applies the change to every selected instance and wire at once, as the property dialog's "apply to all selected" does (capability `schematic-editing`, Requirement "Property editing"), in one undo step; a `name` given this way is made unique per instance as `setprop instance` does. |
| `replace` | `replace <instance> <symbol>` | Change an instance's symbol, keeping its properties |
| `instances` | `instances [-pattern <glob>]` | Return `{name symbol x y rot flip}` per instance, in file order |
| `nets` | `nets` \| `net <instance> <pin>` | Return all net names, or the net on one pin, after connectivity (capability `schematic-netlisting`). `nets` gives each name once, sorted, automatic names without `#`; neither records an undo step |
| `descend` | `descend <instance> [<element>]` \| `descend -symbol <instance>` | Go down the hierarchy. Return the new hierarchy path. |
| `ascend` | `ascend` | Go up. Return the hierarchy path. |
| `hierarchy` | `hierarchy [path\|list]` | Return the current path, or with `list` the absolute paths of the schematics the active document's hierarchy uses: the top schematic first, then each subcircuit schematic once, in the order a `hier` netlist run writes their definitions (capability `schematic-netlisting`, Requirement "Subcircuit definitions") |
| `hilight` | `hilight net <name>\|selection\|instance <name>\|wire <index>...` \| `hilight clear [all]` \| `hilight list` | Net highlighting; `hilight wire` highlights the nets of the given wires, as `hilight selection` does for selected wires, without changing the selection |
| `undo` / `redo` | `undo [<n>]`, `redo [<n>]` | Undo or redo n steps (default 1) |
| `netlist` | `netlist [<file>] [-hier\|-top\|-flat] [-lvs] [-topsubckt] [-lvsignore] [-noprefix] [-buschar <xy>] [-uppercase]` | Netlist the top of the active document's hierarchy (capability `schematic-netlisting`). Without `<file>`, return the text; with it, write the file. The front end's Interrupt (Ctrl-C, the Interrupt card) cancels the run: it fails with `schematic: the netlist run was interrupted; no file is written`, writes no file and stores no computed label; a `tcleval` value running when the Interrupt is made stops at once. `check` is cancelled the same way. Scope in M8 (Q-SCHEM-78 option (a), approved by the user on 2026-11-29): the Interrupt is honoured when it is made before the run starts, when it is pending as the run ends, and inside a running `tcleval` value; stopping a run in progress between its cells because of the front end's Interrupt is deferred past M8 (the netlister's own interrupt check, capability `schematic-netlisting`, Requirement "In-process netlisting", is polled per level in M8). |
| `check` | `check` | Run connectivity checks only; return the list of errors and warnings |
| `symbol` | `symbol make [-force]` \| `symbol pins` \| `symbol fromschematic <file.sch> [-force]` \| `symbol toschematic` | Symbol generation (capability `schematic-editing`, Requirement "Labels and ports"). `make` writes the symbol of the active schematic beside it; `fromschematic` does the same for the schematic file `<file.sch>` without opening it (the active document is not changed). Both refuse to overwrite an existing `.sym` without `-force`. Return the path of the written symbol. |
| `simulate` | `simulate [-wait] [-corner <name>]` | Simulate the active testbench schematic (capability `schematic-simulation-integration`, Requirement "Schematic circuit source"): its deck, built as `deck` builds it, runs as a `schematic <file>` source (capability `simulation-netlist-preparation`) in a job of the session's job manager. Return the job id. With `-wait` the command returns when the job has ended, stores its results as `sim run -wait` does, and fails with `SCHEM-SIM-005` (`schematic simulate: job <id> <state>[: <reason>]`) when the job did not complete; `-corner` names the job's corner (default `default`). A deck that preparation refuses fails with that diagnostic and starts no job (M9 R5) |
| `deck` | `deck [<file>]` | Build the simulation deck of the active document as a testbench (capability `schematic-simulation-integration`, Requirement "Schematic circuit source": its `hier` netlist with `.control` blocks translated and file references resolved). Without `<file>`, return the deck text; with it, write the file and return its absolute path. Fail with the `SCHEM-SIM-004` error when the testbench fails to netlist. Needs no simulator (available before M9). |
| `vector` | `vector <net> [-path <hierarchy path>]` | Return the simulator vector name of net `<net>` seen from the hierarchy path (default: the current path of the active document; capability `schematic-simulation-integration`, Requirement "Simulator vector names"). A `-path` SHALL be followed through the instances from the top of the active document's hierarchy, each child schematic resolved as `descend` resolves it, whether or not the user has descended along it; a child schematic that is not open is read, not opened. A path element that names no instance with a schematic leaves the net only prefixed. Read-only |
| `annotate` | `annotate on [<job>]\|off` | Operating-point annotation on the schematic (capability `schematic-simulation-integration`, Requirement "Operating-point annotation"; M9 R7). `on` shows the operating point of the job's stored result (`<result store root>/<job>/result.raw`; without `<job>`, the last `simulate -wait` job's, else the newest stored job's) and returns the job id; a result that cannot be read, none at all, or one that is not an `op` plot (another analysis needs cursor B) raises `SCHEM-SIM-006` and keeps the annotation shown before. `off` hides it and returns empty. Annotations are never saved and do not modify the document |
| `probe` | `probe [<net>\|-selection]` | Add traces for schematic nets (capability `schematic-simulation-integration`, Requirement "Waveform cross-probing"; M9 R7). Return the trace names: `v(<vector name>)` of net `<net>` seen from the current hierarchy path; without `<net>` (or with `-selection`) one per selected object in selection order: a wire, label or port gives its net's `v(<vector name>)`, any other instance `i(<device name>)`. Objects of no net give none. The waveform viewer that shows the traces is the desktop's |
| `lvs` | `lvs [-layout <cell>] [<setup> [<log>]] [-list] [-json] [-blackbox] [-noflatten=<v>]` \| `lvs -tolayout <net>\|-selection` \| `lvs -toschematic net\|device <name> [<cell>]` | Schematic-driven LVS and its cross-probing (capability `schematic-simulation-integration`, Requirements "Schematic-driven LVS command" and "Schematic to layout cross-probing"; M9 R9). The run form runs `lvs -layout <cell> <active document file> ...` through the command registry (`<cell>` defaults to the file name without `.sch`; without `<setup>`, the active PDK's netgen setup file when it has one) and returns what `lvs` returns; unsaved changes raise `SCHEM-CMD-004`. `-tolayout` returns the layout places `{<use path> <x> <y> <type>}` of the partners of a net of the level shown or of the selected objects; `-toschematic` returns `<file> wire\|instance <index>` of the schematic object matched to a layout net or device and selects and highlights it in the active document. No partner: `SCHEM-SIM-007` (warning) and an empty result |
| `export` | `export svg\|pdf\|png <file> [-selection]` | Export a drawing of the current view. A run with no editor view draws the whole document (as after zoom full) with a margin of 20 units; `-selection` draws only the selected objects (SR9-8, accepted by the user on 2026-11-29). `svg` is M8. `pdf` and `png` are deferred past M8 (SR9-9, decided by the user on 2026-11-29): until then they SHALL fail, in both modes of `xschem-compat`, with `CORE-NOTIMPL-007` and the error `not implemented yet: schematic export <pdf\|png> (after M8)` (for example `not implemented yet: schematic export pdf (after M8)`), whatever the other arguments, write no file and change nothing. They keep `CORE-NOTIMPL-007` until PDF and PNG export land (decision R11-DEC-3 of 2026-12-22: the move to `CORE-NOTIMPL-009` that SR9-9 planned for the M8 exit was never made, and that code is retired in M9; the renderer owner is chosen later) |
| `pdk` | `pdk [<name>]` | Select the PDK whose `xschemrc` is evaluated (capability `schematic-symbols-and-libraries`). Return the active PDK. |
| `help` | `help` | Usage list |

**Options that need the simulator** (M9). Since M9 R5 (task 16.1) `simulate`, `xschem simulate`, `xschem raw`, `xschem raw_read` and `xschem raw_clear` run, and since M9 R7 (task 16.2) `annotate`, `probe` and `xschem annotate_op` (rows of the table and of Requirement "xschem compatibility command"); no option answers `not implemented yet` any more, and the rest of this paragraph records the M8 behaviour they replaced. The options `simulate`, `annotate` and `probe` need simulation results, which arrive with the embedded simulator in M9 (the simulation results of SCHEM-SIM-01/02 were moved to M9 on 2026-11-18; design D13 of `openspec/changes/archive/2026-12-05-m8-schematic`). Until M9 each of them SHALL fail, in both modes of `xschem-compat`, with the error `not implemented yet: schematic <option> (M9)` (for example `not implemented yet: schematic probe (M9)`), whatever its arguments, after the option and the active document are checked as for every option; it SHALL change nothing. The `xschem` subcommands that need results (`simulate`, `raw_read`, `annotate_op`, `raw_clear`, and `raw` except `raw loaded`, which returns -1) SHALL fail the same way, with `not implemented yet: xschem simulation results (M9)`. A launcher reports such an error as a warning and goes on (capability `schematic-simulation-integration`, Requirement "Simulation launchers"). These errors SHALL carry the diagnostic code `CORE-NOTIMPL-007` until the M8 exit and `CORE-NOTIMPL-009` from the M8 exit until M9, with the same messages (Q-SCHEM-77 option (a), approved by the user on 2026-11-29). The options `deck` and `vector` need no simulator and are M8.

Coordinates SHALL be in schematic units, parsed as decimal floating-point numbers. Instance arguments SHALL name instances by their `name` attribute; wires and graphics are addressed by their index in the document lists. Every option that changes a document SHALL create exactly one undo step.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-12)

#### Scenario: Script builds a divider
- **WHEN** the script `schematic new schematic div.sch; schematic place res.sym 0 0; schematic place res.sym 0 100; schematic wire 0 30 0 70; schematic label 0 -30 IN; schematic label 0 130 0; schematic netlist` is executed
- **THEN** it SHALL return a netlist containing the lines `R1 IN net1 1k` and `R2 net1 0 1k` (the resistor's pins being P at (0,−30) and M at (0,30) relative to its origin)

#### Scenario: Reload clears selection, highlights and undo history
- **GIVEN** an open schematic with a selected wire, a highlighted net and an edit made after its last save
- **WHEN** the file is changed on disk and `schematic reload` is executed
- **THEN** `schematic selection` and `schematic hilight list` SHALL return empty results, and `schematic undo` SHALL undo nothing (return `0`) and leave the reloaded content

#### Scenario: Reload forgets the launcher confirmation
- **GIVEN** the user confirmed the launchers of an open schematic
- **WHEN** `schematic reload` (or `schematic close`) is executed
- **THEN** the next launcher of that document SHALL ask for confirmation again

#### Scenario: Changed symbol file picked up on reload
- **GIVEN** an open schematic placing `r.sym`, whose file is changed on disk after it was read
- **WHEN** `schematic reload` is executed
- **THEN** `schematic getprop symbol r.sym` SHALL return the new properties, and a symbol file that did not change SHALL NOT be read again

#### Scenario: Interrupted netlist
- **GIVEN** the user presses Interrupt while `schematic netlist out.spice` runs
- **WHEN** the run ends
- **THEN** the command SHALL fail with `schematic: the netlist run was interrupted; no file is written` and `out.spice` SHALL NOT be written

#### Scenario: Simulator options without results
- **GIVEN** a schematic open and active, no simulation run and nothing selected, with `xschem-compat` ON or OFF
- **WHEN** `schematic annotate on`, `schematic probe -selection` and `xschem annotate_op` are executed, each inside `catch`
- **THEN** `annotate on` and `xschem annotate_op` SHALL return 1 with `schematic annotate: no simulation results to annotate` (`SCHEM-SIM-006`), `probe -selection` SHALL return 0 with no trace, and the document SHALL be unchanged and not modified (M9 R7; until task 16.2 the three answered `not implemented yet`)

#### Scenario: Annotate the last simulation
- **GIVEN** a testbench open and active whose code block holds `.op`, simulated with `schematic simulate -wait`, with `xschem-compat` ON or OFF
- **WHEN** `schematic annotate on`, then `schematic annotate off`, are executed
- **THEN** `annotate on` SHALL return the job id and the `@spice_get_voltage` texts of the testbench SHALL show the job's operating point, `-` for a net whose vector was not saved; after `annotate off` they SHALL show nothing; the document SHALL not be modified

#### Scenario: Probe the selection
- **GIVEN** a testbench with the wire of net `out` and the resistor `R2` selected
- **WHEN** `schematic probe` is executed
- **THEN** it SHALL return `v(out) i(r2)`, and `schematic probe OUT` SHALL return `v(out)`

#### Scenario: Simulate with a corner label
- **GIVEN** a testbench open and active whose code block holds `.param corner=tt` and `.op`, with `xschem-compat` ON or OFF
- **WHEN** `schematic simulate -wait` and `schematic simulate -wait -corner ss` are executed
- **THEN** the second job's corner SHALL be `ss` and the first's `default`, and both stored decks SHALL be the same text, with the schematic's own `.param corner=tt` (R5-4 (d), approved 2026-12-01: `-corner` only labels the job)

#### Scenario: Simulate the active testbench
- **GIVEN** a testbench schematic open and active whose code block holds `.op`, with `xschem-compat` ON or OFF
- **WHEN** `schematic simulate -wait` is executed
- **THEN** it SHALL return the id of a job that completed, whose deck is the testbench's deck (the `** sch_path:` title, its element lines, `.end`), stored in `sim/<id>/deck.spice` with the result in `sim/<id>/result.raw`, and the document SHALL not be modified

#### Scenario: Refused deck starts no job
- **GIVEN** a testbench schematic open and active whose deck has no analysis
- **WHEN** `schematic simulate -wait` is executed
- **THEN** it SHALL fail with `Deck has no analysis` (`SIM-DECK-008`) and no job SHALL be submitted

#### Scenario: Box properties and header text
- **GIVEN** an open schematic with one box on layer 4 and the header text `old`
- **WHEN** `schematic setprop box 4 0 fill true` and `schematic setprop schematic new` are executed, then `schematic setprop schematic new` again
- **THEN** the box's property string SHALL hold `fill=true`, `schematic getprop schematic` SHALL return `new`, and the first two commands SHALL each record one undo step while the third records none

#### Scenario: Net names of the document
- **GIVEN** an open schematic whose wires carry the label `A` and one unlabelled net
- **WHEN** `schematic nets` is executed
- **THEN** it SHALL return each net name once, sorted, the automatic name without `#`, and no undo step SHALL be recorded

#### Scenario: Headless SVG export
- **GIVEN** an open schematic in a run with no editor view
- **WHEN** `schematic export svg out.svg` and `schematic export svg sel.svg -selection` are executed
- **THEN** `out.svg` SHALL draw every object of the document and `sel.svg` only the selected objects

#### Scenario: PDF and PNG export deferred past M8
- **GIVEN** an open schematic, with `xschem-compat` ON or OFF
- **WHEN** `schematic export pdf out.pdf` and `schematic export png out.png -selection` are executed, each inside `catch`
- **THEN** each SHALL return 1 with the messages `not implemented yet: schematic export pdf (after M8)` and `not implemented yet: schematic export png (after M8)` and the code `CORE-NOTIMPL-007` (SR9-9), neither file SHALL be written, and the document SHALL be unchanged

#### Scenario: Deck of the active testbench
- **GIVEN** the IHP testbench `dc_lv_nmos.sch` open and active
- **WHEN** `schematic deck` is executed
- **THEN** it SHALL return the deck text: the element lines of the `hier` netlist and the `.control` block with its `write` commands turned into capture points (capability `schematic-simulation-integration`), with no simulator involved

#### Scenario: Vector name of a net below the top
- **GIVEN** a testbench whose instance `x1` places a schematic with an internal net `mid`
- **WHEN** `schematic vector mid -path .x1.` is executed
- **THEN** it SHALL return the vector name capability `schematic-simulation-integration` gives that net, `x1.mid`

#### Scenario: Vector name of a port below the top without descending
- **GIVEN** the testbench of golden case SCHEM-SIM-03, at the top, whose instance `x1` connects its port `A` to the top net `IN`, with `xschem-compat` ON or OFF
- **WHEN** `schematic vector A -path .x1.` is executed before any descent
- **THEN** it SHALL return `in`, the same as after `schematic descend x1`, and no document SHALL be opened

#### Scenario: Remove one object from the selection
- **GIVEN** instances `R1` and `R2` selected
- **WHEN** `schematic select instance R1 -remove` is executed
- **THEN** the selection SHALL be `instance R2`

#### Scenario: Apply a property to all selected instances
- **GIVEN** resistors `R1` and `R2` selected
- **WHEN** `schematic setprop selection value 2k` is executed, then `schematic undo`
- **THEN** both SHALL have `value=2k` after the first command, and both SHALL have their old values after the undo (one step)

#### Scenario: Current layer of new graphics
- **GIVEN** a new schematic
- **WHEN** `schematic layer`, `schematic box 0 0 10 10`, `schematic layer 7` and `schematic box 20 0 30 10` are executed
- **THEN** `schematic layer` SHALL return `4` and the boxes SHALL be on layers 4 and 7

#### Scenario: Hierarchy list
- **GIVEN** a top schematic `top.sch` placing `a.sch` twice and `b.sch` once, where `a.sch` places `b.sch`
- **WHEN** `schematic hierarchy list` is executed
- **THEN** it SHALL return the absolute paths of `top.sch`, then `a.sch` and `b.sch` in the order the `hier` netlist writes their definitions, each once

### Requirement: Return values and errors in scripts
Each option SHALL return its result as a Tcl-compatible list in the scripting binding (capability `hefesto-scripting`) and as plain text in the command bar. Errors SHALL raise a script error with the message text, and SHALL NOT leave a partial edit: an option that fails SHALL undo its own changes. `schematic netlist` and `schematic check` SHALL raise an error when the netlist run reports failure (capability `schematic-netlisting`, Requirement "Errors and warnings"), with the error list as the message, after returning the text if `-force` was given.

Compatibility: native

(Hefesto decision: docs/decisions/cross-cutting.md#X-3)

#### Scenario: Netlist error in a script
- **GIVEN** a schematic with two labels `A` and `B` on one wire
- **WHEN** a script runs `catch {schematic netlist} msg`
- **THEN** `catch` SHALL return 1 and `msg` SHALL contain `shorted`

### Requirement: Headless use
The headless CLI (capability `hefesto-architecture`, Requirement "Headless command-line tool") SHALL run `schematic` commands without a display, including `open`, `netlist`, `simulate` (with `-wait`), `getprop`, `setprop` and `save`. A command-line form of the headless executable (`hefesto-cli`) SHALL netlist a schematic in one call: `hefesto-cli --netlist <file.sch> [-o <out>] [--lvs] [--pdk <name>]`, where `--lvs` turns on options `lvs_netlist` and `lvs_ignore` (capability `schematic-netlisting`). It SHALL exit with status 0 on success, 10 when the netlist run reports failure (as xschem's netlist exit code), and 1 on other errors.

Hefesto SHALL NOT print xschem's own driver text (its start-up and `sourcing` lines, the `== <cell>` netlist banner); how the golden SCHEM cases compare their stdout and stderr with xschem's, which hold that text, is Q-SCHEM-46 (approved by the user 2026-11-25, option (b)): the capture harness filters xschem's driver text out of the captured stdout and stderr, and every other line the case prints stays compared.

**Golden comparison of diagnostics** (Q-SCHEM-60 option (a), approved by the user on 2026-11-27). Hefesto's diagnostics are its coded contract (`<severity>: <CODE>: <text>`, capability `hefesto-diagnostics`), not xschem's ERC and loader lines. The `stderr.txt` of every SCHEM golden case SHALL be an approved deviation (`tests/golden/deviations.toml`, SCHEM block): its text is not compared with xschem's. The files a case writes, its exit status (`exitcode.txt`) and the `puts` results of its script on stdout SHALL stay compared. The message texts SHALL be covered instead by the unit tests of capability `schematic-netlisting`, Requirement "Errors and warnings", and capability `schematic-file-format`, Requirement "Malformed input".

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-12; xschem ref: spice_netlist.c:636-641)

#### Scenario: CI netlist check
- **WHEN** `hefesto-cli --netlist inv.sch --lvs --pdk sky130A -o inv.spice` is run on a clean schematic
- **THEN** it SHALL write `inv.spice` and exit with status 0

### Requirement: xschem compatibility command
The sandboxed Tcl interpreter SHALL provide a command `xschem` with the subcommands that PDK symbols, `xschemrc` files and testbench launchers use, mapped onto the `schematic` and `sim` commands:

| xschem subcommand | Hefesto mapping |
|---|---|
| `xschem get current_name`, `get schname`, `get sch_path`, `get netlist_type`, `get raw_level`, `get topwindow`, `get current_win_path`, `get netlist_dir`, `get version`, `get instances`, `get wires` | Current document file name, absolute path, hierarchy path, `spice`, the loaded results level (0), an opaque window id, an opaque id, the netlist folder, the pinned xschem compatibility version, the number of instances, the number of wires (decimal integers; golden cases SCHEM-PR-02, SCHEM-RT-06) |
| `xschem getprop instance <inst> [<key>]`, `getprop rect <layer> <n> <key>`, `getprop symbol <sym> <key>` | `schematic getprop`. `<inst>` is an instance index (from 0, in file order) when it is all decimal digits, otherwise an instance name, so an instance named `3` is reached only by its index; an index past the last instance or an unknown name raises `xschem getprop: instance not found:<inst>` (no space after the colon). Without `<key>`, the instance's whole property string is returned. A `<key>` of the form `cell::name` returns the symbol reference, and `cell::<attr>` the symbol's attribute `<attr>`. `getprop rect` addresses box `<n>` (from 0) of layer `<layer>`; a missing layer or index raises `xschem getprop rect: no such box` (Hefesto checks the bounds; xschem does not) |
| `xschem setprop [-fast\|-fastundo] instance <inst> <key> [<value>]`, `setprop [-fast\|-fastundo] rect <layer> <n> <key> [<value>]` | `schematic setprop`. `<inst>` as for `getprop`; without `<value>` the attribute is removed, and `setprop instance <inst>` with no key clears the whole property string; key `allprops` replaces the whole string; setting `name` renames the instance, made unique as `schematic setprop` does, and the result is the instance's resulting name. `setprop rect` sets or removes an attribute of box `<n>` of layer `<layer>` (one undo step; no change and no undo step when the value is already the same), result empty. `-fast` (no undo step) and `-fastundo` come before the object kind; Hefesto accepts both and always records the undo step, since it has no redraw to skip |
| `xschem netlist` | `schematic netlist`, writing the file. With `xschem-compat` ON the result SHALL be xschem's: `0` after a run that reports no error, and `1` after a run that reports an error (capability `schematic-netlisting`, Requirement "Errors and warnings"), without raising, so the script goes on; the netlist file is still written and the headless run still exits with status 10 (golden cases SCHEM-NL-22, SCHEM-SIM-03). With `xschem-compat` OFF a run that reports an error SHALL raise as `schematic netlist` does. `schematic netlist` itself SHALL raise in both modes (Q-SCHEM-61 option (a), approved by the user on 2026-11-27). With `xschem-compat` OFF, when the script does not catch that error, the script stops and the headless run SHALL exit with status 10, the status the failed run set, not the script-error status 1 (Q-SCHEM-75 option (a), approved by the user on 2026-11-29). An interrupted run raises in both modes. After an `xschem netlist` run that reported an error (ON: it returned `1`; OFF: it raised and the script caught the error), a plain `quit` with no status argument SHALL end the session with exit status 10, in both modes; `quit <n>` with an explicit status SHALL exit with n, `quit 0` included (Q-SCHEM-71 option (a), approved by the user on 2026-11-28; capability `app-startup`, Requirement "quit command and exit status") |
| `xschem clear [force] [schematic\|symbol]` | Replace the active document by a new empty unsaved schematic (or symbol with `symbol`), named `untitled.sch` (`untitled.sym`) as `schematic new` names it, at the top of its hierarchy, with an empty undo history; result empty. Without `force`, a modified document is handled as the paragraph "clear without force" below says, by whether the editor is attached |
| `xschem instance <sym> <x> <y> <rot> <flip> [<props>]` | `schematic place <sym> <x> <y> -rot <rot> -flip <flip> [-props <props>]`: without `<props>` the symbol's `template` gives the properties, and the instance name is made unique as `schematic place` makes it (`R1`, then `R2`; golden case SCHEM-PR-02); result empty |
| `xschem copy`, `xschem paste [<x> <y>]` | `schematic clipboard copy` (result empty), and `schematic paste <x> <y>` (the pasted instances renamed unique, so a copy of `R1` among `R1`, `R2` is `R3` and a copy of `x1[3:0]` is `x2[3:0]`; golden case SCHEM-PR-02); `paste` without `<x> <y>` SHALL, with the editor attached (paragraph "Editor attached"), start an interactive placement of the clipboard's objects at the pointer as the desktop's Paste does, and without it SHALL raise `xschem command 'paste' needs the editor` (`SCHEM-CMD-010`), in both modes |
| `xschem saveas <file> [schematic\|symbol]` | `schematic save <file>` without asking; the kind word is accepted and changes nothing: the document is written as the kind it is (a schematic document as a schematic, a symbol document as a symbol), whatever the word and the extension of `<file>` (Hefesto has no conversion of a schematic into a symbol; standing rule, reported 2026-11-27); the saved file becomes the document's file; result `1` on success, `0` when the file is not written (golden case SCHEM-RT-06). The kind word SHALL change nothing in both modes (Q-SCHEM-69 option (a), approved by the user on 2026-11-28). Without `<file>`, it SHALL, with the editor attached, open the desktop's save-as dialog (the document is saved to the chosen file; cancelling writes nothing and returns `0`), and without it SHALL raise `xschem command 'saveas' needs the editor` (`SCHEM-CMD-010`), in both modes |
| `xschem raw_read <file> [<type>]`, `xschem annotate_op` | Load results / turn annotation on (capability `schematic-simulation-integration`, Requirement "Simulation launchers"). `raw_read` (M9 R5) loads the first plot of the raw file (with `<type>`, the first plot of that analysis: `op`, `dc`, `tran`, `ac`, `noise`, `sp`, ...), the file found as given when absolute, else in the netlist folder, then in the document's folder; the result is empty; a file that cannot be read or parsed, is larger than the raw import limit, or holds no plot of `<type>` raises `SCHEM-SIM-006` and keeps the results loaded before. Since M9 R7 (task 16.2) `annotate_op` turns operating-point annotation on: from the loaded results when they are an `op` plot, else as `schematic annotate on` (the last simulated job's operating point); with no results to annotate it raises `SCHEM-SIM-006`; its result is empty |
| `xschem translate <inst> <string>` | Text substitution (capability `schematic-symbols-and-libraries`, Requirement "Text substitution tokens") for instance `<inst>`, addressed as for `getprop`; `<inst>` = `-1` substitutes with no instance, which leaves `@` tokens and `%` tokens unchanged (`xschem translate -1 {@name %undef}` returns `@name %undef`; golden case SCHEM-PR-04); any other instance that does not exist raises `xschem translate: instance not found`, in both modes |
| `xschem expandlabel <s>`, `xschem get_tok <s> <key> [<with_quotes>]`, `xschem subst_tok <s> <key> <value>` | Substitution and property helpers of capabilities `schematic-symbols-and-libraries`, `schematic-netlisting` and `schematic-file-format`. `get_tok` returns the value of `<key>` in the property string `<s>` (capability `schematic-file-format`, Requirement "Property strings"), or the empty string when the key is absent. Its optional third argument SHALL be accepted in both modes (Q-SCHEM-62 option (a), approved by the user on 2026-11-27): `1` returns the value as it is written in `<s>`, a quoted value with its quotes and its backslash escapes kept (`device="tantalium capacitor"` gives `"tantalium capacitor"`; `drc="f {@name\}"` gives `"f {@name\}"`); `2`, `0` or no third argument return the decoded value, quotes removed and escapes resolved (`tantalium capacitor`, `f {@name}`); a value written without quotes and without backslashes is the same in every form, and one with backslash escapes keeps them only with `1` (`k=\"q\"` gives `"q"`, and `\"q\"` with `1`) (golden case SCHEM-PR-01). Any other third argument SHALL act as `0` (no capture covers other values; standing rule, reported 2026-11-27) |
| `xschem select`, `xschem unselect_all`, `xschem redraw`, `xschem zoom_full`, `xschem hilight_netname`, `xschem unhilight_all`, `xschem load <file>`, `xschem go_back`, `xschem instance_list` | The corresponding `schematic` options |
| `xschem set <var> <value>` | `netlist_type`: `spice` is accepted and any other value raises the error `xschem set netlist_type: only spice is supported`; `netlist_name`: the file name the next `xschem netlist` writes; `header_text`, `schprop`, `schsymbolprop`: the header text, the `S` text and the `K` text of the current document (`schematic setprop schematic`); `header_text` changes the document (modified flag and one undo step) only when the text differs. `rectcolor`: the current layer (`schematic layer`, clamped to 0..21). `cadsnap`: the snap value (`schematic snap`). Variables that only change xschem's drawing or GUI state (`cadgrid`, `no_draw`, `no_undo`, `draw_window`, `show_hidden_texts`, `semaphore`, `line_width`, `rectcolor`, ...) are accepted and do nothing. Any other variable raises `xschem command 'set <var>' is not supported` |
| `xschem descend [<n>] [<set_title>] [<instname>]`, `xschem change_sch_path <n> [<draw>]` | `schematic descend` into the selected instance or into `<instname>`; for a vector instance, `n` picks the element (1 the leftmost, -1 the rightmost; 0, which asks in xschem, picks the leftmost in a script). `change_sch_path` moves to element `n` of the vector instance last descended into, as `schematic ascend` followed by `schematic descend` would. The result of `xschem descend` SHALL be `1` when it descended and `0` when it did not (no instance selected, the selected object is not an instance, the instance's symbol has no schematic to descend into, or the 40-level limit is reached), without raising, in both modes (golden case SCHEM-SIM-03: `descend: 1`); `schematic descend` keeps returning the new hierarchy path |
| `xschem resolved_net [<net>]` | The topmost full hierarchy name of net `<net>` of the current hierarchy level (Requirement "Subcommand table", `hierarchy path`), as a simulator vector name (capability `schematic-simulation-integration`, Requirement "Simulator vector names"): a net carried by a port of the current level (an `ipin`, `opin` or `iopin` label, or a pin of the symbol it was descended through) SHALL be replaced by the net that the instance's pin connects to one level up, repeatedly up to the top or to the first level where it is not a port; the result is that net's name prefixed by the hierarchy path of that level without its leading `.` (`x1.MID` for the internal net `MID` of `.x1.`; the port nets `A` and `Y` of `.x1.` connected to `IN` and `OUT` at the top give `IN` and `OUT`; golden case SCHEM-SIM-03). At the top level the result is the net name. A name that is not a port of its level is taken as an internal net of it. Without `<net>`, the net of the one selected wire, label or pin is resolved; when the selection is not exactly one such object the result is the empty string. Both modes |
| `xschem load_new_window [<file>]` | `schematic open <file> -window new`; with no file or `{}`, `schematic new schematic` |
| `xschem place_symbol [<sym>] [<props>]` | Start placing `<sym>` interactively with `<props>` (default: the symbol's `template`), as the editor's place command (capability `schematic-editing`); in a run with no editor it raises `xschem command 'place_symbol' needs the editor` |
| `xschem hilight_instname [-fast] <inst>` | `schematic hilight instance <inst>` |
| `xschem logic_set <n> [<num>]` | Accepted and does nothing: Hefesto has no logic propagation (xschem sets logic levels on the selected nets for its logic simulation) |
| `xschem rebuild_connectivity`, `xschem reset_caches`, `xschem update_all_sym_bboxes` | `rebuild_connectivity` recomputes connectivity (as `schematic check` does, without returning its list); `reset_caches` re-reads changed symbol files (`schematic reload_symbols`); `update_all_sym_bboxes` does nothing, since Hefesto keeps symbol bounding boxes current. Each returns the empty string |
| `xschem save [fast]` | `schematic save` of the current document when it is modified, without asking; nothing when it is not |
| `xschem search regex\|exact <select> <key> <value> [no_match_case] [nodraw]` | Find the instances, wires, boxes and texts whose attribute `<key>` matches `<value>` (with `regex` a Tcl regular expression, matched as `lsearch -regexp` matches, in both modes (SR9-6, accepted by the user on 2026-11-29); with `exact` an exact text), case-insensitively with `no_match_case`; `<select>` 1 selects them, -1 unselects them, 0 highlights them, each change made by a `schematic select` (with `-remove` for -1) or `schematic hilight` command (`hilight instance`, `hilight wire`) so that it is dispatched and logged; an instance is addressed by its name, so a matched instance with no name, or whose name an earlier instance also carries, is left out (SR9-11, accepted by the user on 2026-11-29). With `<select>` 0 the matched instances and the nets of the matched wires are highlighted; matched boxes and texts are not (SR9-5, accepted by the user on 2026-11-29). Special keys: `propstring` (the whole property string), `txt_ptr` (the text of a text object), `cell::name` (the symbol reference of an instance), `cell::propstring` (the symbol's whole property string) and `cell::<attr>` (an attribute of the symbol). The result is `1` when anything matched and `0` otherwise |
| `xschem selected_set [rect\|text]` | From `schematic selection`: without an argument, the names of the selected instances as a Tcl list with each name in braces, separated by one space (`{R1} {M2}`); with `rect`, one line per selected box, `<layer> <n> <x1> <y1> <x2> <y2>`; with `text`, one line per selected text, `<n> <x> <y> <rot> <flip> {<text>}`, `<n>` being the text's index among the document's texts (SR9-7, accepted by the user on 2026-11-29); numbers as C `%g` prints them, lines separated by LF |
| `xschem select instance\|wire\|text <id> [clear] [fast]` | `schematic select`: the object is added to the selection, or removed from it with `clear`; `<id>` of an instance as for `getprop` (an instance index, from 0 in file order, when it is all decimal digits, otherwise an instance name; an instance named `3` is reached only by its index), of a wire or text its index; `fast` is accepted. Result `1` when the object exists, `0` otherwise (an index past the last instance, an unknown name), without raising and without changing the selection. The index is turned into the instance's name for `schematic select`, which addresses instances by name: an indexed instance with no name, or whose name an earlier instance also carries, gives `0` and selects nothing (the rule `xschem search` follows, SR9-11) |
| `xschem simulate [<callback>]` | `schematic simulate -wait` of the current testbench (M9 R5); the job's stored result (`<result store root>/<job>/result.raw`) becomes the loaded results, then `<callback>` is evaluated at the global level (an error in it raises). The result is the job id. A job that did not complete raises `SCHEM-SIM-005` and runs no callback. When the job's result could not be stored, nothing is loaded before the callback; a stored result that cannot be read raises `SCHEM-SIM-006`, keeps the results loaded before and runs no callback (fix pass of M9 R5) |
| `xschem raw <what> ...`, `xschem raw_clear` | Query or unload the loaded simulation results (capability `schematic-simulation-integration`; M9 R5, the same in both modes of `xschem-compat` until the task 3.9 captures pin xschem's formats). A dataset is a run of points whose scale (the first vector) keeps the direction of its first step; a reversal starts the next one. `raw loaded`: -1 with nothing loaded, else 0. `raw rawfile`, `raw sim_type`: the name the results came from and their analysis, empty with nothing loaded. `raw vars`, `raw datasets`, `raw points [<dataset>]`: counts, 0 with nothing loaded (`points` without a dataset counts every point). `raw list`: the vector names. `raw index <name>`: the vector's index, -1 when absent. `raw values <name> [<dataset>]`, `raw value <name> <point> [<dataset>]`: real parts; `<point>` counts from the dataset's first point (from the first point without a dataset). Names match the vector name or its display name, case-insensitively, and a node voltage `v(<node>)` also by its node. A vector query with nothing loaded, an unknown vector, or a point or dataset out of range raises `SCHEM-SIM-006`; wrong arguments raise `SCHEM-CMD-002`. `raw_clear` unloads the results; its result is empty |

**Editor attached** (Q-SCHEM-72 option (a), approved by the user on 2026-11-28). Each command runs with or without the editor attached: the desktop shell SHALL mark the commands it runs for the user (command bar, menus, keys, scripts it starts in the foreground) as run with the editor attached; `hefesto-cli`, headless scripts and background jobs run without it. Where this spec says "with the editor" or "in a run with no editor", it means this flag; it does not depend on `xschem-compat`.

**clear without force.** xschem's `clear` without `force` asks whether to save a modified document; in a run without its GUI it saves the document to its file without asking and then clears it. With the editor attached, Hefesto SHALL ask as `schematic close` does in the desktop, in both modes of `xschem-compat` (Q-SCHEM-72): save (then clear; a document never saved first asks for a file name, and cancelling that dialog changes nothing), discard (clear without saving) or cancel (change nothing; the result is empty and no error is raised). Without the editor, with `xschem-compat` ON Hefesto SHALL do as xschem does without its GUI (save the modified document as `schematic save` does, then clear; a document never saved is cleared without saving); with `xschem-compat` OFF it SHALL refuse with `schematic: unsaved changes` and change nothing (standing rule for xschem behaviour no Q-row covers; reported to the user 2026-11-26). An unmodified document is cleared without asking in every case.

`xschem version` SHALL return the pinned compatibility version string. The table SHALL list every subcommand of the `xschem_subcommands` lists of `tests/data/schem/inventory.json` (checked 2026-11-21: `annotate_op`, `change_sch_path`, `descend`, `expandlabel`, `get`, `getprop`, `go_back`, `hilight_instname`, `instance_list`, `load_new_window`, `logic_set`, `netlist`, `place_symbol`, `raw`, `raw_clear`, `raw_read`, `rebuild_connectivity`, `redraw`, `reset_caches`, `save`, `search`, `select`, `selected_set`, `set`, `setprop`, `simulate`, `translate`, `unhilight_all`, `unselect_all`, `update_all_sym_bboxes`), and SHALL also list the subcommands the golden SCHEM cases call (`clear`, `copy`, `instance`, `paste`, `resolved_net`, `saveas`, and the `get` keys `instances` and `wires`). Any other subcommand SHALL raise the error `xschem command '<cmd>' is not supported`, and so SHALL a `get` key not listed in the table (`xschem command 'get <key>' is not supported`). The result formats of the supported subcommands SHALL equal xschem's. The list SHALL be fixed by an inventory script over the `xschem` calls in the three pinned PDK libraries, kept as a test that fails when a PDK bump adds a subcommand that is not in the table (Q-SCHEM-10, `Resolution: other`).

Compatibility: exact

(xschem ref: scheduler.c:1-7433, actions.c descend_schematic)

#### Scenario: Instance property from Tcl
- **GIVEN** an instance `M1` with `w=1.0u`
- **WHEN** a PDK script calls `xschem getprop instance M1 w`
- **THEN** it SHALL return `1.0u`

#### Scenario: Launcher saves and netlists
- **GIVEN** a modified testbench whose launcher runs `xschem set netlist_type spice; xschem save; xschem netlist`
- **WHEN** the launcher is confirmed and runs
- **THEN** the document SHALL be saved, the SPICE netlist SHALL be written, and no error SHALL be raised

#### Scenario: Non-SPICE netlist type
- **WHEN** a script calls `xschem set netlist_type verilog`
- **THEN** it SHALL get the error `xschem set netlist_type: only spice is supported`

#### Scenario: Unsupported subcommand
- **WHEN** a launcher calls `xschem fork_sch`
- **THEN** the script SHALL get the error `xschem command 'fork_sch' is not supported`

#### Scenario: Place, copy and paste from Tcl
- **GIVEN** an empty schematic made by `xschem clear force schematic`
- **WHEN** the script of golden case SCHEM-PR-02 places `res.sym` twice with `xschem instance res.sym <x> <y> 0 0`, copies `R1` with `xschem select instance R1; xschem copy; xschem paste 200 0`, places `res.sym` with `{name=x1[3:0] value=1k}` and copies it the same way, listing the names after each step through `xschem get instances` and `xschem getprop instance <index> name`
- **THEN** the lists SHALL be `R1`, `R1 R2`, `R1 R2 R3`, `R1 R2 R3 {x1[3:0]}` and `R1 R2 R3 {x1[3:0]} {x2[3:0]}`

#### Scenario: Instance addressed by index
- **GIVEN** a schematic whose instances in file order are `R7`, `3` and `M1`
- **WHEN** a script calls `xschem getprop instance 1 name`, `xschem getprop instance 3 name` and `xschem getprop instance R9 name`
- **THEN** they SHALL return `3`, raise `xschem getprop: instance not found:3` (index 3 is past the last instance), and raise `xschem getprop: instance not found:R9`

#### Scenario: Instance selected by index
- **GIVEN** a schematic whose instances in file order are `R7`, `3` and `M1`, with nothing selected, with `xschem-compat` ON or OFF
- **WHEN** a script calls `xschem select instance 0`, `xschem select instance 3` and `xschem select instance M1`
- **THEN** they SHALL return `1`, `0` (index 3 is past the last instance) and `1`, and the selection SHALL hold the instances `R7` and `M1` only

#### Scenario: Translate with and without an instance
- **GIVEN** the schematic of golden case SCHEM-PR-04 with instance `R7` (`res.sym`, `value=4.7k`)
- **WHEN** a script calls `xschem translate <index of R7> {@symname_ext}`, `xschem translate -1 {@name %undef}` and `xschem translate 999 {@name}`
- **THEN** they SHALL return `res.sym` and `@name %undef`, and raise `xschem translate: instance not found`

#### Scenario: Counts and saveas after a malformed file
- **GIVEN** the file of golden case SCHEM-RT-06, of which one wire and one instance load
- **WHEN** a script calls `xschem get wires`, `xschem get instances` and `xschem saveas <out>/bad.sch schematic`
- **THEN** they SHALL return `1`, `1` and `1`, and `<out>/bad.sch` SHALL be written as captured

#### Scenario: saveas with the symbol word
- **GIVEN** a schematic document open in a headless script, with `xschem-compat` ON or OFF
- **WHEN** the script calls `xschem saveas <out>/copy.sch symbol`
- **THEN** it SHALL return `1`, and `<out>/copy.sch` SHALL hold the document written as a schematic, byte for byte as `xschem saveas <out>/copy.sch schematic` writes it

#### Scenario: Search result and selected_set formats
- **GIVEN** instances `R1` and `R2` with `value=1k` and `R3` with `value=2k`
- **WHEN** a script calls `xschem search exact 1 value 1k`, then `xschem selected_set`, then `xschem search exact 1 value 5k`
- **THEN** they SHALL return `1`, `{R1} {R2}` and `0`

#### Scenario: clear without force in a headless run
- **GIVEN** a saved schematic `a.sch` modified by a script run with no editor
- **WHEN** the script calls `xschem clear`
- **THEN** with `xschem-compat` ON `a.sch` SHALL be saved with the change and the document SHALL become an empty `untitled.sch`; with `xschem-compat` OFF the call SHALL raise `schematic: unsaved changes`, `a.sch` SHALL NOT be written and the document SHALL be unchanged

#### Scenario: clear without force with the editor attached
- **GIVEN** a saved schematic `a.sch` with unsaved changes, open in the desktop editor, with `xschem-compat` ON or OFF
- **WHEN** the user runs `xschem clear` in the command bar
- **THEN** the desktop SHALL ask as `schematic close` does (save, discard or cancel); answering cancel SHALL leave the document and `a.sch` unchanged; answering save SHALL write `a.sch` with the change and then make the document an empty `untitled.sch`; answering discard SHALL make the document an empty `untitled.sch` without writing `a.sch` (Q-SCHEM-72)

#### Scenario: paste and saveas without arguments in the editor
- **GIVEN** a schematic open in the desktop editor with objects on the clipboard, with `xschem-compat` ON or OFF
- **WHEN** the user runs `xschem paste`, then `xschem saveas`, in the command bar
- **THEN** `xschem paste` SHALL start an interactive placement of the clipboard's objects at the pointer, as the desktop's Paste does, and `xschem saveas` SHALL open the save-as dialog; the same two calls in a headless script SHALL each raise `SCHEM-CMD-010` (`xschem command 'paste' needs the editor`, `xschem command 'saveas' needs the editor`) and change nothing (Q-SCHEM-72)

#### Scenario: saveas kind word changes nothing
- **GIVEN** a symbol document `inv.sym` open in a headless script, with `xschem-compat` ON or OFF
- **WHEN** the script calls `xschem saveas <out>/copy.sch schematic` and `xschem saveas <out>/copy.sym symbol`
- **THEN** both SHALL return `1`, and both files SHALL hold the document written as a symbol, byte for byte the same (Q-SCHEM-69)

#### Scenario: xschem netlist after a failing run, xschem-compat ON
- **GIVEN** the schematic of golden case SCHEM-NL-22, whose netlist run reports an error, with `xschem-compat` ON
- **WHEN** a headless script runs `puts "netlist [xschem netlist]"` and then `xschem saveas out/nl11-saved.sch schematic`
- **THEN** stdout SHALL hold `netlist 1`, the netlist file and `out/nl11-saved.sch` SHALL be written, and the run SHALL exit with status 10 (Q-SCHEM-61)

#### Scenario: xschem netlist after a failing run, xschem-compat OFF
- **GIVEN** the same schematic with `xschem-compat` OFF
- **WHEN** a script runs `catch {xschem netlist} msg`
- **THEN** `catch` SHALL return 1 and `msg` SHALL hold the run's error list, as for `schematic netlist` (Q-SCHEM-61)

#### Scenario: xschem netlist after a clean run
- **GIVEN** a schematic whose netlist run reports no error, with `xschem-compat` ON
- **WHEN** a script runs `xschem netlist`
- **THEN** it SHALL return `0` and write the netlist file (Q-SCHEM-61)

#### Scenario: Plain quit after a failed xschem netlist exits 10
- **GIVEN** the schematic of golden case SCHEM-NL-22, whose netlist run reports an error, open in a headless script run by `hefesto-cli`
- **WHEN** the script runs `xschem netlist` with `xschem-compat` ON (or `catch {xschem netlist}` with it OFF) and then a plain `quit`
- **THEN** the process SHALL exit with status 10 in both modes (Q-SCHEM-71)

#### Scenario: Explicit quit status after a failed xschem netlist
- **GIVEN** the same headless script with `xschem-compat` ON or OFF
- **WHEN** it ends with `quit 3` (or `quit 0`) instead of a plain `quit`
- **THEN** the process SHALL exit with status 3 (or 0) (Q-SCHEM-71)

#### Scenario: Uncaught failed xschem netlist, xschem-compat OFF
- **GIVEN** a script whose `xschem netlist` fails (the schematic of golden case SCHEM-NL-22, whose netlist run reports an error) and does not catch the error
- **WHEN** it is run headless by `hefesto-cli` with `xschem-compat` OFF
- **THEN** the error SHALL stop the script and the process exit status SHALL be 10, the status the failed run set (Q-SCHEM-75)

#### Scenario: get_tok with and without quotes
- **GIVEN** the property string `name=C4 m=1 device="tantalium capacitor"`, with `xschem-compat` ON or OFF
- **WHEN** a script runs `xschem get_tok $s device`, `xschem get_tok $s device 1`, `xschem get_tok $s device 2` and `xschem get_tok $s m 1`
- **THEN** the results SHALL be `tantalium capacitor`, `"tantalium capacitor"`, `tantalium capacitor` and `1` (golden case SCHEM-PR-01, Q-SCHEM-62)

#### Scenario: Descend result and resolved nets
- **GIVEN** the testbench of golden case SCHEM-SIM-03 (instance `x1` of `stage.sym`, whose schematic has the internal net `MID` and the ports `A` and `Y`, connected to `IN` and `OUT` at the top), with `x1` selected, with `xschem-compat` ON or OFF
- **WHEN** a script runs `xschem descend`, `xschem get sch_path` and `xschem resolved_net` for `MID`, `A` and `Y`
- **THEN** the results SHALL be `1`, `.x1.`, `x1.MID`, `IN` and `OUT`

#### Scenario: Descend with nothing selected
- **GIVEN** a schematic with no selection
- **WHEN** a script runs `xschem descend`
- **THEN** it SHALL return `0`, the hierarchy path SHALL stay `.`, and no error SHALL be raised

#### Scenario: xschem simulate loads the stored result
- **GIVEN** a testbench open and active whose code block holds `.op`, with the result store rooted at `elsewhere`, with `xschem-compat` ON or OFF
- **WHEN** a script runs `xschem simulate {set ::called [xschem raw loaded]}`
- **THEN** it SHALL return the job id after the job completed, the loaded results SHALL be `elsewhere/<job>/result.raw` (`xschem raw rawfile`), and the callback SHALL have run at the global level with the results loaded (`::called` is `0`) (R5-4 (a) and R5-7 (a), approved 2026-12-01; to be re-checked against the task 3.9 captures)

#### Scenario: xschem simulate without a stored result
- **GIVEN** a testbench whose job completes but whose result cannot be stored, after an earlier `xschem simulate` loaded results
- **WHEN** a script runs `xschem simulate {set ::called [xschem raw loaded]}`
- **THEN** nothing SHALL be loaded before the callback (`::called` is `-1`); and when a job fails, `xschem simulate` SHALL raise and SHALL NOT run its callback, so a callback never sees the results of an older run (R5-7 (a))

#### Scenario: raw_read keeps the loaded results on failure
- **GIVEN** results loaded from `tb.raw` (an `op` and a `dc` plot, in the document's folder)
- **WHEN** a script runs `xschem raw_read tb.raw tran` and `xschem raw_read missing.raw`, each inside `catch`
- **THEN** each SHALL return 1 with an `xschem raw_read: ...` message (`SCHEM-SIM-006`) and `xschem raw sim_type` SHALL still return the type loaded before; a successful `xschem raw_read` returns empty (R5-4 (b), approved 2026-12-01)

#### Scenario: Raw query formats in both modes
- **GIVEN** a nested DC sweep whose scale goes back to its start once, loaded with `xschem raw_read`, with `xschem-compat` ON and then OFF
- **WHEN** a script runs `xschem raw loaded`, `xschem raw datasets` and `xschem raw values OUT 1`
- **THEN** both modes SHALL return `0`, `2` and the second dataset's real values; before the read `xschem raw loaded` SHALL return `-1` and `xschem raw sim_type` empty (R5-4 (c), approved 2026-12-01 as interim: the same in both modes until the task 3.9 captures pin xschem's formats, then `xschem-compat` ON follows them)

### Requirement: Command logging
Every `schematic` command issued by the GUI, a gesture or a key binding SHALL be recorded in the command log with its arguments, so that a session can be replayed by a script to produce the same files (capability `hefesto-architecture`).

Compatibility: native

(Hefesto decision: docs/decisions/cross-cutting.md#X-3)

#### Scenario: Replay a session
- **GIVEN** a command log recorded while a user drew a schematic by hand
- **WHEN** the log is run as a script on an empty document
- **THEN** the saved file SHALL be byte-identical to the one the user saved
