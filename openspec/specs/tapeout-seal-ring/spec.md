# Tapeout Seal Ring

## Purpose
Defines how Hefesto generates the die seal ring for each supported PDK and places it around a chip. Where the PDK ships a Magic-based generator, Hefesto reproduces its geometry exactly:
- sky130 uses open_pdks `sky130_gen_sealring.py`.
- IHP sg13g2 uses the Magic `sealring_side.tcl` and `sealring_corner.tcl` cell scripts, assembled as the PDK's `generate_seal.py` does.

For gf180mcu, the PDK's only generator is a KLayout Python script. Hefesto implements that generator natively. The geometry is validated by XOR against the reference output (see Q-TAPEOUT-11).

The density boundary and fill keepout are in capability `tapeout-fill-and-density`. Read-only vendor cells and verbatim GDS copy are in capability `gds-write`. The `.mag` properties `GDS_FILE`, `GDS_START` and `FIXED_BBOX` are in capability `layout-properties`.

Reference sources (read-only, never executed):
- open_pdks @ `c6df28c1fccb05c286aa0a15e9c4c7dcd8502607` (`open_pdks ref:`)
- IHP-Open-PDK @ `5e6d592e4002946a4616f798c357f0f3c06cf3b6` (`IHP ref:`)
- LibreLane @ `8494d4fea0ddd9bee12ea5e42a38b59438c2b128` (`librelane ref:`)
- wafer.space gf180mcu-precheck @ `9b4e7dab6af073d02b81ecc368069540d2f67db9` (`ws-precheck ref:`)

## Requirements

### Requirement: Seal ring recipe registry
Hefesto SHALL generate seal rings through a per-PDK seal ring recipe. Each recipe SHALL declare:
- the generator kind: `sky130-quadrant`, `ihp-side-corner` or `native`
- the ring width added on each side of the chip area
- the placement convention
- the marker layer that identifies the seal ring (for gf180mcu, `GUARD_RING_MK` 167/5)
- the manufacturing grid used to snap the requested size (5 nm for sky130, gf180mcu and IHP)

The built-in recipes SHALL be:

| PDK | kind | ring per side | reference |
|---|---|---|---|
| sky130A/B | `sky130-quadrant` | 6 µm outside the chip area | open_pdks `sky130_gen_sealring.py` |
| ihp-sg13g2 | `ihp-side-corner` | see side cell | IHP Magic `sealring_side.tcl`, `sealring_corner.tcl` |
| gf180mcuA–D | `native` | 26 µm (wafer.space) | gf180mcu KLayout `sealring.py` |

A shuttle profile that provides its own seal ring SHALL disable generation for that program (capability `tapeout-shuttle-packages`). Examples are a harness or a frame such as Caravel or a Tiny Tapeout tile.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15)

#### Scenario: Seal ring disabled for Tiny Tapeout
- **GIVEN** a project targeting a Tiny Tapeout program profile
- **WHEN** the user opens the seal ring tool
- **THEN** Hefesto SHALL explain that the program supplies the seal ring, and SHALL not generate one

### Requirement: sky130 seal ring dimensions
For the sky130 recipe, the inputs SHALL be the chip width W and height H in µm, given as decimal numbers, plus the `outer` flag. With `outer`, W and H are the outer edge of the seal ring, and 12 is first subtracted from each. Hefesto SHALL then compute, in IEEE double precision:

    fwidth  = W + 12          fheight = H + 12
    swidth  = round(fwidth · 100)       sheight = round(fheight · 100)     (round half to even)
    swidthx5 = 5 · swidth
    dwidth  = trunc(fwidth · 200)       dheight = trunc(fheight · 200)
    qwidth  = round(fwidth · 50)        qheight = round(fheight · 50)
    nslotsX = trunc((fwidth − 25)/25) − 1      nslotsY = trunc((fheight − 25)/25) − 1

`swidth` and `dwidth` deliberately use different rounding (see Q-TAPEOUT-12). The GDS-generation layout is in Magic units with `magscale 1 2`, so 1 unit = 0.005 µm. In those units, `swidth` is half the seal ring outer width.

