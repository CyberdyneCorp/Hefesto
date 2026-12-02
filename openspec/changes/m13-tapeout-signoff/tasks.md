# Tasks

How this plan runs:
- **Section 1 came first** and is done: Q-TAPEOUT-53..69 were approved on 2026-12-02 with the recommended option (the user's standing rule), and the spec was amended. Gate G0 passed.
- Rounds follow design D1: R1 = sections 2–7; R2 = sections 8–14; R3 = sections 15–17; R4 = section 18. Each section names its round and the tasks it waits for (`after …`).
- Each task ends with how it is verified.
- Workstreams edit only what design D3 assigns them. Shared files get additive edits only, one commit each (D3 merge protocol); any other shared-file need goes to INTEGRATION as an open item.
- Unit tests carry `[cap:tapeout-signoff-checklist][req:<exact requirement heading>]`. Every requirement is `native`: one behaviour in both `magic-compat` modes, and input-limit tests run in both.
- The last task of each workstream runs `scripts/check_requirement_coverage.py --capability tapeout-signoff-checklist` and reports the requirements it covered.
- Every function stays at cognitive complexity 15 or below in the core (25 for the XML reader's token switch) and 8–12 in the view model, measured with the cognitive-complexity skill. Irreducible functions are flagged in the pull request.
- Unimplemented paths return `CORE-NOTIMPL-011` until their workstream lands. None remains at exit.
- Golden expected outputs are captured in CI only (`golden-capture.yml`).

## 1. DECIDE: decisions (R0; gate G0)

- [x] 1.1 Raise a Q-TAPEOUT row with options and a recommendation for every behaviour the spec leaves undecided, and record each as approved under the standing rule of 2026-12-02. Verify `check_milestone_readiness.py --milestone M13` lists no `tapeout-signoff-checklist` entry. **As landed (2026-12-02):** Q-TAPEOUT-53..69 appended to `docs/decisions/open-questions/TAPEOUT.md`, each with `Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation)` and a `Resolution:` line; Q-TAPEOUT-1 (P-18) and -14 were already resolved.
- [x] 1.2 Amend the living spec with the requirements the approved rows imply (design D1) and regenerate `docs/specs-index.md`. Verify `openspec validate --all --strict`. **As landed (2026-12-02):** 11 ADDED requirements, no existing text changed; `skip_specs: true`.

## 2. SCAFFOLD (R1; after G0)

- [x] 2.1 The `tapeout` area shell of design D3 if no other tapeout change has landed it (otherwise only the `signoff` list item and `__has_include` block), `CORE-NOTIMPL-011`, the `tapeout/signoff/` subdirectories of D3 with `sources.cmake`, `codes.inc` (the ranges of D3) and the area-contract headers with stubs answering `CORE-NOTIMPL-011`; the `signoff` command registered (every subcommand `CORE-NOTIMPL-011`); `docs/diagnostics/codes/tapeout.md` "Sign-off" section; `tests/unit/tapeout/signoff/` with a `[m13-tapeout-signoff-scaffold]` test. Verify the build on the three CI platforms, `check_core_includes.py`, the diagnostic-codes docs check, and that the build still passes with each of the other tapeout subdirectories absent (the guarded includes). Record the as-landed contracts in design.md "As-landed scaffold contracts". **As landed (round 1, CORE):** no other tapeout change had landed the shell, so this change created it (`tapeout/{sources.cmake,codes.cpp,not_implemented.cpp}`, `hefesto/tapeout/not_implemented.hpp`, `HEFESTO_TAPEOUT_CODE` fragments) with `CORE-NOTIMPL-011`; the `tapeout/signoff/` skeleton with guarded `sources.cmake`/`codes.inc`, stub headers for every D3 subdirectory except `structure/` (STRUCT's), `signoff` registered with all nine subcommands answering `CORE-NOTIMPL-011`, the tapeout and signoff test shells, the guarded fuzz block, `docs/diagnostics/codes/tapeout.md` "Sign-off" and design.md "As-landed scaffold contracts". `check_core_includes.py` clean; the three-platform build is CI's.

## 3. MODEL: run model, profiles, freshness (R1; after 2.1)

- [x] 3.1 `model/` types and `profile/` (design D4): the interim `ChecklistProfile`, `ItemSpec`, `DeckSpec` with the program profile JSON field names (or, if the shuttle change's `profile.hpp` is already on main, `from_program_profile` over it instead), the three generic profiles as data in `assets/tapeout/signoff/profiles/` (Q-TAPEOUT-65), `load_profile` from JSON with schema validation, the reserved `-rd` names and the name/value rules (Q-TAPEOUT-61), the 4 MiB cap (Q-TAPEOUT-63). Verify "Checklist profiles" scenarios, "Reserved variable in a profile", a test per validation error, and the cap at and past 4 MiB. **As landed (round 1):** the shuttle header was not on main, so `profile/` holds the interim `ChecklistProfile` (JSON keys of the program profile plus the requested optional `manufacturing_grid_nm`, `informational`, `seal_ring`, `pin_template`, `cell_names`), `parse_profile`/`load_profile` (4 MiB cap checked before parsing, depth 64, codes 002-007), `validate`, and the three generic profiles embedded from `assets/tapeout/signoff/profiles/`. Tests: `tests/unit/tapeout/signoff/profile/profile_test.cpp` (30 validation cases, the cap at and past in both modes, "Reserved variable in a profile", "No program selected").
- [x] 3.2 `run/`: default order, profile reordering and dropping of optional items, the stop rule for items 1–3, `ready` evaluation, cancellation between items (`incomplete`), progress callbacks, the provider registry, and `run_signoff` driving fake item evaluators. Verify "Default check order" scenarios ("Continue after DRC failure", "Stop on missing top cell") with fake evaluators, and a cancel test. **As landed (round 1):** `run/order.hpp` (default table, `run_order` re-inserting dropped non-optional items, `is_stop_item`), `run/run.hpp` (`run_signoff` with evaluators keyed by item kind, stop rule, cancel between items to `incomplete`, progress, results written after every item, `evaluate_ready`), `run/providers.hpp` (`ProviderRegistry`). Tests: `run/run_test.cpp`.
- [x] 3.3 Run key and freshness (Q-TAPEOUT-53, -54): input SHA-256 over the file bytes, decompressed SHA-256 for `.gds.gz`, PDK pin, profile id and version; per-item fingerprints; `staleness`. Verify "Edit invalidates sign-off", "Compressed input", "New reference netlist", and that a Hefesto version change is shown but not stale. **As landed (round 1):** `compute_input_identity` (SHA-256 of the bytes, decompressed SHA-256 for gzip, codes 013/014), `make_run_key`, `layout_sha256`, `staleness`, `other_hefesto_version`; `Fingerprint` sorted and unique. Tests: "Edit invalidates sign-off", "Compressed input", "New reference netlist", the version test.
- [x] 3.4 `fuzz_signoff_profile` with a seed corpus of the generic profiles and the validation-error cases. Verify 10 minutes locally with no finding, and the target registered in `tests/fuzz/CMakeLists.txt`. **As landed (round 1):** `tests/fuzz/fuzz_signoff_profile.cpp` and `corpus/fuzz_signoff_profile/` (generic profiles and the error cases); the seeds replay as `fuzz-seeds.fuzz_signoff_profile`. No local libFuzzer toolchain (Apple clang): the 10-minute run is CI's.
- [x] 3.5 Coverage check for the MODEL requirements of D3. **As landed (round 1):** `check_requirement_coverage.py --capability tapeout-signoff-checklist --classes native` covers Checklist model, Default check order, Sign-off input identity and freshness, Checklist profiles, Sign-off run isolation and execution (order and cancel; the session is R2).

## 4. STRUCT: structural items on records (R1; after 2.1; golden replay after 6.3)

- [ ] 4.1 `ElementSink`, `scan_gds` (plain and gzip, the `gds-read` record limits) and `scan_oasis` (M6 codec), and the structure table with memoised top-cell bounding boxes (Q-TAPEOUT-58). Verify unit tests on hand-built GDS and OASIS byte streams (the `gdsgen`/`oasgen` helpers), equal tables for the same layout in `.gds`, `.gds.gz` and `.oas`, and a memory test showing no per-shape growth.
- [ ] 4.2 Items 1–3: top-cell rules, top name (literal, pattern, equals file stem), database unit and origin. Verify "Top-cell rules" ("Wrong top name for Tiny Tapeout") and "Stop on missing top cell" with real files.
- [ ] 4.3 Item 4 and the wafer.space slot function: die area in integer nm, the two boundary messages, the boundary-layer rectangle. Verify "Boundary and size" scenarios ("wafer.space half slot", "Shape outside tile") and all four slot sizes.
- [ ] 4.4 Item 5 (record parts): illegal characters, 32-character limit, duplicate STRNAME, case-only collisions of different content, the prefix rule with PDK library names exempt (read from the pinned PDK's `libs.ref`). Verify "Cell-name legality and uniqueness" scenarios ("Slash in subcell name", "Prefix rule").
- [ ] 4.5 Items 7 and 8, and the record-based fill and seal ring presence (Q-TAPEOUT-64): zero-area BOUNDARY/BOX, all-equal PATH points, off-grid vertices (grid from the profile or the D9 table stub until 8.2 lands), fill cell names, seal ring marker layer and cell list; the 100 000-offender cap. Verify "Degenerate path in vendor GDS", "Degenerate path seen on records", "Seal ring by marker layer", "wafer.space without seal ring", and the offender cap at and past 100 000.
- [ ] 4.6 `fuzz_signoff_gds_scan` and `fuzz_signoff_oasis_scan`, seeded from the golden inputs and the `gds-read` fuzz corpus. Verify 10 minutes locally with no finding.
- [ ] 4.7 Golden replay of TAPEOUT-SIGNOFF-01..07, -17 (structural parts), -20 (record parts) and -21 after 6.3. Verify `tools/golden` replay passes. Coverage check for the STRUCT requirements.

## 5. REPORT: run folder and reports (R1; after 3.1)

- [x] 5.1 `RunFolder` (run id, clash suffix, atomic writes) and `latest.json` (Q-TAPEOUT-55); `incomplete` runs. Verify unit tests with a fake clock and file system: id format, clash, atomic replace, an interrupted write leaving no partial file. **As landed (round 1):** `report/report.hpp` `make_run_id`, `is_valid_run_id` (64 characters), `RunFolder` (clash `-2`..`-999`, code 555), `write_file_atomic` (`<name>.tmp` + rename, the temporary removed on failure, code 550), `write_latest`/`read_latest` (complete runs only). Tests: `report/report_test.cpp` with `FixedClock`, `MemoryFileSystem` and a failing file system.
- [x] 5.2 `write_results_json`, `write_results_md`, `write_results_xml` (Q-TAPEOUT-66), and `read_results_json` with the 256 MiB cap. Verify "CI-friendly output" (structure only; exit codes in 14.2), "Deterministic reports", a JUnit schema check of `results.xml` in a Python test, each result's XML mapping, and the cap. **As landed (round 1):** `write_results_json` (schema 1, `ordered_json`, `timing` objects per run and item), `write_results_md`, `write_results_xml` (the Q-TAPEOUT-66 mapping; a covered waiver turns a failure into a passing case), `xml_escape`, `read_results_json`/`load_results_json` (256 MiB cap, code 552/553), `write_reports`. The JUnit schema check is `report/junit_check.py`, run by CTest `signoff_results_xml_junit` on the file the `[junit-fixture]` test writes.
- [x] 5.3 `fuzz_signoff_results`. Verify 10 minutes locally with no finding. Coverage check for "Sign-off reports" and "Run folders and report details". **As landed (round 1):** `tests/fuzz/fuzz_signoff_results.cpp` (results.json, latest.json) with `corpus/fuzz_signoff_results/`; the 10-minute run is CI's. Coverage: "Sign-off reports", "Run folders and report details", "Sign-off input safety and limits" (profile, results and run-id caps).

## 6. GOLDEN: cases and capture (R1; gate G1)

- [ ] 6.1 `tools/golden/authoring/signoff_cases.py` generating TAPEOUT-SIGNOFF-01..22 (design D12) with their inputs, `cmd.json` and case `README.md` (hand oracles derived in the README); replace the SO-01..SO-16 rows of `tests/golden/TAPEOUT/CASES.md` with the TAPEOUT-SIGNOFF rows and add -17..-22 (own rows only). Verify that the script regenerates the case directories with no diff (a test in `tools/golden/tests/`).
- [ ] 6.2 The `signoff-ref` capture step: pins for tt-support-tools, mpw_precheck and gf180mcu-precheck in `tools/golden/pins.toml` (CI-only, Apache-2.0), the step in `golden-capture.yml` that runs their check functions through KLayout 0.30.0 and the PDK decks for -07, -10, -11 and -19, and Magic for -09 and -12 (append-only edits). The comparator `tools/golden/compare/signoff_results.py` with self-tests. Verify `python3 -m compare --self-test` from `tools/golden` and a manual `golden-capture` run.
- [ ] 6.3 Capture all cases that have a tool reference, three times, and commit them. Verify the three captures are identical and every expected file is present; a case whose reference cannot run in the image gets a hand oracle and a note, reported in the round summary.

## 7. DESIGN: Sign-off board (R1; before 16)

- [ ] 7.1 `docs/design/mockups/Signoff.dc.html` with the forge components and the states of design D15; the conformance table in `docs/design/m13-tapeout-signoff-ui-conformance.md`; the mockups `README.md` and `canvas.json` rows. Verify the board renders, every state of D15 is drawn, and the conformance table lists each component. The design review sign-off is the user's.

## 8. LAYERS: XML, `.lyp`, layer item, export findings (R2; after 4.1)

- [ ] 8.1 `xml::PullReader` with the limits of Q-TAPEOUT-63 (no DTD, five predefined entities, numeric references, depth 64, UTF-8 validation). Verify unit tests per construct and per refusal, "Entity expansion in a report" (refusal code), and `fuzz_signoff_xml` 10 minutes with no finding.
- [ ] 8.2 `read_lyp` (16 MiB, 10 000 entries), the grid and `.lyp` path table (Q-TAPEOUT-60). Verify parsing of the sky130A, gf180mcuD and ihp-sg13g2 `.lyp` files of the pinned PDKs (skipped when `.cache/pdks` is absent), the missing-file `not-run` text, and `fuzz_signoff_lyp`.
- [ ] 8.3 Item 6: valid and forbidden pairs from the records. Verify "Unknown datatype" and TAPEOUT-SIGNOFF-04 replay.
- [ ] 8.4 Export-dependent findings (Q-TAPEOUT-59) with an `ExportRecord` the caller passes. Verify "Headless run of a foreign file", a same-session export test with a renamed cell, and a dropped-type test. Coverage check for "Layer-map sanity" and "Export-dependent findings".

## 9. ENGINE: sign-off session, Magic DRC, antenna (R2; after 3.2)

- [ ] 9.1 `SignoffSession` (Q-TAPEOUT-57): fresh `EditorState`, pinned technology, read-back of GDS (mask hints) and OASIS, unknown-layer messages collected. Verify "Open layout untouched" (the user session's cell, undo stack and DRC markers compared before and after) and a read-back test per format.
- [ ] 9.2 Magic DRC item and `format_magic_drc_report`. Verify "Clean sky130 tile", "Non-gating for wafer.space", cancellation inside `drc check`, and TAPEOUT-SIGNOFF-09 replay byte for byte (after 6.3).
- [ ] 9.3 Antenna item. Verify "Advisory antenna on gf180" and TAPEOUT-SIGNOFF-12 replay. Coverage check for "Magic DRC sign-off run", "Antenna check item" and the session part of "Sign-off run isolation and execution".

## 10. PROVIDERS: interfaces, fallbacks, LVS (R2; after 3.2, 9.1)

- [ ] 10.1 The provider interfaces of design D6, the fallbacks (density and EM/IR `not-run`, fill freshness `warning`, record-based fill and seal ring from 4.5), `register_builtin_providers`. Verify "Density provider missing", "wafer.space without seal ring", a fake provider test per interface, and that a registered provider replaces its fallback.
- [ ] 10.2 `LvsCommandProvider`: `lvs` in the sign-off session with the PDK setup file and the request's reference netlist, the JSON file read with the 256 MiB cap, unique-match classification; missing reference netlist → `not-run`. Verify "LVS mismatch" on committed JSON fixtures in the documented `lvs-reports` format, a missing-netlist test, and TAPEOUT-SIGNOFF-14 replay once M9 round 8's JSON writer is on main (otherwise an open item for INTEGRATION).
- [ ] 10.3 The record-based seal ring fallback uses the recognition rule of `tapeout-seal-ring` "Seal ring recognition" (Q-TAPEOUT-42), and a provider that wraps `tapeout::sealring::find_seal_ring` is added here if that function is on main (else INTEGRATION 18.1). Verify the recipe-cell and 167/5 cases, and `fuzz_signoff_provider_files` on the LVS JSON reader. Coverage check for "Density, fill and seal ring items", "LVS item" and "Results from other capabilities".

## 11. PINS (R2; after 9.1)

- [ ] 11.1 Pin item: template DEF and submitted LEF through `def read` and `lef read` in the sign-off session; GDS pin labels on the profile's pin layers. Verify the "Pin and power-pin checks" comparisons (missing, moved, extra, wrong layer) and TAPEOUT-SIGNOFF-08 replay.
- [ ] 11.2 Power-pin item: Verilog ports through `lvs/read/reader.hpp` (read-only), LEF `USE POWER`/`USE GROUND`; missing inputs per Q-TAPEOUT-69. Verify "Missing USE GROUND", the "required file not provided" failure, and the `not-applicable` case without a template. Coverage check.

## 12. WAIVE (R2; after 3.2, 5.2)

- [ ] 12.1 `WaiverStore` (Q-TAPEOUT-56): load, add, remove, atomic save, ids, sorting; caps (16 MiB, 100 000 entries, 4 096-byte reason). Verify round-trip tests, the caps, and `fuzz_signoff_waivers`.
- [ ] 12.2 Evaluation: marker match, item-level message hash, lapse, refusal for unwaivable items, waivers in every report. Verify "Unwaivable precheck item", "Marker moved by one grid unit", and TAPEOUT-SIGNOFF-15 replay. Coverage check for "Waivers" and "Waiver store".

## 13. KLAYOUT: invocation, import, attach (R2; after 8.1)

- [ ] 13.1 `ExternalToolRunner` interface, `build_deck_invocation` (Q-TAPEOUT-61), `klayout -v` recording, the per-run PDK root (D8), the item result rules for exit status, missing report, timeout and cancel. Verify with a fake runner: argv contents, reserved names, environment, each outcome's item result, and the "gf180 on iPad" scenario with the unsupported runner.
- [ ] 13.2 `read_lyrdb` and `classify` (Q-TAPEOUT-62, caps of Q-TAPEOUT-63): categories, cells, every value kind, µm to database units, informational categories. Verify "Imported deck report" with a captured `.lyrdb` (TAPEOUT-SIGNOFF-11 replay after 6.3), the caps, and `fuzz_signoff_lyrdb`.
- [ ] 13.3 Sidecars and `match_attached`. Verify "Foreign report with a different top cell", the sidecar-hash accept, the top-cell-and-size accept with its marking, and TAPEOUT-SIGNOFF-19 replay. Coverage check for "Position on KLayout DRC decks" and "KLayout deck invocation and report import".

## 14. CMD: command and headless mode (R2; after 3.2, 5.2, 12.1, 13.3)

- [ ] 14.1 The `signoff` command and every subcommand of Q-TAPEOUT-67, routed through `run_signoff`, the waiver store and the report reader; Tcl list results. Verify a test per subcommand and per argument error, and `fuzz_signoff_command`.
- [ ] 14.2 `hefesto-cli --signoff` (`src/cli/signoff_mode.cpp`, append-only lines in `options.cpp` and `app.cpp`) with exit codes 0–3. Verify "Unknown profile" (status 2, no run folder), a `ready` run (0), a not-ready run (1), a cancelled run (3), and TAPEOUT-SIGNOFF-16 replay. Coverage check for "Sign-off command and headless mode".

## 15. HOSTS: external tool runners (R3; after 13.1)

- [ ] 15.1 `src/cli/external_tool_runner_posix.cpp`: `posix_spawn` in a new process group, argv only, environment additions, log files with 1 MiB tails, timeout and cancel (`SIGTERM` then `SIGKILL` after 5 s). Verify on Linux and macOS with a test helper program that sleeps, forks a child, writes large output and exits with chosen codes: timeout, cancel (no child left), tails, exit codes.
- [ ] 15.2 `src/shell/desktop/src/signoff_tool_runner.cpp` on the same implementation (shared through a small host library if the CLI's file cannot be linked; recorded in the pull request). Verify the same tests through the desktop target, and an end-to-end deck run with a stub `klayout` script that writes a `.lyrdb`.

## 16. SHELL: view model, panel, markers (R3; after 7.1, 14.1)

- [ ] 16.1 `view/SignoffPanelModel` (toolkit-free): rows, chips, stale and banner state (Q-TAPEOUT-54, -68), marker list virtualisation, actions as `signoff` commands. Verify unit tests for each board state of D15.
- [ ] 16.2 The desktop panel, Window > Sign-off (append-only in `menu_bar_model.cpp`), the DRC panel's Sign-off row enabled to open it (named exception, that row only), progress and Cancel, details pane, waive and attach dialogs, run history, "Open report folder". Verify the desktop UI tests, the conformance table filled, and "Select an imported marker".
- [ ] 16.3 The marker overlay owned by the panel. Verify zoom-to-marker and highlight tests, and that the DRC overlay is unchanged. Coverage check for "Sign-off panel".

## 17. PERF (R3; after 4.1, 9.2, 13.2, 5.2)

- [ ] 17.1 `bench/signoff/{structure,drc,lyrdb,report,run}` and the `signoff-bench` job in `perf.yml` (append-only) with the targets of design D14; the panel benchmark. Verify each gate met with run ids on the x86_64 runner and the M3 Pro; a gate not met blocks the exit.

## 18. INTEGRATION: exit (R4)

- [ ] 18.1 Hook up the providers of whichever parallel changes have landed (`m13-tapeout-fill`, `m13-tapeout-sealring`); switch `profile/` to the shuttle change's profile model and retire the interim `ChecklistProfile` reader (Q-TAPEOUT-27, -65) if that model is on main, else record it as an M13-exit open item; confirm with the shuttle change that its `SignoffPort` adapter calls `run_signoff`; otherwise document the fallbacks in `docs/contributing/signoff.md`. Verify TAPEOUT-SIGNOFF-13 and -22 replay with the registered providers.
- [ ] 18.2 Settings keys `signoff.klayout_path`, `signoff.klayout_timeout_s` and the LVS reference-netlist key in the settings table; `THIRD_PARTY_NOTICES.md` line for the reference prechecks (format followed, no code copied); `docs/contributing/signoff.md` (how to run, how to attach a report, how providers register). Verify `check_third_party_notices.py` and the docs build.
- [ ] 18.3 The exit table of design D16: coverage, golden replay on three platforms, fuzz, caps, perf, headless CI, panel conformance, no `CORE-NOTIMPL-011` in `tapeout/signoff/`, `openspec validate --all --strict`, roadmap status and CHANGELOG. Verify each row with its evidence recorded in this file.
