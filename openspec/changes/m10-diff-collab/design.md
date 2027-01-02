# Design: M10 collaboration and layout diff (hefesto-collaboration-and-diff)

> Drafted 2026-12-25 against origin/main 0619ebb52. Every decision this design cites was approved on 2026-12-25 with its recommended option under the user's standing rule of 2026-12-02 ("follow the recommendation"); see "Decisions this design depends on". The spec deltas under `specs/` carry the answers and are synced into the living specs at G0 (task 1.3).

## Context

See proposal.md for the motivation and what exists. The conventions of M0–M10 hold:
- SPDX headers; Catch2 tags `[cap:<capability>][req:<exact requirement heading>]`.
- Diagnostic codes `COLLAB-<GROUP>-NNN` in `docs/diagnostics/codes/collab.md` (D15).
- Cognitive complexity at most 15 per function in the core and 8–12 in the shell view models (cognitive-complexity skill); the snapshot reader's record switch may go to 25. Irreducible functions are flagged in the pull request.
- No UI, GPU, Raven or process headers in the core (`scripts/check_core_includes.py`); the core declares the git and file-version interfaces, `platform_posix` implements them.
- Golden expected outputs that come from Magic are captured only in CI (`golden-capture.yml`, Magic 8.3.694 at fc5daa9e); Magic is never run locally.
- Crashes, undefined behaviour and hangs are fixed in both `magic-compat` modes (X-2 tier 1).

What is particular to this change:

1. **Magic has no diff.** The capability is native. Two Magic behaviours still matter: the cell writer (what a no-op save produces, and the canonical per-type decomposition) and `xor` (a same-type XOR Magic computes, which cross-checks the paint diff). Both are captured from Magic in CI (D12).
2. **One model for every side.** Files from git, files from sync, the edit state and layouts read from GDS all become cell-file text first and then one technology-free snapshot (Q-COLLAB-2). The git diff driver therefore needs no PDK; only the merge needs the technology, for planes (Q-COLLAB-14).
3. **The merge must never lose paint or produce a file Magic reads differently.** The per-plane conflict rule (Q-COLLAB-9) and the canonical writer (Q-COLLAB-13) give that; a CI case loads every merged golden output in Magic (D12).
4. **Git is the user's program, and a repository can name programs git runs.** The desktop runs git read-only with repository-configured programs disabled (Q-COLLAB-15).

## Goals / Non-Goals

**Goals:**
- Every requirement of `hefesto-collaboration-and-diff` (six after the deltas) and the amended "Project files" of `hefesto-settings`, on Linux and macOS; the core (snapshot, diff, merge, file versions) on iPadOS, with view models tested.
- A git diff driver and merge driver that work in a plain repository with `hefesto-cli` on the `PATH`.
- The digital flow's layout comparison enabled (Q-DIGITAL-29).

**Non-Goals:** see proposal.md "Non-goals".

## Decisions

### D1. Rounds and gates

| Gate | Passes when | Unlocks |
|---|---|---|
| G0 decisions | Every row has a `Resolution:` line (done 2026-12-25); the spec deltas are synced into the living specs and `skip_specs: true` is set (task 1.3); `openspec validate --all --strict` passes. | every other task |
| G1-MAGIC | COLLAB-SAVE-01..05, COLLAB-XOR-01..04 captured from Magic in CI and committed by the capture PR. | the replay checks of tasks 4.6 and 5.7 |
| G2-LOAD | COLLAB-MLOAD-01..04 captured: Magic loads Hefesto's merged outputs (authored from the MERGE round's results). | the merge exit row |
| Exit | D16 | the collaboration part of M10 |

| Round | Core | Golden and tooling | Desktop, CLI, perf |
|---|---|---|---|
| R1 | SCAFFOLD (2); SNAPSHOT (3); DIFF (4) | GOLDEN authoring, G1-MAGIC captures (10.1–10.3); fuzz targets of R1 (13.1) | `diff` command and `hefesto-cli diff`, git diff driver (4.7, 4.8); DESIGN boards (11.1) |
| R2 | MERGE (5); SETTINGS (7) | merge hand-oracle cases, the real-git CI case (10.4), G2-LOAD capture (10.5) | `hefesto-cli merge`, `git setup` (5.6, 5.8); SHELL compare and overlay (11.2–11.4) |
| R3 | GIT (6); SYNC (8) | — | SHELL Changes panel, conflict resolver, change-on-disk prompt (11.5–11.7); digital layout comparison (9.1); PERF (12); fuzz runs (13.2); INTEGRATION (14) |

R1 starts after G0. Tasks whose verification replays a Magic capture wait for its gate; their unit tests on hand-written cells do not.

### D2. Licence boundary

- **Magic** (UC Berkeley notice): nothing is ported. The snapshot reader follows the grammar of `cell-file-format`, which Hefesto already implements. Magic runs only in CI to capture references.
- **git** (GPL-2.0): never linked, bundled or vendored; the desktop runs the user's installation as a separate process, and CI uses the git of the runner image. No libgit2.
- **Apple file version API**: a platform framework, used through `platform_posix/apple/`; no notice needed.
- **No new linked dependency.** JSON uses nlohmann/json (core dependency).

