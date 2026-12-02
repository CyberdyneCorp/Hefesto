# Tasks

How this plan runs:
- **Section 1 is done.** Every decision it cites was approved on 2026-12-02 under the user's standing rule of 2026-12-02. G0 passed at plan time.
- Rounds and gates follow design D1: R1 = sections 2–5 (and the R1 parts of 6, 7 and 12), R2 = sections 6–9, R3 = sections 10–12, R4 = section 13. Each task names what it waits for (`after …`).
- Each task ends with how it is verified.
- Workstreams edit only what design D3 assigns them. Shared-file needs go to INTEGRATION as open items; shared files get append-only edits in their own commits.
- Unit tests carry `[cap:tapeout-shuttle-packages][req:<exact requirement heading>]`. The last task of each workstream runs `scripts/check_requirement_coverage.py --capability tapeout-shuttle-packages` for its requirements.
- Every function stays at cognitive complexity 15 or below (25 for the YAML scanner's line switch), measured with the cognitive-complexity skill. Irreducible functions are flagged in the pull request.
- Unimplemented paths return `CORE-NOTIMPL-011` (design D3) until their workstream lands. No such path remains at exit.
- Golden expected outputs are captured only in CI (`golden-capture.yml`); program tools run only in the capture image.

## 1. DECIDE: decisions and spec (R0; gate G0)

- [x] 1.1 Re-read each program's public sources and record source, commit and date (proposal "Sources"). Verify: the table cites a commit or URL and the date 2026-12-02 for each program. **Done 2026-12-02.**
- [x] 1.2 Resolve Q-TAPEOUT-15 and add Q-TAPEOUT-18..31 with options and a recommendation, each approved under the standing rule with a `Resolution:` line. Verify `check_milestone_readiness.py --milestone M13` lists no `tapeout-shuttle-packages` entry. **Done 2026-12-02.**
- [x] 1.3 Amend `openspec/specs/tapeout-shuttle-packages/spec.md` (proposal "Spec changes"), set `skip_specs: true`, regenerate `docs/specs-index.md`. Verify `openspec validate --all --strict`. **Done 2026-12-02.**

## 2. SCAFFOLD (R1; after G0)

- [ ] 2.1 Fetch origin/main. If no other M13 change has created the `tapeout` area, create it by the protocol of design D3: `tapeout` appended to `HEFESTO_CORE_AREAS`; `src/core/src/tapeout/sources.cmake` including `fill`, `sealring`, `signoff`, `shuttle` subdirectories `if(EXISTS)`; `tapeout/codes.cpp` assembling `<sub>/codes.inc` with `__has_include`; the `tapeout` `CodeArea` row; `docs/diagnostics/codes/tapeout.md` with a section per change; `CORE-NOTIMPL-011` (or the next free number on origin/main, recorded in the commit). If the area exists, add nothing to the shared files. Verify the build on the three CI platforms with and without the other subdirectories present, and the codes docs check.
- [ ] 2.2 Module skeletons of design D3 under `tapeout/shuttle/` (`profile`, `profile/sources`, `meta/{yaml,tinytapeout,ihp}`, `package/{fs,views,archive,validate}`, `ports`, `cmd`) with `sources.cmake`, `codes.inc` and the area-contract headers; stubs answer `CORE-NOTIMPL-011`. Verify `scripts/check_core_includes.py` and a `[m13-shuttle-scaffold]` test that every header compiles alone.
- [ ] 2.3 Ports (design D4): `SignoffPort`, `SealRingPort`, `FillPort`, `ShuttlePorts`, `stub_ports()`, and the scripted test ports; `StubSignoffPort` reports every profile check `not-run` and `ready = false` (Q-TAPEOUT-25); the seal-ring and fill stubs report unavailable (Q-TAPEOUT-26). Merge to main early in R1 (gate G2) so the parallel changes can see them. Verify unit tests: the stub summary is never ready for any built-in profile.
- [ ] 2.4 The `shuttle` command registered (`cmd/all_commands.cpp`, one line) and `--shuttle` parsed by `hefesto-cli` (`src/cli/options.cpp`, append-only), both answering `CORE-NOTIMPL-011`. Verify a CLI test that `--shuttle x -o y` exits 2 with that code.

## 3. PROFILE (R1; after 2.2)

- [ ] 3.1 `ProgramProfile` model and `read_profile` over nlohmann_json with a SAX limit handler (Q-TAPEOUT-24): size, depth, array and string limits checked before a value is built; unknown keys kept. Verify "Program profile format" tests, one per limit, both `magic-compat` modes.
- [ ] 3.2 `validate_profile`: schema rules, manufacturable PDK through `pdk::Catalog`, package path rules (Q-TAPEOUT-24), unique ids and aliases, `top` rule forms. Verify TAPEOUT-SHUTTLE-01's inputs as unit tests (traversal path refused with the path named).
- [ ] 3.3 `diff_profiles` (slots, layers, checks, package entries, `requires`). Verify the "Profile update" scenario's summary.
- [ ] 3.4 Profile sources and registry (Q-TAPEOUT-22): built-in (embedded at configure time), project (`<project>/shuttle/profiles/*.json`, 64 files at most), highest version per id, aliases (`caravel-user-project` → `chipfoundry-caravel`), the source kept for display. Verify unit tests with a project profile overriding a built-in one.
- [ ] 3.5 Built-in profile data (design D5): the seven profiles with `verification` records from proposal "Sources"; the Tiny Tapeout tile tables and template names from tt-support-tools @ `9d13ff3e`; ChipFoundry checks from cf-precheck @ `fd84d3a6`; wafer.space slots and Run 3 notes; IHP Open-Silicon-MPW tree, info.json defaults and categories @ `18b9e30f`. Verify "Built-in program profiles" scenarios ("Tiny Tapeout tile size": 0 0 161.000 111.520 µm, met5 forbidden) and "Program sources and verification" ("Unverified IHP area").
- [ ] 3.6 Licence check of every program file to be bundled (tt-support-tools DEF templates, Open-Silicon-MPW `ip-categories.json` and TRL templates). Bundle only what the licence permits, with a `THIRD_PARTY_NOTICES.md` open item for INTEGRATION; otherwise the profile names the file and its source (design D2). Verify the list in the pull request with each licence.
- [ ] 3.7 `select_tt_template` (spec "Tiny Tapeout pin template selection"). Verify the "IHP digital tile" scenario and the four other combinations of TAPEOUT-SHUTTLE-03 as unit tests; the golden replay after G1.

## 4. META: `info.yaml` (R1; after 2.2)

- [ ] 4.1 YAML-subset scanner and node tree with source spans and comments (Q-TAPEOUT-23); anchors, aliases, tags, flow collections other than `[]`/`{}` and a second document rejected; limits of Q-TAPEOUT-24. Verify unit tests on the ttsky template `info.yaml` (a42e6662) and one test per rejected construct and limit.
- [ ] 4.2 Round-trip writer: unchanged input writes back byte-identical; edits rewrite only the edited spans; new keys appended with the mapping's indentation. Verify a property test (parse → write is identity on 200 generated subset documents) and the TAPEOUT-SHUTTLE-04 edit as a unit test.
- [ ] 4.3 `tt::InfoYaml` and `tt::validate` with tt-support-tools' messages: `tt_um_` prefix, GDS stem equals `top_module`, VAPWR without analog pins, every pinout key (analog keys when `analog_pins > 0`), `yaml_version: 6`, unknown keys preserved. Verify "Tiny Tapeout metadata" scenarios and TAPEOUT-SHUTTLE-05's inputs as unit tests.

## 5. GOLDEN (R1; gate G1)

- [x] 5.1 Capture-image stage with the program tools at their pins (design D13): tt-support-tools, cf-precheck and the golden Caravel root it needs, gf180mcu-precheck, Open-Silicon-MPW, ttsky-verilog-template; rows in `tools/golden/pins.toml` with licence and commit; the stage built only when a manifest asks (as the `magic-cairo` variant). Verify a manual `golden-capture` run that prints each tool's version. **As landed (R1, 2026-12-02):** `[program_tools.*]` in `tools/golden/pins.toml` (tt-support-tools `9d13ff3e3e62…`, cf-precheck `fd84d3a6ed66…` v1.3.9, golden Caravel root chipfoundry/caravel `01fb61d4397c…` as a blob-less sparse checkout, gf180mcu-precheck `9b4e7dab6af0…`, Open-Silicon-MPW `18b9e30fcc6d…`, ttsky-verilog-template `a42e6662fab3…`; all Apache-2.0) and the `WITH_PROGRAM_TOOLS` stage at the end of the capture Containerfile (the default image skips it; `python3-yaml` from the APT snapshot). The prechecks' own Python requirements are R2 (Q-TAPEOUT-71). Runs 46924821269, 46924834175 and 46924850790 print every tool's commit and version in the job summary.
- [x] 5.2 `tools/golden/authoring/shuttle_cases.py`: the inputs of TAPEOUT-SHUTTLE-01..16; the TAPEOUT-SHUTTLE rows in `tests/golden/TAPEOUT/CASES.md` replacing PKG-01..08 (only those rows). Verify that the script regenerates the case directories with no diff. **As landed (R1, 2026-12-02):** `tools/golden/authoring/shuttle_cases.py` (with `shuttle_layouts.py`) writes TAPEOUT-SHUTTLE-01..16 with a `shuttle.toml` manifest (no `case.toml`: the references are program tools) and replaced only the PKG-01..08 rows of `CASES.md`; `--check` is clean on re-run (unit test `tools/golden/tests/test_shuttle_golden.py`). Hand oracles in `expected/hand/` (01, 04, 07 port list, 10, 12, 16).
- [x] 5.3 Comparator `package_tree` and normalised program-verdict JSON (design D13), registered in `tools/golden/compare/`, with self-tests on hand-made pairs (missing, extra, changed path). Verify `--self-test`. **As landed (R1, 2026-12-02):** `tools/golden/compare/package_tree.py` registers `package-tree` (pairwise: missing, extra and changed paths; `compare_trees` delegates paths to a text comparator) and `program-verdicts`; `python3 -I tools/golden/compare/package_tree.py --self-test` passes 11/11.
- [x] 5.4 The `shuttle-validate` step of `golden-capture.yml`: runs each program tool on an exported package directory named by the case and stores its normalised verdicts. Verify a dry run on a hand-assembled Tiny Tapeout package. **As landed (R1, 2026-12-02):** job `shuttle-validate` of `golden-capture.yml` (dispatch input `shuttle-validate`) and driver `tools/golden/shuttle_validate.py` (`capture`, `validate`, `versions`). Dry run of `validate --program tinytapeout` on the hand-assembled package of TAPEOUT-SHUTTLE-14: loader pass, template selection pass, `precheck.py` not-run (its Python modules are R2, Q-TAPEOUT-71).
- [x] 5.5 Capture the cases whose oracle is a program tool, Magic or coreutils (02, 03, 04, 05, 06 Magic parts, 13 generator tree, 14). The cases that need a Hefesto package (06 precheck, 07–12, 15) are captured after section 8 lands (task 8.6). Verify three identical capture runs. **As landed (R1, 2026-12-02):** captured in CI only, three runs on `3e6b9e2e` (46924821269, 46924834175, 46924850790), identical byte for byte except the GDS modification dates (equal under `gds-mod-dates`): 02 (Magic `def read` of the template's statements through DIEAREA: 16100 × 11152 and 33488 × 22576 at 10 nm; `tech_data.py` and `tile_sizes.yaml`), 03, 04, 05, 06 (Magic GDS and LEF), 13 (`gen_structure.py` tree and `doc/info.json`) and 14 (`sha256sum` of the hand-assembled package; re-captured over Hefesto's 06 package in 8.6). 06 precheck, 07–12, 15 and 16 are pending R2 (task 8.6).

## 6. PACKAGE: writing (R2; after 3)

- [ ] 6.1 `expand_paths` with `{top}`, `{pdk}`, `{slot}` and the path rules. Verify unit tests including every rejected form.
- [ ] 6.2 `inspect_target` and `AtomicPackageWriter` (Q-TAPEOUT-30): empty, template clone, previous Hefesto export, refused; temporary names and rename; manifest last; `lstat` on every component, no write through a symbolic link; earlier-manifest files kept and reported. Verify unit tests on a temporary tree, including a symbolic-link component, an interrupted write (no manifest, no temporary file left) and the "Export into template clone" scenario.
- [ ] 6.3 `MANIFEST.sha256` (sorted, `sha256sum` format) and the deterministic `.zip` writer (Q-TAPEOUT-28) with the 65 535-entry and 4 GiB limits. Verify unit tests: byte-identical archives from two runs, extraction by the unit-test unzip helper equals the folder, each limit refused.

## 7. PACKAGE: assembly and views (R2; after 2.3 and 6.1)

- [ ] 7.1 Final assembly in a scratch hierarchy through the ports (Q-TAPEOUT-26): seal ring, fill, wafer.space identification cells exactly once; existing-cell acceptance through `seal_ring_cell` and `fill_cell`; `-draft`. Verify "Missing CoB marker" and one test per port state.
- [ ] 7.2 GDS (`gds.gz`) and OASIS output with database unit 0.001 µm, vendor cells verbatim, read back and hashed. Verify unit tests comparing the read-back structure with the scratch hierarchy.
- [ ] 7.3 LEF abstract with pin layers and `USE POWER`/`USE GROUND`; DEF and `.mag` copies where listed. Verify unit tests; TAPEOUT-SHUTTLE-06 LEF replay after G1.
- [ ] 7.4 Verilog black box (Q-TAPEOUT-29) and the gate-level power-pin check (LVS Verilog reader, read only). Verify the "Black-box Verilog" scenario, a bus with a missing bit, a port without `class`, and TAPEOUT-SHUTTLE-10's input.

## 8. PACKAGE and META: validation, IHP, summary (R2; after 4, 6, 7)

- [ ] 8.1 `ihp::InfoJson` merge and validation (Q-TAPEOUT-31): name rule with the category table, injected random source, `pdk_version` from the pin, TRL template, `release` paths. Verify the "Top cell mismatch" scenario and a merge test against the `gen_structure.py` defaults.
- [ ] 8.2 `validate_package` (design D8) for the four programs. Verify unit tests, one per rule.
- [ ] 8.3 Mapping of profile checks to `SignoffPort` items with program names and order; `external` items with their links. Verify the "Same names as the program" scenario through the scripted port.
- [ ] 8.4 `build_readiness` (spec "Submission readiness summary", "Program sources and verification"): blocking items, unverified facts, external steps, exit status. Verify the "Not ready summary" scenario and the stub-port case.
- [ ] 8.5 `export_package` as a cancellable job with progress. Verify a cancelled export leaves no manifest and no temporary file; coverage for PACKAGE's requirements.
- [ ] 8.6 Capture the Hefesto-package cases (06 precheck, 07–12, 15) through `shuttle-validate` (after 5.4 and 9.1). Verify three identical runs; replay of TAPEOUT-SHUTTLE-01..16 on the three CI platforms.

## 9. CMD (R2; after 8.5)

- [ ] 9.1 `shuttle profiles | export | validate | metadata` with structured results (Tcl dict, JSON diagnostics). Verify one test per subcommand and the argument errors.
- [ ] 9.2 `hefesto-cli --shuttle` with exit statuses 0/1/2. Verify the "Headless export in CI" scenario.
- [ ] 9.3 Fuzz targets `fuzz_shuttle_profile`, `fuzz_shuttle_info_yaml` (R1 parts may land with 3.1 and 4.1), `fuzz_shuttle_ihp_info_json`, `fuzz_shuttle_manifest`, `fuzz_shuttle_paths` with seed corpora, registered in `tests/fuzz/CMakeLists.txt`. Verify 10 minutes each with no crash, leak or timeout locally, then the nightly job.

## 10. DESIGN and SHELL (DESIGN in R1, SHELL in R3)

- [ ] 10.1 (DESIGN, R1) `docs/design/mockups/ShuttleExport.dc.html` with the forge components: the five steps in both themes, the error states (VAPWR, top mismatch, refused folder, symbolic link), the ready and not-ready summaries, the File menu entry, an iPadOS note; `docs/design/m13-tapeout-shuttle-ui-conformance.md`; rows in `docs/design/mockups/README.md` and `canvas.json`. Verify the design review on the round pull request (the user's design sign-off is a personal item).
- [ ] 10.2 (SHELL, R3; after 9.1 and 10.1) Wizard view models (program list, design, metadata form, checks table, export) issuing `shuttle` commands; headless tests of every step's state and the disabled Next on error. Verify the "Metadata error blocks the last step" scenario and the ≤ 100 ms step change.
- [ ] 10.3 (SHELL, R3) Views on Raven following the board, File > "Export for Shuttle…" in `menu_bar_model.cpp`, console echo, Reveal in folder, Copy summary. Verify the conformance table rows and a screenshot set in the pull request.

## 11. Ports to the parallel changes and catalog (R3)

- [ ] 11.1 (INTEGRATION) For each of `m13-tapeout-signoff`, `-sealring`, `-fill` whose API is on main: an adapter in `tapeout/shuttle/ports/` mapping it to the port, with unit tests through the real implementation on a small input. Otherwise record the stub in the exit table. If the checklist landed an interim profile type, map it and record its retirement (Q-TAPEOUT-27).
- [ ] 11.2 (PROFILE) `CatalogProfileSource` if the PDK catalog has a `programs` index (additive optional field); otherwise record it as a later item. Verify a signed-catalog fixture with a newer profile version.
- [ ] 11.3 (INTEGRATION) Weekly `shuttle-drift` workflow (Q-TAPEOUT-21): reads tt-support-tools, cf-precheck, gf180mcu-precheck and Open-Silicon-MPW at their heads and reports changes to tile tables, template names, check lists, `yaml_version`, info.json keys and categories. Informative. Verify one manual run.

## 12. PERF (R3)

- [ ] 12.1 `bench/shuttle/` workloads and the `shuttle-bench` job of `perf.yml` (design D15); the ADDED "Shuttle export throughput" requirement of `hefesto-performance` (append-only). Verify a dispatch run within the targets and the baselines recorded.

## 13. INTEGRATION: exit (R4)

- [ ] 13.1 Re-verify every built-in profile against its sources within 14 days before exit; bump profile versions where a fact changed; update the `verification` records. Verify the drift report and the profile diff.
- [ ] 13.2 `THIRD_PARTY_NOTICES.md` rows for bundled program data; `check_third_party_notices.py`.
- [ ] 13.3 User guide page "Exporting for a shuttle" (per program: what the package holds, the external steps); `docs/roadmap.md` M13 status line, `CHANGELOG.md`, `README.md` feature line.
- [ ] 13.4 Exit table of design D16 filled with run ids; `CORE-NOTIMPL-011` absent from `tapeout/shuttle/`; `openspec validate --all --strict`; `check_milestone_readiness.py --milestone M13`.
