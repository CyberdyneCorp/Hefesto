## MODIFIED Requirements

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

Each dataset SHALL carry its run id, its unit, its value range (min and max over the shown items), and the qualifier `estimated` or `approximate` when the run has one. These datasets SHALL be offered to plugins as read-only overlay data (capability `plugin-api`, Requirement "Overlays").

**One reader for 2D and 3D** (Q-RELIABILITY-27). The datasets SHALL be read from the run's stored files by one reader, whose values are copied from the files and never recomputed, and SHALL be handed to the 2D heat map and to the 3D view's field-overlay binding (capability `hefesto-3d-visualization`, Requirement "Parasitic and field overlays"). The 3D view SHALL bind the newest non-stale reliability run of the rendered cell (an IR run for "IR drop", an EM run for "Electromigration"), name the run in the legend, and, when there is none or the newest is stale, show a notice naming the reason instead of colouring.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-21, docs/decisions/product.md#P-4) (See Q-RELIABILITY-14, Q-RELIABILITY-27.)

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

### Requirement: Review notes
In the violation browser, the user SHALL be able to mark a violation `reviewed`, with a free-text comment. Notes SHALL be stored in `reliability/<run-id>/review.json` as `[{key, status, comment, author, time}]`. The key is (net, layer, rule id, box rounded to 0.01 µm), so that notes carry over to a later run of the same cell when the key matches. Review notes SHALL NOT change the run's results. A note is not a sign-off waiver: waivers belong to the checklist of capability `tapeout-signoff-checklist`.

The `author` SHALL be the display name from user settings, and an empty string when none is set. Hefesto SHALL NOT fill it from the operating-system account name or any e-mail address (Q-RELIABILITY-24). `time` is UTC in ISO 8601.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-21, docs/decisions/product.md#P-15) (See Q-RELIABILITY-24.)

#### Scenario: Note carried to a new run
- **GIVEN** a reviewed violation on VDD metal1, rule JMAXM1, with box (10.00, 5.00)–(12.00, 5.40)
- **WHEN** a new EM run reports a violation with the same key
- **THEN** the browser SHALL show the earlier note, marked as from the previous run

#### Scenario: No display name
- **GIVEN** user settings with no display name
- **WHEN** the user marks a violation `reviewed`
- **THEN** the stored note SHALL have `"author": ""`

## ADDED Requirements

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
