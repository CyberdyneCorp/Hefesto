# Simulation Netlist Preparation

## Purpose
Defines how Hefesto builds the SPICE deck that the embedded ngspice engine runs (capability `simulation-engine-embedding`). The deck is built from:
- a circuit under test (DUT): extracted layout netlisted by the SPICE netlister (capabilities `netlist-spice-options`, `netlist-spice-hierarchy`, `netlist-spice-devices`), optionally with `extresist` parasitic networks (capability `extresist-output`); or an imported netlist
- a testbench: stimuli, analyses and saved vectors
- PDK model libraries, resolved through the PDK store of capability `hefesto-files-and-pdks`
- process, voltage and temperature corners

This capability also defines the net-name map that capability `simulation-ui-and-crossprobe` uses to probe layout nets, and how decks are validated before they reach ngspice.

ngspice reference: release ngspice-47, SourceForge `ngspice` tag commit `a80f6e3e` (Q-SIM-7; re-checked 2026-11-22, the specs were first written from master `7aa47164`).

## Requirements

### Requirement: Circuit sources
A simulation testbench SHALL take its DUT from exactly one of these sources:

| Source | DUT text |
|---|---|
| `layout <cell>` | Netlist generated from the layout of `<cell>` (Requirement "Layout DUT netlist generation") |
| `netlist <file>` | An imported SPICE file that defines a `.subckt` named by the user |
| `schematic <file>` | An xschem-compatible testbench schematic whose netlist is the complete deck (capability `schematic-simulation-integration`, Requirement "Schematic circuit source") |
| `none` | No DUT. The testbench is a complete deck written by the user (Requirement "Raw decks"). |

The generated deck SHALL be held in memory and passed to ngspice as lines (Requirement "Deck delivery"). Writing it to disk SHALL NOT be required on any platform. A copy SHALL be written only when the user asks for it (`sim deck write`, capability `simulation-command`).

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7, docs/decisions/product.md#P-12)

#### Scenario: Schematic source
- **GIVEN** an IHP testbench schematic `dc_lv_nmos.sch`
- **WHEN** a testbench with source `schematic dc_lv_nmos.sch` is prepared
- **THEN** the deck SHALL be the schematic's netlist, generated in memory

#### Scenario: Layout source on iPad
- **GIVEN** cell `inv` open on iPad and a testbench with source `layout inv`
- **WHEN** the simulation starts
- **THEN** the netlist SHALL be generated in memory and no `inv.spice` file SHALL be created in the user's folders

### Requirement: Layout DUT netlist generation
For source `layout <cell>`, Hefesto SHALL bring extraction up to date and then netlist the cell. If the `.ext` data of `<cell>` or of any descendant is missing or older than its layout (capabilities `cell-timestamps` and `extract-hierarchy`), Hefesto SHALL first re-extract those cells, as incremental `extract all` does. A testbench setting `extraction: reuse` skips this and uses the existing `.ext` data, with the warning `Simulating stale extraction of <cell>`.

The SPICE netlister SHALL then run with these settings. They override the user's interactive `ext2spice` settings for this run only, and do not change them:
- `format ngspice`
- `hierarchy on`
- `subcircuits top on`
- `subcircuits descend on`
- `scale off`
- `renumber off`
- `global on`
- `blackbox off`
- `merge none`
- `short resistor`
- the parasitic settings of Requirement "Parasitic modes"

The DUT text SHALL be exactly what the netlister produces with these settings, as specified by the `netlist-spice-*` capabilities, with two changes made inside the deck only: a top-level `.end` card of the netlister's output is left out (the deck ends with its own), and the renames of Requirement "Case-collision handling" and the flag of Requirement "sg13g2 mismatch flag on extracted devices" are applied. The DUT subcircuit is the `.subckt` named like the cell (case-insensitively); a netlist without it SHALL stop preparation with `subcircuit <cell> is not defined in the netlist of layout <cell>`. A layout source needs the editor session and its file system; without them preparation SHALL fail with `a layout source needs the editor and a file system`. Extraction never runs `extract all` (Q-LVS-32). It runs as the `extract` command would (fix pass of M9 R5): unread subcells of the DUT are read first, modified cells are stamped with the session clock, and `$NAME` substrate names resolve through the project's Tcl variables.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: Reused extraction
- **GIVEN** a testbench with `extraction: reuse` and `inv` edited after its last extraction
- **WHEN** the deck is prepared
- **THEN** `inv.ext` SHALL NOT be rewritten, and the job log SHALL get the warning `Simulating stale extraction of inv`

#### Scenario: Stale extraction refreshed
- **GIVEN** `inv.ext` older than the last edit to `inv`
- **WHEN** a simulation with source `layout inv` starts
- **THEN** `inv` SHALL be re-extracted before netlisting, and the DUT SHALL reflect the edit

#### Scenario: Unread subcell of the DUT
- **GIVEN** cell `top`, loaded, which uses cell `leaf`, not yet read from its file
- **WHEN** a simulation with source `layout top` starts
- **THEN** `leaf` SHALL be read and extracted with `top`, and `leaf.ext` SHALL exist

#### Scenario: User settings preserved
- **GIVEN** the user had set `ext2spice format hspice`
- **WHEN** a layout simulation runs and then the user runs `ext2spice`
- **THEN** the interactive run SHALL still use format hspice

#### Scenario: Reuse warning without a staleness check
- **GIVEN** a testbench with `extraction: reuse` whose DUT `inv` has not changed since its last extraction
- **WHEN** the deck is prepared
- **THEN** the job log SHALL still get the warning `Simulating stale extraction of inv` (`SIM-DECK-019`): the warning is given whenever reuse is set, without checking whether the extraction is stale (decision R5-2 (f), approved 2026-12-01)

### Requirement: Parasitic modes
A layout DUT SHALL be netlisted in one of three parasitic modes:

| Mode | Netlister settings | Content |
|---|---|---|
| `none` | `cthresh infinite`, `extresist off` | Devices only |
| `c` (default) | `cthresh <t>` where `<t>` is the testbench capacitance threshold in fF (default 0), `extresist off` | Devices plus node and coupling capacitors above the threshold |
| `rc` | as `c`, plus `extresist on` | As `c`, plus the resistor networks from the `.res.ext` overlays (capability `extresist-output`, Requirement "Consumption by netlisters") |

In mode `rc`, if a cell with resistance extraction enabled has no `.res.ext` file, or that file is older than its `.ext`, Hefesto SHALL run the resistance extraction of capability `extresist-command` with the testbench's `extresist` options (default: the tech file defaults) before netlisting.

As implemented (M9 R5): a cell of the DUT's tree that resistance extraction writes a `.res.ext` file for (with the default options: the DUT cell and each subcell with ports; fix pass of M9 R5, so a cell it never writes one for does not make every preparation run it again) counts as needing resistance extraction when its `.ext` file is found (in the netlister's search path, the `extract path`, the cell's directory or the current directory) and no `.res.ext` file is found there, or an older one. Resistance extraction then runs once on the DUT cell (not on the box cell), which processes its subcells with ports as `extresist` does, with the default `extresist` options for that run only (the testbench has no `extresist` options yet); the session's `extresist` options are not changed. A failed run stops preparation (`SIM-DECK-021` when the run gives no message of its own).

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: RC mode includes overlay resistors
- **GIVEN** a `.res.ext` overlay line `resist "a.t0" "a.n0" 2000` with resistScale 1
- **WHEN** a DUT is netlisted in mode `rc`
- **THEN** the DUT text SHALL contain `R0 a.t0 a.n0 2.0005`

#### Scenario: Subcell without ports in mode rc
- **GIVEN** a DUT `top` with ports that uses a subcell `leaf` with no ports, after one preparation in mode `rc`
- **WHEN** the deck is prepared again with no edit
- **THEN** resistance extraction SHALL NOT run again (`leaf` never gets a `.res.ext` file, and `top.res.ext` is current)

#### Scenario: Resistance extraction runs on the DUT cell
- **GIVEN** a DUT `sub` with a `.ext` file and no `.res.ext` file, a box in another cell, and session `extresist` options that pass every net over
- **WHEN** the deck is prepared in mode `rc`
- **THEN** resistance extraction SHALL run on `sub` (not on the box cell) with Magic's default options for that run only, and the session's `extresist` options SHALL be unchanged afterwards (decision R5-2 (c), approved 2026-12-01; both `magic-compat` modes)

#### Scenario: Mode none has no capacitors
- **WHEN** a DUT is netlisted in mode `none`
- **THEN** it SHALL contain no capacitor line whose name starts with `C` and whose value comes from extraction

### Requirement: Net name map
Every DUT generation SHALL also produce a net-name map with one entry per SPICE node of the DUT netlist. Each entry has four fields:
- `layoutName`: the node's hierarchical layout name as computed by capability `simulation-ui-and-crossprobe`, Requirement "Hierarchical node names", relative to the DUT cell. Only that naming rule is used; it applies on every platform, including iPadOS
- `spiceName`: the node name as written in the netlist
- `simName`: the ngspice vector name of that node once it is instantiated as `Xdut`
- `point`: a hierarchical use path and a point on the node in the layout, from the netlister's name map

`layoutName` SHALL be computed by applying the naming rule at `point`, so that `layoutName` and `spiceName` always describe the same node, even when the two names differ. The map SHALL be searchable by `layoutName` and by `spiceName`.

`simName` SHALL be `xdut.` followed by the instance path and the local node name. The instance path is the sequence of subcircuit instance names, lowercased and each followed by `.`. All letters are lowercased, because ngspice lowercases names. A DUT port maps to the testbench node it is bound to, not to an `xdut.` name.

For each resistor network node created by an `rnode` record in mode `rc`, the map SHALL record the parent net's `layoutName` together with the rnode name, so that probes can reach individual network points.

As implemented (M9 R5):
- The netlister's map (Q-LVS-33 (a)) has one entry per net of each subcircuit section. The simulation map is built instance by instance from the DUT down: each net of a section gets one entry per instance of that section, its `point` use path prefixed with the use path of the instance (the use id is the call's name without its `X`, `|` read as `,`). A port of an instantiated subcircuit is the parent's node and gets no entry of its own; a `.global` name gets one entry, with `simName` the lowercased global name.
- An rnode is a node `<net>.<suffix>` of the same section that the netlister's map does not name, where `<suffix>` is one that `extresist` generates: `t`, `n` or `r` followed by decimal digits (a labelled net such as `bus.1` is no rnode); its entry carries the net's `layoutName` and `point`, and `rnode` holds its name.
- A `.global` net gets one entry, named by the global, however many sections write it (decision R5-2 (d), approved 2026-12-01).

As implemented (M9 R7, SIMLAYOUT), in both `magic-compat` modes:
- The netlister lists each `rnode` as a node of its own. A node `<net>.<suffix>` of a section that ends a `.res.ext` resistor of that section (the netlister's map lists those resistors) is an rnode of `<net>`, whether or not `extresist` killed `<net>`. When the map has an entry for `<net>`, its rnodes carry that entry's `layoutName` and `point`; when `extresist` killed `<net>` (no entry of its own), its rnodes carry the `layoutName` of the node at the first rnode's point and each keeps its own point.
- `layoutName` is computed on the right paint where several planes have paint at the point (a diffusion inside a well): on the tile type the netlister's map gives for the net (the `.ext` node's layer); for the rnodes of a killed net, whose `rnode` lines carry no layer, on the paint whose node also reaches the next two rnodes' points; else, as before, on the first plane's paint.
- The map also carries the segment geometry of the DUT subcircuit's `.res.ext` resistors (capability `simulation-ui-and-crossprobe`, Requirement "Data feed to 3D overlays"); the DUT text is not changed (no `w=`), so it stays the netlister's.
- An entry whose map entry has no layout point, or whose point the naming rule cannot name, keeps an empty `layoutName` (a probe then resolves it by connectivity, or not at all) and the job log gets the warning `SIM-DECK-020` naming the net.
- The map is bounded by Requirement "Deck limits".

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7) (See Q-SIM-6, Q-SIM-24, Q-LVS-33.)

