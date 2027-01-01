# Tapeout Sign-off Checklist

## Purpose
Defines Hefesto's sign-off checklist. It is an ordered, reproducible set of checks that runs on the exact GDS to be submitted. Its result tells the user whether the design is ready for a given PDK and shuttle program. It covers:
- top-cell rules
- cell-name legality and uniqueness
- GDS layer-map sanity
- boundary, origin and size
- pins
- zero-area and off-grid geometry
- DRC
- antenna
- density, fill and seal ring presence
- LVS
- optionally, electromigration and IR drop (capability `reliability-em-check`, Requirement "Sign-off checklist item")

The checklist also states Hefesto's position on KLayout DRC decks. Hefesto implements Magic's DRC exactly. The gf180mcu and IHP shuttles, and parts of the sky130 prechecks, gate on KLayout Ruby-DSL decks that Magic's DRC does not reproduce. Decision P-18 (resolving Q-TAPEOUT-1) runs those decks externally on desktop.

Related capabilities:
- `drc-engine`, `drc-commands`: Magic DRC
- `antenna-check`: antenna checking
- `lvs-command` and the other `lvs-*` capabilities: LVS
- `gds-write`: GDS output
- `tapeout-fill-and-density`: density and fill
- `tapeout-seal-ring`: seal rings
- `tapeout-shuttle-packages`: per-program profiles and package layout
- `reliability-em-check`, `reliability-ir-drop`: the optional electromigration and IR-drop item

Reference sources (read-only, never executed):
- mpw_precheck @ `0941bdc1b62b5c3f99c8683bd11199d330af2ef3` (`mpw_precheck ref:`)
- Tiny Tapeout tt-support-tools @ `9d13ff3e3e6202090740110438c6a10c1d62ca0f` (`tt ref:`)
- wafer.space gf180mcu-precheck @ `9b4e7dab6af073d02b81ecc368069540d2f67db9` (`ws-precheck ref:`)
- open_pdks @ `c6df28c1fccb05c286aa0a15e9c4c7dcd8502607` (`open_pdks ref:`)

## Requirements

### Requirement: Checklist model
A sign-off run SHALL evaluate an ordered list of check items against one immutable input. That input is the GDS (or OASIS) produced for submission, identified by its SHA-256, together with the PDK version pin and the program profile. Each item SHALL have:
- a stable id
- a title
- a category (`structure`, `geometry`, `drc`, `electrical`, `manufacturing`, `package`)
- a severity on failure (`blocking` or `warning`)
- the program check name it mirrors, if any
- a result: `pass`, `fail`, `warning`, `waived`, `not-applicable`, `not-run` or `external`

A run SHALL be `ready` only when every blocking item is `pass`, `not-applicable` or `waived`, and the profile allows waivers for that item. A blocking item whose result is `warning` SHALL block `ready`. A result SHALL be stale as soon as the input hash, the PDK pin or the profile version changes. Stale results SHALL be shown as stale and SHALL never count toward `ready`.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15)

#### Scenario: Edit invalidates sign-off
- **GIVEN** a run on GDS with SHA-256 `h1` is `ready`
- **WHEN** the layout is edited and GDS is exported again with hash `h2`
- **THEN** the checklist SHALL show every item as stale, until it is re-run on `h2`

#### Scenario: Not-applicable blocking item
- **GIVEN** a generic profile with no pin template, whose pin item is blocking and `not-applicable`, and every other blocking item `pass`
- **WHEN** `ready` is evaluated
- **THEN** the run SHALL be `ready` (see Q-TAPEOUT-80)

#### Scenario: Warning on a blocking item
- **GIVEN** a run whose blocking fill item is `warning` because fill freshness is unknown, and every other blocking item `pass`
- **WHEN** `ready` is evaluated
- **THEN** the run SHALL NOT be `ready`, and the fill item SHALL be listed as blocking (see Q-TAPEOUT-81)

### Requirement: Default check order
The default checklist SHALL run in this order. A program profile MAY drop items marked optional, add program items, or reorder them to match the program's own precheck:

1. GDS readable and single top cell
2. Top-cell name
3. Database unit and origin
4. Die size, boundary layer, and shapes inside the boundary
5. Cell-name legality and uniqueness
6. Layer-map sanity and forbidden layers
7. Zero-area shapes and zero-length paths
8. Off-grid vertices
9. Seal ring presence (where required)
10. Fill presence and freshness (where required)
11. Density
12. Pins and power pins
13. Magic DRC (full style)
14. KLayout DRC decks (external)
15. Antenna
16. LVS
17. Electromigration and IR drop (optional; capability `reliability-em-check`)

When a profile leaves out a non-optional item (items 1 to 8), that item SHALL be inserted back before the first later default item of the profile, or at the end when there is none; the profile SHALL NOT be refused for it.

Cheap structural checks SHALL run before DRC. A blocking failure in items 1 to 3 SHALL stop the run, because later items depend on a valid top cell. Every other failure SHALL let the run continue, so that all problems are reported at once.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15)

#### Scenario: Continue after DRC failure
- **GIVEN** a design with Magic DRC errors and an over-density window
- **WHEN** sign-off runs
- **THEN** both the DRC item and the density item SHALL be reported as `fail` in one run

#### Scenario: Stop on missing top cell
- **GIVEN** a GDS with two top-level structures
- **WHEN** sign-off runs
- **THEN** item 1 SHALL fail, listing both names, and items 2 to 16 SHALL be `not-run`

#### Scenario: Required item missing from a profile
- **GIVEN** a profile whose checks are `top-cell`, `boundary`, `magic-drc` and one deck item
- **WHEN** the run order is built
- **THEN** `top-name` and `units-origin` SHALL be inserted before `boundary`, and `cell-names`, `layers`, `zero-area` and `off-grid` before `magic-drc` (see Q-TAPEOUT-82)

### Requirement: Top-cell rules
The submitted GDS SHALL have exactly one top-level structure, meaning a structure that no other structure references. If there are zero or several, the item SHALL fail and list their names. When the profile specifies a top-cell name, the name SHALL be equal to it. The profile may give a literal name, or a pattern such as `tt_um_*`. When the profile requires it, the name SHALL also equal the file stem.

The structural pass SHALL require strict framing: an element outside a structure, a missing ENDEL or ENDSTR, or a stream without ENDLIB SHALL fail item 1 with TAPEOUT-SIGNOFF-100 (see Q-TAPEOUT-85). Undefined references and reference cycles SHALL be reported as notes on item 1 and SHALL NOT change its result (see Q-TAPEOUT-89). When the name must equal the file stem, the failure message SHALL be `expected <stem>, got <top>` (see Q-TAPEOUT-84).