Compatibility: exact

(open_pdks ref: sky130/custom/scripts/seal_ring_generator/sky130_gen_sealring.py:125-145, sky130/custom/scripts/seal_ring_generator/sky130_gen_sealring.py:360-380)

#### Scenario: 1 mm square chip
- **WHEN** a sky130 seal ring is requested for W = H = 1000
- **THEN** fwidth SHALL be 1012, swidth 101200, dwidth 202400, qwidth 50600 and nslotsX 38

#### Scenario: Outer dimensions
- **WHEN** a sky130 seal ring is requested with `outer`, W = 2932, H = 3532
- **THEN** the computation SHALL use W = 2920 and H = 3520

### Requirement: sky130 seal ring assembly
The sky130 generator SHALL build the ring from the PDK's quarter-ring template cells: `seal_ring_corner`, the 21 `sr_polygonNNNNN` polygon cells, `sealring_slots`, `seal_ring_slots_array` and `nikon_sealring_shape`. They are interpreted in the PDK's seal-ring-only technology `sky130seal_ring`. Hefesto SHALL stretch the templates by substituting tokens in their text:
- In every polygon cell and in `seal_ring_corner`, the token `51200` SHALL become `swidth` and `51210` SHALL become `sheight`.
- In every polygon cell, the token `256000` SHALL become `swidthx5`, because polygon 39 is at scale 10.
- In `seal_ring_corner_abstract`, `25600` SHALL become `qwidth` and `25605` SHALL become `qheight`.

Substitution SHALL replace every occurrence of the token as a substring, as the reference does. The slot arrays SHALL be rewritten as `array 0 <n> 5000 0 0 430`. Here `n` is `nslotsX` for the first `array` line after a line containing `slots_X`, and `nslotsY` otherwise.

The top cell `advSeal_6um_gen`, in tech `sky130seal_ring` with `magscale 1 2`, SHALL contain six instances, in this order:
- `seal_ring_corner_0`: `transform 1 0 0 0 1 0`
- `seal_ring_corner_3`: `transform -1 0 dwidth 0 1 0`
- `seal_ring_corner_1`: `transform 1 0 0 0 -1 dheight`
- `seal_ring_corner_2`: `transform -1 0 dwidth 0 -1 dheight`
- `seal_ring_slots_array_0`: `transform 1 0 0 0 1 0`
- `seal_ring_slots_array_1`: `transform -1 0 dwidth 0 -1 dheight`

Its GDS SHALL be written as `advSeal_6um_gen.gds`. Hefesto SHALL also write an abstract view `advSeal_6um_gen.mag` in tech `<variant>`, without `magscale`. This view has four `seal_ring_corner_abstract` instances, with transforms `1 0 0 0 1 0`, `-1 0 swidth 0 1 0`, `1 0 0 0 -1 sheight` and `-1 0 swidth 0 -1 sheight`, and these properties:
- `LEFview no_prefix`
- `GDS_FILE advSeal_6um_gen.gds`
- `GDS_START 0`
- `FIXED_BBOX 0 0 swidth sheight`

`seal_ring_corner_abstract.mag` SHALL be written next to it. Existing target files SHALL NOT be overwritten unless forced.

The templates and `sky130seal_ring.tech` SHALL be read, read-only, from `<variant>/libs.tech/magic/seal_ring_generator/` of the PDK version the project pins. When one is missing, generation SHALL fail with `TAPEOUT-SEALRING-010` naming it (Q-TAPEOUT-35).

Compatibility: exact

(open_pdks ref: sky130/custom/scripts/seal_ring_generator/sky130_gen_sealring.py:52-120, sky130/custom/scripts/seal_ring_generator/sky130_gen_sealring.py:146-330) (See Q-TAPEOUT-35, Q-TAPEOUT-39.)

#### Scenario: Mirrored corners
- **GIVEN** W = H = 1000
- **WHEN** the ring is generated
- **THEN** instance `seal_ring_corner_2` SHALL have `transform -1 0 202400 0 -1 202400`

#### Scenario: Existing output without force
- **GIVEN** `advSeal_6um_gen.gds` exists in the target folder
- **WHEN** the generator runs without force
- **THEN** that file SHALL be left unchanged, and an error SHALL name it