### D3. Layout of the code, workstreams and ownership

New core area `collab` (prefix `COLLAB-`):

| Module | Path (`src/core/{include/hefesto,src}/collab/…`) | Owner |
|---|---|---|
| Snapshot model and cell-file reader, common grid | `snapshot/` | SNAPSHOT |
| Region XOR, keyed comparisons, renames, scopes | `diff/` | DIFF |
| Difference regions and their order | `regions/` | DIFF |
| JSON report (schema 1) and text form | `report/` | DIFF |
| Three-way merge, conflicts, sidecar, technology lookup | `merge/` | MERGE |
| Git service interface, argument builder, output parsers | `git/` | GIT |
| `diff` command, side specifiers | `cmd/` | DIFF |
| File-versions interface | `platform/file_versions.hpp` (existing area, additive) | SYNC |
| POSIX and Apple file versions | `src/platform_posix/src/file_versions_posix.cpp`, `src/platform_posix/apple/file_versions_apple.mm` | SYNC |
| CLI `diff`, `merge`, `git setup` | `src/cli/collab_*.cpp` | DIFF, MERGE |
| Desktop screens | `src/shell/desktop/src/collab_*.cpp` | SHELL |

| Workstream (tasks.md section) | Requirements | Owns (may edit) |
|---|---|---|
| DECIDE (1) | — | `docs/decisions/open-questions/COLLAB.md`, `docs/decisions/m10-diff-collab-decision-table.md`, the living specs touched by the deltas |
| SCAFFOLD (2) | — | the skeletons above, `docs/diagnostics/codes/collab.md`, the `CORE-NOTIMPL` row; additive lines in `src/core/CMakeLists.txt`, `diag/codes.cpp`, `diag/area_codes.hpp`, `cmd/all_commands.cpp`, `tests/unit/CMakeLists.txt` |
| SNAPSHOT (3) | "Structural layout diff" (sides, units), "Diff and merge input limits" (reading) | `collab/snapshot/` |
| DIFF (4) | "Structural layout diff", "Visual diff" (regions, order), "Git-friendly workflow" (diff driver) | `collab/{diff,regions,report,cmd}/`, `src/cli/collab_diff.cpp` |
| MERGE (5) | "Git-friendly workflow" (merge helper, setup) | `collab/merge/`, `src/cli/collab_{merge,git_setup}.cpp` |
| GIT (6) | "Git-friendly workflow" (desktop git) | `collab/git/`, the POSIX git runner in `src/platform_posix/` |
| SETTINGS (7) | `hefesto-settings` "Project files" | `settings/project_settings.cpp` and its tests (named exception, signed off on the round PR) |
| SYNC (8) | "Document sync" | `platform/file_versions.hpp`, the two implementations, hook C1 |
| DIGITAL (9) | `digital-flow-results` "Comparing runs" (layout action) | the Compare tab's layout action in `digital_run_detail_model.cpp` (named exception) |
| GOLDEN (10) | the COLLAB cases | `tests/golden/COLLAB/`, `tools/golden/authoring/collab_cases.py`, `tools/golden/compare/collab_json.py`, the COLLAB steps of `golden-capture.yml` |
| DESIGN, SHELL (11) | "Visual diff", "Document sync" (screens) | `docs/design/mockups/Collab*.dc.html`, `docs/design/m10-diff-collab-ui-conformance.md`, `src/shell/desktop/src/collab_*.cpp`, menu entries in `menu_bar_model.cpp`, the overlay pass in `canvas_overlay.cpp` |
| PERF (12) | "Diff and merge throughput" | `bench/collab/`, the `collab-bench` job of `perf.yml` |
| FUZZ (13) | limits | `tests/fuzz/fuzz_collab_*.cpp` |
| INTEGRATION (14) | exit | `docs/roadmap.md`, `CHANGELOG.md`, `README.md`, `docs/contributing/collab.md`, `docs/user/git.md` |

**Hook C1 (cell save path).** Before a cell file is written, the save path asks `FileVersions::changed_since_load(path, stamp)`; a change refuses the write with `COLLAB-SYNC-001` and hands the choice to the shell. With no `FileVersions` service installed (the default in tests and in `hefesto-cli`), the hook does nothing, so existing save behaviour and every golden case are unchanged. The edit is one call in the save function, reviewed by the CELL owner on the round PR.

Merge protocol for shared files: additive edits only, each in its own commit; the second change to merge rebases and keeps both sides (as m10-plot-route D1).

### D4. Interfaces

