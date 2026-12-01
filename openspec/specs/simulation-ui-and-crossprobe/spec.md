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
Selecting a net in the layout and choosing "probe" SHALL resolve the net to a simulation vector and add it as a trace. Selection works as in `getnode` (capability `irsim-interface`); this and the naming rule below apply on every platform, including iPadOS, where the IRSIM interface itself is unavailable (capability `hefesto-ipad-feature-scope`). Resolution SHALL work as follows:
1. Compute the selected node's hierarchical name relative to the root cell of the layout window, as specified by capability `irsim-interface`, Requirement "Hierarchical node names", including the handling of global names. This is the naming of plain `getnode`: the positional `@=` names of `getnode fast` (Requirement "Fast node names") SHALL NOT be used, in both `magic-compat` modes. Each element of the use path SHALL exist; an instance or array element that does not exist, including an array element outside the array's index range, SHALL fail the probe with `no instance <element> in cell <cell>` (`SIM-PROBE-003`), without clamping or wrapping the index.
2. If the root cell is not the DUT cell of the selected job, fail with `Layout window shows <root>, but job simulated <dut>`.
3. Find the job's net-name map entry (capability `simulation-netlist-preparation`, Requirement "Net name map") whose `layoutName` equals that name. If there is none, find the entry whose layout point lies on the selected node, following the node's connectivity through the extracted hierarchy. Names SHALL NOT be compared in any other way: the netlist name chosen by the netlister and the hierarchical node name can differ (a case-collision rename, a node named by a transistor terminal, a different preferred label), and both resolve the same node. The entry gives `simName`. If no entry is found, the probe fails with `Net <name> is not in the netlist of this run`.
4. Find the vector whose name equals `simName` case-insensitively in the job's plot. If none, the probe fails with `Net <name> was not saved in this run`. Hefesto SHALL then offer to add `simName` to the testbench's saved vectors and run again.
5. If the job has no net-name map (raw deck or imported), compare the layout name, with `/` replaced by `.`, to vector names case-insensitively.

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
- **THEN** the probe SHALL name the node with the extractor's generated name, as plain `getnode` prints it, and not with an `@=d<x>,<y>` or `@=s<x>,<y>` name, in both `magic-compat` modes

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

### Requirement: Probing device currents
Selecting a device in the layout and choosing "probe current" SHALL list the device's current vectors available in the job. ngspice names these `@<device path>[<param>]`, for example `@m.xdut.xm1[id]`, and they exist only when the job used mode `all+currents` or listed them explicitly. The device path SHALL be derived from the device's netlist instance name, through the net-name map's instance entries. When the PDK wraps devices in subcircuits, the path ends at the primitive inside the wrapper subcircuit. If no current vector exists, the probe SHALL fail with `No current saved for device <name>; enable "save currents" and run again`.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7) (See Q-SIM-6.)

#### Scenario: Drain current of a top-level MOSFET (verify against ngspice)
- **GIVEN** a job of DUT `inv` with mode `all+currents`, in which device `M1` is a primitive MOSFET
- **WHEN** the user probes M1's current
- **THEN** vector `@m.xdut.m1[id]` SHALL be offered

#### Scenario: Device current not saved
- **GIVEN** a completed job of DUT `inv` that saved no current vector of device `M4`
- **WHEN** the user probes M4's current
- **THEN** the probe SHALL fail with `SIM-PROBE-010` `No current saved for device M4; enable "save currents" and run again`

### Requirement: Highlighting the layout net of a trace
Selecting a trace whose vector maps back to a net through the net-name map SHALL highlight that net's connected geometry in every layout window rooted at the DUT cell. The highlight uses the net-highlight mechanism of capability `hefesto-3d-visualization` in 3D views, and the selection highlight in 2D views. A trace with no net (a current, or a vector from a raw deck) SHALL highlight nothing and SHALL show `No layout net for <vector>`.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: Trace to layout
- **GIVEN** a trace of `out` from a job of DUT `inv`
- **WHEN** the user taps the trace on iPad
- **THEN** net `Y` of `inv`, which is bound to `out`, SHALL be highlighted in the layout window

#### Scenario: Current trace has no layout net
- **GIVEN** a trace of `@m.xdut.m1[id]` from a job of DUT `inv`
- **WHEN** the user selects the trace
- **THEN** nothing SHALL be highlighted, and the warning `SIM-PROBE-011` `No layout net for @m.xdut.m1[id]` SHALL be shown

### Requirement: Operating-point annotation
After an `op` analysis, or at cursor A of a transient or DC plot, Hefesto SHALL be able to annotate the layout with each mapped net's voltage. Each value is drawn as a temporary label on the net in the form `<value><prefix>V` with 3 significant digits, for example `1.20V` or `650mV`. Annotations SHALL NOT be stored in the cell, SHALL NOT be written to any file, and SHALL NOT affect extraction or DRC. They SHALL be removed by clearing them or when the job is closed. This replaces the `RSIM=` temporary labels of capability `irsim-interface` for analog results.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: Annotate divider
- **GIVEN** an op result with `v(out)` = 1.2 V, and `out` mapped to layout net `Y`
- **WHEN** operating-point annotation is turned on
- **THEN** a temporary label `1.20V` SHALL appear on net `Y`, and saving the cell SHALL write no such label

