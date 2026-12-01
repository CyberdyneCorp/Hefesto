# Hefesto 3D Visualization

## Purpose
Defines Hefesto's 3D view of a layout's process stack. The baseline is parity with Magic's 3D window (capability `view-3d`). Beyond that, Hefesto adds interactive inspection, glTF/STL export, and overlays of extracted parasitics and fields. All 3D drawing goes through the rendering interface of capability `hefesto-rendering`. On the desktop, the 3D view is a Raven viewport.

## Requirements

### Requirement: Magic 3D view parity
The 3D view SHALL provide all behavior of capability `view-3d`, including:
- layer heights and thicknesses from the tech file (cifoutput `render` statements and extract `height` values)
- the CIF-layer and magic-layer views
- the `view-3d` command set, its defaults and its view parameters

Compatibility: behavioral

(Hefesto decision: docs/decisions/product.md#P-4)

#### Scenario: Same stack as Magic
- **GIVEN** a tech file with `render` statements for metal1 (height 1.0, thickness 0.5)
- **WHEN** the 3D view is opened on a layout with metal1
- **THEN** metal1 SHALL be drawn as a solid from z = 1.0 to z = 1.5 in tech units, as in Magic

### Requirement: Mesh generation from layout
The 3D model SHALL be built from the generated mask geometry (capability `mask-output-operators`) or from magic layers, as selected by the user. For each layer, the polygons SHALL be extruded between that layer's height and height + thickness. Contact and via cuts SHALL be drawn with their technology height and thickness, as in Magic; a view option, off by default, SHALL draw them as vertical solids spanning the layers they connect, from the top of the lowest connected layer to the bottom of the highest, the layers being found from the contact's residues (capability `tech-contacts-and-stacking`); a contact whose residues leave no gap (the lowest connected layer's top is not below the highest one's bottom) SHALL keep its own technology height and thickness under the option (decision M1, approved 2026-11-22). Generating the model SHALL be incremental and run in the background. It SHALL cover either the whole cell or the box region.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-4)

#### Scenario: Region model
- **WHEN** a user opens the 3D view with a box covering a single transistor
- **THEN** only the geometry inside the box (plus the configured halo) SHALL be meshed

#### Scenario: Spanning contacts and vias
- **GIVEN** a via between metal1 and metal2
- **WHEN** the view is drawn with default options
- **THEN** the via SHALL be drawn with its own technology height and thickness
- **WHEN** the option to span connected layers is turned on
- **THEN** the via SHALL be drawn from the top of metal1 to the bottom of metal2

#### Scenario: Spanning a contact whose residues leave no gap
- **GIVEN** a via between metal1 (from 1.0 to 1.5) and metal2 starting at 1.2, with its own height 1.2 and thickness 0.3
- **WHEN** the option to span connected layers is turned on
- **THEN** the via SHALL keep its own height 1.2 and thickness 0.3

