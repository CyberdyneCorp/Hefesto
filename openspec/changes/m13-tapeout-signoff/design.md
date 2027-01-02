# Design: M13 tapeout sign-off checklist (tapeout-signoff-checklist)

> Drafted 2026-12-02 against origin/main 4a3c709a. **Every decision this design cites (Q-TAPEOUT-53 to Q-TAPEOUT-69) was approved on 2026-12-02 with the recommended option** under the user's standing rule of 2026-12-02; Q-TAPEOUT-1 (P-18) and Q-TAPEOUT-14 were resolved before. Gate G0 passed on 2026-12-02 (tasks section 1).

## Context

See proposal.md for the motivation and the current state of the code. The conventions of M0–M10 hold:
- SPDX headers.
- Catch2 tags `[cap:tapeout-signoff-checklist][req:<exact requirement heading>]`.
- Per-area diagnostic tables `AREA-TOPIC-NNN` in `docs/diagnostics/codes/<area>.md`.
- Cognitive complexity of at most 15 per function in the core and 8–12 in the shell view models, measured with the cognitive-complexity skill. The XML pull reader's token switch may go to 25; irreducible functions are flagged in the pull request.
- No UI, GPU, Raven or process headers in the core (`scripts/check_core_includes.py`). Process execution stays behind interfaces the hosts implement.
- Golden expected outputs are captured only in CI (`golden-capture.yml`), never on a developer machine.
- Crashes, undefined behaviour and hangs are fixed in both `magic-compat` modes. Every requirement of this capability is `native`, so no compat branch exists; behaviour is the same in both modes and the Magic DRC item uses the session's mode for the DRC engine itself.

What is particular to this change:

1. **It checks a file, not the editor.** Every item reads the submitted file (GDS, `.gds.gz` or OASIS), identified by its bytes. The structural items read records; the engine items read the file back into an isolated session.
2. **It is an orchestrator.** Most items reuse engines that exist (DRC, antenna, LVS, LEF/DEF readers) or are built in parallel (density, fill, seal ring). The design's job is the run model, the interfaces, the reports and the evidence trail, kept small.
3. **External KLayout.** P-18 makes the KLayout decks gating for gf180mcu and IHP and part of sky130. They run as a user-installed process on desktop; on iPadOS they are `not-run` until a matching report is attached.
4. **Four parallel tapeout changes.** The `tapeout` core area does not exist. This change, `m13-tapeout-fill`, `m13-tapeout-sealring` and `m13-tapeout-shuttle` all need it, so its shell is defined for additive merges (D3).

## Goals / Non-Goals

**Goals:**
- Every requirement of `tapeout-signoff-checklist` (26 after the ADDED requirements), with each item's semantics as specified and the program check names of the profile.
- Results the user can trust: no item passes without having checked; stale results never count toward `ready`.
- Deterministic reports apart from the `timing` objects, byte-identical on Linux x86_64, Linux aarch64 and macOS arm64.
- A `signoff` command, a headless CLI mode with CI exit codes, and a desktop panel.
- Interfaces that the shuttle, fill and seal ring changes implement or call without editing this change's files.

**Non-Goals:** the items listed under "Non-goals" in proposal.md.

## Decisions

### D1. Gates, rounds and how spec changes are recorded

The decisions were approved before planning finished, so the spec amendments went straight into the living spec (the M7/M8 way): `openspec/specs/tapeout-signoff-checklist/spec.md` gained 11 ADDED requirements, no existing text changed, and this change sets `skip_specs: true` with no delta files (openspec 1.13 fails `--strict` on deltas beside `skip_specs`, as M9 and M10 found).

| Gate | Passes when | Unlocks |
|---|---|---|
| G0 decisions | Q-TAPEOUT-53..69 have `Status: approved` and `Resolution:` lines; the spec is amended; `openspec validate --all --strict` passes; `check_milestone_readiness.py --milestone M13` lists no `tapeout-signoff-checklist` entry | everything (passed 2026-12-02) |
| G1 golden | TAPEOUT-SIGNOFF-01..22 authored (round 1) and captured in CI (`golden-capture.yml`, D12) | the golden-replay checks of each item task; never the unit-tested implementation |
| Exit | D16 | the sign-off checklist part of M13 |

| Round | Work |
|---|---|
| R1 | SCAFFOLD; MODEL; STRUCT; REPORT; GOLDEN authoring and capture; DESIGN board; the fuzz targets of the round-1 readers |
| R2 | LAYERS (XML reader, `.lyp`, layer item, export-dependent findings); ENGINE (sign-off session, Magic DRC, antenna); PROVIDERS (interfaces, fallbacks, LVS adapter); PINS; WAIVE; KLAYOUT (core: invocation, import, attach); CMD (command and CLI mode) |
| R3 | HOSTS (`ExternalToolRunner` implementations); SHELL (view model, panel, marker overlay, menu entries); PERF |
| R4 | INTEGRATION: provider hook-ups for whichever parallel changes have landed, golden replay on three platforms, exit table |

Rounds 3 and 4 may merge into one round if the parallel changes have landed by then.

**As landed in round 2 (2026-12-06), and what moved.** Every R2 workstream landed, and HOSTS' POSIX `ExternalToolRunner` came forward from R3 (the CLI needs it for the KLayout items, which run in CI only, P-18). The Sign-off panel landed as a view model only; its Raven view, marker overlay and menu entries stay with SHELL in **R3**, with PERF. The review fix added Q-TAPEOUT-249 (pin reader limits, `fuzz_signoff_pins`) and TAPEOUT-SIGNOFF-605 (report writes that fail are reported).

**As landed in round 3 (2026-12-17).** HOSTS' desktop runner, SHELL's panel, overlay and menu entries, and PERF landed, with INTEGRATION 18.1 pulled forward where the APIs were on main (program profiles, the seal ring and density providers) and 18.2 (settings, notices, contributor page). The panel needs the main window to construct it (an INTEGRATION edit); see "As landed in round 3" below.

### D2. Licence boundary

- **Program prechecks** (tt-support-tools, mpw_precheck, gf180mcu-precheck, Apache-2.0) are read-only references. The spec's messages and the Magic DRC report layout follow them; no code is copied. The golden `signoff-ref` step (D12) runs their check functions in the capture image only, as a reference, never in Hefesto.
- **KLayout** (GPL) is never linked, bundled or vendored (P-18). Hefesto starts the user's `klayout` as a separate process and reads its `.lyrdb` output, a data file. The capture image's KLayout 0.30.0 (already pinned for the OASIS cases) produces the deck references.
- **PDK decks and `.lyp` files** are read from the user's pinned PDK at run time, never copied into Hefesto.
- **No new linked dependency.** JSON uses `nlohmann_json`, already linked by the core. The XML reader is Hefesto code (D9): no libxml2 or expat.

### D3. Layout of the code, workstreams and ownership

New core area `tapeout` (diagnostic prefix `TAPEOUT-`, `docs/diagnostics/codes/tapeout.md`), shared with `m13-tapeout-fill`, `m13-tapeout-sealring` and `m13-tapeout-shuttle`. This change owns `src/core/{include/hefesto,src}/tapeout/signoff/**` and nothing else under `tapeout/`.

**The shared area shell.** Whichever tapeout change merges first creates:
- `src/core/src/tapeout/sources.cmake`: includes `codes.cpp` and `not_implemented.cpp`, then `foreach(_sub IN ITEMS fill sealring signoff shuttle)` with `if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/${_sub}/sources.cmake")` around each include;
- `src/core/src/tapeout/codes.cpp`: the area table assembled from `#if __has_include("tapeout/<sub>/codes.inc")` blocks for the same four names;
- `src/core/src/tapeout/not_implemented.cpp` and `include/hefesto/tapeout/not_implemented.hpp`: `tapeout::not_implemented`, answering `CORE-NOTIMPL-011` ("an M13 tapeout command or function declared before its workstream landed it", the wording of the shuttle plan; the next free number if 011 is taken on origin/main by then, recorded in the scaffold commit; retired at the M13 exit by the last of the four changes);
- the `tapeout` entry in `HEFESTO_CORE_AREAS`, the area row in `diag/codes.cpp` (array size + 1), `area_codes::tapeout()` and the `CORE-NOTIMPL-011` row.