For profiles that require it, the top cell's bounding box SHALL have its lower-left corner at (0, 0), and the database unit SHALL be 0.001 µm. In GDS terms, the UNITS record's user unit SHALL be 0.001 and its database unit 1e-9 m.

Compatibility: behavioral

(mpw_precheck ref: checks/topcell_check/topcell.py:1-40; ws-precheck ref: scripts/klayout/check_size.py:30-45; tt ref: precheck/precheck.py:172-183, precheck/precheck.py:449-452)

#### Scenario: Wrong top name for Tiny Tapeout
- **GIVEN** the profile requires top `tt_um_alice_counter`, and the GDS top is `counter`
- **WHEN** sign-off runs
- **THEN** the top-name item SHALL fail with `expected tt_um_alice_counter, got counter`

#### Scenario: Malformed stream framing
- **GIVEN** a GDS stream whose last structure has no ENDSTR record
- **WHEN** sign-off runs
- **THEN** item 1 SHALL fail with TAPEOUT-SIGNOFF-100, and items 2 to 16 SHALL be `not-run`

### Requirement: Cell-name legality and uniqueness
Every structure name in the GDS SHALL be checked, including the top and every subcell:
- It SHALL NOT contain `#` or `/`.
- It SHALL be at most 32 characters when the profile sets the classic GDS limit.
- It SHALL appear in at most one STRNAME record.

A name violation SHALL fail the item and list every offending name. The checklist SHALL also warn when two cells that are different in content were exported under names that differ only in case. It SHALL report every name that Hefesto renamed on export to avoid a collision (capability `gds-write` structure naming). When the profile requires submission-unique names, every non-PDK cell name SHALL carry the profile's prefix. Examples are cells merged into a shuttle-level GDS, such as Tiny Tapeout tiles or IHP shared reticles. The prefix may be the top-cell name or a user prefix. PDK library cells, recognised by the installed `libs.ref` names, SHALL be exempt. A cell SHALL count as a library cell when its name starts with a `libs.ref` library name, or with that library's family namespace: the library name up to and including its first `_`, for example `sg13g2_` for `sg13g2_stdcell` (see Q-TAPEOUT-83).

Compatibility: behavioral

(tt ref: precheck/precheck.py:306-316; mpw_precheck ref: checks/illegal_cellname_check/illegal_cellname.py:1-45)

#### Scenario: Slash in subcell name
- **GIVEN** a GDS with structure `top/inv`
- **WHEN** sign-off runs
- **THEN** the item SHALL fail with `Cell name top/inv contains invalid character '/'`

#### Scenario: Prefix rule
- **GIVEN** a Tiny Tapeout profile with prefix rule on, top `tt_um_bob_x`, and user subcell `adder`
- **WHEN** sign-off runs
- **THEN** the item SHALL warn that `adder` does not start with `tt_um_bob_x_`, and SHALL offer to rename it

#### Scenario: PDK library cells of IHP are exempt by their family namespace
- **GIVEN** an IHP profile with the prefix rule on and installed library `sg13g2_stdcell`
- **WHEN** the GDS has subcell `sg13g2_inv_1`
- **THEN** the prefix rule SHALL NOT report it

### Requirement: Layer-map sanity
Every (layer, datatype) and (layer, texttype) pair used in the GDS SHALL appear in the PDK profile's valid-layer list. This list is derived from the PDK's layer properties file, for example `sky130A.lyp`, `sg13g2.lyp` or `gf180mcu.lyp`. Pairs not in the list SHALL fail the item and be listed. Pairs in the profile's forbidden list SHALL fail separately. Examples of forbidden layers:
- sky130 Tiny Tapeout: `met5.*`
- ihp-sg13g2 Tiny Tapeout: `TopMetal2.*`
- gf180mcuD Tiny Tapeout and wafer.space: anything above Metal5, such as `MetalTop`

The checklist SHALL also report:
- Magic layout types that had no GDS mapping in the active output style, and were therefore silently dropped on export
- GDS layers present on input that the active input style did not read

Compatibility: behavioral

(tt ref: precheck/precheck.py:184-190, precheck/precheck.py:283-303, precheck/tech_data.py:205-226; ws-precheck ref: scripts/klayout/check_size.py:46-62)

#### Scenario: Unknown datatype
- **GIVEN** a sky130 GDS containing shapes on 68/99 that are not listed as valid for the profile
- **WHEN** sign-off runs
- **THEN** the layer-map item SHALL fail and list `(68, 99)`

### Requirement: Boundary and size
When the profile defines a die area, the top cell's bounding box SHALL equal it exactly. It is compared in integer nanometres, truncating µm·1000. When the box differs:
- if any edge lies outside the die area, the result SHALL be "Shapes outside project area"
- otherwise it SHALL be "Boundary layer doesn't cover project area"

The top cell's bounding box SHALL include text positions. Path outlines SHALL be exact for Manhattan segments, with interior joins extended by the half-width; non-Manhattan transforms and segments SHALL be rounded outward (see Q-TAPEOUT-86).

When the profile names a boundary layer, there SHALL be a rectangle on that layer in the top cell exactly equal to the die area. Examples are sky130 and IHP `prBoundary.boundary`, and gf180mcu `PR_bndry`.

For wafer.space, the slot size SHALL be computed from the user die `(3880 + 2·26) µm × (5070 + 2·26) µm`, divided by `div_x` and `div_y`, with saw-street allowance 60 µm: `slot = (die − (div − 1)·60)/div`. The divisors for slots `1x1`, `0p5x1`, `1x0p5` and `0p5x0p5` are (1,1), (2,1), (1,2) and (2,2).

Compatibility: behavioral

(tt ref: precheck/precheck.py:192-237; ws-precheck ref: scripts/klayout/check_size.py:8-16, scripts/klayout/check_size.py:75-110)

#### Scenario: wafer.space half slot
- **WHEN** the wafer.space slot is `0p5x1`
- **THEN** the required width SHALL be (3932 − 60)/2 = 1936 µm, and the required height SHALL be 5122 µm

#### Scenario: Shape outside tile
- **GIVEN** a Tiny Tapeout sky130 1x1 tile with die area 161.00 µm × 111.52 µm, and a metal shape reaching x = 161.20 µm
- **WHEN** sign-off runs
- **THEN** the boundary item SHALL fail with "Shapes outside project area"

