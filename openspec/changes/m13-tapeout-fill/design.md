# Design: M13 fill generation and density checks (tapeout-fill-and-density)

> Drafted 2026-12-02 against origin/main 4a3c709a. Every decision this design cites was approved on 2026-12-02 with its recommended option under the user's standing rule of 2026-12-02 ("follow the recommendation"); see "Decisions this design depends on". The spec amendments those answers imply are already in the living spec (`openspec/specs/tapeout-fill-and-density/spec.md`), so this change carries no delta and has `skip_specs: true`.

## Context

See proposal.md for the motivation and what exists. The conventions of M0–M10 hold:
- SPDX headers; Catch2 tags `[cap:tapeout-fill-and-density][req:<exact requirement heading>]`.
- Diagnostic codes `TAPEOUT-FILLGEN-NNN` and `TAPEOUT-DENSITY-NNN` in `docs/diagnostics/codes/tapeout.md`.
- Cognitive complexity at most 15 per function in the core and 8–12 in the shell view models (cognitive-complexity skill). The JSON schema readers may go to 25 where one field switch decides; irreducible functions are flagged in the pull request.
- No UI, GPU, Raven or process headers in the core (`scripts/check_core_includes.py`).
- Golden expected outputs are captured only in CI (`golden-capture.yml`), from Magic 8.3.694 at fc5daa9e driving the unmodified open_pdks scripts, and from KLayout for deck-based cases.
- Golden cases run with `magic-compat` ON; the one compat branch of this capability (D5) is unit-tested in both modes.
- Crashes, undefined behaviour and hangs are fixed in both modes (X-2 tier 1).

What is particular to this change:

1. **Two kinds of reference.** sky130 fill and the sky130 stepped density check are `exact`: the output is the open_pdks scripts' output through Magic, so they are ports of `generate_fill.py` and `check_density.py` on top of Hefesto's existing mask generation (`wafflefill`, `density` output styles). The gf180mcu `metfill` style is exact through `cif paint`. IHP and gf180mcu native fill and the KLayout-defined density rules are `behavioral` or `native`: checked against the rule values and, in CI, against the PDKs' KLayout decks, never byte-compared (P-18, Q-TAPEOUT-8).
2. **Most of the engine exists.** Output-style evaluation with `slots`, `grow`, `shrink`, `and-not`, `bbox` (`mask/ops`, `mask/style`), flat generation (`mask::generate_flat`), `cif paint` and `cif coverage` (`cif/command/output.cpp:233-317`, `mask::paint`, `mask::coverage` with the Q-MASK-325 split-tile rule), flattening (`cell/flatten_command.cpp`), GDS write with `.gz`, read-only abstracts and `GDS_FILE`/`GDS_START` (`gds/write/`), undo (`undo/undo_log.hpp`), and the long-operation pattern of the desktop (`mask_job_host.cpp`). This change adds the flow around them.
3. **A second technology in-process.** The sky130 recipe loads `sky130A-GDS.tech`, not the project's tech. The flow runs in a scratch `EditorState` with its own technology, as the reference runs a second Magic; the user's session is only read.
4. **Four parallel M13 changes share one area.** `m13-tapeout-sealring`, `m13-tapeout-signoff` and `m13-tapeout-shuttle` also add code under `tapeout/`. The area skeleton is defined so each change adds its own subdirectory without editing the others' files (D3).

## Goals / Non-Goals

**Goals:**
- Every requirement of `tapeout-fill-and-density` (18 after the amendments of 2026-12-02), on Linux, macOS and (as view models and core) iPadOS.
- sky130 fill and stepped density byte-identical to the open_pdks scripts through Magic; gf180mcu `metfill` identical to `cif paint`.
- Native fill for IHP sg13g2 and gf180mcu that passes the PDKs' KLayout density and fill rules in CI.
- The JSON, table and reference-text reports; the `fillgen` and `density` commands and CLI flags; the Fill & Density panel with the heat map.
- The interface the sign-off checklist and shuttle packages consume (D4): fill status, density results, the `gds_layers` option, reserved regions.

**Non-Goals:** see proposal.md "Non-goals".

## Decisions

### D1. Rounds and gates

| Gate | Passes when | Unlocks |
|---|---|---|
| G0 decisions | Every cited row has a `Resolution:` line (done at plan time, 2026-12-02); `check_milestone_readiness.py --milestone M13` lists no `tapeout-fill-and-density` entry. | everything |
| G1 golden | TAPEOUT-FILL-01..06, TAPEOUT-FILL-08, TAPEOUT-FILL-09, TAPEOUT-FILL-11 and TAPEOUT-FILL-DEN-01..05, TAPEOUT-FILL-DEN-09 captured from Magic and the open_pdks scripts; TAPEOUT-FILL-07, TAPEOUT-FILL-10, TAPEOUT-FILL-DEN-06..08 and TAPEOUT-FILL-DEN-10 captured with KLayout. | the golden-replay checks of tasks 5–8 |
| Exit | D20 | the fill and density part of M13 |

| Round | Core | Golden and tooling | Desktop and perf |
|---|---|---|---|
| R1 | SCAFFOLD (2); RECIPE (3); COVERAGE and STEPPED density (6.1–6.2, unit tests) | GOLDEN authoring and capture (4) | DESIGN boards (10.1) |
| R2 | SKYFILL (5.1–5.3); GFFILL (5.4); RULES and REPORT (6.3–6.6); FILLCELL (7) | replay of the G1 cases | — |
| R3 | NATIVE (8); COMMANDS and CLI (9) | KLayout replay checks of TAPEOUT-FILL-07, TAPEOUT-FILL-10 | SHELL (10.2–10.4); PERF (11); fuzz runs |
| R4 | — | — | INTEGRATION exit (12) |

R1 starts at once. The unit tests of R1 need no capture; the replay checks wait for G1. If the R1 capture lands early, R2 and R3 may merge into one round.