```cpp
namespace hefesto::collab {
struct Grid { std::int64_t num = 1, den = 1; };          // one unit = num/den lambda
struct Region { std::vector<db::Rect> rects; };          // disjoint, canonical order
struct UseRec { std::string id, child; Transform t; ArrayParams array; std::string path; std::int32_t ts; db::Rect box; bool locked; };
struct LabelRec { /* text, type, rect, font, size, rotation, offset, just, sticky, port index, class, use */ };
struct Snapshot {
  std::string cell, tech; Grid grid; std::int32_t timestamp;
  std::map<std::string, Region> paint;                   // by written type name
  std::vector<UseRec> uses; std::vector<LabelRec> labels;
  std::map<std::string, std::string> properties, elements;
  bool truncated = false;
};
diag::Outcome<Snapshot> read_snapshot(std::string_view mag_text, const Limits&);
diag::Outcome<std::string> write_cell_text(const db::CellDef&, const tech::Technology&);  // magic-compat ON writer, in memory
struct DiffOptions { Scope scope = Scope::cell; bool metadata = false; };
struct Report { /* per cell: paint, instances, labels, properties, elements, metadata, regions; truncated */ };
Report diff(const Side& a, const Side& b, const DiffOptions&, const Limits&, CancelToken);
struct MergeResult { std::string text; std::vector<Conflict> conflicts; };
diag::Outcome<MergeResult> merge3(std::string_view base, std::string_view ours, std::string_view theirs,
                                  const tech::Technology&, const Limits&);
}
namespace hefesto::platform {
class FileVersions {   // installed by the shell; absent in hefesto-cli and tests
 public:
  virtual Stamp stamp(const Path&) = 0;
  virtual bool changed_since_load(const Path&, const Stamp&) = 0;
  virtual std::vector<ConflictVersion> unresolved_conflicts(const Path&) = 0;   // empty off Apple
  virtual diag::Outcome<void> mark_resolved(const Path&, const ConflictVersion&) = 0;
};
}
```

A `Side` is a resolved side specifier: snapshot text plus a label for reports. Side resolution (loaded cell → writer text; `saved:` → file read; `git:` → GitService `show`) is in `collab/cmd/`, not in the diff engine.

The `GitService` interface (`collab/git/git_service.hpp`) has `toplevel(path)`, `log(path, max)`, `show(rev, path)`, `version()`; its POSIX implementation runs the argument vectors of D9 through `platform::ProcessRunner`.

### D5. Snapshot reader and common grid (SNAPSHOT)

- The reader accepts the grammar of `cell-file-format` "Overall file grammar" and records what the snapshot needs; it does not build tile planes. Rectangles of one type section are collected and normalised into a disjoint canonical region (union, then maximal horizontal strips, sorted by bottom then left). `tri` records are kept as triangles: the region code handles split rectangles by their two halves (the same representation `xor` uses).
- `magscale L0 L1` sets the side's grid to (L0, L1). For two sides the common grid is the coarsest grid on which both are exact: with each side's unit reduced to p/q lambda, the common unit is gcd(p_a, p_b) / lcm(q_a, q_b) lambda, and each side's coordinates are multiplied by its unit divided by the common unit (an integer). Every coordinate is multiplied into it with checked 64-bit arithmetic; an overflow is `COLLAB-SNAP-003`.
- Format errors follow `cell-file-format` "Format errors and partial reads": a side Magic would read partially is read partially, with the same messages as diagnostics, and the report says so.
- Limits of D13 are checked while reading.

### D6. Diff engine, regions and report (DIFF)

- **Paint.** For each type name in either side: removed = A \ B, added = B \ A, computed on the canonical regions by a sweep over strips (no tile plane). Areas are exact integers in the common grid.
- **Keyed records.** Instances by id, then the rename pass of Q-COLLAB-4 over the unmatched ids (a unique match by (child, transform, array)); labels with the keys of Q-COLLAB-5, matched with multiplicity (the k-th equal key on one side matches the k-th on the other); properties and elements by name.
- **Scopes.** `hier` walks both hierarchies breadth-first from the tops by child name, reading each child through the side's resolver (for `git:` sides, the child path relative to the parent's folder at the same revision); a child missing on one side is an added or removed cell. `flat` flattens with each use's transform and array into the top's grid, per type, then diffs paint only.
- **Regions.** The union of all added and removed areas and changed-instance boxes, split into connected components (8-connectivity: touching edges and corners join), each with its box; ordered by box top descending, then box left ascending, then the component's first rectangle (a total order).
- **JSON schema 1.** Keys in this order: `schema` (1), `scope`, `scale` ([num, den]), `a`, `b` (labels), `truncated`, `cells` (sorted by name) each with `name`, `status` (`same`, `changed`, `added`, `removed`), `paint` (sorted by type: `type`, `added`, `removed` as rectangle arrays `[l,b,r,t]`, `addedArea`, `removedArea`), `instances` (sorted by id: `id`, `change` (`added`, `removed`, `moved`, `transformed`, `array`, `renamed`), `from`, `to`), `labels`, `properties`, `elements`, `metadata` (only with `-metadata`), `regions` (`box`, member counts). Two-space indentation, LF, no trailing spaces; byte-identical for the same inputs on every platform.
- **Text form.** One line per change, `<cell>: <category> <change> <detail>`, in the JSON order; the git driver prints a header `diff --hefesto a/<path> b/<path>` first. Empty output means no layout difference.
- **Command.** `diff` runs in the background with progress and cancellation like other long commands; from Tcl it returns the report as a nested list in the JSON order.

### D7. Merge (MERGE)

