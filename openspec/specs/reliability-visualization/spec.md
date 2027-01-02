# Reliability Visualization

## Purpose
Defines how Hefesto presents IR-drop and electromigration results (decision P-21). It covers:
- 2D heat maps over the layout
- 3D overlays through capability `hefesto-3d-visualization`
- time scrubbing for dynamic results
- a violation browser
- cross-probing between reliability results, the layout, waveforms and schematics

Values shown SHALL come from the stored run files of capabilities `reliability-ir-drop` and `reliability-em-check`, without recomputation.

## Requirements

### Requirement: Overlay datasets
For each stored reliability run, Hefesto SHALL provide these overlay datasets:

| Dataset | Geometry | Value | Unit |
|---|---|---|---|
| `ir.drop` | each network node's tile region of the supply net | the node's drop: static value, or for dynamic runs the maximum over the window or the value at the time cursor | mV |
| `ir.current` | each resistor's tile rectangle | \|branch current\| | mA |
| `em.ratio` | each item's rectangle (wire tile, or contact rectangle) | the item's worst ratio, or the ratio of one chosen metric | dimensionless |
| `em.density` | each wire item's rectangle | value / width for a chosen metric | mA/µm |
| `em.cut` | each cut item's rectangle | per-cut current for a chosen metric | mA |

**Node tile region** (Q-RELIABILITY-14). Each wire resistor's rectangle (capability `reliability-ir-drop`, Requirement "Power-grid network extraction") SHALL be cut at its midpoint across the current direction, and each half SHALL belong to the nearer end node. A contact resistor's rectangle is not split; it SHALL belong to whichever of its two end nodes comes first in the network's canonical node order (node names in code-point order, capability `reliability-ir-drop`, Requirement "Grid solver"). A node's tile region is the union of its pieces, drawn with that node's stored drop. Floating nodes have no value and are not drawn.

**Branch currents** (Q-RELIABILITY-41). `ir.current` SHALL show the magnitude of each resistor's current in `irdrop-branches.csv`, or of its series at the time cursor. A resistor with no stored current is not drawn. For a run that does not store its branch currents, the dataset SHALL have no regions and SHALL say that the run does not store them.

Each dataset SHALL carry its run id, its unit, its value range (min and max over the shown items), and the qualifier `estimated` or `approximate` when the run has one. These datasets SHALL be offered to plugins as read-only overlay data (capability `plugin-api`, Requirement "Overlays").

**One reader for 2D and 3D** (Q-RELIABILITY-27). The datasets SHALL be read from the run's stored files by one reader, whose values are copied from the files and never recomputed, and SHALL be handed to the 2D heat map and to the 3D view's field-overlay binding (capability `hefesto-3d-visualization`, Requirement "Parasitic and field overlays"). The 3D view SHALL bind the newest non-stale reliability run of the rendered cell (an IR run for "IR drop", an EM run for "Electromigration"), name the run in the legend, and, when there is none or the newest is stale, show a notice naming the reason instead of colouring.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-21, docs/decisions/product.md#P-4) (See Q-RELIABILITY-14, Q-RELIABILITY-27, Q-RELIABILITY-41.)

#### Scenario: Values come from the run
- **GIVEN** an IR run whose `irdrop-nodes.csv` lists node `VDD.n12` with drop 2.300000e-02
- **WHEN** the `ir.drop` overlay is shown and the user hovers over that node's tile
- **THEN** the readout SHALL show 23.0 mV

#### Scenario: Wire split between its two nodes
- **GIVEN** a horizontal metal1 wire resistor with rectangle (0, 0)–(10, 2) µm between node `VDD.n1` on the left (drop 10 mV) and node `VDD.n2` on the right (drop 14 mV)
- **WHEN** the `ir.drop` overlay is drawn
- **THEN** (0, 0)–(5, 2) SHALL be coloured for 10 mV and (5, 0)–(10, 2) for 14 mV