**As landed in round 2 (2026-12-06), and what moved.** Round 2 took COMMANDS and CLI (9) from R3 (`density check|rules|report`, `fillgen status|recipe|nofill`, `--density`, `--fill` parsing), because the density replays need them, and landed RULES and REPORT (6.3–6.6). SKYFILL (5.1–5.3), GFFILL (5.4) and FILLCELL (7) moved to **R3**: the round's time went to the density path and its replays, and `fillgen run`/`clear` and `hefesto-cli --fill` generation still answer CORE-NOTIMPL-011 (`fillgen_command.cpp`) until they land. The Fill & Density panel (SHELL 10.2–10.4) stays in R3. The review fix added Q-TAPEOUT-247 (TAPEOUT-FILL-DEN-04 replays) and Q-TAPEOUT-248 (TAPEOUT-FILL-DEN-07 stays deferred until the IHP deck source is read, R3 with NATIVE 8).

**As landed in round 3 (2026-12-17).** SKYFILL (5.1–5.3), GFFILL (5.4), FILLCELL (7.1–7.3) and the `fillgen run|clear` and `--fill` part of COMMANDS (9.1, 9.2) landed; no `CORE-NOTIMPL-011` path is left in `tapeout/fill/` except the native flow (`generate_native`, NATIVE 8).
- **sky130 tiled fill (D6).** `sky130/tiled.cpp` runs the commands of the reference's generated `generate_fill.tcl` (GDS input) or of `generate_fill_mag.py`'s (`.mag` input, after the magicrc's `scalegrid 1 2`, Q-TAPEOUT-311) in private sessions (`sky130/session.cpp`: own `EditorState`, technology, dispatcher and project settings, as the seal ring's private session). A first prototype as a plain Tcl script in `hefesto-cli` reproduced TAPEOUT-FILL-01 (stream-hierarchy equivalent), so the flow reuses the golden-tested `flatten -dobox`, `cif ostyle`, `gds write` and vendor-copy paths instead of re-implementing them. Workers: at most 8 sessions (Q-TAPEOUT-316), each reading the layout and taking tiles from one counter; every tile file has its fixed name, so the output is the same for any count (test: 1 vs 3 threads byte-identical without dates). Tile files go to a `TileStore` (`sky130/tile_store.cpp`: a file system that holds the files under `<layout folder>/.hefesto/cache/tapeout-fill/` in memory up to 512 MiB, spills the rest there, removes the spilled files at the end; Q-TAPEOUT-47, -313). The x/28 remap and the protected regions edit each tile stream before the assembly copies it (`sky130/stream_edit.cpp`; Q-TAPEOUT-9, -314). The assembly writes `<top>_fill_pattern.gds.gz` as the reference does; `apply()` puts `<top>_fill_pattern` and its tiles in the session as read-only abstracts pointing at that file (COMMENT, FIXED_BBOX, GDS_FILE, GDS_START/GDS_END of each tile's structure). `fillgen run <layout>` reads the file as the reference does and applies the result to the session's cell of that name (Q-TAPEOUT-310); without a layout the root hierarchy is written as `.mag` text into the store and filled as a saved layout (`sky130/export.cpp`, Q-TAPEOUT-313). Local replays on 2026-12-17 (debug build, macOS arm64): TAPEOUT-FILL-01, -02 and -04 pass; TAPEOUT-FILL-08 equals the reference on every layer outside the "no fill over" instance and has no fill inside it (a Q-TAPEOUT-49 deviation entry). A 30-tile run (TAPEOUT-FILL-01) took 75 s in the debug build with 8 workers, 6 min 9 s as one Tcl script in one session.
- **gf180mcu metfill (D7).** `paint/painted.cpp` evaluates the recipe's style flat over the drawn layout in a copy of the style set (`density_style`) and keeps each tile divided by the scale factor as `cif paint` does; when the top already instances its fill, the generation reads a flat copy without it (`cell/drawn.cpp`), since `metfill` obstructs the fill types. On the real gf180mcuD technology (TAPEOUT-FILL-06's layout, local run 2026-12-17) `fillgen run -recipe gf180mcu-metfill` paints fillm1..fillm5 equal to the captured `cif paint` result; filldiff and fillpoly are off unless the recipe's `layers` names them (TAPEOUT-FILLGEN-010).
- **Fill cell (D10).** `cell/apply.cpp`: `apply()` and `clear_fill()` record explicit undo events (the DEF reader's `CreatedCellEvent`, as the seal ring wrap does, so the old cells' planes move into the events; a use event; a `HEFESTO_FILL_DIGEST` event recorded in both compat modes, Q-TAPEOUT-315). `obstruct/obstruct.cpp` `collect_obstructions()`: "no fill over" uses, the seal ring band from `sealring::place::find_seal_ring` (read only; no interim adapter, Q-TAPEOUT-312) and reserved regions. The digest of the FILL-01 chip takes 0.45 ms per `fillgen status` in the debug build; the D18 gate (release, the 2920 × 3520 µm chip with the DRC bench blocks) is PERF 11.1's.
- **Interface additions (D4, additive):** `FillRequest::host` (registry, services, compat) and `FillRequest::layout`; `FillShape::type`; `FillCellPlan::tiles` and `gds_file`; `FillResult::notes` and `output`; `fill_cell.hpp` `clear_fill`, `drawn_layout`; `obstruct.hpp` `ring_band`. The shuttle's FillPort adapter sets `host` for sky130.
- **Found on the way (other areas, open items):** hefesto-cli's `puts` wrapper loses a binary string written to a file channel (the golden scripts now decompress through `zlib push gunzip` and `fcopy`); hefesto-cli resolves file commands in its start folder, not a Tcl `cd` folder (the golden scripts use paths under `input/`).
- **Left for later rounds:** NATIVE (8.1, 8.2; TAPEOUT-FILL-07, -10), SHELL (10.2–10.4), PERF (11.1), INTEGRATION (12); the `tapeout.fill.max-shapes` and `tapeout.fill.recipes` settings (settings area); TAPEOUT-FILL-11 (the Tiny Tapeout precheck is not pinned); the 10-minute nightly fuzz run of `fuzz_fill_commands` with the round-3 seeds.