1. Read base, ours and theirs as snapshots in one common grid (D5). A different `tech` line on any side: conflict `technology`, result = ours (Q-COLLAB-12).
2. Find the technology (Q-COLLAB-14). None: conflict `no-technology`, result = ours.
3. **Paint per plane.** For each plane P: for each side s, Δs(P) = ⋃ over P's types of (s \ base) ∪ (base \ s). Conflict region C(P) = Δours ∩ Δtheirs minus the area where ours and theirs agree on every type of P. Each connected component of C(P) with positive area is one conflict. Result per type t on P: base, with ours' changes applied everywhere in Δours, then theirs' changes applied in Δtheirs \ C(P). Stacked contacts are handled by their residues on each plane, as written.
4. **Keyed records.** For each key: unchanged on both → base; changed on one → that side; changed identically → that value; otherwise conflict, result = ours. Metadata per Q-COLLAB-11.
5. Build a cell in a scratch session of that technology from the result snapshot and write it with the cell writer, `magic-compat` ON (Q-COLLAB-13).
6. Write the result over ours; on conflicts write `<ours path>.conflicts.json` (schema 1: `schema`, `cell`, `conflicts` each with `kind`, `plane` or `key`, `box`, `ours`, `theirs`, `base` records) and exit 1; else remove a stale sidecar and exit 0. Exit 2 for a usage or read error, with nothing written.

The merge of `hefesto.project` and settings files stays git's text merge: they are line-oriented with stable key order.

### D8. Settings split (SETTINGS)

`ProjectSettings` gains `Workspace` (open documents, window layout) read from and written to `.hefesto/workspace.json` (sorted keys, two spaces, LF). Reading an old `hefesto.project` with those keys fills `Workspace` and marks the project dirty; the next project save writes both files without the keys in `hefesto.project`. `hefesto-cli` never writes `workspace.json`.

### D9. Git invocation (GIT)

Every call is `git -C <repo> -c core.fsmonitor=false -c core.hooksPath=<empty app-private dir> -c diff.external= -c core.pager=cat <sub> --no-textconv --no-ext-diff …` (the last two where the subcommand takes them), with environment `GIT_TERMINAL_PROMPT=0`, `GIT_OPTIONAL_LOCKS=0`, `LC_ALL=C`, from the login environment of Q-DIGITAL-24's helper. Used subcommands: `rev-parse --show-toplevel`, `log --format=%H%x00%an%x00%aI%x00%s -n <max> -- <path>`, `show <rev>:<path>`, `cat-file -s`, `ls-files`, `version`. Output beyond 256 MiB or a run beyond 30 s is killed (`COLLAB-GIT-002`, `-003`). Version below 2.25: `COLLAB-GIT-001`. Git is optional: without it the Compare dialog hides the revision source.

### D10. File versions and sync (SYNC)

- **POSIX.** `stamp` = (size, mtime ns, SHA-256 of the content); `changed_since_load` compares size and mtime first and the hash only when they differ.
- **Apple** (`file_versions_apple.mm`): the same stamp, plus `NSFileVersion unresolvedConflictVersionsOfItemAtURL:`, and reads and writes through `NSFileCoordinator`; `mark_resolved` sets `resolved = YES` and removes other versions only after the user's choice is saved. Built and unit-tested on macOS CI legs with a fake; the iCloud path is exercised manually (D16).
- The shell checks on window focus and the save path checks before writing (hook C1). The resolver drives the two-way per-region choice: it computes the diff of the current version and the conflict version, applies the chosen regions to a copy of the current cell, and saves it.

### D11. Desktop (DESIGN, SHELL)

