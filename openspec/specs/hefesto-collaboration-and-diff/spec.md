# Hefesto Collaboration and Diff

## Purpose
Implements decision P-8. Hefesto provides:
- structural and visual layout diff
- a workflow that works with git: deterministic text formats and a merge helper
- document sync through iCloud and the Files app

Determinism comes from capability `hefesto-output-determinism`. Text formats come from capabilities `cell-file-format` and `hefesto-settings`.

## Requirements

### Requirement: Structural layout diff
Hefesto SHALL compare two versions of a layout and report the differences in these categories:
- **Paint:** per type, the added and removed areas, computed as geometric XOR. Areas SHALL be compared geometrically, not as tile lists. A type is a written type name of the cell file: stacked contacts appear under their residue types, as the cell writer writes them (capability `cell-file-format`, Requirement "Writer paint sections").
- **Instances:** added, removed, moved or retransformed instances, and changed array parameters, keyed by instance id. An id present on one side only whose child, transform and array equal those of exactly one id present on the other side only SHALL be reported as `renamed` (Q-COLLAB-4).
- **Labels and ports:** added, removed or changed labels and ports. Ports are keyed by (text, port index); other labels by (text, type, rectangle), with multiplicity. A key present on both sides whose other attributes differ is `changed` (Q-COLLAB-5).
- **Properties:** added, removed or changed properties, keyed by name.
- **Elements:** added, removed or changed elements, keyed by name.
- **Cells:** added and removed cells (scope `hier`).
- **Metadata:** the cell timestamp, the use blocks' timestamps, boxes and paths, `magscale`, and the `checkpaint` areas the cell writer records for DRC still to check, as added and removed area (Q-COLLAB-30). This category is computed but hidden unless asked for; a diff whose only differences are metadata SHALL be reported as having no layout differences (Q-COLLAB-6).

**Scopes** (Q-COLLAB-1):
- `cell` (default): the two versions of one cell. Use records are compared as written; child cells are not read.
- `hier`: every cell reachable from either top, matched by cell name, each compared at cell scope.
- `flat`: the paint of the two tops flattened through every level, per type. Instances and labels of subcells are not reported.

