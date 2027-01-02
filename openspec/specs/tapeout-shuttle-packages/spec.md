# Tapeout Shuttle Packages

## Purpose
Defines how Hefesto exports a design as a submission package for an open shuttle program. A package contains:
- the files the program requires, under the required names and folder layout
- the program's prechecks, reproduced so that the user sees the same pass or fail before submitting

Programs change their rules from run to run, so each program is described by a versioned program profile. Profiles are data, not code. They are distributed and updated through the same signed catalog as PDKs (capability `hefesto-pdk-manager`).

The checks themselves are capability `tapeout-signoff-checklist`. Fill and density are capability `tapeout-fill-and-density`. Seal rings are capability `tapeout-seal-ring`. GDS, LEF and DEF output are capabilities `gds-write`, `lef-write` and `def-write`. OASIS output is capability `oasis-write`.

Reference sources (read-only, never executed):
- Tiny Tapeout tt-support-tools @ `9d13ff3e3e6202090740110438c6a10c1d62ca0f` (`tt ref:`)
- ttsky-verilog-template @ `a42e6662fab316e93b4e26399e21d41664a460b7` (`tt-template ref:`)
- caravel_user_project @ `f534826abc72af4f9d467446b8b82c9471df68da` (`caravel ref:`)
- mpw_precheck @ `0941bdc1b62b5c3f99c8683bd11199d330af2ef3` (`mpw_precheck ref:`)
- wafer.space gf180mcu-precheck @ `9b4e7dab6af073d02b81ecc368069540d2f67db9` (`ws-precheck ref:`)
- gf180mcu-project-template @ `d99f6e1ba14e549e80d5d83e113fbd82ed37ed5c` (`ws-template ref:`)
- ChipFoundry cf-precheck @ `fd84d3a6ed6627a79eefb532963fb28049e89148` (`cf ref:`), read 2026-12-02
- ChipFoundry caravel_user_project @ `b510613cec367828966b37583f9090ac5ddb6491` (`cf-template ref:`), read 2026-12-02
- IHP-GmbH Open-Silicon-MPW @ `18b9e30fcc6d4cbb229099201ebb0ef562e82e42` (`ihp-mpw ref:`), read 2026-12-02
- wafer.space program page `https://wafer.space/` (`ws-page ref:`), read 2026-12-02 (GF180MCU Run 3)

Each profile records which of its facts were confirmed against these sources, and when (see Requirement: Program sources and verification). Facts that are not confirmed are marked unverified (Q-TAPEOUT-15). ChipFoundry continues the Caravel shuttles after Efabless (Q-TAPEOUT-19). IHP's open MPW takes designs as Git submodules of its Open-Silicon-MPW repository (Q-TAPEOUT-18).

## Requirements

### Requirement: Program profile format
A program profile SHALL be a JSON document with these fields:
- `id`, `version`, `title`, `url`
- `pdk`: family and allowed variants. Optionally, a required PDK version hash or a minimum version hash.
- `slots`: a list of `{name, width_um, height_um}` die areas, or the generator rule for them
- `top`: one of these naming rules
  - `{"literal": NAME}` (or a list of names, the first being the default)
  - `{"pattern": GLOB, "equals_file_stem": bool}`
  - `{"from_field": PATH}`
  - each form MAY carry `"default": NAME`, the name proposed when the user names no top (Q-TAPEOUT-107)
- `layers`:
  - `valid`, a list of layer/datatype pairs or names resolved through the PDK `.lyp`
  - `forbidden`: each entry a layer name with its GDS layer and datatype numbers; a layer number without a datatype forbids every datatype of that layer. An entry with a name only cannot be checked in the written GDS and SHALL be reported when a package is validated (TAPEOUT-SHUTTLE-330, Q-TAPEOUT-245).
  - `boundary` (layer name)
  - `pin_layers`
- `requires`: flags `seal_ring`, `fill`, `lvs`, `origin_zero`, `dbu_0_001`
- `checks`: the ordered checklist items with severity, waivable flag and mirrored program check name, including the KLayout decks with their `-rd` variables
- `package`: the file layout (see Requirement: Package layout templates)
- `metadata_schema`: for programs that need a metadata file
- `notes`: free text, with deadlines when known

Hefesto SHALL validate a profile against its schema before use. It SHALL refuse a profile whose `pdk` is not manufacturable (capability `hefesto-pdk-manager`). Each sign-off run SHALL record the profile's `id` and `version`. When the catalog offers a newer profile, Hefesto SHALL mark existing results stale for that program.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15)

#### Scenario: Profile update
- **GIVEN** a project signed off against `tinytapeout-sky` profile version 7
- **WHEN** version 8 is downloaded
- **THEN** the project's sign-off SHALL be shown as stale, with a summary of what changed in the profile

#### Scenario: Profile update that changes only the PDK or the top rule
- **GIVEN** two versions of a profile that differ only in `pdk.variants`, `top` or `metadata_schema`
- **WHEN** they are compared
- **THEN** the summary SHALL name the changed member (`pdk`, `top` or `metadata_schema`), and SHALL NOT say that nothing changed

#### Scenario: Repeated key in a profile
- **GIVEN** a project profile with `"version": 1` and `"version": 9` in the same object
- **WHEN** the profile is loaded, with `magic-compat` ON or OFF
- **THEN** it SHALL be refused with TAPEOUT-SHUTTLE-110 naming the key, and SHALL NOT be listed (Q-TAPEOUT-108)