### Requirement: sky130 seal ring placement
The sky130 seal ring cell SHALL be placed at (0 µm, 0 µm) in the chip top cell. The chip contents, without the ring, SHALL have their lower-left corner at (6 µm, 6 µm). Hefesto SHALL offer a "wrap chip" action, which does the following:
1. Reads the chip area from the top cell's boundary.
2. Generates the ring for that W × H.
3. Creates a new top cell `<top>_sealed`.
4. Places the ring at the origin and the original top at (6 µm, 6 µm).

The seal ring cell SHALL be read-only: it is an abstract view backed by its GDS. It SHALL be copied verbatim on GDS output (capability `gds-write`).

Compatibility: behavioral

(open_pdks ref: sky130/custom/scripts/seal_ring_generator/sky130_gen_sealring.py:336-338)

#### Scenario: Wrap chip
- **GIVEN** top cell `chip`, with boundary 0 0 1000 µm 1000 µm
- **WHEN** "wrap chip" runs for sky130A
- **THEN** `chip_sealed` SHALL contain `advSeal_6um_gen` at (0, 0) and `chip` at (6 µm, 6 µm), and its extent SHALL be 1012 µm × 1012 µm

### Requirement: IHP seal ring cells
For ihp-sg13g2, Hefesto SHALL generate the cells `sealring_side<suffix>` and `sealring_corner` with exactly the geometry of the PDK's Magic scripts. All values are in Magic internal units of the ihp-sg13g2 technology. `L` is the side length, with default 21600.

`sealring_side`, drawn for the bottom side. Each layer is listed with its rectangles:

| layer | rectangles (x1 y1 x2 y2) |
|---|---|
| pwell | −26 −26 L+26 726 |
| sealcont | 0 260 L 292 |
| psubdiff | 0 292 L 700; 0 0 L 260 |
| metal1 … metal4 | 0 298 L 700; 0 0 L 260 |
| sealvia1 … sealvia4 | 0 260 L 298 |
| metal5 | 0 344 L 700; 0 0 L 260 |
| sealvia5 | 0 260 L 344 |
| metal6 | 0 440 L 700; 0 0 L 260 |
| sealvia6 | 0 260 L 440 |
| metal7 | 0 0 L 700 |
| seal | 0 −1440 L −600 |

with `FIXED_BBOX 0 −1440 L 700`.

`sealring_corner` SHALL be the 219 painted rectangles of the PDK's corner script, in script order, with `FIXED_BBOX −1440 −1440 4200 4200`. The ring is assembled from these cells as requirement "IHP seal ring assembly" states.

Hefesto SHALL generate the cells natively when the SHA-256 digests of the two scripts in the pinned PDK version are those the native generator was checked against. Otherwise it SHALL source the PDK's scripts in the project's Tcl interpreter. Where PDK scripts may not run (capability `hefesto-scripting`, "App Store fallback for iPadOS"), it SHALL report `TAPEOUT-SEALRING-011` and generate nothing. The native and the script-generated cells SHALL be byte-identical when saved, apart from the `timestamp` line.

See Q-TAPEOUT-13 for agreement with IHP's KLayout seal ring PCell.

Compatibility: exact

(IHP ref: ihp-sg13g2/libs.tech/magic/sealring_side.tcl:18-93, ihp-sg13g2/libs.tech/magic/sealring_corner.tcl:18-469) (See Q-TAPEOUT-36.)

#### Scenario: Default side cell
- **WHEN** `sealring_side` is generated with no width set
- **THEN** its metal7 SHALL be the rectangle 0 0 21600 700, and its `FIXED_BBOX` SHALL be 0 −1440 21600 700

#### Scenario: Custom side length
- **WHEN** `sealring_side_long` is generated with L = 50000
- **THEN** its pwell SHALL be −26 −26 50026 726

#### Scenario: Other IHP version on iPadOS
- **GIVEN** an IHP version whose seal ring scripts differ from the checked digests, on an iPadOS build in curated-pack mode without those scripts
- **WHEN** an IHP seal ring is requested
- **THEN** Hefesto SHALL report `TAPEOUT-SEALRING-011` and SHALL write nothing

