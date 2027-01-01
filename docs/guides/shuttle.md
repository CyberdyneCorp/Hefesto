# Exporting for a shuttle

A shuttle program (Tiny Tapeout, ChipFoundry, wafer.space, IHP Open-Silicon-MPW) accepts a folder with fixed file names, layer rules and metadata, not just a GDS file. `shuttle export` writes that folder from the open layout, checks it, and tells you what is left to do on the program's side. Hefesto never submits a design and stores no program credentials.

The behaviour is specified in [`openspec/specs/tapeout-shuttle-packages/spec.md`](../../openspec/specs/tapeout-shuttle-packages/spec.md). The facts about each program (tile sizes, layers, check names) live in profiles under [`assets/tapeout/shuttle/profiles/`](../../assets/tapeout/shuttle/profiles/), each with its sources and the date they were read. **Programs change: compare the profile's date with the program's current rules before a deadline.**

> **Availability.** The command and `hefesto-cli --shuttle` work on Linux and macOS. The wizard window (File > "Export for Shuttle…") is not opened by the main window yet; its menu entry is disabled.

## The four steps

```tcl
shuttle profiles
shuttle metadata tinytapeout-sky130A ~/chips/tt_um_adder set project.author "A. Designer"
shuttle export tinytapeout-sky130A ~/chips/tt_um_adder -top tt_um_adder
shuttle validate tinytapeout-sky130A ~/chips/tt_um_adder
```

1. **Pick a profile.** `shuttle profiles` lists id, version, PDK, source (built in or from your project) and verification date.
2. **Fill in the metadata** when the program has a metadata file (`info.yaml` for Tiny Tapeout, `doc/info.json` for IHP). Comments and unknown keys in the file are kept.
3. **Export.** The target may be a clone of the program's template repository or an empty folder. An interrupted export leaves no `MANIFEST.sha256`.
4. **Read the summary.** It says `ready` or not, lists the blocking checks and the external steps, and names facts of the profile nobody has confirmed.

In CI, `hefesto-cli --shuttle <profile> -o <folder>` does the same (`--top`, `--slot`, `--zip`, `--project`, `--draft`):

| Exit status | Meaning |
|---|---|
| 0 | the package is written and ready |
| 1 | the package is written, but not ready |
| 2 | nothing was written |

### Options you will need

| Option of `shuttle export` | Use |
|---|---|
| `-top <cell>` | the package's top cell name |
| `-cell <design>` | your design cell, when the export must add a seal ring or fill around it; it must have another name than the top |
| `-slot <name>` | the tile or die slot, for example `1x2` or `0p5x1` |
| `-zip <file>` | also write an archive of the package |
| `-format gds\|gds.gz\|oas` | the layout format, where the program accepts more than one |
| `-option <id>` | a program option, for example `cob` (Chip-on-Board) for wafer.space |
| `-netlist <file>`, `-abbrev`, `-digits`, `-type` | IHP: the release netlist and the parts of the repository name `IHP__<abbrev><NNNN>` |
| `-project <dir>` | where source files are read from and where the `signoff/` reports go (default: the working folder) |
| `-draft` | write the package even though a seal ring or fill step could not run; it is then never ready |

## Seal ring and fill

wafer.space and IHP require a seal ring and fill in the GDS. When the profile requires them:

- A seal ring cell below your design whose name matches the profile's pattern passes the step, and no second ring is generated.
- Fill that is your design's own passes too: `<cell>_fill`, `<cell>_fill_pattern`, or a fill macro placed in your top cell. Standard-cell fillers such as `…__fill_1` do not count.
- Otherwise the export makes a temporary top cell named by `-top`, places your design cell (`-cell`) in it, and generates the seal ring and the PDK's default fill recipe around it. Your cell is not changed and the temporary cell is removed afterwards.
- Sky130 fill uses the datatypes the program accepts.

**Stale fill stops the export.** If you changed the layout after `fillgen run`, the export stops with TAPEOUT-SHUTTLE-332. Run `fillgen run` again and export. `fillgen status` answers `current` or `stale`. Fill named `<cell>_fill` or `<cell>_fill_pattern` that was not made by `fillgen` also counts as stale.

