# Proposal: M10 collaboration and layout diff (hefesto-collaboration-and-diff)

> **Status: plan drafted 2026-12-25; decisions approved 2026-12-25.** The capability cited no open question before this plan. The 22 rows this plan raised (Q-COLLAB-1..22, new file `docs/decisions/open-questions/COLLAB.md`) were approved with the recommended option under the user's standing rule of 2026-12-02 ("follow the recommendation"); Q-COLLAB-21 is also an input-limit row, pre-approved with its recommended values. Each has a `Resolution:` line. The answers are carried as spec deltas under `specs/`; task 1.3 syncs them into the living specs at gate G0, before round R1 starts. `docs/decisions/m10-diff-collab-decision-table.md` lists the rows with the round and workstream that implement each.

## Why

Roadmap M10 lists "Collaboration: structural and visual diff, the git diff and merge helpers, and sync" (decision P-8). It is the last M10 workstream besides reliability that has no plan. Three other pieces of work wait on it:
- the digital flow's "Comparing runs" shows its layout comparison disabled until this capability lands (Q-DIGITAL-29);
- the MCP server and the M11 agent need a structured "what changed" answer after an edit (`agent-mcp-server` tools map to the command API);
- layouts kept in git today diff as text, and a `.mag` merge by git's line merge can silently produce a file Magic reads differently.

What exists today (origin/main 0619ebb52):
- **Spec.** `hefesto-collaboration-and-diff`: four requirements (structural diff, visual diff, git workflow, document sync), five scenarios, no open question, no golden inventory.
- **Cell files.** The `.mag` reader and writer (`cell-file-format`, M1/M2) write paint per type in plane enumeration order, uses sorted by id, labels in list order. A no-op save keeps the timestamp (`cell-timestamps`).
- **`xor`.** Magic's flattened same-type XOR into a cell (`cmd-misc-edit`, CMDEDIT-MISC-01). It is a painting command, not a report.
- **Sessions.** Isolated scratch sessions with their own cell table exist for the MCP server (`mcp/`), which the comparison session reuses.
- **Processes.** `platform::ProcessRunner` (argument vectors, run to completion) and the sign-off `ExternalToolRunner`. Nothing runs git.
- **Files.** `platform::FileSystem`; no file-coordination or file-version service; `hefesto.project` holds open documents and window layout (`hefesto-settings` "Project files").
- **Canvas.** `canvas_overlay.cpp` draws DRC, halo and highlight overlays; the design-system tokens `success`, `warning`, `danger` exist.
- **Nothing under `collab/`.** No area, codes, commands or screens.

## What Changes

- **Decisions (done).** Q-COLLAB-1..22 raised and approved: scopes, the tech-free snapshot model, units, identity rules, metadata, report schema, command names, the per-plane conflict rule, conflict sidecar, metadata merge, technology lookup, writer, safe git invocation, driver setup, the `hefesto.project` split, overlay styles and region order, the comparison session, sync per platform, input limits, throughput.
- **SCAFFOLD.** The `collab` core area (`COLLAB-*` codes), the `diff` command registered, the next free `CORE-NOTIMPL` code for unlanded paths.
- **SNAPSHOT.** A cell-file reader into a technology-free snapshot (paint per written type, uses, labels, ports, properties, elements, metadata) in a common grid; the in-memory writer path for non-file sides.
- **DIFF.** Region XOR per type, keyed record comparison, rename detection, the three scopes, regions and their order, the JSON report and the text form; the `diff` command; `hefesto-cli diff` and the git diff driver.
- **MERGE.** Three-way merge on the plane model of the technology, conflicts, the sidecar, the writer; `hefesto-cli merge` (git merge driver) and `hefesto-cli git setup`.
- **GIT.** The desktop's read-only git service (log of a cell, `git:<rev>:<path>` sides) with the hardened invocation of Q-COLLAB-15.
- **SETTINGS.** `.hefesto/workspace.json` for per-user state; migration from old project files.
- **SYNC.** The `platform::FileVersions` interface, change-on-disk detection on every platform, the Apple file-version implementation for macOS (iPadOS uses it in M14).
- **GOLDEN.** `tests/golden/COLLAB/`: hand-oracle cases for diff and merge, plus CI captures from Magic 8.3.694 (no-op save bytes, `xor` cross-checks, Magic loading merged files), a CI case running real git with the drivers.
- **DESIGN, SHELL.** Boards first, then the Compare dialog, the overlay with stepping and Show A/B, the Changes panel, the conflict resolver, the change-on-disk prompt; the digital flow's layout comparison enabled.
- **PERF, FUZZ, INTEGRATION.** `collab-bench`, fuzz targets for the snapshot reader, the sidecar and the git driver arguments; the exit check.

