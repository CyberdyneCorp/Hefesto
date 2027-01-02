# Tapeout Fill and Density

## Purpose
Defines how Hefesto generates metal, poly and diffusion fill and checks layout density before tapeout:
- per-PDK fill recipes
- density windows and limits
- the reports

Where the open PDKs ship a Magic-based fill or density flow, Hefesto reproduces it exactly. This applies to sky130 (`generate_fill.py`, `check_density.py`) and to the gf180mcu `metfill` output style. Where a PDK or shuttle defines fill or density only as KLayout scripts, Hefesto implements the rule natively and checks itself against the rule values. This applies to IHP sg13g2 and to the gf180mcu LibreLane/wafer.space flow. It does not claim byte equality there (decision P-18; see Q-TAPEOUT-1, Q-TAPEOUT-7, Q-TAPEOUT-8).

Mask operators (`slots`, `grow`, `shrink`, `and-not`, `bbox`) are capability `mask-output-operators`. Output styles and variants are capability `mask-output-styles`. Flattening is capability `cmd-hierarchy`. GDS output is capability `gds-write`. Coverage measurement (`cif coverage`) is capability `cif-format-io`. The sign-off use of density results is capability `tapeout-signoff-checklist`.

Reference sources (read-only, never executed):
- open_pdks `RTimothyEdwards/open_pdks` @ `c6df28c1fccb05c286aa0a15e9c4c7dcd8502607` (`open_pdks ref:`)
- IHP-Open-PDK @ `5e6d592e4002946a4616f798c357f0f3c06cf3b6` (`IHP ref:`)
- mpw_precheck `efabless/mpw_precheck` @ `0941bdc1b62b5c3f99c8683bd11199d330af2ef3` (`mpw_precheck ref:`)
- LibreLane @ `8494d4fea0ddd9bee12ea5e42a38b59438c2b128` (`librelane ref:`)

## Requirements

### Requirement: Fill recipe registry
Hefesto SHALL select fill generation through a per-PDK fill recipe. A fill recipe is data, shipped in the PDK pack or in Hefesto's PDK profile. It SHALL name:
- the recipe kind: `magic-tiled-style` (a cifoutput style applied to flattened tiles), `magic-paint-style` (a cifoutput style whose layers are painted back as fill types), or `native` (a Hefesto algorithm with parameters)
- the technology file to load, where it differs from the project tech
- the style and variant
- the tile size and halo
- the fill layers and their output GDS layer/datatype
- the blockage layers

The built-in recipes SHALL be:

| PDK | kind | source |
|---|---|---|
| sky130A/B | `magic-tiled-style`, tech `<variant>-GDS.tech`, style `wafflefill(tiled)`, tile 700 µm, halo 1.6 µm | open_pdks `generate_fill.py` |
| gf180mcuA–D (default, `gf180mcu-native`) | `native`, filling every 100 µm window (100 µm step; Q-TAPEOUT-123) to the PDK density deck's global minimum of its layer: COMP 0.25 (DCF.1b), Poly2 0.14 (PL.8), Metal1–5 0.30 (M1.4–M5.4) (Q-TAPEOUT-77) | gf180mcu KLayout density deck (rules only; Q-TAPEOUT-7) |
| gf180mcuA–D (alternative, `gf180mcu-metfill`) | `magic-paint-style`, style `metfill`, metal fill layers only by default | open_pdks `gf180mcu-cifout.tech` (Q-TAPEOUT-6) |
| ihp-sg13g2, ihp-sg13cmos5l | `native` | IHP KLayout filler macros (rules only) |

The sky130 recipe SHALL accept two options:
- `clamp`: `reference` (default, the clamp of the reference script; Q-TAPEOUT-4) or `extent` (clamp to `xmax`/`ymax`; built-in recipe `sky130-fill-extent`)
- `gds_layers`: `x99` (default, the layers of the recipe's tech file) or `x28` (fill output remapped to 23/28, 28/28, 56/28, 36/28, 41/28, 34/28, 51/28 and 59/28 through the recipe's mapping table; Q-TAPEOUT-9). Shuttle profiles whose valid-layer list lacks x/99 set it.

A `gf180mcu-metfill` recipe SHALL generate `difffill` and `polyfill` only when its `layers` list names them, and SHALL then warn with `TAPEOUT-FILLGEN-010` (Q-TAPEOUT-6).

Hefesto SHALL NOT execute KLayout Ruby or Python fill scripts in-process.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15)

#### Scenario: Recipe lookup
- **WHEN** fill is requested for a project that pins sky130A
- **THEN** Hefesto SHALL use the `magic-tiled-style` recipe with style `wafflefill(tiled)` loaded from `sky130A-GDS.tech`

#### Scenario: gf180mcu default recipe
- **GIVEN** a project that pins gf180mcuD and names no recipe
- **WHEN** fill is requested
- **THEN** Hefesto SHALL use recipe `gf180mcu-native`, and `fillgen recipe list` SHALL also list `gf180mcu-metfill`

#### Scenario: sky130 fill remapped to x/28
- **GIVEN** the sky130A recipe with `gds_layers = "x28"`
- **WHEN** fill is written
- **THEN** met1 fill SHALL be on GDS layer 36/28 and no shape SHALL be on any x/99 layer

### Requirement: sky130 tiled fill generation
For a `magic-tiled-style` recipe, Hefesto SHALL produce the same fill geometry and the same fill cell structure as open_pdks `generate_fill.py`. Units are internal units with `scalegrid 1 2` and `snap internal`. `S` is the tile size (700 µm) converted to internal units.