### Requirement: Built-in program profiles
Hefesto SHALL ship initial profiles for the programs below. A catalog update may revise them.

| id | PDK | top rule | die area | required files |
|---|---|---|---|---|
| `tinytapeout-<pdk>` | sky130A, gf180mcuD, ihp-sg13g2, ihp-sg13cmos5l | `tt_um_*`, equal to the file stem and to `info.yaml` `top_module` | the tile size chosen in `info.yaml` (`tiles`) from the program's tile table | `info.yaml`, `gds/<top>.gds` (or `.oas`), `lef/<top>.lef`, `src/project.v`, `docs/info.md` |
| `chipfoundry-caravel` (ChipFoundry; the earlier id `caravel-user-project` is an alias) | sky130A | `user_project_wrapper` (or `user_analog_project_wrapper`) | user area (0,0)–(2920 µm, 3520 µm) | `gds/<top>.gds` (compressed in repo), `lef/<top>.lef`, `def/<top>.def`, `mag/<top>.mag`, `verilog/gl/<top>.v` (with power pins), `verilog/rtl/user_defines.v`, `README.md`, `LICENSE` |
| `waferspace-gf180mcu` | gf180mcuD | `chip_top` by default, equal to the file stem unless overridden | slot `1x1`, `0p5x1`, `1x0p5` or `0p5x0p5` from a 3932 µm × 5122 µm die with 60 µm saw street; a seal ring of about 26 µm per side is inside the slot | one layout file `<top>.gds`, `.gds.gz` or `.oas` |
| `ihp-openmpw` | ihp-sg13g2 | `doc/info.json` `top_cell_name`, which is the repository name without the `IHP__` prefix by default | program-defined (unverified, Q-TAPEOUT-15) | an IP repository `IHP__<abbrev><NNNN>/` with `README.md`, `doc/info.json`, `doc/TRL-<kind>.md`, `release/<version>/gds/<top>.gds`, `release/<version>/netlist/<top>.<ext>` and `release/<version>/doc/` (see Requirement: IHP Open-Silicon-MPW metadata) |

The Tiny Tapeout tile table SHALL be profile data. For example, the sky130A 1x1 tile die area is 161.000 µm × 111.520 µm, from the program's `tt_block_1x1_pg.def`. Profile data also includes the forbidden top metal, the pin layers and the power-pin names `VGND`, `VDPWR` and `VAPWR`.

Compatibility: behavioral

(tt ref: precheck/precheck.py:408-490, precheck/tech_data.py:178-246; tt-template ref: info.yaml:1-56; caravel ref: Makefile:240-280; mpw_precheck ref: README.md:40-90; cf-template ref: README.md; ws-precheck ref: README.md:1-80, scripts/klayout/check_size.py:8-110; ws-page ref: Run 3 slot table; ihp-mpw ref: IP-development-steps.md, gen_structure.py)

#### Scenario: Tiny Tapeout tile size
- **GIVEN** a sky130A Tiny Tapeout project with `tiles: "1x1"`
- **WHEN** the profile is applied
- **THEN** the required die area SHALL be 0 0 161.000 111.520 µm, and met5 SHALL be forbidden

#### Scenario: met5 in a Tiny Tapeout package
- **GIVEN** a Tiny Tapeout sky130A package whose GDS holds a shape on 72/20 (`met5.drawing`) or 72/16 (`met5.pin`)
- **WHEN** the package is validated
- **THEN** validation SHALL report the forbidden layer with its name and numbers (TAPEOUT-SHUTTLE-322), as every built-in Tiny Tapeout profile gives its forbidden layers with GDS numbers (Q-TAPEOUT-245)

#### Scenario: Forbidden layer without numbers
- **GIVEN** a project profile whose `forbidden` list names `met5.drawing` with no layer number
- **WHEN** a package is validated against it
- **THEN** validation SHALL report that the layer cannot be checked (TAPEOUT-SHUTTLE-330, a warning) instead of skipping it silently

#### Scenario: Caravel area
- **WHEN** a Caravel project is checked
- **THEN** every shape outside (0,0)–(2920 µm, 3520 µm) of `user_project_wrapper` that differs from the golden empty wrapper SHALL be reported (XOR item)

#### Scenario: Earlier Caravel id
- **GIVEN** a script that names the profile `caravel-user-project`
- **WHEN** the profile is looked up
- **THEN** the built-in `chipfoundry-caravel` profile SHALL be returned, and `shuttle profiles` SHALL list it once, as `chipfoundry-caravel` with the alias `caravel-user-project` (Q-TAPEOUT-19)

#### Scenario: Project profile with a higher version
- **GIVEN** the built-in `tinytapeout-sky130A` profile at version 1 and a project profile `<project>/shuttle/profiles/tt.json` with the same `id` at version 2
- **WHEN** the profiles are listed
- **THEN** version 2 SHALL be used and shown with the source "project", and version 1 SHALL NOT be listed beside it (Q-TAPEOUT-22)

#### Scenario: Two project profiles with the same id
- **GIVEN** `<project>/shuttle/profiles/a.json` and `b.json` with the same `id`, at versions 1 and 2
- **WHEN** the profiles are listed
- **THEN** version 2 from `b.json` SHALL be used, and `a.json` SHALL be ignored with one TAPEOUT-SHUTTLE-117 warning naming both files. With equal versions, the file first in file-name order SHALL be used (Q-TAPEOUT-106)

