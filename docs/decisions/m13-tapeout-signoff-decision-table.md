# M13 decision table: tapeout sign-off checklist

The `m13-tapeout-signoff` change (`openspec/changes/m13-tapeout-signoff`, capability `tapeout-signoff-checklist`) raised Q-TAPEOUT-53 to Q-TAPEOUT-69 in `docs/decisions/open-questions/TAPEOUT.md` for the behaviours the spec left undecided. This table records what was decided, which design sections carry each decision, and which round and workstream implements it.

| Group | Count |
|---|---|
| New entries raised by this plan: Q-TAPEOUT-53 to -69 | 17 |
| Already-resolved entries the design cites: Q-TAPEOUT-1 (P-18), Q-TAPEOUT-14 | 2 |
| Rows of the parallel M13 changes the design aligns with (decided in their own tables): Q-TAPEOUT-25, -27 (shuttle), -42 (seal ring), -48, -50, -51 (fill) | 6 |
| Planning questions from the design's "Open Questions" | 0 |

**Status: approved 2026-12-02.** The user's standing rule of 2026-12-02 is to approve every proposed decision row with its recommended option; new crafted-input resource limits are pre-approved with the recommended value (Q-TAPEOUT-63). Each of the 17 entries carries `Status: approved 2026-12-02 (user's standing rule of 2026-12-02: follow the recommendation)` and `Resolution: approved 2026-12-02 with (a)` in `open-questions/TAPEOUT.md` (Q-TAPEOUT-63's Status line adds that input-limit caps are pre-approved). The living spec `openspec/specs/tapeout-signoff-checklist/spec.md` already carries the scenarios of these decisions (DECIDE, task section 1). `check_milestone_readiness.py --milestone M13` reports no entry for `tapeout-signoff-checklist`.

Personal items are not decisions of this table and are not marked approved here: the design-review sign-off of `docs/design/mockups/Signoff.dc.html` stays with the user (`docs/design/m13-tapeout-signoff-ui-conformance.md`, "Sign-off").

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

## Cited entries already resolved

| ID | Question | Decision | Design sections | Status |
|---|---|---|---|---|
| Q-TAPEOUT-1 | Support for KLayout DRC decks (Ruby DSL) in sign-off | P-18: external KLayout on desktop; on iPadOS such designs are not marked sign-off ready. Hefesto never links or bundles KLayout (design D2). | D2, D8, D12 | decided by P-18 (2026-11-06) |
| Q-TAPEOUT-14 | Project pin versus global `current` for child processes | Platform: a private per-run PDK root under the project's cache, holding symlinks to the pinned version, passed to desktop child tools; the global `current` symlinks are never re-pointed. | D8 | approved 2026-11-07 (P-14, D-5) |

## Counts

| Kind | Count | IDs (without `Q-TAPEOUT-`) |
|---|---|---|
| ambiguity | 14 | 53, 54, 55, 56, 58, 59, 60, 62, 64, 65, 66, 67, 68, 69 |
| platform | 3 | 57, 61, 63 |

Total: 17 entries, all approved with option (a) on 2026-12-02, plus the two cited resolved entries.

## Spec changes

None from this table: the living spec's requirements and scenarios for these decisions landed with the plan (section 1, DECIDE), and the decisions match them. A later disagreement between a `Resolution:` line and the spec is reported as an open item, not edited here.
