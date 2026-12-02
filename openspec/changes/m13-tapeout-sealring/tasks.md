# Tasks

How this plan runs:
- **Section 1 is done.** Every decision it cites was approved on 2026-12-02 under the user's standing rule (follow the recommendation); G0 passed the same day.
- Gates and rounds follow design D1: G1-SKY (Magic captures) unlocks the sky130 and IHP golden replays; G1-KL (KLayout pins and captures, the `Verified` lines) unlocks the gf180mcu generator and the IHP default-ring choice. Each section names its round and what it waits for (`after …`).
- Each task ends with how it is verified.
- Workstreams edit only what design D3 assigns them; shared files only as D1 allows (append-only, one commit each).
- Unit tests carry `[cap:tapeout-seal-ring][req:<exact requirement heading>]`. Rows resolved "in both modes" get one test per `magic-compat` mode.
- The last task of each workstream runs `scripts/check_requirement_coverage.py --capability tapeout-seal-ring` and lists what is still uncovered.
- Every function stays at cognitive complexity 15 or below in the core and 8–12 in the view models, measured with the cognitive-complexity skill; irreducible functions are flagged in the pull request.
- Golden expected outputs are captured in CI only (`golden-capture.yml`). Magic and KLayout never run on a developer machine for this change.

## 1. DECIDE: decisions (R0; gate G0)

- [x] 1.1 Resolve Q-TAPEOUT-11, -12, -13 and raise and resolve every behaviour the spec left undecided (Q-TAPEOUT-32 to -43), each with options and a recommendation, recorded as approved under the standing rule of 2026-12-02. Verify `check_milestone_readiness.py --milestone M13` lists no `tapeout-seal-ring` entry. **As landed (2026-12-02):** 15 rows carry `Status: approved 2026-12-02` and a `Resolution:` line; Q-TAPEOUT-13 and -33 are conditional rules settled by task 2.6, Q-TAPEOUT-37 needs its `Verified` line from task 2.1.
- [x] 1.2 Amend `openspec/specs/tapeout-seal-ring/spec.md` (design "Spec changes"), set `skip_specs: true`, regenerate `docs/specs-index.md`. Verify `openspec validate --all --strict`. **As landed (2026-12-02):** 4 requirements modified, 7 added (16 in total).
- [x] 1.3 Check the `(open_pdks ref:)`, `(IHP ref:)` traces against the pinned trees. **As landed:** the IHP traces were checked against the pinned `5e6d592e` install (`sealring_side.tcl`, `sealring_corner.tcl`, `generate_seal.py`); the open_pdks traces are re-checked by task 2.2 against `c6df28c1` while authoring.

## 2. GOLDEN: pins, authoring, captures, validation (R1–R2; gates G1-SKY, G1-KL)