### Requirement: IHP seal ring assembly
For ihp-sg13g2, Hefesto SHALL assemble the ring as the PDK's `generate_seal.py` does. The inputs are the padframe width W and height H in µm and an optional extra separation E in µm (default 0). All values below are in Magic internal units of the ihp-sg13g2 technology, and `u2i` converts µm to them:

    separation = u2i(10.8 + 2·E)
    iwidth  = u2i(W) + separation          side length for the bottom and top sides: iwidth − 7000
    iheight = u2i(H) + separation          side length for the left and right sides: iheight − 7000

The frame is square when `u2i(W)` equals `u2i(H)`. A square frame SHALL use one side cell, `sealring_side`. A frame that is not square SHALL use `sealring_side_topbottom` (length from `iwidth`) and `sealring_side_leftright` (length from `iheight`).

The top cell `sealring_complete` SHALL contain these instances, in this order, each placed with its lower-left corner at the given position and rotated as given:

| instance | cell | rotation | position |
|---|---|---|---|
| `sealring_corner_sw` | `sealring_corner` | 0 | 0 0 |
| `sealring_side_s` | bottom/top side | 0 | 5640 0 |
| `sealring_side_w` | left/right side | 90 | 0 5640 |
| `sealring_corner_se` | `sealring_corner` | 270 | iwidth − 1360, 0 |
| `sealring_side_e` | left/right side | 270 | iwidth + 2140, 5640 |
| `sealring_corner_nw` | `sealring_corner` | 90 | 0, iheight − 1360 |
| `sealring_side_n` | bottom/top side | 180 | 5640, iheight + 2140 |
| `sealring_corner_ne` | `sealring_corner` | 180 | iwidth − 1360, iheight − 1360 |

Two behaviours of the reference are not reproduced, in either `magic-compat` mode:
- The reference decides "square" by comparing the argument strings, so `1000` and `1000.0` give two side cells (Q-TAPEOUT-34).
- For a square frame, the reference computes `iheight` from `iwidth`, adding the separation a second time (Q-TAPEOUT-33). The golden capture confirmed that the reference ring is then open and taller than wide (TAPEOUT-SEAL-10), so Hefesto SHALL use `u2i(H) + separation` in both cases.

Q-TAPEOUT-13 decided, from the capture of TAPEOUT-SEAL-07, that IHP's KLayout `sealring` PCell geometry differs from this assembly, so the PCell geometry SHALL be the default IHP ring and this assembly SHALL be produced with `sealring generate ihp-sg13g2 … -magic`. The default ring SHALL be the PCell's shapes (sg13g2_pycell_lib `sealring_code.py`) for a die of W + 82.2 µm + 2·E by H + 82.2 µm + 2·E, so that its metal coincides with the assembly's, written as a GDS-backed vendor view named `sealring` with the PCell's two text labels; a chip wrapped by it SHALL sit at 41.1 µm + E (Q-TAPEOUT-302).

Compatibility: exact

(IHP ref: ihp-sg13g2/libs.tech/magic/generate_seal.py:96-200; ihp-sg13g2/libs.tech/klayout/python/sg13g2_pycell_lib/ihp/sealring_code.py) (See Q-TAPEOUT-13, Q-TAPEOUT-32, Q-TAPEOUT-33, Q-TAPEOUT-34, Q-TAPEOUT-302.)

#### Scenario: Non-square IHP frame
- **WHEN** an IHP ring is requested for W = 1000, H = 1500, E = 0
- **THEN** `sealring_complete` SHALL contain `sealring_side_topbottom` and `sealring_side_leftright`, and `sealring_corner_ne` SHALL be at (iwidth − 1360, iheight − 1360) with iwidth = u2i(1000) + u2i(10.8) and iheight = u2i(1500) + u2i(10.8)

#### Scenario: Square frame typed two ways
- **WHEN** an IHP ring is requested for W = 1000 and H = 1000.0
- **THEN** the frame SHALL be square, and `sealring_complete` SHALL use the single side cell `sealring_side`