### Non-goals

- Commit, checkout, branch or push from Hefesto (Q-COLLAB-15); history browsing is read-only.
- Real-time co-editing of one cell by several people.
- Automatic two-way merge of sync conflicts without a base (Q-COLLAB-20).
- Parsing other sync tools' conflicted-copy files (Q-COLLAB-20).
- Diff of schematics (`.sch`) and of GDS bytes; a GDS layout is compared after it is read (Q-COLLAB-2).
- The iPadOS screens (M14); their view models are built and tested here.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `hefesto-collaboration-and-diff`: MODIFIED "Structural layout diff" (scopes, snapshot model, units, identity rules, metadata, report and command; Q-COLLAB-1..8), "Visual diff" (styles, regions and their order, comparison session; Q-COLLAB-18, -19), "Git-friendly workflow" (driver arguments, conflict rules, technology lookup, sidecar, setup, safe git; Q-COLLAB-9..16), "Document sync" (change-on-disk detection, two-way resolution; Q-COLLAB-20); ADDED "Diff and merge input limits" (Q-COLLAB-21) and "Diff and merge throughput" (Q-COLLAB-22).
- `hefesto-settings`: MODIFIED "Project files" (open documents and window layout move to `.hefesto/workspace.json`; Q-COLLAB-17).

`digital-flow-results` "Comparing runs" needs no delta: its text already sends the layout comparison through this capability and disables it only until the capability is available.

## Impact

- **New code (core):** `src/core/{include/hefesto,src}/collab/{snapshot,diff,regions,report,merge,git,cmd}/`, `collab/codes.cpp`; `tests/unit/collab/`; `tests/fuzz/fuzz_{collab_snapshot,collab_sidecar,collab_git_args}.cpp`.
- **New code (platform):** `platform/file_versions.hpp` (interface), the POSIX implementation in `src/platform_posix/`, the Apple implementation (Objective-C++) in `src/platform_posix/apple/` built only on Apple targets.
- **New code (CLI):** `diff`, `merge` and `git setup` in `src/cli/`.
- **New code (desktop):** `src/shell/desktop/src/collab_*.cpp` and headers; view-model tests in `tests/unit/collab/shell/`.
- **Golden:** `tests/golden/COLLAB/` (cases, `CASES.md`), `tools/golden/authoring/collab_cases.py`, `tools/golden/compare/collab_json.py`, the COLLAB steps in `golden-capture.yml`.
- **Shared files (additive):** `src/core/CMakeLists.txt`, `tests/unit/CMakeLists.txt`, `tests/fuzz/CMakeLists.txt`, `diag/codes.cpp`, `cmd/all_commands.cpp`, `settings/project_settings.cpp` (workspace split, owned by SETTINGS), the cell save path (the change-on-disk check, hook C1 of design D3), `menu_bar_model.cpp`, `canvas_overlay.cpp`, the digital Runs window's Compare tab (enable the layout action), `perf.yml`, `THIRD_PARTY_NOTICES.md` (no new dependency expected), `docs/roadmap.md`, `CHANGELOG.md`, `README.md`.
- **Docs:** `docs/diagnostics/codes/collab.md`, `docs/design/mockups/Collab{Compare,Conflicts}.dc.html`, `docs/design/m10-diff-collab-ui-conformance.md`, `docs/contributing/collab.md`, a user page `docs/user/git.md` on the drivers.

## Dependencies

| Needs | From |
|---|---|
| Decisions approved | done 2026-12-25 |
| Spec deltas synced into the living specs | task 1.3 (G0) |
| `.mag` reader and writer, `cell-io-safety` limits | M1, M2 (exist) |
| Region operations on rectangles (union, difference, components) | `db/` and `mask/` geometry (exist) |
| Isolated sessions | `mcp/` scratch sessions (exist) |
| Process runner | `platform/process_runner.hpp` (exists) |
| Technology planes, PDK store lookup | M1, `pdk/` (exist) |
| Consumers | `digital-flow-results` layout comparison (Q-DIGITAL-29); the MCP server and M11 agent through the command API |
