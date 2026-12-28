# Tasks

How this plan runs:
- **Section 1 is done.** Task 1.3 (gate G0) synced the deltas on 2026-12-27 (2 capabilities: 2 added, 5 modified requirements) and dropped the delta folder. Every decision this change cites was approved on 2026-12-25 under the user's standing rule (follow the recommendation).
- Gates and rounds follow design D1: R1 (scaffold, snapshot, diff, `diff` command and diff driver, golden authoring and Magic captures, boards), R2 (merge and its driver, setup, settings split, compare and overlay screens), R3 (git service, sync, Changes panel, conflict resolver, digital layout comparison, perf, fuzz runs, exit). Tasks whose verification replays a Magic capture wait for G1-MAGIC or G2-LOAD.
- Each task ends with how it is verified.
- Workstreams edit only what design D3 assigns them. Shared files and hook C1 get additive edits in their own commit.
- Unit tests carry `[cap:<capability>][req:<exact requirement heading>]`; every requirement of `hefesto-collaboration-and-diff` and the amended "Project files" gets at least one.
- Every function stays at cognitive complexity 15 or below in the core (25 for the snapshot reader's record switch) and 8–12 in view models, measured with the cognitive-complexity skill; irreducible functions are flagged in the pull request.
- Unimplemented paths return the change's `CORE-NOTIMPL` code (design D15) until their workstream lands; none remains at exit.
- Golden references from Magic are captured in CI only (`golden-capture.yml`), never locally.
- Every file or user input read gets a limit (design D13) and a fuzz target or a fuzzed path.

## 1. DECIDE (R0; gate G0)

- [x] 1.1 Raise Q-COLLAB-1..22 in the new `docs/decisions/open-questions/COLLAB.md` with options and recommendations, recorded as approved 2026-12-25 under the user's standing rule (Q-COLLAB-21 also as a pre-approved input-limit row). Verify `check_milestone_readiness.py --milestone M10` lists no `hefesto-collaboration-and-diff` entry.
- [x] 1.2 Write the decision table `docs/decisions/m10-diff-collab-decision-table.md`, the spec deltas (`hefesto-collaboration-and-diff`: four MODIFIED, two ADDED; `hefesto-settings`: "Project files" MODIFIED) and the golden inventory `tests/golden/COLLAB/CASES.md`. Verify `openspec validate --all --strict`.
- [x] 1.3 Gate G0: sync the deltas into `openspec/specs/` (openspec sync), set `skip_specs: true` in `.openspec.yaml`, regenerate `docs/specs-index.md`. Verify `openspec validate --all --strict` and `python3 scripts/gen_specs_index.py`.

## 2. SCAFFOLD (R1; after G0)

- [ ] 2.1 The `collab` core area: `src/core/{include/hefesto,src}/collab/{snapshot,diff,regions,report,merge,git,cmd}/` with the interfaces of design D4 as area-contract headers, `sources.cmake`, `codes.cpp` with the codes of D15, `collab` in `HEFESTO_CORE_AREAS` and the test area list, the `CodeArea` row, `docs/diagnostics/codes/collab.md`, the next free `CORE-NOTIMPL` row (re-checked against main), in its own commit. Verify the build on the three CI legs and `scripts/check_core_includes.py`.
  - Round note (2026-12-27): landed (`collab` area, module skeletons with `sources.cmake` and `codes.inc`, the `CodeArea` row, `docs/diagnostics/codes/collab.md`, `CORE-NOTIMPL-016`: 015 is reserved by `m12-plowing`); the macOS debug build and `check_core_includes.py` pass locally. Open: the build on the three CI legs (the round PR's CI).
- [x] 2.2 Register `diff` (one line in `cmd/all_commands.cpp`) answering the `CORE-NOTIMPL` code; `help diff`; a test that no existing command abbreviation becomes ambiguous with `magic-compat` ON and OFF (Q-COLLAB-8), registering `diff` as exact-name only with ON if one does. Verify the help and abbreviation tests.
  - Round note (2026-12-27): `diff` is registered in the layout table and gets the plugin command-class row (`file_write`, the `-json` output path cannot be determined statically). The abbreviation test (`tests/unit/collab/command_test.cpp`) found no prefix of `diff` that resolved before, so `diff` stays an ordinary name in both modes.

## 3. SNAPSHOT (R1; after 2)

- [x] 3.1 `read_snapshot`: the cell-file grammar into the snapshot (paint per written type as canonical regions, `tri` records, uses, labels, ports, properties, elements, metadata), partial reads with `cell-file-format`'s messages. Verify a round-trip over every CELL golden input file and the "Paint XOR on one type" inputs.
  - Round note (2026-12-27): the reader is its own (no tile plane); lines are not split at 2047 characters, and a record split across lines by Magic's LF-skipping scanner is a format error. Every CELL golden input reads and compares equal to itself in both modes.
- [x] 3.2 The common grid of design D5 with checked arithmetic (`COLLAB-SNAP-003` on overflow). Verify "Different magscale" and an overflow test.
- [x] 3.3 `write_cell_text`: the cell writer into memory with `magic-compat` ON, for loaded cells and comparison sessions. Verify that a loaded CELL golden cell written this way equals its file.
  - Round note (2026-12-27): the in-memory text equals what `save` writes for every tiny-technology CELL golden input, and equals the file itself for those already in the writer's form (CELL-RD-11 is not, by design).
- [x] 3.4 The reading limits of D13 (rectangles per cell, `hier` cell count). Verify one test per limit, both modes.
  - Round note (2026-12-27): the rectangle and `hier` cell limits are tested in both modes with lowered values; the defaults are asserted equal to Q-COLLAB-21. In the flat scope each array placement also counts toward the rectangle limit (Q-COLLAB-25).

## 4. DIFF (R1; after 3)

- [x] 4.1 Paint XOR per type on canonical regions (strip sweep), exact areas. Verify "Paint XOR on one type" and triangle cases.
  - Round note (2026-12-27): triangles are compared as whole records with exact half-unit areas (Q-COLLAB-23).
- [x] 4.2 Keyed comparisons: instances (moved, transformed, array, added, removed), the rename pass (Q-COLLAB-4), labels and ports with multiplicity (Q-COLLAB-5), properties, elements, metadata (Q-COLLAB-6). Verify "Moved instance", "Renamed instance", "Only timestamps differ".
- [x] 4.3 Scopes `hier` and `flat` (Q-COLLAB-1), with the side resolver for children. Verify COLLAB-DIFF cases for both scopes.
  - Round note (2026-12-27): verified by unit tests on both scopes and the COLLAB-DIFF-07 replay through file sides.
- [x] 4.4 Regions and their order (Q-COLLAB-18). Verify "Region order" at engine level.
- [ ] 4.5 JSON schema 1 and the text form (design D6), byte-identical on the three platforms; truncation (Q-COLLAB-21). Verify "Too many changes" and a cross-platform digest in CI.
  - Round note (2026-12-27): JSON schema 1 and the text form landed (own printer: two spaces, LF, scalar arrays on one line; lambda as exact decimals or `p/q`, Q-COLLAB-24); "Too many changes" passes at the real limit. Open: the cross-platform digest in CI (COLLAB-DIFF-08).
- [ ] 4.6 Replay COLLAB-SAVE-01..05 (no-op save bytes equal Magic's and `diff` is empty) and COLLAB-XOR-01..04 (area equality with Magic's `xor`) after G1-MAGIC. Verify the golden replay on the three CI legs.
  - Round note (2026-12-27): waits for G1-MAGIC (task 10.3).
- [ ] 4.7 The `diff` command with the side specifiers (loaded cell, path, `saved:`, `git:` answering `COLLAB-GIT-004` until section 6), background progress and cancellation, the Tcl return value. Verify command tests, both modes.
  - Round note (2026-12-27): the command, its side specifiers (`git:` answers COLLAB-GIT-004), `-json`, the text form and the Tcl return value landed with tests in both modes; the engine takes a cancel token. Open: running in the background with progress and cancellation from the shell's job host (the command runs in the foreground until the SHELL rounds wire it).
- [x] 4.8 `hefesto-cli diff <a> <b>` (exit 0 with no layout difference, 1 with differences, 2 on error) and `hefesto-cli diff --git-driver` with git's seven arguments (exit 0 whenever it ran, because git treats a non-zero exit of an external diff as a failure). Verify CLI tests and COLLAB-DIFF cases through the CLI.
  - Round note (2026-12-27): CLI tests and COLLAB-DIFF-01, -03, -04 and -11 through `hefesto-cli diff`.

## 5. MERGE (R2; after 4)

- [ ] 5.1 Technology lookup (Q-COLLAB-14): `hefesto.project` up to the repository root, PDK store by `tech` line, `--tech`; the `technology` and `no-technology` conflicts (Q-COLLAB-12). Verify COLLAB-MRG cases for each branch.
- [ ] 5.2 Per-plane paint merge and conflict regions (design D7 step 3, Q-COLLAB-9). Verify "Automatic merge", "Same-plane conflict across types", "Touching edits merge".
- [ ] 5.3 Keyed-record merge and metadata (Q-COLLAB-11). Verify "Timestamps never conflict" and keyed-conflict cases.
- [ ] 5.4 Result writing through a scratch session and the cell writer, `magic-compat` ON (Q-COLLAB-13); unchanged sections identical to the base. Verify a test that a merge with no change on one side reproduces the other side's bytes for Magic-written inputs.
- [ ] 5.5 The `.conflicts.json` sidecar (schema 1), stderr lines, exit codes 0/1/2, stale sidecar removal (Q-COLLAB-10). Verify sidecar and exit-code tests.
- [ ] 5.6 `hefesto-cli merge <base> <ours> <theirs> [<path>]`. Verify COLLAB-MRG-01..10 through the CLI.
- [ ] 5.7 After G2-LOAD: COLLAB-MLOAD-01..04 show Magic reading the merged outputs without error and with the expected DRC and extraction. Verify the capture comparison.
- [ ] 5.8 `hefesto-cli git setup [--global]` (Q-COLLAB-16): `.gitattributes`, `.gitignore`, driver entries, printed changes, idempotent. Verify tests on a temporary repository with the runner's git.

## 6. GIT (R3; after 4)

- [ ] 6.1 `GitService` interface and the POSIX runner with the argument vectors, environment, timeout and output cap of design D9; version check (`COLLAB-GIT-001`). Verify tests with a fake process runner (exact argument vectors) and one with the runner's git.
- [ ] 6.2 `git:<rev>:<path>` sides and `log` of a cell for the Compare dialog. Verify "Repository configuration cannot run code" (a fsmonitor script that writes a marker file is not run) and COLLAB-GIT-03.

## 7. SETTINGS (R2)

- [ ] 7.1 `Workspace` in `.hefesto/workspace.json`; `hefesto.project` without open documents and window layout; migration on first save (design D8, Q-COLLAB-17). Verify "Window layout does not change the project file", "Old project file migrated", "Reopen project", and the existing settings tests unchanged.

## 8. SYNC (R3)

- [ ] 8.1 `platform::FileVersions` interface and the POSIX implementation (stamp, change detection). Verify unit tests with files changed by size, by mtime only and by content.
- [ ] 8.2 Hook C1 in the cell save path (no-op without a service); `COLLAB-SYNC-001`. Verify "Changed on disk before save" with a test service, and that the CELL goldens are unchanged without one.
- [ ] 8.3 The Apple implementation (`NSFileCoordinator`, `NSFileVersion`) built on macOS legs; unit tests through a fake version store. Verify the macOS CI leg.
- [ ] 8.4 Two-way per-region resolution in the core (apply chosen regions of one version to a copy of the other). Verify "Conflict on sync" at view-model level with a fake conflict version.

## 9. DIGITAL (R3; after 4)

- [ ] 9.1 Enable the layout comparison of the digital Runs window's Compare tab through `diff` on the two final layouts read into comparison sessions (Q-DIGITAL-29); remove the disabled notice. Verify the DF "Comparing runs" test updated in both modes.

## 10. GOLDEN (R1–R2)

- [x] 10.1 `tools/golden/authoring/collab_cases.py` and `tests/golden/COLLAB/cases/`: COLLAB-SAVE, -XOR, -DIFF, -MRG, -GIT inputs as listed in `CASES.md`. Verify the authoring script is deterministic (two runs, same bytes).
  - Round note (2026-12-27): `collab_cases.py` writes 33 cases (DIFF-10's large side is generated by `--generate`); two runs give identical bytes; `--check` passes. DIFF-12 (bench input), MLOAD-01..04 (task 10.5), SET-01 and SYNC-01..02 (unit and view-model tests) are not authored here, as `--not-authored` lists.
- [x] 10.2 `tools/golden/compare/collab_json.py` (exact mode for reports and sidecars, area mode for `xor` cross-checks). Verify its own tests.
  - Round note (2026-12-27): `collab-json` (exact) and `collab-xor-area[:<contact>=<r>+<r>]` registered in `tools/golden/compare`; 23 tests in `tools/golden/tests/test_collab_json.py`. XOR-02 counts the removed via under its residues because the diff reports written type names.
- [ ] 10.3 The COLLAB steps of `golden-capture.yml` and the G1-MAGIC capture of COLLAB-SAVE-01..05 and COLLAB-XOR-01..04 from Magic 8.3.694 in CI; references committed by the capture PR. Verify the capture run id and three identical captures.
  - Round note (2026-12-27): the COLLAB step of `golden-capture.yml` (`collab_cases.py --ci-capture`) landed. Open: the G1-MAGIC capture run (`collab_cases.py --dispatch`), three identical captures and the references PR.
- [ ] 10.4 The real-git CI case COLLAB-GIT-01..03 (setup, diff driver, merge driver on a scripted history). Verify the job on Linux and macOS legs.
- [ ] 10.5 G2-LOAD: capture COLLAB-MLOAD-01..04 (Magic loads the merged outputs of COLLAB-MRG-01..04, DRC count, extraction) in CI. Verify the capture run id.

## 11. DESIGN and SHELL (R1–R3)

- [x] 11.1 Boards `docs/design/mockups/CollabCompare.dc.html` and `CollabConflicts.dc.html` (compare dialog, overlay strip, Changes panel, conflict resolver, change-on-disk prompt), the conformance page. Verify the design review (delegable sign-off).
  - Round note (2026-12-27): boards and conformance page landed; the design review is a delegated sign-off. The `hefesto-design-system` "New screen" bullet is spec text flagged on the round PR, needed before task 11.2.
- [ ] 11.2 File > Compare With ▸ (Saved Version, File…, Git Revision…, Conflict Version) and the comparison session (Q-COLLAB-19). Verify "Comparison does not touch the edit session".
- [ ] 11.3 The overlay pass in `canvas_overlay.cpp` with the styles of Q-COLLAB-18, Previous/Next, Show A/B, counts. Verify "Step through changes" and a headless image test of the three styles.
- [ ] 11.4 The iPad swipe view model (M14 screen). Verify a view-model test that a swipe toggles A and B.
- [ ] 11.5 The Changes panel (tree, selection zooms). Verify view-model tests.
- [ ] 11.6 The conflict resolver for merge sidecars and sync conflicts. Verify view-model tests that resolving every conflict saves the cell and removes the sidecar.
- [ ] 11.7 The change-on-disk prompt (Reload, Keep mine, Compare) on focus and on save. Verify view-model tests and a CI window test on Linux.

## 12. PERF (R3)

- [ ] 12.1 `bench/collab/` (generated 10^6-rectangle versions) and the `collab-bench` job in `perf.yml` with a recorded runner baseline (Q-COLLAB-22). Verify the job; the M3 Pro run is the user's item.

## 13. FUZZ (R1–R3)

- [ ] 13.1 `fuzz_collab_snapshot` (cell text), `fuzz_collab_sidecar` (sidecar JSON), `fuzz_collab_git_args` (git driver argument vectors and `log` output). Verify each builds and runs in the fuzz CI smoke.
  - Round note (2026-12-27): R1 part: `fuzz_collab_snapshot` with its seed corpus (two sides per input, both modes, cell and flat scope); its seeds run as `fuzz-seeds.fuzz_collab_snapshot`. Open: `fuzz_collab_sidecar` (R2) and `fuzz_collab_git_args` (R3), and the fuzz CI smoke run.
- [ ] 13.2 Ten minutes per target in fuzz-nightly with no finding. Verify the nightly run id.

## 14. INTEGRATION (R3; exit, design D16)

- [ ] 14.1 Retire this change's `CORE-NOTIMPL` row ("Retired in M10, never reused"). Verify grep and the scaffold test.
- [ ] 14.2 `docs/contributing/collab.md`, `docs/user/git.md` (setup, drivers, conflicts, the tech-free paint caveat), roadmap M10 status, CHANGELOG, README. Verify review.
- [ ] 14.3 Fill the D16 exit table in `docs/roadmap.md` with run ids; the user's items (manual runs on Linux and macOS, the two-device iCloud check, the M3 Pro bench) listed as such. Verify `check_requirement_coverage.py` and `openspec validate --all --strict`.
- [ ] 14.4 Archive the change after the exit table is met.