- [x] 2.1 (R1) Pin the KLayout references: locate the gf180mcu seal ring script LibreLane `8494d4fe` `KLayout.SealRing` runs for gf180mcuD and the PDK version gf180mcu-project-template `d99f6e1b` pins; add data sets `gf180mcu-sealring` (that script and its cell library, the gf180mcu KLayout DRC deck) and `ihp-sealring` (`libs.tech/klayout/python/sg13g2_pycell_lib`, `ihp-sg13g2.drc`) to `scripts/fetch_pdk.py` with tree digests; pins in `tools/golden/pins.toml`; the Q-TAPEOUT-37 `Verified` line (path, commit, SHA-256); `docs/contributing/sealring-references.md` explaining each reference and how to re-run it. Verify `fetch_pdk.py --cache-info` and a fetch with matching digests in CI. **As landed (2026-12-02):** the script is gf180mcu_fd_pr `5e4be872` `cells/klayout/scripts/sealring.py` (SHA-256 `84cfcb8e…`), installed at the template's PDK version `792ef670` (ciel `gf180mcu-792ef670`) and run by `KLayout.SealRing` `run_generic`; sets `gf180mcu-sealring` (17 MB) and `ihp-sealring` (105 MB with the decks' `testing/` data) under `.cache/pdks/sealring`; pins `[references.gf180mcu-sealring]`, `[references.ihp-sealring-pcell]`; golden-capture.yml fetches and verifies both (`FETCH_SEALRING_SETS`), digests matched in run 46914302611. `sky130A_mr.drc` (mpw_precheck `0941bdc1`, installed by open_pdks) is in no data set yet.
- [x] 2.2 (R1) `tools/golden/authoring/tapeout_seal_cases.py` writing TAPEOUT-SEAL-01..18 (design D14): case manifests with `capability`/`requirements`, the Magic and KLayout scripts, the sealed test chips of SEAL-05, -13, -16, -17, -18; the SEAL rows of `tests/golden/TAPEOUT/CASES.md` renamed and extended; re-check the open_pdks traces of the spec against `c6df28c1`. Verify a regenerate-with-no-diff test in `tools/golden/tests/`. **As landed (2026-12-02):** the KLayout cases (07, 08, 14, 16, 18) are `capture_blocked` until `goldenlib/external.py` stages the new sets (and, for gf180mcu, the image's KLayout Python has `click`); SEAL-09 is hand-derived; SEAL-03 adds 1000.0075 (1000.0049 does not reach Q-TAPEOUT-12's mismatch). Test `tools/golden/tests/test_tapeout_seal_cases.py`. Trace mismatches against `c6df28c1` went to the spec owner (dimensions cite 125-145, but `qwidth` and `nslots` are at 159-160 and 184-188; placement cites 336-338, the message is at 343-345).
- [x] 2.3 (R1) Register the comparators each case uses (`stream_geometry`, `stream_hierarchy`, `mag_backup`, `drc_console`) with date records ignored, and add a ring-continuity checker for SEAL-10 (`tools/golden/compare/ring_closed.py`: the merged ring shapes on the metal layers form one closed annulus). Verify `cd tools/golden && python3 -m compare --self-test` and unit tests on hand-made rings (closed, gap, overlap). **As landed (2026-12-02):** no comparator needed a new option (the `gds-dates` mask already blanks BGNLIB/BGNSTR); `ring-closed` and `ring-closed:<L/D>,...` registered in `compare/__init__.py`; `tools/golden/tests/test_ring_closed.py` (closed, gap, overlap, corner touch, several components, self-intersection).
- [x] 2.4 (R1, after 2.2–2.3) Capture the Magic cases TAPEOUT-SEAL-01..06, -09..13, -15 in `golden-capture.yml`; three identical runs. **Gate G1-SKY.** Verify every expected file is present and the verify runs match. **As landed (2026-12-02):** runs 46914302611 (committed), 46919627609 and 46919635295 agree on every output under its comparator and masks; SEAL-09 is hand-derived (never captured). SEAL-10 shows Q-TAPEOUT-33's gap (two components 10.8 µm apart on every metal, extent 206440 × 208600 units); SEAL-15 writes `tech sky130A` in the sky130B abstract.
- [ ] 2.5 (R2, after 2.1) Capture the KLayout cases TAPEOUT-SEAL-07, -08, -16 (and SEAL-17, -18 Magic DRC on reference-sealed chips) in the capture image (KLayout 0.30.0, `klayout -b`); three identical runs. Verify as 2.4.
- [ ] 2.6 (R2, after 2.4–2.5) Record the `Verified` lines: Q-TAPEOUT-13 (SEAL-07 XOR of the Magic assembly against the PCell, per layer, both dies) and Q-TAPEOUT-33 (SEAL-10 continuity and extent), with run ids; add the `TAPEOUT-SEAL` block to `tests/golden/deviations.toml` (SEAL-03, -04, -11, and -10 if Q-TAPEOUT-33 resolved to fix). **Gate G1-KL** (with 2.1, 2.5). An outcome no approved branch covers goes back to the user before IHP task 6.4. Verify the lines and the deviation entries.
- [ ] 2.7 (R2) The CI-only `sealring-validate` mode (`tools/golden/sealring_validate.py`, a `golden-capture.yml` step, design D12): the PDKs' KLayout DRC decks on reference and Hefesto rings, failing when Hefesto's `.lyrdb` names a rule the reference's does not. Verify on the captured reference rings alone (passes trivially) and on a deliberately broken ring (fails), in tests under `tools/golden/tests/`.

