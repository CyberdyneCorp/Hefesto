# Open Questions — COLLAB (collaboration and layout diff)

Capability: `hefesto-collaboration-and-diff` (with one amendment to `hefesto-settings`). Product decisions: `docs/decisions/product.md#P-8`, `docs/decisions/cross-cutting.md#X-4`.

These rows are `native`. Magic has no structural diff, merge helper or sync. The nearest Magic features are the `xor` command (capability `cmd-misc-edit`, a flattened same-type symmetric difference painted into a cell) and the `.mag` writer (capability `cell-file-format`), which decides what a "no-op save" produces. Magic 8.3.694 at fc5daa9e was read for these two (`commands/CmdTZ.c:2421-2545`, `database/DBio.c`); nothing was run. Captures that depend on Magic are planned as CI cases in `tests/golden/COLLAB/CASES.md`.

All rows were raised by `openspec/changes/m10-diff-collab` (plan of 2026-12-25) and approved the same day with the recommended option under the user's standing rule of 2026-12-02 ("follow the recommendation"). Q-COLLAB-21 is also an input-limit row, which the user's standing rule for crafted-input limits pre-approves with the recommended values in both `magic-compat` modes.

### Q-COLLAB-1: What a diff compares
- Kind: ambiguity
- Finding: `hefesto-collaboration-and-diff` "Structural layout diff" says "two versions of a cell hierarchy" but the git diff driver receives one file per side, and a cell file names its children without containing them.
- Options:
  1. Three scopes: **cell** (default; the two versions of one cell, use records compared as written, children not read), **hier** (every cell reachable from either top, matched by cell name, each compared at cell scope), **flat** (the flattened paint of the two tops, per type; instances and labels of subcells are not reported).
  2. Always flatten.
  3. Cell scope only.
- Recommendation: (1). Cell scope is what the git driver can do without resolving children, hier is the review view, flat answers "did the mask change".
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-diff-collab`)
- Resolution: option (1). Specified in the amended "Structural layout diff" requirement.

### Q-COLLAB-2: The snapshot model and whether a technology is needed
- Kind: ambiguity
- Finding: a diff must work in the git driver, where no PDK may be loaded, and also on layouts that are not `.mag` files (a GDS final layout of a digital run, the edit state in memory).
- Options:
  1. One snapshot model built from `.mag` text without a technology: paint per written type name (the `<< type >>` sections, stacked contacts as their residue sections, as the writer writes them), use records, labels, ports, properties, elements. Other sources (the edit state, a GDS read into a comparison session) are first written to `.mag` text in memory by Hefesto's writer, then read by the same reader.
  2. A snapshot from the in-memory database only, which needs the technology everywhere.
  3. Two engines.
- Recommendation: (1). One reader, one diff engine; the git driver needs no PDK; the writer's per-type decomposition is the canonical form.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-diff-collab`)
- Resolution: option (1).

### Q-COLLAB-3: Units and scale of compared coordinates
- Kind: ambiguity
- Finding: two versions may carry different `magscale` lines (the writer's reducer r differs when geometry changes), so raw file coordinates are not comparable.
- Options:
  1. Read each side into a common grid: with `magscale L0 L1` (default 1 1), one file unit is L0/L1 lambda; both sides are scaled to the least common multiple of their L1/L0 denominators, compared there, and reported in lambda as exact decimals (or as the common-grid integers in JSON with the `scale` pair).
  2. Refuse files with different `magscale`.
- Recommendation: (1). A reducer change is not a layout change.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-diff-collab`)
- Resolution: option (1).

### Q-COLLAB-4: Instance identity and renames
- Kind: ambiguity
- Finding: the spec keys instances by instance id. Renaming an instance (`identify`) would then read as one removal and one addition.
- Options:
  1. Key by id; an id present on one side only whose child, transform and array match exactly one id present on the other side only is reported as `renamed`; otherwise removed plus added.
  2. Key by id only.
- Recommendation: (1).
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-diff-collab`)
- Resolution: option (1).

