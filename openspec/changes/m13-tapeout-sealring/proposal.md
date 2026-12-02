# Proposal: M13 seal ring generation (tapeout-seal-ring)

> **Status: plan drafted 2026-12-02; decisions approved 2026-12-02; gate G0 passed 2026-12-02.** Every row this capability cites (Q-TAPEOUT-11, -12, -13) and every row this plan raised (Q-TAPEOUT-32 to -43) is approved with its recommended option under the user's standing rule of 2026-12-02, with a `Resolution:` line in `docs/decisions/open-questions/TAPEOUT.md`. The spec amendments are in the living spec (design "Spec changes"). Sections 2–15 of `tasks.md` may start.

## Why

The user wants to take a design to a fab sooner than the Desktop 1.0 milestone (M13) would allow, so the tapeout capabilities are pulled forward as four parallel changes: fill and density, the sign-off checklist, shuttle packages, and this one, seal rings. A die without a seal ring is rejected by wafer.space's precheck (`GUARD_RING_MK` missing) and by the IHP and ChipFoundry flows; sky130 chips outside a harness need open_pdks' ring. Today a user has to leave Hefesto and run three different host scripts (a Python script driving Magic for sky130, a Python script driving Magic for IHP, a KLayout generator for gf180mcu), none of which runs on iPadOS.

What exists today (main at 4a3c709a):
- **Spec.** `tapeout-seal-ring` (9 requirements: 3 exact, 1 behavioral, 4 native, 1 informative) written against open_pdks `c6df28c1`, IHP `5e6d592e`, LibreLane `8494d4fe` and the wafer.space precheck `9b4e7dab`. Its three open rows, Q-TAPEOUT-11 to -13, were unresolved, so `check_milestone_readiness.py --milestone M13` listed them.
- **PDK data.** The pinned sky130A install has the templates and `sky130seal_ring.tech` in `libs.tech/magic/seal_ring_generator/`; the pinned IHP install has `sealring_side.tcl`, `sealring_corner.tcl` and `generate_seal.py` in `libs.tech/magic/`. The pinned gf180mcuD data set has no KLayout files, and the gf180mcu seal ring script is not pinned.
- **Code this builds on.** Technology loading (any `.tech`, so `sky130seal_ring.tech` too), `.mag` read and write with properties (`FIXED_BBOX`, `GDS_FILE`, `GDS_START`), read-only vendor views and verbatim GDS copy (`gds/write/vendor.cpp`), `gds write` through the technology's `cifoutput`, hierarchy editing and undo, the embedded Tcl with the PDK script trust and curated-pack rules (`script/pdk/`), native PCells with a Tcl fallback (`pcell/native/`, the model for the IHP cells), Magic-compatible DRC, the PDK manager and the project's pinned PDK version, and the desktop PCell dialog and job hosts (the model for the Seal Ring dialog). There is no `tapeout` core area yet.
- **Golden.** `tests/golden/TAPEOUT/CASES.md` plans SEAL-01..09; none is authored or captured. The capture image has Magic at fc5daa9e and KLayout 0.30.0 (batch mode), and the comparators `stream_geometry`, `stream_hierarchy`, `mag_backup` and `drc_console` exist.

## What Changes

