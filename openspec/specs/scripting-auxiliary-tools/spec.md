# Auxiliary Scripting Tools

## Purpose
Documents the auxiliary Tcl scripts and launchers that are installed with Magic:
- the socket command server;
- the BSI menu helpers;
- the reference-library stripper;
- the netlist maze-router front end;
- the tkcon console glue and the minimal Tk shell;
- the legacy revision-0 gencell toolkit;
- the technology-builder prototype;
- the `magicexec`/`magicdnull` interpreter launchers.

Most of this capability is `informative`. Hefesto MAY omit these tools. Where Hefesto provides an equivalent, the data-affecting behavior marked `behavioral` or `exact` (file rewriting, routing order) SHALL match.

## Requirements

### Requirement: Socket command server is opt-in
The system SHALL NOT open any network listener during normal startup. The script `socketcmd.tcl` is installed but never sourced automatically. When a user sources it, it SHALL:
- listen on TCP port 12946 on all interfaces;
- configure each accepted connection as non-blocking, line-buffered, with CRLF translation;
- for every complete line received, echo the line to stdout and evaluate it as a script with full privileges;
- close the connection on end-of-file.

It performs no authentication. In Hefesto the script cannot run, because the Tcl sandbox denies `socket` (capability `hefesto-scripting`). Any remote-control equivalent is governed by capability `hefesto-security` (Requirement "No remote command server by default"); see Q-SCRIPT-12.
Compatibility: informative

(Magic ref: tcltk/socketcmd.tcl:1-27, tcltk/magic.tcl.in:239-280)

#### Scenario: No port at startup
- **WHEN** magic starts with default options
- **THEN** no TCP port SHALL be listening

#### Scenario: Remote command after opt-in
- **GIVEN** `source $CAD_ROOT/magic/tcl/socketcmd.tcl` was run
- **WHEN** a client connects to port 12946 and sends `box 0 0 10 10\r\n`
- **THEN** the box SHALL become (0,0)-(10,10)

### Requirement: Reference-library stripper
`strip_reflibs.tcl` is a standalone script, not loaded by the editor. It SHALL process every `*.mag` file in the current directory. For each file it SHALL remove every line beginning with `string GDS_START` or `string GDS_END`, keep all other lines (including `string GDS_FILE`), and write the result back in place through a temporary file `tmp.mag`. If a file cannot be opened, it SHALL print `Error: can't open file <name>` and continue with the next file. The effect is that cells become library references whose GDS content is not copied on output (see capability `gds-read`).
Compatibility: exact

(Magic ref: tcltk/strip_reflibs.tcl:1-41)

#### Scenario: Strip offsets
- **GIVEN** `inv.mag` contains the lines `string GDS_FILE cells.gds`, `string GDS_START 1024` and `string GDS_END 4096`
- **WHEN** the script runs in that directory
- **THEN** `inv.mag` SHALL contain `string GDS_FILE cells.gds` and neither of the other two lines

### Requirement: BSI menu helpers
`bsitools.tcl` is installed but not loaded. If it is sourced, it SHALL define:
- `magic::add_menu F tool text`: a menu button `F.titlebar.mbuttons.<tool>` with a menu `...<tool>.toolmenu`;
- `magic::add_menu_command F tool text command`;
- `magic::add_menu_separator F tool`.

These behave like the toolkit menu hooks in `pcell-toolkit`.
Compatibility: informative

(Magic ref: tcltk/bsitools.tcl:1-34, tcltk/magic.tcl.in:263-272)

#### Scenario: Not loaded by default
- **WHEN** magic starts
- **THEN** `info commands magic::add_menu` SHALL be empty

### Requirement: Netlist maze-routing script
`mazeroute.tcl` is loaded at startup when present. It defines `mazeroute <netfile>`. If `<netfile>` cannot be opened, the command SHALL try `<netfile>.net`. If that also fails, it SHALL print `Can't read netlist file <netfile>` and return `1`. Otherwise it SHALL:
1. Discard the first line of the file.
2. Treat blank lines as net separators.
3. Within each net, route consecutive terminal pairs as a chain: for each terminal after the first, run `iroute route -dlabel <previous> -slabel <current> -timeout 3`.