### Requirement: Interactive 3D inspection
The 3D view SHALL support the following:
- **Camera:** orbit, pan, zoom and preset views (top, isometric, front, side), driven by mouse, trackpad, keyboard or touch gestures. The desktop 3D tab opens on the isometric preset seen from above, framed to the cell, and shows an x/y/z axis gizmo (view-3d "Viewing transform and shading", Q-MISC-84).
- **Cross-sections:** along an axis-aligned cut line or plane. Heights are in µm regardless of magic-compat (view-3d, Q-MISC-72); mask layers without a `render` height are reported, not given one. The section is read from the displayed 3D model (no re-flattening): for each visible layer, the intervals of the line it covers, in µm from the line's start, each drawn from the layer's height h to h + t in µm (a contact spanned by "Span connected layers" with its spanned values; a split-tile triangle with its own layer's values, in both magic-compat modes). Abutting or overlapping pieces of one layer are one interval. A line along a tile edge takes the material on its upper (or right) side, as a tile owns its bottom and left edges (decision B9). A split-tile triangle is reported at its own layer's µm height with magic-compat ON as well, although Magic's window draws it with its left type's height there (Q-MISC-79; decision B8). Layers the line crosses that have no physical height are left out and listed, with a warning naming them (`VIEW3D-STACK-001` in mask-layer mode, `VIEW3D-SECTION-002` in layout-layer mode). A cut line that is not axis-aligned, or has zero length, gives an empty section and the error `VIEW3D-SECTION-001`. The 3D view MAY show the section with a vertical clipping plane through the line: everything on the removed side is not drawn and cannot be picked; the faces the plane cuts are not capped (the inside of a cut prism is open). The desktop tab keeps the side away from the isometric viewer, y ≥ c for a horizontal line y = c and x ≥ c for a vertical line x = c, so the cut is seen from the default view (decision B4), and shows the A–A′ section panel in its side panel, under Inspect (decision B6).
- **Substrate slab:** the desktop 3D tab draws the board's substrate slab under the stack, with magic-compat ON and OFF (the board look, Q-MISC-84/85), on by default with a view toggle to hide it (decision B3, approved 2026-11-26): a box over the model's region whose top is the bottom of the lowest drawn layer and whose thickness is 0.2 of the drawn stack's height, in the neutral colour #2A2F37, shaded per face like the layers (decision B7). It is not layout: it cannot be picked (a click on it picks nothing), it is never exported and never in the face log, `see` and the visibility sets do not list it, and a flat stack (no height) has none. Windows opened by scripts or hefesto-cli draw no slab.
- **Layer visibility:** per-layer show, hide, isolate and transparency, acting on the same per-mode visibility sets as `see` (capability `view-3d`, Q-MISC-71).
- **Ghosted layers:** in the desktop 3D tab a non-conducting area layer is ghosted by default, with magic-compat ON and OFF (Q-MISC-85, approved 2026-11-24): drawn with alpha 0.2 (the transparency control's 20 % step) after the opaque faces, with no depth write and no pick id, so the material under it shows and a click picks that material. A layer of the layout-layer stack is non-conducting area when its tile type is not a contact type and lies on a plane that holds no residue of any contact type of the technology (the technology's `contact` section; a stacked contact counts with its full residue set); every other layer (diffusions, poly, local interconnect, metals, MiM caps, contacts and vias) is opaque. For sky130A this ghosts the dwell, well and comment planes; for gf180mcuD the dwell, well, poly and comment planes (gf180mcuD's `poly` plane holds only the non-conducting fill type `fillpoly`; poly itself is on the active plane). The user changes a layer with its transparency control (100 / 50 / 20 %); the value the user set is kept for the window across rebuilds, outside Magic's state, so `see` and the visibility sets are unaffected. In mask-layer mode the tab draws the mask-layer stack; a mask-layer stack has no planes and no layer of it is ghosted by default (decision B2, approved 2026-11-26; it replaces the phase-1 ghosting of layout layers in mask-layer mode). gf180mcuD's `poly` plane is ghosted by the class rule, and a technology with no contact type ghosts nothing (decisions A8 and A9, approved 2026-11-25).
- **Net highlighting:** highlight a selected net in 3D, using the connectivity of capability `layout-connectivity`. In mask-layer mode a selected layout net is drawn as an overlay of the net's layout geometry (x and y in the mesh's units), on top of the mask geometry and not pickable, with magic-compat ON and OFF; nets are not mapped onto the generated mask layers. The overlay is searched again only when the 2D selection, the drawn model or the rendered cell's layout changes, not on every redraw, and is bounded in both modes (crafted-input limit rule): at most 65,536 boxes are drawn, and the mesh status says when a net was cut there.
- **Picking:** selecting a solid SHALL select the corresponding layout material in the 2D view, and the reverse.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-4)

#### Scenario: Cross-section
- **WHEN** a user draws a cut line across an inverter and requests a cross-section
- **THEN** the view SHALL show the layer stack along that line, with correct heights and thicknesses

#### Scenario: Cross-section reports layers without a height
- **GIVEN** a model in mask-layer mode whose output style has a `render` height for MET1 and none for MET2
- **WHEN** a cut line crosses both
- **THEN** the section SHALL list MET1's interval with its µm height, leave MET2 out, list it among the layers without a height and warn `VIEW3D-STACK-001` naming MET2, with magic-compat ON and OFF

