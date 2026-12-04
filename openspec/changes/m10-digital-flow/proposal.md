# Proposal: M10 digital flow (digital-flow-block-import, digital-flow-run, digital-flow-results, digital-flow-mixed-signal)

> **Status: plan drafted 2026-12-03; decisions approved 2026-12-03; gate G0 passed 2026-12-03.** Every row these capabilities cite (Q-DIGITAL-2..10; Q-DIGITAL-1 was resolved on 2026-11-07) and the 25 rows this plan raised (Q-DIGITAL-11..35) were approved with the recommended option under the user's standing rule of 2026-12-02 ("follow the recommendation"). Each has a `Resolution:` line in `docs/decisions/open-questions/DIGITAL.md`; the spec amendments they imply are in the living specs, and the change has `skip_specs: true`.

## Why

Roadmap M10 lists the digital flow with the 3D view, plotting, routing, diff and EM/IR. Decision P-17 makes Hefesto integrate the open digital flow on the desktop: import hardened blocks, and run LibreLane as an external process. Since PR #173 (2026-12-03) removed M12's legacy channel and gate-array routers, LibreLane (Yosys and OpenROAD) is Hefesto's only place-and-route path for digital logic (`docs/roadmap.md`, "Legacy tools" table). Mixed-signal designs need it most: an analog top level with a hardened controller, or a digital top level with an analog macro.

What exists today (main at 989ea6b1):
- **Specs.** `digital-flow-block-import` (11 requirements before this plan, 15 after), `digital-flow-run` (16, 19), `digital-flow-results` (13, 14), `digital-flow-mixed-signal` (10, 10; three amended). Golden inventory `tests/golden/DIGITAL/CASES.md`: DF-IMP-01..15, DF-RUN-01..15, DF-RES-01..13, DF-MS-01..10 planned, none authored or captured; this plan adds DF-IMP-16..19, DF-RUN-16, -17, DF-RES-14, DF-MS-11..14.
- **LEF and DEF (M6).** `lef::read` with creation and `-annotate` modes (`lef/read/read.hpp`), `lef write` with `-hide` and `-pinonly` (`lef/write/`), the technology `lef` section, `def::read` with `-labels` and `-annotate` (`def/read/read.hpp`) and the component placement transform.
- **GDS (M5).** `gds read` with read-only vendor views and content-hash stamps (`gds/read/vendor.hpp`); `gds write` copies vendor cells' structure bytes from `GDS_FILE`/`GDS_START` (`gds/write/write.hpp`).
- **Hierarchy.** `db::CellDef::no_edit` for read-only cells (`db/cell.hpp:52`); the `.mag` property system; undo groups.
- **Extraction (M7).** Abstract treatment of cells with the `LEFview` property (`extract/hier/extract_cell.cpp:236`, `extract/node/labels.cpp:315`); hierarchical SPICE output.
- **LVS (M9).** Netgen-compatible LVS with `-blackbox` and `model blackbox` (`lvs/cmd/lvs_command.hpp:40`, `lvs/read/reader.hpp:96`), the netgen JSON report reader and the result browser.
- **PDK manager.** The ciel-layout store with enabled versions (`pdk/manager.hpp`).
- **Processes.** The core never spawns: `platform::ProcessRunner` (run to completion, `platform/process_runner.hpp`, POSIX in `platform_posix`), `platform::WorkerHost` (framed workers), the sign-off change's `ExternalToolRunner` interface. None keeps a process running across an app restart or signals a process group.
- **Desktop.** The off-UI-thread job hosts (`mask_job_host.cpp`, `lvs_job_host.cpp`, `plot_route_job_host.cpp`), panel host, canvas overlays, the PDK panel, the script-consent model (`script_consent_model.cpp`).
- **JSON and YAML.** nlohmann/json is a core dependency; the bounded YAML reader of `tapeout-shuttle-packages` (`tapeout/shuttle/meta/yaml`) refuses flow collections.
- **Nothing under `digital/`.** No area, codes, commands or screens.

## What Changes

