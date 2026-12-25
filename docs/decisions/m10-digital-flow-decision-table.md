# M10 decision table: digital flow

The M10 digital-flow change (`openspec/changes/m10-digital-flow`: `digital-flow-block-import`, `digital-flow-run`, `digital-flow-results`, `digital-flow-mixed-signal`) could not start until every open question its specs cite had a `Resolution:` line. This table lists those questions, the option taken and the round and workstream that implement each one.

| Group | Count |
|---|---|
| Entries cited by the four specs before this plan (Q-DIGITAL-2 to -10; Q-DIGITAL-1 was resolved on 2026-11-07) | 9 |
| New entries raised by this plan (Q-DIGITAL-11 to -35) | 25 |
| New entries raised by round 1 (Q-DIGITAL-36 to -54; approved 2026-12-04) | 19 |
| New entries raised by the round 1 review fix pass (Q-DIGITAL-55, -56; approved 2026-12-04) | 2 |
| New entries raised by round 2 CONFIG (Q-DIGITAL-57 to -64; approved 2026-12-05) | 8 |
| New entries raised by round 2 RUN, integration and review fix (Q-DIGITAL-65 to -74; approved 2026-12-05) | 10 |
| New entries raised by round 2 RESULTS-MIXED and review fix (Q-DIGITAL-77 to -85; approved 2026-12-05) | 9 |
| New entries raised by round 2 SHELL (Q-DIGITAL-89 to -94; approved 2026-12-05) | 6 |
| New entries raised by round 3 core (Q-DIGITAL-97 to -103; approved 2026-12-15) | 7 |
| New entries raised by round 3 shell (Q-DIGITAL-105 to -110; approved 2026-12-15) | 6 |
| New entries raised by round 3 perflive (Q-DIGITAL-113 to -118; approved 2026-12-15) | 6 |
| New entry raised by the D18 rep-to-full gate fix (Q-DIGITAL-119; approved 2026-12-18) | 1 |
| New entries raised by round 4 (Q-DIGITAL-120, -121; approved 2026-12-25) | 2 |
| Unused numbers (Q-DIGITAL-75, -76, -86 to -88, -95, -96, -104, -111, -112) | 0 |
| Total rows below | 110 |

**Status: approved 2026-12-03.** Every row was approved with its recommended option on 2026-12-03 under the user's standing rule of 2026-12-02 (follow the recommendation). Q-DIGITAL-18 is also an input-limit row, which the user's standing rule for crafted-input resource limits pre-approves with the recommended values in both `magic-compat` modes. Each entry carries `Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; ...)` and a `- Resolution:` line in `docs/decisions/open-questions/DIGITAL.md`; the living specs carry the answers (G0, design D1). `python3 scripts/check_milestone_readiness.py --milestone M10` reports no `digital-flow-*` entry.

## Rounds and workstreams

The **Implemented by** column names the round of design D1 and the workstream of design D3 that implements the row:
- **R1 core**: SCAFFOLD, BLOCK, IMPORT (tasks 2 to 4);
- **R1 place**: PLACE (task 5);
- **R1 golden**: GOLDEN authoring, Magic captures and the `librelane-fixtures` job (tasks 6.1 to 6.3);
- **R1 shell**: DESIGN and SHELL for blocks (task 7);
- **R2**: CONFIG and RUN (tasks 8 to 10); **R3**: RESULTS and MIXED (tasks 11 to 13);
- **policy**: a scope or process decision recorded here with no code.

## Decision table

