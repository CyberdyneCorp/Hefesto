# Tasks

How this plan runs:
- **Section 1 is done.** Every decision this change cites was approved on 2026-12-02 under the user's standing rule (follow the recommendation), and the living spec carries the answers. G0 passed at plan time.
- Gates and rounds follow design D1: R1 (scaffold, data, coverage, stepped density, golden capture, boards), R2 (fill flows, rule sets, reports, fill cell), R3 (native fill, commands and CLI, desktop, perf), R4 (exit). G1 is the golden capture of section 4; tasks whose verification replays a golden wait for it, their unit tests do not.
- Each task ends with how it is verified.
- Workstreams edit only what design D3 assigns them. Shared files get append-only edits in their own commit (design D3 merge protocol).
- Unit tests carry `[cap:tapeout-fill-and-density][req:<exact requirement heading>]`. The Q-MASK-325 branch gets one test per `magic-compat` mode.
- Every function stays at cognitive complexity 15 or below (25 for a JSON field switch), measured with the cognitive-complexity skill; irreducible functions are flagged in the pull request.
- Unimplemented paths return the shared tapeout not-implemented code `CORE-NOTIMPL-011` (design D19) until their workstream lands; none remains in `tapeout/fill/` at exit.
- Golden expected outputs are captured in CI only (`golden-capture.yml`), never locally.
- Every file or user input read gets a limit (design D15) and a fuzz target or a fuzzed path (design D17).

## 1. DECIDE (R0; gate G0)

- [x] 1.1 Resolve Q-TAPEOUT-4..10 and -16 and raise and resolve Q-TAPEOUT-44..52 with options and recommendations, recorded as approved 2026-12-02 under the user's standing rule. Verify `check_milestone_readiness.py --milestone M13` lists no `tapeout-fill-and-density` entry.
- [x] 1.2 Amend the living spec with the answers (six MODIFIED, five ADDED requirements), set `skip_specs: true`, regenerate `docs/specs-index.md`. Verify `openspec validate --all --strict`.

## 2. SCAFFOLD (R1)

- [ ] 2.1 The shared `tapeout` area skeleton if absent on main (design D3: `tapeout/sources.cmake` with the four guarded subdirectories, `tapeout/codes.cpp` with `__has_include` tables, `tapeout` in `HEFESTO_CORE_AREAS` and `tests/unit/CMakeLists.txt`, the `CodeArea` row, `docs/diagnostics/codes/tapeout.md`), in its own commit; if present, nothing. Verify the build on the three CI platforms and `check_core_includes.py`.
- [ ] 2.2 `tapeout/fill/` module skeletons of design D3 with `sources.cmake`, `codes.inc` (FILLGEN and DENSITY codes of design D19; the `CORE-NOTIMPL-011` row added only if no other tapeout scaffold has added it) and the area-contract headers; `fillgen` and `density` registered (one line in `cmd/all_commands.cpp`) and answering `CORE-NOTIMPL-011`; `tests/unit/tapeout/fill/` with a smoke test. Verify the build, the codes docs check, and that `help fillgen` and `help density` list the subcommands.

## 3. RECIPE: recipes and rule sets (R1; after 2)