#### Scenario: IHP Tiny Tapeout tile table
- **WHEN** the `tinytapeout-ihp-sg13g2` or `tinytapeout-ihp-sg13cmos5l` profile is read
- **THEN** its tile names and sizes SHALL be the 17 entries of tt-support-tools' `tech/<pdk>/tile_sizes.yaml` @ `9d13ff3e`, including `2x1`, `3x1`, `4x1`, `6x1` and `8x1`, which have no template DEF (Q-TAPEOUT-100, -105)

#### Scenario: wafer.space default top
- **GIVEN** a wafer.space export where the user names no top
- **WHEN** the profile is applied
- **THEN** the proposed top SHALL be `chip_top`, the profile's `top.default` (Q-TAPEOUT-107)

### Requirement: Tiny Tapeout metadata
For Tiny Tapeout profiles, Hefesto SHALL create and edit `info.yaml` with `yaml_version: 6`. The file SHALL contain:
- `project`:
  - `title`, `author`, `discord`, `description`, `language`
  - `clock_hz` (integer)
  - `tiles`: one of the profile's tile names
  - `top_module`
  - `source_files`: a list of paths under `src/`
  - for analog designs: `analog_pins` (integer) and `uses_vapwr` (bool)
- `pinout`: exactly the keys `ui[0]`…`ui[7]`, `uo[0]`…`uo[7]` and `uio[0]`…`uio[7]`, plus analog pin keys when `analog_pins > 0`

Hefesto SHALL validate the following before export:
- `top_module` starts with `tt_um_`
- the GDS file stem equals `top_module`
- `uses_vapwr` set together with `analog_pins = 0` is an error, reported as "Projects with VAPWR power need at least one analog pin"
- every pinout key is present

Unknown keys SHALL be preserved.

Compatibility: behavioral

(tt-template ref: info.yaml:1-56; tt ref: precheck/precheck.py:440-480)

#### Scenario: VAPWR without analog pins
- **GIVEN** `uses_vapwr: true` and `analog_pins: 0`
- **WHEN** the package is validated
- **THEN** export SHALL stop with "Projects with VAPWR power need at least one analog pin"

#### Scenario: Unchanged file written back
- **GIVEN** the template `info.yaml` of ttsky-verilog-template @ `a42e6662`, with its comments
- **WHEN** it is read and written back without an edit
- **THEN** the written file SHALL be byte-identical to the input (Q-TAPEOUT-23)

#### Scenario: Edit keeps comments and unknown keys
- **GIVEN** that template with the user's fields filled in and an unknown key `hefesto_unknown_key` in `project`
- **WHEN** `tiles` is set to `"2x2"` and `top_module` to `"tt_um_hefesto_counter"`
- **THEN** only those two values SHALL change, and every comment, the key order, the alignment and the unknown key SHALL be kept (TAPEOUT-SHUTTLE-04)

#### Scenario: Key added to a CRLF file
- **GIVEN** an `info.yaml` whose lines end in CRLF
- **WHEN** an edit adds a key to a mapping
- **THEN** the added line SHALL end in CRLF like the others, and every other byte SHALL be unchanged (Q-TAPEOUT-108)

#### Scenario: Escaped control character
- **GIVEN** an `info.yaml` with `top_module: "tt_um_a\0b"` or another double-quoted escape that decodes to a control character other than tab
- **WHEN** it is read, with `magic-compat` ON or OFF
- **THEN** the read SHALL be refused with TAPEOUT-SHUTTLE-210 and the line, as a raw control character is (Q-TAPEOUT-103 (f), -108)

#### Scenario: Wokwi project with a top_module key
- **GIVEN** a Wokwi project with `wokwi_id: 1234` and also `top_module: "tt_um_custom"`
- **WHEN** the GDS `tt_um_custom.gds` is checked
- **THEN** the GDS stem check SHALL pass, because the program's precheck compares the stem with `top_module` when that key is present and with `tt_um_wokwi_<wokwi_id>` only otherwise (Q-TAPEOUT-108)

#### Scenario: Export from a project without a template clone
- **GIVEN** an empty target folder and a project folder holding `info.yaml` with `top_module: "tt_um_x"`
- **WHEN** `hefesto-cli --shuttle tinytapeout-sky130A -o out/` runs without `--top`
- **THEN** the top SHALL be `tt_um_x`, the project's `info.yaml` SHALL be written to the package with only the values that differ changed, and with no `info.yaml` in the target or the project a yaml_version 6 file SHALL be generated (Q-TAPEOUT-164)

#### Scenario: Typed metadata values
- **GIVEN** an `info.yaml` with `uses_vapwr: false`, `analog_pins: 0` and `title: "Counter"`
- **WHEN** `shuttle metadata <profile> <folder> set` sets `project.uses_vapwr` to `true`, `project.analog_pins` to `0` and `project.title` to `42`, with `magic-compat` ON or OFF
- **THEN** the file SHALL read `uses_vapwr: true` and `analog_pins: 0` (plain, so PyYAML reads a boolean and an integer) and `title: "42"` (the replaced value was quoted, so it stays a string) (Q-TAPEOUT-334)