- **Decisions (DECIDE, done in this plan).** Q-TAPEOUT-11 to -13 resolved; twelve new rows, Q-TAPEOUT-32 to -43: the IHP assembly follows the PDK's `generate_seal.py` (found at the pin; the spec had said the scripts give cells only) with two of its behaviours fixed or verified, the template source, native IHP cells with a Tcl fallback, the gf180mcu reference pin, "wrap chip" for every recipe, one no-overwrite rule, the command and dialog, input limits, recognition, and how DRC cleanliness is shown. The living spec is amended (design "Spec changes").
- **Golden capture first (GOLDEN).** TAPEOUT-SEAL-01..18 authored and captured in CI: Magic running the open_pdks and IHP scripts, KLayout running IHP's `sealring` PCell and the gf180mcu generator, Magic DRC of sealed test chips, and a CI-only `sealring-validate` mode running the PDKs' KLayout DRC decks.
- **Recipe registry and limits (RECIPE).** The per-PDK recipes, grid snapping, minimum sizes, the input limits of Q-TAPEOUT-41 and the program-profile seam.
- **sky130 generator (SKY).** The dimension arithmetic with the reference's rounding, template token substitution, the six-instance top cell in `sky130seal_ring`, its GDS through `gds write`, the abstract view with its properties; in-process, no temporary directories.
- **IHP generator (IHP).** Native `sealring_side`/`sealring_corner` cells keyed to the script digests, the Tcl fallback, and the `generate_seal.py` assembly (or the PCell geometry, as Q-TAPEOUT-13's capture decides).
- **gf180mcu generator (GF).** A native generator written from the pinned Apache-2.0 reference, XOR-equal to it, with `GUARD_RING_MK`.
- **Placement and recognition (WRAP).** "Wrap chip" for every recipe as one undo step, and `find_seal_ring` for fill, density and sign-off.
- **Command (CMD).** `sealring recipes|generate|wrap|find`, in Tcl, the console and `hefesto-cli` scripts.
- **Desktop (DESIGN, SHELL).** "Tapeout > Seal Ring…" with recipe, size, options, a live preview and replace confirmation; boards first.
- **DRC cleanliness (CLEAN), performance (PERF), fuzz (FUZZ) and exit (INTEGRATION).**

### Non-goals

- Fill, density and the density boundary (`m13-tapeout-fill`); the sign-off checklist and its seal ring item (`m13-tapeout-signoff`); program profiles and packages, including which programs supply their own ring (`m13-tapeout-shuttle`). This change provides the recognition query they call and reads the profile flag through an interface they fill (design D11).
- Running KLayout from Hefesto. KLayout runs only in the golden capture image (P-18); Hefesto's gf180mcu generator is native.
- Pad rings, padframes and I/O cells.
- The iPadOS dialog screens (M14); the view model is built and tested here.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `tapeout-seal-ring`: implemented in full. Amended in place at G0 (design "Spec changes"): MODIFIED "IHP seal ring cells" (native cells keyed to the script digests, Tcl fallback; the assembly moved out), "Native gf180mcu seal ring" (reference pin), "Seal ring input validation" (`-exact`), "sky130 seal ring assembly" (template source); ADDED "IHP seal ring assembly", "Wrap chip for every recipe", "Seal ring command", "Seal Ring dialog", "Seal ring input limits", "Seal ring recognition", "Seal ring DRC cleanliness".

## Impact

- **New code (core):** `src/core/{include/hefesto,src}/tapeout/sealring/{recipe,sky130,ihp,gf180,place,cmd}/`; the `tapeout` area's `sources.cmake` and `codes.cpp` if no parallel change has created them (design D3); `tests/unit/tapeout/sealring/`; `tests/fuzz/fuzz_sealring_{command,sky130_templates,ihp_scripts}.cpp`.
- **New code (desktop):** `src/shell/desktop/src/sealring_dialog{,_model}.cpp`, `sealring_dialog.hpp`, `tests/unit/shell/sealring_dialog_test.cpp`.
- **Data:** `tapeout/sealring/ihp/corner_table.inc`, generated from `sealring_corner.tcl` at IHP `5e6d592e` by `tools/golden/gen_ihp_sealring_table.py` and committed.
- **Shared files (append-only):** `src/core/CMakeLists.txt` (`HEFESTO_CORE_AREAS` gains `tapeout` once), `diag/codes.cpp` (the `tapeout` area row once), `cmd/all_commands.cpp` (the `sealring` registration), `menu_bar_model.cpp` (the Tapeout menu's Seal Ring entry), `scripts/fetch_pdk.py` (data sets `gf180mcu-sealring`, `ihp-sealring`), `tools/golden/pins.toml`, `golden-capture.yml` (the `sealring-validate` step), `perf.yml` (`sealring-bench`), `tests/golden/TAPEOUT/CASES.md` (the SEAL rows only), `tests/golden/deviations.toml` (the TAPEOUT-SEAL block), `THIRD_PARTY_NOTICES.md`, `docs/specs-index.md`, `docs/roadmap.md`, `CHANGELOG.md`, `README.md`.
- **Docs:** `docs/diagnostics/codes/tapeout.md` (the `TAPEOUT-SEALRING-*` section), `docs/design/mockups/SealRing.dc.html`, `docs/design/m13-tapeout-sealring-ui-conformance.md`, `docs/contributing/sealring-references.md`.

## Dependencies

| Needs | From |
|---|---|
| Decisions approved, spec amended | DECIDE (section 1), gate G0 — passed |
| Reference pins and captures | GOLDEN (section 2), gate G1-SKY (sky130 and IHP Magic cases), gate G1-KL (KLayout cases and the two `Verified` lines) |
| Technology loader, `.mag` I/O, vendor views, `gds write`, undo, hierarchy | M1, M2, M5, M6 (exist) |
| Embedded Tcl, PDK script trust, curated packs, native-PCell pattern | M4 (exist) |
| Magic-compatible DRC | M3 (exists) |
| PDK manager and the project's pinned version | M1 (exists) |
| KLayout 0.30.0 in the capture image | M6 (exists) |
| Program profile flag "supplies its own seal ring" | `m13-tapeout-shuttle` (seam in design D11; absent until it lands, which means "not supplied") |
| Consumers | `m13-tapeout-fill` (obstruction, density boundary), `m13-tapeout-signoff` (ring present), `m13-tapeout-shuttle` (packages) |