#### Scenario: Cut line that is not axis-aligned
- **WHEN** the user requests a cross-section along a diagonal line, or a line of zero length
- **THEN** the section SHALL be empty and the error `VIEW3D-SECTION-001` SHALL be reported

#### Scenario: Cross-section from the layout box
- **GIVEN** the desktop 3D tab with a box in the rendered cell
- **WHEN** the user presses Cross-section
- **THEN** the cut line SHALL be the box's long-axis centre line, the 3D view SHALL be clipped at it, and the A–A′ panel SHALL show each crossed layer from h to h + t in µm; in mask-layer mode the line SHALL be scaled to the mask-layer mesh's units and the panel's positions SHALL be µm along the line

#### Scenario: Clipping plane hides one side
- **GIVEN** the 3D view of an inverter with a cross-section's clipping plane at x = 35 keeping x ≥ 35
- **WHEN** the view is drawn and the user clicks a face left of the plane
- **THEN** nothing left of the plane SHALL be drawn, ghosted layers included, the click SHALL pick nothing there, and the layers behind an opened prism SHALL show through its uncapped cut, with magic-compat ON and OFF
- **WHEN** the desktop tab draws a cross-section along the horizontal line y = 20
- **THEN** its clipping plane SHALL keep y ≥ 20, the side away from the isometric viewer, with magic-compat ON and OFF (decision B4)

#### Scenario: Cross-section of a split tile and of a tile edge
- **GIVEN** a split tile whose left half is metal1 (h = 1.0) and whose right half is metal2 (h = 2.0), and a metal3 tile whose bottom edge lies on y = 5
- **WHEN** cut lines cross the split tile's right triangle and run along y = 5
- **THEN** the right triangle SHALL be reported at metal2's height with magic-compat ON and OFF (decision B8), and the line y = 5 SHALL cover metal3, the material above it (decision B9)

#### Scenario: Substrate slab under the stack
- **GIVEN** the desktop 3D tab on a cell, in the isometric preset
- **WHEN** the tab is drawn
- **THEN** a neutral slab SHALL lie under the lowest drawn layer over the model's region, shaded per face; a click on it SHALL pick nothing, the same picture SHALL be drawn with magic-compat ON and OFF, and a window opened by `specialopen wind3d` from a script SHALL draw no slab
- **WHEN** the tab opens a window, with no toggle changed
- **THEN** the slab SHALL be shown (on by default, decision B3), 0.2 of the drawn stack's height thick in #2A2F37 (decision B7), and absent for a flat stack

#### Scenario: Wells ghosted by default
- **GIVEN** the desktop 3D tab on a sky130A cell with an nwell over a pmos device
- **WHEN** the tab is drawn and the user clicks the nwell area over the device
- **THEN** the nwell is drawn with alpha 0.2, the pmos diffusion is visible through it, and the click picks the device's material below the nwell, with magic-compat ON and OFF (Q-MISC-85)

#### Scenario: User makes a ghosted layer opaque
- **GIVEN** the same cell with the nwell ghosted
- **WHEN** the user sets the nwell row's transparency to 100 %
- **THEN** the nwell is drawn opaque, writes depth and is picked by a click on it, and it stays opaque after the mesh is rebuilt; `see` output is unchanged (Q-MISC-85)

