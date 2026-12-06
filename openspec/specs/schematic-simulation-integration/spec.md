# Schematic Simulation Integration

## Purpose
Defines how schematics drive simulation and LVS in Hefesto (decisions P-12, P-7 and P-5). This covers:
- testbench schematics and their code blocks (`.include`, `.lib`, `.param`, `.control` ... `.endc`)
- turning a schematic netlist into a deck for the embedded ngspice engine
- the mapping between schematic nets and simulator vector names
- operating-point back-annotation on the schematic
- graphs embedded in schematics
- waveform cross-probing from schematic nets
- schematic-to-layout cross-probing through LVS results

xschem runs ngspice as a separate program and reads its raw files. Hefesto runs ngspice embedded (capability `simulation-engine-embedding`) and keeps the results in memory (capability `simulation-analyses-and-results`). Where xschem behaviour is reproduced, it is reproduced on top of that model.

**Compatibility adaptation.** This capability is about xschem, not Magic. The compatibility classes in `docs/spec-conventions.md` therefore apply relative to **xschem** (`StefanSchippers/xschem` @ `4142e6d6f1eb5cd0e271bb183f14202af374ce27`, version `3.4.8RC`):
- `exact`: identical to xschem's results (for example the same vector names and the same displayed values)
- `behavioral`: same results; mechanism or interaction MAY differ
- `informative`: xschem detail that Hefesto MAY differ from
- `native`: Hefesto-only, and cites `(Hefesto decision: docs/decisions/product.md#P-12)` or another decision

Traces use `(xschem ref: path/file.c:line)`, relative to the xschem `src/` directory. They exist for traceability only. Implementers SHALL work from this spec and SHALL NOT consult the GPL sources (capability `hefesto-licensing`).

Other capabilities own related parts:
- The netlist text: capability `schematic-netlisting`.
- Deck preparation, validation and model resolution: capability `simulation-netlist-preparation`.
- Jobs, vectors and raw files: capability `simulation-analyses-and-results`. Waveform viewer: capability `simulation-ui-and-crossprobe`.
- LVS entry point, result browser and layout cross-probing: capability `lvs-command`.

Open questions are in `docs/decisions/open-questions/SCHEM.md` (Q-SCHEM-n).

## Requirements

### Requirement: Schematic circuit source
A simulation testbench SHALL accept the source `schematic <file>` in addition to the sources of capability `simulation-netlist-preparation` (Requirement "Circuit sources"). With this source, the schematic is the complete testbench, as in xschem: its netlist (capability `schematic-netlisting`, `hier` mode, not LVS mode) SHALL be the deck. Hefesto SHALL treat it like a raw deck, apply Requirement "Control block translation", resolve file references, and validate it. The deck SHALL be generated in memory (capability `schematic-netlisting`, Requirement "In-process netlisting"). The `sim dut` command SHALL accept `schematic <file>` (capability `simulation-command`); `schematic simulate` (capability `schematic-command`) SHALL be the shortcut. See Q-SCHEM-17 for the corresponding change to capability `simulation-netlist-preparation`.

