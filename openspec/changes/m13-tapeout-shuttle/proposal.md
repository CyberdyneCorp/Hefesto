# Proposal: M13 shuttle export packages (tapeout-shuttle-packages)

> **Status: plan drafted 2026-12-02 against origin/main 4a3c709a; decisions approved 2026-12-02 under the user's standing rule of 2026-12-02 (every proposed row approved with its recommended option); gate G0 passed.** Q-TAPEOUT-15 has a `Resolution:` line; Q-TAPEOUT-18 to -31 are new and approved. The spec amendments are applied to the living spec, so `skip_specs: true` is set.

## Why

The user wants to take a design to a fab sooner than Desktop 1.0. The roadmap's M13 lists "export packages for shuttles (Tiny Tapeout, ChipFoundry, wafer.space, IHP)"; this change pulls that deliverable forward. It runs in parallel with three other new M13 changes (`m13-tapeout-fill`, `m13-tapeout-sealring`, `m13-tapeout-signoff`), with M9 rounds 7 (simulation) and 8 (LVS), and with M10 plot/route round 4.

Today a user who has finished a layout in Hefesto must assemble each program's submission by hand: the GDS under the right name and top cell, a LEF abstract, a black-box Verilog, `info.yaml` with the right tile and pinout keys, the Caravel file set, the wafer.space ID cells, or the IHP IP repository. Mistakes there are found only when the program's CI or precheck runs, days before a deadline.

What exists today (main at 4a3c709a):
- **Spec.** `tapeout-shuttle-packages` (10 requirements before this change) defines profiles, the four built-in programs, `info.yaml`, Tiny Tapeout pin templates, package layout, final assembly, companion views, reproduced prechecks and the readiness summary. Q-TAPEOUT-15 (unconfirmed program requirements) was its only open question.
- **Writers it builds on.** GDS write with gzip (`gds/write`, `gds/stream/gzip.cpp`), LEF write (`lef/write`), DEF write (`def/write`), `.mag` write (`cell/`), OASIS write (`oasis/`). Ports and their `class` and `use` properties (`layout-labels-ports`). SHA-256 (`pdk/sha256.hpp`). A tar writer, no ZIP writer, no YAML reader; nlohmann_json is linked into the core.
- **Checks it reads.** Magic DRC (`drc/`), extraction and antenna (`extract/`, `antenna/`), LVS (`lvs/`, rounds 7–8 in progress). There is no `tapeout` area: no fill, seal ring or sign-off code is on main.
- **Shell.** `hefesto-cli` with option-based modes (`--netlist`), the Tcl command layer (`cmd/`), the desktop shell with job hosts (`mask_job_host.cpp`, `lvs_job_host.cpp`) and the forge design system mockups (`docs/design/mockups/`).
- **PDK catalog.** `pdk::Catalog` reads PDK versions; it has no program index (Q-TAPEOUT-22).

## Sources

Program facts were re-read on 2026-12-02. Every built-in profile records them in its `verification` record (spec "Program sources and verification").

| Program | Source (pinned) | Read | What it confirmed |
|---|---|---|---|
| Tiny Tapeout | tt-support-tools @ `9d13ff3e` (spec pin; head `76fd03a5` on 2026-12-02), ttsky-verilog-template @ `a42e6662` `info.yaml` | 2026-12-02 | `yaml_version: 6`, the `project` and `pinout` keys, tiles `1x1, 1x2, 2x2, 3x2, 4x2, 6x2, 8x2`, `tt_um_` top; current shuttles TTSKY26*, TTIHP26*, TTGF26* (tinytapeout.com) |
| ChipFoundry | chipfoundry/cf-precheck @ `fd84d3a6`, chipfoundry/caravel_user_project @ `b510613c` | 2026-12-02 | cf-precheck's 17 checks and their order, `magic_drc` off by default, sky130 only, `user_project_wrapper`, `cf precheck` |
| wafer.space | `https://wafer.space/`, gf180mcu-precheck @ `9b4e7dab` | 2026-12-02 | GF180MCU Run 3: submission deadline 16 December 2026, slots 1×1, 0.5×1, 1×0.5, 0.5×0.5, seal ring about 26 µm per side; precheck options `--top`, `--slot`, `--cob`, `--id`; formats `.gds`, `.gds.gz`, `.oas` |
| IHP | IHP-GmbH/Open-Silicon-MPW @ `18b9e30f` | 2026-12-02 | `IHP__<abbrev><NNNN>` repositories as submodules under `<Month-Year>/<Category>/`, `doc/info.json` keys, `release/<version>/{gds,netlist,doc}`, filler and seal ring required, LVS clean, minimal DRC rules, submission by issue; QFN64 packaging |

Still unconfirmed (shown as unverified): the IHP die-area limit and run deadlines, ChipFoundry's gf180mcu and OpenFrame programs, who adds fill on wafer.space (Q-TAPEOUT-15, -19, -20).

## What Changes