#### Scenario: Netlist name differs from the layout name
- **GIVEN** an unlabelled node that the netlister writes as `top_5_7#` and whose hierarchical node name at its point is a transistor-terminal name
- **WHEN** the map is built
- **THEN** the entry with `spiceName` `top_5_7#` SHALL have the transistor-terminal name as `layoutName`

#### Scenario: Ports of a subcell instance
- **GIVEN** DUT cell `buf` with instances `inv_0` and `inv_1` of cell `inv` (ports `in`, `out`; internal net `mid`)
- **WHEN** the map is built
- **THEN** it SHALL have entries `xdut.xinv_0.mid` and `xdut.xinv_1.mid`, and no entry for `xdut.xinv_0.in`

#### Scenario: Rnodes in mode rc
- **GIVEN** a DUT netlisted in mode `rc` whose net `a` has network nodes `a.t0` and `a.n0`
- **WHEN** the map is built
- **THEN** it SHALL have entries with `rnode` `a.t0` and `a.n0`, each with the `layoutName` and point of `a`

#### Scenario: Rnodes of a net extresist killed
- **GIVEN** a DUT netlisted in mode `rc` whose net `out` `extresist` killed, leaving rnodes `out.t0` to `out.t3` that the netlister lists as nodes of their own
- **WHEN** the map is built
- **THEN** it SHALL have entries with `rnode` `out.t0` to `out.t3`, each with `layoutName` `out` and its own `rnode` point, and no entry with `spiceName` `out`

#### Scenario: Labelled net with a dot
- **GIVEN** a DUT netlisted in mode `rc` with nets `bus` and `bus.1`, whose network `extresist` split into `bus.1` (the name Magic keeps for one node) and the rnode `bus.1.t0`
- **WHEN** the map is built
- **THEN** `bus.1` SHALL be an entry of its own with an empty `rnode` and `layoutName` `bus.1`, and `bus.1.t0` SHALL be an rnode of `bus.1`, never of `bus`

#### Scenario: Node inside a well
- **GIVEN** a DUT whose rnode `out.t0` lies at a point on a pfet drain inside an n-well, and whose net `VDD` has its map point inside the same well
- **WHEN** the map is built
- **THEN** `out.t0` SHALL have `layoutName` `out` and `VDD` SHALL have `layoutName` `VDD`, never the name of the well's node

#### Scenario: Global net
- **GIVEN** a DUT `buf` with two instances of `inv`, whose section writes the `.global` net `VDD`
- **WHEN** the map is built
- **THEN** it SHALL have exactly one entry with `spiceName` `VDD`, with `simName` `vdd`

#### Scenario: Net the naming rule cannot name
- **GIVEN** a DUT net `B` whose netlister map entry has no layout point
- **WHEN** the map is built
- **THEN** the entry SHALL keep an empty `layoutName`, preparation SHALL go on, and the job log SHALL get the warning `SIM-DECK-020` naming `B` (decision R5-2 (e), approved 2026-12-01)

#### Scenario: Internal node of a subcell
- **GIVEN** DUT cell `buf` containing instance `inv_0` of cell `inv`, whose local net `mid` is not a port
- **WHEN** the map is built
- **THEN** the entry for layout name `inv_0/mid` SHALL have `simName` `xdut.xinv_0.mid`

#### Scenario: Port net
- **GIVEN** DUT port `A` bound to testbench node `in`
- **WHEN** the map is built
- **THEN** layout name `A` SHALL map to `simName` `in`

#### Scenario: Renamed node keeps its layout name
- **GIVEN** DUT cell `top` with distinct nets labelled `OUT` and `out`
- **WHEN** the map is built
- **THEN** the entry with `spiceName` `out__c1` SHALL have `layoutName` `out` and a point on the net labelled `out`

#### Scenario: Vector names of a two-instance layout DUT (SIM-NET-03)
- **GIVEN** cell `buf` with instances `inv_0` and `inv_1` of cell `inv`, netlisted with the forced settings and simulated with save mode `all`
- **WHEN** the vectors of the transient plot are listed
- **THEN** the internal node `mid` of each instance SHALL be `xdut.xinv_0.mid` and `xdut.xinv_1.mid` (path `xdut.x<use id>.<node>`), and the parent-level net that Magic names `inv_1/in` SHALL be `xdut.inv_1/in`

### Requirement: Case-collision handling
ngspice treats node and instance names case-insensitively, but layout names are case-sensitive. Before a deck is passed to ngspice, Hefesto SHALL detect any two distinct SPICE node names in the same subcircuit that are equal when lowercased. Each name after the first, in netlist order, SHALL be renamed to `<name>__c<k>`, with `k` starting at 1 for each collision group. The renaming SHALL be applied to the deck text and recorded in the net-name map. The job log SHALL get the warning `Renamed node <old> to <new> (case collision)`. Instance names SHALL be checked in the same way.

As implemented (M9 R5): node names and instance names are two separate namespaces, each per subcircuit (and one outside every subcircuit). A generated name whose lowercase form is already in use in that namespace is skipped (`k` goes on to the next number). An instance rename logs `Renamed instance <old> to <new> (case collision)`. The warnings are `SIM-DECK-018`. A card that is renamed is written as one line (its `+` continuation lines joined); "Deck delivery" splits it again when it is too long. The node words of a card are those of its device letter (`M`, `E`, `G`: 4; `Q`, `J`: 3; `R`, `C`, `L`, `D`, `V`, `I`, `F`, `H`: 2; `X`: every word before the subcircuit name; `.subckt`: the ports).

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7) (See Q-SIM-6.)

