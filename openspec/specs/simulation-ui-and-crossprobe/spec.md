# Simulation UI and Cross-Probing

## Purpose
Defines the waveform viewer and the links between simulation results and layout:
- probing layout nets and devices to show their vectors
- highlighting the layout net of a waveform
- annotating the layout with operating-point values
- providing voltage and current data to the 3D parasitic and field overlays of capability `hefesto-3d-visualization`

Results come from capability `simulation-analyses-and-results`. Name mapping uses the net-name map of capability `simulation-netlist-preparation`. Drawing goes through the rendering stack of capability `hefesto-rendering`. Input follows capability `hefesto-input-and-touch`.

## Requirements

### Requirement: Waveform viewer layout
Hefesto SHALL provide a waveform viewer with one or more vertically stacked panels that share one x axis. Each panel holds any number of traces. A trace SHALL be one vector of one plot of one job, shown in one display mode. Users SHALL be able to:
- add, remove and move traces between panels
- add and remove panels
- show several jobs in one panel, for example the same vector across corners

A trace's legend entry SHALL show `<display name>` when only one job is shown, and `<display name> [<corner>]` otherwise. Every trace whose plot scale differs in type from the panel's x axis (for example, a frequency plot in a time panel) SHALL be refused with `Cannot mix <type1> and <type2> scales in one viewer`.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: Corner overlay
- **GIVEN** completed jobs for corners `tt_27_1v8` and `ss_m40_1v62` of one testbench
- **WHEN** the user adds `v(out)` from both jobs to one panel
- **THEN** the panel SHALL show two traces, labeled `v(out) [tt_27_1v8]` and `v(out) [ss_m40_1v62]`

### Requirement: Axes, units and complex display
Axes SHALL be labeled with the vector type's unit: s, Hz, V or A, or no unit for other types. Tick labels SHALL use SI prefixes from f to T (f p n µ m – k M G T), with up to 4 significant digits. The x axis SHALL default to logarithmic for `ac` and `noise` plots swept `dec` or `oct`, and to linear otherwise. Either axis MAY be switched between linear and log; values ≤ 0 are not drawn on a log axis. A complex vector SHALL be shown in one of these modes (default `db`):
- `mag` = |x|
- `db` = 20·log10|x|
- `phase` = atan2(im, re) in degrees in (−180, 180], with an optional unwrap mode
- `re`
- `im`

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: Tick labels
- **GIVEN** a transient panel spanning 0 to 20 ns
- **WHEN** it is drawn
- **THEN** the x ticks SHALL be labeled with the `n` prefix, for example `5n`, `10n`, `15n`, and the axis unit SHALL be `s`

### Requirement: Cursors and readouts
The viewer SHALL provide two vertical cursors, A and B. For each trace, the readout SHALL show:
- the trace value at A and at B, by linear interpolation in the displayed mode
- `ΔX = B − A`
- `ΔY` for each trace
- `1/ΔX` with unit Hz, when the x unit is s

Snapping a cursor to the nearest sample or to the next crossing of a level SHALL use the measurement definitions of capability `simulation-analyses-and-results`, Requirement "Waveform measurements".

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: Period readout
- **GIVEN** cursors at 2 ns and 12 ns on a transient panel
- **WHEN** the readout is shown
- **THEN** it SHALL show ΔX = 10n s and 1/ΔX = 100M Hz

As implemented (M9 R10, task 17.2): the desktop viewer is one panel (a card over the layout canvas, the Waveforms tab or `tab waveforms`); after each command it loads the newest job that is running or ended with vectors, whose first 8 vectors (the scale excepted) become traces; others are added by probing. A trace already shown (same job and vector) is replaced. The legend adds ` (<mode>)` to a complex trace. Click places cursor A, secondary click cursor B. The view-model is `shell::WaveformViewer` (toolkit-free); the `sim view`, `sim cursor` and `sim probe -selection` commands attach to it in a later round (SIMCMD), so these viewer actions are not yet recorded as commands.

