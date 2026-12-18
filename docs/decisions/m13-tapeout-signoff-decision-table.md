# M13 decision table: tapeout sign-off checklist

The `m13-tapeout-signoff` change (`openspec/changes/m13-tapeout-signoff`, capability `tapeout-signoff-checklist`) raised Q-TAPEOUT-53 to Q-TAPEOUT-69 in `docs/decisions/open-questions/TAPEOUT.md` for the behaviours the spec left undecided. This table records what was decided, which design sections carry each decision, and which round and workstream implements it.

| Group | Count |
|---|---|
| New entries raised by this plan: Q-TAPEOUT-53 to -69 | 17 |
| Already-resolved entries the design cites: Q-TAPEOUT-1 (P-18), Q-TAPEOUT-14 | 2 |
| Rows of the parallel M13 changes the design aligns with (decided in their own tables): Q-TAPEOUT-25, -27 (shuttle), -42 (seal ring), -48, -50, -51 (fill) | 6 |
| Planning questions from the design's "Open Questions" | 0 |

**Status: approved 2026-12-02.** The user's standing rule of 2026-12-02 is to approve every proposed decision row with its recommended option; new crafted-input resource limits are pre-approved with the recommended value (Q-TAPEOUT-63). Each of the 17 entries carries `Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation)` and `Resolution: approved 2026-12-02 with (a)` in `open-questions/TAPEOUT.md` (Q-TAPEOUT-63's Status line adds that input-limit caps are pre-approved). The living spec `openspec/specs/tapeout-signoff-checklist/spec.md` already carries the scenarios of these decisions (DECIDE, task section 1). `check_milestone_readiness.py --milestone M13` reports no entry for `tapeout-signoff-checklist`.

