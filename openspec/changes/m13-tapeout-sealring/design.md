# Design: M13 seal ring generation (tapeout-seal-ring)

> Drafted 2026-12-02 against origin/main 4a3c709a. **Every decision this design cites was approved on 2026-12-02 with the recommended option** under the user's standing rule of 2026-12-02 (section "Decisions this design depends on"); gate G0 passed the same day (tasks section 1).

## Context

See proposal.md for the motivation and the current state of the code. The conventions of M0–M10 hold:
- SPDX headers.
- Catch2 tags `[cap:tapeout-seal-ring][req:<exact requirement heading>]`.
- Per-area diagnostic tables `AREA-TOPIC-NNN` in `docs/diagnostics/codes/<area>.md`.
- Cognitive complexity at most 15 per function in the core and 8–12 in the shell view models, measured with the cognitive-complexity skill; irreducible functions are flagged in the pull request.
- No UI, GPU, Raven or process headers in the core (`scripts/check_core_includes.py`).
- Golden expected outputs are captured only in CI (`golden-capture.yml`), never on a developer machine.
- Crashes, undefined behaviour and hangs are fixed in both `magic-compat` modes.

What is particular to this change:

1. **Three generators with three kinds of reference.** sky130 is a Python script that rewrites `.mag` templates and runs Magic; IHP is two Magic Tcl cell scripts plus a Python assembly script, with a KLayout PCell as the flow's ring; gf180mcu is a KLayout Python generator. Each gets the reference the spec names, captured in CI (D14).
2. **Exact where Magic produced the output.** sky130 and the IHP cells are `exact`: the `.mag` text and the GDS must match what Magic writes from the reference scripts. gf180mcu is `native` with a geometric (XOR) equality.
3. **The spec had a gap the pin fills.** IHP `5e6d592e` ships `generate_seal.py`, which assembles the ring; the spec said it did not. The plan follows the PDK script (Q-TAPEOUT-32) and verifies two of its behaviours in the capture (Q-TAPEOUT-33, -34).
4. **Four parallel tapeout changes.** None of fill, sign-off or shuttle exists in code yet, and all four create things under a new `tapeout` area. D3 fixes who creates what, and D11 fixes the seams.

Reference sources (read-only, never executed by Hefesto): open_pdks `c6df28c1` (data from its stand-in `5740c4a8`, byte-identical in `libs.tech/magic`, `scripts/fetch_pdk.py`), IHP-Open-PDK `5e6d592e`, LibreLane `8494d4fe`, wafer.space gf180mcu-precheck `9b4e7dab` and gf180mcu-project-template `d99f6e1b`. All are Apache-2.0.

## Goals / Non-Goals

**Goals:**
- Every requirement of `tapeout-seal-ring` (16 after the G0 amendments: 4 exact, 3 behavioral, 8 native, 1 informative), each with a requirement-tagged test or golden case.
- TAPEOUT-SEAL golden cases replaying on Linux x86_64, Linux aarch64 and macOS arm64, with only documented deviations.
- Generation in-process on every platform, iPadOS included (view model only in this change).
- One command layer (`sealring`) behind the console, Tcl, `hefesto-cli` and the dialog.
- A recognition query the other three tapeout changes can call.

**Non-Goals:** the items listed under "Non-goals" in proposal.md.

## Decisions

### D1. Rounds and gates

| Gate | Passes when | Unlocks |
|---|---|---|
| G0 decisions | Q-TAPEOUT-11..13 and -32..43 carry `Status: approved` and `Resolution:`; the living spec is amended; `check_milestone_readiness.py --milestone M13` lists no `tapeout-seal-ring` entry; `openspec validate --all --strict` passes. **Passed 2026-12-02.** | every other task |
| G1-SKY | TAPEOUT-SEAL-01..06, -09..13, -15 captured (Magic cases; task 2.4). | SKY golden replay, IHP cells and assembly (with G1-KL for the default ring) |
| G1-KL | the gf180mcu and IHP KLayout references pinned (task 2.1), TAPEOUT-SEAL-07, -08, -16 captured (task 2.5), and the `Verified` lines of Q-TAPEOUT-13 and -33 recorded (task 2.6). | GF generator; IHP default-ring choice |
| Exit | D17 | the seal ring part of M13 |

| Round | Core | Golden and tooling | Desktop |
|---|---|---|---|
| R1 | SCAFFOLD; RECIPE; SKY (unit level, then replay after G1-SKY); CMD for sky130 | GOLDEN 2.1–2.4 (pins, authoring, comparator registration, Magic captures) | DESIGN board |
| R2 | IHP (cells, Tcl fallback, assembly); GF (after G1-KL); WRAP; CMD for all recipes | GOLDEN 2.5–2.7 (KLayout captures, `Verified` lines, `sealring-validate`) | — |
| R3 | CLEAN; FUZZ; PERF | replay of every case on the three platforms | SHELL (dialog, preview, menu) |
| R4 | INTEGRATION exit (D17) | — | — |

Two to four rounds: if R1 and R2 land fully, R3 and R4 merge into one round.

**As landed in round 2 (2026-12-06), and what moved.** IHP (cells, assembly), WRAP (`sealring wrap`, `sealring find`) and CMD for sky130 and IHP landed, with the Seal Ring dialog's view model. GF (the gf180mcu generator, task 7.1) moved to **R3**: G1-KL is not met, since TAPEOUT-SEAL-07's PCell comes out empty in batch KLayout and SEAL-08/-16 are captured but not committed (their size is a user decision). The Seal Ring dialog's Raven view, menu entry and delegated board sign-off stay with SHELL in R3, and the IHP/gf180 golden SEAL replays wait for those captures (R3). The review fix made a forced wrap delete the old `<top>_sealed` only after the ring is generated, inside the same undo step.