1. Load the input GDS with `gds rescale false` and `gds drccheck no`. Load the top cell (named after the file stem) dereferenced.
2. The extent is the top cell's `FIXED_BBOX` property if present, otherwise its bounding box: `(xbase, ybase, xmax, ymax)`.
3. Compute `xtiles = ceil((xmax − xbase)/S)` and `ytiles = ceil((ymax − ybase)/S)`, using real division.
4. For `y` in `0..ytiles−1` (outer) and `x` in `0..xtiles−1` (inner):
   - `xlo = xbase + x·S`, `ylo = ybase + y·S`, `xhi = xlo + S`, `yhi = ylo + S`.
   - If `xhi > (xmax − xbase)` then `xhi = xmax − xbase`. Likewise for `yhi`. This compares an absolute coordinate with a width; see Q-TAPEOUT-4. Hefesto SHALL replicate it with the recipe option `clamp = "reference"` and SHALL warn with `TAPEOUT-FILLGEN-004` when `xbase ≠ 0` or `ybase ≠ 0`; with `clamp = "extent"` the clamp is to `xmax` and `ymax`.
   - Grow the box `(xlo,ylo,xhi,yhi)` by 1.6 µm on every side.
   - Flatten that area, without labels, into a new cell `<top>_fill_pattern_<x>_<y>`.
   - In that cell, set `GDS_FILE` to empty, erase `COMMENT`, and paint `COMMENT` over exactly `(xlo,ylo,xhi,yhi)`.
   - Write that cell's GDS with output style `wafflefill(tiled)` to `<top>_fill_pattern_<x>_<y>.gds`.
   - Delete the cell.
5. Create a cell `<top>_fill_pattern`. Place each tile `<top>_fill_pattern_<x>_<y>` at the origin, with identity transform. Each tile is a read-only abstract whose `FIXED_BBOX` is `(xlo ylo xhi yhi)` without clipping, and which carries `GDS_FILE` and `GDS_START 0` properties.
6. Write `<top>_fill_pattern.gds.gz` with hierarchical and array generation disabled and compression level 9. Write it into `gds/` if that directory exists next to the input, else into `../gds/` if that exists, else next to the input.

Hefesto SHALL also offer this flow on `.mag` input, as open_pdks `generate_fill_mag.py` does. The PDK's `.magicrc` is used instead of the `-GDS.tech` file: its technology, and its `scalegrid 1 2` before the steps above (without the GDS steps of step 1); its other steps (search paths, device scripts) do not reach the fill and are not run (Q-TAPEOUT-311). When the layout contains abstract views of vendor GDS, Hefesto SHALL warn that implant and thick-oxide layers may be missing (open_pdks documents this hazard). The intermediate scripts, the multi-process mode and the temporary files of the reference are host mechanics and are informative. Hefesto MAY process tiles in parallel, provided the output is identical.

Compatibility: exact

(open_pdks ref: sky130/custom/scripts/generate_fill.py:180-376, sky130/custom/scripts/generate_fill_mag.py:18-25)

#### Scenario: Tile count and names
- **GIVEN** top cell `chip`, with `FIXED_BBOX` 0 0 2920 µm 3520 µm
- **WHEN** sky130 fill is generated
- **THEN** there SHALL be 5 × 6 = 30 tiles named `chip_fill_pattern_0_0` … `chip_fill_pattern_4_5`, and the output SHALL be `chip_fill_pattern.gds.gz`, whose top structure `chip_fill_pattern` instances the 30 tiles at the origin

#### Scenario: Last tile clipped
- **GIVEN** the same extent
- **WHEN** tile x=4 is processed
- **THEN** its `COMMENT` box SHALL span x from 2800 µm to 2920 µm

### Requirement: sky130 wafflefill style semantics
The fill geometry of a `magic-tiled-style` recipe SHALL be the result of evaluating the PDK's `wafflefill` output style. Evaluation SHALL follow capabilities `mask-output-styles` and `mask-output-operators` exactly, on the flattened tile. In particular, Hefesto SHALL implement these behaviors of the style used by sky130:
- **topbox.** In variant `(tiled)`, `topbox` is the `COMMENT` layer shrunk by 1.5 µm. The keepout between adjacent tiles is therefore 3 µm. In variant `()`, `topbox` is `bbox top`.
- **Slots.** Every fill templayer starts from `topbox` and applies `slots` with the recipe's parameters. It then subtracts its obstruction layer with `and-not`, intersects with `topbox` again, and finally applies `shrink d` and `grow d`. This drops any fill piece narrower than 2·d.
- **Pass order.** Later passes are obstructed by earlier passes. For FOM/POLY the order is: FOM pass 1, POLY pass 1, FOM pass 2, POLY coarse, POLY medium, POLY fine, FOM coarse, FOM fine. LI and met1–met5 use coarse, medium, fine (and very fine) passes.
- **Layer mapping.** Fill is written to the GDS layer/datatype given by the style's `calma` statements. In `sky130A-GDS.tech` these are the alternate fill layers 65/99 (diff), 66/99 (poly), 67/99 (li1) and 68/99 to 72/99 (met1–met5). The older style in `sky130A.tech` writes 23/28, 28/28, 56/28, 36/28, 41/28, 34/28, 51/28 and 59/28. Hefesto SHALL use whichever the recipe's tech file defines. See Q-TAPEOUT-9.
- **LI obstruction.** LI fill SHALL be obstructed by `obsm1` as well, because sky130 has no LI fill-blockage layer.

Compatibility: exact

(open_pdks ref: sky130/magic/sky130gds.tech:904-1460, sky130/magic/sky130-cifout.tech:1217-1500)

#### Scenario: Narrow gap gets no fill
- **GIVEN** a tile whose only free met1 area is a 1.5 µm-wide channel between obstructions
- **WHEN** met1 fill is generated
- **THEN** no met1 fill SHALL be placed in that channel (verify against Magic)

### Requirement: gf180mcu metfill style
For a `magic-paint-style` recipe, Hefesto SHALL evaluate the named style over the top cell and paint each fill layer back into a fill cell as the corresponding fill type, as `cif paint LAYER TYPE CELL` does (capability `cif-format-io`). The gf180mcu `metfill` style (scalefactor 50 nm, gridlimit 5) SHALL be evaluated exactly:
- **Fill geometry.** `fill_geometry_off0`, `fill_geometry_off1` and `fill_geometry_off2` are `bbox top` followed by `slots 0 2000 1000 0 2000 1000 1000 <offset>`, with offsets 0, 660 and 1320. With `THICKMET3P0`, `fill_geometry_thick` uses `slots 0 6000 2000 0 6000 2000 3000 2000`.
- **Obstruction.** For each layer L, `obstruct_L` is `L ∪ fillL ∪ obsL ∪ pads`, followed by `grow 2010`, `shrink 500`, `grow 500`.
- **Fill layers.** Each is `fill_geometry_offK and-not <obstructions>`, followed by `shrink 995`, `grow 995`:

| layer | geometry | obstructions |
|---|---|---|
| difffill | off0 | none |
| polyfill | off1 | m1 |
| met1fill | off2 | poly, m1, m2 |
| met2fill | off0 | m1, m2 |
| met3fill | off1 | m2, m3 |
| met4fill | off2 | m3, m4 |
| met5fill | off0 | m4, m5 |
| mettpfill | off1 | m5, mtp |

The fill layers SHALL be conditioned on the metal-stack defines exactly as in the source. The `difffill` and `polyfill` obstructions as written look accidental. They SHALL be reproduced, and the fill SHALL be flagged by the DRC step (see Q-TAPEOUT-6).

Compatibility: exact

(open_pdks ref: gf180mcu/magic/gf180mcu-cifout.tech:729-904)

#### Scenario: Staggered metal fill
- **GIVEN** an empty 100 µm × 100 µm gf180mcuD top cell
- **WHEN** `metfill` is evaluated
- **THEN** met1fill SHALL be offset by 1320 scaled units relative to met2fill's grid origin, and met2fill SHALL equal the slot array of `fill_geometry_off0` (verify against Magic)

### Requirement: Native fill for KLayout-only PDKs
For `native` recipes, Hefesto SHALL generate rectangular fill shapes that satisfy every fill rule in the recipe:
- fill shape width and length bounds
- fill-to-fill spacing
- fill-to-drawn spacing per layer
- keepout from blockage layers (`*.nofill`, `NoFillerStack`, seal ring, `prBoundary` margin)
- per-window density targets

The algorithm SHALL work as follows:
1. Tile the chip into windows of the recipe's density window size.
2. Compute the free area per window, as the window minus the bloated drawn geometry and blockages.
3. Place fill cells on a fixed lattice anchored at the chip origin, so that the output is deterministic, until the window's density reaches the recipe target or no legal site remains.

The lattice SHALL be defined per fill layer in the recipe by a square cell size and a pitch (the cell size plus the fill-to-fill spacing), with values taken from the PDK's fill rules and filler macro defaults, each carrying a source trace (Q-TAPEOUT-52). Sites SHALL be visited row-major, y then x, from the lattice origin. A site is legal when the cell, grown by the layer's fill-to-drawn spacing, misses every obstruction and every already placed fill cell's spacing zone. A window that cannot reach its minimum SHALL be reported with `TAPEOUT-FILLGEN-007`.

Fill SHALL go on the PDK's filler datatypes (for IHP, `<layer>.filler`, datatype 22 as in `Activ` 1/22). The result SHALL be checked against the PDK's density limits (see Requirement: Density rule sets). Hefesto SHALL NOT claim equality with IHP's KLayout filler scripts (see Q-TAPEOUT-8).

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15)

#### Scenario: IHP metal fill meets window minimum
- **GIVEN** an ihp-sg13g2 chip of 1000 µm × 1000 µm with 5% Metal2 drawn coverage
- **WHEN** native fill runs
- **THEN** every 800 µm × 800 µm density window SHALL reach Metal2 coverage (drawn plus filler) of at least 25% and at most 75% (IHP rules M2Fil.h and M2Fil.k), unless blockages prevent it, in which case the window SHALL be reported

### Requirement: Fill blockage and protected regions
Every recipe SHALL treat these as obstructions:
- the PDK's fill-blockage layers (sky130 `fillblock`, `obsm*`; gf180 `obs*`; IHP `*.nofill`)
- the seal ring cell area (capability `tapeout-seal-ring`)
- any region a shuttle profile reserves (capability `tapeout-shuttle-packages`)

Hefesto SHALL let the user paint fill-blockage on any layer in the editor. The user SHALL be able to mark a cell instance as "no fill over", which adds its bounding box to every fill layer's obstruction. The mark SHALL be stored as the parent cell's property `HEFESTO_NOFILL`, a space-separated list of use ids (Q-TAPEOUT-49): renaming a use SHALL update the list, and an id with no matching use SHALL be ignored and dropped on the next write. Hefesto SHALL never place fill that overlaps drawn geometry on the same mask layer.

The seal ring area SHALL be found through capability `tapeout-seal-ring` (Requirement: Seal ring recognition): its band, the ring's outer rectangle less its inner one, obstructs every fill layer, and the chip inside the ring is filled (Q-TAPEOUT-312). Shuttle-reserved regions SHALL be passed to fill by the caller as rectangles. A fill shape that the recipe's style or lattice made and that overlaps a "no fill over" instance, the seal ring band or a reserved region SHALL be left out whole, never clipped, so no fill piece smaller than the recipe's fill rules appears; touching is not overlap (Q-TAPEOUT-314).

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15)

#### Scenario: Seal ring band
- **GIVEN** a top cell whose seal ring tapeout-seal-ring recognises, with outer rectangle (0, 0, 100, 100) and inner rectangle (6, 6, 94, 94) in µm
- **WHEN** fill runs
- **THEN** the band (four rectangles between the two) SHALL obstruct every fill layer, and fill MAY be placed inside (6, 6, 94, 94)

#### Scenario: Fill shape across a protected edge
- **GIVEN** a "no fill over" instance whose box cuts through a 2 µm fill square of the sky130 style
- **WHEN** fill runs
- **THEN** that square SHALL be left out whole, and every fill shape outside the box SHALL be the reference's

#### Scenario: Analog block protected
- **GIVEN** an instance marked "no fill over"
- **WHEN** fill runs
- **THEN** no fill shape on any layer SHALL intersect that instance's bounding box

### Requirement: Fill output and regeneration
Generated fill SHALL be stored in a separate cell. For sky130 this is `<top>_fill_pattern`, as in the reference. Other PDKs use `<top>_fill`. The fill cell is instanced once in the top cell at the origin with identity transform. Fill SHALL never be merged into drawn cells. Regenerating fill SHALL replace the previous fill cell and its tiles atomically, within one undo group. Fill SHALL be stale whenever any drawn geometry in the top hierarchy changes after generation, as detected by Requirement: Fill staleness. The sign-off checklist SHALL report stale fill (capability `tapeout-signoff-checklist`). The fill cell SHALL be shown by default as a dimmed overlay that can be toggled.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15)

#### Scenario: Edit after fill
- **GIVEN** fill was generated
- **WHEN** a metal2 wire is added
- **THEN** the fill status SHALL become stale, and the checklist's fill item SHALL show "stale"