#### Scenario: Nets A and a
- **GIVEN** a DUT subcircuit containing distinct nodes `A` and `a`, with `A` first in netlist order
- **WHEN** the deck is prepared
- **THEN** `a` SHALL become `a__c1`, the net-name map SHALL map layout `a` to `xdut.a__c1`, and one warning SHALL be logged

#### Scenario: Generated name already in use
- **GIVEN** a subcircuit with nodes `N`, `n` and `n__c1`, in that order
- **WHEN** the deck is prepared
- **THEN** `n` SHALL become `n__c2`

#### Scenario: Instance names that differ only in case
- **GIVEN** a subcircuit with instances `M0` and `m0` and a node also named `m0`
- **WHEN** the deck is prepared
- **THEN** instance `m0` SHALL become `m0__c1` with the warning `Renamed instance m0 to m0__c1 (case collision)` (`SIM-DECK-018`), and node `m0` SHALL keep its name, because nodes and instances are separate namespaces (decision R5-2 (a), approved 2026-12-01)

### Requirement: Testbench composition
For DUT sources `layout` and `netlist`, Hefesto SHALL compose the deck in exactly this order:

```
deck        = title_line
              init_section
              option_lines
              temp_line
              param_lines
              model_lines
              dut_text
              dut_instance
              stimulus_lines
              extra_lines
              save_lines
              analysis_lines
              ".end" NL ;
title_line  = "* hefesto testbench " tb_name " corner " corner_name NL ;
option_lines= { ".option " option_text NL } ;          (* user options, in insertion order *)
temp_line   = ".temp " number NL ;
param_lines = { ".param " ident " = " number NL } ;   (* corner parameters, sorted by ident *)
model_lines = { lib_line | include_line } ;           (* PDK descriptor order, see Requirement "Model library resolution" *)
lib_line    = ".lib " quoted_abs_path " " section NL ;
include_line= ".include " quoted_abs_path NL ;
dut_instance= "Xdut" { " " tb_node } " " dut_subckt NL ;  (* one tb_node per subckt port, in port order *)
save_lines  = { ".save " vector { " " vector } NL } ; (* omitted when saving "all", see capability simulation-analyses-and-results *)
quoted_abs_path = '"' absolute_path '"' ;
```

`init_section` is empty in the deck text; its commands are sent separately (Requirement "PDK initialisation commands"). DUT ports SHALL be bound to testbench nodes by name. A port with no binding SHALL be bound to a new node `nc_<port>`, connected to ground through a 1 TΩ resistor `Rnc_<port>`. These resistor lines go in `extra_lines`, together with any user-supplied extra lines, and the job log SHALL get the warning `Port <port> left unconnected`. A binding to a name that is not a DUT port SHALL be an error, `Unknown DUT port <name>`.

Example: a sky130 inverter in corner `tt_27_1v8`:

```
* hefesto testbench inv_tran corner tt_27_1v8
.temp 27
.lib "/pdk/sky130A/libs.tech/combined/sky130.lib.spice" tt
.subckt inv A Y VPWR VGND
X0 Y A VGND VGND sky130_fd_pr__nfet_01v8 w=0.65u l=0.15u
X1 Y A VPWR VPWR sky130_fd_pr__pfet_01v8_hvt w=1u l=0.15u
C0 Y VGND 1.2f
.ends
Xdut in out vdd 0 inv
Vdd vdd 0 1.8
Vin in 0 PULSE(0 1.8 1e-09 1e-10 1e-10 5e-09 1e-08)
.save v(in) v(out)
.tran 1e-11 2e-08
.end
```

(The DUT text above is illustrative. The real text is whatever the SPICE netlister produces.)

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: Port bound by name
- **GIVEN** DUT `.subckt inv A Y VPWR VGND` and bindings `A=in`, `Y=out`, `VPWR=vdd`, `VGND=0`
- **WHEN** the deck is composed
- **THEN** the DUT instance line SHALL be `Xdut in out vdd 0 inv`

#### Scenario: Unbound port
- **GIVEN** the same DUT with no binding for `Y`
- **WHEN** the deck is composed
- **THEN** the instance line SHALL be `Xdut in nc_Y vdd 0 inv`, `Rnc_Y nc_Y 0 1e+12` SHALL appear in the extra lines, and the warning `Port Y left unconnected` SHALL be logged

### Requirement: Stimulus definitions
A testbench SHALL support independent voltage (`V`) and current (`I`) sources, connected between two testbench nodes, with these waveforms. All values are in SI base units (V, A, s, Hz, degrees for phase):

| Kind | Parameters | Emitted text |
|---|---|---|
| `dc` | `v` | `<v>` |
| `pulse` | `v1 v2 td tr tf pw per` | `PULSE(<v1> <v2> <td> <tr> <tf> <pw> <per>)` |
| `sin` | `vo va freq [td [theta [phase]]]` | `SIN(<vo> <va> <freq> ...)` |
| `pwl` | `(t, v)` pairs with non-decreasing `t` | `PWL(<t1> <v1> <t2> <v2> ...)` |
| `ac` | `mag [phase]`, combined with any of the above | the waveform text, then ` AC <mag> [<phase>]` |

A source line SHALL be `<name> <n+> <n-> <text>`. Numbers SHALL be written in C `%.12g` format. Source names SHALL start with `V` or `I` to match their type and SHALL be unique within the testbench, case-insensitively. A `pwl` with decreasing time, a `pulse` with negative `tr`, `tf` or `pw`, or a missing node SHALL be rejected with an error that names the source.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: Pulse line
- **GIVEN** source `Vin` from `in` to `0`, kind pulse, with v1 0, v2 1.8, td 1 ns, tr 100 ps, tf 100 ps, pw 5 ns, per 10 ns
- **WHEN** the deck is composed
- **THEN** the line SHALL be `Vin in 0 PULSE(0 1.8 1e-09 1e-10 1e-10 5e-09 1e-08)`