#### Scenario: Default IHP ring is the PCell
- **WHEN** `sealring generate ihp-sg13g2 1917.8` runs, in either `magic-compat` mode
- **THEN** it SHALL write `sealring.gds` and the vendor view `sealring.mag` of a 2000 µm × 2000 µm die whose geometry equals the KLayout PCell's (TAPEOUT-SEAL-07), needing no PDK script, and `-magic` SHALL write `sealring_complete` as above

### Requirement: Native gf180mcu seal ring
For gf180mcu, Hefesto SHALL generate the seal ring natively. The generator takes the die width and height and produces the same layers and geometry as the PDK's KLayout `sealring.py` generator, which LibreLane runs as the `KLayout.SealRing` step. Conformance SHALL be shown by XOR with zero difference against reference GDS. The reference GDS is produced outside Hefesto and stored in the golden test set; a reference too large to commit is stored as its per-layer geometry digest, with the SHA-256 of the reference stream recorded (Q-TAPEOUT-300). The ring cell SHALL be a GDS-backed vendor view of Hefesto's own GDS stream of that geometry, with no paint, so that `gds write` copies the geometry verbatim (Q-TAPEOUT-301). The generated ring SHALL include the `GUARD_RING_MK` marker (167/5) over the ring, because the wafer.space precheck rejects a die without it. When used for wafer.space, the ring SHALL add 26 µm on each side of the user project area. The reference script, its path and its commit are pinned in the golden tooling (Q-TAPEOUT-37); outside a program profile the ring width is that script's default.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15; librelane ref: librelane/steps/klayout.py:898-1018; ws-precheck ref: scripts/klayout/check_size.py:8-16, scripts/klayout/check_size.py:64-73) (See Q-TAPEOUT-11, Q-TAPEOUT-37, Q-TAPEOUT-300, Q-TAPEOUT-301.)

#### Scenario: wafer.space 1x1 die
- **GIVEN** a gf180mcuD user project of 3880 µm × 5070 µm
- **WHEN** the seal ring is generated for wafer.space
- **THEN** the die SHALL be 3932 µm × 5122 µm, and layer 167/5 SHALL be non-empty

#### Scenario: gf180mcu ring cell is a vendor view
- **WHEN** `sealring generate gf180mcuD 100 100 -outer -dir r` runs, then `load r/sealring` and `gds write out`, in either `magic-compat` mode
- **THEN** `r/sealring.mag` SHALL hold only `FIXED_BBOX`, `GDS_FILE sealring.gds`, `GDS_START` and `GDS_END`, and `out.gds` SHALL contain the structure body of `r/sealring.gds` byte for byte

#### Scenario: Reference too large to commit
- **GIVEN** the 40 MB reference stream of a 3932 µm × 5122 µm gf180mcuD ring
- **WHEN** the golden capture stores it
- **THEN** the expected output SHALL be its per-layer geometry digest, Hefesto's stream SHALL be compared through the same digest, and the stream's SHA-256 SHALL be recorded in the case's provenance

### Requirement: Seal ring input validation
Requested dimensions SHALL be positive. After the recipe's ring width is added, they SHALL be multiples of the manufacturing grid. Otherwise Hefesto SHALL offer the nearest larger on-grid size. Each side SHALL be at least long enough for the recipe's corners and one slot pitch:
- sky130: fwidth ≥ 50 µm, so that `nslots` ≥ 0
- IHP: each side at least two corner spans

Smaller requests SHALL be rejected with the minimum stated.

With `-exact`, the `sealring generate` command SHALL keep an off-grid size as given, for parity with the reference script. For sky130 it SHALL warn `TAPEOUT-SEALRING-004` when `dwidth ≠ 2·swidth` or `dheight ≠ 2·sheight`, naming the 5 nm quadrant misalignment, with or without `-exact`: an on-grid size such as 1000.005 µm can round the two ways too (Q-TAPEOUT-12, Q-TAPEOUT-71). The geometry stays the reference's.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15) (See Q-TAPEOUT-12, Q-TAPEOUT-71.)