### Requirement: Window coverage measurement
The density of layer set L in window W SHALL be:

    D(L, W) = Σ area(tiles of generated layer L) / (area(W) · S²)

Here the tiles are generated by output style evaluation over the flattened contents of W (capability `cif-format-io`, `cif coverage`), and `S` is the style scale factor. Areas SHALL be summed as 64-bit integers. If `area(W) = 0` then `D = 0`. Non-Manhattan tiles count as their full rectangle with `magic-compat` ON (the default), as in Magic, and as half their rectangle with it OFF, summed exactly as twice the area in 64-bit integers and halved at the end (Q-MASK-325, resolution: compat). The result SHALL be rounded to single precision before use, as Magic returns a `float`. For sky130 the layer sets are those of output style `density`:
- `fom_all` = alldiff ∪ fomfill
- `poly_all`
- `li_all`
- `m1_all` … `m5_all`, each the drawn layer ∪ its fill layer

Compatibility: exact

(Magic ref: cif/CIFsee.c:425-530; open_pdks ref: sky130/magic/sky130-cifout.tech:1192-1215)

#### Scenario: Half-covered window
- **GIVEN** a 70 µm × 70 µm window whose `m1_all` covers 35 µm × 70 µm
- **WHEN** coverage is measured
- **THEN** D SHALL be 0.5

### Requirement: sky130 stepped density check
Hefesto SHALL reproduce open_pdks `check_density.py`. `T` is 70 µm in internal units.