## 3. SCAFFOLD (R1; after G0)

- [ ] 3.1 The `tapeout` area under the shared protocol (design D3, `m13-tapeout-shuttle` D3): fetch origin/main first; if no tapeout change has merged its scaffold, create `tapeout` in `HEFESTO_CORE_AREAS`, `src/core/src/tapeout/sources.cmake` (`if(EXISTS)` includes for `fill`, `sealring`, `signoff`, `shuttle`), `tapeout/codes.cpp` (`__has_include` of the four `codes.inc`), the `CodeArea{"tapeout","TAPEOUT",…}` row, `docs/diagnostics/codes/tapeout.md`, and the shared not-implemented code (`CORE-NOTIMPL-011` if still free; the number recorded in the commit); otherwise add only the `sealring` section of `tapeout.md`. Verify the build on the three CI platforms and `check_core_includes.py`.
- [ ] 3.2 Module skeletons `tapeout/sealring/{recipe,sky130,ihp,gf180,place,cmd}/` with their `sources.cmake`, `codes.inc` (the `TAPEOUT-SEALRING-*` codes of design D9 with their texts) and the area-contract headers; `tests/unit/tapeout/sealring/` registered in `tests/unit/CMakeLists.txt`. Verify the codes-docs test and a `[m13-tapeout-sealring-scaffold]` test that every header compiles alone.

## 4. RECIPE: registry, validation, limits (R1; after 3)

