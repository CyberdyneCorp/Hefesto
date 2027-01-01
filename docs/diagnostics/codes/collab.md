# Diagnostic codes: collab area

Codes `COLLAB-<TOPIC>-<NNN>` emitted by `src/core/src/collab/` (the layout
diff, the three-way merge, the desktop's read-only git and document sync;
capability hefesto-collaboration-and-diff;
`openspec/changes/m10-diff-collab/design.md` D3, D13, D15).
Conventions and the renderings are described in [../codes.md](../codes.md).

The area's table is assembled by `src/core/src/collab/codes.cpp` (owner:
SCAFFOLD) from one fragment per workstream. The rows are sorted while
compiling (`src/core/src/diag/sorted_codes.hpp`):

| Fragment | Topics | Owner |
|---|---|---|
| `src/core/src/collab/snapshot/codes.inc` | `COLLAB-SNAP-*` | SNAPSHOT |
| `src/core/src/collab/diff/codes.inc` | `COLLAB-DIFF-*` | DIFF |
| `src/core/src/collab/merge/codes.inc` | `COLLAB-MERGE-*` | MERGE |
| `src/core/src/collab/git/codes.inc` | `COLLAB-GIT-*` | GIT |
| `src/core/src/collab/codes_shared.inc` | `COLLAB-LIMIT-*`, `COLLAB-SYNC-*` | SCAFFOLD, SYNC |

Until a workstream lands its part, its functions answer the core code
`CORE-NOTIMPL-016` ([../codes.md](../codes.md); `CORE-NOTIMPL-015` is
reserved by `openspec/changes/m12-plowing`), retired at the change's exit
(task 14.1). Since round R2 no function answers it; the row stays until
the exit.

## SNAPSHOT

The snapshot reader reads every side of a diff or merge without a
technology (Q-COLLAB-2). Its messages are those of capability
cell-file-format:

- `COLLAB-SNAP-001`: a format error (`First line in file must be "magic";
  instead saw: ...`, `Malformed "tech" line: ...`, `Expected "use" line but
  saw: ...`, the malformed `array`, `timestamp`, `transform` and `box`
  lines, a malformed paint record, end of file before `<< end >>`),
  followed once by `File <cell> contained format error`. What was read
  before is compared.
- `COLLAB-SNAP-002`: a skipped label, port, element or property record and
  the ignored header lines (`Expected magscale but got: ...`, `Deprecated
  keyword "maxlabscale" in input file.`).
- `COLLAB-SNAP-003`: the sides cannot be put on their common grid
  (Q-COLLAB-3) with 64-bit coordinates; nothing is compared.

## DIFF

- `COLLAB-DIFF-001`: a side cannot be found or read: no loaded cell, file
  or saved file of that name (`diff`, `hefesto-cli diff`).
- `COLLAB-DIFF-002`: usage of `diff` and `hefesto-cli diff` (exit 2).
- `COLLAB-DIFF-003`: the text form of the report, printed by `diff`.
- `COLLAB-DIFF-004`: the diff was cancelled by the job host's Cancel (a
  Ctrl-C reports `UI-INTERRUPT-001` `[Interrupted]` instead).
- `COLLAB-DIFF-005`: `-json <file>` cannot be written.

## MERGE (round R2)

The three-way merge, `hefesto-cli merge` and `hefesto-cli git setup`
(design D7, Q-COLLAB-9..16):

- `COLLAB-MERGE-001` and `-002` name the two conflicts that merge nothing
  (`technology`, `no-technology`); they are sidecar entries and stderr
  lines rather than emitted diagnostics, and the helper exits 1.
- `COLLAB-MERGE-003`: the result, the sidecar, or the stale sidecar's
  removal failed, or the merged cell cannot be built in the scratch
  session of the technology (exit 2).
- `COLLAB-MERGE-004`: a side cannot be read completely (a format error,
  or a limit such as `COLLAB-LIMIT-001`, whose text is quoted); nothing
  is merged or written (exit 2).
- `COLLAB-MERGE-005`: usage of `hefesto-cli merge` or `hefesto-cli git
  setup` (exit 2).
- `COLLAB-MERGE-006`: one conflict line on stderr, `<file>: conflict
  <kind> [<plane or key>] [at (l,b)-(r,t)]`.
- `COLLAB-MERGE-007`: a sidecar read back is not schema 1.
- `COLLAB-MERGE-008`: `git setup` outside a repository without
  `--global`, or a git call or file change failed (exit 2).
- `COLLAB-MERGE-009`: the resolver was asked to save with a conflict still
  open, or with a side that cannot be taken; nothing is written.

## GIT (round R3)

The desktop's read-only git (Q-COLLAB-15). hefesto-cli and iPadOS have no
git service.

- `COLLAB-GIT-001`: git is older than 2.25.
- `COLLAB-GIT-004`: git cannot be run, there is no git service, or the path
  is not in a repository.
- `COLLAB-GIT-005`: git did not find the revision or the file in it, or its
  answer cannot be parsed.
- `COLLAB-GIT-006`: the revision is not one Hefesto passes to git (empty,
  over 256 characters, with a space, `:` or `..`, or starting with `-` or
  `^`); git is not run.