1. The extent is `FIXED_BBOX` of the top cell, or else the box after `select top cell`.
2. `xtiles = ceil(W/T)` and `ytiles = ceil(H/T)`. When either is 0 (a zero-width or zero-height extent), Hefesto SHALL report the too-small failure of step 5 with `TAPEOUT-DENSITY-001` in both `magic-compat` modes, not the reference's `Failed to read XTILES or YTILES from output.` (Q-TAPEOUT-124).
3. `xfrac = 1 − (xtiles·T − W)/T` and `yfrac` likewise. A value of exactly 0.0 becomes 1.0.
4. For each tile, in row-major order (y outer, x inner), flatten the tile box without labels into cell `tile`. Measure D for FOM, POLY, LI1 and MET1 to MET5 over that cell's bounding box (see Q-TAPEOUT-5). Delete the cell.
5. If `xtiles < 10` or `ytiles < 10`, fail with `Layout is < 700um x 700um;  cannot run density checks.` (after step 4's tiles with `magic-compat` ON; before them with OFF, Q-TAPEOUT-247)
6. For each window origin `(x, y)`, with `0 ≤ x ≤ xtiles−10` and `0 ≤ y ≤ ytiles−10`:
   - `fx = xfrac` if `x = xtiles−10`, else 1. `fy` likewise.
   - `A = 81 + 9·fx + 9·fy + fx·fy`.
   - D_win = (Σ of the 9×9 full tiles + fx·Σ of column x+9, rows y..y+8 + fy·Σ of row y+9, columns x..x+8 + fx·fy·tile(x+9,y+9)) / A.
7. Global density: `A_g = (xtiles−1)(ytiles−1) + (ytiles−1)·xfrac + (xtiles−1)·yfrac + xfrac·yfrac`. The numerator is weighted the same way over all tiles.

Limits (strict `<` min, else strict `>` max):

| layer | min | max |
|---|---|---|
| FOM | 0.33 | 0.57 |
| POLY | none | none |
| LI1, MET1–MET4 | 0.35 | 0.60 |
| MET5 | 0.45 | 0.76 |

These are the bounds of the bundled rule set `sky130-checkdensity`. The check SHALL take its bounds from the rule set in use (the project's or PDK pack's definition of that id wins, Q-TAPEOUT-45): each layer uses the first `window`-scope rule and the first `global`-scope rule whose layer is its density layer (`fom_all`, `poly_all`, `li_all`, `m1_all` … `m5_all`). A layer with no blocking rule of a scope in that set is measured but not bounded in that scope. The error lines print the bound in use (`NN%`, or the shortest decimal form when the bound is not a whole percentage).

POLY is measured and reported but has no limit (see Q-TAPEOUT-16). The true-window value of Q-TAPEOUT-5 for a window that includes the fractional last row or column SHALL take both the covered area and the window area inside the extent (Q-TAPEOUT-75). The reference prints the local-interconnect layer as `LI` (`LI Density:`, `***Error:  LI Density < 35%`), not `LI1`; the exact output SHALL use `LI`.

Output SHALL be, in this order:
- `Stepped area density results (total tiles = N):` with N = (ytiles−9)(xtiles−9)
- `Side adjustment = %.3f` and `Top adjustment = %.3f`
- per layer, a header `<LAYER> Density:`, then `Tile (x, y):   %.3f` for every window, with x inner, and `***Error:  <LAYER> Density < NN%` or `> NN%` after a failing window
- `Whole-chip (global) density results:` and per layer `<LAYER> Density: %.3f`, with the same error lines

Compatibility: exact

(open_pdks ref: sky130/custom/scripts/check_density.py:180-275, sky130/custom/scripts/check_density.py:394-825)

#### Scenario: Exactly 700 µm square
- **GIVEN** a 700 µm × 700 µm layout where every 70 µm tile has MET1 coverage 0.5
- **WHEN** the density check runs
- **THEN** `total tiles = 1`, `Side adjustment = 1.000`, the single window SHALL report `Tile (0, 0):   0.500`, and no MET1 error SHALL be printed

#### Scenario: Fractional last column
- **GIVEN** a 735 µm × 700 µm layout
- **WHEN** the density check runs
- **THEN** xtiles SHALL be 11, xfrac SHALL be 0.500, window (1, 0) SHALL use A = 95.0, and the global A_g SHALL be 105.0

#### Scenario: Too small
- **GIVEN** a 500 µm × 900 µm layout
- **WHEN** the density check runs
- **THEN** it SHALL fail with `Layout is < 700um x 700um;  cannot run density checks.` With `magic-compat` ON it SHALL first measure every tile and write `<top>.check_density.log` with the per-tile coverage lines, `Magic exited with status 0` and then that line, as `check_density.py` prints them (no JSON or table report); with `magic-compat` OFF it SHALL fail before measuring and write nothing (Q-TAPEOUT-247)

#### Scenario: Zero-height extent
- **GIVEN** a top cell whose `FIXED_BBOX` is 800 µm wide and 0 µm high
- **WHEN** the density check runs, with `magic-compat` ON or OFF
- **THEN** it SHALL fail with `TAPEOUT-DENSITY-001` (too small), and SHALL NOT print `Failed to read XTILES or YTILES from output.`

#### Scenario: True-window value of a fractional column
- **GIVEN** a 735 µm × 700 µm layout whose last tile column carries met1 paint beyond the extent
- **WHEN** the density check runs
- **THEN** the true-window value of window (1, 0) SHALL count only the covered area inside the extent, divided by the window area inside the extent

#### Scenario: Bounds from the rule set in use
- **GIVEN** a project rule set `sky130-checkdensity` whose MET1 window and global rules have max 0.65, and a layout whose MET1 windows are all 0.62
- **WHEN** the density check runs
- **THEN** no MET1 error SHALL be printed, and a MET1 window above 0.65 SHALL print `***Error:  MET1 Density > 65%`

### Requirement: Density rule sets
Each PDK profile SHALL define density rules as data. Each rule has:
- id
- layer expression (drawn ∪ fill datatypes)
- scope: `global` over the chip boundary, `window` with a size and a step, or `region` for a deck rule that bounds no density (gf180mcu DCF.1a), which is listed with its trace but not measured natively and never blocks (Q-TAPEOUT-235)
- min and/or max (inclusive bounds; a violation is strictly outside), and optionally `exclusive` (default false): a value equal to a bound is then a violation too. It is set for the IHP window rules, whose deck selects failing windows with closed ranges (Q-TAPEOUT-341)
- the source deck rule name

The built-in rule sets SHALL include:

| PDK | rule | scope | bound |
|---|---|---|---|
| sky130 | check_density FOM/LI/MET (see above) | window 700 µm, step 70 µm, and global | as above |
| sky130 | li1/m1/m2/m3/m4 `.pd.1d` (precheck) | global over boundary 235/4 | density ≤ 0.60 (clear area ≥ 0.40) |
| sky130 | m5 `.pd.1d` (precheck) | global over boundary 235/4 | density ≤ 0.76 (clear area ≥ 0.24) |
| gf180mcu | COMP `comp.density` (precheck) | global over boundary | density ≤ 0.70 |
| ihp-sg13g2 | AFil.g / AFil.g1 | global | 0.35 ≤ Activ ≤ 0.55 |
| ihp-sg13g2 | AFil.g2 / AFil.g3 | window 800 µm, step 400 µm | 0.25 ≤ Activ ≤ 0.65 |
| ihp-sg13g2 | GFil.g | global | GatPoly ≥ 0.15 |
| ihp-sg13g2 | M1.j/k, Mn.j/k (n = 2..5) | global | 0.35 ≤ Mn ≤ 0.60 |
| ihp-sg13g2 | MnFil.h/k (n = 1..5) | window 800 µm, step 400 µm | 0.25 ≤ Mn + filler ≤ 0.75 |
| ihp-sg13g2 | TM1.c/d, TM2.c/d | global | 0.25 ≤ TMn ≤ 0.70 |
| ihp-sg13g2 | LBE.i | global | LBE ≤ 0.20 |
| ihp-sg13g2 | Slt.i_M1 … Slt.i_M5, Slt.i_TM1, Slt.i_TM2 | region | slit density ≥ 6 % per metal plate wider than 35 µm: listed, not measured natively (Q-TAPEOUT-248) |

A layer expression is style-layer names or GDS terms `L/D` joined by `+` and `-`, applied left to right. A GDS term SHALL measure the geometry the layout writes to that GDS layer: every non-temporary layer of the session's current output style whose GDS layer and datatype the term matches, generated flat over the boundary; a term that no style layer matches measures zero (Q-TAPEOUT-236). Global density SHALL use the merged area of the layer expression. Overlapping shapes are counted once. The sky130 KLayout precheck measures merged area as well (TAPEOUT-FILL-DEN-06; Q-TAPEOUT-76). Hefesto SHALL report the unmerged sum as an informational value when it differs, with `TAPEOUT-DENSITY-006` when it would change the verdict (see Q-TAPEOUT-10). The IHP window placement SHALL reproduce the deck's "backup" edge windows: an extra top row and an extra right column when the chip is not covered by whole steps. When only one whole window fits the chip in each direction and a backup window is added, the deck does not report the first, lower-left window, and the IHP rule sets SHALL leave it out too, with `magic-compat` ON or OFF; a chip of one window only SHALL be measured (Q-TAPEOUT-248). The gf180mcu PDK density deck has global rules only (DCF.1b COMP ≥ 0.25, DCF.1d COMP ≤ 0.70, PL.8 Poly2 ≥ 0.14, M1.4..M5.4 and MT.3 ≥ 0.30; TAPEOUT-FILL-DEN-10). They SHALL be added to the gf180mcu rule set with a trace per rule once folded in (see Q-TAPEOUT-7, Q-TAPEOUT-77).

Compatibility: behavioral

(mpw_precheck ref: checks/drc_checks/klayout/met_min_ca_density.lydrc:68-131, checks/drc_checks/klayout/gf180mcu_density.lydrc:17-31; IHP ref: ihp-sg13g2/libs.tech/klayout/tech/drc/rule_decks/density.drc:438-530, ihp-sg13g2/libs.tech/klayout/tech/drc/docs/precheck_rules.md:1-80)

#### Scenario: sky130 met2 over-density
- **GIVEN** a sky130 chip boundary of 1 mm² with merged met2 ∪ met2fill area of 0.62 mm²
- **WHEN** global density rules run
- **THEN** rule `m2.pd.1d` SHALL fail with density 0.620 > 0.600

#### Scenario: IHP edge window
- **GIVEN** an ihp-sg13g2 chip 1000 µm wide
- **WHEN** the 800/400 µm Activ window rules run
- **THEN** windows SHALL start at x = 0 and, because 800 + 0·400 < 1000, a right-edge backup column ending at x = 1000 SHALL also be evaluated

#### Scenario: IHP chip of one whole window
- **GIVEN** an ihp-sg13g2 chip of 1000 µm × 1000 µm
- **WHEN** the 800/400 µm window rules run
- **THEN** the windows at (200, 0), (0, 200) and (200, 200) µm SHALL be reported and the one at (0, 0) SHALL not, as the deck reports them; on an 800 µm × 800 µm chip the window at (0, 0) SHALL be reported (Q-TAPEOUT-248)

#### Scenario: Unmerged sum informational
- **GIVEN** a sky130 chip boundary of 1 mm² with merged met2 ∪ met2fill area 0.55 mm² and unmerged sum 0.65 mm²
- **WHEN** global density rules run
- **THEN** rule `m2.pd.1d` SHALL pass with density 0.550, and the report SHALL give the unmerged value 0.650 with `TAPEOUT-DENSITY-006`

#### Scenario: Region rule listed, not measured
- **GIVEN** the bundled gf180mcuD rule set
- **WHEN** density rules run
- **THEN** rule DCF.1a SHALL be listed with scope `region` and its deck trace, reported as "not measured" in the JSON, the table and a note, never as a pass, and SHALL NOT fail the report (Q-TAPEOUT-235, Q-TAPEOUT-248)

#### Scenario: Value at an exclusive bound
- **GIVEN** a native window rule with max 0.75 and a window whose density is exactly 0.75
- **WHEN** the rule runs
- **THEN** the window SHALL pass, and SHALL fail when the rule is `exclusive` (Q-TAPEOUT-341)

#### Scenario: GDS terms measure the written layers
- **GIVEN** a sky130 layout whose output style writes met2 as 69/20 and met2 fill as 41/28
- **WHEN** rule `m2.pd.1d` (`69/0-4,6-9,11-43,45-* + 41/28`) runs
- **THEN** it SHALL measure the merged met2 and met2 fill geometry the layout would write to those GDS layers (Q-TAPEOUT-236)

#### Scenario: Split tile across a window edge
- **GIVEN** a native window rule and a non-Manhattan shape whose triangle crosses the edge between two windows
- **WHEN** the rule runs
- **THEN** each window SHALL count exactly the part of the triangle inside it, not half of the triangle's bounding rectangle (Q-TAPEOUT-236)

### Requirement: Density boundary selection
The area for global density, and the region that windows tile, SHALL be chosen in this order:
1. the PDK profile's boundary layer in the top cell (sky130 `prBoundary` 235/4; IHP `prBoundary`, then `EdgeSeal` boundary; gf180mcu `PR_bndry` 0/0, then 235/4 (the Caravel precheck boundary; Q-TAPEOUT-122))
2. the top cell's `FIXED_BBOX`
3. the top cell's bounding box

The chosen source SHALL be stated in the report. When both IHP boundary layers exist and their areas differ, a warning SHALL be reported, and `prBoundary` SHALL be used.

Compatibility: behavioral

(IHP ref: ihp-sg13g2/libs.tech/klayout/tech/drc/rule_decks/density.drc:543-602)

#### Scenario: No boundary layer
- **GIVEN** a sky130 top cell with neither 235/4 nor `FIXED_BBOX`
- **WHEN** global density runs
- **THEN** the cell bounding box SHALL be used, and the report SHALL say so

#### Scenario: gf180mcu Caravel boundary
- **GIVEN** a gf180mcuD top cell with no `PR_bndry` shape and a 235/4 boundary
- **WHEN** global density runs
- **THEN** the 235/4 boundary SHALL be used, and the report SHALL name it

### Requirement: Density report
Every density run SHALL produce:
- a structured report (JSON) with PDK, version, rule set, boundary source, per-rule results (window origin, size, measured value with 3 decimals, bound, pass or fail) and global values
- a human-readable table
- for a rule that is not measured, the words "not measured" and no pass or fail; the verdict line SHALL name these rules
- for `exact` recipes, the reference text output, equal to it under the `density-text` comparator rules: time stamps, Magic's build date and `rlim_cur` masked; the script's first line, the run's data lines (XTILES, YTILES, XFRAC, YFRAC, the per-tile header and coverage lines) in order, the exit line and the report part compared; Magic's own console lines (banner, start-up and read messages) not compared, since Hefesto runs the check in-process (Q-TAPEOUT-78, Q-TAPEOUT-238)
- an on-canvas heat map per layer, with failing windows outlined and selectable

The JSON SHALL list windows in row-major order, y then x ascending, so that it is deterministic (capability `hefesto-output-determinism`).

The files SHALL be written atomically to `<project>/tapeout/density/` (next to the layout when there is no project, or to the directory given with `density check -o`): `<top>.json`, `<top>.txt` (the table) and, for exact rule sets, `<top>.check_density.log` (the reference text) (Q-TAPEOUT-50). For sky130 the JSON SHALL hold both the reference values and the true-window values of Q-TAPEOUT-5, and SHALL flag each window where they differ by 0.001 or more; the verdict SHALL use the reference values.

#### Scenario: Report files
- **GIVEN** a sky130A project whose top cell is `chip`
- **WHEN** `density check` runs
- **THEN** `tapeout/density/chip.json`, `chip.txt` and `chip.check_density.log` SHALL exist under the project, and the log SHALL equal the reference script's output under the `density-text` comparator rules (Q-TAPEOUT-78)

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15)