### Requirement: Data feed to 3D overlays
For a job of a layout DUT, Hefesto SHALL provide capability `hefesto-3d-visualization` with overlay datasets. Each dataset is a time series indexed by the plot scale, or a single point for `op`. Two kinds SHALL be provided:
- **Net voltage.** For every mapped net with a saved vector: the net's voltage, in V.
- **Resistor-edge current.** Available in parasitic mode `rc`. For every `extresist` resistor between network nodes `n1` and `n2` with resistance `R` Ω, both of whose node vectors were saved: `I = (V(n1) − V(n2)) / R` in A, positive from `n1` to `n2`. Using the segment's width `w` in µm, from the extresist geometry of capability `extresist-output`, and its layer thickness `t` in µm, from the technology, the dataset SHALL also give:
  - the linear current density `Jw = |I| / w` in mA/µm
  - the volumetric current density `J = |I| / (w · t)` in mA/µm²

A segment with unknown `w` or `t` SHALL report `I` only. Values SHALL come directly from the stored vectors and the deck's resistor values, and SHALL NOT be re-simulated. Scrubbing a time cursor in the viewer SHALL update the 3D overlay to that time. The value is interpolated linearly between samples.

The datasets SHALL be read from a completed job only (`SIM-PROBE-005` otherwise). A job without a net-name map (a raw, imported or SPICE-source deck) has no datasets (`SIM-PROBE-007`). A time outside the plot scale SHALL be refused with `SIM-PROBE-006`, never clamped to the first or last sample; an `op` result ignores the time. Complex plots (`ac`, `noise`) have no datasets (`SIM-PROBE-012`). The DUT cell of a job is the cell of the deck it runs (a run-set point's deck is its run set's), whatever the testbench names later (fix pass of M9 R5). The resistors are the `R` cards of the DUT subcircuit in the job's deck whose two nodes are entries of the net-name map for nodes of the DUT subcircuit itself (never the entry of a node of the same name inside an instance below it; fix pass of M9 R5); a resistor-edge value names its two nodes by their `extresist` network names (a net entry by its layout name), and the edge's net by the first node's layout name. (Proposed with these values in M9 R5; see the SIMPROBE as-landed notes of change m9-lvs-simulation.)

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-4, docs/decisions/product.md#P-7)

#### Scenario: Current density on a metal segment
- **GIVEN** an extresist resistor of 10 Ω between nodes at 1.000 V and 0.990 V, with segment width 0.5 µm and metal thickness 0.36 µm
- **WHEN** the overlay dataset is computed
- **THEN** it SHALL report I = 1 mA, Jw = 2 mA/µm and J ≈ 5.556 mA/µm²

#### Scenario: Time scrubbing
- **GIVEN** a transient job feeding the voltage overlay
- **WHEN** cursor A moves to 7.5 ns, between samples at 7 ns (0.2 V) and 8 ns (0.6 V) of net `out`
- **THEN** the 3D overlay SHALL color `out` for 0.4 V

#### Scenario: Time outside the plot
- **GIVEN** a transient job of 8 ns feeding the overlays
- **WHEN** the overlay asks for the values at 9 ns
- **THEN** the feed SHALL fail with `SIM-PROBE-006`, and no value SHALL be taken from the last sample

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

### Requirement: Probe names without length limits
The hierarchical node names that probes use (Requirement "Probing a layout net") SHALL be computed without any fixed-size buffer, on every platform and in both `magic-compat` modes, whatever the hierarchy depth or label length. The naming function SHALL be available without the IRSIM interface, which is not part of this capability.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7, docs/decisions/cross-cutting.md#X-2) (See Q-SIM-24.)

#### Scenario: Deep hierarchy
- **GIVEN** a layout DUT whose probed net is 12 levels deep, with a hierarchical name of 600 bytes
- **WHEN** the user probes the net after a run that saved it
- **THEN** the full 600-byte name SHALL be resolved through the net name map, and the trace SHALL be added

### Requirement: Simulate button
On desktop, the top bar's Simulate button SHALL open the testbench panel of the active document. When no engine can run, the button SHALL be disabled and its tooltip SHALL read `simulation engine unavailable: <reason>`. Examples are a missing `hefesto-simd` or `libngspice-hefesto`, or a worker that fails its handshake. Every other feature SHALL keep working.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: Worker missing
- **GIVEN** an install from which `hefesto-simd` was removed
- **WHEN** the editor starts
- **THEN** the Simulate button SHALL be disabled with the tooltip `simulation engine unavailable: hefesto-simd not found`, and layout editing, DRC, extraction and LVS SHALL work