#### Scenario: Decreasing PWL rejected
- **GIVEN** a pwl source `Vx` with times 0, 2e-9, 1e-9
- **WHEN** the testbench is validated
- **THEN** the error `Source Vx: PWL time values must be non-decreasing` SHALL be reported and no job SHALL start

### Requirement: Simulation model descriptor in the PDK store
Every PDK entry in the PDK store (capability `hefesto-files-and-pdks`) that supports simulation SHALL provide a simulation model descriptor. The descriptor holds:
- the model root directory
- an ordered list of model-line templates, each a `.lib <file> <section-variable>` or a `.include <file>`, with `<file>` relative to the model root
- the corners: for each, the section name each section variable takes, the temperature (°C), the supply voltage, and any `.param` values
- the default corner
- the ngspice initialisation commands
- the OSDI modules required

Hefesto SHALL bundle descriptors for sky130A/B, gf180mcuC/D and IHP sg13g2, with the initial content below. The full corner tables, the additional section variables and the rule that emits a model line only when its file is used are owned by capability `simulation-corners`, Requirement "Bundled corner tables"; where the two differ, that requirement wins. The files, section names, init commands and OSDI modules below were verified against the pinned PDK sets by the task 3.3 reference run (Q-SIM-8, D-26, D-27; golden-capture run 45859754101): sky130 on `combined` needs no `ng_nomodcheck`, and gf180mcu uses `hs`, as the PDK's own `.spiceinit` sets, because `hsa` changes nothing on the PDK device test:

| PDK | Model lines | Process sections | Init commands | OSDI |
|---|---|---|---|---|
| sky130A/B | `.lib sky130.lib.spice <proc>`, model root `libs.tech/combined` | `tt ff ss sf fs` | `set ngbehavior=hsa` | none |
| gf180mcuC/D | `.include design.ngspice`, `.lib sm141064.ngspice <proc>` | `typical ff ss fs sf` | `set ngbehavior=hs` | none |
| sg13g2 | `.lib cornerMOSlv.lib <mos>`, `.lib cornerMOShv.lib <moshv>`, `.lib cornerHBT.lib <hbt>`, `.lib cornerRES.lib <res>`, `.lib cornerCAP.lib <cap>` | mos: `mos_tt mos_ff mos_ss mos_sf mos_fs`; others from the PDK | `set ngbehavior=hsa` | `psp103`, `psp103_nqs`, `r3_cmc`, `mosvar`, `cap_cmomi`, `cap_cmomf` |

A user MAY add or edit descriptors. On Linux and macOS, a descriptor MAY be generated from a PDK's `libs.tech/ngspice` directory found by the PDK store's search rules.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7) (See Q-SIM-8, Q-SIMADV-2, Q-SIMADV-5.)

#### Scenario: Default corner for sky130A
- **GIVEN** sky130A installed with its bundled descriptor
- **WHEN** a testbench is created with no corner selected
- **THEN** the deck SHALL contain `.lib "<store>/sky130A/libs.tech/combined/sky130.lib.spice" tt` and `.temp 27`

#### Scenario: Bundled init commands
- **GIVEN** the bundled descriptors
- **WHEN** a job is prepared for each PDK
- **THEN** the sky130A init commands SHALL be `set ngbehavior=hsa` only, with no `set ng_nomodcheck`
- **AND** the gf180mcuC init commands SHALL be `set ngbehavior=hs`
- **AND** the sg13g2 descriptor SHALL require the OSDI modules `psp103`, `psp103_nqs`, `r3_cmc`, `mosvar`, `cap_cmomi` and `cap_cmomf`

### Requirement: Model library resolution
Hefesto SHALL resolve every file reference in a deck to an absolute path before passing the deck to ngspice. This covers `.lib` and `.include` lines in model templates, in imported netlists and in raw decks, applied recursively to included files. ngspice SHALL never need to search for a file or expand an environment variable. A reference `f` found in a file whose directory is `d` resolves as follows; the first rule that applies wins:

1. **Absolute path.** If `f` is absolute, `f` is used.
2. **`$PDK_ROOT` or `$PDKPATH`.** If `f` starts with one of them, the variable is replaced by the PDK store's location for the PDK in use. This is done on every platform. On Linux and macOS the process environment SHALL NOT be consulted for these two variables.
3. **Other `$VAR`.** Resolution fails with `Unresolved variable $VAR in <file>`.
4. **Relative to the including file.** `d/f`, if it exists.
5. **Relative to the PDK model root.** `<model root>/f`, if it exists.
6. **Relative to the project folder.** `<project folder>/f`, if it exists.
7. **Not found.** Resolution fails with `File not found: <path> (<file>:<line>)` (`SIM-DECK-001`), or `SIM-DECK-016` for a `.lib` file outside the PDK store; in the deck of a schematic source the line is commented out instead (see below; decision R7-SIMCORE-8, approved 2026-12-02).

The rewritten line SHALL quote the absolute path. On iPadOS, every resolved file SHALL lie inside the PDK store or a folder the user has granted access to. Security-scoped access to each such folder SHALL be held from deck loading until the job reaches a final state.

As implemented (M9 R7): `$PDK_ROOT` is the PDK store and `$PDKPATH` the PDK's folder in it. Without a PDK store either variable fails preparation with `SIM-DECK-023` `Unresolved variable $<VAR> in <file>: no PDK store`, never resolving from the filesystem root. Without a PDK, rule 5 searches the model folder of each bundled descriptor present in the store (row R7-SIMCORE-3, approved 2026-12-02). The project folder of rule 6 is the process's working folder (R7-SIMCORE-4). In the deck of a schematic source, a reference that rule 7 reaches is not an error: the line is commented out as `* hefesto unresolved: <line>` with the warning `SIM-DECK-024` `Cannot find included file <f> (from <file>); the line is commented out` (R7-SIMCORE-2). Any other deck keeps the message `File not found: <path> (<file>:<line>)` (`SIM-DECK-001`), or `SIM-DECK-016` for a `.lib` file outside the PDK store, (R7-SIMCORE-8, approved 2026-12-02).

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7) (ngspice ref: src/frontend/inpcom.c:2016-2106, src/frontend/inpcom.c:2136-2290) (See Q-SIM-13.)