#### Scenario: On-grid size with misaligned quadrants
- **WHEN** `sealring generate sky130A 1000.005 1000` runs, in either `magic-compat` mode
- **THEN** the ring SHALL be written as the reference writes it, and the command SHALL warn `TAPEOUT-SEALRING-004` naming `dwidth 202401 != 2*swidth 101200`

#### Scenario: sky130 too small
- **WHEN** a sky130 ring is requested for W = 20
- **THEN** generation SHALL fail, stating that the minimum chip width is 38 µm

### Requirement: Seal ring interaction with fill, density and checks
After a seal ring is placed:
- its area SHALL be an obstruction for every fill recipe
- the boundary for density checks SHALL be the outer edge of the seal ring, unless the PDK profile names a boundary layer that is present
- the sign-off checklist SHALL verify that a seal ring is present for programs that require one

Under a seal ring, DRC errors produced by the Magic DRC deck SHALL be reported like any others. They SHALL NOT be auto-waived.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15)

#### Scenario: No fill under ring
- **GIVEN** a sealed sky130 chip
- **WHEN** fill is generated
- **THEN** no fill shape SHALL intersect the `advSeal_6um_gen` bounding region inside the ring's 6 µm band (verify against Magic)

### Requirement: Reference generator host mechanics
The reference sky130 generator is a Python script with these behaviors:
- It copies its templates into `temp/`, or into `/tmp/sky130_sealring` when `temp/` exists.
- It runs `magic -dnull -noconsole generate_gds.tcl`.
- It deletes the temporary directory unless asked to keep it.

These are host mechanics. Hefesto SHALL run the generator in-process on every platform, including iPadOS, without temporary directories visible to the user.

Compatibility: informative

(open_pdks ref: sky130/custom/scripts/seal_ring_generator/sky130_gen_sealring.py:76-112, sky130/custom/scripts/seal_ring_generator/sky130_gen_sealring.py:296-330)

#### Scenario: iPad generation
- **WHEN** a sky130 seal ring is generated on iPadOS
- **THEN** the output GDS SHALL be identical to the macOS output for the same inputs, apart from the GDS date records

### Requirement: Wrap chip for every recipe
The "wrap chip" action of requirement "sky130 seal ring placement" SHALL be offered for every recipe. It SHALL read the chip area from the top cell's boundary, generate the ring for that area, create `<top>_sealed`, place the ring cell at the origin, and place the original top at the recipe's inner offset:
- sky130: (6 µm, 6 µm)
- ihp-sg13g2: the lower-left corner of the padframe inside `sealring_complete`, as the assembly of requirement "IHP seal ring assembly" places it
- gf180mcu: the ring width on each side (26 µm for wafer.space)

The extent of `<top>_sealed` SHALL be the ring's outer extent. An existing `<top>_sealed` SHALL NOT be replaced unless forced; when forced, it SHALL be deleted only after the ring has been generated, and its deletion SHALL be part of the wrap's undo step. The action SHALL be one undo step. A wrap that fails SHALL leave the session as it was: no cell deleted, no cell made, nothing recorded.

Compatibility: behavioral