- [ ] 3.1 Types and the JSON reader (`schema` 1, unknown fields rejected, JSON-path messages, every limit of design D15 checked before use) and the lookup order of Q-TAPEOUT-45. Verify the "Unknown field rejected", "Project override" and "Tiny tile rejected" scenarios as unit tests.
- [ ] 3.2 Built-in data `assets/tapeout/fill/{sky130,gf180mcu,ihp}.json`: sky130 recipes (`sky130-fill`, `sky130-fill-extent`, the x/28 mapping table) and rule sets (`check_density` limits, the precheck `.pd.1d` rules over 235/4); gf180mcu `gf180mcu-native` (provisional target 0.50, flagged) and `gf180mcu-metfill` (metal layers only), the Caravel COMP rule; IHP sg13g2 and sg13cmos5l native recipe (lattice values with source traces from IHP's fill rules and filler macro defaults, Q-TAPEOUT-52) and the AFil/GFil/Mn/MnFil/TMn rules. Every rule with its source trace. Verify the "Recipe lookup", "gf180mcu default recipe" scenarios and a test that every built-in rule has a trace and parses.
- [ ] 3.3 `fuzz_fill_recipe` and `fuzz_density_rules` with seeds from the built-in files. Verify a 10-minute local run of each with no crash, leak or timeout.

## 4. GOLDEN: authoring and capture (R1; gate G1)

- [x] 4.1 Pins: the open_pdks scripts (`generate_fill.py`, `generate_fill_mag.py`, `check_density.py`) at c6df28c1 and mpw_precheck at 0941bdc1 fetched by commit in the capture image (`pins.toml` appended sections; `tests/test_pins.py` passes); record whether the PDK data set (5740c4a8) `wafflefill`/`metfill`/`density` styles equal c6df28c1's. Verify a one-off capture-image run of `generate_fill.py -help` and `check_density.py` on an empty 700 µm layout.
  - As landed: `pins.toml` `[pdk_scripts.open_pdks]` and `[pdk_scripts.mpw_precheck]` (commit, paths, SHA-256 per file), plus `[pdk_scripts.ihp_klayout]` (IHP density deck at the IHP data-set pin) and `[pdk_scripts.gf180mcu_fd_pv]` (6290c634, the deck open_pdks 5740c4a8 installs), which TAPEOUT-FILL-DEN-07/-10 need. `container/fetch_pdk_scripts.py` fetches each by commit (sparse, blob-filtered; HEAD and hashes checked) into `/opt/ref/share/pdk_scripts/<name>`; one Containerfile step. Style equality: the compare c6df28c1...5740c4a8 touches only `VERSION`, `gf180mcu/gf180mcu.json` and `sky130/sky130.json`, so the data sets' `wafflefill`/`metfill`/`density` styles are c6df28c1's; the data set's `generate_fill.py` and `check_density.py` have the pinned hashes. Smoke in the image (golden-capture run 46914409174): `generate_fill.py -help` prints its usage (exit 1, the script has no `-help`), `check_density.py` on an empty 700 µm layout reports 10 × 10 tiles and 0.000 everywhere (exit 0), KLayout 0.30.0. `tools/golden/tests/test_pins.py` and `test_tapeout_fill_cases.py` pass.
- [x] 4.2 `tools/golden/authoring/tapeout_fill_cases.py` generating TAPEOUT-FILL-01..11 and TAPEOUT-FILL-DEN-01..10 inputs (design D16; the new rows TAPEOUT-FILL-10, TAPEOUT-FILL-11 and TAPEOUT-FILL-DEN-10 were added to `tests/golden/TAPEOUT/CASES.md` at plan time; edit own rows only) and their manifests (reference, comparator, gate). Verify that the script regenerates the case directories with no diff.
  - As landed: 21 case directories in four kinds (module docstring): Tcl both tools (FILL-03, -05, -06, DEN-01), open_pdks script through `input/reference.sh` (FILL-01, -02, -04, -08, DEN-02..05), KLayout deck through `input/klayout_density.py` (DEN-06, -07, -10; a copy of `authoring/tapeout_fill_klayout.py`, writing `hefesto.density/1` projections), and wired with `capture_blocked` (FILL-07, -10, -11: decks or the TT precheck on Hefesto's fill output; FILL-09, DEN-08, DEN-09: hand oracles in `input/oracle.json`). The Hefesto side (`input/hefesto.tcl`, `requires_commands` `fillgen`/`density`) is provisional until COMMANDS (9.1). CASES.md rows unchanged. `--check` rewrites the cases in a scratch copy and reports no difference (also a unit test).
- [x] 4.3 Comparators `density_text` and `density_json` in `tools/golden/compare/`, registered in `__main__.py`, with unit tests on hand-made pairs. Verify `python3 -m tools.golden.compare --self-test`.
  - As landed: `density-text` (byte for byte after the documented masks: three time stamps, Magic's build date, `rlim_cur`; the run part's message lines compared as a multiset because check_density.py interleaves Magic's stdout and stderr through `select()`, data lines in order) and `density-json[:tol=<abs>]` (exact, or against a KLayout deck's projection: rules by `id`, windows by `origin`, `failing_windows` against the actual failing windows). Registered in `compare/__init__.py`; `__main__.py --self-test` runs 8 density pairs with their own summary line. Verified from `tools/golden` with `python3 -m compare --self-test` (the `python3 -m tools.golden.compare` form fails on `import goldenlib` from the repo root, as on main); unit tests `tools/golden/tests/test_density_compare.py`.
- [x] 4.4 Capture (CI only, `golden-capture.yml`, own job step): Magic + open_pdks cases TAPEOUT-FILL-01..06, -08 and TAPEOUT-FILL-DEN-01..05; KLayout cases TAPEOUT-FILL-DEN-06, TAPEOUT-FILL-DEN-07 and TAPEOUT-FILL-DEN-10 (the gf180mcu density deck rule list, written into the case as `rules.json`). TAPEOUT-FILL-07, TAPEOUT-FILL-10 and TAPEOUT-FILL-11 run the deck on Hefesto's output, so they are wired here and run in replay once NATIVE and SKYFILL land. Verify every expected file is present and three capture runs are identical.
  - As landed: step "Capture the TAPEOUT fill and density cases" of the `capture` job (`tapeout_fill_cases.py --ci-capture`: the 4.1 smoke, then `capture.py --only-missing` on the TAPEOUT-FILL cases, expected/ into the artifact). The 15 capturable cases are committed: runs 46921876421 (FILL-01, -02, -04, -05, -06, -08, DEN-01, -06, -07, -10) and 46930068238 (FILL-03, DEN-02..05); independent captures 46921898753 and 46930093274 are equivalent under every output's comparator (the KLayout projections byte-identical), and the verify run 46933363365 matched all 15 (three captures each). Wired, not captured (`capture_blocked`): FILL-07, -10, -11 (deck or precheck on Hefesto's output, round 3) and FILL-09, DEN-08, DEN-09 (hand oracles). Findings: the precheck deck measures the merged area (DEN-06: m2 0.55, not the 0.65 unmerged sum; Q-TAPEOUT-10); the gf180mcu deck at 6290c634 has only global density rules (DEN-10: DCF.1b ≥ 0.25, DCF.1d ≤ 0.70, PL.8 ≥ 0.14, M1.4..M5.4 and MT.3 ≥ 0.30; DCF.1a is a region rule), no window rules (Q-TAPEOUT-7). With a current hefesto-cli, FILL-03, -05, -06 and DEN-01 already replay; the others skip until `fillgen`/`density` work.
- [ ] 4.5 (RECIPE, after 4.4) Fold the TAPEOUT-FILL-DEN-10 gf180mcu window rules into `assets/tapeout/fill/gf180mcu.json` with traces and retarget `gf180mcu-native` from them (Q-TAPEOUT-7). Verify the rule-set unit test against `rules.json` of TAPEOUT-FILL-DEN-10.

## 5. Fill flows (R2)

- [ ] 5.1 (SKYFILL; after 3) `tile_grid` with both clamps; the scratch session loading `<variant>-GDS.tech` and the input GDS (`gds rescale false`, `drccheck no`); extent from `FIXED_BBOX` or bbox; `TAPEOUT-FILLGEN-004`. Verify "Tile count and names", "Last tile clipped" and the clamp warning as unit tests, and a two-session test (scratch tech does not disturb the user's tech).
- [ ] 5.2 (SKYFILL) Per-tile flatten without labels, `COMMENT` painting, `wafflefill(tiled)` write to in-memory streams with the 512 MiB spill to the project cache and `-keep`; worker pool with results by index; cancel per tile; `gds_layers = "x28"` remap. Verify "Narrow gap gets no fill", "sky130 fill remapped to x/28", thread-count independence (1 vs 8 threads byte-identical) and, after G1, TAPEOUT-FILL-03 replay.
- [ ] 5.3 (SKYFILL) Assembly of `<top>_fill_pattern.gds.gz` (read-only abstracts with `FIXED_BBOX`, `GDS_FILE`, `GDS_START 0`; no hierarchy or array generation; level 9; output directory rule); `.mag` input with `TAPEOUT-FILLGEN-005`. Verify TAPEOUT-FILL-01, -02 and -04 replay after G1.
- [ ] 5.4 (GFFILL; after 3) `metfill` evaluation and painting into the fill cell, metal layers by default, `difffill`/`polyfill` with `TAPEOUT-FILLGEN-010`. Verify "Staggered metal fill" and TAPEOUT-FILL-05, -06 replay after G1.

## 6. Density (R1 for 6.1–6.2, R2 for 6.3–6.6)

- [ ] 6.1 (COVERAGE; after 2) `coverage()` on `mask::coverage` with 64-bit sums and float rounding; the Q-MASK-325 branch in both modes. Verify "Half-covered window", both-mode split-tile tests and TAPEOUT-FILL-DEN-01 replay after G1.
- [ ] 6.2 (COVERAGE) The stepped check: extent, tiles, `xfrac`/`yfrac`, per-tile flatten and reference denominator, windows and global weighting, limits and error lines, the too-small failure text, true-window values alongside (Q-TAPEOUT-5), POLY informational (Q-TAPEOUT-16). Verify "Exactly 700 µm square", "Fractional last column", "Too small" as unit tests; TAPEOUT-FILL-DEN-02..05 replay after G1.
- [ ] 6.3 (RULES; after 3, 6.1) Global rules on merged area plus the unmerged sum (Q-TAPEOUT-10, `TAPEOUT-DENSITY-006`); window rules on a prefix-sum grid. Verify "sky130 met2 over-density" and TAPEOUT-FILL-DEN-06 after G1.
- [ ] 6.4 (RULES) `window_origins` with the IHP backup row and column; boundary selection with its source and the IHP prBoundary/EdgeSeal warning. Verify "IHP edge window", "No boundary layer", TAPEOUT-FILL-DEN-07 and TAPEOUT-FILL-DEN-08 after G1.
- [ ] 6.5 (RULES) KLayout-sourced rules labelled "native (not sign-off)" (`TAPEOUT-DENSITY-008`); the `check()` interface for sign-off (design D4); the window limit with `TAPEOUT-DENSITY-007`. Verify "IHP native density on iPadOS" (core test with the iPadOS platform flag) and "Too many windows".
- [ ] 6.6 (REPORT; after 6.2) JSON `hefesto.density/1`, table and reference text; atomic writes to `<project>/tapeout/density/` (Q-TAPEOUT-50). Verify "Report files", the JSON order test and TAPEOUT-FILL-DEN-09 replay after G1.

## 7. FILLCELL: fill cell, regeneration, staleness, protection (R2; after 3)

- [ ] 7.1 `apply()`: the fill cell and its tiles replaced in one undo group (old cells moved into the undo record), instanced at the origin; cancel before apply leaves the layout unchanged. Verify "Edit after fill" (with 7.2), an undo/redo test, and TAPEOUT-FILL-09.
- [ ] 7.2 The digest and `status()` (Q-TAPEOUT-48), `HEFESTO_FILL_DIGEST` with the recipe id, the 1 MiB property cap. Verify "Stale across reopen", "Label edit keeps fill current", "Fill status in a script" (with 9.1) and the D18 digest timing recorded.
- [ ] 7.3 Obstructions: blockage layers, the seal ring from `find_seal_ring` (`m13-tapeout-sealring`; until it is on main, a local adapter recognising `advSeal_6um_gen`, `sealring_complete` and 167/5 shapes, removed when it lands), `HEFESTO_NOFILL` (Q-TAPEOUT-49; rename updates, missing ids dropped, 65,536 cap), `reserved` regions. Verify "Analog block protected" and TAPEOUT-FILL-08 after G1.

## 8. NATIVE: lattice fill (R3; after 3, 6.1, 7.3)

- [ ] 8.1 `place_window` (row-major sites, fill-to-drawn and fill-to-fill spacing, target stop) and `generate_native` per window, integer arithmetic, `TAPEOUT-FILLGEN-007`, the `tapeout.fill.max-shapes` cap. Verify unit tests on hand-computed windows and "IHP metal fill meets window minimum".
- [ ] 8.2 IHP and gf180mcu native output on the `.filler` datatypes and the gf180 fill layers; `fuzz_native_fill`. Verify TAPEOUT-FILL-07 and TAPEOUT-FILL-10 replay (the KLayout deck verdict on Hefesto's output) and a 10-minute fuzz run.

## 9. COMMANDS and CLI (R3; after 5, 6, 7)

- [ ] 9.1 `fillgen run|clear|status|recipe|nofill` and `density check|rules|report` with Tcl list results; long runs through the long-operation service with progress and interrupt; `fuzz_fill_commands`. Verify command unit tests for every subcommand and error, "Fill status in a script", and a 10-minute fuzz run.
- [ ] 9.2 `hefesto-cli --fill <layout> [-keep]` and `--density <layout>` with exit status 0 / 10 / 1 (append-only edits in `src/cli/`). Verify "Headless density failure" as a CLI test, and TAPEOUT-FILL-11 replay (the Tiny Tapeout layer check on x/99 and x/28 outputs).

## 10. DESIGN and SHELL: desktop (R1 boards, R3 screens)

- [ ] 10.1 (DESIGN) `docs/design/mockups/FillDensity.dc.html` with the forge components: panel idle, running with progress and Cancel, results with failing windows, stale status, imported KLayout values next to native ones, the heat map with legend and bounds, the dimmed fill overlay on and off, the "No fill over" context menu, the iPad-width note; `docs/design/m13-tapeout-fill-ui-conformance.md`; README and `canvas.json` rows. Verify the board renders and the conformance table lists every element; design review sign-off is the user's (left unchecked until recorded).
- [ ] 10.2 (SHELL; after 6, 7, 9.1) `fill_density_model` (headless view model: recipe, options, run state, status chip, rule rows, window list, selection to zoom) and `fill_density_job` (long operation on the command queue). Verify view-model tests including "Navigate to failing window".
- [ ] 10.3 (SHELL) `fill_density_panel` and the Tapeout > "Fill & Density…" entry (creating the `Tapeout` menu if absent); "No fill over" in the instance context menu. Verify a manual run on Linux and macOS recorded in the conformance doc.
- [ ] 10.4 (SHELL) `fill_density_overlay`: heat map per layer (design-system sequential scale, failing windows outlined, reference/true-window toggle, POLY without bounds) and the dimmed fill overlay with its toggle. Verify overlay unit tests on cell colours and outlines and the D18 frame-time target.

## 11. PERF (R3)

- [ ] 11.1 `fill-bench` in `bench/tapeout_fill/` and the `perf.yml` job: the workloads and gates of design D18 against Magic + open_pdks scripts. Verify each gate with a run id.

## 12. INTEGRATION (every round; exit in R4)

- [ ] 12.1 Licensing: `THIRD_PARTY_NOTICES.md` row for the ported open_pdks flow logic and the rule values from mpw_precheck and IHP-Open-PDK; KLayout recorded as CI-only. Verify `check_third_party_notices.py`.
- [ ] 12.2 Docs: `docs/diagnostics/codes/tapeout.md` FILLGEN and DENSITY sections complete; `docs/contributing/` (the tapeout area skeleton protocol, fuzz targets); CHANGELOG; roadmap M13 status; README feature line. Verify the docs checks.
- [ ] 12.3 Exit check (design D20): every row of the exit table with its run id; no `CORE-NOTIMPL-011` path left in `tapeout/fill/`; `check_requirement_coverage.py --capability tapeout-fill-and-density`; `openspec validate --all --strict`. Verify the exit table in the roadmap's M13 section.
- [ ] 12.4 Archive with `openspec archive m13-tapeout-fill` (no spec change: `skip_specs: true`). Verify `git diff --stat openspec/specs/` is empty after the archive.

## Parallel workstreams per round

| Round | In parallel | Order inside the round |
|---|---|---|
| R1 | SCAFFOLD (2), RECIPE (3.1–3.3), GOLDEN (4.1–4.4), COVERAGE (6.1–6.2 unit tests), DESIGN (10.1) | 2 → 3, 6; 4.1 → 4.2 → 4.4 (G1); 4.3 any time; replays of 6.1–6.2 after G1 |
| R2 | SKYFILL (5.1–5.3), GFFILL (5.4), RULES (6.3–6.5), REPORT (6.6), FILLCELL (7), RECIPE 4.5 | 5.1 → 5.2 → 5.3; 6.3 → 6.4 → 6.5; 6.2 → 6.6; 7.1 → 7.2, 7.3 |
| R3 | NATIVE (8), COMMANDS (9), SHELL (10.2–10.4), PERF (11), fuzz runs | 8.1 → 8.2; 9.1 → 9.2; 10.2 → 10.3, 10.4 |
| R4 | INTEGRATION exit (12) | 12.1–12.2 → 12.3 → 12.4 |

## Exit check

The fill and density part of M13 is done when every row of design D20 is checked with its run id: TAPEOUT-FILL-01..11 and TAPEOUT-FILL-DEN-01..10 replay on Linux x86_64, Linux aarch64 and macOS arm64 with none deferred; every requirement of `tapeout-fill-and-density` is covered; the Q-MASK-325 branch is tested in both modes on the density path; outputs are independent of the thread count; the fuzz targets of design D17 are green; the PERF gates of design D18 are met; no `CORE-NOTIMPL-011` path is left in `tapeout/fill/`; the panel, heat map and overlay match the board with the design review recorded; and `openspec validate --all --strict` passes.
