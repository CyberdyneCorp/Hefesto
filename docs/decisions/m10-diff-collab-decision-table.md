# M10 decision table: collaboration and layout diff

The M10 collaboration change (`openspec/changes/m10-diff-collab`: `hefesto-collaboration-and-diff`, plus the "Project files" amendment of `hefesto-settings`) could not start until the questions its four requirements leave open were decided. The capability cited no open question before this plan, so every row is new.

| Group | Count |
|---|---|
| Entries cited by the spec before this plan | 0 |
| New entries raised by this plan (Q-COLLAB-1 to -22, new file `docs/decisions/open-questions/COLLAB.md`) | 22 |
| New entries raised by round R1 (Q-COLLAB-23 to -25, 2026-12-27) | 3 |
| New entries raised by round R2 (Q-COLLAB-26 to -29, 2026-12-28) | 4 |
| New entries raised by round R3 (Q-COLLAB-30 to -34, 2026-12-31) | 5 |
| Total rows below | 34 |

**Status: approved 2026-12-25; Q-COLLAB-23 to -29 on the dates in their rows; Q-COLLAB-30 to -34 on 2026-12-31 by the user.** Every row of the plan was approved with its recommended option on 2026-12-25 under the user's standing rule of 2026-12-02 (follow the recommendation). Q-COLLAB-21 is also an input-limit row, which the user's standing rule for crafted-input limits pre-approves with the recommended values in both `magic-compat` modes. Each entry carries `Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; ...)` and a `- Resolution:` line. The answers are in the change's spec deltas, synced into the living specs at gate G0 (task 1.3).