### Requirement: Zero-area and off-grid geometry
The checklist SHALL fail on any BOUNDARY or BOX element of zero area, and on any PATH whose points are all identical. It SHALL also fail on any vertex not on the PDK manufacturing grid (5 nm for sky130, gf180mcu and IHP). Each offender SHALL be reported with its structure, layer and coordinates. The off-grid check SHALL test the vertices of BOUNDARY and BOX elements and of PATH centerlines; text positions and reference origins SHALL NOT be tested (see Q-TAPEOUT-87). An OASIS shape repetition of more than 16 instances SHALL be checked through its extreme and first-step instances without expansion, and its offenders SHALL be counted per representative instance (see Q-TAPEOUT-88). Hefesto's own GDS writer never produces zero-area elements. These checks guard against imported or verbatim-copied cells.

Compatibility: behavioral

(mpw_precheck ref: checks/drc_checks/klayout/zeroarea.rb.drc:1-60; tt ref: precheck/precheck.py:120-121)

#### Scenario: Degenerate path in vendor GDS
- **GIVEN** a verbatim-copied vendor cell with a two-point path whose points are equal
- **WHEN** sign-off runs
- **THEN** the zero-area item SHALL fail, naming that cell and layer

#### Scenario: Text off grid
- **GIVEN** a 5 nm grid and a text whose position is at x = 0.003 µm, and every shape vertex on the grid
- **WHEN** sign-off runs
- **THEN** the off-grid item SHALL pass

### Requirement: Pin and power-pin checks
When the profile supplies a pin template, the pin check SHALL compare the submitted LEF and GDS pins against the template. A pin template is a DEF giving pin names, layers and rectangles. The comparison SHALL check:
- every template pin is present
- each pin has the same layer and rectangle as the template
- no extra pins are present
- pin shapes lie on the profile's allowed pin layers (for example sky130 met1–met4 `.pin` datatype 16)

The power-pin check SHALL verify that the required power and ground pins exist in both the Verilog and the LEF. Examples are `VGND` and `VDPWR`, plus `VAPWR` only when the project declares analog power. In the LEF, power pins SHALL be declared `USE POWER` and ground pins `USE GROUND`.

Compatibility: behavioral

(tt ref: precheck/pin_check.py:123-300, precheck/precheck.py:240-280)

#### Scenario: Missing USE GROUND
- **GIVEN** a LEF where `PIN VGND` has no `USE GROUND ;`
- **WHEN** sign-off runs
- **THEN** the power-pin item SHALL fail with `VGND does not have a corresponding 'USE GROUND ;'`

#### Scenario: Power pins are not extra pins
- **GIVEN** a Tiny Tapeout template without power pins, and a LEF with `VGND` (`USE GROUND`) and `VDPWR` (`USE POWER`) besides the template's pins
- **WHEN** sign-off runs
- **THEN** the pin item SHALL NOT report `VGND` or `VDPWR` as extra pins, and the power-pin item SHALL require `USE GROUND` for `VGND` and `USE POWER` for `VDPWR` (see Q-TAPEOUT-195)

#### Scenario: LEF rectangle with a mask number
- **GIVEN** a LEF pin port `RECT MASK 2 0.850 1.500 1.150 2.500 ;`
- **WHEN** the pin item reads it
- **THEN** the shape SHALL be 0.850 1.500 1.150 2.500 µm; the mask number SHALL NOT be read as a coordinate

### Requirement: Magic DRC sign-off run
The Magic DRC item SHALL run Hefesto's DRC engine (capability `drc-engine`) on the submitted GDS. The GDS is read back with mask hints enabled. The run loads the top cell expanded, with Euclidean distance on and DRC style `drc(full)`, and performs a complete check of the whole cell. The result SHALL be the list of (rule text, error rectangles) of `drc listall why` (capability `drc-commands`). A text report SHALL be produced in this format:

```
<top>
----------------------------------------
<rule why text>
----------------------------------------
 x1 y1 x2 y2            # each scaled by the output scale, printf " %.3f %.3f %.3f %.3f"
...
----------------------------------------
[INFO]: COUNT: <n>
[INFO]: Should be divided by 3 or 4
```

The item SHALL pass when `n = 0`. For every PDK, Hefesto SHALL present Magic DRC as necessary for sign-off, but not as sufficient when the program profile also lists KLayout decks (see Requirement: Position on KLayout DRC decks). Some programs run Magic DRC as non-gating, for example wafer.space, which ignores Magic DRC errors. For those programs the item's severity SHALL be `warning`.

Compatibility: behavioral

(tt ref: precheck/magic_drc.tcl:17-75; mpw_precheck ref: check_manager/__init__.py:448-472; ws-precheck ref: precheck.py:462-464, precheck.py:524-527)

#### Scenario: Clean sky130 tile
- **GIVEN** a DRC-clean sky130A layout
- **WHEN** the Magic DRC item runs
- **THEN** the report SHALL end with `[INFO]: COUNT: 0`, and the item SHALL pass

#### Scenario: Non-gating for wafer.space
- **GIVEN** a gf180mcuD design for wafer.space with 3 Magic DRC errors and a clean KLayout run
- **WHEN** sign-off runs
- **THEN** the Magic DRC item SHALL be `warning` and SHALL not block `ready`

#### Scenario: Technology without drc(full)
- **GIVEN** a technology whose DRC section has no style `drc(full)`
- **WHEN** the Magic DRC item runs
- **THEN** it SHALL check with the technology's current style, as Magic does, and SHALL add a note that `drc(full)` was not available (TAPEOUT-SIGNOFF-256, see Q-TAPEOUT-192)

### Requirement: Position on KLayout DRC decks
Hefesto SHALL implement Magic's DRC exactly. It SHALL NOT claim that Magic DRC replaces a foundry or shuttle KLayout deck. Each program profile SHALL list the KLayout decks that its precheck gates on, each with its deck path within the pinned PDK and its `-rd` variables:

| PDK / program | KLayout decks gating sign-off | Magic DRC |
|---|---|---|
| sky130 (Caravel precheck, Tiny Tapeout) | `sky130A_mr.drc` FEOL, BEOL, offgrid; pin-label-overlap; zero-area; met min clear-area density | gating |
| gf180mcuD (Tiny Tapeout, Caravel precheck) | `gf180mcu.drc` (all except density and antenna); antenna; density | not run |
| gf180mcuD (wafer.space) | `gf180mcu.drc` DRC, antenna, density; zero-area | run, non-gating |
| ihp-sg13g2 / sg13cmos5l (Tiny Tapeout, IHP MPW) | `ihp-sg13g2.drc` or `ihp-sg13cmos5l.drc`, density deck | not run |

