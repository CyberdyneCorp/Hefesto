# M9 decision table: LVS, simulation and advanced analog simulation

M9 ("LVS, simulation and advanced analog simulation → Desktop Beta", `docs/roadmap.md`) cannot start until every open question its specs cite has a `Resolution:` line. This table lists what still has to be decided:

| Group | Count |
|---|---|
| Entries reported as blocking by `python3 scripts/check_milestone_readiness.py --milestone M9` (13 Q-LVS, 15 Q-SIM, 6 Q-SIMADV) | 34 |
| Entries resolved only in draft or in part: Q-SIM-1 (a draft that waits for D-28) and Q-SIMADV-5 (the open `mm_ok` part) | 2 |
| Audit decisions marked "blocks M9" in `docs/decisions/audit/DECISIONS.md` | 7 (D-22 to D-28) |
| New entries raised by the M9 plan (`openspec/changes/m9-lvs-simulation`): Q-LVS-30 to -36, Q-SIM-20 to -28, Q-SIMADV-13, Q-SCHEM-39 | 18 |
| Planning questions from the design's "Open Questions" | 4 |

**Status: drafted 2026-11-22, approved by the user 2026-11-22.** Every row was approved with its recommended option, with no option changed ("Decisions of 2026-11-22" below). INTEGRATION recorded the answers (m9 tasks 1.1–1.4): each entry now has `Status: approved 2026-11-22` and a `Resolution:` line, D-22 to D-28 have a `Status:` line, and `check_milestone_readiness.py --milestone M9` reports `M9: ready`. The tables below keep the recommendations as drafted; the column "Recommendation" is the approved decision.

**Round 1 status (2026-11-25).** No new user decision this round. Still open, awaiting the user: F1 (ngspice-47 statistical `.param` patch; task 3.3 waits), F2 (patch 0004 approval), Q-SIM-27 (Beta cell drawn in Hefesto), the netgen header provenance re-check at `93dcda14`, the clean-room roster attestation, the outside reviewer for the licensing mapping table (`docs/contributing/cleanroom.md`), and the Q-SIM-22 enforcement gap. None of these is approved.

**Closed in the round-1 fix pass without a user decision:** OI-1 (`lvs-netlist-input` cell lookup now folds brackets as Q-LVS-3's approved Resolution says; the spec text was aligned with the decision and the code). **Raised in round 1, awaiting the user (not decided).** LVS spec team: OI-3 (behavioural rewordings of the `Resolution:` lines of Q-LVS-3, -5, -23, -24; `m9-paraphrase-review.md`). LVSREAD: the Hefesto guard of 65536 `.INCLUDE` reads and 64 x the logical-line limit of include bytes per read (`LVS-READ-025`) as an addition to Q-LVS-36; the include-depth limit counting the top file; the device limit counted per netlist database. SIMENG/SIMPROBE: layout probes use `getnode`'s normal naming, not the positional `@=` names of `getnode fast`; an array element outside the array's range fails with `SIM-PROBE-003`. NGBUILD: the per-file SPDX mapping of KLU, AMD, COLAMD, BTF and SuiteSparse_config (for the outside licensing reviewer) and the task 5.2 route for static OSDI registration (OpenVAF emits linked `.osdi` modules with identical `OSDI_*` symbols).

**Round 2 status (2026-11-26).** The user approved, each with the recommended option: on 2026-11-25 F1 (a), F2 (patch 0004), the Q-SIM-27 layout amendment, the netgen header re-check by the spec team, the Q-SIM-22 enforcement gap, the refusal of a worker count above the pool limit, the exclusion of `d_process`, the per-file SPDX licences of KLU and its SuiteSparse parts, cppduals named in D2, OpenVAF built from source in CI for macOS arm64, and the synced capture-image copy with its CI check; on 2026-11-26, under the user's standing rule for crafted-input resource limits in both modes, the Q-LVS-36 addition `LVS-READ-025` with the include depth counting the top file and the device limit per netlist database. Each is recorded below under "Round 2 decisions" with a `Status:` and a `- Resolution:` line, and in the open-questions entry where one exists (Q-SIM-22, Q-SIM-27 in `SIM.md`; Q-LVS-36 in `LVS.md`). The netgen header re-check found the first and copyright lines of `base/netgen.c` identical at `93dcda14` and at the tag `8df5f0d9`; `check_cleanroom.py` keeps its table. The second spec-team signature of the paraphrase review (task 2.2) is recorded in `m9-paraphrase-review.md`. **Still awaiting the user (not approved):** the clean-room roster attestation and the outside reviewer of the `hefesto-licensing` mapping table (both need the user personally). The six round-1 items that were listed here (probe naming, `SIM-PROBE-003` for an out-of-range array element, static OSDI registration, the OI-3 rewordings, the job log cap, the result budget) were approved on 2026-11-27 ("Round 3 status" below).

**Round 3 status (2026-11-27).** The user approved on 2026-11-27, each with the recommended option, the six round-1 items listed as awaiting in the round 2 status: layout probes use `getnode`'s normal naming (R3-1); an array element outside the array's range fails with `SIM-PROBE-003` (R3-2); static OSDI registration through a generated per-module symbol prefix (R3-3); the OI-3 rewordings of the `Resolution:` lines of Q-LVS-3, -5, -23 and -24 (R3-4, applied in `LVS.md`; OI-3 closed); the 64 MiB in-memory cap of the job log (R3-5, also under the standing rule for crafted-input limits); the 4 GiB desktop result budget until Q-SIM-25 decides it (R3-6). Each is recorded under "Round 3 decisions" with a `Status:` and a `- Resolution:` line, in the open-questions entry where one exists (Q-SIM-2, Q-SIM-16, Q-SIM-24, Q-SIM-25 in `SIM.md`; Q-LVS-3, -5, -23, -24 in `LVS.md`) and as scenarios under existing requirement headings ("Spec changes the recommendations imply", round 3 table). The LVS spec team also wrote into the `lvs-*` specs the choices the implementation team made where the specs were silent (R2 and LVSREAD R1) and that agree with netgen; eleven that differ from netgen, OI-4's `(<flag>)` value among them, are a new item for the user, R3-7 (not approved). R3-7, R3-10 and R3-11 were approved and R3-9 confirmed on 2026-11-28 ("Round 3 follow-up (2026-11-28)" below). **Still awaiting the user (not approved):** needing the user personally, the clean-room roster attestation and the outside reviewer of the `hefesto-licensing` mapping table.

**Verify rows at G0.** Four rows (Q-SIM-8, Q-SIMADV-3, -4, -9) are settled by reference runs that need the patched capture image, which is built only after G0. They are therefore approved at G0 as rules, recorded as conditional `Resolution:` lines ("verify: (a) if the D-22 run shows the later `.param` taking effect, otherwise (b)"), which the readiness check counts as resolved. Task 3.3 later adds each row's `Verified` line with the run id. A result that no branch of the approved rule covers goes back to the user before gate G2-SIM.

**Round 3 follow-up (2026-11-28).** The user approved, each with the recommended option: R3-7 option (A), follow netgen in rows a–k (row a conditional on the capture); R3-10 option (A), specs follow the captures, code aligned in round 4, NG-SET-13 deviation entry for e; R3-11, a second `lvs` is refused on the headless/core path and replaced with confirmation in the GUI; and confirmed R3-9. The spec and code changes are scheduled for M9 round 4. **Still awaiting the user personally (not approved):** the clean-room roster attestation and the outside reviewer of the `hefesto-licensing` mapping table.

## Decisions of 2026-11-22

The user approved the whole table on 2026-11-22, every row with its recommended option and no option changed. INTEGRATION recorded the answers on branch `m9-round0-decide` (m9 tasks 1.1–1.4):

1. **Q-LVS-30 (J-1), option (a).** Two teams (LVS spec team, LVS implementation team); the MODIFIED `hefesto-licensing` requirement "Two-team clean-room process for specs written from GPL source" adds the eight `lvs-*` capabilities, `LVS.md` and the `(netgen ref: ...)` traces; roster rule: a session that read netgen source is on the LVS spec team for the whole milestone and never takes LVSCMD (task 12) or SCHEMSIM 16.3. The requirement text now says "for the whole milestone", with the scenario "netgen reader stays on the spec team for the milestone".
2. **Q-SIM-7, option "pin ngspice-47".** ngspice-47, tag commit `a80f6e3e`, with a Hefesto-written CMake build. Q-SIM-23 (a): roadmap principle 2 names this pin in place of `7aa47164`; `tools/golden/pins.toml` moves in task 3.2.
3. **Q-SIM-20 and Q-SIM-26 (J-2, J-3; D-28 desktop part), option (a).** A replaceable shared `libngspice-hefesto` behind the `hefesto-ngspice-adapter` plugin, loaded only by the sandboxed `hefesto-simd`; legal review before the Desktop Beta; the iPadOS part is decided before M14.
4. **Q-SIM-22, option (a).** The in-process engine exists only in developer builds, through the same adapter plugin.
5. **Q-SIM-24, option (a).** A `layoutName` field in the net name map, with a connectivity fallback for probe resolution.
6. **Q-SIM-27 (J-4), option (a).** The Beta flow: schematic and layout drawn in Hefesto, DRC with the PDK's Magic tech file, a fixed FO4 load, post-layout `tpd` within 30 % of the schematic run.
7. **Q-SIM-8, Q-SIMADV-3, -4, -9: conditional verify rules.** Each `Resolution:` names the option for every outcome of its reference run (design D1). No `Verified` line is added before task 3.3.
8. **Q-SIMADV-13, option (a).** `N = max(1, min(4, physical_cores − 1, ⌊B_total / B_job⌋))`; a user setting can only lower it. Scenarios "Single-core host", "Setting cannot raise the pool" and "Large post-layout deck limits the pool" are in `simulation-engine-embedding` "Multiple simulations and corner parallelism"; `simulation-corners` "Corner jobs on the worker pool" keeps its own "Large post-layout deck limits the pool".
9. **Everything else as written.** The 34 blocking entries, Q-SIM-1, the rest of Q-SIMADV-5, the 18 plan-raised entries (Q-LVS-30 to -36, Q-SIM-20 to -28, Q-SIMADV-13, Q-SCHEM-39), D-22 to D-28 (`docs/decisions/audit/DECISIONS.md`, a `Status:` line each) and design Open Questions 1–4, all (a) (recorded in `design.md` "Open Questions").

Each entry carries `Status: approved 2026-11-22` and a `Resolution:` line ending "Approved by the user 2026-11-22." The four verify rows say "approved 2026-11-22 as a conditional verify rule". `python3 scripts/check_milestone_readiness.py --milestone M9` reports `M9: ready`.

## Method and sources

No netgen or xschem source was read while drafting this table. For netgen, only the licence file and the public reference manual were fetched. The `Evidence:` lines of `LVS.md` cite netgen source; they are repeated only by entry ID and were not followed. Magic's source (read-only, fc5daa9e) was read for the parts of M9 that touch Magic: `getnode` naming, the netlist window and IRSIM bridge (both M12) and the Tcl glue. The ngspice licence and API documentation are public.

Evidence tags:
- **[E]**: the Hefesto entry in `docs/decisions/open-questions/`;
- **[S]**: a Hefesto capability spec;
- **[D]**: a Hefesto decision (`product.md`, `cross-cutting.md`, `audit/DECISIONS.md`, `roadmap.md`);
- **[code]**: Hefesto at origin/main 072f50c8;
- **[magic]**: Magic 8.3.694 at fc5daa9e;
- **[pdk]**: the pinned PDK trees;
- **[web]**: public documentation (netgen reference manual, ngspice `COPYING` and shared-library page).

## Recommendation kinds

The **Kind** column of the tables below is the kind of the recommendation, as X-2 (`docs/decisions/cross-cutting.md`) defines it, with `netgen-compat` (D-2, default ON) in place of `magic-compat` for the LVS entries. It is not the entry's own `- Kind:` line, which classifies the question (bug, ambiguity, doc-mismatch, platform). The two can differ: Q-LVS-36's entry is a `bug` whose recommendation is a `fix`; Q-SIM-23's entry is a `doc-mismatch` whose recommendation is a process choice (`other`).
- **replicate**: do what netgen does, in both modes.
- **compat**: replicate with `netgen-compat` ON, and use the corrected behaviour with it OFF.
- **fix**: corrected behaviour in both modes. This covers tier 1 (crashes, undefined behaviour, invalid output) and cases where netgen's output is unspecified.
- **platform**: a Hefesto platform decision (X-3, X-4).
- **verify**: settled by a reference run in the capture image (X-6), not by preference.
- **other**: a scope, process or schedule decision.

## Round 2 decisions (2026-11-25 and 2026-11-26)

Recorded by the LVS spec team on branch `m9-round2-decide`. Entries with a Q-row are also recorded in that entry.

### F1: statistical `.param` draws in ngspice-47
- Status: approved 2026-11-25 (user decision, recommended option (a))
- Resolution: (a) — the upstream ngspice change that draws a top-level `.param` with `agauss` and the other statistical functions once per circuit load is carried as Hefesto patch `0005-stat-param-once-per-load.patch`, in the engine (`third_party/ngspice/patches/`) and in the capture image's copy; the engine version becomes `47-hefesto2`. SIMREF implements it. `simulation-monte-carlo` "Statistical functions in ngspice (informative)" (scenario "Top-level statistical parameter drawn once per load") and `simulation-engine-embedding` "ngspice build configuration and license hygiene" (scenario "Patch list in the manifest") name patch 0005. Task 3.3 (the D-22 reference runs and the `Verified` lines of Q-SIM-8, Q-SIMADV-3, -4 and -9) is unblocked.

### F2: `setseed` and the `trnoise` pool
- Status: approved 2026-11-25 (user decision)
- Resolution: patch `0004-deterministic-initialisation.patch` is kept: `setseed` refills the `trnoise`/`trrandom` Wallace pool and the `getpid()` seed is removed, in the engine and in the capture image. `simulation-engine-embedding` "Deterministic engine initialisation" no longer says pending and gains scenario "Reused engine repeats trnoise".

### Q-SIM-27 amendment: Beta layout drawn in Hefesto
- Status: approved 2026-11-25 (user decision)
- Resolution: the `beta_inv` layout has its transistors and its diffusion, poly, contacts and metal1 drawn in Hefesto, with no instance of the PDK inverter cell; SIMREF draws the cells under `tests/e2e/beta/<pdk>/`. Recorded in `SIM.md` Q-SIM-27, J-4 below, design D19 "Beta flow inputs" and task 20.2.

### netgen header provenance re-check at `93dcda14`
- Status: approved 2026-11-25 (user decision: done by a spec-team session through a pinned web fetch)
- Resolution: done 2026-11-26 by the LVS spec team: the pinned raw `base/netgen.c` at `93dcda14d36349d0b0ca63168d3cbbab20fe2ece` opens with the same first line and copyright line as at the tag 1.5.327 (`8df5f0d9`). The header table of `scripts/check_cleanroom.py` is unchanged; its comment records the re-check and a fixture test covers the header as at the spec pin (task 2.3).

### Q-SIM-22 enforcement gap
- Status: approved 2026-11-25 (user decision)
- Resolution: the gap of `check_engine_boundary.py` recorded under task 4.3 is accepted until SIMD task 5.4's release-configuration leg runs the check without `--developer-build` (`SIM.md` Q-SIM-22).

### Worker count above the pool limit
- Status: approved 2026-11-25 (user decision)
- Resolution: a worker-count setting above the host's pool maximum is refused with `SIM-ENGINE-033` (already implemented); `simulation-engine-embedding` scenario "Setting cannot raise the pool" names the code.

### NGBUILD licence and build items
- Status: approved 2026-11-25 (user decision)
- Resolution: the XSPICE `d_process` code model is excluded (`pin.json`, the manifest, the spec's feature table and `THIRD_PARTY_NOTICES.md` already say so); KLU, AMD, COLAMD, BTF and SuiteSparse_config carry an SPDX licence per file in the manifest (`file_licenses`; `simulation-engine-embedding` scenario "Per-file licenses of the SuiteSparse parts"), and the outside licensing reviewer is still to be named by the user; design D2 names cppduals (MPL-2.0) (checked: present); OpenVAF is built from source in CI for macOS arm64 (`ngspice.yml` job `openvaf`); the synced capture-image copy (`tools/golden/container/ngspice/`, kept in step by `third_party/ngspice/tools/sync_image_copy.py`) stays, with its CI check.

### Q-LVS-36 addition: `LVS-READ-025`, include depth, device count
- Status: approved 2026-11-26 (raised by LVSREAD in round 1; approved under the user's standing rule for crafted-input resource limits in both modes, with the recommended values)
- Resolution: a read stops with `LVS-READ-025` after 65,536 `.INCLUDE` reads and after 64 × the logical-line limit of included bytes; the include depth counts the top file; the device limit is counted per netlist database. `lvs-netlist-input` "Input limits" (heading unchanged) gains scenarios "Include depth counts the top file", "Include count cap", "Include byte cap" and "Device limit counts the whole database"; the LVS implementation workstream writes the tests against heading "Input limits" (`LVS.md` Q-LVS-36).

## Round 3 decisions (2026-11-27)

Recorded by the LVS spec team on branch `m9-round3-decide`. The user approved each item on 2026-11-27 with the recommended option. Entries with a Q-row are also recorded in that entry. Spec scenarios are added under existing requirement headings only (no heading added or renamed), so the code workstreams tag their tests to those headings.

### R3-1: layout probes use `getnode`'s normal naming
- Status: approved 2026-11-27 (user decision, recommended option; raised by SIMENG/SIMPROBE in round 1)
- Resolution: a layout probe names the selected node as plain `getnode` does (`irsim-interface` "Hierarchical node names": the region's preferred label, else the extractor's generated name), never with the positional `@=g<x>,<y>`, `@=s<x>,<y>` or `@=d<x>,<y>` names of `getnode fast` ("Fast node names"); a label whose text starts with `@=` is still a label and still wins by rule 1 of "Node name preference order". Same in both `magic-compat` modes (the probe is Hefesto-only). Already implemented (`sim::node_name`, R1). `simulation-ui-and-crossprobe` "Probing a layout net" gains scenario "Probe uses the normal node name", and its scenario "Netlist name differs from the node name" now names the unlabelled node by its generated name instead of an `@=` name; `irsim-interface` "Hierarchical node names" gains a note (`SIM.md` Q-SIM-24).

### R3-2: array element outside the array gives `SIM-PROBE-003`
- Status: approved 2026-11-27 (user decision, recommended option; raised by SIMENG/SIMPROBE in round 1)
- Resolution: when a probe's use path names an array element outside the array's index range (for example `u[5]` of an array `u[0:3]`), the probe fails with `SIM-PROBE-003` `no instance <element> in cell <cell>`, as for any other use-path element that does not exist, in both `magic-compat` modes; no element is clamped or wrapped. `simulation-ui-and-crossprobe` "Probing a layout net" gains scenario "Array element outside the array" (`SIM.md` Q-SIM-24).

### R3-3: static OSDI registration through a generated per-module symbol prefix
- Status: approved 2026-11-27 (user decision, recommended option; raised by NGBUILD in round 1, task 5.2)
- Resolution: each OpenVAF-compiled module's `OSDI_DESCRIPTORS`, `OSDI_NUM_DESCRIPTORS`, `OSDI_VERSION_MAJOR`, `OSDI_VERSION_MINOR` and `OSDI_DESCRIPTOR_SIZE` symbols are renamed at build time with a prefix generated from the module name (for example `hefesto_osdi_psp103_`), and the module is registered in the static table of patch `0001-static-osdi-registry.patch` under its basename; no `.osdi` file is loaded at run time for a built-in module. NGBUILD implements it in task 5.2 (the route: OpenVAF's object output or the linked module's symbols renamed by the build, whichever the pinned OpenVAF allows). Implemented in round 3 (branch `m9-round3-sim`, task 5.2 ticked): `third_party/ngspice/tools/osdi_static.py` renames each module's exports to `hefesto_osdi_<module>_<name>` with `llvm-objcopy --redefine-sym` and generates the static table; ngspice.yml run 46044749511 green. `simulation-engine-embedding` "OSDI compact models" gains scenario "Statically registered modules with per-module symbol prefixes" (`SIM.md` Q-SIM-2).

### R3-4: OI-3 rewordings of the `Resolution:` lines of Q-LVS-3, -5, -23, -24
- Status: approved 2026-11-27 (user decision; proposed by the first paraphrase review, OI-3, after the second spec-team signature)
- Resolution: the four `Resolution:` lines are replaced by the behavioural wordings proposed in `m9-paraphrase-review.md` OI-3, with the same meaning and the same decided behaviour (Q-LVS-3, -5, -23 fix in both modes; Q-LVS-24 compat). The original decision date stays on each line. OI-3 is closed in `m9-paraphrase-review.md`. The other OI-3 candidates (Q-LVS-16, -22, -25) were not part of the proposal and keep their lines.

### R3-5: job log in-memory cap of 64 MiB
- Status: approved 2026-11-27 (user decision, recommended option; under the standing rule for crafted-input resource limits in both modes)
- Resolution: a job keeps at most 64 MiB of log text in memory; the cap is a setting that can be lowered, never raised past twice the default (design D18); a line that would pass the cap is not kept and is counted, and the job records the number of dropped lines; the first `Error` line still fails the job and appears in its diagnostic even when it is dropped from the log. The cap and the count are implemented (`kMaxJobLogBytes`, `JobRecord::log_dropped`, `first_error`, R1 fix pass); making the cap a lowerable setting is left to SIMENG (open item of this round). Implemented in round 3 (branch `m9-round3-sim`): `JobManagerOptions::max_log_bytes`, refused at zero or above twice the default with `SIM-ENGINE-039`. `simulation-analyses-and-results` "Job lifecycle" gains scenario "Job log capped in memory"; design D18's cap table gains the row.

### R3-6: result budget 4 GiB until Q-SIM-25 decides it
- Status: approved 2026-11-27 (user decision, recommended option)
- Resolution: the default result memory budget per job stays 4 GiB on Linux and macOS (512 MiB on iPadOS, unchanged) until a later Q-SIM-25 decision changes it; `worker::Limits::max_result_bytes` and `kDesktopResultBudget` keep 4 GiB. `simulation-analyses-and-results` "Saved vectors and memory budget" gains scenario "Default result budget"; `SIM.md` Q-SIM-25 and Q-SIM-16 note the interim value. Fix pass: the iPadOS half is implemented as `kIpadResultBudget` (512 MiB); `JobManagerOptions::result_budget` defaults to the platform's value (`kPlatformResultBudget`, chosen with `TARGET_OS_IOS`) and its 2x ceiling follows it.

### R3-7: LVS implementation choices that differ from netgen (new, for the user)
- Status: approved 2026-11-28 (user decision, recommended option)
- Resolution: option (A) in every row: the LVS spec team writes netgen's behaviour for rows a–k into the `lvs-*` specs and the implementation team changes the code in round 4; the NG-ALG, NG-RED, NG-PROP and NG-READ captures of task 3.8 pin the texts. For row a, Hefesto's choice is kept and the difference documented only if the capture shows the repeated check duplicating report lines. Row d supersedes the 1/2 values of the R2 as-landed note and closes OI-4 once the NG-PROP capture fixes the no-connect value. Approved by the user 2026-11-28.
- Question: while writing the implementation team's choices where the `lvs-*` specs were silent (design "As landed (LVSALG, LVSRED, LVSPROP; M9 R2)", and the LVSREAD round-1 choices of task 6.2) into the specs, the spec team checked each against netgen 1.5.327 at the spec pin `93dcda14` (pinned raw web fetches of `base/netcmp.c`, `base/netgen.c`, `base/flatten.c` and `base/spice.c`; nothing saved to disk). The rows below differ from what netgen does. Each touches a requirement whose compatibility is `exact`. No code was changed and no spec text was written for them; the specs say "not yet specified" where they would have to choose.

| Row | Requirement | Hefesto (as landed) | netgen at `93dcda14` |
|---|---|---|---|
| a | `lvs-comparison-algorithm` "Match verification" | a device pair that failed its property check is not checked again on a later verification | only a pair that passed is skipped; a failed pair is checked again at each verification |
| b | `lvs-device-reduction` "Parallel combination" item 4 (OI-2) | a parallel merge leaves the series-group markers (`_tag`) unchanged | a parallel merge adds group-open and group-close markers to the records when series markers are present |
| c | `lvs-device-reduction` "Series combination" | a device without property records contributes `{M = 1}` to a series merge | such a device contributes a record that holds only the series marker |
| d | `lvs-property-matching` "When properties are checked" (OI-4) | `(<flag>)` prints `1` for no connects and `2` for tied together | it prints `0` for tied together and a non-zero value for no connects (which value is to be fixed by the NG-PROP capture of task 3.8) |
| e | `lvs-property-matching` "Series/parallel network reconciliation", "Retry" (network dump) | one line per record, ` key=value` pairs | a header line naming the circuit and instance followed by `network:`, then each record's series marker alone on a line and each property on its own line, indented two spaces, as `<key> = <value>` |
| f | `lvs-property-matching` "Value types and promotion" (type mismatch line) | ` <key> (property type mismatch)` | ` <key> circuit1: <a>   <b>  (property type mismatch)`, each value printed as its type prints it |
| g | `lvs-property-matching` sort rule | records ordered by exact values; values equal within tolerance but not exactly are ordered by the primary value | within tolerance, records are ordered by the secondary key of the spec's sort table (as the spec already says) |
| h | `lvs-device-reduction` "Zero-valued device removal" | both nets ports: pin 0's net survives; a current source merges its nets like a resistor | both ports: the port that comes first in the cell's port order survives; a zero-valued current source is treated as open (its nets are not merged) |
| i | `lvs-netlist-input` "SPICE primitive device cards" | `V`, `I`, `E` without a model use `v`, `i`, `e` | they use `vsrc`, `isrc` and `vcvs`, and a model token on these cards is ignored |
| j | `lvs-netlist-input` "SPICE primitive device cards" | `<kind>` in `has wrong number of ports for a <kind>.` is the device class name | a fixed word per card: `MOSFET`, `BJT`, `capacitor`, `resistor`, `diode`, `inductor`, `transmission line`, `voltage source`, `current source`, `controlled voltage source` |
| k | `lvs-netlist-input` "Globals, includes and parameters" | `Cannot open include file '<f>'.` | `Error in SPICE file include: No file <f>` (reading continues in both) |

- Options: (A) replicate netgen in every row (the specs are `exact`; the LVS implementation team changes the code in round 4, from spec text the spec team writes, and the NG-ALG, NG-RED, NG-PROP and NG-READ captures of task 3.8 pin the texts); (B) keep Hefesto's choices and mark each row `netgen-compat`-OFF behaviour, with netgen's behaviour for ON; (C) row by row.
- Recommendation: (A) for rows b–f and h–k (output and reduction results that golden cases compare byte for byte); for row a, (A) as well, unless the capture shows the repeated check duplicating report lines, in which case keep Hefesto's choice and document the difference; for row g, (A): the spec's sort table already states it, and Q-LVS-8 asked only for a consistent order. Row d supersedes the 1/2 values of the R2 as-landed note; OI-4 stays open until the user decides.
- Confirmed and written into the specs this round (no difference found, or no netgen evidence against): `Circuit <c> contains no ...` names the cell; `Netlists do not match.` only for `verify only` and `verify properties`; `restart` forgets property results (netgen's behaviour was not established from the fetched text; written as Hefesto's choice); a port's net is never a no-connect in parallel reduction; a fold keeps `M` (or `S`) on a record with no additive value; records collapse when every unfolded value matches within tolerance; zero-valued removal keeps the port net when one terminal is a port, else pin 0's net; `L`/`T` default models `l`/`t`; a call's extra connections are ignored and missing ones left unconnected; a missing include does not stop the read; warnings and the 100-warning cap counted per file. The Verilog placeholder redefined in SPICE is already specified ("SPICE subcircuit definitions"); `CORE-NOTIMPL-009` there is the interim state until task 6.3.
- Spec text (round 4, branch `m9-round4-decide`, 2026-11-28): rows a–k written as netgen's behaviour; see "Round 4 spec changes (2026-11-28)" at the end of this file. Row a: the NG-ALG and NG-PROP captures show no duplicated report lines (netgen's checks during verification print nothing; NG-PROP-01 prints its property error once after several verifications), so netgen's behaviour is written: a failed pair is checked again at each verification. Row d: `(0)` with `tied together` and `(1)` with `no connects`, from netgen's no-connect flag value at the spec pin; no committed capture prints the line yet, so a later NG-PROP case should confirm it (OI-4 closed for the spec text). Rows b and c also brought netgen's balancing `)` marker of a series merge and the rule that a series merge marks only the second device's first record into "Series combination", because the markers of row b need them.

### R3-8: crafted-input limits of round 3 (standing rule)
- Status: approved 2026-11-27 (user's standing rule of 2026-11-25: new crafted-input resource limits in both modes are approved with the recommended value; recorded by INTEGRATION of round 3)
- Resolution: all in both `netgen-compat`/`magic-compat` modes, each a setting that can be lowered and never raised past twice the default (D18) unless marked fixed:
  - LVS setup evaluation: step budget 50 million Tcl commands and wall-time backstop 60 s per evaluation (`SetupContext::step_budget`, `time_budget`; `LVS-SETUP-004`; a bad setting `LVS-SETUP-008`). The time backstop exists because Tcl counts only invoked commands, so `while {1} {}` never reaches a step budget.
  - LVS setup file size: 16 MiB, fixed (`LVS-SETUP-007`).
  - Report column widths of `format`: 1 to 4096 (`LVS-REPORT-001`; the Q-LVS-16 implementation, widths at or below zero rejected per its `Resolution:`).
  - `lvs -noflatten`: at most 65 536 entries of at most 4096 bytes each, fixed (`LVS-CMD-010`). `flatten` during setup reuses the 50-million device limit (Q-LVS-36).
  - Simulation run sets: the level count of one sweep or DOE block is refused before allocation once it passes the 100 000-point limit (`SIM-RUNSET-001`; the crafted case was a `lin` step of 1e-300); the run-set point and Monte Carlo sample limits (100 000) are settings refused at zero or above twice the default (`SIM-RUNSET-015`).
  - Job log cap and result budget settings (R3-5, R3-6): refused at zero or above twice the default (`SIM-ENGINE-039`).
  - Fix pass (review of PR #140): flattening during the `lvs` flow (unmatched subcells, pre-match, mismatched pairs) stops when one cell would hold more than 50 million device instances (`LVS-HIER-006`, input error; `RunOptions::device_limit`, lowerable only), reusing the Q-LVS-36 device limit; a netlist whose subcircuits each hold two instances of the next would otherwise reach 2^depth devices. The setup `flatten <class>` form stops at the same limit, as `flatten` of a cell's contents already did. The `-noflatten` file is read at most 65 536 × 4097 bytes and its entry limit is checked line by line.

### R3-9: netgen behaviours no Q-row covers, implemented under the standing rule (round 3)
- Status: confirmed by the user 2026-11-28 (implemented 2026-11-27 under the standing rule)
- Resolution: all three stay as implemented: no crash where netgen segfaults (both modes); a missing setup file ends `lvs` with `LVS-SETUP-002` (headless status 2), `LVS-CMD-009` retired; all mismatch fragments of a pair form one class until LVSALG exposes its partition. Confirmed by the user 2026-11-28.
- netgen 1.5.327 exits with signal 11 (exit 139) on the `ignore` commands of NG-SET-10 and on a stray `.ends` before any definition (the first NG-READ-04 input). Hefesto never crashes there, in both modes (crash fixes apply in both modes). NG-SET-10 stays capture-blocked.
- `lvs` with a setup file that does not exist: `lvs-setup-file` "Setup file evaluation" says it ends the command (`Error:  Setup file <f> does not exist.`). LVSCMD had made it a warning (`LVS-CMD-009`) with default settings; INTEGRATION follows the spec (`LVS-SETUP-002`, headless status 2) and retires `LVS-CMD-009`. A name containing `nosetup` continues without a setup.
- A non-equivalent pair logs the net and device mismatch reports, then `Netlists do not match.`; until LVSALG exposes its class partition all mismatch fragments of a pair form one class (only the grouping can differ from netgen in canonical comparison).
- Spec text (round 4, 2026-11-28): scenarios "Stray .ENDS before any definition" (`lvs-netlist-input`) and "ignore commands do not crash" (`lvs-setup-file`); the missing setup file and `LVS-SETUP-002` sentence in `lvs-setup-file` "Setup file evaluation"; the interim grouping paragraphs in `lvs-reports` "Net mismatch report" and "Device mismatch report".

### R3-10: setup and reader texts where the CI captures differ from the spec (new, for the user)
- Status: approved 2026-11-28 (user decision, recommended option)
- Resolution: option (A): the LVS spec team amends the specs to the captured behaviour for a–d, f and g, and the implementation team aligns the code in round 4 for g; for e the Q-LVS-16 `Resolution:` stays (widths at or below zero rejected) and an NG-SET-13 deviation entry records the difference from netgen. Approved by the user 2026-11-28.
- Question: the NG-SET and NG-PDK captures (black-box netgen output, allowed to the implementation team) show behaviour the `lvs-*` specs state differently:
  - a. Cell reference syntax: `{cell fnum}` and `{fnum cell}` fail with `No such cell or bad file number!` (spec: `No such cellname!` / `No such file number!`). Hefesto follows the capture.
  - b. `equate classes` failure is a Tcl error with result 0 after the printed message. Hefesto follows the capture.
  - c. `property` options match by unique prefix, and a non-option third word adds the property while leaving the bad-option message as the result (NG-SET-06); tolerance lists print doubles for string types. Hefesto follows the capture.
  - d. `Unable to permute ...` and the `nosetup` note go to stderr. Hefesto follows the capture.
  - e. Q-LVS-16: the `Resolution:` (fix, reject widths at or below zero) contradicts the spec text and the capture (NG-SET-13: netgen applies `0 0`). Hefesto follows the `Resolution:`, so NG-SET-13 needs a decision deviation entry.
  - f. `global top VDD*` returned empty and changed nothing in NG-SET-12 (spec: returns the count).
  - g. LVSREAD: netgen's placeholder for an undefined subcircuit call takes the call's parameters as properties (no `No property w/l` messages in NG-PDK-01) and `model` reports its class as `subcircuit` (NG-SET-11); Hefesto's placeholder has only `M` and class `module`. netgen's `M`-card model lists `W L M` (NG-SET-03, -05) and the `R`-card `r` model only `{value double 0.01}`; Hefesto has `L W M` and `value` plus `M`.
- Options: (A) the LVS spec team amends the specs to the captured behaviour (a-d, f, g) and the implementation team aligns the code in round 4 (g); for e, keep the `Resolution:` and add the NG-SET-13 deviation entry; (B) keep the spec texts and change the code back.
- Recommendation: (A); the captures are netgen's observable behaviour and the specs are `exact`.
- Spec text (round 4, 2026-11-28): a, b, c, d, f in `lvs-setup-file`; g in `lvs-netlist-input` and `lvs-setup-file` "model command"; e as a deviation note in `lvs-setup-file` "Query and output commands available to setup files" and the Q-LVS-16 amendment in `LVS.md`. The captures also show that the built-in primitive capacitor `c` has the same single property `{value double 0.01}` as `r` (NG-READ-06, NG-SET-05); the spec was silent and now says so with g. Item f is explained by netgen's start-up warnings: outside the `netgen` namespace, unqualified `global` (and `format`) are Tcl's own commands.

### R3-11: a second `lvs` while one is running (review finding 5 of PR #140)
- Status: approved 2026-11-28 (user decision, recommended option)
- Question: `lvs-command` "Execution model" says a second `lvs` started while one runs is queued, or replaces the running one after confirmation; the code refuses it with `LVS-CMD-008` (tasks.md 12.1 records the gap).
- Resolution: the LVS spec team amends "Execution model": the headless and core path refuses a second run with `LVS-CMD-008`; the GUI offers replace-with-confirmation through the non-blocking entry SHELL still has to add (open item O2 of round 3). Approved by the user 2026-11-28.
- Spec text (round 4, 2026-11-28): `lvs-command` "Execution model" (scenarios "Second lvs refused headless", "GUI replaces the run after confirmation", "GUI keeps the run when declined") and "LVS status chip" (a layout edit sets `LVS stale` whatever the result; a refused second `lvs` leaves the chip; scenario "Edit after a mismatch, then a new run"); amendment of Q-LVS-34 in `LVS.md`.

### Still awaiting the user personally (not approved)
- The clean-room roster attestation (`docs/contributing/cleanroom.md` "LVS roster").
- The outside reviewer of the `hefesto-licensing` mapping table (`docs/contributing/cleanroom.md`), which also covers the per-file SPDX mapping of the SuiteSparse parts.

## Judgement items

Six items need the user's decision on product, legal, schedule or process grounds. Each lists the recommended option.

- **J-1 (Q-LVS-30), how the LVS clean room is applied.** The approved `hefesto-licensing` requirement "Two-team clean-room process for specs written from GPL source" already covers specs written from GPL source, which the `lvs-*` specs were, so a single team is not an option. (a) Apply it as M8 did: separate spec and implementation teams, a MODIFIED delta that adds the eight `lvs-*` capabilities, `LVS.md` and `netgen ref:` traces to the requirement, a roster rule that keeps netgen readers off LVSCMD and SCHEMSIM 16.3, a paraphrase review, `check_cleanroom.py` extended, Hefesto-authored golden inputs, and the counsel review joined to the Desktop 1.0 item. (b) would rewrite the specs from the public manual and black-box runs only.
- **J-2 (Q-SIM-20, Q-SIM-22, D-28 desktop part), the ngspice licence boundary on desktop.** (a) Build a shared `libngspice-hefesto` behind a separate adapter plugin, `hefesto-ngspice-adapter`, that in release builds only the worker executable `hefesto-simd` loads (a developer build may load it in the editor for debugging). The editor, the CLI and the core never link ngspice, and a CI check enforces this. On macOS `hefesto-simd` alone disables library validation, so that users can actually replace the library, and it runs sandboxed. The intended LGPL position (a replaceable library in a separate process, no relink kit) goes through D-28's legal review before the Desktop Beta; the review can change the link type without touching the editor.
- **J-3 (Q-SIM-26), when each linking question is settled.** D-28 is about the iPadOS app and already says "must be settled before M14", as the roadmap does; there is no conflict. (a) Decide the new desktop question (J-2) in R0 and review it before the Desktop Beta, and keep D-28's iPadOS choice before M14 after the same review. The roadmap and D-28 gain a sentence naming the desktop part.
- **J-4 (Q-SIM-27), the Desktop Beta sign-off.** (a) A beta flow for each of the three PDKs on Linux x86_64 and macOS arm64:
  - an inverter schematic `beta_inv.sch` drawn in Hefesto and simulated in a shared testbench with a fixed FO4 load;
  - a layout cell `beta_inv` drawn in Hefesto, transistors, diffusion, poly, contacts and metal1 included, with no instance of the library inverter (amended 2026-11-25; first drafted as "around the library inverter"), clean under Hefesto's DRC with the PDK's Magic tech file (KLayout sign-off is not part of Beta), written to GDS;
  - extraction;
  - an LVS match against `beta_inv.sch`;
  - post-layout `rc` simulation of `beta_inv` in the same testbench, with `tpd` within 30 % of the schematic run.
  
  Each flow is an end-to-end CI case, followed by the user's sign-off with real input, as for Desktop Alpha.
- **J-5 (design Open Question 1), how spec changes are recorded.** (a) As spec deltas in the change, synced to the living specs once G0 passes. M7 and M8 edited the living specs after approval instead. Deltas let the recommendations be reviewed before anything is approved.
- **J-6 (design Open Question 2), when M9 starts.** (a) R0 and R1 (decisions, clean room, data sets, capture, engine build, scaffold, worker service) start when the plan is approved. R2–R3 (the LVS core and the simulation engine on SPICE and deck inputs) start in parallel with M7 and M8 implementation. R4 (the layout and schematic sources, cross-probing, schematic integration) starts after M7 and M8 exit.

## Decision table: the blocking entries

### LVS

| ID | Question | Kind | Recommendation | Evidence |
|---|---|---|---|---|
| Q-LVS-1 | Legacy `.ext` reader drops modern device records | **other** | Keep `readnet ext` for scripts and replicate its gap. Offer no GUI entry. LVS layout input always goes through the internal `ext2spice lvs` path. | [E]; [S] `lvs-command` |
| Q-LVS-2 | Report order inherits netgen hash and partition order | **fix** | Use a deterministic order. The comparator treats the hash-order sections as sets (X-1). | [E]; [S] `lvs-reports` "Canonical golden comparison" |
| Q-LVS-4 | Hash collisions and pseudo-random labels | **fix** | Use a seeded deterministic generator, plus a structural-signature check that splits colliding classes. | [E] |
| Q-LVS-6 | `property add` single-word and `{key tol}` parsing | **replicate** + tier-1 fix | Copy the single-word rule. A tolerance that is not a number raises an error in both modes (it is uninitialised in netgen). | [E] |
| Q-LVS-10 | Property comparison failure reported as a property error | **replicate** | Keep netgen's codes. Hefesto's structured result also carries the detail `property-check-failed`. | [E] |
| Q-LVS-11 | Pre-match flattening heuristic | **replicate** (behavioural) | Match netgen's behaviour, validated by NG-HIER. Record any divergence as a new entry. | [E] |
| Q-LVS-13 | JSON file naming and escaping | **fix** | Use full JSON escaping and valid empty lists. Keep netgen's naming when the name has an extension, and append `.json` otherwise. | [E] |
| Q-LVS-14 | `.include` home-directory expansion | **platform** | On iPadOS, `~` maps to the user's Hefesto documents root and `~user` is rejected. Desktop keeps netgen's behaviour. | [E]; [D] X-4 |
| Q-LVS-17 | Pin-match results −1 and −2 are never produced | **replicate** | Document them as dead in `lvs-hierarchy`. | [E] |
| Q-LVS-19 | List and JSON values for value-type and expression properties | **fix** | Write the numeric value, or `(unresolved expression)`. Only structured output changes. | [E] |
| Q-LVS-21 | Extra `.` line after a unique match | **replicate** | Keep the exact format. | [E] |
| Q-LVS-26 | No-connect pins merged as one net for parallel detection | **replicate** | This is intended behaviour, and `property parallel connected` turns it off. | [E] |
| Q-LVS-29 | `equate classes -unique` uses a random suffix | **fix** | Use a deterministic unique identity from the seeded generator of Q-LVS-4. | [E] |

### Simulation engine

| ID | Question | Kind | Recommendation | Evidence |
|---|---|---|---|---|
| Q-SIM-1 | LGPL components linked into the iPadOS app | **platform** | Confirm the draft through J-3. The iPad answer comes from D-28 before M14. The GPL `table` code models are excluded in every case. | [E]; [D] D-28 |
| Q-SIM-3 | XSPICE code models without `dlopen` | **platform** | (a) A Hefesto patch links the `.cm` sources statically and registers them at `ngSpice_Init`, on every platform. Verify that no supported PDK model needs `table.cm`. | [E] |
| Q-SIM-4 | Crash containment on iPadOS | **platform** | (a) In-process, with a mandatory autosave before each run (M14). A remote engine can come later. | [E] |
| Q-SIM-5 | One instance per process; parallelism | **platform** | (a) Worker processes on desktop and serial runs on iPadOS. The pool size follows Q-SIMADV-13. | [E] |
| Q-SIM-6 | ngspice lowercases names | **fix** (as specified) | Rename on collision to `<name>__c<k>`. Confirm vector naming with SIM-NET-03 and SIM-UI-04. | [E] |
| Q-SIM-7 | ngspice version pin and the CMake build | **other** | Pin ngspice-47 with Hefesto's own CMake wrapper. Checked 2026-11-22: the ngspice-47 tag (`a80f6e3e`) has no `cmake/` directory or top-level `CMakeLists.txt`, and no later release exists, so the choice is not conditional. Move to the first release that ships the upstream CMake build when one exists. Carry the Hefesto patches and offer them upstream. The golden pin (`7aa47164`) and roadmap principle 2 move to the same release (Q-SIM-23), and the SIM spec team re-checks every `(ngspice ref: ...)` trace against it (task 1.4). | [E]; [code] `tools/golden/pins.toml:46-52`; [web] ngspice git tag `ngspice-47` |
| Q-SIM-8 | PDK model descriptors need verification | **verify** | Approve at G0 as a rule: the descriptors are the ones the entry lists, each confirmed or corrected by the D-26 run against the pinned PDK sets (including the sg13g2 HBT, RES and CAP sections); sky130 sets `ng_nomodcheck` only if the run without it fails on `combined`. `Verified` line at G2-SIM. | [E]; [D] D-26 |
| Q-SIM-9 | `.control` sections and the `shell` command | **platform** | Keep the spec's behaviour: strip `.control` by default and block dangerous commands. The iPad subset (`let`, `meas`, `print`, `alter`) is reviewed against App Store guideline 2.5.2 in M14. | [E] |
| Q-SIM-10 | Cross-platform numeric reproducibility | **platform** | Build with `-ffp-contract=off` everywhere and keep tolerance-based golden comparison. Re-tune the tolerances with SIM-XP. | [E] |
| Q-SIM-11 | Recovery after an ngspice error | **platform** | Always replace the worker after any fault on desktop. On iPadOS, use `ngSpice_Reset` with fuzz tests (D-25). | [E]; [D] D-25 |
| Q-SIM-12 | OpenMP on Apple platforms | **platform** | Off on iPadOS. Measure on macOS before bundling libomp. Off on every platform in M9. | [E] |
| Q-SIM-14 | Progress tracks only two thread identities | **other** (as specified) | Combine the status strings with the streamed time point. Check the third run with SIM-RUN-03. | [E] |
| Q-SIM-15 | Callback threads and print latency | **other** (as specified) | Keep the default `low_latency` build. Handlers copy their data and never block. | [E] |
| Q-SIM-16 | Default result memory budgets | **platform** | Keep 512 MiB on iPadOS and 4 GiB on desktop. Revisit them after the `sim-bench` profiles. | [E]; [S] `hefesto-performance` |
| Q-SIM-17 | Raw header fields are not reproducible | **fix** | Golden comparisons ignore `Date:` and `Command:`. Data is always little-endian. | [E] |
| Q-SIM-19 | Background execution on iPadOS | **platform** | Pause and resume as specified, with an in-app notice (M14). | [E] |

### Advanced analog simulation

| ID | Question | Kind | Recommendation | Evidence |
|---|---|---|---|---|
| Q-SIMADV-3 | sky130 Monte Carlo switches | **verify** | Approve at G0 as a rule: (a) if the D-22 run shows a later `.param MC_MM_SWITCH=1` taking effect, otherwise (b), a Hefesto-side section. Do not expose the variation-scaling factors in M9. `Verified` line at G2-SIM. | [E]; [D] D-22 |
| Q-SIMADV-4 | gf180mcu statistical switches and defaults | **verify** | Approve at G0 as a rule: explicit `.param` overrides if D-22 shows that the later definition wins, otherwise a Hefesto-side section as in Q-SIMADV-3 (b); `ngbehavior` per D-27. Report the comment mismatch upstream. `Verified` line at G2-SIM. | [E]; [D] D-22, D-27 |
| Q-SIMADV-5 (rest) | `mm_ok=1` for extracted sg13g2 devices | **fix** | (a) Simulation preparation adds `mm_ok=1` when the Monte Carlo mode includes mismatch, inside the deck only (D-23). `ext2spice` output does not change. | [E]; [D] D-23 |
| Q-SIMADV-8 | Monte Carlo around non-typical corners | **other** | (a) Reject `process` and `both` at non-typical corners unless the descriptor names a statistical counterpart. Evaluate (b) with the PDK maintainers later. | [E] |
| Q-SIMADV-9 | Overriding parameters in point decks | **verify** | Approve at G0 as a rule: if the D-22 run shows that the last definition wins, append override lines after the last model line (b); otherwise change only top-level text and report "cannot sweep" (a). `Verified` line at G2-SIM. | [E]; [D] D-22 |
| Q-SIMADV-10 | Hefesto measurements against ngspice `.meas` | **other** | (a) Hefesto's value is authoritative. (b) Debug builds also capture ngspice's value and warn on a difference (SIMADV-MEAS-04). | [E] |
| Q-SIMADV-11 | Waveform retention and stale measurements | **other** | Add the `measured` mode now. It becomes the default above 100 points only after `sim-bench` has measured its storage cost and the user approves (D-24). | [E]; [D] D-24 |

## Audit decisions D-22 to D-28

| Decision | Question | Recommendation | How it closes |
|---|---|---|---|
| D-22 | Does a later top-level `.param` override an earlier one in the pinned ngspice? | Approve the conditional rules of Q-SIMADV-3, -4, -9 at G0; run one reference deck per PDK before G2-SIM (task 3.3). | `Verified` lines under Q-SIMADV-3, -4, -9 |
| D-23 | sg13g2 `mm_ok=1` for extracted devices | (a) Simulation preparation adds it. | the `simulation-netlist-preparation` delta "sg13g2 mismatch flag on extracted devices" |
| D-24 | `measured` retention mode | Add it. It becomes the default only after measurement. | the `simulation-sweeps` delta "Measured waveform retention"; task 19.2 |
| D-25 | Engine recovery after a fault | Replace the worker on desktop. Reset on iPadOS, with fuzz tests (M14). | the `simulation-engine-embedding` deltas "Crash containment on desktop" and "Cancellation and fault states" |
| D-26 | sky130 descriptor: `combined`, `ng_nomodcheck` | Scan `combined`. Decide `ng_nomodcheck` with a reference run. | task 3.3; Q-SIM-8 |
| D-27 | gf180mcu `hs` or `hsa` | Follow the PDK (`hs`) unless a reference run shows a difference that `hsa` fixes. | task 3.3 |
| D-28 | Linking ngspice's LGPL and MPL parts | D-28's own recommendation is a legal review first. The new desktop question is J-2 (a shared library behind the adapter plugin, loaded only by `hefesto-simd` in release builds), reviewed before the Desktop Beta. The iPad part (a framework or static linking) stays before M14, after the same review (J-3). | Q-SIM-20, Q-SIM-26; the `hefesto-licensing` delta; task 20.1 |

Two related audit decisions are already resolved and are used as they stand: D-10 (native undo events for `sim` testbench edits) and D-34 (the `netgen` helper only names `lvs` in a diagnostic).

## Entries raised by the M9 plan

| ID | Question | Kind | Recommendation |
|---|---|---|---|
| Q-LVS-30 | How the approved two-team process applies to the `lvs-*` specs | **other** | (a) The M8 process, a MODIFIED delta of the requirement and a roster rule (J-1) |
| Q-LVS-31 | The IHP setup file is `ihp-sg13g2_setup.tcl` | **fix** (doc) | (a) Correct the texts and add the bare-name scenario |
| Q-LVS-32 | `lvs -layout` extracts incrementally | **other** | (a) `ensure_extracted` (M7 D18) |
| Q-LVS-33 | Name map from netlists back to layout and schematic objects | **platform** | (a) Additive `render_with_map` and `NetlistResult::names` |
| Q-LVS-34 | LVS threading | **platform** | (a) Single-threaded per pair, with no globals |
| Q-LVS-35 | LVS performance target | **platform** | (a) Callgrind counts ≤ netgen, then baseline + 2 % |
| Q-LVS-36 | LVS input and run limits | **fix** | (c) Configurable limits with the proposed defaults |
| Q-SIM-20 | How `hefesto-simd` links ngspice on desktop | **platform** | (a) Shared `libngspice-hefesto` behind the adapter plugin, loaded only by the worker in release builds; replaceable on macOS; legal review before Beta (J-2) |
| Q-SIM-21 | Worker IPC transport and platform contract | **platform** | (a) `platform::WorkerHost`, framed pipes, heartbeats |
| Q-SIM-22 | In-process simulation on desktop | **platform** | (a) Developer builds only, through the same adapter plugin |
| Q-SIM-23 | Reference ngspice build for SIM and SIMADV captures | **other** | (a) Patched build from the engine's pin, with OpenVAF |
| Q-SIM-24 | Node names for layout probes before M12 | **platform** | (a) Bring the naming function forward, with no length limit; `getnode` stays M12 |
| Q-SIM-25 | Simulation input and transport limits | **fix** | (a) Configurable limits with the proposed defaults |
| Q-SIM-26 | When D-28 must be settled | **other** | (a) Desktop question in R0 and reviewed before Beta; iPad part before M14, as D-28 says (J-3) |
| Q-SIM-27 | Desktop Beta sign-off | **other** | (a) Three PDK flows with Hefesto-drawn schematic and layout, Hefesto DRC, FO4 testbench; CI plus the user's sign-off (J-4) |
| Q-SIM-28 | Simulation performance gate | **platform** | (a) Overhead ≤ 10 % against ngspice's `rusage` analysis time; Monte Carlo scaling ≥ 0.6 × `w` for `w` up to `min(4, cores − 1)` of the runner |
| Q-SIM-31 | Worker start before the first job | **platform** | (1) Start the session's workers, confined as now, when a testbench is created or selected; replace a faulted one; end them with the session |
| Q-SIM-32 | Reference of the simulation overhead gate | **platform** | (1) Standalone ngspice's batch wall time (`-b -r`), median of the same runs; target 10 % unchanged |
| Q-SIM-33 | Result vectors while a transient runs | **platform** | (1) Send the points a transient has stored at each progress report (ABI 3, protocol 2), only the rest after the run; result bytes unchanged |
| Q-SIM-37 | Worker reuse over long run sets | **platform** | (1) Replace a healthy worker after 25 jobs (`kJobsPerEngine`); a pre-started one takes over |
| Q-SIM-38 | ngspice's timed reference-value text in the worker | **platform** | (1) Add `set norefvalue` to the adapter's fixed initialisation |
| Q-SIM-39 | The core's work after a transient ends (rc1000 overhead) | **platform** | (1) Transpose `result.raw` on up to three helpers started once; grow streamed vectors once to their projected length |
| Q-SIM-40 | `result.raw` written while the run lasts (rc1000 overhead) | **platform** | (1) Append each round's points to `result.raw.part` under a projected header; complete it in place when the job is stored, else write the file whole |
| Q-SIMADV-13 | Worker pool size and result order | **platform** | (a) A memory-aware pool, results in point-index order |
| Q-SCHEM-39 | SCHEM-LVS-01 needs the LVS engine | **other** | (a) Defer to M9, as SCHEM-SIM-01/02 were |

The full options and reasons are in each entry.

## Planning questions raised by the M9 plan

These come from `openspec/changes/m9-lvs-simulation/design.md` "Open Questions". Options are listed with the recommended one first.

| # | Question | Options (recommended first) | Shapes |
|---|---|---|---|
| 1 | How spec changes are recorded | (a) the change's `specs/` deltas, synced at G0; (b) direct edits after approval with `skip_specs: true` (the M7 and M8 precedent); (c) both | design D1; tasks 1.2 |
| 2 | When implementation starts relative to M7 and M8 | (a) R0–R1 now, R2–R3 in parallel with M7 and M8, R4 after their exits; (b) everything after M8 exits; (c) only R1, then re-plan | design D1 |
| 3 | Desktop scope | (a) LVS browser and waveform boards before SHELL, including the run-set, corner and Monte Carlo views; (b) minimal panels with no boards; (c) browser and viewer now, run-set views in M10 | design D23; tasks 17 |
| 4 | Who owns the additive M7 and M8 APIs | (a) a MAPS workstream of the M7 and M8 owners after each exit; (b) M9 workstreams edit them directly; (c) add them before M7 and M8 exit | design D3, D24; tasks 11 |

## Counts

| Kind | Count | IDs (without `Q-`) |
|---|---|---|
| replicate | 6 | LVS-6, LVS-10, LVS-11, LVS-17, LVS-21, LVS-26 |
| fix | 10 | LVS-2, LVS-4, LVS-13, LVS-19, LVS-29, SIM-6, SIM-17, SIMADV-5 (rest), LVS-36, SIM-25 |
| fix (doc) | 1 | LVS-31 |
| platform | 20 | LVS-14, SIM-1, SIM-3, SIM-4, SIM-5, SIM-9, SIM-10, SIM-11, SIM-12, SIM-16, SIM-19, LVS-33, LVS-34, LVS-35, SIM-20, SIM-21, SIM-22, SIM-24, SIM-28, SIMADV-13 |
| verify | 4 | SIM-8, SIMADV-3, SIMADV-4, SIMADV-9 |
| other | 13 | LVS-1, SIM-7, SIM-14, SIM-15, SIMADV-8, SIMADV-10, SIMADV-11, LVS-30, LVS-32, SIM-23, SIM-26, SIM-27, SCHEM-39 |

Total: 54 entries (34 blocking, Q-SIM-1, the rest of Q-SIMADV-5, and 18 new), plus D-22 to D-28 and four planning questions. No row in this table recommends compat. The four `netgen-compat` branch points (Q-LVS-7, -9, -20, -24) were resolved compat on 2026-11-07, before this table. Design D5 says how they are implemented.

## Spec changes the recommendations imply

These were recorded as spec deltas in `openspec/changes/m9-lvs-simulation/specs/` and, after the approval of 2026-11-22, synced into the living specs at G0 (task 1.2; `openspec archive` applied +29 added and ~11 modified requirements, none removed). The change then set `skip_specs: true` and dropped its synced `specs/` folder, because `openspec validate --strict` rejects `skip_specs` beside delta files; a dry-run archive applies no spec change:

| Capability | Delta | Rows |
|---|---|---|
| `lvs-netlist-input` | ADDED "In-memory netlist sources", "Input limits" | Q-LVS-33, -36 |
| `lvs-setup-file` | ADDED "PDK setup files evaluate unchanged", "Setup evaluation is bounded and cancellable" | Q-LVS-31, -36 |
| `lvs-comparison-algorithm` | ADDED "Single-threaded comparison per pair" | Q-LVS-34, -4 |
| `lvs-device-reduction` | ADDED "Reduction cost" | Q-LVS-35 |
| `lvs-property-matching` | ADDED "Platform-independent property arithmetic" | X-1 |
| `lvs-hierarchy` | ADDED "Hierarchy depth limit" | Q-LVS-36 |
| `lvs-reports` | ADDED "Layout object references in structured results" | Q-LVS-33 |
| `lvs-command` | MODIFIED "Layout netlist from extraction" (incremental, with the stale-header rule), "Setup file and input resolution"; ADDED "LVS status chip" | Q-LVS-31, -32, -33 |
| `simulation-engine-embedding` | MODIFIED "ngspice embedded as a library", "Crash containment on desktop", "ngspice build configuration and license hygiene", "Cancellation and fault states" (reset only on iPadOS), "In-process execution on iPadOS" (link type per D-28), "Multiple simulations and corner parallelism" (the pool formula); ADDED "Worker channel limits", "Worker confinement" | Q-SIM-5, -7, -11, -20, -21, -22, -25, -26, Q-SIMADV-13, D-25, D-28 |
| `simulation-netlist-preparation` | MODIFIED "Net name map" (layout point and `layoutName` computed at it); ADDED "sg13g2 mismatch flag on extracted devices", "Deck limits" | Q-SIM-24, D-23, Q-SIM-25 |
| `simulation-analyses-and-results` | ADDED "Chunked result transfer", "Raw files in golden comparisons" | Q-SIM-21, -17 |
| `simulation-ui-and-crossprobe` | MODIFIED "Probing a layout net" (lookup by `layoutName`, then connectivity); ADDED "Probe names without length limits", "Simulate button" | Q-SIM-24, Q-LVS-33 |
| `simulation-command` | ADDED "Schematic launcher calls" | m8 D13 |
| `simulation-sweeps` | ADDED "Measured waveform retention", "Results in point order" | D-24, Q-SIMADV-13 |
| `simulation-corners` | ADDED "Corner jobs on the worker pool" (the pool size is referenced, not repeated) | Q-SIMADV-13 |
| `simulation-monte-carlo` | ADDED "Sample independence from worker assignment", "Sample count limit" | Q-SIMADV-13, Q-SIM-25 |
| `simulation-measurements-and-statistics` | ADDED "ngspice measure cross-check in debug builds", "Platform-independent statistics" | Q-SIMADV-10 |
| `hefesto-licensing` | MODIFIED "Two-team clean-room process for specs written from GPL source" (netgen added); ADDED "Process boundary for external engines" | Q-SIM-20, -22, -26, Q-LVS-30, D-28 |
| `hefesto-architecture` | ADDED "Long-lived worker processes" | Q-SIM-21 |
| `hefesto-performance` | ADDED "LVS and simulation throughput" | Q-LVS-35, Q-SIM-28 |

Edits made to the deltas before the sync, because of the approved answers:
- `hefesto-licensing` "Two-team clean-room process for specs written from GPL source": the roster rule keeps a netgen reader on the LVS spec team "for the whole milestone" (Q-LVS-30), with the scenario "netgen reader stays on the spec team for the milestone";
- `simulation-engine-embedding` "ngspice embedded as a library": the pin is ngspice-47, `a80f6e3e`, built with Hefesto's CMake build (Q-SIM-7), with the scenario "Pinned source in the build manifest"; "ngspice build configuration and license hygiene": the iPadOS link type is settled by D-28 before M14 (Q-SIM-1), replacing "pending Q-SIM-1"; "Multiple simulations and corner parallelism": the scenario "Large post-layout deck limits the pool" (Q-SIMADV-13);
- every `(ngspice ref: ...)` trace of the deltas, re-checked against ngspice-47 (task 1.4).

Edits made directly to the living specs at G0:
- the "ngspice reference" line of the six `simulation-*` specs that have one names ngspice-47, `a80f6e3e` (Q-SIM-7), and their `(ngspice ref: ...)` traces were re-checked (task 1.4, "Trace re-check against ngspice-47" below);
- `simulation-monte-carlo` "Statistical functions in ngspice (informative)" and `simulation-engine-embedding` "Deterministic engine initialisation" note where ngspice-47 differs (findings F1, F2).

Deltas cannot carry these edits, so they are made directly at G0 (all done 2026-11-22 except the two items marked):
- the `lvs-setup-file` Purpose names `ihp-sg13g2_setup.tcl` (Q-LVS-31);
- `tests/golden/LVS/CASES.md` uses that name (not done here: the file belongs to GOLDEN; NG-PDK-03 still says "sg13g2 setup");
- the roadmap's M9 "Early de-risking" line and D-28 gain a sentence naming the desktop linking question (Q-SIM-20), decided in R0 and reviewed before the Desktop Beta; D-28's iPadOS deadline is unchanged (Q-SIM-26);
- roadmap principle 2 names the new ngspice pin (Q-SIM-7, Q-SIM-23);
- `docs/contributing/cleanroom.md` covers netgen (Q-LVS-30) (task 2.1, CLEANROOM, R1);
- `tests/golden/deviations.toml` defers SCHEM-LVS-01 to M9 (Q-SCHEM-39), through `tools/golden/authoring/schem_cases.py` (`LATER`), which generates that block, except its `inv_1.spice` output, which stays due at the M8 exit (`LATER_OUTPUTS`, written as `deferred_outputs = { "inv_1.spice" = "M8" }`; `goldenlib/deviations.py` and `replay.py --milestone` enforce it); `tests/golden/SCHEM/CASES.md`, m8 design D21 and the roadmap's M8 exit line say so (task 1.3);
- the roadmap's Desktop 1.0 counsel row of the early de-risking schedule names LVS (Q-LVS-30) (task 2.4, roadmap half).

### Round 3 spec changes (2026-11-27)

Made directly in the living specs on branch `m9-round3-decide` (LVS spec team). Scenarios only under existing requirement headings; no heading added, renamed or removed, so tests tag `[req:<heading>]` as before.

| Capability | Requirement | Change | Source |
|---|---|---|---|
| `simulation-ui-and-crossprobe` | Probing a layout net | step 1 names the node with plain `getnode` naming, never `@=`, and fails an absent use-path element (an out-of-range array element included) with `SIM-PROBE-003`; scenarios "Probe uses the normal node name", "Array element outside the array"; scenario "Netlist name differs from the node name" now uses a generated `#` name instead of an `@=` name | R3-1, R3-2 |
| `irsim-interface` | Hierarchical node names | note: probes use these names, never "Fast node names" | R3-1 |
| `simulation-engine-embedding` | OSDI compact models | paragraph "Static registration"; scenario "Statically registered modules with per-module symbol prefixes" | R3-3 |
| `simulation-analyses-and-results` | Job lifecycle | paragraph "Job log limit"; scenario "Job log capped in memory" | R3-5 |
| `simulation-analyses-and-results` | Saved vectors and memory budget | interim sentence; scenario "Default result budget" | R3-6 |
| `lvs-comparison-algorithm` | Comparison graph | `<c>` is the cell name; scenario "Empty circuit named by its cell" | LVSALG choice, confirmed |
| `lvs-comparison-algorithm` | verify command | `only` and `properties` named; scenario "Mismatch text only for only and properties" | LVSALG choice, confirmed |
| `lvs-comparison-algorithm` | Reset and stepping commands | `restart` forgets property results; scenario "restart forgets property results" | LVSALG choice |
| `lvs-device-reduction` | Parallel combination | a port's net is never a no-connect; scenario "Port net is not a no-connect" | LVSRED choice, confirmed |
| `lvs-device-reduction` | Zero-valued device removal | "Surviving net" paragraph; scenarios "Port net survives the removal", "First terminal's net survives between internal nets" | LVSRED choice, confirmed (both-ports case: R3-7 h) |
| `lvs-property-matching` | Series/parallel network reconciliation | comb keeps `M`/`S` without an additive value; collapse needs every unfolded value to match; scenarios "Multiplier kept without an additive property", "Collapse needs every unfolded value to match" | LVSPROP choices, confirmed |
| `lvs-netlist-input` | SPICE lexical structure | warnings, cap and summary per file; scenario "Warnings counted per file" | LVSREAD choice, confirmed |
| `lvs-netlist-input` | SPICE primitive device cards | `L`/`T` default models `l`/`t`; scenario "Inductor without a model" | LVSREAD choice, confirmed (`V`/`I`/`E` and `<kind>`: R3-7 i, j) |
| `lvs-netlist-input` | SPICE subcircuit calls and placeholders | the instance is created; extra connections ignored, missing ports on no net; scenario "Call with too few connections" | LVSREAD choice, confirmed |
| `lvs-netlist-input` | Globals, includes and parameters | a missing include is skipped with a warning; scenario "Missing include does not stop the read" | LVSREAD choice, confirmed (message text: R3-7 k) |

| `simulation-analyses-and-results` | Saved vectors and memory budget | a job over its result budget ends `failed` (design D18: every cap ends a simulation as `failed`), keeps its partial result and is marked `partial`; scenario "Budget exceeded on iPad" reworded from `cancelled` (INTEGRATION, round 3; the code of branch `m9-round3-sim` already does this, `SIM-RESULT-011`) | D18, R3-6 |

Open-questions and review records changed with them: `SIM.md` Q-SIM-2, -16, -24, -25 (amendment `Status:` and `Resolution` lines); `LVS.md` Q-LVS-3, -5, -23, -24 (OI-3 wording); `m9-paraphrase-review.md` (OI-3 closed; OI-4 linked to R3-7 d); design D18 (job log row).

## Verification runs needed before G2

| Run | Settles | Where it is recorded |
|---|---|---|
| `.param` precedence, one deck per PDK | D-22, Q-SIMADV-3, -4, -9 (approved at G0 as conditional rules) | `Verified` lines in `SIMADV.md` |
| sky130 with and without `ng_nomodcheck` on `combined` | D-26, Q-SIM-8 (approved at G0 as a conditional rule) | `Verified` line in `SIM.md` |
| gf180mcu `hs` against `hsa` on the PDK testbenches | D-27, Q-SIMADV-4 | `SIMADV.md` |
| `ihp-sg13g2_setup.tcl` evaluated by netgen 1.5.327 | Q-LVS-31 | NG-PDK capture |

## Trace re-check against ngspice-47 (task 1.4)

On 2026-11-22 every `(ngspice ref: ...)` trace of the nine `simulation-*` specs and every ngspice line reference in `SIM.md` and `SIMADV.md` was re-checked against the approved pin, ngspice-47 (tag commit `a80f6e3e95d51534905b1f23410a951802666656`). Method: each referenced file was read at `7aa4716494c0` (the tree the specs were written from) and at `a80f6e3e` through SourceForge's raw file view, without cloning; lines were mapped by a line diff, and every range whose text changed was read at both commits. The session read no netgen or xschem source.

**112 traces checked:** 66 in the specs (below, numbered by capability and requirement as of origin/main) and 46 in the open-questions files (32 in `SIM.md`, 14 in `SIMADV.md`). Results: 51 at the same lines (four of them with a small text difference, noted below), 35 moved (line numbers corrected), 6 rewritten from `cmake/` and `CMakeLists.txt` (which ngspice-47 does not have) to the pinned tree's autotools files (`configure.ac`, `src/Makefile.am`, `src/xspice/icm/GNUmakefile.in`) or to the Hefesto wrapper (`third_party/ngspice/CMakeLists.txt`), and 20 tied to the five findings below, where the cited behaviour differs.

### Findings

The specs were written from development after ngspice-47. In five places the pinned release behaves differently. None changes a decision recorded above, but F1 and F2 affect normative requirements, so they were raised to the user (both approved 2026-11-25: F1 (a) as patch 0005, F2 as patch 0004) (they are not open-question entries, and the readiness check does not see them):

- **F1. Statistical `.param` draws (`simulation-monte-carlo` "Statistical functions in ngspice (informative)"; SIMADV.md Q-SIMADV-7).** In `7aa47164` a top-level `.param` with `agauss` and similar functions is drawn once per circuit load, and `stat_param_as_func` restores the old behaviour. ngspice-47 has no `stat_param_as_func`: it turns every such `.param` into a function re-evaluated at each reference (inpcom.c:8226-8238). The sky130 process-variation model (one draw per die through `X_mcd = 'X_mcz'`) and Q-SIMADV-7's Resolution ("post-47 semantics pinned") assume the newer behaviour. The informative requirement now says so. Options: (a) carry the upstream change as a Hefesto patch on ngspice-47 (task 5.1) and in the capture image (task 3.2); (b) pin a later commit; (c) accept ngspice-47's semantics and revise `simulation-monte-carlo` and Q-SIMADV-3/-7. Recommended: (a). **Status: approved 2026-11-25, option (a)** ("Round 2 decisions"): patch `0005-stat-param-once-per-load.patch` in the engine and the capture image, engine version `47-hefesto2`. The D-22 reference runs of task 3.3 (the `Verified` lines of Q-SIMADV-3, -4 and -9) depend on `.param` evaluation; they are unblocked.
- **F2. `setseed` and the `trnoise` pool (`simulation-engine-embedding` "Deterministic engine initialisation"; Q-SIMADV-7).** In `7aa47164`, `setseed` also re-initialises the Wallace pool used by `trnoise` and `trrandom`. In ngspice-47, `setseed` (randnumb.c:292-322) reseeds only the main generator, and `initw` seeds the pool with `srand(getpid())` once, from `ngSpice_Init` (wallace.c:76-85, sharedspice.c:1079-1081). Without a patch, `trnoise` results depend on the process id, which the requirement forbids. Recommended: a Hefesto patch that makes `setseed` re-initialise the pool from the new seed, in both the engine and the capture image. **Status: carried by patch 0004, approved 2026-11-25** ("Round 2 decisions"). `third_party/ngspice/patches/0004-deterministic-initialisation.patch` (and its copy in the capture image, `tools/golden/container/ngspice/patches/`) already makes `setseed` refill the pool (`reinitw`) and removes the `getpid()` seed; `test_trnoise_same_in_fresh_and_reused_engine` checks it. The patch landed in R0 before the user chose.
- **F3. `.option seed` (`simulation-monte-carlo` "Statistical functions in ngspice" and "Sample seeds").** In ngspice-47, `.option seed=` is evaluated when a deck is loaded (inp.c:426-470), not by the `option` command (com_option.c has no seed handling). Hefesto strips these lines from Monte Carlo decks anyway, so behaviour is unchanged; the trace now points at inp.c.
- **F4. `PHASE_MARGIN` and `GAIN_MARGIN` (`simulation-measurements-and-statistics` "Import of ngspice measure statements"; Q-SIMADV-10).** ngspice-47's `.meas` has no such forms (com_measure2.c:51-57, :207-257). Hefesto already leaves them in the deck as "computed by ngspice only"; with ngspice-47 the ngspice side does not compute them either. No change to Hefesto's behaviour; noted under Q-SIMADV-10.
- **F5. `snp` command (`simulation-engine-embedding` "OSDI compact models").** `7aa47164` lists a `snp`/`pre_snp` command next to `osdi`; ngspice-47 does not have it. The trace now covers the `osdi` entry only (commands.c:288-293).

Smaller differences that need no action: `sharedspice.h:1-160` differs only in its copyright year; `dev.c:290-420` adds `hicum2` to the dynamic device list; the OSDI loader at `osdiregistry.c:339-451` accepts OpenVAF-reloaded descriptors 0.4 and later, as the spec requires.

### Spec traces

| # | Capability | Requirement | Trace at `7aa47164` | Trace at ngspice-47 `a80f6e3e` | Result |
|---|---|---|---|---|---|
| 1 | `simulation-engine-embedding` | ngspice embedded as a library | `src/include/ngspice/sharedspice.h:1-160` | `src/include/ngspice/sharedspice.h:1-160` | same lines; copyright year differs |
| 2 | `simulation-engine-embedding` | ngspice embedded as a library | `cmake/NgspiceOptions.cmake:86` | `configure.ac:178-180`, `src/Makefile.am:498-616`, the Hefesto wrapper (third_party/ngspice/CMakeLists.txt) | no `cmake/` tree in ngspice-47; rewritten |
| 3 | `simulation-engine-embedding` | ngspice build configuration and license hygiene | `COPYING:1-60` | `COPYING:1-60` | unchanged |
| 4 | `simulation-engine-embedding` | ngspice build configuration and license hygiene | `cmake/NgspiceOptions.cmake:21-74` | `configure.ac:138-196`, `configure.ac:936-944`, `configure.ac:1320-1330`, the Hefesto wrapper (third_party/ngspice/CMakeLists.txt) | no `cmake/` tree in ngspice-47; rewritten |
| 5 | `simulation-engine-embedding` | Engine adapter boundary | `src/include/ngspice/sharedspice.h:95-110` | `src/include/ngspice/sharedspice.h:95-110` | unchanged |
| 6 | `simulation-engine-embedding` | Engine adapter boundary | `src/include/ngspice/sharedspice.h:500-530` | `src/include/ngspice/sharedspice.h:475-505` | moved |
| 7 | `simulation-engine-embedding` | Deterministic engine initialisation | `src/sharedspice.c:803-830` | `src/sharedspice.c:803-830` | unchanged |
| 8 | `simulation-engine-embedding` | Deterministic engine initialisation | `src/sharedspice.c:856-1092` | `src/sharedspice.c:856-1091` | moved |
| 9 | `simulation-engine-embedding` | Deterministic engine initialisation | `src/sharedspice.c:930-951` | `src/sharedspice.c:930-935`, `src/sharedspice.c:1079-1081` | content differs, finding F2 |
| 10 | `simulation-engine-embedding` | Deterministic engine initialisation | `src/maths/misc/randnumb.c:71-92` | `src/maths/misc/randnumb.c:71-92` | unchanged |
| 11 | `simulation-engine-embedding` | Deterministic engine initialisation | `src/maths/misc/randnumb.c:287-330` | `src/maths/misc/randnumb.c:286-322` | content differs, finding F2 |
| 12 | `simulation-engine-embedding` | Deterministic engine initialisation | `src/frontend/trannoise/wallace.c:76` | `src/frontend/trannoise/wallace.c:76` | content differs, finding F2 |
| 13 | `simulation-engine-embedding` | Single engine instance per address space | `src/sharedspice.c:390-470` | `src/sharedspice.c:390-470` | unchanged |
| 14 | `simulation-engine-embedding` | Engine threading model | `src/sharedspice.c:24-40` | `src/sharedspice.c:24-40` | unchanged |
| 15 | `simulation-engine-embedding` | Engine threading model | `src/sharedspice.c:640-730` | `src/sharedspice.c:640-730` | unchanged |
| 16 | `simulation-engine-embedding` | Engine threading model | `src/sharedspice.c:795-800` | `src/sharedspice.c:795-800` | unchanged |
| 17 | `simulation-engine-embedding` | Callback contract | `src/include/ngspice/sharedspice.h:240-330` | `src/include/ngspice/sharedspice.h:240-328` | moved |
| 18 | `simulation-engine-embedding` | Callback contract | `src/sharedspice.c:1700-1720` | `src/sharedspice.c:1698-1718` | moved |
| 19 | `simulation-engine-embedding` | Callback contract | `src/sharedspice.c:1810-1820` | `src/sharedspice.c:1808-1818` | moved |
| 20 | `simulation-engine-embedding` | Cancellation and fault states | `src/sharedspice.c:547-590` | `src/sharedspice.c:547-590` | unchanged |
| 21 | `simulation-engine-embedding` | Cancellation and fault states | `src/sharedspice.c:1473-1479` | `src/sharedspice.c:1471-1477` | moved |
| 22 | `simulation-engine-embedding` | Cancellation and fault states | `src/sharedspice.c:2134-2190` | `src/sharedspice.c:2132-2188` | moved |
| 23 | `simulation-engine-embedding` | No runtime loading of executable code on iPadOS | `src/osdi/osdiregistry.c:32` | `src/osdi/osdiregistry.c:31` | moved |
| 24 | `simulation-engine-embedding` | No runtime loading of executable code on iPadOS | `src/spicelib/devices/dev.c:290-420` | `src/spicelib/devices/dev.c:290-420` | same lines; ngspice-47 adds `hicum2` to the device list |
| 25 | `simulation-engine-embedding` | OSDI compact models | `src/osdi/osdiregistry.c:340-470` | `src/osdi/osdiregistry.c:339-451` | moved |
| 26 | `simulation-engine-embedding` | OSDI compact models | `src/frontend/commands.c:298-306` | `src/frontend/commands.c:288-293` | content differs, finding F5 |
| 27 | `simulation-engine-embedding` | ngspice host mechanics (informative) | `src/sharedspice.c:24-40` | `src/sharedspice.c:24-40` | unchanged |
| 28 | `simulation-engine-embedding` | ngspice host mechanics (informative) | `src/sharedspice.c:547-590` | `src/sharedspice.c:547-590` | unchanged |
| 29 | `simulation-engine-embedding` | ngspice host mechanics (informative) | `src/sharedspice.c:914-1069` | `src/sharedspice.c:914-1052` | moved |
| 30 | `simulation-engine-embedding` | ngspice host mechanics (informative) | `src/sharedspice.c:1955-2110` | `src/sharedspice.c:1953-2108` | moved |
| 31 | `simulation-engine-embedding` | ngspice host mechanics (informative) | `src/sharedspice.c:2134-2190` | `src/sharedspice.c:2132-2188` | moved |
| 32 | `simulation-engine-embedding` | ngspice host mechanics (informative) | `src/frontend/inpcom.c:2160-2314` | `src/frontend/inpcom.c:2136-2290` | moved |
| 33 | `simulation-netlist-preparation` | Model library resolution | `src/frontend/inpcom.c:2040-2130` | `src/frontend/inpcom.c:2016-2106` | moved |
| 34 | `simulation-netlist-preparation` | Model library resolution | `src/frontend/inpcom.c:2160-2314` | `src/frontend/inpcom.c:2136-2290` | moved |
| 35 | `simulation-netlist-preparation` | PDK initialisation commands | `src/frontend/inpcompat.c:61-95` | `src/frontend/inpcompat.c:61-95` | unchanged |
| 36 | `simulation-netlist-preparation` | PDK initialisation commands | `src/frontend/inpcom.c:1048-1056` | `src/frontend/inpcom.c:1048-1056` | unchanged |
| 37 | `simulation-netlist-preparation` | Deck delivery | `src/include/ngspice/sharedspice.h:118-140` | `src/include/ngspice/sharedspice.h:118-140` | same lines; one comment line differs |
| 38 | `simulation-netlist-preparation` | Deck delivery | `src/include/ngspice/sharedspice.h:470-480` | `src/include/ngspice/sharedspice.h:445-455` | moved |
| 39 | `simulation-analyses-and-results` | Supported analyses | `src/frontend/commands.c:420-520` | `src/frontend/commands.c:407-459` | moved |
| 40 | `simulation-analyses-and-results` | Progress reporting | `src/sharedspice.c:1955-2110` | `src/sharedspice.c:1953-2108` | moved |
| 41 | `simulation-analyses-and-results` | Pause, resume and cancel | `src/sharedspice.c:640-730` | `src/sharedspice.c:640-730` | unchanged |
| 42 | `simulation-analyses-and-results` | Final vector retrieval | `src/include/ngspice/sharedspice.h:150-160` | `src/include/ngspice/sharedspice.h:150-160` | unchanged |
| 43 | `simulation-analyses-and-results` | Final vector retrieval | `src/sharedspice.c:1340-1355` | `src/sharedspice.c:1338-1353` | moved |
| 44 | `simulation-analyses-and-results` | Final vector retrieval | `src/frontend/rawfile.c:160-200` | `src/frontend/rawfile.c:160-200` | unchanged |
| 45 | `simulation-analyses-and-results` | Raw file format | `src/frontend/rawfile.c:31` | `src/frontend/rawfile.c:31` | unchanged |
| 46 | `simulation-analyses-and-results` | Raw file format | `src/frontend/rawfile.c:60-300` | `src/frontend/rawfile.c:60-300` | unchanged |
| 47 | `simulation-analyses-and-results` | Raw file format | `src/frontend/typesdef.c:40-43` | `src/frontend/typesdef.c:40-43` | unchanged |
| 48 | `simulation-sweeps` | Point decks | `src/frontend/inpcom.c:1140-1160` | `src/frontend/inpcom.c:1140-1160` | unchanged |
| 49 | `simulation-monte-carlo` | Statistical functions in ngspice (informative) | `src/frontend/numparam/xpressn.c:45-85` | `src/frontend/numparam/xpressn.c:45-85` | unchanged |
| 50 | `simulation-monte-carlo` | Statistical functions in ngspice (informative) | `src/maths/misc/randnumb.c:101-116` | `src/maths/misc/randnumb.c:101-116` | unchanged |
| 51 | `simulation-monte-carlo` | Statistical functions in ngspice (informative) | `src/maths/misc/randnumb.c:220-235` | `src/maths/misc/randnumb.c:220-235` | unchanged |
| 52 | `simulation-monte-carlo` | Statistical functions in ngspice (informative) | `src/maths/misc/randnumb.c:287-330` | `src/maths/misc/randnumb.c:286-322` | content differs, finding F2 |
| 53 | `simulation-monte-carlo` | Statistical functions in ngspice (informative) | `src/frontend/com_option.c:142-152` | `src/frontend/inp.c:426-470` | content differs, finding F3 |
| 54 | `simulation-monte-carlo` | Statistical functions in ngspice (informative) | `src/sharedspice.c:930-936` | `src/sharedspice.c:930-935` | content differs, finding F2 |
| 55 | `simulation-monte-carlo` | Statistical functions in ngspice (informative) | `src/frontend/inpcom.c:8380-8405` | `src/frontend/inpcom.c:8226-8238` | content differs, finding F1 |
| 56 | `simulation-monte-carlo` | Statistical functions in ngspice (informative) | `src/frontend/inp.c:1030-1042` | `src/frontend/inp.c:940-952` | moved |
| 57 | `simulation-monte-carlo` | Statistical functions in ngspice (informative) | `src/frontend/runcoms2.c:173-185` | `src/frontend/runcoms2.c:173-185` | unchanged |
| 58 | `simulation-monte-carlo` | Statistical functions in ngspice (informative) | `src/frontend/inp.c:1729-1735` | `src/frontend/inp.c:1639-1645` | moved |
| 59 | `simulation-monte-carlo` | Sample seeds | `src/maths/misc/randnumb.c:287-330` | `src/maths/misc/randnumb.c:286-322` | content differs, finding F2 |
| 60 | `simulation-monte-carlo` | Sample seeds | `src/frontend/com_option.c:142-152` | `src/frontend/inp.c:426-470` | content differs, finding F3 |
| 61 | `simulation-monte-carlo` | Sample seeds | `src/sharedspice.c:930-936` | `src/sharedspice.c:930-935` | content differs, finding F2 |
| 62 | `simulation-monte-carlo` | Portable random numbers | `src/maths/misc/randnumb.c:101-116` | `src/maths/misc/randnumb.c:101-116` | unchanged |
| 63 | `simulation-monte-carlo` | Portable random numbers | `src/maths/misc/randnumb.c:140-150` | `src/maths/misc/randnumb.c:140-150` | unchanged |
| 64 | `simulation-monte-carlo` | User statistical parameters | `src/frontend/numparam/xpressn.c:45-85` | `src/frontend/numparam/xpressn.c:45-85` | unchanged |
| 65 | `simulation-measurements-and-statistics` | Import of ngspice measure statements | `src/frontend/com_measure2.c:55-62` | `src/frontend/com_measure2.c:51-57` | content differs, finding F4 |
| 66 | `simulation-measurements-and-statistics` | Import of ngspice measure statements | `src/frontend/com_measure2.c:215-262` | `src/frontend/com_measure2.c:207-257` | content differs, finding F4 |

### Open-questions traces

| # | File | Entry | Trace at `7aa47164` | Trace at ngspice-47 `a80f6e3e` | Result |
|---|---|---|---|---|---|
| 67 | `SIM.md` | Q-SIM-1 | `COPYING:1-45` | `COPYING:1-45` | unchanged |
| 68 | `SIM.md` | Q-SIM-2 | `src/osdi/osdiregistry.c:32` | `src/osdi/osdiregistry.c:31` | moved |
| 69 | `SIM.md` | Q-SIM-2 | `src/osdi/osdiregistry.c:340-470` | `src/osdi/osdiregistry.c:339-451` | moved |
| 70 | `SIM.md` | Q-SIM-2 | `src/osdi/osdi.h:20-21` | `src/osdi/osdi.h:20-21` | unchanged |
| 71 | `SIM.md` | Q-SIM-3 | `src/spicelib/devices/dev.c:290-420` | `src/spicelib/devices/dev.c:290-420` | unchanged |
| 72 | `SIM.md` | Q-SIM-3 | `cmake/NgspiceOptions.cmake:21-22` | `configure.ac:141-143`, `src/xspice/icm/GNUmakefile.in:9-10` | no CMake build in ngspice-47; rewritten |
| 73 | `SIM.md` | Q-SIM-4 | `src/sharedspice.c:2134-2190` | `src/sharedspice.c:2132-2188` | moved |
| 74 | `SIM.md` | Q-SIM-4 | `src/sharedspice.c:914` | `src/sharedspice.c:914` | unchanged |
| 75 | `SIM.md` | Q-SIM-5 | `src/sharedspice.c:390-470` | `src/sharedspice.c:390-470` | unchanged |
| 76 | `SIM.md` | Q-SIM-5 | `src/include/ngspice/sharedspice.h:330-345` | `src/include/ngspice/sharedspice.h:383-398` | re-pointed: the old range was a comment block; now the `ngSpice_Init`/`ngSpice_Init_Sync` declarations with `ident` |
| 77 | `SIM.md` | Q-SIM-6 | `src/frontend/inpcom.c` | `src/frontend/inpcom.c` | unchanged |
| 78 | `SIM.md` | Q-SIM-6 | `src/frontend/rawfile.c:160-200` | `src/frontend/rawfile.c:160-200` | unchanged |
| 79 | `SIM.md` | Q-SIM-7 | `CMakeLists.txt:150-260` | `configure.ac:178-180`, `src/Makefile.am:19-32` | no CMake build in ngspice-47; rewritten |
| 80 | `SIM.md` | Q-SIM-7 | `cmake/NgspiceOptions.cmake:86-91` | `src/Makefile.am:498-616` | no CMake build in ngspice-47; rewritten |
| 81 | `SIM.md` | Q-SIM-7 | `NEWS:1` | `NEWS:1` | unchanged |
| 82 | `SIM.md` | Q-SIM-9 | `src/frontend/commands.c:188-520` | `src/frontend/commands.c:187-459` | moved |
| 83 | `SIM.md` | Q-SIM-9 | `src/sharedspice.c:24-40` | `src/sharedspice.c:24-40` | unchanged |
| 84 | `SIM.md` | Q-SIM-11 | `src/sharedspice.c:2134-2190` | `src/sharedspice.c:2132-2188` | moved |
| 85 | `SIM.md` | Q-SIM-11 | `src/sharedspice.c:1473-1479` | `src/sharedspice.c:1471-1477` | moved |
| 86 | `SIM.md` | Q-SIM-11 | `src/sharedspice.c:2534-2545` | `src/sharedspice.c:2529-2540` | moved |
| 87 | `SIM.md` | Q-SIM-12 | `cmake/NgspiceOptions.cmake:53` | `configure.ac:1320-1330` | no CMake build in ngspice-47; rewritten |
| 88 | `SIM.md` | Q-SIM-13 | `src/frontend/inpcom.c:2040-2130` | `src/frontend/inpcom.c:2016-2106` | moved |
| 89 | `SIM.md` | Q-SIM-13 | `src/frontend/inpcom.c:2160-2314` | `src/frontend/inpcom.c:2136-2290` | moved |
| 90 | `SIM.md` | Q-SIM-14 | `src/sharedspice.c:1955-2110` | `src/sharedspice.c:1953-2108` | moved |
| 91 | `SIM.md` | Q-SIM-15 | `src/sharedspice.c:18-22` | `src/sharedspice.c:18-22` | unchanged |
| 92 | `SIM.md` | Q-SIM-15 | `src/sharedspice.c:1100-1110` | `src/sharedspice.c:1099-1109` | moved |
| 93 | `SIM.md` | Q-SIM-16 | `src/sharedspice.c` | `src/sharedspice.c` | unchanged |
| 94 | `SIM.md` | Q-SIM-17 | `src/frontend/rawfile.c:114-130` | `src/frontend/rawfile.c:114-130` | unchanged |
| 95 | `SIM.md` | Q-SIM-17 | `src/frontend/rawfile.c:224-258` | `src/frontend/rawfile.c:224-258` | unchanged |
| 96 | `SIM.md` | Q-SIM-18 | `src/include/ngspice/sharedspice.h:185-210` | `src/include/ngspice/sharedspice.h:185-210` | unchanged |
| 97 | `SIM.md` | Q-SIM-18 | `src/include/ngspice/sharedspice.h:395-430` | `src/include/ngspice/sharedspice.h:370-405` | moved |
| 98 | `SIM.md` | Q-SIM-20 | `COPYING:1-45` | `COPYING:1-45` | unchanged |
| 99 | `SIMADV.md` | Q-SIMADV-6 | `src/maths/misc/randnumb.c:101-116` | `src/maths/misc/randnumb.c:101-116` | unchanged |
| 100 | `SIMADV.md` | Q-SIMADV-6 | `src/maths/misc/randnumb.c:140-150` | `src/maths/misc/randnumb.c:140-150` | unchanged |
| 101 | `SIMADV.md` | Q-SIMADV-6 | `src/maths/misc/randnumb.c:220-235` | `src/maths/misc/randnumb.c:220-235` | unchanged |
| 102 | `SIMADV.md` | Q-SIMADV-6 | `src/maths/misc/randnumb.c:304-330` | `src/maths/misc/randnumb.c:292-322` | content differs, finding F2 |
| 103 | `SIMADV.md` | Q-SIMADV-7 | `src/sharedspice.c:930-936` | `src/sharedspice.c:930-935`, `src/sharedspice.c:1079-1081` | content differs, finding F2 |
| 104 | `SIMADV.md` | Q-SIMADV-7 | `src/maths/misc/randnumb.c:71-92` | `src/maths/misc/randnumb.c:71-92` | unchanged |
| 105 | `SIMADV.md` | Q-SIMADV-7 | `src/maths/misc/randnumb.c:287-330` | `src/maths/misc/randnumb.c:286-322` | content differs, finding F2 |
| 106 | `SIMADV.md` | Q-SIMADV-7 | `src/maths/cmaths/cmath2.c:137` | `src/maths/cmaths/cmath2.c:137` | unchanged |
| 107 | `SIMADV.md` | Q-SIMADV-7 | `src/frontend/inpcom.c:8380-8412` | `src/frontend/inpcom.c:8226-8245` | content differs, finding F1 |
| 108 | `SIMADV.md` | Q-SIMADV-7 (Resolution) | `randnumb.c:292-330` | kept: it records the 2026-11-06 check of `7aa47164`; the `Re-checked` line gives randnumb.c:292-322 | content differs, finding F2 |
| 109 | `SIMADV.md` | Q-SIMADV-9 | `src/frontend/inpcom.c:1140-1160` | `src/frontend/inpcom.c:1140-1160` | unchanged |
| 110 | `SIMADV.md` | Q-SIMADV-9 | `src/frontend/inp.c:1831-1834` | `src/frontend/inp.c:1741-1744` | moved |
| 111 | `SIMADV.md` | Q-SIMADV-10 | `src/frontend/com_measure2.c:55-62` | `src/frontend/com_measure2.c:51-57` | content differs, finding F4 |
| 112 | `SIMADV.md` | Q-SIMADV-10 | `src/frontend/com_measure2.c:215-262` | `src/frontend/com_measure2.c:207-257` | content differs, finding F4 |

## Round 4 (2026-11-28)

Recorded by the LVS spec team (Q-LVS-30) on branch `m9-round4-decide`. The session read netgen 1.5.327 behaviour only through pinned raw web fetches at `93dcda14` (`base/netcmp.c`, `base/netgen.c`, `base/flatten.c`, `base/spice.c`, `base/objlist.h`, `tcltk/tclnetgen.c`), nothing saved to disk, and the committed black-box captures under `tests/golden/LVS/cases/*/expected/`. No code changed.

### Round 4 decisions raised for the user (not approved)

Task 3.8 asked the spec team to check the spec-silent choices of the LVS implementation team of round 3 (design "As landed (LVSSETUP, GOLDEN LVS inputs; M9 R3)" and "As landed (LVSHIER, LVSREP, LVSCMD; M9 R3)") against netgen. The rows below differ from netgen. The specs keep their text where it already states netgen's behaviour (R4-1, and R4-2 and R4-3, where "Query and output commands available to setup files" lists the commands as available), say "not yet specified" where they would have to choose (R4-4), and the code stays as landed until the user decides.

#### R4-1: what `-current` names
- Status: approved 2026-12-01 (user decision with the recommendation: (A) netgen's rule: the most recently read cell); raised 2026-11-28
- Resolution: (A) `-current` is the most recently read cell: the top cell of the netlist read last by `readnet` or `readlib` (a read in a setup file included, R4-2), whatever the compared circuits are, in both `netgen-compat` modes. `lvs-setup-file` "Cell reference syntax".
- Question: `lvs-setup-file` "Cell reference syntax" says `-current` is the most recently read cell. Hefesto (LVSSETUP) makes it circuit 2's top cell when circuit 2 exists. netgen resolves it to the cell it read last (`readnet`, `readlib`), whatever the compared circuits are. The two differ after a later `readnet` or `readlib`, including one in a setup file (once R4-2 allows it).
- Options: (A) netgen's rule: the most recently read cell; (B) keep circuit 2's top.
- Recommendation: (A); the requirement is `exact` and its text already states it.

#### R4-2: `readnet`, `readlib` and `writenet` during setup
- Status: approved 2026-12-01 (user decision with the recommendation: (B) `readnet` and `readlib` through the sandboxed file service, `writenet` refused (decision deviation)); raised 2026-11-28
- Resolution: (B) `readnet` and `readlib` are allowed during setup evaluation and read through the sandboxed file service; `writenet` stays refused (a setup file writes no files), a decision deviation from netgen, in both `netgen-compat` modes. `lvs-setup-file` "Query and output commands available to setup files".
- Question: Hefesto fails these three commands during setup evaluation. netgen places no restriction on them there. PDK setup files do not use them, but a user setup file can read a library with `readlib`.
- Options: (A) allow all three as netgen does, through the sandboxed file service; (B) allow `readnet` and `readlib` through the sandboxed file service and keep `writenet` refused (a setup file writes no files), recorded as a decision deviation; (C) keep all three refused.
- Recommendation: (B); reading through the sandbox keeps netgen's behaviour for the cases that matter, and refusing writes keeps setup evaluation free of side effects on disk (`lvs-setup-file` "Setup evaluation is bounded and cancellable").

#### R4-3: the printed form of `cells`
- Status: approved 2026-12-01 (user decision with the recommendation: (A) netgen's header and line texts, cells in the Q-LVS-2 order); raised 2026-11-28
- Resolution: (A) `cells` without `list` prints netgen's header `Hash table: <u> of 1000 bins used; <n> cells total (<r> per bin)` and one line `Cell: <name> (instanced <k> times)` per subcircuit or module cell; primitive cells are counted in the header but not listed; the lines come in the Q-LVS-2 order (read order) instead of hash order, in both `netgen-compat` modes. `lvs-setup-file` "Query and output commands available to setup files".
- Question: Hefesto's `cells` (without `list`) prints one cell name per line. netgen prints a header `Hash table: <u> of 1000 bins used; <n> cells total (<r> per bin)` and one line `Cell: <name> (instanced <k> times)` per cell, in hash order, and leaves primitive cells out of the lines while counting them in the header (NG-READ-03: `4 cells total` over three `Cell:` lines; NG-READ-07 shows the empty form).
- Options: (A) netgen's header and line texts, with the cells in a defined order instead of hash order (as Q-LVS-2 decides for reports); (B) keep one name per line (the spec calls the output informative).
- Recommendation: (A); the texts are visible in golden stdout, and the order follows the Q-LVS-2 rule.

#### R4-4: zero-valued device between two ports in circuit 2
- Status: approved 2026-12-01 (user decision with the recommendation: (B) netgen's asymmetry with `netgen-compat` ON, the circuit-1 rule in both circuits with it OFF); raised 2026-11-28
- Resolution: (B) `netgen-compat` ON: the zero-valued port-to-port removal (with its warning) applies to circuit 1 only; in circuit 2 a device that is not a current source and connects two ports of a cell that is not the top of the compare queue is kept. OFF: the circuit-1 rule applies to both circuits. `lvs-device-reduction` "Zero-valued device removal".
- Question: `lvs-device-reduction` "Zero-valued device removal" applies the same check to both circuits and prints `Warning: zero-valued device connects port <p> to another port;  pin matching may be affected.` before removing a device that joins two ports of a cell that is not the top of the compare queue. netgen does that for circuit 1 only. In circuit 2 the same device (not a current source) is silently kept, so the device counts and the match result can differ with circuit order.
- Options: (A) replicate netgen's asymmetry (`exact`; golden cases compare the results); (B) replicate it with `netgen-compat` ON and apply the circuit-1 rule to both circuits with it OFF; (C) the circuit-1 rule in both circuits in both modes.
- Recommendation: (B); the asymmetry changes match results with circuit order, which Hefesto's own mode should not, and ON keeps the golden cases.

### Round 4 notes (standing rule and items not established)
- Standing rule (undefined behaviour is fixed in both modes; reported, no decision needed): netgen supplies no device name to `Device "<model>" has wrong number of ports for a <kind>.` for the `M`, `Q`, `C`, `D`, `L`, `T`, `I` and `E` cards, so its text there is undefined. `lvs-netlist-input` now says Hefesto prints the model name for every card, in both modes.
- Checked and written into the specs because netgen agrees, or because the spec only needed netgen's precise rule: `{key expression x}` stores `x` as the default; `No property <k> found for device <c>` for `tolerance`, `associate` and `{key combine}` pairs on a missing key (plus netgen's `No pin <p> found for device <c>` for `associate`); `model` reports diode, inductor, transmission-line and source classes as `undefined`; `model blackbox` returns `1` or `0`; the `Contents of circuit N:` block text (NG-ALG-07); the non-numeric tolerance error text (Hefesto's text under Q-LVS-6; netgen has none); the `format` width cap of 4096 (R3-8); a two-element cell reference takes the first element as the file when both name a top cell (netgen's rule; the LVSSETUP note checks a loaded file name first).
- Not established from the fetched text, so the specs stay silent: whether `par` and `add` exclude each other within one direction of `property series|parallel`; whether `permute default` declares a pair only when both pins exist; the error of `equate nodes|elements` during setup; the `{name index}` renumbering of the pin-list `equate classes` form and its message; whether `flatten` re-evaluates property expressions; the pin-matching details of LVSHIER (pairing by name when forced, `proxy<name>` ports); the `-noflatten` pattern syntax. Pre-match flattening stays under Q-LVS-11 (behavioural, NG-HIER cases). Each needs a capture case before it can be written.
- `simulation-analyses-and-results`: no spec text says a job over its result budget ends `cancelled`; "Saved vectors and memory budget" already says `failed` with `SIM-RESULT-011` (design D18, aligned in round 3). Nothing changed.

### Round 4 spec changes (2026-11-28)

Made directly in the living specs on branch `m9-round4-decide`. Scenarios only under existing requirement headings; no heading added, renamed or removed, so tests tag `[req:<heading>]` as before.

| Capability | Requirement | Change | Source |
|---|---|---|---|
| `lvs-comparison-algorithm` | Match verification | a failed pair is checked again at each verification; checks print nothing; scenario "Failed pair checked again without repeated lines" | R3-7 a |
| `lvs-device-reduction` | Parallel combination | item 4: the `(` and `)` group markers; scenarios "Parallel merge of series groups adds group markers", "Parallel merge without series markers adds none" | R3-7 b (OI-2) |
| `lvs-device-reduction` | Series combination | topology marker steps: a recordless device brings `{_tag=+}` only, only the second device's first record is marked, balancing `)`; scenarios "Device without records joins a series merge", "Only the first record of the second device is marked" | R3-7 c (and b) |
| `lvs-device-reduction` | Zero-valued device removal | both ports: the first port in port order survives; a current source is an open; circuit-2 port-to-port case not yet specified (R4-4); scenarios "Both nets are ports", "Zero-valued current source is an open" | R3-7 h |
| `lvs-property-matching` | Value types and promotion | the type-mismatch line; scenario "Type mismatch line" | R3-7 f |
| `lvs-property-matching` | When properties are checked | failed pairs checked again; `<flag>` is `0` (tied together) or `1` (no connects); scenarios "Pin connection flags", "Failed pair checked at every verification" | R3-7 a, d (OI-4) |
| `lvs-property-matching` | Series/parallel network reconciliation | the network dump format; the within-tolerance sort rule; scenarios "Network dump", "Within-tolerance records ordered by the secondary key" | R3-7 e, g |
| `lvs-netlist-input` | SPICE subcircuit definitions | scenario "Stray .ENDS before any definition" | R3-9 |
| `lvs-netlist-input` | SPICE primitive device cards | `M` model order `W L M`; `r` and `c` hold only `{value double 0.01}`; `V`/`I`/`E` use `vsrc`/`isrc`/`vcvs` and ignore a model token; the `<kind>` words, stderr, model name always printed; scenarios "Source cards use fixed models", "Wrong port count for an inductor model", "Primitive resistor and capacitor property lists", "MOSFET model property order" | R3-7 i, j; R3-10 g |
| `lvs-netlist-input` | SPICE subcircuit calls and placeholders | a placeholder gains the call's new keys as string properties; `model` reports it as `subcircuit`; scenario "Placeholder takes the call's parameters as properties" | R3-10 g |
| `lvs-netlist-input` | Globals, includes and parameters | `Error in SPICE file include: No file <f>` on stderr; scenario "Missing include does not stop the read" now names the text | R3-7 k |
| `lvs-setup-file` | Setup file evaluation | the `nosetup` note and the missing-file error on stderr with empty lines; `LVS-SETUP-002`; scenario "nosetup and missing setup file on stderr" | R3-10 d, R3-9 |
| `lvs-setup-file` | Cell reference syntax | `No such cell or bad file number!` for the list form; the first element is the file when both name a top cell; scenario "Unknown cell or file number in a list" | R3-10 a; task 3.8 |
| `lvs-setup-file` | permute command | `Unable to permute ...` on stderr; scenario "Missing pin" | R3-10 d |
| `lvs-setup-file` | property add and type declarations | unique-prefix option words and the implied-`add` result; tolerance printing of string properties; expression default; non-numeric tolerance error; scenarios "Implied add and the property list", "Non-numeric tolerance" | R3-10 c; Q-LVS-6; task 3.8 |
| `lvs-setup-file` | property remove, tolerance and associate | missing key and missing pin messages; scenario "Tolerance on a missing key" | task 3.8 |
| `lvs-setup-file` | equate classes | result `1` on success, Tcl error with result `0` on both failures; scenario "equate classes failures in a setup file" | R3-10 b |
| `lvs-setup-file` | ignore command | scenario "ignore commands do not crash" | R3-9 |
| `lvs-setup-file` | model command | `undefined` for diode, inductor, transmission-line and source classes; placeholder reported as `subcircuit`; `model blackbox` returns `1`/`0`; scenario "Placeholder class and black-box state" | R3-10 g; task 3.8 |
| `lvs-setup-file` | global and convert commands | unqualified `global`/`format` at a script's top level are Tcl's; scenario "Unqualified global at a script's top level" | R3-10 f |
| `lvs-setup-file` | Query and output commands available to setup files | widths at or below zero not applied (NG-SET-13 decision deviation); cap 4096; scenario "Width of zero is refused" | R3-10 e; R3-8 |
| `lvs-reports` | Log and console routing | scenario "Contents block text" | task 3.8 (LVSREP choice, agrees) |
| `lvs-reports` | Net mismatch report; Device mismatch report | interim grouping paragraph | R3-9 |
| `lvs-command` | Execution model | one run per document; headless and core refuse with `LVS-CMD-008`; GUI replace after confirmation; scenarios "Second lvs refused headless", "GUI replaces the run after confirmation", "GUI keeps the run when declined" | R3-11 |
| `lvs-command` | LVS status chip | a layout edit sets `LVS stale` whatever the result; a refused `lvs` leaves the chip; scenario "Edit after a mismatch, then a new run" | R3-11 |

Open-questions and review records changed with them: `LVS.md` Q-LVS-6, -8, -16 and -34 (amendment `Status:` and `Resolution` lines); `m9-paraphrase-review.md` (OI-2 and OI-4 closed for the spec text).

### Round 4 integration records (2026-11-28)

Recorded by INTEGRATION of round 4 (branch `m9-round4`). Not on either LVS team's reading side: INTEGRATION never reads netgen or xschem source.

#### R4-5: crafted-input limits of round 4 (standing rule)
- Status: approved 2026-11-28 (user's standing rule of 2026-11-25: new crafted-input resource limits in both modes are approved with the recommended value; raised by the SIM workstream, recorded by INTEGRATION)
- Resolution: all in both `magic-compat` modes, fixed (no setting), each with a regression test that runs in both modes; stated in `simulation-command` "Numeric argument syntax" and "Testbench persistence":
  - a numeric `sim` argument longer than 256 bytes is a bad number (`SIM-CMD-004`; the message shows the first 64 bytes);
  - a comma or script list of more than 100 000 items is refused before parsing (`SIM-CMD-010`);
  - a testbench name is one safe path component of 1 to 128 bytes (`SIM-CMD-005`). This also fixed a path traversal: `sim testbench new ../evil` wrote outside `simulations/`.
- The LVSCORE and LVSFLOW workstreams added no limits.

#### R4-6: behaviours no Q-row covers, implemented under the standing rule (round 4)
- Status: implemented 2026-11-28 under the standing rule; reported to the user, no decision needed unless the user objects
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option; the behaviours below as implemented)
- Resolution:
  - netgen (both `netgen-compat` modes, taken from black-box captures by the LVS implementation team): a double quote directly after a letter or digit opens no quoted string in the SPICE lexer, so `b"q` is one name (NG-REP-04); the zero-valued-removal warning names the port whose net is dropped (NG-HIER-07). The spec text is still to be written by the LVS spec team (`lvs-netlist-input` "Quotes", `lvs-device-reduction` "Zero-valued device removal").
  - Magic (command bar): registering `sim` made the typed abbreviation `si` ambiguous between `sideways` and `sim`; Magic, which has no `sim`, runs `sideways`. With `magic-compat` ON a typed word that is ambiguous only because of commands Magic does not have now resolves as Magic's own tables resolve it (`si` runs `sideways`); with it OFF the whole registry decides and `si` is ambiguous. Fix pass: as in Magic's `WindSendCommand`, a word stays ambiguous when either of Magic's two tables (the client's and `*window`) finds it ambiguous (`g`, `lo`, `p` in a layout window; the first cut ran `grow`, `logcommands`, `pushbutton`), runs the one command when only one table finds it, and, when both do, matches the two names against each other. `ui-command-dispatch` "Command name lookup" states it, with a scenario; regression test in `tests/unit/ui/dispatch_test.cpp` covers both modes. Script lines use exact names and were never affected.
  - `simulation-command` "Return values and errors in scripts" said numbers use C `%.17g`, while its own scenario expects `1.2` (`%.17g` gives `1.1999999999999999`). The code returns the shortest form that reads back as the same double; the requirement text now says so.
- Not implemented, left to the spec team: the LVSCORE "spec contradicts capture" items (NG-NAME-03 binary input, NG-PROP-06 flipped `as`/`ad`, NG-READ-06 CDL `$[rpoly]`, NG-HIER-08 series survivor order, NG-HIER-07 missing second summary) and the marker texts of R3-7 b and e; they are listed under task 3.8 in `tasks.md`.

#### R4-7: NG-READ-05 and NG-READ-07 inputs
- Status: fixed 2026-11-28 by INTEGRATION (golden input bug, not a behaviour decision)
- Resolution: both `run.tcl` scripts called `readnet cdl ...`, which netgen 1.5.327 rejects (`bad format "cdl"`), so the captures showed no reading at all. `tools/golden/authoring/lvs_cases.py` now writes `readnet spice ...`, the stale `expected/` folders were removed and the cases re-captured by `golden-capture.yml` run 46217278340. R4-3 cites NG-READ-07 for the empty `cells` form; the new capture shows the filled form.

#### R4-8: round 4 fix pass (2026-11-29)
- Status: implemented 2026-11-29 from the review of PR #144; no decision needed (each change follows an approved spec text, or fixes a bug in both modes)
- Resolution:
  - `lvs-netlist-input`: a placeholder keeps `M` (integer, default 1); every call to it adds its new parameters as string properties with no default (the first cut used the first call's values as defaults, dropped `M` and only read the creating call). The `L`-card text reads `for an inductor.`
  - `lvs-setup-file`: `model <c>` answers `subcircuit` for a placeholder also with automatic black-boxing on (spec scenario "Placeholder class and black-box state").
  - `simulation-command` "Testbench persistence": a new testbench name equal to an existing one but for ASCII letter case fails with `SIM-CMD-005`, in both modes (the two would share one folder on macOS and iPadOS). The list-size count of `SIM-CMD-010` counts items, not whitespace characters.
  - `lvs-device-reduction` and `lvs-property-matching`: parallel merging and stale-marker removal are linear in the number of records (they were quadratic); results unchanged.
  - `lvs-command` "Execution model": interim note for an `lvs` typed in the Console panel during a run (it waits, then runs); open item for the Console panel's owner.

## Round 5 (2026-11-30)

Recorded by INTEGRATION of round 5 (branch `m9-round5`, merging `m9-round5-maps`, `m9-round5-simdeck`, `m9-round5-simprobe` and `m9-round5-schemsim`). INTEGRATION never reads netgen or xschem source. No M9 Q-row carries a user decision dated 2026-11-30 (the decisions of that day are M7, M8, M10, MISC and LEGACY rows, recorded by PR #154). R4-1 to R4-4 stay raised and awaiting the user.

#### R5-1: crafted-input limit of round 5 (standing rule)
- Status: approved 2026-11-30 (user's standing rule of 2026-11-25: new crafted-input resource limits in both modes are approved with the recommended value; raised by SIMDECK, recorded by INTEGRATION)
- Resolution: a layout DUT's net-name map holds at most 4 194 304 entries, the subcircuit instances visited to make them included (`sim::DeckLimits::max_map_entries`, default `kMaxNetMapEntries`; lowerable, refused above twice the default). Past it, preparation fails with `net map limit <n> exceeded by layout <cell>` (`SIM-DECK-022`), in both `magic-compat` modes. Stated in `simulation-netlist-preparation` "Deck limits" with the scenario "Deeply instantiated layout DUT"; regression test in `tests/unit/sim/deck/layout_dut_test.cpp` runs in both modes.
- MAPS, SIMPROBE and SCHEMSIM added no limits: the schematic name map reuses the Q-SCHEM-41 size in a budget of its own, the resistor-edge read at submit is bounded by the existing 256 MiB prepared-deck cap, and `xschem raw_read` reuses `sim::kMaxRawImportBytes` and `parse_raw`'s result budget.

#### R5-2: layout DUT behaviours no Q-row covers (SIMDECK, proposed)
- Status: approved 2026-12-01 (user decision with the recommendation: all six as implemented)
- Resolution as implemented (both `magic-compat` modes unless stated):
  - (a) Case-collision renames (Q-SIM-6) skip a generated name already in use (`N`, `n`, `n__c1` gives `n__c2`); nodes and instances are separate namespaces per subcircuit; an instance rename logs `Renamed instance <old> to <new> (case collision)` (`SIM-DECK-018`).
  - (b) The D-23 (a) mismatch flag `mm_ok=1` goes on `M`/`X` cards whose model matches `sg13_*_nmos|pmos`, whatever the PDK is called, and only in the Monte Carlo modes `mismatch` and `both`.
  - (c) Mode `rc` runs `extresist` once on the DUT cell (not the box cell) with Magic's default options, when a cell's `.res.ext` is missing or older than its `.ext`; the session's `extresist` options are kept.
  - (d) Ports of instantiated subcells get no map entry of their own; a `.global` net gets one entry named by the global.
  - (e) A net the naming function cannot name keeps an empty `layout_name` with warning `SIM-DECK-020`, instead of failing the preparation.
  - (f) The reuse warning `SIM-DECK-019` is given whenever reuse is set, without checking whether the extraction is stale.
- Recommendation: approve all six as implemented.

#### R5-3: 3D feed, probe and op-annotation behaviours no Q-row covers (SIMPROBE, proposed)
- Status: approved 2026-12-01 (user decision with the recommendation: all six as implemented; native choice in both modes, the reference tools have no 3D feed or op overlay)
- Resolution as implemented:
  - (a) A time outside the plot's scale is an error (`SIM-PROBE-006`), never clamped.
  - (b) Complex plots (`ac`, `noise`) give no overlay or annotation values (`SIM-PROBE-012`).
  - (c) A node's vector is found as `<simName>` or `v(<simName>)`, ignoring case.
  - (d) Resistor edges are the `R` cards at the top level of the DUT subcircuit (the one `Xdut` instantiates) whose two nodes are map entries; they name nodes by rnode.
  - (e) Device-current vectors match `@<letter>.xdut.<path>[<param>]`, with a wrapper-subcircuit form and a raw-deck top-level form.
  - (f) Op labels have 3 significant digits with an SI prefix (ASCII `u` for micro) and are view-only records, never database labels (Magic's IRSIM `RSIM=` labels are not reproduced).
- Recommendation: approve all six as implemented.

#### R5-4: schematic simulation behaviours no Q-row covers (SCHEMSIM, proposed)
- Status: approved 2026-12-01 (user decision with the recommendation: (a), (b), (d) and (e) approved; (c) approved as interim, to be re-checked against the task 3.9 captures and aligned with `xschem-compat` ON if they differ); implemented with `xschem-compat` ON = OFF until those captures exist
- Resolution as implemented:
  - (a) `xschem simulate [<callback>]` waits for the job (as `schematic simulate -wait`), loads the job's stored result, evaluates the callback at the global level and returns the job id.
  - (b) `xschem raw_read <file> [<type>]` loads the first plot (of analysis `<type>` when given), looking in the netlist folder, then the document folder; it returns empty; any failure raises `SCHEM-SIM-006` and keeps the previous results.
  - (c) `xschem raw` formats: `loaded` gives -1 or 0; `rawfile` and `sim_type` are empty with nothing loaded; `vars`, `datasets` and `points` are counts; a dataset is a run of points whose scale keeps the direction of its first step; `value` and `values` return real parts with point indexes relative to the dataset; `index` returns -1 for an absent vector; names match ignoring case and `v(<node>)` also matches by its node; a vector query with nothing loaded, an unknown vector or an index out of range raises `SCHEM-SIM-006`.
  - (d) `schematic simulate -corner` only labels the job; the schematic's own corner lines apply.
  - (e) A launcher's `xschem raw_read` of a missing file stops the launcher (Tcl error), per the spec's "any other error" rule.
- Recommendation: approve (a), (b), (d), (e); approve (c) as interim and re-check it against the task 3.9 captures (SCHEM-SIM-01/02 with results loaded, plus new raw/raw_read/simulate cases), aligning with `xschem-compat` ON if they differ.

#### R5-5: decisions still with the user (not approved here)
- Status: unchanged, awaiting the user personally
- Items: the clean-room roster attestation; the outside reviewer of the `hefesto-licensing` mapping table; the Desktop Beta sign-off (task 20.5); R4-1 to R4-4; the `UndoLog::changes_cell_since` addition for the exact LVS stale signal (design O2 (b)) (approved 2026-12-04, SO-1).

#### R5-6: integration notes
- Status: recorded 2026-11-30 by INTEGRATION; no decision needed
- Resolution: `sim::prepare` calls `prepare_layout` for a layout source and `prepare_schematic` for a schematic source (both workstreams edited the same hunk); `sim` command deck preparation now passes the session's `magic-compat` setting to the layout DUT (`DeckContext::magic_compat`, which defaulted to ON). The tests that pinned the removed `CORE-NOTIMPL-009` stubs (sim and LVS scaffold tests, the M10 3D field-overlay test, which now expects `SIM-PROBE-007` for a run without a net-name map) were updated.

#### R5-7: fix pass of round 5 (review of PR #155; proposed where no Q-row covers it)
- Status: (a) and (b) approved 2026-12-01 (user decision with the recommendation; (a) to be re-checked against the task 3.9 captures); proposed by the round 5 fix pass (implementation team, on neither LVS team; no netgen or xschem source read); notes for the rest
- Resolution as implemented (both `magic-compat` and `xschem-compat` modes):
  - (a) `xschem simulate [<callback>]` loads the job's result from the session's result store root (`<root>/<job>/result.raw`, `sim` when unset). When the result could not be stored (SIM-CMD-015), nothing is loaded before the callback; a stored result that cannot be read raises `SCHEM-SIM-006`, keeps the results loaded before and runs no callback. A run that gives no plot fails the job, so `xschem simulate` raises before the callback (it never runs on old data). Recommendation: approve; re-check with the task 3.9 xschem captures.
  - (b) `ensure_extracted`: a cell whose `.ext` is stale only by its `tech` or `style` line is re-extracted alone; its parents are re-extracted only when their own file is stale (an edited cell's parents are, by Magic's timestamp update). `lvs-command` "Layout netlist from extraction" amended, scenario "One cell written under another technology". Recommendation: approve (a parent's file is written under the current technology and style and stays valid).
  - (c) Notes, no decision needed: a layout DUT is extracted with the `extract` command's subtree loader, session clock and `$NAME` variables (the `sim` command and the LVS layout side); mode `rc` checks `.res.ext` freshness only for the cells `extresist` writes one for (the DUT cell and subcells with ports); `Job::dut` is the submitted deck's `PreparedDeck::dut` unless `JobOptions::dut` names one (`JobManager::set_run_set_dut` removed); resistor-edge nodes resolve to the DUT subcircuit's own map entries (`NetNameMap::find_dut_node`); the LVS `.sch` side and the `schematic <file>` sim source netlist in the session's environment (`schem::session_environment`: Tcl bridge, PDK root, Interrupt), as `schematic netlist` and `schematic deck` do.

## Round 6 (2026-11-30)

Recorded by the LVS spec team (Q-LVS-30) on branch `m9-round6-decide`. The session read netgen 1.5.327 behaviour only through pinned raw web fetches at `93dcda14d36349d0b0ca63168d3cbbab20fe2ece` (`base/netfile.c`, `base/spice.c`, `base/netcmp.c` in three parts, `base/netgen.c` in one part, `tcltk/tclnetgen.c` in two parts, `tcltk/netgen.tcl.in`), nothing saved to disk, and the 75 committed black-box captures under `tests/golden/LVS/cases/*/expected/`. No code, test or golden input changed. No M9 row was approved on 2026-11-30; nothing below is marked approved.

### Round 6 decisions raised for the user (not approved)

The rows below are places where a committed capture shows netgen doing something the `lvs-*` specs state differently, or where netgen's result comes from undefined behaviour. Each spec keeps its text and says "not yet specified" where it would have to choose. The recommendations follow the standing rule: `netgen-compat` ON copies netgen, OFF does the intended thing; crashes and undefined behaviour are fixed in both modes.

#### R6-1: which tokens the binary-input check reads (NG-NAME-03)
- Status: approved 2026-12-01 (user decision with the recommendation: (A) netgen's rule in both modes (the check guards only the first token of an unknown card); replaces R6-11); raised 2026-11-30
- Resolution: (A) the binary-input check guards only the first token of a card that no reader rule recognises (an unknown card), in both `netgen-compat` modes; names, values and recognised cards are never checked. Replaces R6-11. `lvs-netlist-input` "SPICE lexical structure".
- Question: `lvs-netlist-input` "SPICE lexical structure" stops the read when any token has non-ASCII bytes and is shorter than four times their count. NG-NAME-03 reads the port and net `nét1` (5 bytes, 2 of them non-ASCII) without stopping. netgen applies the check only to the first token of a card that no reader rule recognises (an unknown card), never to names or values.
- Options: (A) netgen's rule in both modes (the check only guards unknown cards; it is a heuristic, not a crash fix); (B) ON netgen's rule, OFF every token; (C) keep the spec text.
- Recommendation: (A). The spec text came from a paraphrase that dropped the condition; with (C) any UTF-8 net name shorter than four times its non-ASCII bytes stops the read, which netgen never does.

#### R6-2: names with bytes above 0x7F under case-insensitive matching (NG-NAME-03)
- Status: approved 2026-12-01 (user decision with the recommendation: (A) the spec in both modes; NG-NAME-03's pin table and result are a decision deviation under Q-LVS-3); raised 2026-11-30
- Resolution: (A) the spec in both `netgen-compat` modes (bytes above 0x7F compare as bytes); NG-NAME-03's pin table and final result are a decision deviation under Q-LVS-3. `lvs-netlist-input` "Name matching and case sensitivity".
- Question: Q-LVS-3 fixes the out-of-range reads of netgen's fold tables, and the spec's fold table maps only `a`–`z` and the brackets, so `nét1` and `NÉT1` differ: the pin table would show `NÉT1 **Mismatch**`, `Cell pin lists for top and top altered to match.` and `Top level cell failed pin matching.`. netgen 1.5.327 paired them as equal (`Cell pin lists are equivalent.`, `Circuits match uniquely.`), through the out-of-range reads Q-LVS-3 removes, so its result is undefined behaviour of the capture platform.
- Options: (A) keep the spec in both modes and record NG-NAME-03's pin table and final result as a decision deviation under Q-LVS-3; (B) fold UTF-8 letters by Unicode simple case folding in both modes (new behaviour, matches the capture here); (C) ON fold bytes as netgen's tables happened to read them on the capture platform.
- Recommendation: (A). (C) copies undefined behaviour, which the standing rule fixes in both modes; (B) is a new feature with no netgen counterpart.
- Spec text: scenario "Bytes above 0x7F are compared as bytes" (`lvs-netlist-input` "Name matching and case sensitivity") states the current rule and cites this row.

#### R6-3: series merge after a parallel merge (NG-HIER-08)
- Status: approved 2026-12-01 (user decision with the recommendation: (A) ON sums as netgen, OFF reduces the parallel group first; a round-7 capture case pins netgen's grouping before the ON rule is written); raised 2026-11-30
- Resolution: (A) `netgen-compat` ON copies netgen's compared value (NG-HIER-08: 4000, the whole list summed against a series chain; the P7-1 captures NG-PROP-13 to -15: the par rule over every record against a single resistor); OFF reduces each parallel group with its par rule before the series sum (1666.67). The rule for shapes no capture shows is the proposed row R8-3. `lvs-property-matching` "Series/parallel network reconciliation".
- Question: circuit 2 holds `R1 a n1 1k`, `R2 n1 b 2k`, `R3 n1 b 1k`. The parallel pass merges R2 and R3 (records 2000, 1000), then the series pass merges R1 with them, so by the spec's merge rules the surviving resistor's records are R1's 1000, then R2's 2000 marked `+`, then R3's 1000 (only the second device's first record is marked). netgen then compares `circuit2: 4000` against circuit 1's 2000: the whole record list is summed as one series group. The electrical value is 1000 + (2000 ∥ 1000) = 1666.67. The spec's topology-string rules do not say how a series marker followed by a parallel group (`D+DD`) is grouped.
- Options: (A) ON copies netgen (sum the whole list: 4000), OFF reduces the parallel group with its par rule before the series sum (1666.67); (B) netgen's grouping in both modes; (C) the electrical grouping in both modes.
- Recommendation: (A), with a round-7 capture case (below) to pin netgen's grouping rule beyond this one input before the ON rule is written.
- Spec text: scenario "Series merge after a parallel merge" (`lvs-property-matching` "Series/parallel network reconciliation"), with the compared value not yet specified.

#### R6-4: pin-associated properties on a flipped device (NG-PROP-06)
- Status: approved 2026-12-01 (user decision with the recommendation: (A) ON copies netgen, OFF the spec); raised 2026-11-30
- Resolution: (A) `netgen-compat` ON copies netgen: the verification-time check does not apply the associated-pin swap, so a pair whose circuit-2 device is flipped fails during verification and passes the report check (property-error result, no detail lines, NG-PROP-06); OFF applies the swap at verification time as well (a clean match). `lvs-property-matching` "Pin-associated properties".
- Question: with `AS` associated to source and `AD` to drain, `permute default`, circuit 1 `M1 d g s b nmos … AS=1p AD=2p` and circuit 2 `M1 s g d b nmos … AS=2p AD=1p`, the spec ("Pin-associated properties") compares `AS` with the swapped `AD` and finds a match. netgen reports `Netlists match uniquely with property errors.` and lists `top` under `The following cells had property errors:`, with no detail line. By the printing rule now in the spec, that means a check during verification failed while the report check, which applies the swap, passed; which part of the verification-time check fails is not established.
- Options: (A) ON copies netgen (the property-error result without detail lines), OFF the spec (a clean match); (B) netgen in both modes; (C) the spec in both modes.
- Recommendation: (A). The general printing rule is now spec text ("Report check" in `lvs-property-matching` "When properties are checked"); what this row decides is whether Hefesto's verification-time check skips the swap with ON.

#### R6-5: a 2×2 resistor network with `property default` (NG-RED-04)
- Status: approved 2026-12-01 (user decision with the recommendation: (A) ON copies netgen, OFF the spec; a round-7 capture case pins the failing check); raised 2026-11-30
- Resolution: (A) `netgen-compat` ON copies netgen (NG-RED-04: property-error result without detail lines for that network shape); OFF the spec (the network reduces to 1k and matches cleanly). P7-2 (NG-RED-07) shows the ON value with one branch unequal: every record combined by the par rule (285.714 against 1000), printed by the report check with no network dump. `lvs-property-matching` "Series/parallel network reconciliation".
- Question: circuit 1 holds four 1k resistors, two in series in each of two parallel branches, circuit 2 one 1k resistor, setup `property default`. The log shows `Class top (0):  Merged 2 series devices.`, `Class top (0):  Merged 1 parallel devices.`, the summary `r (4->1)` | `r (1)` and `Netlists match uniquely with property errors.` with no detail line. Under the spec (series `value` add, parallel `value` par) the network reduces to 1k and matches.
- Options: (A) ON copies netgen (property-error result without detail lines for this network shape), OFF the spec (a clean match); (B) netgen in both modes; (C) the spec in both modes.
- Recommendation: (A), with a round-7 capture case that dumps the records (an unequal second branch makes the report check print the network dump) to pin which verification-time check fails.

#### R6-6: the CDL `$[name]` model token on an `R` card (NG-READ-06)
- Status: approved 2026-12-01 (user decision with the recommendation: (A) ON the whole token is the model name, OFF the CDL meaning); raised 2026-11-30
- Resolution: (A) `netgen-compat` ON: the whole `$[name]` token, brackets included, is the model name (NG-READ-06: class `$[rpoly]`); OFF: the CDL meaning, model `name`. `lvs-netlist-input` "SPICE primitive device cards".
- Question: `lvs-netlist-input` "SPICE primitive device cards" says a CDL token `$[name]` sets the model. For `R5 a b $[rpoly] 1k` netgen creates the class `$[rpoly]` (brackets kept: `cells list -all` lists `{$[rpoly]}`, `property {rpoly 0}` fails with `No such cell or bad file number!`), so the token is taken as a plain model name.
- Options: (A) ON copies netgen (the whole token is the model name), OFF the CDL meaning (model `rpoly`); (B) netgen in both modes; (C) the CDL meaning in both modes.
- Recommendation: (A). Netlists written by Magic's `ext2spice` with CDL options carry `$[...]`, so OFF should read them as CDL means; ON keeps NG-READ-06.
- Spec text: the "Models" item now says which name such a token gives is not yet specified (R6-6).

#### R6-7: the pin-list form of `equate classes` (NG-SET-09)
- Status: approved 2026-12-01 (user decision with the recommendation: (A) ON netgen's observable result, OFF pairs the listed pins; after the round-7 capture cases); raised 2026-11-30
- Resolution: (A) `netgen-compat` ON: netgen's observable NG-SET-09 result (cell B keeps its pin names, R6-12 ON); OFF: the listed pins pair element by element (`p` | `y`, `q` | `x`; B's paired pins take A's names, and with `{name index}` A's positions). P7-4 (NG-SET-14 to -16) shows the ON rule for cells with devices: B keeps its names, the lists pair element by element, B's ports are reordered to A's positions, and the pin rows show `**Mismatch**` with `Cell pin lists … altered to match.`; black boxes give NG-SET-09's table. R6-12 is subsumed. `lvs-setup-file` "equate classes".
- Question: after `equate classes "-circuit1 blk" {p q} "-circuit2 blk2" {y x}` (accepted: `Device classes blk and blk2 are equivalent.`), with `blk` ports `p q` and `blk2` ports `x y`, both empty, netgen's pin table for the pair is `(no matching pin)` | `x`, `(no matching pin)` | `x`, `(no matching pin)` | `y`, `(no matching pin)` | `y`, `p` | `(no matching pin)`, `q` | `(no matching pin)`, then `Cell pin lists are equivalent.`; the parent then logs `Flattening instances of blk2 in cell top (1) makes a better match` and matches uniquely with one device per circuit. The intended meaning of the lists is that `p` corresponds to `y` and `q` to `x`. The spec says only that the form renames or renumbers pins.
- Options: (A) ON copies netgen's observable result (the table above), OFF pairs the listed pins (`p` | `y`, `q` | `x`, result 1); (B) netgen in both modes; (C) the intended pairing in both modes.
- Recommendation: (A), after the round-7 capture cases (below) separate the one-entry renaming from the `{name index}` renumbering.
- Spec text: `lvs-setup-file` "equate classes" says how the forms rename and renumber pins is not yet specified (R6-7).

#### R6-8: which cell a `-noflatten` pattern prohibits
- Status: approved 2026-12-01 (user decision with the recommendation: (A) ON the first match in read order, OFF every matching cell (read with R6-21)); raised 2026-11-30
- Resolution: (A) `netgen-compat` ON prohibits only the first matching cell in the netlist's cell read order (Q-LVS-2), and an entry that matches a cell only as a pattern ends the run with `LVS-HIER-007` (R6-21); OFF prohibits every cell that the anchored pattern matches and uses the same pattern match at the per-pair check. `lvs-hierarchy` "Black boxes and flattening prohibitions".
- Question: netgen matches each `-noflatten` name as `^<name>$` against each netlist's cell list and prohibits only the first match, in its cell-list order, which is hash order. A pattern that matches several cells (`sram.*`) therefore prohibits one cell chosen by hashing, and the per-pair check later compares names as plain strings.
- Options: (A) ON prohibits the first match in the netlist's cell read order (the deterministic order of Q-LVS-2, since hash order cannot be copied), OFF prohibits every matching cell and uses the same pattern match at the per-pair check; (B) the first match in read order in both modes; (C) every match in both modes.
- Recommendation: (A).
- Spec text: `lvs-hierarchy` "Black boxes and flattening prohibitions", paragraph "`-noflatten` syntax" (the syntax is settled; the choice of cell cites this row).

### Round 6 notes (standing rules, items settled, items not established)

- Crafted-input limits: none new this round.
- Standing rule, recorded without a decision: the proxy-pin name for which netgen appends a random number (no partner port name) uses the seeded generator of Q-LVS-4 in Hefesto, in both modes, as Q-LVS-29 does for `equate classes -unique`. JSON escaping, the `.json` name for a log name without `.` and empty `devices` lists follow Q-LVS-13's `Resolution:` in both modes; NG-REP-04's `comp.json` (which netgen writes as invalid JSON, `"b"q"`) is a decision deviation under Q-LVS-13.
- Settled by the captures and the pinned fetches this round, and written as spec text (scenarios under existing headings): the group markers of R3-7 b (`(` on the later device's first record, `)` on the earlier device's first record only when both carry markers, a group left open otherwise); the network dump with `M` and `S` (R3-7 e); `lvs-netlist-input` "Quotes" (a quote with no closing partner changes nothing; a double quote after a letter or digit still opens a string when a partner follows); the dropped port named by the zero-valued warning (NG-HIER-07); the symmetry message taken before the arbitrary stage (NG-ALG-04, `property parallel none`); the placeholder warning once per placeholder cell (NG-PDK-01); `(no matching pin)` for an unconnected extra subcell pin (NG-PIN-03); the order of the mismatch report, `Netlists do not match.` and the pin table on a mismatched top pair (NG-PIN-05: the two lines come after the fragments); the JSON pin order, merged `M` and the `1e-6` double form (NG-REP-02, -03); the property-error result without detail lines as a printing rule (NG-RED-04, NG-PROP-06; the causes are R6-4, R6-5); pre-match flattening of empty subcircuits and the `Verify:  cell <file> has no elements …` final line (NG-PROP-10, NG-SET-08, Q-LVS-11); `property derive` uses only declared keys (NG-PROP-11); proxy-pin names; the `-noflatten` syntax; `permute default` declares a pair only where both pins exist.
- Q-LVS-2 set sections and Q-LVS-13 naming (task 3.8): written into `lvs-reports` (the lines between the empty line and `Subcircuit summary:`, pairs without devices, summary class rows, fragment rows, pin rows, the list and JSON orders, the `.json` name and escaping).
- Not established from the fetched text or the captures; each has a capture-case proposal below: whether `par` and `add` exclude each other across two calls for one key and direction; the message (if any) of `permute default` for a class lacking a pin; `equate nodes|elements` during setup (the engine answers `Circuits not being compared!` and success when no pair is queued, but what the Tcl command prints in a setup file is not shown); the `{name index}` renumbering and one-entry renaming of the pin-list `equate classes` form (R6-7); whether `flatten` re-evaluates property expressions; forced pin pairing by name beyond the spec text; the empty pin table and `pins [""]` of NG-REP-04 (names with `%`; under Q-LVS-12 Hefesto writes them literally, so this case cannot be replayed until a capture without `%` shows the same); the R3-7 d `(<flag>)` values (OI-4).

### Round 7 capture-case proposals (for the LVS implementation team to author)

Each is a behavioural description: inputs to write and what to observe. The LVSFLOW workstream of round 6 is authoring cases for forced pin pairing by name, proxy ports, the `-noflatten` syntax, `flatten` re-evaluation and the OI-4 `(<flag>)` value; their texts are recorded in round 7.

| Id (proposed) | Settles | Inputs | Observe |
|---|---|---|---|
| P7-1 | R6-3 grouping | three variants of a series resistor followed by a parallel pair, all values distinct (1k, 2k, 3k), with the parallel pair before and after the series device, and one with two parallel pairs in series | the `circuit2:` value of each property line against a single resistor of known value |
| P7-2 | R6-5 cause | the 2×2 network of NG-RED-04 with one branch changed (1k, 1k against 1k, 2k) so the report check fails and prints | the network dump lines and the compared values |
| P7-3 | R6-4 cause | NG-PROP-06 with only `AS` differing (no flip), then with the flip and no `associate` | whether detail lines appear in each |
| P7-4 | R6-7 | `equate classes` pin-list form: one-entry lists in the same order, in swapped order, and two-entry `{name index}` lists, each on two non-empty black boxes with distinct pin names; `ports` of both cells after each | the pin table and `ports` output |
| P7-5 | `par`/`add` | `property {r} parallel {value add}` then `property {r} parallel {value par}`, and the reverse, on two parallel resistors of 1k and 3k against one resistor | the compared value (4000 or 750) |
| P7-6 | `permute default` | `permute default` with a resistor model cell defined as a subcircuit lacking `end_b` | stdout and stderr of the setup line, and whether its instances permute |
| P7-7 | `equate nodes|elements` in setup | a setup file with `equate nodes {top 0} a {top 1} a` and `equate elements … ` lines | stdout, stderr and the `Error <file>:<line>` lines |
| P7-8 | R6-1 | a card whose first token is an unknown name of mostly non-ASCII bytes, and a net name of the same bytes | whether `appears to be binary` appears and where reading stops |
| P7-9 | quotes | `X1 a b sub p=x"1 + 2"` and a single quote after a letter with a partner later on the line | the parameter token (`describe` or a property error line) |
| P7-10 | the `Verify: cell <c>` name | NG-PROP-10 with the two files swapped, and with `readnet` of a third file before `lvs` | the file name printed |
| P7-11 | pairs without devices | a subcell pair where circuit 2 alone has no devices | whether the summary and a `Netlists …` line appear |
| P7-12 | NG-HIER-07 ordering | ports shorted in the order `Y2 Y1` | the order of names in `Pins … are shorted` |

### Round 6 spec changes (2026-11-30)

Made directly in the living specs on branch `m9-round6-decide`. Scenarios and amendment text only, under existing requirement headings; no heading added, renamed or removed, so tests tag `[req:<heading>]` as before.

| Capability | Requirement | Change | Source |
|---|---|---|---|
| `lvs-reports` | Two-column layout | widths count bytes; scenario "Multi-byte name padded by bytes" | NG-NAME-03 (3.8) |
| `lvs-reports` | Subcircuit summary section | the lines between the empty line and the heading; pairs without devices; scenarios "Lines before the summary heading", "Attempt with an empty circuit", "Summary class rows as captured" | 3.8, Q-LVS-2; NG-HIER-07 |
| `lvs-reports` | Net mismatch report | scenario "Fragment sides of unequal length" | NG-PIN-05 |
| `lvs-reports` | Device mismatch report | scenario "Instance with no partner" | NG-REP-04 |
| `lvs-reports` | Pin table | scenario "Pin rows in netgen's order" | Q-LVS-2 |
| `lvs-reports` | Property error report | scenario "Header only before a missing property" | NG-PROP-11 |
| `lvs-reports` | Structured list result | scenario "List result of a clean pair as captured" | Q-LVS-2 |
| `lvs-reports` | JSON file | `.json` appended to a name without `.`; full JSON escaping; empty `devices`; `(no matching …)` entries; permutable groups; counts after reduction; property value strings; names as stored; set comparison; scenarios "JSON name without an extension", "Quote in a net name", "Merged multiplier and doubles in properties" | Q-LVS-13 `Resolution:`; NG-REP-02..-04 |
| `lvs-comparison-algorithm` | Symmetry resolution | the message comes from the verification before the arbitrary stage; scenario "Symmetry message from before the arbitrary stage" | NG-ALG-04 |
| `lvs-device-reduction` | Parallel combination | scenario "Group left open" | R3-7 b (R4-6) |
| `lvs-device-reduction` | Zero-valued device removal | `<p>` is the dropped port; scenario "Warning names the dropped port" | NG-HIER-07 (R4-6) |
| `lvs-property-matching` | When properties are checked | paragraph "Report check"; scenario "Property error result without detail lines" | NG-RED-04, NG-PROP-06 |
| `lvs-property-matching` | Pin-associated properties | verification-time swap not yet specified | R6-4 |
| `lvs-property-matching` | Series/parallel network reconciliation | `M` and `S` dumped; scenarios "Network dump with a multiplier", "Series merge after a parallel merge" | R3-7 e (R4-6); R6-3 |
| `lvs-netlist-input` | SPICE lexical structure | "Quotes" rewritten as netgen's rule; binary check scope not yet specified; scenarios "Unclosed double quote", "Double quote after a letter" | NG-REP-04 (R4-6); R6-1 |
| `lvs-netlist-input` | SPICE primitive device cards | `$[name]` model name not yet specified | R6-6 |
| `lvs-netlist-input` | Name matching and case sensitivity | scenario "Bytes above 0x7F are compared as bytes" | Q-LVS-3; R6-2 |
| `lvs-hierarchy` | Pre-match flattening | empty subcircuits flattened in both circuits; scenario "Empty subcircuits with different counts" | Q-LVS-11; NG-PROP-10, NG-SET-08 |
| `lvs-hierarchy` | Duplicate and shorted pins | scenario "Ports shorted by a zero-valued removal" | NG-HIER-07 |
| `lvs-hierarchy` | lvs per-pair flow | scenario "Mismatched top pair" | NG-PIN-05 |
| `lvs-hierarchy` | Pin matching | proxy names (Q-LVS-4 for the random case); unconnected extra subcell pin; placeholder warning per cell; scenarios "Unconnected extra pin of a subcell", "Placeholder warning for each cell" | NG-PIN-03, NG-PDK-01 |
| `lvs-hierarchy` | Black boxes and flattening prohibitions | paragraph "`-noflatten` syntax"; scenario "Comment lines of a no-flatten file" | round-4 note; R6-8 |
| `lvs-hierarchy` | Final result | `Verify:  cell <file> …` for a top pair without devices; scenario "Top pair without devices" | NG-PROP-10, NG-SET-08 |
| `lvs-setup-file` | permute command | a pair only where both pins exist | round-4 note |
| `lvs-setup-file` | property topology and derive | only declared keys are used; scenario "Derived area" names the declaration; scenario "Undeclared width and length derive nothing" | NG-PROP-11 |
| `lvs-setup-file` | equate classes | pin-list renaming not yet specified | R6-7 |
| `lvs-command` | LVS status chip | interim rule until `lvs -layout`; scenario "Netlist-file run shown until lvs -layout" | R4-6 / task 3.8 note |

Open-questions and review records changed with them: `LVS.md` Q-LVS-2, -3, -11, -13 and -17 (amendment lines, no `Resolution:` changed); `m9-paraphrase-review.md` (round-6 section). No `Resolution:` line changed.

### Still awaiting the user personally (not approved)
- The clean-room roster attestation (`docs/contributing/cleanroom.md` "LVS roster").
- The outside reviewer of the `hefesto-licensing` mapping table (`docs/contributing/cleanroom.md`).
- The Desktop Beta sign-off (task 20.5).
- R4-1, R4-2, R4-3 and R4-4 (raised 2026-11-28, awaiting the user).
- The `UndoLog::changes_cell_since` addition for the `layout-undo` owner (design "As landed (LVSFLOW, M9 R4)"), pending (approved 2026-12-04, SO-1).
- R6-1 to R6-8 above (raised 2026-11-30, awaiting the user).

### Round 6 integration records (2026-11-30)

Recorded by INTEGRATION of round 6 (branch `m9-round6`), from the reports of the LVSREAD/LVSSETUP, LVSCORE and LVSFLOW workstreams. INTEGRATION never reads netgen or xschem source. The code workstreams numbered their proposals independently of R6-1 to R6-8; they are renumbered here (R6-10 to R6-14 were the LVSREAD workstream's R6-1 to R6-5, and the code comments and test names follow the new numbers).

#### R6-9: crafted-input limits of round 6 (standing rule)
- Status: approved 2026-11-30 (user's standing rule of 2026-11-25: new crafted-input resource limits in both modes are approved with the recommended value; raised by the LVSREAD workstream, recorded by INTEGRATION)
- Resolution: in both `netgen-compat` modes, each lowerable and capped at twice its default, reported as `LVS-READ-028` (the read stops): a Verilog bus width of 1 048 576 bits per range, replication or literal; 16 777 216 elaborated bits (nets plus connection bits) per read; 16 777 216 generate-loop iterations per read; 1 048 576 generate-loop tokens visited per read, counting each iteration's condition, step and body (added by INTEGRATION after the nightly fuzz timeouts of runs 46581552272 and 46607948083: a loop whose condition stays true and whose body elaborates nothing ran millions of iterations); nesting depth 64 (expressions, blocks, generate constructs, macro expansions). Macro expansion bytes and `.ext` `use` reads share the existing `LVS-READ-025` and include-depth caps. Tests in `tests/unit/lvs/read/verilog_reader_test.cpp`; fuzz target `fuzz_lvs_verilog`.
- The LVSCORE and LVSFLOW workstreams and INTEGRATION added no limits.

#### R6-10 to R6-26: behaviours no Q-row covers (round 6)
- Status: approved 2026-12-01 (user decision with the recommendation: each row as implemented, R6-19, R6-22 and R6-23 as amended or extended by the round 6 fix pass; R6-11 replaced by R6-1 (A); R6-14 implemented with `netgen-compat` ON only in round 7; R6-25 (B), the spec in both modes with NG-HIER-07 recorded as a decision deviation unless a round-7 capture shows the behaviour is deliberate); proposed 2026-11-30. Each implemented row follows the standing rule (`netgen-compat` ON copies the black-box capture, OFF does the intended thing) with one regression test per mode where the modes differ.
- Resolution: approved 2026-12-01 with the recommendation, each row as listed below: R6-10, R6-13, R6-15 to R6-18, R6-20, R6-21, R6-24 and R6-26 as implemented; R6-19, R6-22 and R6-23 as amended or extended by the round 6 fix pass (R6-19: the placeholder warning once per placeholder cell, circuit 1's first, both modes; R6-22: subcircuit defaults with ON, instance parameters with OFF, for `lvs` and the setup `flatten` alike; R6-23: `dummy_<n>` takes the next free n); R6-11 withdrawn, replaced by R6-1 (A); R6-12 subsumed by R6-7 (A); R6-14 implemented with `netgen-compat` ON only (a read whose format came from the file's first character skips one file number); R6-25 (B): the spec in both modes (only the zero-valued device is removed), NG-HIER-07 recorded as a decision deviation.
- Rows (recommendation for each: keep as implemented, unless a row says otherwise):
  - R6-10 (NG-READ-01, LVSREAD): ON, a Verilog read after a case-insensitive SPICE read is matched case-insensitively and prints netgen's `A case-insensitive file has been read ...` warning; OFF, Verilog stays case-sensitive.
  - R6-11 (NG-NAME-03, LVSREAD): ON, the binary-input test does not count the bytes of well-formed UTF-8 sequences, so `nét1` is read; OFF, the spec rule (every byte above 0x7F counts). Overlaps R6-1: if R6-1 (A) is approved, the check moves to the first token of an unknown card in both modes and this row is replaced.
  - R6-12 (NG-SET-09, LVSREAD): ON, the name-only pin-list form of `equate classes` keeps cell B's pin names; OFF renames them to A's. Part of R6-7, which decides the whole form.
  - R6-13 (NG-PROP-11, LVSREAD): ON, `property derive` applies only to a cell that declares both keys as properties; OFF derives from every instance carrying them. The `lvs-setup-file` text written by the spec team this round states the ON rule without a mode; if this row is approved, the spec gets an OFF clause in round 7.
  - R6-14 (NG-READ-01, LVSREAD, not implemented): ON, netgen skips one file number after a read whose format came from the file's first character. Needs round 5's format layer and `lvs/cmd readnet`. Recommendation: implement ON only, in round 7.
  - R6-15 (NG-PIN-02, NG-REP-04, NG-RED-03, NG-PIN-05, LVSCORE): ON, a pin whose neighbour is in an illegal class adds nothing to a refinement key or to the Q-LVS-4 signature, so the net class around an illegal device class stays whole; OFF, the spec's coarsest equitable refinement.
  - R6-16 (NG-ALG-04, LVSCORE): ON, the verdict is taken before arbitrary pairing (`Netlists match with 1 symmetry.` with a unique result); OFF, the verdict after arbitrary pairing. The `lvs-comparison-algorithm` text states the ON rule without a mode, as in R6-13.
  - R6-17 (NG-HIER-07, NG-PIN-05, LVSCORE, both modes): the mismatch report lists matched net pairs on a device of an illegal class and does not list matched device pairs next to an illegal net class.
  - R6-18 (NG-PIN-05, NG-HIER-11, -12, NG-PIN-07, LVSFLOW, both modes): a pair that is not equivalent logs `Port matching may fail to disambiguate symmetries.` after `Netlists do not match.`, and an empty NET/DEVICE mismatch report is not written.
  - R6-19 (NG-PDK-01, NG-HIER-11, NG-PIN-07, LVSFLOW): black-boxed pairs are pin-matched as placeholders in both modes; the placeholder warning is written once per circuit with ON, once per pair with OFF.
  - R6-20 (NG-HIER-11, NG-PIN-07, LVSFLOW): the failed-subcell list writes netgen's `<name>\"(<f>)\"` with ON and `<name>(<f>)` with OFF; the structured result keeps `<name>(<f>)` in both.
  - R6-21 (NG-HIER-10, LVSFLOW): ON, a `-noflatten` entry that matches a cell only as a pattern ends the run with `LVS-HIER-007` `No such cell or bad file number!`; OFF applies the anchored pattern as specified (NG-HIER-12 confirms the anchoring). This capture is newer than R6-8's question: R6-8 (A) should be read with it (netgen's per-pair check compares plain strings, and its lookup refuses a pattern-only entry).
  - R6-22 (NG-HIER-13, LVSFLOW): ON, flattening evaluates subcircuit expressions with the subcircuit's own defaults (2, not 6); OFF uses the instance parameters (`lvs-hierarchy` "Flattening semantics" item 4).
  - R6-23 (NG-PIN-03, -08, -09, LVSFLOW, both modes): `(no pin, node is <net1>)` for an unpaired circuit-2 port whose net has a partner, with the proxy on that net; unpaired disconnected circuit-2 ports are listed but change the pins only on the top pair; proxy instance pins go on new parent nets `dummy_<n>`.
  - R6-24 (NG-PROP-10, NG-SET-08, LVSFLOW): pre-match heuristic 1 holds vacuously for classes without children (both modes); with ON the no-elements verdict names circuit 2's netlist file.
  - R6-25 (NG-HIER-07, LVSFLOW/LVSCORE, not implemented, question): netgen's zero-valued removal leaves circuit 1's `buf` with no devices, probably a netgen bug. Options: (A) copy it with ON, OFF removes only the zero-valued device; (B) the spec in both modes and record a deviation. Recommendation: (B), unless a round-7 capture shows the behaviour is deliberate.
  - R6-26 (NG-NAME-02, NG-PIN-04, INTEGRATION): ON, no `Cell <c> (<f>) disconnected node:` line is logged for a cell read from structural Verilog; OFF logs every disconnected port (`lvs-hierarchy` "Preparing a cell pair"). Regression test "Disconnected ports of a Verilog cell are logged only with netgen-compat OFF".
- Not new rows: the LVSCORE proposals for NG-RED-04 / NG-PROP-06 (property errors with no detail lines) and NG-HIER-08 (4000 after a parallel merge) are R6-3 to R6-5 above, still unimplemented and waiting for those rows.

#### R6-27: integration items of round 6
- Status: implemented 2026-11-30 by INTEGRATION; no decision needed
- Resolution: the setup's typed `equate classes` entries now reach the comparison (`RunOptions::equated` to `CompareOptions::equated`; Q-LVS-29 `-unique` identity, side-aware; regression test "Typed equated classes reach the comparison of each pair"); `apply_setup` copies `SetupState::equated` (one additive line in `lvs/cmd`). NG-NAME-03 `comp.out` is a decision deviation under Q-LVS-3 (`COMP_DECIDED`), per R6-2 (A) pending.
- Limit (standing rule, both modes; R6-9): generate-loop tokens per read (condition, step and body of each iteration), default 1 048 576, lowerable, capped at twice the default, `LVS-READ-028`; regression test "Generate-loop tokens are limited per read in both modes".
- Fix (both modes, from the PR's 60 s fuzz job, run 46572617303): a Verilog `generate for` loop whose step leaves the loop variable unchanged ran up to the default limit of 16 777 216 iterations (a fuzz input timed out); it now fails at once with `LVS-READ-028` "Verilog generate for loop does not advance its variable". Regression test "A generate loop that does not advance stops at once in both modes" and the input as a seed of `fuzz_lvs_verilog`.
- R6-10 to R6-26 are added to the "Still awaiting the user personally" list.

### Round 6 fix pass (2026-12-01)

Recorded by the round 6 fix pass (branch `m9-round6`), on the LVS implementation team: it never read netgen or xschem source, on disk or on the web. Nothing below is marked approved except R6-9, which the standing rule of 2026-11-25 covers.

- **R6-9, generate-loop tokens (re-recorded; standing rule, both modes).** An iteration is charged the tokens it visits (condition, step and body) less 64 for each bit or instance it elaborated (`kTokensPerElaboratedItem`); the default stays 1 048 576 per read. Reason: charging the whole span of every iteration capped a productive loop at about 1 M / body tokens iterations (a 65 536-iteration loop with three connections per instance, about 2.6 M tokens, failed with `LVS-READ-028`), so the 16 777 216-iteration limit could never be reached. Loops that elaborate nothing still spend the budget (the fuzz input of run 46572617303 still stops), and a productive loop's visits stay bounded by 64 times the elaborated-bit and device limits. Regression tests "A productive generate loop of 65536 iterations reads in both modes" and "A generate body that visits many tokens per elaborated item is charged". The spec team's line "Crafted-input limits: none new this round." under "Round 6" predates the integration records: the round's limits are R6-9.
- **R6-19 (amended, proposed).** The placeholder warning is written once for each cell that is a placeholder, circuit 1's first, in both modes, as `lvs-hierarchy` "Placeholders" states (ON used to write it for both cells when only one was a placeholder; OFF once per pair). A black-boxed pair still writes two lines (both cells are marked first). The OFF half of the row as first proposed (once per pair) is withdrawn; the spec text now says both modes. Regression test "The placeholder warning names only the cells that are placeholders".
- **R6-22 (extended, proposed).** The setup `flatten` command now evaluates copied expressions as the `lvs` flow does: subcircuit defaults with ON, the instance's parameters with OFF (it used the instance's in both modes; no capture covers the setup command, so ON follows the `lvs` path of NG-HIER-13). One shared evaluator (`flatten_scope`, `evaluate_flattened_value`). Spec: `lvs-hierarchy` "Flattening semantics" item 4 and scenario "Copied expressions per mode". Regression test "flatten evaluates copied expressions per R6-22 in each mode". Both paths read the first property record of a merged instance only.
- **R6-23 (extended, proposed, both modes).** A proxy pin's parent net `dummy_<n>` takes the next free n when the parent already has a net of that name (it was added a second time). Spec `lvs-hierarchy` "Proxy nets"; regression test "A proxy pin's parent net never takes an existing net's name".
- **R6-13, R6-16 (spec OFF clauses).** `lvs-setup-file` "Derived properties" and `lvs-comparison-algorithm` "Symmetry resolution" now state the ON rule under `netgen-compat` ON and the implemented OFF rule, with an OFF scenario each; the rows themselves stay proposed.
- **Pin matching, hardening (both modes).** The circuit-1 partner of each circuit-2 net is built once per pair; the unpaired circuit-2 port pass scanned every matched net per port (ports times nets). Results unchanged (existing NG-PIN-09 test). The rule-2 name pass (`by_name`) is still ports1 times ports2; open item for round 7.
- **R6-28: `M` of a series-merged device in `comp.json` (raised 2026-12-01; approved 2026-12-01 with the recommendation (C): capture a series case in round 7, then ON copies it and OFF counts a series chain once; not yet implemented).** `fragments.cpp` `merged_multiplier` sums `M` over every property record, so two series-merged resistors (`_tag` `+`) report `M = 2`. No capture covers a series merge (NG-REP-02 is parallel). Options: (A) keep the sum over all records in both modes; (B) sum only the records of parallel groups (a series chain counts once) in both modes until a capture shows netgen's value; (C) capture a series case in round 7 (golden-capture.yml), then ON copies it and OFF uses (B). Recommendation: (C).
  - Resolution: (C) a series-merge `comp.json` capture case is authored and captured (golden-capture.yml); then `netgen-compat` ON copies its `M`, and OFF sums `M` over the records of parallel groups only, a series chain counting once. Until the capture is recorded, ON keeps the sum over all records. `lvs-reports` "JSON file".
- **Not changed: black-boxed pairs set `flags.placeholder` on the run's cells.** Each `lvs` command reads its two netlists afresh (`commands.cpp` reads them and moves them into the job), and the run already changes its databases in place (flattening, pin reordering, proxies), so no later run sees the flag.
- **Traceability.** The `lvs/cmp` and `lvs/hier` code comments and the matching tests now cite R6-15 to R6-24 and R6-26.
- **Still awaiting the user personally (not approved), after this pass:** the clean-room roster attestation; the outside reviewer of the `hefesto-licensing` mapping table; the Desktop Beta sign-off (task 20.5); R4-1 to R4-4; the `UndoLog::changes_cell_since` addition (pending; approved 2026-12-04, SO-1); R6-1 to R6-8; R6-10 to R6-26 (R6-19, R6-22 and R6-23 as amended or extended above); R6-28 (raised 2026-12-01).

### User decisions of 2026-12-01 (rounds 4 to 6)

The user approved every pending round-4 and round-6 row with its recommendation on 2026-12-01 ("approve all recommended"); each row's `Status:` line above records the option. Implementation work this creates for later rounds:

- To implement (LVS implementation team, both modes as each row says): R4-1 (A), R4-2 (B), R4-3 (A), R4-4 (B), R6-1 (A) (replacing R6-11), R6-4 (A), R6-6 (A), R6-8 (A), R6-14 (ON only), R6-25 (B) with the NG-HIER-07 deviation, R6-2 (A) NG-NAME-03 deviation recorded.
- Capture cases first (golden-capture.yml), then implement: R6-3, R6-5, R6-7, R6-28.
- Still awaiting the user personally: the clean-room roster attestation; the outside reviewer of the `hefesto-licensing` mapping table; the Desktop Beta sign-off (task 20.5); the `UndoLog::changes_cell_since` addition (approved 2026-12-04, SO-1).

## Round 7 (2026-12-01)

Recorded by the GOLDEN/DECIDE workstream of M9 round 7 (branch `m9-round7-golden`). Team: SIM golden authoring ("either" team) and, for task 3.9, the M8 spec team on the xschem clean-room spec side: xschem was consulted only by web fetch of pinned raw files (`src/scheduler.c`, `src/xschem.tcl` at `4142e6d6`), never onto disk; no netgen source was read; no `src/**` or `schem/**` file was edited. `scripts/check_cleanroom.py` is clean.

### Recordings of the user decisions of 2026-12-01
- R5-2 and R5-3: `docs/decisions/open-questions/SIM.md` Q-SIM-29 and Q-SIM-30, each `Status: approved 2026-12-01` with a `- Resolution:` line (the six items of each row as implemented, both `magic-compat` modes).
- R5-4 ((a), (b), (d), (e) approved; (c) interim, to be re-checked with the task 3.9 captures) and R5-7 (a): `docs/decisions/open-questions/SCHEM.md` Q-SCHEM-80 and Q-SCHEM-81, each `Status: approved 2026-12-01` with a `- Resolution:` line. The re-check against the captures is R7-GOLDEN-1 to R7-GOLDEN-3 below.
- R5-7 (b): append-only amendment line under Q-LVS-32 of `docs/decisions/open-questions/LVS.md` (`ensure_extracted`: a `.ext` stale only by its `tech` or `style` line is re-extracted alone). `lvs-command` scenario "One cell written under another technology" exists (Requirement "Layout netlist from extraction"); `lvs-command` is not edited here.
- No `Resolution:` line changed; amendment lines and new entries only.

### Capture runs (tasks 3.7 SIM part and 3.9)
- Capture: golden-capture.yml runs 46797409189 (61 of 62 cases), 46801097525 (26 re-authored cases), 46802470829 (SCHEM-SIM-04..07, SIM-RES-03 retry), 46803785943 (SIM-RES-03, SIM-NET-02, -12), 46805160454 (the seven layout testbench cases). Verify on a fresh image build: run 46809518871 (all 62 cases match; runs 46806285994 and 46807781960 before it found three time-dependent lines, now masked: Magic's build stamp, a raw `Date:` line, ngspice's transient progress lines).
- Crafted-input limits (standing rule of 2026-11-25): none new this round (this workstream changes no code).

### R7-GOLDEN: xschem-compat ON against the task 3.9 captures (proposed, for SCHEMSIM's next round)
Each row: the captured xschem output differs from the as-implemented behaviour of R5-4 (c) / R5-7 (a) (`schematic-command` "xschem compatibility command"). Recommendation for each: align `xschem-compat` ON with the capture, keep OFF as implemented; one regression test per mode. No code is edited here.
- **R7-GOLDEN-1 (`xschem raw_read`; R5-4 (b), (e)).** Capture (SCHEM-SIM-01, -08, -09): `raw_read <file> [<type>]` returns the load status, `1` on success; with no file argument it returns `0` and loads nothing; for a missing file it returns `0`, prints `raw_read(): failed to open file <file> for reading` on stderr and leaves nothing loaded (`raw loaded` then answers -1). As implemented: the result is empty and a missing file raises `SCHEM-SIM-006` and keeps the results loaded before. Proposed: ON returns `1`/`0` and unloads on failure, without an error; OFF as implemented.
- **R7-GOLDEN-2 (`xschem simulate`; R5-4 (a), R5-7 (a)).** Capture (SCHEM-SIM-09, "Ngspice batch" entry in the foreground): `xschem simulate <callback>` returns an empty result; the callback runs when the simulator ends with nothing loaded (`raw loaded` -1 inside it; the callback's own `raw_read` then loads the run's raw file). As implemented: the result is the job id and the job's result is loaded before the callback. Proposed: ON returns empty and loads nothing before the callback; OFF as implemented.
- **R7-GOLDEN-3 (`xschem raw` formats; R5-4 (c) interim).** Capture (SCHEM-SIM-01, -08): (a) a nested `dc` sweep is one dataset (`raw datasets` 1 for 968 points in SCHEM-SIM-01, 1 for 9 in SCHEM-SIM-08), where the interim rule splits it where the scale reverses; (b) a dataset or point out of range and an unknown vector give values, not errors: `raw points 1` and `raw values v(out) 1` give an empty result, `raw value v(out) 2 1` and `raw value v(out) 99` give `0`, `raw value nosuch 0` an empty result; (c) `raw value` prints 8 significant digits (`0.57142857`, `0.00025905424`), `raw values` prints `%.16g` numbers each followed by one space (`0 0.2857142857142858 ... `), and `raw values <node> -1` prints every dataset; (d) with nothing loaded, `raw rawfile`, `raw vars` and `raw value` raise `No raw file loaded` (the interim rule answers empty or 0 for `rawfile` and `vars`); (e) an unknown subcommand raises `Wrong command`; (f) a successful load prints `Raw file data read: <file>` and `points=<n>, vars=<n>, datasets=<n> sim_type=<type>` on stderr, and each unload `free_rawfile(): clearing data`. Proposed: ON copies (a) to (f) ((f) as console text); OFF keeps the interim rule.
- **Pinned for task 16.2 (spec text, not a row):** `to_eng` gives `131u` (131e-6), `0`, `1`, `-2.5p`, `1k`, `1.235G` (1.234567e9: four significant digits), a non-numeric argument back unchanged (`abc`) and an empty argument empty; `tabulate "W,Del\n1,2.5e-9\n10,3e-9" ,` draws a box-drawing table with a `╞══╪══╡` rule under the first row (SCHEM-SIM-10 `stdout.txt`). The SIM-ENG and SCHEM-SIM texts are open items for the spec owners (task 3.8, 16.2).

### Findings for the code workstreams (no decision needed)
- Magic with the forced `ext2spice` settings of "Layout DUT netlist generation" (SIM-NET-02, run 46803785943): the hierarchical netlist of the restest inverter has no node capacitors in modes `c` and `rc` although its `.ext` has them (`in` 3.4 fF, `out` 94 fF), and `extresist` with the default options outputs 0 of 9 nets when `out` is a port (NL-RES-01 outputs `out` when it is a label only). A Hefesto layout DUT must match this text in replay (SIMLAYOUT; the 14.2 extresist `w=` work).
- ngspice 47-hefesto2 exits with status 139 (crash) on 13 of the 50 malformed decks of SIM-ENG-07 (`exit.csv`); Hefesto's worker isolation covers this on desktop (D-25), the case is M14's.

### Still awaiting the user personally (not approved)
- The clean-room roster attestation (`docs/contributing/cleanroom.md` "LVS roster").
- The outside reviewer of the `hefesto-licensing` mapping table.
- The Desktop Beta sign-off (task 20.5).
- The `UndoLog::changes_cell_since` addition for the exact LVS stale signal (design O2 (b)) (approved 2026-12-04, SO-1).
- New this round, proposed: R7-GOLDEN-1 to R7-GOLDEN-3 above. (R4-1 to R4-4 and every R6 row were approved 2026-12-01 and belong to LVS round 8.)

### Round 7 integration records (2026-12-02)

Recorded by INTEGRATION of round 7 (branch `m9-round7`), from the reports of the SIMLAYOUT, SIMCORE, SCHEMSIM and GOLDEN/DECIDE workstreams. INTEGRATION is on neither LVS team and reads no netgen or xschem source. No Q-row numbers collided at merge (Q-SIM-29, Q-SIM-30, Q-SCHEM-80, Q-SCHEM-81 are new); no diagnostic code collided (`SIM-DECK-023`..`026` from SIMCORE, `SCHEM-SIM-007` from SCHEMSIM, none from SIMLAYOUT).

#### R7-n crafted-input limits (standing rule)
- No workstream and no integration change added a crafted-input limit this round.

#### R7-SIMLAYOUT-1 to R7-SIMLAYOUT-5: layout DUT overlay feed
- Status: approved 2026-12-02 (the recommended option: each as implemented). Same in both `magic-compat` modes (Magic has no such feed); design.md "As landed (SIMLAYOUT; M9 R7)".
- Resolution: as implemented, layout measurement of segment widths (not an `extresist` change).
  - R7-SIMLAYOUT-1: an `extresist` segment's width is measured on the layout (`.res.ext` keeps no geometry): east-west when its rnode points differ at least as much in x as in y, else north-south; the conductor is the net's non-contact tile with a resistance class that overlaps the segment's span most; the width is its extent across; a card's own `w=` wins. Alternative: `extresist` keeps `rr_width` and the layer for the netlister.
  - R7-SIMLAYOUT-2: an rnode is a node `<net>.<suffix>` that ends a `.res.ext` resistor; a killed net's rnodes are named at the first rnode's point on the paint that also reaches the next two rnodes; each rnode keeps its own point.
  - R7-SIMLAYOUT-3: map names are taken on the netlister's layer (the `.ext` node type), else on the first plane's paint.
  - R7-SIMLAYOUT-4: a net `extresist` killed takes its voltage overlay value, op label and probe from its first rnode.
  - R7-SIMLAYOUT-5: the segment thickness is the extraction style's thickness for the layer even when defaulted; zero counts as unknown.

#### R7-SIMCORE-1 to R7-SIMCORE-8: deck preparation and job store
- Status: approved 2026-12-02 (the recommended option). The reference tool is ngspice, so both modes behave the same.
- Resolution: -1 to -5 and -7 as implemented; -6 and -8 by amending the spec text to the implementation (`simulation-analyses-and-results` "Result storage" now says `sim/<job-id>/`; `simulation-netlist-preparation` rule 7 now gives the `SIM-DECK-001` text, scenario "Raw deck with a file found nowhere" with its test in `tests/unit/sim/deck/deck_test.cpp`).
  - R7-SIMCORE-1: an analysis command (`op`, `dc`, `ac`, `tran`, `noise`, `tf`, `pz`, `sp`, `pss`, `disto`) inside a kept `.control` section counts as the deck's analysis, for every deck whose sections are kept.
  - R7-SIMCORE-2: in a schematic source's deck, an `.include`/`.lib` found nowhere is commented out with warning `SIM-DECK-024`; other decks still fail (`SIM-DECK-001`/`-016`). Integration made `prepare_schematic_deck` set it too, so `schematic simulate` behaves as `sim run` (regression test "prepare_schematic_deck comments out unresolved file references").
  - R7-SIMCORE-3: a deck without a PDK looks for relative files in the model folder of every bundled descriptor present in the PDK store.
  - R7-SIMCORE-4: the project folder is the process's working folder; it is resolution rule 6 and the base of a relative `sim dut schematic` path.
  - R7-SIMCORE-5: `job.json` details: plot `type` = analysis prefix of the plot name, `title` = deck title, `netMap` entries `{layoutName, spiceName, simName, rnode, point{usePath,x,y}}`, PDK version `hefesto-bundled-1`, `started` = entering `preparing`.
  - R7-SIMCORE-6 (decision needed): "Result storage" says `simulations/<testbench>/<job-id>/`; design D12 and the code since R4 use `sim/<job-id>/`. Recommendation: amend the spec to `sim/<job-id>/`.
  - R7-SIMCORE-7: a PDK without a bundled descriptor is prepared without one, no error, `set ngbehavior=hsa`.
  - R7-SIMCORE-8: decks that are not schematic sources keep `File not found: <path> (<file>:<line>)` (`SIM-DECK-001`) instead of rule 7's `Cannot find included file <f> (from <file>)`. Recommendation: amend the spec text.

#### R7-SCHEMSIM-1 to R7-SCHEMSIM-6: schematic annotation, probes, graphs, cross-probing
- Status: approved 2026-12-02 (the recommended option: as implemented). Same in both `xschem-compat` modes until the task 3.9 captures are replayed (R7-GOLDEN-1..3 cover the parts the captures already show).
- Resolution: as implemented; the spec paragraphs that named them "proposed" now say approved.
  - R7-SCHEMSIM-1: `spice_get_*` lookup: node voltage `v(<name>)` or `<name>` case-insensitively; `spice_get_voltage(<net>)` in the instance's scope, else the global net; device current the first saved of `i(d)`, `d#branch`, `@d[id]`, `@d[i]`, `@l.d[id]`, `@l.d[i]`, `l.d#branch`; a parameter `@d[p]`, else `@l.d[p]`; `spice_get_node` takes one vector (arithmetic shows `-`, pending SCHEM-SIM-02) and shows a 0 as `0`.
  - R7-SCHEMSIM-2: `schematic probe` gives `v(<vector name>)` for nets and `i(<device>)` for other instances; trace-to-net matches path components to instance names or `x`+name, case-insensitively. Integration wired the same lookup into `sim::probe_vectors`' schematic-net branch (was `CORE-NOTIMPL-009`; test "Probe a schematic net").
  - R7-SCHEMSIM-3: graph rules: a `sim_type`/`rawfile` mismatch or a dataset out of range shows no data; a missing colour repeats the previous one (4 first); expressions are single vectors.
  - R7-SCHEMSIM-4: `schematic annotate on` uses the last `simulate -wait` result, else the newest stored job, returns the job id; a non-op plot without cursor B raises `SCHEM-SIM-006`.
  - R7-SCHEMSIM-5: `xschem annotate_op` takes no arguments, uses loaded op results first, raises `SCHEM-SIM-006` without results (stops a launcher).
  - R7-SCHEMSIM-6: schematic-to-layout cross-probing pairs only pins until the LVS result records name pairs; `SCHEM-SIM-007` is a warning.

#### Integration changes (no decision needed)
- `schematic simulate` now uses the `sim` command's job manager and job store (`sim::job_manager`, `sim::store_job`), so it also writes `job.json` (the R5/R7 SCHEMSIM and SIMCORE open item).
- "Simulate an IHP testbench" prepares the deck now (R7-SIMCORE-1, -2); on the CI legs the xschem data set has no IHP ngspice models, so the commented-out `.lib` leaves the model subcircuits undefined (`SIM-DECK-007`) and the test skips with that reason (macOS xcode-oldest leg of CI run 46815439211). It runs once the ihp-ngspice models are staged in the store.
- Spec scenarios landed from the round's open items: `simulation-netlist-preparation` "Schematic deck with a file found nowhere", "Analysis inside a kept .control section", "Vector names of a two-instance layout DUT (SIM-NET-03)" and an "As implemented (M9 R7)" paragraph under "Model library resolution"; `simulation-ui-and-crossprobe` "Probe of an instance node (SIM-UI-04)" and "Device-current vector names (SIM-UI-04)".

#### Still awaiting the user personally (never marked approved)
- The clean-room roster attestation, the outside reviewer of the `hefesto-licensing` mapping table, the Desktop Beta sign-off (task 20.5), the `UndoLog::changes_cell_since` addition (approved 2026-12-04, SO-1).

#### User decisions of 2026-12-02
The user asked to follow every recommendation of round 7 ("let's follow all recommendation for the decisions"). Recorded here; nothing above changes its `Resolution:` lines from earlier rounds.
- R7-SIMLAYOUT-1 to -5, R7-SIMCORE-1 to -8 and R7-SCHEMSIM-1 to -6: approved as their `Status:` lines above say.
- R7-GOLDEN-1 to R7-GOLDEN-3: Status: approved 2026-12-02 (the recommended option).
  - Resolution: `xschem-compat` ON copies xschem as captured in SCHEM-SIM-01, -08 and -09 (`raw_read` returns `1`/`0` and unloads on failure without an error; `xschem simulate <callback>` returns empty and loads nothing before the callback; `xschem raw` follows (a) to (f) of R7-GOLDEN-3); OFF keeps the behaviour as implemented (R5-4, R5-7 (a)). One regression test per mode. Implementation is the next SCHEMSIM round's (planner's deferred list: "Re-alignment of R5-4 (c) / R5-7 (a) with xschem-compat ON"); until then both modes behave as OFF, which is the R5-4 (c) interim rule.
- No new crafted-input limits.
- Still with the user personally, never marked approved: the clean-room roster attestation, the outside reviewer of the `hefesto-licensing` mapping table, the Desktop Beta sign-off (task 20.5), the `UndoLog::changes_cell_since` addition (approved 2026-12-04, SO-1).

### Round 7 fix pass (2026-12-02)

Recorded by the round-7 fix pass (branch `m9-round7`, PR #163; neither LVS team, no netgen or xschem source read).

#### R7-SIMLAYOUT-6: which dotted nodes are rnodes
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Was: proposed.
  - Resolution: as recommended and implemented: only Magic's generated suffixes make a dotted node an rnode (amends R7-SIMLAYOUT-2).
- Same in both `magic-compat` modes (Magic has no net map).
- Magic keeps the original node name for one node of a split network (`resis/ResRex.c`), so a labelled net `bus.1` ends a `.res.ext` resistor itself, and R7-SIMLAYOUT-2 filed it as an rnode of `bus`. Implemented: a node `<net>.<suffix>` is an rnode only when `<suffix>` is `t`, `n` or `r` followed by digits (the names `extresist` generates). Alternative: build the rnode set from the `.res.ext` `rnode` lines. Recommendation: keep the suffix rule (it amends R7-SIMLAYOUT-2).

#### R7-SIMLAYOUT-7: segment search limit (crafted-input limit)
- Status: approved 2026-12-02 under the standing rule of 2026-11-25 (both modes, the recommended value).
- Resolution: `segment_sizes` stops after 10 000 000 search steps (an index cell or a tile listed in it) per net; the segments left have no width, so the overlay shows their current only.

#### R7-SIMLAYOUT-8: a segment's conductor lies near the segment
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Was: proposed.
  - Resolution: as recommended and implemented: a segment's width comes only from a conductor tile near the segment, searched through the grid index in widening steps up to the segment's length (amends R7-SIMLAYOUT-1).
- Same in both modes.
- R7-SIMLAYOUT-1 took the tile overlapping the span most, however far across it lay (one scan of every tile per segment, N^2 on a long power net). Implemented: the conductor is searched, through a grid index, among the tiles whose closed extent meets the segment's closed bounding box widened across it by a margin of 0, 1, 2, 4, ... units up to the segment's length, stopping at the first margin whose best tile overlaps the whole span (rnodes often sit on a device terminal a few units beside the wire, as in NL-RES-01); a segment no such tile overlaps has no width. Alternative: keep candidates at any distance with an exact but more complex index. Recommendation: approve (a tile farther away than the segment is long carries none of its current).

#### R7-GOLDEN-1 to R7-GOLDEN-3: implementation status
- Approved 2026-12-02 but not implemented this round: `raw_formats(true)`, `raw_read` and `xschem simulate <callback>` still give the OFF behaviour in both modes. Open item for the next SCHEMSIM round (one regression test per mode).

#### Still with the user personally (never marked approved)
- The clean-room roster attestation, the outside reviewer of the `hefesto-licensing` mapping table, the Desktop Beta sign-off (task 20.5), the `UndoLog::changes_cell_since` addition (approved 2026-12-04, SO-1).
## Round 8 (2026-12-01)

Recorded by the LVS spec team (Q-LVS-30) on branch `m9-round8-decide`. The session read netgen 1.5.327 behaviour only through pinned raw web fetches at `93dcda14d36349d0b0ca63168d3cbbab20fe2ece` (`base/spice.c`, `base/hash.c`, `base/objlist.c`), nothing saved to disk, and the committed black-box captures under `tests/golden/LVS/cases/*/expected/`. No code, test or golden input changed.

### Round 8 decision records

- The user's decisions of 2026-12-01 ("approve all recommended") are recorded: each of R4-1 to R4-4, R6-1 to R6-8, the R6-10 to R6-26 block and R6-28 now carries a `- Resolution:` line stating the approved option, next to its unchanged `Status:` line. R6-11 is withdrawn (replaced by R6-1 (A)); R6-12 is subsumed by R6-7 (A).
- The "Still awaiting the user personally" lists of rounds 5 and 6 and of the round 6 fix pass are history. From 2026-12-01 R4-1 to R4-4, R6-1 to R6-8, R6-10 to R6-26 and R6-28 are no longer awaiting the user. Still with the user personally (never marked approved here): the clean-room roster attestation (`docs/contributing/cleanroom.md` "LVS roster"); the outside reviewer of the `hefesto-licensing` mapping table; the Desktop Beta sign-off (task 20.5); the `UndoLog::changes_cell_since` addition for the `layout-undo` owner (approved 2026-12-04, SO-1).
- `LVS.md` amendment lines (`Status: approved 2026-12-01` plus a `Resolution (amendment …)` line, no existing `Resolution:` changed): Q-LVS-2 (R4-3, R6-8), Q-LVS-3 (R6-2), Q-LVS-11 (R6-25), Q-LVS-13 (R6-28).

### Round 8 proposed rows (not approved; for the user)

Behaviours no approved row fixes, met while writing the approved rows as spec text. Each follows the standing rule (`netgen-compat` ON copies a capture where one exists, OFF does the intended thing); the specs cite them as proposed.

#### R8-1 (was R8-DECIDE-1): file number after a failed read
- Status: approved 2026-12-02 (user: follow every recommendation of the round-8 decisions; option (A)); proposed 2026-12-01 (LVS spec team, round 8)
- Question: R6-14 makes a read whose format came from the file's first character skip one file number with `netgen-compat` ON (NG-READ-01: 5 after 3, then 7). NG-READ-01's two failing reads (`don't know type of file`, a missing file) are its last commands, so no capture shows whether a failed read uses up a number.
- Options: (A) a failed read takes no file number, in both modes; (B) capture a failing read followed by a good one first, then ON copies it.
- Recommendation: (A) now, with (B)'s capture added to the next capture batch. Spec: `lvs-netlist-input` "Format selection" paragraph "File number after first-character detection".
- Resolution: (A), as recommended; implemented in both modes (`lvs/setup/read.cpp`; test "R8-1: a failed setup read takes no file number in both modes"); capture P8-3 stays proposed.

#### R8-2 (was R8-DECIDE-2): the bins-used count of the `cells` header
- Status: approved 2026-12-02 (user: follow every recommendation of the round-8 decisions; option (A)); proposed 2026-12-01 (LVS spec team, round 8)
- Question: R4-3 (A) prints netgen's header `Hash table: <u> of 1000 bins used; <n> cells total (<r> per bin)`. `<u>` is the number of netgen's 1000 name-hash bins that hold a cell, which depends on netgen's hash function; Q-LVS-2 does not copy hash order. Every committed capture has `<u>` = `<n>` (no two cell names in one bin).
- Options: (A) `<u>` = min(`<n>`, 1000) and `<r>` = `<n>`/`<u>` with `%.2f` (`0.00` for an empty database), in both modes; (B) copy netgen's name hash for this count only, with `netgen-compat` ON.
- Recommendation: (A); the count carries no information for a user, and (A) agrees with every capture. Spec: `lvs-setup-file` "Query and output commands available to setup files".
- Resolution: (A), as recommended; implemented in both modes (`lvs/setup/query.cpp` `hash_header`).

### Round 8 spec changes (2026-12-01)

Made directly in the living specs on branch `m9-round8-decide`. Requirement text and scenarios under existing requirement headings; no heading added, renamed or removed, so tests tag `[req:<heading>]` as before. "proposed row R6-n" citations of approved rows now read "R6-n".

| Capability | Requirement | Change | Row |
|---|---|---|---|
| `lvs-netlist-input` | Format selection | paragraph "File number after first-character detection" (ON skips one number; a failed read takes none); scenario "First-character detection skips a file number" | R6-14 (ON only); R8-1 |
| `lvs-netlist-input` | Name matching and case sensitivity | scenario "Bytes above 0x7F are compared as bytes": both modes, NG-NAME-03 pin table and result a decision deviation | R6-2 |
| `lvs-netlist-input` | SPICE lexical structure | "Binary input" rewritten: first token of an unknown card only, both modes, every byte above 0x7F counts (R6-11 withdrawn); scenarios "Non-ASCII net names are not checked", "Unknown card of mostly non-ASCII bytes" | R6-1 |
| `lvs-netlist-input` | SPICE primitive device cards | `$[name]`: ON the whole token, OFF model `name`; scenario "CDL model token per mode" | R6-6 |
| `lvs-setup-file` | Cell reference syntax | paragraph "`-current`"; scenario "-current after a library read in a setup file" | R4-1 |
| `lvs-setup-file` | Query and output commands available to setup files | `cells` printed form (header, `Cell:` lines, read order, primitives counted not listed); "Reads during setup": `readnet`/`readlib` through the sandbox, `writenet` refused with `writenet: not available while a setup file is evaluated`; scenarios "Printed cells list", "Printed cells list of an empty database", "readlib in a setup file, writenet refused" | R4-2, R4-3; R8-2 |
| `lvs-setup-file` | equate classes | pin-list pairing per mode (OFF pairs element by element; ON NG-SET-09, other shapes after capture P7-4); scenario "Pin-list form per mode" | R6-7 (R6-12) |
| `lvs-setup-file` | property topology and derive | "proposed row" dropped | R6-13 |
| `lvs-device-reduction` | Zero-valued device removal | paragraphs "Port-to-port devices in circuit 2" and "Only the zero-valued device is removed"; scenarios "Other devices stay after the removal", "Port-to-port device in circuit 2 per mode" | R4-4, R6-25 |
| `lvs-property-matching` | Pin-associated properties | verification-time swap per mode; scenario "Flipped device with associated areas per mode" | R6-4 |
| `lvs-property-matching` | Series/parallel network reconciliation | paragraphs "A series merge after a parallel merge" (ON sums, OFF electrical; other shapes after P7-1) and "Networks that reduce to one device under `property default`" (ON NG-RED-04, OFF clean; cause after P7-2); scenario "Series merge after a parallel merge" completed; new scenario "Two series branches in parallel under property default" | R6-3, R6-5 |
| `lvs-hierarchy` | Black boxes and flattening prohibitions | `-noflatten` per mode (ON: pattern-only entry `LVS-HIER-007`, first match in read order, plain-string check; OFF: every match, pattern check); scenarios "A pattern entry per mode", "First match in read order with netgen-compat ON" | R6-8, R6-21 |
| `lvs-hierarchy` | Flattening semantics; Pin matching | "proposed row" dropped | R6-19, R6-22, R6-23 |
| `lvs-comparison-algorithm` | Symmetry resolution | "proposed row" dropped | R6-16 |
| `lvs-reports` | JSON file | `M` of a merged device per mode (OFF a series chain counts once; ON after the series capture, the sum until then); scenario "Multiplier of a series merge with netgen-compat OFF" | R6-28 |

`openspec validate --all --strict`: 178 passed, 0 failed. No `Resolution:` line changed.

### Round 8 captures (task 3.8)

The decision table assigns the authoring of capture inputs to the LVS implementation team (task 3.5; design D3, GOLDEN row), so the round-8 LVSCORE workstream (branch `m9-round8-lvscore`) authored the cases and dispatches `golden-capture.yml`; this team records the captured texts. At the time of writing that branch held 24 new cases with inputs only (no `expected/`):

| Case | Settles |
|---|---|
| NG-PROP-13, NG-PROP-14, NG-PROP-15 | P7-1, R6-3 grouping |
| NG-RED-07 | P7-2, R6-5 cause |
| NG-PROP-16, NG-PROP-17 | P7-3, R6-4 cause |
| NG-SET-14, NG-SET-15, NG-SET-16 | P7-4, R6-7 other list shapes and `{name index}` |
| NG-SET-17, NG-SET-18 | P7-5, `par`/`add` across two calls |
| NG-SET-19 | P7-6, `permute default` message |
| NG-ALG-08 | P7-7, `equate nodes|elements` in setup |
| NG-NAME-04 | P7-8, R6-1 |
| NG-READ-14 | P7-9, quotes |
| NG-HIER-14, NG-HIER-15 | P7-10, the `Verify:  cell <c>` name |
| NG-HIER-16 | P7-11, pairs without devices |
| NG-HIER-17 | P7-12, NG-HIER-07 ordering |
| NG-REP-06 | R6-28 series `M` |
| NG-HIER-18 | `flatten` re-evaluation (setup command) |
| NG-PIN-10 | forced pin pairing by name |
| NG-REP-07 | NG-REP-04 without `%` |
| NG-PROP-18 | R3-7 d `(<flag>)` values (OI-4) |

Captured texts recorded this round: see "Round 8 capture texts" below.

### Round 8 capture texts (task 3.8)

Read from `golden-capture.yml` run 46793954631 (dispatched by LVSCORE on `m9-round8-lvscore`, conclusion success), artifact `golden-expected`, read-only; LVSCORE commits the `expected/` folders on its branch, this branch does not. Each text is written as a spec scenario under an existing heading.

| Case | Captured (netgen 1.5.327) | Recorded in | Row |
|---|---|---|---|
| NG-PROP-13 | 1k in series with 2k ∥ 3k against one 1k: ` value circuit1: 1000   circuit2: 545.455   (delta=58.8%, cutoff=1%)` | `lvs-property-matching` "Series/parallel network reconciliation", scenario "Series and parallel network against one resistor" | R6-3 (ON value); R8-3 |
| NG-PROP-14 | 2k ∥ 3k in series with 1k against one 1k: `circuit2: 545.455` | same paragraph | R6-3 |
| NG-PROP-15 | 1k ∥ 2k in series with 3k ∥ 6k against one 1k: `Merged 2 parallel devices.`, `r (4->1)`, `circuit2: 500   (delta=66.7%, cutoff=1%)` | scenario "Two parallel pairs in series against one resistor" | R6-3 |
| NG-RED-07 | NG-RED-04 with one branch 1k + 2k: ` value circuit1: 285.714   circuit2: 1000   (delta=111%, cutoff=1%)`, no network dump | scenario "Unequal branch under property default" | R6-5 |
| NG-PROP-16, -17 | associations and no flip: the `AS` line prints; the flip without associations: `AD` and `AS` lines print | "Pin-associated properties" | R6-4 (confirms) |
| NG-SET-14, -15, -16 | `equate classes` pin lists on cells with devices: rows `q` \| `y **Mismatch**`, `p` \| `x **Mismatch**` (swapped lists: `q` \| `x **Mismatch**`, `p` \| `y **Mismatch**`), `Cell pin lists for blk and blk2 altered to match.`, `Circuits match uniquely.`; `ports` of `blk2` afterwards `x y`, `y x`, `x y` | `lvs-setup-file` "equate classes", scenario "Pin-list form on cells with devices, netgen-compat ON" | R6-7 (ON rule) |
| NG-SET-17, -18 | `{value add}` then `{value par}`: 750; the reverse: 4000 (the later call wins) | "property series and parallel controls" | not established (round 4/6), settled |
| NG-SET-19 | `permute default` on a resistor-class cell without `end_b`: `No such pin end_b in model rmod` on stdout, once per netlist; the swapped instances then fail pin matching | "permute command" | settled |
| NG-ALG-08 | `equate nodes` in setup: `Cell has no nodes.`; `equate elements`: `Equate elements:  cell R1 and/or R1 has no elements.`; both on stderr, no `Error` line | `lvs-comparison-algorithm` "Forced equivalences", scenario "equate nodes and elements in a setup file" | settled |
| NG-NAME-04 | unknown card `ééx a b`: `Input file "input/card.spice" appears to be binary. . . bailing out` on stderr, read returns 0 with the cards before it; a net `ééx` in another file is read | `lvs-netlist-input` "SPICE lexical structure", scenarios "Unknown card of mostly non-ASCII bytes", "Non-ASCII net name in a later file" | R6-1 (confirms) |
| NG-READ-14 | `p=x"1 + 2"` and `q=y'1 + 2'` both become unresolved expressions; a string in the type-mismatch line is printed in double quotes: ` q circuit1: (unresolved expression)   "z"  (property type mismatch)` | `lvs-property-matching` "Value types and promotion" | settled (string form); the token text itself is not shown, so "Quotes" stays as written |
| NG-HIER-14, -15 | `Verify:  cell input/a.spice …` with the files swapped; `input/b.spice` after a third file was read first | `lvs-hierarchy` "Final result" | R6-24 (confirms circuit 2's file) |
| NG-HIER-16 | circuit 2's `sub` alone without devices: disconnected-node lines, then `Class sub (0):  Merged 1 parallel devices.`, no summary, no `Netlists …` line; final `Circuits match uniquely.` | `lvs-reports` "Subcircuit summary section" (disconnected-node lines before merge lines; scenario "Attempt with an empty circuit" now cites NG-HIER-16, since NG-HIER-07's empty `buf` is the R6-25 deviation) | settled |
| NG-HIER-17 | ports `A Y2 Y1`: `Warning: zero-valued device connects port Y1 …`; `Pins Y1 and Y2 are shorted in cell buf (0)` | `lvs-hierarchy` "Duplicate and shorted pins" | settled (later port named first) |
| NG-HIER-18 | setup `flatten class`: `v circuit1: 2   circuit2: 6` (subcircuit default) | `lvs-hierarchy` "Flattening semantics" item 4 | R6-22 (confirms ON) |
| NG-PIN-10 | forced pin matching of a black-boxed pair: `C` listed twice as `(no matching pin)` \| `C`, `B` once | `lvs-hierarchy` "Pin matching" | R8-4 |
| NG-PROP-18 | `pin x connections are tied together (0)`, `pin n1 connections are no connects (1)` | `lvs-property-matching` "When properties are checked" | OI-4 confirmed |
| NG-REP-06 | two series-merged 1k against one 2k: `Netlists match uniquely.`, `comp.json` without a `properties` key | `lvs-reports` "JSON file" | R6-28 not settled (no property error, so no `M` shown) |
| NG-REP-07 | NG-REP-04 without `%`: the pin table is still empty (`Cell pin lists are equivalent.`) and JSON `pins` are `[""]` | not written | `%` is not the cause; the cause is not established |

Still missing (deferred): the cause of NG-REP-04/-07's empty pin table; the file number after a failed read (R8-1); netgen's grouping for shapes P7-1 did not cover (R8-3). Proposed next captures (for the LVS implementation team): P8-1 withdrawn in the round-8 fix pass (NG-REP-08 is that case and settles R6-28 ON); P8-2 NG-REP-07 without the `"` and with equal device counts; P8-3 `readnet` of a file of unknown type, then of a file detected by suffix; P8-4 a series chain against a parallel pair (R8-3).

#### R8-3 (was R8-DECIDE-3): compared value of a merged network the captures do not cover
- Status: approved 2026-12-02 (user: follow every recommendation of the round-8 decisions; option (A)); proposed 2026-12-01 (LVS spec team, round 8)
- Question: R6-3 (A) and R6-5 (A) make `netgen-compat` ON copy netgen's compared value. The captures show two behaviours: against a single resistor every record of the network is combined by the par rule (NG-PROP-13 to -15, NG-RED-07), against a series chain every record is summed (NG-HIER-08). Shapes no capture shows need a rule.
- Options: (A) ON: the par rule over every record when the partner holds one record, the sum when the partner's records carry a series marker; OFF the electrical value (both as specified now); (B) capture P8-4 and further shapes first and keep (A) until then.
- Recommendation: (A) now, with (B)'s captures added. Spec: `lvs-property-matching` "Series/parallel network reconciliation".
- Resolution: (A), as recommended; implemented in both modes (round 9, branch `m9-round9-lvs-core`): with `netgen-compat` ON a side whose partner's records carry a series marker (read before any record merge) is summed over every record, each record counting `M` x `S` times in series (`lvs/prop/properties.cpp` `fold_counts`, `prop::carries_series_marker`); against a single record the par rule over every record (NG-PROP-13 to -15); OFF the electrical value (R8-10). Capture P8-4 (NG-PROP-19 to -23, run 46933453545) agrees with (A) in every shape: a parallel pair against a chain is summed too (9000 against 2000, either circuit). NG-HIER-08 and NG-PROP-19 to -23 replay their `comp.out`; NG-HIER-08 left `COMP_DEFERRED`. Tests "R8-3: ..." in `tests/unit/lvs/prop/properties_test.cpp` (the ON one fails without the fix). How a record read with `M` > 1 counts in the sum is the proposed row R9-CORE-1.

#### R8-4 (was R8-DECIDE-4): unpaired circuit-2 pins of a placeholder pair listed twice
- Status: approved 2026-12-02 (user: follow every recommendation of the round-8 decisions; option (A)); proposed 2026-12-01 (LVS spec team, round 8)
- Question: in forced (by-name) pin matching of a placeholder pair, netgen 1.5.327 lists each circuit-2 pin with no partner twice as `(no matching pin)` | `<pin>` (NG-PIN-10, NG-SET-09); circuit-1 pins once. The spec lists each pin once.
- Options: (A) ON lists them twice as captured, OFF once; (B) once in both modes (a deviation for NG-PIN-10 and NG-SET-09).
- Recommendation: (A), the standing rule. Spec: `lvs-hierarchy` "Pin matching" paragraph "Forced mode".
- Resolution: (A), as recommended; implemented by INTEGRATION in `lvs/hier/pins.cpp` (ON: twice when each cell is a placeholder or holds no device, which also covers NG-SET-09's empty cells; OFF once); tests "R8-4: ..." in `tests/unit/lvs/hier/round8_test.cpp`. NG-PIN-10 and NG-SET-09 stay in `COMP_DEFERRED` for other differences (the top proxy net `dummy_4`; the pre-match flatten of `blk2`).

Still with the user personally after this round (never marked approved here): the clean-room roster attestation; the outside reviewer of the `hefesto-licensing` mapping table; the Desktop Beta sign-off (task 20.5); the `UndoLog::changes_cell_since` addition (approved 2026-12-04, SO-1). Proposed for the user: R8-1 to R8-4.

### Round 8 integration records (2026-12-01)

Recorded by INTEGRATION of round 8 (branch `m9-round8`), from the reports of the DECIDE, LVSREAD/LVSSETUP, LVSCORE and LVSFLOW workstreams. INTEGRATION never reads netgen or xschem source. The workstreams numbered their proposals independently (R8-DECIDE-n, R8-READ-n, R8-CORE-n, R8-FLOW-n); they are renumbered R8-n here, and the specs, code comments and test names follow the new numbers. R8-1 to R8-4 are the spec team's rows above; R8-2 also covers the LVSREAD row with the same rule (was R8-READ-3).

#### R8-5: `instanced` count of a cell called before its definition (was R8-READ-1)
- Status: approved 2026-12-02 (user: follow every recommendation of the round-8 decisions; option (A)); proposed 2026-12-01 (LVSREAD, standing rule; implemented)
- Question: NG-READ-03 prints `Cell: res2 (instanced 0 times)` for a cell called once while it was a placeholder. No row says whether those calls count.
- Options: (A) `netgen-compat` ON leaves out the calls made before the definition (`Cell::calls_before_definition`), OFF counts every instance; (B) leave them out in both modes.
- Recommendation: (A), the standing rule. Spec: `lvs-setup-file` "Query and output commands available to setup files". Tests: `read_r8_test.cpp` (R4-3 NG-READ-03 cases).
- Resolution: (A), as recommended; implemented (R4-3 `cells` tests).

#### R8-6: a class instanced inside itself (was R8-READ-2)
- Status: approved 2026-12-02 (user: follow every recommendation of the round-8 decisions; option (A)); proposed 2026-12-01 (LVSREAD, standing rule; implemented)
- Question: NG-READ-07 shows netgen printing `Fatal: Class "<c>" is instanced inside of itself!`, stopping the read, keeping what it read and succeeding, with no `Missing .ENDS` or summary line.
- Options: (A) ON copies the capture, OFF fails the read and rolls it back (the earlier behaviour of both modes); (B) fail and roll back in both modes.
- Recommendation: (A). Spec: `lvs-netlist-input` "SPICE subcircuit calls and placeholders" ("Rejected calls"). Tests: `R8-6: …` in `spice_reader_test.cpp`.
- Resolution: (A), as recommended; implemented (`R8-6: ...` tests).

#### R8-7: tolerance of `property add {key double}` (was R8-READ-4)
- Status: approved 2026-12-02 (user: follow every recommendation of the round-8 decisions; option (A)); proposed 2026-12-01 (LVSREAD, standing rule; implemented)
- Question: the spec table gives `{key double}` tolerance 0.01; netgen prints `cutoff=0%` for it (NG-HIER-13, NG-PROP-16, NG-PROP-17, NG-HIER-18).
- Options: (A) tolerance 0 with ON, 0.01 with OFF; (B) 0 in both modes.
- Recommendation: (A). This also changes PDK setups that declare `{k double}` under ON; NG-PDK-01 to -03 are re-checked on the CI golden leg. Spec: `lvs-setup-file` "property add and type declarations". Tests: `R8-7: …` in `property_test.cpp`.
- Resolution: (A), as recommended; implemented (`R8-7: ...` tests); NG-PDK-01 to -03 are re-checked on the CI golden leg.

#### R8-8: indices of `{name index}` pin lists count from 1 (was R8-READ-5)
- Status: approved 2026-12-02 (user: follow every recommendation of the round-8 decisions; option (A)); proposed 2026-12-01 (LVSREAD; implemented, both modes)
- Question: NG-SET-16 shows netgen accepting `{p 2} {q 1}` on a two-pin cell; the round-3 code counted from 0. A pin listed twice was renamed twice and left another pin unplaced.
- Options: (A) indices count from 1 in both modes; 0, an index above the pin count, a repeated index or a pin listed twice give `No pin order information  for the cell.`; (B) count from 0 with OFF.
- Recommendation: (A). Spec: `lvs-setup-file` "equate classes". Tests: `commands_test.cpp`, `R6-7: …` cases.
- Resolution: (A), as recommended; implemented in both modes.

#### R8-9: the `Parallelized instances disagree on pin connections` lines (was R8-CORE-1)
- Status: approved 2026-12-02 (user: follow every recommendation of the round-8 decisions; option (A)); proposed 2026-12-01 (LVSCORE, standing rule; implemented)
- Question: NG-PROP-12 and NG-PROP-18 print the block without the `<i1> vs. <i2>:` header and name each pin by its net.
- Options: (A) ON copies the captures, OFF keeps the header and the class pin name; (B) the capture's form in both modes.
- Recommendation: (A). Spec: `lvs-property-matching` "When properties are checked". Tests: `properties_test.cpp` ("Pin-connection lines …").
- Resolution: (A), as recommended; implemented (`Pin-connection lines ...` tests).

#### R8-10: how R6-3 OFF reads a merged network (LVSCORE fold rule)
- Status: approved 2026-12-02 (user: follow every recommendation of the round-8 decisions; option (A)); proposed 2026-12-01 (LVSCORE; implemented, OFF only; R6-3 (A) is approved, the exact OFF rule is new)
- Question: R6-3 (A) makes OFF reduce a merged network electrically; the marker reading is not fixed by the row.
- Options: (A) before any record merge, `M` and `S` folded into each record; a record without a marker is in parallel with the record before it; a series marker starts a new term of the branch; a group-open marker starts a new branch in parallel with the branches before it; when two values can be neither joined nor kept equal, the reconciliation is used; (B) another reading to be specified.
- Recommendation: (A) (`prop::fold_topology`; NG-HIER-08 OFF gives 1666.67; the 2x2 network of R6-5 matches). Spec: `lvs-property-matching` "Series/parallel network reconciliation". Tests: `R6-3: …` in `tests/unit/lvs/prop/`.
- Resolution: (A), as recommended; implemented, OFF only (`R6-3: ...` tests).

#### R8-11: `M` in `comp.json` for a class that declares no `M` (was R8-FLOW-1)
- Status: approved 2026-12-02 (user: follow every recommendation of the round-8 decisions; option (A)); proposed 2026-12-01 (LVSFLOW; implemented, both modes)
- Question: two parallel resistors (a class without an `M` property) reported `(no matching parameter)` for `M` in `comp.json` and the list result, while `comp.out` prints the merged count. No capture shows netgen's value.
- Options: (A) report the merged count (default 1 per record) in both modes; (B) keep `(no matching parameter)`.
- Recommendation: (A). Spec: `lvs-reports` "JSON file". Test: "The merged multiplier is reported for a class that declares no M".
- Resolution: (A), as recommended; implemented in both modes.

#### R8-12: setup-file read limit (standing rule)
- Status: approved 2026-12-01 (user's standing rule of 2026-11-25: new crafted-input resource limits in both modes are approved with the recommended value; raised by LVSREAD, recorded by INTEGRATION)
- Resolution: in both `netgen-compat` modes one setup evaluation makes at most 256 `readnet`/`readlib` reads (`kSetupReadLimit`, `SetupContext::read_limit`, lowerable, capped at 512); a bad value is `LVS-SETUP-008`, a read past the limit an `LVS-SETUP-006` line error. Spec: `lvs-setup-file` "Setup evaluation is bounded and cancellable". Tests: "R4-2: the reads of one setup evaluation are limited, …".

#### Approved rows: implementation state after round 8
- Implemented in both modes as approved: R4-1 (A), R4-2 (B) (`writenet` keeps its earlier refusal text, as the spec says; INTEGRATION grants the setup sandbox the absolute folders of the netlist and the setup file), R4-3 (A), R4-4 (B) (INTEGRATION wired `netgen_compat` into `lvs/hier/prepare.cpp`), R6-1 (A), R6-2 (A), R6-4 (A), R6-6 (A), R6-7 (A) (R6-12 subsumed), R6-8 (A), R6-14 (ON only), R6-25 (B) (NG-HIER-07 and NG-HIER-17 in `COMP_DECIDED`).
- R6-3 (A) and R6-5 (A): OFF implemented (R8-10); ON matches NG-PROP-13 to -15 but not NG-HIER-08 (netgen 4000, Hefesto 400) and not NG-RED-04/-07 (the cause of the failing check is not shown). Left open with these captures in `COMP_DEFERRED`; needs P8-4 and a NG-RED-04 variant (tolerance 100 % or `property parallel none`).
- R6-28 (C): OFF implemented; ON keeps the sum over every record. NG-REP-08 shows netgen writing the compared doubles of a series pair (`2000.0`, `3000.0`) and no `M` (the `M` values agreed), so netgen's series `M` is still not shown. Left open; needs P8-1 with an `M` mismatch.
- R8-4 (proposed): not implemented (NG-PIN-10 stays in `COMP_DEFERRED`); `lvs/hier/pins.cpp` lists each unpaired circuit-2 pin once in both modes.
- R8-3 (proposed): the ON sum against a series chain is not implemented (NG-HIER-08 above).
- Rule-2 pin name pass (`by_name`): linear in both modes (LVSFLOW), the hardening item of the round-6 fix pass is closed.

Still with the user personally (never marked approved here): the clean-room roster attestation; the outside reviewer of the `hefesto-licensing` mapping table; the Desktop Beta sign-off (task 20.5); the `UndoLog::changes_cell_since` addition (approved 2026-12-04, SO-1). Proposed for the user: R8-1 to R8-11.

### Round 8 integration records, second pass (2026-12-02)

- The user approved every recommendation of the round-8 decisions on 2026-12-02: R8-1 to R8-11 are approved with option (A) (Status and Resolution lines above). R8-12 was approved on 2026-12-01 under the standing rule. The "Proposed for the user" notes above are superseded.
- R8-4 (A) is now implemented (`lvs/hier/pins.cpp`; ON lists an unpaired circuit-2 pin twice when each cell of the pair is a placeholder or holds no device, OFF once). R8-3 (A) stays open with `netgen-compat` ON for a series-chain partner (NG-HIER-08), for the LVS implementation team in round 9.
- `fuzz_lvs_verilog` (CI runs 46815599428 and the nightly fuzz on main 46795825588): in its default-limit mode the harness also lowers the generate-loop iterations to 16384. The seed `timeout_elaborated_bits.v` (a `for` loop whose condition `!i < 3` is always true) took 9.8 s per input in a Debug build with 1048576 elaborated bits; it now takes about 1 s. The reader stays bounded by its limits at their defaults; each iteration costs about 70 µs in a Debug build, which is a performance item for LVSREAD (no new limit).
- Still with the user personally (never marked approved here): the clean-room roster attestation; the outside reviewer of the `hefesto-licensing` mapping table; the Desktop Beta sign-off (task 20.5); the `UndoLog::changes_cell_since` addition (approved 2026-12-04, SO-1).

### Round 8 fix pass (2026-12-02)

Recorded by the round-8 fix pass (branch `m9-round8`, LVS implementation team; no netgen or xschem source read, Q-LVS-30), from the review of PR #162.

- R6-28 (C), ON half implemented: NG-REP-08 (two series-merged 1k against one 3k, `-json`, run 46797821327) lists only `value` for the pair and no `M`, while NG-REP-02 shows netgen listing a parallel pair's `M` (2 against 1); so netgen's `M` of a series chain agrees with the single device's 1, and a series chain counts once. `merged_multiplier` (`lvs/hier/fragments.cpp`) now skips series-joined records in both modes; tests "The merged multiplier of a series chain counts the chain once with netgen-compat ON" and "A series pair against one device of another value reports no M in either mode". `lvs-reports` "JSON file" states both modes; the scenario "Multiplier of a series merge with netgen-compat OFF" is now "Multiplier of a series merge" (either mode), with the new scenario "Series merge against a device of another value". This supersedes the round-8 integration notes that R6-28 ON keeps the sum and needs P8-1; P8-1 is withdrawn. NG-REP-08 stays deferred for its compared `value` (netgen writes the merged 2000.0, Hefesto the first record's 1000).
- R8-4 covers a forced placeholder pair. The implementation also lists the unpaired circuit-2 pins twice, with `netgen-compat` ON, for two defined cells without devices matched without `-force` and without a partition (NG-SET-09). No approved row covers that path, so it is the proposed row R8-13 below; the spec paragraph moved out of "Forced mode" into its own paragraph of `lvs-hierarchy` "Pin matching", with the scenario "Unpaired pins of empty cells matched without a partition".
- R8-14 (standing-rule limit) below replaces the `fuzz_lvs_verilog` harness override of the round-8 second pass: the harness's default-limit mode uses the reader's defaults again, except the elaborated bits per read (1048576).
- The code and test comments that still called the approved rows R6-18 to R6-26 and R8-5 to R8-11 "proposed" now cite the plain row ID. `LVS.md` carries amendment lines for R8-1 to R8-14 (Q-LVS-2, -6, -17, -19, -28, -36).
- R8-1's test now also covers a read that fails after content detection (`don't know type of file`), in both modes.

#### R8-13: unpaired circuit-2 pins of cells without devices matched without a partition
- Status: proposed 2026-12-02 (LVS implementation team, round-8 fix pass; standing rule: `netgen-compat` ON copies the capture; implemented; awaiting the user)
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation): option (A).
- Resolution: (A), as recommended; with `netgen-compat` ON each unpaired circuit-2 pin is listed twice whenever each cell of the pair is a placeholder or holds no device, on every matching path (forced or not, with or without a partition); OFF once; an unpaired circuit-1 pin once in both modes. Implemented in `lvs/hier/pins.cpp` (`twice`); tests "R8-13: ..." in `tests/unit/lvs/hier/round8_test.cpp` (the ON test fails without the doubling, checked in round 9). `lvs-hierarchy` "Pin matching" paragraph "Unpaired circuit-2 pins of cells without devices", scenario "Unpaired pins of empty cells matched without a partition".
- Question: NG-SET-09 matches the defined empty cells `blk` (p q) and `blk2` (x y) by name, without `-force` and without a partition, and netgen 1.5.327 lists `(no matching pin)` | `x` and `(no matching pin)` | `y` twice each; `p` and `q` once. R8-4 covers only a forced placeholder pair (NG-PIN-10).
- Options: (A) ON lists each unpaired circuit-2 pin twice whenever each cell of the pair is a placeholder or holds no device, on every matching path; OFF once; (B) twice only on the forced placeholder path of R8-4, once otherwise (NG-SET-09 a deviation).
- Recommendation: (A), the standing rule (it is what the code does since the round-8 second pass). Spec: `lvs-hierarchy` "Pin matching" paragraph "Unpaired circuit-2 pins of cells without devices", scenario "Unpaired pins of empty cells matched without a partition". Tests: "R8-13: ..." in `tests/unit/lvs/hier/round8_test.cpp`; the randomized rule-2 test ("Pin matching by name pairs as the quadratic rule did") also expects the doubled rows for its device-less cells with ON.

#### R8-14: generate-loop iterations per read (standing rule)
- Status: approved 2026-12-02 (user's standing rule of 2026-11-25: new crafted-input resource limits in both modes are approved with the recommended value; raised by the round-8 fix pass)
- Question: the default of 16777216 generate-loop iterations per structural Verilog read let the 354-byte fuzz seed `timeout_elaborated_bits.v` (a loop whose condition `!i < 3` is always true, two instances per iteration) run for minutes; each iteration elaborates its body (about 30 us per instance in a Debug build, with no single hot spot), and the elaborated-bit limit stops it only after millions of iterations.
- Resolution: in both `netgen-compat` modes one read makes at most 65536 generate-loop iterations (`ReadLimits::generate_iterations`, lowerable, capped at 131072 by the twice-the-default rule); past it the read stops with `LVS-READ-028` (`Verilog limit of 65536 generate-loop iterations per read exceeded`). The scenario "Generate-loop tokens are charged only beyond what an iteration elaborates" (65536 iterations succeed) still holds. The reader also no longer copies a token (and its text) on each `take()` and in its token-walking loops; with both changes the seed takes 4.9 s of CPU in a Debug build of the harness (two Verilog reads), against minutes before. Spec: `lvs-netlist-input` "Input limits" (new item, scenario "Generate-loop iterations per read"). Test: "R8-14: the default limit stops a read after 65536 generate-loop iterations in both modes".

## Round 9 (2026-12-02)

Recorded by the CORE workstream of M9 round 9 (branch `m9-round9-lvs-core`), which is also the round's DECIDE workstream. Team: LVS implementation team, no netgen reader (Q-LVS-30): no netgen or xschem source was read, on disk or on the web; only the living specs, the decision records and the committed black-box captures. `scripts/check_cleanroom.py` is clean.

### Round 9 decision records
- **R8-13 (A)**, approved 2026-12-02 under the user's standing rule (follow the recommendation): `Status:` and `- Resolution:` lines of the row above; `LVS.md` Q-LVS-17 amendment line (the stale "not approved" words removed) and a `Resolution (amendment, approved 2026-12-02)` line. Implementation re-checked: `lvs/hier/pins.cpp` (`twice`); the ON test "R8-13: unpaired circuit-2 pins of empty cells matched without a partition are listed twice with netgen-compat ON" fails when the doubling is switched off (checked locally, 4 tests fail: both R8-13 and R8-4 ON tests and the randomized rule-2 test), and passes with it. `lvs-hierarchy` "Pin matching" paragraph "Unpaired circuit-2 pins of cells without devices" and its scenario state both modes; the paragraph's "proposed R8-13" now reads "R8-13, approved 2026-12-02".
- **R8-14**, approved 2026-12-02 under the standing rule for crafted-input limits (65536 generate-loop iterations per Verilog read, both modes, `LVS-READ-028`): recorded in the row above, `LVS.md` Q-LVS-36 amendment lines and `lvs-netlist-input` "Input limits" (item and scenario "Generate-loop iterations per read"). Nothing missing.
- **Earlier rows.** R4-1 to R4-5, R6-1 to R6-10 (with the R6-10 to R6-26 block), R6-28 and R8-1 to R8-12 each carry an approved `Status:` and a `- Resolution:` line. R4-6 (behaviours no Q-row covers, round 4) had only "implemented ... no decision needed unless the user objects": it now carries `Status: approved 2026-12-02` under the standing rule (as implemented). R4-7, R4-8 and R6-27 are fix records (golden input bug, review fixes, integration items), not decisions; their `Status:`/`Resolution:` lines stand.
- **R8-3 (A)**: implemented with `netgen-compat` ON for a series-chain partner (Resolution line of the row above). Capture P8-4 authored as NG-PROP-19 to -23 (`lvs_cases.py` `r9_cases()`, provenance `hefesto`), captured by `golden-capture.yml` run 46933453545 (mode capture) and verified by run 46935431578 (mode verify, with NG-HIER-08). `lvs-property-matching` "Series/parallel network reconciliation" states the captured shapes, with the scenario "Parallel pair against a series chain per mode"; `lvs-reports` scenario "Multiplier of a series merge" now gives each mode.

### Round 9 captures (P8-4)

| Case | Captured (netgen 1.5.327) | Hefesto ON | Row |
|---|---|---|---|
| NG-PROP-19 | chain 1k + 1k against the pair 3k ∥ 6k: ` value circuit1: 2000   circuit2: 9000   (delta=127%, cutoff=1%)` | same | R8-3 |
| NG-PROP-20 | the pair in circuit 1: `circuit1: 9000   circuit2: 2000` | same | R8-3 |
| NG-PROP-21 | NG-HIER-08 flat: `circuit1: 2000   circuit2: 4000` | same | R8-3 |
| NG-PROP-22 | NG-PROP-21 with the pair first: `circuit1: 2000   circuit2: 4000` | same | R8-3 |
| NG-PROP-23 | chains 1k + 1k and 1k + 3k: `circuit1: 2000   circuit2: 4000` | same | R8-3 |

### Rows of round 9

Each follows the standing rule for behaviour no Q-row covers (`netgen-compat` ON copies a capture where one exists, OFF does the intended thing). Raised as proposals by the CORE, LVSCMD, SCHEMLVS and SHELL workstreams; recorded by the round-9 INTEGRATION step (branch `m9-round9-lvs`) and approved 2026-12-02 with the recommended option under the user's standing rule of 2026-12-02 (follow the recommendation). The row IDs carry their workstream and do not collide, so none was renumbered.

#### R9-CORE-1: a record with `M` > 1 summed against a series chain
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Was: proposed (CORE, M9 round 9; implemented).
- Resolution: (A), as implemented: with `netgen-compat` ON every record counts `M` x `S` times in series in the sum against a series chain, whatever the origin of `M`; OFF unchanged. Capture P9-1 (`R1 a b 1k M=2` against the chain 1k + 1k, `-json`) goes into the next capture batch; if it disagrees the row is reopened.
- Question: R8-3 (A) sums every record of a network whose partner is a series chain. NG-HIER-08 shows netgen summing to 4000 after Hefesto's reconciliation merged two of the three records in parallel into one record with `M` = 2, so that record must count twice. No capture shows a record whose `M` was read from the netlist (`R1 a b 1k M=2`) summed against a chain.
- Options: (A) with `netgen-compat` ON every record counts `M` x `S` times in series in the sum, whatever the origin of `M` (`R1 a b 1k M=2` against 1k + 1k compares as 2000 and matches); OFF unchanged (the electrical value: 1k ∥ 1k = 500 against 2000, an `M` error); (B) only an `M` made by a merge counts in the sum (needs a merge-origin flag on records); (C) capture P9-1 (`R1 a b 1k M=2` against the chain 1k + 1k, `-json`) first, then ON copies it.
- Recommendation: (A) now, with (C)'s capture added to the next capture batch. Spec: `lvs-property-matching` "Series/parallel network reconciliation" (sentence "In that sum a record with a multiplier ..."), `lvs-reports` scenario "Multiplier of a series merge". Test: "The merged multiplier of a series chain counts the chain once with netgen-compat ON" (`tests/unit/lvs/hier/round8_test.cpp`; its second check expected an `M` error before R8-3 was implemented).

#### R9-CMD-1: the `hefesto-cli --netgen` console banner
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Was: proposed (LVSCMD, M9 round 9; implemented).
- Resolution: (A): with `netgen-compat` ON the console prints netgen's `Netgen 1.5.327 compiled on <date>` and the two `Warning: netgen command '<c>' use fully-qualified name '::netgen::<c>'` lines (`format`, `global`); OFF one line `Hefesto <version> LVS console (netgen 1.5.327 commands)`.
- Options: (A) per mode as above; (B) netgen's banner in both modes. Spec: `lvs-command` "netgen command namespace". Tests: `tests/unit/lvs/cmd/console_test.cpp` (banner ON, banner OFF), ctests `hefesto-cli: --netgen console with netgen-compat ON|OFF`.

#### R9-CMD-2: the `-noflatten` announcement
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Was: proposed (LVSCMD, M9 round 9; implemented).
- Resolution: (A): ON prints `Will not flatten these subcells: <entries>` while the options are processed (NG-HIER-10, -11, -12, NG-PIN-07, -10); OFF prints nothing (the spec names no message).
- Options: (A) per mode; (B) print it in both modes. Spec: `lvs-command` (console routing paragraph). Tests: "The log's open and close texts with netgen-compat ON|OFF" in `tests/unit/lvs/cmd/probe_test.cpp` (they check the announcement) and the NG replay.

#### R9-CMD-3: undefined-cell warnings on the console
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Was: proposed (LVSCMD, M9 round 9; implemented).
- Resolution: (A): `LVS-READ-016` (`Call to undefined subcircuit <c>`, `Creating placeholder cell definition.`) prints on stdout with `netgen-compat` ON as netgen does, and on stderr as a warning with it OFF.
- Options: (A) per mode; (B) stdout in both modes. Test: "Undefined-cell warnings go to stdout only with netgen-compat ON" (`tests/unit/lvs/cmd/console_test.cpp`).

#### R9-CMD-4: log open and close texts
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Was: proposed (LVSCMD, M9 round 9; implemented).
- Resolution: (A): ON prints `Logging to file "<log>" enabled` plus an empty line after `Comparison output logged to file <log>`, and `Logging to file "<log>" disabled` before `LVS Done.`; OFF prints neither.
- Options: (A) per mode; (B) both modes. Tests: "The log's open and close texts with netgen-compat ON" and "... OFF" (`tests/unit/lvs/cmd/probe_test.cpp`).

#### R9-CMD-5: probe hierarchy levels (crafted-input limit, standing rule)
- Status: approved 2026-12-02 under the standing rule of 2026-11-25 (both modes, the recommended value).
- Resolution: `lvs probe` peels at most 512 hierarchy levels of one probed name (`lvs::kMaxProbeLevels`), in both modes; past it the rest of the name is looked up as a plain name only, so the probe normally fails with LVS-CMD-011 `no layout counterpart` (no separate message). Failed lookups are remembered per probe, so a name whose instances match several calls and sections resolves in polynomial time (M9 R9 fix pass; test "A failing probe through branching prefix sections stays fast"). Test: "A probed name deeper than the level limit is not resolved" (`tests/unit/lvs/cmd/probe_test.cpp`).

#### R9-SCHEM-1: defaults of `schematic lvs`
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Was: proposed (SCHEMLVS, M9 round 9; implemented).
- Resolution: (a): the layout cell is the schematic file name without `.sch`; the setup is the active schematic PDK's netgen setup file when `lvs::resolve_setup` finds one, else `lvs`'s own default. Same in both modes (`schematic lvs` passes `netgen-compat` through to `lvs`).
- Options: (a) as above; (b) the editor's current edit cell; (c) always require `-layout` and a setup. Spec: `schematic-simulation-integration` "Schematic-driven LVS command". Test: `tests/unit/schem/lvs/schematic_lvs_test.cpp`.

#### R9-SCHEM-2: `schematic lvs` on a document with unsaved changes
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Was: proposed (SCHEMLVS, M9 round 9; implemented).
- Resolution: (a): refused with `SCHEM-CMD-004` (unsaved or never saved); both modes.
- Options: (a) refuse; (b) save automatically and run; (c) compare the file on disk with a warning. Test: `tests/unit/schem/lvs/schematic_lvs_test.cpp` (unsaved case).

#### R9-SCHEM-3: SCHEM-LVS-01 console outputs
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Was: proposed (SCHEMLVS, M9 round 9).
- Resolution: (a): `stdout.txt` and `stderr.txt` of SCHEM-LVS-01 hold the consoles of Magic, xschem and netgen (banners, extraction and netgen texts), which `hefesto-cli` does not print; they are an approved deviation, and the case compares `inv_1.spice`, `layout.spice`, `lvs.out` and the exit status. `lvs.out` stays deferred (the top pair's final "Subcircuit pins" order, LVS engine). Implemented by INTEGRATION in `tools/golden/authoring/schem_cases.py` and `tests/golden/deviations.toml`.
- Options: (a) approved deviation for the two console outputs; (b) re-author the case so the capture keeps only the files; (c) keep them deferred.

#### R9-SCHEM-4: `schematic lvs -toschematic` for an object in another file
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Was: proposed (SCHEMLVS, M9 round 9; implemented).
- Resolution: (a): the core command selects only in the active document and returns the file and object; the desktop opens or descends to the file. Both modes.
- Options: (a) as above; (b) open the file as a new document from the core command. Spec: `schematic-simulation-integration` "Schematic to layout cross-probing".

#### R9-SHELL-1: the LVS result browser is a floating card
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Was: proposed (SHELL, M9 round 9; implemented).
- Resolution: keep the card floating over the canvas, top right (under the DRC stepper), rather than a docked panel like the DRC browser, so the canvas stays visible while probing. The LVS-Browser board shows it; the board's design sign-off stays with the user personally.
- Question: where does the desktop show the LVS result browser?
- Options: (A) a card floating over the canvas, top right; (B) a docked side panel like the DRC browser; (C) a separate window.
- Recommendation: (A), the canvas stays visible while rows are probed and no dock layout changes. Test: `tests/unit/shell/lvs_browser_test.cpp`.

#### R9-SHELL-2: tiles highlighted per probe
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation; a UI bound, not a crafted-input limit). Was: proposed (SHELL, M9 round 9; implemented).
- Resolution: one probe highlights at most 65536 tiles (`kMaxProbeAreas`) and the status says `first 65536` beyond that.
- Question: how many tiles may one probe highlight?
- Options: (A) at most 65536, with `first 65536` in the status; (B) no bound; (C) a lower bound (4096).
- Recommendation: (A), a net of a large layout stays drawable and the user is told the highlight is partial. Test: `tests/unit/shell/lvs_probe_test.cpp`.

#### R9-SHELL-3: a probe place in a subcell pair while another root is shown
- Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation). Was: proposed (SHELL, M9 round 9; implemented).
- Resolution: keep for now: such a place is not drawn and the status reads `not in the shown layout`; highlighting every placement of the subcell is a later follow-up.
- Question: what does the desktop draw for a probe place that starts in another cell than the shown root?
- Options: (A) nothing, the status reads `not in the shown layout`; (B) every placement of that cell under the shown root; (C) switch the window to that cell.
- Recommendation: (A) for this round; (B) is a later follow-up.
- Amended (M9 R9 fix pass, same option): a top-pair place starts at the run's top layout cell (`ProbeResult::layout_top`), so it is withheld the same way when another root is shown; before, it was mapped onto whatever cell was shown. Test: "A top-pair place is drawn only on the run's top cell" (`tests/unit/shell/lvs_probe_test.cpp`).

#### R9-CORE-2: R8-13 for a cell whose only instances are subcircuit calls
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation). Was: proposed (M9 round 9 fix pass; implemented as recommended).
- Resolution: (A); reopen if the next capture batch shows a cell whose only instances are subcircuit calls doubling its pins.
- Question: R8-13 (A) lists each unpaired circuit-2 pin twice with `netgen-compat` ON when both cells hold no device. Does a cell whose only instances are unflattened subcircuit calls count as holding no device? No capture shows this shape.
- Options: (A) no: the rule applies to cells that hold no instance at all (device or subcircuit call), as netgen's own instance counts include subcircuit calls; such a cell lists its pins once in both modes; (B) yes: count only device instances, so such a cell's pins are doubled with ON; (C) capture first (two cells, one holding only a call of an empty subcircuit, matched by name without a partition), then ON copies it.
- Recommendation: (A), the code as landed (`lvs/hier/pins.cpp` `bare()`: `instances.empty()`), with (C)'s capture in the next capture batch; reopen if it disagrees. Spec: `lvs-hierarchy` "Pin matching" ("holds no instance"). Test: "R9-CORE-2: a cell whose only instance is a subcircuit call lists its unpaired pins once in both modes" (`tests/unit/lvs/hier/round8_test.cpp`).

### Findings for other workstreams (no decision needed)
- `lvs -layout <cell> <file>.sch` in a Magic-mode session (`hefesto-cli --magic`) netlists the schematic with an empty symbol search path unless the session first runs `schematic pdk <variant>`: every PDK symbol is then missing and the schematic side is an empty cell (`Circuit beta_inv contains 0 device instances`, `Top level cell failed pin matching`), with no warning about the missing symbols. The Beta steps run `schematic pdk <variant>` first. Open item for LVSCMD/SCHEM (`lvs/cmd/sources.cpp`, the schematic search path of a layout session).
- NG-RED-04 and NG-RED-07 (R6-5 ON) still differ: netgen combines the four records of the 2x2 network by the par rule (285.714) where Hefesto's reconciliation first merges the equal series branch (800). Counting `S` as parallel repeats in the par fold fixes NG-RED-07 but breaks NG-REP-06 and -08 (a series pair against one resistor, where netgen sums), so the cause is in the reconciliation order, not the fold; left deferred (capture of NG-RED-04 with tolerance 100 % still proposed).

### Still with the user personally (never marked approved here)
The clean-room roster attestation (`docs/contributing/cleanroom.md` "LVS roster"); the outside reviewer of the `hefesto-licensing` mapping table; the Desktop Beta sign-off (task 20.5); the `UndoLog::changes_cell_since` addition (approved 2026-12-04, SO-1); the design-board sign-off of the LVS-Browser board.

## Sign-offs of 2026-12-04

On 2026-12-04 the user delegated every sign-off still waiting on them. This pass approves the pure decisions with their recommended option and checks the Desktop Beta criteria against main and CI. It never approves an item that needs an outside person, a legal attestation or hardware that is not here; those stay open below.

#### SO-1: `UndoLog::changes_cell_since` for the exact `LVS stale` signal (owner `layout-undo`)
- Status: approved 2026-12-04 (user delegated the pending sign-offs). Was: pending, with the user personally since M9 round 4 (design "As landed (LVSFLOW, M9 R4)", O2 (b)).
- Resolution: (A). `layout-undo` adds `UndoLog::changes_cell_since(const StepMark& mark, const db::CellDef& def) const`, true when a step done or replayed since `mark` holds an event whose `references(def)` is true; a mark from an earlier generation (a cleared log) or one the history limit dropped past counts as a change. `shell::LvsEditWatch` then asks it for each document's layout cells instead of treating every moved mark as an edit of the edit cell. Not implemented on main (2026-12-04, `dc857f0c7`): `src/core/include/hefesto/undo/undo_log.hpp` has `StepMark`, `mark()`, `merge_since()` and `Event::references()`, but no `changes_cell_since`; `LvsEditWatch::note_update(const undo::StepMark&, std::string_view edit_cell)` (`src/shell/desktop/src/lvs_status.cpp`) still uses the moved mark. Task 12.4 of `openspec/changes/m9-lvs-simulation/tasks.md` carries the work.
- Question: the moved undo mark is coarser than a layout edit (a `sim` testbench edit or a box change also marks LVS results stale). Should the undo log expose which cells a step changed?
- Options: (A) add the read-only query above to `UndoLog` (additive; built on `Event::references()`, which every cell-touching event already implements for `cell_deleted`), and switch `LvsEditWatch` to it; (B) keep the coarse moved-mark signal, so any step marks every document that read the edit cell as stale.
- Recommendation: (A). The query is additive and const, reuses `references()`, and removes false `LVS stale` states once runs fill `layout_cells`.

#### SO-2: Desktop Beta sign-off (task 20.5; Q-SIM-27, J-4): not recorded
Checked on 2026-12-04 against main (`dc857f0c7`) and the latest CI runs. The objective criteria are not all met, so the sign-off is not recorded and task 20.5 stays open.
- Met on Linux x86_64 only: the `ci.yml` job `beta-e2e` ("Desktop Beta e2e (LVS)", `ubuntu-24.04`) passed on main in run 47212693129 (`f9376c438`, job 144634802624: 15 of 15 `e2e.beta.{sky130,gf180mcu,ihp}.{layout,schematic,extract,lvs-sch,lvs-broken}` pass) and run 47261443934 (`dc857f0c7`, job 144804007424). Per PDK that covers `beta_inv.sch` drawn in Hefesto, the `beta_inv` layout drawn in Hefesto and clean under Hefesto DRC, GDS, extraction and an LVS match against `beta_inv.sch`.
- Missing: (1) the FO4 testbench simulation in CI: `e2e.beta.<pdk>.simulate` exists but no CI job runs it (no engine-enabled leg with `HEFESTO_BUILD_NGSPICE=ON` and the `<pdk>-ngspice` sets); (2) the post-layout `rc` simulation of `beta_inv` in the same testbench with `tpd` within 30 % of the schematic run: `run_beta.py` has no such step (tasks 11 and 13.4); (3) the macOS arm64 CI leg: `beta-e2e` runs on Linux only; (4) the IHP `sg13g2_inv_1.sch` cross-check of task 20.2 (the ihp-xschem set has no `sg13g2_inv_1.sch`; the step prints a NOTE); (5) the user's run with real pointer and keyboard input on Linux and macOS, redrawing both cells by hand (task 20.5 itself; it needs a Linux desktop, which is not here).
- Tasks that remain: 20.1 (the D-28 legal review, due before the Desktop Beta), 20.2 (items 1 to 4, plus the schematic half of the `lvs-broken` cross-probe and the `e2e.beta.ihp.lvs` owner choice), 20.4 (the M9 exit check, scheduled before 20.5), then 20.5.

#### SO-3: other pure decisions approved in this pass
- Q-CELL-48 (inflate cap on compressed cell files, 1 GiB, `CELL-READ-013`, both modes): approved 2026-12-04 with the recommended option (user delegated the pending sign-offs; it is also a crafted-input limit under the standing rule of 2026-11-25). `Status:` and `- Resolution:` lines in `open-questions/CELL.md`.
- Q-NETLIST-53, correction of 2026-11-25 (with `magic-compat` ON the cut copies ResSplitX: TiSplitX keeps the left part's diagonal, no `set_type` before the cut, split tiles joined as TiJoinY1 joins them): acknowledged 2026-12-04 as recommended and as the PR #119 fix pass implemented it (user delegated the pending sign-offs). Line in `open-questions/NETLIST.md`.
- Stale wording fixed, no new approval: the `m10-3d-decision-table.md` round-8 heading "Proposed 2026-11-30 (awaiting the user)" (Q-MISC-115 to 119 were approved on 2026-11-30); the `LEFDEF.md` note that called Q-LEFDEF-153 pending (approved 2026-11-25); the copies of Q-LEGACY-121 to -127 in `open-questions/TAPEOUT.md`, which still read `proposed` (`LEGACY.md` holds the approved entries).

### Still with the user personally (never marked approved here)
The clean-room roster attestation (`docs/contributing/cleanroom.md` "LVS roster"); the outside reviewer of the `hefesto-licensing` mapping table; the Desktop Beta sign-off (task 20.5; SO-2 lists what is missing).

#### SO-4: design-board sign-off of the LVS-Browser board (task 17.1, LVS half)
- Status: signed off 2026-12-04 by the user (delegated; checked on the user's M3 Pro: the board rendered in WebKit in both themes, and the built LVS chip and result browser compared with it after a matching and a mismatching `lvs -layout` run of sky130A `inv_1`). Recorded in `docs/design/m9-ui-conformance.md`, the board's chip and the mockups README. Task 17.1 stays open for `Waveforms.dc.html`.
- Seen in the same check: selecting a net row of the browser (`lvs probe net …`, then `box values …; findbox zoom`) turns the chip to `▲ LVS stale` with no edit made. This is the coarse moved-undo-mark signal SO-1 (A) replaces; it stays until `UndoLog::changes_cell_since` lands.

## Round 10 (2026-12-05)

Recorded by the BETA-EXIT workstream of M9 round 10 (branch `m9-round10-beta-exit`: INTEGRATION, DECIDE, SECURITY, PERF), which is on neither LVS team and read no netgen or xschem source; netgen runs only as a black box in `perf.yml`'s `lvs-bench`. Rows that the parallel lvs, simadv and waveforms workstreams raise this round are recorded at integration after their branches land.

### Rows of round 10

#### R10-BETA-1: the reference netlist of `e2e.beta.<pdk>.lvs`
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A): the `lvs` step compares the extracted `beta_inv` against `beta_inv_lvs.spice`, the LVS-mode netlist of `beta_inv.sch` (`schematic netlist beta_inv_lvs.spice -lvs -topsubckt`), not the simulation netlist `beta_inv.spice`. Same in both modes (the step runs no compat branch). `e2e.beta.ihp.lvs` passes locally on macOS arm64 with it (it failed on origin/main, M9 R9 notes).
- Question: `beta_inv.spice` of the schematic step is a simulation netlist; on IHP its sg13 devices carry `mm_ok=1`, which the IHP netgen setup file does not delete, so the step reports property errors (exit 1). Which netlist is the step's reference?
- Options: (A) point the step at the LVS-mode netlist (`-lvs`), as `lvs-sch` already compares in memory; (B) make the schematic netlister drop `mm_ok` from simulation netlists; (C) delete `mm_ok` in the setup file of the step.
- Recommendation: (A): the simulation netlist keeps what a simulation needs (`mm_ok` is the Monte Carlo mismatch switch of the sg13 models), and LVS compares the LVS view, as xschem's own LVS flow does. Test: `e2e.beta.ihp.lvs` (and the sky130 and gf180mcu steps, which take the same path).

#### R10-BETA-2: the NG-RED-04 capture compared with a tolerance of 100 %
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation). Was: proposed in the round-9 findings ("capture of NG-RED-04 with tolerance 100 % still proposed").
- Resolution: (A): until the reconciliation order of R6-5 (A) ON is settled, NG-RED-04 and NG-RED-07 are replayed with a 100 % tolerance on the compared property value of the 2x2 network (netgen 285.714, Hefesto 800 for NG-RED-07; the exit status, the match verdict and every other line still compared exactly). Implementation is the LVS replay owner's (`tests/golden/deviations.toml`, an approved-deviation entry naming this row); open item of this round.
- Options: (A) tolerance 100 % on that value only, the case otherwise exact; (B) keep both cases in `COMP_DEFERRED`; (C) re-author the network so that both tools fold it the same way.
- Recommendation: (A): the cases replay again and guard every other line; the value difference stays visible in the deviation entry.

#### R10-SEC-1: the confined Linux worker creates no socket of any family
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02; a confinement fix of the M9 security review, task 18.1).
- Resolution: the seccomp filter of `hefesto-simd` refuses `socket()` for every family, `AF_UNIX` included (`EACCES`), as the macOS profile's `(deny system-socket)` already does. A deck could otherwise reach a local service through its socket file (a display server, a session bus, a container daemon). Test: "Confined worker: TCP, UDP and Unix sockets are denied" (`tests/unit/security/m9_confinement_test.cpp`; fails on Linux without the fix).

#### R10-SEC-2: the confined worker signals only itself
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02; M9 security review).
- Resolution: Linux: `kill`, `tgkill`, `rt_sigqueueinfo` and `rt_tgsigqueueinfo` only with the worker's own process id, `tkill` and `pidfd_send_signal` refused (`EPERM`); macOS: `(deny signal)` then `(allow signal (target self))`. Before, a deck could signal any process of the user (`kill(-1, SIGKILL)` included). Test: "Confined worker: a signal to another process is denied, to itself allowed" (fails on macOS without the fix, checked locally).

#### R10-SEC-3: a read-only root inside the job directory (Linux)
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02; M9 security review).
- Resolution: Landlock can allow writes beneath a directory but never deny a part of it again, so a read-only root (the PDK store) at or below the job directory stayed writable on Linux. Linux confinement now fails with `read-only root <root> lies inside the job directory <dir>` (the worker exits with its start-up error); macOS keeps the profile's last-rule denial. Hefesto itself never starts the worker that way (the session passes no job directory and the PDK store roots, `sim/cmd/job_store.cpp`). Test: "Confined worker: a PDK store inside the job directory stays read-only".

#### R10-SEC-4: io_uring in the confined Linux worker
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02; M9 security review).
- Resolution: `io_uring_setup`, `io_uring_enter` and `io_uring_register` are refused (`EPERM`): io_uring operations (socket, connect) are not seen by the seccomp filter. No test opens a ring (the denial is the filter rule; reviewed).

#### R10-SEC-5: ngspice's other process-starting control commands
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; a hardening of Q-SIM-9's list, implementation is SIMDECK's).
- Resolution: (A): `edit`, `aspice`, `rspice`, `gnuplot`, `hardcopy` and `set unixcom` (which makes ngspice run unknown commands through the shell) join Q-SIM-9's forbidden control commands (`SIM-DECK-004`), and a control line with an output redirection (`>`, `>>`) outside the job folder is refused. Until SIMDECK lands it (open item with the exact edit), the worker's confinement denies what they would do: process creation, network and writes outside the job directory.
- Options: (A) extend the list; (B) rely on the confinement alone.
- Recommendation: (A): defence in depth; the review found them by checking ngspice's documented command set, not its source.

#### R10-PERF-1: the `cells` workload of `lvs-bench`
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A): until a pinned data set holds the SPICE netlist of `sky130_fd_sc_hd`, `lvs-bench`'s library workload is a generated library of 400 standard-cell-like subcircuits (2 to 60 transistors each) compared cell by cell under one top cell (`bench/lvs/lvs_bench.py`); the other two workloads are the generated 50k-transistor flat block and the 1M-transistor hierarchical block of D21. Hefesto has no separate netlist-read command, so the base script only starts and quits the tool, and reading and the (empty) setup evaluation are inside the op count for both tools.
- Options: (A) as above; (B) add a `sky130-spice` data set to `fetch_pdk.py` first; (C) extract the library GDS with Hefesto and compare the extracted netlists.
- Recommendation: (A) now, (B) when the data set exists.

#### R10-PERF-2: the analysis-time reference of `sim-bench`
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A): the overhead's reference is the pinned ngspice executable of the same build (`third_party/ngspice`, `HEFESTO_NGSPICE_EXECUTABLE=ON`) running the same deck with `rusage all` (its `Total analysis time`); Hefesto's job time is the wall time of the script that runs the job minus that of the same script without it (the sandboxed Tcl has no clock). The adapter does not send `rusage` after each analysis (design D21's wording), because an extra line in every job log would change the SIM goldens' logs.
- Options: (A) as above; (B) the adapter sends `rusage` after each analysis and reports it as a job event (adapter and frame change).
- Recommendation: (A); (B) if a later round adds an analysis-time event to the frames.

#### R10-PERF-3: the saved vectors of `sim-bench`'s 1 000-run decks
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A): the 1 000-point sweep and the Monte Carlo deck save only the ladder's end node (`.save v(n500)`) in both tools; the single-run `rc1000` deck keeps every node. Test: `bench/sim/tests/test_sim_bench.py` `test_thousand_run_decks_save_one_node`.
- Question: with every node saved, one run of the 1 000-element ladder holds about 83 MB of vectors; `hefesto-cli` kept all of them for every point of a `sim runset run -keep none` (measured on the M3 Pro: 0.89 GB after 10 points, 3.4 GB after 40, 14 GB when stopped during the 1 000-point sweep), and ngspice keeps one plot per `run`. What does the bench save?
- Options: (A) one node in the 1 000-run decks; (B) every node, the bench needing ~80 GB until the host frees point results; (C) fewer points.
- Recommendation: (A): the overhead and the scaling of the job machinery are what D21 measures; the in-memory retention is a separate SIMADV open item (below). With (A) the 40-point sweep peaks at 35 MB.

#### R10-PERF-4: which `lvs-bench` workload runs only on the schedule
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; D21 "Time budget": measure, then move the workload that does not fit).
- Resolution: (A): measured in Performance run 47605196291, the 1M-device `hier1m` takes netgen 9 s under callgrind (the whole job 28 min) while the 25 000-inverter chain `flat50k` takes netgen 1 766 s (360.5e9 instructions) and Hefesto over 3 h; `hier1m` runs on pull requests that touch LVS, `flat50k` only on the weekly schedule and `workflow_dispatch` (`perf.yml` job `lvs-bench`).
- Options: (A) as above; (B) keep `hier1m` as the scheduled one (D21's wording, which assumed the 1M-device run is the long one) and let `flat50k` take up to 6 h on every LVS pull request.
- Recommendation: (A). Hefesto's `flat50k` time against netgen's is a finding for the LVS workstream (below).

#### Q-SIM-31: worker start before the first job
- Status: approved 2026-12-07 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (1): when a testbench is created or selected, the session starts a confined worker in the background for every pool slot without one; a job submitted meanwhile waits for it; a pre-started worker that faults while idle is replaced (at most 3 failed starts in a row); workers end with their session and are never shared. Q-SIM-28's 10 % target and `sim-bench`'s job time are unchanged. Tests: `tests/unit/sim/engine/job_manager_test.cpp` "Worker start before the first job: every worker starts its engine before any job", "A pre-started worker that crashes or is killed while idle is replaced", "Pre-started workers belong to one session's manager and end with it" and the others of that block; `worker_engine_test.cpp` "job-log lines wait for the first on_output when earlier callbacks have none".
- Question: `sim-bench` (Q-SIM-28) still fails its single-run overhead gate after the result-transfer fixes; on the `inv` deck most of what remains is the worker's start and confinement (8–10 ms against a 27–30 ms analysis). What does Hefesto do?
- Options: (1) start the worker before the first job (when a testbench is created or selected), confined as now; (2) write `result.raw` after the job's result is available, outside the job's timed path.
- Recommendation: (1): a latency the user gains on every session's first job. (2) changes what the bench measures, not when the result is usable.

#### Q-SIM-32: the reference of the simulation overhead gate
- Status: approved 2026-12-07 by the user.
- Resolution: (1): the overhead's reference is the median wall time of the standalone ngspice executable of the same build running the same deck in batch mode with its result written as a binary raw file (`ngspice -b -r`), over the same number of runs as Hefesto's job; the 10 % target stays; ngspice's `rusage` `Total analysis time` is reported for information only. Replaces the reference of Q-SIM-28 and R10-PERF-2. Test: `bench/sim/tests/test_sim_bench.py` `WallReference`.
- Question: after the result-path fixes and Q-SIM-31, `sim-bench` still measured inv 13.4 % and rc1000 11.5 % against ngspice's `Total analysis time`, part of it ngspice's own setup that the timer leaves out. How is the gate settled?
- Options: (1) standalone ngspice wall time as the reference (chosen); (2) keep the gate and waive it for Beta; (3) raise the target to 15 %; (4) keep optimizing.
- Recommendation: (1).

#### Q-SIM-33: result vectors while a transient runs
- Status: approved 2026-12-19 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (1): at each progress report of a running transient (ngspice reports on its background thread after the current point was written to every vector), the adapter notes how many points each vector of the running plot holds; hefesto-simd's engine thread then sends, with reallocation locked, the points not sent yet up to that count (`hefesto_engine_api::stored_vectors`, ABI 3), and after the run only the rest, then `vectors_done`. The core continues each vector by name (protocol 2); a plot that changes after some of its vectors were sent is voided with the new `vectors_reset` event and the final plot is sent whole; a vector's growth counts against the result budget as it arrives. The stored vectors, `result.raw` and `job.json` are bit for bit those of a send after the run. Both compat modes (the worker has no compat branch). Tests: `tests/unit/platform/worker_host_ngspice_test.cpp` "Result vectors while a transient runs: they arrive whole and equal in two fresh workers" and "... a paused run's partial vectors are consistent"; `tests/unit/sim/engine/worker_engine_test.cpp` "Result vectors while a transient runs: ..." (continuation by name, `vectors_reset`, an unknown vector, budget growth); `frames_test.cpp` round trip.
- Question: after the earlier result-path fixes `sim-bench` rc1000 still sat on the 10 % gate on the Linux runner (9.3 %, 10.3 %, 10.7 %, 10.1 %). Timed per phase on the runner (probe of 2026-12-19): of the ~52 ms that follow the analysis, the 40 MB result crossing the worker's pipe took ~27 ms, all of it after the run. What does Hefesto do?
- Options: (1) send a transient's points while it runs, at each progress report, the rest after it; (2) the worker writes `result.raw` itself (needs a writable job directory for the worker, R10-SEC-3, and a host reader for an untrusted file; the host still needs the vectors in memory, so they would be parsed back); (3) keep the send after the run.
- Recommendation: (1): the result is in the core shortly after the run ends, for every transient that outlasts a progress report, without widening the worker's confinement or changing a byte of the stored result. (2) moves the transposition into the worker and adds a second one in the host for ~1 % on rc1000 (round-10 estimate in `openspec/changes/m9-lvs-simulation/tasks.md` 19.2).

#### Q-SIM-37: worker reuse over long run sets
- Status: approved 2026-12-23 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (1): a healthy worker is replaced after `sim::kJobsPerEngine` (25) jobs (`JobManagerOptions::jobs_per_engine`, 0 = never); the slot's next job, or a pre-started worker when the session pre-starts them (Q-SIM-31), starts the new one. Results do not depend on it. Tests: `tests/unit/sim/engine/job_manager_test.cpp` "A worker is replaced after jobs_per_engine jobs", "A retired worker is replaced by a pre-started one; 0 keeps the worker".
- Question: on the Linux runner a reused worker's analyses slow down job after job (a heap that every deck load and clear fragments further), so the 1 000-point `sim-bench` sweep, one worker for every point, went over the 10 % gate (10.4-12.2 %) while 100-point sweeps measured 2-3 %. What does Hefesto do? Evidence: probe workflow on a scratch branch (2026-12-23), the 300-point `sim-bench` sweep timed per point inside the worker: Intel Xeon 6975P-C runner, a reused worker 543 ms per point over the first 25 points and 556 ms over the last 25, a worker replaced every 25 jobs a flat 544 ms (every 10: 544 ms), ngspice's `.control` loop 532 ms per point; AMD EPYC 7763 runner, a reused worker 799 ms rising to 885-895 ms after 300 points; `malloc_trim` after each clear and glibc's tcache and fastbins turned off did not change the rise; 10 sweeps of 100 points in fresh workers took 707 s against 721 s for one 1 000-point sweep while ngspice took 684 s both ways.
- Options: (1) replace a worker after 25 jobs; (2) keep one worker for the session; (3) alter the loaded circuit for sweep points.
- Recommendation: (1).

#### Q-SIM-38: ngspice's timed reference-value text in the worker
- Status: approved 2026-12-23 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (1): the adapter's fixed initialisation ends with `set norefvalue` (`simulation-engine-embedding` "Deterministic engine initialisation", command 4), so ngspice neither reads the process CPU clock at every stored point nor prints its `Reference value` progress text into a job log. Results, `.meas` output, `result.raw` and progress events do not depend on it. The `sim-bench` reference (`ngspice -b -r`, Q-SIM-32) is unchanged. Test: `tests/unit/platform/worker_host_ngspice_test.cpp` "Deterministic engine initialisation: no timed reference-value text in a long transient" (fails without the command).
- Question: `sim-bench`'s inverter sat at the 10 % gate on the Linux runner (Performance run 51229865061: 11.5 %; another run of the same code 2.4 %). Where does the fixed per-job cost go, and what does Hefesto do? Evidence: probe workflow on a scratch branch (2026-12-23, `sim-bench`'s inverter, op script minus base script as in `sim-bench`): on an AMD EPYC 7763 runner the job took 76.4 ms against `ngspice -b -r` 72.3 ms, of which the analysis (ngspice's background thread) 71.3 ms against the executable's `Total analysis time` of 67.2 ms, and every other phase (load 0.5 ms, result transfer 1.8 ms, `result.raw` and the job files 2.5 ms, teardown 1.1 ms) was no larger than the executable's own start-up, raw-file writing and exit; `strace -f` showed 20 033 `clock_gettime(CLOCK_PROCESS_CPUTIME_ID)` system calls in the worker's analysis thread (glibc's `clock()`, called by `frontend/outitf.c` at every stored point to decide whether the timed `Reference value` text is due) and the same number in the executable; a loop of 20 000 `clock()` calls takes 11.1-11.5 ms on an AMD EPYC 9V74 runner (whatever the number of threads in the process) and ~5 ms on the M3 Pro (`getrusage`).
- Options: (1) set `norefvalue` in the adapter's fixed initialisation; (2) keep ngspice's default and look for the cost elsewhere; (3) patch ngspice to read the clock less often (changes the pinned sources the reference executable is built from).
- Recommendation: (1): the text is timing-dependent noise that lands in the middle of the next job-log line (a carriage return and no newline; the golden reference runs already set `norefvalue` for that reason, `tools/golden/README.md`), Hefesto reports progress from the status callback, and the command removes ~20 000 system calls from every inverter-sized transient.

#### Q-SIM-39: the core's work after a transient ends (rc1000 overhead)
- Status: approved 2026-12-24 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (1): the core transposes a job's binary `result.raw` with helper threads started once for the whole file (one per core besides the writing thread, 1 to 3; `kMaxRenderHelpers`), pieces of at most 1 MiB in a ring of one buffer per helper plus one, written in order on the core's thread; with no thread it renders each piece itself (`simulation-engine-embedding` "Crash containment on desktop"). A vector streamed while a transient runs (Q-SIM-33) is grown once to the length the last `tran` progress report projects (points so far over the fraction done, a sixteenth to spare, at most 8 times what it needs; `kMaxProjection`) instead of doubling. `result.raw` bytes, frames, protocol, gate, decks, run counts, reference and statistic are unchanged. Tests: `tests/unit/sim/result/result_test.cpp` "Binary raw pieces come from helpers started once, in order, on the caller's thread"; `tests/unit/sim/engine/worker_engine_test.cpp` "Result vectors while a transient runs: a vector grows once to its projected length".
- Question: `sim-bench` rc1000 sat at 9-11 % on the Linux runner (Performance jobs 158946296863: 8.9 %, 158946756241: 11.4 %) after Q-SIM-33 and Q-SIM-38. Where does the job's time beyond `ngspice -b -r` go, and what does the core do about it? Evidence and options: `docs/decisions/open-questions/SIM.md` Q-SIM-39.
- Options: (1) as above; (2) the core writes `result.raw` while the run lasts (its header's `No. Points` is only known at the end, so the data would go to a guessed offset and be rewritten when the guess misses); (3) ngspice writes the raw file itself during the run (`bg_run` with a file: breaks `.meas`, Q-SIM-33 and pause/resume); (4) leave it.
- Recommendation: (1).

#### Q-SIM-40: `result.raw` written while the run lasts (rc1000 overhead)
- Status: approved 2026-12-24 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (1): while a stored job's transient runs, the core appends the points of each round of vectors (Q-SIM-33) to `result.raw.part`, whose header it writes first for the point count the run's progress projects; storing the job appends the rest, writes the final header over the first one (`FileSystem::write_at`) and renames the file; a final header of another length or plot shape, a `vectors_reset`, a pause and resume or another set of vectors removes the part file and `result.raw` is written whole (`simulation-engine-embedding` "Crash containment on desktop"). `result.raw` bytes, frames, protocol, gate, decks, run counts, reference and statistic are unchanged. Tests: `tests/unit/sim/result/raw_stream_test.cpp` (the stream, the wrong guesses, another plot name, a new set of vectors, no stream), `tests/unit/sim/engine/worker_engine_test.cpp` "on_points reports each round once every vector holds it", `tests/unit/sim/cmd/job_store_test.cpp` "Stored result.raw written while the job ran", `tests/unit/platform/file_system_test.cpp` "a positioned write overwrites the range and keeps the other bytes".
- Question: after Q-SIM-39, rc1000 was still 10.3 % in PR #219's Performance job 159231260701; a probe (run 51552060814) put what Hefesto controls at ~4 points of the job's serial tail on two runners. Evidence and options: `docs/decisions/open-questions/SIM.md` Q-SIM-40.
- Options: (1) as above; (2) a fixed-width header (changes the bytes); (3) ngspice writes the file (breaks `.meas`, Q-SIM-33, pause/resume); (4) leave it.
- Recommendation: (1).

### Rows of round 10 recorded at integration (lvs, simadv, waveforms)

Raised by the lvs, simadv and waveforms workstreams of round 10 (branches `m9-round10-lvs`, `m9-round10-simadv`, `m9-round10-waveforms`), recorded by the round-10 integration (branch `m9-round10`) with the recommended option under the user's standing rules (2026-12-02: follow the recommendation; 2026-11-25: crafted-input limits in both modes with the recommended value; behaviours no row covers: compat ON copies the reference tool, OFF does the intended thing). Every row is implemented on `m9-round10`.

#### R10-LVS-2: reader notes in the `--netgen` console
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; recorded at the round-10 integration).
- Resolution: (A): with `netgen-compat` ON the reader's `Call to undefined subcircuit <c>` and case-sensitivity notes go to stdout and are not counted in `read with <n> warnings`; OFF keeps them as counted warnings on stderr. Tests: "A SPICE side after a Verilog side stays case-sensitive", "R10-LVS-2: undefined-cell lines are not counted as warnings with netgen-compat ON".
- Options: (A) as above (no NG-* capture prints the summary); (B) netgen's behaviour in both modes; (C) the spec's behaviour in both modes.
- Recommendation: (A).

#### R10-LVS-4: when `No more changes can be made to series/parallel networks.` is printed
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; recorded at the round-10 integration).
- Resolution: (A): ON prints it only when both networks hold several records and one of them carries a series marker (NG-HIER-08 and NG-PROP-19 to -23 print it; NG-RED-01, NG-PROP-12 and NG-REP-06 do not); OFF prints it whenever more than one reconciliation round ran. Tests: "Fingers versus wide device", "R10-LVS-4: a chain against a parallel pair prints the completion line with netgen-compat ON".
- Options: (A) as above; (B) always; (C) never.
- Recommendation: (A).

#### R10-LVS-5: the `--netgen` console's session database
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; recorded at the round-10 integration).
- Resolution: (A): ON keeps every netlist file a run read (no second read, no `Reading netlist file` line), numbers files across the session and has no Magic `reset` (`invalid command name "reset"`, NG-HIER-04); OFF reads every file again in each run (files 0 and 1) and keeps `reset`. Tests: "R10-LVS-5: the console reuses its loaded netlists with netgen-compat ON", "... reads its netlists again with netgen-compat OFF" (`tests/unit/lvs/cmd/round10_test.cpp`) and the per-mode reset check in `cli_lvs_netgen.cmake`.
- Options: (A) as above; (B) a fresh database per run in both modes; (C) the session database in both modes.
- Recommendation: (A).

#### R10-LVS-6: probing a schematic object without a layout partner
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; recorded at the round-10 integration).
- Resolution: (A), both modes: `lvs probe` returns the object's own schematic places with the note `no layout counterpart`; it fails with `LVS-CMD-011` only when there is no place at all. Test: probe_test "Probing a schematic net without a partner shows no layout counterpart" (updated).
- Options: (A) as above; (B) fail with `LVS-CMD-011` (the round-9 behaviour).
- Recommendation: (A): it satisfies "SHALL show no layout counterpart" and still highlights the object.

#### R10-LVS-7: NG-CMD-01's stdout (recorded as Q-LVS-37)
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; recorded at the round-10 integration).
- Resolution: (A): a decided deviation by design (Q-LVS-37 in `open-questions/LVS.md`; the `[NG-CMD-01]` entry of `tests/golden/deviations.toml` names it). Hefesto's replay extracts the layout in the same session (`lvs -layout`), so Magic's extraction lines and `Reading layout cell` take the place of netgen's `Reading netlist file inv_ext.spice`.
- Options: (A) decided deviation; (B) keep it deferred.
- Recommendation: (A).

#### R10-BETA-2 as landed
- NG-RED-07's `comp.out` is compared with the new pairwise comparator `lvs-canonical:value-tolerance=1.0` (`tools/golden/compare/lvs_canonical.py`, registered in `tools/golden/compare/__init__.py`; tests `LvsCanonicalValueTolerance`). NG-RED-04 needs no tolerance: with R6-5 (A) ON implemented it replays exactly, and so does its 100 % variant NG-RED-08.

#### R10-SIM-1: SIMMEAS crafted-input limits (standing rule for crafted-input limits)
- Status: approved 2026-12-05 under the standing rule of 2026-11-25 (both modes, the recommended values; recorded at the round-10 integration).
- Resolution: an expression longer than 4 096 bytes or nested deeper than 64 levels (parentheses, unary signs, calls) is refused when defined (`Measure <m>: expression longer than 4096 bytes` / `... nested deeper than 64 levels`, `SIM-MEAS-010`); a testbench holds at most 10 000 measurements; at most 10 000 `.meas` statements of a deck are imported (the rest reported once and left to ngspice); histograms have at most 1 000 bins. Native capability, no compat branch. Fuzz target `fuzz_sim_meas`.

#### R10-SIM-2: number form of `sim stats` and `sim meas` results
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; recorded at the round-10 integration).
- Resolution: reals are returned in the shortest form that reads back as the same double (`simulation-command` "Return values and errors in scripts"); exported files keep `%.17g`.

#### R10-SIM-3: linear or logarithmic AC sweeps
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; recorded at the round-10 integration).
- Resolution: an AC sweep counts as linear when its frequency steps are equal within a relative 1e-6; otherwise as logarithmic (dec/oct) when every frequency is positive.

#### R10-SIM-4: tolerance of the debug-build `.meas` cross-check
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; recorded at the round-10 integration).
- Resolution: relative 1e-3 of the larger magnitude with an absolute floor of 1e-15 unless the measurement sets its own; ngspice's value is read from its job-log line `<name> = <number> ...`.

#### R10-SIM-5: vector name lookup and stale points
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; recorded at the round-10 integration).
- Resolution: `v(<node>)` also finds the vector named `<node>`; vector names compare case-insensitively. A point whose waveforms were not kept has no value, with reason `stale`, until it is re-run.

#### R10-SIM-6: one specification per measurement
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; recorded at the round-10 integration).
- Resolution: a second `sim spec add` for the same measurement replaces the first.

#### R10-SIM-7: deleting a measurement
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; recorded at the round-10 integration).
- Resolution: deleting a measurement that an expression names fails (`sim meas: Measure gbw: unknown name a0`) and changes nothing; deleting one that no expression names also deletes its specification.

#### R10-SIM-8: the `sim stats` result list
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; recorded at the round-10 integration).
- Resolution: `sim stats <rs> [<m>]` returns `group all measurement <m> n <n> excluded <k>` then mean, std, min, p25, median, p75, max, lsl, usl, cp, cpk, yield, yield_lo and yield_hi, an undefined value being the empty string; without a measurement one such list per measurement; `sim stats corr` returns the empty string when the coefficient is undefined.

#### R10-SIM-9: `.meas` import details (copies ngspice)
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; recorded at the round-10 integration).
- Resolution: `TD=` in the TARG part of a TRIG...TARG statement delays the target crossing and `TD=` of the TRIG part the trigger; a later statement with the same name (case-insensitive) replaces an earlier one; `+` continuation lines are joined before reading.

#### R10-SCHEM-1: `xschem simulate` without a callback (xschem-compat ON)
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; recorded at the round-10 integration).
- Resolution: with `xschem-compat` ON, `xschem simulate` without a callback also loads nothing and returns empty, as with a callback (R7-GOLDEN-2 covers only the callback case; the SCHEM-SIM-09 capture shows xschem loads nothing itself), and `Simulation started: execution ID: <n>` goes to stdout, n counting from 0 per interpreter; OFF unchanged. Tests: one per mode in `tests/unit/schem/sim/simulate_test.cpp`.

#### R10-SCHEM-2: `xschem raw` with nothing loaded (xschem-compat ON)
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; recorded at the round-10 integration).
- Resolution: with ON every `xschem raw` query except `loaded` raises `No raw file loaded` when nothing is loaded (the capture shows rawfile, vars and value; datasets, list, points and index follow the same rule); `raw_read` of a file that exists but cannot be parsed (or has no plot of the asked type) returns 0 without a console line; OFF unchanged.

#### R10-SHELL-1: the Waveforms viewer without a live job
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; recorded at the round-10 integration).
- Resolution: when the job manager holds no job, the viewer shows the newest stored job (`sim import`, or a job stored in an earlier session); its traces have no net-name map, so selecting one says `No layout net for <vector>`. Tests in `tests/unit/shell/waveform_model_test.cpp` and `waveform_probe_test.cpp`.

#### R10-SHELL-2: streamed points per vector (standing rule for crafted-input limits)
- Status: approved 2026-12-05 under the standing rule of 2026-11-25 (both modes, the recommended value; recorded at the round-10 integration).
- Resolution: `shell::LiveTraces` keeps at most 4 000 000 streamed points per vector; further points are dropped and counted. Not wired yet: the job manager does not keep a running job's streamed points (SIMENG open item).

#### R10-SHELL-3: the testbench panel's actions wait
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; recorded at the round-10 integration).
- Resolution: the panel runs `sim run -wait`, `sim run -all -wait` and `schematic simulate -wait`, because the desktop does not poll the job manager between commands; revisit when the shell polls jobs for live traces.

### Findings for other workstreams (no decision needed)
- `lvs-bench` `flat50k` (a flat chain of 25 000 inverters): Hefesto's `lvs` takes 89 s natively on the M3 Pro (128 MB) and 1 836.8e9 instructions under callgrind on the x86_64 runner (Performance run 47614325569), 5.10 x netgen's 360.5e9 (1 785 s under callgrind); both report a unique match. The `lvs-bench` gate for `flat50k` is not met. Open item for the LVS workstream: profile the partition refinement on long chains.
- `sim runset run -keep none` keeps every point's vectors in `hefesto-cli`'s memory (about 83 MB per point of the 1 000-element ladder with every node saved, linear in the points: 0.89 GB at 10, 3.4 GB at 40); a 1 000-point sweep of that deck needs about 80 GB. Open item for SIMADV: release a point's result once its retention (`-keep`) and its measurements are done (R10-PERF-3).
- `measured` retention (D-24) is not reachable from the command line: `sim runset run -keep` accepts `all`, `failing` and `none` only (`sim/cmd/runset_cmds.cpp`), so `sim-bench` reports the `measured` storage as not available. Open item for SIMADV.
- `CORE-NOTIMPL-009` is still answered by `sim meas`, `sim spec`, `sim stats` (SIMMEAS task 15.4) and `sim opt` (M11), and by `sim::evaluate_measurements` and `sim::statistics` (`sim/meas/meas.cpp`).
- The Beta `simulate` step never matched a real job log (`O stdout tpd = ...`; it looked for `O tpd = ...`); fixed in `run_beta.py` this round.

## Round 11 (2026-12-22)

Recorded by the HOUSEKEEPING/DECIDE workstream of M9 round 11 (branch `m9-round11-housekeeping`: INTEGRATION, DECIDE, PERF baseline), which is on neither LVS team and read no netgen or xschem source. Rows that the parallel lvs, simgolden and views workstreams raise this round are recorded at integration after their branches land. No user decision of 2026-12-22 beyond the standing rules was handed to this workstream.

### Rows of round 11

#### R11-DEC-1: the iPadOS-only `simulation-engine-embedding` requirements in the M9 coverage
- Status: approved 2026-12-22 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A): "In-process execution on iPadOS" and "No runtime loading of executable code on iPadOS" are listed as deferred to M14 in `scripts/check_requirement_coverage.py` (`DEFERRED`); they leave the M9 coverage share and come back when the M14 iPadOS app target exists. The four other native requirements of the capability ("ngspice embedded as a library", "ngspice build configuration and license hygiene", "OSDI compact models", "Cross-platform result consistency") got tagged tests against the real engine build (`tests/unit/platform/worker_host_ngspice_native_test.cpp`, built with `HEFESTO_BUILD_NGSPICE=ON` and run by `ci.yml`'s engine-boundary job). No behaviour changes; same in both compat modes.
- Question: both requirements need the iPadOS app (no process creation, the app's own lifecycle and memory warnings, an embedded signed framework or static link settled by D-28 before M14). M9 ships the desktop worker host only. Are they M9 exit items?
- Options: (A) defer both to M14 in the coverage list; (B) keep them uncovered in M9 and accept a partly met coverage row; (C) write desktop stand-in tests.
- Recommendation: (A): M14 builds the iPadOS app and its tests; a desktop stand-in would test nothing the requirements state.

#### R11-DEC-2: the code of `sim opt` until M11, and the retirement of `CORE-NOTIMPL-009`
- Status: approved 2026-12-22 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (B): every `sim opt` call fails with the new code `SIM-CMD-016` and the error `sim opt: not available before M11 (simulation-optimization-hooks)`, in both compat modes, until M11 lands capability `simulation-optimization-hooks`. `sim opt` was the last path answering `CORE-NOTIMPL-009`; with it gone, `lvs/not_implemented.*`, `sim/not_implemented.*` and `diag::codes::kM9NotImplemented` are removed and the `CORE-NOTIMPL-009` row reads "Retired in M9, never reused. Was: ..." (`diag/codes.cpp`, `docs/diagnostics/codes.md`). Spec: `simulation-command` "Subcommand table", scenario "Optimisation options before M11". Test: "sim opt answers SIM-CMD-016 before M11, never CORE-NOTIMPL-009, in both compat modes" (`tests/unit/sim/cmd/opt_m11_test.cpp`; fails on main, which answers `CORE-NOTIMPL-009`).
- Question: `CORE-NOTIMPL-009` retires at the M9 exit, but `sim opt` belongs to M11. Which code does it answer meanwhile?
- Options: (A) an existing M11-owned code (none exists: the M11 MCP area has no simulation-optimisation code, and `CORE-NOTIMPL-013` is retired); (B) a `SIM-CMD` code of the sim area saying the option arrives in M11; (C) keep `CORE-NOTIMPL-009` past the M9 exit.
- Recommendation: (B): the option stays listed by `sim help` (scenario "Help lists the advanced options") and its error names where it comes from; the scaffold code can retire as D25 requires.

#### R11-DEC-3: the code of `schematic export pdf|png` after `CORE-NOTIMPL-009` retires
- Status: approved 2026-12-22 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A): `schematic export pdf|png` keeps answering `CORE-NOTIMPL-007` with its message `not implemented yet: schematic export <pdf|png> (after M8)`, as main does (`schem/cmd/export.cpp`, test "export pdf and png ..." in `tests/unit/schem/cmd/export_test.cpp`); the `schematic-command` "Subcommand table" row `export` no longer says it moves to `CORE-NOTIMPL-009`. No behaviour change; both modes. The SR9-9 / Q-SCHEM-77 resolutions are unchanged as records of their time; the renderer owner retires `CORE-NOTIMPL-007` when PDF and PNG export land.
- Question: SR9-9 moved `export pdf|png` to `CORE-NOTIMPL-009` at the M8 exit, but the code never moved (it still answers `CORE-NOTIMPL-007`), and `CORE-NOTIMPL-009` is now retired. Which code is right?
- Options: (A) keep `CORE-NOTIMPL-007` and correct the spec text; (B) a `SCHEM-CMD` code of its own; (C) move it to `CORE-NOTIMPL-009` before retiring that (it could then not retire).
- Recommendation: (A): no behaviour change, no new code for a deferral whose owner is not chosen yet.

### Rows of round 11 recorded at integration (lvs, simgolden, views)

Raised by the lvs, simgolden and views workstreams of round 11 (branches `m9-round11-lvs`, `m9-round11-simgolden`, `m9-round11-views`). The round-11 integration (branch `m9-round11`) records them with the recommended option under the user's standing rules: 2026-12-02 (follow the recommendation); crafted-input limits in both modes with the recommended value; behaviours that no row covers copy the reference tool with the compat mode ON and do the intended thing with it OFF. The views workstream raised the row now numbered R11-SIM-8 as `R11-SIM-V1`, and the integration renumbered it. R11-SIM-4, -5 and -7 were also recorded as Q-SIM-34, -35 and -36 in `open-questions/SIM.md`; the round-11 fix pass withdrew those duplicates, and `tests/golden/deviations.toml` names the R11 rows.

#### R11-LVS-1: duplicate-cell lines of the SPICE reader
- Status: approved 2026-12-22 (user's standing rule of 2026-12-02: follow the recommendation; recorded at the round-11 integration).
- Resolution: (A): with `netgen-compat` ON, `Duplicate cell <c> in file` and `Renaming original cell to <c>[[k]]` print on stdout and do not count toward `File <f> read with <n> warnings.` (NG-READ-05). With it OFF they are counted warnings on stderr. Tests: "R11-LVS-1: duplicate-cell lines print on stdout uncounted, netgen-compat ON" and "... are counted warnings, netgen-compat OFF" (`tests/unit/lvs/cmd/console_r11_test.cpp`).
- Options: (A) as above; (B) both modes warn and count.
- Recommendation: (A).

#### R11-LVS-2: the console `log` command's texts
- Status: approved 2026-12-22 (standing rule of 2026-12-02; recorded at the round-11 integration).
- Resolution: (A): with `netgen-compat` ON, `log start|end` print `Logging to file "<f>" enabled|disabled` (NG-REP-05), and `log file <new>` while logging prints `Closed old log file "<f>".`. With it OFF they print nothing, as R9-CMD-4 does (the `Closed old log file` line printed in both modes until the round-11 fix pass). Tests: "R11-LVS-2: the console's log command, netgen-compat ON|OFF", "R11-LVS-2: log file while logging, by mode".
- Options: (A) as above; (B) both modes print it.
- Recommendation: (A).

#### R11-LVS-3: a missing setup file's message
- Status: approved 2026-12-22 (standing rule of 2026-12-02; recorded at the round-11 integration).
- Resolution: (A): with `netgen-compat` ON, `Error:  Setup file <f> does not exist.` is printed between empty lines on stderr (NG-SET-02; the lvs-setup-file scenario). With it OFF the line is printed alone. Test: `tests/unit/lvs/setup/runtime_test.cpp`.
- Options: (A) as above; (B) the empty lines in both modes.
- Recommendation: (A).

#### R11-LVS-4: a failed top-level `readnet`
- Status: approved 2026-12-22 (standing rule of 2026-12-02; recorded at the round-11 integration).
- Resolution: (A): in both modes a failed top-level `readnet` prints its message (an unknown type on stdout, a missing file on stderr) and returns `-1` as its Tcl error. With ON a missing SPICE file reads `Error in SPICE file read: No file <f>` (NG-READ-01); with OFF it reads `ReadNetlist: unable to find file <f>`. Tests: "R11-LVS-4: a missing SPICE file at the console, netgen-compat ON|OFF".
- Options: (A) as above; (B) the message becomes the Tcl result.
- Recommendation: (A).

#### R11-LVS-5: the result of a failed cell lookup at the console
- Status: approved 2026-12-22 (standing rule of 2026-12-02; recorded at the round-11 integration).
- Resolution: (A): with `netgen-compat` ON the result ends in a line end (NG-SET-03, NG-READ-13); with OFF it does not. Tests: "R11-LVS-5: a failed cell lookup at the console ends in a line end, netgen-compat ON" and "..., netgen-compat OFF".
- Options: (A) as above; (B) no line end in either mode.
- Recommendation: (A).

#### R11-LVS-6: keys that calls and cards pass to a defined class
- Status: approved 2026-12-22 (standing rule of 2026-12-02; recorded at the round-11 integration).
- Resolution: (A): a class keeps the keys that its calls and cards pass after its definition (`Cell::call_keys`). With ON, `property add` of such a key prints `Device <c> already has property named "<k>"`, and `property default` deleting such a key prints no `No property` line (NG-PROP-06/-16/-17, NG-HIER-13/-18, NG-SET-05). With OFF neither is printed. In both modes, a call that passes a parameter its defined subcircuit does not declare gives the uncounted warning `LVS-READ-030` `Warning:  Property <k> passed to cell <c> which does not define a default.`. Tests: the four "R11-LVS-6" cases of `console_r11_test.cpp`.
- Options: (A) as above; (B) no call keys.
- Recommendation: (A).

#### R11-LVS-7: the SPICE reader's warning summary and cap with `netgen-compat` ON
- Status: approved 2026-12-22 (standing rule of 2026-12-02; recorded at the round-11 integration). Implemented in round 13 (2026-12-25), with the lvs-netlist-input text transcribed from this row ("Round 13" below).
- Resolution: (A): with ON the SPICE reader prints no `File <f> read with <n> warnings.` summary and no `Too many warnings` cap, and it adds `line number <n> = '<line>'` after the `.ENDS`, parameter-mismatch and self-instance warnings, as NG-READ-03/-04/-07/-08 show. OFF keeps the spec's summary and cap. Until the spec team amends the scenario "Warnings counted per file" and the implementation team lands it, NG-READ-03, -04 and -08 stay recorded deviations (`lvs_cases.py`).
- Options: (A) as above; (B) keep the spec text in both modes and record NG-READ-03/-04/-08 as decided deviations.
- Recommendation: (A).

#### R11-LVS-8: the pin order of the `-list` result and `comp.json`
- Status: approved 2026-12-22 (standing rule of 2026-12-02; recorded at the round-11 integration).
- Resolution: (A): with ON the pin pairs follow the order in which circuit 1's instances first reach each pin's net (NG-REP-01: `{Y A VSS VDD}`); with OFF they follow circuit 1's port order. Test: "R11-LVS-8: the -list result's pins follow netgen's net order, by mode"; canonical data `tests/data/lvs/cmd/expected/comp.json`, `tests/data/lvs/report/top.json`.
- Options: (A) as above; (B) port order in both modes.
- Recommendation: (A).

#### R11-SIM-1: the `Title:` of exported raw files
- Status: approved 2026-12-22 (standing rule of 2026-12-02; recorded at the round-11 integration).
- Resolution: (A): `sim export` writes `Title:` from the first line of the job's stored deck. With `magic-compat` ON it copies ngspice: the leading `*` is kept, ASCII letters are lower case, a double quote becomes a space and the quoted text is kept, and any other unprintable byte becomes `_`. With it OFF the title is the line without its leading `*` and blanks, as the spec gives it. An imported job has no stored deck, so its title is the job id. Tests: the two export title tests of `tests/unit/sim/cmd/sim_command_test.cpp` (ON and OFF).
- Options: (A) as above; (B) keep the job id as the title.
- Recommendation: (A): only this lets an exported file equal ngspice's `write` (Q-SIM-17 compares everything but `Date:` and `Command:`).

#### R11-SIM-2: the plot name, vector order and grid of exported raw files
- Status: approved 2026-12-22 (standing rule of 2026-12-02; recorded at the round-11 integration).
- Resolution: (A), in both modes: `sim export` writes ngspice's analysis name as `Plotname:` (Operating Point, Transient Analysis, AC Analysis, ...), sorts the vectors after the scale in ngspice's name order, and appends ` grid=3` to a frequency scale of at least three points in geometric progression. The stored `result.raw` is unchanged. Tests: `tests/unit/sim/result/result_test.cpp`, `sim_command_test.cpp`.
- Options: (A) as above; (B) keep `tran1` and the engine's vector order.
- Recommendation: (A).

#### R11-SIM-3: a statistical parameter the deck itself assigns
- Status: approved 2026-12-22 (standing rule of 2026-12-02; recorded at the round-11 integration).
- Resolution: (A), in both modes: a process parameter replaces the deck's own top-level `.param` assignment of the same name in place. A deck with two such assignments is refused with `SIM-RUNSET-005`. Before, every sample ran the nominal value (SIMADV-MC-12). Regression test: `tests/unit/sim/runset/montecarlo_test.cpp`.
- Options: (A) replace in place; (B) insert after the model lines (the old behaviour).
- Recommendation: (A).

#### R11-SIM-4: SIM-ENG-02's stray `.spiceinit` run
- Status: approved 2026-12-22 (standing rule of 2026-12-02; recorded at the round-11 integration).
- Resolution: (A): a decided deviation on `messages.txt` and `exit.csv`. The `ps` rows come from the reference run, which reads the stray `.spiceinit`; Hefesto never reads it ("Deterministic engine initialisation"). `tests/golden/deviations.toml` `[SIM-ENG-02]` names the row.
- Options: (A) decided deviation; (B) re-author the case without the `ps` run.
- Recommendation: (A).

#### R11-SIM-5: decks Hefesto refuses before the engine runs
- Status: approved 2026-12-22 (standing rule of 2026-12-02; recorded at the round-11 integration).
- Resolution: (A): a decided deviation on `messages.txt` and `exit.csv` where Hefesto's validation refuses a deck with its own coded diagnostic, so ngspice never prints its message: SIM-CMD-04 (`SIM-RUNSET-007`), SIM-ENG-06 (`SIM-DECK-006`), SIM-NET-08 (`SIM-DECK-023`), SIM-NET-11 (`SIM-DECK-008`, exit 1 where ngspice exits 0).
- Options: (A) decided deviation; (B) pass those decks through to ngspice.
- Recommendation: (A).

#### R11-SIM-6: the location and limits of a PDK's simulation descriptor
- Status: approved 2026-12-22 (standing rule of 2026-12-02, and the standing rule for crafted-input limits: both modes, the recommended value; recorded at the round-11 integration).
- Resolution: (A): the descriptor is `<variant>/libs.tech/hefesto/simulation.json`, a JSON object whose optional `initCommands` is an array of strings. `pdk import` checks it (`SIM-DECK-026`, new `SIM-DECK-027`) and uninstalls the version when it is refused, unless the version was installed before the import (round-11 fix pass; test "A refused re-import keeps the version installed before it"). Files over 1 MiB are refused in both modes. The file is checked only: jobs send the commands of Hefesto's bundled descriptor (`ModelDescriptor::load`); reading the shipped file at job time is an open item for SIMDECK (round-11 fix pass: the spec said the PDK ships the commands the engine sends). Tests: the pdk import descriptor test and the pinned-set deck test (`HEFESTO_REQUIRE_PINNED_NGSPICE=1` on `engine-boundary-release`).
- Options: (A) as above; (B) derive the commands from `libs.tech/ngspice/.spiceinit` (this would reject IHP, whose file holds `osdi` lines).
- Recommendation: (A).

#### R11-SIM-7: lines that only ngspice's batch mode prints
- Status: approved 2026-12-22 (standing rule of 2026-12-02; recorded at the round-11 integration).
- Resolution: (A): a decided deviation for lines that only `ngspice -b` prints, such as `Error: incomplete or empty netlist` after a failed run and the exit status of a run without a circuit. The embedded library prints `Error: circuit not parsed.` instead. Cases: SIM-RES-02, SIM-RES-03 and SIM-RES-09 (SIM-RES-03's failed state matches since the integration fixed the job manager).
- Options: (A) decided deviation; (B) emulate the batch-mode lines.
- Recommendation: (A).

#### R11-SIM-8: the built-in OSDI modules reach the engine (raised as R11-SIM-V1)
- Status: approved 2026-12-22 (standing rule of 2026-12-02: behaviour no row covers; no compat mode involved; recorded at the round-11 integration).
- Resolution: (A): before a job's deck, after the PDK initialisation commands, the job manager sends `set hefesto_osdi_static_only` and then `osdi <module>.osdi` for each OSDI module the PDK descriptor names (names of letters, digits and `_` only). The engine therefore uses its built-in modules (sg13g2: psp103, psp103_nqs, r3_cmc, mosvar, cap_cmomi, cap_cmomf) and never loads a `.osdi` file. An engine built without a module answers its preload with `Error: OSDI model '<m>' is not built into this app` and `Error: Library <m>.osdi couldn't be loaded!`; those two lines are logged and do not fail the job (decks cannot send `osdi`, Q-SIM-9), and a deck that uses the model still fails on its unknown model type (integration fix: every sg13g2 job, resistor decks included, failed on the default engine build). Regression tests: `tests/unit/sim/engine/osdi_load_test.cpp`, "OSDI compact models: a descriptor module the engine lacks is logged and does not fail the job".
- Options: (A) as above; (B) leave the models unloaded (the IHP steps of `beta-e2e` fail with `Unknown model type psp103va`).
- Recommendation: (A).

#### R11-SHELL-1: crafted-input limits of `views.json`
- Status: approved 2026-12-22 (standing rule for crafted-input limits: both modes, the recommended value; recorded at the round-11 integration).
- Resolution: (A): a `views.json` is read up to 1 MiB (1 048 576 bytes). A file with more than 64 panels or 1 024 traces, a malformed document, or a field of the wrong type (an axis scale that is not a string included, round-11 fix pass) is refused whole with `SIM-CMD-014`, and the viewer keeps its traces. So that a saved view always loads again, `sim view panel add` beyond 64 panels and `sim view trace add` of a 1 025th trace are refused with `SIM-CMD-001` `sim view: at most 64 panels` / `at most 1024 traces` (round-11 fix pass). Tests: "A crafted views.json is refused whole" and "Oversized views file" (`tests/unit/shell/waveform_views_test.cpp`), "sim view keeps to the panel and trace limits of views.json" (`waveform_commands_test.cpp`).
- Options: (A) the values above; (B) no limit.
- Recommendation: (A).

#### R11-SHELL-2: the viewer commands' panel, trace and cursor rules
- Status: approved 2026-12-22 (standing rule of 2026-12-02: behaviour no row covers, both modes; recorded at the round-11 integration).
- Resolution: (A): `sim view panel add <k>` inserts an empty panel at k (1 to panels + 1). `panel remove <k>` removes panel k and its traces, and the last panel cannot be removed (`SIM-CMD-001`). `trace add` returns the trace's legend, and `-mode` applies to complex vectors only. `cursor a|b` returns `%.17g`, or an empty list when the cursor is not placed. Tests: `tests/unit/shell/waveform_commands_test.cpp`.
- Options: (A) as above; (B) leave the commands unspecified.
- Recommendation: (A).

### Rows of the round-11 fix pass

Raised by the adversarial review of PR #215 and recorded with the recommended option under the user's standing rules (2026-12-02: follow the recommendation; behaviours no row covers: the reference tool's with the compat mode ON, the intended one with it OFF; security fixes in both modes).

#### R11-SIM-9: the error-stream lines that fail a job
- Status: approved 2026-12-22 (user's standing rule of 2026-12-02: behaviour no row covers, both modes; recorded at the round-11 fix pass).
- Resolution: (A): a failure line is a line that starts with `Error`, a line that contains `Timestep too small`, or the line `run simulation(s) aborted`; the two missing-OSDI preload answers of R11-SIM-8 are not failure lines. ngspice stops a transient on a too-small step with `doAnalyses: TRAN:  Timestep too small; ...` and `run simulation(s) aborted` and prints no `Error` line, so such a job ended `completed` before the round-11 integration (SIM-RES-03). Both modes. Spec: `simulation-analyses-and-results` "Job lifecycle" and its scenario "Convergence failure". Tests: "Convergence failure: ngspice's Timestep too small and aborted lines fail the job", "OSDI compact models: a descriptor module the engine lacks is logged and does not fail the job" (`tests/unit/sim/engine/job_manager_test.cpp`).
- Options: (A) as above; (B) only `Error` lines fail a job (the spec text before).
- Recommendation: (A).

#### R11-SEC-1: indirect ways to a shell in a control section (R10-SEC-5 hardening)
- Status: approved 2026-12-22 (user's standing rule of 2026-12-02: follow the recommendation; both modes; recorded at the round-11 fix pass).
- Resolution: (A): `SIM-DECK-004` also refuses `set` and `setcs` lines that assign `unixcom` as any of their variables (`set foo unixcom`, `set a=1 unixcom`; a quoted name, and a name made by `$` substitution), a control line with a backquote (ngspice runs the backquoted word through the shell), `alias` (an alias can name a forbidden command), and a command word with `$` (substituted before it runs). Comment lines are not checked. Both modes, with and without `allow_control`. Tests: "Indirect ways to a shell are rejected in control sections" (`tests/unit/sim/deck/deck_test.cpp`) and the hostile-deck spellings (`tests/unit/security/m9_deck_hostile_test.cpp`).
- Options: (A) refuse them; (B) rely on the worker's confinement.
- Recommendation: (A): defence in depth, as R10-SEC-5. The backquote behaviour is from ngspice's documented frontend (`frontend/parser/backq.c`), not checked against a local ngspice source.

### Findings for other workstreams (no decision needed)
- Nightly fuzz (`fuzz-nightly.yml`, scheduled on main 2026-12-18 to -22): every run was cancelled at the 150-minute job timeout. Cause (run 50953203752): the `linux-fuzz` build takes 55 to 100 minutes on a cold ccache (100 min on shard 0 that night), then 12 or 13 targets of 98 at 10 minutes each per shard do not fit. PR #204 moves to 16 shards (6 or 7 targets, 60 to 70 minutes); with a 100-minute build that can still exceed 150 minutes: this round's dispatches with at most 3 targets per shard took 117 to 128 minutes per job (builds of 85 to 100 minutes on contended runners), so 6 or 7 targets need about 160 to 170 minutes. Open item for PR #204's owner: more shards (about 24 for 98 targets) or a longer timeout, or a shared build artifact.
- Fuzz findings of the round-11 10-minute runs (fixed this round, both magic-compat settings; no decision needed): `fuzz_tcl_sandbox` left the sandbox root as the process working directory, so libFuzzer could not write new units into the relative corpus path of `fuzz-nightly.yml` (run 51047844726, shard 5); `fuzz_def_reader` hit signed int overflows in the use-index bins (`db/use_index_bins.cpp`, the port of Magic's bpBins.c: roundUp in run 51047844726, shard 0, which crashed the index on a cell about 2e9 units wide; then bin_area in re-run 51078255392), now computed in 64 bits and held to the int range. 600 s re-runs: 51078255392 (fuzz_tcl_sandbox 600 s clean, shard 5 job; the run was cancelled after its other shards had nothing to run) and 51105227785 (fuzz_def_reader 600 s clean, 149 100 runs).
- `sim engine` reports the built-in OSDI modules as `psp103_nqs,r3_cmc,mosvar` (a constant in `sim/cmd/job_cmds.cpp`), while the sg13g2 descriptor needs six (`psp103`, `psp103_nqs`, `r3_cmc`, `mosvar`, `cap_cmomi`, `cap_cmomf`) and the default engine build compiles none in. Open item for the simulation owners with task 20.2.

## Round 13 (2026-12-25)

### Rows of round 13 (lvs)

Raised by the LVS implementation workstream of round 13 (branch `m9-round13-lvs`, no netgen reader; written from the specs, the approved rows and the committed captures only) and recorded with the recommended option under the user's standing rules: 2026-12-02 (follow the recommendation); behaviours that no row covers copy the reference tool with the compat mode ON and do the intended thing with it OFF.

#### R11-LVS-7 (implemented in round 13)
- Status: approved 2026-12-22; implemented 2026-12-25 (round 13). With `netgen-compat` ON the SPICE reader prints no `File <f> read with <n> warnings.` summary and no `Too many warnings` cap, and the `.ENDS occurred outside of a subcircuit!`, `Missing .ENDS statement on subcircuit.`, parameter-list mismatch and self-instance messages are followed by `line number <n> = '<line>'` (the logical line that raised them; at the end of the file, the last line read). OFF keeps the summary and the cap. NG-READ-03 and NG-READ-07 replay; NG-READ-04's stderr now differs only in nesting (spec gap below), NG-READ-08's only in the capture image's include path. Tests: "R11-LVS-7: no warning summary and no cap, netgen-compat ON (NG-READ-03)", "R11-LVS-7: .ENDS and parameter-list warnings quote their line, netgen-compat ON (NG-READ-04, -07)" (`tests/unit/lvs/read/spice_reader_test.cpp`); the OFF scenario "Warnings counted per file" (`spice_scenarios_test.cpp`).

#### R13-LVS-1: `ports` of a cell defined without ports
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; recorded in round 13).
- Resolution: (A): in both modes `ports <c>` prints the unnamed port of a cell defined without ports as `(no pins)`, then `Cell <c> contains 1 ports.` (NG-READ-04). Test: "R13-LVS-1: ports prints (no pins) for a cell defined without ports (NG-READ-04)" (`tests/unit/lvs/cmd/console_r13_test.cpp`).
- Options: (A) as above; (B) an empty line (the behaviour before).
- Recommendation: (A).

#### R13-LVS-2: the `--netgen` console's interactive comparison commands
- Status: approved 2026-12-25 (standing rule of 2026-12-02: behaviour no row covers; recorded in round 13).
- Resolution: (A), in both modes: at the `--netgen` console, `compare <cell1> <cell2>` prepares the pair as the top pair of an `lvs` run without a queue (every subcircuit instance is an unmatched subcell and is flattened, the attempt's empty line and its `disconnected node` lines come first, the latter on stderr without a log, then the contents blocks), reduces it, prints the counts and the subcircuit summary, and keeps the comparison at its initial partition; a pair without devices prints `Circuit <c> contains no devices.`. `compare` returns an empty result and does not queue the pair (`model <c> copy` still answers `Circuits have not been queued for comparison.`, NG-SET-11). `iterate` prints `Please iterate again.` or, when the round changed nothing, `No fractures made: we're done.`; `run [converge|resolve]`, `verify [option]` and `equate nodes|elements` work on the kept comparison (a failed equate prints `Unable to equate ...` on stderr, result 0); `restart` prints the summary with the device and net counts only. Any other console command, and `lvs`, drops the kept comparison; without one, `iterate`, `run` and `restart` print `Need to initialize data structures first!`, `verify` prints `Verify:  no current cell to verify.` (`equivalent` and `unique` return -1), and `equate nodes|elements` fails with `Circuits not being compared, must specify netlists.` (NG-ALG-07, NG-SET-11). Tests: the three "R13-LVS-2" cases of `console_r13_test.cpp`.
- Options: (A) as above; (B) leave the commands out of the console (NG-ALG-07 and NG-SET-11 stay deviations).
- Recommendation: (A).

#### R13-LVS-3: the pin table of a pair that is not equivalent
- Status: approved 2026-12-25 (standing rule of 2026-12-02: behaviour no row covers; recorded in round 13).
- Resolution: (A), in both modes: lvs-hierarchy "Pin matching" rule 1 also pairs the nets of each class that the mismatch report lists (`Comparison::illegal_net_classes()`): the k-th circuit-1 net of a class takes the k-th circuit-2 net of the class, in vertex order, as its partner, and a circuit-2 net past the circuit-1 nets of its class names the class's first circuit-1 net in `(no pin, node is <net>)`. NG-PIN-02 (`A` | `Y **Mismatch**`, `Y` | `EN **Mismatch**`), NG-PIN-05 (`(no pin, node is a)` | `b`) and NG-RED-09 (`a` | `a`, `b` | `b`) replay. Test: "R13-LVS-3: the pin table pairs the nets of a class in order (NG-PIN-02)".
- Options: (A) as above; (B) matched nets only (circuit 1's pins listed as `(no matching pin)`, the behaviour before).
- Recommendation: (A).

#### R13-LVS-4: an empty pin table when circuit 1 has more nets
- Status: approved 2026-12-25 (standing rule of 2026-12-02: behaviour no row covers; recorded in round 13).
- Resolution: (A): with `netgen-compat` ON, a pair that is not equivalent and whose circuit 1 has more nets than circuit 2 (the summary's `Number of nets`) gets the pin table's title and header without rows or closing divider, `Cell pin lists are equivalent.` (result 1) and no port change, so the final result of such a top pair is `Netlists do not match.` (NG-REP-04, NG-REP-07, NG-RED-03's second run; every capture with circuit 1's net count at most circuit 2's lists its pins). With it OFF the pins are matched as R13-LVS-3 states. Tests: "R13-LVS-4: circuit 1 with more nets gets an empty pin table, netgen-compat ON (NG-REP-07)" and "R13-LVS-4: with netgen-compat OFF the pins are still matched".
- Options: (A) as above; (B) match the pins in both modes (NG-REP-04, -07 and NG-RED-03 stay deviations).
- Recommendation: (A).

### Findings for other workstreams (no decision needed)
- Spec text for the LVS spec team (cleanroom.md, SPEC workstream): this round amended `lvs-netlist-input` (R11-LVS-7), `lvs-setup-file` "Query and output commands" (R13-LVS-1), `lvs-command` "netgen command namespace" (R13-LVS-2) and `lvs-hierarchy` "Pin matching" (R13-LVS-3, -4) only by transcribing the approved rows above, with no netgen source involved; the spec team reviews the wording.
- Spec gap (NG-READ-04, lvs-netlist-input "Nesting"): the capture reports the second `.ENDS` of `.subckt outer` / `.subckt inner` / `.ends` / `X1 a b inner` / `.ends` as outside of a subcircuit, so netgen does not resume the enclosing definition after the nested one ends; the spec says it resumes. Left to the LVS spec team; NG-READ-04's stderr stays a deviation.

## Round 14 (2026-12-26)

### Rows of round 14 (lvs)

Raised by the LVS implementation workstream of round 14 (branch `m9-round14-lvs`, no netgen reader; written from the specs, the approved rows, the committed captures and netgen's public reference manual only) and recorded with the recommended option under the user's standing rule of 2026-12-02 (follow the recommendation); behaviours that no row covers copy the reference tool with the compat mode ON and do the intended thing with it OFF.

#### R14-LVS-1: `print`, `exhaustive`, `symmetries`, `matching` and `reinitialize` at the `--netgen` console (NG-ALG-09)
- Status: approved 2026-12-26 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A), in both modes, completing task 12.1's command list (syntax from netgen's public reference manual, texts from NG-ALG-09, `golden-capture.yml` run 51923841034): at the `--netgen` console, on the kept comparison of `compare`: `exhaustive [on|off]` sets or reports its exhaustive mode (`Exhaustive subdivision ENABLED.`/`DISABLED.`, off after `compare`; without a compared pair it prints the state the words ask for); `symmetries` prints, device classes first and then net classes, each class that still holds more than one vertex of each circuit as `Device Automorphism:` or `Net Automorphism:`, its vertices as `  Circuit 0|1: <name>` (circuit 1 is `Circuit 0`), classes and vertices in reverse order, and a line of 18 `-`; `matching [node|element] <name>` returns the other circuit's last vertex of the class of `<name>` (an element with its class's first pin: `nmos:7/drain`), and fails with `No such node.` or `No such element.`, also without a compared pair; `print [-list] [nodes|elements|queue] [legal|illegal]` prints each class as `Net|Device class: count = <n>; magic = <label> -- matching group` and one line `   <name, 20 wide> (circuit 0|1) hash = <key>` per vertex, with `-list` returns `{a a}` per matched pair and `{{m n} {p q}}` per larger class, returns `bad option "<w>": must be nodes, elements, or queue` for another first word, and prints nothing for `queue` or without a compared pair; `automorphisms` is not a command (netgen 1.5.327: `invalid command name`); `reinitialize` clears the console's netlist database (netlists, file numbering, setup state) and keeps the comparison, so `iterate` still steps it; with `netgen-compat` ON, `cells` without arguments while a comparison is kept lists the cells once per compared circuit (NG-ALG-09 prints the empty header twice). The class labels and vertex keys `print` writes are Hefesto's own (Q-LVS-4), and its classes follow Hefesto's class order (Q-LVS-2), so NG-ALG-09's `stdout.txt` is a decided deviation; its stderr and exit status replay. Tests: "R14-LVS-1: exhaustive, symmetries, matching and print on a compared pair (NG-ALG-09)" and "R14-LVS-1: the stepping commands without a compared pair, and reinitialize (NG-ALG-09)" (`console_r14_test.cpp`).
- Options: (A) as above; (B) leave the commands out of the console (task 12.1 stays open); (C) also copy netgen's magic numbers, hashes and class order (needs netgen's hash function, which the specs do not state).
- Recommendation: (A).

#### R14-LVS-2: NG-READ-10, netgen's reading of `generate` and `specify`
- Status: approved 2026-12-26 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A): a decided deviation on NG-READ-10's `stdout.txt` and `stderr.txt`, both modes. netgen 1.5.327 misreads the generate block (`Expected to find instance pin block but got "sub"`, `Expected to find end of instance but got "u"`, a placeholder for a module named `:`, `Warning:  Ignoring subcircuit with no pin names at "a"`, `line number` and `Cell : has no pins` lines) and turns the module into a black box for its `specify` keyword (`Behavioral keyword 'specify' found in source.`, `Module 'top' is not structural verilog, making black-box.`). lvs-netlist-input "Structural Verilog input" elaborates `generate`/`for` loops and skips `specify` blocks, so Hefesto reads the module's devices.
- Options: (A) decided deviation; (B) copy netgen's misreading with `netgen-compat` ON.
- Recommendation: (A): (B) would copy a reader defect that loses the module's devices.

#### R14-LVS-3: the parent net of a proxy pin
- Status: approved 2026-12-26 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A), in both modes: the new parent net of a proxy pin (lvs-hierarchy "Proxy nets") is `dummy_<n>`, n being the instance's pin count with the new pin (the proxy's position), or the next number that names no net when the parent has a net of that name (R6-23 unchanged). NG-PIN-08 and NG-PIN-09 (a third pin: `dummy_3`) and NG-PIN-10 (a fourth pin of a three-port `sub`: `dummy_4`, where the parent's net count before it is 3) agree with it; the earlier rule, the parent's net count before the net, agrees with the first two only. NG-PIN-10 replays. Test: "R14-LVS-3: a proxy pin's parent net is named after the pin's position (NG-PIN-10)" (`tests/unit/lvs/hier/round14_test.cpp`); the R6-23 regression test now names `dummy_3` as the taken name.
- Options: (A) as above; (B) the parent's net count before the net (NG-PIN-10 stays a deviation).
- Recommendation: (A).

#### R14-LVS-4: the compared values of a property error in `comp.json`
- Status: approved 2026-12-26 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A), in both modes: a property-error entry of `comp.json` carries the two values the check compared (after series and parallel reconciliation), when both were numbers: a double as the structured number with `.0` appended when it has no `.` and no exponent (`2000.0`, `1e-6`), an integer as its number (`M` `2`). Other values are written as before. NG-REP-08 (`value` `2000.0` against `3000.0`, no `M` entry) replays; NG-REP-02 and -03 are unchanged. R6-28's `M` rule stays for an entry whose check did not compare numbers. Test: "R14-LVS-4: comp.json holds the compared values of a series-merged pair (NG-REP-08)" (`tests/unit/lvs/cmd/console_r14_test.cpp`).
- Options: (A) as above; (B) the first record's value (the behaviour before).
- Recommendation: (A).

#### R14-LVS-5: `.sim` instance names and records
- Status: approved 2026-12-26 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A): in both modes, a `.sim` record without a position is named `<type><k>`, k counting the records of that type in the file (`p1`, `c1`, `r1`, `e1`, `b1`; a record with a position keeps `<type>@<x>,<y>`), and a record creates its nets in field order (gate first), so `contents` lists `a` of `n a b c` first. With `netgen-compat` ON an `e` record keeps no length and width (NG-READ-11 prints no `properties` row for `e1`); OFF keeps them as for `n` and `p`. NG-READ-11 replays. Tests: "R14-LVS-5: sim records without a position are numbered per type (NG-READ-11)" (`sim_ext_reader_test.cpp`), "R14-LVS-5: contents lists a .sim record's nets in field order (NG-READ-11)" (`console_r14_test.cpp`).
- Options: (A) as above; (B) `<type>:<k>` with one count for all records (the behaviour before).
- Recommendation: (A).

#### R14-LVS-6: the `--netgen` console's channel encoding
- Status: approved 2026-12-26 (user's standing rule of 2026-12-02: behaviour no row covers copies the reference with the compat mode ON).
- Resolution: (A): with `netgen-compat` ON, the `--netgen` console writes its stdout and stderr text (command output and `puts`) as Tcl's Latin-1 channels do: each well-formed UTF-8 sequence of a code point up to U+00FF becomes that byte, one above U+00FF becomes `?`, every other byte is written as it is (NG-NAME-04's `ééx` prints as `E9 E9 78`). Files (`comp.out`, `comp.json`) keep the bytes as read. OFF writes the bytes as read. NG-NAME-04 replays. Test: "R14-LVS-6: the console channels write UTF-8 text in Latin-1 (NG-NAME-04)" (`console_r14_test.cpp`).
- Options: (A) as above; (B) bytes as read in both modes (NG-NAME-04 stays a deviation).
- Recommendation: (A).

#### R14-LVS-7: Verilog placeholders with `netgen-compat` ON
- Status: approved 2026-12-26 (user's standing rule of 2026-12-02: behaviour no row covers copies the reference with the compat mode ON).
- Resolution: (A): with `netgen-compat` ON, a module instanced but not defined in a Verilog read prints the one uncounted stdout line `Creating placeholder cell definition for module <m>.` (no `Call to undefined subcircuit`, so no warning summary), and a SPICE definition that replaces the placeholder prints, after `Verilog placeholder <m> replaced by SPICE definition`, an empty line and the pin table of `_PLACEHOLDER_` against the definition: each placeholder port against the definition's port of the same name (or `(no matching pin)`), then the definition's other ports. OFF keeps the two counted warnings and prints no table. NG-READ-09 replays. Tests: "R14-LVS-7: a Verilog placeholder is one uncounted line, netgen-compat ON (NG-READ-09)", "R14-LVS-7: no placeholder pin table with netgen-compat OFF" and "Verilog placeholder redefined in SPICE" (`verilog_reader_test.cpp`).
- Options: (A) as above; (B) Hefesto's texts in both modes.
- Recommendation: (A).

#### R14-LVS-8: a call of a subcircuit that uses a global net it has no port for
- Status: approved 2026-12-26 (user's standing rule of 2026-12-02: behaviour no row covers copies the reference with the compat mode ON).
- Resolution: (A): with `netgen-compat` ON, reading a SPICE call of a defined subcircuit prints, for each global net the subcircuit uses but has no port for, the uncounted stdout line `No node '<instance>/<net>' found in current cell '<parent>'` (`LVS-READ-031`, info; NG-HIER-09's `No node 'inv:1/VDD' found in current cell 'top'`). OFF prints nothing. The connection itself is unchanged (globals still join by name, lvs-hierarchy "global and convert commands"). NG-HIER-09 replays. Test: "R14-LVS-8: a call of a cell using a global it has no port for, netgen-compat ON (NG-HIER-09)" (`spice_reader_test.cpp`).
- Options: (A) as above; (B) no line in both modes.
- Recommendation: (A).

#### R14-LVS-9: quotes in SPICE tokens and quoted expressions
- Status: approved 2026-12-26 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A), in both modes, a fix to the lvs-netlist-input "Quotes" text, which the reader did not follow: a double quote after a letter opens a quoted string when a closing quote of the same kind follows in the line, and a quote with no closing partner changes nothing (the reader opened no string after a letter and did not look for the partner, so `X1 a b sub p=x"1 + 2"` read `p=x"1` and warned on `+` and `2"`). A value holding a quoted section after other text (`x"1+2"`, `y'1+2'`) is an expression, and a string value of a `(property type mismatch)` line is printed in double quotes, as lvs-property-matching "Value types and promotion" states. NG-READ-14 replays (`(unresolved expression)   "z"`). Tests: "R14-LVS-9: a double quote after a letter opens a quoted string when it is closed (NG-READ-14)", "R14-LVS-9: a quote with no closing partner stays part of the name (NG-REP-04)" (`spice_reader_test.cpp`); the two type-mismatch lines of `properties_test.cpp` now quote their strings.
- Options: (A) as above; (B) keep the reader's rule and record NG-READ-14 as decided.
- Recommendation: (A): it is the spec's text.

#### R14-LVS-10: netgen's hash order in Tcl result lists (NG-READ-06, NG-SET-06)
- Status: approved 2026-12-26 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A): a decided deviation on the `stdout.txt` of NG-READ-06 and NG-SET-06, both modes. `cells list -all` and `property <c>` return their lists inside one Tcl result line in netgen's hash order; Hefesto returns them in read and definition order (Q-LVS-2: Hefesto does not copy hash order; R8-2 for the `cells` header). NG-READ-06's `contents` dump also names the pins of the voltage, current and controlled sources after the transmission line (`t:1/pos` for `vsrc:1`, `isrc:1`, `vcvs:1`) and lists no properties for them, which Hefesto does not copy. Every other line of both cases replays (NG-SET-06's `{w2 0.02}` result: the fix below). The last list of lvs-setup-file's scenario "Implied add and the property list" is netgen's hash order; it is flagged for the LVS spec team below.
- Options: (A) decided deviation; (B) copy netgen's hash function for these lists with `netgen-compat` ON; (C) compare such result lines as sets in `lvs-canonical`.
- Recommendation: (A): (B) needs netgen's hash function, which the specs do not state; (C) would loosen the golden comparison.

### Findings for other workstreams (no decision needed)
- Spec text for the LVS spec team (cleanroom.md, SPEC workstream): this round transcribed the approved rows above into `lvs-hierarchy` "Pin matching" (R14-LVS-3), `lvs-reports` "JSON file" (R14-LVS-4), `lvs-netlist-input` ".sim input" (R14-LVS-5), "Structural Verilog input" (R14-LVS-7) and "SPICE subcircuit calls and placeholders" (R14-LVS-8) and `lvs-command` "netgen command namespace" (R14-LVS-1, R14-LVS-6), with no netgen source involved; the spec team reviews the wording.
- For the LVS spec team: lvs-setup-file scenario "Implied add and the property list" pins the `property {cdev 0}` list in netgen's hash order (`{nf integer 0} {w string 0.0} {m integer 1} ...`); under Q-LVS-2 and R14-LVS-10 Hefesto returns definition order (`{w string 0.0} {nf integer 0} {w2 double 0.02} ...`). The scenario should compare the list as a set or state definition order; not changed by the implementation team.
- Fixes (no row, the spec's text): the implied `property add` result follows lvs-setup-file "Option words" (a `{key tol}` spec in the option word's place returns an empty result; it returned the bad-option text, NG-SET-06); the SPICE "Quotes" rule (R14-LVS-9 records the expression and printing parts).
- NG-READ-08 re-authored: its script writes `input/abs.spice`, holding `.include [pwd]/input/inc2.spice`, before the read, so the capture's `/work` and the replay's work directory each name their own folder; re-captured by `golden-capture.yml` run 51923841034 (NG-READ-08 replays). NG-ALG-09 is new (the console commands of R14-LVS-1), captured by the same run.
- Spec gap (NG-READ-04, lvs-netlist-input "Nesting") unchanged: left to the LVS spec team.
- Still open on the LVS side (not decided, kept deferred with their reasons in `tools/golden/authoring/lvs_cases.py`): the refinement next to illegal classes (NG-HIER-04, -11, -12; R6-15), the second-run databases (NG-HIER-06, NG-PROP-05: netgen keeps the merged property records of the first run), pin matching of NG-PIN-04 (a top pair without devices), NG-PIN-08 and -09 (symmetry resolution and the pin-connection check on an unmerged device), and NG-SET-09 (R6-7's pin-list `equate classes` and the pre-match flatten).

## Round 13, simulation half (2026-12-25)

Recorded by the simulation workstream of M9 round 13 (branch `m9-round13-sim`), which is on neither LVS team and read no netgen or xschem source; xschem behaviour below is taken from the committed SCHEM-SIM captures only. Each row is approved 2026-12-25 under the user's standing rule of 2026-12-02 (follow the recommendation; behaviours no row covers copy the reference tool with the compat mode ON and do the intended thing with it OFF). Rows R13-SCHEM-1 and -2 change `schematic-simulation-integration`, whose text the M8 spec team owns (docs/contributing/cleanroom.md): the spec text is left to them and flagged in `openspec/changes/m9-lvs-simulation/tasks.md` 16.2.

### Rows of round 13 (simulation)

#### R13-SIM-1: a deck's `.meas` statements in a run
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A), in both modes: a line starting with `Error: measure ` is not a failure line, so a run whose `.meas` statement ngspice cannot evaluate (`Error: measure  e1 failed:` for SIMADV-MEAS-04's `ERR` form) completes; the line stays in the job log and that measurement has no value. `sim run` imports the statements of the deck it prepared into the current testbench's measurements ("Import of ngspice measure statements": imported ones replaced, a user measurement of the same name wins, an unchanged list left alone, `SIM-MEAS-005` once per unmapped form), so `sim meas eval <job>` gives their values. Spec: `simulation-analyses-and-results` "Job lifecycle" (scenario "Failed measure statement"), `simulation-measurements-and-statistics` "Import of ngspice measure statements". Tests: "A failed .meas statement is logged and does not fail the job" (`job_manager_test.cpp`), "A run imports the deck's .meas statements" (`sim_command_test.cpp`). SIMADV-MEAS-04 replays.
- Options: (A) as above; (B) keep failing the job on any `Error` line (the M9 R11 behaviour).
- Recommendation: (A): a measurement that cannot be evaluated is not a failed analysis; ngspice's own run exits 0 with the same lines.

#### R13-SIM-2: `sim export -unpadded`
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A), in both modes: `sim export ... -unpadded` writes ` unpadded` after the type on each plot's `Flags:` line, as ngspice's `write` does after `set nopadding`; the data is unchanged (every vector of a plot Hefesto writes has the scale's length). Spec: `simulation-command` "Subcommand table", `simulation-analyses-and-results` "Raw file format". Test: "sim export -unpadded and ngspice's variable names". SIM-RES-11's `acnopad.raw` replays.
- Options: (A) a flag of `sim export`; (B) write `unpadded` always; (C) never (the round-11 deviation).
- Recommendation: (A).

#### R13-SIM-3: the variable names of exported raw files
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A), in both modes, completing R11-SIM-2: `sim export` writes the variable names as ngspice's `write` does: ASCII letters in lower case, `i(<src>)` for `<src>#branch`, and `v(<name>)` for any other voltage vector whose name does not start with `v(` (a `tf` plot's `Transfer_function` and `output_impedance_at_V(out)` become `v(transfer_function)` and `v(output_impedance_at_v(out))`). `result.raw`, `sim vectors` and CSV keep the display names. Spec: "Raw file format". Test: "sim export -unpadded and ngspice's variable names". SIM-RES-01's `tf.raw` replays.
- Options: (A) as above; (B) keep the display names.
- Recommendation: (A): only this makes an exported `tf` plot equal ngspice's.

#### R13-SIM-4: SIM-RES-11's reference `load` run and `trunc.raw`
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A): a decided deviation on SIM-RES-11's `values.csv`, `messages.txt`, `exit.csv` and `trunc.raw`. The reference's `load` run names plots across ngspice's session (`tran1`, `tran2`, `ac3`, ...) where a Hefesto import names them per job, and prints `bad rawfile` and batch-mode lines; `trunc.raw` is the first 3 000 bytes of ngspice's own `write`, whose `Command:` line Hefesto does not copy (Q-SIM-17), so the cut falls elsewhere (the Hefesto side cuts its own export and refuses it on import, SIM-RESULT-002). The multi run's batch-mode error is R11-SIM-7's. The five exported raw files replay.
- Options: (A) decided deviation; (B) emulate ngspice's session numbering in `sim import` and copy its `Command:` line.
- Recommendation: (A).

#### R13-SIM-5: the ngspice console of the SCHEM-SIM captures
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A): a decided deviation on `ngspice.txt` of SCHEM-SIM-08 and -09: it is the console of the reference's `ngspice -b` run (batch-mode lines such as `binary raw file "sim08.raw"` and `Note: Simulation executed from .control section`); Hefesto runs the deck in its embedded engine, whose console is the job's `log.txt` (the shared library's banner and notes). Their raw file, stdout, stderr and exit status replay on the engine leg.
- Options: (A) decided deviation; (B) emulate the batch console.
- Recommendation: (A), as R11-SIM-7.

#### R13-SIM-6: every plot of a run
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A), in both modes ("Final vector retrieval" asked for every plot; the job kept the current one): the adapter records the engine's plots when the deck is loaded and sends every newer plot but `const`, oldest first, each vector naming its plot (engine ABI 4, worker protocol 3: a vec frame carries the plot name; a final send of several plots voids a streamed plot only when it is not the first one sent). The plots are named per job as a fresh ngspice session names them (`op1`, `tran1`; `noise1`, `noise2`). `sim export` without `-plot` writes every plot to a raw file and the last plot to CSV; `result.raw` and `job.json` hold every plot; measurements, probes, annotation and the viewer read the last plot. A run of one plot is unchanged, `result.raw` streamed while it runs included (Q-SIM-40). Spec: "Final vector retrieval" (scenario "Every plot of an op and tran run"), `simulation-command` "Subcommand table". Tests: `worker_host_ngspice_test.cpp` "Final vector retrieval: the real adapter sends every plot of the run", `worker_engine_test.cpp`, `job_manager_test.cpp`, `sim_command_test.cpp` "A job of two plots lists, reads and exports both", `frames_test.cpp`. SIM-RES-01 replays; SIM-RUN-03's `optran.raw` and SIM-RES-11's `multi.raw` replay.
- Options: (A) as above; (B) keep the last plot only (the M9 R11 deviation).
- Recommendation: (A).

#### R13-SIM-7: the vectors of run-set points that their retention does not keep (R10-PERF-3)
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A), in both modes: with `keep` `none` or `measured`, a run set started with `-wait` cuts each point's vectors in memory as soon as its job ends, to its last plot's scale and the vectors the testbench's measurements read (`JobManager::retain_vectors`); a point that keeps its whole `result.raw` under `none` (index 0, a Monte Carlo nominal point) keeps them all. The stored files and measurements are unchanged; `sim vector` of such a point job reads the kept vectors only. Spec: `simulation-sweeps` "Run set storage". Tests: "runset run -keep none frees each point's unneeded vectors" (`meas_cmd_test.cpp`), "retain_vectors keeps only what a finished job's caller still needs" (`job_manager_test.cpp`). No sim-bench workload, threshold or baseline changed.
- Options: (A) as above; (B) free the vectors only after the run set is stored; (C) keep them (the M9 R10 behaviour: about 83 MB per point of the 1 000-element ladder).
- Recommendation: (A): only (A) bounds the memory of a long run set by its measured vectors.

#### R13-SCHEM-1: the raw file of `xschem simulate`, xschem-compat ON
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: behaviour no row covers copies the reference with the compat mode ON, the intended behaviour with it OFF). Spec text: left to the M8 spec team (flagged in task 16.2).
- Resolution: (A): with `xschem-compat` ON, `xschem simulate` also writes the job's stored result where xschem's simulator leaves its raw file, `<netlist folder>/<schematic name>.raw`, before its callback, so the callback's `xschem raw_read <that file>` loads it (SCHEM-SIM-09). OFF writes nothing there (the job's result stays in `sim/<job>/result.raw`, which OFF loads before the callback). Test: "xschem simulate leaves the raw file in the netlist folder with xschem-compat ON" (`tests/unit/schem/sim/simulate_test.cpp`, both modes).
- Options: (A) as above; (B) nothing written outside the job folder in both modes.
- Recommendation: (A).

#### R13-SCHEM-2: xschem's exit-time `free_rawfile` line, xschem-compat ON
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: behaviour no row covers copies the reference with the compat mode ON). Spec text: left to the M8 spec team (flagged in task 16.2).
- Resolution: (A): when a headless `hefesto-cli` session ends with `xschem` results loaded, the results are unloaded, which with `xschem-compat` ON prints xschem's `free_rawfile(): clearing data` on stderr as xschem does at exit (SCHEM-SIM-09; SCHEM-SIM-01's stderr shows it too). OFF prints nothing. Test: "The session's end unloads the xschem results" (`simulate_test.cpp`, both modes).
- Options: (A) as above; (B) print nothing at exit.
- Recommendation: (A).

### Amendments of earlier rows (round 13)
- R11-SIM-7 also covers SIM-RUN-03's `exit.csv` and SIM-RES-11's multi run (`messages.txt`, `exit.csv`): after a `.control` section's `op` and `tran`, the reference's `ngspice -b` prints `Error: no data saved for Transient analysis; analysis not run` and exits 1 although it writes the transient plot; the embedded library runs the same section (checked with hefesto-cli on this branch) and prints no such line. Their raw files replay.
- R7-GOLDEN-3 covers `xschem raw list` with `xschem-compat` ON: one name per line as SCHEM-SIM-01 and -08 capture it (M9 R13 implementation; the test "xschem raw formats with xschem-compat ON" asserts it).

## Round 14, simulation half (2026-12-26)

Recorded by the simulation workstream of M9 round 14 (branch `m9-round14-sim`), which is on neither LVS team and read no netgen, xschem or Magic source. Each row is approved 2026-12-26 (user's standing rule of 2026-12-02: follow the recommendation). Row R14-SIM-2 adds subcommands to `simulation-command` and `simulation-measurements-and-statistics`; its spec text is transcribed from this row only and flagged for the spec team in `openspec/changes/m9-lvs-simulation/tasks.md` 15.4.

### Rows of round 14 (simulation)

#### R14-SIM-1: the `osdi` pair of `sim engine`
- Status: approved 2026-12-26 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A), in both modes: `sim engine`'s `osdi` value lists the OSDI modules the build compiles into the engine (one per `<module>.symbols` of `HEFESTO_NGSPICE_OSDI_DIR`, the objects `third_party/ngspice/cmake/Registries.cmake` registers), sorted by name and comma-separated; it is empty for a build without them. Before, it was the constant `psp103_nqs,r3_cmc,mosvar`, which matched no build: the default engine build compiles none in, and the sg13g2 builds of `beta-e2e` and `engine-boundary-release` compile six (`cap_cmomf,cap_cmomi,mosvar,psp103,psp103_nqs,r3_cmc`). Spec: `simulation-command` "Engine subcommand". Tests: "sim engine returns its key-value pairs in order" (`tests/unit/sim/cmd/sim_command_test.cpp`, the build's list) and the `engine-boundary-release` step that compares `sim engine` with the engine manifest's `osdi_modules`. Closes the open item of round 11 ("Findings for other workstreams").
- Options: (A) the build's modules; (B) the worker reports them in its hello (a worker protocol change); (C) keep the constant.
- Recommendation: (A): the list is fixed when the engine is built, and the core and the engine come from one build tree; (B) can replace it when the hello reports the features (open item of M9 R4).

#### R14-SIM-2: `sim stats given`, the statistics of given values
- Status: approved 2026-12-26 (user's standing rule of 2026-12-02: follow the recommendation). Spec text: transcribed from this row; left to the spec team for review (task 15.4).
- Resolution: (A), in both modes: `sim stats given values <list> [<limit…> [-scale <x>]]`, `sim stats given spec <value> <limit…> [-scale <x>]`, `sim stats given yield <passes> <counted>`, `sim stats given corr <list> <list> [-spearman]` and `sim stats given stop <samples> <h> <failed indices> [-exclude]` compute the formulas of `simulation-measurements-and-statistics` ("Specifications", "Descriptive statistics", "Yield", "Process capability", "Histograms", "Correlation") and the checkpoint rule of `simulation-monte-carlo` "Failed samples and early stopping" on values given in the call, without a run set. A list item or value `-` has no value; results are key-value pairs, an undefined value the empty string, as `sim stats <run set>` returns them (`values` adds `bins`, the default bin count; `yield` adds `half`, the Wilson half-width). Counts are whole numbers with `passes ≤ counted ≤ 100 000` and `samples ≤ 100 000` (the list and sample limits); a bad count, lists of different lengths, `h ≤ 0` or a failed index outside the samples fail with `SIM-MEAS-006`. As for `yield`, `corr` and `export`, a run set whose id is `given` takes precedence. Spec: `simulation-measurements-and-statistics` "Measurement and statistics command options" (scenario "Statistics of given values"). Tests: `tests/unit/sim/cmd/stats_given_test.cpp`. SIMADV-MEAS-06, -07 and MC-11 now write their rows through it and replay on the golden legs; SIMADV-MEAS-05 writes its margins and no-value result through it.
- Options: (A) a `given` subcommand of `sim stats`; (B) a separate `sim` option for scripts; (C) none: the four cases stay deviations checked by unit tests only.
- Recommendation: (A): the library functions are reachable from a script under the command that already returns them for run sets, and no run set or engine is needed.

#### R14-SIM-3: when an optional section variable's library is used
- Status: approved 2026-12-26 (user's standing rule of 2026-12-02: follow the recommendation; the reader's limits under the standing rule for crafted-input limits, both modes).
- Resolution: (A), in both modes, implementing `simulation-corners` "Bundled corner tables" ("used when the DUT netlist instantiates a subcircuit or model defined in that file"): a variable's devices are the `.subckt` and `.model` names of its section at the corner (the cards between `.lib <word>` and `.endl` of its file in the PDK store, and the files and sections those cards include), so gf180mcu's variables, which share `sm141064.ngspice`, are told apart; the deck uses the variable when an element card of the prepared deck (not a comment or dot card, and not the element's own name) names one of them, and its `.lib` line then follows the always-used lines (the deck is prepared again with it). The reader stops at 8 include levels, 64 files and 16 MiB per file. Before, only the always-used variable was written, so an sg13g2 deck with an `rppd` resistor failed (`SIMADV-CO-04`). Tests: "R14-SIM-3: an optional variable's section names its devices", "R14-SIM-3: the deck gets an optional library only when it uses its devices" (`tests/unit/sim/deck/optional_models_test.cpp`); SIMADV-CO-04 on the engine leg.
- Options: (A) as above; (B) the names of the whole file; (C) a fixed device list per variable in the descriptor.
- Recommendation: (A): (B) would load every gf180mcu variable with any device of the shared file, and (C) duplicates the PDK's own definitions.

#### R14-SIM-4: `magic.txt` of the layout DUT cases
- Status: approved 2026-12-26 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A): a decided deviation on `magic.txt` of the layout DUT cases whose DUT texts replay (SIM-NET-01, -02, -03, SIM-RES-06, SIM-UI-04, -05 and -06 in this round): it is the reference's Magic session that wrote the DUT texts with `ext2spice` under the forced settings (Magic's console, the files it wrote, the node lines of its `.ext` files). Hefesto's `sim` extracts the layout DUT in memory and prints no such session; its DUT text (the lines between the composed deck's title and its `Xdut` instance) is compared byte for byte with Magic's file instead (`hv_dut`, `tools/golden/authoring/sim_cases.py`), and Magic's console and `.ext` files are covered by the EXTRACT and NETLIST golden suites. SIM-NET-01's `inv-before.spice` and `inv.spice`, SIM-NET-02's `inv-none.spice`, `inv-c.spice` and `inv-rc.spice`, the `buf.spice` of SIM-NET-03, SIM-RES-06 and SIM-UI-04, SIM-UI-05's `inv.spice` and SIM-UI-06's `inv-rc.spice` replay (local engine replay, 2026-12-26); their testbench runs stay deferred (the reference decks are not Hefesto's composition). SIM-NET-04 (Hefesto renames the case collision, Q-SIM-6) and SIM-NET-12 (re-runs with `-regenerate`) are unchanged.
- Options: (A) decided deviation; (B) run Magic's `dut.tcl` through hefesto-cli's Magic mode in the case (it would compare the extraction commands, not `sim`'s layout DUT).
- Recommendation: (A).

## Round 15 (2026-12-26)

### Rows of round 15 (lvs)

Raised by the LVS implementation workstream of round 15 (branch `m9-round15-lvs`, no netgen reader; written from the specs, the approved rows, the committed captures, the probe captures of `golden-capture.yml` run 51986905993 and netgen's public reference manual only) and recorded with the recommended option under the user's standing rule of 2026-12-02 (follow the recommendation); behaviours that no row covers copy the reference tool with the compat mode ON and do the intended thing with it OFF.

#### R15-LVS-1: net keys next to an illegal class (amends R6-15 ON; NG-HIER-11)
- Status: approved 2026-12-26 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A): with `netgen-compat` ON a net's refinement key carries over from round to round as a device's does (the new key is the previous key XOR the sum over its pins; the previous key is the fanout at the initial partition), and R6-15's rule is kept (a pin whose neighbour is in an illegal class adds nothing). The nets of the combined illegal class then stay apart by what told them apart before the class was combined: NG-HIER-11's nets B, Y and VDD end as one mismatch class next to the illegal pmos class while A, VSS and n1 match, as netgen lists them (R6-15 alone left B, Y and VDD in three classes). NG-PIN-02, -05, NG-REP-04 and NG-RED-03, which R6-15 was made for, are unchanged. OFF is unchanged (the spec's coarsest equitable refinement). NG-HIER-11 replays. Test: "R15-LVS-1: nets next to an illegal device class stay one class, netgen-compat ON (NG-HIER-11)" (`tests/unit/lvs/cmd/console_r15_test.cpp`); the R6-15 tests of `partition_test.cpp` pass unchanged.
- Options: (A) as above; (B) a pin on a device of an illegal class adds its pin label only (tried: NG-HIER-11 replays, NG-RED-03 splits its 2:2 class by pin label and fails); (C) leave R6-15 as it is (NG-HIER-11 stays a deviation).
- Recommendation: (A): the only rule tried that replays NG-HIER-11 and keeps every capture R6-15 was made for.

#### R15-LVS-2: the pin table of NG-HIER-04 and NG-HIER-12 (netgen's order inside a mismatch class)
- Status: approved 2026-12-26 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A): a decided deviation on the `stdout.txt` and `comp.out` of NG-HIER-04 and NG-HIER-12, both modes. With R15-LVS-1 both cases list the same mismatch classes as netgen (the nets B, Y and VDD in one class); the pin table of the top pair, which is not equivalent, then pairs the nets of that class in order (R13-LVS-3). netgen's order inside the class is circuit 1 Y, VDD, B against circuit 2 B, Y, VDD (rows `Y` | `B **Mismatch**`, `VDD` | `Y **Mismatch**`, `B` | `VDD **Mismatch**`, so `Cell pin lists for top and top altered to match.` and `Top level cell failed pin matching.`); it follows netgen's hash values, which Hefesto does not copy (Q-LVS-4, Q-LVS-2). Hefesto pairs a class's nets in vertex order (B-B, Y-Y, VDD-VDD), so its pin lists are equivalent and the final result is `Netlists do not match.`. Every other line of both cases replays.
- Options: (A) decided deviation; (B) copy netgen's class order with `netgen-compat` ON (needs netgen's hash function, which the specs do not state).
- Recommendation: (A), as R14-LVS-1 and R14-LVS-10.

#### R15-LVS-3: a kept black box paired with a newly read cell (NG-HIER-06)
- Status: approved 2026-12-26 (user's standing rule of 2026-12-02: behaviour no row covers copies the reference with the compat mode ON).
- Resolution: (A): with `netgen-compat` ON, when a later `lvs` on the console's kept databases pairs a black-box cell that an earlier run matched with a cell this run read, the pair is compared by its pins as a black box but logs no `Circuit <n> cell <c> is a black box; will not flatten Circuit <m>` line (NG-HIER-06's second run: the empty `adc` read with `-blackbox` in the first run against the newly read `adc` with a resistor). OFF logs the line. NG-HIER-06 replays. Test: "R15-LVS-3: a kept black box paired with a newly read cell logs no black-box line, netgen-compat ON (NG-HIER-06)" (`console_r15_test.cpp`, both modes).
- Options: (A) as above; (B) the line in both modes (NG-HIER-06 stays a deviation).
- Recommendation: (A).

#### R15-LVS-4: pin matching of a top pair without devices (NG-PIN-04)
- Status: approved 2026-12-26 (user's standing rule of 2026-12-02: behaviour no row covers copies the reference with the compat mode ON).
- Resolution: (A): with `netgen-compat` ON, (1) a circuit-2 pin paired by name with its trailing `!` ignored (lvs-hierarchy "Pin matching" rule 2) is shown in the pin table without the `!` (`VDD` | `VDD` for circuit 2's `VDD!`), and (2) an unpaired disconnected circuit-2 pin of a top pair whose two cells hold no instance (the pins R8-4 lists twice) leaves the pin result at 1, so the pin lists are equivalent and the final result is `verify only`'s `Verify:  cell <file> has no elements and/or nodes.  Not checked.` (NG-PIN-04). OFF shows the name as read and makes the top pair's result 0 (rule 3). NG-PIN-04 replays. Tests: "R15-LVS-4: a top pair without devices keeps its pin list, netgen-compat ON (NG-PIN-04)" (`console_r15_test.cpp`, both modes); the reference model of "Pin matching by name pairs as the quadratic rule did" (`round8_test.cpp`) shows the name without `!` with ON.
- Options: (A) as above; (B) Hefesto's table and result in both modes.
- Recommendation: (A).

#### R15-LVS-5: a circuit-1 cell whose every port pin matching removed (NG-SET-09)
- Status: approved 2026-12-26 (user's standing rule of 2026-12-02: behaviour no row covers copies the reference with the compat mode ON).
- Resolution: (A): with `netgen-compat` ON, when pin matching removes every port of circuit 1's cell (rule 4: unpaired disconnected ports), the cell's instances, left without pins, are removed from their parents (NG-SET-09: circuit 1's empty `blk`, after `equate classes "-circuit1 blk" {p q} "-circuit2 blk2" {y x}` paired none of its pins; `top` then holds `XY_inv` only, the pre-match flattens circuit 2's `blk2`, `Flattening instances of blk2 in cell top (1) makes a better match`, and `top` matches uniquely). OFF keeps the pinless instances. In both modes, flattening copies into the parent only the subcircuit's nets that are ports, globals or used by a pin of its instances (a net nothing connects to is not created: circuit 2's `blk2`, whose ports pin matching left out, adds no nets to `top`, as netgen's `Circuit contains 2 nets` shows). NG-SET-09 replays (R6-7's ON rule for black boxes). Test: "R15-LVS-5: a circuit-1 cell left without ports drops its instances, netgen-compat ON (NG-SET-09)" (`console_r15_test.cpp`).
- Options: (A) as above; (B) keep the pinless instances in both modes (NG-SET-09 stays a deviation).
- Recommendation: (A).

#### R15-LVS-6: NG-SET-10 re-authored; the pre-match heuristics 2 and 3 count shared child classes only
- Status: approved 2026-12-26 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A): the probe capture `golden-capture.yml` run 51986905993 ran each `ignore` line of NG-SET-10 on its own: netgen 1.5.327 exits 139 on `ignore shorted "-circuit1 decap"` (the line that removes circuit 1's shorted `X3 vss vss decap`), alone and with the others, and on `ignore shorted decap`; `ignore class "-circuit1 fill_2"`, `ignore shorted "-circuit2 decap"` and the one-word `ignore decap` complete. NG-SET-10 keeps those three lines (capture-blocked flag removed; captured by `golden-capture.yml` run 51994601620 and replays). Hefesto removes the shorted instance without a crash in both modes (lvs-setup-file scenario "ignore commands do not crash", `commands_test.cpp`). The probes also showed two differences, fixed here: (1) the pre-match heuristics 2 and 3 (lvs-hierarchy "Pre-match flattening") count, as heuristic 1 does, only the child classes present in both circuits, both modes (circuit 1's `decap` is flattened although its capacitor has no partner in circuit 2's `top`: `Flattening instances of decap in cell top (0) makes a better match`); (2) with `netgen-compat` ON, `ignore` with fewer than two words reports `wrong # args: should be "ignore [class] valid_cellname"` as netgen does; OFF keeps `ignore class|shorted <valid_cellname>`. Tests: the per-mode text in `commands_test.cpp` (Q-LVS-22 case); the three probe cases replayed through `hefesto-cli --netgen` locally (3 of 3 pass) before NG-SET-10 was re-authored.
- Options: (A) as above; (B) keep NG-SET-10 capture-blocked.
- Recommendation: (A).

### Findings for other workstreams (no decision needed)
- Spec text for the LVS spec team (cleanroom.md, SPEC workstream): this round transcribed the approved rows above into `lvs-comparison-algorithm` "Iterative refinement" (R15-LVS-1), `lvs-hierarchy` "Preparing a cell pair" (R15-LVS-3), "Pin matching" (R15-LVS-4, -5), "Pre-match flattening" and "Flattening semantics" (R15-LVS-5, -6) and `lvs-setup-file` "ignore command" (R15-LVS-6), with no netgen source involved; the spec team reviews the wording.
- Spec gap (NG-READ-04, lvs-netlist-input "Nesting") unchanged: left to the LVS spec team.
- Still open on the LVS side (kept deferred with their reasons in `tools/golden/authoring/lvs_cases.py`): NG-PIN-08 and -09 (mirror cases: netgen's property-value stage splits the symmetric resistor class and reports the pin-connection flags of unmerged devices differently depending on which circuit holds the unconnected net; the two captures do not settle the rule, new probe cases are needed) and NG-PROP-05 (netgen's second run sees the first run's parallel merge as one record with the combined W; Hefesto keeps the records and combines them again under the second run's setup).

## Round 15, simulation half (2026-12-26)

Recorded by the simulation workstream of M9 round 15 (branch `m9-round15-sim`), which is on neither LVS team and read no netgen, xschem or Magic source. Each row is approved 2026-12-26 (user's standing rule of 2026-12-02: follow the recommendation). Row R15-SIM-2 adds a subcommand to `simulation-command`; its spec text is transcribed from this row only and flagged for the spec team in `openspec/changes/m9-lvs-simulation/tasks.md` 15.3.

### Rows of round 15 (simulation)

#### R15-SIM-1: SIM-NET-12 without `sim run -regenerate`
- Status: approved 2026-12-26 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A): `simulation-netlist-preparation` "Deck delivery" names a "regenerate" choice for the re-run of a stored job, but `simulation-command` defines no command that re-runs a stored job (its `run` syntax is `run [-corner <name>|-all] [-wait]`), so no `-regenerate` option is added in this round; the command is left to the spec team (tasks.md 13.4). SIM-NET-12's Hefesto side runs the testbench before and after the layout edit (`sim run` prepares the deck again each time, re-extracting the edited cell) and writes the DUT text of each deck (`hv_dut`), compared byte for byte with Magic's `inv-before.spice` and `inv-after.spice`, as SIM-NET-01 does; its `magic.txt` is decided under R14-SIM-4.
- Options: (A) as above; (B) add `sim run -regenerate` without spec text (not allowed: the spec team owns the command table); (C) leave SIM-NET-12 deferred.
- Recommendation: (A): the compared outputs are the two DUT texts, which do not depend on the option.

#### R15-SIM-2: a worker-kill hook, `sim engine kill`
- Status: approved 2026-12-26 (user's standing rule of 2026-12-02: follow the recommendation). Spec text: transcribed from this row; left to the spec team for review (task 15.3).
- Resolution: (A), in both modes: `sim engine kill <point>` arms a one-shot kill for run-set point `<point>` (a whole number of at least 0, the index `sim runset points` lists; Monte Carlo sample `k` of a run set with a nominal sample is point `k + 1`). The next job started for that point (its job id ends in `-p<point>`) has its worker process killed (SIGKILL, `Engine::kill_worker`) after its deck loads and before its run starts; the job fails with `simulation engine terminated` (SIM-ENGINE-030, with the worker's `killed by signal 9`), its worker gets a new engine for the next job, and the kill is disarmed. `sim engine kill` returns the armed point or an empty string; `sim engine kill off` disarms. On iPadOS `sim engine kill <point>` fails with `sim engine kill: the engine has no worker process on this platform`; an engine without a worker process (the developer in-process engine) refuses the kill with `SIM-ENGINE-041`, which is not a fault (the job fails, the engine is kept). Spec: `simulation-command` "Engine subcommand" (scenario "A killed worker fails only its point"). Tests: "R15-SIM-2: an armed worker kill fails only its run-set point, once", "R15-SIM-2: a disarmed kill and an engine without a worker" (`tests/unit/sim/engine/job_manager_test.cpp`), "R15-SIM-2: sim engine kill arms, returns and disarms the point" (`tests/unit/sim/cmd/sim_command_test.cpp`); SIMADV-MC-10 on the engine leg (500 samples on 4 workers, point 234 killed).
- Options: (A) as above; (B) an environment variable read by the run-set runner (no command; a release binary whose behaviour depends on the environment, and the golden harness has no per-case environment for hefesto-cli); (C) `sim engine kill <job>` killing a running job's worker at once (a Monte Carlo sample of this deck runs in milliseconds, so a script cannot hit sample 233 reliably).
- Recommendation: (A): the kill is deterministic (armed before the run set starts, applied between load and run), it exercises the real crash path (the worker process dies, WorkerEngine sees its exit), and it is visible in the command help like the other engine controls.

#### R15-SIM-3: SIM-NET-04, the case collision against Magic and ngspice
- Status: approved 2026-12-26 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A): a decided deviation on SIM-NET-04's `inv.spice` and `op.raw`. The DUT has labels `A` and `a` on different nets; Magic's `ext2spice` keeps both names and the reference ngspice, which reads names case-insensitively, merges them into one node, while Hefesto renames the second to `a__c1` and writes each renamed card on one line, as `simulation-netlist-preparation` "Case-collision handling" requires (Q-SIM-6; native in both modes). The DUT text therefore differs from Magic's exactly on the renamed cards, and the op run is a different circuit (two nodes, not one). The rename is covered by the unit tests "Nets A and a" and "Renamed node keeps its layout name"; `magic.txt` is decided under R14-SIM-4; `messages.txt` and `exit.csv` stay compared. SIM-NET-04's Hefesto side now composes the testbench (`A` to `in`, `a` to `out`, the min tech's models as extra lines) and writes its DUT text with `hv_dut`.
- Options: (A) decided deviation; (B) undo the rename in the compared text (it would compare a text Hefesto never sends); (C) leave it deferred.
- Recommendation: (A): the difference is the specified behaviour, not a missing feature.

#### R15-SIM-4: a device current's name in an exported raw file
- Status: approved 2026-12-26 (user's standing rule of 2026-12-02: follow the recommendation). Spec text: transcribed from this row; left to the spec team for review (task 13.3).
- Resolution: (A), in both modes: `sim export` writes a current vector whose name does not start with `i(` and does not end in `#branch` as `i(<name>)`, as ngspice's `write` does for the device currents `savecurrents` saves (`@m.xdut.xinv_0.m1000[ib]` is written `i(@m.xdut.xinv_0.m1000[ib])`; golden-capture run 51965832702, SIM-RES-06 `currents.raw`, SIM-UI-06 `rc.raw`). Before, R13-SIM-3 wrapped only voltages and `#branch` currents, so those raw files differed from ngspice's. `sim vectors` keeps the stored name. Spec: `simulation-analyses-and-results` "Raw file format". Test: "Exported raw names wrap a device current in i()" (`tests/unit/sim/result/result_test.cpp`).
- Options: (A) as above; (B) leave the stored name (the exported file is not what ngspice writes).
- Recommendation: (A): the requirement already says the names are written as ngspice's `write` gives them.

#### R15-SIM-5: SCHEM-SIM-01's `ngspice.txt`
- Status: approved 2026-12-26 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A): SCHEM-SIM-01 now simulates `dc_lv_nmos.sch` through the embedded engine on the engine leg (task 16.1); its `ngspice.txt` is the reference's `ngspice -b` console and is decided as SCHEM-SIM-08's and -09's are under R13-SIM-5. Its raw file, `stdout.txt` (the `xschem raw` queries), `stderr.txt` and exit status are compared (`ci.yml` engine-boundary-release run 51971466240: stdout, stderr and the exit status matched; the raw file's `Title:` kept the replay folder in lower case, which `replay.py` now writes as `/pdk` too).
- Options: (A) decided deviation on `ngspice.txt`; (B) keep the case deferred.
- Recommendation: (A).

## Round 16 (2026-12-27)

### Rows of round 16 (lvs)

Raised by the LVS implementation workstream of round 16 (branch `m9-round16-lvs`, no netgen reader; written from the specs, the approved rows, the committed captures, the probe captures of `golden-capture.yml` run 52021737409 and netgen's public reference manual only) and recorded with the recommended option under the user's standing rule of 2026-12-02 (follow the recommendation); behaviours that no row covers copy the reference tool with the compat mode ON and do the intended thing with it OFF.

The probe run captured ten variants of NG-PIN-08/-09 (which circuit holds the dangling net, which resistor holds it, on which pin, distinct values, both circuits dangling, the pair compared as top cells) and four of NG-PROP-05 (`property default` first, both circuits merged, a failed first run, the circuits swapped). The temporary branch was deleted; six variants are kept as NG-PIN-11..14 and NG-PROP-24, -25.

#### R16-LVS-1: pin-connection flags of unmerged devices (NG-PIN-08, NG-PIN-09)
- Status: approved 2026-12-27 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A): with `netgen-compat` ON (1) a primitive device that no parallel merge touched also carries the no-connect flag on each pin whose net has one connection and is not a port, where reduction reads no-connects as one net (a subcircuit call is not flagged: its proxy pin's `dummy_<n>` net would be); (2) the check of a matched pair reads circuit 1's flags: a pin of circuit 1 that carries a flag disagrees with circuit 2's pin when their flag values differ, a pin without a flag counting 0, so circuit 2's dangling net alone is no error (NG-PIN-08, probes P02, P04, P06, P10) and circuit 1's is (NG-PIN-09, P03, P05, P07, P09), also in a top cell (P09); (3) a pin without a flag prints as `tied together (0)`; (4) when circuit 2's device carries no flag, its line names the partner of circuit 1's pin in the first permutable pair (NG-PIN-09: circuit 1's r:2 pin n against circuit 2's r:2 pin Y; P05: pin n on the first pin against pin C), while merged devices name the same pin (NG-PROP-12, -18). OFF is unchanged: only merged devices carry flags and a pin disagrees when both sides carry different flags. Tests: "R16-LVS-1: ..." (`tests/unit/lvs/cmd/console_r16_test.cpp`, both modes).
- Options: (A) as above; (B) leave NG-PIN-08 and -09 deviations.
- Recommendation: (A): the only rule found that replays both captures and the ten probes.

#### R16-LVS-2: the property stage of symmetry resolution with pin-connection flags (NG-PIN-08)
- Status: approved 2026-12-27 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A): with `netgen-compat` ON, stage (a) of "Symmetry resolution" compares a circuit-1 reference with the other circuit-1 devices of its class by their property values only, and with a circuit-2 device by the values and the circuit-2 device's flags (the mirror of R16-LVS-1's rule); circuit 2's devices join the reference's group in class order up to the first that does not match. So NG-PIN-08's stage pairs the resistors whose flags agree first (no `Resolving symmetries by pin name.`), while with circuit 2's flagged resistor first (P02, NG-PIN-11) or a flag on circuit 1's side only (NG-PIN-09, P03, P05, P08, P09) the stage pairs nothing and pin names resolve the class, as netgen logs. P01 (both circuits flagged on their second resistor) and the distinct values of P06, P07 resolve in the stage. OFF is unchanged (lvs-comparison-algorithm stage (a) as specified: every matching device of each circuit). Test: "R16-LVS-2: ..." (`console_r16_test.cpp`, both modes).
- Options: (A) as above; (B) leave NG-PIN-08 a deviation.
- Recommendation: (A): every variant of the probe run agrees with it; the simpler rules tried (flag equality with every matching candidate, in-order pairing) each contradict at least one probe.

#### R16-LVS-3: combined property records kept for a later run (NG-PROP-05)
- Status: approved 2026-12-27 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A): with `netgen-compat` ON, when an `lvs` run ends, each device of an equivalent pair whose property check combined several of its records into fewer keeps the combined records (the instance's first record, without series markers, with each compared key set to the combined value), whether the check passed or failed, so a later `lvs` on the console's kept databases sees one device with the combined values: NG-PROP-05's second run compares circuit 1's W=2u record (no `2->1` in the summary) and matches; the probe of a failed first run (P3, NG-PROP-24) and of the circuits swapped (P4, NG-PROP-25) agree. The records are written after the final result, so the run's own later checks see the records reduction left (a check written back at once changed NG-RED-04 and -08's verdicts). OFF keeps the records reduction left, so each run combines them under its own setup, as a first run would. The probe that ran `property default` first (P1) is not settled: Hefesto's default check does not fold the multiplier into W, netgen's later run sees a record that matches W=2u; left as a finding, no golden. Test: "R16-LVS-3: ..." (`console_r16_test.cpp`, both modes).
- Options: (A) as above; (B) both modes (the spec says nothing of the records after a run); (C) leave NG-PROP-05 a deviation.
- Recommendation: (A): the spec is silent, so ON copies netgen and OFF keeps runs independent of each other.

### Findings for other workstreams (no decision needed)
- Spec text for the LVS spec team (cleanroom.md, SPEC workstream): this round transcribed the approved rows above into `lvs-property-matching` "When properties are checked" (R16-LVS-1, R16-LVS-3) and `lvs-comparison-algorithm` "Symmetry resolution" (R16-LVS-2), with no netgen source involved; the spec team reviews the wording.
- Spec gap (NG-READ-04, lvs-netlist-input "Nesting") unchanged: left to the LVS spec team; it is the last LVS deviation that is neither replayed nor decided.

## Desktop Beta close-out (2026-12-26)

Recorded by the Beta close-out of task 20.2 (branch `m9-beta-e2e-close`; on neither LVS team, no netgen or xschem source read). The row is approved 2026-12-26 (user's standing rule of 2026-12-02: follow the recommendation).

#### BETA-CLOSE-1: what the IHP `sg13g2_inv_1.sch` cross-check requires
- Status: approved 2026-12-26 (user's standing rule of 2026-12-02: follow the recommendation).
- Finding: `sg13g2_inv_1.sch` is in the pinned release (ciel `ihp-sg13g2-5e6d592e…`, archive `sg13g2_stdcell`, `libs.ref/sg13g2_stdcell/sch/xschem/`; its 84 schematics equal IHP-Open-PDK @ `5e6d592e`'s git blobs), now staged as set `ihp-xschem-sc`. The schematic declares only A (`ipin`) and Y (`opin`) as ports; VDD and VSS are `lab_pin` labels, and its symbol passes them as `extra` attributes. `lvs -layout beta_inv sg13g2_inv_1.sch ihp-sg13g2` therefore reports `Netlists match uniquely with port errors.`: the same two devices, four nets, no bad nets, bad elements or property errors, and pin rows `VDD | (no pin, node is VDD)` and `VSS | (no pin, node is VSS)`, then `Top level cell failed pin matching.` (exit 1).
- Options: (A) `e2e.beta.ihp.lvs-pdkcell` requires `Netlists match uniquely`, a `comp.json` without bad nets, bad elements or property errors, and a pin table that may differ only by VDD and VSS shown as labelled nodes of circuit 2; any other pin difference, mismatch or property error fails. (B) Require `Circuits match uniquely.`: it needs the PDK file changed or the supplies netlisted as ports of a top-level `.sch` from its symbol's `extra`, a schematic-netlister behaviour that would first need an xschem reference capture. (C) Keep the cross-check as a NOTE.
- Recommendation: (A): D19 uses the PDK cell "only as a cross-check netlist"; the devices, connectivity and sizes are what it cross-checks, and the supply difference is the PDK schematic's own convention, bounded to the two supply nets.
- Resolution: (A).