As implemented (M9 R11, task 17.2): the desktop window attaches its viewer to the session (`sim::Session::viewer`), so `sim view`, `sim cursor` and `sim probe -selection` act on it; a session without a window keeps `sim <option>: requires a layout or waveform window` (capability `simulation-command`, "Headless and batch use"). `sim view panel add <k>` inserts an empty panel at k (1 to the panel count plus one) and `sim view panel remove <k>` removes panel k with its traces (the last panel cannot be removed); both return the panel count. `sim view trace add <job> <plot> <vector> [-panel <k>] [-mode <m>]` returns the trace's legend; the plot name is `sim`'s (`tran1`, `ac1`, `noise1`, `dc1`, `op1`), `-mode` takes `db`, `mag`, `phase`, `phase-unwrap`, `re` or `im` and applies to complex vectors only. `sim view trace remove` returns the trace count, `sim view axis x|y lin|log` the mode, `sim view fit` the x range. `sim cursor a|b [<x>]` sets the cursor (a SPICE number, `2n`) or returns its position (`%.17g`; an empty list when not placed). Errors: SIM-CMD-001 (usage), SIM-CMD-004 (a bad number or panel), SIM-CMD-006 (no such job, plot, vector or trace, or a refused scale mix). The card draws one band per panel, sharing the x axis; values ≤ 0 are left out on a log y axis.

#### Scenario: Viewer commands from a script
- **GIVEN** the desktop app with the Waveforms viewer and a completed transient job `j1`
- **WHEN** a script runs `sim view panel add 2`, `sim view trace add j1 tran1 v(out) -panel 2` and `sim cursor a 2n`
- **THEN** the viewer SHALL show two panels with `v(out)` in the second, cursor A SHALL be at 2 ns, and `sim cursor a` SHALL return `2.0000000000000001e-09`

### Requirement: Waveform rendering performance
The viewer SHALL draw through the shared rendering interface (Metal on Apple platforms, Vulkan on Linux). When a trace has more samples than the panel has device pixels in its visible x range, it SHALL be drawn decimated: for each pixel column, the minimum and maximum of all samples in that column are drawn as a vertical span, and these spans are joined to the neighbouring columns. Peaks SHALL therefore never disappear at any zoom level. With 10 traces of 1 000 000 points each, pan and zoom SHALL keep the interactive frame rate of capability `hefesto-performance`.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-3, docs/decisions/product.md#P-7)

#### Scenario: Glitch remains visible
- **GIVEN** a 1 000 000-point trace that is 0 everywhere except one sample of 1.8 V
- **WHEN** the whole trace is shown in an 800-pixel-wide panel
- **THEN** a vertical span reaching 1.8 V SHALL be drawn in the column holding that sample

### Requirement: Live waveforms during a run
While a job is `running`, traces of its current plot SHALL update from the streamed data points (capability `simulation-engine-embedding`, Requirement "Callback contract") at most 10 times per second. When the job reaches a final state, the traces SHALL be replaced by the stored final vectors. A live trace SHALL be marked as live, for example with a dashed legend swatch, until it is replaced.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: Live then final
- **GIVEN** a running transient job with `v(out)` shown
- **WHEN** the job completes
- **THEN** the trace SHALL be redrawn from the stored vector and the live marking SHALL be removed

As implemented (M9 R11, task 17.2): the job manager keeps a running job's streamed points per vector (`JobRecord::live`), at most 4 000 000 points per vector; later points are dropped and counted (decision R10-SHELL-2, both modes). The worker's `vectors_reset` voids the points kept, and the points are freed when the job reaches a final state. The desktop polls the job manager each frame while a job is active and redraws the shown job's traces from its points at most 10 times per second; the engine streams per-point data while the Waveforms viewer is shown (`subscribe_live_data`).

#### Scenario: Streamed points beyond the limit
- **GIVEN** a running job that streams 4 000 005 points of `time`
- **WHEN** the viewer draws it
- **THEN** the trace SHALL hold the first 4 000 000 points and 5 points SHALL be counted as dropped

### Requirement: Viewer input on every platform
The viewer SHALL support:
- **Desktop:** mouse-wheel zoom around the pointer, drag to pan, drag a rectangle to zoom, and keyboard shortcuts for fit-all (`f`) and for placing cursors (`a`, `b`).
- **iPadOS:** pinch to zoom on each axis separately (horizontal pinch for x, vertical for y), two-finger drag to pan, double-tap to fit, and long-press to place the nearest cursor. With Apple Pencil hover, a readout tooltip SHALL follow the hover position.

