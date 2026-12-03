# Proposal: M13 fill generation and density checks (tapeout-fill-and-density)

> **Status: plan drafted 2026-12-02; decisions approved 2026-12-02; gate G0 passed 2026-12-02.** Every row this capability cites (Q-TAPEOUT-4..10, -16) and the nine rows this plan raised (Q-TAPEOUT-44..52) were approved with the recommended option under the user's standing rule of 2026-12-02 ("follow the recommendation"). Each has a `Resolution:` line in `docs/decisions/open-questions/TAPEOUT.md`; the spec amendments they imply are in the living spec, and the change has `skip_specs: true`.

## Why

Roadmap M13 lists "fill generation and density checks, seal rings, the sign-off checklist, and export packages for shuttles". The user asked to pull this work forward so a design can go to a fab sooner. Every shuttle needs fill and a density check: sky130 (Caravel/ChipFoundry, Tiny Tapeout) gates on the open_pdks fill and `check_density.py`, IHP and gf180mcu (wafer.space, LibreLane) gate on KLayout density decks (P-18). This change plans the fill and density part; seal ring, sign-off and shuttle packages are the parallel changes `m13-tapeout-sealring`, `m13-tapeout-signoff` and `m13-tapeout-shuttle`, which consume this change's fill status and density results.

What exists today (main at 4a3c709a):
- **Spec.** `tapeout-fill-and-density`: 13 requirements before this plan, 18 after (five added and six amended by the answers of 2026-12-02). Golden cases TAPEOUT-FILL-01..09 and TAPEOUT-FILL-DEN-01..09 planned in `tests/golden/TAPEOUT/CASES.md`, none authored or captured.
- **Mask generation.** Output styles and operators, including `slots`, `bbox top`, `grow`, `shrink`, `and-not` (`mask/ops`, `mask/style`); flat generation (`mask::generate_flat`); `cif paint` and `cif coverage` (`cif/command/output.cpp`, `mask::paint`, `mask::coverage`, with the Q-MASK-325 split-tile rule).
- **Hierarchy and output.** `flatten` (`cell/flatten_command.cpp`); GDS write with `.gz`, read-only vendor abstracts and `GDS_FILE`/`GDS_START`/`FIXED_BBOX` (`gds/write/`); the `.mag` property system; undo (`undo/undo_log.hpp`); SHA-256 (`pdk/sha256.hpp`).
- **DRC, extraction, LVS, scripting.** Present (M3, M7, M9). Fill touches none of them except that DRC re-checks painted fill as for any `cif paint`.
- **Desktop.** The panel host, canvas overlays and the long-operation pattern (`mask_job_host.cpp`); `fill` is Magic's paint command (`db/commands_paint.cpp`), so fill needs another command name.
- **Nothing under `tapeout/`.** No area, codes or commands.
- **Capture image.** Magic, KLayout 0.30.0 (for OASIS), and the PDK data sets of `scripts/fetch_pdk.py`; the open_pdks scripts and the mpw_precheck decks are not fetched yet.

## What Changes

- **Decisions (done).** Q-TAPEOUT-4..10 and -16 resolved; Q-TAPEOUT-44..52 raised and resolved (commands, data format, input limits, tile storage, staleness digest, no-fill storage, report files, KLayout ownership, native lattice). The living spec is amended accordingly.
- **SCAFFOLD.** The `tapeout` core area (shared skeleton with the other M13 tapeout changes, design D3) and its `fill/` subdirectory, codes `TAPEOUT-FILLGEN-*` and `TAPEOUT-DENSITY-*`, commands registered.
- **RECIPE.** JSON recipes and rule sets for sky130, gf180mcu and IHP sg13g2, with lookup, validation and limits.
- **GOLDEN.** The TAPEOUT-FILL cases authored and captured in CI from Magic driving the open_pdks scripts, and from KLayout running the PDK and precheck decks; two comparators; TAPEOUT-FILL-10, TAPEOUT-FILL-11 and TAPEOUT-FILL-DEN-10 added.
- **SKYFILL, GFFILL, NATIVE.** sky130 tiled fill (exact), gf180mcu `metfill` (exact), native lattice fill for IHP and gf180mcu.
- **COVERAGE, RULES, REPORT.** Window coverage, the sky130 stepped check (exact), the rule sets with IHP backup windows and boundary selection, the JSON/table/reference reports.
- **FILLCELL.** Fill cell storage, atomic regeneration in one undo group, the staleness digest, blockages, "no fill over", seal-ring and reserved-region obstructions.
- **COMMANDS.** `fillgen`, `density`, `hefesto-cli --fill` and `--density`.
- **DESIGN, SHELL.** The Fill & Density panel with the density heat map and the dimmed fill overlay, boards first.
- **PERF, INTEGRATION.** `fill-bench` against Magic, fuzz targets, notices, the exit check.