**As landed in round 3 (2026-12-17).** G1-KL: TAPEOUT-SEAL-07 captured (run 50025353256; the batch PCell needed IHP's `tech/sg13g2.lyp`, pinned as `[pdk_scripts.ihp_sealring_lyp]`), Q-TAPEOUT-13 Verified (the PCell differs), so IHP's default ring is the PCell geometry (task 6.4, Q-TAPEOUT-302) and `-magic` the assembly; SEAL-08 and -16 are kept as their `stream-geometry-digest` (Q-TAPEOUT-300). GF (task 7.1) landed: the pinned `sealring.py` ported, written as Hefesto's own GDS behind a GDS-backed vendor view (Q-TAPEOUT-301), zero XOR against the captured 500 × 500 and 1936 × 2531 µm rings. CLEAN: the `sealring-validate` mode of `golden-capture.yml` (task 2.7) and SEAL-18's decided console deviation (Q-TAPEOUT-303). FUZZ (task 13.1) and PERF (task 14.1: `bench/sealring`, `sealring-bench` job) landed; SHELL (task 11.2): the Raven dialog and "Tapeout > Seal Ring…" (the Tapeout menu created through `add_tapeout_menu_item`, which the other tapeout changes reuse). Still open: the three-platform replay of every case, the delegated GUI check of the dialog, the M3 Pro Release timings and Magic's callgrind count (D16), the IHP Tcl fallback (task 6.2), sky130B (SEAL-15), and the exit (R4). **Later in round 3 (2026-12-18):** SEAL-08 and -16 digests committed (capture run 50027762125) and replayed on macOS with every die matching, so their deferrals are gone (tasks 8.1, 9.2 done); SEAL-07 has its three identical runs. `gf180mcu.drc` stops in `deep` mode under KLayout 0.30.0 ("Heap lost"), so SEAL-14 and sealring-validate run it flat, one thread, without the density deck, on both rings; the well and antenna decks need connectivity KLayout 0.30.0 cannot give in flat mode, so they are left out too (the rings draw no well); sealring-validate passes for the three PDKs (run 50267547090, tasks 2.7, 12.2), and SEAL-13, -17 replay (-18 its decided deviation; task 12.1). The delegated GUI check was not done: the Mac's screen was locked.

**Parallel efforts.** M9 rounds 7 (simulation) and 8 (LVS), M10 plot/route round 4, `m13-tapeout-fill`, `m13-tapeout-signoff` and `m13-tapeout-shuttle` run at the same time. This change owns no module of theirs; the shared files are:

| Shared file | Other edits expected | This change's edit | Owner here |
|---|---|---|---|
| `src/core/CMakeLists.txt` `HEFESTO_CORE_AREAS` | `tapeout` by whichever tapeout change lands first | append `tapeout` once if absent | SCAFFOLD |
| `src/core/src/tapeout/sources.cmake`, `tapeout/codes.cpp`, `src/core/src/diag/codes.cpp` (`CodeArea` row), `docs/diagnostics/codes/tapeout.md` | the other three tapeout changes add their sub-areas | create if absent, exactly as the shuttle plan's protocol (D3; it already names `sealring`); otherwise add only the `sealring/` subdirectory and the `TAPEOUT-SEALRING-*` section | SCAFFOLD |
| `cmd/all_commands.cpp` | `fill`, `signoff`, `shuttle` commands; M9/M10 registrations | one `register_sealring_commands` call | CMD |
| `menu_bar_model.cpp` | Tapeout menu entries of the other three; M10's Export Image and Maze Router | the "Tapeout" menu (created if absent) and its "Seal Ring…" entry | SHELL |
| `scripts/fetch_pdk.py`, `tools/golden/pins.toml` | fill (KLayout density decks), signoff (DRC decks) | data sets `gf180mcu-sealring`, `ihp-sealring`; pins `[references.gf180mcu-sealring]`, `[references.ihp-sealring-pcell]` | GOLDEN |
| `.github/workflows/golden-capture.yml` | `plot-validate`, other validate modes | the `sealring-validate` step | GOLDEN |
| `tests/golden/TAPEOUT/CASES.md`, `tests/golden/deviations.toml` | FILL, DEN, SO, PKG rows | the SEAL rows (renamed TAPEOUT-SEAL-NN, extended) and a `TAPEOUT-SEAL` block | GOLDEN |
| `perf.yml` | other benches | `sealring-bench` | PERF |
| `docs/decisions/open-questions/TAPEOUT.md` | the other three changes' rows | only Q-TAPEOUT-11..13 and -32..43 | DECIDE |
| `THIRD_PARTY_NOTICES.md`, `docs/specs-index.md`, `docs/roadmap.md`, `CHANGELOG.md`, `README.md` | all of them | one row or sentence each | INTEGRATION |

Merge protocol (as M10 D1): every edit to a shared file is additive (new rows, entries, lines or jobs; no reordering or reformatting of other lines) and lands in its own commit; the later change rebases and keeps both sides. A new Q-TAPEOUT row is numbered after a fresh fetch of origin/main and renumbered if another push took the number. `docs/specs-index.md` is regenerated, never hand-merged.

### D2. Licence boundary

- **References are Apache-2.0.** open_pdks (sky130 generator and templates), IHP-Open-PDK (cell scripts, `generate_seal.py`, the `sealring` PCell), the gf180mcu PDK generator and LibreLane are Apache-2.0. Hefesto may read and port them; no clean-room process is needed.
- **sky130 templates are read, not shipped** (Q-TAPEOUT-35): Hefesto reads them from the user's installed PDK at run time.
- **IHP corner table is shipped.** `tapeout/sealring/ihp/corner_table.inc` holds the 219 rectangles of `sealring_corner.tcl`, generated by `tools/golden/gen_ihp_sealring_table.py` and committed with IHP's notice; `THIRD_PARTY_NOTICES.md` gets an "IHP-Open-PDK (ported data)" row.
- **gf180mcu generator is ported.** The native code is written from the pinned script (Q-TAPEOUT-37) and carries its notice; `THIRD_PARTY_NOTICES.md` gets a row.
- **KLayout is never linked, bundled or run by Hefesto** (P-18). It runs only in the capture image, as the OASIS validation does (KLayout 0.30.0, GPL, a CI tool).

### D3. Layout of the code, workstreams and ownership

New core area `tapeout` (prefix `TAPEOUT-`, `docs/diagnostics/codes/tapeout.md`), shared by the four tapeout changes, under the protocol `m13-tapeout-shuttle` design D3 fixed (on main at 147e679a), which this change follows: the first of the four to merge appends `tapeout` to `HEFESTO_CORE_AREAS` and creates `src/core/src/tapeout/sources.cmake` (includes `<sub>/sources.cmake` for `fill`, `sealring`, `signoff` and `shuttle` only `if(EXISTS …)`), `tapeout/codes.cpp` (assembles `<sub>/codes.inc` for the same four with `__has_include`), the `CodeArea{"tapeout", …}` row and `docs/diagnostics/codes/tapeout.md` with one section per change. Later changes add only their subdirectory and section. Codes are `TAPEOUT-SEALRING-NNN`. Unimplemented paths use the one shared not-implemented code of the four changes (`CORE-NOTIMPL-011`, or the number the first scaffold recorded), retired at the M13 exit.

| Module | Path (`src/core/{include/hefesto,src}/tapeout/sealring/…`) | Owner |
|---|---|---|
| Recipe registry, validation, limits, program seam | `recipe/` | RECIPE |
| sky130 dimensions, templates, assembly, abstract view | `sky130/` | SKY |
| IHP native cells, corner table, Tcl fallback, assembly, PCell geometry | `ihp/` | IHP |
| gf180mcu native generator | `gf180/` | GF |
| Wrap chip, recognition | `place/` | WRAP |
| `sealring` command and its Tcl results | `cmd/` | CMD |
| Seal Ring dialog and view model | `src/shell/desktop/src/sealring_dialog{,_model}.cpp`, `sealring_dialog.hpp` | SHELL |

| Workstream (tasks.md section) | Requirements | Owns (may edit) |
|---|---|---|
| DECIDE | — | `docs/decisions/open-questions/TAPEOUT.md` (Q-TAPEOUT-11..13, -32..43 only), `openspec/specs/tapeout-seal-ring/spec.md`, this change's folder |
| GOLDEN | the TAPEOUT-SEAL cases | `tests/golden/TAPEOUT/cases/TAPEOUT-SEAL-*`, the SEAL rows of `tests/golden/TAPEOUT/CASES.md`, `tools/golden/authoring/tapeout_seal_cases.py`, `tools/golden/gen_ihp_sealring_table.py`, `tools/golden/sealring_validate.py`, `docs/contributing/sealring-references.md`, the shared-file edits named in D1 |
| SCAFFOLD | — | the module skeletons above, area-contract headers, `codes.inc` fragments, the shared area files of D1 |
| RECIPE | "Seal ring recipe registry", "Seal ring input validation", "Seal ring input limits" | `recipe/` |
| SKY | "sky130 seal ring dimensions", "sky130 seal ring assembly", "Reference generator host mechanics" | `sky130/` |
| IHP | "IHP seal ring cells", "IHP seal ring assembly" | `ihp/` |
| GF | "Native gf180mcu seal ring" | `gf180/` |
| WRAP | "sky130 seal ring placement", "Wrap chip for every recipe", "Seal ring recognition", "Seal ring interaction with fill, density and checks" (this change's part: the query and the no-auto-waive rule) | `place/` |
| CMD | "Seal ring command" | `cmd/`, the `cmd/all_commands.cpp` line |
| DESIGN | — | `docs/design/mockups/SealRing.dc.html`, its `README.md`/`canvas.json` rows, `docs/design/m13-tapeout-sealring-ui-conformance.md` |
| SHELL | "Seal Ring dialog" | the desktop files above, the menu entry, `tests/unit/shell/sealring_dialog_test.cpp` |
| CLEAN | "Seal ring DRC cleanliness" | `tests/unit/tapeout/sealring/drc_clean_test.cpp`, the TAPEOUT-SEAL-13/14/17/18 expectations |
| FUZZ | input limits (fuzz side) | `tests/fuzz/fuzz_sealring_*.cpp` and their corpora |
| PERF | D16 | `bench/sealring/`, the `perf.yml` job |
| INTEGRATION | — | exit evidence, notices, roadmap, CHANGELOG, README |

### D4. Recipe registry and interfaces (RECIPE)

```cpp
namespace hefesto::tapeout::sealring {
enum class Kind { sky130_quadrant, ihp_side_corner, native_gf180 };
struct Recipe { std::string name; Kind kind; db::Coord ring_per_side_nm; std::string marker_layer;
                db::Coord grid_nm; std::string top_cell; };
struct ProgramSealPolicy { bool supplied_by_program = false; std::string program; std::optional<db::Coord> ring_width_nm; };
struct RingRequest { std::string recipe; Decimal width, height; bool outer = false; Decimal separation{};
                     bool exact = false; bool force = false; bool magic_assembly = false; std::filesystem::path dir; };
struct RingGeometry { db::Rect outer, inner; std::vector<db::Rect> preview_outline; };  // for the preview and recognition
auto recipes_for(const tech::Technology&) -> std::vector<Recipe>;
auto validate(const Recipe&, const RingRequest&) -> diag::Outcome<RingRequest>;   // snapped, limits checked
auto preview(const Recipe&, const RingRequest&, const CancelToken&) -> diag::Outcome<RingGeometry>;
}
```

- `Decimal` keeps the user's number as an integer count of 10⁻⁶ µm (Q-TAPEOUT-41: at most 6 fractional digits), so grid snapping and IHP's "square" test (Q-TAPEOUT-34) are exact; the sky130 arithmetic converts it to `double` once, as Python's `float()` would, for the reference's rounding (D5).
- Recipes are chosen from the technology name (`sky130A`, `sky130B`, `ihp-sg13g2`, `gf180mcuA`–`D`); other technologies have none and `sealring recipes` prints nothing.
- `ProgramSealPolicy` is the seam to `m13-tapeout-shuttle` (D11): it is derived from the shuttle's program profile once that header is on main; until then it is default-constructed (not supplied).

### D5. sky130 generator (SKY; Q-TAPEOUT-12, -35)

- **Dimensions.** The formulas of "sky130 seal ring dimensions" in IEEE double: `round` is Python's round-half-to-even (`std::nearbyint` under `FE_TONEAREST`, checked at start-up), `trunc` is `std::trunc`. Without `-exact`, `validate` snaps W and H up to 5 nm. **Amended in the round 1 fix pass:** snapping does not make `dwidth = 2·swidth` hold. An on-grid size can still round the two ways: 1000.005 µm gives `swidth` 101200 (half-even down) and `dwidth` 202401, so the default path can write a ring whose mirrored quadrants are misaligned by 5 nm, with no warning, exactly as the reference does for that size. Only `-exact` warns `TAPEOUT-SEALRING-004` (Q-TAPEOUT-12); whether the default path should warn too is a proposed decision of the round 1 report.
- **Templates.** Read from `<variant>/libs.tech/magic/seal_ring_generator/` of the project's pinned PDK (Q-TAPEOUT-35), each through the size caps of D13. Token substitution is plain substring replacement of every occurrence, in the reference's order (`51200`, `51210`, `256000` in the polygon cells and `seal_ring_corner`; `25600`, `25605` in the abstract); the `array` lines of `seal_ring_slots_array` are rewritten after the first line containing `slots_X` as the spec states. The substituted text goes to the existing `.mag` reader from memory, never to a temporary directory ("Reference generator host mechanics").
- **Technology.** `sky130seal_ring.tech` is loaded as a second, private technology for the generation only (the loader already supports any `.tech`); the session's technology is not changed. Its `cifoutput` writes `advSeal_6um_gen.gds` through the existing `gds write` (structure order and dates as Magic's; the GDS date records are the only allowed difference, as in the iPad scenario).
- **Abstract view.** `advSeal_6um_gen.mag` (tech `<variant>`, no `magscale`, four `seal_ring_corner_abstract` instances and the four properties) and `seal_ring_corner_abstract.mag` are written as the stretched template text, atomically (`FileSystem::write_atomic`: temporary file and rename). **Amended in the round 1 fix pass:** they do not go through the cell save path. The text is the reference's template output, token for token, and a save from a cell definition would re-serialize it (order, `magscale`, properties) and lose that parity. The view is a read-only vendor view backed by its GDS, copied verbatim by `gds write` (`gds/write/vendor.cpp`).
- **Order of output and the no-overwrite rule.** All three targets are checked first; any existing one without `-force` stops the command before anything is written (`TAPEOUT-SEALRING-020`).

### D6. IHP generator (IHP; Q-TAPEOUT-13, -32, -33, -34, -36)

- **Cells.** `sealring_side<suffix>` from the table of "IHP seal ring cells" parameterised by `L`, and `sealring_corner` from `corner_table.inc` (219 rectangles in script order, `FIXED_BBOX −1440 −1440 4200 4200`). Painting goes through the normal paint path so the tile order, and so the saved `.mag`, is Magic's.
- **Version key and fallback** (Q-TAPEOUT-36). The native cells are used when the SHA-256 of the pinned PDK's `sealring_side.tcl` and `sealring_corner.tcl` equal the digests recorded in `corner_table.inc`. Otherwise the scripts are sourced in the project interpreter with `sealring_width`/`sealring_suffix` set, under the PDK script trust rules; in curated-pack mode without them, `TAPEOUT-SEALRING-011`. A CI test sources the scripts and compares the saved `.mag` files with the native ones (byte-identical but for `timestamp`), over L ∈ {7000, 21600, 50000, 1 000 000} and the corner.
- **Assembly** (Q-TAPEOUT-32). `sealring_complete` with the eight instances of "IHP seal ring assembly", in that order, with the reference's instance names. The square test compares internal units (Q-TAPEOUT-34, fix). The square-frame height follows Q-TAPEOUT-33's `Verified` line: the fix is one branch point, `ihp::square_height(bool fixed)`, unit-tested both ways.
- **Default ring** (Q-TAPEOUT-13). If TAPEOUT-SEAL-07's XOR is empty, the assembly is the ring. If not, the default ring is built to the PCell geometry (`ihp/pcell_geometry.cpp`, written from IHP's Apache-2.0 `sealring_code.py`, XOR-checked against the KLayout capture) and `-magic` selects the assembly. Task 2.6 records which; task 6.4 is conditional on it.
- **Outputs.** `.mag` files for each cell, as the reference writes; GDS comes from the normal `gds write` of the chip.

