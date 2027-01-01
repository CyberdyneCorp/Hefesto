# Design: M13 shuttle export packages (tapeout-shuttle-packages)

> Drafted 2026-12-02 against origin/main 4a3c709a. **Every decision this design cites was approved on 2026-12-02 with the recommended option** under the user's standing rule of 2026-12-02 (section "Decisions this design depends on"). Gate G0 passed at plan time.

## Context

See proposal.md for the motivation, the program sources read on 2026-12-02 and the state of the code. The conventions of M0–M10 hold:
- SPDX headers.
- Catch2 tags `[cap:tapeout-shuttle-packages][req:<exact requirement heading>]`.
- Per-area diagnostic tables in `docs/diagnostics/codes/<area>.md`.
- Cognitive complexity of at most 15 per function in the core and 8–12 in the shell view models, measured with the cognitive-complexity skill; the YAML-subset scanner may go to 25 where one switch is the grammar. Irreducible functions are flagged in the pull request.
- No UI, GPU, Raven or process headers in the core (`scripts/check_core_includes.py`).
- Golden expected outputs are captured only in CI (`golden-capture.yml`).
- Every requirement of this capability is `native` or `behavioral`; there is no `magic-compat` branch point in this change. The GDS, LEF, DEF and `.mag` writers it calls keep their own compat rules.
- Crashes, undefined behaviour and hangs are fixed in both modes; every input limit applies in both modes (Q-TAPEOUT-24).

What is particular to this change:

1. **The reference is each program, not Magic.** Behaviour is checked against the programs' own tools (tt-support-tools, cf-precheck, gf180mcu-precheck, the Open-Silicon-MPW generator), KLayout, coreutils and hand-derived oracles. Those tools run only in the CI capture image; Hefesto neither links nor ships them.
2. **Program rules change per run.** Everything a program decides is profile data with a version and a `verification` record (Q-TAPEOUT-15, -21). Code holds generators and validators; it does not hold program facts.
3. **Three of its inputs are built in parallel.** Sign-off, seal ring and fill come from `m13-tapeout-signoff`, `m13-tapeout-sealring` and `m13-tapeout-fill`. This change reads them through ports it owns, with stub adapters that can never report `ready` (Q-TAPEOUT-25, -26), and owns the profile model the checklist reads (Q-TAPEOUT-27).
4. **It writes into user folders.** Template clones hold the user's own Git history and CI. Writing is atomic per file, never follows a symbolic link, never deletes, and refuses folders it does not recognise (Q-TAPEOUT-30).

## Goals / Non-Goals

**Goals:**
- Every requirement of `tapeout-shuttle-packages` (15 after the 2026-12-02 amendments).
- The four built-in profiles, each with a `verification` record, validated by their programs' own prechecks in CI (TAPEOUT-SHUTTLE golden cases).
- Packages that are byte-identical on Linux x86_64, Linux aarch64 and macOS arm64 for the same input (manifest and `.zip` included).
- A command surface (`shuttle`, `hefesto-cli --shuttle`) that CI can use, and a desktop wizard that issues the same commands.
- Ports and stubs so that the three parallel changes plug in without editing this change's code beyond the adapter files.

**Non-Goals:** the items listed under "Non-goals" in proposal.md.

## Decisions

### D1. Rounds and gates

| Gate | Passes when | Unlocks |
|---|---|---|
| G0 decisions | Q-TAPEOUT-15 resolved; Q-TAPEOUT-18..31 approved; spec amended; `check_milestone_readiness.py --milestone M13` lists no `tapeout-shuttle-packages` entry; `openspec validate --all --strict` | every task (passed 2026-12-02) |
| G1 golden | TAPEOUT-SHUTTLE-01..16 authored; the capture image has the program tools of D13 at their pins; the cases whose oracle is a program tool or Magic are captured (three identical runs) | the golden-replay checks of PACKAGE, META and CMD (their unit tests need no golden) |
| G2 ports | the `SignoffPort`, `SealRingPort` and `FillPort` headers and stubs merged on main (round 1) | the parallel changes' adapters; PACKAGE assembly |
| Exit | D16 | the capability |

| Round | Work | Waits for |
|---|---|---|
| R1 | SCAFFOLD (area, subdirectories, codes, command stub, ports and stubs); PROFILE (model, reader, validator, built-in and project sources, built-in profile data); META (YAML subset, Tiny Tapeout validation); GOLDEN (authoring, pins, capture image, captures); FUZZ (profile, `info.yaml`); DESIGN (boards) | G0 |
| R2 | PACKAGE (paths, target folder, writers, companion views, assembly through the ports, manifest, `.zip`, validation, readiness summary); META (IHP `doc/info.json`); CMD (`shuttle` and `--shuttle`); FUZZ (`doc/info.json`, manifest, package paths) | R1; golden replays wait for G1 |
| R3 | SHELL (wizard); adapters to the parallel changes whose API is on main (sign-off, seal ring, fill) and the catalog adapter if the catalog has a `programs` index; PERF; the `shuttle-drift` job | R2 |
| R4 | INTEGRATION: exit table D16, program re-verification, documentation, roadmap, CHANGELOG | R3 |

An adapter whose parallel change is not on main by R4 stays a stub at exit, and the exit table records it (D16); the stub can never make a package `ready`, so this is safe to ship.

**As landed in round 2 (2026-12-06), and what moved.** PACKAGE, META (IHP) and CMD landed (`shuttle profiles|export|validate|metadata`, `hefesto-cli --shuttle`). The golden SHUTTLE replays of the package cases (TAPEOUT-SHUTTLE-06..12, -15) moved to **R3**: the capture image needs the program tools' package steps first. The Export for Shuttle dialog stays with SHELL in R3. The review fix added Q-TAPEOUT-245 (Tiny Tapeout forbidden layers carry GDS numbers and are checked) and Q-TAPEOUT-246 (streamed package GDS scan with limits).

### D2. Licence boundary