| ID | Question | Recommended option (approved) | Status | Implemented by |
|---|---|---|---|---|
| Q-DIGITAL-2 | Who provisions the PDK for a run | Always launch with `--manual-pdk` and the Hefesto PDK store; a commit mismatch is a warning the user confirms; both commits recorded. | approved 2026-12-03 | R2 RUN |
| Q-DIGITAL-3 | The run directory is not a stable interface | Parse the run directory defensively with a tested version set; an upstream run manifest is optional. | approved 2026-12-03 | R3 RESULTS |
| Q-DIGITAL-4 | Magic DRC report counts rectangles, not errors | One entry per distinct rectangle with a multiplicity count; the metric shown unchanged; no merge view in this change. | approved 2026-12-03 | R3 RESULTS |
| Q-DIGITAL-5 | Blocks without a GDS view | Import abstract-only with a warning; GDS and macro export refused while such a block is present. | approved 2026-12-03 | R1 core |
| Q-DIGITAL-6 | Bus-bit notation across views | Replicate the LEF single `[]`/`<>` swap; compare names in canonical `name[i]` form. | approved 2026-12-03 | R1 core |
| Q-DIGITAL-7 | LibreLane's Magic steps and Hefesto | Replacing LibreLane's Magic steps is out of scope; revisit after hefesto-cli passes the golden tests. | approved 2026-12-03 | policy (R1 golden records it; no code) |
| Q-DIGITAL-8 | Preserving configuration formatting | Keep key order, untouched values and YAML comments; JSON with four-space indentation; Tcl configurations read-only. | approved 2026-12-03 | R2 CONFIG |
| Q-DIGITAL-9 | Bundling the flow | Never bundle LibreLane; a guided installer is a later decision. | approved 2026-12-03 | policy (R1 golden: LibreLane runs only in the CI `librelane-fixtures` job; no code) |
| Q-DIGITAL-10 | Timing views and static timing analysis | Timing views are attachments only; no STA. | approved 2026-12-03 | R3 RESULTS |
| Q-DIGITAL-11 | Command names for blocks and the flow | `block` and `flow` commands; CLI flags `--block-import`, `--flow-run --allow-external-flow`, `--macro-export`, `--flow-results`; exit status 0/10/1. | approved 2026-12-03 | R1 core (SCAFFOLD registers the commands; later rounds fill the subcommands) |
| Q-DIGITAL-12 | How blocks are found when a project opens | Index block manifests when the project opens and load a block on first lookup; blocks are found before the cell search path. | approved 2026-12-03 | R1 core |
| Q-DIGITAL-13 | Block names and stored folder names | Block names are Verilog identifiers (128 bytes at most); corner keys limited to a character set; keys that collide after the folder mapping are refused. | approved 2026-12-03 | R1 core |
| Q-DIGITAL-14 | Block settings that the manifest grammar does not hold | Optional `halo`, `extraction` and `checks` members in manifest version 1; unknown members refused. | approved 2026-12-03 | R1 core |
| Q-DIGITAL-15 | Where per-instance block state is stored | Parent-cell properties `HEFESTO_BLOCK_SUPPLY` and `HEFESTO_BLOCK_STALE`. | approved 2026-12-03 | R1 core |
| Q-DIGITAL-16 | Subcell name clashes between blocks | Subcells with identical structure SHA-256 are shared; on a differing clash the second block stays abstract (`DIGITAL-BLOCK-016`). | approved 2026-12-03 | R1 core |
| Q-DIGITAL-17 | Block built for another PDK | A block for another PDK is refused; a different version of the same PDK gives a warning. | approved 2026-12-03 | R1 core |
| Q-DIGITAL-18 | Input limits for block views, configurations and run files | Fixed limits with the recommended values in both modes (manifest 1 MiB, view file 8 GiB, block 32 GiB, configuration 16 MiB, run JSON files 64 MiB, `drc.magic.rpt` 1 GiB / 20 M boxes, ...); also pre-approved as an input-limit row. | approved 2026-12-03 | R1 core (block-side limits, `DIGITAL-BLOCK-018`); R2 RUN and CONFIG (configuration and run limits, `DIGITAL-RUN-018`); R3 RESULTS (`DIGITAL-RESULT-018`) |
| Q-DIGITAL-19 | The tested LibreLane version set | Exact list, initially `3.0.17`; a version joins only after the live CI case DF-RUN-15 passes with it. | approved 2026-12-03 | R1 golden (the `librelane-fixtures` job and the pinned image; the list itself in R2 RUN) |
| Q-DIGITAL-20 | Where the configuration editor gets variable types and documentation | A variable catalogue generated in CI and bundled; no process started to describe variables. | approved 2026-12-03 | R1 golden (`assets/digital/librelane-3.0.17-variables.json` from the `librelane-fixtures` job; read by R2 CONFIG) |
| Q-DIGITAL-21 | Total step count for progress | Bundled step lists give the progress total; progress is indeterminate otherwise. | approved 2026-12-03 | R1 golden (`assets/digital/librelane-3.0.17-steps.json`; read by R2 RUN) |
| Q-DIGITAL-22 | Where Hefesto keeps design data, run data and consent | Design and run data in `<design dir>/.hefesto/`; consent and installations only in the user's settings. | approved 2026-12-03 | R2 RUN |
| Q-DIGITAL-23 | Process model of a run, detaching and re-attaching | Own process group, output to files (not pipes); `process.json` records PID, process group and start time; re-attach checks PID and start time. | approved 2026-12-03 | R2 RUN |
| Q-DIGITAL-24 | The user's login environment | Capture once per session with `$SHELL -l -c 'env -0'` and a 10 s timeout; fall back to the app's environment with a warning. | approved 2026-12-03 | R2 RUN |
| Q-DIGITAL-25 | PDK root, enabled version and `pdk_hashes.yaml` | Pass the store root; the chosen PDK version must be the enabled one; find `pdk_hashes.yaml` in a fixed order, else record the expected commit as unknown. | approved 2026-12-03 | R2 RUN |
| Q-DIGITAL-26 | Cancelling a containerized run | Same signal sequence in container mode; Hefesto never calls the container engine. | approved 2026-12-03 | R2 RUN |
| Q-DIGITAL-27 | Telling "completed with errors" from "failed" | Decided structurally: nonzero exit, `final/metrics.json` present and a non-empty `error.log`. | approved 2026-12-03 | R2 RUN (status), R3 RESULTS (summary) |
| Q-DIGITAL-28 | Readers for the configuration editor | Own span-keeping JSON and YAML readers in `digital/config`; YAML outside the subset opens read-only. | approved 2026-12-03 | R2 CONFIG |
| Q-DIGITAL-29 | Layout comparison before `hefesto-collaboration-and-diff` exists | Layout comparison of runs disabled until that capability lands. | approved 2026-12-03 | R3 RESULTS |
| Q-DIGITAL-30 | KLayout report database reader | Reuse `tapeout::signoff::read_lyrdb` through an adapter. | approved 2026-12-03 | R3 RESULTS |
| Q-DIGITAL-31 | `PDN_MACRO_CONNECTIONS` pairing and escaping | Pair power and ground pins by order; escape the fixed set `\ . ^ $ * + ? ( ) [ ] { } \|`. | approved 2026-12-03 | R1 place |
| Q-DIGITAL-32 | Capturing LibreLane fixtures | CI-only `librelane-fixtures` job with the pinned container image; each run pruned to 24 MiB or less. | approved 2026-12-03 | R1 golden |
| Q-DIGITAL-33 | Where the digital-flow screens live on the desktop | A Digital menu, a Blocks side panel and a Runs window. | approved 2026-12-03 | R1 shell (Blocks panel, Digital menu); R3 shell (Runs window) |
| Q-DIGITAL-34 | Supply straps | Offer straight supply straps. | approved 2026-12-03 | R1 place |
| Q-DIGITAL-35 | Which inputs the reproducibility record hashes | Expand single-component globs inside the design directory only; symlinks and outside paths listed as skipped. | approved 2026-12-03 | R2 RUN |
| Q-DIGITAL-36 | PDK commit of the LibreLane fixtures and of user runs | The `librelane-fixtures` job uses the ciel release of the `pdk_hashes.yaml` commit (8afc8346), still with `--manual-pdk`; in R2 a `pdk_hashes.yaml` mismatch warns and also offers to install that commit into the Hefesto PDK store (still `--manual-pdk`). | approved 2026-12-04 | R1 golden |
| Q-DIGITAL-37 | Residual nondeterminism of LibreLane fixture runs | Accept; replays and the determinism check compare `final/`, metrics, reports and `state_out.json` only. | approved 2026-12-04 | R1 golden |
| Q-DIGITAL-38 | PDK recorded for an imported block | Record the project's PDK name and version; in R2 read `resolved.json` next to a run's `final/` when present. | approved 2026-12-04 | R1 core |
| Q-DIGITAL-39 | Corner of a loose corner-view file | Corner key `*`. | approved 2026-12-04 | R1 core |
| Q-DIGITAL-40 | Unprefixed `MACROS` paths | Resolve it relative to the configuration file's folder. | approved 2026-12-04 | R1 core |
| Q-DIGITAL-41 | Consistency check 5 and supply pins of the `nl` view | Skip supply pins when the checked netlist is `nl`. | approved 2026-12-04 | R1 core |
| Q-DIGITAL-42 | LEF box of consistency check 4 | The LEF box is (-ORIGIN, SIZE-ORIGIN) in the LEF geometry frame (LibreLane always writes `ORIGIN 0 0`). | approved 2026-12-04 | R1 core |
| Q-DIGITAL-43 | magic-compat setting and the block representations | Build block representations with magic-compat ON (Magic's LEF frame) whatever the session setting, so both modes give the same cells (design D5). | approved 2026-12-04 | R1 core |
| Q-DIGITAL-44 | Importing a name that already exists | Refuse the import; `block update` is the path. | approved 2026-12-04 | R1 core |
| Q-DIGITAL-45 | GDS output of a block shown abstract | Refuse the write (`DIGITAL-BLOCK-004`, naming the block and `block representation <b> full`) while such a block is in the written hierarchy. | approved 2026-12-04 | R1 integration |
| Q-DIGITAL-46 | Malformed per-instance block properties | Report it with `DIGITAL-BLOCK-002` and ignore the value. | approved 2026-12-04 | R1 core |
| Q-DIGITAL-47 | Lifetime of the update's undo folder | Keep it until the next update of that block. | approved 2026-12-04 | R1 core |
| Q-DIGITAL-48 | Manufacturing grid source | The current cifoutput style's `gridlimit`, in nanometres (the sky130, gf180 and IHP nanometre styles write it that way), taken as written; 1 nm when absent. | approved 2026-12-04 | R1 place |
| Q-DIGITAL-49 | Supply map default without a same-name net | Treat the pin as mapped to its own name; the check and the PDN output use it; entries equal to the pin name are not stored. | approved 2026-12-04 | R1 place |
| Q-DIGITAL-50 | Halo region | The ring between the placed LEF box (`FIXED_BBOX`) and that box grown by the halo; paint wholly inside the block box is left to DRC with the obstructions; a halo that is not a whole number of internal units rounds up. | approved 2026-12-04 | R1 place |
| Q-DIGITAL-51 | Strap end and width | The strap runs from the pin edge to the user's point and is the larger of the pin width and the LEF route `WIDTH` (left unfilled with magic-compat ON on a 1:1 grid, as Magic leaves it); a point inside the pin is refused with `DIGITAL-PLACE-034`. | approved 2026-12-04 | R1 place |
| Q-DIGITAL-52 | DEF inspection cell naming and PDK lookup | Rename the `DESIGN` statement to `<block>__def` while reading; find the PDK store through the PDK manager (`PDK_ROOT`, else `~/.ciel`, enabled variant equal to the manifest's `pdk.name`). | approved 2026-12-04 | R1 place |
| Q-DIGITAL-53 | Digital menu position and the halo toggle | After Magic's wrapper menus and before the PDK toolkit divider; Show Halo is a check item backed by `::Hefesto(digital_halo)`. | approved 2026-12-04 | R1 shell |
| Q-DIGITAL-54 | Cancelling an import plan | A cancel restores the sheet exactly, including undoing the view correction that started the plan; nothing is committed. | approved 2026-12-04 | R1 shell |
| Q-DIGITAL-55 | Updating a block imported from loose files | Refuse the update with `DIGITAL-BLOCK-014` (no source path is recorded per file); recording one is a later manifest-grammar change. | approved 2026-12-04 | R1 core (fix pass) |
| Q-DIGITAL-56 | Detaching a block whose full representation has subcells | Flatten the subcells' geometry into the one editable copy. | approved 2026-12-04 | R1 core (fix pass) |
| Q-DIGITAL-57 | Which configuration `flow config` and `flow macro` act on | `-design <dir>` (default the current folder) or `-config <file>`; several files need `-config` (`DIGITAL-CONFIG-002`); a missing key is `DIGITAL-CONFIG-057`; Tcl results. | approved 2026-12-05 | R2 CONFIG |
| Q-DIGITAL-58 | Defaults of a new flow design, and a folder that already has a configuration | Folder name, `dir::src/<name>.v`, `clk`, 10 ns, JSON unless `-yaml`; refused with `DIGITAL-CONFIG-058` when a configuration exists; nothing written on a refusal. | approved 2026-12-05 | R2 CONFIG |
| Q-DIGITAL-59 | How `flow config set` reads its value and which catalogue checks it | The word is read by the key's catalogue type (numbers, booleans, Tcl lists, strings); catalogue of `-version`, by default the newest tested version, flow from `meta.flow` or `Classic`. | approved 2026-12-05 | R2 CONFIG |
| Q-DIGITAL-60 | A `MACROS` entry in a configuration that opens read-only | Block import refuses it with `DIGITAL-CONFIG-001` naming the line and the construct. | approved 2026-12-05 | R2 CONFIG |
| Q-DIGITAL-61 | `config.tcl` next to a JSON or YAML configuration | It counts as a configuration: the user picks (`DIGITAL-CONFIG-002`). | approved 2026-12-05 | R2 CONFIG |
| Q-DIGITAL-62 | Resolution of YAML scalars and repeated keys | As LibreLane reads them: PyYAML (YAML 1.1) resolution; a repeated key is read and edited at its last occurrence. | approved 2026-12-05 | R2 CONFIG |
| Q-DIGITAL-63 | Where an edit goes in a YAML file | New keys after the last line of the mapping's last entry; collections in block style, lists of scalars inline; a flow mapping that receives a collection is rewritten in block style. | approved 2026-12-05 | R2 CONFIG |
| Q-DIGITAL-64 | `MACROS` entries written by `flow macro add` | LibreLane orientation names only (`DIGITAL-PLACE-002`); numeric locations (`DIGITAL-CONFIG-003`); same-name entry replaced in place; lexical "inside" test; uncornered timing views under `*`. | approved 2026-12-05 | R2 CONFIG |
| Q-DIGITAL-65 | How scripts, key macros, plug-ins and the agent start a run | Per-invocation approval for script, macro, plug-in and agent process starts; headless refusal `DIGITAL-RUN-007`. | approved 2026-12-05 | R2 RUN |
| Q-DIGITAL-66 | Steps gated off by a false flag in the progress fraction | Gated-off steps count as skipped. | approved 2026-12-05 | R2 RUN |
| Q-DIGITAL-67 | Status of a re-attached run that ended while Hefesto was closed | Status of a detached run from its directory; exit status null. | approved 2026-12-05 | R2 RUN |
| Q-DIGITAL-68 | Warnings in a headless `--flow-run` | Headless warnings printed as `DIGITAL-RUN-012`, not stored. | approved 2026-12-05 | R2 RUN |
| Q-DIGITAL-69 | A requested `-tag` that names an existing run | Suffix rule for requested tags too. | approved 2026-12-05 | R2 RUN |
| Q-DIGITAL-70 | Input limits of the run files not in the spec table | Crafted-input run limits (depth 64, 64 KiB records, 1 MiB hashes file, 8 GiB hashed input, 256 installations, ...). | approved 2026-12-05 | R2 RUN |
| Q-DIGITAL-71 | How scripts confirm `flow delete` and `flow cleanup` | `-yes` or the prompt confirms delete and cleanup. | approved 2026-12-05 | R2 RUN |
| Q-DIGITAL-72 | How `flow config get|set` names a key inside a `pdk::` or `scl::` section | A dot separates the path (`pdk::sky130*.FP_CORE_UTIL`); checked against the last name's type; a missing element is `DIGITAL-CONFIG-057`. | approved 2026-12-05 | R2 integration |
| Q-DIGITAL-73 | Status shown in the run list for a run started outside Hefesto | `lost` until its summary is read; then the status from its folder (Q-DIGITAL-67). | approved 2026-12-05 | R2 integration |
| Q-DIGITAL-74 | Largest age `flow cleanup` takes | 0 to 36,500 days, whole word; larger fails with `DIGITAL-RUN-018`. | approved 2026-12-05 | R2 review fix |
| Q-DIGITAL-77 | LibreLane version of a run without `hefesto-run.json` | `resolved.json` `meta.librelane_version`, else unknown. | approved 2026-12-05 | R2 RESULTS-MIXED |
| Q-DIGITAL-78 | Results limits not in Q-DIGITAL-18 | 256 MiB / depth 64 netgen JSON; depth 64 run JSON; 64 MiB log line counts. | approved 2026-12-05 | R2 RESULTS-MIXED |
| Q-DIGITAL-79 | Form of per-design gates in `digital.json` | `gates` array replacing the defaults. | approved 2026-12-05 | R2 RESULTS-MIXED |
| Q-DIGITAL-80 | Python's NaN, Infinity and -Infinity in `metrics.json` and `state_out.json` | Numbers without a value, text kept, gate not available. | approved 2026-12-05 | R2 RESULTS-MIXED |
| Q-DIGITAL-81 | Step status and run duration without `hefesto-run.json` | From the step's files; duration the sum of runtimes. | approved 2026-12-05 | R2 RESULTS-MIXED |
| Q-DIGITAL-82 | A KLayout report database with a DOCTYPE | Refused, no entity expansion. | approved 2026-12-05 | R2 RESULTS-MIXED |
| Q-DIGITAL-83 | Macro export into a folder that already holds `<cell>/` | Refused with `DIGITAL-EXPORT-005`; atomic write. | approved 2026-12-05 | R2 RESULTS-MIXED |
| Q-DIGITAL-84 | Sign-off evidence with some metrics missing | Per-metric 'not available'. | approved 2026-12-05 | R2 RESULTS-MIXED |
| Q-DIGITAL-85 | Number of per-design gates read from `digital.json` | 10,000; the first kept with `DIGITAL-RESULT-018`. | approved 2026-12-05 | R2 review fix |
| Q-DIGITAL-89 | Which folder the desktop indexes for blocks at startup | The startup's project folder, hash check on the job host. | approved 2026-12-05 | R2 SHELL |
| Q-DIGITAL-90 | Order of the untested-version warning and the consent dialog | Warning, then consent, then start. | approved 2026-12-05 | R2 SHELL |
| Q-DIGITAL-91 | Answers of the close-with-active-run dialog | Keep running, Cancel run, Don't close. | approved 2026-12-05 | R2 SHELL |
| Q-DIGITAL-92 | When configuration edits are written | Staged edits written on Save, all or nothing. | approved 2026-12-05 | R2 SHELL |
| Q-DIGITAL-93 | Import Block commit and the command log | Commit the off-thread plan; echo the command, not logged. | approved 2026-12-05 | R2 SHELL |
| Q-DIGITAL-94 | Unavailable blocks in the Blocks panel | Listed with a warning and their diagnostic. | approved 2026-12-05 | R2 SHELL |
| Q-DIGITAL-97 | How the user enables transistor-level extraction of a block | `block extraction <name> [abstract|transistor]`, manifest written before the record changes. | approved 2026-12-15 | R3 core |
| Q-DIGITAL-98 | Transistor extraction while the abstract representation is shown | Setting `transistor` switches to full in one undo group; abstract shown extracts as an abstract view. | approved 2026-12-15 | R3 core |
| Q-DIGITAL-99 | Diagnostic when transistor extraction is refused without GDS | `DIGITAL-BLOCK-004` raised as an error; manifest unchanged. | approved 2026-12-15 | R3 core |
| Q-DIGITAL-100 | Naming the block when a subcell of a full block is edited | `HEFESTO_BLOCK_OF <block>` on every subcell; H3 names the block. | approved 2026-12-15 | R3 core |
| Q-DIGITAL-101 | Piece size of the attachment hash | 64 KiB pieces from the local disk. | approved 2026-12-15 | R3 core |
| Q-DIGITAL-102 | Where supply maps follow instance renames and deletes, and when stale entries are pruned | Hook H6 in `db::rename_use`/`remove_use` and the `.mag` read; recorded in the parent's undo step; pruned at load. | approved 2026-12-15 | R3 core |
| Q-DIGITAL-103 | Input limits of `fuzz_digital_commands` | 16 lines, 256 bytes per line, 6 digits, no Tcl substitution, `block`/`flow` only. | approved 2026-12-15 | R3 core |
| Q-DIGITAL-105 | Opening the Digital windows from scripts | Each window action is a desktop-only command of the same name. | approved 2026-12-15 | R3 shell |
| Q-DIGITAL-106 | What Reveal file does in the block inspector | Path to the console and the clipboard; no process. | approved 2026-12-15 | R3 shell |
| Q-DIGITAL-107 | Launch warnings on the desktop | Shown in the launch sheet; Run confirms them; other questions declined. | approved 2026-12-15 | R3 shell |
| Q-DIGITAL-108 | Paging a filtered log and follow mode | 200-line pages of matches; follow keeps the last page. | approved 2026-12-15 | R3 shell |
| Q-DIGITAL-109 | Choosing runs and the baseline in the Compare tab | Click to add/remove; first added is the baseline; Changed only. | approved 2026-12-15 | R3 shell |
| Q-DIGITAL-110 | Canvas pick in the Supply panel | Use selection and Use box centre (exact-decimal µm). | approved 2026-12-15 | R3 shell |
| Q-DIGITAL-113 | Tolerance of the live-case metrics comparison | `digital-json:tol=1e-6/1e-9` by value. | approved 2026-12-15 | R3 perflive |
| Q-DIGITAL-114 | Power pins of the DF-MS-09 ldo test macro | Signal pins only; ldo in `IGNORE_DISCONNECTED_MODULES`. | approved 2026-12-15 | R3 perflive |
| Q-DIGITAL-115 | Wire content of the synthetic 200 MiB block | Random overlapping met1/met2 segments, seed 20261215; target reviewed at exit. | approved 2026-12-15 | R3 perflive |
| Q-DIGITAL-116 | How the run-watcher latency is measured | `state_out.json` appearance to the counting `RunWatcher` poll. | approved 2026-12-15 | R3 perflive |
| Q-DIGITAL-117 | gds write instruction gate once a baseline exists | min(Magic's count, baseline + 2 %). | approved 2026-12-15 | R3 perflive |
| Q-DIGITAL-118 | D18 rows named for the M3 Pro, when run on the CI runner | Information on the runner; gated only on an `m3pro` record. | approved 2026-12-15 | R3 perflive |
| Q-DIGITAL-119 | Switching a block back from abstract to full | The full cell contents are held while abstract and restored when the views and subcells are unchanged; otherwise the GDS view is read. | approved 2026-12-18 | R4 perf (D18 gate fix) |
| Q-DIGITAL-120 | Selecting a flow design from a script | `hefesto::digital_flow_designs ?design?` selects the design as a row click does (re-attach and progress view). | approved 2026-12-25 | R4 shell |
| Q-DIGITAL-121 | User preferences in the desktop app | The desktop startup loads the whole user preferences file into the user layer, as hefesto-cli does. | approved 2026-12-25 | R4 shell (defect) |

## Round 1 summary

- **R1 core:** Q-DIGITAL-5, -6, -11, -12, -13, -14, -15, -16, -17 and the block-side limits of -18.
- **R1 place:** Q-DIGITAL-31, -34.
- **R1 golden:** Q-DIGITAL-19, -20, -21, -32; the policy rows Q-DIGITAL-7 and -9 are recorded with no code.
- **R1 shell:** Q-DIGITAL-33.
- **Deferred to R2:** Q-DIGITAL-2, -8, -22, -23, -24, -25, -26, -28, -35, and the configuration and run limits of -18.
- **Deferred to R3:** Q-DIGITAL-3, -4, -10, -27 (its run status lands with R2 RUN), -29, -30.
- **Raised by round 1 (Q-DIGITAL-36 to -54):** behaviours no earlier row covered, approved 2026-12-04 under the standing rule and implemented in round 1 (Q-DIGITAL-36's install offer lands with R2 RUN task 9.2).
- **Raised by the round 1 review fix pass (Q-DIGITAL-55, -56):** approved 2026-12-04 under the standing rule and implemented; Q-DIGITAL-18 gained two block-side input limits (inflated LEF text 1 GiB, GDS references 20,000,000) under the input-limit pre-approval.

## Round 2 summary

- **R2 implements:** Q-DIGITAL-2, -8, -22, -23, -24, -25, -26, -28, -35 and the configuration and run limits of -18 (configuration file 16 MiB, nesting depth 64, 100,000 keys, `DIGITAL-RUN-018`; run JSON files, step directories, runs listed, hashed inputs and login-environment output). CONFIG (tasks.md 8) lands Q-DIGITAL-8, -20's editor side, -28 and the configuration limits; RUN (tasks.md 9) lands Q-DIGITAL-2, -22 to -26, -35, -36's install offer and the run limits.
- **Raised by round 2 CONFIG (Q-DIGITAL-57 to -64):** behaviours no earlier row covered, approved 2026-12-05 under the standing rule and implemented by the CONFIG workstream (codes DIGITAL-CONFIG-057 and -058).
- **Raised by round 2 RUN (Q-DIGITAL-65 to -71):** approved 2026-12-05 under the standing rule (-70 under the input-limit pre-approval) and implemented (code DIGITAL-RUN-012). Q-DIGITAL-72 (dotted key paths in `flow config`) and -73 (run-list status of an outside run) were raised by the integration step and implemented; Q-DIGITAL-74 (cleanup age limit) was raised by the review fix pass under the input-limit pre-approval and implemented; -75 and -76 unused.
- **Raised by round 2 RESULTS-MIXED (Q-DIGITAL-77 to -84):** approved 2026-12-05 under the standing rule (-78 under the input-limit pre-approval) and implemented. Q-DIGITAL-85 (gate count limit) was raised by the review fix pass under the input-limit pre-approval and implemented; -86 to -88 unused.
- **Raised by round 2 SHELL (Q-DIGITAL-89 to -94):** approved 2026-12-05 under the standing rule and implemented in the desktop view models. Q-DIGITAL-95 and -96 unused.
- None of the round-2 rows has a magic-compat branch: the digital flow is a native capability (design D5).

## Round 3 summary

- **DECIDE (2026-12-15).** The user decided on 2026-12-15 that every row of this table and of `docs/decisions/open-questions/DIGITAL.md` still marked proposed is approved with its recommended option. A scan of both files found none: Q-DIGITAL-2 to -94 all read `Status: approved 2026-12-03`, `-04` or `-05` with a `- Resolution:` line (Q-DIGITAL-1 was resolved on 2026-11-07), and no entry is awaiting the user. No status, resolution or spec scenario changed. `python3 scripts/check_milestone_readiness.py --milestone M10` lists no `digital-flow-*` entry (its 17 blocking entries are `router-maze-iroute` and `reliability-*` rows).
- **Reserved numbers for rows round 3 raises** (appended by the round 3 integration, each approved under the user's decision of 2026-12-15 or the standing rule, with its spec scenario): Q-DIGITAL-97 to -104 for the core workstream, Q-DIGITAL-105 to -112 for the shell workstream, Q-DIGITAL-113 to -118 for the perflive workstream (live cases and performance). Numbers a workstream does not use stay unused.
- **Round 3 implements** the open tasks of `openspec/changes/m10-digital-flow/tasks.md` toward the exit list of design D20; the rows above keep their round and workstream.
- **Raised by round 3 (appended at integration, 2026-12-16):** core Q-DIGITAL-97 to -103 (block extraction mode, H6 supply maps, `HEFESTO_BLOCK_OF`, hash piece, fuzz limits), shell Q-DIGITAL-105 to -110 (window commands, Reveal file, launch warnings, log paging, Compare baseline, supply picks), perflive Q-DIGITAL-113 to -118 (live-case tolerance, ldo power pins, bench workload, watcher latency, gds write gate, M3 Pro rows). Each is approved 2026-12-15 with its recommended option (-101 and -103 also under the input-limit pre-approval), implemented, and carried by a spec scenario where it changes behaviour. -104, -111 and -112 are unused. None has a magic-compat branch.
- **Raised by the D18 rep-to-full gate fix (2026-12-18):** Q-DIGITAL-119 (switch back to full restores the held cell instead of re-reading the GDS view), approved under the standing rule with its recommended option, implemented, and carried by the spec scenario "Switching back to full restores the held cell". It changes no gate: `rep-to-full` keeps its target and wall-time statistic.
- **Raised by round 4 (2026-12-25):** Q-DIGITAL-120 (the Flow Designs window command takes an optional design name, so the desktop smoke run reaches the progress view) and Q-DIGITAL-121 (defect: the desktop app did not load the user preferences, so registered installations and consents were forgotten at restart), each approved 2026-12-25 under the user's standing rule of 2026-12-02 (follow the recommendation), implemented and tested. Neither has a magic-compat branch.