### Q-COLLAB-5: Label, port and element identity
- Kind: ambiguity
- Finding: labels carry no id. Several labels may share text and position.
- Options:
  1. Ports keyed by (text, port index); other labels keyed by (text, layer, rectangle) with multiplicity; a key on both sides whose other attributes (font, size, rotation, offset, justification, sticky flag, port class and use) differ is `changed`; a moved label is removed plus added. Elements keyed by (name). Properties keyed by name.
  2. Labels compared as an ordered list.
- Recommendation: (1). List order changes when labels are added elsewhere; keys do not.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-diff-collab`)
- Resolution: option (1).

### Q-COLLAB-6: Fields that are not design changes
- Kind: ambiguity
- Finding: the header `timestamp`, the use block `timestamp` and `box` lines, `path` words and `magscale` change without a design change (capability `cell-timestamps`, `cell-library-resolution`).
- Options:
  1. A `metadata` category, computed but hidden by default (`-metadata` shows it); a diff with only metadata differences is reported as "no layout differences" and the CLI exits 0.
  2. Report them with the other categories.
  3. Ignore them.
- Recommendation: (1).
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-diff-collab`)
- Resolution: option (1).

### Q-COLLAB-7: Report formats
- Kind: ambiguity
- Finding: the spec asks for structured command output and a JSON report but defines neither.
- Options:
  1. JSON schema 1 (`schema`, `scope`, `scale`, `a`, `b`, `cells[]` with `paint[]` (type, added and removed rectangles, areas), `instances[]`, `labels[]`, `properties[]`, `elements[]`, `metadata[]`, `regions[]`), keys in a fixed order, numbers as integers of the common grid, two-space indentation, LF; a text form, one line per change, for the git driver and the console; the command returns the JSON as a Tcl dict-compatible list when called from scripts.
  2. Text only.
- Recommendation: (1). The JSON form is what the MCP server and the desktop consume.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-diff-collab`)
- Resolution: option (1). The schema is in design D6 and the amended requirement.

### Q-COLLAB-8: Command and CLI names
- Kind: ambiguity
- Finding: Magic 8.3.694 has no `diff` or `merge` command (`commands/CmdA*.c` to `CmdW*.c`), but Magic matches unique command prefixes, so a new command can make an abbreviation ambiguous.
- Options:
  1. One command `diff [-scope cell|hier|flat] [-metadata] [-json <file>] <a> [<b>]` (sides: a loaded cell, a file path, `saved:<cell>` for the file on disk, `git:<rev>:<path>` on the desktop); CLI `hefesto-cli diff <a> <b>`, `hefesto-cli diff --git-driver <7 git arguments>`, `hefesto-cli merge <base> <ours> <theirs> [<path>]`, `hefesto-cli git setup [--global]`. A test proves no existing command abbreviation becomes ambiguous; if one does, `diff` is registered as exact-name only with `magic-compat` ON.
  2. `layoutdiff`, `layoutmerge`.
- Recommendation: (1).
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-diff-collab`)
- Resolution: option (1).

### Q-COLLAB-9: When two paint edits conflict
- Kind: ambiguity
- Finding: "non-overlapping paint changes merge automatically". Types on one plane replace each other when painted (ndiff over pdiff), so two edits of different types can still collide.
- Options:
  1. Per plane: the changed area of a side is the union, over the plane's types, of its added and removed areas against the base; the two sides conflict on a plane when their changed areas overlap with positive area. Edges or corners that only touch do not conflict. Identical changes on both sides do not conflict.
  2. Per type only.
  3. Any change within a halo distance.
- Recommendation: (1). It is the smallest rule that never loses paint.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-diff-collab`)
- Resolution: option (1).

### Q-COLLAB-10: How the merge helper reports conflicts to git
- Kind: platform
- Finding: git's merge driver contract is "write the result over %A, exit non-zero on conflict". Text conflict markers would make the `.mag` file unreadable by Magic and Hefesto.
- Options:
  1. Write a loadable result: base plus every non-conflicting change of both sides, and for each conflict the `ours` content; write `<file>.conflicts.json` beside it (conflict list with boxes, both sides' records); print one line per conflict to stderr; exit 1. Hefesto's conflict resolver reads the sidecar and deletes it when every conflict is resolved.
  2. Text conflict markers.
  3. Leave `ours` untouched.
- Recommendation: (1).
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-diff-collab`)
- Resolution: option (1).