A line ends at `\n`, `\r\n` or `\r` (Tcl's `gets`); each terminal name is passed to `iroute` as one word, leading spaces included. Each route SHALL be issued through the command layer as the script's `iroute` line is: with the project's interpreter it is evaluated as a Tcl command in the procedure's frame (so a script that redefines `iroute` sees its own procedure called), so its console messages and its Tcl result are Magic's. The result of a route is discarded and the next route is attempted; a route that raises a Tcl error (or any failed route in strict mode, or a missing `iroute` command) ends the procedure with that error. The command's result is empty when the file was read. A net with a single terminal issues no route.

Differences from the script (Q-SCRIPT-60..63):
- **Separator and comment lines (Q-SCRIPT-60).** With `magic-compat` ON only an empty line separates nets and every other line is a terminal, as in the script. With it OFF a line of spaces and tabs also separates nets, and a line starting with `#` is a comment that neither names a terminal nor ends the net.
- **Interrupt (Q-SCRIPT-61).** With `magic-compat` ON each route clears a pending interrupt before it starts, as Magic's Tcl dispatch does, so an interrupt stops only the route running at the time. With it OFF a user interrupt ends the file: one still pending, or one that stopped a route (counted by `iroute` even when it painted the best path found before the interrupt). A route stopped by its `-timeout` or by the search-memory limit is not a user interrupt, although it also answers `Route interrupted`, and the file goes on.
- **Size limit (Q-SCRIPT-62).** In both settings a netlist file larger than 64 MiB is refused before any route with `Netlist file <netfile> is larger than 67108864 bytes; nothing routed.` (TOOLS-MAZE-003) and the result `1`.
- **File release (Q-SCRIPT-63).** In both settings the file is read whole and released before the first route (Magic's procedure never closes it).

The maze helper's acceptance of a route result (`routenet`) SHALL take `Route success`, `Route best before interrupt` and `Route already routed` as routed and any other result as a failure.

The script also defines an interactive "maze helper" window, with lists of unrouted and routed nets, route/rip-up/verify actions, and saving and loading of failed nets. It is reachable from the wrapper's Options menu as `Maze Router`. Hefesto provides the helper as a desktop panel (not on iPadOS) driving the same commands, with these differences from Magic's script (in both `magic-compat` settings unless a setting is named):
- **Nets with fewer than two pins (Q-LEGACY-49).** Routing such a net leaves it in the unrouted list with a console note and goes on with the next selected net (Magic's helper stops with an unset-variable Tcl error, or reuses the previous net's result).
- **No parameter window (Q-LEGACY-54).** The helper has no Params button; Magic's `genmazeparams` window fails before it opens. The route parameters are set with `iroute layers`, `iroute contacts`, `iroute spacings` and `iroute wizard`.
- **Netlist line rules (Q-SCRIPT-70).** The helper reads a netlist with the line rules of `mazeroute` (Q-SCRIPT-60): with `magic-compat` ON only an empty line separates nets; with it OFF a line of spaces and tabs also separates nets and a line starting with `#` is a comment.
- **Size limit (Q-SCRIPT-71).** A netlist or failed-net file larger than 64 MiB is refused with `File <file> is larger than 67108864 bytes; nothing loaded.` and the lists are kept; the limit also holds for a file that grows after its size is checked (the read stops past the limit).
- **Save failed target (Q-LEGACY-138).** Save failed… proposes `<netlist>.failed` and writes the file the user chose (Magic's `savefailed` writes the failed nets over the loaded netlist file).
- **Interrupt (Q-LEGACY-139).** While a Route run goes, Route becomes Interrupt; it stops the running route through the interrupt token and no further net is attempted.
- **Endpoint obstruction flag (Q-LEGACY-140).** With `magic-compat` ON the flag that obstructs net endpoints before routing survives loading a new netlist (Magic's `set $Opts(preproutes) 0` sets a variable named after the flag's value); with it OFF loading a netlist clears it.
- **Sort (Q-LEGACY-141).** Nets with more pins come first, and nets with the same pin count by their leftmost pin, as `sortnets`. With `magic-compat` ON the nets are compared in the order of Tcl's `lsort -command` merge sort and each comparison of two nets with the same pin count runs `goto` on every pin of both, so the console lines and the final box are Magic's; with it OFF each net that shares its pin count with another is looked up once and the box is restored afterwards.

The `.net` fallback and the chain order are reproduced in both `magic-compat` settings (Q-SCRIPT-30, resolution: replicate). The script drives `iroute` (capability `router-maze-iroute`), so it is provided and tested together with that capability.
Compatibility: behavioral

(Magic ref: tcltk/mazeroute.tcl:1-675, textio/txCommands.c:1491-1510, netmenu/NMnetlist.c:468-485) (See Q-SCRIPT-30, Q-SCRIPT-60, Q-SCRIPT-61, Q-SCRIPT-62, Q-SCRIPT-63, Q-SCRIPT-70, Q-SCRIPT-71, Q-LEGACY-49, Q-LEGACY-54, Q-LEGACY-138, Q-LEGACY-139, Q-LEGACY-140, Q-LEGACY-141.)

#### Scenario: Chain routing order
- **GIVEN** a `.net` file whose first line is a header, followed by the lines `a`, `b`, `c`, an empty line, and `d`, `e`
- **WHEN** `mazeroute f.net` runs
- **THEN** the routes SHALL be attempted in this order: a←b, b←c, d←e (destination←source)

#### Scenario: Netlist file fallback
- **GIVEN** a file `f.net` and no file `f`
- **WHEN** `mazeroute f` runs
- **THEN** the nets of `f.net` SHALL be routed; when both `f` and `f.net` exist, `f` SHALL be read

#### Scenario: Unreadable netlist file
- **GIVEN** neither `nothere` nor `nothere.net` can be read
- **WHEN** `mazeroute nothere` runs
- **THEN** `Can't read netlist file nothere` SHALL be printed on stderr, no route SHALL be issued, and the result SHALL be `1` (not a Tcl error)

#### Scenario: Net with one terminal
- **GIVEN** a `.net` file with a header, the net `lone`, an empty line and the net `x`, `y`
- **WHEN** `mazeroute` runs
- **THEN** only the route x←y SHALL be attempted

#### Scenario: Comment and blank-looking lines with magic-compat ON
- **GIVEN** `magic-compat` ON and a `.net` file with a header and the lines `# c`, `a`, two spaces, `b`
- **WHEN** `mazeroute` runs
- **THEN** the routes SHALL be `# c`←`a`, `a`←(two spaces), (two spaces)←`b`

#### Scenario: Comment and blank-looking lines with magic-compat OFF
- **GIVEN** `magic-compat` OFF and a `.net` file with a header and the lines `# c`, `a`, `#x`, `b`, a line of a space, a tab and a space, `c`, `d`
- **WHEN** `mazeroute` runs
- **THEN** the routes SHALL be a←b and c←d

#### Scenario: Interrupt during mazeroute with magic-compat ON
- **GIVEN** `magic-compat` ON, a net `a`, `b`, `c`, `d`, and an interrupt during the first route
- **WHEN** `mazeroute` runs
- **THEN** the first route SHALL be interrupted and the routes b←c and c←d SHALL still be attempted

#### Scenario: Interrupt during mazeroute with magic-compat OFF
- **GIVEN** `magic-compat` OFF, a net `a`, `b`, `c`, `d`, and an interrupt during the first route
- **WHEN** `mazeroute` runs
- **THEN** no further route SHALL be attempted, also when the first route painted the best path found before the interrupt

#### Scenario: A route timeout does not end mazeroute with magic-compat OFF
- **GIVEN** `magic-compat` OFF, a net `a`, `b`, `c`, `d`, and a first route stopped by its `-timeout` with no interrupt pressed
- **WHEN** `mazeroute` runs
- **THEN** the routes b←c and c←d SHALL still be attempted

#### Scenario: Netlist file over the size limit
- **GIVEN** a `.net` file larger than 64 MiB
- **WHEN** `mazeroute` runs, in either `magic-compat` setting
- **THEN** TOOLS-MAZE-003 SHALL be reported, no route SHALL be issued, and the result SHALL be `1`

#### Scenario: A failing route ends the procedure only as Tcl does
- **GIVEN** a net `a`, `b`, `c` whose first route fails without a Tcl error
- **WHEN** `mazeroute` runs outside strict mode
- **THEN** the route b←c SHALL still be attempted; in strict mode, or when the first route raises a Tcl error, `mazeroute` SHALL fail with that error and attempt no further route

#### Scenario: Helper net with one pin
- **GIVEN** the maze helper with the nets `n1` (pins `a`, `b`) and `n2` (pin `c` only) selected in the unrouted list
- **WHEN** the user runs Route
- **THEN** `n2` stays in the unrouted list with a console note, and `n1` is routed as a chain

#### Scenario: Helper failed net put back reordered
- **GIVEN** the maze helper with the net `VDD p1/s n2/s p3/s` selected and its second route answering `Route unroutable`
- **WHEN** the user runs Route
- **THEN** the routes are `iroute route -slabel VDD -dlabel p1/s -timeout 3` then `-slabel p1/s -dlabel n2/s`, and the net goes back to the unrouted list where the selection started as `p1/s n2/s p3/s VDD` (Magic's `routenet`)

#### Scenario: Helper Verify of a routed net
- **GIVEN** a routed net whose layout carries a label not in the net
- **WHEN** the user runs Verify on it
- **THEN** the console shows Magic's `ERROR:  Net entry <x> in layout is not in the netlist!` line and the net moves to the unrouted list; a net whose labels match prints `VERIFIED` and stays

#### Scenario: Helper Interrupt (Q-LEGACY-139)
- **GIVEN** a Route run over several selected nets
- **WHEN** the user presses the panel's Interrupt during a route
- **THEN** that route is stopped through the interrupt token, its net is judged by `routenet`'s acceptance when it was the net's last route (else it stays as it was), and no further net is attempted

#### Scenario: Interrupt during a helper run
- **GIVEN** the desktop maze helper running Route over three selected nets
- **WHEN** the user clicks Interrupt while the second route of the first net searches, or in a frame drawn between two of the run's commands
- **THEN** the click is taken mid-run (the desktop draws frames between the run's commands and while one reports); a running route stops at its next check of the interrupt token, a click between two commands sets no token, the run ends after the current route, the nets not yet tried stay selected in the unrouted list, DRC is turned back on as the run ends, and until then the panel's other buttons and lists take no action and console lines wait

#### Scenario: Helper netlist lines with magic-compat ON (Q-SCRIPT-70)
- **GIVEN** `magic-compat` ON and a netlist whose nets are separated by a line of spaces and hold a line `# note`
- **WHEN** the helper loads it
- **THEN** only empty lines separate nets, so the line of spaces and `# note` are pins of the nets they appear in

#### Scenario: Helper netlist lines with magic-compat OFF (Q-SCRIPT-70)
- **GIVEN** `magic-compat` OFF and the same netlist
- **WHEN** the helper loads it
- **THEN** the line of spaces separates nets and `# note` is a comment that names no pin

#### Scenario: A new netlist keeps the obstruction flag with magic-compat ON (Q-LEGACY-140)
- **GIVEN** `magic-compat` ON and the endpoint obstruction flag set
- **WHEN** the helper loads another netlist
- **THEN** the flag is still set

#### Scenario: A new netlist clears the obstruction flag with magic-compat OFF (Q-LEGACY-140)
- **GIVEN** `magic-compat` OFF and the endpoint obstruction flag set
- **WHEN** the helper loads another netlist
- **THEN** the flag is cleared

#### Scenario: Save failed proposes the .failed file (Q-LEGACY-138)
- **GIVEN** the helper with the netlist `inv.net` loaded and unrouted nets
- **WHEN** the user runs Save failed…
- **THEN** the proposed file is `inv.failed`, the unrouted nets are written to the file the user chose, one Tcl list per line, and `inv.net` is unchanged

#### Scenario: Helper files over 64 MiB are refused (Q-SCRIPT-71)
- **GIVEN** a netlist or failed-net file larger than 67108864 bytes, or one that grows past that size while it is read
- **WHEN** the helper loads it with Load netlist or Load failed…
- **THEN** the console shows `File <file> is larger than 67108864 bytes; nothing loaded.` and the lists are unchanged

#### Scenario: Helper Sort with magic-compat ON (Q-LEGACY-141)
- **GIVEN** `magic-compat` ON and unrouted two-pin nets `x`, `y`, `z`, `w`
- **WHEN** the user runs Sort
- **THEN** the nets are ordered by their leftmost pin and the `goto` lines are those of Tcl's merge sort comparing (x, y), (z, w), (y, w), (x, w), (x, z), each running `goto` on both nets' pins, so the box ends where Magic's does

#### Scenario: Helper Sort with magic-compat OFF (Q-LEGACY-141)
- **GIVEN** `magic-compat` OFF and unrouted nets with pin counts 2, 3 and 2
- **WHEN** the user runs Sort
- **THEN** the three-pin net comes first, only the two two-pin nets are looked up, each once, and the box is restored

### Requirement: Console integration
When run under the tkcon console, the console interpreter SHALL provide:
- `magic::dialog` (prompt for a line, using `?` as the prompt character), `magic::consolegeometry`, `magic::consolefocus`, `magic::suspendout` and `magic::resumeout` as aliases into the editor interpreter;
- a prompt character set by the engine: `%` normally, `]` while DRC runs, `:` during long-command entry;
- closing the console window SHALL run `magic::quit`, which asks about unsaved cells; the console's `exit` SHALL call the editor's `quit`;
- a console "new console" action SHALL NOT load a second editor instance.

The minimal shell `tkshell` SHALL provide a scrolled text evaluator with history, used by the per-window command entry (see `ui-gui-managers`).
Compatibility: informative

(Magic ref: tcltk/console.tcl:1-135, tcltk/tkshell.tcl:1-202, tcltk/tclmagic.c:787-791,1128-1154)

#### Scenario: Exit from console
- **GIVEN** a modified, unsaved cell
- **WHEN** the console window is closed
- **THEN** the user SHALL be asked whether to discard changes

### Requirement: Interpreter launchers
The `magic` launcher script SHALL choose the interpreter as follows:
1. Without `-noconsole`, it SHALL run tkcon, evaluate `console.tcl` in the console interpreter, and source `magic.tcl` in a child interpreter. With `-dnull`, Tk is not required.
2. With `-noconsole`, it SHALL exec `magicexec`, a Tk shell whose startup file is `magic.tcl`.
3. With `-noconsole -dnull`, `--version`, `--commit` or `--prefix`, it SHALL exec `magicdnull -nowrapper <args>`, a plain Tcl shell whose startup file is `magic.tcl` and which sets the global `batch_mode` to `true`.

Arguments SHALL be passed with their quoting preserved. The interpreter's globals `argv` and `argc` are therefore: for tkcon, the words without `-dnull` and `-noc…`; for `magicexec`, every word; for `magicdnull`, `-nowrapper` followed by every word. `hefesto-cli --magic` starts its interpreter with the same `argv`, `argc` and `batch_mode` for its Magic options.
Compatibility: informative

(Magic ref: tcltk/magic.sh.in:1-72, tcltk/magicdnull.c:25-61, tcltk/magicexec.c:60-87)

#### Scenario: Batch mode flag
- **WHEN** `magic -dnull -noconsole` starts
- **THEN** the global `batch_mode` SHALL be `true`

#### Scenario: Batch argv
- **WHEN** `magic -dnull -noconsole -norc s.tcl a.gds` starts
- **THEN** the global `argv` SHALL be `-nowrapper -dnull -noconsole -norc s.tcl a.gds`

### Requirement: Legacy gencell toolkit revision 0
`toolkit_rev0.tcl` is installed but not loaded. It is superseded by `toolkit.tcl`. Its contract SHALL be documented for migration only. Each device provides `<lib>::<type>_params`, `_check` and `_draw`, all taking the cell name `gname`. Parameters are stored as individual cell properties (`cellname property gname <pname> <value>`) and not as one dictionary. Generated cells are named `<type>_<n>`, where n is the first integer, counting up from 1, for which no loaded cell has that name. Control-P is bound to `magic::gen_params`. Hefesto SHALL be able to open cells produced by it as ordinary cells with properties.
Compatibility: informative

(Magic ref: tcltk/toolkit_rev0.tcl:1-284)

#### Scenario: Legacy naming
- **GIVEN** cells `pfet_1` and `pfet_2` exist
- **WHEN** the rev-0 toolkit creates another `pfet`
- **THEN** the new cell SHALL be named `pfet_3`

### Requirement: Technology builder prototype
`techbuilder.tcl` SHALL be treated as an unfinished prototype. It requires the BLT package and creates a tabbed `.techwizard` window with embedded layout windows `tech_layers` and `drc_rules`. It is not loaded by default and has no data-format effects.
Compatibility: informative

(Magic ref: tcltk/techbuilder.tcl:1-113)

#### Scenario: Not loaded by default
- **WHEN** magic starts
- **THEN** no `.techwizard` window SHALL exist

### Requirement: Netlist file format for maze routing
A netlist that `mazeroute` (Requirement "Netlist maze-routing script") and the maze helper read SHALL be a text file, by convention with the extension `.net`, with this structure:

```ebnf
net_file  = first_line , { line } ;
first_line = { char } , EOL ;        (* discarded, whatever it holds: Magic writes " Netlist File" *)
line      = separator | terminal ;
separator = EOL ;                    (* an empty line ends the current net *)
terminal  = char , { char } , EOL ;  (* the whole line is one terminal name, leading spaces included *)
EOL       = "\n" | "\r\n" | "\r" ;
```

Consecutive terminal lines form one net, and a separator ends it. Terminal names are hierarchical label names (`useid/useid/label`) and are passed to `iroute` as single words. With `magic-compat` OFF, a line of only spaces and tabs is also a separator, and a line starting with `#` is a comment: it neither names a terminal nor ends the net (Q-SCRIPT-60, Q-SCRIPT-70). No header check is made, nothing is written back, and no order other than the file order is applied.

The format is the one Magic's netlist window writes. That window, its reader and its writer are not part of Hefesto: capability `netlist-window` was removed from scope on 2026-12-03 (Q-LEGACY-149).

Compatibility: behavioral
(Magic ref: tcltk/mazeroute.tcl:20-80, netmenu/NMnetlist.c:395-470) (See Q-SCRIPT-60, Q-SCRIPT-70.)

#### Scenario: Two nets
- **GIVEN** a file whose lines are ` Netlist File`, an empty line, `clk_0/clk`, `reg_0/clk`, an empty line, `reg_0/q`, `alu_0/a`
- **WHEN** `mazeroute` reads it
- **THEN** it routes two nets, {clk_0/clk, reg_0/clk} and {reg_0/q, alu_0/a}, in file order