On Linux and macOS, Hefesto SHALL be able to run a listed deck as an external process. This uses a user-installed `klayout` executable with batch flags, the deck from the pinned PDK, and the profile's variables. The result database (`.lyrdb`) SHALL be imported as checklist results, with markers browsable on the canvas. The item SHALL be `external`, and SHALL become `pass` or `fail` from the imported report. The report's input hash SHALL be recorded. Hefesto SHALL NOT link or bundle KLayout code (decision P-18; see Q-TAPEOUT-1 for the license and iPadOS constraints).

On iPadOS, and on desktop without `klayout`, each deck item SHALL be `not-run`. Such a run SHALL NOT be `ready` for a program whose profile marks that deck as gating. A run can become `ready` when the user attaches a `.lyrdb` report produced elsewhere and that report names the same input hash or the same top cell and file size.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-18; mpw_precheck ref: check_manager/__init__.py:240-270, check_manager/__init__.py:587-610; tt ref: precheck/precheck.py:489-560; ws-precheck ref: precheck.py:437-470)

#### Scenario: gf180 on iPad
- **GIVEN** a gf180mcuD Tiny Tapeout project on iPadOS
- **WHEN** sign-off runs
- **THEN** the KLayout GF180MCU DRC and antenna items SHALL be `not-run`, the run SHALL not be `ready`, and Hefesto SHALL explain that these checks run on desktop or in the program's CI

#### Scenario: Imported deck report
- **GIVEN** desktop with `klayout` installed and an ihp-sg13g2 project
- **WHEN** the KLayout SG13G2 DRC item runs and reports 2 violations of `M2.b`
- **THEN** the item SHALL fail, and both markers SHALL be selectable on the canvas with rule `M2.b`

### Requirement: Antenna check item
For PDKs whose profile marks Magic antenna checking as supported, the antenna item SHALL run Hefesto's antenna check (capability `antenna-check`) on the extracted layout of the top cell. It SHALL pass when no violations are reported. sky130 is such a PDK, and its PDK tech file defines the antenna rules. For gf180mcuD, the gating antenna check is a KLayout deck. Hefesto's Magic antenna check MAY run there as an advisory `warning` item. The gating item SHALL follow the KLayout deck position.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15)

#### Scenario: Advisory antenna on gf180
- **GIVEN** a gf180mcuD design with one Magic antenna violation
- **WHEN** sign-off runs on desktop without `klayout`
- **THEN** the Magic antenna item SHALL be `warning`, and the KLayout antenna item SHALL be `not-run`

### Requirement: Density, fill and seal ring items
The density item SHALL run every density rule in the PDK profile (capability `tapeout-fill-and-density`), and SHALL fail if any blocking rule fails. The fill item SHALL fail if:
- the profile requires fill and no fill cell exists, or
- the fill is stale

When the session wrote the input with `gds write` and the written cell had fill, the fill item SHALL use the fill status of that cell at the write. The file is identified by its SHA-256. For any other file the freshness stays unknown (see Q-TAPEOUT-344). Rules the density check does not measure SHALL be named in the density item's messages as not measured.

The seal ring item SHALL fail if the profile requires a seal ring and none is found. A seal ring is found through the recipe's marker layer or the generated seal ring cell.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15)

#### Scenario: wafer.space without seal ring
- **GIVEN** a gf180mcuD wafer.space design without layer 167/5
- **WHEN** sign-off runs
- **THEN** the seal ring item SHALL fail with a message that the program requires a seal ring

#### Scenario: Seal ring found by the seal ring query
- **GIVEN** a profile that requires a seal ring, and a sky130 layout whose top cell places `advSeal_6um_gen`
- **WHEN** sign-off runs with the seal ring provider
- **THEN** the seal ring item SHALL pass naming the recipe and the instance, with the ring's outer and inner rectangles as markers; a layout the query does not recognise SHALL be decided by the record rule (see Q-TAPEOUT-322)

#### Scenario: Density by the density check
- **GIVEN** a sky130 layout smaller than the 700 um density grid
- **WHEN** sign-off runs with the density provider
- **THEN** the density item SHALL be `not-run` with the density check's TAPEOUT-DENSITY-001, in both magic-compat modes; on a layout the check measures, the item SHALL pass or fail with the check's verdict and link the density reports as evidence (see Q-TAPEOUT-323)

#### Scenario: Fill status of a file this session wrote
- **GIVEN** a profile that requires fill, and a layout with current fill written by `gds write a.gds`, then edited and written by `gds write b.gds`
- **WHEN** `signoff run` checks each file in the same session
- **THEN** the fill item SHALL pass for `a.gds` and fail as stale for `b.gds`; in another session, or after the file changed, it SHALL be a `warning` that freshness is unknown (see Q-TAPEOUT-344)

### Requirement: LVS item
The LVS item SHALL run Hefesto's built-in LVS (capability `lvs-command`). It compares the netlist extracted from the submitted layout against the user's reference netlist, using the PDK's setup file. The item SHALL pass only on a unique match. The profile decides whether LVS is blocking. It is blocking for Caravel and wafer.space. It is optional for Tiny Tapeout digital tiles, because the program verifies them in its own flow. Hefesto SHALL treat KLayout LVS decks like DRC decks: an external desktop item with report import.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15)

#### Scenario: LVS mismatch
- **WHEN** the extracted netlist has one net fewer than the reference
- **THEN** the LVS item SHALL fail, and link to the LVS report (capability `lvs-reports`)

#### Scenario: LVS file without pairs
- **GIVEN** an `lvs -json` file that lists no compared pair
- **WHEN** the LVS item reads it
- **THEN** the item SHALL NOT pass; it passes only when every listed pair has equal device and net counts, no bad nets, bad elements or property errors and equal pin lists (see Q-TAPEOUT-193)

#### Scenario: LVS file with device pin lists
- **GIVEN** an `lvs -json` file that starts with the pin comparisons of the device classes (objects with only `pins`) and then the pair `buf` vs `buf` with a merged net
- **WHEN** the LVS item reads it
- **THEN** the device classes with equal pins SHALL carry no pair, and the item SHALL fail on the `buf` pair; a device class whose pins differ SHALL fail the item too (see Q-TAPEOUT-327)

### Requirement: Waivers
A user MAY waive a failing item, or individual DRC markers, with a free-text reason. Waivers SHALL be stored in the project, keyed by item id, rule and marker geometry, and SHALL be shown in every report. A profile SHALL declare which items accept waivers. Items that the program's own precheck enforces SHALL NOT accept waivers toward `ready`. A waiver SHALL lapse when the waived marker no longer matches the input geometry.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15)