### D7. gf180mcu generator (GF; Q-TAPEOUT-11, -37)

- Written from the reference script pinned by task 2.1 (path, commit, SHA-256 in `pins.toml` and the Q-TAPEOUT-37 `Verified` line); the port follows the script's structure function by function so a reviewer can compare.
- Inputs: die width and height (the user project plus twice the ring width, or the die directly with `-outer`), ring width from the recipe or the program profile (26 µm for wafer.space).
- Output: one cell named as the reference's top cell, on the gf180mcu layers including `GUARD_RING_MK` 167/5, painted in the session's gf180mcuD technology; GDS through `gds write`. If a reference shape has no Magic layer in the gf180mcuD technology, the cell carries it as a GDS-backed vendor view generated by Hefesto's own GDS writer (no KLayout), and the case notes record it.
- Equality: TAPEOUT-SEAL-08 and -16 XOR to zero per layer (`stream_geometry`).

### D8. Placement (WRAP; Q-TAPEOUT-38)

- `wrap_chip(EditorState&, const Recipe&, const RingRequest&) -> diag::Outcome<WrapResult>` reads the top cell's boundary (`FIXED_BBOX` if present, else the bounding box, as sky130's "Wrap chip" scenario), generates the ring, creates `<top>_sealed`, places the ring at the origin and the top at the recipe's inner offset (sky130 6 µm; IHP the padframe corner from D6's placement; gf180mcu the ring width), and records one undo group. Files already written stay on undo (spec scenario "Undo a wrap").
- An existing `<top>_sealed` needs `-force` (`TAPEOUT-SEALRING-021`).