**As landed in round 4 (2026-12-31).** NATIVE (8.1, 8.2), the two settings (9.1), the IHP deck rules (6.4) and the panel's view model (10.2). The stub `fill/not_implemented.hpp` is gone: no path in `tapeout/fill/` answers `CORE-NOTIMPL-011`.
- **Native fill (`native/lattice.cpp`, `native/native.cpp`).** `SiteGrid` holds one byte per lattice site: free, blocked or placed. Drawn layers, the recipe's `keepouts`, "no fill over" uses, the seal ring and reserved regions block sites, each grown by its spacing. `place_window` then places row-major until the window meets the target, windows in row-major order with the backup row and column. A window under the rule's minimum is `TAPEOUT-FILLGEN-007`. The style's layers are generated by `density/style_layers.cpp`, which `check()` uses too, so fill and check measure the same geometry. Q-TAPEOUT-342 (proposed) lists the choices the spec leaves open.
- **Data.** `FillLayer::keepouts` and `on` (optional fields, schema 1); a native layer needs `drawn` and `paint_type`. IHP fills `difffill`, `polyfill` and `m1fill`..`m7fill`; gf180mcu uses the design manual's lattices (13.1 to 13.3).
- **Density.** `LBE.i` and `Slt.i_*` in `ihp.json`; `deck_skips_first_window()` (Q-TAPEOUT-248). Density exactly at a bound: Q-TAPEOUT-341 (proposed).
- **Settings.** `tapeout.fill.recipes` (relative names are read from the working folder) and `tapeout.fill.max-shapes` (1 to 1,000,000,000) are read from the session's settings stack (`EditorState::settings`), whose project layer takes string values from `hefesto.project` verbatim; no typed `ProjectSettings` entry is needed. Files the lookup leaves out are now shown as warnings (they were recorded and never reported).
- **Session.** `EditorState::density_report` holds the last report. It was a process-wide map keyed by the session's address, so a new session could print a closed one's report.
- **Left:** the KLayout captures of TAPEOUT-FILL-07 and -10, TAPEOUT-FILL-DEN-07 to -09 and TAPEOUT-FILL-11 (CI); the 10-minute run of `fuzz_native_fill` (CI); the panel and overlay (10.3, 10.4); PERF (11.1), where a dense 5 mm × 5 mm IHP die is expected to need about 1 GB for its shapes (about 80 bytes each; estimated, not measured).

### D2. Licence boundary

- **open_pdks** (Apache-2.0): `generate_fill.py`, `generate_fill_mag.py`, `check_density.py` and the `wafflefill`/`metfill`/`density` styles. The flow logic is ported to C++ from the spec; the styles are read from the PDK's own tech files at run time and are not bundled. `THIRD_PARTY_NOTICES.md` gains a row for the ported open_pdks logic.
- **mpw_precheck** (Apache-2.0) and **IHP-Open-PDK** (Apache-2.0): rule values only (bounds, windows, layers), recorded in `assets/tapeout/fill/*.json` with source traces. No deck code is ported.
- **gf180mcu PDK density deck**: rule values only, captured in CI (TAPEOUT-FILL-DEN-10).
- **KLayout** (GPL): never linked or bundled. It runs only in the capture image (already installed for OASIS, `tools/golden/pins.toml` `[tools.klayout]`) for the deck-based goldens, and on desktop through the sign-off checklist's external runner (Q-TAPEOUT-51).
- **Magic** (UC Berkeley notice): reference only; nothing ported beyond what `mask-*` already ports.

### D3. Layout of the code, workstreams and ownership

New core area `tapeout` (prefix `TAPEOUT`, `docs/diagnostics/codes/tapeout.md`). This change owns the `fill` subdirectory; the shared skeleton below is created by whichever M13 tapeout change merges first (the same protocol as `m13-tapeout-shuttle` design D3). Diagnostic codes are `TAPEOUT-FILLGEN-NNN` and `TAPEOUT-DENSITY-NNN` (three digits), distinct from the golden case ids `TAPEOUT-FILL-NN` and `TAPEOUT-FILL-DEN-NN` (two digits).

**Shared `tapeout` skeleton.** Whichever of the four M13 tapeout changes merges first creates it; the others add to it:
- `src/core/src/tapeout/sources.cmake`: `foreach(_sub IN ITEMS fill sealring signoff shuttle)` that includes `${_sub}/sources.cmake` only `if(EXISTS …)`. Each change adds nothing here; the list already names all four.
- `src/core/src/tapeout/codes.cpp`: `area_codes::tapeout()` concatenates the per-subdirectory tables `fill/codes.inc`, `sealring/codes.inc`, `signoff/codes.inc`, `shuttle/codes.inc`, each included with `__has_include`.
- `tapeout` appended once to `HEFESTO_CORE_AREAS` (`src/core/CMakeLists.txt`) and to the test area list (`tests/unit/CMakeLists.txt`); one `CodeArea{"tapeout", "TAPEOUT", "docs/diagnostics/codes/tapeout.md", area_codes::tapeout()}` row in `diag/codes.cpp`; `docs/diagnostics/codes/tapeout.md` with one section per subdirectory.
If the skeleton already exists on main when SCAFFOLD starts, SCAFFOLD only adds `fill/`. If it does not, SCAFFOLD creates it exactly as above, in its own commit.

| Module | Path (`src/core/{include/hefesto,src}/tapeout/fill/…`) | Owner |
|---|---|---|
| Recipe and rule-set types, JSON reader, lookup, built-in data | `recipe/`, `assets/tapeout/fill/{sky130,gf180mcu,ihp}.json` | RECIPE |
| Scratch session, sky130 tiled flow, tile streams, `.gds.gz` assembly | `sky130/` | SKYFILL |
| `magic-paint-style` flow (gf180mcu `metfill`) | `paint/` | GFFILL |
| Native lattice fill (IHP, gf180mcu) | `native/` | NATIVE |
| Obstructions: blockage layers, the recognised seal ring, no-fill list, reserved regions | `obstruct/` | FILLCELL |
| Fill cell, regeneration, undo group, digest and status, overlay data | `cell/` | FILLCELL |
| Coverage, stepped check, rule sets, windows, boundary | `density/` | COVERAGE (6.1–6.2), RULES (6.3–6.5) |
| Reports: JSON, table, reference text, atomic files | `report/` | REPORT |
| `fillgen`, `density` commands | `cmd/` | COMMANDS |
| Diagnostic table | `codes.inc`, `codes.cpp` | SCAFFOLD (rows added by each workstream) |