#### Scenario: Navigate to failing window
- **WHEN** the user selects a failing MET3 window in the report
- **THEN** the view SHALL zoom to that window and show its coverage value

### Requirement: In-process execution on every platform
Fill generation and every density rule SHALL run in-process with no external tools. This applies on Linux, macOS and iPadOS. The reference scripts are host mechanics and are informative. Hefesto SHALL NOT invoke a Magic subprocess, Python, Tcl wrapper scripts, `/tmp` files or multiprocessing pools. Long runs SHALL report progress per tile and SHALL be cancellable; the density checks SHALL also report progress and check for cancellation once per window row of each rule. Cancelling SHALL leave the previous fill cell unchanged.

The per-tile GDS streams of the sky130 flow SHALL be held in memory and spilled to the project cache (`<project>/.hefesto/cache/tapeout-fill/`, the project being the layout's folder; Q-TAPEOUT-313) when together they exceed 512 MiB; the cache files SHALL be removed after the final write. The flow runs the reference's steps in private sessions with their own technology, at most 8 of them (one per worker, never more than the tiles; Q-TAPEOUT-316); the user's session, technology and output style are not changed. Without a layout file, the window's root cell and the cells it uses (the fill cell left out) are written as GDS into the tile store, with the default output style of the session's technology, and filled as `generate_fill.py` fills a stream, so the fill is on the recipe's layers wherever the cell came from (Q-TAPEOUT-313, Q-TAPEOUT-346). The shuttle export and a named GDS layout with unsaved edits are filled the same way; a named `.mag` layout with unsaved edits is filled as `generate_fill_mag.py` fills the saved one. With `-keep`, the tile files SHALL be written next to the output, as the reference does (Q-TAPEOUT-47).

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15)