#### Scenario: Metadata values keep their field's type
- **GIVEN** an `info.yaml` with `family: counter` (a plain string), `analog_pins: 0` and `uses_vapwr: false`
- **WHEN** `shuttle metadata <profile> <folder> set` sets `project.family` to `42`, `project.analog_pins` to `007`, `project.uses_vapwr` to `1` and the absent `project.new_count` to `12`, with `magic-compat` ON or OFF
- **THEN** the file SHALL read `family: "42"` (a string field stays a string), `analog_pins: "007"` (an integer has no leading zeros, so the zeros are kept as text), `uses_vapwr: "1"` and `new_count: 12` (a new key takes the value's type) (Q-TAPEOUT-334)

### Requirement: Tiny Tapeout pin template selection
For Tiny Tapeout, the pin template DEF SHALL be chosen as the program's tools choose it. `def_root` is `tech/<pdk>/def`.
- **Analog** (`analog_pins > 0`): use `<def_root>/analog/tt_analog_<tiles>`.
  - If `uses_vapwr` is set, add the suffix `_pgvaa.def`. If that file does not exist, use `_3v3.def`.
  - Otherwise add the suffix `.def`.
- **Digital, on ihp-sg13g2, ihp-sg13cmos5l or gf180mcuD**: use `<def_root>/tt_block_<tiles>_pgvdd.def`.
- **Digital, otherwise**: use `<def_root>/tt_block_<tiles>_pg.def`.

The template files SHALL be part of the profile data.

Compatibility: behavioral

(tt ref: precheck/precheck.py:462-478)

#### Scenario: IHP digital tile
- **GIVEN** an ihp-sg13g2 digital project with `tiles: "2x2"`
- **WHEN** the template is selected
- **THEN** it SHALL be `tt_block_2x2_pgvdd.def`

#### Scenario: sky130A analog tile with VAPWR
- **GIVEN** a sky130A project with `analog_pins: 2`, `uses_vapwr: true` and `tiles: "1x2"`
- **WHEN** the template is selected
- **THEN** it SHALL be `analog/tt_analog_1x2_3v3.def`, because sky130A has no `tt_analog_1x2_pgvaa.def` (TAPEOUT-SHUTTLE-03)

#### Scenario: Tile with no template DEF
- **GIVEN** an ihp-sg13g2 digital project with `tiles: "2x1"`, a tile of the program's `tile_sizes.yaml` for which tt-support-tools @ `9d13ff3e` has no `tt_block_2x1_pgvdd.def`
- **WHEN** the metadata is validated and the template is selected
- **THEN** `tiles` SHALL be accepted, and the template selection SHALL fail with TAPEOUT-SHUTTLE-115 naming the missing file, so the export stops before any file is written (Q-TAPEOUT-105)

### Requirement: Package layout templates
A profile's `package` SHALL list each output path, using placeholders `{top}`, `{pdk}` and `{slot}`, and the profile-defined `{version}`, `{trl_kind}` and `{netlist_ext}` of the IHP profile (Q-TAPEOUT-102), together with:
- its generator: `gds`, `gds.gz`, `oas`, `lef`, `def`, `mag`, `verilog-blackbox`, `verilog-gl`, `metadata` or `copy`
- whether it is required

Exporting SHALL write every listed file into the target folder at those relative paths, and nothing else. It SHALL also write a `MANIFEST.sha256` file, sorted by path. Each line is `<sha256>  <path>`. For a Git-based program (Tiny Tapeout, Caravel), the target folder MAY be an existing clone of the program template. Exporting into it SHALL overwrite only the listed files. Exporting SHALL NOT commit, push or upload. On iPadOS, the package SHALL be exported as a folder or a `.zip` archive through the share sheet or the document picker.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15)

#### Scenario: Export into template clone
- **GIVEN** a clone of the Tiny Tapeout analog template that contains `.github/` workflows
- **WHEN** the package is exported into it
- **THEN** `info.yaml`, `gds/tt_um_x.gds`, `lef/tt_um_x.lef` and `src/project.v` SHALL be written, and `.github/` SHALL be unchanged

#### Scenario: Interrupted re-export
- **GIVEN** a folder holding an earlier Hefesto export and its `MANIFEST.sha256`
- **WHEN** a new export into it is cancelled after its first file is written
- **THEN** the folder SHALL hold no `MANIFEST.sha256` and no temporary file, because the earlier manifest is removed before the first file is written and the new one is written last (Q-TAPEOUT-156)

#### Scenario: Missing required source
- **GIVEN** a ChipFoundry export whose `verilog/rtl/user_defines.v` is neither in the project folder nor in the target folder
- **WHEN** the package is exported
- **THEN** export SHALL stop with TAPEOUT-SHUTTLE-325 naming the source, and nothing SHALL be written; a missing optional source SHALL be skipped with TAPEOUT-SHUTTLE-326 (Q-TAPEOUT-163)

### Requirement: Final layout assembly
Before writing the package GDS, Hefesto SHALL assemble the final top cell in this order:
1. the user top cell
2. the seal ring, when the recipe and profile require one
3. the fill cell, when required and the design has none of its own; a stale one stops the export
4. program identification cells, when the profile requires them

When the fill port is available, only the design's own fill passes step 3: a cell named `<design>_fill` or `<design>_fill_pattern`, or a direct child that matches the profile's `fill_cell` patterns and is not a leaf cell used more than once (see Q-TAPEOUT-343). Without a port, any cell below the design that matches the patterns passes.

For wafer.space Chip-on-Board, step 4 means the cells `gf180mcu_ws_ip__qrcode_id`, `gf180mcu_ws_ip__shuttle_id`, `gf180mcu_ws_ip__project_id` and `gf180mcu_ws_ip__marker`. There SHALL be exactly one instance of each, at the template's positions. Their content is filled in by the program.

The GDS SHALL then be written with capability `gds-write`. Read-only vendor cells SHALL be copied verbatim. The database unit SHALL be 0.001 µm. The output SHALL be compressed when the profile's generator is `gds.gz`. The sign-off checklist SHALL run on the written file, read back from disk, and not on the in-memory layout.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15; ws-precheck ref: README.md:5-20)