#### Scenario: Unwaivable precheck item
- **GIVEN** a Tiny Tapeout profile
- **WHEN** the user tries to waive the boundary item
- **THEN** Hefesto SHALL refuse, explaining that the program's precheck enforces it

### Requirement: Sign-off reports
Every run SHALL write, in the project's `signoff/<run-id>/` folder:
- `results.json` holding:
  - the input SHA-256, PDK family, variant and version hash, profile id and version, and Hefesto version
  - per item: id, result, duration, messages and evidence file paths
- `results.md`, a table `| Check | Result |` with one row per item, in run order
- `results.xml`, a JUnit `testsuites`/`testsuite`/`testcase` file, with an `error` element for each failed item
- each item's own report, for example the Magic DRC text report, the density JSON and imported `.lyrdb` files

Reports SHALL be deterministic for identical inputs, apart from timestamps and durations.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15; tt ref: precheck/precheck.py:600-640)

#### Scenario: CI-friendly output
- **WHEN** sign-off runs headless on desktop
- **THEN** `results.xml` SHALL contain one `testcase` per item, and the process SHALL exit non-zero if the run is not `ready`

### Requirement: Sign-off input identity and freshness
The input SHA-256 SHALL be computed over the file bytes exactly as submitted. For a `.gds.gz` input, the SHA-256 of the decompressed stream SHALL also be recorded. An OASIS input SHALL be decoded with Hefesto's OASIS codec, and the record-level items SHALL run on its decoded cells and elements with the same checks as GDS records, naming offenders with the OASIS cell names.

The run key SHALL be the input SHA-256, the PDK family, variant and version hash, and the profile id and version. A change to any part of the run key SHALL make every item stale. Each item SHALL also record a fingerprint of its other inputs: the SHA-256 of each extra file it read (reference netlist, LEF, Verilog, pin template, deck), the deck path, the `-rd` variables and the KLayout version string. A change to an item's fingerprint SHALL make only that item stale. A change to the waiver store SHALL re-evaluate `ready` without re-running items. Editing the open layout without exporting again SHALL NOT make results stale; the desktop SHALL show that the open layout differs from the signed-off file. A different Hefesto version SHALL be recorded and shown, and SHALL NOT make results stale.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15; see Q-TAPEOUT-53, Q-TAPEOUT-54)

#### Scenario: Compressed input
- **GIVEN** `top.gds.gz` whose decompressed stream equals `top.gds`
- **WHEN** sign-off runs on each file
- **THEN** the two runs SHALL have different input hashes and the same recorded decompressed hash

#### Scenario: New reference netlist
- **GIVEN** a `ready` run whose LVS item read reference netlist `n1`
- **WHEN** the reference netlist file changes
- **THEN** only the LVS item SHALL be shown as stale, and the run SHALL no longer be `ready`

### Requirement: Sign-off run isolation and execution
Each run SHALL use its own sign-off session: a fresh editor state with the technology of the pinned PDK, in which the input is read back. The user's open layout, undo history and DRC state SHALL NOT be changed by a run. Items SHALL run one after another in profile order, off the UI thread, and the run SHALL be cancellable between items and inside the Magic DRC, antenna, LVS and KLayout items. A cancelled run SHALL be recorded as `incomplete` and SHALL never count as the current run.

The structural items (items 1 to 8, and the record-based presence checks of items 9 and 10) SHALL read the GDS records (or the decoded OASIS elements) in one streaming pass, not the imported layout. The pass SHALL keep only the structure table (names, references, per-structure bounding boxes and layer pairs), so that its memory grows with the number of structures and references and not with the number of shapes.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15; see Q-TAPEOUT-57, Q-TAPEOUT-58)

#### Scenario: Open layout untouched
- **GIVEN** an open layout with unsaved edits and an undo history
- **WHEN** a sign-off run reads its exported GDS back and runs Magic DRC
- **THEN** the open layout, its undo history and its DRC markers SHALL be unchanged

#### Scenario: Degenerate path seen on records
- **GIVEN** a GDS with a two-point path whose points are equal, which the GDS reader drops on import
- **WHEN** sign-off runs
- **THEN** the zero-area item SHALL report that path

### Requirement: Export-dependent findings
The dropped-type finding of "Layer-map sanity" SHALL be computed from the loaded layout and the active `cifoutput` style when the session has the checked top cell loaded. The renamed-name finding of "Cell-name legality and uniqueness" SHALL come from the `gds write` messages of the export that produced the file, when that export happened in the same session and its output hash equals the input hash. The unread-input-layer finding SHALL come from the Magic DRC item's read-back. When the source of a finding is not available, the finding SHALL be `not-applicable` with its reason, and SHALL NOT be reported as a pass.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15; see Q-TAPEOUT-59)

#### Scenario: Headless run of a foreign file
- **WHEN** sign-off runs headless on a GDS that this session did not export
- **THEN** the renamed-name and dropped-type findings SHALL be `not-applicable` with the reason "file not exported in this session"

#### Scenario: A renamed cell turns a passing item into a warning
- **GIVEN** a run started from the session whose last `gds write` produced the input and renamed one cell, and a cell-name item that otherwise passes
- **WHEN** sign-off runs
- **THEN** the cell-name item SHALL be `warning` and list the renamed cell; the dropped-type and unread-layer findings SHALL appear as messages of the layer and Magic DRC items (see Q-TAPEOUT-190)

### Requirement: Checklist profiles
The checklist SHALL read the program profile of capability `tapeout-shuttle-packages` (Requirement "Program profile format"). It uses:
- the id and version, the PDK family and variants
- the top rule, the die area and the boundary layer
- the valid and forbidden layers, the pin layers, the power pins and the pin template
- the required flags
- the ordered checks, each with severity, waivable flag, program check name and, for a deck item, its deck, `-rd` variables and informational categories
- the seal ring marker layer and cell names, and the manufacturing grid

The manufacturing grid, the informational categories, the seal ring marker layer and cell names, and the pin template SHALL be optional profile fields. When a profile omits them, the built-in per-family defaults SHALL apply. A profile SHALL also be loadable from a JSON file given to the `signoff` command.

A profile SHALL be refused (TAPEOUT-SIGNOFF-004) when a slot without a generator lacks a width or height above 0. It SHALL be refused (TAPEOUT-SIGNOFF-007) when a check id is neither a default item id nor `klayout:<name>` and the check sets neither `external` nor `program_name`.