#### Scenario: Fill on iPad
- **GIVEN** a sky130A project on iPadOS
- **WHEN** fill is generated
- **THEN** the result SHALL be identical to the result on macOS for the same input

### Requirement: Fill recipe and rule-set data
Fill recipes and density rule sets SHALL be JSON files with a `schema` version (Q-TAPEOUT-45). Each file holds the recipes and rule sets of one PDK family. Every rule SHALL carry its source trace (the deck or script and the rule name). Unknown fields, a wrong `schema` value, a missing required field, or a value of the wrong type SHALL reject the whole file with `TAPEOUT-FILLGEN-002` (recipes) or `TAPEOUT-DENSITY-002` (rule sets), naming the file, the JSON path and the problem; a rejected file contributes nothing. A value that a run could not use SHALL reject the file the same way: a rule's `layer` that is neither a density-style layer name nor GDS terms `L/D` (D a comma list of datatypes and ranges `a-b` with b ≥ a, or `a-*`; numbers 0 to 65535) joined by `+` and `-`; a `step_um` larger than its `window_um`; an `x28_map` that remaps one GDS pair twice.

Lookup SHALL follow this order, and the first file that defines a recipe or rule-set id SHALL win for that id:
1. the project file named by the project setting `tapeout.fill.recipes`
2. the PDK pack's `libs.tech/hefesto/fill.json`, when present
3. the file bundled with Hefesto, `assets/tapeout/fill/<family>.json`

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15)

#### Scenario: Unknown field rejected
- **GIVEN** a project recipe file whose sky130A recipe has the field `tile_sise`
- **WHEN** fill is requested
- **THEN** Hefesto SHALL report `TAPEOUT-FILLGEN-002` naming the file and the path `/recipes/0/tile_sise`, and SHALL use the bundled sky130A recipe

#### Scenario: Malformed layer expression rejected
- **GIVEN** a project rule-set file whose first rule has the layer `8/0 ++ 8/22`
- **WHEN** the rule-set file is read
- **THEN** Hefesto SHALL report `TAPEOUT-DENSITY-002` naming the file and the path `/rule_sets/0/rules/0/layer`, and the file SHALL contribute nothing

#### Scenario: Project override
- **GIVEN** a project file defining rule set `sky130-checkdensity` with MET1 max 0.65
- **WHEN** density runs
- **THEN** the MET1 bound SHALL be 0.65, and the report SHALL name the project file as the rule set's source

### Requirement: Fill and density commands
Hefesto SHALL provide the native commands `fillgen` and `density` (Q-TAPEOUT-44). The name `fill` stays Magic's paint command.
- `fillgen run [<layout>] [-recipe <id>] [-gds_layers x99|x28] [-keep] [-o <dir>]` generates fill for the window's root cell, or for a named layout file: the fill flow reads that file as the reference reads it, writes its output where the reference writes it (`gds/` beside the layout, else `../gds/`, else beside it; `-o` overrides), and applies the fill to the session's cell named after the file, which is read into the session first when absent (Q-TAPEOUT-310). The result is `pass`, or `fail` when a window stays below its minimum (`TAPEOUT-FILLGEN-007`); `fillgen clear` removes the fill cell in one undo group; `fillgen status` prints `none`, `current` or `stale` (and returns it in list form); `fillgen recipe list|show <id>` prints the recipes; `fillgen nofill add|remove|list [<use>]` edits the "no fill over" marks of the selected or named uses.
- `density check [<layout>...] [-rules <id>] [-o <dir>]` runs every rule of the PDK profile and writes the reports, for the window's root cell or for each named layout: a GDS file is read into the session first and its top cell is the cell named after the file, as `check_density.py` names it; the reports go to `-o <dir>`, else to the project's `tapeout/density/` (beside the layout without a project), and the reference text names the layout by its file name (Q-TAPEOUT-237). `density rules [<pdk>|<rule-set>] [-json <file>]` lists the rule sets as Tcl lists, or writes one as a `hefesto.density/1` rule list; `density report [json|text]` prints the last report.

`hefesto-cli --fill <layout>` and `hefesto-cli --density <layout> [--rules <id>] [-o <dir>]` SHALL run the same operations headless and exit with status 0 when every blocking rule passes, 10 when a density rule fails or fill could not reach a window minimum, and 1 for any other error. `--fill` accepts `-keep` as `generate_fill.py` does, and `-gds_layers x99|x28`. Without `-gds_layers`, the recipe's or the shuttle profile's `gds_layers` value applies (Q-TAPEOUT-79).

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15)

#### Scenario: Headless density failure
- **GIVEN** a sky130A layout whose MET2 window density is 0.62
- **WHEN** `hefesto-cli --density chip.gds` runs
- **THEN** it SHALL exit with status 10 and write the reports

#### Scenario: Density check of a named layout
- **GIVEN** a session on the sky130A technology and the file `chip.gds`
- **WHEN** `density check chip.gds -o out` runs
- **THEN** the top cell `chip` SHALL be checked, `out/chip.json`, `out/chip.txt` and `out/chip.check_density.log` SHALL be written, the log's first line SHALL name `chip.gds`, and the result SHALL be `pass` or `fail` (Q-TAPEOUT-237)

#### Scenario: Fill status in a script
- **GIVEN** fill was generated and a met2 wire was then painted
- **WHEN** the script evaluates `fillgen status`
- **THEN** the result SHALL be `stale`

#### Scenario: Fill a named layout
- **GIVEN** a session on the sky130A technology and the file `chip.gds` with no cell `chip` in the session
- **WHEN** `fillgen run chip.gds` runs
- **THEN** `chip.gds` SHALL be read into the session, `chip_fill_pattern.gds.gz` SHALL be written beside it with the reference's fill, the cell `chip` SHALL instance `chip_fill_pattern`, and the result SHALL be `pass`