| Workstream (tasks.md section) | Owns (may edit) |
|---|---|
| SCAFFOLD (2) | the `fill/` skeletons, `fill/codes.inc`, the shared skeleton when absent (above), `docs/diagnostics/codes/tapeout.md` (the FILLGEN and DENSITY sections), the one-line registration in `cmd/all_commands.cpp` |
| RECIPE (3) | `tapeout/fill/recipe/`, `assets/tapeout/fill/`, `tests/fuzz/fuzz_fill_recipe.cpp`, `fuzz_density_rules.cpp` |
| GOLDEN (4) | `tools/golden/authoring/tapeout_fill_cases.py`, `tests/golden/TAPEOUT/cases/TAPEOUT-FILL-*`, the TAPEOUT-FILL rows of `tests/golden/TAPEOUT/CASES.md`; appended pins in `tools/golden/pins.toml` (`[pdk_scripts.open_pdks]`, `[pdk_scripts.mpw_precheck]`); the capture step of the TAPEOUT fill cases in `golden-capture.yml` (its own job step); `tools/golden/compare/density_text.py` and `density_json.py` |
| SKYFILL (5.1–5.3) | `tapeout/fill/sky130/` |
| GFFILL (5.4) | `tapeout/fill/paint/` |
| COVERAGE, RULES (6.1–6.5) | `tapeout/fill/density/` |
| REPORT (6.6) | `tapeout/fill/report/` |
| FILLCELL (7) | `tapeout/fill/cell/`, `tapeout/fill/obstruct/` |
| NATIVE (8) | `tapeout/fill/native/`, `tests/fuzz/fuzz_native_fill.cpp` |
| COMMANDS (9) | `tapeout/fill/cmd/`, `tests/fuzz/fuzz_fill_commands.cpp`; the `--fill` and `--density` flags in `src/cli/options.{hpp,cpp}` and `src/cli/app.cpp` (append-only) |
| DESIGN (10.1) | `docs/design/mockups/FillDensity.dc.html`, `docs/design/m13-tapeout-fill-ui-conformance.md`; one row each in `docs/design/mockups/README.md` and `canvas.json` |
| SHELL (10.2–10.4) | `src/shell/desktop/src/fill_density_{model,panel,overlay,job}.{hpp,cpp}`, `tests/unit/shell/fill_density_*_test.cpp`; one menu entry in `menu_bar_model.cpp`, one panel registration in `panels_host.cpp`, one overlay registration in `canvas_overlay.cpp` (append-only) |
| PERF (11) | `bench/tapeout_fill/`, the `fill-bench` job in `perf.yml` |
| INTEGRATION (12) | `docs/roadmap.md` (M13 fill status lines), `CHANGELOG.md`, `THIRD_PARTY_NOTICES.md` (the open_pdks row), `docs/specs-index.md` (regenerated), `README.md` (one feature line) |

Tests live in `tests/unit/tapeout/fill/` (owned by the workstream of the module tested) and `tests/unit/shell/`.

**Parallel efforts and shared files.** Running at the same time: M9 rounds 7 (simulation) and 8 (LVS), M10 plot/route round 4, `m13-tapeout-sealring`, `m13-tapeout-signoff`, `m13-tapeout-shuttle`. This change touches none of their directories (`sim/`, `lvs/`, `plot/`, `route/`, `tapeout/{sealring,signoff,shuttle}/`).

| Shared file | Other editors | This change's edit |
|---|---|---|
| `src/core/CMakeLists.txt` `HEFESTO_CORE_AREAS`, `tests/unit/CMakeLists.txt`, `diag/codes.cpp` | the other three M13 tapeout changes | `tapeout` once (whoever is first), as above |
| `cmd/all_commands.cpp` | M9, M10, M13 changes | one line `tapeout::fill::register_commands(registry)` |
| `docs/diagnostics/codes/tapeout.md` | the other three M13 tapeout changes | the FILLGEN and DENSITY sections |
| `tests/golden/TAPEOUT/CASES.md` | the other three (seal ring, sign-off and TAPEOUT-SHUTTLE rows) | only the TAPEOUT-FILL rows |
| `docs/decisions/open-questions/TAPEOUT.md` | the other three | only Q-TAPEOUT-4..10, -16, -44..52 |
| `tools/golden/pins.toml`, `golden-capture.yml` | M10 round 4, sign-off, shuttle | appended sections and one job step |
| `src/cli/options.{hpp,cpp}`, `app.cpp` | sign-off, shuttle (likely CLI flags) | the two flags and their dispatch |
| `menu_bar_model.cpp`, `panels_host.cpp`, `canvas_overlay.cpp` | sign-off, shuttle, M10 round 4 | a `Tapeout` menu if absent, then the item "Fill & Density…"; one panel and one overlay registration |
| `perf.yml`, `THIRD_PARTY_NOTICES.md`, `docs/roadmap.md`, `CHANGELOG.md`, `README.md`, `docs/specs-index.md` | all | appended rows, lines or jobs |

