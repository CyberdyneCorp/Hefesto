# Tasks

How this plan runs:
- **Section 1 is done.** Every decision this change cites was approved on 2026-12-03 under the user's standing rule (follow the recommendation), and the living specs carry the answers. G0 passed at plan time.
- Gates and rounds follow design D1: R1 (scaffold, block store and import, placement and supply, golden authoring and captures, block screens), R2 (configuration, runs, flow screens), R3 (results, extraction and LVS with blocks, symbols, macro export, results and export screens), R4 (live cases, perf, fuzz runs, exit). Tasks whose verification replays a golden wait for its gate (G1-MAGIC, G1-LL); their unit tests do not.
- Each task ends with how it is verified.
- Workstreams edit only what design D3 assigns them. Shared files and the hooks H1–H5 get additive edits in their own commit (design D3 merge protocol).
- Unit tests carry `[cap:<capability>][req:<exact requirement heading>]`; every requirement of the four capabilities gets at least one.
- Every function stays at cognitive complexity 15 or below in the core (25 for a reader's field switch) and 8–12 in view models, measured with the cognitive-complexity skill; irreducible functions are flagged in the pull request.
- Unimplemented paths return `CORE-NOTIMPL-012` (design D19) until their workstream lands; none remains at exit.
- Golden expected outputs and LibreLane fixtures are captured in CI only (`golden-capture.yml`), never locally.
- Every file or user input read gets a limit (design D15) and a fuzz target or a fuzzed path (design D17).

## 1. DECIDE (R0; gate G0)

- [x] 1.1 Resolve Q-DIGITAL-2..10 and raise and resolve Q-DIGITAL-11..35 with options and recommendations, recorded as approved 2026-12-03 under the user's standing rule. Verify `check_milestone_readiness.py --milestone M10` lists no `digital-flow-*` entry.
- [x] 1.2 Amend the living specs with the answers (eight requirements added, seventeen amended), set `skip_specs: true`, update `tests/golden/DIGITAL/CASES.md` (Q-DIGITAL-32 header, DF-IMP-16..19, DF-RUN-16, -17, DF-RES-14, DF-MS-11..14), regenerate `docs/specs-index.md`. Verify `openspec validate --all --strict`.

## 2. SCAFFOLD (R1)

- [ ] 2.1 The `digital` core area: `src/core/{include/hefesto,src}/digital/` with the module skeletons and area-contract headers of design D3/D4, `sources.cmake`, `codes.cpp` with the codes of design D19, `digital` in `HEFESTO_CORE_AREAS` and the test area list, the `CodeArea` row, `docs/diagnostics/codes/digital.md`, the `CORE-NOTIMPL-012` row (next free code re-checked), in its own commit. Verify the build on the three CI platforms, `check_core_includes.py` and the codes docs check.
- [ ] 2.2 `block` and `flow` registered (one line in `cmd/all_commands.cpp`) with the subcommands of Q-DIGITAL-11 answering `CORE-NOTIMPL-012`; `help block` and `help flow` list them; `tests/unit/digital/` with a smoke test. Verify the help listing test.

## 3. BLOCK: manifest and store (R1; after 2)

- [ ] 3.1 Manifest types, reader (nlohmann/json under the 1 MiB limit, grammar validation, unknown members refused, version check) and the byte-exact writer (member order, sorted view and corner keys, two spaces, LF, optional `halo`/`extraction`/`checks` only when not default). Verify "Corner key with wildcard", "Halo written to the manifest", a round-trip test and the version-2 refusal of DF-IMP-05.
- [ ] 3.2 Path safety: relative, `/` separators, no `..`, inside the block folder after symlink resolution, checked before any read; name rules and corner-key collisions (Q-DIGITAL-13). Verify "Manifest path escaping the block folder", "Name that is not an identifier" and DF-IMP-05.
- [ ] 3.3 `BlockStore`: index at project open, lazy load on first lookup through hook H1 (cell lookup resolver list, additive, own commit), shadowed cell files (`DIGITAL-BLOCK-012`), unreadable manifests isolated. Verify "Block loaded on first use", "Cell file shadowed by a block" and DF-IMP-19.
- [ ] 3.4 `fuzz_block_manifest` with seeds from hand-made manifests. Verify a 10-minute local run with no crash, leak or timeout.

## 4. IMPORT: sources, checks, representations, read-only, update (R1; after 3)

- [ ] 4.1 Sources: run `final/` (view folders, corners, primary `gds`, other GDS variants as attachments), `MACROS` entries (JSON through nlohmann/json, YAML through a minimal mapping reader until CONFIG 8.1 replaces it; `dir::` resolution; other prefixes skipped with `DIGITAL-BLOCK-010`; `instances` handed to PLACE), loose files with extension inference and user override; gzip accepted for `gds`, `lef`, `vh`, `lib`, `spef`; refuse without LEF, abstract-only warning without GDS (Q-DIGITAL-5). Verify "Import from a run's final directory" (hand-made `final/`), "Macro declaration without LEF", "Unsupported preprocessor expression", DF-IMP-02, -03, -04, -14, and DF-IMP-01 after G1-LL.
- [ ] 4.2 `plan_import` / `commit_import` with the temporary-folder protocol (byte-identical copies, hashes, sizes), input limits of Q-DIGITAL-18 (`DIGITAL-BLOCK-018`). Verify a copy-equality test, "Oversized manifest", a cancelled import leaving no folder, and the limit tests.
- [ ] 4.3 Consistency checks 1–5 (manufacturing grid from the technology, canonical `name[i]` names, Q-DIGITAL-6), stored as the manifest's `checks`. Verify "GDS larger than the LEF box", "Netlist module name differs" and DF-IMP-06.
- [ ] 4.4 Representations: abstract through `lef::read` (creation), full through `gds::read` read-only plus `lef::read -annotate`; `HEFESTO_BLOCK`, `no_edit` on every cell, `LEFview` kept unless `extraction` is `transistor`, `GDS_FILE`/`GDS_START` on full cells; switching in one undo group; per-block choice. Verify "Switching to abstract keeps placement", DF-IMP-07, and DF-IMP-16, -17 after G1-MAGIC.
- [ ] 4.5 Pin mapping: LEF order, bracket swap, escaped names, direction and use, supply pins, ports created from LEF geometry for unlabelled pins (`DIGITAL-BLOCK-015`), stray labels stay labels. Verify "Bus pin with angle-bracket GDS label", "Supply pins" and DF-IMP-08.
- [ ] 4.6 Read-only cells: hooks H2 (`.mag` save skips `HEFESTO_BLOCK` cells) and H3 (refusal names the block), no DRC queueing, detach to editable cells; H4 (GDS write refuses with an abstract-only block). Verify "Paint into a block cell", "Detach a block", DF-IMP-09, DF-IMP-10 (structure bytes equal the source) and an H4 test.
- [ ] 4.7 Shared subcells and PDK checks (Q-DIGITAL-16, -17): structure-hash scan before the full read, abstract fallback, import-time clash warning, PDK name refusal and version warning. Verify "Shared standard cells", "Differing subcell", "Block for another PDK" and DF-IMP-18.
- [ ] 4.8 Attachments (hash check at open off the UI thread, inspector data, reveal path) and the DEF inspection cell `<name>__def` (PDK technology and standard-cell LEFs from the store, net annotation, read-only, never written to GDS). Verify "Modified attachment", "Open the DEF of a block", DF-IMP-11 and DF-IMP-12.
- [ ] 4.9 Block update: hash and pin diff (added, removed, renamed by position, moved), replace and rebuild in one undo group, `HEFESTO_BLOCK_STALE` (Q-DIGITAL-15), failed check leaves the block unchanged. Verify "Pin removed by an update" and DF-IMP-13.
- [ ] 4.10 Platform rules: import and update desktop-only (`DIGITAL-BLOCK-011`), stored blocks load and switch on every platform. Verify "Block in a project opened on iPad" and DF-IMP-15 (core test with the iPadOS platform flag).

## 5. PLACE: placement, halo, supply (R1; after 4.4)

- [ ] 5.1 `block place`: µm position as an exact decimal, grid check with nearest positions (`DIGITAL-PLACE-001`), DEF orientations through the `def-read` placement helper, default names `u_<block>[_<n>]`, `MACROS` `instances` with the R/MX/MY aliases. Verify "Place with orientation S", "Off-grid position" and DF-MS-01.
- [ ] 5.2 Halo: manifest `halo`, `block halo` command, the halo check (routing layers from the `lef` section, paint connected to a block port skipped) reported through hook H5 (DRC supplementary findings, additive, own commit); LEF obstructions or full geometry against parent paint; block interiors not re-checked. Verify "Paint inside the halo" and DF-MS-02.
- [ ] 5.3 Supply maps in `HEFESTO_BLOCK_SUPPLY` (defaults by name, rename and delete in the same undo group, stale entries dropped), the supply check (unconnected, wrong net, short). Verify "Supply pin on the wrong net", "Supply map survives reopening" and DF-MS-03.
- [ ] 5.4 `PDN_MACRO_CONNECTIONS` output with the Q-DIGITAL-31 pairing and escape set (`block pdn`, desktop-only). Verify "PDN_MACRO_CONNECTIONS output", "Two supply domains" and DF-MS-11.
- [ ] 5.5 Straps (Q-DIGITAL-34): `block supply strap`, one undo group, DRC of the strap box, bend refused with `DIGITAL-PLACE-034`. Verify a strap unit test and its undo.
- [ ] 5.6 (CLI) `hefesto-cli --block-import <source> [--name <n>]` (exit 0/1) and the `block` subcommands `list`, `info`, `representation`, `update`, `detach` with Tcl list results. Verify "Representation switch from a script" and a CLI test on a hand-made `final/`.

## 6. GOLDEN: authoring and capture

- [x] 6.1 (R1) `tools/golden/authoring/digital_cases.py` generating the DF case inputs and manifests (reference, comparator, gate; design D16) under `tests/golden/DIGITAL/cases/`, with small hand-made LEF/GDS/DEF fixtures for unit and oracle cases. Verify the script regenerates the case directories with no diff.
  - As landed (R1, golden workstream): all 64 inventory rows have `tests/golden/DIGITAL/cases/<ID>/digital.toml` (capability and requirements read from CASES.md and checked against the specs; reference, comparators, round, gate, status, replay). Status `hand-r1` (DF-IMP-02..15, -18, -19; DF-MS-01..03, -11): hand-made sky130 LEF/GDS/DEF/netlist fixtures, projects with stored blocks and a LibreLane-style `MACROS` configuration in `input/`, and hand-derived oracles in `expected/hand/oracle.json` (`block.json` values for DF-IMP-02 and -04). `magic-g1` (DF-IMP-16, -17, DF-MS-12..14): `case.toml` through `tclcase.py`. `fixture-g1-ll` (DF-IMP-01), `pending-r2` (DF-RUN except -15), `pending-r3` (DF-RES, DF-MS-04..08, -10) and `live-r4` (DF-RUN-15, DF-MS-09): manifests only. `tools/golden/digital_replay.py` runs the `cli` steps of the oracles through hefesto-cli and reports SKIP (77) while `block` answers `CMD-DISPATCH-001` or `CORE-NOTIMPL-012`; `unit` steps are for tests/unit/digital/. `--check` and `tests/test_digital_cases.py` show no diff.
- [x] 6.2 (R1) The `digital_json` comparator in `tools/golden/compare/` with self-tests; the Magic and netgen capture step for DF-IMP-16, -17 and DF-MS-12..14 in the regular capture job (gate G1-MAGIC). Verify `python3 -m tools.golden.compare --self-test` and three identical capture runs.
  - As landed (R1, golden workstream): `digital-json[:keys][,tol=<rel>/<abs>]` (member order kept, numbers as source text, pairwise with the JSON path of the first difference; `tol=` only for the live cases), registered append-only, 13 self-test pairs (`cd tools/golden && python3 -m compare --self-test`; the `python3 -m tools.golden.compare` spelling does not import on main either). The DIGITAL Magic/netgen cases are ordinary `case.toml` cases of the regular capture job, so no new step was needed. Inputs are hand-made equivalents of the spm LEF/GDS (re-authored on the fixture after G1-LL). Captured in run 47265423675 (DF-MS-12 re-captured with `ext2spice blackbox on` in 47269701361, which also verified the other four). Three identical results per case: DF-IMP-16, -17, DF-MS-13, -14 in 47265423675, 47269701361 and 47270953517; DF-MS-12 in 47269701361, 47270953517 and 47272188791. Gate G1-MAGIC met.
- [ ] 6.3 (R1) The `librelane-fixtures` job (Q-DIGITAL-32): `[tools.librelane]` in `pins.toml` (container image by digest, LibreLane commit 8494d4fe), sky130A from the pinned PDK data set, `--manual-pdk`, `spm` and `spm-user_project_wrapper`; pruning to ≤ 24 MiB per run with `PRUNED.txt`; generation of `assets/digital/librelane-3.0.17-{variables,steps}.json`; outputs proposed as a capture PR (gate G1-LL). Verify `tests/test_pins.py`, a dispatch run of the job, and that a second run gives identical pruned trees except timestamps and run tags, which the job normalizes.
  - As landed (R1, golden workstream; left open until the capture PR is merged): `[tools.librelane]` pins `ghcr.io/librelane/librelane` 3.0.17 by manifest-list digest `sha256:24640bd6…3e5e` (linux/amd64 `sha256:167734da…164e`), the specs' commit 8494d4fe and the tag commit 64ef8080 the image is built from, the tested list `["3.0.17"]`, and the PDK assets; `tests/test_pins.py` covers it. Tools in `tools/golden/librelane_fixtures/` (`job.py`: fetch, run with `--network=none`, prune to the files of "Run directory layout" with `PRUNED.txt`, normalize; `catalogue.py`: data only, in the image) with `tests/test_librelane_fixtures.py`; LibreLane's Apache-2.0 `LICENSE` in `tests/golden/DIGITAL/fixtures/librelane-3.0.17/`. The PDK is sky130A from the ciel release of LibreLane 3.0.17's own `pdk_hashes.yaml` commit (8afc8346), not Hefesto's 5740c4a8 data set, whose `libs.tech/librelane` already uses `CELL_LIBS` and stops 3.0.17 in Yosys.Synthesis (run 47266042866; proposed Q-DIGITAL-36). Successful runs 47271057091, 47271060836, 47272630721, 47272634180 and 47274319555: both examples complete (Classic, 80 steps; step 39 is `OpenROAD.GlobalRouting`, as the spec scenario says); spm keeps 403 files (12.6 MB), spm-user_project_wrapper 25 MB on disk after the cap removed its `final/` nl, json_h, spice and def. Determinism: between runs every `final/` file, every `state_out.json`, the reports and both assets are byte-identical; `config.json`/`resolved.json` (the order of `CELL_LEFS`, which the PDK's Tcl `glob` lists in file-system order) and the logs of steps that run corners in parallel still differ (proposed Q-DIGITAL-37). Capture PR #176 (run 47274319555) proposes the fixtures and `assets/digital/librelane-3.0.17-{variables,steps}.json` (430 variables; 6 sequential flows); gate G1-LL is met when it is merged.
- [ ] 6.4 (R2) `tools/golden/fake_librelane/`: a scripted fake (`--bare-version`, run directory growth step by step, exit status, deferred-error variant, signal handling scripts, timestamps) used by DF-RUN-01..14, -16, -17. Verify its self-test.
- [ ] 6.5 (R4) Live cases in the `librelane-fixtures` job: DF-RUN-15 (Classic flow on `spm` launched through `hefesto-cli --flow-run --allow-external-flow`) and DF-MS-09 (the `ldo` package in a `spm-user_project_wrapper` variant). Verify both green in a dispatch run.

## 7. DESIGN and SHELL: blocks (R1)

- [x] 7.1 (DESIGN) `docs/design/mockups/DigitalBlocks.dc.html` with the forge components (design D14: Blocks panel, Block Inspector, Import Block sheet, Place Block dialog, Supply panel, halo overlay, iPad-width note), rows in `docs/design/mockups/README.md` and `canvas.json`, the blocks section of `docs/design/m10-digital-flow-ui-conformance.md`. Verify the board renders in the design canvas; sign-off is the user's.
  As landed (R1, `m10-digital-flow-round1-shell`): `DigitalBlocks.dc.html` (1440 × 3080, 12 pins) checked in a WKWebView snapshot in both themes; README section and `canvas.json` entry appended; conformance blocks section written. Design sign-off pending (the user's).
- [ ] 7.2 (SHELL) View models and screens: Blocks panel and inspector (`digital_blocks_model`, `digital_block_inspector_model`), Import Block sheet with view correction and check results, through the desktop job host off the UI thread with cancel and progress; the `Digital` menu (Q-DIGITAL-33). Verify view-model tests in `tests/unit/digital/shell/` and a desktop smoke run on Linux and macOS CI legs.
  As landed (R1, not ticked): toolkit-free view models over `shell::digital::DigitalBlockService` (`digital_blocks_model`, `digital_block_inspector_model`, `digital_import_model`), `DigitalJobHost` (worker thread, UI-thread poll, cancel), the Digital menu in `session_menu_bar`; 26 headless test cases in `tests/unit/digital/shell/`. Open: Raven screens and main-window wiring, the core adapter, the desktop smoke run.
- [ ] 7.3 (SHELL) Place Block dialog (grid refusal text, orientation picker), Supply panel (map editing, check results, strap action), the halo overlay registration in `canvas_overlay.cpp`. Verify view-model tests and the conformance rows for these screens.
  As landed (R1, not ticked): `digital_place_model` (grid refusal with nearest-position buttons, DEF orientations and MACROS aliases), `digital_supply_model` (one request per Apply, strap), halo provider and `halo_overlay_pixels` in `canvas_overlay.cpp`; conformance rows filled. Open: Raven screens, the canvas paint call, the core adapter.

## 8. CONFIG: configuration editor (R2)

- [ ] 8.1 Span-keeping JSON reader and the YAML subset of Q-DIGITAL-28 (`DIGITAL-CONFIG-028` read-only constructs), limits (16 MiB, depth 64, 100,000 keys); replace the R1 minimal `MACROS` reader with it. Verify round-trip byte equality on the fixture configurations and the read-only construct tests.
- [ ] 8.2 `ConfigDocument` edits (value spans, inserted keys at the end, JSON four spaces with untouched value text kept, YAML comments kept), type validation from the catalogue, unknown keys as warnings for tested versions only. Verify "Editing one key keeps an expression", "Wrong type" and DF-RUN-03 (after G1-LL; hand-made YAML before).
- [ ] 8.3 Design directory rules (one configuration file, picker for several, Tcl read-only and launchable), "new flow design" with `DESIGN_NAME`, `VERILOG_FILES` (`dir::`), `CLOCK_PORT`, `CLOCK_PERIOD`. Verify "New flow design" and DF-RUN-02.
- [ ] 8.4 `MACROS` entries from blocks (`flow macro add`), `dir::` inside the design directory, absolute otherwise, optional `instances`. Verify "Add a block to MACROS" and DF-RUN-04.
- [ ] 8.5 `fuzz_flow_config` (random documents and edits; untouched bytes preserved). Verify a 10-minute local run.

## 9. RUN: installations, launch, progress, cancellation, records (R2)

- [ ] 9.1 Installations in user settings (modes, overrides, `pdk_hashes.yaml` path), `--bare-version` with the 60 s timeout through `ProcessRunner`, the tested set (Q-DIGITAL-19) and the once-per-version warning. Verify "Version recorded", "Untested version" and DF-RUN-01.
- [ ] 9.2 PDK selection: store root, enabled version required (`DIGITAL-RUN-025`), `pdk_hashes.yaml` discovery (Q-DIGITAL-25), mismatch warning and both commits recorded. Verify "PDK version mismatch", "PDK not installed" and DF-RUN-05.
- [ ] 9.3 Login environment (Q-DIGITAL-24) and `build_launch`: argument vector in the spec's order, tag from an injected clock with collision suffixes, `PDK_ROOT`/`PDK`, the argument vector shown and recorded. Verify "Argument vector for a native run", "Tag collision", DF-RUN-06 and DF-RUN-16.
- [ ] 9.4 `FlowProcessHost` (core interface) and its POSIX implementation in `platform_posix` (new session or group, output to `.hefesto/runs/<tag>/hefesto-stdout.log`, `/dev/null` input, `process.json` with PID, PGID and start time, root refusal); `reattach` by PID and start time (Q-DIGITAL-23). Verify unit tests with `/bin/sh` scripts on Linux and macOS (group signalling, PID-reuse guard) and DF-RUN-17.
- [ ] 9.5 Watcher and progress: 250 ms snapshots, step directory naming, fraction over the bundled step list (Q-DIGITAL-21) or indeterminate, log tail, warning and error counts, live metrics; off the UI thread. Verify "Step directory naming", "Progress fraction" and DF-RUN-08.
- [ ] 9.6 Status (Q-DIGITAL-27) and cancellation (interrupt, 10 s, terminate, 10 s, kill; container mode the same, Q-DIGITAL-26); resume with the existing tag and the version/PDK check; close-with-active-run choice and detach. Verify "Sign-off check fails", "Cancel during routing", "Resume a cancelled run", DF-RUN-07, -09, -10.
- [ ] 9.7 Hefesto data of a design (`.hefesto/digital.json`, Q-DIGITAL-22) and run management (list newest first with tag, status, times, version, PDK, background disk usage; label, keep, delete, cleanup with confirmations; one run per design; global limit 1). Verify "Label stored with the design", "Second run on the same design" and DF-RUN-11.
- [ ] 9.8 Reproducibility record (`hefesto-run.json` before launch and at the end; input hashing with the globs of Q-DIGITAL-35; rerun with differences listed). Verify "Rerun after an input changed" and DF-RUN-12.
- [ ] 9.9 Consent and isolation: consent keyed by installation version and design path in user settings (never from a project), the dialog contents, scripts and agent through the same gate (agent runs need approval), container mounts limited to design, PDK root and outside macro folders, platform refusal on iPadOS. Verify "First run asks for consent", "Agent starts a run", "Consent not taken from a project", "Run requested on iPad", DF-RUN-13 and DF-RUN-14.
- [ ] 9.10 (CLI) `flow` subcommands of Q-DIGITAL-11 and `hefesto-cli --flow-run <design dir> --allow-external-flow` (exit 0/10/1); the run-file limits (`DIGITAL-RUN-018`). Verify "Headless run without the option", "Too many inputs" and a CLI test against the fake.
- [ ] 9.11 `fuzz_run_dir` (run JSON files, `digital.json`, `process.json`). Verify a 10-minute local run.

## 10. DESIGN and SHELL: flow (R2)

- [ ] 10.1 (DESIGN) `docs/design/mockups/DigitalFlowRun.dc.html` (design D14: Flow Designs, configuration editor, installations, launch, consent, progress, cancel and close dialogs), rows in the mockups README and `canvas.json`, conformance rows. Verify the board renders; sign-off is the user's.
- [ ] 10.2 (SHELL) Flow Designs list and the configuration editor view model (key table, type and documentation, validation, read-only banner). Verify view-model tests.
- [ ] 10.3 (SHELL) Installations sheet, launch sheet and consent dialog wired to RUN. Verify view-model tests, including that no process starts before consent.
- [ ] 10.4 (SHELL) Progress view on the desktop job host (live fraction or indeterminate, log tail, counts, metrics, Cancel, close-with-active-run dialog, re-attach at design open). Verify view-model tests against the fake and a desktop CI smoke run.

## 11. RESULTS: summary, metrics, logs, reports, mapping, comparison (R3)

- [ ] 11.1 `read_results` and the run summary (with and without `hefesto-run.json`). Verify "Run started from the command line", DF-RES-01 and DF-RES-14 after G1-LL.
- [ ] 11.2 Metrics model (name split, dimensions, source-text precision, `other`, per-step history) and gates (default table, per-design overrides in `digital.json`, "not available"). Verify "Corner-qualified metric", "Hold violation fails the gate", "Missing metric", DF-RES-02 and DF-RES-03.
- [ ] 11.3 Log viewer model: follow mode, severity and text filters, step list with status and runtime, paged mode above 64 MiB with an incremental line index. Verify "Large log" and DF-RES-04 (peak memory recorded).
- [ ] 11.4 Opening the final layout (`final/gds/` choice rule, read-only, closed without saving; `final/def/` and `final/mag/` alternatives; import as block from here). Verify "Open final layout" and DF-RES-05 after G1-LL.
- [ ] 11.5 Report readers: `drc.magic.rpt` (Q-DIGITAL-4), OpenROAD `.drc`, `antenna.rpt`, `.lyrdb` through the `read_lyrdb` adapter (Q-DIGITAL-30), `lvs.netgen.json` through the M9 reader; limits (`DIGITAL-RESULT-018`). Verify "Parse one rule block", "Short between two nets (verify against OpenROAD)", "Polygon item", "Antenna violations sorted", "LVS mismatch in a run", "Truncated DRC report", DF-RES-06..10.
- [ ] 11.6 Mapping to layout (round-half-away-from-zero, one off-grid warning per report, feedback areas by category, next/previous, net-only violations through the final DEF, pins as instance pin geometry). Verify "Zoom to a DRC violation", "Antenna net without DEF" and DF-RES-11.
- [ ] 11.7 Comparing runs (metrics with direction and relative difference, configuration and environment diffs, baseline choice, more than two runs, different designs warned, layout diff disabled with `DIGITAL-RESULT-029`, Q-DIGITAL-29). Verify "Metric change", "Configuration change" and DF-RES-12.
- [ ] 11.8 Untrusted results and platform rules (malformed report isolated, no process from browsing, iPadOS read-only). Verify "Results on iPad" and DF-RES-13.
- [ ] 11.9 (CLI) `flow results|report|compare|open` and `hefesto-cli --flow-results <run dir> [--json]`. Verify a CLI test on the captured `spm` run.
- [ ] 11.10 `fuzz_magic_drc_rpt`, `fuzz_openroad_drc`, `fuzz_antenna_rpt`. Verify 10-minute local runs.

## 12. MIXED: extraction, LVS, symbols, macro export (R3; after 4)

- [ ] 12.1 Extraction with blocks (empty subcircuit with ports in index order, one call per instance; `extraction: transistor` from the full representation, refused without GDS). Verify "Block written as a subcircuit call", DF-MS-04 and DF-MS-12 after G1-MAGIC.
- [ ] 12.2 LVS with black boxes (schematic-side empty subcircuits from `spice`/`cdl`, `pnl` or LEF pins; the `nl` warning; sign-off evidence line; hierarchical LVS of a block on request). Verify "Pin swap at a block", "No sign-off evidence", DF-MS-05, DF-MS-13 after G1-MAGIC, and DF-MS-10 (core test with the iPadOS flag).
- [ ] 12.3 Schematic symbols (pin sides, groups in index order, contiguous bus pins, netlist template order). Verify "Bus pin on a symbol" and DF-MS-06.
- [ ] 12.4 Pre-export pin checks (errors and warnings of the spec). Verify "Port off the manufacturing grid" and DF-MS-08.
- [ ] 12.5 Verilog black-box module (exact text, supply block, bus ranges, escaped identifiers, no-port refusal). Verify "Module text".
- [ ] 12.6 Macro package (GDS, LEF with `-hide` default and the full/`-pinonly` options, `.vh`, optional SPICE, `macro.json`; atomic folder; refusals without GDS or with errors; desktop-only). Verify "Export an analog block", DF-MS-07 and DF-MS-14 after G1-MAGIC.
- [ ] 12.7 (CLI) `block symbol|export` and `hefesto-cli --macro-export <cell> <dir>`. Verify a CLI test producing the DF-MS-07 package.

## 13. DESIGN and SHELL: results and export (R3)

- [ ] 13.1 (DESIGN) `docs/design/mockups/DigitalResults.dc.html` (design D14: Runs window tabs, Export Macro dialog), mockups README and `canvas.json` rows, conformance rows. Verify the board renders; sign-off is the user's.
- [ ] 13.2 (SHELL) Runs window: Summary and Metrics tabs. Verify view-model tests.
- [ ] 13.3 (SHELL) Logs and Violations tabs (paged log, category filters, zoom to violation through the canvas), Compare tab. Verify view-model tests.
- [ ] 13.4 (SHELL) Export Macro dialog and the LVS sign-off evidence line in the LVS panel. Verify view-model tests and the conformance table complete.

## 14. FUZZ

- [ ] 14.1 (R1) Register `fuzz_block_manifest`, `fuzz_macros_entry` (JSON and YAML entries, prefixes) and `fuzz_block_import` (small crafted LEF + GDS pairs through `plan_import`) in `tests/fuzz/CMakeLists.txt` and the nightly job. Verify 10-minute local runs.
- [ ] 14.2 (R2) `fuzz_flow_config`, `fuzz_run_dir` registered (tasks 8.5, 9.11). Verify the nightly job lists them.
- [ ] 14.3 (R3) `fuzz_magic_drc_rpt`, `fuzz_openroad_drc`, `fuzz_antenna_rpt`, `fuzz_digital_commands` (process starts routed to a recording host) registered. Verify the nightly job lists them.
- [ ] 14.4 (R4) Every D17 target 10 minutes in the nightly job with no finding. Verify the run id in the exit table.

## 15. PERF (R4)

- [ ] 15.1 `bench/digital/` workloads of design D18 (synthetic large block generator, report and log generators), the `digital-bench` job in `perf.yml`. Verify the job runs and records baselines.
- [ ] 15.2 Meet the D18 gates on the runner; the M3 Pro rows are run by the user. Verify the `perf.yml` run id and the user's numbers in the exit table.

## 16. INTEGRATION and exit (R4)

- [ ] 16.1 `THIRD_PARTY_NOTICES.md` LibreLane row (catalogue and step-list data, example fixtures), `check_third_party_notices.py`. Verify 0 problems.
- [ ] 16.2 `docs/contributing/digital-flow.md` (areas and owners, hooks H1–H5, the fake and the fixture job, how a LibreLane version joins the tested set). Verify the docs link check.
- [ ] 16.3 Retire `CORE-NOTIMPL-012` (row reads "Retired in M10, never reused"). Verify grep finds no use.
- [ ] 16.4 Exit table of design D20 in `docs/roadmap.md` (M10 digital-flow lines), CHANGELOG, README feature line, `docs/specs-index.md` regenerated; requirement coverage of the four capabilities. Verify every D20 row is met or marked as the user's item.
- [ ] 16.5 Archive the change after the exit table is met and the user's items (design sign-off, manual runs, M3 Pro numbers) are done. Verify `openspec validate --all --strict`.