#### Scenario: Missing CoB marker
- **GIVEN** a wafer.space profile with Chip-on-Board selected and no `gf180mcu_ws_ip__marker` instance
- **WHEN** the package is exported
- **THEN** export SHALL fail, naming the missing cell

#### Scenario: Seal ring placed by an available port
- **GIVEN** a wafer.space export of the design cell `chip_core` with the package top `chip_top`, and a seal-ring port that is available
- **WHEN** the package is assembled
- **THEN** a scratch cell `chip_top` holding one instance of `chip_core` SHALL receive the seal ring, `chip_core` SHALL be unchanged, and the scratch cell SHALL be removed after the views are written; when the design cell is itself named `chip_top`, export SHALL stop with TAPEOUT-SHUTTLE-328 (Q-TAPEOUT-157)

#### Scenario: Repeated export
- **GIVEN** one layout exported twice with the same options, with `magic-compat` ON or OFF
- **WHEN** the two packages are compared
- **THEN** the GDS files, the manifests and the `.zip` archives SHALL be byte-identical, every GDS date being 1970-01-01 00:00:00 UTC (Q-TAPEOUT-162)

#### Scenario: Existing seal ring with an available port
- **GIVEN** a design cell that already holds a cell matching the profile's `seal_ring_cell` patterns, and a seal-ring port that is available
- **WHEN** the package is assembled
- **THEN** the existing ring SHALL pass the seal-ring step, no second ring SHALL be generated and no scratch cell SHALL be made for it; the design's own current fill passes the fill step the same way (Q-TAPEOUT-332, Q-TAPEOUT-343)

#### Scenario: Standard-cell fillers do not pass the fill step
- **GIVEN** a wafer.space export with an available fill port, of a design whose only match of `*fill*` is the filler `gf180mcu_fd_sc_mcu7t5v0__fill_1`, used many times
- **WHEN** the package is assembled
- **THEN** the fill port SHALL generate the fill around the design (Q-TAPEOUT-343)

#### Scenario: Stale fill stops the export
- **GIVEN** a design whose own fill cell is stale, and a fill port that is available
- **WHEN** the package is exported, as a draft or not
- **THEN** export SHALL stop with TAPEOUT-SHUTTLE-332 naming `fillgen run`, and the design cell SHALL be unchanged (Q-TAPEOUT-343)

#### Scenario: Seal ring generated in the session
- **GIVEN** a sky130A session whose PDK provides the seal-ring templates, and a design cell of 1000 × 1000 µm (FIXED_BBOX)
- **WHEN** a profile that requires a seal ring is exported with the package top `chip_top`
- **THEN** `chip_top` SHALL hold the ring at the origin and the design cell at the recipe's inner offset (6 µm for sky130), the generator's own `chip_top_sealed` SHALL not remain, and the previous edit cell SHALL be restored; a gf180mcu session, whose native generator is not available, SHALL keep the stub behaviour (Q-TAPEOUT-332)

### Requirement: Generated companion views
For profiles that require them, Hefesto SHALL generate:
- the LEF abstract of the top cell (capability `lef-write`), with pins on the profile's pin layers and power pins marked `USE POWER` or `USE GROUND`
- a Verilog black-box module `src/project.v`, named after the top, whose ports are exactly the LEF signal pins plus the power pins, with directions from the port `class` properties (capability `layout-labels-ports`)
- DEF and `.mag` copies where the profile lists them

When the user supplies a gate-level netlist (Caravel `verilog/gl/<top>.v`), Hefesto SHALL check that it contains the power pins. It SHALL NOT synthesize one.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15)

#### Scenario: Black-box Verilog
- **GIVEN** an analog Tiny Tapeout top with ports `ua[0]`, `ui_in[7:0]`, `uo_out[7:0]`, `VGND` and `VDPWR`
- **WHEN** the package is exported
- **THEN** `src/project.v` SHALL declare `module tt_um_x` with exactly those ports

#### Scenario: Lone analog pin
- **GIVEN** a Tiny Tapeout top whose only analog port is `ua[0]`
- **WHEN** `src/project.v` is generated
- **THEN** it SHALL declare `inout wire [0:0] ua`; a bus whose bits from 0 to its highest bit are not all present SHALL stop the export with TAPEOUT-SHUTTLE-317 naming the missing bits (Q-TAPEOUT-158)

#### Scenario: Gate-level netlist without vccd1
- **GIVEN** a ChipFoundry `verilog/gl/user_project_wrapper.v` whose module has no `vccd1` and no `vssd1` port
- **WHEN** the package is exported
- **THEN** export SHALL stop with TAPEOUT-SHUTTLE-318 naming `vccd1` and `vssd1`; the other six Caravel supplies are optional power pins (Q-TAPEOUT-160)