### D9. `sealring` command (CMD; Q-TAPEOUT-39, -40)

- Registered as a Hefesto-native command (`sealring`); Magic has no command of that name, so it has no compat branch. Syntax and results as "Seal ring command". Tcl results: `generate` returns the ring cell name; `wrap` the new top; `find` a list `{recipe instance {ox1 oy1 ox2 oy2} {ix1 iy1 ix2 iy2}}` in µm with `%.3f`; `recipes` one list per recipe.
- Errors are coded diagnostics with Tcl `TCL_ERROR`: `TAPEOUT-SEALRING-001` usage, `-002` unknown recipe, `-003` size invalid or too small (with the minimum), `-004` reference misalignment warning, `-010` template missing, `-011` IHP scripts unavailable, `-020` output exists, `-021` `<top>_sealed` exists, `-030` program supplies the ring, `-040` limit exceeded, `-050` write failed. Exact texts in `docs/diagnostics/codes/tapeout.md`.
- Long generation (sky130 at 50 mm) runs under the session's progress and interrupt (`hefesto-scripting` "Long-running script progress and interrupt"); an interrupt writes nothing.

### D10. Desktop Seal Ring dialog (DESIGN, SHELL; Q-TAPEOUT-40)

- Menu "Tapeout > Seal Ring…" (a Hefesto-native menu; created by the first tapeout change to land, D1).
- Fields per "Seal Ring dialog": recipe, width, height, `outer` (sky130), extra separation (IHP), "Use chip boundary", output folder, "Wrap chip after generating", and (only when Q-TAPEOUT-13 made the PCell the default) "Magic cell assembly". Validation inline with the nearest valid size; "Generate" disabled until valid.
- Preview: the view model calls `recipe::preview` on the worker host (`platform/worker_host.hpp`) with a cancel token; each edit cancels the previous computation (Q-TAPEOUT-41). It draws the ring outline, corner cells and slot pitch over the chip outline in the dialog's own canvas widget, with the design-system tokens; no layout file is touched.
- Run: the dialog issues `sealring generate …` (and `sealring wrap …`), echoed in the console; "Replace?" when outputs exist, then `-force`; progress and Cancel through the job host pattern of `mask_job_host.cpp`.
- Program profile with its own ring: the dialog shows the program's statement and no "Generate" (spec scenario "Tiny Tapeout program").
- Boards first: DESIGN draws `docs/design/mockups/SealRing.dc.html` with the forge components (states: sky130 valid; IHP non-square; gf180mcu wafer.space; invalid size; outputs exist; program supplies ring; running with Cancel; console echo; iPadOS note) and the conformance table before SHELL starts. The board's design review sign-off is the user's (user_needed).
- iPadOS (M14): same view model; the folder field becomes the document's folder and the share sheet.