#### Scenario: Wells ghosted in mask-layer mode
- **GIVEN** the desktop 3D tab on a sky130A cell with an nwell, opened in mask-layer mode (an output style is current)
- **WHEN** the tab is drawn
- **THEN** the tab draws the mask layers of the current output style in mask units, with no "phase 2" notice, and no mask layer (the well's NWELL included) is ghosted by default, with magic-compat ON and OFF (Q-MISC-85 classifies layout layers only)

#### Scenario: Contact planes stay opaque
- **GIVEN** the desktop 3D tab on a gf180mcuD cell with nwell, pdiff, poly, pdc and metal1
- **WHEN** the tab is drawn
- **THEN** only the nwell is ghosted; pdiff, poly, pdc and metal1, whose planes hold contact residues or which are contacts, are opaque and pickable (Q-MISC-85)

#### Scenario: Net highlighted over mask-layer geometry
- **GIVEN** the desktop 3D tab in mask-layer mode on a cell with a net of metal1 and poly
- **WHEN** the user selects the net in the 2D view
- **THEN** the net's layout geometry SHALL be drawn as an overlay on top of the mask geometry, at the mesh's x/y units, and a click on the overlay SHALL pick the mask solid under it, not the overlay, with magic-compat ON and OFF

#### Scenario: Net overlay of a very large net
- **GIVEN** the desktop 3D tab in mask-layer mode and a 2D selection on a net of more than 65,536 tiles (a block's power net)
- **WHEN** the overlay is drawn and the camera is then orbited
- **THEN** the first 65,536 boxes of the net SHALL be drawn and the mesh status SHALL say the overlay was cut, the net SHALL be searched and its faces computed once, not on every frame or command, with magic-compat ON and OFF

#### Scenario: Touch orbit
- **GIVEN** an iPad
- **WHEN** the user drags with one finger in the 3D view
- **THEN** the camera SHALL orbit, and a two-finger pinch SHALL zoom

#### Scenario: A mask-layer pick selects nothing in 2D
- **GIVEN** the desktop 3D tab in mask-layer mode, with magic-compat ON or OFF
- **WHEN** the user clicks a mask-layer solid, which has no layout material to select
- **THEN** the solid SHALL be picked and named in the caption, the 2D selection SHALL be unchanged, and the caption SHALL NOT say "selected in 2D"

#### Scenario: A selection in another cell highlights nothing in 3D
- **GIVEN** a 3D view of cell `top` and a 2D selection whose root is another cell
- **WHEN** the 3D view draws the 2D selection's highlight
- **THEN** no instance SHALL be highlighted; the same paint selected in `top` SHALL highlight the instances over it

#### Scenario: An isolated net survives a rebuild
- **GIVEN** a picked target with "Isolate selected net" on
- **WHEN** an edit rebuilds the 3D model, so its instances take other ids
- **THEN** the highlighted instances SHALL be the net's instances in the new model

### Requirement: 3D export
Hefesto SHALL export the current 3D model:
- as glTF 2.0 (`.gltf` with `.bin`, or `.glb`), with one mesh node per layer and the layer names and display colors as material names and base colors
- as binary STL, either one file per layer or a single merged file, as the user chooses

Units SHALL be microns. Exported geometry SHALL equal the displayed model's geometry (layers, visibility, cut box, and contacts spanned when the window's "Span connected layers" option is on; the option is part of the window's state, decision B17, approved 2026-11-26) in physical microns (the desktop tab's synthetic substrate slab is not part of the model and is never exported), without the view's z exaggeration, unless a z scale is requested; the scale SHALL be recorded in the file, with the units (glTF `asset.extras`: `{"hefesto":{"units":"um","zscale":k}}`, k = 1 without a z scale; decision B13). Heights are in µm regardless of magic-compat (view-3d, Q-MISC-72); mask layers without a `render` height are reported, not given one.

Exported layers SHALL be the displayed model's visible layers (all layers with `-all`) that have geometry and a physical height; a layer type drawn in two display styles SHALL be exported once, as its last drawn entry, and entries whose style is neither solid nor stippled SHALL NOT be exported (decision B14). Without an open 3D window the command SHALL fail with `VIEW3D-EXPORT-001` and write nothing; there is no fallback to the edit cell (decision B12). The command's result SHALL be the list of files written (decision B15). With magic-compat OFF, the temporary mask layers (`templayer`), which are not masks, SHALL NOT be exported, with `-all` as well; with it ON they are exported like any drawn layer, as Magic draws every CIF layer. The `.gltf` form SHALL write its buffer to `<stem>.bin` beside the JSON when there is geometry; an export with no layer SHALL write the JSON only, with no buffer. Per-layer STL SHALL write one file per exported layer named `<stem>_<layer>.stl` in the directory of the given file, characters other than letters, digits and `_-.+` in the layer name replaced by `_`; two layers whose names would give the same file name ignoring case SHALL get distinct files, the later one suffixed `_2`, `_3`, ... before `.stl`; `-merged` SHALL write the given file. A GLB larger than 4 GiB or an STL with more than 4294967295 triangles (sizes these formats store in 32 bits) SHALL fail with `VIEW3D-EXPORT-005` and write nothing. glTF positions SHALL be relative to the model's lower-left corner, held as the root node's translation, with +Y up (layout x, height, −layout y); STL SHALL keep layout axes (z up) relative to the same corner. A mask-layer model (in mask units) SHALL be exported in µm like a layout-layer one.

glTF files SHALL be written with the cgltf writer (MIT; tinygltf, MIT, MAY replace it), on every platform (capability `hefesto-licensing`, requirement "Third-party libraries for cryptography, networking and data formats"; decision D-13). STL is written by Hefesto's own code.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-4)

#### Scenario: glTF export
- **WHEN** `export3d inv.glb` is run on a meshed cell
- **THEN** a valid glTF 2.0 binary SHALL be written, with one node per visible layer, in micron units

#### Scenario: Export without a 3D window
- **WHEN** `export3d out.glb` is run while no 3D window is open
- **THEN** the command SHALL fail with `VIEW3D-EXPORT-001` and write nothing, also when an edit cell is loaded

#### Scenario: Export of a spanned view keeps the span
- **GIVEN** a 3D window on a cell with a via between metal1 and metal2, with "Span connected layers" on
- **WHEN** `export3d x.glb` is run
- **THEN** the via SHALL be exported from the top of metal1 to the bottom of metal2 in µm, as it is displayed, with magic-compat ON and OFF; with the option off it SHALL be exported with its own technology height and thickness (decision B17)

#### Scenario: Per-layer STL
- **WHEN** `export3d inv.stl` is run on a cell with metal1 and metal2
- **THEN** `inv_metal1.stl` and `inv_metal2.stl` SHALL be written, no file SHALL be written for a visible layer without geometry, and the command SHALL return the two file names (decisions B10, B15)

#### Scenario: Per-layer STL names that differ only in case
- **GIVEN** exported layers `a/b` and `a_b`, or `MET1` and `met1`
- **WHEN** `export3d inv.stl` is run
- **THEN** `inv_a_b.stl` and `inv_a_b_2.stl` (`inv_MET1.stl` and `inv_met1_2.stl`) SHALL be written, so that no file replaces another on a case-insensitive file system

#### Scenario: A .gltf export with no layer
- **GIVEN** a 3D window whose layers are all hidden
- **WHEN** `export3d x.gltf` is run
- **THEN** only `x.gltf` SHALL be written, with no buffer, and no `x.bin`

#### Scenario: Temporary layers with -all, magic-compat OFF
- **GIVEN** mask-layer mode with an output style whose temporary layer has a `render` height, and magic-compat OFF
- **WHEN** `export3d x.glb -all` is run
- **THEN** the temporary layer SHALL NOT be exported

#### Scenario: Temporary layers with -all, magic-compat ON
- **GIVEN** the same window with magic-compat ON
- **WHEN** `export3d x.glb -all` is run
- **THEN** the temporary layer SHALL be exported, as it is drawn

#### Scenario: An export too large for its format
- **GIVEN** a model whose GLB would exceed 4 GiB, or whose STL would have more than 4294967295 triangles
- **WHEN** it is exported in that format
- **THEN** the command SHALL fail with `VIEW3D-EXPORT-005` and write nothing

#### Scenario: Export without the view's exaggeration
- **GIVEN** a metal1 layer of thickness 0.36 µm displayed with z scale 25
- **WHEN** the model is exported without a z scale
- **THEN** the exported metal1 solid SHALL be 0.36 µm thick
- **WHEN** it is exported with a z scale of 4
- **THEN** the solid SHALL be 1.44 µm thick and the scale 4 SHALL be recorded in `asset.extras`

### Requirement: Parasitic and field overlays
The 3D view SHALL display extraction results as overlays:
- node capacitance as a color map on net geometry
- coupling capacitance as markers between coupled nets, filtered by a threshold
- resistance networks from the `extresist-*` capabilities, as edges with resistance values

When current or voltage data are available from an imported simulation result, the view SHALL display a current-density color map. The IR-drop and electromigration datasets, their color maps and thresholds are owned by capability `reliability-visualization`. Each overlay SHALL show its legend, units and value range. Values SHALL come directly from the extraction outputs and SHALL NOT be recomputed.

Each overlay is a dataset of values keyed by net, node or element, with a title, a unit and the range of the shown values. Node and coupling capacitance are read from the rendered cell's `.ext` data (capability `extract-file-format`) and drawn on the net's geometry. The capacitance heat map colours each net by its total capacitance: its capacitance to ground (the node's capacitance in the `.ext` data) plus every coupling capacitor the net is a terminal of, in fF, as read and not recomputed (Q-MISC-94, approved 2026-11-29). Coupling markers join two coupled nets and are shown for coupling capacitors at or above the threshold, in fF. Resistance networks are read from the `.res.ext` output (capability `extresist-output`) and drawn as edges between their `rnode` positions, labelled in ohms. Resistance-network edges and coupling markers SHALL be drawn on top of the geometry, with no depth test, so an edge under an upper layer stays visible (Q-MISC-95, approved 2026-11-29). Current-density and reliability datasets (capability `reliability-visualization`) are supplied through the same dataset interface and drawn with their own values, unit and range. The current-density overlay is bound to an imported simulation run of the rendered cell (capability `simulation-ui-and-crossprobe`, its data feed to 3D overlays): the last submitted finished run whose DUT is the rendered cell; a run of another cell, or of a deck that names no DUT cell (a raw, SPICE, schematic or imported deck, which has no net-name map), is never bound. Each `extresist` resistor edge of the rendered cell's `.res.ext` network shows the linear current density the feed gives for that resistor, in mA/µm, as given (Q-MISC-115, approved 2026-11-30); an edge for which the feed gives no finite density is drawn in the no-data colour; an edge whose `rnode` positions are unknown is not drawn; both are counted in the overlay notice, and no density is computed from the current. A resistor edge SHALL cover the conducting geometry of the resistor's net (as found by `connect` from the net's `.ext` node, or from an `rnode` whose layer is a tile type) inside the bounding box of its two `rnode` positions, each piece at its own layer's heights, not the whole box over the full layer stack (Q-MISC-119, approved 2026-11-30, the same in both `magic-compat` modes); when none of that net's geometry lies in the box, or the net cannot be found, the edge is drawn over the whole box and counted in the overlay notice. The overlay is coloured by the density's magnitude, its labels keeping the sign (Q-MISC-116, approved 2026-11-30). A transient run is shown at the last point of its plot scale unless a time is chosen; an operating-point run has no time (Q-MISC-117, approved 2026-11-30). When the feed fails, the overlay shows a notice naming the run in place of any earlier heat map (Q-MISC-118, approved 2026-11-30) and the 3D view keeps drawing; the warnings of the files read for it are reported as for the extraction overlays. Without an imported run, the current-density entry is disabled and names the missing run; the IR-drop and electromigration entries likewise, without their datasets. The legend SHALL show the overlay's title, unit, the minimum and maximum of the shown values, its ticks and the colour ramp; an overlay with no values shows no range. The legend's colour at a value SHALL be the colour the overlay draws that value with: coupling markers are coloured by the capacitance's magnitude |C| over the range of |C| (their label keeps the signed value), and the em.ratio dataset's legend shows its threshold bands with a hard step at each threshold inside the range. Overlay geometry SHALL sit at the heights of the drawn layers in the units the window draws them in: in mask-layer mode with `magic-compat` ON, where the drawn mask heights are the `render` values in µm, the layout heights of the overlay are converted to µm; with it OFF, and in layout-layer mode, they are in internal units as the drawn heights are (the OFF case approved 2026-11-29, item F1 of docs/decisions/m10-3d-decision-table.md "Round 8"). When the rendered cell has no readable `.ext` file, the overlay entry SHALL be disabled or SHALL show a notice naming the missing file, and nothing else in the view changes.

Overlays behave the same in both `magic-compat` settings: Magic has no 3D overlays, so there is no Magic behaviour to copy.

Input limits, in both `magic-compat` settings (standing crafted-input rule of 2026-11-25; E1-E7, approved 2026-11-28, docs/decisions/m10-3d-decision-table.md "Round 7"):

| Limit | Value | When reached |
|---|---|---|
| E1 `.ext` files read for an overlay | the `extflat::ReadLimits` defaults (1 GiB per file, 16 MiB per logical line, and its other caps) | the overlay load fails with a notice; the 3D view keeps drawing |
| E2 `.res.ext` file read for an overlay | 256 MiB per file, 16 MiB per line, 2^22 (4,194,304) records and 2^25 (33,554,432) tokens, the records and tokens counted as the reader parses, which stops at the first record or token past a cap (comment lines are not tokens) | the overlay load fails with a notice; the 3D view keeps drawing |
| E3 values per overlay dataset | 2^22 (4,194,304) | further values are dropped, with a notice |
| E4 drawn overlay items per scene | 2^20 (1,048,576) coloured prisms; 2^20 edges plus coupling markers; 2^24 tile visits for the per-net geometry search | the overlay is cut, with a status note in the legend or notice |
| E5 legend ticks | clamped to 2..11 | the tick count is clamped |
| E6 renderer overlay instances per frame | 2^20 heat prisms; 2^20 edges | the rest is not drawn; the renderer reports the truncation |
| E7 edge value labels per frame | 256 placed, largest absolute value first, chosen from the 1,024 edges of largest absolute value | further labels are not placed or measured; every edge is still drawn |

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-4)

