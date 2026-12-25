# Design: M10 digital flow (digital-flow-block-import, digital-flow-run, digital-flow-results, digital-flow-mixed-signal)

> Drafted 2026-12-03 against origin/main 989ea6b1. Every decision this design cites was approved on 2026-12-03 with its recommended option under the user's standing rule of 2026-12-02 ("follow the recommendation"); see "Decisions this design depends on". The spec amendments those answers imply are already in the living specs (`openspec/specs/digital-flow-*/spec.md`), so this change carries no delta and has `skip_specs: true`.

## Context

See proposal.md for the motivation and what exists. The conventions of M0–M10 hold:
- SPDX headers; Catch2 tags `[cap:<capability>][req:<exact requirement heading>]`.
- Diagnostic codes `DIGITAL-<GROUP>-NNN` in `docs/diagnostics/codes/digital.md` (D19).
- Cognitive complexity at most 15 per function in the core and 8–12 in the shell view models (cognitive-complexity skill). Readers whose one field switch decides (manifest, `resolved.json`, report records) may go to 25; irreducible functions are flagged in the pull request.
- No UI, GPU, Raven or process headers in the core (`scripts/check_core_includes.py`); the core declares the process interface, `platform_posix` implements it.
- Golden expected outputs are captured only in CI (`golden-capture.yml`): from Magic 8.3.694 at fc5daa9e and netgen for the layout-side cases, and from LibreLane 3.0.17 for run fixtures.
- Crashes, undefined behaviour and hangs are fixed in both `magic-compat` modes (X-2 tier 1).

What is particular to this change:

1. **Reference is LibreLane, not Magic.** The run and results capabilities describe LibreLane 3.0.17 (`librelane/librelane` @ 8494d4fe). Its run directory is not a stable interface (Q-DIGITAL-3), so every reader is defensive and tolerant of missing files, and Hefesto declares an exact tested version set (Q-DIGITAL-19).
2. **Most layout work exists.** A block's abstract view is `lef read` in creation mode; its full view is `gds read` with read-only vendor views plus `lef read -annotate`; GDS output already copies vendor structure bytes; extraction already treats `LEFview` cells as abstract; LVS already has black boxes. This change adds the block store around them and a few small hooks (D3).
3. **The first round needs no LibreLane.** Import from files and placement work offline; the run fixtures for later rounds are captured in CI by the `librelane-fixtures` job (Q-DIGITAL-32), which R1 authors.
4. **External processes with consent.** The flow executes third-party code with the user's permissions. The core never spawns; a `FlowProcessHost` interface is implemented in `platform_posix`; consent lives in user settings, never in a project (Q-DIGITAL-22).

## Goals / Non-Goals

**Goals:**
- Every requirement of the four capabilities (58 after the amendments of 2026-12-03) on Linux and macOS; on iPadOS the core paths for stored blocks and stored runs, with view models tested.
- Block import, placement, supply hookup, extraction, LVS and macro export compatible with Magic and netgen reading the same files.
- Run launch, progress, cancellation and results on LibreLane 3.0.17, tested against a fake `librelane` deterministically and against the real flow in CI.

**Non-Goals:** see proposal.md "Non-goals".

## Decisions

### D1. Rounds and gates

| Gate | Passes when | Unlocks |
|---|---|---|
| G0 decisions | Every cited row has a `Resolution:` line (done at plan time, 2026-12-03); `check_milestone_readiness.py --milestone M10` lists no `digital-flow-*` entry. | everything |
| G1-MAGIC | DF-IMP-16, -17 and DF-MS-12..14 captured from Magic and netgen | their replay checks (tasks 4, 12) |
| G1-LL | the `librelane-fixtures` job has produced the pruned `spm` and `spm-user_project_wrapper` runs, the variable catalogue and the step lists, committed by the capture PR | replay of the DF cases that read a run fixture (tasks 4, 9, 11, 12) |
| Exit | D20 | the digital-flow part of M10 |

| Round | Core | Golden and tooling | Desktop, CLI, perf |
|---|---|---|---|
| R1 | SCAFFOLD (2); BLOCK (3); IMPORT (4); PLACE (5) | GOLDEN authoring, Magic captures, the `librelane-fixtures` job (6.1–6.3); fuzz targets of R1 (14.1) | DESIGN boards for blocks (7.1); SHELL Blocks panel, inspector, Place Block, supply panel (7.2, 7.3); `--block-import` (5.6) |
| R2 | CONFIG (8); RUN (9) | fake `librelane` (6.4); DF-RUN replays | DESIGN boards for the flow (10.1); SHELL flow designs, editor, launch, progress (10.2–10.4); `--flow-run` (9.10) |
| R3 | RESULTS (11); MIXED (12) | DF-RES and DF-MS replays | DESIGN boards for results and export (13.1); SHELL Runs window, Export Macro (13.2–13.4); `--flow-results`, `--macro-export` |
| R4 | — | live cases DF-RUN-15, DF-MS-09 (6.5) | PERF (15); fuzz runs (14.4); INTEGRATION exit (16) |

R1 starts at once. Tasks whose verification replays a golden wait for its gate; their unit tests (on hand-made fixtures) do not. If G1-LL lands early, R3 may merge into R2.