- [ ] 4.1 `Decimal` parsing and the recipes of "Seal ring recipe registry" for sky130A/B, ihp-sg13g2 and gf180mcuA–D, chosen by technology name. Verify the registry scenarios and `parse_decimal` unit tests (6 fractional digits, 32 characters, non-finite and exponent forms rejected).
- [ ] 4.2 `validate`: positivity, grid snapping to the nearest larger on-grid size, minimum sizes (sky130 38 µm chip width; IHP `iwidth − 7000 > 0` and two corner spans), `-exact` and the `TAPEOUT-SEALRING-004` warning, the D13 limits (`TAPEOUT-SEALRING-040`), one test per `magic-compat` mode for each "both modes" rule. Verify the "Seal ring input validation" and "Seal ring input limits" scenarios.
- [ ] 4.3 `ProgramSealPolicy` and `program_seal_policy` (design D11: default until the shuttle's `profile.hpp` is on main, then derived from `requires.seal_ring` and the slot) and `TAPEOUT-SEALRING-030`; `preview` returning outer/inner rectangles, corner outlines and slot pitch for each recipe, with a cancel token. Verify the "Seal ring disabled for Tiny Tapeout" scenario with a test-built policy, and preview geometry against the D5–D7 formulas. Run the coverage script for this section's requirements.

## 5. SKY: sky130 generator (R1; unit tests after 4, golden replay after G1-SKY)

- [ ] 5.1 `sky130_dims` with half-even `round` and `trunc` (Q-TAPEOUT-12, replicate); the rounding table test (10 000 decimals, table generated by a committed Python script) on the three platforms. Verify the "1 mm square chip" and "Outer dimensions" scenarios.
- [ ] 5.2 Template reading from `<variant>/libs.tech/magic/seal_ring_generator/` with the size caps and `TAPEOUT-SEALRING-010`; token substitution and slot-array rewriting in memory; loading `sky130seal_ring.tech` as a private technology. Verify substitution unit tests on the real templates (skipped with a note when `.cache/pdks` is absent) and on synthetic ones.
- [ ] 5.3 `advSeal_6um_gen` with its six instances, its GDS through `gds write`, the abstract view and `seal_ring_corner_abstract.mag` through the cell save path; the no-overwrite check before any write (`TAPEOUT-SEALRING-020`). Verify the "Mirrored corners" and "Existing output without force" scenarios and the "iPad generation" scenario as a three-platform byte comparison of the GDS without dates; TAPEOUT-SEAL-01..04 and -15 replay (after G1-SKY). Run the coverage script.

## 6. IHP: IHP generator (R2; after 4 and G1-SKY; 6.4 after G1-KL)

- [ ] 6.1 `tools/golden/gen_ihp_sealring_table.py` and the committed `corner_table.inc` (219 rectangles, script digests); native `sealring_side<suffix>` and `sealring_corner`. Verify the "Default side cell" and "Custom side length" scenarios and TAPEOUT-SEAL-06 replay.
- [ ] 6.2 Version key and Tcl fallback (Q-TAPEOUT-36): digest check, sourcing the PDK scripts under the trust rules, `TAPEOUT-SEALRING-011` in curated-pack mode; the CI sweep native vs Tcl (design D6). Verify the "Other IHP version on iPadOS" scenario and the sweep test.
- [ ] 6.3 The `generate_seal.py` assembly (Q-TAPEOUT-32): separation, side lengths, numeric square test (Q-TAPEOUT-34, both modes), the eight instances, the square-height branch point per Q-TAPEOUT-33's `Verified` line (both values unit-tested). Verify the "Non-square IHP frame" and "Square frame typed two ways" scenarios and TAPEOUT-SEAL-10..12 replay with their documented deviations.
- [ ] 6.4 (conditional, after 2.6) Only if Q-TAPEOUT-13's `Verified` line says the PCell differs: the PCell geometry (`ihp/pcell_geometry.cpp`, from IHP's Apache-2.0 `sealring_code.py`) as the default ring and `-magic` for the assembly. Verify TAPEOUT-SEAL-07 against the chosen reference with zero XOR. Otherwise mark this task not needed, with the line's run id. Run the coverage script.

## 7. GF: gf180mcu generator (R2; after G1-KL)

- [ ] 7.1 Port the pinned reference (design D7) to `gf180/`: inputs, ring width from the recipe or the policy, every layer including `GUARD_RING_MK` 167/5, the GDS-backed fallback for unmapped layers if needed. Verify the "wafer.space 1x1 die" scenario and TAPEOUT-SEAL-08 zero XOR on every die size. Run the coverage script.

## 8. WRAP: placement and recognition (R2; after 5.3, 6.3, 7.1)