**Sides.** Each side SHALL be read into one snapshot model from cell-file text, without a technology. A side that is not a cell file (a loaded cell's edit state, or a layout read from GDS into a comparison session) SHALL first be written to cell-file text in memory by Hefesto's writer with `magic-compat` ON (Q-COLLAB-2).

**Units.** With `magscale L0 L1` (default `1 1`), one file unit is L0/L1 lambda. Both sides SHALL be scaled to a common integer grid, the coarsest grid on which both are exact, before comparison. The JSON report gives coordinates as integers of the common grid with its `scale` pair; the text form gives lambda as exact decimals (Q-COLLAB-3).

**Output.** The diff SHALL be available as the command `diff [-scope cell|hier|flat] [-metadata] [-json <file>] <a> [<b>]`, whose sides are a loaded cell, a file path, `saved:<cell>` (the cell's file on disk) or, on the desktop, `git:<rev>:<path>`; with one side, `b` is the loaded cell of the same name. The `<path>` of a `git:` side SHALL start at the session's working directory, and its child cells SHALL be read at the same revision: a child whose relative path leaves the repository is missing, and one with an absolute path outside it is read from disk. A `git:` side SHALL be refused when a script, key macro, plugin or agent asks for it (Q-COLLAB-31). It SHALL return the report, write the JSON report (schema 1, design D6 of change `m10-diff-collab`) when asked, and print a text form of one line per change (Q-COLLAB-7, Q-COLLAB-8).

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-8; docs/decisions/open-questions/COLLAB.md#Q-COLLAB-1 to Q-COLLAB-8, Q-COLLAB-30, Q-COLLAB-31)

#### Scenario: Moved instance
- **WHEN** instance `inv_0` is moved by 1 µm between two revisions
- **THEN** the diff SHALL report a transform change for `inv_0` and no paint differences in the parent

#### Scenario: Renamed instance
- **GIVEN** revision A with instance `inv_0` of `inv` and revision B where the same instance, with the same transform, is named `inv_7`
- **WHEN** the two revisions are compared
- **THEN** the diff SHALL report one `renamed` change from `inv_0` to `inv_7`, and no added or removed instance

#### Scenario: Only timestamps differ
- **GIVEN** two versions of a cell that differ only in the header timestamp and a use block's timestamp
- **WHEN** `diff` runs without `-metadata`
- **THEN** it SHALL report no layout differences, and `hefesto-cli diff` SHALL exit 0

#### Scenario: Areas still to check are not a layout difference
- **GIVEN** two versions of a cell that differ only in their `checkpaint` areas
- **WHEN** `diff` runs without `-metadata`
- **THEN** it SHALL report no layout differences, and `diff -metadata` SHALL list the added and removed `checkpaint` area

#### Scenario: Different magscale
- **GIVEN** revision A with `magscale 1 2` and metal1 `rect 0 0 4 4`, and revision B with no `magscale` line and metal1 `rect 0 0 2 2`
- **WHEN** the two revisions are compared
- **THEN** the diff SHALL report no paint difference

#### Scenario: Paint XOR on one type
- **GIVEN** revision A with metal1 (0,0)–(10,10) and revision B with metal1 (5,0)–(15,10)
- **WHEN** the two revisions are compared
- **THEN** metal1 SHALL show removed (0,0)–(5,10) and added (10,0)–(15,10), the same areas Magic's `xor` leaves for one type

### Requirement: Visual diff
The canvas SHALL be able to overlay a diff. The overlay SHALL draw:
- added geometry in the design-system `success` colour with a "/" hatch
- removed geometry in the `danger` colour with a "\" hatch and an outline
- changed instances as a `warning` outline of their bounding box, renamed instances as a dashed `warning` outline

so that the kinds stay distinct without colour (Q-COLLAB-18). The differences SHALL be grouped into regions: the connected components, touching included, of the union of the changed areas and the changed-instance boxes, in the shown cell's coordinates. Regions are ordered by their top edge (top first), then by their left edge. "Next difference" and "previous difference" SHALL zoom to a region's box with a 10 % margin and highlight it.

The other revision SHALL be held in a read-only comparison session with its own cell table: nothing of it enters the edit session or the undo history. "Show A" and "Show B" switch which revision is drawn under the overlay (Q-COLLAB-19). On iPad, a swipe SHALL toggle between the two revisions; the iPadOS screens belong to M14, and their view model is part of this capability.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-8; docs/decisions/open-questions/COLLAB.md#Q-COLLAB-18, Q-COLLAB-19)

#### Scenario: Step through changes
- **WHEN** the user presses "next difference"
- **THEN** the view SHALL zoom to the next changed region and highlight it

#### Scenario: Region order
- **GIVEN** three difference regions with boxes (0,50)–(10,60), (40,50)–(50,60) and (0,0)–(10,10)
- **WHEN** the user presses "next difference" three times from the start
- **THEN** the view SHALL visit (0,50)–(10,60), then (40,50)–(50,60), then (0,0)–(10,10)

#### Scenario: Comparison does not touch the edit session
- **GIVEN** cell `inv` loaded and modified
- **WHEN** the user compares it with `saved:inv` and switches to "Show A"
- **THEN** the edit session's `inv` SHALL keep its modifications and its undo history unchanged

### Requirement: Git-friendly workflow
Hefesto SHALL meet these requirements so that it works well with git:
- **Deterministic text:** `.mag`, `hefesto.project` and settings files SHALL be deterministic text with stable ordering, so that re-saving unchanged data produces no diff.
- **Diff driver:** Hefesto SHALL ship a `git` diff driver (`hefesto-cli diff --git-driver`, which takes git's seven external-diff arguments) that prints the structural diff of a `.mag` file in text form.
- **Merge helper:** Hefesto SHALL ship a three-way merge helper (`hefesto-cli merge <base> <ours> <theirs> [<path>]`, git's `%O %A %B %P`). It SHALL merge non-overlapping paint, instance, label, property and element changes automatically, and SHALL report overlapping edits as conflicts:
  - **Paint:** per plane of the technology, the changed area of a side is the union of its added and removed areas over the plane's types. Two sides conflict on a plane when their changed areas overlap with positive area; touching edges do not conflict; identical changes do not conflict (Q-COLLAB-9).
  - **Keyed records** (instances, labels, ports, properties, elements): a conflict when both sides changed the same key differently, or one side removed a key the other changed.
  - **Metadata** never conflicts: the cell timestamp is the larger of the two; each use block takes the timestamp and box of the side with the larger child timestamp (Q-COLLAB-11). `checkpaint` areas are merged like paint, but where both sides changed them, what either side marks stays marked (Q-COLLAB-30).
  - **Technology:** taken from the nearest `hefesto.project` up to the repository root, else from the PDK store by the file's `tech` line, else `--tech <file>`. When none is found, or the sides name different technologies, nothing is merged automatically (Q-COLLAB-12, Q-COLLAB-14).
  - **Result:** written over `ours` by Hefesto's cell writer with `magic-compat` ON, so that it stays readable by Magic. On conflicts the result holds the base, every non-conflicting change of both sides, and `ours` for each conflict; the conflicts are written to `<file>.conflicts.json` and one line each to stderr, and the helper exits 1 (Q-COLLAB-10, Q-COLLAB-13). A triangle in a paint conflict is written as `[l, b, r, t, "corner"]` (Q-COLLAB-33).
- **Resolving merge conflicts:** the user takes ours or theirs for each conflict of the sidecar. Theirs SHALL NOT be offered where a merged triangle lies partly outside the conflict. For a whole-cell conflict (different or missing technology), theirs is read from git while the operation is in progress; without git only ours can be taken (Q-COLLAB-33). The result SHALL be saved as "Saving a resolution" in Requirement "Document sync" says, and the sidecar removed.
- **Setup:** `hefesto-cli git setup [--global]` SHALL add `*.mag diff=hefesto merge=hefesto` to `.gitattributes`, `.hefesto/workspace.json` to `.gitignore`, and the driver entries to the repository's `.git/config` (or the user's global configuration with `--global`). It SHALL print each change, change nothing on a second run, and never run on its own (Q-COLLAB-16).

On desktop the git integration SHALL use the user's git installation (2.25 or later, found on the login `PATH` or set in settings), for read-only operations only, run as argument vectors without a shell, with repository-configured programs disabled (fsmonitor, hooks, textconv and external diff), no terminal prompt, a 30 s timeout and an output limit (Q-COLLAB-15). On iPadOS, git operations are out of scope. Collaboration on iPad uses document sync instead.

Compatibility: native

(Hefesto decision: docs/decisions/cross-cutting.md#X-4; docs/decisions/open-questions/COLLAB.md#Q-COLLAB-9 to Q-COLLAB-16, Q-COLLAB-30, Q-COLLAB-33)

#### Scenario: No-op save
- **WHEN** a cell is opened and saved without edits
- **THEN** `git diff` SHALL show no changes

#### Scenario: Automatic merge
- **GIVEN** two branches that paint metal1 in disjoint regions of the same cell
- **WHEN** the merge helper runs
- **THEN** the merged cell SHALL contain both paints and no conflict

#### Scenario: Same-plane conflict across types
- **GIVEN** a base with no paint at (0,0)–(10,10), one branch that paints ndiff there and another that paints pdiff at (5,0)–(15,10), both on the active plane
- **WHEN** the merge helper runs
- **THEN** it SHALL report one paint conflict on the active plane with box (5,0)–(10,10), keep `ours`' ndiff, write `<file>.conflicts.json` and exit 1

#### Scenario: Touching edits merge
- **GIVEN** one branch that paints metal1 (0,0)–(10,10) and another that paints metal1 (10,0)–(20,10) on an empty base
- **WHEN** the merge helper runs
- **THEN** the result SHALL contain metal1 (0,0)–(20,10) and the helper SHALL exit 0

#### Scenario: Timestamps never conflict
- **GIVEN** two branches that both changed only the cell timestamp, to 1700000100 and 1700000200
- **WHEN** the merge helper runs
- **THEN** the result SHALL have timestamp 1700000200 and the helper SHALL exit 0

#### Scenario: Repository configuration cannot run code
- **GIVEN** a project whose `.git/config` sets `core.fsmonitor` to a script
- **WHEN** the desktop lists the history of a cell
- **THEN** the script SHALL NOT run

### Requirement: Document sync
Projects and cells SHALL be storable in iCloud Drive or another Files provider, and SHALL sync between devices. Hefesto SHALL coordinate file access during sync through the platform's file-versions service (Q-COLLAB-20):
- **Every platform:** when a cell's file changes on disk while the cell is open (size, modification time or content hash recorded at load, checked when the window gains focus and before every save), Hefesto SHALL NOT overwrite it silently. It SHALL offer "Reload", "Keep mine" and "Compare", where "Compare" opens the visual diff between the file on disk and the edit state.
- **macOS and iPadOS:** on a concurrent edit conflict reported by the platform's file version API, Hefesto SHALL keep both versions and SHALL offer the structural diff to resolve the conflict. The resolution is two-way: per difference region, the user takes one side; the result is saved and the conflict is marked resolved. Nothing is merged automatically, because no common base is known. Regions that share a changed instance are one choice, and each changed label, port, property or element is a choice of its own. Different or missing technology is one choice for the whole cell. A result that is one version whole SHALL be that version's bytes (Q-COLLAB-32). In a mixed result, `checkpaint` areas are kept from both versions (Q-COLLAB-30).

**Saving a resolution** (Q-COLLAB-34). The result of a resolution SHALL be written to the cell's file atomically, and the cell read again from it. It SHALL NOT be written when the cell (other than its `checkpaint` areas), the sidecar or the file changed since the resolver opened, or when the cell or its file is read-only. Before the file is replaced, Hefesto SHALL keep a copy of its current bytes and SHALL tell the user where the copy is. "Keep mine" SHALL do the same with the other program's version, whether a save was refused or the change was found before any save. When the copy cannot be made, the file, the sidecar and the session SHALL stay as they are. Copies SHALL be kept in the user's state folder beside the crash backups (`replaced-files`, or `ReplacedFiles` on Apple platforms), each in a new private folder as `<file name>.replaced`, so that none replaces an earlier one and neither a cell search nor git sees them. A plain save keeps no copy.

Conflicted copies that other sync tools write under their own names are not recognised.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-8; docs/decisions/open-questions/COLLAB.md#Q-COLLAB-20, Q-COLLAB-30, Q-COLLAB-32, Q-COLLAB-34)

#### Scenario: Conflict on sync
- **WHEN** the same cell was edited offline on a Mac and on an iPad
- **THEN** after sync, Hefesto SHALL present both versions and open the visual diff between them

#### Scenario: Changed on disk before save
- **GIVEN** cell `inv` open and modified on Linux, and its file replaced on disk by another program
- **WHEN** the user saves `inv`
- **THEN** Hefesto SHALL NOT write the file, and SHALL offer "Reload", "Keep mine" and "Compare"

#### Scenario: The replaced file is kept
- **GIVEN** a save of `inv` that was refused because another program changed its file
- **WHEN** the user chooses "Keep mine"
- **THEN** the other program's bytes SHALL be kept as `inv.mag.replaced` in a new folder, `inv` SHALL be saved, and the message SHALL name the copy

#### Scenario: Keep mine before a save
- **GIVEN** `inv` open, and its file changed by another program and noticed when the window gained focus
- **WHEN** the user chooses "Keep mine"
- **THEN** the other program's bytes SHALL be kept as a copy and the message SHALL name it, the file SHALL stay as it is, and the next save of `inv` SHALL write it without asking

#### Scenario: No copy, no replacement
- **GIVEN** a cell with every conflict resolved, and no place where a copy of its file can be written
- **WHEN** the user saves the resolution
- **THEN** the file, the conflict sidecar and the open cell SHALL be unchanged, and the error SHALL say why

### Requirement: Diff and merge input limits
Every side read by `diff`, the git drivers and the merge helper SHALL be untrusted input. The cell-reading limits of capability `cell-io-safety` SHALL apply. In addition, in both `magic-compat` modes (Q-COLLAB-21):

| Limit | Value |
|---|---|
| Rectangles per side per cell | 2^22 |
| Reported changes per category | 2^20 (then the report is marked `truncated`) |
| Difference regions | 2^20 |
| Cells in a `hier` diff | 65 536 |
| Conflict sidecar read back | 16 MiB |
| Output of one git call | 256 MiB |
| Duration of one git call | 30 s |

Reaching a limit SHALL produce a diagnostic that names the limit and its value; nothing past it is read.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-8; docs/decisions/open-questions/COLLAB.md#Q-COLLAB-21)

#### Scenario: Too many changes
- **GIVEN** two versions whose metal1 differs in 2^20 + 5 separate rectangles
- **WHEN** they are compared
- **THEN** the report SHALL list 2^20 metal1 changes, be marked `truncated`, and give a diagnostic naming the limit

### Requirement: Diff and merge throughput
On the reference machine of capability `hefesto-performance` (Apple M3 Pro), a cell-scope diff of two versions of a cell with 1 000 000 rectangles SHALL complete within 2 s and 1 GiB of additional memory, and a three-way merge of three such versions within 5 s. The CI runner SHALL gate at 3 times its recorded baseline (Q-COLLAB-22).

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-8; docs/decisions/open-questions/COLLAB.md#Q-COLLAB-22)

#### Scenario: Large cell diff
- **GIVEN** two versions of a 1 000 000-rectangle cell that differ in 1 000 rectangles
- **WHEN** `hefesto-cli diff` runs on the reference machine
- **THEN** it SHALL finish within 2 s