#### Scenario: Same values in 2D and 3D
- **GIVEN** a stored EM run of cell `core`, the newest and not stale
- **WHEN** the 3D view of `core` shows "Electromigration" with dataset `em.ratio` and the 2D heat map shows `em.ratio`
- **THEN** both SHALL show the same per-item values and the same range, and the 3D legend SHALL name the run

#### Scenario: Stale run in 3D
- **GIVEN** the newest IR run of `core` is stale because `core` was edited
- **WHEN** the 3D view selects "IR drop"
- **THEN** it SHALL show a notice naming the run and saying that it is stale, and SHALL not colour the solids

### Requirement: 2D heat map
The layout view SHALL draw a selected dataset as a filled color overlay over the geometry it refers to, above the layout layers and below selection highlights. The overlay SHALL use these color maps:
- **`ir.drop`, `ir.current`, `em.density`, `em.cut`:** a perceptually uniform sequential map that color-blind viewers can distinguish (viridis-like), linear over [0, max] by default, with an optional user-set range and an optional log scale.
- **`em.ratio`:** a fixed threshold map. Ratio ≤ r_warn is drawn in a neutral color; r_warn < ratio ≤ 1 in the `warning` color token; ratio > 1 in the `danger` color token (capability `hefesto-design-system`). Within each band, intensity rises with the ratio. Unchecked items are drawn hatched.

A legend SHALL show the unit, the range, the thresholds (budget for IR, r_warn and 1.0 for EM), and the run id. The opacity SHALL be adjustable from 0 to 100 %. The overlay SHALL hide items smaller than one pixel at the current zoom, and SHALL instead draw a marker at the worst item in each 8×8-pixel screen bin, so that violations stay visible when zoomed out. The overlay SHALL NOT change the layout, and SHALL NOT be saved in cells.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-21, docs/decisions/product.md#P-3)

#### Scenario: Violation visible when zoomed out
- **GIVEN** an EM run with one failing via of 0.2 µm × 0.2 µm in a 2 mm × 2 mm chip
- **WHEN** the whole chip is shown with `em.ratio` on
- **THEN** a marker in the `danger` color SHALL be drawn at the via's screen bin

#### Scenario: Overlay not saved
- **WHEN** a cell is saved while an IR overlay is shown
- **THEN** the saved file SHALL be byte-identical to one saved with the overlay off

### Requirement: 3D overlays
The 3D view SHALL show the same datasets as the "Parasitic and field overlays" of capability `hefesto-3d-visualization`:
- wire and node values color the extruded solids of their tiles
- cut values color the via solids

The legend, color map and thresholds SHALL match the 2D heat map. Picking a colored solid SHALL show the same readout as in 2D, and SHALL select the matching item in the violation browser.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-21, docs/decisions/product.md#P-4)

#### Scenario: Via colored in 3D
- **GIVEN** the failing via1 of an EM run
- **WHEN** the 3D view shows `em.ratio`
- **THEN** the via1 solid SHALL be drawn in the `danger` color, and picking it SHALL show ratio 1.25 and rule `JMAXVIA1`

### Requirement: Time scrubbing
For a dynamic IR run, and for an EM run from a transient job, the overlays SHALL support a time cursor:
- **IR datasets.** Moving the cursor SHALL show the node drops and branch currents at that time, interpolated linearly between stored samples.
  For a run that does not store its series (capability `reliability-ir-drop`, Requirement "Reliability run storage"), the overlays SHALL keep the maximum over the window at every cursor position, and the view SHALL be able to tell that they do not follow the cursor.
- **EM datasets.** These are window statistics and stay fixed, except that `ir.current` follows the cursor.

The cursor SHALL be shared with the waveform viewer of capability `simulation-ui-and-crossprobe` when that viewer shows the same job. A "worst time" control SHALL move the cursor to the time of the maximum drop.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-21, docs/decisions/product.md#P-7)

