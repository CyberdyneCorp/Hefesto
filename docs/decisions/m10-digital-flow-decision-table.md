# M10 decision table: digital flow

The M10 digital-flow change (`openspec/changes/m10-digital-flow`: `digital-flow-block-import`, `digital-flow-run`, `digital-flow-results`, `digital-flow-mixed-signal`) could not start until every open question its specs cite had a `Resolution:` line. This table lists those questions, the option taken and the round and workstream that implement each one.

| Group | Count |
|---|---|
| Entries cited by the four specs before this plan (Q-DIGITAL-2 to -10; Q-DIGITAL-1 was resolved on 2026-11-07) | 9 |
| New entries raised by this plan (Q-DIGITAL-11 to -35) | 25 |
| Total rows below | 34 |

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

## Round 1 summary

- **R1 core:** Q-DIGITAL-5, -6, -11, -12, -13, -14, -15, -16, -17 and the block-side limits of -18.
- **R1 place:** Q-DIGITAL-31, -34.
- **R1 golden:** Q-DIGITAL-19, -20, -21, -32; the policy rows Q-DIGITAL-7 and -9 are recorded with no code.
- **R1 shell:** Q-DIGITAL-33.
- **Deferred to R2:** Q-DIGITAL-2, -8, -22, -23, -24, -25, -26, -28, -35, and the configuration and run limits of -18.
- **Deferred to R3:** Q-DIGITAL-3, -4, -10, -27 (its run status lands with R2 RUN), -29, -30.