#### Scenario: Capacitance heat map
- **GIVEN** a cell extracted with coupling capacitance enabled
- **WHEN** the capacitance overlay is enabled
- **THEN** each net SHALL be colored by its total capacitance from the `.ext` data, with a legend in fF

#### Scenario: Capacitance total includes couplings
- **GIVEN** a cell whose `.ext` data gives a net a capacitance to ground of 2 fF and two coupling capacitors of 1 fF and 0.5 fF to other nets
- **WHEN** the capacitance overlay is enabled, with `magic-compat` ON and with it OFF
- **THEN** the net SHALL be coloured and read out as 3.5 fF in both settings

#### Scenario: Overlay legend shows units and range
- **GIVEN** an overlay dataset whose shown values range from 0.5 to 12 fF
- **WHEN** the overlay is enabled
- **THEN** the legend SHALL show the overlay's title, the unit fF, the minimum 0.5 and the maximum 12, between 2 and 11 ticks, and the colour ramp

#### Scenario: Coupling markers filtered by threshold
- **GIVEN** a cell whose `.ext` data has coupling capacitors of 0.05 fF and 0.2 fF between two pairs of nets
- **WHEN** the coupling overlay is enabled with a threshold of 0.1 fF
- **THEN** a marker SHALL join the two nets of the 0.2 fF capacitor
- **AND** no marker SHALL be drawn for the 0.05 fF capacitor