(Hefesto decision: docs/decisions/product.md#P-15) (See Q-TAPEOUT-38, Q-TAPEOUT-39.)

#### Scenario: Wrap a wafer.space chip
- **GIVEN** a gf180mcuD top cell `proj` with boundary 0 0 3880 µm 5070 µm, for the wafer.space profile
- **WHEN** "wrap chip" runs
- **THEN** `proj_sealed` SHALL contain the ring at (0, 0) and `proj` at (26 µm, 26 µm), and its extent SHALL be 3932 µm × 5122 µm

#### Scenario: Undo a wrap
- **GIVEN** a wrapped sky130 chip
- **WHEN** the user undoes once
- **THEN** `chip_sealed` and the ring cell created by the wrap SHALL no longer exist, and files written to disk SHALL be left in place

#### Scenario: Undo a forced wrap
- **GIVEN** a sky130 chip wrapped once, whose `chip_sealed` the user then edited
- **WHEN** `sealring wrap -force` runs and the user undoes once
- **THEN** the new `chip_sealed` SHALL be gone and the user's edited `chip_sealed` SHALL be back with its content, in both `magic-compat` modes

#### Scenario: Failed forced wrap
- **GIVEN** a wrapped sky130 chip and a seal ring generator whose templates are missing
- **WHEN** `sealring wrap -force` runs
- **THEN** it SHALL fail, the existing `chip_sealed` SHALL be kept unchanged, and no undo step SHALL be recorded

### Requirement: Seal ring command
Hefesto SHALL provide the console command `sealring`, available in Tcl, in the desktop console and in `hefesto-cli` scripts:
- `sealring recipes` lists the recipes available for the loaded technology, one per line: name, kind, ring width per side in µm, and whether the current program profile supplies its own ring.
- `sealring generate <recipe> <width> [<height>] [-outer] [-separation <µm>] [-dir <path>] [-force] [-exact] [-magic]` generates the ring cell files for that recipe in `<path>` (default: the project folder, which is the session's working folder on desktop hosts). It writes the files only; `wrap` reads the ring cell into the session (Q-TAPEOUT-72). `-outer` applies to sky130, `-separation` to ihp-sg13g2 and `-magic` to ihp-sg13g2 when Q-TAPEOUT-13 makes the PCell geometry the default.
- `sealring wrap [<recipe>] [-force]` runs "wrap chip" on the current top cell; the recipe defaults to the technology's only recipe.
- `sealring find [<cell>]` returns the result of requirement "Seal ring recognition" as a Tcl list, or an empty list.

Before writing, `generate` and `wrap` SHALL check every target file. If one exists and `-force` is not given, they SHALL write nothing and fail with `TAPEOUT-SEALRING-020`, naming the file. Output files SHALL be written atomically (a temporary file renamed into place). When the current program profile supplies its own ring, `generate` and `wrap` SHALL fail with `TAPEOUT-SEALRING-030`, naming the program. These rules hold in both `magic-compat` modes.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15) (See Q-TAPEOUT-39, Q-TAPEOUT-40.)

#### Scenario: Generate from a script
- **GIVEN** a sky130A project
- **WHEN** a `hefesto-cli` script runs `sealring generate sky130A 1000 1000 -dir out`
- **THEN** `out/advSeal_6um_gen.gds`, `out/advSeal_6um_gen.mag` and `out/seal_ring_corner_abstract.mag` SHALL be written, and the command SHALL return the ring cell's name

#### Scenario: IHP output exists
- **GIVEN** `sealring_complete.mag` exists in the target folder
- **WHEN** `sealring generate ihp-sg13g2 1000` runs without `-force`
- **THEN** no file SHALL be written, and the error SHALL name `sealring_complete.mag`

### Requirement: Seal Ring dialog
The desktop app SHALL provide "Tapeout > Seal Ring…", a dialog with:
- the recipe (the loaded technology's recipes)
- the die or chip width and height, with `outer` (sky130) and the extra separation (ihp-sg13g2)
- "Use chip boundary", which fills the size from the current top cell's boundary
- the output folder, and "Wrap chip after generating"
- a preview that draws the ring's outer and inner outline, its corner cells and its slot pitch over the chip's outline, to scale, updated as fields change

Invalid or off-grid sizes SHALL be shown next to their field with the nearest valid size offered, and "Generate" SHALL be disabled until they are fixed. The dialog SHALL issue only `sealring` commands, echoed in the console. When an output exists it SHALL ask whether to replace it before issuing the command with `-force`. When the program profile supplies its own ring, the dialog SHALL show that and offer no generation. The preview SHALL be computed off the UI thread and SHALL NOT write files.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15) (See Q-TAPEOUT-40, Q-TAPEOUT-304.)

The "Tapeout" menu SHALL be a Hefesto menu: it SHALL be the last menu before the divider that precedes the PDK's toolkit menus (after "Digital" and "Agent"), so the toolkit menus stay after the divider.

#### Scenario: Tapeout menu before the toolkit menus
- **GIVEN** a window whose PDK startup added the toolkit menus "Devices 1" and "Devices 2"
- **WHEN** the menu bar is built
- **THEN** "Tapeout" SHALL directly follow "Agent", and the divider SHALL directly precede "Devices 1"

#### Scenario: Preview follows the size
- **GIVEN** the dialog is open for sky130A with W = H = 1000
- **WHEN** the user changes W to 2000
- **THEN** the preview SHALL show a ring of outer size 2012 µm × 1012 µm and no file SHALL be written

#### Scenario: Tiny Tapeout program
- **GIVEN** a project targeting a Tiny Tapeout program profile
- **WHEN** the user opens "Tapeout > Seal Ring…"
- **THEN** the dialog SHALL state that the program supplies the seal ring, and "Generate" SHALL be unavailable

### Requirement: Seal ring input limits
In both `magic-compat` modes:
- Each die side, after the recipe's ring is added, SHALL be at most 50 000 µm.
- A size SHALL be a finite decimal number with at most 6 fractional digits.
- Each template or script file read for a ring SHALL be at most 4 MiB, and the files read for one ring at most 64 MiB in total.

A request over a limit SHALL fail with `TAPEOUT-SEALRING-040`, naming the limit, and SHALL write nothing. The dialog's preview SHALL be cancellable, and a newer edit SHALL cancel the preview in progress.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15) (See Q-TAPEOUT-41.)

#### Scenario: Die too large
- **WHEN** `sealring generate sky130A 60000 1000` runs
- **THEN** it SHALL fail with `TAPEOUT-SEALRING-040`, stating the 50 000 µm limit, and no file SHALL be written

### Requirement: Seal ring recognition
Hefesto SHALL recognise a seal ring in a top cell as a child instance of a cell named as a recipe's top cell (`advSeal_6um_gen`, `sealring_complete`, or the gf180mcu reference's top cell, `sealring`). The gf180mcu Magic technology keeps no `GUARD_RING_MK` (167/5) shapes (its GDS input ignores the layer), so a gf180mcu ring is recognised by its cell, in both `magic-compat` modes (Q-TAPEOUT-198). The result SHALL give the recipe, the instance (if any), and the ring's outer and inner rectangles. Rings made by the reference scripts SHALL be recognised like Hefesto's. Fill, density and the sign-off checklist SHALL use this result (requirement "Seal ring interaction with fill, density and checks").

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15) (See Q-TAPEOUT-42, Q-TAPEOUT-198.)