Hefesto SHALL provide one generic profile per supported PDK (`generic-sky130`, `generic-gf180mcu`, `generic-ihp-sg13g2`), used when no program is selected. A generic profile SHALL have:
- the default check order, no top rule and no die area
- Magic DRC gating on sky130 and `warning` elsewhere
- the KLayout decks of Requirement "Position on KLayout DRC decks" for its PDK, as gating items
- antenna as in Requirement "Antenna check item"
- no seal ring or fill requirement
- LVS blocking when a reference netlist is set, and `not-applicable` otherwise
- every item waivable

The manufacturing grid SHALL come from a built-in table per PDK family (5 nm for sky130, gf180mcu, ihp-sg13g2 and sg13cmos5l), unless the profile overrides it. The valid-layer list SHALL be read from the pinned PDK's `.lyp` file, then the profile's additions and forbidden entries SHALL apply. When the `.lyp` file is missing, the layer item SHALL be `not-run` and SHALL name the path it looked for.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15; see Q-TAPEOUT-60, Q-TAPEOUT-65, Q-TAPEOUT-94)

#### Scenario: No program selected
- **GIVEN** a gf180mcuD project with no program profile, on desktop without `klayout`
- **WHEN** sign-off runs
- **THEN** the run SHALL use `generic-gf180mcu`, the Magic DRC item SHALL have severity `warning`, the KLayout DRC item SHALL be `not-run`, and the run SHALL not be `ready`

#### Scenario: A slot without a size
- **GIVEN** a profile slot `1x1` with no `generator` and no `height_um`
- **WHEN** the profile is loaded
- **THEN** Hefesto SHALL refuse it with TAPEOUT-SIGNOFF-004 naming `slots[0]`, instead of checking the design against a 0 x 0 die

#### Scenario: Unknown check id
- **GIVEN** a profile whose checks list `{"id": "top_cell"}`, with no `external` or `program_name`
- **WHEN** the profile is loaded
- **THEN** Hefesto SHALL refuse it with TAPEOUT-SIGNOFF-007 naming `checks[0].id`; the same id with a `program_name` SHALL load

#### Scenario: Program profile by id
- **GIVEN** the shuttle change's built-in program profile `tinytapeout-sky130A`, whose checks include `boundary-check` (not waivable) and the deck `klayout-feol`
- **WHEN** `signoff run -profile tinytapeout-sky130A` runs
- **THEN** the profile SHALL be read with the program profile reader and mapped to the checklist: `boundary-check` SHALL be the `boundary` item, not waivable; `klayout-feol` SHALL be the item `klayout:klayout-feol` with its deck and `-rd` variables; the program's `error` severity SHALL be blocking (see Q-TAPEOUT-320)

### Requirement: Results from other capabilities
The density, fill, seal ring, LVS and electromigration items SHALL obtain their results through provider interfaces defined by the checklist, which the providing capabilities implement. When no provider is available:
- the density item and the electromigration and IR-drop item SHALL be `not-run`, with the message that the check is not available in this build
- fill presence SHALL be checked on the GDS records (a structure named `<top>_fill_pattern` or `<top>_fill` instanced by the top cell), and fill freshness SHALL be a `warning` that freshness is unknown
- the seal ring SHALL be found on the GDS records with the rule of capability `tapeout-seal-ring` (Requirement "Seal ring recognition"), extended by the cell names in the profile's seal ring cell list

Fill and seal ring cells SHALL be recognised by name only as direct children of the top cell; a seal ring marker layer SHALL be searched across the whole top hierarchy (see Q-TAPEOUT-90).

The LVS item SHALL run the built-in `lvs` command in the sign-off session and read its JSON file (capability `lvs-reports`). When no reference netlist is set, the LVS item SHALL be `not-applicable` when the profile marks LVS optional, and `not-run`, naming the setting to fix, when the profile marks LVS required (see Q-TAPEOUT-92).

The pin template SHALL come from the profile, and the LEF and Verilog files from the run request. DEF and LEF SHALL be read with Hefesto's `def read` and `lef read` readers, and Verilog ports with Hefesto's Verilog netlist reader. When the profile has no pin template, the pin item SHALL be `not-applicable`. When the profile requires a LEF or Verilog file that was not given, the item SHALL fail with "required file not provided".

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15; see Q-TAPEOUT-64, Q-TAPEOUT-69)

#### Scenario: Density provider missing
- **GIVEN** a build without a density provider, and a profile whose density item is blocking
- **WHEN** sign-off runs
- **THEN** the density item SHALL be `not-run`, and the run SHALL not be `ready`

#### Scenario: Seal ring by marker layer
- **GIVEN** a wafer.space profile, and a GDS with a shape on 167/5 in a subcell of the top cell
- **WHEN** sign-off runs without a seal ring provider
- **THEN** the seal ring item SHALL pass

#### Scenario: Seal ring cell below the top
- **GIVEN** a profile that requires a seal ring, and a GDS whose cell `sealring_complete` is placed inside a subcell of the top cell rather than by the top cell
- **WHEN** sign-off runs without a seal ring provider
- **THEN** the seal ring item SHALL fail

#### Scenario: No reference netlist on a generic profile
- **GIVEN** a generic profile and no reference netlist
- **WHEN** sign-off runs
- **THEN** the LVS item SHALL be `not-applicable`

### Requirement: KLayout deck invocation and report import
Hefesto SHALL find `klayout` through the setting `signoff.klayout_path`, else on `PATH`, and SHALL record the output of `klayout -v` in the run. A deck SHALL be started with an argument vector, never through a shell: `-b -r <deck> -rd input=<file> -rd report=<lyrdb> -rd topcell=<top>`, followed by the profile's `-rd` variables. A profile SHALL NOT set `input`, `report` or `topcell`. Variable names SHALL match `[A-Za-z_][A-Za-z0-9_]*`, and values SHALL contain no NUL or newline. The deck and the child's `PDK_ROOT` SHALL come from the private per-run PDK root (see Q-TAPEOUT-14). The working directory SHALL be `signoff/<run-id>/klayout/<item-id>/`, which SHALL also keep the deck's stdout and stderr logs.

A deck SHALL time out after the setting `signoff.klayout_timeout_s` (default 4 hours). Cancelling SHALL stop the deck and its child processes. A non-zero exit or a missing report SHALL fail the item, with the log tail. A timeout or a cancel SHALL make the item `not-run`.

Each `.lyrdb` item SHALL become a marker with its category path as the rule, its cell, and its geometry converted to the input's database units. Categories that the profile lists as informational SHALL be reported without failing the item. Every deck run by Hefesto SHALL write `<report>.meta.json` beside the report, with the input SHA-256 and file size.