**Not decided here (the user's items, not decisions):** the manual runs on Linux and macOS, the two-device iCloud sync check on the user's Mac and iPad, and the M3 Pro benchmark run (design D16).

## Method and sources

Magic 8.3.694 at fc5daa9e (read-only) was read for the cell writer (`database/DBio.c`) and `xor` (`commands/CmdTZ.c:2421-2545`); it has no `diff` or `merge` command (`commands/CmdA*.c`–`CmdW*.c`). git's documentation for external diff drivers (seven arguments) and merge drivers (`%O %A %B %P`, non-zero exit for conflicts) and Apple's file version API were the platform references. Nothing was run. Every Magic reference these rows need is a CI capture in `tests/golden/COLLAB/CASES.md`.

Evidence tags: **[S]** a Hefesto capability spec; **[D]** a Hefesto decision; **[code]** Hefesto at origin/main 0619ebb52; **[magic]** Magic 8.3.694 at fc5daa9e.

## Decision table

| Row | Question | Recommended and approved option | Round | Workstream | Evidence |
|---|---|---|---|---|---|
| Q-COLLAB-1 | What a diff compares | scopes `cell` (default), `hier`, `flat` | R1 | DIFF | [S] "Structural layout diff" |
| Q-COLLAB-2 | Snapshot model, technology | one technology-free snapshot from cell-file text; other sides written to text first | R1 | SNAPSHOT | [S] `cell-file-format` writer |
| Q-COLLAB-3 | Units and scale | common grid from the `magscale` lines | R1 | SNAPSHOT | [S] "Writer header and scale reduction" |
| Q-COLLAB-4 | Instance identity | key by id; unique-match rename detection | R1 | DIFF | [S] "Instance identifiers on read" |
| Q-COLLAB-5 | Label, port, element identity | ports by (text, index); labels by (text, type, rect) with multiplicity | R1 | DIFF | [S] "Writer labels and ports" |
| Q-COLLAB-6 | Non-design fields | hidden `metadata` category; metadata-only diff exits 0 | R1 | DIFF | [S] `cell-timestamps` |
| Q-COLLAB-7 | Report formats | JSON schema 1 and a text form | R1 | DIFF | [S] "Structural layout diff" |
| Q-COLLAB-8 | Names | `diff` command; `hefesto-cli diff`, `merge`, `git setup`; abbreviation test | R1 | SCAFFOLD, DIFF | [magic] command tables |
| Q-COLLAB-9 | Paint conflicts | per plane, positive-area overlap of changed areas | R2 | MERGE | [S] "Git-friendly workflow" |
| Q-COLLAB-10 | Conflicts and git | loadable result, `.conflicts.json`, exit 1 | R2 | MERGE | git merge-driver contract |
| Q-COLLAB-11 | Timestamps in merges | never conflict; larger timestamps win | R2 | MERGE | [S] `cell-timestamps` |
| Q-COLLAB-12 | Technology or scale differ | no merge for a different technology; common grid for scale | R2 | MERGE | [S] "Header parsing" |
| Q-COLLAB-13 | Writing the result | cell writer, `magic-compat` ON | R2 | MERGE | [S] `cell-file-format` |
| Q-COLLAB-14 | Technology for the merge driver | `hefesto.project`, then PDK store, then `--tech` | R2 | MERGE | [S] `hefesto-pdk-manager` project pin |
| Q-COLLAB-15 | Running git safely | read-only, argument vectors, repository programs disabled, 30 s, output cap | R3 | GIT | git config (`core.fsmonitor`, hooks, textconv) |
| Q-COLLAB-16 | Driver installation | `hefesto-cli git setup [--global]`, idempotent, opt-in | R2 | MERGE | — |
| Q-COLLAB-17 | Volatile project state | `.hefesto/workspace.json`; migration at next save | R2 | SETTINGS | [S] `hefesto-settings` "Project files" |
| Q-COLLAB-18 | Overlay styles, region order | hatched `success`/`danger`/`warning`; reading order; 10 % margin | R1–R2 | DIFF, SHELL | [S] `hefesto-design-system` |
| Q-COLLAB-19 | Where revision A lives | read-only comparison session; Show A / Show B; iPad swipe view model | R2 | SHELL | [code] MCP scratch sessions |
| Q-COLLAB-20 | Sync conflicts | change-on-disk detection everywhere; Apple conflict versions; two-way resolution | R3 | SYNC, SHELL | [D] X-4 |
| Q-COLLAB-21 | Input limits (pre-approved) | the limits table of "Diff and merge input limits" | R1–R3 | SNAPSHOT, MERGE, GIT | standing rule |
| Q-COLLAB-22 | Throughput | 2 s diff and 5 s merge at 10^6 rectangles on the M3 Pro; runner gate 3 × baseline | R3 | PERF | [S] `hefesto-performance` |
| Q-COLLAB-23 | Triangles in the paint XOR | whole-record comparison, exact half-unit areas (approved 2026-12-27) | R1 | DIFF | [code] D6 strip sweep |
| Q-COLLAB-24 | Lambda without a finite decimal | reduced fraction `p/q` (approved 2026-12-27) | R1 | DIFF | [S] "Structural layout diff" units |
| Q-COLLAB-25 | Array placements in the flat scope (input limit) | count toward the 2^22 rectangle limit (approved 2026-12-27, pre-approved input-limit row) | R1 | DIFF | standing rule |
| Q-COLLAB-26 | Sidecar location under git | `<path>.conflicts.json` beside git's `%P`, else beside ours (approved 2026-12-28) | R2 | MERGE | [S] "Git-friendly workflow" result |
| Q-COLLAB-27 | Project PDK that is not the files' technology | use the project's pin only when its variant is the `tech` line (approved 2026-12-28) | R2 | MERGE | [D] Q-COLLAB-14 |
| Q-COLLAB-28 | Who writes `workspace.json` | every project save with a non-empty workspace; `workspace.json` wins over old keys (approved 2026-12-28) | R2 | SETTINGS | [S] `hefesto-settings` "Project files" |
| Q-COLLAB-29 | `property compat` of the merged file | ON unless a side has a typed property record (approved 2026-12-28) | R2 | MERGE | [D] Q-CELL-7 |
| Q-COLLAB-30 | `checkpaint` in a diff | report it as metadata (approved 2026-12-31) | R3 | DIFF | [D] Q-COLLAB-6 |
| Q-COLLAB-31 | Who may use `git:` sides; their path | typed and desktop origins only; path from the working directory; children at the same revision (approved 2026-12-31) | R3 | GIT | [D] Q-COLLAB-15 |
| Q-COLLAB-32 | One choice in the two-way resolution | joined regions, and one choice per changed record (approved 2026-12-31) | R3 | SYNC | [S] "Document sync" |
| Q-COLLAB-33 | Triangles and whole-cell theirs for the resolver | five-element entries in schema 1; theirs read from git (approved 2026-12-31) | R3 | SYNC | [D] Q-COLLAB-10 |
| Q-COLLAB-34 | How the resolver saves | backup of the replaced file, atomic write, then `flush` (approved 2026-12-31, backup added by the user) | R3 | SHELL | board `CollabConflicts.dc.html` |

## Spec changes

- `hefesto-collaboration-and-diff`: MODIFIED "Structural layout diff", "Visual diff", "Git-friendly workflow", "Document sync"; ADDED "Diff and merge input limits", "Diff and merge throughput".
- `hefesto-settings`: MODIFIED "Project files".