As landed: G1-LL landed in round 1, so the R2 and R3 core work (CONFIG, RUN, RESULTS, MIXED) landed together in round 2 (PR #186). Round 3 (2026-12-15) holds what remains of R3 and R4, in four workstreams: **core** (task 5.3's supply maps on instance rename and delete through a new hook H6, 12.1 extraction with blocks, 14.3 `fuzz_digital_commands`, 16.3 `CORE-NOTIMPL-012` retirement), **shell** (10.4 progress view, 13.3 Logs, Violations and Compare tabs, 13.4 Export Macro dialog and the LVS evidence line, the remaining Raven screens of 7.2 and 7.3), **perflive** (6.5 live cases DF-RUN-15 and DF-MS-09, 15.1 `digital-bench`, 14.4 fuzz runs) and **docs** (16.1, 16.2, 16.4, the 16.5 note). Rows raised by round 3 take Q-DIGITAL-97..104 (core), -105..112 (shell) and -113..118 (perflive). The manual runs on Linux and macOS and the M3 Pro rows of D18 stay the user's items.

### D2. Licence boundary

- **LibreLane** (Apache-2.0): never bundled or linked. Hefesto ports nothing from it; the readers follow the formats as the specs describe them. The bundled variable catalogue and step lists (`assets/digital/`) are data extracted in CI from LibreLane's variable and flow definitions, with a `THIRD_PARTY_NOTICES.md` row naming LibreLane, its commit and Apache-2.0.
- **Yosys, OpenROAD, Magic, Netgen, KLayout**: run only by the user's LibreLane installation, and in CI by the pinned container image. Hefesto ships none of them.
- **LibreLane examples** (`spm`, `spm-user_project_wrapper`, Apache-2.0): their pruned run outputs are committed as fixtures under `tests/golden/DIGITAL/fixtures/` with the licence file.
- **sky130 PDK data** in fixtures (standard-cell GDS inside the block GDS; Apache-2.0): covered by the existing PDK notice row.

### D3. Layout of the code, workstreams and ownership

New core area `digital` (prefix `DIGITAL`, `docs/diagnostics/codes/digital.md`), appended once to `HEFESTO_CORE_AREAS` and to the test area list, one `CodeArea` row in `diag/codes.cpp`.

| Module | Path (`src/core/{include/hefesto,src}/digital/…`) | Owner |
|---|---|---|
| Manifest types, reader, writer; block store, index, lazy loader | `block/manifest/`, `block/store/` | BLOCK |
| Import sources (run `final/`, `MACROS` entry, loose files), view inference, copy | `block/import/` | IMPORT |
| Consistency checks, pin mapping, representations, attachments, DEF inspection, update, subcell sharing | `block/check/`, `block/pins/`, `block/rep/`, `block/attach/`, `block/update/` | IMPORT |
| Placement transform, grid check, instance names, `MACROS` instances, halo, halo check | `place/` | PLACE |
| Supply maps, supply check, `PDN_MACRO_CONNECTIONS`, straps | `supply/` | PLACE |
| Span-keeping JSON and YAML, configuration document, catalogue, `MACROS` writer, new design | `config/` | CONFIG |
| Installations, version query, tested set, `pdk_hashes.yaml`, login environment | `install/` | RUN |
| Argument vector, tag, process host interface, watcher, progress, status, cancellation, design data, records, consent model, run list | `run/` | RUN |
| Summary, metrics, gates, comparison, log index and paging | `results/` | RESULTS |
| Report readers and mapping to layout | `reports/` | RESULTS |
| Extraction and LVS integration, sign-off evidence | `netlist/` | MIXED |
| Macro package, Verilog black box, pre-export checks, symbols | `export/` | MIXED |
| `block` and `flow` commands, CLI entry points | `cmd/` | SCAFFOLD (skeleton), each workstream its subcommands |
| Diagnostic table | `codes.cpp` | SCAFFOLD (rows added by each workstream) |

| Workstream (tasks.md section) | Owns (may edit) |
|---|---|
| SCAFFOLD (2) | `digital/` skeleton, `digital/codes.cpp`, `docs/diagnostics/codes/digital.md`, the area registration lines, the `CORE-NOTIMPL-012` row, `cmd/all_commands.cpp` (one line) |
| BLOCK (3) | `digital/block/manifest/`, `digital/block/store/`, `tests/fuzz/fuzz_block_manifest.cpp` |
| IMPORT (4) | `digital/block/{import,check,pins,rep,attach,update}/`, `tests/fuzz/fuzz_macros_entry.cpp`, `fuzz_block_import.cpp`; the hooks H1–H4 below |
| PLACE (5) | `digital/place/`, `digital/supply/`, hook H5 |
| GOLDEN (6) | `tests/golden/DIGITAL/**`, `tools/golden/authoring/digital_cases.py`, `tools/golden/compare/digital_json.py`, `tools/golden/fake_librelane/`, the `librelane-fixtures` job and the DIGITAL capture step in `golden-capture.yml`, `[tools.librelane]` in `pins.toml` |
| CONFIG (8) | `digital/config/`, `assets/digital/`, `tests/fuzz/fuzz_flow_config.cpp` |
| RUN (9) | `digital/install/`, `digital/run/`, `src/platform_posix/{include/hefesto/platform_posix,src}/flow_process_host.*`, `tests/fuzz/fuzz_run_dir.cpp` |
| RESULTS (11) | `digital/results/`, `digital/reports/`, `tests/fuzz/fuzz_{magic_drc_rpt,openroad_drc,antenna_rpt}.cpp` |
| MIXED (12) | `digital/netlist/`, `digital/export/` |
| DESIGN (7.1, 10.1, 13.1) | `docs/design/mockups/Digital{Blocks,FlowRun,Results}.dc.html`, `docs/design/m10-digital-flow-ui-conformance.md`; one row per board in `docs/design/mockups/README.md` and `canvas.json` |
| SHELL (7.2–7.3, 10.2–10.4, 13.2–13.4) | `src/shell/desktop/src/digital_*.cpp`, `src/shell/desktop/include/hefesto/shell/digital_*.hpp`, `tests/unit/digital/shell/`; one `Digital` menu in `menu_bar_model.cpp`, panel registrations in `panels_host.cpp`, the halo overlay registration in `canvas_overlay.cpp` (append-only) |
| CLI (5.6, 9.10, 11.9, 12.7) | the four flags in `src/cli/options.{hpp,cpp}` and their dispatch in `src/cli/app.cpp` (append-only) |
| PERF (15) | `bench/digital/`, the `digital-bench` job in `perf.yml` |
| INTEGRATION (16) | `docs/roadmap.md` (M10 digital-flow lines), `CHANGELOG.md`, `README.md` (one feature line), `THIRD_PARTY_NOTICES.md` (LibreLane row), `docs/specs-index.md` (regenerated), `docs/contributing/digital-flow.md` |

Tests live in `tests/unit/digital/` (owned by the workstream of the module tested).

**Hooks into other areas.** Each is an additive edit in its own commit, reviewed by the area's owner; no existing behaviour changes when no block is present.

| Hook | File | Edit |
|---|---|---|
| H1 cell lookup | `cell/lookup` (the cell search) | a resolver list consulted before the search path; `digital::block::store` registers one resolver (Q-DIGITAL-12) |
| H2 `.mag` save | `cell/mag_io` save path | skip cells carrying the `HEFESTO_BLOCK` property (spec "Read-only block cells") |
| H3 edit refusal text | the `no_edit` refusal in `db`/`editor` | when the cell has `HEFESTO_BLOCK`, name the block in the diagnostic |
| H4 GDS write check | `gds/write` prepare | a pre-write validator list; the digital validator refuses while an abstract-only block is in the written hierarchy (Q-DIGITAL-5) |
| H5 DRC supplementary findings | `drc` results | a supplementary-finding provider list merged into DRC results as warnings; the digital provider reports halo intrusions |
| H6 instance rename/delete observer (round 3) | `db/hierarchy` (`rename_use`, `remove_use`), `cell/mag_reader` (end of a `.mag` read); list in `db/use_observer` | an observer list (empty by default) called after a use is renamed or removed and after a cell's `.mag` read; the digital supply observer moves or drops the `HEFESTO_BLOCK_SUPPLY` entry in the same undo group (through the parent's undo recorder, both magic-compat modes) and prunes stale entries at load with an information note (Q-DIGITAL-15, -102) |
| H7 bulk use removal (round 3 integration) | `db/hierarchy` (`remove_use`, new `remove_all_uses`), `db/cell` (`CellDef::erase_indexed_use`) | `erase_indexed_use` searches the use list from the back and `remove_use` erases the first match in the child's instance list (same lists, same order); `remove_all_uses` removes every use of a cell newest first with each use's undo record, id and index, filters each child's instance list once before any use is destroyed, and calls H6 once every use is gone. Clearing n uses becomes linear (D18 switch to abstract); `clear_cell` in `digital/block/rep` calls it. Not additive: it changes existing db internals, so it needs the MODEL owner's review (requested on PR #197). Reviewed 2026-12-25 (round 4; delegated sign-off under the user's rule of 2026-12-04), no change needed: the use list, the use index, the id table and each child's instance list end as a loop of `remove_use` leaves them; undo records are written newest use first, so undo re-places the oldest first and restores both the parent's use order and the children's newest-first instance lists; each child list is filtered once, before any use is destroyed, and keeps the uses of other parents; the H6 calls come after every use is gone, so an observer's `find_use` of a removed id finds nothing; `erase_indexed_use` erases the same element from either end (a use's address is unique) |

**Parallel efforts and shared files.** Running at the same time: the M13 fill round (PR #168, `src/core/**/tapeout/**`), and the other M13 tapeout changes. This change touches none of `tapeout/`; it only includes `hefesto/tapeout/signoff/klayout/klayout.hpp` for `read_lyrdb` (Q-DIGITAL-30).

| Shared file | Other editors | This change's edit |
|---|---|---|
| `src/core/CMakeLists.txt`, `tests/unit/CMakeLists.txt`, `tests/fuzz/CMakeLists.txt`, `diag/codes.cpp` | M13 fill, M10 changes | `digital` once; fuzz targets appended |
| `cmd/all_commands.cpp` | M10, M13 | one line `digital::register_commands(registry)` |
| `src/cli/options.{hpp,cpp}`, `app.cpp` | M13 fill, sign-off, shuttle | four flags and their dispatch |
| `menu_bar_model.cpp`, `panels_host.cpp`, `canvas_overlay.cpp` | M13 changes, M10 3D | a `Digital` menu, two panels, one overlay |
| `golden-capture.yml`, `tools/golden/pins.toml` | M13 fill, sign-off | one job, one DIGITAL step, one pins section |
| `perf.yml`, `THIRD_PARTY_NOTICES.md`, `docs/roadmap.md`, `CHANGELOG.md`, `README.md`, `docs/specs-index.md`, `canvas.json` | all | appended rows, lines or jobs |
| `docs/decisions/open-questions/DIGITAL.md` | none | Q-DIGITAL rows only |

Merge protocol (as m10-plot-route D1): every edit to a shared file is additive (new rows, entries, fields or jobs; no reordering or reformatting of others' lines) and lands in its own commit; the later change rebases and keeps both sides. `docs/specs-index.md` is regenerated, never hand-merged.

### D4. Interfaces

```
namespace hefesto::digital {
// BLOCK
struct Manifest;                 // name, representation, pdk, source, views, halo (exact decimal), extraction, checks
diag::Outcome<Manifest> parse_manifest(std::string_view text, const Limits&);
std::string write_manifest(const Manifest&);                          // byte-exact writing rules
class BlockStore;                // index of blocks/*/block.json, lazy load, resolver for H1
// IMPORT
struct ImportSource;             // run_final{dir} | macro{config, key} | files{paths, view overrides}
struct ImportPlan;               // views found, inferred kinds, checks, warnings, the block name
diag::Outcome<ImportPlan> plan_import(const ImportSource&, const ProjectView&, const Limits&);   // reads, writes nothing
diag::Status commit_import(editor::EditorState&, const ImportPlan&);                            // copies, writes manifest, loads
diag::Status set_representation(editor::EditorState&, std::string_view block, Representation);  // one undo group
diag::Outcome<UpdatePlan> plan_update(const editor::EditorState&, std::string_view block);
diag::Status commit_update(editor::EditorState&, const UpdatePlan&);
// PLACE
diag::Outcome<db::Transform> placement_transform(const db::Rect& bbox, DecimalPoint um, DefOrientation, const tech::Grid&);
std::vector<Finding> halo_findings(const editor::EditorState&, const db::CellDef& parent);
diag::Outcome<SupplyReport> supply_check(const editor::EditorState&, const db::CellDef& parent);
std::vector<std::string> pdn_macro_connections(const editor::EditorState&, const db::CellDef& parent);
// CONFIG
class ConfigDocument;            // span-keeping JSON or YAML; get, set, insert, to_text; read_only reason
// RUN
class FlowProcessHost { public: virtual bool supported() const noexcept = 0;
  virtual diag::Outcome<ProcessHandle> start(const FlowLaunch&) = 0;       // own process group, output to file
  virtual ProcessState poll(const ProcessHandle&) = 0;                      // running | exited{status, signal}
  virtual diag::Status signal(const ProcessHandle&, Signal) = 0;            // interrupt | terminate | kill, to the group
  virtual std::optional<ProcessHandle> reattach(const ProcessRecord&) = 0;  // pid + start time
};
diag::Outcome<FlowLaunch> build_launch(const Installation&, const RunRequest&, const PdkChoice&, const Environment&);
RunProgress read_progress(const RunDirSnapshot&, const StepList*);            // pure over a snapshot
RunStatus classify(const ExitInfo&, const RunDirSnapshot&, bool cancelled);
// RESULTS
diag::Outcome<RunResults> read_results(platform::FileSystem&, const platform::Path& run_dir, const Limits&);
diag::Outcome<MagicDrcReport> read_magic_drc(gds::ByteSource&, const Limits&);  // and read_openroad_drc, read_antenna
GateTable evaluate_gates(const Metrics&, const GateSet&);
RunComparison compare_runs(const RunResults& baseline, const RunResults& other);
// MIXED
diag::Outcome<MacroPackage> plan_macro_export(const editor::EditorState&, const db::CellDef&, const ExportOptions&);
diag::Status write_macro_package(platform::FileSystem&, const MacroPackage&);  // atomic: temp folder, then rename
std::string verilog_blackbox(const db::CellDef&, std::string_view hefesto_version);
}
```

Every function that reads takes a `Limits` (Q-DIGITAL-18) and returns a diagnostic at a limit. Every function that writes files writes atomically (temporary name, then rename) and writes nothing on error.

### D5. Compatibility branch points

None of the four capabilities has a `magic-compat` branch: they are native features (every requirement is `Compatibility: native`). The layout-side cases (DF-IMP-16, -17, DF-MS-12..14) replay with `magic-compat` ON because they compare with Magic; the same tests run once with it OFF and must give the same result (the block code does not read the setting).

### D6. Block store and import (BLOCK, IMPORT)

- **Manifest.** Parsed with nlohmann/json under the limits, then validated against the grammar (member order is not required when reading; unknown members are refused, Q-DIGITAL-14); written by a hand-rolled writer that produces the exact text of the writing rules (two spaces, sorted view and corner keys, LF). The halo is kept as an exact decimal string and converted to internal units through the manufacturing grid.
- **Store.** `BlockStore` indexes `blocks/*/block.json` at project open (manifests only, Q-DIGITAL-12), registers the H1 resolver, and loads a block on the first lookup of its name. Loading checks every manifest path (relative, no `..`, inside the block folder after symlink resolution) before any read.
- **Import.** `plan_import` reads and checks, writes nothing; `commit_import` copies into a temporary `blocks/.<name>.tmp/`, writes the manifest, renames the folder, then loads. Sources: run `final/` (primary `gds`, other GDS variants as attachments), a `MACROS` entry from JSON or YAML (read with the CONFIG readers in read-only mode; R1 uses nlohmann/json and a minimal YAML mapping read until CONFIG lands, replaced in R2), loose files with view inference by extension and user override. Preprocessor expressions other than `dir::` skip the view with `DIGITAL-BLOCK-010`.
- **Checks.** The five checks of the spec, the manufacturing grid from the technology, canonical `name[i]` comparison (Q-DIGITAL-6); results stored as the manifest's `checks`.
- **Representations.** Abstract: `lef::read` in creation mode into the block cell. Full: `gds::read` with `readonly` (vendor views) of the block's GDS, then `lef::read` with `annotate`. Both set `HEFESTO_BLOCK <name>` on the top cell and `no_edit` on every cell; the top cell keeps `LEFview` in both representations unless the manifest's `extraction` is `transistor`, so extraction and LVS see it as abstract (spec "Extraction with blocks") without changing the extract area. Switching rebuilds the cell contents in place in one undo group; uses keep their transforms and names.
- **Shared subcells** (Q-DIGITAL-16): before reading the full GDS, a structure scan computes SHA-256 per structure record range; a same-named cell already loaded from another block with a different hash stops the full read and keeps the block abstract.
- **GDS output.** Full-representation cells carry `GDS_FILE` (the stored GDS) and `GDS_START`, so `gds write` copies their bytes (DF-IMP-10). H4 refuses output with an abstract-only block in the hierarchy.
- **Attachments.** Hashes checked at project open on a background task; mismatches are warnings `DIGITAL-BLOCK-009`.
- **DEF inspection.** `def::read` with `-labels`/annotation into `<name>__def`, marked read-only and excluded from GDS output, using the PDK's technology LEF and standard-cell LEFs found through the PDK store.
- **Update.** `plan_update` diffs hashes and the LEF pin list (added, removed, renamed by position, moved); `commit_update` replaces views through the same temporary-folder protocol, rebuilds, writes `HEFESTO_BLOCK_STALE` (Q-DIGITAL-15), one undo group (the old folder is kept as `blocks/.<name>.undo/` until the undo record is dropped).

### D7. Placement and supply (PLACE)

- Placement transform as `def-read` "Component placement transform" (shared helper, not a copy); the position is parsed as an exact decimal and checked against the manufacturing grid (nearest positions below and above in the diagnostic); default instance names `u_<block>`, `u_<block>_<n>`; `MACROS` `instances` with the R/MX/MY aliases.
- Halo: drawn as a canvas overlay (H5 for the warning); the check uses the technology `lef` section's routing layers and `layout-connectivity` to skip paint connected to a block port.
- Supply map in `HEFESTO_BLOCK_SUPPLY` (only non-default entries, Q-DIGITAL-15); the check runs connectivity from each supply pin's port geometry; PDN strings with the Q-DIGITAL-31 pairing and escape set; straps (Q-DIGITAL-34) as one paint edit plus `drc check` of the strap box.

### D8. Configuration (CONFIG)

- `ConfigDocument` over a span-keeping JSON reader and the YAML subset of Q-DIGITAL-28; edits replace only the span of the edited value, inserted keys go at the end of their mapping. YAML keeps every untouched byte, comments included. JSON is written with four-space indentation, LF and one trailing LF (Q-DIGITAL-8): the whitespace between tokens is normalized, while the source text of every value that was not edited (number spelling, string escapes, preprocessor expressions) is copied byte for byte from its span.
- The variable catalogue (Q-DIGITAL-20) gives types for validation; unknown keys warn only for tested versions.
- `MACROS` writer: fields in the spec's order, `dir::` paths inside the design directory, absolute otherwise.
- Legacy `config.tcl`: read-only, launchable.

### D9. Runs (RUN)

- **Installations** in user settings: mode, executable or flake, overrides, `pdk_hashes.yaml` path. Version by `--bare-version` (60 s timeout) through `platform::ProcessRunner`; the tested set (Q-DIGITAL-19).
- **Launch** builds the argument vector in the spec's order; tag from an injected clock (`RUN_%Y-%m-%d_%H-%M-%S`, collision suffix); environment = login environment (Q-DIGITAL-24, captured once per session) + overrides + `PDK_ROOT`/`PDK`; PDK root and enabled version (Q-DIGITAL-25); refuse when `geteuid() == 0` (checked in `platform_posix`, reported through the host).
- **Process host** (Q-DIGITAL-23): `posix_spawn` in a new session (`POSIX_SPAWN_SETSID` on macOS and glibc ≥ 2.26, else a new process group with `POSIX_SPAWN_SETPGROUP` and group 0), standard output and error opened on `.hefesto/runs/<tag>/hefesto-stdout.log`, standard input `/dev/null`; `process.json` with PID, PGID and start time (`proc_pidinfo` on macOS, `/proc/<pid>/stat` field 22 on Linux).
- **Watcher**: polls the run directory every 250 ms (directory listing plus `stat` of the newest step's files; no full re-read), feeding `read_progress` with a snapshot; tails `flow.log` and the stdout log incrementally; counts lines of `warning.log` and `error.log` incrementally.
- **Status** (Q-DIGITAL-27) and **cancellation** (interrupt, 10 s, terminate, 10 s, kill, all to the group; container mode the same, Q-DIGITAL-26). The desktop job host runs the watcher off the UI thread (pattern of `plot_route_job_host.cpp`).
- **Run management, reproducibility, consent**: `digital.json` (Q-DIGITAL-22); `hefesto-run.json` written before launch and updated at the end (sorted keys, two spaces); input hashing with the globs of Q-DIGITAL-35; consent keyed by (installation version, canonical design path) in user settings; `flow run` from scripts and the agent goes through the same consent gate; the CLI needs `--allow-external-flow`.

### D10. Results (RESULTS)

- `read_results` collects the summary from `hefesto-run.json`, `resolved.json`, `final/metrics.json` (or the newest `state_out.json`), step directories and logs; every file optional.
- Metrics: names split at `__`, `key:value` modifiers as dimensions, values kept as their source text for display (no rounding) and parsed for gates and comparisons.
- Gates: the default table, per-design overrides in `digital.json`.
- Log viewer: files up to 64 MiB loaded; larger files paged through a line index built incrementally (one pass, 8-byte offsets every 4,096 lines), so memory stays bounded.
- Comparison: metrics with direction, configuration top-level diff, environment diff; layout diff disabled until `hefesto-collaboration-and-diff` (Q-DIGITAL-29).

### D11. Reports and mapping (RESULTS)

- Readers for `drc.magic.rpt` (EBNF of the spec, `[INFO]` and blank lines skipped anywhere, rule id from the trailing `(<layer>.<rule>)`, duplicate boxes merged with multiplicity, Q-DIGITAL-4), the OpenROAD `.drc` (three-line records; a bad record stops with its line number and keeps earlier records), `antenna.rpt` (field tracking, `VIOLATED` lines, sorted by ratio), `.lyrdb` through `tapeout::signoff::read_lyrdb` with a thin adapter (Q-DIGITAL-30), `lvs.netgen.json` through the M9 `lvs-reports` reader.
- Mapping: microns to internal units with round-half-away-from-zero and one off-grid warning per report; feedback areas grouped by category; net-only violations located through the final DEF read with net annotation into a scratch read-only cell.

### D12. Mixed-signal checks and export (MIXED)

- **Extraction**: block tops keep `LEFview` (D6), so the M7 path writes an empty subcircuit with ports in index order and one call per instance; `extraction: transistor` removes `LEFview` for that block (refused without GDS).
- **LVS**: the schematic side gets an empty `.subckt` per block, its port list from `spice`/`cdl`, else `pnl`, else LEF pins (with the `nl`-only warning), passed to the M9 LVS run as an extra netlist with `-blackbox`; the sign-off evidence line reads the block's `metrics` attachment.
- **Symbols**: generated into the built-in schematic library (M8) with the pin-side rules and contiguous bus collapsing.
- **Macro export**: pre-export checks first (errors stop, warnings listed); then GDS (`gds write` of the cell), LEF (`lef write` with `-hide` by default, options for full and `-pinonly`), `.vh` (exact text of the spec), optional SPICE (M7), `macro.json` (four spaces, one LF); all into a temporary folder renamed at the end.

### D13. Threading and cancellation

Import planning, hashing, block loading, report reading and supply checks run on the desktop job host off the UI thread with a cancel token and progress; commits that change the layout take the session's exclusive lock briefly and are one undo group. The run watcher is a long-lived job; run processes are never children of a worker thread's lifetime (the host owns them and they outlive the app when detached).

### D14. Desktop (DESIGN, SHELL)

Following Q-DIGITAL-33, boards first in the forge design system (`docs/design/mockups/`), then the screens and their view models:
- **DigitalBlocks.dc.html** (R1): Blocks side panel (list with representation chip, PDK, warnings), Block Inspector (views and attachments with size and hash, pins with direction/use, supply pins, checks, metrics), Import Block sheet (source picker, inferred views table with correction, check results, abstract-only warning), Place Block dialog (µm position, orientation picker, grid refusal with nearest positions, instance name), Supply panel (per-instance map, check results, strap action), the halo overlay; iPad-width note (import disabled).
- **DigitalFlowRun.dc.html** (R2): Flow Designs list, configuration editor (key table with type, default, docs, validation; read-only banner for Tcl and unsupported YAML), installations sheet (version, tested state), launch sheet (PDK and SCL, step range, jobs, argument vector), consent dialog, progress view (step, fraction or indeterminate, log tail, warning and error counts, live metrics), cancel and close-with-active-run dialogs.
- **DigitalResults.dc.html** (R3): Runs window with Summary (sign-off table), Metrics (grouped, dimension columns, history), Logs (filters, paged mode), Violations (by category, next/previous, show/hide), Compare (baseline picker, layout diff disabled notice), Export Macro dialog (options, pre-export findings).
- View models in `digital_*_model.cpp`, tested headless in `tests/unit/digital/shell/`; the conformance table in `docs/design/m10-digital-flow-ui-conformance.md`. iPadOS screens are M14.

### D15. Resource caps

As Q-DIGITAL-18 and the three "input limits" requirements; each with its code (`DIGITAL-BLOCK-018`, `DIGITAL-RUN-018`, `DIGITAL-RESULT-018`), nothing written at the cap. The existing GDS, LEF, DEF, SPICE and netgen JSON readers keep their own limits.

### D16. Golden-case plan (GOLDEN)

All captured in CI only (`golden-capture.yml`). Magic and netgen cases use the regular capture job; LibreLane fixtures come from the `librelane-fixtures` job (Q-DIGITAL-32): the official LibreLane 3.0.17 container image pinned by digest in `pins.toml` `[tools.librelane]`, Linux x86_64, sky130A from the pinned PDK data set with `--manual-pdk`, examples `spm` and `spm-user_project_wrapper`; outputs pruned to at most 24 MiB per run with `PRUNED.txt`; the same job writes `assets/digital/librelane-3.0.17-{variables,steps}.json` and runs the live cases. Fake-`librelane` cases use `tools/golden/fake_librelane/` (a Python script that writes a scripted run directory, honours signals as scripted, and prints `--bare-version`).

| ID | Reference | Comparator | Round |
|---|---|---|---|
| DF-IMP-01, -02, -04 | hand oracle on the `spm` fixture (manifest text, stored files, byte equality of copies) | `digital_json`, file hashes | R1 (after G1-LL for -01) |
| DF-IMP-03, -05, -14 | hand oracle (diagnostic, no files written) | diagnostics list | R1 |
| DF-IMP-06, -08 | hand oracle on edited fixture copies | diagnostics list, port table | R1 |
| DF-IMP-07, -09, -11, -13 | hand oracle (transforms, undo, refusal, warnings) | unit replay | R1 |
| DF-IMP-10 | the source GDS structure bytes | `stream_elements` (byte ranges) | R1 |
| DF-IMP-12 | hand oracle (labels at the DEF net coordinates) | `mag_backup` of `spm__def` | R1 |
| DF-IMP-15 | hand oracle (iPadOS platform flag) | unit replay | R1 |
| DF-IMP-16 | Magic `lef read spm.lef` | `mag_backup` (ports, paint, properties) | R1 (G1-MAGIC) |
| DF-IMP-17 | Magic `gds readonly true; gds read; lef read -annotate` | `mag_backup` (ports, order, properties, read-only) | R1 (G1-MAGIC) |
| DF-IMP-18, -19 | hand oracle | diagnostics, files read | R1 |
| DF-MS-01..03, DF-MS-11 | hand oracle (spec scenarios, transform arithmetic, PDN strings) | unit replay, `digital_json` | R1 |
| DF-RUN-01..14, -16, -17 | fake `librelane` (argument vectors, signals with timestamps, statuses, files) | `digital_json`, diagnostics | R2 |
| DF-RUN-03 | byte diff against the source `config.yaml` of the fixture | text diff limited to one value | R2 |
| DF-RES-01..03, -05, -10, -12, -14 | the captured LibreLane `spm` runs (values from `final/metrics.json`, `lvs.netgen.json`) | `digital_json` | R3 (G1-LL) |
| DF-RES-04, -06..09, -11, -13 | hand-made report files (spec grammars) plus the captured reports; DF-RES-07 also against the real OpenROAD `.drc` of the captured run | `digital_json` | R3 |
| DF-MS-04 | hand oracle, and DF-MS-12 | `spice_canonical` | R3 |
| DF-MS-05, -10 | DF-MS-13 | `lvs_canonical` | R3 (G1-MAGIC) |
| DF-MS-06 | hand oracle (pin sides and order) | `digital_json` | R3 |
| DF-MS-07, -08 | hand oracle (`.vh` text of the spec, package tree, `macro.json`) | `package_tree`, text equality (version masked) | R3 |
| DF-MS-12 | Magic `extract all; ext2spice hierarchy on` with an abstract `spm` | `spice_canonical` | R3 (G1-MAGIC) |
| DF-MS-13 | netgen `lvs -blackbox` | `lvs_canonical` | R3 (G1-MAGIC) |
| DF-MS-14 | Magic `lef write ldo -hide` | `lefdef_text` | R3 (G1-MAGIC) |
| DF-RUN-15 (live) | LibreLane Classic flow on `spm` in the capture image | status `succeeded`; metrics equal to the fixture within `hefesto-output-determinism` tolerances | R4 |
| DF-MS-09 (live) | `ldo` package consumed by a `spm-user_project_wrapper` variant | LibreLane status; Magic DRC and Netgen LVS metrics 0 | R4 |

New comparator: `digital_json` (canonical JSON: exact keys and order where the format fixes them, numbers compared as source text; a tolerance only for the live cases).

### D17. Fuzz targets and determinism

Fuzz targets, 10 minutes each in the nightly job with no crash, leak or timeout: `fuzz_block_manifest` (manifest text), `fuzz_macros_entry` (JSON/YAML `MACROS` entries with `dir::` and other prefixes), `fuzz_block_import` (small crafted LEF + GDS pairs through `plan_import`), `fuzz_flow_config` (span-keeping JSON and YAML, random edits, round-trip equality of untouched bytes), `fuzz_run_dir` (`resolved.json`, `state_out.json`, `metrics.json`, `hefesto-run.json`, `digital.json`, `process.json`), `fuzz_magic_drc_rpt`, `fuzz_openroad_drc`, `fuzz_antenna_rpt`, `fuzz_digital_commands` (crafted `block` and `flow` command lines, with process starts routed to a recording host). `.lyrdb` is fuzzed by the sign-off target; LEF, GDS, DEF and netgen JSON by their existing targets. Determinism: manifests, `hefesto-run.json`, `macro.json`, `.vh` and `PDN_MACRO_CONNECTIONS` are byte-stable across Linux x86_64, Linux aarch64 and macOS arm64 (golden replays on the three); no `std::unordered_*` iteration in any output.

### D18. Performance (PERF)

`digital-bench` in `bench/digital/`, run in `perf.yml`:

| Workload | Measure | Target |
|---|---|---|
| Import of the `spm` block (run `final/`, full representation) | wall time on the M3 Pro | ≤ 1 s |
| Import of a synthetic 200 MiB block GDS (about 1 M standard-cell instances, `spm-user_project_wrapper` scale ×10) | wall time and peak memory on the M3 Pro | ≤ 10 s; ≤ 1.3 × the memory of a plain read-only `gds read` of the same file |
| Representation switch on that block | wall time | ≤ 3 s full → abstract, ≤ the import time abstract → full |
| Project open with 20 blocks (index only) | wall time | ≤ 200 ms |
| `gds write` of a top with the large block | callgrind instructions vs Magic `gds write` of the same layout | at most Magic's count, then the recorded baseline + 2 % |
| Supply and halo check, top with 50 block instances | wall time | ≤ 1 s |
| Run watcher on a live run | CPU of the host process; latency from `state_out.json` to the UI | ≤ 1 % of one core; ≤ 500 ms |
| `metrics.json` with 1 M metrics; `drc.magic.rpt` with 1 M boxes; `antenna.rpt` with 100 k violations | parse time | ≤ 1 s; ≤ 2 s; ≤ 1 s |
| 300 MiB `flow.log` in the log viewer | first page; peak memory above baseline | ≤ 200 ms; ≤ 64 MiB |
| Mapping 100 k violations to feedback areas | wall time | ≤ 1 s |
| Runs list of 1,000 runs (disk usage computed in the background) | wall time to first display | ≤ 500 ms |

A gate that is not met blocks the exit; recording a baseline does not waive it. M1 Mac and iPad numbers are recorded, not gated.

The switch back to full meets its row through the representation builder (Q-DIGITAL-119): the switch to abstract keeps the full cell's contents (paint planes, labels, elements, properties, flags, timestamp and the uses with their identifiers) with the block's record, and the switch back restores them, re-placing the uses in their order and linking their identifiers as the GDS reader does, instead of reading the GDS view again. Before, both sides of the row were one full read of the same 200 MiB GDS (about 10 minutes each on the CI runner), so the verdict followed runner noise (perf.yml 49882193084 and 50294191964 missed, 49799273843 and 50294125949 passed); now the switch back is a restore (local measurements, macOS arm64 Release: 0.1 s against the import's 8.4 s for 100,000 instances, 4.9 s against 27.5 s for 1,000,000 instances). The row's target, statistic and gate are unchanged (`rep-to-full.seconds <= large-import.seconds`, wall time, gating on the runner); no tolerance was added. A hold is used only for the same views (GDS path and the GDS and LEF hashes) while every subcell it places is still the loaded cell of that GDS file; otherwise the GDS view is read, as on a project reopened with the block abstract.

`gds write` of the top meets its gate through the GDS writer itself (round 3): a vendor GDS is read once per write and its structures are copied from memory, and the child traversal and subtree load do constant work per repeated placement (tasks.md 15.2). The gate, its reference and its statistic are unchanged.

### D19. Diagnostic codes

Unimplemented paths answer `CORE-NOTIMPL-012` (the next free code at plan time; SCAFFOLD re-checks and takes the next free one if another change took it), retired at this change's exit. Codes raised by a Q-DIGITAL row take that row's number in their group; the others are numbered from 001:
- `DIGITAL-BLOCK-`: 001 no LEF view; 002 invalid manifest or unsupported version; 003 manifest path outside the block folder; 004 abstract-only block (no GDS); 005 no matching LEF macro; 006 no GDS top structure of that name; 007 consistency mismatch (checks 3–5); 008 edit of a block cell refused; 009 attachment hash mismatch; 010 unsupported preprocessor expression; 011 desktop-only operation; 012 cell file shadowed by a block; 013 invalid block name or corner-key collision; 014 update stopped; 015 LEF pin without GDS label; 016 subcell clash; 017 block for another PDK (version mismatch is a warning of the same code); 018 input limit.
- `DIGITAL-PLACE-`: 001 off-grid position; 002 unknown orientation; 003 halo intrusion; 004 supply pin not connected; 005 supply pin on another net; 006 supply short; 007 instance connections may have changed; 031 unequal power and ground pin counts; 034 strap needs a bend.
- `DIGITAL-CONFIG-`: 001 parse error; 002 several configuration files; 003 wrong type; 004 unknown key (warning); 028 read-only construct.
- `DIGITAL-RUN-`: 001 desktop-only; 002 installation unusable; 003 untested version; 004 PDK not installed; 005 PDK commit mismatch; 006 run already active on the design; 007 consent required; 008 running as root; 009 headless without `--allow-external-flow`; 010 resume with a changed version or PDK; 011 rerun differences; 018 input limit; 024 login environment unavailable; 025 PDK version not enabled.
- `DIGITAL-RESULT-`: 001 malformed report; 002 off-grid coordinate; 003 no location (no final DEF); 004 comparing different designs; 018 input limit; 029 layout comparison unavailable.
- `DIGITAL-EXPORT-`: 001 block without GDS in the cell; 002 pre-export error; 003 no non-supply ports; 004 pre-export warning; 005 output folder exists.

### D20. Exit list

| Item | Evidence |
|---|---|
| Coverage: every requirement of the four capabilities (58) | `check_requirement_coverage.py --capability <each>` |
| Goldens DF-IMP-01..19, DF-RUN-01..17, DF-RES-01..14, DF-MS-01..14 replay on Linux x86_64, Linux aarch64 and macOS arm64 (live cases on Linux x86_64 only), none deferred | golden replay and capture run ids |
| Live cases DF-RUN-15 and DF-MS-09 green with LibreLane 3.0.17 | `librelane-fixtures` run id |
| Fuzz targets of D17, 10 minutes each | nightly fuzz run id |
| PERF gates of D18 | `perf.yml` run ids; the M3 Pro rows are the user's run |
| No `CORE-NOTIMPL-012` path left; the row retired | grep, unit tests |
| Hooks H1–H5 reviewed; no behaviour change without blocks (existing suites green) | CI run id |
| Desktop screens, board conformance, design review sign-off; manual run of import, place, run, cancel, results on Linux and macOS | conformance doc, view-model tests, the user's manual runs |
| iPadOS core paths (stored block load, stored run browse) | the iPadOS simulator core test run id |
| `THIRD_PARTY_NOTICES.md` LibreLane row; `check_third_party_notices.py` | CI |
| `openspec validate --all --strict`; roadmap, CHANGELOG, README | CI |

## Area contracts

- **BLOCK** `hefesto/digital/block/manifest/`, `block/store/`: `parse_manifest(std::string_view, const ManifestLimits&) -> diag::Outcome<Manifest>`; `write_manifest(const Manifest&) -> std::string`; `check_manifest_paths(const Manifest&, const platform::Path& block_dir) -> diag::Status`; `class BlockStore { index(platform::FileSystem&, const platform::Path& project); find(std::string_view) const; load(editor::EditorState&, std::string_view) -> diag::Status; }`.
- **IMPORT** `hefesto/digital/block/{import,check,pins,rep,attach,update}/`: `plan_import`, `commit_import`, `infer_view(std::string_view filename) -> std::optional<ViewId>`, `run_checks(const ImportPlan&, const tech::Technology&) -> std::vector<CheckFinding>`, `map_pins(const lef::Macro&, const GdsLabels&) -> PinMap`, `set_representation`, `detach(editor::EditorState&, std::string_view block, std::string_view new_name)`, `verify_attachments(const BlockStore&) -> std::vector<diag::Diagnostic>`, `open_def_view`, `plan_update`, `commit_update`.
- **PLACE** `hefesto/digital/place/`, `supply/`: `placement_transform`, `default_instance_name(const db::CellDef& parent, std::string_view block) -> std::string`, `orientation_from_macros(std::string_view) -> std::optional<DefOrientation>`, `halo_findings`, `read_supply_maps(const db::CellDef&) -> SupplyMaps`, `write_supply_maps(editor::EditorState&, db::CellDef&, const SupplyMaps&)`, `supply_check`, `pdn_macro_connections`, `escape_instance_regex(std::string_view) -> std::string`, `draw_strap(editor::EditorState&, const StrapRequest&) -> diag::Status`.
- **CONFIG** `hefesto/digital/config/`: `ConfigDocument::parse(std::string_view, ConfigFormat, const ConfigLimits&) -> diag::Outcome<ConfigDocument>`; `get`, `set`, `insert`, `to_text`, `read_only_reason`; `load_catalogue(std::string_view version, std::string_view flow) -> const VariableCatalogue*`; `macros_entry(const Manifest&, const platform::Path& design_dir, std::span<const MacroInstance>) -> std::string`; `new_design(platform::FileSystem&, const NewDesignRequest&) -> diag::Status`.
- **RUN** `hefesto/digital/install/`, `run/`: `query_version(platform::ProcessRunner&, const Installation&) -> diag::Outcome<std::string>`; `is_tested(std::string_view)`; `find_pdk_hashes(const Installation&, platform::FileSystem&) -> std::optional<platform::Path>`; `capture_login_environment(platform::ProcessRunner&) -> diag::Outcome<Environment>`; `build_launch`; `next_tag(const Clock&, const platform::Path& runs_dir, platform::FileSystem&) -> std::string`; `class FlowProcessHost`; `read_progress`; `classify`; `cancel_sequence(FlowProcessHost&, const ProcessHandle&, const Clock&) -> RunStatus`; `write_run_record`, `read_run_record`; `hash_inputs(const ConfigDocument&, const platform::Path& design_dir, platform::FileSystem&, const RunLimits&) -> InputHashes`; `list_runs`; `DesignData::load/save`; `ConsentStore` (settings-backed).
- **RESULTS** `hefesto/digital/results/`, `reports/`: `read_results`, `parse_metric_name(std::string_view) -> MetricName`, `evaluate_gates`, `compare_runs`, `LogIndex::build/page`, `read_magic_drc`, `read_openroad_drc`, `read_antenna`, `read_klayout_report` (adapter over `tapeout::signoff::read_lyrdb`), `read_lvs_report`, `map_violations(const Violations&, const tech::Technology&) -> MappedViolations`.
- **MIXED** `hefesto/digital/netlist/`, `export/`: `blackbox_subckts(const editor::EditorState&, const db::CellDef& top) -> std::string`, `signoff_evidence(const Manifest&, const BlockStore&) -> Evidence`, `generate_symbol(const Manifest&, const PinMap&) -> schem::Symbol`, `pre_export_checks`, `plan_macro_export`, `write_macro_package`, `verilog_blackbox`.
- **CMD** `hefesto/digital/cmd/`: `register_commands(cmd::Registry&)`; `run_cli_block_import`, `run_cli_flow_run`, `run_cli_macro_export`, `run_cli_flow_results` (each returning the exit status).

## Risks / Trade-offs

- **LibreLane drift.** A new LibreLane version can rename steps or reports. Mitigation: the exact tested set, defensive readers, and the live CI case before a version joins the set.
- **Fixture size.** Real run directories are large; pruning keeps each under 24 MiB, and the full outputs stay in the CI artifact for 90 days for diagnosis.
- **CI cost of the live cases.** The `spm` Classic flow takes a few minutes on a hosted runner; it runs in the scheduled capture and on demand, not on every PR.
- **Hooks into other areas.** Five small hooks touch cell lookup, `.mag` save, the edit refusal, GDS write and DRC results. Mitigation: each is additive with an empty default, lands in its own commit, and the existing suites must stay green.
- **Login environment.** Running the user's login shell executes their profile; it runs once per session with a timeout and an empty standard input, and only when the user opens the flow features.
- **Shared standard cells.** Two blocks hardened against different PDK versions may clash; Q-DIGITAL-16 keeps the second abstract rather than mixing contents, which the user sees in the inspector.

## Migration Plan

Additive: a new area, new commands, new properties (`HEFESTO_BLOCK`, `HEFESTO_BLOCK_SUPPLY`, `HEFESTO_BLOCK_STALE`) written only when the user uses blocks, and a new `blocks/` folder. Projects without blocks are unchanged. No change to existing file formats.

## Open Questions

None. Every question these capabilities cite is resolved (Q-DIGITAL-1..35). Later rounds raised and resolved Q-DIGITAL-36..94 (`docs/decisions/m10-digital-flow-decision-table.md`); the 2026-12-15 scan found no row left proposed. Round 3 raised and approved Q-DIGITAL-97..118 on 2026-12-15 (104, 111 and 112 unused).

## Decisions this design depends on

Q-DIGITAL-1 was resolved on 2026-11-07 (platform: desktop-only flow; stored blocks and runs read-only on iPadOS). All others approved 2026-12-03 under the user's standing rule of 2026-12-02 (follow the recommendation), recorded in `docs/decisions/open-questions/DIGITAL.md`:

| Row | Option recorded |
|---|---|
| Q-DIGITAL-2 | always `--manual-pdk` with the PDK store; warn on commit mismatch, record both |
| Q-DIGITAL-3 | parse defensively with a tested version set |
| Q-DIGITAL-4 | one entry per distinct rectangle with multiplicity; metric unchanged |
| Q-DIGITAL-5 | abstract-only import with a warning; GDS and macro export refused while present |
| Q-DIGITAL-6 | replicate the LEF single swap; canonical `name[i]` in checks |
| Q-DIGITAL-7 | out of scope; revisit after `hefesto-cli` passes the goldens |
| Q-DIGITAL-8 | preserve key order, values and YAML comments; JSON four spaces; Tcl read-only |
| Q-DIGITAL-9 | do not bundle; guided installer a later decision |
| Q-DIGITAL-10 | timing views as attachments only |
| Q-DIGITAL-11 | (1) `block` and `flow` commands; four CLI flags, exit 0/10/1 |
| Q-DIGITAL-12 | (1) index manifests at open, load on first lookup, blocks before the search path |
| Q-DIGITAL-13 | (1) Verilog identifier names; corner-key character set and collision refusal |
| Q-DIGITAL-14 | (1) optional `halo`, `extraction`, `checks` members in manifest v1 |
| Q-DIGITAL-15 | (1) `HEFESTO_BLOCK_SUPPLY` and `HEFESTO_BLOCK_STALE` parent-cell properties |
| Q-DIGITAL-16 | (1) share identical subcells; differing clash keeps the second block abstract |
| Q-DIGITAL-17 | (1) other PDK refused; other version warned |
| Q-DIGITAL-18 | (1) fixed input limits with the recommended values (also pre-approved as an input-limit row) |
| Q-DIGITAL-19 | (1) exact tested list, initially `3.0.17`; joins after DF-RUN-15 |
| Q-DIGITAL-20 | (1) bundled variable catalogue generated in CI |
| Q-DIGITAL-21 | (1) bundled step lists; indeterminate otherwise |
| Q-DIGITAL-22 | (1) `<design dir>/.hefesto/` for design and run data; consent in user settings |
| Q-DIGITAL-23 | (1) own process group, output to files, `process.json` with start time |
| Q-DIGITAL-24 | (1) login shell `env -0` once per session, fallback with warning |
| Q-DIGITAL-25 | (1) store root, enabled version required, `pdk_hashes.yaml` discovery order |
| Q-DIGITAL-26 | (1) same signal sequence in container mode; never call the engine |
| Q-DIGITAL-27 | (1) structural "completed with errors" |
| Q-DIGITAL-28 | (1) own span-keeping JSON and YAML readers; other YAML read-only |
| Q-DIGITAL-29 | (1) layout comparison disabled until `hefesto-collaboration-and-diff` |
| Q-DIGITAL-30 | (1) reuse `tapeout::signoff::read_lyrdb` through an adapter |
| Q-DIGITAL-31 | (1) pair power and ground pins by order; fixed escape set |
| Q-DIGITAL-32 | (1) `librelane-fixtures` CI job with the pinned container image |
| Q-DIGITAL-33 | (1) `Digital` menu, Blocks panel, Runs window |
| Q-DIGITAL-34 | (1) offer straight straps |
| Q-DIGITAL-35 | (1) expand single-component globs inside the design directory |