#### Scenario: Resistance network edges with values
- **GIVEN** a cell with a `.res.ext` network for a net
- **WHEN** the resistance overlay is enabled
- **THEN** every `resist` edge of the network SHALL be drawn between the positions of its two `rnode` records
- **AND** each edge SHALL be labelled with its resistance in ohms

#### Scenario: Edges and markers drawn on top
- **GIVEN** a `.res.ext` network whose resistance edge lies under a metal layer drawn above it
- **WHEN** the resistance overlay is enabled and the view is the top view, with `magic-compat` ON and with it OFF
- **THEN** the edge SHALL be visible over the metal layer in both settings

#### Scenario: Field dataset shown unrecomputed
- **GIVEN** a current-density or reliability dataset supplied through the overlay binding interface, with its values, unit and range
- **WHEN** the overlay is enabled
- **THEN** the view SHALL draw the dataset's own values with its unit and range
- **AND** no value SHALL be recomputed

#### Scenario: Current density from a simulation result
- **GIVEN** a small cell's `.res.ext` network and an imported simulation run whose feed gives a linear current density for each of the network's resistors
- **WHEN** the current-density overlay is enabled
- **THEN** each resistor edge SHALL show its own value in mA/µm, with the legend, the unit and the range
- **AND** no value SHALL be recomputed
- **AND** the legend SHALL name the run (and its qualifier when the source gives one)