Merge protocol (as m10-plot-route D1): every edit to a shared file is additive (new rows, entries, fields or jobs; no reordering or reformatting of others' lines) and lands in its own commit; the later change rebases and keeps both sides. `docs/specs-index.md` is regenerated, never hand-merged.

### D4. Interfaces

```
namespace hefesto::tapeout::fill {
struct Recipe;            // kind, tech, style, variant, tile, halo, layers (name, gds layer/datatype, target, lattice), blockages, options (clamp, gds_layers, layers)
struct RuleSet;           // id, rules (id, layer expression, scope global|window{size, step}, min, max, source, blocking)
struct RecipeCatalog;     // recipes and rule sets after lookup (Q-TAPEOUT-45), with the file each came from

diag::Outcome<RecipeCatalog> load_catalog(const CatalogSources&, const Limits&);   // RECIPE
const Recipe* default_recipe(const RecipeCatalog&, std::string_view pdk_variant);

struct FillRequest {
  const editor::EditorState* session;   // read only
  const db::CellDef* top;
  const Recipe* recipe;
  std::vector<db::Rect> reserved;       // shuttle-reserved regions (caller-provided)
  RunControls controls;                 // cancel token, progress sink, threads, limits, keep_tiles, output dir
};
struct FillResult { FillCellPlan plan; std::vector<WindowShortfall> shortfalls; FillStats stats; };
diag::Outcome<FillResult> generate(const FillRequest&);                 // dispatches on recipe kind
diag::Status apply(editor::EditorState&, db::CellDef& top, FillResult&&); // FILLCELL: one undo group, digest property

enum class FillStatus { none, current, stale };
FillStatus status(const editor::EditorState&, const db::CellDef& top);   // used by tapeout-signoff-checklist

struct DensityRequest { const editor::EditorState* session; const db::CellDef* top; const RuleSet* rules; RunControls controls; };
struct DensityReport;     // pdk, version, rule set, boundary source, per rule: windows (origin, size, value, reference value, true-window value, unmerged, bound, pass), global values, verdict
diag::Outcome<DensityReport> check(const DensityRequest&);
diag::Status write_reports(const DensityReport&, const ReportPaths&);
}
```

`status()` and `check()` are what `tapeout-signoff-checklist` calls for its fill and density items; `Recipe::options.gds_layers` and `FillRequest::reserved` are what `tapeout-shuttle-packages` sets. Neither change needs any other symbol from this one.

The shuttle plan (`m13-tapeout-shuttle`, on main since 147e679a) owns `tapeout/shuttle/ports/fill_port.hpp`: `FillPort::available()` and `FillPort::ensure(db::Cell& top, const ProgramProfile&) -> diag::Outcome<FillState>` (`fresh`, `regenerated`), with a stub until this change's API is on main, and its INTEGRATION writes the adapter. The adapter maps onto this change as: `status() == current` gives `fresh`; otherwise `default_recipe()` with the profile's layer option (`gds_layers = "x28"` when the profile's valid layers lack x/99), `generate()` with the profile's reserved regions, then `apply()` on the shuttle's scratch copy gives `regenerated`. This change does not edit `tapeout/shuttle/`; it keeps the four functions above stable from round 2 on, and states any signature change in its round PR so the adapter follows.

### D5. Compatibility branch points

Only one: window coverage counts split tiles as their full rectangle with `magic-compat` ON and as half with it OFF (Q-MASK-325). It is already implemented in `mask::coverage`; this change reuses it and tests both modes for the density path. Q-TAPEOUT-4's clamp and Q-TAPEOUT-5's denominator are recipe or report choices, not compat branches, because they come from open_pdks, not Magic.

### D6. sky130 tiled fill (SKYFILL)

- A scratch `EditorState` loads the recipe's tech (`<variant>-GDS.tech`, via the PDK path) and reads the input GDS with `gds rescale false` and `gds drccheck no`, top cell named after the file stem, dereferenced. For `.mag` input (`generate_fill_mag.py`) the PDK's startup tech is used and abstract vendor views raise `TAPEOUT-FILLGEN-005`.
- The extent, tile loop, clamp (D-option `clamp`), 1.6 µm halo, `COMMENT` painting, and naming follow the spec step by step. Each tile is flattened without labels into a scratch cell under the read lock, then written with the `wafflefill(tiled)` style through the existing GDS writer into an in-memory stream (spill to the project cache past 512 MiB; Q-TAPEOUT-47).
- Tiles are independent: a worker pool processes them, each with its own scratch cell and plane pool; streams are placed by tile index, so output order never depends on scheduling.
- The assembly writes `<top>_fill_pattern.gds.gz` (no hierarchical or array generation, compression level 9) with the tiles as read-only abstracts carrying `FIXED_BBOX`, `GDS_FILE` and `GDS_START 0`, and resolves the output directory (`gds/`, `../gds/`, or next to the input).
- `gds_layers = "x28"` remaps layer/datatype pairs at write time through the recipe's table.
- The result is also loaded back as the session's fill cell plan (FILLCELL applies it).

### D7. gf180mcu `metfill` (GFFILL)

Evaluates the recipe's style over the top cell with `mask::generate_flat` and paints each enabled fill layer into the fill cell as `cif paint LAYER TYPE CELL` does (`mask::paint`). Layers default to met1fill..mettpfill (Q-TAPEOUT-6); `difffill`/`polyfill` need the recipe's `layers` list and warn `TAPEOUT-FILLGEN-010`.

### D8. Native fill (NATIVE)

Per recipe layer: lattice cell size and pitch (Q-TAPEOUT-52), fill-to-drawn spacing, blockages, target density, window. Per window (row-major): free area = window − (drawn ∪ obstructions grown by spacing); sites visited row-major from the lattice origin; place while density < target; report `TAPEOUT-FILLGEN-007` for windows that stay below the rule minimum. Integer arithmetic only. Built-in data: IHP sg13g2 (Activ/GatPoly, Metal1..Metal5, TopMetal1..2 on their `.filler` datatypes) and gf180mcu (COMP, Poly2, Metal1..MetalTop) once TAPEOUT-FILL-DEN-10 has captured the gf180mcu window rules; until then gf180mcu native targets 0.50 per layer (Q-TAPEOUT-7).

### D9. Coverage and density (COVERAGE, RULES)

- **Coverage** `D(L, W)` on `mask::coverage`, 64-bit sums, single-precision result, sky130 layer sets from the `density` style.
- **Stepped check** (sky130): the spec's 9×9 + fractional weighting, global weighting, error text and print format (`%.3f`) reproduced exactly; reference denominator plus true-window value (Q-TAPEOUT-5); POLY informational (Q-TAPEOUT-16).
- **Rule sets**: global rules on merged area (and the unmerged sum, Q-TAPEOUT-10); window rules with size and step and the IHP backup edge row and column; boundary selection with its reported source and the IHP prBoundary/EdgeSeal warning; KLayout-defined rules labelled "native (not sign-off)" (Q-TAPEOUT-51).
- Windows are measured from a per-layer prefix-sum grid of the step-sized tiles, so overlapping windows do not re-flatten; the stepped check keeps the reference's per-tile flatten because its denominator depends on it.

### D10. Fill cell, regeneration, staleness, protected regions (FILLCELL)

- The fill cell is `<top>_fill_pattern` (sky130) or `<top>_fill`, instanced once in the top at the origin. `apply()` replaces the old fill cell and its tiles in one undo group; the old cells move into the undo record (no copy).
- Cancelling before `apply()` leaves the layout untouched (spec "In-process execution").
- Digest (Q-TAPEOUT-48): SHA-256 (`pdk/sha256.hpp`) over a canonical walk: per cell in name order, paint per plane and type as sorted rectangles, uses as (cell digest, transform, array); fill cells excluded; memoised per cell during one walk. Stored with the recipe id as `HEFESTO_FILL_DIGEST`.
- Obstructions: recipe blockage layers, the seal ring from `tapeout::sealring::find_seal_ring(top, tech)` (owned by `m13-tapeout-sealring`, design D11 there; its outer rectangle obstructs every fill layer and its inner rectangle is offered to boundary selection), `HEFESTO_NOFILL` uses (Q-TAPEOUT-49), `FillRequest::reserved`.
- Overlay data: the fill cell's use for the dimmed overlay and the toggle (desktop).

### D11. Reports (REPORT)

JSON (schema `hefesto.density/1`, windows y-then-x), the table, and for exact rule sets the reference text byte for byte; atomic writes to `<project>/tapeout/density/` (Q-TAPEOUT-50). The JSON is deterministic (`hefesto-output-determinism`): fixed key order, `%.3f`-rounded values plus the raw float as an exact decimal.

### D12. Commands and CLI (COMMANDS)

`fillgen run|clear|status|recipe|nofill` and `density check|rules|report` (Q-TAPEOUT-44), registered in the `tapeout` area, with Tcl list results for `status`, `rules` and `report json`. `hefesto-cli --fill <layout> [-keep]` and `--density <layout>` with exit status 0 / 10 / 1 (the `--netlist` convention). Long runs go through the long-operation service (progress per tile, interrupt).

### D13. Threading and cancellation

Generation and density take the session's shared lock for their read view; tile and window work runs on a worker pool (`threads` default: hardware concurrency, 1 in golden replays to keep logs ordered). Results are merged by index, so outputs are identical for any thread count (spec "Fill on iPad"). `apply()` takes the exclusive lock briefly. Cancellation is checked per tile and per window.

### D14. Desktop (DESIGN, SHELL)

- **Fill & Density panel** (Tapeout > "Fill & Density…"): recipe picker and options (clamp, gds layers, layers), Run / Cancel with per-tile progress, fill status chip (none, current, stale), the rule table (rule, scope, value, bound, pass/fail, "native (not sign-off)" tag, imported KLayout value when present), the failing-window list; selecting a window zooms to it and shows its value (spec "Navigate to failing window"); report links.
- **Heat map** overlay per layer: one cell per window, sequential colour scale from the design-system tokens, bound lines on the legend, failing windows outlined; reference / true-window toggle for sky130; POLY shown without bounds.
- **Fill overlay**: the fill cell dimmed by default, toggled from the panel and View menu.
- **No-fill marking**: context-menu "No fill over" on a selected instance (issues `fillgen nofill add`).
- Boards first: `docs/design/mockups/FillDensity.dc.html` (panel idle, running, results with failures, stale, iPad-width note; heat map and overlay states) with the forge components, and the conformance table. iPadOS screens are M14; their view models are built and tested here.

### D15. Resource caps

As Q-TAPEOUT-46 and the spec's "Fill and density input limits": data file 1 MiB, 256 recipes, 1,024 rules, 64 layers; sizes 1 µm to 100 mm; halo ≤ tile/2; 65,536 fill tiles; 4,194,304 windows per rule; `tapeout.fill.max-shapes` 50 M desktop / 10 M iPadOS; 65,536 no-fill entries; 1 MiB property values; tile streams spill at 512 MiB. Each with its code, nothing written at the cap.

### D16. Golden-case plan (GOLDEN)

All captured in CI only (`golden-capture.yml`); the open_pdks scripts at c6df28c1 and mpw_precheck at 0941bdc1 are fetched by pinned commit (`pins.toml`), the PDK data sets are those of `scripts/fetch_pdk.py`.

| ID | Reference | Comparator | Gate |
|---|---|---|---|
| TAPEOUT-FILL-01 | Magic + `generate_fill.py` | `stream_hierarchy` (structures, tile names, `COMMENT` boxes), `stream_geometry` (XOR per layer) | exact |
| TAPEOUT-FILL-02 | same, origin (100, 100) µm | same; warning text | exact (Q-TAPEOUT-4) |
| TAPEOUT-FILL-03 | Magic `wafflefill` variant `()` on a 100 µm tile | `stream_geometry` | exact |
| TAPEOUT-FILL-04 | Magic + `generate_fill_mag.py` | `stream_geometry`, `magic_console` (warning) | exact |
| TAPEOUT-FILL-05, -06 | Magic `cif ostyle metfill` + `cif paint` | `mag_backup` / `polygon_set` | exact (Q-TAPEOUT-6) |
| TAPEOUT-FILL-07 | KLayout IHP `density.drc` on Hefesto's native fill | deck verdict + per-window values within 0.001 | behavioral |
| TAPEOUT-FILL-08 | Magic + `generate_fill.py` with `fillblock`; Hefesto no-fill instance | `stream_geometry` (fillblock part); hand oracle (no shape intersects the instance box) | exact + oracle |
| TAPEOUT-FILL-09 | hand oracle | unit-level replay of regenerate, stale flag, undo | native |
| TAPEOUT-FILL-10 (new) | KLayout gf180mcu density deck on Hefesto's `gf180mcu-native` fill | deck verdict | behavioral (Q-TAPEOUT-7) |
| TAPEOUT-FILL-11 (new) | tt-support-tools precheck layer check on x/99 and x/28 outputs | check verdicts | behavioral (Q-TAPEOUT-9) |
| TAPEOUT-FILL-DEN-01 | Magic `cif list coverage` | float equality | exact |
| TAPEOUT-FILL-DEN-02..04 | Magic + `check_density.py` | `density_text` (byte equality) | exact |
| TAPEOUT-FILL-DEN-05 | Magic + `check_density.py` | `density_text` + true-window values vs hand oracle | exact + oracle (Q-TAPEOUT-5) |
| TAPEOUT-FILL-DEN-06 | KLayout mpw_precheck `met_min_ca_density.lydrc` | verdict; merged and unmerged values within 0.001 | behavioral (Q-TAPEOUT-10) |
| TAPEOUT-FILL-DEN-07 | KLayout IHP `density.drc` (1000 × 1000, 1700 × 900 µm) | `.lyrdb` windows vs JSON windows (origin, value within 0.001) | behavioral |
| TAPEOUT-FILL-DEN-08 | hand oracle | boundary source and warning in the JSON | native |
| TAPEOUT-FILL-DEN-09 | hand oracle (TAPEOUT-FILL-DEN-03 values) | `density_json` (order and values) | native |
| TAPEOUT-FILL-DEN-10 (new) | KLayout gf180mcu density deck on generated test layouts | the rule list (name, layer, window, step, bounds) recorded into `gf180mcu.json` | capture (Q-TAPEOUT-7) |

New comparators: `density_text` (byte comparison reporting the first differing line with its layer section) and `density_json` (schema-aware, exact keys and order, values within a stated tolerance only for KLayout-referenced cases).

### D17. Fuzz targets and determinism

Fuzz targets, 10 minutes each in the nightly job with no crash, leak or timeout: `fuzz_fill_recipe` (recipe JSON), `fuzz_density_rules` (rule-set JSON), `fuzz_fill_commands` (crafted `fillgen`/`density` command lines, including `nofill` on random uses and properties `HEFESTO_NOFILL`/`HEFESTO_FILL_DIGEST` with crafted values), `fuzz_native_fill` (random small layouts, random native recipes within the caps). The input GDS and `.mag` readers are already fuzzed. Determinism: integer geometry, `-ffp-contract=off` (already PUBLIC on `hefesto_core`), no `std::unordered_*` iteration in any output, outputs equal for thread counts 1 and N (a unit test), golden replays on Linux x86_64, Linux aarch64 and macOS arm64.

### D18. Performance (PERF)

`fill-bench` in `bench/tapeout_fill/`, run in `perf.yml`:

| Workload | Measure | Target |
|---|---|---|
| sky130 fill of a 2920 × 3520 µm chip (TAPEOUT-FILL-01 input with the `block` cells of `bench/drc/drc_bench.py` tiled across it), 1 thread | callgrind instructions vs Magic + `generate_fill.py` single process | at most Magic's count, then the recorded baseline + 2 % |
| same, all cores | wall time on the M3 Pro | at most 0.5 × the 1-thread time on 8 cores |
| sky130 `check_density` on the same chip | callgrind vs Magic + `check_density.py` | at most Magic's count, then baseline + 2 % |
| IHP native fill, 5 × 5 mm, 5 % Metal1–5 coverage | wall time and peak memory on the M3 Pro | ≤ 60 s, ≤ 2 GiB |
| Fill digest of the 2920 × 3520 µm chip | wall time on the M3 Pro | ≤ 1 s (desktop status refresh) |
| Heat map of 10,000 windows | frame time while panning | ≤ 16 ms on the M3 Pro |

A gate that is not met blocks the exit; recording a baseline does not waive it. M1 Mac and iPad numbers are recorded, not gated.

### D19. Diagnostic codes

Unimplemented paths return the shared not-implemented code of the four tapeout changes (`CORE-NOTIMPL-011`, created by the first scaffold, as `m13-tapeout-shuttle` and `m13-tapeout-sealring` record), retired at the M13 exit. `TAPEOUT-FILLGEN-001` no recipe for the PDK or unknown recipe id; `-002` invalid recipe file; `-003` input limit reached; `-004` origin not at zero with the reference clamp; `-005` vendor abstract in `.mag` input; `-006` cancelled, previous fill unchanged; `-007` window below minimum after fill; `-008` fill stale (status note); `-009` output write failed; `-010` gf180 diff or poly fill enabled. `TAPEOUT-DENSITY-001` layout too small (the reference text); `-002` invalid rule-set file; `-003` boundary fallback (information); `-004` IHP boundary layers differ; `-005` rule violation; `-006` unmerged value changes the verdict; `-007` input limit reached; `-008` result is native, not sign-off (information); `-009` density check cancelled, nothing reported (added in round 1, as landed).

### D20. Exit list

| Item | Evidence |
|---|---|
| Coverage: every requirement of `tapeout-fill-and-density` | `check_requirement_coverage.py --capability tapeout-fill-and-density` |
| Goldens TAPEOUT-FILL-01..11, TAPEOUT-FILL-DEN-01..10 replay on the three CI platforms, none deferred | golden replay run ids |
| Both-mode tests of the Q-MASK-325 branch on the density path | unit test names |
| Thread-count independence and iPad/macOS identity (core) | unit test; the iPadOS simulator core test run id |
| Fuzz targets of D17 green | nightly fuzz run id |
| PERF gates of D18 met | `perf.yml` run ids |
| No `CORE-NOTIMPL-011` path left in `tapeout/fill/` | grep, unit tests |
| Desktop panel, heat map, overlay; board conformance; design review sign-off | conformance doc, view-model tests, manual run on Linux and macOS |
| Interfaces of D4 consumed by sign-off and shuttle (or stubs they call) | their round PRs |
| `THIRD_PARTY_NOTICES.md` open_pdks row; `check_third_party_notices.py` | CI |
| `openspec validate --all --strict`; roadmap and CHANGELOG | CI |

## Area contracts

- **RECIPE** `hefesto/tapeout/fill/recipe/`: `load_catalog(const CatalogSources&, const Limits&) -> diag::Outcome<RecipeCatalog>`; `parse_catalog_json(std::string_view, std::string_view origin, const Limits&) -> diag::Outcome<CatalogFile>`; `default_recipe`, `find_recipe`, `find_rule_set`.
- **SKYFILL** `hefesto/tapeout/fill/sky130/`: `generate_tiled(const FillRequest&) -> diag::Outcome<FillResult>`; `tile_grid(const db::Rect& extent, db::Coord tile, Clamp) -> std::vector<Tile>` (pure, unit-tested on the spec scenarios).
- **GFFILL** `hefesto/tapeout/fill/paint/`: `generate_painted(const FillRequest&) -> diag::Outcome<FillResult>`.
- **NATIVE** `hefesto/tapeout/fill/native/`: `generate_native(const FillRequest&) -> diag::Outcome<FillResult>`; `place_window(const LayerPlan&, const db::Rect& window, const Obstructions&) -> WindowFill` (pure).
- **FILLCELL** `hefesto/tapeout/fill/cell/`, `obstruct/`: `apply`, `status`, `fill_digest(const editor::EditorState&, const db::CellDef& top) -> Digest`, `collect_obstructions(const FillRequest&) -> Obstructions`, `nofill_uses(const db::CellDef&)`, `set_nofill(editor::EditorState&, db::CellDef&, std::string_view use, bool)`.
- **COVERAGE / RULES** `hefesto/tapeout/fill/density/`: `coverage(const editor::EditorState&, const db::CellDef&, std::string_view layer, const db::Rect&, bool magic_compat) -> diag::Outcome<float>`; `stepped_check(const DensityRequest&) -> diag::Outcome<SteppedResult>`; `window_origins(const db::Rect& region, db::Coord size, db::Coord step, BackupEdges) -> std::vector<db::Point>`; `select_boundary(const db::CellDef&, const RuleSet&) -> Boundary`; `check`.
- **REPORT** `hefesto/tapeout/fill/report/`: `to_json`, `to_table`, `to_reference_text`, `write_reports`.
- **COMMANDS** `hefesto/tapeout/fill/cmd/`: `register_commands(cmd::Registry&)`; `run_cli_fill(const CliFillOptions&) -> int`; `run_cli_density(const CliDensityOptions&) -> int`.

## Risks / Trade-offs

- **Scratch technology load.** A second `Technology` per fill run costs a tech load (about 100 ms for sky130A-GDS.tech) and memory; acceptable for a batch operation. Risk: global state in the tech loader; mitigation: M11 scratch sessions already need the same, and SKYFILL adds a two-session unit test.
- **Byte equality of `.gds.gz`.** The reference's gzip stream depends on zlib's level-9 output; Hefesto's `hefesto::zlib` is the same algorithm, but the golden compares the decompressed GDS (stream comparators), not the gzip bytes.
- **open_pdks pin.** The PDK data sets stand in 5740c4a8 for the spec's c6df28c1. The scripts are fetched at c6df28c1 by GOLDEN; if the `wafflefill`/`density` styles differ between the two, the capture uses the tech files of the data set and the difference is recorded in CASES.md.
- **KLayout tolerance.** Deck-based cases compare verdicts and values within 0.001, not bytes (P-18); a verdict disagreement blocks.
- **gf180mcu values** depend on TAPEOUT-FILL-DEN-10; until it lands, gf180 native fill has a provisional target, flagged in the recipe and the report.

## Migration Plan

Additive: a new area, new commands, new assets, new properties written only when the user runs fill. Layouts without `HEFESTO_FILL_DIGEST` report fill `stale` only when a fill cell exists. No change to existing files' formats.

## Open Questions

None. Every question this capability cites is resolved (Q-TAPEOUT-4..10, -16, -44..52; Q-MASK-325; Q-TAPEOUT-1 by P-18).

## Decisions this design depends on

All approved 2026-12-02 under the user's standing rule of 2026-12-02 (follow the recommendation), recorded in `docs/decisions/open-questions/TAPEOUT.md`:

| Row | Option recorded |
|---|---|
| Q-TAPEOUT-4 | replicate the clamp; warn off-origin; `clamp = "extent"` recipe option |
| Q-TAPEOUT-5 | replicate the denominator in the exact report; true-window values in the native report; verdict on reference values |
| Q-TAPEOUT-6 | replicate geometry; metal layers only by default; upstream issue filed by a maintainer |
| Q-TAPEOUT-7 | capture gf180mcu deck values (TAPEOUT-FILL-DEN-10); `gf180mcu-native` default; `metfill` alternative |
| Q-TAPEOUT-8 | native IHP fill; equality with IHP scripts not required |
| Q-TAPEOUT-9 | x/99 default; `gds_layers = "x28"` remap; shuttle profiles set it |
| Q-TAPEOUT-10 | merged authoritative; unmerged reported when the verdict changes |
| Q-TAPEOUT-16 | replicate; POLY informational |
| Q-TAPEOUT-44 | (1) `fillgen` and `density` commands; `--fill`/`--density` CLI flags |
| Q-TAPEOUT-45 | (1) JSON data files; project, PDK pack, bundled lookup |
| Q-TAPEOUT-46 | (1) fixed caps in both modes (also under the input-limit standing rule) |
| Q-TAPEOUT-47 | (1) tile streams in memory, spill to project cache, `-keep` |
| Q-TAPEOUT-48 | (1) SHA-256 drawn-geometry digest in `HEFESTO_FILL_DIGEST` |
| Q-TAPEOUT-49 | (1) `HEFESTO_NOFILL` property on the parent cell |
| Q-TAPEOUT-50 | (1) reports in `<project>/tapeout/density/` |
| Q-TAPEOUT-51 | (1) sign-off owns the external KLayout runner; native results labelled |
| Q-TAPEOUT-52 | (1) per-layer square lattice with traced values, row-major sites |
| Q-MASK-325 | compat (approved 2026-11-13; reused) |
| P-15, P-18 | product decisions (2026-11-06) |