#### Scenario: Relative include inside a PDK library
- **GIVEN** `sky130.lib.spice` in `/store/sky130A/libs.tech/combined/`, which contains `.include "corners/tt.spice"` inside section `tt`
- **WHEN** the deck is prepared
- **THEN** that line SHALL be passed to ngspice as `.include "/store/sky130A/libs.tech/combined/corners/tt.spice"`

#### Scenario: Unknown environment variable
- **GIVEN** an imported netlist containing `.include $MYLIB/cells.sp`
- **WHEN** the deck is prepared
- **THEN** preparation SHALL fail with `Unresolved variable $MYLIB in <netlist file>`

#### Scenario: Schematic deck with a file found nowhere
- **GIVEN** the deck of a schematic source containing `.include dc_lv_nmos.save`, a file that no rule finds
- **WHEN** the deck is prepared
- **THEN** preparation SHALL succeed, the line SHALL be passed as `* hefesto unresolved: .include dc_lv_nmos.save`, and the job log SHALL get the warning `SIM-DECK-024` `Cannot find included file dc_lv_nmos.save (from <file>); the line is commented out` (row R7-SIMCORE-2, approved 2026-12-02; the same through `sim run` and `schematic simulate`)

#### Scenario: Raw deck with a file found nowhere
- **GIVEN** a raw deck whose line 2 is `.include nope.spice`, a file that no rule finds, with project folder `/proj`
- **WHEN** the deck is prepared
- **THEN** preparation SHALL fail with `SIM-DECK-001` `File not found: /proj/nope.spice (raw deck:2)` (row R7-SIMCORE-8, approved 2026-12-02; the same in both `magic-compat` modes)

### Requirement: PDK initialisation commands
Before each deck is loaded, the engine adapter SHALL send the initialisation commands of the PDK descriptor in use, in descriptor order. These SHALL be followed by `set ngbehavior=<value>` exactly once: the descriptor's value, or `hsa` if the descriptor has none. A raw deck with no PDK SHALL get `set ngbehavior=hsa`. Because the compatibility mode is re-read every time a circuit is parsed, these commands apply to the next `ngSpice_Circ` call. Descriptor commands SHALL be limited to `set`, `unset` and `option`; any other command in a descriptor SHALL be rejected when the PDK is imported. A PDK version MAY ship descriptor commands as `<variant>/libs.tech/hefesto/simulation.json`, a JSON object whose optional `initCommands` is an array of strings (row R11-SIM-6, M9 R11). `pdk import` SHALL check that file of each imported variant; on a refused command or a malformed file (`PDK descriptor <path> is malformed: <reason>`, also for a file larger than 1 MiB, a crafted-input limit in both modes) the import SHALL fail, and the imported version SHALL be removed again unless it was installed before the import. The file is checked only: jobs SHALL send the initialisation commands of the descriptor that Hefesto bundles for the PDK (`ModelDescriptor`), not the shipped file's (row R11-SIM-6, as amended at the round-11 fix pass).

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7) (ngspice ref: src/frontend/inpcompat.c:61-95, src/frontend/inpcom.c:1048-1056)

#### Scenario: Compatibility mode per job
- **GIVEN** job A uses sky130A (`hsa`), and job B is a raw deck whose PDK descriptor sets `ngbehavior=ps`
- **WHEN** A and then B run in the same engine instance
- **THEN** A SHALL be parsed in `hsa` mode and B in `ps` mode

#### Scenario: Shell command in descriptor
- **WHEN** a PDK descriptor containing the init command `shell rm -rf ~` is imported
- **THEN** the import SHALL fail with `PDK descriptor command not allowed: shell`

#### Scenario: Refused re-import of an installed version
- **GIVEN** sky130 version `<h>` is installed, and a pack of `<h>` whose `sky130A/libs.tech/hefesto/simulation.json` holds `shell ls`
- **WHEN** the pack is imported
- **THEN** the import SHALL fail with `PDK descriptor command not allowed: shell` and version `<h>` SHALL stay installed (row R11-SIM-6)

### Requirement: Corners
A corner SHALL be a named tuple of:
- a section value for each section variable of the PDK descriptor
- a temperature in °C
- a supply scale factor `k` (default 1.0)
- a set of `.param` overrides

The supply scale multiplies the DC value of every stimulus marked `supply`. A corner sweep SHALL be the cartesian product of the chosen process sections, temperatures and supply factors. Each element is named `<section>_<temp>_<supply>`, where:
- `<temp>` is the integer °C, prefixed `m` when negative
- `<supply>` is the scaled supply in volts in `%g` format, with `.` replaced by `v`, and the supply is that of the first `supply` stimulus

Each corner SHALL produce one job; a corner sweep runs as the corner dimension of a run set (capabilities `simulation-corners`, Requirement "Corner dimension", and `simulation-sweeps`, Requirement "Run sets"). Decks for different corners of one testbench SHALL differ only in their title line, `.temp`, `.param` and section words, and in the values of `supply` stimuli.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: Corner names
- **GIVEN** process sections `tt ss`, temperatures `27 -40` and supply 1.8 V with factors `1.0 0.9`
- **WHEN** the sweep is generated
- **THEN** 8 jobs SHALL be created, including `tt_27_1v8`, `ss_m40_1v62` and `tt_m40_1v62`