Every viewer action that changes saved state SHALL go through the command API (capability `simulation-command`): adding or removing traces, panels and cursors, and changing axis modes.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: Pinch on iPad
- **GIVEN** a panel spanning 0 to 20 ns on iPad
- **WHEN** the user pinches horizontally to 2× magnification centered at 10 ns
- **THEN** the panel SHALL span 5 ns to 15 ns, and the y range SHALL be unchanged

### Requirement: Probing a layout net
Selecting a net in the layout and choosing "probe" SHALL resolve the net to a simulation vector and add it as a trace. The selection names the node under the selected paint; this and the naming rule below apply on every platform, including iPadOS. Resolution SHALL work as follows:
1. Compute the selected node's hierarchical name relative to the root cell of the layout window, as specified by Requirement "Hierarchical node names", including the handling of global names. The positional `@=` names of Magic's `getnode fast` SHALL NOT be used, in both `magic-compat` modes. Each element of the use path SHALL exist; an instance or array element that does not exist, including an array element outside the array's index range, SHALL fail the probe with `no instance <element> in cell <cell>` (`SIM-PROBE-003`), without clamping or wrapping the index.
2. If the root cell is not the DUT cell of the selected job, fail with `Layout window shows <root>, but job simulated <dut>`.
3. Find the job's net-name map entry (capability `simulation-netlist-preparation`, Requirement "Net name map") whose `layoutName` equals that name. If there is none, find the entry whose layout point lies on the selected node, following the node's connectivity through the extracted hierarchy. Names SHALL NOT be compared in any other way: the netlist name chosen by the netlister and the hierarchical node name can differ (a case-collision rename, a node named by a transistor terminal, a different preferred label), and both resolve the same node. The entry gives `simName`. If no entry is found, the probe fails with `Net <name> is not in the netlist of this run`.
4. Find the vector whose name equals `simName` case-insensitively in the job's plot. If none, the probe fails with `Net <name> was not saved in this run`. Hefesto SHALL then offer to add `simName` to the testbench's saved vectors and run again.
5. If the job has no net-name map (raw deck or imported), compare the layout name, with `/` replaced by `.`, to vector names case-insensitively.

As implemented (M9 R7): where several planes have paint at the selected point (a diffusion inside a well), the selection carries the selected paint's type and the node is named on that paint; without a type, on the first plane's paint. A probe of a net `extresist` killed resolves to its first rnode entry (by rnode name).

Selecting paint that covers several nets SHALL probe each net.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7) (See Q-SIM-24, Q-LVS-33.)

#### Scenario: Probe an internal net
- **GIVEN** a completed job of DUT `buf` in mode `all`, and a layout window rooted at `buf`
- **WHEN** the user selects paint of net `mid` inside instance `inv_0` and probes it
- **THEN** a trace of vector `xdut.xinv_0.mid` SHALL be added

#### Scenario: Net not saved
- **GIVEN** a job in mode `default` that did not save `xdut.xinv_0.mid`
- **WHEN** the same net is probed
- **THEN** `Net inv_0/mid was not saved in this run` SHALL be shown, with the option to save it and run again

#### Scenario: Netlist name differs from the node name
- **GIVEN** DUT cell `top` with two distinct nets labelled `OUT` and `out`, so that the netlist renames the second one `out__c1` (Q-SIM-6), and an unlabelled node whose hierarchical name is the extractor's generated name `top_<x>_<y>#`, which differs from the netlist name of that node
- **WHEN** the user probes the net labelled `out` and then the unlabelled node
- **THEN** the first probe SHALL add the trace of the vector for `out__c1`, and the second SHALL add the trace of the vector for the netlist name of that node, both found through the net-name map

#### Scenario: Probe uses the normal node name
- **GIVEN** a completed job of DUT `inv`, a layout window rooted at `inv`, and an unlabelled node that is the drain of a transistor in `inv`
- **WHEN** the user selects that node's paint and probes it
- **THEN** the probe SHALL name the node with the extractor's generated name (Requirement "Hierarchical node names"), and not with an `@=d<x>,<y>` or `@=s<x>,<y>` name, in both `magic-compat` modes

#### Scenario: Array element outside the array
- **GIVEN** a layout window rooted at `top`, which holds an array `u` of cell `inv` with elements `u[0]` to `u[3]`
- **WHEN** a probe names the use path `u[5]/y`
- **THEN** the probe SHALL fail with `SIM-PROBE-003` `no instance u[5] in cell top`, and no trace SHALL be added