#### Scenario: Fill a named layout with unsaved edits
- **GIVEN** the cell `chip` open in the session from `chip.mag`, with a metal1 wire painted and not saved
- **WHEN** `fillgen run chip.mag` runs
- **THEN** the fill SHALL be generated from the session's `chip` (the wire obstructs it), as the saved `chip.mag` would be filled, `fillgen status` SHALL then be `current` (Q-TAPEOUT-317), and the output SHALL go where it goes for the unedited file, also when the cell was read from a stream (Q-TAPEOUT-310)

#### Scenario: Fill of a stream with unsaved edits stays on the recipe's layers
- **GIVEN** a sky130A session in which `chip.gds` was read and a use then marked "no fill over"
- **WHEN** `fillgen run chip.gds` runs, or `fillgen run` without a layout
- **THEN** the fill SHALL be written on the recipe's x/99 layers, not on the x/28 layers of the session technology's own fill style (Q-TAPEOUT-346)

#### Scenario: x/28 from the command line
- **GIVEN** a sky130A project whose recipe leaves `gds_layers` at `x99`
- **WHEN** `fillgen run -gds_layers x28` runs
- **THEN** the fill SHALL be written on the x/28 layers, as with the recipe option `gds_layers = "x28"`

### Requirement: Fill and density input limits
Fill and density SHALL enforce these limits in both `magic-compat` modes (Q-TAPEOUT-46). At a limit the operation SHALL stop with `TAPEOUT-FILLGEN-003` or `TAPEOUT-DENSITY-007`, naming the limit and the value, and SHALL write nothing and leave the previous fill unchanged. For a recipe or rule-set file, the size, nesting-depth and count limits stop the lookup the same way (`TAPEOUT-FILLGEN-003` for recipes, layers, `x28_map` rows, size and depth; `TAPEOUT-DENSITY-007` for rules); a value out of range inside the file (sizes, halo, densities, GDS numbers) SHALL instead reject that file, and lookup SHALL go on with the next file, as Requirement: Fill recipe and rule-set data states (Q-TAPEOUT-121).

| input | limit |
|---|---|
| recipe or rule-set file | 1 MiB; nesting depth 64 (Q-TAPEOUT-120); 256 recipes and 1,024 rules per file; 64 fill layers and 64 `x28_map` rows per recipe |
| tile, window and step sizes | 1 µm to 100 mm; halo at most half the tile |
| sky130 fill tiles per run | 65,536 |
| density tiles or windows per rule | 4,194,304 |
| fill shapes per run | setting `tapeout.fill.max-shapes`: default 50,000,000 on desktop, 10,000,000 on iPadOS |
| `HEFESTO_NOFILL` entries | 65,536 |
| `HEFESTO_NOFILL` and `HEFESTO_FILL_DIGEST` property values | 1 MiB |

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15)

#### Scenario: Tiny tile rejected
- **GIVEN** a project recipe with a tile size of 0.5 µm
- **WHEN** the recipe file is read
- **THEN** it SHALL be rejected with `TAPEOUT-FILLGEN-002` for the value out of range, and no fill SHALL be generated from it

#### Scenario: Too many windows
- **GIVEN** a rule with a 1 µm window and step on a 10 mm × 10 mm die
- **WHEN** density runs
- **THEN** that rule SHALL stop with `TAPEOUT-DENSITY-007` before any window is measured, and the other rules SHALL still run

#### Scenario: Deeply nested data file
- **GIVEN** a project recipe file nested 65 levels deep
- **WHEN** the file is read
- **THEN** lookup SHALL stop with `TAPEOUT-FILLGEN-003` naming the depth limit 64, and the bundled recipes SHALL NOT be used in its place

### Requirement: Fill staleness
At generation, Hefesto SHALL compute a SHA-256 digest of the drawn geometry reachable from the top cell and store it, with the recipe id, as the top cell's property `HEFESTO_FILL_DIGEST` (Q-TAPEOUT-48). The digest covers paint per plane and tile type in a canonical order, and each use's cell, transform and array parameters; it excludes labels, the fill cell and its tiles. Fill status SHALL be:
- `none` when the top cell has no fill cell instance
- `stale` when the recomputed digest or the recipe id differs from the stored one, or when the property is missing
- `current` otherwise

The desktop SHALL recompute the status after each command that modified a cell, without blocking the UI. Undoing a fill regeneration SHALL restore the previous property value, in both `magic-compat` modes: the change is recorded as an undo event of the regeneration even though property changes are otherwise recorded only with `magic-compat` OFF (Q-TAPEOUT-315).

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15)

#### Scenario: Stale across reopen
- **GIVEN** fill was generated and saved, and the layout was then edited outside Hefesto
- **WHEN** the layout is reopened and `fillgen status` runs
- **THEN** the status SHALL be `stale`

#### Scenario: Undo restores the digest
- **GIVEN** fill was generated, a metal2 wire was added and fill was generated again
- **WHEN** the regeneration is undone, with `magic-compat` ON or OFF
- **THEN** the previous fill cell and the previous `HEFESTO_FILL_DIGEST` SHALL be back, and the status SHALL be `stale`

#### Scenario: Label edit keeps fill current
- **WHEN** only a label is added after fill
- **THEN** the status SHALL stay `current`

### Requirement: KLayout density decks
Density rules whose source is a KLayout deck (IHP `density.drc`, the gf180mcu density deck, the sky130 precheck `met_min_ca_density.lydrc`) SHALL be computed natively by this capability on every platform, and their results SHALL be labelled "native (not sign-off)" (Q-TAPEOUT-51, P-18). Running the decks themselves with an external KLayout on desktop, and importing their results, belongs to capability `tapeout-signoff-checklist`. When imported deck results exist for the current layout, the Fill & Density panel SHALL show them next to the native values for the same rule.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-18)

#### Scenario: IHP native density on iPadOS
- **GIVEN** an ihp-sg13g2 design on iPadOS
- **WHEN** `density check` runs
- **THEN** every IHP rule SHALL have a native value labelled "native (not sign-off)", and no rule SHALL be marked as signed off