(Amended in the round 1 fix pass: the shell has no `not_implemented.cpp`; each change keeps its CORE-NOTIMPL-011 helper in its own subdirectory, so the shell is byte-identical in the four changes. See "As-landed scaffold contracts".)

If the shell is already on main when SCAFFOLD starts, SCAFFOLD adds only what is missing for `signoff` (one list item, one `__has_include` block) and nothing else. If another change picked a different shell, SCAFFOLD adapts to it and records the difference in "As-landed scaffold contracts". `docs/diagnostics/codes/tapeout.md` has one section per change; this change owns "Sign-off".

Diagnostic codes: `TAPEOUT-SIGNOFF-NNN`, one `codes.inc` per subdirectory, in fixed ranges so that workstreams never collide: MODEL 001–099, STRUCT 100–199, LAYERS 200–249, ENGINE 250–299, KLAYOUT 300–399, PROVIDERS 400–449, PINS 450–499, WAIVE 500–549, REPORT 550–599, CMD 600–649, VIEW 650–699.

| Module | Path (`src/core/{include/hefesto,src}/tapeout/signoff/…`) | Owner |
|---|---|---|
| Item, result, severity, category, marker, message types | `model/` | MODEL |
| Interim `ChecklistProfile` (Q-TAPEOUT-65, retired at M13 exit), the reader of the shuttle profile model once on main, generic profile data, JSON load and validation | `profile/`, `assets/tapeout/signoff/profiles/` | MODEL |
| Run key, fingerprints, staleness, order and stop rule, `ready`, `run_signoff` orchestration, provider registry | `run/` | MODEL |
| Element-event interface, GDS and OASIS sources, structure table, items 1–5, 7, 8, fill and seal ring presence | `structure/` | STRUCT |
| XML pull reader | `xml/` | LAYERS |
| `.lyp` reader, grid table, layer item, export-dependent findings | `layers/` | LAYERS |
| Sign-off session (fresh editor state, pinned technology, read-back) | `session/` | ENGINE |
| Magic DRC item and its text report | `drc/` | ENGINE |
| Antenna item | `antenna/` | ENGINE |
| `ExternalToolRunner`, deck invocation, `.lyrdb` import, sidecar, attach | `klayout/` | KLAYOUT |
| Provider interfaces, fallbacks, LVS adapter | `providers/` | PROVIDERS |
| Pin and power-pin items | `pins/` | PINS |
| Waiver store | `waivers/` | WAIVE |
| Run folder, `results.{json,md,xml}`, `latest.json`, read-back | `report/` | REPORT |
| `signoff` command | `cmd/` | CMD |
| Panel view model (toolkit-free) | `view/` | SHELL |

| Workstream (tasks.md section) | Requirements | Owns (may edit) |
|---|---|---|
| DECIDE (1) | — | `docs/decisions/open-questions/TAPEOUT.md` rows Q-TAPEOUT-53..69, the living spec `tapeout-signoff-checklist`, `docs/specs-index.md` (regenerated) |
| SCAFFOLD (2) | — | the `tapeout/signoff/` skeleton; the shared area shell and registrations of this section (append-only); `docs/diagnostics/codes/tapeout.md` "Sign-off" section; `tests/unit/CMakeLists.txt` and `tests/fuzz/CMakeLists.txt` entries |
| MODEL (3) | "Checklist model", "Default check order", "Sign-off input identity and freshness" (run key and staleness), "Checklist profiles" (type, generic profiles), "Sign-off run isolation and execution" (order, cancel) | `model/`, `profile/`, `run/`, `assets/tapeout/signoff/profiles/` |
| STRUCT (4) | "Top-cell rules", "Cell-name legality and uniqueness" (record parts), "Boundary and size", "Zero-area and off-grid geometry", "Density, fill and seal ring items" (record-based presence), "Sign-off input safety and limits" (GDS pass) | `structure/` |
| REPORT (5) | "Sign-off reports", "Run folders and report details" | `report/` |
| GOLDEN (6) | TAPEOUT-SIGNOFF-01..22 | `tests/golden/TAPEOUT/TAPEOUT-SIGNOFF-*`, the TAPEOUT-SIGNOFF rows of `tests/golden/TAPEOUT/CASES.md` (replacing SO-01..16), `tools/golden/authoring/signoff_cases.py`, `tools/golden/compare/signoff_results.py`, the `signoff-ref` step and pins (append-only) in `golden-capture.yml`, `tools/golden/container/`, `tools/golden/pins.toml` |
| DESIGN (7) | `hefesto-design-system` patterns of the panel | `docs/design/mockups/Signoff.dc.html`, `docs/design/m13-tapeout-signoff-ui-conformance.md`, the mockups `README.md`/`canvas.json` rows |
| LAYERS (8) | "Layer-map sanity", "Export-dependent findings", "Checklist profiles" (grid, `.lyp`) | `xml/`, `layers/` |
| ENGINE (9) | "Magic DRC sign-off run", "Antenna check item", "Sign-off run isolation and execution" (session) | `session/`, `drc/`, `antenna/` |
| PROVIDERS (10) | "Density, fill and seal ring items", "LVS item", "Results from other capabilities" | `providers/` |
| PINS (11) | "Pin and power-pin checks" | `pins/` |
| WAIVE (12) | "Waivers", "Waiver store" | `waivers/` |
| KLAYOUT (13) | "Position on KLayout DRC decks", "KLayout deck invocation and report import" | `klayout/` |
| CMD (14) | "Sign-off command and headless mode" | `cmd/`, `src/cli/signoff_mode.{hpp,cpp}`, the `--signoff` lines of `src/cli/options.cpp` and `src/cli/app.cpp` (append-only), the `cmd/all_commands.cpp` line |
| HOSTS (15) | the process side of "KLayout deck invocation and report import" | `src/cli/external_tool_runner_posix.{hpp,cpp}`, `src/shell/desktop/src/signoff_tool_runner.{hpp,cpp}` |
| SHELL (16) | "Sign-off panel" | `view/`, `src/shell/desktop/src/signoff_{panel,panel_model,markers}*.{hpp,cpp}`; Window > Sign-off in `menu_bar_model.cpp` (append-only); named exception: the "Sign-off" row of `drc_panel.cpp`/`drc_models.cpp` (enable it and open the panel; no other line) |
| PERF (17) | `hefesto-performance` targets of D14 | `bench/signoff/`, the `signoff-bench` job in `perf.yml` (append-only) |
| INTEGRATION (18) | exit | `docs/roadmap.md`, `CHANGELOG.md`, `README.md`, `THIRD_PARTY_NOTICES.md` (append-only), `docs/contributing/signoff.md`, the settings key rows (D8) |

**Parallel efforts and their areas (no overlap):**

| Effort | Owns | Contact with this change |
|---|---|---|
| M9 round 7 (simulation) | `src/core/**/sim/**` | none |
| M9 round 8 (LVS) | `src/core/**/lvs/**` | PROVIDERS calls the `lvs` command and reads the JSON file of `lvs-reports`; never edits `lvs/` |
| M10 plot/route round 4 | `plot/`, `route/`, `display/export/`, their shell files | shared files only (`menu_bar_model.cpp`, `perf.yml`, `CHANGELOG.md`) |
| `m13-tapeout-fill` | `tapeout/fill/**` | `DensityProvider` and `FillStatusProvider` (D6): a thin adapter in `providers/` over the fill change's public density and fill-status queries once they are on main (or the fill change's own implementation, if it lands one first); KLayout density decks stay checklist items (Q-TAPEOUT-51) |
| `m13-tapeout-sealring` | `tapeout/sealring/**` | `SealRingProvider`: a thin adapter in `providers/` over `tapeout::sealring::find_seal_ring` (Q-TAPEOUT-42) once on main |
| `m13-tapeout-shuttle` | `tapeout/shuttle/**` | owns the program profile model (Q-TAPEOUT-27), which MODEL reads read-only, and the `SignoffPort` (Q-TAPEOUT-25), whose adapter in `tapeout/shuttle/ports/` calls `run_signoff` and maps `RunResult` to `SignoffSummary`; this change asks it for the additive optional profile fields of Q-TAPEOUT-65 |