- **Decisions (done).** Q-DIGITAL-2..10 resolved; Q-DIGITAL-11..35 raised and resolved (commands, block discovery and names, manifest members, per-instance state, subcell clashes, PDK mismatch, input limits, tested versions, variable catalogue, step lists, data locations and consent storage, process model, login environment, PDK root, container cancellation, run status, configuration readers, layout comparison, `.lyrdb` reuse, `PDN_MACRO_CONNECTIONS`, LibreLane fixtures, menus, straps, input hashing). The living specs are amended.
- **SCAFFOLD.** The `digital` core area, codes `DIGITAL-*`, the `block` and `flow` commands registered, `CORE-NOTIMPL-012` for unlanded paths.
- **BLOCK, IMPORT (R1).** Manifest reader and writer, block store and lazy discovery, the three import sources, consistency checks, abstract and full representations on the existing LEF and GDS readers, pin mapping, read-only cells, attachments, DEF inspection, block update, subcell sharing, untrusted-input rules and limits.
- **PLACE (R1).** Placement with DEF orientations and the grid check, `MACROS` instance import, the halo and its DRC warning, supply maps, the supply check, `PDN_MACRO_CONNECTIONS` output and straps.
- **GOLDEN.** DIGITAL cases authored; Magic and netgen captures on the same GDS and LEF; a `librelane-fixtures` CI job running the pinned LibreLane container on `spm` and `spm-user_project_wrapper` (sky130A), which also generates the variable catalogue and step lists; a `digital_json` comparator.
- **CONFIG, RUN (R2).** Span-keeping JSON and YAML readers and the configuration editor, new flow designs, `MACROS` entries; installations, tested versions, PDK selection, argument vectors, the process host (`posix_spawn`, own process group, output to files), progress, status, cancellation, detach and re-attach, run management, the reproducibility record, consent.
- **RESULTS (R3).** Summary, metrics, gates, log viewer with paging, the Magic, OpenROAD, KLayout, antenna and netgen reports, mapping to the final layout, run comparison.
- **MIXED (R3).** Extraction with blocks, LVS with black boxes and sign-off evidence, schematic symbols, macro export with the Verilog black box and the pre-export checks.
- **DESIGN, SHELL.** Boards first, then the Blocks panel and inspector, Place Block dialog, supply panel (R1); Flow Designs, configuration editor, launch and consent, progress (R2); Runs window (summary, metrics, logs, violations, compare) and Export Macro (R3).
- **CLI.** `--block-import`, `--flow-run --allow-external-flow`, `--macro-export`, `--flow-results`.
- **FUZZ, PERF, INTEGRATION.** Fuzz targets for every reader, the digital benchmarks, the live CI cases DF-RUN-15 and DF-MS-09, the exit check.

### Non-goals

- Bundling or installing LibreLane, Yosys, OpenROAD, Magic, Netgen or KLayout (Q-DIGITAL-9); a guided installer is a later decision.
- Replacing LibreLane's Magic steps with `hefesto-cli` (Q-DIGITAL-7).
- Static timing analysis with `lib`, `spef` or `sdf` views (Q-DIGITAL-10).
- A "merge adjacent" view of Magic DRC rectangles (Q-DIGITAL-4).
- Layout diff between runs (Q-DIGITAL-29: disabled until `hefesto-collaboration-and-diff` lands).
- The iPadOS screens (M14); their view models are built and tested here, and the read-only paths (stored blocks, stored runs) work in the core on every platform.
- Remote execution of the flow (Q-DIGITAL-1).

## Capabilities

### New Capabilities

None.

### Modified Capabilities

The four digital-flow capabilities, amended in the living specs at plan time (no delta carried):
- `digital-flow-block-import`: MODIFIED "Block storage and manifest" (name rules, corner-key folders, the `halo`, `extraction` and `checks` members; Q-DIGITAL-13, -14) and "Block update" (`HEFESTO_BLOCK_STALE`, Q-DIGITAL-15); ADDED "Block discovery and loading" (Q-DIGITAL-12), "Block cell names and shared subcells" (Q-DIGITAL-16, -17), "Block import input limits" (Q-DIGITAL-18), "Block commands" (Q-DIGITAL-11).
- `digital-flow-run`: MODIFIED "Flow installation" (Q-DIGITAL-19, -22), "Configuration editor" (Q-DIGITAL-20, -28), "PDK selection through the PDK manager" (Q-DIGITAL-25), "Launch" (Q-DIGITAL-24), "Progress reporting" (Q-DIGITAL-21, -23), "Run status" (Q-DIGITAL-27), "Cancellation" (Q-DIGITAL-23, -26), "Run directory management", "Reproducibility record" (Q-DIGITAL-35), "Consent and isolation" (Q-DIGITAL-22); ADDED "Hefesto data of a design" (Q-DIGITAL-22), "Flow input limits" (Q-DIGITAL-18), "Flow commands" (Q-DIGITAL-11).
- `digital-flow-results`: MODIFIED "Metric evaluation" (gate storage) and "Comparing runs" (Q-DIGITAL-29); ADDED "Results input limits" (Q-DIGITAL-18).
- `digital-flow-mixed-signal`: MODIFIED "Placement halo and keep-out" and "Extraction with blocks" (manifest members, Q-DIGITAL-14), "Supply hookup" (Q-DIGITAL-15, -31, -34).