#### Scenario: Ring from the reference script
- **GIVEN** a top cell that instantiates `advSeal_6um_gen` written by open_pdks `sky130_gen_sealring.py` for 1000 × 1000 µm
- **WHEN** the seal ring is looked up
- **THEN** the recipe SHALL be sky130, the outer rectangle 0 0 1012 µm 1012 µm and the inner rectangle 6 µm 6 µm 1006 µm 1006 µm

#### Scenario: gf180mcu ring read from GDS
- **GIVEN** a gf180mcuD top cell holding an instance of `sealring` read from the pinned `sealring.py`'s GDS
- **WHEN** the seal ring is looked up
- **THEN** the recipe SHALL be gf180mcuD and the instance that `sealring` instance; a top cell with no such instance SHALL have no ring, whatever its 167/5 shapes in the GDS

### Requirement: Seal ring DRC cleanliness
A seal ring generated by Hefesto SHALL be as DRC-clean as the reference generator's ring for the same inputs:
- Hefesto's DRC of a sealed test chip SHALL report the same result as Magic's DRC of the same chip sealed by the reference generator.
- Run on Hefesto's ring and on the reference ring, the PDK's KLayout DRC deck SHALL report no rule for Hefesto's ring that it does not report for the reference ring. This check runs only in CI (decision P-18).

Compatibility: behavioral

(Hefesto decisions: docs/decisions/product.md#P-15, docs/decisions/product.md#P-18) (See Q-TAPEOUT-43.)

#### Scenario: KLayout deck on the IHP ring
- **GIVEN** an IHP ring for a 2 × 2 mm die from Hefesto and from the reference
- **WHEN** `ihp-sg13g2.drc` runs on both in CI
- **THEN** every rule reported for Hefesto's ring SHALL also be reported for the reference ring