### Requirement: Deck validation and sanitisation
Before passing a deck to ngspice, Hefesto SHALL check it and reject it with a specific error when any of these hold:
- No `.end` line can be produced.
- A `.subckt` is missing its `.ends`, or a `.ends` has no matching `.subckt`.
- An instance calls a subcircuit or model that is undefined after includes are resolved. Model names defined only inside PDK libraries are exempt from this check.
- A file reference does not resolve (Requirement "Model library resolution").
- A `.control` … `.endc` section contains `shell`, `cd`, `codemodel`, `osdi`, `pre_osdi`, `load`, `source`, `write`, `wrdata`, `quit`, `edit`, `aspice`, `rspice`, `gnuplot`, `hardcopy` or `set unixcom` (also `set unixcom=<value>`), in any letter case. Each SHALL be rejected with `Control command '<cmd>' is not allowed in simulation decks` (`<cmd>` in lower case; `set unixcom` for the last). (R10-SEC-5, approved 2026-12-05, adds the commands after `quit`.) `set unixcom` SHALL be found among all the variables of a `set` or `setcs` line (`set foo unixcom`, `set a=1 unixcom`; a value after `=`, also a `( ... )` list, is not a variable name), also quoted or as a name holding `$`. A `.control` line that is not a comment SHALL also be rejected when it holds a backquote (`<cmd>` is `` ` ``), when its command is `alias`, or when its command word holds `$` (`<cmd>` is that word), because ngspice runs a backquoted word through the shell, an alias can name a forbidden command, and a `$` command word is substituted before it runs (row R11-SEC-1, both modes).
- A `.control` line holds an output redirection (`>`, `>>`, `>&`, `>>&`, outside quotes, also written against a word) whose target is outside the job folder: empty, absolute, starting with `~`, holding a `$` variable or a drive letter, or with a `..` part. It SHALL be rejected with `Output redirection '<redirection> <target>' outside the job folder is not allowed in simulation decks` (R10-SEC-5). A relative target inside the job folder is kept.

Other `.control` sections in imported netlists and raw decks SHALL be removed, with the warning `Removed .control section (lines <a>-<b>)`, unless the testbench setting `allowControl` is on. `allowControl` defaults to off. Even when it is on, the forbidden commands above remain rejected.

A deck line that holds a newline, a carriage return or a NUL character (from a testbench field, a raw deck or an included file) SHALL be rejected with `line <n> of the deck holds a newline, carriage return or NUL character` before sanitisation, so that every line checked is a line ngspice parses. The first line of a deck is its title, which ngspice never parses: it SHALL be neither inlined nor sanitised.

Until model library resolution inlines library files (Requirement "Model library resolution"), a `.lib <file> <section>` line SHALL name a file below the PDK store, or the deck SHALL be rejected with `.lib file <path> is outside the PDK store (<file>:<line>)`; a relative file SHALL be made absolute against the directory of the file that holds the line. While this holds, a deck with a `.lib` line is exempt from the undefined-subcircuit check for every call (a deviation from the exemption above, which covers only names defined inside PDK libraries, because those names are not known before the library is read).

For a deck from a `schematic` source, `.control` sections SHALL be kept. They SHALL first be translated as defined by capability `schematic-simulation-integration`, Requirement "Control block translation", which maps `write` and `wrdata` to job-result capture and removes `quit` and `exit`. This validation SHALL run after that translation, so translated `write`, `wrdata`, `quit` and `exit` lines are not rejected. Every other forbidden command SHALL still be rejected.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7) (See Q-SIM-9.)

#### Scenario: Shell in control section
- **GIVEN** an imported netlist with `.control`, `shell ls`, `.endc`
- **WHEN** the deck is prepared with `allowControl` on
- **THEN** preparation SHALL fail with `Control command 'shell' is not allowed in simulation decks`

#### Scenario: Process-starting commands and redirection outside the job folder
- **GIVEN** raw decks whose `.control` sections hold `ASpice deck.cir`, `SET UnixCom`, `print v(a) >> /tmp/x.txt` and `print v(a) > out.txt`
- **WHEN** each deck is prepared, with `allowControl` on or off
- **THEN** the first SHALL fail with `Control command 'aspice' is not allowed in simulation decks`, the second with `Control command 'set unixcom' is not allowed in simulation decks`, the third with `Output redirection '>> /tmp/x.txt' outside the job folder is not allowed in simulation decks`, and the fourth SHALL be prepared (row R10-SEC-5)

#### Scenario: Indirect shell commands
- **GIVEN** raw decks whose `.control` sections hold `set a=1 unixcom`, `setcs unixcom`, ``echo `rm -rf ~` ``, `alias x shell` and `set a = unixcom`
- **WHEN** each deck is prepared, with `allowControl` on or off
- **THEN** the first two SHALL fail with `Control command 'set unixcom' is not allowed in simulation decks`, the third with ``Control command '`' is not allowed in simulation decks``, the fourth with `Control command 'alias' is not allowed in simulation decks`, and the fifth SHALL be prepared (row R11-SEC-1)

#### Scenario: xschem testbench write and quit
- **GIVEN** a schematic-source deck whose `.control` block contains `run`, `write tb.raw`, `quit`
- **WHEN** the deck is prepared
- **THEN** preparation SHALL succeed, `write tb.raw` SHALL become a capture of the plot as result `tb.raw`, and `quit` SHALL be removed, so the job ends normally

#### Scenario: Control section stripped
- **GIVEN** an imported netlist whose lines 40-44 are `.control`, `run`, `plot v(out)`, `.endc`
- **WHEN** the deck is prepared with default settings
- **THEN** those lines SHALL be removed and `Removed .control section (lines 40-44)` SHALL be logged

### Requirement: Raw decks
A testbench with source `none` SHALL hold a complete user-written deck, which is passed after file resolution and sanitisation. The deck SHALL contain at least one analysis line (`.op`, `.dc`, `.ac`, `.tran`, `.noise`, `.tf`, `.pz`, `.sp`, `.pss` or `.disto`) and SHALL end with `.end`. Hefesto SHALL NOT change anything else in the deck text. No net-name map is produced for a raw deck. Probing (capability `simulation-ui-and-crossprobe`) then works only on vector names.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: Raw deck without analysis
- **GIVEN** a raw deck containing only an RC circuit and `.end`
- **WHEN** it is run
- **THEN** the job SHALL be rejected with `Deck has no analysis`

#### Scenario: Analysis inside a kept .control section
- **GIVEN** a deck whose only analysis is `tran 1n 10n` inside a `.control` section kept by `allowControl` or by a schematic source
- **WHEN** the deck is prepared
- **THEN** preparation SHALL succeed: an analysis command (`op`, `dc`, `ac`, `tran`, `noise`, `tf`, `pz`, `sp`, `pss`, `disto`) inside a kept `.control` section counts as the deck's analysis (row R7-SIMCORE-1, approved 2026-12-02)

### Requirement: Deck delivery
The engine adapter SHALL pass the final deck with `ngSpice_Circ`. The deck is an array of lines without line terminators: the first is the title line, the last non-null entry is `.end`, and a null pointer ends the array. Lines SHALL be UTF-8. Lines longer than 65 535 bytes SHALL be split with `+` continuation lines at a space boundary, except the title line and comment lines, which SHALL be cut at 65 535 bytes (ngspice joins a `+` line to the previous card). If XSPICE file-reading code models are used, `ngCM_Input_Path` SHALL be set to the project folder before loading.

The exact deck text, its SHA-256 hash, the PDK descriptor identity and the corner SHALL be recorded with the job result (capability `simulation-analyses-and-results`). Re-running a stored job SHALL re-send the identical deck.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7) (ngspice ref: src/include/ngspice/sharedspice.h:118-140, src/include/ngspice/sharedspice.h:445-455)