### Non-goals

- Seal rings (`m13-tapeout-sealring`), the sign-off checklist and its external KLayout runner (`m13-tapeout-signoff`), shuttle packages and their profiles (`m13-tapeout-shuttle`). This change gives them `status()`, `check()`, the `gds_layers` option and the `reserved` regions (design D4).
- Running KLayout decks on desktop (Q-TAPEOUT-51: sign-off owns it).
- Porting IHP's `filler.py` or KLayout's `fill_all.rb` (Q-TAPEOUT-8, Q-TAPEOUT-7).
- The iPadOS screens of the panel (M14); the view models are built and tested here.
- Changing Magic's `fill` command.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

`tapeout-fill-and-density` (living spec amended at plan time, no delta carried):
- MODIFIED "Fill recipe registry" (gf180mcu native default and `metfill` alternative, Q-TAPEOUT-6/-7; sky130 `clamp` and `gds_layers` options, Q-TAPEOUT-4/-9), "sky130 tiled fill generation" (clamp warning), "Native fill for KLayout-only PDKs" (lattice, Q-TAPEOUT-52), "Fill blockage and protected regions" (`HEFESTO_NOFILL`, seal-ring entry, reserved regions, Q-TAPEOUT-49), "Fill output and regeneration" (staleness reference), "Density report" (files, reference and true-window values, Q-TAPEOUT-5/-50), "In-process execution on every platform" (tile streams, Q-TAPEOUT-47).
- ADDED "Fill recipe and rule-set data" (Q-TAPEOUT-45), "Fill and density commands" (Q-TAPEOUT-44), "Fill and density input limits" (Q-TAPEOUT-46), "Fill staleness" (Q-TAPEOUT-48), "KLayout density decks" (Q-TAPEOUT-51).

## Impact

- **New code (core):** `src/core/{include/hefesto,src}/tapeout/fill/{recipe,sky130,paint,native,obstruct,cell,density,report,cmd}/`; the shared `tapeout/` skeleton if absent; `tests/unit/tapeout/fill/`; `tests/fuzz/{fuzz_fill_recipe,fuzz_density_rules,fuzz_fill_commands,fuzz_native_fill}.cpp`.
- **New code (desktop):** `src/shell/desktop/src/fill_density_{model,panel,overlay,job}.{hpp,cpp}`; `tests/unit/shell/fill_density_*_test.cpp`.
- **New code (CLI):** `--fill` and `--density` in `src/cli/`.
- **Data:** `assets/tapeout/fill/{sky130,gf180mcu,ihp}.json`.
- **Tooling:** `tools/golden/authoring/tapeout_fill_cases.py`, `tools/golden/compare/{density_text,density_json}.py`, pins for the open_pdks scripts and mpw_precheck, a capture step, `bench/tapeout_fill/`.
- **Shared files (append-only):** `src/core/CMakeLists.txt`, `tests/unit/CMakeLists.txt`, `diag/codes.cpp`, `cmd/all_commands.cpp`, `docs/diagnostics/codes/tapeout.md`, `menu_bar_model.cpp`, `panels_host.cpp`, `canvas_overlay.cpp`, `perf.yml`, `THIRD_PARTY_NOTICES.md`, `docs/roadmap.md`, `CHANGELOG.md`, `README.md`, `docs/specs-index.md` (regenerated).
- **Docs:** `docs/design/mockups/FillDensity.dc.html`, `docs/design/m13-tapeout-fill-ui-conformance.md`.

## Dependencies

| Needs | From |
|---|---|
| Decisions resolved | done 2026-12-02 (G0) |
| Mask generation, `cif paint`, `cif coverage`, flatten, GDS write, undo, properties | M1–M5 (exist) |
| PDK data sets and the capture image with KLayout | M1–M6 (exist) |
| Long-operation service, panel host, canvas overlays | M2–M5 (exist) |
| Nothing from the parallel M9, M10 or M13 changes | design D3 |
| Consumers | `m13-tapeout-signoff` (`status`, `check`), `m13-tapeout-shuttle` (`gds_layers`, `reserved`, fill regeneration in assembly) |