### D11. Seams with fill, sign-off and shuttle (WRAP; Q-TAPEOUT-42)

- **Recognition** (owned here). `find_seal_ring(const db::CellDef& top, const tech::Technology&) -> std::optional<SealRingInfo>` with `{recipe, instance, outer, inner}`: a child instance of a recipe's top cell name (`advSeal_6um_gen`, `sealring_complete`, the gf180mcu reference's top cell), or for gf180mcu `GUARD_RING_MK` shapes whose bounding ring encloses the rest. Rings from the reference scripts are recognised the same way (spec scenario "Ring from the reference script").
- **Fill and density** (`m13-tapeout-fill`) call `find_seal_ring` for the obstruction and the density boundary; this change does not edit fill code.
- **Sign-off** (`m13-tapeout-signoff`) calls `find_seal_ring` for its "seal ring present" item. DRC errors under a ring are reported like any other: this change adds no waiver and no DRC filter, and CLEAN's unit test checks that a violation drawn under a ring is reported.
- **Shuttle** (`m13-tapeout-shuttle`, planned on main at 147e679a) owns the program profile model (`hefesto/tapeout/shuttle/profile/profile.hpp`, Q-TAPEOUT-27) and the `SealRingPort` (`place(db::Cell& top, const ProgramProfile&, const Slot&)`, Q-TAPEOUT-26), whose adapter its INTEGRATION writes once this change's API is on main. This change provides, for that adapter:
  - `place::seal_into(db::CellDef& top, const Recipe&, const RingRequest&, cell::Session&) -> diag::Outcome<SealRingInfo>`: generates the ring and places it and `top` in a new cell, without touching the editor's undo (the shuttle works on a scratch copy); `wrap_chip` (D8) is `seal_into` plus the undo group.
  - `recipe::program_seal_policy(const ProgramProfile*)`: `supplied_by_program` is true when a profile is set and its `requires.seal_ring` is false (Tiny Tapeout tiles, the ChipFoundry Caravel harness), with the profile's title as `program`; the slot gives the ring width when the profile names one (wafer.space 26 µm). Until the profile header is on main, the function takes no profile and returns the default (not supplied); RECIPE switches to the header in the round after it lands (task 4.3).
  
  The two scenarios that need a Tiny Tapeout profile ("Seal ring disabled for Tiny Tapeout", "Tiny Tapeout program") are unit-tested here with a policy built by the test.

### D12. DRC cleanliness (CLEAN; Q-TAPEOUT-43)

- **Magic DRC.** TAPEOUT-SEAL-13 (sky130), -17 (IHP) and -18 (gf180mcu): a small test chip sealed by the reference generator, loaded in Magic, `drc check`, `drc listall why` and `drc count total`; Hefesto replays the same script on the chip sealed by its own generator and must print the same output (`drc_console`).
- **KLayout decks** (`sealring-validate`, CI-only, like `plot-validate`). `tools/golden/sealring_validate.py` runs, inside the capture image, the PDK's KLayout DRC deck (sky130 `sky130A_mr.drc` from mpw_precheck, gf180mcu `gf180mcu.drc`, IHP `ihp-sg13g2.drc`; the decks pinned with the sets of D1) on the reference ring and on Hefesto's ring for TAPEOUT-SEAL-14, and fails if Hefesto's `.lyrdb` names a rule the reference's does not. It runs on demand and before exit, not on every pull request.

### D13. Resource caps and input limits (RECIPE, FUZZ; Q-TAPEOUT-41)

| Input | Cap | At the cap | Mode |
|---|---|---|---|
| Die side after the ring | 50 000 µm | `TAPEOUT-SEALRING-040`, nothing written | both |
| Size text | finite decimal, ≤ 6 fractional digits, ≤ 32 characters | `TAPEOUT-SEALRING-003` | both |
| Extra separation (IHP) | 0 ≤ E ≤ 1000 µm | `TAPEOUT-SEALRING-040` | both |
| Each template or script file | 4 MiB | `TAPEOUT-SEALRING-040` naming the file | both |
| Files for one ring | 64 MiB | `TAPEOUT-SEALRING-040` | both |
| sky130 slot count per side | follows from the side cap (≤ 2 000) | — | — |
| Preview | off the UI thread, cancelled by the next edit | — | both |

All internal coordinates stay below 2³¹ at the cap (sky130: 50 000 µm × 200 = 10⁷).

### D14. Golden-case plan (GOLDEN)

The SEAL rows of `tests/golden/TAPEOUT/CASES.md` become TAPEOUT-SEAL-NN and are extended. Inputs are generated by `tools/golden/authoring/tapeout_seal_cases.py`; the PDK trees come from `scripts/fetch_pdk.py` (`sky130`, `ihp`, and the new `gf180mcu-sealring` and `ihp-sealring` sets with the KLayout generator, PCell library and decks).