#### Scenario: Line break inside a testbench field
- **GIVEN** a testbench whose save list holds `v(out)` followed by a newline and a `.control` section
- **WHEN** the deck is prepared
- **THEN** preparation SHALL fail with `line <n> of the deck holds a newline, carriage return or NUL character`

#### Scenario: Re-run is identical
- **GIVEN** a stored job with deck hash `h`
- **WHEN** the user re-runs it after the layout has changed
- **THEN** the re-run SHALL use the stored deck with hash `h`, not a regenerated netlist, unless the user chooses "regenerate"

### Requirement: sg13g2 mismatch flag on extracted devices
When the DUT is a layout of an IHP sg13g2 design and the job's Monte Carlo mode includes mismatch (capability `simulation-monte-carlo`), deck preparation SHALL add `mm_ok=1` to every sg13g2 MOS instance of the DUT netlist that does not already set `mm_ok`, inside the prepared deck only. The SPICE that `ext2spice` writes, and the files in the project, SHALL NOT change. Without a mismatch mode, the instances SHALL be passed unchanged.

As implemented (M9 R5): an sg13g2 MOS instance is an `M` card whose model word, or an `X` card whose subcircuit word, is `sg13_<…>_nmos` or `sg13_<…>_pmos` (case-insensitive; e.g. `sg13_lv_nmos`, `sg13_hv_pmos`); the PDK name is not consulted. A card with any `mm_ok=` parameter is left as it is. The mismatch modes are the Monte Carlo modes `mismatch` and `both` of the testbench.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-19) (See Q-SIMADV-5, D-23.)

#### Scenario: Mismatch on an extracted sg13g2 pair
- **GIVEN** an extracted sg13g2 differential pair with no `mm_ok` parameter on its devices
- **WHEN** a Monte Carlo run in mode `mismatch` with 50 samples is prepared and run
- **THEN** every MOS instance line of the prepared deck SHALL carry `mm_ok=1`, the input offset SHALL vary between samples, and the project's `.spice` file SHALL be unchanged

#### Scenario: Mismatch flag by model name and mode
- **GIVEN** a layout DUT with `X` cards of models `sg13_lv_nmos` and `sg13_hv_pmos` (one already with `mm_ok=0`) and an `M` card of model `sg13_lv_pmos`
- **WHEN** the deck is prepared under the Monte Carlo modes `mismatch`, `both` and `process`
- **THEN** with `mismatch` and `both` the cards without `mm_ok` SHALL get ` mm_ok=1` and the one with `mm_ok=0` SHALL be unchanged, and with `process` no card SHALL change, whatever the PDK is called (decision R5-2 (b), approved 2026-12-01)

### Requirement: Deck limits
Deck preparation SHALL enforce these limits:
- a prepared deck of at most 256 MiB;
- include depth 32, the top file (a raw deck, or the DUT file of a `netlist` source) being level 1;
- at most 65 536 include reads per deck;
- at most 4 194 304 net-name map entries of a layout DUT, the subcircuit instances visited to make them included (M9 R5; standing rule on crafted-input limits, 2026-11-25), refused with `net map limit <n> exceeded by layout <cell>` (`SIM-DECK-022`).

Each limit SHALL be a setting that can be lowered, or raised up to twice its default; a setting of zero or above twice its default SHALL be refused with a diagnostic. Exceeding a limit SHALL stop preparation with a diagnostic that names the limit and the file, before anything reaches the engine.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7) (See Q-SIM-25.)

#### Scenario: Include loop in a user deck
- **GIVEN** a raw deck whose `.include` files include each other
- **WHEN** it is submitted
- **THEN** preparation SHALL fail with the include-depth diagnostic, and no job SHALL be started in the engine

#### Scenario: Includes that fan out
- **GIVEN** 21 files, each of the first 20 including the next one twice, and a raw deck including the first
- **WHEN** it is submitted with the default limits
- **THEN** preparation SHALL fail with `include count limit 65536 exceeded by <path> (<file>:<line>)` before the deck size limit is reached

#### Scenario: Deeply instantiated layout DUT
- **GIVEN** a layout DUT whose net-name map would need more entries than the map limit
- **WHEN** the deck is prepared
- **THEN** preparation SHALL fail with `net map limit <n> exceeded by layout <cell>` in both magic-compat modes

#### Scenario: Raising a limit
- **WHEN** the include depth setting is 64
- **THEN** decks SHALL be prepared with an include depth of up to 64
- **AND** a setting of 65 SHALL be refused with `include depth limit 65 is zero or above twice its default 32`