#### Scenario: Values at the cursor
- **GIVEN** a dynamic IR run that stores a node's drop as 1 mV at 0 ns and 2 mV at 1 ns
- **WHEN** the cursor is at 0.5 ns
- **THEN** the `ir.drop` overlay SHALL show 1.5 mV for that node

#### Scenario: Jump to worst time
- **GIVEN** a dynamic IR run whose maximum drop occurs at 4.2 ns
- **WHEN** the user chooses "worst time"
- **THEN** the cursor SHALL move to 4.2 ns in both the overlay and the waveform viewer

### Requirement: Violation browser
Hefesto SHALL provide a violation browser panel for the selected run. It SHALL list:
- for EM runs, the grouped violations and warnings (capability `reliability-em-check`, Requirement "Violation grouping and diagnostics")
- for IR runs, the devices over budget

The columns SHALL include:
- status
- net
- layer or device
- metric
- value
- limit or budget
- ratio
- location
- rule id

The browser SHALL:
- sort by any column, defaulting to the report order
- filter by net, layer, status and metric
- step to the next and previous violation, with keys on desktop and buttons on iPadOS
- show summary counts per status and per net

Selecting a row SHALL zoom the active layout view to the row's box, with a 10 % margin. It SHALL also highlight the row's items in 2D and 3D. The browser SHALL read only the stored run files, and SHALL show `stale` when the run is stale.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-21)

#### Scenario: Select violation
- **WHEN** the user taps the top violation in the browser on iPad
- **THEN** the layout view SHALL zoom to its box, and its items SHALL be highlighted

### Requirement: Review notes
In the violation browser, the user SHALL be able to mark a violation `reviewed`, with a free-text comment. Notes SHALL be stored in `reliability/<run-id>/review.json` as `[{key, status, comment, author, time}]`. The key is (net, layer, rule id, box rounded to 0.01 µm), so that notes carry over to a later run of the same cell when the key matches. Review notes SHALL NOT change the run's results. A note is not a sign-off waiver: waivers belong to the checklist of capability `tapeout-signoff-checklist`.

The `author` SHALL be the value of the setting `reliability.review-author` in the user's own preferences, without surrounding spaces, and an empty string when it is not set. The setting is empty by default. Only the user preferences layer (capability `hefesto-settings`, Requirement "Layered settings resolution") counts: a value from a PDK, a project, the command line or the session SHALL be ignored, so that nobody else can choose the name. Hefesto SHALL NOT fill the author from the operating-system account name, the git identity, an e-mail address or any other source (Q-RELIABILITY-24, Q-RELIABILITY-42). A value of more than 256 bytes, or with a control character, SHALL count as not set. `time` is UTC in ISO 8601.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-21, docs/decisions/product.md#P-15) (See Q-RELIABILITY-24, Q-RELIABILITY-42.)

#### Scenario: Note carried to a new run
- **GIVEN** a reviewed violation on VDD metal1, rule JMAXM1, with box (10.00, 5.00)–(12.00, 5.40)
- **WHEN** a new EM run reports a violation with the same key
- **THEN** the browser SHALL show the earlier note, marked as from the previous run

#### Scenario: No display name
- **GIVEN** user preferences without `reliability.review-author`
- **WHEN** the user marks a violation `reviewed`
- **THEN** the stored note SHALL have `"author": ""`

#### Scenario: Author set by a project
- **GIVEN** a project file that sets `reliability.review-author` to `Somebody`, and user preferences without it
- **WHEN** the user marks a violation `reviewed`
- **THEN** the stored note SHALL have `"author": ""`