- [ ] 8.1 `seal_into` (no undo; the shuttle adapter's target, design D11) and `wrap_chip` on it for every recipe (Q-TAPEOUT-38): boundary from `FIXED_BBOX` or the bounding box, `<top>_sealed`, inner offsets, `TAPEOUT-SEALRING-021`, one undo group. Verify the "Wrap chip", "Wrap a wafer.space chip" and "Undo a wrap" scenarios, TAPEOUT-SEAL-05 and -16 replay.
- [ ] 8.2 `find_seal_ring` (Q-TAPEOUT-42) and the no-auto-waive test (a violation under a ring is reported). Verify the "Ring from the reference script" scenario on the SEAL-01 reference output and on Hefesto's, plus gf180mcu marker-only and no-ring cases. Run the coverage script.

## 9. CMD: the `sealring` command (R1 for sky130, R2 for all recipes; after 4)

- [ ] 9.1 (R1) `sealring recipes|generate|wrap|find` registered through `cmd/all_commands.cpp`; Tcl results and coded errors of design D9; progress and interrupt (an interrupt writes nothing); IHP and gf180mcu answer the shared not-implemented code (task 3.1) until 6.3 and 7.1 land. Verify the "Generate from a script" scenario from a `hefesto-cli` script and console tests for each error.
- [ ] 9.2 (R2) All recipes wired; "IHP output exists" scenario; `-separation`, `-outer`, `-exact`, `-magic` per recipe. Verify the scenarios and a `hefesto-cli` round trip per recipe. Run the coverage script.

## 10. DESIGN: board (R1)

- [ ] 10.1 `docs/design/mockups/SealRing.dc.html` with the forge components and the design-system tokens, covering the D10 states (sky130 valid with preview; IHP non-square; gf180mcu wafer.space; invalid size with the nearest valid size; outputs exist with "Replace?"; program supplies its ring; running with Cancel; console echo; the Tapeout menu; iPadOS note); its `README.md` and `canvas.json` rows; `docs/design/m13-tapeout-sealring-ui-conformance.md` with the conformance table and an empty sign-off section. Verify the board renders and every "Seal Ring dialog" clause maps to a state. Design review sign-off is the user's.

## 11. SHELL: dialog, preview, menu (R3; after 9.2 and 10.1)

- [ ] 11.1 `sealring_dialog_model.cpp`: fields, inline validation, nearest valid size, enabled state, the command lines it issues, the program-policy state, "Replace?" flow. Verify `tests/unit/shell/sealring_dialog_test.cpp` (both Tiny Tapeout and normal policies, every field error).
- [ ] 11.2 `sealring_dialog.cpp`: Raven widgets per the board, the preview canvas fed by `preview` on the worker host with cancel-on-edit, job progress and Cancel; "Tapeout > Seal Ring…" in `menu_bar_model.cpp` (menu created if absent). Verify the "Preview follows the size" and "Tiny Tapeout program" scenarios through the view model, the conformance table filled with screenshots from the macOS build, and the D16 preview timing. Run the coverage script.

## 12. CLEAN: DRC cleanliness (R3; after 5.3, 6.3, 7.1, 2.5, 2.7)

- [ ] 12.1 TAPEOUT-SEAL-13, -17, -18 replay: Hefesto's DRC of the chips sealed by its own generator prints Magic's output for the reference-sealed chips. Verify the replays.
- [ ] 12.2 `sealring-validate` on Hefesto's rings for the three PDKs (TAPEOUT-SEAL-14). Verify the run id. Run the coverage script for "Seal ring DRC cleanliness".

## 13. FUZZ: fuzz targets (R3; after 5.2, 6.2, 9.2)

- [ ] 13.1 `fuzz_sealring_command`, `fuzz_sealring_sky130_templates`, `fuzz_sealring_ihp_scripts` (design D15) with seed corpora; registered in `tests/fuzz/CMakeLists.txt`. Verify seed replays locally and a 10-minute nightly run with no crash, leak or timeout.

## 14. PERF: benchmarks (R3; after 9.2)

- [ ] 14.1 `bench/sealring/` and the `perf.yml` job: the D16 workloads, Magic's callgrind count for the sky130 reference's `generate_gds.tcl` on the same templates, wall times and peak memory. Verify a `perf.yml` dispatch with every gate met; record the baselines.

## 15. INTEGRATION: exit (R4)

- [ ] 15.1 No path of this change still answers the shared not-implemented code (its retirement is the last tapeout change's exit task); `place::seal_into` is on main for the shuttle's `SealRingPort` adapter; `THIRD_PARTY_NOTICES.md` rows (IHP ported data, gf180mcu ported logic) and `check_third_party_notices.py`; `docs/roadmap.md` M13 status sentence, `CHANGELOG.md`, `README.md` (one line each).
- [ ] 15.2 Exit check against design D17: every row with its evidence (run ids, reports) recorded here; `check_milestone_readiness.py --milestone M13`, `openspec validate --all --strict`, `check_requirement_coverage.py --capability tapeout-seal-ring` (16 of 16). A row not met blocks the exit.
