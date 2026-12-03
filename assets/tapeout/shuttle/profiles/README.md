# Built-in shuttle program profiles

The seven built-in program profiles of capability `tapeout-shuttle-packages`
("Program profile format", "Built-in program profiles", "Program sources and
verification"; openspec/changes/m13-tapeout-shuttle design D5). They are data,
not code: the build embeds every `*.json` file of this folder in the core
(`src/core/src/tapeout/shuttle/profile/sources.cmake`), so iPadOS needs no
install path, and `BuiltinProfileSource` serves them with source `built-in`.

| File | Program | PDK | Facts read from (2026-12-02) |
|---|---|---|---|
| `tinytapeout-sky130A.json` | Tiny Tapeout | sky130A | tt-support-tools @ `9d13ff3e`, ttsky-verilog-template @ `a42e6662` |
| `tinytapeout-gf180mcuD.json` | Tiny Tapeout | gf180mcuD | tt-support-tools @ `9d13ff3e` |
| `tinytapeout-ihp-sg13g2.json` | Tiny Tapeout | ihp-sg13g2 | tt-support-tools @ `9d13ff3e` |
| `tinytapeout-ihp-sg13cmos5l.json` | Tiny Tapeout | ihp-sg13cmos5l | tt-support-tools @ `9d13ff3e` |
| `chipfoundry-caravel.json` (alias `caravel-user-project`) | ChipFoundry Caravel | sky130A | cf-precheck @ `fd84d3a6`, caravel_user_project @ `b510613c` |
| `waferspace-gf180mcu.json` | wafer.space GF180MCU Run 3 | gf180mcuD | `https://wafer.space/`, gf180mcu-precheck @ `9b4e7dab` |
| `ihp-openmpw.json` | IHP Open-Silicon MPW | ihp-sg13g2 | Open-Silicon-MPW @ `18b9e30f` |

Each profile has `version` 1 and a `verification` record: its sources with
commit and read date, and every fact that could not be confirmed from them,
marked unverified (Q-TAPEOUT-15). The Tiny Tapeout data stays at the pinned
tt-support-tools commit (Q-TAPEOUT-21); a maintainer re-pins with a new
profile version.

Keys outside the model are kept as profile data and read by the code that
needs them: `tinytapeout` (pin-template file list, `select_tt_template`),
`ip_categories`, `design_types`, `trl_templates` and `info_json_defaults`
(the IHP metadata, Q-TAPEOUT-31). The tile names are each PDK's
`tile_sizes.yaml` at the tt-support-tools pin and the tile sizes each digital
pin template's `DIEAREA` (Q-TAPEOUT-100; an analog tile's die area is the
`DIEAREA` of the analog template `select_tt_template` picks). The layer lists,
check names and order were transcribed from the
Apache-2.0 sources above; see `../templates/README.md` for the bundled
program files.

To change a fact: edit the JSON, raise `version`, update `verification`, and
keep `tests/unit/tapeout/shuttle/profile/builtin_test.cpp` passing.