#### Scenario: Current-density edge on its own net's geometry
- **GIVEN** a resistor edge whose two `rnode` positions span a diagonal or L-shaped box that also holds geometry of other nets, and the rendered cell's `.ext` node of the resistor's net
- **WHEN** the current-density overlay is enabled, with `magic-compat` ON or OFF
- **THEN** the edge's prisms SHALL cover only the resistor's net's geometry inside the box, each at its own layer's heights
- **AND** no prism of the edge SHALL cover the other nets' geometry in the box
- **WHEN** no geometry of the resistor's net lies in the box, or the net cannot be found
- **THEN** the edge SHALL be drawn over the whole box and counted in the overlay notice

#### Scenario: Current density without feed data
- **GIVEN** an imported simulation run whose feed gives no density for one resistor of the network
- **WHEN** the current-density overlay is enabled
- **THEN** that resistor's edge SHALL be drawn in the no-data colour and counted in the overlay notice
- **WHEN** the feed gives a density for a resistor whose `rnode` positions are unknown
- **THEN** that resistor's edge SHALL NOT be drawn and SHALL be counted in the overlay notice
- **WHEN** the feed fails for the run
- **THEN** the overlay SHALL show a notice naming the run
- **AND** the 3D view SHALL keep drawing

#### Scenario: Simulation run of another cell
- **GIVEN** a finished simulation run whose DUT is cell A
- **WHEN** cell B is rendered and the overlay dropdown is opened
- **THEN** the current-density entry SHALL NOT be bound to that run