Numbers 002 and 003, which design D9 names for a killed git call, are not
used: those limits are `COLLAB-LIMIT-006` and `-007`.

## LIMIT and SYNC

The limits of "Diff and merge input limits" (Q-COLLAB-21), the same in
both magic-compat modes; each message names the limit and its value.

- `COLLAB-SYNC-001`: a save was refused because another program changed the
  file since this session read or wrote it (hook C1). Only a session with a
  file-versions service checks; hefesto-cli has none.
- `COLLAB-SYNC-002`: a conflict version kept by the platform cannot be read.
- `COLLAB-SYNC-003`: the file that a resolution, or "Keep mine" after a
  refused save, would replace cannot be copied first (Q-COLLAB-34), so
  nothing is written.
- `COLLAB-SYNC-004`: where "Keep mine" kept the other program's version.

<!-- BEGIN DIAGNOSTIC CODES (generated by `hefesto-cli --diagnostic-codes=collab`) -->
| Code | Default severity | Meaning |
|---|---|---|
| `COLLAB-DIFF-001` | error | A side of `diff` cannot be found or read (no such loaded cell, file or saved file). |
| `COLLAB-DIFF-002` | error | Usage error of `diff` or `hefesto-cli diff` (unknown option or scope, wrong number of sides or driver arguments); nothing is compared. |
| `COLLAB-DIFF-003` | info | Console output of `diff`: the text form of the report, one line per change. |
| `COLLAB-DIFF-004` | error | The diff was cancelled; nothing is reported. |
| `COLLAB-DIFF-005` | error | The JSON report of `diff -json` cannot be written. |
| `COLLAB-GIT-001` | error | The git found is older than 2.25; the git integration is disabled. |
| `COLLAB-GIT-004` | error | A git revision cannot be read: the path is not in a repository, or no git service is available (hefesto-cli, iPadOS). |
| `COLLAB-GIT-005` | error | git did not find the revision or the file in it, or answered something Hefesto cannot read. |
| `COLLAB-GIT-006` | error | A revision is not passed to git: it is empty, too long, or not a plain commit, tag or branch name. |
| `COLLAB-LIMIT-001` | error | A side has more than 2^22 rectangles in one cell (also after flattening); nothing past the limit is read. |
| `COLLAB-LIMIT-002` | warning | A cell has more than 2^20 changes in one category; the report lists the first 2^20 and is marked truncated. |
| `COLLAB-LIMIT-003` | warning | A cell has more than 2^20 difference regions; the first 2^20 in reading order are listed and the report is marked truncated. |
| `COLLAB-LIMIT-004` | warning | A hier or flat diff reaches more than 65536 cells; the rest are not read and the report is marked truncated. |
| `COLLAB-LIMIT-005` | error | A conflict sidecar is larger than 16 MiB; it is not read. |
| `COLLAB-LIMIT-006` | error | One git call wrote more than 256 MiB; it was stopped. |
| `COLLAB-LIMIT-007` | error | One git call ran longer than 30 s; it was stopped. |
| `COLLAB-MERGE-001` | error | The merged sides name different technologies; nothing is merged automatically and ours is kept (conflict `technology`). |
| `COLLAB-MERGE-002` | error | No technology was found for the merge (project, PDK store, --tech); nothing is merged automatically and ours is kept (conflict `no-technology`). |
| `COLLAB-MERGE-003` | error | The merge result or its conflict sidecar cannot be written. |
| `COLLAB-MERGE-004` | error | A side of the merge cannot be read completely (format error or input limit); nothing is merged or written. |
| `COLLAB-MERGE-005` | error | Usage of `hefesto-cli merge` or `hefesto-cli git setup`; nothing is written. |
| `COLLAB-MERGE-006` | info | One conflict of the merge (its kind, where and box), as printed on standard error. |
| `COLLAB-MERGE-007` | error | The conflict sidecar cannot be read back: not JSON of schema 1 (the resolver opens nothing). |
| `COLLAB-MERGE-008` | error | `hefesto-cli git setup` cannot read or change a git file or configuration entry. |
| `COLLAB-MERGE-009` | error | A conflict is still open, or the side chosen for it cannot be taken; nothing is written. |
| `COLLAB-SNAP-001` | error | A compared side has a format error (cell-file-format's message); what was read before it is compared and the report says the side was read partially. |
| `COLLAB-SNAP-002` | warning | A record of a compared side was skipped or a header line ignored (cell-file-format's message); reading continues. |
| `COLLAB-SNAP-003` | error | The compared sides cannot be put on their common grid without overflowing 64-bit coordinates; nothing is compared. |
| `COLLAB-SYNC-001` | error | The cell's file changed on disk since it was loaded; it was not written (Reload, Keep mine or Compare). |
| `COLLAB-SYNC-002` | error | A conflict version of the cell's file cannot be read. |
| `COLLAB-SYNC-003` | error | The file a conflict resolution or Keep mine would replace cannot be backed up; nothing is written. |
| `COLLAB-SYNC-004` | info | Where the file that Keep mine replaced is kept. |
<!-- END DIAGNOSTIC CODES -->