- **Decisions and spec (DECIDE, done at plan time).** Q-TAPEOUT-15 resolved; Q-TAPEOUT-18 to -31 added and approved; the spec amended (see "Spec changes").
- **Scaffold (SCAFFOLD).** The `tapeout` core area if no other M13 change has created it (design D3 protocol), the `tapeout/shuttle/` subdirectories, diagnostics prefix `TAPEOUT-SHUTTLE-`, the `shuttle` command registered and answering not-implemented, the ports to sign-off, seal ring and fill with their stub adapters.
- **Profiles (PROFILE).** The profile model and its bounded JSON reader and validator, profile sources (built-in, project, catalog adapter), the four built-in profiles as data with `verification` records, the Tiny Tapeout tile table and pin template DEFs as profile data, profile diff for "what changed".
- **Metadata (META).** A bounded YAML-subset reader and writer that round-trips `info.yaml` (Q-TAPEOUT-23), the Tiny Tapeout validations, the IHP `doc/info.json` merge and validation (Q-TAPEOUT-31).
- **Package (PACKAGE).** Package path templates, final layout assembly through the ports, companion views (GDS, LEF, DEF, `.mag`, black-box Verilog, gate-level power-pin check), atomic writing into a checked target folder (Q-TAPEOUT-30), `MANIFEST.sha256`, the deterministic `.zip` writer (Q-TAPEOUT-28), package validation and the readiness summary.
- **Command (CMD).** `shuttle profiles | export | validate | metadata` and `hefesto-cli --shuttle`, with structured results and exit statuses.
- **Desktop (DESIGN, SHELL).** File > "Export for Shuttle…": a five-step wizard drawn first as boards with the forge components.
- **Golden, fuzz, performance and exit (GOLDEN, FUZZ, PERF, INTEGRATION).** TAPEOUT-SHUTTLE-01..16, captured only in CI from Magic, the programs' own prechecks and generators, KLayout and coreutils; five fuzz targets; `shuttle-bench`; the exit table of design D16.

### Spec changes (applied 2026-12-02)

`openspec/specs/tapeout-shuttle-packages/spec.md`:
- Purpose: the ChipFoundry, IHP Open-Silicon-MPW and wafer.space page sources with their read date; the paragraph on unconfirmed requirements points to the verification record.
- MODIFIED "Built-in program profiles": `chipfoundry-caravel` (alias `caravel-user-project`, sky130A only); wafer.space seal ring note; the `ihp-openmpw` row rewritten for Open-Silicon-MPW.
- MODIFIED "Reproduced program prechecks": ChipFoundry's cf-precheck names and order; the IHP items; `gpio_defines`, `pdn`, `openram_sram_check` as `external`.
- MODIFIED "Submission readiness summary": the verification state; ChipFoundry and IHP external steps.
- ADDED "Program sources and verification", "IHP Open-Silicon-MPW metadata", "Shuttle export command", "Export for Shuttle wizard", "Package input limits".

### Non-goals

- The checks themselves (`tapeout-signoff-checklist`, change `m13-tapeout-signoff`), fill and density (`m13-tapeout-fill`) and seal rings (`m13-tapeout-sealring`). This change reads them through ports (Q-TAPEOUT-25, -26).
- Submitting, pushing, uploading or storing program credentials (spec "Submission readiness summary").
- Synthesising a gate-level netlist for Caravel (spec "Generated companion views").
- ChipFoundry gf180mcu and OpenFrame profiles, and any program not listed above (Q-TAPEOUT-19).
- The PDK catalog's `programs` index itself; this change adds only the adapter that reads it once it exists (Q-TAPEOUT-22).
- iPadOS screens (M14). This change builds the wizard's view models and the `.zip` path the iPad uses.

## Impact

- New: `src/core/{include/hefesto,src}/tapeout/shuttle/**`, `tests/unit/tapeout/shuttle/**`, `tests/fuzz/fuzz_shuttle_*.cpp`, `assets/tapeout/shuttle/**`, `tests/golden/TAPEOUT/` TAPEOUT-SHUTTLE cases, `tools/golden/authoring/shuttle_cases.py`, `tools/golden/compare/package_tree.py`, `bench/shuttle/`, `docs/diagnostics/codes/tapeout.md` (its SHUTTLE section), `docs/design/mockups/ShuttleExport.dc.html`, `docs/design/m13-tapeout-shuttle-ui-conformance.md`, `src/shell/desktop/src/shuttle_wizard_*.cpp`.
- Shared files, append-only (design D3): `src/core/CMakeLists.txt` `HEFESTO_CORE_AREAS`, `diag/codes.cpp`, `diag/area_codes.hpp`, `cmd/all_commands.cpp`, `src/cli/options.cpp`, `menu_bar_model.cpp`, `tests/fuzz/CMakeLists.txt`, `perf.yml`, `golden-capture.yml`, `tools/golden/pins.toml`, `docs/specs-index.md`, `README.md`, `docs/roadmap.md`, `CHANGELOG.md`, `THIRD_PARTY_NOTICES.md`.
- No new linked dependency (zlib and nlohmann_json are already linked).