The deck SHALL be built in memory and handed to `simulation-netlist-preparation` as a raw deck (M9 R5): a testbench of source `none` whose lines are the deck's, keeping the testbench's name, PDK, corner and model lines, with `.control` blocks allowed; that capability's validation and sanitisation then apply, and a refusal fails the preparation with its diagnostic and starts no job. The file of `schematic <file>` is the open document of that path, with its unsaved edits, else the file as read. The deck SHALL be netlisted in the session's netlist environment, as `schematic deck` builds it (the Tcl bridge, so `tcleval(...)` values are evaluated; the active PDK root of portable netlist paths; the Interrupt), so `sim dut schematic <file>` and `schematic simulate` give the same deck for the same file (fix pass of M9 R5). A testbench that fails to netlist (an error of capability `schematic-netlisting`, Requirement "Errors and warnings") SHALL build no deck (`SCHEM-SIM-004`). A run whose only errors come from the net driver check of that requirement (`undriven node`, and `open net` or `shorted output node` made errors by `erc_open_net_is_error` or `erc_shorted_output_is_error`) SHALL still build the deck, in both modes of `xschem-compat`, and those findings SHALL be reported as warnings of the deck build (`SCHEM-SIM-004` is not reported); `schematic netlist`, `schematic check` and `hefesto-cli --netlist` on the same testbench still fail with exit status 10 (Q-SCHEM-53 option (a), approved by the user on 2026-11-27: the netlist status stays xschem's, and PDK testbenches whose netlist xschem writes can still be simulated). Any other error, alone or together with driver-check findings, SHALL build no deck.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-12)

#### Scenario: tcleval value in a schematic source
- **GIVEN** a testbench schematic with a resistor whose value is `tcleval(A=[ev7 \{ 2e-6 * 5e-6 \} ])`
- **WHEN** `sim dut schematic` names it and the deck is prepared
- **THEN** the resistor's element SHALL end with `A=1e-11`, as in the deck of `schematic deck`

#### Scenario: Deck handed to validation
- **GIVEN** a testbench schematic with a resistor, a `GND` label and a `code.sym` block
- **WHEN** its deck is built
- **THEN** the deck SHALL be the testbench's `hier` netlist with its control blocks translated, and the validator of `simulation-netlist-preparation` SHALL receive it; a refusal by the validator SHALL fail the build with the validator's diagnostic

#### Scenario: Refused deck
- **GIVEN** a testbench schematic whose deck has no analysis line
- **WHEN** it is prepared as a `schematic <file>` source
- **THEN** preparation SHALL fail with `Deck has no analysis` (`SIM-DECK-008`) and no job SHALL start

#### Scenario: Simulate an IHP testbench
- **GIVEN** IHP `sg13g2_tests/dc_lv_nmos.sch` open with the sg13g2 PDK active
- **WHEN** the user runs `schematic simulate`
- **THEN** a job SHALL run in the embedded engine with the schematic's netlist as its deck, and its DC sweep vectors SHALL be available in the waveform viewer

#### Scenario: Undriven node does not block the deck
- **GIVEN** the gf180mcu testbench `tests/test_nfet_03v3.sch`, whose netlist run fails only with the `undriven node` errors of `B` and `G` (its gate and bulk are driven by sources in its code block)
- **WHEN** `schematic deck` builds its deck, with `xschem-compat` ON or OFF
- **THEN** the deck SHALL be built from the netlist text, the two findings SHALL be reported as warnings and `SCHEM-SIM-004` SHALL NOT be reported, while `schematic netlist` on the same testbench SHALL still fail with exit status 10 (Q-SCHEM-53)

#### Scenario: Short together with an undriven node blocks the deck
- **GIVEN** a testbench whose netlist run fails with an `undriven node` error and a short between the labels `A` and `B`
- **WHEN** `schematic deck` builds its deck, with `xschem-compat` ON or OFF
- **THEN** no deck SHALL be built and `SCHEM-SIM-004` SHALL be reported (Q-SCHEM-53)

### Requirement: Testbench code blocks
Testbench text SHALL come from `netlist_commands` instances (for example `code.sym` and `code_shown.sym`, whose `value` attribute is copied), placed in the netlist as defined by capability `schematic-netlisting` (`place=header`, middle, `place=end`, `only_toplevel`). Typical content that Hefesto SHALL support: `.include`, `.lib <file> <section>`, `.param`, `.option`, `.temp`, `.save`, analysis lines, and `.control` ... `.endc` blocks. `.include` and `.lib` paths SHALL be resolved:
1. absolute paths as given, through the platform file services
2. relative paths against the netlist folder, then against the schematic's folder
3. paths below the PDK root of the `xschemrc` variables (`PDK_ROOT`, `SKYWATER_MODELS`, `SG13G2_MODELS`, ...) mapped to the PDK store (capability `hefesto-files-and-pdks`)

A resolved path SHALL be written into the deck as the absolute path of the file found. A path that resolves to no file SHALL be kept as written, with warning `SCHEM-SIM-002` naming it (ngspice may still find it at run time, for example through its `sourcepath`). `.lib <section>` with one argument (a section of a library file) names no file. Lines inside `.control` blocks are not resolved.

Compatibility: behavioral

(xschem ref: spice_netlist.c:328-350, spice_netlist.c:410-432, spice_netlist.c:578-612)

#### Scenario: Unresolved include kept
- **GIVEN** a code block `.include dc_lv_nmos.save` and no such file in the netlist folder or the schematic's folder
- **WHEN** the deck is prepared
- **THEN** the line SHALL be kept as written and warning `SCHEM-SIM-002` SHALL name `dc_lv_nmos.save`

#### Scenario: Corner library from the PDK store
- **GIVEN** sky130A installed in the PDK store and a testbench with `corner.sym` (`corner=ss`)
- **WHEN** the deck is prepared
- **THEN** it SHALL contain `.lib <PDK store>/sky130A/libs.tech/combined/sky130.lib.spice ss` and that file SHALL resolve

### Requirement: Control block translation
xschem testbenches drive ngspice from `.control` blocks that write raw files and quit. Before validation, Hefesto SHALL translate every `.control` ... `.endc` block of a schematic-source deck line by line:

| Control line | Translation |
|---|---|
| `write <file> [<vectors>]` | Capture the current plot (or the named vectors) into the job results under the name `<file>`; on desktop also write the raw file into the netlist folder if the setting "write raw files" is on (default off) |
| `set appendwrite` | Later `write` to the same name appends a plot, as in ngspice |
| `wrdata <file> ...` | Capture like `write`; export as text only if the setting is on |
| `quit`, `exit` | Removed |
| `shell ...`, `cd`, `load`, `source`, `codemodel`, `osdi`, `pre_osdi`, and the commands that start programs: `edit`, `gnuplot`, `hardcopy`, `aspice`, `rspice` | Rejected with `Control command '<cmd>' is not allowed in simulation decks` |
| `plot`, `print`, `meas`, `let`, `save`, analyses, `alter`, `alterparam`, `reset`, `remzerovec`, `foreach`, `if`, other commands | Passed through |

`.control` blocks SHALL then be allowed for schematic-source decks without setting `allowControl`. Messages that ngspice prints from the control block SHALL appear in the job log.

Each `;`-separated command of a control line SHALL be checked. In the deck, each `write` and `wrdata` command SHALL become a capture point, the line `echo hefesto-capture <n>`, where `<n>` indexes the deck's list of captures (the file name, the named vectors, whether it is `wrdata`, and whether `set appendwrite` is in effect); the job runner captures the plot when ngspice prints that line. The list reaches the prepared deck of `simulation-netlist-preparation` (its `captures`, in deck order) for the `schematic <file>` source and `schematic simulate` alike (M9 R7); a deck of any other source has none. A `write` without a file name captures under `rawspice.raw`. A command word that names no command until run time (a word starting with `$` or `!`), an `alias` whose command is a refused command, and a backquoted command that is refused SHALL be refused like the refused command itself, with the same message naming that word (`SCHEM-SIM-001`), in both modes of `xschem-compat`. As ngspice reads them, a command word SHALL be compared without its quote characters (`"shell"` and `'sh'ell` are `shell`), and a `+` continuation line inside a `.control` block SHALL be joined, with one space, to the control line before it before the check (the joined line is what the deck holds); a `+` line directly after `.control` has no line to join and SHALL be refused, naming `+`. Output redirection (`>`, `>>`, `<`) and `wrs2p` are passed through; where they may write is checked by the job runner (M9).

#### Scenario: Quoted shell and continuation refused
- **GIVEN** a code block holding, inside `.control`, `"shell" ls`, or the two lines `echo x ;` and `+ shell rm -f y`
- **WHEN** the deck is prepared
- **THEN** preparation SHALL fail with `Control command 'shell' is not allowed in simulation decks`

#### Scenario: Program-starting commands refused
- **GIVEN** a code block containing `gnuplot out v(a)` inside `.control`
- **WHEN** the deck is prepared
- **THEN** preparation SHALL fail with `Control command 'gnuplot' is not allowed in simulation decks`

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: Raw file write captured
- **GIVEN** a code block `.control` / `save all` / `op` / `write dc_lv_nmos.raw` / `set appendwrite` / `dc Vds 0 1.2 0.01 Vgs 0.3 1.0 0.1` / `write dc_lv_nmos.raw` / `.endc`
- **WHEN** the testbench is simulated
- **THEN** the job SHALL contain two plots under the name `dc_lv_nmos.raw`, an `op` plot and a `dc` plot, and no file SHALL be written with default settings

#### Scenario: Capture points handed to the job runner
- **GIVEN** a code block `.control` / `save all` / `op` / `write tb.raw` / `set appendwrite` / `dc V1 0 1 0.5` / `write tb.raw v(in)` / `wrdata tb.txt v(in)` / `.endc`
- **WHEN** it is prepared as a `schematic <file>` source
- **THEN** the prepared deck SHALL hold the lines `echo hefesto-capture 0` to `2` and the captures `tb.raw` (current plot), `tb.raw` (`v(in)`, appending) and `tb.txt` (`v(in)`, text, appending), in that order

#### Scenario: Shell through an alias refused
- **GIVEN** a code block containing `alias sh shell` inside `.control`
- **WHEN** the deck is prepared
- **THEN** preparation SHALL fail with `Control command 'shell' is not allowed in simulation decks`

#### Scenario: Shell refused
- **GIVEN** a code block containing `shell rm -f x.raw` inside `.control`
- **WHEN** the deck is prepared
- **THEN** preparation SHALL fail with `Control command 'shell' is not allowed in simulation decks`

### Requirement: Simulator vector names
A schematic net SHALL map to the simulator node name as follows, where the hierarchy path is that of capability `schematic-editing` (Requirement "Hierarchy path"), counted from the level at which the results were loaded (normally the top):
1. Global nets (capability `schematic-netlisting`, Requirement "Global nets") and `0` map to their own name.
2. Otherwise, a net that is a port of the current schematic is replaced by the parent net connected to that port, repeatedly, up to the loaded level; a net passed as an attribute value of the parent instance is replaced by that value first.
3. The resulting net is prefixed by the path components below the level where it was resolved, each followed by `.`, and each component that does not start with `x` or `X` is prefixed with `x` (the SPICE subcircuit-call prefix).
4. The name is lowercased.

The vector of a node voltage SHALL be that name (ngspice `v(<name>)` plot vector). Device currents SHALL use the device's full name: path, `spiceprefix`, instance name. Bus nets map bit by bit.

Compatibility: exact

(xschem ref: hilight.c:2155-2260, xschem.tcl:7252-7280)

#### Scenario: Internal node of a subcircuit
- **GIVEN** top instance `x1` of `inv`, and inside it an unlabeled net `net1` that is not a port
- **WHEN** the user probes `net1` while viewing `x1`
- **THEN** the vector name SHALL be `x1.net1`

#### Scenario: Port net resolved upwards
- **GIVEN** inside `x1` the port net `A`, connected at top level to net `IN`
- **WHEN** the user probes `A` while viewing `x1`
- **THEN** the vector name SHALL be `in`

### Requirement: Operating-point annotation
After an `op` analysis, or at cursor B of a DC or transient plot, Hefesto SHALL resolve the simulation tokens in symbol texts (capability `schematic-symbols-and-libraries`, Requirement "Text substitution tokens"):
- `@spice_get_voltage` (on a one-pin symbol): the voltage of its net
- `@spice_get_voltage(<net>)`: the voltage of `<net>` in the instance's scope (path + instance name + `.` + net), or of the global net
- `@spice_get_current`, `@spice_get_current(<dev>)`, `@spice_get_current_<param>(...)`: device current or the named device parameter
- `@spice_get_diff_voltage`: the voltage between the first two pins
- `@spice_get_node <expr> [<unit>]`: the value of the ngspice expression, for example `i(\@m.xm1.msky130_fd_pr__nfet_01v8[id])`, followed by the unit text
- `@#<n>:spice_get_voltage`: the voltage of the net on pin n

Values SHALL be formatted in engineering notation with the `ev_precision` setting (default 4) significant digits (capability `schematic-netlisting`, Requirement "expr evaluation", for the suffix rules). A net named `0` or `GND` (case-insensitive) SHALL show `0.0`. A vector that is not in the results SHALL show `-`. Before any results are loaded, the tokens SHALL show nothing. PDK annotation symbols that use `tcleval(... ngspice::get_node ...)` (for example `annotate_fet_params.sym`) SHALL work through the Tcl procedures of capability `schematic-symbols-and-libraries`. Annotations SHALL NOT be saved.

As landed in M9 R7 (task 16.2; the same in both modes of `xschem-compat` until the task 3.9 captures, SCHEM-SIM-02 and the new SCHEM-SIM cases, pin xschem's texts; row R7-SCHEMSIM-1, approved 2026-12-02):
- annotation is turned on by `schematic annotate on [<job>]` and `xschem annotate_op` (capability `schematic-command`) and reads one point: point 0 of an `op` plot, or the point whose scale value is nearest to cursor B (the first on a tie); results of another analysis without cursor B annotate nothing (`SCHEM-SIM-006`);
- a node voltage is the vector `v(<name>)` or `<name>` of Requirement "Simulator vector names", matched case-insensitively; `@spice_get_voltage(<net>)` is `<instance scope>.<net>`, else the global `<net>`;
- a device current of device `d` (its path prefix, `spiceprefix` and name, lowercased; `l` the first letter of its name) is the first saved of `i(d)`, `d#branch`, `@d[id]`, `@d[i]`, `@l.d[id]`, `@l.d[i]`, `l.d#branch`; a parameter `p` is `@d[p]`, else `@l.d[p]`;
- `@spice_get_node <expr> [<unit>]`: `<expr>` names one vector (`v(<node>)`, `i(<vector>)` with backslashes removed, or a vector name); arithmetic over vectors is pending (SCHEM-SIM-02) and shows `-`;
- the token texts reach the drawn symbol texts through capability `schematic-symbols-and-libraries` "Text substitution tokens" (pending: that capability's resolver and the `ngspice::` procedures still give nothing; open item of M9 R7 for its owner).

Compatibility: exact

(xschem ref: token.c:4797-5220, editprop.c:590-621)

#### Scenario: Node voltage label
- **GIVEN** an op result with `v(out)` = 1.2345678
- **WHEN** a `lab_show`-style symbol with text `@spice_get_voltage` on net `out` is drawn
- **THEN** it SHALL read `1.235`

#### Scenario: Small current
- **GIVEN** an op result with the drain current of `M1` = 2.5e-5 A
- **WHEN** a text `@spice_get_current` on `M1` is drawn
- **THEN** it SHALL read `25u`

#### Scenario: Voltages in the instance's scope and between pins
- **GIVEN** an op result with `v(x2.a)` = 0.5, `v(vdd)` = 1.8 and `v(out)` = 0.3, and instance `x2` with pins on `vdd` and `out`
- **WHEN** its texts `@spice_get_voltage(a)`, `@spice_get_voltage(VDD)` and `@spice_get_diff_voltage` are drawn
- **THEN** they SHALL read `0.5`, `1.8` (the global net) and `1.5`

#### Scenario: Annotation at cursor B of a DC plot
- **GIVEN** a DC plot whose sweep is 0, 0.5 and 1 with `v(out)` 0, 0.25 and 0.5
- **WHEN** annotation is asked without cursor B, then with cursor B at 0.6
- **THEN** the first SHALL fail with `SCHEM-SIM-006`, and the second SHALL annotate the point at 0.5: `@spice_get_voltage` on `out` reads `0.25`

### Requirement: Embedded graphs
A box on layer 2 whose property has `flags` containing `graph` SHALL be a waveform graph. Hefesto SHALL preserve all its attributes byte-for-byte on save, and SHALL draw it from the current job results using these keys:

| Key | Meaning |
|---|---|
| `node` | LF- or space-separated list of vectors or expressions, each optionally `"label;expr"` |
| `color` | Space-separated layer numbers, one per node |
| `x1`, `x2`, `y1`, `y2` | Axis ranges; `ypos1`, `ypos2` for digital lanes |
| `divx`, `divy`, `subdivx`, `subdivy` | Major and minor divisions |
| `unitx`, `unity` | Unit scaling (`1`, `m`, `u`, `n`, `p`, `k`, `M`, ...) |
| `logx`, `logy` | 1 for logarithmic axes |
| `dataset` | Sweep or step index to show, −1 for all |
| `sim_type` | Plot type to show: `op`, `dc`, `ac`, `tran`, `noise`, `sp`, ... |
| `rawfile` | Name of the results to show; matches the `write` name of Requirement "Control block translation" |
| `autoload` | 1: load the named results automatically when the schematic opens |
| `digital`, `mode`, `sweep`, `legend`, `cursor1_x`, `cursor2_x`, `hcursor1_y`, `hcursor2_y`, `hilight_wave`, `linewidth_mult`, `rainbow`, ... | Display options, preserved; supported as in capability `simulation-ui-and-crossprobe` where it has an equivalent |

Interacting with a graph (zoom, cursors) MAY update `x1`, `x2`, `y1`, `y2` and cursor keys, and that SHALL mark the document modified, as in xschem.

As landed in M9 R7 (task 16.2, the graph model a view draws; the drawing is the desktop's; the same in both modes of `xschem-compat` until the task 3.9 captures; row R7-SCHEMSIM-3, approved 2026-12-02): a graph whose `sim_type` names another analysis than the loaded results', or whose `rawfile` names other results (compared by file name), shows no data; a node is `label;expr` or `expr`, quoted entries kept whole; an expression is one vector matched as `xschem raw` matches names (arithmetic is pending with SCHEM-SIM-02 and gives a trace without data); a missing `color` entry repeats the previous node's layer (4 for the first); a `dataset` outside the results shows no data. Graph boxes inside a schematic used as a symbol SHALL be dropped (capability `schematic-symbols-and-libraries`).

Compatibility: behavioral

(xschem ref: draw.c:4047-4200, draw.c:5641-5800, save.c:5274-5277)

#### Scenario: IHP DC graph
- **GIVEN** the graph box of `dc_lv_nmos.sch` with `node=i(vd)`, `sim_type=dc`, `x1=0`, `x2=1.2`, `autoload=1`
- **WHEN** the testbench has been simulated
- **THEN** the graph SHALL show the drain current against the swept voltage from 0 to 1.2

#### Scenario: Graph of other results shows no data
- **GIVEN** a graph with `sim_type=dc`, or with `rawfile=other.raw`
- **WHEN** an `op` result, or results read from `tb.raw`, are loaded
- **THEN** its traces SHALL show no data

#### Scenario: Labelled node, colours and dataset
- **GIVEN** a graph with `node="\"Out;v(out)\" in"`, `color="7 8"` and `dataset=1`, and a DC result of two datasets
- **WHEN** it is drawn
- **THEN** the traces SHALL be labelled `Out` (layer 7) and `in` (layer 8) and SHALL show the second dataset only

### Requirement: Waveform cross-probing
Selecting a schematic net (wire, label or pin) and asking to probe it SHALL add the net's vector (Requirement "Simulator vector names") as a trace in the waveform viewer (capability `simulation-ui-and-crossprobe`). Probing a device SHALL add its current. Selecting a trace in the viewer SHALL highlight the corresponding schematic net at the current hierarchy level, and SHALL highlight it after descending or ascending (capability `schematic-editing`, Requirement "Net highlighting"). An option ("auto-highlight", xschem's `auto_hilight`) SHALL highlight nets automatically when they are selected.

As landed in M9 R10 (task 17.2): the desktop's waveform viewer adds the traces of `schematic probe -selection` (Probe in the Schematic tab), and selecting a trace highlights its net of the top level of the shown schematic (`schematic hilight net <name>`).

As landed in M9 R7 (task 16.2; core view-model form, the viewer and the highlight drawing are the desktop's; row R7-SCHEMSIM-2, approved 2026-12-02): `schematic probe` (capability `schematic-command`) gives the trace names; a schematic net's vectors in a job are `v(<name>)` or `<name>`, case-insensitively (the schematic branch of `simulation-ui-and-crossprobe` "Probing" uses this rule); a device's current vectors follow the order of Requirement "Operating-point annotation". From a trace back to the schematic: the path components of a node vector name instances of each level (a component equals the instance name, or `x` followed by it, case-insensitively) and its last component names the level's net, case-insensitively (the lowercased name when no net matches); a current vector names no net.

Compatibility: behavioral

(xschem ref: hilight.c:1974-2100, xschem.tcl:12012-12013)

#### Scenario: Probe from schematic
- **GIVEN** a completed transient job of `inv_tb.sch`
- **WHEN** the user selects the wire of net `out` and chooses Probe
- **THEN** the trace `v(out)` SHALL be added to the waveform viewer

#### Scenario: Trace back to a net below the top
- **GIVEN** a top level with instance `X1` whose schematic has the net `MID`
- **WHEN** the trace `x1.mid` is selected in the viewer
- **THEN** net `MID` SHALL be highlighted at hierarchy path `.X1.`; the trace `i(v1)` SHALL highlight no net

### Requirement: Schematic to layout cross-probing
When LVS compares a layout against a schematic (capability `lvs-command`), Hefesto SHALL be able to take the schematic side directly from a schematic file: it SHALL netlist the schematic in LVS netlist mode (capability `schematic-netlisting`, Requirement "LVS netlist mode", with option `lvs_ignore` on) in memory and pass the text to the LVS reader (capability `lvs-netlist-input`). After a comparison, Hefesto SHALL keep a map from each schematic-side netlist name to the schematic object it came from:
- net names to the hierarchical schematic net (Requirement "Simulator vector names" without lowercasing and without the `x` prefix rule)
- device and subcircuit instance names (including any `spiceprefix`) to the schematic instance and hierarchy path

Selecting a schematic net or instance SHALL highlight its layout partner (capability `lvs-command`, Requirement "Cross-probing"), or show `no layout counterpart`. Selecting a layout net or device in the LVS result browser SHALL highlight the matched schematic net or instance, descending to its hierarchy level if needed. Unmatched schematic objects SHALL be listed in the result browser with a link to the schematic.

As landed in M9 R7 (task 16.3; core view-model form, read-only use of the public `lvs-command` headers): a selected wire or label maps to its net's entry of the schematic side's name map (its level's file and net name), an instance to its device entry; the netlist name maps to its partner in the other circuit of the comparison, and the partner to the layout side's name map entry and its layout point (the way back is the same in reverse). The structured result of `lvs-command` records name pairs only for the pins of each compared pair, so until it records the matching's net and device pairs (open item of M9 R7 for `lvs-command`) only port nets cross-probe from a result; anything without a partner shows `no layout counterpart` or `no schematic counterpart` (`SCHEM-SIM-007`, a warning).

As landed in M9 R9 (task 16.3; no netgen reader, public `lvs-command` headers only): the partners come from the matching the structured result now records for every compared pair (`lvs-command` "Cross-probing": matched nets, devices and pins), so internal nets and devices cross-probe as well as the pins; a pair's pin table is used when the matching names no partner. A device is named in the result as the comparison names it (`<class>:<n>`, for example `nfet:1000`) and in a name map by its netlist name (`M1000`); the two are the same device when the names are equal ignoring case, or when the map name without its first letter equals the text after the result name's last `:`. The cross-probe view is that of the last LVS run whose schematic-side name map was made from the schematic shown at the top of the hierarchy (the active document when none was descended into) and whose other side is a layout: the most recent run first, then each document's last run. From the schematic command (capability `schematic-command`, option `lvs`):
- `schematic lvs -tolayout <net>` gives the layout places of the partner of net `<net>` of the level shown, and `schematic lvs -tolayout -selection` those of the selected objects in selection order (a wire, label or port: its net; any other instance: its device); each place is `{<use path> <x> <y> <type>}` in internal units, the use path from the layout side's top cell. An object without a partner adds nothing and reports `SCHEM-SIM-007` `no layout counterpart` as a warning; the command still succeeds.
- `schematic lvs -toschematic net|device <name> [<cell>]` gives the schematic object matched to a layout net or device of `<cell>` (default: the layout side's top cell) as `<file> wire|instance <index>`; when that file is the active document, the object becomes the selection and is highlighted as `schematic hilight selection` highlights it. Without a partner the result is empty and `SCHEM-SIM-007` `no schematic counterpart` is reported as a warning. Descending to the object's level when it is in another file is the desktop's (the shell opens `<file>`).

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-5)

#### Scenario: Highlight layout net from schematic
- **GIVEN** an LVS run of layout `inv` against `inv.sch` with net `Y` matched
- **WHEN** the user selects the `Y` wire in the schematic and chooses "Show in layout"
- **THEN** the layout net matched to `Y` SHALL be highlighted in the layout window

#### Scenario: Device back to schematic
- **GIVEN** the same run, with layout device `X0` matched to schematic device `XM1`
- **WHEN** the user taps `X0` in the result browser
- **THEN** the schematic instance `M1` SHALL be selected and highlighted

#### Scenario: Net without a partner
- **GIVEN** the same run, with the internal schematic net `mid` and a pin `VSS` that pin matching left unmatched
- **WHEN** the user selects either and chooses "Show in layout"
- **THEN** `no layout counterpart` SHALL be shown (`SCHEM-SIM-007`)

#### Scenario: Internal net through the matching
- **GIVEN** an LVS run in which the layout's internal net `a_1_2#` is matched to the schematic net `mid`
- **WHEN** the user selects the `mid` wire and chooses "Show in layout"
- **THEN** the layout place of `a_1_2#` SHALL be highlighted (M9 R9)

#### Scenario: Show in layout from the schematic command
- **GIVEN** `schematic lvs` compared the active document `fet.sch` with layout `fet` and matched port `d`
- **WHEN** `schematic lvs -tolayout d` is executed
- **THEN** it SHALL return one place `{{} <x> <y> <type>}` on the layout net `d`, and `schematic lvs -tolayout nope` SHALL return an empty list and report `no layout counterpart` (`SCHEM-SIM-007`, a warning)

#### Scenario: Layout device back to the schematic command
- **GIVEN** the same run, with layout device `M1000` (named `nfet:1000` in the result) matched to schematic instance 0 `M1`
- **WHEN** `schematic lvs -toschematic device M1000` is executed
- **THEN** it SHALL return `/w/fet.sch instance 0` and instance 0 SHALL be the selection of the active document, highlighted

### Requirement: Schematic-driven LVS command
The `lvs` command (capability `lvs-command`) SHALL accept a schematic file wherever it accepts a schematic netlist file: a `.sch` path SHALL be netlisted as in Requirement "Schematic to layout cross-probing", using the PDK's LVS conventions (`lvs_format`, `lvs_ignore`). The generated text SHALL be retrievable (`schematic netlist -lvs -lvsignore`, capability `schematic-command`) for comparison with the netlist xschem produces. The `.sch` side SHALL be netlisted in the session's netlist environment, as `schematic netlist` runs (the Tcl bridge for `tcleval(...)` values, the active PDK root, the Interrupt), so it is the text `schematic netlist -lvs -lvsignore` gives (fix pass of M9 R5; `lvs_ignore` on since M9 R9).

From the schematic (M9 R9, task 16.3): `schematic lvs [-layout <cell>] [<setup> [<log>]] [-list] [-json] [-blackbox] [-noflatten=<file-or-list>]` (capability `schematic-command`, option `lvs`) SHALL run `lvs -layout <cell> <file> [<setup> [<log>]] [options]` through the command registry, as a script would, where `<file>` is the active document's file and `<cell>` defaults to the cell named like the schematic's top level (the file name without `.sch`). Without `<setup>`, the netgen setup file of the active schematic PDK (capability `schematic-command` option `pdk`; `<PDK>/libs.tech/netgen/<PDK>_setup.tcl` under the PDK roots, as `lvs-command` "Setup file and input resolution" finds it) SHALL be passed when it exists; otherwise `lvs` uses its own default. The options are matched exactly, as `lvs` matches them, and may appear anywhere; an unknown option, `-layout` without its cell or given twice, or more than two positional words raise the usage error (`SCHEM-CMD-002`). The result, the log, `comp.json`, the headless status, the status chip and the result browser are those of the `lvs` call, and an `lvs` failure raises from `schematic lvs` with the `lvs` diagnostic. Because `lvs` reads the file, a document with unsaved changes, or one never saved, SHALL be refused with `SCHEM-CMD-004` `schematic: unsaved changes` before anything runs. The comparison is never made here: there is no netgen reader in the schematic area, and every comparison goes through `lvs-command`.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-5)

#### Scenario: LVS from schematic file
- **WHEN** the user runs `lvs -layout inv inv.sch sky130A`
- **THEN** `inv.sch` SHALL be netlisted in LVS mode in memory and compared with the layout netlist

#### Scenario: LVS from the schematic tab
- **GIVEN** the saved schematic `fet.sch` is the active document and layout cell `fet` is loaded
- **WHEN** `schematic lvs setup.tcl comp.out` is executed (the desktop's schematic tab runs the same command)
- **THEN** it SHALL run `lvs -layout fet <path of fet.sch> setup.tcl comp.out`, the result, `comp.out` and the status SHALL be those of that `lvs` call, and the run's name maps SHALL be kept for cross-probing

#### Scenario: Schematic LVS refuses unsaved changes
- **GIVEN** the active document has changes that are not saved
- **WHEN** `schematic lvs` is executed
- **THEN** it SHALL raise `SCHEM-CMD-004` `schematic: unsaved changes` and SHALL not run `lvs`

### Requirement: Results interchange with xschem
Hefesto SHALL export job results as ngspice raw files (capability `simulation-analyses-and-results`) that xschem can load, and SHALL import raw files written by ngspice runs started from xschem, so that graphs and annotations work on results from either tool. Vector names in exported files SHALL follow Requirement "Simulator vector names".

Compatibility: behavioral

(xschem ref: save.c:925-1186, save.c:1414-1488)

As landed in M9 R7 (task 16.2): import is `xschem raw_read` (capability `schematic-command`); export writes loaded results as an ngspice raw file, binary by default or ASCII, with the vector names as loaded (`SCHEM-SIM-006` when it cannot be written). The command that exports from the desktop is the waveform viewer's (task 17.2).

#### Scenario: Export and read back
- **GIVEN** the stored result of a `schematic simulate -wait` job
- **WHEN** it is written as a binary and as an ASCII raw file and each is read back with `xschem raw_read`
- **THEN** both SHALL hold the same vector names and values

#### Scenario: Import xschem raw file
- **GIVEN** `tb.raw` written by ngspice when the testbench was simulated from xschem
- **WHEN** it is imported into Hefesto and the schematic `tb.sch` is open
- **THEN** its embedded graphs and `@spice_get_voltage` annotations SHALL show the imported values

As implemented in M9 R10 (R7-GOLDEN-1 to -3, approved 2026-12-02; Q-SCHEM-80 and Q-SCHEM-81 amendments; SCHEM-SIM-01, -08 and -09 captures): with `xschem-compat` ON the `xschem` result commands copy xschem, with it OFF they keep the M9 R5/R7 behaviour:

- `xschem raw_read [<file> [<type>]]`: ON unloads the results loaded before (`free_rawfile(): clearing data` on stderr when something was loaded), then returns `1` when the file was loaded (`Raw file data read: <file>` and `points=<n>, vars=<n>, datasets=1 sim_type=<type>` on stderr) and `0` otherwise, without an error (no file named: `0`; a missing file: `raw_read(): failed to open file <file> for reading`). OFF returns empty, keeps the results loaded before on failure and raises `SCHEM-SIM-006`.
- `xschem raw <what>`: ON gives one dataset per plot (a nested `dc` sweep is one dataset); with nothing loaded every query but `loaded` raises `No raw file loaded`; an unknown query raises `Wrong command`; a dataset other than `0` (`-1`, every point, for `values`) or a point out of range gives empty (`points`, `values`) or `0` (`value`); an unknown vector gives empty for `value` and `values`; `value` prints `%.8g`, `values` each value as `%.16g` followed by a space, as one string. OFF keeps the interim formats of R5-4 (c).
- `xschem simulate [<callback>]`: ON prints `Simulation started: execution ID: <n>` on stdout (n counts from 0 per interpreter), loads nothing (the callback loads the results with `xschem raw_read`) and returns empty, also without a callback (R10-SCHEM-1, standing rule). OFF loads the job's stored result before the callback and returns the job id.

#### Scenario: Raw queries copy xschem with xschem-compat ON
- **GIVEN** `xschem-compat` ON and the SCHEM-SIM-08 raw file, whose `dc` plot is a nested sweep of 9 points
- **WHEN** `xschem raw_read sim08.raw dc`, `xschem raw datasets`, `xschem raw value v(out) 2`, `xschem raw value v(out) 99` and `xschem raw frob` run
- **THEN** they SHALL return `1`, `1`, `0.57142857`, `0` and raise `Wrong command`; with `xschem-compat` OFF `xschem raw datasets` SHALL count each outer step (3) and `xschem raw frob` SHALL raise `xschem raw: unknown query "frob"`

#### Scenario: Simulate with a callback loads nothing first
- **GIVEN** `xschem-compat` ON and a testbench with an analysis
- **WHEN** `xschem simulate {set ::called [xschem raw loaded]}` runs
- **THEN** it SHALL return empty, `::called` SHALL be `-1`, and `Simulation started: execution ID: 0` SHALL be printed; with `xschem-compat` OFF it SHALL return the job id and `::called` SHALL be `0`

### Requirement: Simulation launchers
xschem testbenches often contain launcher instances whose `tclcommand` runs xschem Tcl commands (`xschem netlist`, `simulate`, `xschem raw_read <file> <type>`, `xschem annotate_op`, `xschem setprop ...`). Hefesto SHALL map these commands, run in the sandboxed Tcl interpreter, to its own operations: `xschem netlist` to `schematic netlist`, `simulate` to `schematic simulate`, `xschem raw_read` and `xschem annotate_op` to loading the named results and turning annotation on. Unsupported commands SHALL report `xschem command '<cmd>' is not supported` and SHALL NOT stop the rest of the script. Changes to the xschem simulator command variables (`sim(spice,...)`) SHALL be ignored, because the simulator is embedded.

The launcher SHALL run only after the user confirmed launchers for its document (capability `schematic-symbols-and-libraries`, Requirement "Script execution permission"). A command that is not supported, or that answers `not implemented yet`, SHALL be reported as a warning (`SCHEM-SIM-003`) with its message, and the script SHALL go on; any other error SHALL stop the script as in Tcl. Since M9 R5 `simulate` and `xschem simulate` start a job (capability `schematic-command`) and `xschem raw_read` loads results, and since M9 R7 (task 16.2) `xschem annotate_op` turns annotation on; their errors (for example a raw file that cannot be read, or no results to annotate, `SCHEM-SIM-006`) stop the script (R5-4 (e), approved 2026-12-01). The `sim` array SHALL be as it was before the launcher ran.

Compatibility: behavioral

(xschem ref: scheduler.c:3780-3870, xschem.tcl:983-1043)

#### Scenario: Simulate from a launcher
- **GIVEN** a confirmed launcher `tclcommand="simulate; xschem simulate"` in a testbench whose deck has an analysis
- **WHEN** it runs
- **THEN** two jobs SHALL be submitted and no `SCHEM-SIM-003` SHALL be reported; with `xschem-compat` OFF the results of the second SHALL be loaded (`xschem raw loaded` returns 0), with it ON nothing SHALL be loaded (`-1`; Q-SCHEM-81 amendment, R7-GOLDEN-2)

#### Scenario: Unsupported command does not stop the launcher
- **GIVEN** a confirmed launcher `tclcommand="xschem no_such_command; xschem netlist"`
- **WHEN** it runs
- **THEN** warning `SCHEM-SIM-003` SHALL report `xschem command 'no_such_command' is not supported`, and the netlist SHALL be written

#### Scenario: Unreadable raw file stops the launcher
- **GIVEN** a confirmed launcher `tclcommand="xschem raw_read missing.raw; set after 1"`, with `xschem-compat` OFF
- **WHEN** it runs
- **THEN** it SHALL stop with `xschem raw_read: cannot read missing.raw ...` (`SCHEM-SIM-006`), no `SCHEM-SIM-003` SHALL be reported and `after` SHALL not be set

#### Scenario: Unreadable raw file with xschem-compat ON
- **GIVEN** the same launcher with `xschem-compat` ON
- **WHEN** it runs
- **THEN** `xschem raw_read` SHALL return `0`, unload the results loaded before, print `raw_read(): failed to open file missing.raw for reading` on stderr, raise no error, and the script SHALL go on (Q-SCHEM-80 amendment, R7-GOLDEN-1, approved 2026-12-02; M9 R10)

#### Scenario: IHP OP annotate launcher
- **GIVEN** the launcher `descr="OP annotate" tclcommand="xschem annotate_op"` in an IHP testbench that has been simulated
- **WHEN** the user Ctrl+clicks it and confirms
- **THEN** the operating-point annotation SHALL be turned on with the latest job's `op` plot