| ID | PDK | Reference run (CI only) | Compared with | Covers |
|---|---|---|---|---|
| TAPEOUT-SEAL-01 | sky130A | `sky130_gen_sealring.py 1000 1000 out` (Magic) | GDS `stream_geometry` + `stream_hierarchy`; `.mag` text `mag_backup` | dimensions, assembly |
| TAPEOUT-SEAL-02 | sky130A | same, `2932 3532 -outer` | same | dimensions (`outer`) |
| TAPEOUT-SEAL-03 | sky130A | same, `1000.0049 1000` (Hefesto `-exact`) | same + the `TAPEOUT-SEALRING-004` warning (documented deviation: Hefesto warns) | Q-TAPEOUT-12 |
| TAPEOUT-SEAL-04 | sky130A | rerun into a folder with outputs, without and with force | file digests before and after; messages (deviation: Hefesto's coded text) | no-overwrite |
| TAPEOUT-SEAL-05 | sky130A | Magic script: load the SEAL-01 ring, `getcell` it and `chip` into `chip_sealed` at (0, 0) and (6 µm, 6 µm), `writeall` | `.mag` of `chip_sealed`, extent | placement, wrap |
| TAPEOUT-SEAL-06 | ihp-sg13g2 | Magic sources `sealring_side.tcl` (default, and `sealring_width 50000` with suffix `_long`) and `sealring_corner.tcl`, `writeall` | `.mag` text | IHP cells |
| TAPEOUT-SEAL-07 | ihp-sg13g2 | `generate_seal.py` (Magic) and the KLayout `sealring` PCell, 2 × 2 mm and 1 × 3 mm | XOR per layer between the two references (recorded for Q-TAPEOUT-13); Hefesto against the chosen one | Q-TAPEOUT-13 |
| TAPEOUT-SEAL-08 | gf180mcuD | the pinned KLayout generator for 3932 × 5122 µm, 1936 × 5122 µm, the other two wafer.space slots and 500 × 500 µm | `stream_geometry` per layer (zero XOR), 167/5 non-empty | gf180mcu native |
| TAPEOUT-SEAL-09 | sky130A | none: hand-derived oracle (W = 20, minimum 38 µm) | stderr text | input validation |
| TAPEOUT-SEAL-10 | ihp-sg13g2 | `generate_seal.py 1000` (square) | `sealring_complete.mag`; continuity check of the ring | Q-TAPEOUT-33 (verify) |
| TAPEOUT-SEAL-11 | ihp-sg13g2 | `generate_seal.py 1000 1000.0` | cell names (documented deviation, Q-TAPEOUT-34) | Q-TAPEOUT-34 |
| TAPEOUT-SEAL-12 | ihp-sg13g2 | `generate_seal.py 1000 1500 5` | every `.mag` | assembly, separation |
| TAPEOUT-SEAL-13 | sky130A | Magic DRC of a sealed test chip (D12) | `drc_console` | DRC cleanliness |
| TAPEOUT-SEAL-14 | all | `sealring-validate`: KLayout decks on reference and Hefesto rings | rule-name subset | DRC cleanliness |
| TAPEOUT-SEAL-15 | sky130B | `sky130_gen_sealring.py 1000 1000 out` with sky130B | as SEAL-01 | variant tech in the abstract |
| TAPEOUT-SEAL-16 | gf180mcuD | wrap: reference ring for 3880 × 5070 µm + `proj` at (26, 26) | extent, `stream_geometry` | wrap for gf180mcu |
| TAPEOUT-SEAL-17 | ihp-sg13g2 | Magic DRC of a chip sealed by `generate_seal.py` | `drc_console` | DRC cleanliness |
| TAPEOUT-SEAL-18 | gf180mcuD | Magic DRC of a chip sealed by the reference ring | `drc_console` | DRC cleanliness |

- Magic and KLayout run only inside the capture image (`golden-capture.yml`); the reference scripts run unmodified, with `PDK_ROOT` pointing at the mounted pinned tree. The Python wrappers need only the image's `python3`.
- The deviations (SEAL-03, -04, -11, and SEAL-10 if Q-TAPEOUT-33 resolves to fix) are entries of a `TAPEOUT-SEAL` block in `deviations.toml`, each with its decision.
- The GDS comparators ignore the date records (BGNLIB/BGNSTR), as the iPad scenario allows.
- Hand-derived oracles (SEAL-09 and the dimension unit tests) state their arithmetic in the test.

### D15. Fuzz targets and determinism (FUZZ)

- `fuzz_sealring_command`: random `sealring` argument vectors (numbers, flags, recipe names, paths inside a scratch folder) against a loaded sky130A and ihp-sg13g2 tech; no crash, no write outside the scratch folder, no write after an error.
- `fuzz_sealring_sky130_templates`: mutated template `.mag` texts through substitution and the reader, with the 4 MiB cap.
- `fuzz_sealring_ihp_scripts`: mutated `sealring_*.tcl` with digests that miss, through the fallback path in a sandboxed interpreter with a step limit.
- Each runs 10 minutes in the nightly fuzz job with no crash, leak or timeout.
- Determinism: no `std::unordered_*` iteration decides output order; the sky130 arithmetic is checked for half-even rounding on all three platforms (a unit test over 10 000 random decimals compared with a table generated by Python in the repository); every golden case replays identically on the three CI platforms.

### D16. Performance (PERF)

| Workload | Target | Gate |
|---|---|---|
| `sealring generate sky130A 2920 3520` (Caravel size), callgrind | at most Magic's instruction count for the reference's `generate_gds.tcl` on the same templates; then the recorded baseline + 2 % | blocks exit |
| same, wall time on the M3 Pro | ≤ 250 ms | blocks exit |
| `sealring generate ihp-sg13g2 2000 2000`, wall time | ≤ 100 ms | blocks exit |
| `sealring generate gf180mcuD 3932 5122 -outer`, wall time | ≤ 250 ms | blocks exit |
| `sealring wrap` on a 10 × 10 mm sky130 top with 100 000 instances | ≤ 500 ms | blocks exit |
| Dialog preview after an edit, on the M3 Pro | ≤ 50 ms to a drawn preview | blocks exit |
| Peak memory, any recipe at the 50 000 µm cap | ≤ 128 MiB | blocks exit |

`bench/sealring/` runs in `perf.yml` with results in the job summary. iPad and M1 Mac times are recorded when those runs happen and do not block.

### D17. Exit table

| Criterion | Evidence required |
|---|---|
| Requirement coverage: 16 of 16 requirements, every exact and behavioral one with a tagged test or golden case | `check_requirement_coverage.py --capability tapeout-seal-ring` |
| TAPEOUT-SEAL-01..18 replay on Linux x86_64, Linux aarch64, macOS arm64 with only documented deviations, none deferred | CI run ids |
| `Verified` lines of Q-TAPEOUT-13, -33 and -37 recorded with capture run ids | `TAPEOUT.md` |
| Native IHP cells byte-identical to the Tcl-sourced ones over the D6 sweep | CI test result |
| `sealring-validate` passes (no rule beyond the reference's) | run id |
| Both-mode unit tests for every row resolved "both modes" (Q-TAPEOUT-12, -33, -34, -39, -41) | test list |
| Fuzz targets of D15 green for 10 minutes each | nightly run id |
| D16 gates met | `perf.yml` run id |
| Seal Ring dialog matches its board; design review sign-off recorded | conformance table; user sign-off |
| Cognitive complexity within targets; irreducible functions flagged | skill report in the round PR |
| `check_milestone_readiness.py --milestone M13` lists no `tapeout-seal-ring` entry | output |
| `openspec validate --all --strict` | output |
| Notices, diagnostics docs, roadmap, CHANGELOG, README updated | `check_third_party_notices.py`, codes-docs test |

## Area contracts

### RECIPE: `hefesto/tapeout/sealring/recipe/`
`recipes_for`, `validate`, `preview` (D4); `Decimal parse_decimal(std::string_view) -> diag::Outcome<Decimal>`; `ProgramSealPolicy program_seal_policy(const editor::EditorState&)` (default until `m13-tapeout-shuttle` provides it).

### SKY: `hefesto/tapeout/sealring/sky130/`
`Sky130Dims sky130_dims(double w, double h, bool outer)`; `generate_sky130(const RingRequest&, const PdkPaths&, cell::Session&, const CancelToken&) -> diag::Outcome<GeneratedRing>`.

### IHP: `hefesto/tapeout/sealring/ihp/`
`ihp_side_cell(db::Coord L, std::string_view suffix) -> CellSpec`; `ihp_corner_cell() -> CellSpec`; `bool native_matches(const PdkPaths&)`; `generate_ihp(const RingRequest&, const PdkPaths&, cell::Session&, script::Interpreter*, const CancelToken&) -> diag::Outcome<GeneratedRing>`.

### GF: `hefesto/tapeout/sealring/gf180/`
`generate_gf180(const RingRequest&, const tech::Technology&, cell::Session&, const CancelToken&) -> diag::Outcome<GeneratedRing>`.

### WRAP: `hefesto/tapeout/sealring/place/`
`seal_into(db::CellDef& top, const Recipe&, const RingRequest&, cell::Session&) -> diag::Outcome<SealRingInfo>` (the target of the shuttle's `SealRingPort` adapter); `wrap_chip(editor::EditorState&, const Recipe&, const RingRequest&) -> diag::Outcome<WrapResult>`; `find_seal_ring(const db::CellDef&, const tech::Technology&) -> std::optional<SealRingInfo>`.

### CMD: `hefesto/tapeout/sealring/cmd/`
`void register_sealring_commands(cmd::Registry&)`.

`GeneratedRing` = `{std::string top_cell; std::vector<std::filesystem::path> files; RingGeometry geometry;}`.

### Amendments as landed (round 1 and its fix pass)

- `cell::Session` does not exist: the generators take `sky130::GenerationHost` (command registry, platform services, compat mode, and an optional `progress` callback reporting the fraction done after each step).
- `RingGeometry` adds `slot_pitch_nm`.
- `parse_decimal(std::string_view, Quantity = Quantity::side)`: a number with more than 9 integer digits fails with the input limit's own `TAPEOUT-SEALRING-040` text (the die side limit, or the separation range), not with 003.
- `CancelToken` has a second flag, `job`: the progress host's Cancel, next to the session interrupt or the preview's own flag.
- D5 "Dimensions": the default (snapped) path can still be misaligned by 5 nm with no warning (see D5).
- D5 "Abstract view": written atomically as text, not through the cell save path (see D5).
- `sealring generate` runs under the session's progress host (`editor.mask.write_host`, the M5 job host: progress card, frames, Cancel) when one is set, and under the session interrupt in every case. Private-session failures (its technology load, a `generate_gds.tcl` step) are `TAPEOUT-SEALRING-050` with the inner code and text.
- `sealring generate` writes the files and does not read the ring cell into the session; `-dir` defaults to the project folder, which is the session's working folder (R7-SIMCORE-4). Both are proposed decisions of the round 1 fix pass (the spec's "loads the ring cell" waits for them).

### Amendments as landed (round 2, 2026-12-06)

- The private generation session is shared: `sky130/private_session` (own editor, dispatcher and technology on an in-memory file system). The IHP generator loads the PDK's `ihp-sg13g2.tech` and its `include`d files into it as the magicrc does (`scalegrid 1 2`, `tech load`), paints the native cells with the scripts' own `box values`/`paint` steps and assembles `sealring_complete` with generate_seal.tcl's commands, then saves every cell with `writeall force` and writes the files atomically to the request's folder. Failures name the generation (`IHP seal ring generation failed: <code>: <text>`, TAPEOUT-SEALRING-050).
- `ihp_side_cell` has 24 paint steps (the spec's table, one step per rectangle); `native_matches` takes the file system; `checked_side_digest`, `checked_corner_digest`, `assemble`, `square_height`, `kSquareHeightFixed`, `padframe_offset` and `output_files` are added. With magic-compat OFF the saved cells keep `magscale 1 2` (the `.mag` writer's own rule); the geometry is the same.
- The Tcl fallback of D6 is not in round 2: without matching digests generation fails with `TAPEOUT-SEALRING-011` whether or not scripts may run (the command passes no interpreter).
- WRAP's area contract takes the session: `seal_into(cmd::CommandContext&, editor::EditorState&, const Recipe&, const RingRequest&, const CancelToken&)` runs `cellname create`, `load`, `getcell <ring> child 0 0 parent 0 0` and `getcell <top> child <boundary ll> parent <offset>` with undo recording suspended, and makes `<top>_sealed` the edit cell; `wrap_chip` records one `def::detail::CreatedCellEvent` per cell the wrap made (children first) so one undo deletes them and redo makes them again. `find_seal_ring(const editor::EditorState&, const db::CellDef&)` reads the session's grid for the inner rectangle; `generate_ring`, `chip_boundary`, `inner_offset_nm`, `ring_band_nm` and `nm_per_unit` are added. The shuttle's `SealRingPort` adapter calls `seal_into` on its scratch session.
- gf180mcu recognition is by the `sealring` cell only: the gf180mcuD Magic technology ignores 167/5 on GDS input (Q-TAPEOUT-198).
- `sealring wrap` writes the ring files to the working folder (no `-dir`, as the spec's syntax) and uses the program profile's ring width for gf180mcu when the policy names one.
- The dialog's view model lives in `src/shell/desktop/src/sealring_dialog_model.{hpp,cpp}` (the test includes it by path); with "Wrap chip after generating" it issues one `sealring wrap <recipe>` (Q-TAPEOUT-74).

### Amendments as landed (round 3, 2026-12-17)

- `recipe/gds_stream.hpp` (shared by GF and IHP): `GdsLayer`, `ShapeSink`, `StreamText`, `StreamSpan`, `write_gds_stream`, `write_gds_file` (chunked through `<file>.part`, renamed when complete) and `vendor_mag`; one structure, 1 nm, dates 1970-01-01.
- GF: `gf180::ring_shapes`, `via_rows`, `write_ring_gds`, `ring_mag(technology, timestamp, …)`, `output_files` (`sealring.gds`, `sealring.mag`), `die_nm`; `place::generate_ring` passes the die (`-outer`) computed from the recipe's band.
- IHP: `ihp::pcell_shapes`, `pcell_texts`, `pcell_die_nm` (W + 82.2 µm + 2·E), `pcell_output_files`, `generate_ihp_pcell`; the recipe's top cell is `sealring`; `place::ring_cell_band_nm` knows `sealring` (36.4 µm) and `sealring_complete`; `inner_offset_nm` is 41.1 µm + E for the PCell.
- SHELL: `sealring_dialog.{hpp,cpp}`, `seal_ring_input(editor)`; the model gains `set_magic`/`magic_applies`; `add_tapeout_menu_item(view, label, script)` and `kSealRingScript` in `menu_bar_model.hpp`; the main window builds, syncs and opens the dialog.
- Golden tooling: `compare/geometry_digest.py` (`stream-geometry-digest`, `STORED_CANONICAL`), `capture.py stored_outputs`, `sealring_validate.py produce|check`.

## Risks / Trade-offs

- **R1. The gf180mcu reference is unknown until pinned.** Its layer set or parameters may not map onto the gf180mcuD Magic technology. Mitigation: G1-KL before GF; D7's GDS-backed fallback for unmapped layers.
- **R2. Q-TAPEOUT-13 may choose the PCell.** Then IHP needs a second geometry (the PCell's). Mitigation: task 6.4 is conditional and sized for R2; the Magic assembly is done first either way.
- **R3. sky130 rounding across platforms.** Mitigation: D15's rounding table test on three platforms; the arithmetic uses only `+`, `·`, `nearbyint`, `trunc` on doubles, with `-ffp-contract=off` (already PUBLIC on `hefesto_core`).
- **R4. Four changes create one area.** Mitigation: D1/D3 create-if-absent rule and append-only edits; whichever merges second rebases.
- **R5. KLayout decks may flag the reference ring itself.** Mitigation: the D12 rule compares with the reference, not with zero.

## Migration Plan

No user data changes. New files appear only where the user generates a ring. Projects without a ring are unaffected.

## Open Questions

None. Every question this plan raised is a Q-TAPEOUT row, approved 2026-12-02.

## Spec changes

Made at G0 in `openspec/specs/tapeout-seal-ring/spec.md` (the change has `skip_specs: true`):
- Purpose: the IHP line names `generate_seal.py`.
- MODIFIED "sky130 seal ring assembly": templates from the pinned PDK, `TAPEOUT-SEALRING-010` (Q-TAPEOUT-35); cites Q-TAPEOUT-39.
- MODIFIED "IHP seal ring cells": the assembly bullets moved out; native cells keyed to digests, Tcl fallback, `TAPEOUT-SEALRING-011` (Q-TAPEOUT-36); new scenario "Other IHP version on iPadOS".
- ADDED "IHP seal ring assembly" (Q-TAPEOUT-32, -33, -34, -13).
- MODIFIED "Native gf180mcu seal ring": reference pin and default width (Q-TAPEOUT-11, -37).
- MODIFIED "Seal ring input validation": `-exact` and `TAPEOUT-SEALRING-004` (Q-TAPEOUT-12).
- ADDED "Wrap chip for every recipe" (Q-TAPEOUT-38, -39), "Seal ring command" (Q-TAPEOUT-39, -40), "Seal Ring dialog" (Q-TAPEOUT-40), "Seal ring input limits" (Q-TAPEOUT-41), "Seal ring recognition" (Q-TAPEOUT-42), "Seal ring DRC cleanliness" (Q-TAPEOUT-43).

## Decisions this design depends on

| Decision (approved 2026-12-02, standing rule) | Approved option (the recommended one) | Design sections |
|---|---|---|
| P-15, P-18 (earlier) | tapeout readiness; KLayout external, CI-only here | D2, D12 |
| Q-TAPEOUT-11 | native gf180mcu generator, XOR against KLayout references captured in CI | D7, D14 |
| Q-TAPEOUT-12 | replicate the rounding; `-exact` warns | D5 |
| Q-TAPEOUT-13 | verify: Magic assembly if XOR-equal to the PCell, else PCell default and `-magic` | D6, D14 |
| Q-TAPEOUT-32 | (a) follow `generate_seal.py` | D6 |
| Q-TAPEOUT-33 | verify: fix (both modes) if the capture shows the gap, else replicate | D6, D14 |
| Q-TAPEOUT-34 | fix: numeric square test | D6 |
| Q-TAPEOUT-35 | (a) templates from the pinned PDK | D5 |
| Q-TAPEOUT-36 | (a) native IHP cells keyed to digests, Tcl fallback | D6 |
| Q-TAPEOUT-37 | (a) pin the LibreLane-invoked gf180mcu script at the wafer.space template's PDK version | D7, D14 |
| Q-TAPEOUT-38 | (a) wrap chip for every recipe | D8 |
| Q-TAPEOUT-39 | (a) no overwrite without force, every recipe | D5, D9 |
| Q-TAPEOUT-40 | (a) `sealring` command and Seal Ring dialog | D9, D10 |
| Q-TAPEOUT-41 | (a) the limits of D13, both modes | D13 |
| Q-TAPEOUT-42 | (a) recognition by reference geometry, `find_seal_ring` | D11 |
| Q-TAPEOUT-43 | (a) Magic DRC golden + CI-only KLayout deck comparison | D12 |
