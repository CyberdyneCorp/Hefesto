# LVS Command

## Purpose
Defines Hefesto's LVS entry points:
- the netgen-compatible `lvs` command and its arguments
- the lower-level netgen command set exposed to scripts
- obtaining the layout netlist from Hefesto's own extraction, with no external tools
- locating schematic netlists and PDK setup files
- execution on every platform, including iPadOS
- the result browser and cross-probing from LVS results to layout geometry
- headless use

Decision P-5 requires LVS to work on iPadOS without external tools, with results compatible with netgen.

**Compatibility adaptation.** This capability is about netgen, not Magic. The classes in `docs/spec-conventions.md` apply relative to **netgen** (`RTimothyEdwards/netgen` @ `93dcda14d36349d0b0ca63168d3cbbab20fe2ece`, version 1.5.327):
- `exact`: same arguments and results as the netgen `lvs` Tcl procedure
- `behavioral`: same semantics
- `informative`: netgen detail
- `native`: Hefesto product behavior, citing `(Hefesto decision: docs/decisions/product.md#P-5)`

Traces use `(netgen ref: path/file.c:line)`. They are for traceability only (capability `hefesto-licensing`).

Integrates with these capabilities:
- `hefesto-architecture`: single command API, background work, headless tool
- `hefesto-scripting`: the Tcl runtime of decision X-3
- `extract-commands`, `netlist-spice-options` (`ext2spice lvs`), `netlist-spice-hierarchy` and `netlist-spice-devices`: the layout netlist
- `hefesto-files-and-pdks`: the PDK store and documents
- `ui-feedback-and-highlights`: highlighting

## Requirements

### Requirement: lvs command syntax
Hefesto SHALL provide `lvs <name1> <name2> [<setup> [<log>]] [option …]`, with netgen's semantics.

**Defaults.** `<setup>` defaults to `setup.tcl` and `<log>` to `comp.out`.

**Names.** Each name SHALL be one of:
- a cell reference accepted by capability `lvs-setup-file`, Requirement "Cell reference syntax", if that netlist is already loaded
- `{file cell}`
- a single file name, whose top cell takes the file's name

**Options.** Options SHALL be matched exactly:
- `-list`: return the structured result
- `-json`: also write the JSON file and print `Generating JSON file result`
- `-blackbox`: turn automatic black-boxing on and print `Treating empty subcircuits as black-box cells`
- `-noflatten=<file-or-list>`: see capability `lvs-hierarchy`

`-list` prints `Generating list result`. The options SHALL be processed before the netlists are read.

**Reading and checks.**
- An unread file SHALL be read with automatic format detection, printing `Reading netlist file <file> for <name>`.
- Two names in the same netlist SHALL print `Both cells are in the same netlist:  Cannot compare!` and return.
- A cell missing from its file SHALL print `Cannot find cell <cell> in file <file>` and return.

**Sequence.** The command SHALL then:
1. assign circuits 1 and 2
2. evaluate the setup file (capability `lvs-setup-file`)
3. start the log (capability `lvs-reports`)
4. run the hierarchical flow (capability `lvs-hierarchy`)
5. print `LVS Done.`

With `-list` it SHALL return the list result. If the compare queue is empty at the start, it SHALL log `No cells in queue!` and return.
Compatibility: exact
(netgen ref: tcltk/netgen.tcl.in:357-731)

#### Scenario: netgen-style invocation
- **WHEN** `lvs "inv.spice inv" "inv_schem.spice inv" $PDK_ROOT/sky130A/libs.tech/netgen/sky130A_setup.tcl comp.out -json` is run in Hefesto's Tcl console
- **THEN** `comp.out` and `comp.json` SHALL be written with the content specified in capability `lvs-reports`

### Requirement: netgen command namespace
The commands of capabilities `lvs-netlist-input`, `lvs-setup-file`, `lvs-comparison-algorithm` and `lvs-hierarchy` SHALL be available in the `netgen::` namespace of Hefesto's Tcl interpreter, together with `lvs`. These include:
- `readnet`, `readlib`, `compare`, `run`, `verify`, `equate`, `permute`, `property`, `ignore`, `model`, `global`, `convert`, `flatten`, `format`, `log`, `cells`, `ports`, `print`, `iterate`, `restart`, `exhaustive`, `symmetries`, `matching`, `reinitialize`
- the diagnostic commands