#### Scenario: Window rooted at another cell
- **GIVEN** a completed job of DUT `buf`, and a layout window rooted at `top`
- **WHEN** the user probes a net in that window
- **THEN** the probe SHALL fail with `SIM-PROBE-008` `Layout window shows top, but job simulated buf`, and no trace SHALL be added

#### Scenario: Probe of a raw deck's net
- **GIVEN** a completed job of a raw deck (no net-name map) that saved vector `v(inv_0.mid)`
- **WHEN** the user probes the net whose hierarchical name is `inv_0/mid`
- **THEN** the trace of `v(inv_0.mid)` SHALL be added (vector names compare case-insensitively, `simName` and `v(<simName>)` alike)

#### Scenario: Probe of an instance node (SIM-UI-04)
- **GIVEN** cell `buf` simulated with save mode `all` or `default`
- **WHEN** `inv_0/mid` is probed
- **THEN** the vector SHALL be `v(xdut.xinv_0.mid)`

### Requirement: Probing device currents
Selecting a device in the layout and choosing "probe current" SHALL list the device's current vectors available in the job. ngspice names these `@<device path>[<param>]`, for example `@m.xdut.xm1[id]`, and they exist only when the job used mode `all+currents` or listed them explicitly. The device path SHALL be derived from the device's netlist instance name, through the net-name map's instance entries. When the PDK wraps devices in subcircuits, the path ends at the primitive inside the wrapper subcircuit. If no current vector exists, the probe SHALL fail with `No current saved for device <name>; enable "save currents" and run again`.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7) (See Q-SIM-6.)

#### Scenario: Drain current of a top-level MOSFET (verify against ngspice)
- **GIVEN** a job of DUT `inv` with mode `all+currents`, in which device `M1` is a primitive MOSFET
- **WHEN** the user probes M1's current
- **THEN** vector `@m.xdut.m1[id]` SHALL be offered

#### Scenario: Device current inside a PDK wrapper
- **GIVEN** a completed job of DUT `inv` whose device `XM2` is a PDK wrapper subcircuit around the primitive `msky130_fd_pr__nfet_01v8`, with vector `@m.xdut.xm2.msky130_fd_pr__nfet_01v8[id]` saved
- **WHEN** the user probes XM2's current
- **THEN** that vector SHALL be offered (decision R5-3 (e), approved 2026-12-01)

#### Scenario: Device current of a raw deck
- **GIVEN** a completed job of a raw deck with top-level device `m3` and vector `@m3[id]` saved
- **WHEN** the user probes m3's current
- **THEN** vector `@m3[id]` SHALL be offered: ngspice names a top-level device's vectors without its letter (decision R5-3 (e), approved 2026-12-01)

#### Scenario: Device current not saved
- **GIVEN** a completed job of DUT `inv` that saved no current vector of device `M4`
- **WHEN** the user probes M4's current
- **THEN** the probe SHALL fail with `SIM-PROBE-010` `No current saved for device M4; enable "save currents" and run again`

#### Scenario: Device-current vector names (SIM-UI-04)
- **GIVEN** save mode `all+currents`
- **WHEN** the min-tech primitive `M1000` of `inv_0` in `buf` and the sky130 wrapped device `X1` (`sky130_fd_pr__nfet_01v8`) are probed
- **THEN** the vectors SHALL be `i(@m.xdut.xinv_0.m1000[id])` and `i(@m.x1.msky130_fd_pr__nfet_01v8[id])`, with `[ib]`, `[ig]` and `[is]` beside `[id]`