An attached report SHALL be accepted when its sidecar names the input SHA-256. It SHALL also be accepted when its top cell equals the input's top cell and the input's file size equals the size that its sidecar records, or, without a sidecar, the size of the file that its `<original-file>` names when that file is readable beside the report. It SHALL then be marked "matched by top cell and size". Any other report SHALL be refused with the reason.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-18; see Q-TAPEOUT-61, Q-TAPEOUT-62)

#### Scenario: Reserved variable in a profile
- **GIVEN** a profile whose deck item sets `-rd input=other.gds`
- **WHEN** the profile is loaded
- **THEN** Hefesto SHALL refuse the profile, naming the reserved variable

#### Scenario: Foreign report with a different top cell
- **GIVEN** an iPadOS project with top `chip_top`
- **WHEN** the user attaches a `.lyrdb` whose top cell is `chip_core`
- **THEN** Hefesto SHALL refuse the report, and the deck item SHALL stay `not-run`

#### Scenario: Report item without geometry
- **GIVEN** a `.lyrdb` item whose only value is `float: 1.5`, in a category that is not informational
- **WHEN** the report is imported
- **THEN** the item SHALL still give one marker, and the deck item SHALL fail (see Q-TAPEOUT-194)

#### Scenario: Deck child processes
- **GIVEN** a deck that starts a child process and exits
- **WHEN** the deck item finishes, times out or is cancelled
- **THEN** no process of the deck's process group SHALL be left running (see Q-TAPEOUT-196)

### Requirement: Waiver store
Waivers SHALL be stored in `signoff/waivers.json`, sorted by item id, rule and geometry. Each waiver SHALL have:
- a stable id, the item id and an optional rule
- an optional marker geometry, in integer database units of the top cell
- a non-empty reason of at most 4 096 bytes
- an author and a creation date

A marker waiver SHALL match only a marker of the same item and rule with exactly the same geometry. An item-level waiver SHALL record the SHA-256 of the item's sorted messages, and SHALL lapse when they change. Lapsed waivers SHALL stay in the file, SHALL be shown as lapsed in every report, and SHALL never count toward `ready`.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15; see Q-TAPEOUT-56)

#### Scenario: Marker moved by one grid unit
- **GIVEN** a waived DRC marker
- **WHEN** its geometry moves by 5 nm and sign-off runs again
- **THEN** the waiver SHALL be shown as lapsed, and the marker SHALL count as a failure

#### Scenario: Lapsed waiver in the reports
- **GIVEN** a marker waiver whose marker moved, and a second item whose failures are all covered by waivers
- **WHEN** the reports are written
- **THEN** `results.json` SHALL list each item's waivers with their state (`lapsed` for the first item, which stays `fail`), `results.md` SHALL list them in a Waivers table, `results.xml` SHALL name the lapsed waiver, and the covered item SHALL read `waived` while `results.json` keeps its `evaluated_result` (see Q-TAPEOUT-321)

### Requirement: Run folders and report details
The run id SHALL be `<UTC yyyymmddThhmmssZ>-<first 12 hex digits of the input SHA-256>`, with `-2`, `-3` and so on appended on a clash. `signoff/latest.json` SHALL name the newest completed run. The run folder SHALL be created exclusively, so that two runs started in the same second never share one. Runs SHALL be kept until the user deletes them. Every report file SHALL be written through a temporary file and a rename. When a final report or `latest.json` cannot be written, the run SHALL be `incomplete` with reason `write-failed`; it SHALL NOT be `ready`.

`results.json` SHALL carry `"schema": 1` and keys in a fixed order, with every timestamp, duration and host name inside a `timing` object. In `results.xml`:
- a blocking `fail` SHALL give an `error` element
- a `fail` of a warning item, and a `warning`, SHALL give a `system-out` element with the messages
- `not-run`, `not-applicable` and an unresolved `external` SHALL give a `skipped` element
- `waived` SHALL give a passing test case with a `waived` property
- the test suite's `errors` count SHALL equal the number of blocking failures

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15; see Q-TAPEOUT-55, Q-TAPEOUT-66, Q-TAPEOUT-96)

#### Scenario: Final reports cannot be written
- **GIVEN** a run whose items all pass, on a disk that fills up before the final `results.json` is written
- **WHEN** the run finishes
- **THEN** the run SHALL be `incomplete` with reason `write-failed`, SHALL NOT be `ready`, and `latest.json` SHALL NOT name it

#### Scenario: Deterministic reports
- **WHEN** sign-off runs twice on the same input, PDK pin and profile
- **THEN** the two `results.json` files SHALL be byte-identical once their `timing` objects are removed, and the `results.md` and `results.xml` files SHALL be identical apart from timestamps and durations

### Requirement: Sign-off command and headless mode
Hefesto SHALL provide the command `signoff` with these subcommands:
- `run [-profile <id|file>] [-pdk <variant>] [-out <dir>] [-lef <file>] [-verilog <file>] [-netlist <file>] <file>`
- `status [<run-id>]`, which returns `ready` or `not-ready` and the blocking item ids
- `list`, `report <run-id>`, `delete <run-id>` and `profiles`
- `waive <item> [-rule <rule>] [-marker <n>] -reason <text>` and `unwaive <waiver-id>`
- `attach <item> <report.lyrdb>`
- `panel`, which opens the desktop Sign-off panel; a host without one SHALL answer PLATFORM-UNSUPPORTED-001 (see Q-TAPEOUT-324)

Without `-pdk`, a run SHALL use the first variant of the profile that is installed, else the first one listed; the reports SHALL name the variant used (see Q-TAPEOUT-345).

The command-line tool SHALL accept `--signoff <file> [--profile <id|file>] [--pdk <variant>] [--out <dir>]`. It SHALL run headless and exit with:
- 0 when the run is `ready`
- 1 when the run completed but is not `ready`
- 2 on a usage or input error
- 3 when the run could not complete

`delete <run-id>` SHALL remove a symbolic link inside the run folder (or the run folder itself, when it is one) without following it. When a run's `profile.json`, or the reports rewritten after `waive` or `unwaive`, cannot be written, the command SHALL still succeed and SHALL report TAPEOUT-SIGNOFF-605 (a warning) naming the file.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15; see Q-TAPEOUT-67)

#### Scenario: Delete a run folder holding a link
- **GIVEN** a run folder that holds a symbolic link to a folder outside it
- **WHEN** `signoff delete <run-id>` runs
- **THEN** the run folder SHALL be removed and the link's target and its files SHALL be left untouched