Boards first (`CollabCompare.dc.html`, `CollabConflicts.dc.html`), reviewed against `hefesto-design-system`, then:
- **File > Compare With ▸** "Saved Version", "File…", "Git Revision…" (desktop, git present), "Conflict Version" (when the platform reports one).
- **Compare overlay** on the canvas (styles of Q-COLLAB-18), a bottom strip with counts per category, "Previous" / "Next" (keys `[` and `]`), "Show A" / "Show B" (key `\`), "Close".
- **Changes panel**: the report as a tree (cell, category, change), selecting a row zooms to it.
- **Conflict resolver**: opened from the merge sidecar or a sync conflict; per conflict "Take ours" / "Take theirs"; "Save" writes the cell and removes the sidecar.
- **Change-on-disk prompt**: "Reload", "Keep mine", "Compare".
- Accessibility labels for each control; view models tested headless; iPadOS screens (swipe A/B) in M14 on the same view models.

### D12. Golden-case plan (GOLDEN)

`tests/golden/COLLAB/CASES.md` (new area; the product index lists it under the native specs):
- **Magic captures in CI (G1-MAGIC).** COLLAB-SAVE-01..05: Magic loads and saves, unedited, five cells (sky130A `inv` from the M2 cases, a cell with arrays, one with labels and ports of every kind, one with properties and a `magscale` line, one with stacked contacts and `tri` records); the reference is the saved bytes. Hefesto must produce the same bytes and an empty `diff`. COLLAB-XOR-01..04: Magic flattens version A into a fresh cell and runs `xor` against version B for single-type changes (offset metal1, a removed via, a moved instance, a triangle); the reference is the `.mag` Magic writes. The comparator checks that the union of Hefesto's added and removed areas per type equals the area of Magic's XOR result (`collab_json` comparator, area mode).
- **Magic loads merged files (G2-LOAD).** COLLAB-MLOAD-01..04: the merge results of COLLAB-MRG-01..04, loaded in Magic with `drc catchup`, `drc count total` and `extract all`; the capture is Magic's console and the `.ext` files. The check: no read error, and DRC and extraction equal to the same layout built directly.
- **Hand oracles (no Magic).** COLLAB-DIFF-01..12 (every spec scenario, renames, labels with multiplicity, properties, elements, scopes, metadata, truncation), COLLAB-MRG-01..10 (disjoint paint, same-plane conflict, touching edits, keyed conflicts, timestamps, technology mismatch, no technology, `magscale` sides), COLLAB-GIT-01..03 (a CI job with the runner's git: `git setup`, then `git diff` through the driver and `git merge` through the merge driver on a scripted three-commit history; the fsmonitor scenario).
- Captures run only in `golden-capture.yml`; nothing is run against Magic locally.

### D13. Limits

As specified in "Diff and merge input limits" (Q-COLLAB-21), in `collab::Limits`, each with a code (`COLLAB-LIMIT-001..007`). The cell-io-safety limits come from the existing reader constants.

### D14. Threading and cancellation

`diff` and `merge3` take a cancel token checked per type and per cell. `hier` reads children sequentially (deterministic order); the per-type XORs may run on the task executor with results gathered in type-name order, so output is identical for any thread count. Git calls and file-version checks run off the UI thread in the shell's job host.

### D15. Diagnostic codes

`COLLAB-SNAP-001..` (read errors, grid overflow), `COLLAB-DIFF-001..` (side not found, scope errors), `COLLAB-MERGE-001..` (technology mismatch, no technology, write failure), `COLLAB-GIT-001..` (version, timeout, output limit, not a repository), `COLLAB-SYNC-001..` (changed on disk, conflict version unreadable), `COLLAB-LIMIT-001..007`. Each listed in `docs/diagnostics/codes/collab.md` with severity and text; unlanded paths answer the next free `CORE-NOTIMPL` code (015 on main at plan time; SCAFFOLD re-checks), retired at exit.

### D16. Exit list

| Item | Evidence |
|---|---|
| Coverage of `hefesto-collaboration-and-diff` (6 requirements) and `hefesto-settings` "Project files" | `check_requirement_coverage.py --capability hefesto-collaboration-and-diff --classes exact,behavioral,native` |
| COLLAB goldens replay on Linux x86_64, Linux aarch64, macOS arm64; G1-MAGIC and G2-LOAD captured | CI run ids |
| Real-git CI case green | CI run id |
| Fuzz targets 10 minutes each, no finding | fuzz-nightly run id |
| `collab-bench` gate on the runner; M3 Pro numbers | perf run id; the user's M3 Pro run |
| No `CORE-NOTIMPL` path of this change left; row retired | grep |
| Digital layout comparison enabled; DF test updated | CI run id |
| Desktop screens, board conformance, design review | `docs/design/m10-diff-collab-ui-conformance.md`; the review sign-off (delegable) |
| Manual runs on Linux and macOS; the two-device iCloud sync check | the user's items |
| `openspec validate --all --strict`; roadmap, CHANGELOG, README | CI |

## As landed (R1)

Round R1 (2026-12-27) landed G0 (task 1.3), SCAFFOLD, SNAPSHOT, DIFF (except the background run of 4.7, the CI digest of 4.5 and the G1-MAGIC replay 4.6), the GOLDEN authoring and comparator with the capture step, the boards, and the snapshot fuzz target. What differs from the plan above:

- **Codes.** `CORE-NOTIMPL-016`, not 015: `m12-plowing` reserves 015 in its plan. After R1 only `merge3()` answers it. The area is assembled from fragments (`snapshot/`, `diff/`, `merge/`, `git/` `codes.inc`, and `codes_shared.inc` for LIMIT and SYNC). `COLLAB-GIT-002` and `-003` are not declared: D9 names them for a killed git call, while D13 gives the same two limits `COLLAB-LIMIT-006` and `-007`. The GIT workstream chooses.
- **Model (D4).** The snapshot uses its own `collab::Box` (64-bit, closed-open), not `db::Rect`. The common grid can exceed 32-bit coordinates, and the snapshot never touches the database. `Region` is a plain `std::vector<Box>` in canonical form (`collab/regions/region.hpp`). `Side` carries the top's text, its folder and a `ChildResolver`. File sides find children at `<parent folder>/<use path>/<child>.mag` (or `.mag.gz`), loaded sides use the loaded cells first.
- **Reader (D5).** The reader is its own line reader. Lines are not split at 2047 characters, a line of only spaces or tabs is skipped like a blank line, and a `rect` record continued on the next line (Magic's LF-skipping scanner) is a format error. Scaled property values (`dimension`, `FIXED_BBOX`, `OBS_BBOX`, `MASKHINTS_*`) are kept as integers so that the common grid applies to them. Other properties are compared as written. `write_cell_text` is the only snapshot file that sees the database.
- **Triangles (Q-COLLAB-23).** Triangles are compared as whole records. A triangle on one side only is a five-element entry `[l, b, r, t, "corner"]` in `added` or `removed`. `addedArea` and `removedArea` are exact and may end in `.5`. The plan said "integers", so this is a schema-1 detail recorded here.
- **Instances.** A changed child under the same id is reported as `removed` plus `added`. A transform and an array change of one id are two entries. The lock flag, path, use timestamp and box are metadata (`use <id> locked|path|timestamp|box`), and so are renamed pairs.
- **Labels.** The JSON entry is `change`, `text`, `from`, `to`. The `from` and `to` objects carry every attribute (`type`, `rect`, `position`, `sticky`, `font`, `size`, `rotation`, `offset`, `port`, `portAttrs`). Properties and elements are `name`, `change`, `from`, `to`, with each value's text form.
- **Regions (D6).** Components are computed over the individual change items: every added or removed rectangle, every triangle's box, and the old and new boxes of each changed instance. A region's `paint` and `instances` counts are therefore its member counts. Regions are computed before the per-category truncation.
- **Text form.** Lambda is printed as an exact decimal, or as a reduced fraction `p/q` when there is none (Q-COLLAB-24). Regions are not printed. The git driver prints its header only when there is a difference.
- **Limits (D13).** In the flat scope each array placement counts toward the 2^22 rectangle limit (Q-COLLAB-25). Crafted coordinates saturate in the instance geometry and in Magic's record scanner instead of overflowing. The common grid itself is checked (`COLLAB-SNAP-003`).
- **Command.** `diff` runs in the foreground; the engine takes a cancel token that the shell's job host will drive (open in 4.7). Its plugin command class is `file_write` with an undetermined target (`-json`). `diff` made no typed abbreviation ambiguous, so it is an ordinary name in both modes (Q-COLLAB-8).
- **CLI.** `hefesto-cli diff` is dispatched before option parsing, like `mcp` and `plugin` (`src/cli/collab_diff.cpp`). Its options are `--scope`, `--metadata` and `--json`. In git-driver mode the cell is named after the driver's path argument, and `/dev/null` is the empty side.
- **Golden (D12).** The min tech is `drctest.tech` (1 lambda = 0.01 µm). XOR cases run `flatten -nolabels xorres` from version A and `xor -nolabels xorres` from version B. XOR-02's area check counts the via under its residues (`collab-xor-area:via1=metal1+metal2`), because the diff reports written type names. DIFF-10's large side is generated by `collab_cases.py --generate`.
- **Open after R1.** The CI legs (2.1), the cross-platform digest (4.5), the G1-MAGIC capture and replay (10.3, 4.6), the background run (4.7), and the fuzz smoke of the R1 target (13.1). The `hefesto-design-system` "New screen" bullet for the boards is spec text, flagged on the round PR.

## As landed (R2)

Round R2 (2026-12-28) landed MERGE (5.1–5.6, 5.8), SETTINGS (7.1), the background run of `diff` (4.7), the COLLAB-DIFF-08 digest test (4.5) and `fuzz_collab_sidecar` (13.1). It raised Q-COLLAB-26..29, approved under the user's standing rule. What differs from the plan above:

- **merge3() (D4, D7).** `merge3(base, ours, theirs, const tech::Technology*, MergeOptions)`: a null technology is the `no-technology` conflict, so the caller's lookup and the merge stay apart. A side read partially or stopped by a limit merges nothing (`COLLAB-MERGE-004`, quoting the format error or the `COLLAB-LIMIT-*` text, exit 2). A technology whose name is not the files' `tech` line is a `technology` conflict, as different `tech` lines are (Q-COLLAB-27). Read warnings of the three sides come back prefixed `base:`, `ours:`, `theirs:`.
- **Paint (D7 step 3).** Types the technology does not know (for example `checkpaint`, which Magic writes) are a plane of their own named after the type. A type takes ours' changes over the union of its planes' changed areas and theirs' over the union of its planes' changed areas minus their conflict regions, so a contact on several planes gets one consistent result. Triangles are whole records (Q-COLLAB-23): their boxes count in the changed areas, and a triangle theirs added or removed inside a conflict region is not applied.
- **Records (D7 step 4).** Keys carry their multiplicity as ` #k` (k ≥ 2). The result's order of instances and labels follows ours, or theirs when ours kept the base's order, then the other side's new keys. Instance values compared are child, transform, array and lock; the timestamp and box follow the larger child timestamp and the path follows Q-COLLAB-11. Ports and labels are keyed apart (conflict kinds `port` and `label`).
- **Result (D7 step 5).** The merged snapshot is printed in the reader's grammar with `magscale` of the common grid, read into a scratch `EditorState` of the technology on a memory file system (its database rescale is a no-op: the cell is empty while its header is read) and written by `cell::write_mag` with magic-compat ON. The scratch session registers a glyph-less font for each font a label names, so `flabel` records survive whatever fonts are installed (the writer needs only the name), and its `property compat` follows Q-COLLAB-29.
- **Sidecar (D7 step 6).** Schema 1 adds `scale` (the common grid of the boxes) after `cell`. Paint sides are `{type: [[l,b,r,t], ...]}` clipped to the conflict box; record sides are the record's cell-file text or `null`; `technology` sides are the `tech` lines. The read-back refuses text over 16 MiB (`COLLAB-LIMIT-005`) and text nested deeper than schema 1 (6 levels) before parsing (`COLLAB-MERGE-007`). The sidecar sits beside git's `%P` (Q-COLLAB-26).
- **Technology (Q-COLLAB-14).** `--tech` is an override (Q-COLLAB-14's recommendation), then the nearest `hefesto.project` up to the folder holding `.git` (Q-COLLAB-27), then the PDK store by the `tech` line (PDK_ROOT, else `~/.ciel`). The spec's "Git-friendly workflow" lists `--tech` last; flagged on the round PR.
- **CLI.** `hefesto-cli merge` and `hefesto-cli git setup` are dispatched before option parsing, like `diff` (`src/cli/collab_merge.cpp`, `src/cli/collab_git_setup.cpp`). `git setup` runs the user's git as argument vectors with `-c core.fsmonitor=false`; outside a repository only `--global` works, and then only the driver entries are set. Neither is a registered command, so no plugin command-class row is added.
- **Diff command (4.7).** `diff` runs in the session's job host (`editor.mask.write_host`, the desktop's progress card, as the mask writers and the seal ring generator do) when there is one; the engine's cancel token ticks the card and checks its Cancel and the session's Ctrl-C. A Ctrl-C fails with `[Interrupted]`, a Cancel with `COLLAB-DIFF-004`. `git:` sides still answer `COLLAB-GIT-004` (section 6).
- **Settings (D8).** `ProjectFile` holds `Workspace workspace` (open documents, window layout) and `legacy_workspace`. `to_text` never writes the workspace; `save_project` writes `.hefesto/workspace.json` only when the workspace is not empty, and `save_workspace` writes only that file (Q-COLLAB-28). `project new` writes no workspace file (its front end opens `ProjectCreated::top_cell`), so the OPS-TPL inputs are unchanged and only the `hefesto.project` digests of `tests/data/ops/project/digests.txt` change. `workspace.json` is `{"documents", "format": "hefesto.workspace", "version": 1, "windowLayout"}`. No shell code reopened documents before this round and none does now: the scenario's "documents reopened" is met at the core level (`load_project` returns them); the shell wiring belongs to the SHELL rounds.
- **Cell writer.** Two Magic-written TECH paint dumps that paint stackable contacts over their own residues (TECH-G20, TECH-G28) are not reproduced by Hefesto's `load` and `save` either; the merge test of task 5.4 leaves them out and the round PR flags them to the CELL owner.
- **Open after R2.** The G1-MAGIC and G2-LOAD captures and their replays (4.6, 5.7, 10.3, 10.5), the cross-platform digest on the three CI legs (4.5, test landed), the real-git CI job (10.4), the shell screens (11.2–11.4), and the fuzz smoke of `fuzz_collab_sidecar` (13.1).

## As landed (R3)

Core, host layer and view models; no desktop screen is wired.

- **Git (D9).** Calls also pass `log.showSignature=false` and `protocol.allow=never`, and set an empty `GIT_ALLOW_PROTOCOL`, `GIT_NO_LAZY_FETCH=1` and `GIT_LITERAL_PATHSPECS=1`. The host's other `GIT_*` variables are dropped, except six that say how git runs (`GIT_EXEC_PATH`, the config file locations, the discovery limits). Without the transport settings a partial clone fetches a missing object through the repository's own remote program. `cat-file -s` and `ls-files` are not used: the runner's output cap covers the size, and `show` tells whether the file exists. A timeout or the cap stops the whole process group, as `COLLAB-LIMIT-006` or `-007`, so `COLLAB-GIT-002` and `-003` stay unused. New: `-005` (not found, or an unreadable answer) and `-006` (a revision not passed on).
- **`git:` sides.** Split at the first colon. Path, children and origins as in Q-COLLAB-31. A git call stopped by a limit fails the whole diff.
- **Session state.** `EditorState::collab` holds the git service and, when the shell asks for it, the last comparison: the report and the text of both sides. The overlay and the Changes panel read that, not the edit session.
- **Hook C1 (D3, D10).** `cell/disk_changes.hpp`. The stamp is taken before a file is read and after it is written; the check runs before a save, and in the MCP save tool before it sets the old file aside. A file that is gone, or rewritten with the same bytes, is not a change.
- **Two-way resolution (D10).** `resolve_versions` and `resolve_sidecar` give a list of choices and a cell file (Q-COLLAB-32, -33). The sidecar's paint entries can be triangles, `[l, b, r, t, "corner"]`, still in schema 1. New code `COLLAB-MERGE-009`.
- **View models (D11).** `hefesto_shell_collab_models` builds without the desktop. Revision A is read into a session of its own, read-only, whose file system holds only the comparison's text.
- **Open after R3.** The desktop wiring (11.2, 11.3, 11.7, 9.1), the Apple service (8.3), CI for the real-git cases (10.4) and the fuzz smoke (13.1), the Magic captures (10.3, 10.5), the bench (12.1).

Follow-up (2026-12-31), after the user approved Q-COLLAB-30 to -34:

- **`checkpaint` (Q-COLLAB-30).** `collab::kCheckPaint` is left out of the paint diff and listed with the metadata, in all three scopes. The merge and the two-way resolution never ask about it. A merge drops a mark only when one side cleared it and the other left it alone; a mixed resolution keeps both versions' marks. The resolver ignores DRC marks made while it is open, but still refuses after any other change, lock flags and paths included.
- **Replaced files (Q-COLLAB-34).** `cell/replaced_files.hpp` copies the file before the resolver or "Keep mine" after a refused save replaces it. New codes `COLLAB-SYNC-003` (no copy, nothing written) and `-004` (where the copy is). "Keep mine" records the file's stamp before it copies, so a change made after the copy is refused by hook C1. If the save then fails, the prompt stays.
- **Read-only cells.** The resolver now refuses a cell or file that is read-only, as `save` does.

## Area contracts

- `collab/snapshot` never touches the database or a technology.
- `collab/diff` depends on `snapshot` and `regions` only; `collab/merge` additionally on `tech` (planes) and the cell writer.
- `collab/git` defines an interface; no process header in the core.
- The shell owns windows, prompts and the job host; view models hold no Raven types.

## Risks / Trade-offs

- **Tech-free paint per written type name.** Two files that alias the same type under different names (a technology alias renamed between revisions) diff as two types. Rare; the `flat` scope and the merge, which use the technology, are not affected. Recorded in the user page.
- **Per-plane conflicts are conservative.** Two edits of different types on one plane that overlap but would have been fine conflict; the user picks a side. Losing paint silently would be worse.
- **The merge rewrites the whole cell.** Sections nobody changed come out identical when the base was written canonically; a hand-edited base is normalised, which shows as a one-time text change.
- **iCloud cannot be tested in CI.** The Apple implementation is tested through a fake; the real two-device test is a manual item.
- **Git output parsing.** Only `log` with an explicit NUL-separated format is parsed; `show` output is the file bytes.

## Migration Plan

Additive. Old projects keep working; their window state moves to `.hefesto/workspace.json` at the first save (D8). The drivers are opt-in through `hefesto-cli git setup`. No cell file format change.

## Open Questions

None for the plan: Q-COLLAB-1..22 are approved. Rounds record new rows as Q-COLLAB-23 onward; round R1 added Q-COLLAB-23..25, approved 2026-12-27 under the user's standing rule (Q-COLLAB-25 is an input-limit row). Round R2 added Q-COLLAB-26..29, approved 2026-12-28 under the same rule. Items that are not decisions and stay with the user: the manual Linux and macOS runs, the two-device iCloud check and the M3 Pro benchmark (D16).

## Decisions this design depends on

All approved 2026-12-25 under the user's standing rule of 2026-12-02 (follow the recommendation), recorded in `docs/decisions/open-questions/COLLAB.md`:

| Row | Option recorded |
|---|---|
| Q-COLLAB-1 | scopes `cell` (default), `hier`, `flat` |
| Q-COLLAB-2 | one technology-free snapshot from cell-file text; other sides written first |
| Q-COLLAB-3 | common grid from the `magscale` lines |
| Q-COLLAB-4 | key by id, unique-match rename detection |
| Q-COLLAB-5 | ports by (text, index), labels by (text, type, rect) with multiplicity |
| Q-COLLAB-6 | hidden `metadata` category |
| Q-COLLAB-7 | JSON schema 1 and a text form |
| Q-COLLAB-8 | `diff` command; `hefesto-cli diff`, `merge`, `git setup` |
| Q-COLLAB-9 | per-plane positive-area overlap conflicts |
| Q-COLLAB-10 | loadable result, `.conflicts.json` sidecar, exit 1 |
| Q-COLLAB-11 | metadata never conflicts; larger timestamps win |
| Q-COLLAB-12 | different technology: no merge; different scale: common grid |
| Q-COLLAB-13 | write with the cell writer, `magic-compat` ON |
| Q-COLLAB-14 | technology from `hefesto.project`, else PDK store, else `--tech` |
| Q-COLLAB-15 | read-only git with repository programs disabled |
| Q-COLLAB-16 | `hefesto-cli git setup [--global]`, idempotent, opt-in |
| Q-COLLAB-17 | per-user state to `.hefesto/workspace.json` |
| Q-COLLAB-18 | hatched token styles; regions in reading order |
| Q-COLLAB-19 | read-only comparison session; Show A / Show B |
| Q-COLLAB-20 | change-on-disk detection everywhere; Apple conflict versions; two-way resolution |
| Q-COLLAB-21 | the limits table (input-limit row) |
| Q-COLLAB-22 | 2 s diff, 5 s merge at 10^6 rectangles on the M3 Pro |
| Q-COLLAB-23 | triangles compared as whole records, exact half-unit areas (approved 2026-12-27, round R1) |
| Q-COLLAB-24 | lambda as an exact decimal, else `p/q` (approved 2026-12-27, round R1) |
| Q-COLLAB-25 | flat-scope placements count toward the rectangle limit (input-limit row, approved 2026-12-27, round R1) |
| Q-COLLAB-26 | the sidecar beside git's `%P` (approved 2026-12-28, round R2) |
| Q-COLLAB-27 | a project's PDK only when it is the files' technology (approved 2026-12-28, round R2) |
| Q-COLLAB-28 | `workspace.json` written by every project save with a workspace; it wins over old keys (approved 2026-12-28, round R2) |
| Q-COLLAB-29 | the merged file's `property compat` follows its sides (approved 2026-12-28, round R2) |