### Requirement: Cross-probing
Hefesto SHALL provide these cross-probes:
- **Violation to waveform.** From an EM item or violation, show the item's branch-current trace in the waveform viewer for the run's job: the I = (V(a) − V(b)) / R series for `cosim`, or the stored redistributed or IR series otherwise (`em-series.csv` of the EM run, or `irdrop-series.csv` of the IR run that it names in `irRun`; the constant current of `irdrop-branches.csv` for a static IR run). The IR run's currents SHALL be used only when its staleness record has the same cells, extract style, setup file and job as the EM run's, because the items are otherwise not the same resistors. Mark the window, the value and the limit as horizontal lines.
- **Violation to schematic.** When the net is mapped to a schematic net through the net-name map (capability `simulation-netlist-preparation`), highlight that schematic net. For a device-level IR violation, select the schematic instance.
- **Layout to results.** Selecting a net or a device in the layout SHALL list its EM items and its IR drop in the browser, filtered to that selection.
- **Diagnostics.** Every reliability diagnostic SHALL navigate like other diagnostics (capability `hefesto-diagnostics`).

A cross-probe target that cannot be resolved SHALL show `No <target> for <item>`, followed by `: <reason>` when there is a reason to give (`No current trace for VDD/R17: run <run-id> does not store it`), and SHALL change nothing.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-21, docs/decisions/product.md#P-7, docs/decisions/product.md#P-12)

#### Scenario: Show current waveform
- **GIVEN** an EM violation on resistor `R17` of net VDD from a `cosim` run
- **WHEN** the user chooses "show current"
- **THEN** the waveform viewer SHALL add the trace (V(a) − V(b)) / R for R17, with lines at the avg value and the limit

#### Scenario: Show current of a supply item
- **GIVEN** an EM run whose VDD currents came from a dynamic IR run that stores its series
- **WHEN** the user chooses "show current" on an item of VDD
- **THEN** the trace SHALL be that item's series of the IR run

#### Scenario: No schematic
- **GIVEN** a cell with no associated schematic
- **WHEN** the user chooses "show in schematic" for a violation
- **THEN** the message `No schematic net for VDD` SHALL appear, and nothing else SHALL change

### Requirement: Touch and platform parity
All reliability views SHALL be available on Linux, macOS and iPadOS:
- **iPadOS:** a tap on a colored item shows its readout, and a long press opens its cross-probe menu.
- **Desktop:** the same actions are on hover and the context menu.

Image export of the current heat map (PNG, at the view's resolution or a chosen size) SHALL go through the view export of capability `hefesto-rendering` (requirement "View export to SVG and PNG"), and SHALL include the legend.

Compatibility: native

(Hefesto decisions: docs/decisions/product.md#P-21, docs/decisions/product.md#P-13, docs/decisions/audit/DECISIONS.md#D-37)

#### Scenario: Long press on iPad
- **WHEN** the user long-presses a red via in the 2D heat map on iPad
- **THEN** a menu SHALL offer "Show current", "Show in schematic", "Open in browser" and "Show in 3D"

### Requirement: Desktop reliability entry points
On Linux and macOS, Hefesto SHALL provide a top-level "Reliability" menu with the items "IR Drop…", "EM Check…", "EM Rules…", "Runs", "Violation Browser" and "Heat Map" (a submenu with the five datasets of Requirement "Overlay datasets" and "Off"). The dialogs, the runs list and the violation browser SHALL open in a reliability window, as the LVS and digital-flow windows do. "IR Drop…" and "EM Check…" SHALL be prefilled from the cell's setup file and SHALL run the `irdrop` and `emcheck` commands. The 3D tab's "IR drop" and "Electromigration" overlay entries SHALL be enabled exactly when Requirement "Overlay datasets" binds a run for them (Q-RELIABILITY-23). The iPadOS screens follow in M14, on the same view models.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-21) (See Q-RELIABILITY-23.)

#### Scenario: Heat map from the menu
- **GIVEN** a completed EM run of the edit cell
- **WHEN** the user chooses Reliability > Heat Map > `em.ratio`
- **THEN** the 2D heat map SHALL show `em.ratio` of that run, with its legend naming the run id

#### Scenario: No run yet
- **GIVEN** a cell with no reliability run
- **WHEN** the user opens Reliability > Heat Map
- **THEN** the dataset items SHALL be disabled, and "IR Drop…" and "EM Check…" SHALL be enabled