As implemented (M9 R10, task 17.2): the desktop's Probe takes the paint at the centre of the box in the current window and names the node on the selected paint's tile type at that point (LayoutSelection `type`; the first plane's paint when nothing selected covers it).

### Requirement: Highlighting the layout net of a trace
Selecting a trace whose vector maps back to a net through the net-name map SHALL highlight that net's connected geometry in every layout window rooted at the DUT cell. The highlight uses the net-highlight mechanism of capability `hefesto-3d-visualization` in 3D views, and the selection highlight in 2D views. A trace with no net (a current, or a vector from a raw deck) SHALL highlight nothing and SHALL show `No layout net for <vector>`.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

As implemented (M9 R10, task 17.2): the highlight is drawn by the highlight-layer client `sim-probe` (outline highlights, as the LVS probe) in the current window when its root is the job's DUT; a window rooted at another cell shows `Net <net> of <dut> is not in the shown layout <root>` and highlights nothing.

#### Scenario: Trace to layout
- **GIVEN** a trace of `out` from a job of DUT `inv`
- **WHEN** the user taps the trace on iPad
- **THEN** net `Y` of `inv`, which is bound to `out`, SHALL be highlighted in the layout window

#### Scenario: Current trace has no layout net
- **GIVEN** a trace of `@m.xdut.m1[id]` from a job of DUT `inv`
- **WHEN** the user selects the trace
- **THEN** nothing SHALL be highlighted, and the warning `SIM-PROBE-011` `No layout net for @m.xdut.m1[id]` SHALL be shown

### Requirement: Operating-point annotation
After an `op` analysis, or at cursor A of a transient or DC plot, Hefesto SHALL be able to annotate the layout with each mapped net's voltage. Each value is drawn as a temporary label on the net in the form `<value><prefix>V` with 3 significant digits, for example `1.20V` or `650mV`. Annotations SHALL NOT be stored in the cell, SHALL NOT be written to any file, and SHALL NOT affect extraction or DRC. They SHALL be removed by clearing them or when the job is closed. This takes the place of the `RSIM=` temporary labels of Magic's IRSIM interface, which Hefesto does not provide (removed from scope on 2026-12-03, Q-LEGACY-149).

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: Annotate divider
- **GIVEN** an op result with `v(out)` = 1.2 V, and `out` mapped to layout net `Y`
- **WHEN** operating-point annotation is turned on
- **THEN** a temporary label `1.20V` SHALL appear on net `Y`, and saving the cell SHALL write no such label

#### Scenario: Microvolt label
- **GIVEN** an op result with a mapped net at 1 µV
- **WHEN** operating-point annotation is turned on
- **THEN** the label SHALL read `1.00uV`, with the ASCII `u` for micro, and SHALL be a view-only record, never a label of the cell (decision R5-3 (f), approved 2026-12-01)

#### Scenario: Label of a net extresist killed
- **GIVEN** an op result of a DUT in mode `rc` whose net `out` `extresist` killed, with rnodes `out.t0` at 1.0 V and `out.t1` at 0.9 V
- **WHEN** operating-point annotation is turned on
- **THEN** net `out` SHALL get one label, `1.00V`, the value of its first rnode `out.t0` (M9 R7)

### Requirement: Data feed to 3D overlays
For a job of a layout DUT, Hefesto SHALL provide capability `hefesto-3d-visualization` with overlay datasets. Each dataset is a time series indexed by the plot scale, or a single point for `op`. Two kinds SHALL be provided:
- **Net voltage.** For every mapped net with a saved vector: the net's voltage, in V.
- **Resistor-edge current.** Available in parasitic mode `rc`. For every `extresist` resistor between network nodes `n1` and `n2` with resistance `R` Ω, both of whose node vectors were saved: `I = (V(n1) − V(n2)) / R` in A, positive from `n1` to `n2`. Using the segment's width `w` in µm, from the extresist geometry of capability `extresist-output`, and its layer thickness `t` in µm, from the technology, the dataset SHALL also give:
  - the linear current density `Jw = |I| / w` in mA/µm
  - the volumetric current density `J = |I| / (w · t)` in mA/µm²

A segment with unknown `w` or `t` SHALL report `I` only. Values SHALL come directly from the stored vectors and the deck's resistor values, and SHALL NOT be re-simulated. Scrubbing a time cursor in the viewer SHALL update the 3D overlay to that time. The value is interpolated linearly between samples.

The datasets SHALL be read from a completed job only (`SIM-PROBE-005` otherwise). A job without a net-name map (a raw, imported or SPICE-source deck) has no datasets (`SIM-PROBE-007`). A time outside the plot scale SHALL be refused with `SIM-PROBE-006`, never clamped to the first or last sample; an `op` result ignores the time. Complex plots (`ac`, `noise`) have no datasets (`SIM-PROBE-012`). The DUT cell of a job is the cell of the deck it runs (a run-set point's deck is its run set's), whatever the testbench names later (fix pass of M9 R5). The resistors are the `R` cards of the DUT subcircuit in the job's deck whose two nodes are entries of the net-name map for nodes of the DUT subcircuit itself (never the entry of a node of the same name inside an instance below it; fix pass of M9 R5); a resistor-edge value names its two nodes by their `extresist` network names (a net entry by its layout name), and the edge's net by the first node's layout name. (Proposed with these values in M9 R5; see the SIMPROBE as-landed notes of change m9-lvs-simulation.)

As implemented (M9 R7, SIMLAYOUT), in both `magic-compat` modes:
- The `.res.ext` overlay keeps no resistor geometry, and the netlister writes its resistors without a width, as Magic does, so the netlist text stays the netlister's. The width is measured on the layout when the deck is prepared and carried in the net-name map, by resistor card: a segment runs east-west when its two `rnode` points differ at least as much in x as in y, else north-south; its conductor is the tile of its net, of a non-contact type with a resistance class, among the tiles whose closed extent meets the closed bounding box of the two points widened across that direction by a margin of 0, 1, 2, 4, ... units up to their distance along it (the first margin at which the best tile overlaps the whole span ends the search), whose extent along that direction overlaps the span of the two points the most (ties: the nearest across it, then search order); the width `w` is that tile's extent across the direction (corner-stitched tiles are maximal horizontal strips, like the tiles `extresist` measures), and the thickness `t` is the extraction style's thickness of its type (none when zero). A segment no such tile overlaps has no width. The search for a net's segments SHALL stop after 10 000 000 steps (a cell of the tile index or a tile listed in it; crafted-input limit, standing rule); the segments left have no width. A card's own `w=` (metres) wins over the measured width. Lengths are converted to µm with the technology's µm per internal unit.
- A net `extresist` killed has only rnode entries; its net voltage is its first rnode's (by rnode name), one value per net.
- A node's vector is `<simName>` or `v(<simName>)`, ignoring case (decision R5-3 (c), approved 2026-12-01).

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-4, docs/decisions/product.md#P-7)

#### Scenario: Current density on a metal segment
- **GIVEN** an extresist resistor of 10 Ω between nodes at 1.000 V and 0.990 V, with segment width 0.5 µm and metal thickness 0.36 µm
- **WHEN** the overlay dataset is computed
- **THEN** it SHALL report I = 1 mA, Jw = 2 mA/µm and J ≈ 5.556 mA/µm²

#### Scenario: Segment width measured on the layout
- **GIVEN** a layout DUT in mode `rc` whose net `out` runs along a metal1 wire 2 units (0.2 µm) wide and 0.05 µm thick, which `extresist` splits into resistors whose cards give no width
- **WHEN** the overlay dataset is computed from an op result with 0.16 mA through one of them
- **THEN** that resistor SHALL report Jw = 0.8 mA/µm and J = 16 mA/µm², and the deck text SHALL have no `w=` on those resistor cards

#### Scenario: AC plot has no overlay values
- **GIVEN** a completed `ac` job of a layout DUT
- **WHEN** the overlay asks for the voltages or currents
- **THEN** the feed SHALL fail with `SIM-PROBE-012`, and no value SHALL be taken from the complex vectors (decision R5-3 (b), approved 2026-12-01)

#### Scenario: Vector named in either form
- **GIVEN** a completed job whose plot names net `a`'s vector `V(XDUT.A)` and net `b`'s `Xdut.B`
- **WHEN** the voltage overlay is computed
- **THEN** both nets SHALL get their values, and a net without a vector of either form SHALL get none

#### Scenario: Time scrubbing
- **GIVEN** a transient job feeding the voltage overlay
- **WHEN** cursor A moves to 7.5 ns, between samples at 7 ns (0.2 V) and 8 ns (0.6 V) of net `out`
- **THEN** the 3D overlay SHALL color `out` for 0.4 V

#### Scenario: Time outside the plot
- **GIVEN** a transient job of 8 ns feeding the overlays
- **WHEN** the overlay asks for the values at 9 ns
- **THEN** the feed SHALL fail with `SIM-PROBE-006`, and no value SHALL be taken from the last sample

#### Scenario: Tile apart from a segment
- **GIVEN** a net with two metal1 bars 4 and 8 units wide, 496 units apart, joined by a 2-unit post at their left ends, an `extresist` segment 20 units long between the bars and away from the post, and another 20 units long 7 units above the 4-unit bar
- **WHEN** the segment widths are measured
- **THEN** the first SHALL have no width, since no tile of the net lies within 20 units across it, and the second SHALL have width 4 units

#### Scenario: Segment without a width
- **GIVEN** an `extresist` resistor of 100 Ω whose deck card gives no width, between nodes at 2.0 V and 1.0 V
- **WHEN** the overlay dataset is computed
- **THEN** it SHALL report I = 10 mA and no Jw or J

#### Scenario: Node name repeated in an instance
- **GIVEN** a DUT whose subcircuit has an `R` card `R1 A mid 10`, with node `mid` both in the DUT and inside its instance `xinv_0`
- **WHEN** the overlay dataset is computed
- **THEN** the edge SHALL use the voltage of the DUT's `mid` (`xdut.mid`), never `xdut.xinv_0.mid`; and when only the instance has a `mid`, the edge SHALL be left out

#### Scenario: Re-run point after the DUT changed
- **GIVEN** a run set of a testbench with layout DUT `inv`, after which the testbench's DUT was changed to `buf`
- **WHEN** one of its points is run again
- **THEN** the job SHALL be a job of `inv`, the cell of the run set's deck

### Requirement: Viewer state persistence
The viewer configuration of a testbench SHALL be stored in the project, in `simulations/<testbench>/views.json`, and restored when the testbench is reopened. The configuration covers panels, traces (by job id, plot name and vector name), display modes, axis modes and cursor positions. A trace whose job or vector no longer exists SHALL be restored as a placeholder labeled `missing: <vector> [<job>]`.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: Deleted job
- **GIVEN** a saved view with a trace from job `j1`, which has since been deleted
- **WHEN** the testbench is reopened
- **THEN** the panel SHALL show the placeholder `missing: v(out) [j1]`

As implemented (M9 R11, task 17.2): `views.json` holds `version` (1), `panels`, `axes` (`x`, `y`: `lin` or `log`; `range`: the x range or null), `cursors` (`a`, `b`: a number or null) and `traces` (`job`, `plot`, `vector`, `panel` from 0, `mode`). The desktop restores it when a testbench becomes the current one (`sim testbench select`, or the first testbench of a session) and writes it whenever the viewer's state differs from the file; a placeholder is written back as it was. A trace whose job, plot or vector is gone is restored as the placeholder, which is listed in the trace table and not drawn. Crafted-input limits (both modes; row R11-SHELL-1 under the standing rule): the file is read up to 1 MiB; more than 64 panels or 1 024 traces, a malformed document, or a field of the wrong type (an axis scale that is not a string included) refuses the whole file with SIM-CMD-014 and the viewer keeps its traces. So that a saved view always loads again, `sim view panel add` beyond 64 panels and `sim view trace add` of a 1 025th trace are refused with SIM-CMD-001 (`sim view: at most 64 panels`, `sim view: at most 1024 traces`).

#### Scenario: Oversized views file
- **GIVEN** a `views.json` of 1 048 577 bytes
- **WHEN** its testbench is reopened
- **THEN** the file SHALL be refused with SIM-CMD-014 and the viewer SHALL keep its traces

#### Scenario: Viewer at its panel limit
- **GIVEN** a viewer with 64 panels
- **WHEN** `sim view panel add 1` runs
- **THEN** it SHALL fail with SIM-CMD-001 `sim view: at most 64 panels`, and the saved `views.json` SHALL load again (row R11-SHELL-1)

### Requirement: Probe names without length limits
The hierarchical node names that probes use (Requirement "Probing a layout net") SHALL be computed without any fixed-size buffer, on every platform and in both `magic-compat` modes, whatever the hierarchy depth or label length. The naming function SHALL be available on every platform; it does not depend on any simulator interface.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7, docs/decisions/cross-cutting.md#X-2) (See Q-SIM-24.)

#### Scenario: Deep hierarchy
- **GIVEN** a layout DUT whose probed net is 12 levels deep, with a hierarchical name of 600 bytes
- **WHEN** the user probes the net after a run that saved it
- **THEN** the full 600-byte name SHALL be resolved through the net name map, and the trace SHALL be added

### Requirement: Simulate button
On desktop, the top bar's Simulate button SHALL open the testbench panel of the active document.

As implemented (M9 R10, task 17.2; board `Waveforms.dc.html`): the button is enabled while the engine status is `unknown` or `available`; the panel lists the session's testbenches (DUT, PDK, corner, analysis cards) and offers Run (`sim run -wait`), Run corners (`sim run -all -wait`) and, with a schematic open, Simulate schematic (`schematic simulate -wait`), typed as command lines; when the run ends the Waveforms tab shows its traces. Without a testbench the panel says `No testbench: sim testbench new <name>, or open a schematic testbench`. When no engine can run, the button SHALL be disabled and its tooltip SHALL read `simulation engine unavailable: <reason>`. Examples are a missing `hefesto-simd` or `libngspice-hefesto`, or a worker that fails its handshake. Every other feature SHALL keep working.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: Worker missing
- **GIVEN** an install from which `hefesto-simd` was removed
- **WHEN** the editor starts
- **THEN** the Simulate button SHALL be disabled with the tooltip `simulation engine unavailable: hefesto-simd not found`, and layout editing, DRC, extraction and LVS SHALL work

### Requirement: Hierarchical node names
The name of a layout node SHALL be computed as follows. The node is followed through the layout hierarchy with every subcell expanded, collecting all paint connected to the selected paint. In each cell where connected paint is found, a candidate name is formed:
- The cell is reached through the use path `u1/u2/.../uk/`. The instance ids are printed as the database prints them, including array subscripts such as `u[1,2]`. The top-level cell contributes no prefix.
- The local node name is the extractor's node name for the connected region of that cell (capability `extract-nodes-and-labels`). This is the region's preferred label text if the region is labeled. Otherwise it is the generated name of the form the extractor uses, for example `<cellname>_<x>_<y>#`.
- The candidate is `path + localname`.

The node's name is the best candidate under Requirement "Node name preference order".

After the search, if globals are on (the default) and the best name ends in `!`, the path prefix SHALL be stripped (only the text after the last `/` is kept) and the trailing `!` SHALL be removed.

Positional `@=` names (Magic's `getnode fast`) are never produced. This naming is used by Requirement "Probing a layout net" and by the net-name map of capability `simulation-netlist-preparation`, on every platform. The rule comes from Magic's `getnode`. Hefesto does not provide that command: it was removed with the IRSIM interface on 2026-12-03 (Q-LEGACY-152) and fails with UI-SCOPE-001 (capability `ui-command-dispatch`, "Commands of removed capabilities").

Compatibility: exact
(Magic ref: sim/SimExtract.c:723-846, sim/SimSelect.c:129-182, sim/SimDBstuff.c:780-800)

#### Scenario: Global name stripped
- **GIVEN** connected paint whose best name is `u1/u2/vdd!` and globals on
- **WHEN** the node is named
- **THEN** the name is `vdd`

#### Scenario: Node inside an instance
- **GIVEN** an unlabelled top cell and a labelled region `n1` inside instance `u1`, connected to the selected paint
- **WHEN** the node is named
- **THEN** the name is `u1/n1`

### Requirement: Node name preference order
Between two candidate names a and b, a SHALL be preferred iff the first applicable rule holds:
1. a starts with `@=` → a; else b starts with `@=` → b.
2. If globals are on: if both end in `!`, prefer fewer `/` characters, then shorter length, then the lexicographically GREATER string (`strcmp(a,b) > 0`); else the one ending in `!`.
3. A name not ending in `#` beats one ending in `#` (labels beat generated names).
4. Fewer `/` characters; then shorter length; then lexicographically greater (`strcmp(a,b) > 0`).
Lengths are measured excluding the final character (equivalent to full length comparison). The first candidate becomes best; later candidates replace it when preferred.

Compatibility: exact
(Magic ref: sim/SimDBstuff.c:431-540, sim/SimDBstuff.c:120-135)

#### Scenario: Fewer path components win
- **GIVEN** candidates `u1/net3` and `top_net`
- **WHEN** the preference is evaluated
- **THEN** `top_net` is chosen

#### Scenario: Lexicographic tie-break
- **GIVEN** candidates `u1/b` and `u1/a`
- **WHEN** the preference is evaluated
- **THEN** `u1/b` is chosen (greater string wins)