`reinitialize` SHALL clear the LVS database.

These commands SHALL be imported unqualified only inside setup-file evaluation and an explicit LVS console mode. They SHALL NOT shadow Magic-compatible commands of the same name in the `magic::` namespace (capability `scripting-api`). `netgen::writenet` MAY support only `spice` and `verilog`; other formats are informative.
Compatibility: behavioral
(netgen ref: tcltk/tclnetgen.c:117-262, tcltk/netgen.tcl.in:736-764)

**Explicit LVS console mode (M9 R9).** `hefesto-cli --netgen <script>` runs a netgen script as `netgen -batch source <script>` does:
- the console prints its banner before the script runs;
- each command's diagnostics are printed as bare text, the run's own output (LVS-CMD-001 and other informational lines) on stdout and warnings and errors on stderr; a command's result is not echoed;
- `exit ?<n>?` ends the script and the run with status `<n>` (0 when omitted), as `quit <n>` does.

With `netgen-compat` ON the console also copies netgen's routing and texts where its captures differ from Hefesto's own (decision rows R9-CMD-2 to R9-CMD-4): the reader's `Call to undefined subcircuit <c>` and `Creating placeholder cell definition.` warnings print on stdout; a `-noflatten` value is announced as `Will not flatten these subcells: <entries>` when the options are processed; and with a log, `Logging to file "<log>" enabled` and an empty line follow `Comparison output logged to file <log>`, and `Logging to file "<log>" disabled` precedes `LVS Done.`. With it OFF those warnings stay on stderr and the three texts are not printed. In both modes the setup file's error lines (netgen's stderr) print on stderr. With `netgen-compat` ON the console SHALL write its stdout and stderr text in Latin-1, as netgen's Tcl channels do: each well-formed UTF-8 sequence of a code point up to U+00FF becomes that one byte, a code point above U+00FF becomes `?`, and every other byte is written as it is, so the UTF-8 name `ééx` prints as the bytes `E9 E9 78` (NG-NAME-04; R14-LVS-6). Files the commands write (`comp.out`, `comp.json`) keep the bytes as read. With it OFF the console writes the bytes as read.

**Interactive comparison at the console (R13-LVS-2, both `netgen-compat` modes).** `compare <cell1> <cell2>` SHALL prepare the two cells as the top pair of an `lvs` run without a compare queue (capability `lvs-hierarchy`: every subcircuit instance is an unmatched subcell and is flattened; without a log the attempt's empty line comes first and its `disconnected node` lines are printed on stderr; then the contents blocks), reduce them, print the device and net counts and the subcircuit summary, and keep the comparison at its initial partition; a pair without devices SHALL print `Circuit <c> contains no devices.`. `compare` SHALL return an empty result and SHALL NOT queue the pair. `iterate` SHALL print `Please iterate again.`, or `No fractures made: we're done.` when the round changed nothing; `run`, `verify` and `equate nodes|elements` SHALL work on the kept comparison (a failed `equate` prints `Unable to equate nodes|elements <a> and <b>.` on stderr and returns 0); `restart` SHALL print the subcircuit summary with the device and net counts only. Any other console command, and `lvs`, SHALL drop the kept comparison. Without one, `iterate`, `run` and `restart` SHALL print `Need to initialize data structures first!`, `verify` SHALL print `Verify:  no current cell to verify.` (`equivalent` and `unique` return -1), and `equate nodes|elements` SHALL fail with `Circuits not being compared, must specify netlists.` (NG-ALG-07, NG-SET-11).

**The other stepping commands at the console (R14-LVS-1, both `netgen-compat` modes; NG-ALG-09).** On the kept comparison, `exhaustive [on|off]` SHALL set or report its exhaustive mode as capability `lvs-comparison-algorithm` "Reset and stepping commands" states (off after `compare`). `symmetries` SHALL print, device classes first and then net classes, each class that still holds more than one vertex of each circuit as `Device Automorphism:` or `Net Automorphism:`, then its vertices as `  Circuit 0: <name>` (circuit 1) or `  Circuit 1: <name>` (circuit 2), classes and vertices in reverse order, then a line of 18 `-`. `matching [node|element] <name>` SHALL return the other circuit's last vertex of the class of `<name>`, an element followed by `/` and its class's first pin (`nmos:7/drain`), and SHALL fail with `No such node.` or `No such element.` when there is none or no pair is compared. `print [-list] [nodes|elements|queue]` SHALL print each class as `Net class:` or `Device class:` `count = <n>; magic = <label> -- matching group` and one line `   <name>` (padded to 20) ` (circuit 0|1) hash = <key>` per vertex; with `-list` it SHALL return `{<a> <b>}` for a class of one vertex per circuit and `{{<a1> <a2>} {<b1> <b2>}}` otherwise; another first word SHALL return `bad option "<w>": must be nodes, elements, or queue`; `print queue`, and `print` without a compared pair, SHALL print nothing. The labels and keys are Hefesto's own and the classes follow Hefesto's class order (Q-LVS-2, Q-LVS-4). `reinitialize` SHALL clear the console's netlist database (netlists, file numbering, setup state) and keep the comparison, so `iterate` still steps it; with `netgen-compat` ON, `cells` without arguments while a comparison is kept SHALL list the cells once per compared circuit. `automorphisms` is not a command.

With `netgen-compat` ON the banner copies netgen 1.5.327's: `Netgen 1.5.327 compiled on <date>`, then `Warning: netgen command '<c>' use fully-qualified name '::netgen::<c>'` for `format` and for `global`, the netgen commands that a Tcl builtin of the same name keeps qualified. With it OFF the banner is one line, `Hefesto <version> LVS console (netgen 1.5.327 commands)`, and the qualified names are documented here instead of announced (decision row R9-CMD-1).

Compatibility: behavioral

#### Scenario: No clash with Magic
- **GIVEN** Magic's `flatten` command in the `magic::` namespace
- **WHEN** a setup file calls `flatten class "-circuit1 x"`
- **THEN** the netgen `flatten` SHALL run inside setup evaluation, and Magic's `flatten` SHALL be unaffected elsewhere

#### Scenario: Console banner with netgen-compat ON
- **GIVEN** `netgen-compat` is ON
- **WHEN** `hefesto-cli --netgen run.tcl` starts
- **THEN** stdout SHALL begin with `Netgen 1.5.327 compiled on <date>` and the two `Warning: netgen command ...` lines for `format` and `global`

#### Scenario: Console banner with netgen-compat OFF
- **GIVEN** `netgen-compat` is OFF
- **WHEN** `hefesto-cli --netgen run.tcl` starts
- **THEN** stdout SHALL begin with the single line `Hefesto <version> LVS console (netgen 1.5.327 commands)`

#### Scenario: Stepping through a comparison at the console
- **GIVEN** two identical `nand2` netlists read with `readnet` at the `--netgen` console
- **WHEN** `compare {a.spice nand2} {b.spice nand2}`, then `iterate` until it prints `No fractures made: we're done.`, then `verify only` run
- **THEN** `compare` SHALL print the contents blocks and the subcircuit summary and return an empty result, and `verify only` SHALL print `Circuits match uniquely.` and `.` (NG-ALG-07; R13-LVS-2)

#### Scenario: exit ends the console run
- **WHEN** a script run by `hefesto-cli --netgen` ends with `exit 0` after a mismatching `lvs`
- **THEN** the run SHALL end with status 0 and print nothing after the `exit`

### Requirement: Layout netlist from extraction
When `lvs` is invoked through Hefesto's layout-aware form, `lvs -layout <cell> <schematic> [<setup>] [<log>] [option …]`, the layout side SHALL be generated internally:
1. Bring the extraction of `<cell>` and its hierarchy up to date as `extract` does (capability `extract-commands`, Requirement "Incremental extraction"): only cells whose `.ext` file is stale are re-extracted. A `.ext` file is stale when it is missing, when its timestamp differs from the cell's, or when its `tech` or `style` line differs from the current technology or extract style. An edited cell's parents have new timestamps too (Magic's timestamp update), so they are re-extracted with it; a cell stale only by its `tech` or `style` line is re-extracted alone, because its parents' own files were written under the current technology and style. The header rule is Hefesto's: Magic compares timestamps only, and would accept a file written under another style. `extract all`, which ignores timestamps, SHALL NOT be used.
2. Netlist it with the `ext2spice lvs` preset as defined by capability `netlist-spice-options` (hierarchy on, ngspice format, infinite cthresh and rthresh, renumber off, scale off, blackbox on, global off, subcircuits top auto). The preset SHALL be passed as a value, and the user's `ext2spice` settings SHALL be left unchanged.
3. Load the result as circuit 1.

The loaded result SHALL be identical to netgen reading the `.spice` file that Hefesto's `ext2spice` would write with that preset after a full `extract all`, whenever the `.ext` files are current. The file MAY be kept in memory. The netlist SHALL be written to `<cell>.spice` in the document folder only when the user's settings request it.

The netlister SHALL return, together with the text, a name map from every device instance and net name back to layout objects (a hierarchical use path and a point on the object), which the comparison result and Requirement "Cross-probing" use. Names SHALL NOT be parsed back from the text. The schematic side SHALL be any file accepted by capability `lvs-netlist-input`. In this form and in the netgen form, a name whose file ends in `.sch` SHALL instead be netlisted in memory in LVS netlist mode, as capability `schematic-simulation-integration` (Requirements "Schematic to layout cross-probing" and "Schematic-driven LVS command") specifies, and the text SHALL be read as SPICE.
Compatibility: native
(Hefesto decision: docs/decisions/product.md#P-5) (See Q-LVS-32, Q-LVS-33.)

#### Scenario: One-step LVS on iPad
- **GIVEN** cell `inv` is open on iPadOS and `inv.spice` (schematic) is in the project
- **WHEN** the user runs `lvs -layout inv inv.spice sky130A_setup.tcl`
- **THEN** extraction, netlisting and comparison SHALL complete with no external process, and the result SHALL equal what netgen reports for Hefesto's `ext2spice lvs` output against `inv.spice`

#### Scenario: Rerun after editing one cell
- **GIVEN** a completed `lvs -layout top top.spice sky130A` run, after which only cell `buf` (used by `top`) was edited
- **WHEN** the same command is run again
- **THEN** only `buf` and its parents up to `top` SHALL be re-extracted, and the result SHALL equal a run after `extract all`

#### Scenario: Extract style changed
- **GIVEN** a completed `lvs -layout inv inv.spice sky130A` run, after which the user selected another extract style without editing any cell
- **WHEN** the same command is run again
- **THEN** every cell of `inv`'s hierarchy SHALL be re-extracted under the new style, and the result SHALL equal a run after `extract all` under that style

#### Scenario: One cell written under another technology
- **GIVEN** cell `top` uses cell `leaf`, both extracted, after which only `leaf.ext` was rewritten with another `tech` line and no cell was edited
- **WHEN** `lvs -layout top top.spice sky130A` runs
- **THEN** only `leaf` SHALL be re-extracted; `top.ext`, written under the current technology and style and with a current timestamp, SHALL be kept

#### Scenario: User settings untouched
- **GIVEN** the user has set `ext2spice format hspice` and `ext2spice cthresh 0`
- **WHEN** `lvs -layout inv inv.spice sky130A` runs
- **THEN** the layout netlist SHALL use the `lvs` preset, and afterwards `ext2spice format` SHALL still report `hspice` and `ext2spice cthresh` SHALL still report `0`

### Requirement: Setup file and input resolution
A setup or netlist path SHALL be resolved through the platform file services (capability `hefesto-files-and-pdks`):
1. As given, relative to the current document folder.
2. For setup files with no directory part, in the active PDK's `libs.tech/netgen/` folder in the PDK store, also trying `<PDK>_setup.tcl` when the name is the bare PDK name. `<PDK>` is the PDK's installed name as the PDK manager reports it (`sky130A`, `gf180mcuD`, `ihp-sg13g2`).

The `$PDK_ROOT` variable and `$env(PDK_ROOT)` SHALL resolve to the PDK store root on every platform (decision X-4).
Compatibility: native
(Hefesto decision: docs/decisions/product.md#P-5) (See Q-LVS-31.)

#### Scenario: Bare PDK setup name
- **GIVEN** the active PDK is sky130A
- **WHEN** `lvs -layout inv inv.spice sky130A` is run
- **THEN** the setup file SHALL be `<PDK store>/sky130A/libs.tech/netgen/sky130A_setup.tcl`

#### Scenario: Bare IHP setup name
- **GIVEN** the active PDK is `ihp-sg13g2`
- **WHEN** `lvs -layout sg13g2_inv_1 inv.spice ihp-sg13g2` is run
- **THEN** the setup file SHALL be `<PDK store>/ihp-sg13g2/libs.tech/netgen/ihp-sg13g2_setup.tcl`

### Requirement: Execution model
LVS SHALL run entirely inside the Hefesto core:
- with no `fork`/`exec`
- with no external netgen
- on Linux, macOS and iPadOS

It SHALL run on a background worker (capability `hefesto-architecture`, Requirement "Concurrency model"), so the GUI stays responsive. The layout database SHALL be read-only while extraction for LVS is in progress. Progress SHALL be reported per compared pair as `<k>/<n> <cell1> vs <cell2>`. Cancellation SHALL be supported (capability `lvs-comparison-algorithm`).

Only one LVS run at a time SHALL be in progress per document (R3-11):
- **Headless tool and core command API.** An `lvs` on a document whose run is still in progress SHALL be refused with `LVS-CMD-008` (`An LVS run is already in progress for this document.`). The refused command SHALL change nothing: the running comparison continues, and the session's result and headless status stay those of the running run.
- **GUI.** Starting LVS from the GUI while a run is in progress SHALL ask the user to confirm replacing it. On confirmation the running run SHALL be cancelled (it ends `cancelled`) and the new run SHALL start through the GUI's non-blocking entry. When the user declines, nothing SHALL change.

Runs are never queued.

In the desktop GUI, an `lvs` entered in the command bar or typed in the Console panel while a run is in progress SHALL ask for the confirmation; the Console panel SHALL neither hold such a line nor run it after the running run (M9 round 9; the round-4 interim deviation, in which the Console held it and ran it later, is closed). Other lines typed in the Console during a run still wait until it ends. A `schematic lvs` that starts a run (the Run LVS button's `schematic lvs -layout <cell>` included) SHALL ask in the same way; `lvs probe` and the `schematic lvs -tolayout` and `-toschematic` cross-probes start no run, so they SHALL neither ask nor cancel the running run (M9 R9 fix pass).
Compatibility: native
(Hefesto decision: docs/decisions/product.md#P-5)

#### Scenario: Responsive UI
- **WHEN** a 50k-device LVS runs on iPad
- **THEN** panning the layout SHALL remain interactive, and a progress indicator SHALL show the current pair

#### Scenario: Second lvs refused headless
- **GIVEN** an `lvs` run in progress on document `inv` through the core command API
- **WHEN** a second `lvs` for `inv` is issued
- **THEN** it SHALL fail with `LVS-CMD-008`, and the first run SHALL complete and set the result and the headless status

#### Scenario: GUI replaces the run after confirmation
- **GIVEN** an LVS run in progress on the active layout in the desktop GUI
- **WHEN** the user starts LVS again and confirms the replacement
- **THEN** the first run SHALL end `cancelled`, and the second SHALL start without blocking the GUI

#### Scenario: Probing during a run leaves it alone
- **GIVEN** an LVS run in progress in the desktop GUI
- **WHEN** the user clicks a row of the result browser, which runs `lvs probe net 1 out`
- **THEN** no replacement SHALL be asked, the run SHALL go on, and the probe SHALL run at once

#### Scenario: Run LVS during a run asks to replace it
- **GIVEN** an LVS run in progress in the desktop GUI
- **WHEN** the user presses Run LVS, which issues `schematic lvs -layout inv`
- **THEN** the replacement SHALL be asked as for a typed `lvs`

#### Scenario: GUI keeps the run when declined
- **GIVEN** the same run in progress
- **WHEN** the user starts LVS again and declines the replacement
- **THEN** the first run SHALL continue, and no second run SHALL start

#### Scenario: Console lvs during a run asks to replace it
- **GIVEN** an LVS run in progress in the desktop GUI
- **WHEN** the user types `lvs inv.spice inv.sch` in the Console panel and declines the replacement
- **THEN** the first run SHALL continue, and the typed `lvs` SHALL not run, neither then nor after the first run ends

### Requirement: Result browser
After a run, the GUI SHALL show the structured result (capability `lvs-reports`, Requirement "Result classification"):
- the overall status and per-pair statuses, in queue order
- for each pair: device and net counts, mismatch fragments, pin table, property errors
- the raw `comp.out` text

Entries SHALL be selectable. The browser SHALL use the same command API as scripts. The same data SHALL be available from `lvs … -list` in Tcl.

For each pair the structured result SHALL also hold the partners the comparison matched (M9 R9): the matched nets and devices as (circuit 1, circuit 2) name pairs, and for each matched device the original devices of each side (the device and those parallel or series reduction merged into it). They are for selection and cross-probing only: `comp.out`, the `-list` result and `comp.json` SHALL be byte-identical with and without them.
Compatibility: native
(Hefesto decision: docs/decisions/product.md#P-5)

#### Scenario: Matched names leave the outputs unchanged
- **GIVEN** a run of two netlists in which one pair mismatches and is flattened
- **WHEN** the matched name pairs are removed from the structured result
- **THEN** `comp.out`, `comp.json` and the `-list` result written from it SHALL be byte-identical to those written with them

#### Scenario: Navigate to failing cell
- **GIVEN** pair `(nand2, nand2)` is `mismatch` and was flattened into `top`
- **WHEN** the user opens the result browser
- **THEN** `nand2` SHALL be listed as mismatched and flattened, and `top` SHALL be listed with its own status

### Requirement: Cross-probing
Selecting a layout-side net or device in the result browser SHALL highlight it in the layout window, using the highlight layer of capability `ui-feedback-and-highlights`:
- **Net.** The geometry of the extracted net SHALL be highlighted. The net is resolved through the hierarchical name, with flattening prefixes `<inst>/` mapped back through the layout instance hierarchy.
- **Device.** The device's terminal and gate geometry SHALL be highlighted. A device merged by parallel or series reduction SHALL highlight all of its original devices (capability `lvs-device-reduction`).

Selecting a schematic-side object SHALL highlight its layout partner when the pair is matched, and SHALL show `no layout counterpart` otherwise. Cross-probing SHALL be a command, `lvs probe net|device <circuit> <name>`, so scripts can use it. Highlights SHALL be cleared by `lvs probe clear`.

**Command form (M9 R9).** `lvs probe net|device|pin <circuit> <name> [<cell>]` probes object `<name>` of circuit 1 or 2 in the pair whose circuit-`<circuit>` cell is `<cell>` (the top pair when omitted; a `pin` is probed as its net) in the session's last completed run. It returns the places of the object and of its matched partner, layout places first, each `{layout <cell> {<use path>} <x> <y> <type>}` (`<cell>` empty for the run's top cell) or `{schematic <file> <kind> <index>}`, and they become the session's highlights, replacing the previous ones. It fails with LVS-CMD-011 `no layout counterpart` when no layout place is found; when one side is a schematic and only the schematic place is missing it prints `no schematic counterpart` and succeeds. A usage error is LVS-CMD-002. `lvs probe` does not disturb a run in progress.

**Names.** A name with flattening prefixes is resolved one instance at a time: the instance's call in the side's name map gives the next use path element and the called subcircuit, in which the rest of the name is looked up. A database device name (`<model>:<n>` or `/<n>`) matches the name map's netlist word (`M<n>`, `X<n>`) whose part after the first letter is `<n>`.
Compatibility: native
(Hefesto decision: docs/decisions/product.md#P-5)

#### Scenario: Highlight unmatched net
- **GIVEN** fragment `Net: /x1/n3` in the layout circuit
- **WHEN** the user taps it
- **THEN** the paint of net `n3` inside instance `x1` SHALL be highlighted, and the view SHALL zoom to its bounding box

#### Scenario: Merged device highlights its originals
- **GIVEN** layout devices `M1` and `M3` merged in parallel and matched to schematic device `M1`
- **WHEN** `lvs probe device 2 pfet:1` runs
- **THEN** the places of both `M1` and `M3` SHALL be returned and highlighted

#### Scenario: Schematic net with a partner
- **GIVEN** circuit 2 is a `.sch` side whose net `Y` is matched to layout net `Y`
- **WHEN** `lvs probe net 2 Y` runs
- **THEN** it SHALL return the layout place of `Y` and the schematic wire of `Y`

#### Scenario: Schematic net without a partner
- **GIVEN** circuit 2 is a `.sch` side whose net `Y` is in a mismatched class
- **WHEN** `lvs probe net 2 Y` runs
- **THEN** it SHALL fail with `no layout counterpart` (LVS-CMD-011)

#### Scenario: Clear the highlights
- **GIVEN** a probe whose places are highlighted
- **WHEN** `lvs probe clear` runs
- **THEN** the session SHALL hold no highlights

### Requirement: Headless LVS
The headless tool (capability `hefesto-architecture`, Requirement "Headless command-line tool") SHALL run LVS from a command script. It SHALL exit with:
- 0 when the overall status is `clean`
- 1 for any other completed comparison
- 2 when inputs or setup could not be read

`-json` and the log SHALL be written as specified. This tool SHALL be the harness for golden tests against netgen (`tests/golden/LVS/CASES.md`).
Compatibility: native
(Hefesto decision: docs/decisions/product.md#P-5)

#### Scenario: CI gate
- **WHEN** `hefesto-cli -T sky130A -c "load inv; lvs -layout inv inv.spice sky130A comp.out -json; quit"` runs on a clean design
- **THEN** it SHALL exit 0 and write `comp.out` and `comp.json`

#### Scenario: The last lvs sets the status
- **GIVEN** a script whose first `lvs` ends in a mismatch and whose second `lvs` has a usage error
- **WHEN** the script ends with a plain `quit`
- **THEN** the tool SHALL exit 2: each `lvs` replaces the status of the one before

### Requirement: LVS status chip
On desktop, the top bar's LVS chip SHALL show the state of the last LVS run of the active layout:

| State | Text |
|---|---|
| no run | `LVS not run` |
| match | `LVS match` |
| mismatch | `LVS mismatch (<n>)`, where `<n>` is the number of mismatched pairs |
| error or cancelled | `LVS error` or `LVS cancelled` |
| stale | `LVS stale` |

The state SHALL become stale when the layout or either input netlist changes after the run, whatever the run's result was; a layout edit sets it. An input netlist or `.sch` document edited in memory and not yet saved SHALL also make it stale (M9 R9: the editor reports the edit with the file's path, which is compared as a normalized absolute path with the run's inputs). A later run SHALL replace `LVS stale` with that run's state. A second `lvs` refused with `LVS-CMD-008` (Requirement "Execution model") SHALL NOT change the chip. Activating the chip SHALL open the result browser (Requirement "Result browser").

**Interim rule until `lvs -layout`.** Until the layout source of `lvs -layout` exists (M9 task 11, after M7), the chip of the layout in the current window SHALL show the state of the latest run that read that layout cell; when no run read it, the state of the most recent completed run that read no layout (a netlist-file run); and otherwise `LVS not run`. A netlist-file run reads no layout cell, so only changes to its input netlists SHALL make it stale; a layout edit SHALL NOT.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-5)

#### Scenario: Edit after a match
- **GIVEN** the chip shows `LVS match` for cell `inv`
- **WHEN** the user paints metal1 in `inv`
- **THEN** the chip SHALL show `LVS stale`

#### Scenario: Edit after a mismatch, then a new run
- **GIVEN** the chip shows `LVS mismatch (1)` for cell `inv`
- **WHEN** the user deletes a box in `inv`, and then runs LVS again and it matches
- **THEN** the chip SHALL show `LVS stale` after the edit and `LVS match` after the new run

#### Scenario: In-memory schematic edit
- **GIVEN** the chip shows `LVS match` for cell `inv` after `lvs -layout inv lib/inv.sch`
- **WHEN** the user edits `lib/inv.sch` in the schematic editor without saving it
- **THEN** the chip SHALL show `LVS stale`

#### Scenario: Netlist-file run shown until lvs -layout
- **GIVEN** no run has read the layout cell `inv`, and `lvs a.spice b.spice` completed with one mismatched pair
- **WHEN** the window showing `inv` is current
- **THEN** the chip SHALL show `LVS mismatch (1)`; after the user paints metal1 in `inv` it SHALL still show `LVS mismatch (1)`, and after `a.spice` changes it SHALL show `LVS stale`