### Q-COLLAB-11: Timestamps and child boxes in a merge
- Kind: ambiguity
- Finding: both branches usually change timestamps. Treating them as conflicts would make every merge conflict.
- Options:
  1. Metadata never conflicts: the cell timestamp is the larger of ours and theirs; for each use, the side with the larger child timestamp gives that timestamp and its `box`; `path` follows the side that changed it, ours when both did.
  2. Conflict on any difference.
- Recommendation: (1). The timestamp mismatch processing of `cell-timestamps` repairs boxes at the next load anyway.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-diff-collab`)
- Resolution: option (1).

### Q-COLLAB-12: Merge of files with different technology or scale
- Kind: ambiguity
- Options:
  1. A different `tech` line on any side: no automatic merge (ours kept, one conflict `technology`, exit 1). Different `magscale`: merge in the common grid of Q-COLLAB-3 and write with the writer's own reducer.
  2. Refuse both.
- Recommendation: (1).
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-diff-collab`)
- Resolution: option (1).

### Q-COLLAB-13: How the merged file is written
- Kind: ambiguity
- Options:
  1. Hefesto's `.mag` writer with `magic-compat` ON (Magic-readable, byte format of `cell-file-format`); a type section that neither side changed comes out identical to the base when the base was written by Magic or Hefesto, because the same plane gives the same records.
  2. Splice text records.
- Recommendation: (1). Deterministic and Magic-readable.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-diff-collab`)
- Resolution: option (1).

### Q-COLLAB-14: Which technology the merge helper uses
- Kind: platform
- Finding: Q-COLLAB-9 needs each type's plane, so a merge needs the technology, which the git driver must find without a session.
- Options:
  1. Look for `hefesto.project` in the merged file's folder and its ancestors up to the repository root, and use its PDK from the PDK store; else the technology named by the file's `tech` line from the PDK store's enabled PDKs; else no automatic merge (ours kept, conflict `no-technology`, exit 1).
  2. Require `--tech`.
- Recommendation: (1), with `--tech <file>` as an override.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-diff-collab`)
- Resolution: option (1).

### Q-COLLAB-15: Running the user's git safely on the desktop
- Kind: platform
- Finding: the spec says the desktop uses the user's git. A repository's own `.git/config` can name programs git runs (`core.fsmonitor`, hooks, textconv, external diff), so opening a copied project could run its code.
- Options:
  1. Read-only operations only (`rev-parse`, `log`, `show <rev>:<path>`, `ls-files`, `cat-file`), argument vectors through the platform process runner (never a shell), with `-c core.fsmonitor=false -c core.hooksPath=<empty dir> -c diff.external= --no-textconv --no-ext-diff`, `GIT_TERMINAL_PROMPT=0`, a 30 s timeout and an output cap; git found on the login `PATH` or set in settings; git 2.25 or later; no commit, checkout or merge from Hefesto in M10.
  2. Bundle libgit2.
  3. Full git operations.
- Recommendation: (1).
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-diff-collab`)
- Resolution: option (1).

### Q-COLLAB-16: Installing the diff and merge drivers
- Kind: platform
- Options:
  1. `hefesto-cli git setup` writes, in the current repository, `.gitattributes` lines `*.mag diff=hefesto merge=hefesto` (appended once) and the driver entries in `.git/config` (`diff.hefesto.command`, `merge.hefesto.driver`, `merge.hefesto.name`); `--global` writes the driver entries to the user's global config instead; it prints every change and changes nothing on a second run; never run automatically.
  2. Document manual steps only.
- Recommendation: (1).
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-diff-collab`)
- Resolution: option (1).

### Q-COLLAB-17: Volatile state in `hefesto.project`
- Kind: ambiguity
- Finding: `hefesto-settings` "Project files" stores "open documents and window layout" in `hefesto.project`, so every session changes a tracked file and two collaborators conflict on it.
- Options:
  1. Move open documents and window layout to `.hefesto/workspace.json` in the project (per user, not meant for version control; `hefesto-cli git setup` adds `.hefesto/workspace.json` to `.gitignore`); `hefesto.project` keeps only what must be shared. An existing project's window state is read once from `hefesto.project` and moved at the next save.
  2. Keep it.