### Requirement: Reproduced program prechecks
For each program profile, Hefesto SHALL run the program's precheck items through the sign-off checklist, under the program's own check names and in the program's order. For example:
- **Tiny Tapeout**: Magic DRC (sky130A only), KLayout FEOL, BEOL and offgrid (sky130A), pin label overlapping drawing, KLayout SG13G2 or SG13CMOS5L DRC (IHP), zero area, top name, forbidden layer, prBoundary, Pin check, Boundary check, Power pin check (sky130A, gf180mcuD), Layer check, Cell name check, urpm/nwell (sky130A), KLayout GF180MCU DRC and Antenna (gf180mcuD), Analog pin check, Verilog syntax check
- **ChipFoundry (Caravel)**: the names and order of cf-precheck's `ALL_CHECKS`: `topcell_check`, `gpio_defines`, `pdnmulti` (gf180mcuC/D digital projects only, so never on sky130A), `metalcheck` (mini projects only), `xor`, `magic_drc` (optional and non-gating; the program runs it only on request), `klayout_feol`, `klayout_beol`, `klayout_offgrid`, `klayout_met_min_ca_density`, `klayout_pin_label_purposes_overlapping_drawing`, `klayout_zeroarea`, `spike_check`, `illegal_cellname_check`, `openram_sram_check`, `lvs`, `oeb` (Q-TAPEOUT-104)
- **wafer.space**: CheckTopLevel, CheckSize, GenerateID or pad mask (CoB), Density, ZeroArea, Antenna, Magic DRC (non-gating), KLayout DRC
- **IHP Open-Silicon-MPW**: KLayout SG13G2 DRC with the minimal rules, filler present, seal ring present, LVS against the release netlist

Items that Hefesto can evaluate natively SHALL run in-process, with the semantics in capability `tapeout-signoff-checklist`. These are the structural, geometric, layer, name, boundary, pin, density, Magic DRC and LVS items. Items that need a KLayout deck SHALL follow the KLayout position in that capability. Repository-policy items are outside layout scope. They include License, Makefile, Documentation, GPIO-Defines (`gpio_defines`), `pdnmulti`, `openram_sram_check`, Verilog syntax and OEB (`oeb`). They SHALL be shown as `external`, with a link to the program's own precheck.

Compatibility: behavioral