- **No program tool is linked, vendored or executed by Hefesto.** tt-support-tools, cf-precheck, gf180mcu-precheck, Open-Silicon-MPW's `gen_structure.py`, KLayout and Magic run only inside the CI capture image (D13), as `oasis-validate` and `plot-validate` run third-party tools today. Each is recorded in `tools/golden/pins.toml` with its licence.
- **Profile data copied from programs.** The Tiny Tapeout tile table and pin-template DEFs (tt-support-tools `tech/<pdk>/def`), the IHP category table (`ip-categories.json`) and TRL templates (`TRL-templates/*.md`) are bundled as data under `assets/tapeout/shuttle/` only after PROFILE confirms each repository's licence permits redistribution (task 3.6). A file whose licence does not permit it is not bundled; the profile then names the file and its source, and the export reads it from the user's template clone or tells the user to fetch it. Bundled files get a "bundled data" row in `THIRD_PARTY_NOTICES.md` with the source commit.
- **No GPL code is read for this change.** KLayout's role is the external run of P-18, owned by the checklist.
- **No new linked dependency.** JSON uses nlohmann_json (already linked into the core), deflate uses zlib, SHA-256 uses `pdk/sha256.hpp`.

### D3. Layout of the code, workstreams and ownership

**The `tapeout` area is shared by four parallel changes.** None exists on main. Protocol (any of the four may land first):
- The first change to merge adds `tapeout` to `HEFESTO_CORE_AREAS` (one word, appended) and creates `src/core/src/tapeout/sources.cmake`, which includes `${CMAKE_CURRENT_LIST_DIR}/<sub>/sources.cmake` for each of `fill`, `sealring`, `signoff` and `shuttle` only `if(EXISTS …)`; `src/core/src/tapeout/codes.cpp`, which assembles `<sub>/codes.inc` for the same four names with `__has_include`; the `CodeArea{"tapeout", "TAPEOUT", "docs/diagnostics/codes/tapeout.md", …}` row; and `docs/diagnostics/codes/tapeout.md` with one section per change. Codes are `TAPEOUT-<SUB>-NNN` (`TAPEOUT-SHUTTLE-001`…).
- Later changes add only their own subdirectory and their own section of `tapeout.md`. If two changes create the shared files at once, the second rebases and keeps the first's files, which already include its subdirectory.
- One not-implemented code for the four changes, `CORE-NOTIMPL-011` ("an M13 tapeout command or function declared before its workstream landed it"), added by whichever scaffold lands first, if 011 is still free on origin/main at that time; else the next free number, recorded in the scaffold commit. Retired at the M13 exit by the last of the four.

New modules (paths under `src/core/{include/hefesto,src}/tapeout/shuttle/`):

| Module | Path | Owner |
|---|---|---|
| Profile model, JSON reader, validator, diff | `profile/` | PROFILE |
| Profile sources (built-in, project, catalog adapter) | `profile/sources/` | PROFILE |
| YAML-subset reader and writer | `meta/yaml/` | META |
| Tiny Tapeout `info.yaml` model and validation | `meta/tinytapeout/` | META |
| IHP `doc/info.json` model, merge, validation | `meta/ihp/` | META |
| Package path templates, target folder, atomic writer | `package/fs/` | PACKAGE |
| Final assembly, companion views (GDS, LEF, DEF, `.mag`, Verilog black box, gate-level check) | `package/views/` | PACKAGE |
| Manifest, `.zip` writer | `package/archive/` | PACKAGE |
| Package validation, readiness summary | `package/validate/` | PACKAGE |
| Ports and stub adapters | `ports/` | SCAFFOLD (headers, stubs); adapters by INTEGRATION in R3 |
| `shuttle` command, structured results | `cmd/` | CMD |
| Wizard view models and views | `src/shell/desktop/src/shuttle_wizard_*.cpp` | SHELL |

| Workstream (tasks.md section) | Requirements | Owns (may edit) |
|---|---|---|
| DECIDE | — | this change's rows of `docs/decisions/open-questions/TAPEOUT.md` (Q-TAPEOUT-15, -18..31), `openspec/specs/tapeout-shuttle-packages/spec.md` |
| SCAFFOLD | — | the module skeletons above; the shared `tapeout` files of the protocol above if this change lands first; the `shuttle` registration line in `cmd/all_commands.cpp`; the `--shuttle` lines in `src/cli/options.cpp` and `app.cpp`; the SHUTTLE section of `docs/diagnostics/codes/tapeout.md` |
| PROFILE | "Program profile format", "Built-in program profiles", "Tiny Tapeout pin template selection", "Program sources and verification" | `profile/`, `assets/tapeout/shuttle/profiles/`, `assets/tapeout/shuttle/templates/` |
| META | "Tiny Tapeout metadata", "IHP Open-Silicon-MPW metadata" | `meta/` |
| PACKAGE | "Package layout templates", "Final layout assembly", "Generated companion views", "Reproduced program prechecks" (the mapping of profile checks to sign-off items), "Submission readiness summary", "Package input limits" (paths, target, `.zip`) | `package/` |
| CMD | "Shuttle export command" | `cmd/`, `src/cli/` lines of SCAFFOLD's hook |
| DESIGN | "Export for Shuttle wizard" (boards) | `docs/design/mockups/ShuttleExport.dc.html`, `docs/design/m13-tapeout-shuttle-ui-conformance.md`, this change's rows of `docs/design/mockups/README.md` and `canvas.json` |
| SHELL | "Export for Shuttle wizard" | `src/shell/desktop/src/shuttle_wizard_*.cpp`, `tests/unit/shell/shuttle_wizard_*`, the File menu entry in `menu_bar_model.cpp` |
| GOLDEN | TAPEOUT-SHUTTLE cases | `tests/golden/TAPEOUT/` (the TAPEOUT-SHUTTLE rows of `CASES.md`, replacing the PKG-01..08 rows, and `cases/TAPEOUT-SHUTTLE-*`), `tools/golden/authoring/shuttle_cases.py`, `tools/golden/compare/package_tree.py`, the program-tool stage of the capture image and its `pins.toml` rows, the `shuttle-validate` step of `golden-capture.yml` |
| FUZZ | input limits | `tests/fuzz/fuzz_shuttle_*.cpp`, their corpora, their lines in `tests/fuzz/CMakeLists.txt` |
| PERF | D15 targets | `bench/shuttle/`, the `shuttle-bench` job of `perf.yml`, the ADDED "Shuttle export throughput" requirement of `hefesto-performance` |
| INTEGRATION | exit | the adapters in `ports/`, `docs/roadmap.md`, `CHANGELOG.md`, `README.md`, `docs/specs-index.md`, `THIRD_PARTY_NOTICES.md`, the `shuttle-drift` workflow |