Personal items are not decisions of this table and are not marked approved here. The design-review sign-off of `docs/design/mockups/Signoff.dc.html` was signed off 2026-12-04 by the user (delegated; checked on the user's M3 Pro: the board rendered in WebKit in both themes with every D15 state drawn; the panel is not built yet), recorded in `docs/design/m13-tapeout-signoff-ui-conformance.md`, "Sign-off".

## Recommendation kinds

The **Kind** column is the entry's own `- Kind:` line. Every decision here is native behaviour: no Magic behaviour is copied or fixed, so the behaviour is identical with `magic-compat` ON and OFF, and no row needs a per-mode regression test pair.
- **ambiguity**: the spec allowed more than one reading; the row picks one.
- **platform**: a Hefesto platform decision (X-3, X-4).

## Rounds and workstreams

Design D1 splits the change into rounds R1–R4; the workstreams are the sections of `tasks.md` (ownership table in design D3).
- **R1 CORE**: MODEL (3), REPORT (5) and the SCAFFOLD command stub (2).
- **R1 STRUCT**: STRUCT (4).
- **R1 DESIGN**: the Sign-off board (7), which carries Q-TAPEOUT-68 to the board.
- **R2**: LAYERS (8), ENGINE (9), PROVIDERS (10), PINS (11), WAIVE (12), KLAYOUT (13), CMD (14), HOSTS (15).
- **R3**: SHELL (16), PERF (17).

## Entries raised by this plan

| ID | Question | Kind | Approved option | Design sections | Implemented by | Status |
|---|---|---|---|---|---|---|
| Q-TAPEOUT-53 | Input identity and OASIS input | ambiguity | (a) SHA-256 of the bytes as submitted, plus the decompressed-stream SHA-256 for `.gds.gz`; OASIS decoded with the M6 codec into the same record-level checks through one element-event interface. | D4, D5 | R1 CORE (run key); R1 STRUCT (GDS and OASIS scan) | approved 2026-12-02: (a) |
| Q-TAPEOUT-54 | What makes a result stale | ambiguity | (a) Run key (input hash, PDK pin, profile id and version) makes every item stale; per-item fingerprints (extra files, deck, `-rd` variables, KLayout version) make only that item stale; a waiver change re-evaluates `ready`; editing the open layout without re-export shows the "open layout differs" banner and does not make results stale; a new Hefesto version is shown, not stale. | D4, D15 | R1 CORE; banner R3 SHELL (drawn in R1 DESIGN) | approved 2026-12-02: (a) |
| Q-TAPEOUT-55 | Run folder, run id and retention | ambiguity | (a) Run id `<UTC yyyymmddThhmmssZ>-<12 hex>` with a clash suffix; `signoff/latest.json`; runs kept until the user deletes them; `incomplete` runs; `--out` without a project; atomic writes. | D11 | R1 CORE (REPORT) | approved 2026-12-02: (a) |
| Q-TAPEOUT-56 | Waiver store format and matching | ambiguity | (a) `signoff/waivers.json` schema 1; marker waivers match exact geometry; item-level waivers keep the SHA-256 of the item's sorted messages; lapsed waivers kept and shown, never counting; unwaivable items refuse. | D11 | R2 WAIVE | approved 2026-12-02: (a) |
| Q-TAPEOUT-57 | Session isolation and execution order | platform | (a) An isolated sign-off session per run with the pinned technology and a read-back of the file; items run one after another off the UI thread and are cancellable. | D4, D7 | R1 CORE (order, cancel); R2 ENGINE (session) | approved 2026-12-02: (a) |
| Q-TAPEOUT-58 | Structural items read records, not the imported layout | ambiguity | (a) One streaming pass over GDS records; memory grows with structures and references, not shapes. | D5 | R1 STRUCT | approved 2026-12-02: (a) |
| Q-TAPEOUT-59 | Source of export-dependent findings | ambiguity | (a) Dropped types from the loaded layout and the `cifoutput` style; renamed names from a same-session export whose hash matches; unread layers from the read-back; `not-applicable` when the source is missing. | D9 | R2 LAYERS | approved 2026-12-02: (a) |
| Q-TAPEOUT-60 | Manufacturing grid and valid-layer sources | ambiguity | (a) Built-in 5 nm per-family grid, overridable by the profile; valid layers from the pinned PDK's `.lyp` through a native XML reader; a missing `.lyp` makes the item `not-run`. | D9 | R1 STRUCT (grid stub); R2 LAYERS (`.lyp`) | approved 2026-12-02: (a) |
| Q-TAPEOUT-61 | KLayout deck invocation contract | platform | (a) `signoff.klayout_path`, else `PATH`, `klayout -v` recorded; argv vector; `input`, `report`, `topcell` reserved, `-rd` names and values validated; private per-run PDK root; working directory `signoff/<run-id>/klayout/<item>/`; `ExternalToolRunner` with cancel, 4 h default timeout, in a process group. | D8 | R2 KLAYOUT, HOSTS | approved 2026-12-02: (a) |
| Q-TAPEOUT-62 | `.lyrdb` import and reports produced elsewhere | ambiguity | (a) Items map to markers; informational categories do not fail; a `<report>.meta.json` sidecar is written; an attached report is accepted by sidecar hash, or by top cell plus file size (marked "matched by top cell and size"); anything else is refused. | D8 | R2 KLAYOUT | approved 2026-12-02: (a) |
| Q-TAPEOUT-63 | Input limits of the sign-off readers | platform | (a) GDS pass ≤ 1e6 structures, 65 535-byte names, 1e5 listed offenders; `.lyrdb` 512 MiB, 2e6 items, 1e5 categories, depth 64, no DTD; `.lyp` 16 MiB, 1e4 entries; waivers 16 MiB, 1e5 entries; profile 4 MiB; provider and results files 256 MiB; run id 64 characters; KLayout log tails 1 MiB. Pre-approved (standing rule on input limits). | D13 | R1 STRUCT (GDS caps), R1 CORE (profile, results, run id); R2 owners (the rest) | approved 2026-12-02: (a) |
| Q-TAPEOUT-64 | Results from fill, density, seal ring, LVS and EM/IR | ambiguity | (a) Density, fill, seal ring, LVS and EM/IR provider interfaces in the sign-off area; fallbacks: density and EM/IR `not-run`, fill presence from records with freshness a `warning`, seal ring by the "Seal ring recognition" rule; LVS runs `lvs` and reads its JSON, unique match only, no reference netlist `not-run`. Aligned with Q-TAPEOUT-42 (`find_seal_ring`), -48 (fill digest), -50 (density report paths; an earlier report never a result) and -51 (KLayout density decks are checklist items). | D6 | R1 STRUCT (record fallbacks); R2 PROVIDERS (interfaces, LVS) | approved 2026-12-02: (a) |
| Q-TAPEOUT-65 | Checklist profile interface and generic profiles | ambiguity | (a) Read the shuttle change's program profile model (Q-TAPEOUT-27); until it is on main, an interim `ChecklistProfile` with the same JSON field names, retired at the M13 exit; the extra fields requested as additive optional fields; `generic-sky130`, `generic-gf180mcu`, `generic-ihp-sg13g2` shipped as data. | D4 | R1 CORE (MODEL) | approved 2026-12-02: (a) |
| Q-TAPEOUT-66 | Report formats in detail | ambiguity | (a) `results.json` schema 1 with `timing` objects split out; JUnit mapping: blocking fail → `error`, warning → `system-out`, not-run / not-applicable / unresolved external → `skipped`, waived passes with a property. | D11 | R1 CORE (REPORT) | approved 2026-12-02: (a) |
| Q-TAPEOUT-67 | Sign-off command and headless mode | ambiguity | (a) `signoff` with `run`, `status`, `list`, `report`, `waive`, `unwaive`, `attach`, `delete`, `profiles`; `hefesto-cli --signoff` exits 0 ready, 1 not ready, 2 usage or input error, 3 incomplete. | D3 (CMD) | R1 CORE (command stub, CORE-NOTIMPL); R2 CMD | approved 2026-12-02: (a) |
| Q-TAPEOUT-68 | Desktop Sign-off panel scope | ambiguity | (a) Dockable Sign-off panel from Window > Sign-off and the DRC panel's Sign-off row: profile picker, Run/Cancel, checklist, per-item details with canvas markers, waive and attach, run history, "open layout differs" banner; toolkit-free view model; iPadOS screens are M14. | D15 | R1 DESIGN (board `Signoff.dc.html`); R3 SHELL (panel) | approved 2026-12-02: (a) |
| Q-TAPEOUT-69 | Inputs of the pin and power-pin items | ambiguity | (a) Template DEF from the profile; LEF and Verilog from the request; read with the DEF/LEF readers and the M9 Verilog reader; no template → `not-applicable`; a missing required file fails the item. | D10 | R2 PINS | approved 2026-12-02: (a) |

## Entries raised by round 1

Round 1 (CORE, STRUCT, GOLDEN) met behaviours no entry covered. Each was implemented natively, identically in both `magic-compat` modes, and recorded as Q-TAPEOUT-80 to -93; the round 1 fix pass added -94 to -96. They are numbered from 80 to stay clear of the rows that m13-tapeout-fill, -shuttle and -sealring raise in parallel from 70. Each is approved under the standing rule and carries a spec scenario (except -84, -86, -88 and -89, which amend requirement text that existing tests already pin) and a regression test.

| ID | Question | Kind | Approved option | Spec | Implemented by | Status |
|---|---|---|---|---|---|---|
| Q-TAPEOUT-80 | `not-applicable` blocking item and `ready` | ambiguity | (a) `not-applicable` satisfies a blocking item. | Checklist model ("Not-applicable blocking item") | R1 CORE | approved 2026-12-02: (a) |
| Q-TAPEOUT-81 | `warning` on a blocking item | ambiguity | (a) blocks `ready`; can be waived. | Checklist model ("Warning on a blocking item") | R1 CORE | approved 2026-12-02: (a) |
| Q-TAPEOUT-82 | Profile leaves out a required item | ambiguity | (a) inserted back before the first later default item. | Default check order ("Required item missing from a profile") | R1 CORE | approved 2026-12-02: (a) |
| Q-TAPEOUT-83 | PDK library cells for the prefix rule | ambiguity | (a) library name or its family namespace prefix. | Cell-name legality and uniqueness | R1 STRUCT | approved 2026-12-02: (a) |
| Q-TAPEOUT-84 | File-stem top-name message | ambiguity | (a) `expected <stem>, got <top>`. | Top-cell rules | R1 STRUCT | approved 2026-12-02: (a) |
| Q-TAPEOUT-85 | Strict GDS framing | ambiguity | (a) fail item 1 with TAPEOUT-SIGNOFF-100. | Top-cell rules ("Malformed stream framing") | R1 STRUCT | approved 2026-12-02: (a) |
| Q-TAPEOUT-86 | Top bounding box contents | ambiguity | (a) texts included; exact Manhattan paths; outward rounding otherwise. | Boundary and size | R1 STRUCT | approved 2026-12-02: (a) |
| Q-TAPEOUT-87 | Off-grid points | ambiguity | (a) BOUNDARY, BOX and PATH centerline vertices only. | Zero-area and off-grid geometry ("Text off grid") | R1 STRUCT | approved 2026-12-02: (a) |
| Q-TAPEOUT-88 | Large OASIS repetitions | ambiguity | (a) extreme and first-step instances, no expansion. | Zero-area and off-grid geometry | R1 STRUCT | approved 2026-12-02: (a) |
| Q-TAPEOUT-89 | Undefined references and cycles | ambiguity | (a) notes on item 1, result unchanged. | Top-cell rules | R1 STRUCT | approved 2026-12-02: (a) |
| Q-TAPEOUT-90 | Where fill and seal ring cells are recognised | ambiguity | (a) direct children of the top; marker layer anywhere below it. | Results from other capabilities ("Seal ring cell below the top") | R1 STRUCT | approved 2026-12-02: (a) |
| Q-TAPEOUT-91 | JSON nesting depth | input-limit | (a) depth 64 (TAPEOUT-SIGNOFF-003, -553). Pre-approved. | Sign-off input safety and limits ("Deeply nested profile") | R1 CORE | approved 2026-12-02: (a) |
| Q-TAPEOUT-92 | LVS item without a reference netlist | ambiguity | (a) `not-applicable` when LVS is optional, `not-run` when required. | Results from other capabilities ("No reference netlist on a generic profile") | R2 PROVIDERS (10.3) | approved 2026-12-02: (a) |
| Q-TAPEOUT-93 | KLayout version of the capture image | tooling | (a) raise `tools.klayout` to >= 0.30.8 and capture TAPEOUT-SIGNOFF-10. | (none) | owner of the image pins | approved 2026-12-02: (a) |
| Q-TAPEOUT-94 | Check ids Hefesto has no evaluator for | ambiguity | (a) refuse with TAPEOUT-SIGNOFF-007 unless `external` or `program_name` is set. | Checklist profiles ("Unknown check id") | R1 fix pass | approved 2026-12-02: (a) |
| Q-TAPEOUT-95 | Structural pass limits on references, list repetitions and messages | input-limit | (a) referenced names count against 1e6 structures; lists past 16 instances summarised; 1e9 list instances per pass (TAPEOUT-SIGNOFF-105); 1e5 listed messages per item. Pre-approved. | Sign-off input safety and limits ("Modal list repetition reused by many elements") | R1 fix pass | approved 2026-12-02: (a) |
| Q-TAPEOUT-96 | Final reports cannot be written | ambiguity | (a) run `incomplete`, reason `write-failed`; never `latest.json`; exit 3. | Run folders and report details ("Final reports cannot be written") | R1 fix pass | approved 2026-12-02: (a) |

## Entries raised by round 2

Raised by `m13-tapeout-signoff` round 2 (2026-12-06) and recorded in `docs/decisions/open-questions/TAPEOUT.md`. The plan reserved Q-TAPEOUT-145..154, which `m13-operations` took on origin/main first (Q-TAPEOUT-130..155), so the rows are 190..197; integration may renumber them. Each was approved under the user's standing rule of 2026-12-02 (follow the recommendation); Q-TAPEOUT-197 is a new input limit, pre-approved.

| ID | Question | Kind | Approved option | Spec | Implemented by | Status |
|---|---|---|---|---|---|---|
| Q-TAPEOUT-190 | Where the export-dependent findings appear | ambiguity | (a) messages of `layers`, `cell-names` and `magic-drc`; a listing finding is a `warning` that turns a pass into `warning`. | Export-dependent findings ("A renamed cell turns a passing item into a warning") | R2 LAYERS | approved 2026-12-06: (a) |
| Q-TAPEOUT-191 | The `signoff` command's PDK, run selection and stored profile | ambiguity | (a) `-pdk`, `-slot`, `-run`, `-out` on every subcommand; PDK from the PDK store; `profile.json` in the run folder. | Sign-off command and headless mode ("Status of a run uses the profile it ran with") | R2 CMD | approved 2026-12-06: (a) |
| Q-TAPEOUT-192 | Technology without `drc(full)` | magic-difference | (a) keep the current style, as Magic does, with note TAPEOUT-SIGNOFF-256. | Magic DRC sign-off run ("Technology without drc(full)") | R2 ENGINE | approved 2026-12-06: (a) |
| Q-TAPEOUT-193 | Unique match read from the LVS JSON file | ambiguity | (a) equal devices and nets, empty bad lists and properties, equal pins; no pair is no match. | LVS item ("LVS file without pairs") | R2 PROVIDERS | approved 2026-12-06: (a) |
| Q-TAPEOUT-194 | `.lyrdb` items with several values or none | ambiguity | (a) first geometric value; an item without geometry is still a marker. | KLayout deck invocation and report import ("Report item without geometry") | R2 KLAYOUT | approved 2026-12-06: (a) |
| Q-TAPEOUT-195 | Power pins in the pin item; ground pins | ambiguity | (a) power pins are not extra pins; `GND`/`VSS` names need `USE GROUND`. | Pin and power-pin checks ("Power pins are not extra pins") | R2 PINS | approved 2026-12-06: (a) |
| Q-TAPEOUT-196 | Children a deck leaves behind; `klayout -v` | platform | (a) SIGKILL to the group after every run; 60 s for `klayout -v`. | KLayout deck invocation and report import ("Deck child processes") | R2 HOSTS | approved 2026-12-06: (a) |
| Q-TAPEOUT-197 | New input limits of round 2 | input-limit | (a) sidecar 1 MiB, depth 64 (309); `signoff` 64 words of 4 096 bytes (602). Pre-approved. | Sign-off input safety and limits ("Oversized command word") | R2 KLAYOUT, CMD | approved 2026-12-06: (a) |
| Q-TAPEOUT-249 | Limits of the pin reader (review fix) | input-limit | (a) streamed tokens; files ≤ 256 MiB, ≤ 1 048 576 pins and shapes (460); fuzz target. Pre-approved. | Sign-off input safety and limits ("Pin input over a limit") | R2 review fix (PINS) | approved 2026-12-06: (a) |

## Entries raised by round 3

Raised by `m13-tapeout-signoff` round 3 (2026-12-17) in the range the round was given, Q-TAPEOUT-320..329, and recorded in `docs/decisions/open-questions/TAPEOUT.md`. Each is `Status: approved 2026-12-17 (user's standing rule of 2026-12-02: every proposed decision row is approved with its recommended option)` with a `Resolution:` line. All are native (no magic-compat branch); the tests that run in both modes are named in each row.

| ID | Question | Kind | Approved option | Spec (scenario) | Implemented by | Status |
|---|---|---|---|---|---|---|
| Q-TAPEOUT-320 | Reading the shuttle change's program profiles | ambiguity | (a) `shuttle::read_profile` and the built-in program profiles mapped by `from_program_profile`; the checklist reader stays for the generic profiles until the program format carries the optional fields. | Checklist profiles ("Program profile by id") | R3 INTEGRATION (MODEL) | approved 2026-12-17: (a) |
| Q-TAPEOUT-321 | Result of an item whose failures waivers cover | ambiguity | (a) reports show `waived`, keep `evaluated_result`, and list every waiver with its state (lapsed ones too). | Waiver store ("Lapsed waiver in the reports") | R3 REPORT | approved 2026-12-17: (a) |
| Q-TAPEOUT-322 | Seal ring provider over `find_seal_ring` | ambiguity | (a) the query on the read-back, the record rule when it finds nothing or has no session. | Density, fill and seal ring items ("Seal ring found by the seal ring query") | R3 INTEGRATION (PROVIDERS) | approved 2026-12-17: (a) |
| Q-TAPEOUT-323 | Density provider over `fill::check` | ambiguity | (a) the PDK's default rule set on the read-back; reports as evidence; `not-run` with the reason when the check cannot run. | Density, fill and seal ring items ("Density by the density check") | R3 INTEGRATION (PROVIDERS) | approved 2026-12-17: (a) |
| Q-TAPEOUT-324 | Opening the panel from the menu and the DRC row | ambiguity | (a) `signoff panel` through `SignoffHost::open_panel`; PLATFORM-UNSUPPORTED-001 without a panel. | Sign-off panel ("Open the panel from the menu") | R3 SHELL, CMD | approved 2026-12-17: (a) |
| Q-TAPEOUT-325 | TAPEOUT-SIGNOFF-15's marker that Magic does not report | divergence | (a) keep Magic's behaviour; replay the waiver steps on -09's tile; GOLDEN regenerates the case. | — (replay test) | R3 WAIVE replay; GOLDEN (open) | approved 2026-12-17: (a) |
| Q-TAPEOUT-326 | The panel as a secondary window until the main-window wiring | ambiguity | (a) a secondary window over `SignoffPanelSession`; docking with the main-window wiring (round 4). | — (Sign-off panel unchanged) | R3 SHELL | approved 2026-12-17: (a) |
| Q-TAPEOUT-327 | Device-class pin lists in the LVS JSON file | ambiguity | (a) an object with only `pins` carries no pair; unequal pins fail the run. | LVS item ("LVS file with device pin lists") | R3 PROVIDERS (10.2) | approved 2026-12-17: (a) |

## Cited entries already resolved

| ID | Question | Decision | Design sections | Status |
|---|---|---|---|---|
| Q-TAPEOUT-1 | Support for KLayout DRC decks (Ruby DSL) in sign-off | P-18: external KLayout on desktop; on iPadOS such designs are not marked sign-off ready. Hefesto never links or bundles KLayout (design D2). | D2, D8, D12 | decided by P-18 (2026-11-06) |
| Q-TAPEOUT-14 | Project pin versus global `current` for child processes | Platform: a private per-run PDK root under the project's cache, holding symlinks to the pinned version, passed to desktop child tools; the global `current` symlinks are never re-pointed. | D8 | approved 2026-11-07 (P-14, D-5) |

## Counts

| Kind | Count | IDs (without `Q-TAPEOUT-`) |
|---|---|---|
| ambiguity | 14 + 12 | 53, 54, 55, 56, 58, 59, 60, 62, 64, 65, 66, 67, 68, 69; round 1: 80-90, 92 |
| platform | 3 | 57, 61, 63 |
| input-limit | 1 | 91 |
| tooling | 1 | 93 |

Total: 17 plan entries and 14 round-1 entries, all approved with option (a) on 2026-12-02, plus the two cited resolved entries.

## Spec changes

Plan entries: none; the living spec's requirements and scenarios for Q-TAPEOUT-53 to -69 landed with the plan (section 1, DECIDE), and the decisions match them.

Round-1 entries: round integration amended `openspec/specs/tapeout-signoff-checklist/spec.md` additively for Q-TAPEOUT-80 to -92 (requirement text and the scenarios named above; the "ready" sentence of "Checklist model" and the LVS sentence of "Results from other capabilities" were reworded to match the approved options). A later disagreement between a `Resolution:` line and the spec is reported as an open item, not edited here.
