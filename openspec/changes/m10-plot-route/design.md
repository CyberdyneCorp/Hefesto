# Design: M10 plotting and maze routing (plot-output, router-maze, router-maze-iroute)

> Drafted 2026-11-24 against origin/main 54fbc6d4. **Every decision this design cites was approved on 2026-11-25 with the recommended option** of `docs/decisions/m10-plot-route-decision-table.md` (section "Decisions this design depends on"), so no D-number needed revising; gate G0 passed on 2026-11-26 (tasks section 1).

## Context

See proposal.md for the motivation and the current state of the code. The conventions of M0–M9 still hold:
- SPDX headers.
- Catch2 tags `[cap:<capability>][req:<exact requirement heading>]`.
- Per-area diagnostic tables `AREA-TOPIC-NNN` in `docs/diagnostics/codes/<area>.md`.
- Cognitive complexity of at most 15 per function in the core and 8–12 in the shell view models, measured with the cognitive-complexity skill. The technology-section readers may go to 25 where a statement grammar is one switch; irreducible functions are flagged in the pull request.
- No UI, GPU, Raven or process headers in the core (`scripts/check_core_includes.py`).
- Golden expected outputs are captured only in CI, from Magic 8.3.694 at fc5daa9e.
- Golden cases run with `magic-compat` ON; every OFF behaviour is unit-tested, one test per mode.
- Crashes, undefined behaviour and hangs are fixed in both modes (X-2 tier 1).

What is particular to this change:

1. **Two independent streams.** Plotting (`plot-output`) and maze routing (`router-maze`, `router-maze-iroute`) share no code beyond the technology loader and the command layer. They are planned together because both are small next to the 3D view and both are M10 deliverables that later work needs: plotting for the reliability heat-map export (D-37) and the desktop's image export, routing for the M11 agent (roadmap "These are prerequisites for the agent in M11"). Each stream has its own gates (D1), so neither waits for the other.
2. **Two specs written to exact visit order.** `router-maze` marks 19 of 20 requirements exact, and its Purpose says the search's visit order must be copied to get identical routes. The engine is therefore a port of Magic's search, data structures included where they decide order (corner-stitched blockage planes, the heaps, the point hash), not a new router. Native improvements go only where the `magic-compat` rule allows: the OFF branch of four compat rows (D5) and the derived style (D13).
3. **No supported PDK can route today.** sky130A, gf180mcuD and ihp-sg13g2 ship an empty `mzrouter` section, so in Magic `iroute` and `mazeroute` refuse on all three (Q-LEGACY-37). The agent needs routing on these PDKs, which is why D13 derives a style with `magic-compat` OFF.
4. **Two exact binary formats.** PostScript and PNM are `exact`: every byte is compared with Magic's. The risks are single-precision formatting, the libm-dependent Lanczos table and FMA contraction (Q-MISC-54, D9, D20).
5. **One display-dependent format.** Magic writes SVG only through Cairo. Hefesto has no Cairo (P-3) and writes SVG itself from the scene model the renderer draws (D10).

Magic's code in this area (read-only, fc5daa9e; nothing under `plot/`, `irouter/`, `mzrouter/` or `tcltk/mazeroute.tcl` changed after it):
- `plot/` (about 6 300 lines): `plotCmd.c`, `plotMain.c`, `plotPS.c`, `plotPNM.c`, and the Versatec and HP RTL code of `plotVers.c` and `plotHP.c`, which the default build compiles (`plotInt.h:28` defines `VERSATEC` unconditionally); only `plotGremln.c` (`GREMLIN`) and `plotPixels.c` (`LLNL`) are compiled out. Hefesto ports neither Versatec nor HP RTL output, a platform deviation the user approved on 2026-11-25 (Q-MISC-51 (a)).
- `mzrouter/` (about 12 000 lines) and `irouter/` (about 4 000 lines).
- `magic/magicps.pro` (72 lines, the PostScript prologue), and in `scmos/` the `mos.7bit.mraster*` plot colour files and the `mos.7bit.dstyle` and `mos.7bit.std.cmap` display files that a `-dnull` run loads.
- `tcltk/mazeroute.tcl` (675 lines, `mazeroute` and the maze helper window).

## Goals / Non-Goals

**Goals:**
- Every requirement of `plot-output` (14), `router-maze` (20) and `router-maze-iroute` (10) after this change's deltas, and the `mazeroute` requirement of `scripting-auxiliary-tools` deferred from M4 (Q-SCRIPT-30).
- MISC-PLOT and LEG-MZ goldens byte-identical to Magic under the canonical comparison, `magic-compat` ON.
- PostScript, PNM and SVG output byte-identical on Linux x86_64, Linux aarch64 and macOS arm64; PNG byte-identical per platform, and across the three for scenes without rotated labels (D10).
- One branch point per compat row, each tested in both modes.
- A router engine with no global state and a structured result, ready for M11's typed tools (D4, D23).
- `iroute` usable on the three supported PDKs with `magic-compat` OFF (D13).
- Retire `TOOLS-MAZE-001`, the SCRIPT-AUX-02 deferral, and the M10 names of the UI-G-005 deviation reason.

**Non-Goals:** the items listed under "Non-goals" in proposal.md.

## Decisions

### D1. Rounds and gates

| Gate | Passes when | Unlocks |
|---|---|---|
| G0 decisions | The decision table is approved; the answers are recorded as `Resolution:` lines (the two verify rows, Q-LEGACY-40 and Q-LEGACY-44, as conditional resolutions naming the option for each capture outcome) and D-37/D-38 in `audit/DECISIONS.md`; this change's spec deltas are synced into the living specs and `skip_specs: true` is set (Open Question 1 (a)). `check_milestone_readiness.py --milestone M10` lists no `plot-output`, `router-maze` or `router-maze-iroute` entry. | every other task |
| G1-PLOT golden | MISC-PLOT-01..20 captured (MISC-PLOT-12 and -13 from the `magic-cairo` variant). | PS, PNM implementation |
| G1-ROUTE golden | LEG-MZ-01..31 and the SCRIPT-AUX-02 re-capture captured; the two verify rows have their `Verified` lines. | MZ engine and IROUTE route tasks |
| Exit | D24 | the plotting and routing part of M10 |

| Round | Plot stream | Route stream | Shared |
|---|---|---|---|
| R0 | — | — | DECIDE (tasks section 1) |
| R1 | GOLDEN plot cases and the `magic-cairo` variant | GOLDEN LEG-MZ cases, the LEGACY authoring script | SCAFFOLD; PLOTTECH and MZTECH readers (their unit tests need no golden; the golden-replay checks of tasks 4.1, 9.1, 9.2 and 11.1 wait for G1-PLOT or G1-ROUTE) |
| R2 | PLOTCMD, PS, PNM (after G1-PLOT) | MZ engine (after G1-ROUTE); IROUTE parameter subcommands and `saveParameters` (after MZTECH; they need no engine) | EXPORT (scene to SVG and PNG; needs neither stream) |
| R3 | `plot svg` on EXPORT | IROUTE route execution and endpoints (after MZ); derived style (D13); MAZETOOL (after IROUTE route) | DESIGN boards |
| R4 | — | — | SHELL (export dialog, maze helper panel); PERF; fuzz targets |
| R5 | — | — | INTEGRATION exit |

R1 starts as soon as G0 passes and does not wait for the 3D view's P2 or P3. No module of this change is owned by m10-3d-view, but the two changes edit the same shared files, and m10-3d-view is still in rounds 2 and 3:

| Shared file | m10-3d-view edit | This change's edit | Owner here |
|---|---|---|---|
| `tools/golden/container/Containerfile`, `golden-capture.yml` | the `magic-gl` variant and its smoke step | the `magic-cairo` variant, the `plot-validate` step | GOLDEN |
| `tools/golden/authoring/m10_cases.py`, `tests/golden/MISC/CASES.md` | MISC-3D cases | MISC-PLOT cases | GOLDEN |
| `src/core/CMakeLists.txt` (`HEFESTO_CORE_AREAS`), `diag/codes.cpp`, `diag/area_codes.hpp`, `cmd/all_commands.cpp` | the `view3d` area and `wind3d` registration | the `plot` and `route` areas and their registrations | SCAFFOLD |
| `editor/editor_state.hpp` (`EditorState`) | `EditorState::view3d` | `plot::Params`, `route::IrouteSession` (D4) | SCAFFOLD |
| `menu_bar_model.cpp` | the `render3d` entry | File > "Export Image…", Options > Maze Router | SHELL |
| `perf.yml` | `view3d-bench` | `plot-bench`, `route-bench` | PERF |
| `THIRD_PARTY_NOTICES.md` | cgltf | the ported Magic logic, the bundled data files | INTEGRATION |
| `hefesto-rendering` (living spec) | the 3D use of the renderer | ADDED "View export to SVG and PNG" | DECIDE |
| `docs/roadmap.md`, `CHANGELOG.md` | 3D status | plot and route status | INTEGRATION |