If the session's PDK has no fill recipe, the export cannot generate fill. Any cell below your design that matches the pattern then passes the step, standard-cell fillers included, so run `density check` on the top before you export.

## What each program gets

### Tiny Tapeout

Profiles `tinytapeout-sky130A`, `tinytapeout-gf180mcuD`, `tinytapeout-ihp-sg13g2` and `tinytapeout-ihp-sg13cmos5l`. The top cell is named `tt_um_*`.

| File | Origin |
|---|---|
| `info.yaml` | your metadata, validated |
| `gds/<top>.gds`, `lef/<top>.lef` | written from the layout |
| `src/project.v` | a black-box module with the ports of the tile |
| `docs/info.md` | copied; you write it |

No seal ring or fill is needed: the program adds them to the whole chip. Some tile sizes of the IHP profiles have no pin template at the pinned version of the program's tools; choosing one reports `TAPEOUT-SHUTTLE-115`.

**Then:** push to GitHub and let the Tiny Tapeout action run. It repeats the precheck, including the Verilog syntax check, which Hefesto does not run.

### ChipFoundry Caravel

Profile `chipfoundry-caravel` (sky130A). The top cell is `user_project_wrapper` or `user_analog_project_wrapper`, with the fixed user area of 2920 µm × 3520 µm.

| File | Origin |
|---|---|
| `gds/`, `lef/`, `def/`, `mag/` `<top>.*` | written from the layout |
| `verilog/gl/<top>.v` | copied; your gate-level netlist, checked for its power pins, never generated |
| `verilog/rtl/user_defines.v`, `README.md`, `LICENSE` | copied; you write them |

**Then:** run `cf precheck` and push with the `cf` tool.

### wafer.space

Profile `waferspace-gf180mcu` (gf180mcuD). The package is one layout file, `<top>.gds` (`.gds.gz` or `.oas` with `-format`); the default top is `chip_top`. Choose the slot (`1x1`, `0p5x1`, `1x0p5`, `0p5x0p5`).

A seal ring and fill are required. With `-option cob` the layout must hold exactly one instance each of `gf180mcu_ws_ip__qrcode_id`, `gf180mcu_ws_ip__shuttle_id`, `gf180mcu_ws_ip__project_id` and `gf180mcu_ws_ip__marker`; the program fills in their content.

**Then:** upload on platform.wafer.space.

### IHP Open-Silicon-MPW

Profile `ihp-openmpw` (ihp-sg13g2). The package is an IP repository `IHP__<abbrev><NNNN>`.

| File | Origin |
|---|---|
| `doc/info.json` | your metadata, validated; the top cell comes from its `top_cell_name` |
| `release/<version>/gds/<top>.gds` | written from the layout |
| `release/<version>/netlist/` | copied from `-netlist` |
| `README.md`, `doc/TRL-<kind>.md`, `release/<version>/doc/ReleaseNote.md` | copied; the release note is optional |

A seal ring and fill are required.

**Then:** push the repository to GitHub and open an issue on `IHP-GmbH/Open-Silicon-MPW` that asks for submodule inclusion of `IHP__<abbrev><NNNN>`.

## When the package is not ready

The export runs the sign-off checklist on the written file, under the program's own check names. Its reports are in `<project>/signoff/`, never inside the package. An item is `not-run` when this machine cannot run it: KLayout decks need a `klayout` program and the PDK's deck, LVS needs a reference netlist. A blocking item that is `not-run` keeps the package from being ready. You can run the check elsewhere and attach its report, or let the program's CI run it after the push. See [`docs/contributing/signoff.md`](../contributing/signoff.md) for attaching reports and waivers.

A `ready` package has passed what Hefesto can check. The program's own precheck decides.

## Project profiles

A JSON profile under `<project>/shuttle/profiles/` can replace a built-in one with the same id when its `version` is higher, for example when a program changes a tile size before Hefesto does. The format is in "Program profile format" of the specification; a profile is checked against its limits before use, and cannot name a file outside the package folder.