## Impact

- **New code (core):** `src/core/{include/hefesto,src}/digital/{block,place,supply,config,install,run,results,reports,export,netlist,cmd}/`, `digital/codes.cpp`; `tests/unit/digital/`; `tests/fuzz/fuzz_{block_manifest,macros_entry,block_import,flow_config,run_dir,magic_drc_rpt,openroad_drc,antenna_rpt,digital_commands}.cpp`.
- **New code (platform):** `src/platform_posix/src/flow_process_host.cpp` and its header (the `digital::FlowProcessHost` implementation).
- **New code (desktop):** `src/shell/desktop/src/digital_*.cpp`, `src/shell/desktop/include/hefesto/shell/digital_*.hpp`; view-model tests in `tests/unit/digital/shell/`.
- **New code (CLI):** the four flags in `src/cli/`.
- **Data:** `assets/digital/librelane-3.0.17-variables.json`, `assets/digital/librelane-3.0.17-steps.json` (generated in CI from the pinned LibreLane, Apache-2.0).
- **Golden:** `tests/golden/DIGITAL/` (cases, fixtures, `CASES.md`); `tools/golden/authoring/digital_cases.py`; `tools/golden/compare/digital_json.py`; the `librelane-fixtures` job; `tools/golden/pins.toml` `[tools.librelane]`.
- **Shared files (append-only):** `src/core/CMakeLists.txt`, `tests/unit/CMakeLists.txt`, `tests/fuzz/CMakeLists.txt`, `diag/codes.cpp`, `cmd/all_commands.cpp`, the small hooks of design D3 (cell lookup, `.mag` save, edit refusal, GDS write check, DRC supplementary findings), `menu_bar_model.cpp`, `panels_host.cpp`, `canvas_overlay.cpp`, `src/cli/options.{hpp,cpp}`, `src/cli/app.cpp`, `src/platform_posix/CMakeLists.txt`, `golden-capture.yml`, `perf.yml`, `THIRD_PARTY_NOTICES.md`, `docs/roadmap.md`, `CHANGELOG.md`, `README.md`, `docs/specs-index.md` (regenerated), `docs/design/mockups/canvas.json` and `README.md`.
- **Docs:** `docs/diagnostics/codes/digital.md`, `docs/design/mockups/Digital{Blocks,FlowRun,Results}.dc.html`, `docs/design/m10-digital-flow-ui-conformance.md`, `docs/contributing/digital-flow.md`.

## Dependencies

| Needs | From |
|---|---|
| Decisions resolved, specs amended | done 2026-12-03 (G0) |
| LEF read/write, DEF read, technology `lef` section | M6 (exist) |
| GDS read-only vendor views, vendor byte copy on write | M5 (exist) |
| `no_edit` cells, properties, undo, connectivity | M1–M2 (exist) |
| `LEFview` abstract extraction, hierarchical SPICE | M7 (exist) |
| LVS black boxes, netgen JSON, result browser | M9 (exist) |
| Built-in schematic editor symbols | M8 (exist) |
| PDK manager store with enabled versions | M1/P-14 (exists) |
| Desktop job hosts, panel host, canvas overlays | M2–M10 (exist) |
| `tapeout::signoff::read_lyrdb` | `m13-tapeout-signoff` round 2 (stub on main; adapter fallback, Q-DIGITAL-30) |
| `hefesto-collaboration-and-diff` | a later M10 change (layout comparison disabled until then, Q-DIGITAL-29) |
| Consumers | M11 agent (runs need approval; `flow` and `block` commands), M13 shuttle packages (macro export), M14 iPadOS screens |