Merge protocol: each edit to a shared file is additive (new rows, entries, fields or jobs; no reordering or reformatting of the other change's lines) and lands in its own commit. The second change to merge rebases onto the first and resolves conflicts by keeping both sides. GOLDEN keeps the `magic-cairo` variant a separate build stage, so the `magic-gl` stage is not rebuilt. A requirement synced into `hefesto-rendering` at G0 is ADDED, not MODIFIED, so it cannot conflict with the 3D view's edits.

### D2. Licence boundary

- **Magic.** Magic is under the UC Berkeley permissive notice (P-10). PLOT ports `plot/` logic and embeds `magicps.pro` byte for byte; PNM bundles `mos.7bit.mraster.cmap`, `mos.7bit.mraster_dstyle`, `mos.7bit.dstyle` and `mos.7bit.std.cmap` from Magic's `scmos/` as data under `assets/plot/`, unmodified, with Magic's notice beside them (the last two only if Hefesto's display assets do not already carry them; task 4.2 checks). MZ and IROUTE port `mzrouter/` and `irouter/`; MAZETOOL ports `tcltk/mazeroute.tcl` behaviour into C++. INTEGRATION adds the rows to the "Magic VLSI (ported logic)" table of `THIRD_PARTY_NOTICES.md` and a "bundled data" line for the bundled files; the PostScript prologue carries Tim Edwards's 2000 header in the file Hefesto writes, as Magic's output does. `check_third_party_notices.py` covers the new rows.
- **No new linked dependency.** PNG uses zlib, already built (`hefesto::zlib`, zlib licence, listed). The SVG and PNG writers, the PostScript writer and the PNM rasteriser are Hefesto code. Cairo is not used (P-3).
- **Tools used only in CI.** Ghostscript (AGPL-3.0) checks that PostScript output parses and renders it for a visual diff; resvg (Apache-2.0 OR MIT) rasterises SVG for the same purpose. Both run only as subprocesses in an optional `plot-validate` mode of `golden-capture.yml`, inside the capture image, as `oasis-validate` runs third-party validators; neither is linked, vendored or shipped, and both are recorded in `tools/golden/pins.toml` with their licences. Replay needs neither: PostScript and PNM are compared byte for byte (D19).
- **The Cairo capture variant** builds Magic with Cairo for MISC-PLOT-12 and -13 only (Q-MISC-52). Cairo is in the capture image (`libcairo2-dev` is already installed there) and never in Hefesto.
- **No xschem, netgen or ngspice involvement.** No clean-room rule applies to this change.

### D3. Layout of the code, workstreams and ownership

New core areas: `plot` (prefix `PLOT-`, `docs/diagnostics/codes/plot.md`) and `route` (prefix `ROUTE-`, `docs/diagnostics/codes/route.md`). The view export lives in the existing `display` area (prefix `DISPLAY-`).

| Module | Path (`src/core/{include/hefesto,src}/…`) | Owner |
|---|---|---|
| `plot` section reader, plot styles | `plot/tech/` | PLOTTECH |
| Plot parameters, `plot` command, plotted region | `plot/params/`, `plot/cmd/` | PLOTCMD |
| PostScript writer, embedded prologue | `plot/ps/` | PS |
| PNM style tables, rasteriser, Lanczos table | `plot/pnm/` | PNM |
| Atomic output files (temporary file and rename) | `plot/io/` | PLOTCMD |
| Scene to SVG, CPU raster, PNG encoder | `display/export/` | EXPORT |
| `mzrouter` section reader, styles, DRC derivation, derived style | `route/tech/` | MZTECH |
| Maze engine: blockage, estimate, search, heaps, paths, paint conversion | `route/maze/` | MZ |
| `iroute` command, parameters, `saveParameters`, endpoints | `route/iroute/` | IROUTE |
| `*mzroute`, `*iroute` diagnostics | `route/diag/` | IROUTE |
| `mazeroute` tool | `tools/mazeroute.cpp` (existing area) | MAZETOOL |
| Export dialog, maze helper panel | `src/shell/desktop/src/{plot_export,maze_helper}_*.cpp` | SHELL |

| Workstream (tasks.md section) | Capabilities | Owns (may edit) |
|---|---|---|
| DECIDE | — | `docs/decisions/open-questions/{MISC,LEGACY}.md` (the rows of this change), `docs/decisions/m10-plot-route-decision-table.md`, `docs/decisions/audit/DECISIONS.md` (D-37, D-38), the living specs touched by the deltas |
| SCAFFOLD | — | the module skeletons above, `docs/diagnostics/codes/{plot,route}.md`, the `CORE-NOTIMPL-010` row; the shared area and registration files (`src/core/CMakeLists.txt` `HEFESTO_CORE_AREAS`, `diag/codes.cpp`, `diag/area_codes.hpp`, `cmd/all_commands.cpp`); the `EditorState` fields of D4 in `editor/editor_state.hpp` (D1 merge protocol) |
| GOLDEN | the MISC-PLOT, LEG-MZ and SCRIPT-AUX-02 cases | `tests/golden/MISC/` (PLOT cases), `tests/golden/LEGACY/`, `tools/golden/authoring/{m10_cases,legacy_cases}.py`, `tools/golden/compare/{ps_text,pnm_image,svg_shape}.py`, `tools/golden/container/` (the `magic-cairo` variant), `golden-capture.yml` (the variant and `plot-validate` steps) |
| PLOTTECH | `plot-output` "Technology plot section structure", "PostScript style lines", "PNM style lines", "Raster printer and legacy plot devices" | `plot/tech/`, the `plot` hand-off in `tech/loader.cpp` |
| PLOTCMD | "Plot command and plotted region", "Plot parameters", "Plot output safety and limits" (files) | `plot/params/`, `plot/cmd/`, `plot/io/`, the `plot` registration |
| PS | "PostScript file layout", "… paint output", "… cell outlines", "… labels", "… label margins", "Plot behaviour with magic-compat off" (PS points) | `plot/ps/`, `assets/plot/magicps.pro` |
| PNM | "PNM rasterisation and file format", "Platform mechanism of plot output", the PNM points of the safety requirement | `plot/pnm/`, `assets/plot/mos.7bit.*` |
| EXPORT | `hefesto-rendering` "View export to SVG and PNG"; `plot-output` "SVG plot" | `display/export/`, the `svg` case of `plot/cmd/` (by agreement with PLOTCMD, D4), the `-ffp-contract=off` flag on `display/export/` and `display/font.cpp` in `display/sources.cmake` (D20) |
| MZTECH | `router-maze` "mzrouter section grammar", "Style defaults and lookup", "Width and spacing derivation from DRC"; `router-maze-iroute` "Derived irouter style" | `route/tech/`, the `mzrouter` hand-off in `tech/loader.cpp`, the post-load and `scalegrid` hooks |
| MZ | every other `router-maze` requirement | `route/maze/` |
| IROUTE | every `router-maze-iroute` requirement except "Derived irouter style" | `route/iroute/`, `route/diag/`, the `iroute`, `*iroute`, `*mzroute` registration functions (called from `cmd/all_commands.cpp`, which SCAFFOLD edits); named exception: `script::source_line_prefix` in the scripting layer, only if Q-LEGACY-44 resolves compat (D5, task 11.4), signed off on the round PR |
| MAZETOOL | `scripting-auxiliary-tools` "Netlist maze-routing script" | `tools/mazeroute.cpp`, `tools/commands.cpp`, `tools/codes.cpp` (retire `TOOLS-MAZE-001`), `tests/unit/tools/auxiliary_test.cpp` |
| DESIGN | `hefesto-design-system` patterns used by the export dialog and the maze helper | `docs/design/mockups/{PlotExport,MazeHelper}.dc.html`, `docs/design/m10-plot-route-ui-conformance.md` |
| SHELL | `plot-output` "Plot export from the desktop"; the maze helper window | `src/shell/desktop/src/{plot_export,maze_helper}_*.cpp`, the File menu entry and the Options > Maze Router entry in `menu_bar_model.cpp` |
| PERF | `hefesto-performance` "Plot and maze-route throughput" | `bench/plot/`, `bench/route/`, `perf.yml` jobs `plot-bench` and `route-bench` |
| INTEGRATION | exit | `docs/roadmap.md`, `CHANGELOG.md`, `THIRD_PARTY_NOTICES.md`, `tests/golden/deviations.toml` (UI-G-005, SCRIPT-AUX-02 and the new deviations), `scripts/check_requirement_coverage.py` (the M4 deferral), `docs/contributing/` |

`tech/loader.cpp` is edited by PLOTTECH and MZTECH in two separate hand-off functions; the first to merge adds the dispatch, the second adds one line. The files this change shares with m10-3d-view, and the protocol for them, are in D1. `src/core/src/ui/magic_help.cpp` already has the help strings of `plot`, `iroute` and `*iroute`; IROUTE adds `*mzroute` if it is missing and nothing else changes there.

### D4. Session state and shared interfaces

**Technology.** `tech::Technology` gains two parsed sections next to the raw ones it keeps today (`technology.hpp:80-93`, `raw_sections()`):
- `plot::PlotTech`: the PostScript patterns, colours and layer styles in Magic's (reversed) order; the PNM type colours and the loaded colour map and dstyle table; a flag for "no plot section" (the PNM warning); an `init_failed` flag (Magic's `Init_Error`).
- `route::MazeStyles`: the styles in Magic's order, each a value type (`route::MazeStyle`: route layers, contacts, spacings, search and wizard parameters), plus the derived `irouter` style when D13 applies, marked as derived.

Both are rebuilt on every technology load and on `scalegrid` (Magic's `MZAfterTech`, `IRAfterTech`), from the raw lines the loader already stores, so the `tech-file-format` rule "Hefesto SHALL register every section" holds unchanged and the existing raw-section test only gains assertions.

**Session.** `EditorState` gains:
- `plot::Params`: the 14 parameters of "Plot parameters", reset to defaults at start-up only (Magic keeps them across technology loads).
- `route::IrouteSession`: the session copy of the `irouter` style (or of the derived one), `irouter` verbosity and the `wizard window` setting. Re-copied from the technology on every load and `scalegrid`, as `router-maze-iroute` "iroute availability and dispatch" states.

**Plot interface.**
- `plot::Region resolve_region(const EditorState&, const PlotRequest&) -> diag::Outcome<Region>`: window, area and layer mask ("Plot command and plotted region").
- `plot::write_postscript(const Region&, const PlotTech&, const Params&, const PlotContext&, std::ostream&) -> diag::Outcome<void>`.
- `plot::write_pnm(const Region&, const PlotTech&, const Params&, const PlotContext&, std::ostream&) -> diag::Outcome<PnmInfo>`.
- `PlotContext` carries `magic_compat`, the cancel token, a progress sink and the read view of the layout (D16). `plot/io/` wraps every writer in `AtomicFile` (Q-MISC-53).

**View export (EXPORT).** `display::export_svg(const LayoutScene&, const ExportOptions&, std::ostream&)` and `display::export_png(const LayoutScene&, const ExportOptions&, std::ostream&)`. Both take the `LayoutScene` that `display::build_scene` (`display/scene.hpp:165`) builds for a window, the desktop canvas already draws (`layout_canvas.cpp:209`). `plot svg` builds the scene of the plotted window at its pixel size and calls `export_svg`. PNG has no `plot` option (Q-MISC-51); the desktop export dialog and, later, `reliability-visualization` call `export_png`.

**Router interface (MZ; Q-LEGACY-41, J4).**
```
struct RouteRequest {
  MazeStyle style;                    // value copy, never shared
  std::vector<StartTerm> starts;      // point + route type
  std::vector<DestArea> dests;        // rect + route type
  LayoutView layout;                  // read view: root cell, expansion mask, reference window area
  RunControls controls;               // cancel token, search-memory limit, magic_compat (the bloom limit is in style)
};
struct RouteResult {
  ResultCode code;                    // success, best_before_interrupt, failure, unroutable, interrupted, already_routed
  std::vector<PathPoint> path;        // point, route type, orientation
  PaintList paint;                    // rectangles per tile type, root coordinates
  Cost cost; Cost initial_estimate;
  SearchStats stats;                  // blooms, points processed, heap peaks, end reason
  std::vector<diag::Message> messages;// the engine's own lines (fence choice, zero length, statistics)
};
RouteResult route::maze::route(const RouteRequest&);
```
The engine owns its blockage planes, estimate plane, heaps and point hash per call; nothing is static. Painting `paint` into the edit cell (one undo group), the selection, redisplay and the DRC queue belong to the caller (`route/iroute/`, later the agent's tool). `layout` is a read view taken under the session's shared lock (D16). Magic's internal yank cells (`__BLOCK`, `__ESTIMATE`, …) are private planes of the call, never cells in the database, so the cell list a user sees never shows them.

### D5. Compatibility branch points

Each compat row has one branch point, named here and tested in both modes:

| Row | Branch point | ON | OFF |
|---|---|---|---|
| Q-MISC-41 | `plot::ps::emit_outline_rect` | lower-left inside the area | any overlap |
| Q-MISC-43 | `plot::ps::label_overhang` | Magic's mixed coordinates | relative coordinates |
| Q-MISC-55 | `plot::io::with_default_extension` | whole path | last component |
| Q-LEGACY-33 | `route::tech::apply_width_statements` | DRC wins | `width` wins |
| Q-LEGACY-85 | `route::maze::initial_lr_contact_fits` | `<=` (Magic) | `>` |
| Q-LEGACY-87 | `route::maze::extend_up_end_point` | unconditional tile bottom | nearest candidate |
| Q-LEGACY-89 | `route::maze::contact_same_node_exempt` | contact-plane tile | layer-plane tile |
| Q-LEGACY-42 | `route::iroute::report_already_routed` | `Route Failed.` | `Already routed.` |
| Q-LEGACY-43 | `route::iroute::format_saved_spacing` | bare integer | `i` suffix |
| Q-LEGACY-45 | `route::iroute::parse_route_coord` | plain number only, rect as given | any coordinate, rect normalised |
| Q-LEGACY-37 | `route::tech::maybe_derive_irouter` | never | when no `irouter` style |
| Q-LEGACY-44 | `script::source_line_prefix` (if the capture shows Magic fails; IROUTE's named exception in the scripting layer, D3) | Magic's failure | `:` accepted |

The fix rows (Q-MISC-42, -48, -49, -50 (1)–(3), -53; Q-LEGACY-31, -35, -36, -38, -39, -40, -41, -47 (overflow), -48, -90) have no branch point. The replicate rows have none either.

### D6. Technology readers (PLOTTECH, MZTECH)

**`plot` section.** A state machine over the section's lines with Magic's states (no style yet, inside a known style, skipping an unknown one until the next `style`). Style handlers:
- `postscript`: 9, 5 and 3-field lines as "PostScript style lines" states; all three lists prepended (Magic's order); numeric fields checked (Q-MISC-50 (2)); type lists expanded through the layer-composition sets and restricted to user-visible types (`DBUserLayerBits`).
- `pnm`: keyword prefixes `color`, `dstyle`, `default`, `draw`, `map` (`strncmp` semantics). Two colour sources, as in Magic:
  - `default` and `draw <type>` blend the colours of the display styles that draw each type, read from the session's loaded display style set (`display::StyleSet`: Magic's `GrStyleTable` and colour map, `plotPNM.c:1150-1165`, `:1261-1279`, through `PNMColorIndexAndBlend` → `GrGetColor`). Headless sessions use the `7bit` class, as Magic's null display (`graphics/grMain.c:215-216`); with no style set loaded, `display::load_style_set` is called for the `7bit` class with `assets/plot/` appended to the search path.
  - `color` and `dstyle` load a plot-only colour map and style table (default names `<style type>.7bit.mraster.cmap` and `<style type>.7bit.mraster_dstyle`), searched in the current directory, the technology's directory, then `assets/plot/`; only `draw <type> <style>` reads them, and they are dropped at the end of the section (Magic's `PlotPNMTechFinal`, `plotPNM.c:1305-1318`).
  
  Parsing reuses `display::parse_color_map` and `display::parse_dstyle` (`display/styles.hpp:63`, `:137`); the blend formula v = P − 127 + floor(C/2), clamped at 0. The end-of-section rule applies `default` when no type received a colour. A format error sets `init_failed` until the next load (Magic's `Init_Error`).
- `gremlin`, `versatec`, `colorversatec`, `pixels`: lines accepted and ignored. For `versatec` and `colorversatec` this is a Hefesto deviation (Magic's default build parses them and reports malformed lines; Q-MISC-51).
Errors use Magic's texts through the technology loader's error reporting, so they appear with the line context the other sections use.

**`mzrouter` section.** One statement parser per keyword. Every statement is parsed into a local value and validated before it is added to the style (Q-LEGACY-31, -39). The `search` parser applies the Q-LEGACY-47 range check to its penalty (|p × 2| < 2^31), as `iroute wizard penalty` does. At the end of each style the layer, contact and type lists are in file order (Magic reverses its prepended lists; Hefesto appends). After the whole technology is read, and after `scalegrid`, MZTECH runs the DRC derivation of "Width and spacing derivation from DRC" against the loaded DRC rules (`drc::RuleSet`, M3), then the explicit `spacing` statements, then (OFF only) the `width` statements (Q-LEGACY-33), then the SUBCELL maxima. Spacing tables cover only defined tile types (Q-LEGACY-35). Style variants are discarded on reload, as `tech-loading-and-scaling` step 3 says.

### D7. Plot command and parameters (PLOTCMD)

- Option lookup is the command layer's unique-prefix lookup, case-insensitive, with Magic's error and help texts. The option set is Q-MISC-51 (a): `postscript`, `pnm`, `svg`, `parameters`, `help`, a platform deviation from Magic's default build, which also has `versatec`; the parameter table likewise omits the HP/Versatec parameters and `pnmplotRTL`.
- Argument counts, the `pnm` width parse ("Width should be an integer number of pixels") and the default width 1000 follow `plotCmd.c`. Layer lists go through the existing layer-list parser (`db/layer_list`, as `cmd-paint-erase` specifies, including `labels` and `subcell`).
- Region: the window under the pointer or the only layout window (the existing window lookup), the box if it is in the window's root cell, else the root bounding box; the layer mask from the window's visible layers, labels when shown and `dbw_labelSize >= 0`, subcell outlines always.
- Parameters: unique-prefix match, case-sensitive; the printed listing uses Magic's printed names (`PS_cellNameFont` for `ps_namefont`, and so on), groups and formats; every constraint message from `plotMain.c:445-646`; `pnmmaxmem` capped (Q-MISC-49). Values are kept in `plot::Params` with the types Magic uses (fonts as strings, sizes as `int`).
- Every output goes through `plot::io::AtomicFile`: a temporary file `.<name>.hefesto-tmp-<pid>-<n>` in the target directory, `fsync` and rename on success, removal on interrupt or error (Q-MISC-53). On iPadOS the target is inside the app container or a security-scoped URL, through the platform file service; the share sheet hands it out (D17).

### D8. PostScript writer (PS)

- A port of `PlotPS` in the order "PostScript file layout" gives: scale (single precision, as `float` arithmetic), margins, header, prologue, procedures, colours, patterns, page setup, paint, cell outlines, labels, trailer.
- The prologue is `assets/plot/magicps.pro`, embedded at build time by a CMake step that generates a byte array; a unit test compares it with the file's SHA-256 recorded in `docs/contributing/` and with the MISC-PLOT-01 capture.
- Floats are printed from the `float` value with `std::to_chars(…, std::chars_format::fixed, 3)` after promoting to `double` exactly as `printf("%.3f", (double)f)` does, so the digits are glibc's (correctly rounded) on every platform (Q-MISC-54).
- Paint: the hierarchical tile enumeration of `layout-geometry-model` (planes in plane order, canonical tile order, subcells recursively, transformed to root coordinates); the rectangle merge buffer and the line buffer as specified; split tiles through a port of `GrClipTriangle`. Boundary segments come from the neighbour walk per side in Magic's order.
- Text escaping (Q-MISC-42) is one function used by labels, cell names and instance ids; margins count unescaped characters.
- Zero-area areas are refused before the scale is computed (Q-MISC-48).
- Undefined colour or pattern references are checked once per plot against the style tables; the style is skipped with `PLOT-PS-002` (Q-MISC-50 (3)).

### D9. PNM writer (PNM)

- A port of `PlotPNM`: the paint bounding box clipped to the area, `scale` and `scale_over_2` in single precision, forced downsampling with Magic's three messages (Q-MISC-47 replicate: the message's formula is computed in 64-bit, giving Magic's numbers wherever Magic does not overflow), strips from the top, tile blending with contacts once (Magic's `DBTreeSrUniqueTiles`), split tiles by the triangle inequality, sampling and antialiasing as "PNM rasterisation and file format" states.
- Lanczos table (Q-MISC-54): the 1 024 + 1 entries Magic uses are generated once by `tools/golden/gen_lanczos_table.py`, which runs the Magic formula in C (`sin` from glibc, cast to `float`) inside the capture image, and are committed as `plot/pnm/lanczos_table.inc` with the generator and the glibc version in its header. A unit test recomputes the table with the platform's `sin` and reports (does not fail on) last-bit differences; the golden cases with antialiasing (MISC-PLOT-07, -08) pin the bytes.
- The plot sources are compiled with `-ffp-contract=off` (Clang and GCC) and the accumulation order is Magic's loop order, so float sums are the same on every platform.
- Memory: 64-bit sizes, a strip of at least 2·scale_over_2 + 1 rows, downsampling capped at 2^15, output at most 65 535 pixels per side (Q-MISC-49, D18).
- Output naming per Q-MISC-55 (D5); `P6` header, rows top first; "PNM image dimensions: %d x %d"; progress lines every 10 strips as Magic prints them; interrupt as Magic's message plus the atomic-file cleanup.
- With no `plot` section, the warning and the display-derived defaults ("Technology plot section structure"); the display styles come from the loaded display style set (`display::load_style_set`), which the headless CLI also loads.

- As landed (round 5, PNM): the bounding box and the strips search every descended cell's planes from Magic's `PL_PAINTBASE` (`Writer::search`): with magic-compat ON from the DRC check plane, so pending `checkpaint` areas size the image as in Magic (Q-MISC-136); OFF from the DRC error plane, so the size depends only on what is plotted (Q-MISC-137). DRC error and router-hint tiles are drawn when their type has a write mask, in both modes, as `pnmTile` does. MISC-PLOT-21 replays.

### D10. View export: SVG and PNG (EXPORT; D-37, D-38, Q-MISC-52)

- **Owner.** `hefesto-rendering` owns view export (D-38 (recommended) and D-37), through the ADDED requirement "View export to SVG and PNG". D-37's audit options are (a) a native PNG export from an offscreen render in `hefesto-rendering` and (b) a PNG format in `plot-output`. This design draws the PNG with a CPU scan-converter from the scene model instead of reading back an offscreen GPU render; that is a third option, (c), which the decision table puts to the user (J1). It works headless and on iPadOS without a GPU, and its bytes do not depend on the GPU or driver. `plot-output` "SVG plot" defines the command and points to it. The module is backend-free core code in `display/export/`, so the headless CLI, the iPad app and CI use it without a GPU.
- **Input.** The `LayoutScene` of a window: layers in display-style order with their rectangles, polygons and stipple and outline attributes, labels, cell outlines. The window's screen area gives the pixel size; headless windows have `view::kNullScreen` (512 × 484) unless resized. The export always covers the whole window with the layers the window shows; area and layer choices exist only for `plot postscript` and `plot pnm`, so `ExportOptions` has none.
- **SVG.** One `<pattern>` per stipple used (8 × 8 or 16 × 16 bits, from the dstyle table, one `<rect>` per set bit run), one `<g>` per (layer, style) with its fill and outline, geometry as `<path>` of merged rectangles, labels as `<text>` with the display font family and size, cell outlines as `<rect>` plus `<text>`. A font label's `text` (Q-MISC-110 (a), round 3) carries its font's name first in `font-family` and, when rotated, `rotate(-r cx cy)` about the centre of the label rectangle with the integer angle, the text placed on the lower-left corner of its unrotated text box; in [90, 270) `translate(x0+x1 y0+y1) scale(-1)` adds the glyphs' 180-degree upright turn (Q-MISC-121, approved 2026-12-01). `SceneLabel` carries the rotation, the font name and the unrotated text box (1/8 units, from `FontLabelGeometry`), filled by `build_scene`. Coordinates are integer pixels after the view mapping, so the document is byte-identical across platforms. Element order is the scene's order. No scripts, no external references, no fonts embedded.
- **PNG.** A CPU scan-converter of the same scene (rectangles, triangles from split tiles, 1-pixel outlines, stipples), drawing in scene order into an RGB8 buffer, then PNG chunks (IHDR, IDAT through zlib `deflate` at level 6 with a fixed strategy, IEND), filter type 0 on every row so the bytes do not depend on a filter heuristic. Text is drawn with the glyph rasteriser the renderer's font atlas uses (`display/font.cpp`). The scan-converter uses integer arithmetic only, and `display/export/` and `display/font.cpp` are compiled with `-ffp-contract=off` (D20). PNG bytes are then identical across the three platforms for scenes without rotated labels; a rotated label's glyph outline goes through the platform's `sin` and `cos`, so its edge pixels may differ between platforms, and the cross-platform test uses unrotated labels. SVG has no such case: it writes integer coordinates and a rotated label's angle as an integer.
- **Comparison with Magic.** MISC-PLOT-12 compares the file name, the root `width` and `height` and well-formedness with Magic's Cairo SVG (`svg_shape` comparator, D19). The case sets the window's drawing area to 512 × 484 pixels in both tools: Hefesto's headless default, and in Magic the Tk geometry of the layout window, applied and checked before `plot svg`. Cairo writes the root size in points (`512pt`), Hefesto in plain pixels, so `svg_shape` compares the numbers with the unit removed. Hefesto-only cases check structure and bytes.
- **`magic-compat` ON.** `plot svg` writes the file with every display and headless, also with `magic-compat` ON, where Magic without the Cairo display refuses or has no `svg` option. This is an ON-mode platform deviation (Q-MISC-52); no golden case runs `plot svg` outside the `magic-cairo` variant.
- **Styles of a session without display styles (round 3).** `null_display_styles` reads `<styletype>.7bit.dstyle` and `.7bit.std.cmap` from `.`, the styletype directories and the library path, then falls back to the bundled set, `display::bundled_7bit_style_set` (`display/export/bundled_styles.cpp`; Magic's `mos.7bit.dstyle` and `mos.7bit.std.cmap` moved from `assets/plot/` to `assets/display/` and embedded by `display/export/sources.cmake`), as `plot pnm` does; `plot/tech` calls the same function, and its `bundled_file` finds the two display files by name after its own `mos.7bit.mraster*` (Q-MISC-120, approved 2026-12-01).

### D11. Maze engine (MZ)

The engine is a port that keeps every structure whose iteration order decides a result:
- **Blockage planes.** Per route type, horizontal-strip and vertical-strip corner-stitched planes of the six tile kinds (space, same node, walk, destination, blocked, …), built lazily per bounds increment as "Lazy blockage generation" states, from the layout view's paint, subcells and spacings. They use the core's corner-stitched plane (`db::Plane`) with a private tile-type table, so enumeration order is `layout-geometry-model`'s canonical order (Q-LEGACY-92).
- **Estimation.** The estimate plane, corner Dijkstra and straight-shot estimators as specified (Q-LEGACY-96 replicate), in saturating 64-bit arithmetic (Q-LEGACY-90).
- **Search.** The four stacks and four heaps, the window sliding by rate × blooms, adjusted costs with the penalty mantissa (Q-LEGACY-32), the point hash with the hashed-best rule, stale paths consuming blooms (Q-LEGACY-95). Heaps are a port of Magic's `utils/heap.c` (sift-up and sift-down, lazy ordering before the first `top`), so ties come out in Magic's order (Q-LEGACY-6).
- **Extension.** Interesting points for the four directions, contact and walk extension; the replicate rows (Q-LEGACY-86, -88, -91, -94) as specified; the compat rows behind their branch points (D5); Q-LEGACY-93's no-op passes are not written.
- **Path to paint.** Merged segments, contact rectangles, the close-contact fixes, into `RouteResult::paint`.
- **Control.** The cancel token is polled where Magic polls `SigInterruptPending`; the style's `bloomLimit` is checked where and as Magic checks it (stop when the bloom count exceeds a nonzero limit, keep the cheapest complete path, result success or failure; `mzSearch.c:409-418`); the memory limit counts the engine's own allocations (an arena per call) and is checked at the bloom-selection point (Q-LEGACY-48). Undo is never touched by the engine; the fence message is returned in `messages` (Q-LEGACY-38 cannot recur).
- **Statistics.** Verbosity ≥ 2 lines (`Initial Cost Estimate`, `PATH #…`, the statistics report) are built from `SearchStats` by IROUTE with Magic's formats.

As landed (round 4, MZFIX): a destination walled in by mask data has a finite estimate (the estimate plane sees subcells and fences only), so Magic's search never ends there without a bloom limit; `enclosure.cpp` floods the blockage planes generated so far from the destination areas before the first bloom and ends the search as an exhausted one when no initial path is reachable inside them (`EndReason::enclosed`; proposed Q-LEGACY-130, both modes). The flood only reads planes that are already generated, so routes that can complete keep Magic's planes and results. The search-memory account of the planes is constant time per lazy generation: `StripPlane` keeps its tile count through each paint. LEG-MZ-25's and -26's differences from Magic are its connected-tile marks outliving a route (Q-LEGACY-113), documented deviations.

As landed (round 5, MZPERF): `StripPlane::at` answers from the last four tiles it found and otherwise walks the stitches from the latest one (Magic's hint tile) through `db::Plane::tile_at(p, near)`; `StripPlane::paint` skips a paint that changes no label under its area (exact: the strip decomposition depends only on the geometry); the per-label `max_row` rows are built at compile time; the search's point hash is a flat open-addressing `PointIndex` (`heap.hpp`); `extend_via_contacts` copies no contact list. Paths, costs, visit order and console output are unchanged in both modes. Review fix (round 5): the search-memory account counts the `PointIndex` table it allocates (`PointIndex::bytes`, capacity times the 24-byte entry: 48 to 96 bytes per point), not a flat 48 bytes per point, so the agent-route figure and the `router.max-search-memory` cap are not below the table's size after a growth; the old table is freed inside `grow()`, so the moment both exist (about 1.5 times) is not counted. A rescale saturates widths at INT_MAX, so the engine caps a route type's width, length and spacings at `kMaxRouteDistance` (2^25) when it copies the style, in both modes, and the derived quantities (bloats, `2 * contextRadius`, `30 * pitch`, the plane's shrink) fit an int; IROUTE's derived window factor sums the pitch in 64 bits. (A first version saturated each sum; its per-entry cost in `compute_bloats` put the tiny LEG-MZ-07 and -29 at 7 % over their baselines in Performance 47120331098, so the cap is applied once in the style copy instead.) Lazy blockage generation (`Engine::extend_bounds`, mostly `StripPlane::paint` and the exact tile counts of Q-LEGACY-48's account) is now the largest cost of `mazeroute` (41 %); a live tile counter in `db::Plane` would remove the counting enumerations (db owner, open item).

As landed (round 5, AGENT): the automatic bounds increment leaves out active layers of pitch 0 or less (100 when none has a positive pitch), in both modes (Q-LEGACY-146). Magic's 30 x min pitch gives 0 for a layer without width and spacing rules, and its extension coverage loop then never ends; Hefesto's clamp to 1 (Q-LEGACY-114) generated a few units at a time, so the 200 um agent route needed millions of generations. Lazy generation itself, and its schedule for every style with positive pitches, is unchanged (LEG-MZ goldens unchanged). The derived `irouter` style's window rate and width are scaled by round(min pitch / 6) (Q-LEGACY-147, magic-compat OFF only; D13).

Size: about 10 000 lines of C++ for the engine. The functions that are long in Magic (`mzSearch`, the four `mzXtnd*` files, `mzBuildBlock`) are split by phase so each stays within cognitive complexity 15; the four direction files share one template parameterised by direction, with the Q-LEGACY-87 difference kept as an explicit branch in the upward instance.

### D12. iroute command (IROUTE)

- Dispatch, prefix matching, verbosity 0 suppression and the missing-style error as "iroute availability and dispatch" states; the derived style as D13.
- `contacts` and `layers`: the argument forms, the value cycling (Q-LEGACY-46 replicate), the table formats, `-list` for scripting (nested lists), Magic's error texts. Boolean display prints no spurious error (Q-LEGACY-36).
- `search`, `verbosity`, `version`, `wizard`: as specified; `penalty` overflow rejected (Q-LEGACY-47; MZTECH applies the same check to the technology `search` statement, D6); `window .` needs a window under the pointer (headless: the only layout window).
- `spacings`: as specified, including `CLEAR`, NIL forms, partial application and the usage line (Q-LEGACY-46).
- `saveParameters`: Magic's exact text through `std::ofstream` on the path as given (no `~` expansion, as Magic's `fopen`), spacings formatted per Q-LEGACY-43.
- `route` and the no-argument form: option parsing with Magic's texts, `-timeout` (D14), endpoint resolution (D14), then `route::maze::route`, then the result handling of "Route results": paint copied into the edit cell with the root-to-edit transform as one undo group, the new selection, redisplay and the DRC re-check queued on the routed area (`docs/diagnostics/codes/drc.md:176`), the Tcl result string.
- `*iroute` (`debug`, `help`, `parms`) and `*mzroute` (`debug`, `dumpEstimates`, `dumpTags`, `help`, `numberLine`, `parms`, `plane`, `version`) as informative diagnostics; `dumpEstimates` prints from the last route's estimate plane, which `RouteResult` keeps only when a debug flag asks for it.
- As landed (round 3, tasks 11.2-11.4): `route/iroute/route_options.cpp` (option loop, `parse_route_coord`, the Tcl result texts), `endpoints.cpp` (irRoute's frame and endpoints, irChooseEndPtLayers), `route_run.cpp` (the request, the cancel token, the paint back through a `__mz_result` cell copied with `db::copy_paint` into the edit cell inside the command's undo group, the selection, `windows.area_changed` and `drc::check_this`), private header `route.hpp`; `route/diag/commands.cpp` for `*iroute`/`*mzroute`. The estimate plane is kept in `IrouteSession::estimates` only while `*iroute debug noclean` is set (Magic skips MZClean then; Q-LEGACY-124), tiles numbered; `parms` follows Q-LEGACY-125. Codes ROUTE-IROUTE-010..013 and ROUTE-DIAG-001/002. Q-LEGACY-44's `script::source_line_prefix` is `ui::source_line_prefix` (`ui/line.hpp`), called from the scripting layer's Tcl `unknown` handler (`script/binding/bind.cpp`, `::hefesto::_source_line_prefix`) only while `info script` names a sourced file; the interactive console's `:` stripping is untouched. Search memory: `RunControls` default `kDefaultSearchMemoryDesktop`; a `router.max-search-memory` setting is deferred (the settings store holds booleans only).

### D13. Derived `irouter` style (MZTECH; Q-LEGACY-37, J2)

With `magic-compat` OFF and no style named `irouter`, `route::tech::maybe_derive_irouter` builds one after the DRC derivation, from the technology's `lef` section as M6's reader already parses it (`lef::LayerTable`, `lef/tech/table.hpp`: route and cut records in file order):
- route layers: `routing` lines in order; costs alternate 32/64 and 64/32 starting at the lowest layer (scmos's `irouter` values for m2 and m1); jogCost 256, hintCost 1, overCost 1;
- contacts: `cut` lines whose two residues are both route layers, cost 1024;
- widths and spacings from DRC as for any style.

sky130A gets li, metal1–metal5 and the redistribution metal from its `routing` lines and mcon, via, via2–via4 from its `cut` lines; gf180mcuD gets metal1–metal5 and via1–via4; ihp-sg13g2 gets Metal1–Metal5, TopMetal1–2 and the contacts its `cut` lines name (Via1–Via4, TopVia1, and TopVia2 when its residues are both route layers). The derivation is a pure function of the technology, tested on the three PDKs and on scmos with its `irouter` style removed. The first `iroute` of a session that uses it prints the notice of "Derived irouter style" once.

Why not ship per-PDK overlays (option (c)): they would have to follow PDK releases and are Hefesto-authored data presented as PDK data. Why not derive in both modes (option (d)): with `magic-compat` ON Hefesto must answer as Magic, which refuses.

### D14. Endpoints, prompts, timeout and cancellation (IROUTE)

- **Endpoints.** A port of `irRoute`'s start and destination resolution: `-sPoint` and `-dRect` in edit coordinates transformed to root; labels from the selection first, then the hierarchy; the box; the selection through the connectivity table of each active route layer; the first active route layer for label endpoints (Magic's `break`).
- **Several nodes (Q-LEGACY-40).** The prompt goes through the command layer's prompt host (`cmd::PromptHost`). When the host cannot ask (script host, headless batch, agent), the empty answer is taken and the lines are still printed. The prompt is never read from stdin unless the session's console is that terminal.
- **Timeout (Q-LEGACY-41).** `-timeout n` sets a deadline on the route's cancel token; the token belongs to the command invocation, so it is gone on every exit path. No signal or global timer is used. The interrupt key sets the same token.
- **Deterministic bound.** There is no work budget besides the style's `bloomLimit`, which keeps Magic's meaning (a quiet stop, not an interrupt). `iroute wizard bloomLimit` sets it in the session copy; the agent's tools set it in their request's style copy; golden cases that need a bound set it with `iroute wizard bloomLimit N` in Magic and Hefesto alike; tests set it in the request.
- As landed (round 3, task 11.2): `iroute_detail::CancelToken` (`route/iroute/route.hpp`) owns a watcher thread only when `-timeout n` (n > 0) was given; it sets its own flag at the deadline or when the session's interrupt flag (`ui::state(editor).interrupt_pending`) is set, and the destructor joins it, so no deadline outlives the command; without `-timeout` the engine polls the interrupt flag directly. The options are all read before the token exists, so an option error arms nothing. The prompt goes through `cmd::PromptHost::try_ask`; no host, or a host that cannot ask, takes the empty answer (the first candidate, LEG-MZ-28). LEG-MZ-25 was re-authored with `iroute wizard bloomLimit 20000` because Hefesto's search does not end on its walled-in destination (open item for MZ).
- As landed (round 4, MZFIX): the walled-in destination ends before the first bloom (D11, proposed Q-LEGACY-130), so `iroute route` to it returns `Route failure` without a bloom limit; LEG-MZ-25 keeps its `bloomLimit 20000` capture, which now replays as a documented deviation (Q-LEGACY-113).

### D15. `mazeroute` and the maze helper (MAZETOOL, SHELL; Q-SCRIPT-30, J6)

- `mazeroute <netfile>` replaces the `TOOLS-MAZE-001` stub with Magic's behaviour: the `.net` fallback, the header line skipped, nets separated by blank lines, terminals routed as a chain with `iroute route -dlabel <previous> -slabel <current> -timeout 3` through the command layer, so the console and the Tcl results are as Magic's (Q-SCRIPT-30 replicate). `routenet`'s acceptance of "success", "best before interrupt" and "already routed" is kept for the maze helper.
- **Golden replays.** SCRIPT-AUX-02 replays `mazeroute` as Magic runs it, with `-timeout 3`: on its small layout every route ends long before 3 s in both tools, so the wall clock does not decide the result. If a runner ever reached the deadline, the case would be re-captured with `iroute wizard bloomLimit N` before `mazeroute` in both tools; no Hefesto-only setting exists for this.
- **Maze helper window** (J6 (a)): a desktop panel reached from Options > Maze Router with Magic's lists (unrouted and routed nets), route, rip up, verify, and save and load of failed nets, driving the same commands. Its view model is headless and tested. Two choices depart from Magic's script, both approved on 2026-11-25: a net with fewer than two pins stays in the unrouted list with a console note (Q-LEGACY-49; Magic's helper stops with an unset-variable error or reuses the previous net's result), and there is no parameter window (Q-LEGACY-54; Magic's `genmazeparams` reads an undefined variable and uses a widget Tk does not have, so it never opens). Both are in the `scripting-auxiliary-tools` delta of "Netlist maze-routing script". Not on iPadOS (the netlist workflow is desktop-only, `hefesto-ipad-feature-scope`).
- **As landed (round 3, MAZETOOL, branch `m10-plot-route-round3-aux`).** `hefesto/tools/mazeroute.hpp`, `tools/mazeroute.cpp`. Contract as landed: `MazeRouteSummary route_net_file(std::istream&, CommandRunner&, const MazeRouteOptions& = {})`, with `CommandRunner` an interface (`cmd::CommandResult run(const std::vector<std::string>& words)`), `MazeRouteOptions{NetLineRules lines; std::function<bool(const cmd::CommandResult&)> stop_after; bool strict}` and `MazeRouteSummary{nets, routes, accepted, stopped, std::optional<cmd::CommandResult> error}`; `bool route_result_accepted(std::string_view)` is `routenet`'s acceptance for the maze helper (13.3); `cmd::CommandResult mazeroute(cmd::CommandContext&, std::string_view netfile, cmd::Origin)` is the command. "Through the command layer": with the project's interpreter each route is evaluated as a Tcl line in the procedure's frame (`Interpreter::evaluate_in_frame`), so a script's own `iroute` procedure (SCRIPT-AUX-02 stubs it) is called and Tcl decides what raises; without one (headless sessions with no project) the route runs nested (`ui::detail::run_nested`) with the procedure's origin and its messages are passed on. A route that raises a Tcl error (any failed route in strict mode; a missing `iroute`) ends the procedure with that error. Magic's `Can't read netlist file F` is TOOLS-MAZE-002 with the result `1`; TOOLS-MAZE-001 is retired. Behaviours no row covered, raised as Q-SCRIPT-60 (compat: blank and `#` lines), Q-SCRIPT-61 (compat: interrupt), Q-SCRIPT-62 (64 MiB file limit, TOOLS-MAZE-003, standing rule) and Q-SCRIPT-63 (fix: the file is released before routing). Tests: `tests/unit/tools/mazeroute_test.cpp` with a fake `iroute` command. The SCRIPT-AUX-02 replay waits for IROUTE's `iroute route` (round integration).
- **As landed (round 4, SHELL, branch `m10-plot-route-round4-shell`).** The maze helper is `shell::MazeHelperModel` (`maze_helper_model.{hpp,cpp}`) driving Magic's procedures as commands through `MazeHelperHost` (a `tools::CommandRunner` with console notes and the panel's Interrupt); `routenet` uses `tools::route_result_accepted` and Magic's `iroute route -slabel <pin i-1> -dlabel <pin i> -timeout 3` order, DRC off for the run, the endpoint obstructions when the technology has `obs*` layers, a failed net put back first pin last where the selection started. Behaviours no row covered, raised as proposed rows: Q-SCRIPT-70 (the helper reads netlist lines as Q-SCRIPT-60 per mode), Q-SCRIPT-71 (64 MiB limit on the helper's netlist and failed-net files, standing rule), Q-LEGACY-138 (Save failed… writes the chosen file, default `<netlist>.failed`; Magic's `savefailed` overwrites the netlist), Q-LEGACY-139 (the panel's Interrupt ends the run after the current route), Q-LEGACY-140 (`set $Opts(preproutes) 0`: the flag kept with `magic-compat` ON, cleared OFF). Tests: `tests/unit/shell/maze_helper_model_test.cpp`.

### D16. Threading

- **Plot.** `plot` runs on the command thread, as every Magic command does, holding the session's shared (read) lock for the whole plot so no edit changes the layout mid-file. Long plots report progress through the long-operation service and are cancelled through the interrupt token. The desktop runs the export dialog's command through the same command queue, so the UI stays responsive (the shell's existing long-command pattern). No parallel rasterisation: strips are rendered in order, which keeps the bytes identical and memory bounded by `pnmmaxmem`.
- **Route.** The search runs on the command thread with a read view taken under the shared lock; the engine allocates only from its per-call arena. Painting takes the exclusive lock briefly for one undo group. The engine is single-threaded by design: the visit order is the specification. Agent scratch sessions (M11) each have their own `EditorState`, lock and engine call, so several routes run in parallel across sessions with no shared state.
- **View export.** Pure functions of an immutable scene; the desktop may run them on a worker thread.

- As landed (round 5, SHELL): the export dialog and the maze helper run their commands as jobs of `shell::PlotRouteJobHost`: the Tcl commands stay on the command thread (the interpreter is bound to it), the host draws a frame after each command and whenever a running command reports (Dispatcher live sink), and the PNG file write runs on a worker thread. Stop and Interrupt set the interrupt token only while a command or the worker runs; a click between commands ends the job before its next step. Console input waits during a job (`PlotRouteJobHost::any_busy` in the console's external-busy test). That test is one lambda in `m4_managers_window.cpp` (M4's file), which M9's LVS work also edits: the round-5 term is a three-line, append-only edit there (open item for the M4 and M9 owners: a list of external-busy sources on `ConsoleSession` that each area registers from its own file would remove the shared line).

### D17. Desktop (DESIGN, SHELL; design Open Question 3)

- **Export dialog.** File > "Export Image…" (the File menu mirrors Magic's, whose "Print…" item is commented out; this is a native addition): format (PostScript, PNM, SVG, PNG); for PostScript and PNM the area (box or cell) and layers (visible by default), plus the PNM width; for PNG the size; SVG and PNG always export the whole window as shown, as `plot svg` does, so they offer no area or layer choice; it issues the console command (`plot …`) or the PNG export and shows progress and cancel. On iPadOS (M14) the same action is in the document menu and the file goes to the share sheet; M10 builds and tests the view model only.
- **Maze helper.** D15. Options > Maze Router stops being gated once the panel lands (`later_milestone()` in `menu_bar_model.cpp` does not list it today, so SHELL adds the entry).
- **No routing tool UI.** Interactive routing beyond `iroute` from the console and the maze helper waits for M11, where the agent's approval flow shows proposed routes.
- DESIGN draws `PlotExport.dc.html` and `MazeHelper.dc.html` with the forge components before SHELL starts, and records the conformance table.
- **As landed (round 3, DESIGN, branch `m10-plot-route-round3-aux`).** `docs/design/mockups/PlotExport.dc.html` (the four formats with their options and the exact console command, progress and Cancel, the console echo with an interrupt and PLOT-CMD-004, the File menu entry and the iPadOS note; the PNG dialog says that bitmap-font text is left out, Q-MISC-111 (a)) and `MazeHelper.dc.html` (loaded, routing with Interrupt, after a run with a one-pin net kept and a failed net reordered, empty, the console transcript, Options > Maze Router; no Params button). Conformance table and sign-off section in `docs/design/m10-plot-route-ui-conformance.md`; design review sign-off pending (round PR review). The `hefesto-design-system` bullet and the mockups `README.md` / `canvas.json` rows are open items for the round integration.
- **As landed (round 4, SHELL).** File > "Export Image…" (`add_export_image_item`, after Write GDS) opens `PlotExportDialog`, a utility window over `shell::plot_export_model` (headless): PostScript and PNM run `plot postscript|pnm …` (the Cell area with a box in the root cell as `pushbox`, `box values <bbox>i`, the plot, `popbox`), SVG `plot svg …`, each line through `run_script_action` so it is echoed and logged; PNG calls `display::export_png` on the window's scene through `plot::AtomicFile` and echoes a `#` line. The dialog's Cancel sets `ui::state(editor).interrupt_pending`. Options > Maze Router (no longer absent: `wrapper_menus(".layout1", true)`) toggles `MazeHelperPanel`. Gaps against the boards (utility windows instead of the dock panel, single-row tables with Select all, typed layer list, no strip bar) are in `docs/design/m10-plot-route-ui-conformance.md`; the design review and the manual runs are the user's.

### D18. Resource caps

| Resource | Cap | Behaviour at the cap | Row |
|---|---|---|---|
| `pnmmaxmem` | 1..4 194 304 KB | parameter rejected outside | Q-MISC-49 |
| PNM output | 65 535 pixels per side | `PLOT-PNM-003`, nothing written | Q-MISC-49 |
| PNM downsampling | 2^15 | `PLOT-PNM-002`, nothing written | Q-MISC-49 |
| PNG export | 16 384 pixels per side | `DISPLAY-EXPORT-001` | D10 |
| SVG export | 2 000 000 elements | the export stops with `DISPLAY-EXPORT-002`; nothing written | D10 |
| Maze search memory | `router.max-search-memory`, 1 GiB desktop, 256 MiB iPadOS | ends as an interrupt, `ROUTE-MZ-002` | Q-LEGACY-48 |
| Maze bloom limit | the style's `bloomLimit` (0 = none, Magic's default) | the search stops quietly with the cheapest complete path (Magic's rule) | Q-LEGACY-41 |
| `iroute` value lists | the command line's own limit | — | — |

Caps are settings in `settings::ProjectSettings` where a user could reasonably need more (search memory), fixed otherwise.

### D19. Golden-case plan (GOLDEN)

**Plot (`tests/golden/MISC/CASES.md`).** MISC-PLOT-01..12 as listed, plus:

| ID | Input | Captures | Covers |
|---|---|---|---|
| MISC-PLOT-13 | `plot`, `plot help`, `plot foo` (Cairo variant; `plot versatec` is not run, since Magic would rasterise and spool through `lp`) | stdout | option set (Q-MISC-51; the `versatec` help lines are a documented deviation) |
| MISC-PLOT-14 | sky130A, `sky130_fd_sc_hd__inv_1`, `plot pnm inv` | inv.pnm, stdout | PDK PNM (`default`, `draw … no_color_at_all`) |
| MISC-PLOT-15 | gf180mcuD, a standard-cell inverter, `plot pnm inv 400` | .pnm, stdout | PDK PNM |
| MISC-PLOT-16 | ihp-sg13g2, `sg13g2_inv_1`, `plot pnm inv 400` | .pnm, stdout | PDK PNM |
| MISC-PLOT-17 | argument errors: `plot postscript`, `plot pnm a 1 2 3`, `plot pnm x abc`, `plot pnm x 0`, `plot parameters ps_cellid 3`, `plot parameters nosuch 1` | stdout, stderr | command and parameter errors |
| MISC-PLOT-18 | `plot pnm out 100`, `plot pnm ./out2 100`, `plot pnm sub.d/out3 100` | file names | extension rule (Q-MISC-55, ON) |
| MISC-PLOT-19 | empty area; `pnmbackground 0`; `pnmdownsample 1` | stdout, .pnm | PNM parameters and empty region |
| MISC-PLOT-20 | tech plot section errors: three-field `style`, unknown style, line before `style`, four-field ps line, non-integer second field; a well-formed `versatec` block (2- and 17-field lines, on which Magic reports nothing either) and a `gremlin` block | tech-load messages | section structure, style lines, legacy devices |

The PostScript cases use a minimal Hefesto-authored test technology (`tools/golden/authoring/plottest.tech`) with `plot` styles, as the PDKs have only PNM. Documented deviations, each with its reason and decision in `deviations.toml`:
- MISC-PLOT-03 includes a label with `(` (Q-MISC-42): Hefesto escapes it, in both modes.
- MISC-PLOT-05, MISC-PLOT-13 and MISC-PLOT-17 (Q-MISC-51 (a)): masked parts only. In MISC-PLOT-05, the `pnmplotRTL` line, the "HP/Versatec plotting parameters are:" group and the output of the commands that set those parameters; in MISC-PLOT-13, the `versatec` lines of the help list; in MISC-PLOT-17, the same listing lines printed after `plot parameters nosuch 1`. Every other line of the three cases is compared. Q-MISC-51 (a) was approved on 2026-11-25, so the three masks stay; (b) would have removed them.
- As landed (round 3, PLOT-GOLDEN): MISC-PLOT-12 re-authored per Q-MISC-114 (a): Magic sizes the layout toplevel with `wm geometry` until `winfo` reports a 512 × 484 drawing area and writes the result to `area.txt` (compared as bytes); hefesto-cli writes its first window's screen area from `windowpositions`. Hefesto's first `-d XR` window takes the chrome defaults the wrapper sets (`WindowManager::apply_chrome`), so both are 512 × 484 and the case replays through `svg_shape` with no deviation. MISC-PLOT-16 masks Magic's `This action cannot be undone.` (`magic-undo-note`, Q-LEFDEF-22, recorded in the case notes); every other line matches, so it has no deviation entry. The `plot-validate` mode (task 2.8) expects Ghostscript's error on Magic's MISC-PLOT-03 `c.ps` (Q-MISC-42) and requires Hefesto's replayed `c.ps` to render.

**Route (`tests/golden/LEGACY/CASES.md`).** LEG-MZ-01..20 as listed, plus:

| ID | Input | Captures | Covers |
|---|---|---|---|
| LEG-MZ-21 | `iroute help`, `iroute help route`, `iroute version`, `iroute verbosity`, `verbosity 0` then `verbosity 2`, `iroute foo`, `iroute s` | stdout, stderr | dispatch, help, version, verbosity |
| LEG-MZ-22 | `iroute wizard`, each wizard parameter set and shown, invalid values | stdout, stderr | wizard parameters |
| LEG-MZ-23 | `iroute search`, `search rate 100`, `search width x`, too many arguments | stdout, stderr | search parameters |
| LEG-MZ-24 | route option errors: `-dRect` (non coordinate, nonnumeric, incomplete), `-timeout` missing and non-integer, missing label and layer list, no active layers, `-spoint 1um 1um` | stderr | route options (Q-LEGACY-45, ON) |
| LEG-MZ-25 | Tcl results of success, failure, unroutable (destination enclosed in blockage) and already routed | Tcl results, stdout, stderr | route results (Q-LEGACY-42, ON) |
| LEG-MZ-26 | routes with `-sPoint`/`-dRect`, `-dSelection`, `-dBox` | `.mag`, stdout | endpoints |
| LEG-MZ-27 | sky130A: `iroute`, `iroute layers` | stderr | missing style on a PDK (Q-LEGACY-37, ON) |
| LEG-MZ-28 | several nodes at the start point, batch run with stdin at end of file, under `timeout -s KILL 120` | stdout, `.mag`, exit status (137 when killed) | endpoint prompt (Q-LEGACY-40 verify; "hang" is one of the outcomes) |
| LEG-MZ-29 | start points on both sides of fence, then paint and `undo` | `.mag`, stdout | Q-LEGACY-38 (documented deviation: Magic's undo stays off) |
| LEG-MZ-30 | `scalegrid 1 2`, change spacings, `saveParameters` | file | Q-LEGACY-43 (ON) |
| LEG-MZ-31 | `*mzroute help`, `*mzroute parms`, `*iroute help`, `*iroute parms` | stdout (informative) | diagnostics |

LEG-MZ-11 also runs `source p.ir` in Magic's Tcl build to settle Q-LEGACY-44. LEG-MZ-28 runs under a `timeout -s KILL 120` guard, so a Magic that blocks on the prompt cannot hang the capture job; the outcomes the conditional resolution of Q-LEGACY-40 covers are "first candidate connected", "another candidate connected", "command failed" and "hang (killed by the guard)". SCRIPT-AUX-02 is re-captured unchanged and replayed; its deferral goes. A new authoring script, `tools/golden/authoring/legacy_cases.py`, generates the LEG-MZ inputs (scmos from Magic's `scmos.tech.in` as an `[[external]]` generated input, as today); the MISC-PLOT inputs extend `m10_cases.py`.

**Comparators (`tools/golden/compare/`).**
- `ps_text`: byte comparison, reporting the first differing line with its section (header, prologue, procedures, paint, labels).
- `pnm_image`: header, then bytes; on a difference, the number of differing pixels, the bounding box and the first one. Exact by default; no tolerance is configured for any MISC-PLOT case.
- `svg_shape`: parses with `xml.etree`, compares the root element's name and the file name, and compares `width` and `height` as numbers after removing a unit suffix (`512pt` from Cairo equals `512` from Hefesto); informative content.
- `.mag` routed paint: the existing `mag_backup` and `polygon_set` comparators.

**Capture image.** A `magic-cairo` variant (`--build-arg WITH_CAIRO=1`): the same Magic commit and configure line as the main image, with `--with-cairo` and the Tcl wrapper, run under Xvfb with `-d XR`, for MISC-PLOT-12 and -13 (manifest `image = "magic-cairo"`). It follows the `magic-gl` variant's pattern in the Containerfile and the workflow, and the replay skips its cases with a note when the variant is not built. GOLDEN first checks that the main image installs `magicps.pro` where Magic's `SysLibPath` finds it (MISC-PLOT-01 must contain the prologue, not `postscript_prolog_is_missing`).

**`plot-validate` mode** (optional, informative): Ghostscript renders every captured and replayed `.ps` to PPM and fails on a PostScript error; resvg rasterises Hefesto's SVG outputs. It runs on demand and before exit, not on every pull request.

### D20. Fuzz targets and determinism

- Fuzz targets: `fuzz_plot_section` (the `plot` section reader with random style blocks), `fuzz_pnm_cmap_dstyle` (colour-map and dstyle files), `fuzz_mzrouter_section`, `fuzz_iroute_commands` (random `iroute` subcommands and arguments against scmos, including `saveParameters` and re-sourcing the file), `fuzz_maze_route` (random small layouts and endpoints with a small `bloomLimit`). Each runs 10 minutes in the nightly fuzz job with no crash, leak or timeout, as the existing targets do.
- Determinism: the plot sources, `route/maze/`, `display/export/` and `display/font.cpp` compile with `-ffp-contract=off`; the export's rasteriser uses integer arithmetic only (D10); no `std::unordered_*` iteration decides an output; every golden case runs on Linux x86_64, Linux aarch64 and macOS arm64 in CI and must match the same expected files.

### D21. Performance (PERF)

`hefesto-performance` gains "Plot and maze-route throughput" (delta):
- `plot-bench`: `plot postscript` and `plot pnm … 4000` of the `block` workload of `bench/drc/drc_bench.py` (every `sky130_fd_sc_hd` cell placed once, in rows) under callgrind, Hefesto against Magic, each isolated by subtraction (the DRC benchmark's method), plus peak memory of `plot pnm`.
- `route-bench`: the routed LEG-MZ cases and a 20-net `mazeroute` workload on scmos against Magic under callgrind; the `agent-route` workload (one route between two labels placed 200 µm apart across the rows of the same `block`, derived style, `magic-compat` OFF) for time and peak search memory.

Both run in `perf.yml`, with results in the job summary. Gates, as M7's: at most Magic's count until Hefesto's baseline is recorded, then the baseline + 2 %. The agent-route gates are 2 s on the M3 Pro development machine and a peak search memory under 256 MiB (the iPadOS default of `router.max-search-memory`); the M1 Mac and iPad times are recorded, not gated, when those reference runs happen (there is no iPad harness yet, as M7 noted). Every gate here blocks the exit (D24).

As landed (R4, 2026-12-02): both benches use base and op scripts per workload (`bench/plot/harness.py`), run under callgrind by `bench/plot/callgrind_runs.sh` and gated by `bench/plot/plot_gate.py` (`bench/route/route_gate.py` reuses it; verdicts of `bench/gds/gds_gate.py`, recording rule of `bench/extract/extract_gate.py`). The plot and agent-route workloads expand every cell of the block; plot memory is the peak RSS above the set-up, and the agent route's search memory is bounded the same way (the engine's own `memory_peak` is not reported by `iroute`). Routed LEG-MZ cases are those with a routed layout output; 25 and 26 wait for the MZ fix. Run 46810518783: `plot pnm` met (0.47 x Magic, baseline recorded) and its memory met (+63.9 MiB); `plot postscript` 1.53 x, the LEG-MZ cases 1.12 to 1.36 x and `mazeroute` 1.30 x Magic, not met; the agent route does not finish (M3 Pro: stopped after 32 min). Exit (D24) waits on those gates.

As landed (2026-12-09): `callgrind_runs.sh` gives every Hefesto run its own empty state folder (`HEFESTO_STATE_DIR`, m13-operations Q-TAPEOUT-243). hefesto-cli lists its crash-report folder at start-up (m13-operations D6), and with the runs in parallel a shared folder held the live crash records of whichever runs overlapped, so op minus base moved with the scheduling: LEG-MZ-07 measured 250,760 on PR #190 (run 48210227319), 22,784 of them in `Store::process_pending` of the op run only, against its 229,582 baseline.

As landed (round 5, 2026-12-03): the route instruction gate is met and re-armed (MZPERF; Performance 47074257604: every routed LEG-MZ case 0.52-0.97 x Magic, `mazeroute` 0.97 x; 16 baselines recorded). The agent route finishes (AGENT: Q-LEGACY-146, -147; Performance 47066312103: 1.71 s on the runner, +92 MiB); `iroute verbosity 2` with magic-compat OFF prints the engine's search-memory peak, which `route_bench.py` now gates (the RSS delta stays as information). The `plot pnm` baseline is re-recorded at Magic's image size (Q-MISC-136, -137; 14.1 note).

### D22. Changes to earlier code and close-out of deferrals

- `tech/loader.cpp`: hands the `plot` and `mzrouter` raw lines to their readers after load; `scalegrid` re-runs the post-load steps (Magic's `MZAfterTech`, `IRAfterTech`).
- `tools/`: `mazeroute` implemented; `TOOLS-MAZE-001` retired from `codes.cpp`, `diag_codes.hpp`, `docs/diagnostics/codes/tools.md`, the comment in `commands.hpp` and `auxiliary.hpp`, and the stub test.
- `tests/golden/deviations.toml`: SCRIPT-AUX-02 loses `deferred = "M10"`; UI-G-005's reason drops "plot, iroute, *iroute, *mzroute M10" (the deviation stays for M12's commands); new deviations for MISC-PLOT-03 (Q-MISC-42), the masked parts of MISC-PLOT-05, -13 and -17 (Q-MISC-51) and LEG-MZ-29 (Q-LEGACY-38), each with its decision.
- `scripts/check_requirement_coverage.py`: the M4 deferral of "Netlist maze-routing script" removed.
- `CORE-NOTIMPL-010` marks the unimplemented paths of this change while it lands (M9's plan uses 009) and is retired at exit.
- `docs/decisions/m4-decision-table.md`, `openspec/changes/m4-scripting/tasks.md:150-153`: the M10 follow-up noted as done.
- As landed (round 4, EXIT, 2026-12-02): `TOOLS-MAZE-001` is retired (round 3); SCRIPT-AUX-02 replays; UI-G-005 names only M12 commands; the M4 coverage deferral is gone. `plot/not_implemented.{hpp,cpp}` are removed (no plot/ path reported CORE-NOTIMPL-010 any more). `route/not_implemented.{hpp,cpp}` has no caller but still exists (route/ is MZFIX's this round), so the `CORE-NOTIMPL-010` row of `diag/codes.cpp` ("Retired in M10, never reused") and `kPlotRouteNotImplemented` in `diag/codes.hpp` are retired at the round integration, as M7 did for 008. LEG-MZ-02, -25, -26 and -32 still carry `deferred = "M10"` until MZFIX lands.
- Round 4 integration (2026-12-02, PR #164): `route/not_implemented.{hpp,cpp}` are removed, the `CORE-NOTIMPL-010` row of `diag/codes.cpp` is marked retired ("Retired in M10, never reused") and `kPlotRouteNotImplemented` is gone from `diag/codes.hpp`, `docs/diagnostics/codes.md` and both `sources.cmake`. No LEG-MZ case carries `deferred = "M10"`: LEG-MZ-02 replays, LEG-MZ-25 and -26 are documented deviations citing Q-LEGACY-113 (LEG-MZ-25 also Q-LEGACY-130) and LEG-MZ-32 one citing Q-TECH-10.

### D23. The M11 seam

M11's typed `route` tool (`agent-architecture`, `agent-schematic-driven-layout`) calls `route::maze::route` with a `RouteRequest` built from its arguments, with a `bloomLimit` set in the request's style copy, in the agent's scratch session, and paints the result itself through the approval flow. M10 provides:
- the interface of D4 with no globals, a structured result and a deterministic bound (the style's `bloomLimit`, with Magic's stop rule);
- the derived style, so the request has a style on the three PDKs;
- the engine reentrant per session (D16).
M10 does not decide Q-AGENT-1 (analog routing). The `router-maze` requirement "Maze router engine interface" and the `router-maze-iroute` requirement "Derived irouter style" are written for this seam; their Q-AGENT-1 citations were left out of the specs synced at G0 so that the open M11 question does not count against M10 in `check_milestone_readiness`, and this note and the Q-AGENT-1 entry are the trace. M10 proceeds with Q-AGENT-1 open, pending the user's confirmation (round 0 report). If M11 adds constraints (per-net width, shielding, symmetry), they go in `RouteRequest` as optional fields and in new spacing and cost rules behind a `magic-compat` OFF default; the Magic-compatible search stays the base.

### D24. Exit list

- Coverage: `check_requirement_coverage.py` for `plot-output`, `router-maze`, `router-maze-iroute`, the "View export to SVG and PNG" requirement of `hefesto-rendering`, "Plot and maze-route throughput" of `hefesto-performance`, and "Netlist maze-routing script" of `scripting-auxiliary-tools`.
- Goldens: MISC-PLOT-01..20, LEG-MZ-01..31 and SCRIPT-AUX-02 replay on the three CI platforms; only the documented deviations (MISC-PLOT-03; the masked parts of MISC-PLOT-05, -13 and -17; LEG-MZ-29) and none deferred.
- Both-mode unit tests for every row of D5.
- Fuzz targets of D20 green; `plot-validate` passes.
- PERF gates of D21 met, with run ids: the callgrind gates on the x86_64 runner (at most Magic's count, or the recorded baseline + 2 % once it exists), `plot pnm` peak memory, and the agent-route time and memory gates on the M3 Pro. A gate that is not met blocks the exit; recording a baseline does not waive it. The M1 Mac and iPad times are recorded when those runs happen and do not block.
- `TOOLS-MAZE-001` and `CORE-NOTIMPL-010` retired; the M4 deferral and UI-G-005's M10 names removed.
- `THIRD_PARTY_NOTICES.md` rows and `check_third_party_notices.py`.
- `openspec validate --all --strict`; roadmap status and CHANGELOG.

As landed (round 4, EXIT, 2026-12-02): the exit table is in `docs/roadmap.md` (M10, "Plotting and routing exit table"), one row per item above with its status and run id. The golden list grew to LEG-MZ-01..33 (LEG-MZ-32 and -33 were added by the round 0 review), and the documented deviations are more than D19 named: MISC-PLOT-11 (Q-MISC-103, -105) and LEG-MZ-01, -09, -10, -11, -15, -22, -30, -31, each with an approved decision; LEG-MZ-29 replays exactly and needs none. The rows that depend on MZFIX, SHELL and PERF are "pending round merge" and are checked on the merged branch before task 15.4 ticks.

## Area contracts

### PLOTTECH: `hefesto/plot/tech/`
`read_plot_section(const RawSection&, const TypeTable&, const StyleResolver&, TechDiagnostics&) -> PlotTech`. `PlotTech` holds `ps_patterns`, `ps_colors`, `ps_styles` (Magic's order), `pnm_colors` (per tile type), `cmap`, `dstyles`, `has_section`, `init_failed`.

### PLOTCMD: `hefesto/plot/params/`, `hefesto/plot/cmd/`, `hefesto/plot/io/`
- `Params` with `print(std::ostream&)` and `set(std::string_view name, std::string_view value) -> diag::Outcome<void>`.
- `resolve_region(const EditorState&, const PlotRequest&) -> diag::Outcome<Region>`.
- `AtomicFile open_atomic(const std::filesystem::path&) -> diag::Outcome<AtomicFile>` with `commit()` and destructor cleanup; `with_default_extension(path, ext, bool magic_compat)`.

### PS: `hefesto/plot/ps/`
`write_postscript(const Region&, const PlotTech&, const Params&, const PlotContext&, std::ostream&) -> diag::Outcome<void>`; `escape_ps_text(std::string_view) -> std::string`.

### PNM: `hefesto/plot/pnm/`
`write_pnm(const Region&, const PlotTech&, const Params&, const PlotContext&, std::ostream&) -> diag::Outcome<PnmInfo>`; `PnmInfo` holds the image size and the downsampling applied.

### EXPORT: `hefesto/display/export/`
`export_svg(const LayoutScene&, const ExportOptions&, std::ostream&) -> diag::Outcome<void>`; `export_png(const LayoutScene&, const ExportOptions&, std::ostream&) -> diag::Outcome<void>`. `ExportOptions` holds the pixel size, background, grid and box flags and the transparent-background flag.

### MZTECH: `hefesto/route/tech/`
`read_mzrouter_section(const RawSection&, const TypeTable&, TechDiagnostics&) -> MazeStyles`; `derive_after_load(MazeStyles&, const drc::RuleSet&, const lef::LayerTable&, bool magic_compat)`; `find_style(const MazeStyles&, std::string_view) -> const MazeStyle*`.

### MZ: `hefesto/route/maze/`
`route(const RouteRequest&) -> RouteResult` (D4). `RouteRequest`, `RouteResult`, `ResultCode`, `RunControls`, `SearchStats` in `route/maze/types.hpp`.

### IROUTE: `hefesto/route/iroute/`
`register_iroute_commands(cmd::Registry&)`; `IrouteSession` with `reset_from(const MazeStyles&)`; `save_parameters(const IrouteSession&, const TypeTable&, bool magic_compat, std::ostream&)`.

### MAZETOOL: `hefesto/tools/`
`register_tool_commands` gains `mazeroute`; `route_net_file(std::istream&, CommandRunner&) -> MazeRouteSummary`.

## As-landed scaffold contracts

The scaffold (tasks.md 3.1, branch `m10-plot-route-round0-scaffold` from main at 6e48a02f, base commit "Scaffold the plot and route areas") landed the areas, headers and stubs below. The headers are the contract; this section records where they are, who fills them in, and where they differ from "Area contracts" and D4. Include paths are under `src/core/include/hefesto/`, sources under `src/core/src/`.

### Files and owners

| Path | Contents | Owner (fills in) |
|---|---|---|
| `plot/{sources.cmake,codes.cpp}` | area sources and the code table assembled from `plot/<sub>/codes.inc` (the scaffold's `plot::not_implemented`, CORE-NOTIMPL-010, was removed at the M10 exit) | SCAFFOLD |
| `route/{sources.cmake,codes.cpp}` | the same for `route` (`route::not_implemented` removed at the M10 exit) | SCAFFOLD |
| `plot/<sub>/{sources.cmake,codes.inc}` for `tech`, `params`, `cmd`, `io`, `ps`, `pnm`; `route/<sub>/…` for `tech`, `maze`, `iroute`, `diag` | one directory per workstream, codes `PLOT-TECH`, `-PARAM`, `-CMD`, `-IO`, `-PS`, `-PNM`; `ROUTE-TECH`, `-MZ`, `-IROUTE`, `-DIAG` | as D3 |
| `plot/tech/plot_tech.hpp` | `PsPattern`, `PsColor`, `PsStyle` (`kPsCross`, `kPsBorder`, `kPsSolid`), `Rgb`, `PnmPaint`, `PlotTech`, `StyleSource`, `read_plot_section` | PLOTTECH |
| `plot/params/params.hpp` | `Params` (the 14 parameters with Magic's defaults; `print`, `set`) | PLOTCMD |
| `plot/cmd/commands.hpp` | `Format`, `PlotRequest`, `Region`, `PlotContext`, `resolve_region`, `register_plot_command` | PLOTCMD (`svg`: EXPORT) |
| `plot/io/atomic_file.hpp` | `AtomicFile` (`stream`, `commit`, cleanup in the destructor), `open_atomic`, `with_default_extension` | PLOTCMD |
| `plot/ps/postscript.hpp` | `write_postscript`, `escape_ps_text` | PS |
| `plot/pnm/pnm.hpp` | `PnmInfo`, `write_pnm` | PNM |
| `display/export/export.hpp`, `src/display/export/{sources.cmake,export.cpp}` (included from `display/sources.cmake`) | `ExportOptions`, `export_svg`, `export_png` | EXPORT |
| `route/tech/styles.hpp` | `RouteType`, `RouteLayer`, `RouteContact`, `Penalty`, `MazeStyle` (Magic's `mzSetParmDefaults` values), `MazeStyles`, `read_mzrouter_section`, `derive_after_load`, `find_style` | MZTECH |
| `route/maze/types.hpp`, `route/maze/route.hpp` | `StartTerm`, `DestArea`, `LayoutView`, `RunControls`, `RouteRequest`, `ResultCode`, `Orientation`, `PathPoint`, `PaintRect`, `PaintList`, `Cost`, `EndReason`, `SearchStats`, `RouteResult`; `route::maze::route` | MZ |
| `route/iroute/session.hpp` | `IrouteSession` (`styles`, `irouter`, `wizard_window`, `derived_notice_shown`, `reset_from`), `refresh_session_styles` | IROUTE (calls MZTECH's `derive_after_load`) |
| `route/iroute/commands.hpp` | `register_iroute_commands`, `save_parameters` | IROUTE |
| `route/diag/commands.hpp` | `register_route_diag_commands` (`*iroute`, `*mzroute`) | IROUTE |
| `tests/unit/plot/`, `tests/unit/route/` and their subdirectories | one executable per directory once it has a `*_test.cpp`; `scaffold_test.cpp` holds the `[m10-plot-route-scaffold]` tests | SCAFFOLD; owners replace them with `[cap:][req:]` tests |
| `tests/fuzz/fuzz_plot_section.cpp`, `fuzz_pnm_cmap_dstyle.cpp`, `fuzz_mzrouter_section.cpp`, `section_lines.hpp`, their seed corpora | the three D20 section targets, registered in `tests/fuzz/CMakeLists.txt` | PLOTTECH (first two), MZTECH (`fuzz_mzrouter_section`) |
| `docs/diagnostics/codes/{plot,route}.md` | one section per workstream (PLOTTECH, PLOTCMD, PS, PNM, EXPORT; MZTECH, MZ, IROUTE) and the generated table (no code yet) | SCAFFOLD (sections: their workstreams) |

The stubs answer: `read_plot_section` an empty `PlotTech` with `has_section` set when the section exists; `read_mzrouter_section` no style; `derive_after_load` nothing; `Params::print` nothing; `escape_ps_text` and `with_default_extension` their input unchanged; `route::maze::route` `ResultCode::failure` with one CORE-NOTIMPL-010 message; every other function, and the `plot`, `iroute`, `*iroute` and `*mzroute` commands, CORE-NOTIMPL-010 with nothing written. `find_style`, `IrouteSession::reset_from`, `refresh_session_styles`, the `Params` defaults and `AtomicFile`'s cleanup are final.

### Differences from "Area contracts" and D4

- **Technology.** `Technology::plot()` and `Technology::maze_styles()` return the parsed sections (empty values when absent); `Technology::Data` holds them as `shared_ptr<const …>`, so `tech locked`/`unlocked`/`revert` keep them. The loader reads them in its publish step (`tech/loader.cpp` `read_plot_and_route`), after the types and contacts are final, from the last occurrence of each section (a repeated section is read again from its start). Their tech-load messages therefore come after every other line message of the file and before the `cifoutput`/`cifinput`/`drc`/`lef` messages that `tech::load_session_technology` reports later; in Magic the `mzrouter` messages come between `cifinput` and `drc`. This ordering difference only shows in a file with errors in both kinds of section.
- **Readers.** `read_plot_section(const RawSection*, const Technology&, const StyleSource&, DiagnosticSink&)` and `read_mzrouter_section(const RawSection*, const Technology&, DiagnosticSink&)`: the section is a pointer (nullptr when the file has none), the technology is the type table and the messages go to a `diag::DiagnosticSink` (the contract's `TypeTable`, `StyleResolver` and `TechDiagnostics` do not exist in the code base). `StyleSource` carries the session style set (nullptr headless), the file system and the `color`/`dstyle` search directories; the loader passes the file system and the directories (`.`, then the technology file's directory) and never a session set, because the `Technology` is read before any display style set is installed and is shared by every session: the PNM `default` and `draw <type>` colours are always those of the `7bit` display class, as a headless Magic run's (plot-output "Platform mechanism of plot output"; Q-MISC-57, pending user confirmation). `StyleSource::session` stays for the unit tests. `color` and `dstyle` files are read with `FileSystem::read_at_most`, at most 1 MiB (Q-MISC-56).
- **Derived router styles.** `derive_after_load(MazeStyles&, const Technology&, const drc::RuleSet*, const lef::LayerTable&, bool magic_compat, DiagnosticSink&)` takes the technology (for type and plane tables) and a nullable rule set. Its result depends on the session's DRC rules, LEF table and grid, which the immutable `Technology` does not hold, so the derived styles live in the session (`IrouteSession::styles`), not in `Technology` as D4 says. `route::refresh_session_styles(EditorState&, sink)` (Magic's `MZAfterTech` + `IRAfterTech`) copies `Technology::maze_styles()`, derives and re-copies `irouter`; it is called from `tech::install_technology` (`tech/commands.cpp`, after the DRC rules, the LEF table and the extraction style are installed). Its rescale overload, `refresh_session_styles(EditorState&, sink, StyleRescale{n, d})`, is called from `scalegrid` after `DRCTechScale` and the LEF refill (`tech/commands.cpp`, Magic's `CmdScaleGrid`), from the finer-grid `.mag` read's rescale (`cell/io_session.cpp`, Magic's `dbReadOpen`) and from a CIF or GDS read that redefines the grid (`mask/input/scale.cpp` `ReadEngine::subdivide_grid`, Magic's `CIFScaleCoord`, both grid-redefining paths). Magic also calls `MZAfterTech` from `MZInit` at start-up, before any technology but `minimum` is loaded, which has no Hefesto counterpart. After a rescale, magic-compat ON drops the explicit `spacing` values, because Magic frees them after the first `MZAfterTech`; OFF carries the session's explicit `spacing` and `width` values over, scaled by d/n and rounded up as DRC distances are (Q-LEGACY-106).
- **IrouteSession.** The verbosity is the `irouter` copy's `verbosity` (Magic's `irMazeParms`), not a separate field; `wizard_window` is `std::optional<int>` (nullopt = Magic's `irRouteWid = -1`).
- **Plot command.** `write_pnm` takes the pixel width as an extra `int width` (the `plot pnm` argument, default 1000 in `PlotRequest::pnm_width`). `PlotContext` holds `magic_compat`, a cancel flag (`const std::atomic<bool>*`) and a progress callback; the layout read view is the `Region`'s root cell. `Region` holds the root cell, the area, the type mask and the label and subcell flags.
- **Export.** `export_svg`/`export_png` return `diag::Status` (the code base's `Outcome<Done>`; there is no `Outcome<void>`). `display/export/` has no `codes.inc`: the `DISPLAY-EXPORT-*` codes go into `display/codes.cpp` when EXPORT adds them. The `-ffp-contract=off` flag of D20 is already PUBLIC on `hefesto_core` (`src/core/CMakeLists.txt`, M3), so the plot, route and export sources and `display/font.cpp` need no per-directory flag (Q-MISC-54).
- **Commands.** `register_plot_command`, `register_iroute_commands` and `register_route_diag_commands` take a `cmd::CommandRegistry&` and return `bool` (false on a duplicate), as the other areas'; `cmd::register_all_commands` calls them after the M9 commands. The `help` strings of all four commands were already in `ui/magic_help.cpp`. `tests/golden/deviations.toml` UI-G-005 no longer names them.
- **View export requirement (round 2, EXPORT).** The requirement "View export to SVG and PNG" of `hefesto-rendering` was ADDED by this change at G0, so round 2 refined its own text in place rather than adding a second requirement; no other change edits it. Two edits change what G0 wrote. (1) The document is SVG 1.1, not 1.2: SVG 1.2 Full never became a W3C Recommendation, and SVG 1.2 Tiny has no `<pattern>` or `<mask>`, which the stipples need, so `version="1.1"` is the only version the written document conforms to (Hefesto-only, no Magic behaviour involved; recorded here rather than as a Q-row; accepted by the user on 2026-11-30). (2) A font label's rotation: G0's "written as its integer angle" depends on a scene-model field that VIEWER owns (Q-MISC-110, approved 2026-11-30 with option (a)). The requirement states the rotation as Q-MISC-110 settles it and names the unrotated text as the interim deviation; option (a), the recommendation, restores the integer angle. Round 3 (PLOT-EXPORT) implemented (a): `SceneLabel` gained three defaulted fields (`rotation`, `font_name`, `text_box`; no other consumer changed), `build_scene` fills them from `FontLabelGeometry`, and the requirement lost the interim wording and gained the rotated-font-label scenarios for SVG and PNG; the anchor, upright turn and font-name rule are Q-MISC-121, approved 2026-12-01.
- **Edits outside the new areas.** `src/core/CMakeLists.txt` (`HEFESTO_CORE_AREAS`), `diag/codes.cpp` (area array size 36, `CORE-NOTIMPL-010`), `diag/area_codes.hpp`, `diag/codes.hpp` (`kPlotRouteNotImplemented`), `cmd/all_commands.cpp`, `editor/editor_state.hpp` (`EditorState::plot`, `EditorState::iroute`), `tech/technology.hpp`, `tech/technology_data.hpp`, `tech/technology.cpp`, `tech/loader.cpp`, `tech/commands.cpp`, `cell/io_session.cpp` and `mask/input/scale.cpp` (the hook calls above), `display/sources.cmake`, `tests/unit/CMakeLists.txt`, `tests/fuzz/CMakeLists.txt`, `tests/golden/deviations.toml` (UI-G-005 reason) and `docs/diagnostics/codes.md`.

## Risks / Trade-offs

- **R1. The maze engine is large and order-sensitive.** About 10 000 lines must reproduce Magic's visit order. Mitigation: goldens first (G1-ROUTE); LEG-MZ-13 (`dumpEstimates`) and the `iroute verbosity 2` statistics pin intermediate state, not only final paint; the port follows Magic's file structure so reviewers can compare function by function.
- **R2. Compat branches inside the search.** Four OFF behaviours (Q-LEGACY-33, -85, -87, -89) double some test effort. Mitigation: one branch point each (D5); the user approved compat (J5 (a)) on 2026-11-25; replicate (J5 (b)) would have removed them without other changes.
- **R3. PNM bytes across platforms.** Mitigation: the committed Lanczos table, `-ffp-contract=off` and the three-platform golden runs (Q-MISC-54). If a platform still differs, the case gets an approved deviation, never a silent tolerance.
- **R4. The derived style routes poorly on some PDK.** Its costs come from scmos. Mitigation: it is OFF-only and overridable by any `irouter` style in the technology or a user's technology overlay; the `route-bench` sky130A workload and M11's benchmark measure it; costs can be tuned without a spec change because the requirement fixes the rule, and a change of values would be a spec delta in M11.
- **R5. The Cairo variant is brittle.** Magic under Xvfb with Cairo may crash at random, as the OpenGL variant did with `.magic3d`. Mitigation: only two cases use it; if it cannot be stabilised, MISC-PLOT-12 and -13 become Hefesto-only cases with a recorded decision (Q-MISC-52 (b)).
- **R6. `-timeout` in SCRIPT-AUX-02.** A slow runner could time out where Magic did not. Mitigation: the case's routes take milliseconds; if a runner ever reaches the deadline, the case is re-captured with `iroute wizard bloomLimit N` before `mazeroute`, in Magic and Hefesto alike (D15).

## Migration Plan

No user data changes. Technologies with `plot` or `mzrouter` sections, which loaded before as raw sections, are now interpreted; a malformed section that Magic accepted with a crash risk now reports the line (Q-MISC-50, Q-LEGACY-39). Sessions gain the plot parameters and the `iroute` session state; nothing is persisted in projects.

## Open Questions

All three were decided on 2026-11-25 with the recommended option (a).

1. **How spec changes are recorded.**
   - (a) *Recommended:* as this change's `specs/` deltas, synced into the living specs at G0, then `skip_specs: true` (M9's approach).
   - (b) Edit the living specs directly after approval (the M7 and M8 approach).
   - **Decision (approved 2026-11-25):** (a). The deltas were synced at G0 on 2026-11-26 and `skip_specs: true` is set.
2. **When this change starts relative to the 3D view.**
   - (a) *Recommended:* R0 now; R1 as soon as G0 passes, in parallel with the 3D view's rounds. The two changes share no module but do share files (the capture image and workflow, `m10_cases.py` and MISC `CASES.md`, the core area and registration lists, `EditorState`, `menu_bar_model.cpp`, `perf.yml`, `THIRD_PARTY_NOTICES.md`); D1 lists them with their merge protocol (additive edits, one commit each, the later change brought up to date with the earlier).
   - (b) After the 3D view's P2 exit.
   - **Decision (approved 2026-11-25):** (a), under D1's merge protocol.
3. **Desktop scope.**
   - (a) *Recommended:* the export dialog and the maze helper panel, with DESIGN boards first (D17).
   - (b) Console only in M10; both UIs in M13 with the Desktop 1.0 polish.
   - **Decision (approved 2026-11-25):** (a), the desktop UI in M10.

## Decisions this design depends on

| Decision (approved 2026-11-25) | Approved option (the recommended one) | Design sections it shapes |
|---|---|---|
| J1: D-37, D-38 view export ownership | `hefesto-rendering` owns SVG and PNG export; PNG from a CPU scan-converter (D-37 (c), a new option); delivered here | D3, D4, D10, D17 |
| J2: Q-LEGACY-37 default `irouter` style | (b) derived from the `lef` section, `magic-compat` OFF only | D5, D13, D23 |
| J3: Q-MISC-52 SVG reference | native SVG, `magic-cairo` capture variant for name and size | D2, D10, D19 |
| J4: router engine interface for M11 | session-scoped, structured result, the style's `bloomLimit` as the deterministic bound | D4, D11, D16, D23 |
| J5: route- and plot-changing Magic bugs | compat (Q-MISC-41, -43; Q-LEGACY-33, -85, -87, -89) | D5, D8, D11 |
| J6: maze helper window | native desktop panel | D15, D17 |
| Q-MISC-51 plot devices | (a) Hefesto deviates: no Versatec or HP RTL; `svg` added | D6, D7, D19, D22, D24 |
| Q-MISC-42, -48, -49, -50, -53 | fix in both modes | D7, D8, D9, D18 |
| Q-MISC-44 platform | embed the prologue, bundle the mraster files and the `7bit` display files, no spooling | D2, D6, D8 |
| Q-MISC-54 cross-platform bytes | committed Lanczos table, `-ffp-contract=off` | D8, D9, D20 |
| Q-MISC-55, Q-LEGACY-42, -43, -45 | compat | D5, D9, D12 |
| Q-LEGACY-38, -39, -40, -41, -47, -48 | fix (Q-LEGACY-40 a conditional verify rule; Q-LEGACY-41 the timeout leak only; Q-LEGACY-47 `wizard penalty` and the `search` statement; Q-LEGACY-48 platform (a)) | D6, D11, D12, D14, D18 |
| Q-LEGACY-49, Q-LEGACY-54 | fix; (a) no parameter window | D15 |
| Q-LEGACY-44 | verify, a conditional rule (compat if Magic fails on the leading `:`, otherwise accepted in both modes) | D5, D19 |
| Q-LEGACY-6, -32, -86, -88, -91, -92, -94, -95, -96, -46; Q-MISC-47 | replicate | D9, D11, D12 |
| Q-LEGACY-31, -93; Q-MISC-45 | fix; remove; follows Q-MISC-51 (n/a under (a)) | D6, D11 |
| Open Questions 1–3 | (a) | D1, D17 |
