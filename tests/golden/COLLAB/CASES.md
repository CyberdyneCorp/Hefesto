# Golden cases — COLLAB area

Capability `hefesto-collaboration-and-diff` (and `hefesto-settings` "Project files") is `native`: Magic has no diff, merge or sync. Planned by `openspec/changes/m10-diff-collab` (design D12). References come from three sources:
- **Magic 8.3.694 at fc5daa9e, captured in CI only** (`golden-capture.yml`, never run locally): the bytes of an unedited save, the `.mag` that `xor` writes, and Magic's console, DRC count and `.ext` output when it loads Hefesto's merged files.
- **git from the CI runner image**: the drivers run through real `git diff` and `git merge`.
- **Hand oracles** worked out from the spec scenarios.

Abbreviations: **min tech**, the minimal test technology of the other areas; **sky130A**, the open_pdks install at the pinned version.

Case folders: `tests/golden/COLLAB/cases/<ID>/` (`case.toml`, `README.md` with the oracle in words, `input/` with the cells and `input/oracle.json`), written by `tools/golden/authoring/collab_cases.py` (task 10.1; `--check` compares the committed folders with a fresh write). The min tech is `drctest` (`tools/golden/authoring/drctest.tech`: 1 lambda = 0.01 µm, so 1 µm is 100 lambda); sky130A cases stage the pinned tech files (and SAVE-01's `sky130_fd_sc_hd__inv_1.mag` as `inv.mag`) as `[[external]]` inputs. SAVE and XOR are Magic-referenced (captured by the `golden-capture.yml` step "Capture the COLLAB cases"); DIFF, MRG and GIT are hand oracles (`capture_blocked`). COLLAB-DIFF-10's large side is generated (`collab_cases.py --generate COLLAB-DIFF-10 <dir>`), not committed. Not written as case folders (`collab_cases.py --not-authored`): COLLAB-DIFF-12 (bench input of task 12.1), COLLAB-MLOAD-01..04 (G2-LOAD, task 10.5: inputs are the merge results), COLLAB-SET-01 and COLLAB-SYNC-01..02 (unit and view-model tests). Reports and sidecars are compared with `tools/golden/compare/collab_json.py` (`exact`; `area` for the `xor` cross-check).

| ID | capability | input description (tech, layout, commands) | what to capture | requirement(s) covered |
|---|---|---|---|---|
| COLLAB-SAVE-01 | hefesto-collaboration-and-diff | sky130A `inv` (the M2 cell); Magic `load inv; save inv` unedited (CI capture) | saved bytes; Hefesto's save equal; `diff` empty | Git-friendly workflow ("No-op save") |
| COLLAB-SAVE-02 | hefesto-collaboration-and-diff | min tech, a cell with a 3 × 2 array and a locked instance; unedited save in Magic (CI) | saved bytes | Git-friendly workflow |
| COLLAB-SAVE-03 | hefesto-collaboration-and-diff | min tech, labels of every kind (sticky, rotated, font labels, ports with class and use); unedited save (CI) | saved bytes | Git-friendly workflow |
| COLLAB-SAVE-04 | hefesto-collaboration-and-diff | min tech, properties and a `magscale 1 2` header; unedited save (CI) | saved bytes | Git-friendly workflow |
| COLLAB-SAVE-05 | hefesto-collaboration-and-diff | sky130A, stacked contacts and `tri` records; unedited save (CI) | saved bytes | Git-friendly workflow |
| COLLAB-XOR-01 | hefesto-collaboration-and-diff | min tech, metal1 (0,0)–(10,10) versus (5,0)–(15,10); Magic `xor` into a fresh cell (CI) | `.mag` of the XOR cell; area equality with Hefesto's added ∪ removed for metal1 | Structural layout diff ("Paint XOR on one type") |
| COLLAB-XOR-02 | hefesto-collaboration-and-diff | sky130A, a via removed from a strap; Magic `xor` (CI) | as above, per type | Structural layout diff |
| COLLAB-XOR-03 | hefesto-collaboration-and-diff | min tech, an instance moved by 1 µm, compared at `flat` scope; Magic `xor` of the flattened tops (CI) | as above | Structural layout diff (scope `flat`) |
| COLLAB-XOR-04 | hefesto-collaboration-and-diff | min tech, a `tri` record changed corner; Magic `xor` (CI) | as above | Structural layout diff |
| COLLAB-DIFF-01 | hefesto-collaboration-and-diff | instance `inv_0` moved by 1 µm | transform change; no parent paint change | Structural layout diff ("Moved instance") |
| COLLAB-DIFF-02 | hefesto-collaboration-and-diff | `inv_0` renamed `inv_7`, same transform | one `renamed` change | Structural layout diff ("Renamed instance") |
| COLLAB-DIFF-03 | hefesto-collaboration-and-diff | only header and use timestamps differ; with and without `-metadata` | no layout difference, CLI exit 0; metadata listed with the flag | Structural layout diff ("Only timestamps differ") |
| COLLAB-DIFF-04 | hefesto-collaboration-and-diff | `magscale 1 2` `rect 0 0 4 4` versus no magscale `rect 0 0 2 2` | no paint difference | Structural layout diff ("Different magscale") |
| COLLAB-DIFF-05 | hefesto-collaboration-and-diff | two labels with equal text and rectangle on one side, one on the other | one label removed | Structural layout diff (labels with multiplicity) |
| COLLAB-DIFF-06 | hefesto-collaboration-and-diff | port class changed; property value changed; element added | one `changed` port, one changed property, one added element | Structural layout diff |
| COLLAB-DIFF-07 | hefesto-collaboration-and-diff | a hierarchy where a child cell changes and another is added (scope `hier`) | per-cell report; added cell | Structural layout diff (scope `hier`) |
| COLLAB-DIFF-08 | hefesto-collaboration-and-diff | the JSON report of COLLAB-DIFF-07 on Linux x86_64, Linux aarch64 and macOS arm64 | byte-identical JSON | Structural layout diff (report) |
| COLLAB-DIFF-09 | hefesto-collaboration-and-diff | three regions (0,50)–(10,60), (40,50)–(50,60), (0,0)–(10,10) | visit order | Visual diff ("Region order") |
| COLLAB-DIFF-10 | hefesto-collaboration-and-diff | 2^20 + 5 separate metal1 changes | 2^20 listed, `truncated`, limit diagnostic | Diff and merge input limits |
| COLLAB-DIFF-11 | hefesto-collaboration-and-diff | `hefesto-cli diff --git-driver` with git's seven arguments on COLLAB-DIFF-01 | text form; exit 0 | Git-friendly workflow (diff driver) |
| COLLAB-DIFF-12 | hefesto-collaboration-and-diff | two 10^6-rectangle versions differing in 1 000 rectangles (bench input) | time and memory | Diff and merge throughput |
| COLLAB-MRG-01 | hefesto-collaboration-and-diff | min tech, branches painting metal1 in disjoint regions | merged cell with both; exit 0 | Git-friendly workflow ("Automatic merge") |
| COLLAB-MRG-02 | hefesto-collaboration-and-diff | ndiff (0,0)–(10,10) versus pdiff (5,0)–(15,10) on an empty base | one conflict on the active plane, box (5,0)–(10,10); sidecar; exit 1 | Git-friendly workflow ("Same-plane conflict across types") |
| COLLAB-MRG-03 | hefesto-collaboration-and-diff | metal1 (0,0)–(10,10) versus (10,0)–(20,10) | metal1 (0,0)–(20,10); exit 0 | Git-friendly workflow ("Touching edits merge") |
| COLLAB-MRG-04 | hefesto-collaboration-and-diff | timestamps 1700000100 versus 1700000200 only | timestamp 1700000200; exit 0 | Git-friendly workflow ("Timestamps never conflict") |
| COLLAB-MRG-05 | hefesto-collaboration-and-diff | the same instance moved differently on both sides | one instance conflict; ours kept | Git-friendly workflow (keyed records) |
| COLLAB-MRG-06 | hefesto-collaboration-and-diff | a label removed on one side and changed on the other | one label conflict | Git-friendly workflow (keyed records) |
| COLLAB-MRG-07 | hefesto-collaboration-and-diff | sides with different `tech` lines | conflict `technology`; result = ours | Git-friendly workflow (technology) |
| COLLAB-MRG-08 | hefesto-collaboration-and-diff | no `hefesto.project`, technology not in the PDK store | conflict `no-technology`; result = ours | Git-friendly workflow (technology) |
| COLLAB-MRG-09 | hefesto-collaboration-and-diff | sides with different `magscale` lines, disjoint edits | merged in the common grid; writer's own reducer | Git-friendly workflow; Structural layout diff (units) |
| COLLAB-MRG-10 | hefesto-collaboration-and-diff | one side unchanged from a Magic-written base | result bytes equal the other side | Git-friendly workflow (result) |
| COLLAB-MLOAD-01..04 | hefesto-collaboration-and-diff | the results of COLLAB-MRG-01..04 loaded in Magic: `load`, `drc catchup`, `drc count total`, `extract all` (CI capture) | console (no read error), DRC count, `.ext` files equal to the same layout built directly | Git-friendly workflow (Magic-readable result) |
| COLLAB-GIT-01 | hefesto-collaboration-and-diff | runner git: `hefesto-cli git setup` twice in a fresh repository | `.gitattributes`, `.gitignore`, `.git/config` entries; second run changes nothing | Git-friendly workflow (setup) |
| COLLAB-GIT-02 | hefesto-collaboration-and-diff | runner git: scripted three-commit history; `git diff` and `git merge` through the drivers | driver text; merge result and exit codes | Git-friendly workflow |
| COLLAB-GIT-03 | hefesto-collaboration-and-diff | `.git/config` with `core.fsmonitor` pointing at a script that writes a marker; the desktop git service lists a cell's log | no marker file | Git-friendly workflow ("Repository configuration cannot run code") |
| COLLAB-SET-01 | hefesto-settings | open two cells, rearrange windows, quit, in a committed project | `hefesto.project` unchanged; `.hefesto/workspace.json` written | Project files |
| COLLAB-SYNC-01 | hefesto-collaboration-and-diff | a test file-versions service reporting a change on disk before save | no write; the three choices offered | Document sync ("Changed on disk before save") |
| COLLAB-SYNC-02 | hefesto-collaboration-and-diff | a fake Apple conflict version | both versions presented, visual diff opened; per-region resolution saved | Document sync ("Conflict on sync") |