- Recommendation: (1).
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-diff-collab`)
- Resolution: option (1). `hefesto-settings` "Project files" amended.

### Q-COLLAB-18: Visual diff styles and the order of differences
- Kind: ambiguity
- Options:
  1. Added geometry: the design-system `success` colour with a "/" hatch; removed: `danger` with a "\" hatch and an outline; changed instance: `warning` outline of its bounding box; renamed instance: `warning` dashed outline. Hatch direction keeps them apart without colour. Differences are grouped into regions (connected components, touching included, of the union of all changed areas and changed-instance boxes in the parent's coordinates) and ordered top to bottom by the region's top edge, then left to right by its left edge; "next difference" zooms to the region's box with a 10 % margin.
  2. Colour only.
- Recommendation: (1).
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-diff-collab`)
- Resolution: option (1).

### Q-COLLAB-19: Where the other revision lives while it is shown
- Kind: ambiguity
- Finding: loading revision A of `inv` into the edit session would clash with the loaded `inv`.
- Options:
  1. A read-only comparison session (its own cell table, the same technology), like the MCP scratch sessions; the canvas draws B (normally the edit state) with the overlay, and "Show A" / "Show B" switches the drawn session; nothing of A enters the edit session or undo. On iPadOS the swipe is part of the M14 screens; M10 builds and tests its view model.
  2. Load A under renamed cells.
- Recommendation: (1).
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-diff-collab`)
- Resolution: option (1).

### Q-COLLAB-20: Sync conflicts on each platform
- Kind: platform
- Finding: iCloud Drive keeps conflict versions (Apple's file version API); other sync tools (on Linux) write "conflicted copy" files with tool-specific names, or overwrite.
- Options:
  1. A platform service `FileVersions` (core interface): on every platform, detect a change on disk of an open cell (size, modification time and content hash at load, checked on focus and before save) and never overwrite it silently (Reload / Keep mine / Compare); on macOS and iPadOS also list unresolved conflict versions through the file version API and offer "Compare" (the visual diff of the two) and per-region "Take this side", then mark the conflict resolved. Without a common base the resolution is two-way; nothing merges automatically. Tool-specific conflicted-copy names are not parsed.
  2. Apple platforms only.
- Recommendation: (1).
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-diff-collab`)
- Resolution: option (1). The real two-device iCloud test is a manual item on the user's devices.

### Q-COLLAB-21: [input limits] Diff, merge and git input limits
- Kind: platform
- Finding: diff and merge read untrusted files (from git history, sync, other people).
- Options:
  1. The cell-reading limits of `cell-io-safety` apply to every side; at most 2^22 rectangles per side per cell, 2^20 reported changes per category (the report marks `truncated`), 2^20 regions, 16 MiB of conflict sidecar read back, 256 MiB of git output per call, 30 s per git call, `hier` scope at most 65 536 cells; each limit is a diagnostic naming it, in both `magic-compat` modes.
  2. No limits.
- Recommendation: (1).
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; input-limit row pre-approved with the recommended values in both modes; planned by `openspec/changes/m10-diff-collab`)
- Resolution: option (1).

### Q-COLLAB-22: Throughput targets
- Kind: ambiguity
- Options:
  1. On the M3 Pro reference machine: cell-scope diff of two versions of a 1 000 000-rectangle cell within 2 s and 1 GiB; three-way merge of the same within 5 s; the CI runner gate at 3 × the recorded baseline, as the other M10 benches.
  2. No target.