#### Scenario: Reports that cannot be rewritten
- **GIVEN** a completed run whose `results.md` cannot be written
- **WHEN** `signoff waive <item> -reason <text>` runs
- **THEN** the waiver SHALL be stored, and the command SHALL succeed with TAPEOUT-SIGNOFF-605 instead of leaving `results.*` stale silently

#### Scenario: Unknown profile
- **WHEN** `hefesto-cli --signoff top.gds --profile no-such-profile` runs
- **THEN** it SHALL print the error and exit with status 2, and no run folder SHALL be created

#### Scenario: Default PDK variant
- **GIVEN** `generic-gf180mcu`, which lists `gf180mcuA` first, and a PDK store that has only `gf180mcuD`
- **WHEN** `hefesto-cli --signoff top.gds --profile generic-gf180mcu` runs
- **THEN** the run SHALL use and report `gf180mcuD`; `--pdk <variant>` SHALL name another one (see Q-TAPEOUT-345)

#### Scenario: Status of a run uses the profile it ran with
- **GIVEN** a run made with `signoff run -profile mine.json`, after which `mine.json` is changed
- **WHEN** `signoff status` runs
- **THEN** it SHALL evaluate the run with the profile text stored in the run folder (`profile.json`), not the changed file (see Q-TAPEOUT-191)

### Requirement: Sign-off panel
The desktop SHALL provide a dockable Sign-off panel, opened from Window > Sign-off and from the "Sign-off" row of the DRC panel. The panel SHALL provide:
- a profile picker, and the file to check (the project's last export by default)
- Run and Cancel, with per-item progress
- the checklist in run order, with result, severity and stale state
- per item: messages, markers selectable on the canvas, evidence files, and the waive and attach actions
- the run history, and an action that opens the report folder

The panel SHALL show a banner when the open layout differs from the signed-off file. Without `klayout`, it SHALL name the deck items that need a desktop with KLayout. The panel's view model SHALL have no toolkit dependency, so that the iPadOS shell can reuse it.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15; see Q-TAPEOUT-68)

#### Scenario: Select an imported marker
- **GIVEN** a run whose KLayout item imported a marker of rule `M2.b`, and the open layout has the checked top cell
- **WHEN** the user selects the marker in the panel
- **THEN** the canvas SHALL zoom to the marker and highlight it

#### Scenario: Open the panel from the menu
- **GIVEN** the desktop app
- **WHEN** the user chooses Window > Sign-off, or the Sign-off row of the DRC panel
- **THEN** `signoff panel` SHALL run and open the Sign-off panel; in `hefesto-cli` the same command SHALL fail with PLATFORM-UNSUPPORTED-001 (see Q-TAPEOUT-324)

### Requirement: Sign-off input safety and limits
Every file and argument the checklist reads SHALL be checked against these limits, in both `magic-compat` modes:
- GDS record pass: the `gds-read` record limits, at most 1 000 000 structures (names that only references introduce count too), at most 65 535 bytes per name, and at most 100 000 listed offenders and 100 000 listed messages per item (further offenders and messages are counted)
- OASIS structural pass: at most 1 000 000 000 list-repetition instances decoded per pass, each reuse of the modal repetition counted again
- `.lyrdb`: at most 512 MiB, 2 000 000 items, 100 000 categories and XML depth 64, with no DTD and no entities beyond the five predefined ones
- `.lyp`: at most 16 MiB and 10 000 layer entries
- `waivers.json`: at most 16 MiB and 100 000 entries
- checklist profile JSON: at most 4 MiB and nesting depth 64
- provider result files, and `results.json` read back: at most 256 MiB each, and `results.json` nesting depth 64
- run ids: at most 64 characters of `[0-9A-Za-z-]`
- KLayout logs: the last 1 MiB of stdout and of stderr
- pin inputs (`-lef`, the pin template DEF): at most 256 MiB each as read, lexed as they are parsed, and at most 1 048 576 pins and pin shapes (Q-TAPEOUT-249)

A file or input over a limit SHALL fail the item or be refused, with a diagnostic code that names the limit. It SHALL NOT crash, hang or truncate silently. A JSON file whose `schema` member is not the unsigned integer the reader expects (an array, a string, a boolean, a fraction or a number out of range) SHALL be refused as malformed, without converting the value.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15; see Q-TAPEOUT-63, Q-TAPEOUT-91, Q-TAPEOUT-95)

#### Scenario: Pin input over a limit
- **GIVEN** a pin template DEF with more than 1 048 576 pins, or a `-lef` file larger than 256 MiB
- **WHEN** the pin item runs, with `magic-compat` ON or OFF
- **THEN** the item SHALL fail with TAPEOUT-SIGNOFF-460 naming the limit, without holding the file's tokens in memory (Q-TAPEOUT-249)

#### Scenario: JSON schema member of the wrong type
- **GIVEN** a `waivers.json` or a report sidecar whose `schema` is `[1]`, `1e96`, `true` or `"1"`
- **WHEN** it is read, with `magic-compat` ON or OFF
- **THEN** it SHALL be refused with TAPEOUT-SIGNOFF-504 (waivers) or TAPEOUT-SIGNOFF-309 (sidecar), without throwing or converting the value

#### Scenario: Entity expansion in a report
- **GIVEN** a `.lyrdb` file with a DTD that defines nested entities
- **WHEN** the user attaches it
- **THEN** Hefesto SHALL refuse it with the code for the DTD limit, without expanding any entity

#### Scenario: Deeply nested profile
- **GIVEN** a checklist profile JSON nested 65 levels deep
- **WHEN** it is loaded
- **THEN** Hefesto SHALL refuse it with TAPEOUT-SIGNOFF-003, before parsing it

#### Scenario: Modal list repetition reused by many elements
- **GIVEN** an OASIS file whose first rectangle has a 1000-instance list repetition and whose next 50 rectangles reuse it through the modal repetition
- **WHEN** the structural pass reads it with a list-instance limit of 50 999
- **THEN** it SHALL stop with TAPEOUT-SIGNOFF-105; with a limit of 51 000 it SHALL read the file, reporting each large list by its first and extreme instances, and the top cell's bounding box SHALL be exact

#### Scenario: Oversized command word
- **WHEN** `signoff report` is given a run id of 4 097 bytes, or `signoff` is given 65 words
- **THEN** Hefesto SHALL refuse the command with TAPEOUT-SIGNOFF-602, in both `magic-compat` modes (see Q-TAPEOUT-197)