**Parallel efforts and shared files.** Every edit to a shared file is additive (new rows, entries, words or jobs; no reordering or reformatting of another change's lines) and lands in its own commit; the second change to merge rebases and keeps both sides.

| Shared item | Other edits | This change's edit |
|---|---|---|
| `tapeout` area files (protocol above) | `m13-tapeout-fill`, `-sealring`, `-signoff` | its `shuttle` subdirectory; the shared files only if first |
| Profile model | `m13-tapeout-signoff` reads `checks`, `requires`, `layers`, `slots` | owns it (Q-TAPEOUT-27); the header is published in R1 and changed only additively after that |
| `ports/signoff_port.hpp`, `ports/sealring_port.hpp`, `ports/fill_port.hpp` | the three changes implement the adapters' targets in their own areas | owns the ports; INTEGRATION writes each adapter in `ports/` once the target API is on main |
| `docs/decisions/open-questions/TAPEOUT.md` | the three changes add rows | only Q-TAPEOUT-15 and its own rows (-18..31) |
| `tests/golden/TAPEOUT/CASES.md` | FILL, DEN, SEAL and sign-off rows | the TAPEOUT-SHUTTLE rows (replacing PKG-01..08, which only this capability owns) |
| `docs/diagnostics/codes/tapeout.md` | their sections | the SHUTTLE section |
| `menu_bar_model.cpp` | M10 round 4 ("Export Image…" already landed) | File > "Export for Shuttle…" |
| `perf.yml`, `golden-capture.yml`, `tools/golden/pins.toml`, capture `Containerfile` | M9 rounds 7–8, M10 round 4, the three M13 changes | `shuttle-bench`; the program-tool stage and `shuttle-validate` step; pins of the program tools |
| `lvs/read/verilog_reader.hpp` | M9 round 8 owns `lvs/` | read only (the gate-level power-pin check calls it) |
| `src/cli/options.cpp`, `cmd/all_commands.cpp`, `diag/codes.cpp`, `docs/specs-index.md`, `README.md`, `docs/roadmap.md`, `CHANGELOG.md` | all | one line or row each |

### D4. Ports and interfaces

**Profile** (`hefesto/tapeout/shuttle/profile/profile.hpp`, the read-only contract of Q-TAPEOUT-27):
- `ProgramProfile`: `id`, `version`, `title`, `url`, `aliases`; `PdkRule pdk` (family, variants, optional required or minimum version hash); `std::vector<Slot> slots` (`name`, `width_um`, `height_um`, or a generator rule); `TopRule top` (`literal`, `pattern` + `equals_file_stem`, or `from_field`); `LayerRules layers` (`valid`, `forbidden`, `boundary`, `pin_layers`, `power_pins`); `Requires requires` (`seal_ring`, `fill`, `lvs`, `origin_zero`, `dbu_0_001`, plus `seal_ring_cell`, `fill_cell` name patterns, Q-TAPEOUT-26); `std::vector<CheckItem> checks` (id, program name, severity, waivable, `external` link, KLayout deck and `-rd` variables); `std::vector<PackageEntry> package` (path template, generator, required); `std::optional<MetadataSchema> metadata`; `TemplateMarker template_marker` (Q-TAPEOUT-30); `std::vector<std::string> external_steps`; `Verification verification`; `notes`.
- `read_profile(std::string_view json, const ProfileLimits&) -> diag::Outcome<ProgramProfile>`; `validate_profile(const ProgramProfile&, const pdk::Catalog*) -> diag::Outcome<void>` (manufacturable PDK, path rules, unique ids); `diff_profiles(const ProgramProfile&, const ProgramProfile&) -> ProfileDiff` (the "summary of what changed").
- `ProfileSource` (`profile/sources/source.hpp`): `list() -> std::vector<ProfileRef>`, `load(id) -> diag::Outcome<ProgramProfile>`; `BuiltinProfileSource`, `ProjectProfileSource(project_dir)`, `CatalogProfileSource(const pdk::Catalog&)` (R3); `ProfileRegistry` merges them, highest version per id wins, the source is kept (Q-TAPEOUT-22).

**Ports** (`hefesto/tapeout/shuttle/ports/`):
- `SignoffPort::run(const SignoffRequest&, const CancelToken&) -> diag::Outcome<SignoffSummary>`. `SignoffRequest`: written package GDS path and its SHA-256, the PDK pin, the profile. `SignoffSummary`: `ready`, per item `{id, program_name, title, result, severity, stale, messages}`, the report folder. `StubSignoffPort` returns every profile check `not-run`, `ready = false`, reason "sign-off checklist not available in this build". `ScriptedSignoffPort` (tests) returns a given summary.
- `SealRingPort::available() -> bool`, `SealRingPort::place(db::Cell& top, const ProgramProfile&, const Slot&) -> diag::Outcome<void>`; `FillPort::available()`, `FillPort::ensure(db::Cell& top, const ProgramProfile&) -> diag::Outcome<FillState>` (`fresh`, `regenerated`). Stubs: `available() == false`.
- `ShuttlePorts` bundles the three; the command and the wizard take it from the session, so tests inject scripted ports.

**Package** (`hefesto/tapeout/shuttle/package/`):
- `ExportRequest`: profile, top cell, slot or tiles, metadata, target folder, optional `.zip` path, `draft`, ports, cancel token.
- `export_package(const ExportRequest&, editor::EditorState&) -> diag::Outcome<ExportResult>`; `ExportResult`: folder, file list, manifest SHA-256, validation messages, `SignoffSummary`, `Readiness` (`ready`, blocking items, unverified facts, external steps, exit status 0/1/2).
- `validate_package(const ProgramProfile&, const std::filesystem::path&) -> ValidationReport`.

### D5. Profiles (PROFILE)

- **Format.** JSON as in "Program profile format", read with nlohmann_json under the limits of Q-TAPEOUT-24 (size checked before parsing; depth, array and string limits checked by a SAX handler, so an over-deep document is never built). Unknown keys are kept in `extra` and ignored.
- **Built-in profiles.** `tinytapeout-sky130A`, `tinytapeout-gf180mcuD`, `tinytapeout-ihp-sg13g2`, `tinytapeout-ihp-sg13cmos5l`, `chipfoundry-caravel` (alias `caravel-user-project`), `waferspace-gf180mcu`, `ihp-openmpw`, each at version 1 with the `verification` record of proposal "Sources". They are embedded in the core at configure time (as the plot assets are), so iPadOS needs no install path.
- **Tiny Tapeout data.** Tile tables per PDK and pin-template DEFs from tt-support-tools @ `9d13ff3e` (`tech_data.py`, `tech/<pdk>/def/`), with the selection rule of "Tiny Tapeout pin template selection" in code and the file names in data. The die area of a tile is read from its DEF's `DIEAREA` with the existing DEF reader.
- **Project profiles.** `<project>/shuttle/profiles/*.json`, at most 64 files; each failing profile is reported once and skipped.
- **Staleness.** The profile id and version are part of every export result; the checklist marks its results stale on a version change (its requirement). `diff_profiles` lists changed slots, layers, checks, package entries and requires flags for the "summary of what changed".

### D6. Metadata (META)

- **YAML subset** (Q-TAPEOUT-23). A line scanner producing a node tree that keeps each node's source span, comment lines and key order. Writing an edited tree rewrites only the edited scalars' spans (so comments and layout survive); new keys are appended at the end of their mapping with the mapping's indentation. Strings are written double-quoted when they need quoting, else as the original style. Integers and booleans are written plain.
- **Tiny Tapeout.** `info.yaml` model (`project.*`, `pinout`, `yaml_version`), validation as the spec lists, error texts as tt-support-tools prints them ("Projects with VAPWR power need at least one analog pin"). The pinout key set depends on `analog_pins` (`ua[0]`…).
- **IHP.** `doc/info.json` merge with `setdefault` semantics (existing values win, unknown keys kept), name rule `IHP__<abbrev><NNNN>`, random digits from the platform random source (Q-TAPEOUT-31), `pdk_version` from the PDK pin, TRL template per design type.
- **Wafer.space and ChipFoundry** have no metadata file in the package; wafer.space's `--top`, `--slot`, `--cob` and `--id` are export options, ChipFoundry's `user_defines.v` is a `copy` entry checked for presence.

### D7. Assembly and companion views (PACKAGE)

- **Assembly order** as "Final layout assembly": user top → seal ring (port) → fill (port) → program identification cells. The assembled top is a new cell in a scratch copy of the hierarchy, so the user's layout is never changed. With a required step whose port is unavailable, the step passes when the profile's `seal_ring_cell` or `fill_cell` pattern matches a cell already in the hierarchy; else export stops (`TAPEOUT-SHUTTLE` code naming the step) unless `-draft` (Q-TAPEOUT-26).
- **GDS** through `gds::write` with database unit 0.001 µm, vendor cells verbatim, gzip for `gds.gz`; OASIS through `oasis` write for `oas`. The written file is read back and hashed; sign-off runs on that file (spec).
- **LEF** through `lef write` of the assembled top, pins on the profile's pin layers, `USE POWER`/`USE GROUND` from the power-pin names.
- **Verilog black box** (Q-TAPEOUT-29) from the port list: directions from `class`, bus collapsing, template order.
- **Gate-level check** (ChipFoundry): `verilog/gl/<top>.v` read with the LVS Verilog reader (read only; its own limits) and checked for the power pins; never synthesised.
- **DEF and `.mag`** through the existing writers, where the profile lists them.

### D8. Validation and readiness (PACKAGE)

`validate_package` runs the structural rules a program's precheck would reject before any geometry check: every required file present, file stems and top names as the profile's `top` rule says, metadata valid, die area and origin, forbidden layers absent from the written GDS (read back), pin layers present, identification cells (wafer.space CoB) exactly once. Geometry, DRC, density, antenna and LVS are the checklist's (through `SignoffPort`). The readiness summary is built from the validation report, the sign-off summary, the profile's unverified facts and external steps; `ready` needs a clean validation, a `ready` sign-off and no `-draft`.

### D9. Writing, manifest and archive (PACKAGE)

- **Target folder** (Q-TAPEOUT-30): accepted when empty, a template clone (`template_marker`), or a folder with a Hefesto-written `MANIFEST.sha256` (first line `# hefesto shuttle manifest <profile>@<version>`). Each file goes to `<name>.hefesto-tmp` in the same folder and is renamed; `MANIFEST.sha256` is written last. A path component that is a symbolic link stops export before anything is written (`lstat` on each component).
- **Manifest**: one line `<sha256>  <path>` per written file, sorted by path bytes, LF line ends, as `sha256sum` prints (oracle in TAPEOUT-SHUTTLE-14).
- **`.zip`** (Q-TAPEOUT-28): local headers and central directory written by Hefesto, deflate level 6 through zlib, fixed time 1980-01-01 00:00, version made by 3.0 Unix, external attributes 0644, entries sorted, `MANIFEST.sha256` included; refused past 65 535 entries or 4 GiB.

### D10. Command and CLI (CMD)

- `shuttle profiles`, `shuttle export`, `shuttle validate`, `shuttle metadata` as the spec lists; every subcommand returns a structured value (a Tcl dict in the console, JSON with `--diagnostics json`), and prints the readiness summary for `export`.
- `hefesto-cli --shuttle <profile> -o <folder> [--top] [--slot] [--zip] [--draft] [--project]`: opens the project, runs `shuttle export`, prints the summary, exits 0 (written and ready), 1 (written, not ready), 2 (nothing written).
- Export runs as a job with progress (assembly, views, writing, sign-off, archive) and honours cancellation; a cancelled export leaves no `MANIFEST.sha256` and no `.hefesto-tmp` file.

### D11. Desktop (DESIGN, SHELL)

- File > "Export for Shuttle…" opens a modal wizard with five steps (spec "Export for Shuttle wizard"): Program, Design, Metadata, Checks, Export. A step header shows progress; Back and Next; Next is disabled while the step has an error, with the error inline.
- **Program**: a list of profiles (title, id, version, PDK, source badge built-in/catalog/project, verification badge with date, deadlines from `notes`); profiles for another PDK than the project's are shown disabled with the reason.
- **Design**: top-cell picker (the profile's `top` rule applied, the expected name shown), slot or tiles picker with die area and a small outline preview, forbidden and pin layers.
- **Metadata**: a generated form per metadata schema (Tiny Tapeout: project fields and the 24 or more pinout rows; IHP: name, category, digits with "New digits", design type, TRL, process; wafer.space: CoB toggle and ID), validated as the user types.
- **Checks**: the `SignoffSummary` table (program name, result, severity, stale); "Run sign-off" and, on desktop, the KLayout items (the checklist's runner); with the stub port the table shows every item `not-run` and a note that the checklist is not in this build.
- **Export**: the target folder picker with its detected kind (empty, template clone, previous export, refused), `.zip` option, Export with progress and Cancel, then the readiness summary with the manifest hash, "Reveal in folder" and "Copy summary".
- Every action issues a `shuttle` command, echoed in the console. View models are core-free shell code, tested headless; on iPadOS (M14) the same view models drive the screens and the Export step writes a `.zip` to the share sheet.
- DESIGN draws `ShuttleExport.dc.html` with the forge components before SHELL starts: the five steps in light and dark themes, the error states (VAPWR, top mismatch, refused folder, symbolic link), the not-ready and ready summaries, and the File menu entry. Conformance table in `docs/design/m13-tapeout-shuttle-ui-conformance.md`.

### D12. Resource caps

| Resource | Cap | Behaviour at the cap | Row |
|---|---|---|---|
| Profile file | 1 MiB, depth 32, 4 096 array items, 4 096-byte strings | profile refused, `TAPEOUT-SHUTTLE` code naming the limit | Q-TAPEOUT-24 |
| Project profiles | 64 files | the rest ignored with one warning | Q-TAPEOUT-24 |
| `info.yaml` | 256 KiB, 4 096 lines × 4 096 bytes, depth 16; no anchors, aliases, tags, second document | read refused | Q-TAPEOUT-23, -24 |
| `doc/info.json` | 256 KiB, depth 32 | read refused | Q-TAPEOUT-24 |
| `MANIFEST.sha256` read back | 1 MiB, 16 384 lines | the folder is treated as unrecognised | Q-TAPEOUT-24, -30 |
| Package paths | relative; no `..`, `.`, empty segment, NUL, backslash, colon; 255 bytes per segment, 1 024 total; 256 entries | profile refused | Q-TAPEOUT-24 |
| `.zip` | 65 535 entries, < 4 GiB | export stops before the archive is written | Q-TAPEOUT-28 |
| Symbolic links | none on the path of a written file | export stops, nothing written | Q-TAPEOUT-30 |
| Gate-level netlist | the LVS Verilog reader's limits | its codes | — |
| GDS read back | the GDS reader's limits | its codes | — |

### D13. Golden-case plan (GOLDEN)

Cases in `tests/golden/TAPEOUT/` (rows in `CASES.md`, replacing PKG-01..08), generated by `tools/golden/authoring/shuttle_cases.py`. Inputs are small Hefesto-authored layouts per PDK (a Tiny Tapeout digital tile with an inverter chain; an analog tile with `ua[0]`; a Caravel wrapper with one macro inside the user area; a wafer.space 0.5×1 chip with a seal ring cell; an IHP OPA cell). Captures run only in CI, in the capture image with a new program-tool stage: tt-support-tools @ `9d13ff3e`, cf-precheck @ `fd84d3a6` (with the golden Caravel root it requires), gf180mcu-precheck @ `9b4e7dab`, Open-Silicon-MPW @ `18b9e30f`, ttsky-verilog-template @ `a42e6662`, KLayout 0.30.0 and Magic 8.3.694 (already pinned), coreutils and Python `zipfile` (image base). Each program tool is run on Hefesto's exported package in a `shuttle-validate` step of `golden-capture.yml`; its verdicts are the expected output.

| ID | Input | Oracle (reference) | Captures | Covers |
|---|---|---|---|---|
| TAPEOUT-SHUTTLE-01 | profiles: unknown key, schema error, non-manufacturable PDK, `../` path, over-deep JSON | hand-derived | accept/reject, codes | Program profile format; Package input limits |
| TAPEOUT-SHUTTLE-02 | sky130A TT `tiles: 1x1`, `2x2` | tt-support-tools `tech_data.py` and `tt_block_*_pg.def` DIEAREA read by Magic `def read` | die area, forbidden layers | Built-in program profiles |
| TAPEOUT-SHUTTLE-03 | pin template selection: analog with and without VAPWR, IHP digital, gf180 digital, sky130 digital | tt-support-tools `precheck.py` selection, run in CI on the same `info.yaml` | DEF path | Tiny Tapeout pin template selection |
| TAPEOUT-SHUTTLE-04 | `info.yaml` edit: change `tiles` and `top_module` of the template file, keep comments and an unknown key | tt-support-tools project loader accepts it; PyYAML `safe_load` equals the expected mapping; text diff limited to the edited lines (hand) | file, loader verdict | Tiny Tapeout metadata |
| TAPEOUT-SHUTTLE-05 | `uses_vapwr: true`, `analog_pins: 0`; missing pinout key; `top_module` without `tt_um_` | tt-support-tools messages | error texts | Tiny Tapeout metadata |
| TAPEOUT-SHUTTLE-06 | sky130A digital tile exported into a ttsky-verilog-template clone | tt-support-tools precheck on the package; Magic `gds write` and `lef write` of the same assembled top | file list, untouched `.github/`, precheck check names, order and verdicts, GDS (stream comparators), LEF (`lefdef_text`) | Package layout templates; Generated companion views; Reproduced program prechecks |
| TAPEOUT-SHUTTLE-07 | sky130A analog tile with `ua[0]`, VAPWR | hand-derived Verilog; tt-support-tools precheck (Analog pin check, Power pin check) | `src/project.v`, verdicts | Generated companion views |
| TAPEOUT-SHUTTLE-08 | ihp-sg13g2 digital `2x2` | tt-support-tools precheck (KLayout SG13G2 DRC included) | template DEF, verdicts | Tiny Tapeout pin template selection; Reproduced program prechecks |
| TAPEOUT-SHUTTLE-09 | ChipFoundry wrapper export | cf-precheck `topcell_check`, `xor`, `illegal_cellname_check`, `klayout_zeroarea` on the package | file list, verdicts | Built-in program profiles; Reproduced program prechecks |
| TAPEOUT-SHUTTLE-10 | ChipFoundry `verilog/gl/<top>.v` without `vccd1` | hand-derived | error | Generated companion views |
| TAPEOUT-SHUTTLE-11 | wafer.space 0.5×1 chip, `.gds.gz` | gf180mcu-precheck `--slot 0p5x1` CheckTopLevel, CheckSize | verdicts | Built-in program profiles; Final layout assembly |
| TAPEOUT-SHUTTLE-12 | wafer.space CoB without marker; complete CoB | gf180mcu-precheck `--cob`; hand-derived error | error, instance counts | Final layout assembly |
| TAPEOUT-SHUTTLE-13 | IHP export `IHP__OPA1234` | Open-Silicon-MPW `gen_structure.py` run for the same name in CI | tree (paths), `doc/info.json` keys and merged values | IHP Open-Silicon-MPW metadata |
| TAPEOUT-SHUTTLE-14 | TAPEOUT-SHUTTLE-06 package | coreutils `sha256sum` over the sorted file list | `MANIFEST.sha256` (bytes) | Package layout templates |
| TAPEOUT-SHUTTLE-15 | `.zip` of TAPEOUT-SHUTTLE-06 | Python `zipfile` listing and extraction compared with the folder; byte identity across three runs and the three CI platforms | archive bytes | Package layout templates |
| TAPEOUT-SHUTTLE-16 | readiness with the stub sign-off port and an unverified IHP fact; `hefesto-cli --shuttle` exit statuses | hand-derived (informative text) | summary text, exit status | Submission readiness summary; Shuttle export command; Program sources and verification |

Comparator `package_tree` (new): compares a package's sorted file list and per-file SHA-256 with the expected, reporting missing, extra and changed paths; text files can be compared with an existing comparator per path. Program-tool verdicts are stored as normalised JSON (check name, verdict) so tool log noise is not compared.

### D14. Fuzz targets and determinism

- Fuzz targets: `fuzz_shuttle_profile` (profile JSON), `fuzz_shuttle_info_yaml` (YAML subset, read and round-trip write), `fuzz_shuttle_ihp_info_json`, `fuzz_shuttle_manifest`, `fuzz_shuttle_paths` (path templates with placeholders). Each runs 10 minutes in the nightly fuzz job with no crash, leak or timeout. Seeds: the built-in profiles, the template `info.yaml`, a `gen_structure.py` `info.json`.
- Determinism: no wall clock in any package file (the GDS dates follow `gds-write`'s rule with `now` fixed from the project, the `.zip` time is fixed); no `std::unordered_*` iteration decides an order; every golden case runs on the three CI platforms against the same expected files. The IHP random digits are proposed, not written, until the user confirms; tests inject the random source.

### D15. Performance (PERF)

`hefesto-performance` gains "Shuttle export throughput" (ADDED in R3, append-only), measured by `bench/shuttle/` in a `shuttle-bench` job of `perf.yml`:

| Workload | Target |
|---|---|
| Tiny Tapeout sky130A 1x1 digital tile (≈ 20 000 shapes), `shuttle export` with the stub sign-off port | ≤ 1.0 s wall on the M3 Pro; callgrind instructions, the manifest hash left out (Q-TAPEOUT-340), ≤ 1.10 × (GDS write + LEF write of the same top) |
| ChipFoundry wrapper with 500 000 rectangles | ≤ 1.10 × the sum of its GDS, LEF and DEF writes (callgrind, the manifest hash left out); peak RSS ≤ 1.2 × that of the GDS, LEF and DEF writes in one session (Q-TAPEOUT-338; was: the GDS write alone) |
| Manifest hashing of a 200 MB package | ≥ 300 MB/s on the M3 Pro; ≥ 250 MB/s on the CI runner (gated, Q-TAPEOUT-340) |
| `.zip` of a 200 MB package | ≥ 50 MB/s on the M3 Pro |
| `shuttle validate` of the Tiny Tapeout package | ≤ 200 ms |
| Loading every built-in profile | ≤ 20 ms |
| Wizard step change (view model) | ≤ 100 ms |

Gates follow M7's rule: the recorded baseline + 2 % once recorded; the ratios above until then. The M1 Mac and iPad numbers are recorded, not gated.

**Manifest hash (Q-TAPEOUT-340, approved 2026-12-23 by the user, Option 1 of the D15 gate decision).** Callgrind's CPU model has no SHA extensions, so the manifest hash costs a fixed ~34 instructions per byte there (the AVX + BMI2 form): at least 52 M on the tile against the 51 M that 1.10 × leaves over its views. The export ratios therefore leave the hash out (`--toggle-collect` on the shuttle writer's `sha256_hex`, kept out of line), and hashing has its own gate: the "Manifest hashing" workload's wall-time throughput, ≥ 300 MB/s on the M3 Pro and ≥ 250 MB/s on the CI runner, about half the slowest of six runner runs of the current hash code (510..903 MB/s, perf runs 50947956011 to 51245679214). The 1.10 × ratios, the workloads and the baselines are unchanged.

### D16. Exit table

| Criterion | Evidence |
|---|---|
| Requirement coverage | `check_requirement_coverage.py --capability tapeout-shuttle-packages`: every requirement (15) has `[cap:][req:]` tests |
| Golden | TAPEOUT-SHUTTLE-01..16 replay on the three CI platforms with no deviation, or an approved one |
| Program prechecks | the `shuttle-validate` step passes on the exported packages of TAPEOUT-SHUTTLE-06, -08, -09, -11, -13 |
| Fuzz | the five D14 targets green in the nightly job |
| Input limits | one unit test per row of D12, both modes |
| Performance | D15 gates met with run ids |
| Ports | the sign-off, seal-ring and fill adapters landed, or each recorded as a stub with the parallel change's status; the stub cannot make a package `ready` (unit test) |
| Programs re-verified | each built-in profile's `verification` re-read within 14 days before exit; `shuttle-drift` reports no unhandled change |
| Desktop | wizard view-model tests; the conformance table signed off |
| Notices | `THIRD_PARTY_NOTICES.md` rows for bundled program data; `check_third_party_notices.py` |
| Specs and decisions | `openspec validate --all --strict`; `check_milestone_readiness.py --milestone M13` lists no `tapeout-shuttle-packages` entry |
| Documentation | `docs/roadmap.md` M13 status line, `CHANGELOG.md`, the user guide page "Exporting for a shuttle" |
| Not-implemented | no `CORE-NOTIMPL-011` path left in `tapeout/shuttle/` |

## Decisions this design depends on

All approved 2026-12-02 under the user's standing rule of 2026-12-02 (follow the recommendation), in `docs/decisions/open-questions/TAPEOUT.md`:

| Row | Approved option |
|---|---|
| Q-TAPEOUT-15 | profiles carry a verification record; facts read 2026-12-02 verified, others unverified; export allowed with unverified facts, listed in the summary |
| Q-TAPEOUT-18 | (a) IHP profile rewritten for Open-Silicon-MPW |
| Q-TAPEOUT-19 | (a) `chipfoundry-caravel`, sky130A, cf-precheck names and order |
| Q-TAPEOUT-20 | (a) wafer.space requires seal ring and fill in the layout |
| Q-TAPEOUT-21 | (a) Tiny Tapeout data stays at the pin; `shuttle-drift` job reports changes |
| Q-TAPEOUT-22 | (a) built-in, project and catalog profile sources behind `ProfileSource` |
| Q-TAPEOUT-23 | (a) native bounded YAML subset, round-trip |
| Q-TAPEOUT-24 | (a) the input limits of D12, both modes |
| Q-TAPEOUT-25 | (a) `SignoffPort` with a stub that is never ready |
| Q-TAPEOUT-26 | (a) seal-ring and fill ports; accept existing cells; `-draft` |
| Q-TAPEOUT-27 | (a) this change owns the profile model |
| Q-TAPEOUT-28 | (a) deterministic deflate ZIP writer |
| Q-TAPEOUT-29 | (a) template port order, bus collapsing, `inout` with warning |
| Q-TAPEOUT-30 | (a) target folder rules, atomic files, manifest last |
| Q-TAPEOUT-31 | (a) proposed random digits, `setdefault` merge |
| P-15, P-18 | profiles as data; KLayout items external on desktop (product.md) |

## Area contracts

### PROFILE: `hefesto/tapeout/shuttle/profile/`
`read_profile(std::string_view, const ProfileLimits&) -> diag::Outcome<ProgramProfile>`; `validate_profile(const ProgramProfile&, const pdk::Catalog*) -> diag::Outcome<void>`; `diff_profiles(const ProgramProfile&, const ProgramProfile&) -> ProfileDiff`; `select_tt_template(const ProgramProfile&, const tt::InfoYaml&) -> diag::Outcome<std::string>`; `ProfileRegistry` with `add(std::unique_ptr<ProfileSource>)`, `list()`, `find(std::string_view id_or_alias)`.

### META: `hefesto/tapeout/shuttle/meta/`
`yaml::parse(std::string_view, const yaml::Limits&) -> diag::Outcome<yaml::Document>`; `yaml::Document::set(path, value)`, `yaml::write(const Document&) -> std::string`; `tt::InfoYaml::from(const yaml::Document&)`, `tt::validate(const InfoYaml&, const ProgramProfile&) -> std::vector<diag::Diagnostic>`; `ihp::InfoJson::merge(const nlohmann::json& existing, const ihp::Defaults&) -> diag::Outcome<InfoJson>`, `ihp::validate(const InfoJson&, std::string_view gds_top, const ProgramProfile&)`.

### PACKAGE: `hefesto/tapeout/shuttle/package/`
`expand_paths(const ProgramProfile&, const Placeholders&) -> diag::Outcome<std::vector<PlannedFile>>`; `inspect_target(const std::filesystem::path&, const ProgramProfile&) -> diag::Outcome<TargetKind>`; `AtomicPackageWriter` (`write(path, bytes)`, `commit_manifest()`, cleanup in the destructor); `assemble_top(...)`; `write_verilog_blackbox(...)`; `check_gl_power_pins(...)`; `write_manifest(...)`; `write_zip(...)`; `export_package(...)`, `validate_package(...)`, `build_readiness(...)`.

### Ports: `hefesto/tapeout/shuttle/ports/`
`SignoffPort`, `SealRingPort`, `FillPort`, `ShuttlePorts`, `stub_ports()`, the scripted test ports (D4).

### CMD: `hefesto/tapeout/shuttle/cmd/`
`register_shuttle_command(cmd::Registry&)`; `run_cli_shuttle(const CliShuttleOptions&, editor::EditorState&) -> int`.

## As landed: round 2 (2026-12-06)

- PACKAGE (tasks 6.1-8.5): `package/fs/` (paths, target, atomic writer), `package/archive/` (manifest, `.zip`), `package/views/` (assembly, in-memory layout views, Verilog), `package/validate/` (GDS scan, validation, sign-off mapping, readiness), `package/export.cpp` and `export_files.cpp`, `package/templates.hpp` (IHP TRL templates embedded at configure time). Codes TAPEOUT-SHUTTLE-300..329.
- META (task 8.1): `meta/ihp/info_json` with codes 240..246; the merge reproduces the TAPEOUT-SHUTTLE-13 capture of `gen_structure.py` byte for byte.
- CMD (tasks 9.1, 9.2): the four subcommands with Tcl-dict results and codes 400..403; `run_cli_shuttle` takes a cell loader and the command subtree loader (`app.cpp`).
- FUZZ (task 9.3): `fuzz_shuttle_ihp_info_json`, `fuzz_shuttle_manifest`, `fuzz_shuttle_paths`.
- Decisions raised: Q-TAPEOUT-156 to -164 (approved 2026-12-06 under the standing rule). The design changes they make: the earlier manifest is removed before the first write (D9); the assembled top is a scratch cell only when a port adds geometry (D7); every GDS date is the epoch in UTC (D14).
- Ports: the stubs remain; no adapter was written to the parallel sealring, fill and signoff APIs, which are not on main (task 11.1).
- Not done in round 2: the Hefesto-package golden captures (task 8.6) and the wizard (tasks 10.2, 10.3, R3).

## As landed: round 3 (2026-12-17)

- INTEGRATION (task 11.1, Q-TAPEOUT-330..332): `ports/signoff_adapter.{hpp,cpp}` `ChecklistSignoffPort` runs `tapeout::signoff::run_signoff` with the default evaluator table on the written package GDS through the session's file system (the local one without a session; review fix of round 3) and maps the run to the profile's checks (`checklist_item_id`, `to_checklist_profile`; the checklist's interim `ChecklistProfile` of Q-TAPEOUT-65 is mapped, not edited; its retirement stays with the sign-off change at the M13 exit). `SignoffRequest::report_base` (additive) puts the run folder at `<project>/signoff` or `<folder>.signoff`. `ports/sealring_adapter.{hpp,cpp}` `SealRingSessionPort` runs `sealring::place::seal_into` on the assembled top in the command's session and moves the ring into it; unavailable for gf180mcu until the native generator lands (it landed in the round-3 integration, m13-tapeout-sealring task 7.1, so the port is available for gf180mcu too; test `adapters_test.cpp` "a gf180mcu session's seal-ring port is available"). `ports/session_ports.cpp`: `default_ports()` (CLI) = checklist adapter + seal-ring and fill stubs; `session_ports(ctx, editor, ring_dir)` (the `shuttle export` command) = checklist adapter with the session's services + seal-ring adapter + fill stub. FillPort stays the stub (m13-tapeout-fill's generation lands in parallel this round); the exit table (D16) records it. Assembly passes a required step on an existing matching cell even with an available port.
- SHELL (task 10.2, Q-TAPEOUT-333): `src/shell/desktop/src/shuttle_wizard_model.{hpp,cpp}` (five steps, Next and Export enabling, the `shuttle` command lines, Copy summary, Reveal in folder), File > "Export for Shuttle…" added disabled until the main window opens the wizard (the dispatch hook in `m4_window.cpp` is outside this change). The Raven views (task 10.3) are not built: this Mac has no Vulkan SDK for the desktop target.
- META/CMD (Q-TAPEOUT-334): `yaml::typed_scalar`; `shuttle metadata set` keeps booleans and integers plain.
- PACKAGE: the package LEF keeps a power pin's `USE` line after `DIRECTION` (it was inserted before it); found by the TAPEOUT-SHUTTLE-06 LEF replay.
- GOLDEN (tasks 3.7, 7.3, part of 8.6): in-process replays of TAPEOUT-SHUTTLE-03 and the TAPEOUT-SHUTTLE-06 LEF (`tests/unit/tapeout/shuttle/cmd/golden_replay_test.cpp`); the program-tool stage gains CPython 3.12 (python-build-standalone 20250317), `venv-tt` and `venv-cf` (Q-TAPEOUT-101 (a)) and gf180mcu-project-template @ `d99f6e1b`; `shuttle_validate.py` runs the prechecks with those interpreters; gf180mcu-precheck needs LibreLane (Q-TAPEOUT-337). `shuttle130.tech` lists `met1`..`met5` first in its `lef` section and writes met4 labels as sky130A does (text on 71/5, port geometry on 71/16); 06 writes Magic's LEF before its GDS (Magic's `gds write` rewrites label text in place, which Hefesto does not, Q-MASK-208); 06 re-captured in run 50251289714 and matched by the exported package. Not done: the Hefesto-package captures (06 precheck, 07-12, 15), which need hefesto-cli and a sky130A PDK_ROOT in the shuttle-validate job.
- PERF (task 12.1): `bench/shuttle/shuttle_bench.py` and `shuttle_gate.py` (D15 workloads; instruction ratios on the runner, M3 Pro wall-time targets reported elsewhere), the `shuttle-bench` job appended to `perf.yml`, the ADDED requirement "Shuttle export throughput" of `hefesto-performance`. Continued 2026-12-18: the bench loads `sky130A.tech` by name beside its part files (an absolute path lost the includes, and every workload had measured nothing) and fails a script that writes no output; callgrind leaves out the sign-off checklist run (the stub sign-off port of D15, Q-TAPEOUT-339); the export hashes the layout once, reads package files in one read and scans the GDS in 1 MiB blocks. Run 50285976396: tile 1.41 ×, wrapper 1.18 × the views (gates fail), wrapper peak RSS 1.01 ×, hash 338 MB/s and zip 311 MB/s on the runner; the remaining excess is mostly `pdk::Sha256` (about 70 instructions per byte), an open item for the `pdk` area. No baseline recorded.
- INTEGRATION (task 11.3, Q-TAPEOUT-335): `.github/workflows/shuttle-drift.yml` and `tools/golden/shuttle_drift.py`.
- PROFILE (task 11.2, Q-TAPEOUT-336): the PDK catalog has no `programs` index on main; `CatalogProfileSource` is a later item.
- Decisions raised: Q-TAPEOUT-330 to -339, approved 2026-12-17 under the standing rule; Q-TAPEOUT-340 (the manifest hash out of the export ratios, hashing gated by its throughput; D15), approved 2026-12-23 by the user (Option 1 of the D15 gate decision).

**As landed in round 4 (2026-12-31).** `ports/fill_adapter.{hpp,cpp}` `FillSessionPort` replaces the fill stub in `session_ports()`: a current fill is kept, otherwise the PDK's default recipe fills the assembled top. The checklist adapter registers the seal ring and density providers and, when the export knows it, the fill status (`SignoffRequest::fill`, `FillFreshness`). `run_cli_shuttle` takes the session's command context, so `hefesto-cli --shuttle` runs with the same ports as the command. Open: Q-TAPEOUT-343 (proposed).