#### Scenario: Simulation run that names no cell
- **GIVEN** a finished layout run of cell A, then a finished run of a SPICE-source testbench (no DUT cell)
- **WHEN** cell A is rendered and the overlay dropdown is opened
- **THEN** the current-density entry SHALL be bound to the layout run of cell A, never to the SPICE-source run

#### Scenario: Field overlays without a simulation run
- **GIVEN** a rendered cell with no imported simulation run
- **WHEN** the overlay dropdown is opened
- **THEN** the current-density entry SHALL be disabled, naming the missing run

#### Scenario: Overlay without extraction data
- **GIVEN** a rendered cell with no readable `.ext` file
- **WHEN** the overlay dropdown is opened
- **THEN** the extraction overlays SHALL be disabled, or selecting one SHALL show a notice naming the missing file
- **AND** nothing else in the view SHALL change

#### Scenario: Overlay heat map in mask-layer mode
- **GIVEN** a technology whose output style gives a mask layer `render` heights equal to its tile type's extract heights, and a 3D window in mask-layer mode
- **WHEN** the capacitance overlay is enabled with `magic-compat` ON, and again with it OFF
- **THEN** each prism SHALL span the drawn mask layer's heights: in µm with `magic-compat` ON, in internal units with it OFF

#### Scenario: Legend colours match the drawn colours
- **GIVEN** an em.ratio dataset whose ratios range from 0 to 0.5, and a coupling dataset with a capacitor of -5 fF and one of 1 fF
- **WHEN** each overlay is enabled
- **THEN** the em.ratio legend SHALL show only the neutral band colour, as every prism is drawn
- **AND** the -5 fF marker SHALL take the colour of the largest magnitude, labelled "-5.00 fF"

#### Scenario: Overlay input caps
- **GIVEN** a crafted `.ext` or `.res.ext` file, or a dataset, beyond a limit of E1-E4 (a `.res.ext` with more records or tokens than E2 allows is refused before its records are built)
- **WHEN** it is loaded for an overlay, with `magic-compat` ON and with it OFF
- **THEN** the overlay SHALL be cut or rejected with a notice
- **AND** the program SHALL not crash or hang, and the 3D view SHALL keep drawing