**Merge protocol for shared files.** Every edit is additive: new rows, list items, includes, jobs or menu entries; no reordering or reformatting of other lines; each shared-file edit in its own commit. The second change to merge rebases and keeps both sides. Rows of `TAPEOUT.md` are appended; before pushing, fetch `origin/main` and renumber this change's new rows if another push took the numbers.

### D4. The run model (MODEL)

- `Result` = `pass | fail | warning | waived | not_applicable | not_run | external`; `Severity` = `blocking | warning`; `Category` as the spec.
- **Profiles (Q-TAPEOUT-65, following Q-TAPEOUT-27).** The program profile model is the shuttle change's (`hefesto/tapeout/shuttle/profile/profile.hpp`), read-only here. Until that header is on main, `profile/` holds an interim `ChecklistProfile` with only the fields the checklist reads, named as in the program profile JSON (`pdk`, `top`, `slots`, `layers`, `requires`, `checks`, plus the optional `manufacturing_grid_nm`, per-check `informational`, `seal_ring{marker_layer, cells}` and `pin_template`), and a JSON reader for the same field names, so that a file valid for one is valid for the other. Once the shuttle header is on main, `profile/` gains `from_program_profile(const shuttle::ProgramProfile&) -> ChecklistProfile` and the JSON reader delegates to the shuttle reader; INTEGRATION retires the interim reader at the M13 exit. The optional fields the program format lacks are requested from the shuttle change as additive fields (an open item in each round summary until they land); the built-in per-family table (D9) supplies them meanwhile. The three generic profiles are data files in the program profile format under `assets/tapeout/signoff/profiles/generic-<family>.json`, embedded at configure time like the plot assets.
- An item has a stable id (`top-cell`, `top-name`, `units-origin`, `boundary`, `cell-names`, `layers`, `zero-area`, `off-grid`, `seal-ring`, `fill`, `density`, `pins`, `power-pins`, `magic-drc`, `klayout:<deck-id>`, `antenna`, `klayout-antenna`, `lvs`, `em-ir`), a kind (which function evaluates it) and its profile data.
- The default order is the spec's 17-item list; the profile may drop optional items, add items and reorder. A blocking failure of items 1–3 (`top-cell`, `top-name`, `units-origin`) makes every later item `not_run` with "not run: <id> failed"; any other failure continues.
- `ready` = state `complete`, every blocking item `pass` or `waived` by a matching, non-lapsed waiver on a waivable item, no item stale. Deck items that are `external` or `not_run` are not `pass`.
- **Run key and freshness (Q-TAPEOUT-53, -54).** `RunKey{input_sha256, decompressed_sha256?, pdk{family, variant, version_hash}, profile{id, version}}`. Each `ItemResult` carries `fingerprint`: a sorted list of `(name, value)` pairs (file SHA-256s, deck path, `-rd` variables, KLayout version). `staleness(const RunResult&, const CurrentInputs&)` returns, per item, `fresh | stale_run_key | stale_fingerprint`. The SHA-256 is `pdk/sha256.hpp` (exists). The "open layout differs" flag is computed by the view model from the session's edit generation recorded at export, never stored in the run.
- **Orchestration.** `run_signoff(const RunRequest&, RunContext&) -> diag::Outcome<RunResult>` evaluates items one after another (Q-TAPEOUT-57), calls `RunContext::progress(item, k, n)`, checks the cancel flag between items and passes it into engines that take one; the result is written through REPORT after each item, so a crash leaves an `incomplete` run on disk.
- **Provider registry.** `ProviderRegistry` (owned by the caller's `RunContext`; the CLI and desktop build one at start-up and each parallel change adds its registration function to it) maps item kinds to providers (D6).

### D5. Structural items (STRUCT)

- **Element events.** `ElementSink` receives `begin_structure(name)`, `reference(name, transform, columns, rows, spacing)`, `boundary/box/path/text(layer, datatype or texttype, points)`, `end_structure()`, `units(user, db)`. Two sources: `scan_gds(ByteSource&, const ScanLimits&, ElementSink&)` over `gds/stream/RecordReader` (plain or gzip, the `gds-read` record limits) and `scan_oasis(...)` over the M6 OASIS codec's decoded cells (Q-TAPEOUT-53). Neither imports into the database.
- **Structure table.** Names, references with transforms, per-structure local bounding boxes (in database units, `int64`), layer pairs used, duplicate STRNAME counts. Memory: O(structures + references) (Q-TAPEOUT-58).
- **Top cell.** Structures referenced by none; the top bounding box is the transform closure of local boxes, memoised per structure (no flattening).
- **Items.** Top-cell rules and units/origin; boundary and size (die area in integer nm, truncating µm·1000; "Shapes outside project area" versus "Boundary layer doesn't cover project area"; boundary-layer rectangle equality; the wafer.space slot formula as a pure function with the four slot sizes unit-tested); cell names (`#`, `/`, 32-character limit, duplicate STRNAME, case-only collisions of different content compared by a per-structure content hash, the profile prefix rule with PDK library names exempt, the library names coming from the pinned PDK's `libs.ref` directory names); zero-area BOUNDARY or BOX, all-equal PATH points; off-grid vertices against the grid of D9; fill and seal ring presence (Q-TAPEOUT-64).
- **Offenders.** Each with structure, layer and coordinates; at most 100 000 listed per item, the rest counted (Q-TAPEOUT-63).
- **Messages.** The spec's texts are constants in one table per item, unit-tested word for word.

### D6. Interfaces to other capabilities (PROVIDERS)

In `tapeout/signoff/providers/provider.hpp`:

```cpp
struct ProviderInput {
  const RunRequest& request;     // input path, profile, extra files
  const StructureTable& records; // from the structural pass
  SignoffSession* session;       // read-back session, nullptr before ENGINE runs
  const std::atomic<bool>& cancel;
  platform::Path evidence_dir;   // signoff/<run-id>/<item-id>/
};
struct ProviderOutcome {
  Result result;
  std::vector<Message> messages;
  std::vector<Marker> markers;
  std::vector<std::string> evidence; // relative to the run folder
  Fingerprint fingerprint;
};
class DensityProvider    { public: virtual ~DensityProvider() = default;    virtual ProviderOutcome run(const ProviderInput&) = 0; };
class FillStatusProvider { public: virtual ~FillStatusProvider() = default; virtual ProviderOutcome run(const ProviderInput&) = 0; };
class SealRingProvider   { /* same */ };
class LvsProvider        { /* same */ };
class ReliabilityProvider{ /* same */ };
```

- Fallbacks when none is registered (Q-TAPEOUT-64): density and EM/IR `not_run` with `TAPEOUT-SIGNOFF-401`; fill presence from the record table, freshness `warning`; seal ring from the record table by the recognition rule of `tapeout-seal-ring` "Seal ring recognition" (Q-TAPEOUT-42): an instance of a recipe top cell (`advSeal_6um_gen`, `sealring_complete`, the gf180mcu reference's top cell, or a cell in the profile's list) or, for gf180mcu, shapes on `GUARD_RING_MK` 167/5 anywhere in the top hierarchy.
- **LVS adapter (built here).** `LvsCommandProvider` runs `lvs` in the sign-off session with the setup file from the pinned PDK (`libs.tech/netgen/<variant>_setup.tcl`) and the reference netlist of the request, writing the JSON file of `lvs-reports` into the evidence folder, then reads that file (D13 limits) and passes only on the unique-match classification of `lvs-reports` "Result classification". Until M9 round 8 lands the JSON writer, its unit tests use committed JSON fixtures written to the documented format, and the provider's file reader is the only part they exercise.
- **What the parallel changes' providers do (their approved rows).** The seal ring provider calls `tapeout::sealring::find_seal_ring` on the sign-off session's read-back (Q-TAPEOUT-42). The fill provider reports freshness from the fill digest `HEFESTO_FILL_DIGEST` (Q-TAPEOUT-48), which lives on the project layout, so it is `fresh` or `stale` only when the run starts from a session that has the project's top cell loaded and its export record matches the input (D9); otherwise the `warning` fallback stays. The density provider runs the density rules in-process on the read-back and links its report files (Q-TAPEOUT-50) as evidence; a density report produced earlier is never taken as a result, because it does not identify the file it measured. The KLayout density decks are ordinary deck items of this checklist (Q-TAPEOUT-51); the Fill & Density panel may read their latest results through `report::read_latest`.

### D7. Engine items (ENGINE)

- **Sign-off session (Q-TAPEOUT-57).** `SignoffSession::open(const RunRequest&, const pdk::PinnedVersion&, services)` builds a fresh `EditorState` with its own command registry and task executor, loads the pinned PDK's technology (`pdk::PdkManager` resolves the tech path; the private per-run PDK root of D8), and reads the input back with `gds read` (mask hints on) or `oasis read`. It never touches the user's session.
- **Magic DRC item.** In the session: `load <top>` expanded, `drc euclidean on`, `drc style drc(full)`, `drc check` on the whole cell (waiting for completion with the session's cancel flag), then the structured result of `drc listall why`. The text report of the spec (`<top>`, separators, `" %.3f %.3f %.3f %.3f"` with the output scale, `[INFO]: COUNT: <n>`, `[INFO]: Should be divided by 3 or 4`) is written by `format_magic_drc_report`, a pure function golden-tested against Magic running tt's `magic_drc.tcl` (TAPEOUT-SIGNOFF-09). Numbers go through the same `%.3f` formatting helper the DRC area uses for Magic output. Markers are the error rectangles, rule = why text.
- **Antenna item.** `extract all` then `antennacheck` in the session; violations become markers; severity per profile (gating on sky130, advisory `warning` on gf180mcuD).
- The unread input layers of Q-TAPEOUT-59 are the read-back's "unknown layer" messages, collected by ENGINE and handed to LAYERS.

### D8. KLayout items (KLAYOUT, HOSTS)

- **`ExternalToolRunner`** (in `klayout/runner.hpp`, core, interface only): `supported()`, `run(const ToolRequest&, const std::atomic<bool>& cancel, std::chrono::seconds timeout) -> diag::Outcome<ToolOutcome>`; `ToolRequest{program, args, working_directory, environment additions, stdout_path, stderr_path}`; `ToolOutcome{exit_code, timed_out, cancelled, stdout_tail, stderr_tail}` (1 MiB tails). HOSTS implement it with `posix_spawn`, a new process group, a polling wait that honours cancel and timeout, `SIGTERM` to the group then `SIGKILL` after 5 s. iPadOS and the core default report unsupported.
- **Invocation (Q-TAPEOUT-61).** `build_deck_invocation(const DeckSpec&, const RunPaths&, std::string_view top) -> diag::Outcome<ToolRequest>`: validates names and values, rejects reserved names, resolves the deck under the per-run PDK root, sets `PDK_ROOT` and `PDK` in the environment additions. Executable from the setting `signoff.klayout_path` or `klayout`; `klayout -v` once per run.
- **Per-run PDK root (Q-TAPEOUT-14).** `<project cache>/signoff-pdk/<run-id>/<variant>` holding symlinks into the pinned version; created before the first deck and removed after the run (kept on failure for debugging, removed by the next run). If the PDK manager already offers such a root by then, KLAYOUT uses it instead.
- **Import (Q-TAPEOUT-62).** `read_lyrdb(ByteSource&, const LyrdbLimits&) -> diag::Outcome<ReportDb>` on the XML reader of D9: categories (nested names joined with `.`), cells, items with values `box: (x1,y1;x2,y2)`, `polygon: (…)`, `edge`, `edge-pair`, `path`, `text`; µm to database units with half-away-from-zero rounding. `classify(ReportDb, informational)` gives the item result. `write_sidecar` / `read_sidecar` for `<report>.meta.json`; `match_attached(ReportDb, sidecar?, original_file_size?, input)` implements the accept rule and returns the refusal reason otherwise.
- On a platform without a runner, or without `klayout`, a deck item is `not_run` with the message of the spec's "gf180 on iPad" scenario.

### D9. Layer items (LAYERS)

- **XML reader.** A pull reader over bytes with the limits of Q-TAPEOUT-63: elements, attributes, text, CDATA, comments and processing instructions skipped; the five predefined entities and numeric character references only; a `<!DOCTYPE` refuses the document (`TAPEOUT-SIGNOFF-201`); depth cap 64; UTF-8 validated. Shared by `.lyp` and `.lyrdb`.
- **`.lyp`.** Collects every `<source>` of the form `<name> <layer>/<datatype>@<n>` or `<layer>/<datatype>@<n>`; group entries recursed; at most 10 000 entries.
- **Grid and `.lyp` path table** per family (`sky130`: `libs.tech/klayout/tech/sky130A.lyp` for sky130A and the B variant's file; `gf180mcu`: `libs.tech/klayout/tech/gf180mcu.lyp`; `ihp-sg13g2`: `libs.tech/klayout/tech/sg13g2.lyp`; sg13cmos5l likewise), 5 nm each; the profile overrides the grid.
- **Layer item.** Pairs used by the records (data and text types) minus the valid list → fail list; pairs on the forbidden list → separate fail; both sorted.
- **Export-dependent findings (Q-TAPEOUT-59).** Dropped types from the loaded layout and active `cifoutput` style when the caller's session has the top cell; renamed names from the export record (`ExportRecord{output_sha256, renamed_names}`) the caller passes when its last `gds write` produced the input; unread input layers from ENGINE. Missing source → `not_applicable` with the reason.

### D10. Pins (PINS)

- Template DEF through `def read` and LEF through `lef read` into the sign-off session's scratch cells (a separate scratch cell per file, never the top). Comparison: every template pin present, same layer and rectangle, no extra pins, pin shapes on allowed pin layers.
- Power pins: Verilog top-module ports through the M9 Verilog reader's public header (`lvs/read/reader.hpp`), read-only; LEF `USE POWER`/`USE GROUND` per pin; the spec's message texts.
- Missing inputs per Q-TAPEOUT-69.

### D11. Waivers and reports (WAIVE, REPORT)

- **Waiver store** (Q-TAPEOUT-56): `WaiverStore::load(ByteSource&, limits)`, `add`, `remove`, `save` (sorted, atomic). Waiver id: the first 16 hex digits of the SHA-256 of `item|rule|geometry|created`. `match(const RunResult&, const ChecklistProfile&) -> WaiverEvaluation` per item: matched, lapsed, refused (not waivable, with the spec's message).
- **Run folder** (Q-TAPEOUT-55): `RunFolder::create(base, key, clock)` picks the id; each file through a temporary name and rename (the pattern of `plot::io::AtomicFile`, reimplemented in `report/` because `plot/` is another change's area); `latest.json` updated last.
- **Writers** (Q-TAPEOUT-66): `write_results_json`, `write_results_md`, `write_results_xml`, all pure functions of `(RunResult, ChecklistProfile, WaiverEvaluation)` into a stream; JSON through `nlohmann::ordered_json` with a fixed key order; XML escaping of `<`, `>`, `&`, `"`, `'` and control characters (replaced by U+FFFD). `read_results_json` for freshness and the panel, with the 256 MiB cap.

### D12. Golden cases (GOLDEN)

Captured only in CI by `golden-capture.yml`. The existing rows SO-01..SO-16 of `tests/golden/TAPEOUT/CASES.md` become TAPEOUT-SIGNOFF-01..16; six cases are added. Every case runs with the sky130A, gf180mcuD or ihp-sg13g2 version hash that the TAPEOUT inventory pins.

| Case | Input | Reference | Compared |
|---|---|---|---|
| TAPEOUT-SIGNOFF-01 | GDS with two tops; GDS with none | tt precheck and mpw_precheck top-cell checks (`signoff-ref` step) | verdict and listed names; later items `not-run` (hand oracle) |
| -02 | TT profile, top `counter` | tt precheck top-name check | verdict; spec message text (hand oracle) |
| -03 | structures `a#b`, `top/inv`, duplicate STRNAME | tt precheck cell-name check, mpw_precheck `illegal_cellname.py` | offender set; spec messages |
| -04 | sky130 68/99 and met5 on TT; gf180 MetalTop on wafer.space | tt precheck layer check; wafer.space `check_size.py` | pair lists |
| -05 | TT sky130 1x1 tile: shape at 161.20 µm; no prBoundary; correct tile | tt precheck boundary check | verdict and messages |
| -06 | wafer.space four slot sizes | `check_size.py` | required width and height |
| -07 | zero-area box, degenerate path, off-grid vertex | mpw_precheck `zeroarea.rb.drc` (KLayout 0.30.0) for zero area; hand oracle for off-grid | offenders |
| -08 | TT template DEF and LEF: missing pin, moved pin, missing `USE GROUND` | tt `pin_check.py` | messages |
| -09 | sky130A clean tile; tile with 3 known errors | Magic 8.3.694 running tt `magic_drc.tcl` unmodified | report text byte for byte |
| -10 | gf180mcuD wafer.space: Magic DRC errors, clean deck | KLayout 0.30.0 `gf180mcu.drc` (`.lyrdb`) and Magic | item severities, `ready` |
| -11 | ihp-sg13g2 M2.b violation | KLayout 0.30.0 `ihp-sg13g2.drc` (`.lyrdb`) | imported markers; replay imports the captured `.lyrdb` through a fake runner, and an unsupported runner gives `not-run` |
| -12 | sky130 antenna violation; gf180 advisory | Magic `antennacheck` | item results and violation list |
| -13 | stale fill; missing seal ring on wafer.space | hand oracle | item results |
| -14 | LVS with one missing net | the M9 LVS capture tooling (netgen reference of `lvs_cases.py`) for the verdict | item result and report link |
| -15 | waive a DRC marker, move it 5 nm; waive a TT boundary item | hand oracle | lapse; refusal |
| -16 | headless run | hand oracle | `results.json` (timing removed), `.md`, `.xml`; exit code |
| -17 | blocking failure in item 2; DRC and density failing together | hand oracle | `not-run` chain; both failures in one run |
| -18 | run key change; reference netlist change; waiver change | hand oracle | stale flags per item |
| -19 | attached `.lyrdb`: sidecar hash; top cell and size; different top | KLayout 0.30.0 produces the report | accept, "matched by top cell and size", refusal |
| -20 | case-only name collision; renamed on export; prefix rule | tt precheck cell-name check; Hefesto `gds write` | warnings and rename list |
| -21 | the same layout as `.gds`, `.gds.gz` and `.oas` | hand oracle: the `.gds` run | identical item results; hashes |
| -22 | generic profiles on desktop without `klayout`, one per PDK | hand oracle | results and `ready` |

- **`signoff-ref` step.** Clones tt-support-tools, mpw_precheck and gf180mcu-precheck at the pinned commits (recorded in `tools/golden/pins.toml` with their licences, CI-only) and runs the named check functions through KLayout 0.30.0's Python (`klayout -b -r`) on the case inputs, saving verdicts and offender lists as JSON. A check function that needs more than the image provides is replaced by a hand oracle with its derivation in the case's `README.md`.
- **Comparator** `signoff_results`: compares results JSON with the `timing` objects removed, and offender sets as sets.
- Magic and KLayout outputs are captured three times; a case whose captures differ is not committed.

### D13. Input limits and fuzz targets

The caps of Q-TAPEOUT-63, each with its own code, each unit-tested at the cap and one past it. Fuzz targets (libFuzzer, `tests/fuzz/`, seed corpora from the golden inputs):

| Target | Reads | Owner |
|---|---|---|
| `fuzz_signoff_gds_scan` | GDS bytes (plain and gzip) through the structural pass | STRUCT |
| `fuzz_signoff_oasis_scan` | OASIS bytes through the structural pass | STRUCT |
| `fuzz_signoff_profile` | checklist profile JSON | MODEL |
| `fuzz_signoff_results` | `results.json` read-back and `latest.json` | REPORT |
| `fuzz_signoff_xml` | the XML pull reader | LAYERS |
| `fuzz_signoff_lyp` | `.lyp` | LAYERS |
| `fuzz_signoff_lyrdb` | `.lyrdb` and sidecar JSON | KLAYOUT |
| `fuzz_signoff_waivers` | `waivers.json` | WAIVE |
| `fuzz_signoff_provider_files` | the LVS JSON file reader | PROVIDERS |
| `fuzz_signoff_command` | `signoff` arguments | CMD |

Each target runs 10 minutes in the nightly fuzz job with no crash, leak, undefined behaviour or timeout above 1 s per input.

### D14. Performance targets (PERF)

| Workload | Target | Where |
|---|---|---|
| Structural pass over a 2 GiB sky130 GDS (Caravel-size wrapper with fill) | ≥ 200 MB/s on the M3 Pro, ≥ 120 MB/s on the x86_64 runner; peak memory ≤ 64 MiB + 256 bytes per structure and reference | `bench/signoff/structure` |
| Magic DRC item on a sky130 TT 1x2 tile and on the 2920 × 3520 µm wrapper | callgrind instruction count ≤ Magic running `magic_drc.tcl` on the same file (x86_64 runner); wall time recorded | `bench/signoff/drc` |
| `.lyrdb` import, 1 000 000 markers | ≤ 8 s, ≤ 1 GiB peak | `bench/signoff/lyrdb` |
| Report writing, 100 000 markers | all three files ≤ 2 s | `bench/signoff/report` |
| Orchestration overhead (everything but engines and decks) | ≤ 2 % of the run or ≤ 1 s | `bench/signoff/run` |
| Panel, 100 000 markers | list scrolls within the frame budget (virtualised rows); first item state visible ≤ 200 ms after Run | desktop benchmark |

A gate that is not met blocks the exit; recording a baseline does not waive it.

### D15. Desktop (DESIGN, SHELL)

- DESIGN draws `Signoff.dc.html` with the forge components before SHELL starts: the panel docked (idle with the generic profile; running with progress and Cancel; a finished not-ready run with a failing DRC item, a `not-run` KLayout item with the "needs a desktop with KLayout" note, a stale item and a lapsed waiver; the details pane with markers and evidence; the waive dialog, including the refusal for an unwaivable item; the attach dialog with its three outcomes; the "open layout differs" banner; the run history), Window > Sign-off, and the DRC panel's Sign-off row enabled. Conformance table in `docs/design/m13-tapeout-signoff-ui-conformance.md`.
- `view/` holds `SignoffPanelModel` (toolkit-free, unit-tested): rows, chips, selection, actions as commands (`signoff run …`, `signoff waive …`), marker list virtualisation, banner state.
- The marker overlay draws the selected run's markers on the canvas when the open layout's top cell equals the run's top cell; it is owned by the panel, not by the DRC overlay.
- Every action goes through the `signoff` command, so the console shows what the panel did.

### D16. Exit table

| Criterion | Evidence | Owner |
|---|---|---|
| Every requirement of `tapeout-signoff-checklist` covered | `check_requirement_coverage.py --capability tapeout-signoff-checklist` reports none missing | INTEGRATION |
| TAPEOUT-SIGNOFF-01..22 captured and replaying on the three CI platforms | `golden-capture.yml` and verify run ids; no deviation without an approved row | GOLDEN |
| Fuzz targets of D13 green | nightly fuzz run id | each owner |
| Input caps of Q-TAPEOUT-63 unit-tested at and past each cap | test names per cap | each owner |
| PERF gates of D14 met | `perf.yml` run ids | PERF |
| Headless CI use works | `hefesto-cli --signoff` exit codes 0, 1, 2, 3 in an integration test; `results.xml` read by a JUnit parser | CMD |
| Panel matches the board | conformance table complete; design review sign-off recorded (user) | DESIGN, SHELL |
| Provider seams used by the parallel changes, or fallbacks documented | each landed change's provider registered, or the fallback named in `docs/contributing/signoff.md` | INTEGRATION |
| No `CORE-NOTIMPL-011` path left in `tapeout/signoff/` | grep in CI | INTEGRATION |
| `openspec validate --all --strict`, roadmap status, CHANGELOG | CI | INTEGRATION |

## Area contracts

All under `hefesto::tapeout::signoff`; include paths `hefesto/tapeout/signoff/…`.

### MODEL: `model/`, `profile/`, `run/`
- `model/types.hpp`: `Result`, `Severity`, `Category`, `Message{code, text, location?}`, `Marker{rule, cell, layer?, geometry}`, `Fingerprint`, `ItemResult`, `RunKey`, `RunState`, `RunResult`.
- `profile/profile.hpp`: `ItemSpec`, `DeckSpec{deck_path, variables, informational}`, the interim `ChecklistProfile` (D4); later `from_program_profile(const shuttle::ProgramProfile&)`; `generic_profile(std::string_view family) -> std::optional<ChecklistProfile>`; `load_profile(gds::ByteSource&, const ProfileLimits&) -> diag::Outcome<ChecklistProfile>`; `validate(const ChecklistProfile&) -> diag::Status`.
- `run/run.hpp`: `RunRequest`, `RunContext{providers, tool_runner*, cancel, progress, services, clock, export_record?}`, `run_signoff(const RunRequest&, RunContext&) -> diag::Outcome<RunResult>`, `evaluate_ready(const RunResult&, const ChecklistProfile&, const WaiverEvaluation&) -> Readiness`, `staleness(const RunResult&, const CurrentInputs&) -> std::vector<Staleness>`; `run/providers.hpp`: `ProviderRegistry`.

### STRUCT: `structure/`
`ElementSink`; `scan_gds(gds::ByteSource&, const ScanLimits&, ElementSink&) -> diag::Status`; `scan_oasis(...)`; `build_structure_table(...) -> diag::Outcome<StructureTable>`; one `check_<item>(const StructureTable&, const ChecklistProfile&) -> ItemResult` per structural item; `waferspace_slot(std::string_view slot) -> std::optional<DieArea>`.

### LAYERS: `xml/`, `layers/`
`xml::PullReader`; `read_lyp(gds::ByteSource&, const LypLimits&) -> diag::Outcome<std::vector<LayerPair>>`; `grid_for(std::string_view family)`; `lyp_path_for(family, variant)`; `check_layers(const StructureTable&, const LayerLists&) -> ItemResult`; `export_findings(const ExportContext&) -> std::vector<ItemResult>`.

### ENGINE: `session/`, `drc/`, `antenna/`
`SignoffSession::open(...) -> diag::Outcome<std::unique_ptr<SignoffSession>>`; `run_magic_drc(SignoffSession&, const ItemSpec&, const std::atomic<bool>&) -> ProviderOutcome`; `format_magic_drc_report(std::string_view top, const DrcWhyList&, double scale, std::ostream&)`; `run_antenna(SignoffSession&, const ItemSpec&, const std::atomic<bool>&) -> ProviderOutcome`.

### KLAYOUT: `klayout/`
`ExternalToolRunner`, `ToolRequest`, `ToolOutcome`; `build_deck_invocation(...)`; `read_lyrdb(...)`; `classify(...)`; `write_sidecar`, `read_sidecar`; `match_attached(...) -> AttachDecision`.

### PROVIDERS: `providers/`
The interfaces of D6; `register_builtin_providers(ProviderRegistry&)` (the LVS command provider); the fallbacks.

### PINS: `pins/`
`check_pins(SignoffSession&, const ChecklistProfile&, const PinInputs&) -> ItemResult`; `check_power_pins(...) -> ItemResult`.

### WAIVE: `waivers/`
`WaiverStore` (`load`, `add`, `remove`, `save`), `Waiver`, `WaiverEvaluation`, `evaluate(const WaiverStore&, const RunResult&, const ChecklistProfile&)`.

### REPORT: `report/`
`RunFolder` (`create`, `path`, `write_atomic`); `write_results_json`, `write_results_md`, `write_results_xml`; `read_results_json`; `write_latest`, `read_latest`.

### CMD: `cmd/`
`register_signoff_command(cmd::CommandRegistry&) -> bool`; `src/cli/signoff_mode.hpp`: `run_signoff_mode(const SignoffModeOptions&, Services&) -> int` (the exit codes of Q-TAPEOUT-67).

### SHELL: `view/`
`SignoffPanelModel` with `rows()`, `select(item)`, `markers(item, range)`, `banner()`, `actions()`; desktop `SignoffPanel`, `SignoffMarkers`.

## As-landed scaffold contracts

Recorded by SCAFFOLD (task 2.1, round 1, branch `m13-signoff-round1-core` from origin/main `b8b04e6a`). None of the other three tapeout changes had landed the shell, so this change created it exactly as D3 describes.

- **Shared shell.** `src/core/src/tapeout/sources.cmake` lists `codes.cpp` and `not_implemented.cpp`, then `foreach(_tapeout_sub IN ITEMS fill sealring signoff shuttle)` with `if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/${_tapeout_sub}/sources.cmake")`. `src/core/src/tapeout/codes.cpp` builds `area_codes::tapeout()` from four `#if __has_include("tapeout/<sub>/codes.inc")` blocks; a fragment line is `HEFESTO_TAPEOUT_CODE("TAPEOUT-<SUB>-NNN", severity, "summary")`. `tapeout` is appended to `HEFESTO_CORE_AREAS` and to the `tests/unit/CMakeLists.txt` area list; `CodeArea{"tapeout", "TAPEOUT", "docs/diagnostics/codes/tapeout.md", area_codes::tapeout()}` is the 37th area row.
- **Not-implemented code.** `CORE-NOTIMPL-011` was free on origin/main and is the shared code: `diag::codes::kTapeoutNotImplemented`, text "not implemented yet: <what>"; table row "Not implemented yet: an M13 tapeout command or function declared before its workstream landed it (fill, seal ring, sign-off or shuttle export; retired at M13 exit)." **Amended in the round 1 fix pass:** the helper is `hefesto::tapeout::signoff::not_implemented(what)` in `hefesto/tapeout/signoff/not_implemented.hpp`, compiled from `tapeout/signoff/sources.cmake`, and the shared shell (`tapeout/sources.cmake` with `codes.cpp` only, `tapeout/codes.cpp`, the `CORE-NOTIMPL-011` rows, the tapeout row of `docs/diagnostics/codes.md`, the preamble and the per-change sections of `docs/diagnostics/codes/tapeout.md`) is byte-identical to the shell of `m13-tapeout-fill`, `-sealring` and `-shuttle`, each of which keeps its own helper under its subdirectory. Only the generated table at the end of `docs/diagnostics/codes/tapeout.md` still differs per branch; the second branch to merge regenerates it with `hefesto-cli --diagnostic-codes=tapeout`.
- **Sign-off skeleton.** `tapeout/signoff/sources.cmake` includes `<sub>/sources.cmake` under `if(EXISTS)` for `model profile run structure xml layers session drc antenna klayout providers pins waivers report cmd view`, so STRUCT creates `structure/sources.cmake` without editing it. `tapeout/signoff/codes.inc` includes `tapeout/signoff/<sub>/codes.inc` under `__has_include` for the same list; the ranges are D3's. MODEL's codes are all in `model/codes.inc` (001–014); REPORT's in `report/codes.inc` (550–555).
- **Stub headers** (each answers `CORE-NOTIMPL-011`, `not-run` with that code, or an empty value until its owner lands): `xml/pull_reader.hpp`, `layers/layers.hpp` (`grid_for` already returns the 5 nm table of Q-TAPEOUT-60 for STRUCT's off-grid item), `session/session.hpp`, `drc/magic_drc.hpp`, `antenna/antenna.hpp` (the three ENGINE stubs live in `src/.../session/stubs.cpp`), `klayout/klayout.hpp`, `providers/provider.hpp`, `pins/pins.hpp`, `waivers/waivers.hpp` (`WaiverEvaluation::covers` is live: `run/` reads it for `ready`), `cmd/command.hpp`, `view/panel_model.hpp`. They forward-declare `struct StructureTable;` in `hefesto::tapeout::signoff`, so STRUCT defines it as a `struct`. `ProviderInput::records` is a pointer (`const StructureTable*`, nullptr when the structural pass did not run) instead of D6's reference, and `ProviderOutcome` is an alias of `run/run.hpp` `ItemOutcome`.
- **Command.** `signoff` is registered from `cmd/all_commands.cpp` (one include, one line); every subcommand of Q-TAPEOUT-67 answers `CORE-NOTIMPL-011`, no or an unknown subcommand answers `CMD-USAGE-001`.
- **Tests.** `tests/unit/tapeout/CMakeLists.txt` (shared, like the source shell) adds `fill sealring signoff shuttle` when `<sub>/CMakeLists.txt` exists. `tests/unit/tapeout/signoff/CMakeLists.txt` builds the scaffold test (`hefesto_tapeout_signoff_tests`, tag `[m13-tapeout-signoff-scaffold]`) and adds each D3 subdirectory when its `CMakeLists.txt` exists; that file's one line is `hefesto_add_area_tests(signoff_<sub> DATA_DIR tapeout/signoff/<sub>)`.
- **Fuzz.** One guarded block in `tests/fuzz/CMakeLists.txt` appends `fuzz_signoff_profile`, `fuzz_signoff_results`, `fuzz_signoff_gds_scan` and `fuzz_signoff_oasis_scan` to `HEFESTO_FUZZ_TARGETS` only when `tests/fuzz/<target>.cpp` exists; STRUCT adds the last two sources and their `corpus/` directories.
- **Docs.** `docs/diagnostics/codes/tapeout.md` has the shared preamble, the "Sign-off" section with one subsection per range (MODEL … VIEW, each with its own table), and the generated table at the end. The other changes add their sections next to "Sign-off".
- **Model contract.** `model/types.hpp` and `profile/profile.hpp` were pushed in the scaffold commit set and change only additively from then on. The profile's optional `cell_names {max_length, prefix}` (the 32-character limit and the prefix rule of "Cell-name legality and uniqueness") joins the optional fields requested from the shuttle change. A check's JSON keys are `id`, `title`, `category`, `severity`, `program_name`, `waivable`, `optional`, `external`, `deck`, `variables` (an object) and `informational`; `requires` is `ChecklistProfile::requirements` in C++.

## As-landed round 2 contracts

Recorded by round 2 (2026-12-06, branch `m13-tapeout-round2-signoff`). The contracts above changed additively, except where noted.

- **Run model.** `ItemOutcome::top` (set by the `top-cell` evaluator) becomes `RunResult::top` for the later items. `RunContext` gained `services` (the session's platform services; without them the engine, LVS and pin-session items are `not-run`, TAPEOUT-SIGNOFF-252), `magic_compat` and `dropped_types` (Q-TAPEOUT-59, set by a caller that has the top cell loaded).
- **Shared structural pass.** `structure::add_structure_evaluators` returns the `structure::StructurePass` its evaluators share; the layer evaluator and the providers read the same table through it. `ProviderInput::records` is a `const structure::StructureTable*` (the scaffold's forward declaration named a type that never existed); `ProviderInput` gained `spec`, `top` and `files`.
- **Default evaluators.** `cmd/command.hpp` `add_default_evaluators(RunContext&, KlayoutSettings)` registers every item kind; hosts install a `SignoffHost` (tool runner, KLayout settings, export facts) with `set_signoff_host`. `run_with_arguments` is the one path of `signoff run` and `hefesto-cli --signoff`.
- **Session.** `SignoffSession::open(request, services, SessionOptions)`, `run`, `load_top`, `root`, `unread_layers`, `output_scale`; `quote_word` quotes paths for its command lines (ParsSplit double quotes). `tech load` is given the technology path without `.tech`, and a scratch window with the CLI's default point is opened before the read-back.
- **Magic DRC.** Runs tt's command sequence (`drc check` and `drc listall why` on the box `select top cell` leaves), so the error areas are the ones Magic reports (TAPEOUT-SIGNOFF-09 replays byte for byte); `collect_magic_drc`, `magic_drc_outcome`, `why_list`, `failure_result`.
- **Antenna.** `run_antenna(..., extract_dir)` writes the `.ext` files into the item's evidence folder and reads them back from there.
- **Pins.** `check_pins` and `check_power_pins` take the run's `FileSystem` instead of the session: Hefesto's LEF/DEF lexer reads the pin statements without importing cells.
- **Waivers.** `WaiverEvaluation` gained `active` and `lapsed_items`; `WaiverStore::parse`, `to_json`, `find`; `refuse_waiver`, `messages_sha256`, `waiver_id`.
- **KLayout.** `UnsupportedToolRunner`, `version_invocation`, `parse_lyrdb`, `parse_sidecar`, `sidecar_path`, `apply_report`, `attach_report`, `to_string(AttachMatch)`, `kToolLogTail`; `LyrdbLimits::database_unit_um` (not a limit: the conversion unit); `RunPaths` gained `variant`.
- **Decisions.** The plan's Q-TAPEOUT-145..154 were taken on origin/main by `m13-operations`; round 2's rows are Q-TAPEOUT-190..197.
- **Open for R3/R4.** The private per-run PDK root of Q-TAPEOUT-14 needs a symlink call on `platform::FileSystem` (decks see the pinned version directory meanwhile); the fill (`DensityProvider`, `FillStatusProvider`) and seal ring (`SealRingProvider` over `find_seal_ring`) adapters wait for those changes on main; program profiles of the shuttle change are not yet mapped to `ChecklistProfile` (18.1), so the golden cases that name them (-02..-05, -08's profile, -13, -15, -17) replay only through their structural or unit parts; TAPEOUT-SIGNOFF-12's antenna count deviates (0 against Magic's 6, antenna-check owner); the reports do not list lapsed waivers yet; the GDS pin labels are not compared; the desktop panel, its tool runner and the marker overlay (15.2, 16.2, 16.3) are round 3.

## As landed in round 3

Recorded by round 3 (2026-12-17, branch `m13-tapeout-round3-signoff`). The contracts above changed additively. Decisions: Q-TAPEOUT-320..327 (`docs/decisions/m13-tapeout-signoff-decision-table.md`, "Entries raised by round 3").

- **Program profiles (18.1, Q-TAPEOUT-320).** `profile/program.hpp`: `from_program_profile(const shuttle::ProgramProfile&)`, `parse_program_profile`, `is_program_profile_text`, `find_builtin_program_profile`, `builtin_program_profile_ids`, `checklist_item_id`. `parse_profile` routes a program file (root `package`, no check in the checklist's format) to the shuttle reader; `resolve_profile` resolves the built-in program ids and aliases after the generic ids; `signoff profiles` lists both. The interim checklist reader remains for the generic profiles and checklist-format files until the program format carries the optional fields (M13 exit). Read-only use of `hefesto/tapeout/shuttle/profile/`.
- **Providers (18.1, Q-TAPEOUT-322, -323).** `providers/tapeout_providers.hpp`: `SealRingQueryProvider` (over `tapeout::sealring::place::find_seal_ring`, the record rule as its fallback), `DensityCheckProvider` (over `tapeout::fill::check` with `fill::default_rule_set`, reports as evidence, `density_item_outcome`), `register_tapeout_providers`, called by `run_with_arguments`. The seal ring and density evaluators hand the run's read-back session to a registered provider (`session_for`). `FillStatusProvider` waits for `tapeout::fill::status` (declared by `m13-tapeout-fill`, landing in parallel): the record fallback stays. No new codes: a found ring reuses TAPEOUT-SIGNOFF-143, a failing rule TAPEOUT-DENSITY-005 and a check that cannot run its own TAPEOUT-DENSITY code (the tapeout code table is at clang-14's constexpr step limit, see the open items).
- **LVS JSON (10.2, Q-TAPEOUT-327).** `read_lvs_json` reads the device-class `pins` objects netgen and `lvs -json` write before the pairs.
- **Reports (12.2, Q-TAPEOUT-321).** `WaiverEvaluation::items` (per item, active and lapsed waiver ids) and `item_state`; `reported_result`; `results.json` items gain `evaluated_result` and `waivers`; `results.md` a Waivers table; `results.xml` a `lapsed_waivers` property.
- **Command.** `signoff panel` (Q-TAPEOUT-324; PLATFORM-UNSUPPORTED-001 in a host without a panel: `hefesto-cli`, or a desktop build without the main-window wiring) and `SignoffHost::open_panel`; `RunControls` (progress and the run's cancel flag) for `run_with_arguments`.
- **Desktop (15.2, 16.2, 16.3).** `src/shell/desktop/src/signoff_tool_runner.{hpp,cpp}`: the desktop target compiles the CLI's `external_tool_runner_posix.cpp` (hefesto_cli_lib cannot be linked into the desktop; the same pattern as the plugin loader) and `DesktopSignoffHost` installs it with the KLayout settings and the panel hook. `signoff_menu.{hpp,cpp}`: Window > Sign-off runs `signoff panel` (one append-only line in `menu_bar_model.cpp`). `drc_panel.cpp`: the Sign-off row is enabled and runs `signoff panel` (the named exception). `signoff_panel.{hpp,cpp}`: the panel as a secondary window (Q-TAPEOUT-326) over the toolkit-free `view/panel_session.hpp` (`SignoffPanelSession`: worker run with progress and Cancel, history, load with waivers, waive and attach command lines, report folder) and `view/marker_overlay.hpp` (`MarkerOverlay`, a client `signoff-markers` of the session's highlight layer, `marker_rect`, `zoom_command`). `SignoffPanelModel` gained `item_result` and `run`.
- **Main-window wiring (landed by the round-3 integration, 2026-12-18, PR #204; INTEGRATION).** The main window constructs `signoff::SignoffPanel` with its run and print functions in `build_m4`, calls `sync()` in `refresh_m4` and resets it in `teardown_m4` (`main_window.hpp`, `m4_window.cpp`, not owned here: an integration exception), so Window > Sign-off and `signoff panel` open the panel in the desktop. Still open: docking (Q-TAPEOUT-326) and the delegated GUI check (tasks.md 16.2).
- **PERF (17.1).** `bench/signoff/signoff_bench.py` (structure, lyrdb, report, run, drc workloads through a Release `hefesto-cli`, decks through a stub `klayout`), `gates.json` (D14 rows; the callgrind DRC row and the panel row pending), unit tests in `bench/signoff/tests/`, and the `signoff-bench` job of `perf.yml`. A local Debug sample (not a gate machine) already misses the structure memory gate: the input is read whole (`compute_input_identity`, `gds::open_source`), the open item of 4.1.
- **Goldens.** TAPEOUT-SIGNOFF-04 and -15 replay with their program profiles (`signoff_cli_test.cpp`); -04's layer item needs the pinned `.lyp` files (CI). -15's hand oracle expects a Magic DRC marker that Magic does not report (Q-TAPEOUT-325): the replay runs the waiver steps on -09's tile; GOLDEN regenerates the case. -14 replays at the provider level (captured netgen JSON and a real `lvs -json`), since its input is a netlist, not a layout.
- **CI (round 3).** CI run 50038773308: the desktop runner and Window > Sign-off tests pass through the desktop target on Linux and macOS (15.2). GCC's `-Wdangling-reference` and ASan caught a test holding a reference into a temporary `RunResult` ("the density adapter runs the PDK's rule set"); fixed in the test. `fuzz_gds_reader` timed out in `db/polygon.cpp` (`decompose_read_polygon`), outside this change. perf.yml run 50031466038: lyrdb, report and run gates pass; the structure throughput and memory gates miss (see 17.1).
- **Open for R4.** Docking (Q-TAPEOUT-326) and the panel's delegated GUI check; the shuttle format's optional fields and the retirement of the checklist reader; `FillStatusProvider` (landed 2026-12-31 as `FillStateProvider`, tasks.md 18.1); the TAPEOUT-SIGNOFF-13 replay with the registered providers; the PERF gates (structure memory: a streaming read on `platform::FileSystem`, landed 2026-12-18 as `FileSystem::read_range`, see tasks.md 17.1); the TAPEOUT-SIGNOFF-12 antenna count (antenna-check owner); the private per-run PDK root (Q-TAPEOUT-14); the GDS pin labels.

## Risks / Trade-offs

- **R1. The parallel changes land in a different shape.** The profile model is the most exposed seam: the interim type mirrors the program JSON field names so that the switch to the shuttle model is a mapping, not a rewrite. Mitigation for the rest: the provider interfaces are small and owned here; fallbacks keep every item honest (`not_run` or `warning`, never a false pass); INTEGRATION hooks up whichever has landed.
- **R2. Program prechecks change.** Profiles are data (`m13-tapeout-shuttle`), and the reference commits are pinned; re-verification per run is Q-TAPEOUT-15's job, not this change's.
- **R3. KLayout version drift.** The user's KLayout may differ from the capture image's 0.30.0. Mitigation: the version is recorded in the fingerprint and shown; deck failures carry the log tail.
- **R4. Large inputs.** Caravel-size GDS with fill is several GB. Mitigation: the streaming structural pass (D5), virtualised marker lists, and caps that fail loudly.
- **R5. Magic DRC report bytes.** The `%.3f` coordinates must match glibc on every platform. Mitigation: reuse of the DRC area's Magic-compatible formatter and TAPEOUT-SIGNOFF-09 on three platforms.
- **R6. A shared area shell written four times.** Mitigation: D3's shell is idempotent (guarded includes), and the merge protocol keeps edits additive.

## Migration Plan

No user data changes. Projects gain a `signoff/` folder only when a run happens. No existing behaviour changes; the DRC panel's disabled Sign-off row becomes active.

## Open Questions

None. Every behaviour the spec left undecided is a Q-TAPEOUT row (53–69), approved on 2026-12-02.

## Decisions this design depends on

| Decision (approved 2026-12-02 unless noted) | Approved option | Design sections |
|---|---|---|
| P-18 / Q-TAPEOUT-1 (2026-11-06) | external KLayout on desktop; iPadOS not ready for deck-gated programs | D8, D12 |
| Q-TAPEOUT-14 (2026-11-07) | private per-run PDK root | D8 |
| Q-TAPEOUT-25, -27 (`m13-tapeout-shuttle`) | (a) `SignoffPort` owned by the shuttle change; (a) the shuttle change owns the program profile model | D3, D4 |
| Q-TAPEOUT-42 (`m13-tapeout-sealring`) | (a) seal ring recognition by recipe top cell or 167/5, `find_seal_ring` | D3, D6 |
| Q-TAPEOUT-48, -50, -51 (`m13-tapeout-fill`) | fill digest `HEFESTO_FILL_DIGEST`; density report paths; the checklist runs the KLayout density decks | D3, D6, D8 |
| Q-TAPEOUT-53 input identity, OASIS | (a) | D4, D5 |
| Q-TAPEOUT-54 staleness | (a) | D4, D15 |
| Q-TAPEOUT-55 run folder | (a) | D11 |
| Q-TAPEOUT-56 waivers | (a) | D11 |
| Q-TAPEOUT-57 session, order | (a) | D4, D7 |
| Q-TAPEOUT-58 record-based structural items | (a) | D5 |
| Q-TAPEOUT-59 export-dependent findings | (a) | D9 |
| Q-TAPEOUT-60 grid and `.lyp` | (a) | D9 |
| Q-TAPEOUT-61 KLayout invocation | (a) | D8 |
| Q-TAPEOUT-62 `.lyrdb` import and attach | (a) | D8 |
| Q-TAPEOUT-63 input limits | (a) | D13 |
| Q-TAPEOUT-64 providers | (a) | D6 |
| Q-TAPEOUT-65 checklist profile, generic profiles | (a) | D4 |
| Q-TAPEOUT-66 report details | (a) | D11 |
| Q-TAPEOUT-67 command and CLI | (a) | D3 (CMD) |
| Q-TAPEOUT-68 panel | (a) | D15 |
| Q-TAPEOUT-69 pin inputs | (a) | D10 |