- Recommendation: (1).
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-diff-collab`)
- Resolution: option (1). The M3 Pro run is the user's item.

### Q-COLLAB-23: Triangles in the paint XOR
- Kind: ambiguity
- Finding: round R1 (2026-12-27). Design D5 keeps `tri` records as triangles, and "Paint XOR on one type" asks for geometric areas, but the strip sweep of D6 works on rectangles only. A triangle of one side may overlap a rectangle or another triangle of the other side.
- Options:
  1. Compare triangles as whole records per type. A triangle present on one side only is listed as added or removed, as a five-element entry `[l, b, r, t, "nw|sw|se|ne"]` in the JSON report. Areas stay exact: half units print as `.5`. Where a triangle partly overlaps the other side's paint of the same type, the listed area is larger than the true XOR. This is recorded in the user page. Two complementary triangles of one rectangle (COLLAB-XOR-04) give the true XOR.
  2. An exact polygon XOR for split tiles in R1.
  3. Treat a triangle as its bounding rectangle.
- Recommendation: (1). Writers produce split tiles only on non-Manhattan paint. Option 1 is exact for added and removed triangles, and never misses a change. A polygon clipper can come later without changing the schema.
- Status: approved 2026-12-27 (user's standing rule of 2026-12-02: follow the recommendation; raised by round R1 of `openspec/changes/m10-diff-collab`)
- Resolution: option (1). Landed in `collab/diff/paint.cpp` and the report.

### Q-COLLAB-24: Lambda values without a finite decimal form in the text form
- Kind: ambiguity
- Finding: round R1 (2026-12-27). The text form gives lambda "as exact decimals" (Q-COLLAB-3). With `magscale 1 3`, one unit is 1/3 lambda, which has no finite decimal form.
- Options:
  1. Print an exact decimal when one exists, else the reduced fraction `p/q` (for example `1/3`).
  2. Round to six decimal places.
- Recommendation: (1). It stays exact. Exact decimals cover every grid Magic writes in practice.
- Status: approved 2026-12-27 (user's standing rule of 2026-12-02: follow the recommendation; raised by round R1 of `openspec/changes/m10-diff-collab`)
- Resolution: option (1). Landed in `collab::lambda_text`.

### Q-COLLAB-25: [input limits] Array placements in the flat scope
- Kind: platform
- Finding: round R1 (2026-12-27). A crafted file can place an empty child in an array of 2^62 elements. Flattening it reads no rectangle, so the 2^22 rectangle limit (Q-COLLAB-21) never stops the walk.
- Options:
  1. Count each placed array element (and each instance) as one record toward the rectangle limit of the flattened side (2^22, `COLLAB-LIMIT-001`), in both magic-compat modes.
  2. A separate placement limit.
- Recommendation: (1). It needs no new limit. A flattened side with 2^22 placements is far beyond any real layout the diff serves.
- Status: approved 2026-12-27 (user's standing rule of 2026-12-02: follow the recommendation; input-limit row, pre-approved with the recommended value in both modes)
- Resolution: option (1). Landed in the flat scope of `collab/diff/diff.cpp`.

### Q-COLLAB-26: Where the conflict sidecar goes when git runs the merge driver
- Kind: platform
- Finding: round R2 (2026-12-28). Design D7 writes the sidecar to `<ours path>.conflicts.json`, and the spec says `<file>.conflicts.json`. git runs the driver with `%A` set to a temporary file in the repository root (`.merge_file_XXXXXX`), which it reads back and deletes, so a sidecar beside it would be left under a temporary name that nothing finds.
- Options:
  1. Beside the merged path: `<path>.conflicts.json` when the fourth argument (git's `%P`, relative to the repository root where git runs the driver) is given, else `<ours>.conflicts.json`. The stale sidecar removed on a clean merge is the same file.
  2. Always beside `<ours>`.
- Recommendation: (1). The conflict resolver opens the cell by its own path, so the sidecar must sit beside that path.
- Status: approved 2026-12-28 (user's standing rule of 2026-12-02: follow the recommendation; raised by round R2 of `openspec/changes/m10-diff-collab`)
- Resolution: option (1). Landed in `src/cli/collab_merge.cpp`; the COLLAB-MRG-02 oracle text names `top.mag.conflicts.json`.

### Q-COLLAB-27: A project whose PDK is not the merged files' technology
- Kind: ambiguity
- Finding: round R2 (2026-12-28). Q-COLLAB-14 takes the technology from the nearest `hefesto.project`. A project can hold cells of another technology (an imported library), and merging per plane with another technology's plane table would put paint on the wrong planes.
- Options:
  1. Use the project's PDK only when its variant is the files' `tech` line; otherwise go on to the PDK store by the `tech` line, then `no-technology`.
  2. Always use the project's technology.
- Recommendation: (1).
- Status: approved 2026-12-28 (user's standing rule of 2026-12-02: follow the recommendation; raised by round R2 of `openspec/changes/m10-diff-collab`)
- Resolution: option (1). Landed in `collab/merge/technology.cpp`. A technology given with `--tech` whose name is not the files' `tech` line merges nothing either (conflict `technology`).

### Q-COLLAB-28: Who writes `.hefesto/workspace.json`, and which copy wins
- Kind: ambiguity
- Finding: round R2 (2026-12-28). Design D8 says "`hefesto-cli` never writes `workspace.json`", but `hefesto-cli` saves projects too (`project new` with a top cell, `pdk pin`), and a project saved there that still has the old keys would lose its open-documents list.
- Options:
  1. Every project save writes `hefesto.project` without the workspace, and also writes `.hefesto/workspace.json` when the workspace is not empty (a migrated list). `project new` writes no workspace file (a new project has no per-user state; the front end opens the top cell `project new` reports). Opening, closing or arranging windows writes only `workspace.json`. When both the old keys and `workspace.json` exist, `workspace.json` wins; a malformed `workspace.json` is ignored (it is per-user state, never a reason to refuse a project).
  2. Only the desktop writes `workspace.json`; `hefesto-cli` drops a migrated list.
- Recommendation: (1). Nothing is lost, and `hefesto.project` never changes for window state.
- Status: approved 2026-12-28 (user's standing rule of 2026-12-02: follow the recommendation; raised by round R2 of `openspec/changes/m10-diff-collab`)
- Resolution: option (1). Landed in `app/project_file.cpp`.

### Q-COLLAB-29: The `property compat` mode of the merged file
- Kind: ambiguity
- Finding: round R2 (2026-12-28). Magic writes every property as `string` unless the session turned `property compat` off, when the records keep their types (`dimension`, `integer`, `double`; Q-CELL-7). A merge has no session to ask, and writing a file that has `dimension` records with compat ON turns them into `string` records.
- Options:
  1. Write with `property compat` ON unless a merged side has a typed property record, then OFF, so each file keeps the form Magic wrote it in.
  2. Always ON.
- Recommendation: (1). A Magic-written file merged with an unchanged side comes back byte for byte (task 5.4).
- Status: approved 2026-12-28 (user's standing rule of 2026-12-02: follow the recommendation; raised by round R2 of `openspec/changes/m10-diff-collab`)
- Resolution: option (1). Landed in `collab/merge/result_writer.cpp`.

### Q-COLLAB-30: `checkpaint` in a diff
- Kind: ambiguity
- Finding: round R3 (2026-12-31). When a use's `timestamp` is not its child's, loading the cell marks the use's area for DRC, and the cell writer writes that area as `<< checkpaint >>`. So `diff saved:inv inv` right after loading such a cell reports a paint change (`checkpaint`) although nobody edited it.
- Options:
  1. Compare `checkpaint` like any other type (what round R3 did).
  2. Report `checkpaint` under the hidden `metadata` category, as timestamps are (Q-COLLAB-6), so it never counts as a layout difference.
- Recommendation: (2). It records what DRC still has to check, not layout.
- Status: approved 2026-12-31 (by the user, as recommended; raised by round R3 of `openspec/changes/m10-diff-collab`)
- Resolution: option (2). `checkpaint` is the metadata items `checkpaint added` and `checkpaint removed`, with their areas in square units of the report's scale. It never conflicts in a merge: where both sides changed it, what either marks stays marked. It is no choice in a two-way resolution, whose mixed results keep the marks of both versions. DRC marking or checking areas while the resolver is open does not count as a change of the cell. No golden changes: no COLLAB case holds `checkpaint`.

### Q-COLLAB-31: Who may use `git:` sides, and what their path means
- Kind: ambiguity
- Finding: round R3 (2026-12-31). Q-COLLAB-15 approves the desktop's read-only git but not who may start it. The security model lets no script start a process (docs/contributing/security.md). Neither the spec nor the design says where `<path>` starts, or where children come from.
- Options:
  1. Refuse `git:` sides from scripts, key macros, plugins and agents. The path starts at the session's working directory. Children are read at the same revision; a child whose relative path leaves the repository is missing, and one with an absolute path outside it is read from disk.
  2. Allow every origin.
  3. Start the path at the repository's top, as `git show` does.
- Recommendation: (1).
- Status: approved 2026-12-31 (by the user, as recommended; raised by round R3 of `openspec/changes/m10-diff-collab`)
- Resolution: option (1). Specified in "Structural layout diff"; `tests/unit/collab/git_test.cpp`.

### Q-COLLAB-32: What one choice is in the two-way resolution
- Kind: ambiguity
- Finding: round R3 (2026-12-31). "Document sync" asks for one side per difference region, but labels, ports, properties and elements have no region, and a changed instance can reach into two regions.
- Options:
  1. Regions that share a changed instance are one choice; each changed label, port, property or element is a choice of its own. Different or missing technology is one choice for the whole cell. A result that is one version whole is that version's bytes.
  2. Regions only; records always from mine.
- Recommendation: (1). (2) would drop the other device's labels silently.
- Status: approved 2026-12-31 (by the user, as recommended; raised by round R3 of `openspec/changes/m10-diff-collab`)
- Resolution: option (1). Specified in "Document sync"; `tests/unit/collab/resolve_test.cpp`.

### Q-COLLAB-33: What the resolver needs that the merge sidecar did not hold
- Kind: ambiguity
- Finding: round R3 (2026-12-31). Sidecar schema 1 lists rectangles only, so theirs' triangles in a conflict were lost, and a `technology` or `no-technology` conflict holds no theirs at all.
- Options:
  1. Keep schema 1 and write a triangle as a five-element entry `[l, b, r, t, "corner"]`. Theirs cannot be taken where a merged triangle lies partly outside the conflict. For whole-cell conflicts, read theirs from git (`MERGE_HEAD`, `CHERRY_PICK_HEAD`, `REBASE_HEAD`); without git, only ours can be taken.
  2. Schema 2 with theirs' whole file in the sidecar.
- Recommendation: (1). No release has written a sidecar yet, and the sidecar stays small.
- Status: approved 2026-12-31 (by the user, as recommended; raised by round R3 of `openspec/changes/m10-diff-collab`)
- Resolution: option (1). Specified in "Git-friendly workflow"; `tests/unit/collab/resolve_test.cpp`.

### Q-COLLAB-34: How the resolver saves
- Kind: ambiguity
- Finding: round R3 (2026-12-31). Board `CollabConflicts.dc.html` shows Save as `save inv`. The result is computed as a cell file, not as edits in the session, and `save <name>` names a file in the working directory rather than the cell's own.
- Options:
  1. Write the result to the cell's file atomically, remove the sidecar (or mark the version resolved), then read the cell again with `flush <cell> -noprompt`. Refuse when the cell, the sidecar or the file changed since the resolver opened. "Keep mine" after a refused save runs `writeall force <cell>`.
  2. Apply the result as undoable edits, then save.
- Recommendation: (1). The file is exactly what was chosen. The cost is that a resolution cannot be undone in the session.
- Status: approved 2026-12-31 (by the user, as recommended, with an added backup; raised by round R3 of `openspec/changes/m10-diff-collab`)
- Resolution: option (1), with a backup the user added. Before a resolution, or "Keep mine" after a refused save, replaces the cell's file, its current bytes are copied and the message names the copy. If the copy cannot be made, nothing changes (`COLLAB-SYNC-003`). Copies follow the crash backups' convention (the user's state folder, private, outside the project): `~/.local/state/hefesto/replaced-files/` (`$XDG_STATE_HOME` respected) or `~/Library/Application Support/Hefesto/ReplacedFiles/`, one new folder per copy, file name `<name>.mag.replaced`. They are not cells, never in a repository, never overwritten and never removed by Hefesto. Plain saves are unchanged. Landed in `cell/replaced_files.cpp`. Extended 2027-01-01 (approved by the user): "Keep mine" makes the copy always, also when the change is noticed on window focus, before any save, because the next save then replaces the file without asking. The user deletes old copies; Hefesto never does.