(tt ref: precheck/precheck.py:489-600; mpw_precheck ref: check_manager/__init__.py:587-630; cf ref: src/cf_precheck/check_manager.py:47-65 (`ALL_CHECKS`), src/cf_precheck/checks/*.py `__ref__`; ws-precheck ref: precheck.py:437-470; ihp-mpw ref: IP-development-steps.md)

#### Scenario: Same names as the program
- **WHEN** a Tiny Tapeout sky130A package is checked
- **THEN** the results table SHALL list `Magic DRC`, `KLayout FEOL`, `KLayout BEOL`, … under exactly the program's names, and in the program's order

#### Scenario: ChipFoundry names from the program code
- **WHEN** a ChipFoundry Caravel package is checked
- **THEN** the results SHALL be keyed by cf-precheck's `__ref__` names, for example `klayout_zeroarea` and `klayout_met_min_ca_density`, with `lvs` before `oeb`, so that they match the keys of cf-precheck's own results (Q-TAPEOUT-104)

#### Scenario: Checklist items under the program's names
- **GIVEN** a profile check `pin-check` (Tiny Tapeout "Pin check"), a check `klayout-feol` with a KLayout deck, and a check no checklist item evaluates
- **WHEN** the package is checked through the sign-off checklist
- **THEN** `pin-check` SHALL carry the result of the checklist item `pins` and `klayout-feol` that of `klayout:klayout-feol`, each under the program's name and in the program's order; the third check SHALL be `not-run`; a checklist `warning` or `not-applicable` result SHALL be shown as `pass` with a message (Q-TAPEOUT-330)

### Requirement: Submission readiness summary
After export, Hefesto SHALL show a readiness summary with:
- the package folder
- the manifest hash
- the profile id and version
- the sign-off result (`ready` or not, with blocking items)
- the profile's verification state: the date its facts were last confirmed, and every unverified fact (Q-TAPEOUT-15)
- the remaining external steps, for example "push to GitHub and let the Tiny Tapeout action run", "run `cf precheck` and push with the `cf` tool", "upload on platform.wafer.space" or "open an issue on IHP-GmbH/Open-Silicon-MPW requesting submodule inclusion of `IHP__<abbrev><NNNN>`"

Hefesto SHALL NOT store program credentials. It SHALL NOT submit on the user's behalf.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15)

#### Scenario: Not ready summary
- **GIVEN** an exported package whose KLayout DRC item is `not-run` on iPadOS
- **WHEN** the summary is shown
- **THEN** it SHALL say that the package is not ready, name the KLayout DRC item, and explain that the program's CI runs it after the push

#### Scenario: Sign-off checklist not available
- **GIVEN** a build whose sign-off port is the stub adapter (Q-TAPEOUT-25)
- **WHEN** a package is exported with any built-in profile
- **THEN** every check item of the profile SHALL be `not-run`, the package SHALL NOT be ready, and the summary SHALL say "sign-off checklist not available in this build"

#### Scenario: Sign-off reports outside the package
- **GIVEN** `shuttle export` with `-project <dir>`
- **WHEN** the sign-off checklist runs on the written package GDS
- **THEN** its run folder SHALL be written under `<dir>/signoff`, or under `<folder>.signoff` beside the package folder when the export has no project, and never inside the package folder (Q-TAPEOUT-331)

### Requirement: Program sources and verification
Every program profile SHALL carry a `verification` record with:
- the source of each program fact it states: a URL, plus a commit hash for a repository
- the date each source was read
- the facts that could not be confirmed from a primary source, each marked `unverified`

The built-in profiles SHALL be checked against the sources in this capability's Purpose, read on 2026-12-02. Exporting with a profile that has unverified facts SHALL be allowed. The readiness summary SHALL list every unverified fact and the source to check it against. An unverified fact SHALL NOT by itself make a package not ready.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/TAPEOUT.md#Q-TAPEOUT-15)

#### Scenario: Unverified IHP area
- **GIVEN** the built-in `ihp-openmpw` profile, whose die-area limit is unverified
- **WHEN** a package is exported with it
- **THEN** the readiness summary SHALL name the die-area limit as unverified and link `https://github.com/IHP-GmbH/Open-Silicon-MPW`

#### Scenario: Weekly drift report
- **GIVEN** the programs' repositories at their heads and the `[program_tools.*]` pins
- **WHEN** the weekly `shuttle-drift` job runs
- **THEN** its summary SHALL list, per program, whether the tile tables, pin-template names, check lists, `yaml_version`, `info.json` keys, IP categories and TRL templates changed since the pin; a change SHALL not fail the job (Q-TAPEOUT-335)

### Requirement: IHP Open-Silicon-MPW metadata
For the `ihp-openmpw` profile, Hefesto SHALL create and edit an IP repository named `IHP__<abbrev><NNNN>`. `<abbrev>` is a subcategory abbreviation from the program's category table (for example `OPA`, `ADC` or `LNA`), which is profile data. `<NNNN>` is four decimal digits. Hefesto SHALL propose four random digits, as the program's generator does, and SHALL let the user keep or change them. The repository SHALL hold:
- `README.md`
- `doc/info.json`
- `doc/TRL-<kind>.md`, copied from the profile's template for the design type
- `release/<version>/gds/<top>.gds`, `release/<version>/netlist/<top>.<ext>` and `release/<version>/doc/`

`doc/info.json` SHALL contain at least `name`, `design_type` (`A`, `D`, `M`, `R` or `P`), `technology` (`IHP`), `unique_id` (the four digits), `license`, `trl`, `sealring_x`, `sealring_y`, `repository`, `pdk_version`, `process`, `dependencies`, `tools`, `top_cell_name` and `release` (`version`, `gds`, `netlist`, `doc`). Hefesto SHALL preserve keys it does not know. It SHALL fill `pdk_version` from the project's PDK pin. Before export, Hefesto SHALL validate that:
- the repository name matches `IHP__<abbrev><NNNN>` with a known abbreviation
- `top_cell_name` equals the GDS top cell
- the `release` paths name folders that the export writes

Compatibility: behavioral

(ihp-mpw ref: gen_structure.py, IP-development-steps.md, Submission-process.md, ip-categories.json)

#### Scenario: Top cell mismatch
- **GIVEN** `doc/info.json` with `top_cell_name` `OPA4532` and a layout whose top cell is `opamp_top`
- **WHEN** the package is validated
- **THEN** export SHALL stop, naming both cell names

### Requirement: Shuttle export command
Hefesto SHALL provide a command `shuttle`, available in the console, in scripts and headless. Its subcommands are:
- `shuttle profiles`: list the available profiles with id, version, title, PDK, source (built-in, catalog or project) and verification date
- `shuttle export <profile> <folder> ?-top <cell>? ?-slot <name>? ?-zip <file>? ?-draft?`: assemble, write and validate the package
- `shuttle validate <profile> <folder>`: validate an existing package folder against the profile, without writing
- `shuttle metadata <profile> <folder> get|set <key> ?<value>?`: read or change one metadata field (`info.yaml` or `doc/info.json`)

`hefesto-cli` SHALL accept `--shuttle <profile> -o <folder>` with the same options. It SHALL exit 0 only when the package is written and valid, 1 when it is written but not ready, and 2 when nothing was written. Every result SHALL also be returned as a structured value with the package folder, manifest hash, profile id and version, validation messages and readiness. `-draft` SHALL write a package whose fill or seal-ring step could not run; the package is then never ready.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15)

#### Scenario: Headless export in CI
- **GIVEN** a Tiny Tapeout project whose sign-off is not ready
- **WHEN** `hefesto-cli --shuttle tinytapeout-sky130A -o out/` runs
- **THEN** the package SHALL be written to `out/`, the readiness summary SHALL be printed, and the process SHALL exit with status 1

### Requirement: Export for Shuttle wizard
On desktop, Hefesto SHALL offer File > "Export for Shuttle…". It opens a wizard with these steps:
1. Program: pick a profile. Each profile shows its version, PDK, deadlines from `notes`, and verification state.
2. Design: pick the top cell, and the slot or tiles. The die area, origin, forbidden layers and pin layers of the choice are shown.
3. Metadata: a form for the program's metadata file, validated as the user types.
4. Checks: the sign-off result for this profile, with stale and `not-run` items marked. On desktop, KLayout items can be run from here.
5. Export: the target folder, whether it is a template clone, the `.zip` option, then the readiness summary.

Every step SHALL issue the same `shuttle` commands that a script would, and the console SHALL echo them. The wizard SHALL follow the `hefesto-design-system` patterns. On iPadOS (M14), the same steps SHALL export a `.zip` archive through the share sheet.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-15)

#### Scenario: Metadata error blocks the last step
- **GIVEN** a Tiny Tapeout export in the wizard with `uses_vapwr` set and `analog_pins` 0
- **WHEN** the user reaches the Export step
- **THEN** the Export button SHALL be disabled, and the Metadata step SHALL show "Projects with VAPWR power need at least one analog pin"

#### Scenario: Menu entry before the wizard window
- **GIVEN** a desktop build whose main window does not yet open the wizard window
- **WHEN** the File menu is built
- **THEN** "Export for Shuttle…" SHALL follow "Export Image…" and SHALL be disabled, with a tooltip naming the `shuttle` command, so that choosing it never runs its script as Tcl (Q-TAPEOUT-333)

### Requirement: Package input limits
Hefesto SHALL bound every file and value that shuttle export reads, in both `magic-compat` modes:
- a profile: at most 1 MiB, nesting depth 32, 4 096 items in an array and 4 096 bytes in a string
- `info.yaml`: at most 256 KiB, 4 096 lines of at most 4 096 bytes each, and nesting depth 16. Anchors, aliases, tags and more than one document SHALL be rejected.
- `doc/info.json`: at most 256 KiB and nesting depth 32
- a `MANIFEST.sha256` read back: at most 1 MiB and 16 384 lines, each path listed once
- a package path: relative, `/`-separated, with no `..`, `.` or empty segment, no NUL or other control character (0x01-0x1F, 0x7F), backslash or colon, at most 255 bytes per segment and 1 024 bytes in all. A profile lists at most 256 package entries.
- a `.zip` archive: at most 65 535 entries, each path once, and less than 4 GiB
- a package GDS read back by validation: a plain file of at most 4 GiB, read from disk record by record; a `.gz` file of at most 1 GiB compressed, inflated as it is read to at most 4 GiB; a structure table (structure names, the distinct names each structure references, layer/datatype pairs) of at most 256 MiB. References to one name are counted, not stored once per reference (Q-TAPEOUT-246).

Export SHALL NOT write through a symbolic link, and SHALL refuse a target whose path to a listed file passes through one. A limit that is exceeded SHALL stop the read or the export with a `TAPEOUT-SHUTTLE` diagnostic that names the limit, and nothing SHALL be written.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/TAPEOUT.md#Q-TAPEOUT-24)

#### Scenario: Path traversal in a profile
- **GIVEN** a project-local profile whose package lists `../../.ssh/config`
- **WHEN** the profile is loaded
- **THEN** it SHALL be refused with a diagnostic naming the path, and it SHALL NOT be listed by `shuttle profiles`

#### Scenario: Profile over a limit
- **GIVEN** a project profile larger than 1 MiB, or nested deeper than 32 levels, or holding an array of 4 097 items or a string of 4 097 bytes
- **WHEN** the profile is loaded, with `magic-compat` ON or OFF
- **THEN** it SHALL be refused with a `TAPEOUT-SHUTTLE` diagnostic naming the limit, before the value over the limit is added to the profile document, and it SHALL NOT be listed by `shuttle profiles`

#### Scenario: Package GDS over a scan limit
- **GIVEN** a package folder handed to `shuttle validate` whose `.gds.gz` is larger than 1 GiB, or whose GDS references more distinct names than fit in 256 MiB
- **WHEN** it is validated, with `magic-compat` ON or OFF
- **THEN** validation SHALL report TAPEOUT-SHUTTLE-331 naming the limit, without reading the compressed file into memory or growing its table past the limit

#### Scenario: info.yaml over a limit
- **GIVEN** an `info.yaml` larger than 256 KiB, or with more than 4 096 lines, a line longer than 4 096 bytes, or nesting deeper than 16 levels
- **WHEN** it is read, with `magic-compat` ON or OFF
- **THEN** the read SHALL be refused with a `TAPEOUT-SHUTTLE` diagnostic naming the limit, and nothing SHALL be written

#### Scenario: YAML outside the subset
- **GIVEN** an `info.yaml` that uses an anchor (`&a`), an alias (`*a`), a tag (`!!str`) or a second document
- **WHEN** it is read
- **THEN** the read SHALL be refused with a `TAPEOUT-SHUTTLE` diagnostic naming the construct and its line (Q-TAPEOUT-23)

#### Scenario: Too many project profiles
- **GIVEN** a project folder `shuttle/profiles/` holding 65 profile files
- **WHEN** the profiles are listed
- **THEN** the first 64 files in file-name order SHALL be read and the rest SHALL be ignored with one warning naming the limit (design D12 of `m13-tapeout-shuttle`)

#### Scenario: Manifest that lists a path twice
- **GIVEN** a `MANIFEST.sha256` that lists `docs/info.md` on two lines with different digests
- **WHEN** it is read back, with `magic-compat` ON or OFF
- **THEN** the read SHALL be refused with TAPEOUT-SHUTTLE-306 naming the second line, and a `.zip` built from entries that hold one path twice SHALL be refused with TAPEOUT-SHUTTLE-309

#### Scenario: Manifest path with a carriage return
- **GIVEN** a `MANIFEST.sha256` line whose path holds a carriage return (`docs/a\rb`)
- **WHEN** it is read back, with `magic-compat` ON or OFF
- **THEN** the read SHALL be refused with TAPEOUT-SHUTTLE-306 naming the control character, because the writer could not write that path again

#### Scenario: Placeholder value with a slash
- **GIVEN** an export whose top name is `a/b`
- **WHEN** the package paths are expanded, with `magic-compat` ON or OFF
- **THEN** export SHALL stop with TAPEOUT-SHUTTLE-300 naming the placeholder, because a placeholder value fills part of one path segment (Q-TAPEOUT-159)

#### Scenario: Symbolic link on the package path
- **GIVEN** a template clone whose `gds` folder is a symbolic link to another folder
- **WHEN** the package is exported, with `magic-compat` ON or OFF
- **THEN** export SHALL stop with TAPEOUT-SHUTTLE-303 before any file is written, and nothing SHALL be written in the other folder; the target folder and every component below it are checked, its ancestors are not (Q-TAPEOUT-161)
