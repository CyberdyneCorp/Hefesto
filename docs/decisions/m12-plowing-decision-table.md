# M12 decision table: plowing

The plowing workstream (`openspec/changes/m12-plowing`, capability `plow`, with one ADDED requirement each in `agent-mcp-server` and `hefesto-performance`) cannot start until every open question its specs cite has a `Resolution:` line. This table lists what had to be decided:

| Group | Count |
|---|---|
| Entries cited by `plow` and reported by `python3 scripts/check_milestone_readiness.py --milestone M12` before the plan (Q-LEGACY-50, -97..105) | 10 |
| New entries raised by this plan (Q-LEGACY-55 to -65) | 11 |
| Judgement items (J1–J3) | 3 |

**Status: approved 2026-12-25.** Drafted 2026-12-25. Every row and judgement item is approved with its recommended option under the user's standing rule of 2026-12-02 ("follow the recommendation"); the input-limit row Q-LEGACY-56 is also pre-approved with the recommended values. Each entry in `docs/decisions/open-questions/LEGACY.md` carries `Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; ...)` and a `Resolution:` line. The spec amendments are the change's deltas (`openspec/changes/m12-plowing/specs/`), synced into the living specs by task 1.2. No row needs an outside person, legal counsel or hardware that is not present.

**Verify rows at G0.** Q-LEGACY-50, -55, -97, -99 and -105 are settled or confirmed by captures (LEG-PL-08, -26, -20, -19 and every capture for -105). They are approved as rules with conditional `Resolution:` lines, which the readiness check counts as resolved; task 2.6 adds each `Verified` line with the run id. An outcome that no branch of an approved rule covers goes back to the user before G1.

**Captures (round 2, 2026-12-29; tasks 2.3-2.6).** LEG-PL-01..36 were captured by golden-capture runs 52512354879, 52512372696 and 52512390658 (Magic 8.3.694 @ fc5daa9e), identical under the case masks (the `.mag` timestamp and Magic's compile date). The four `*plow techshow` dumps (LEG-PL-10 4.5 MB, -28 66 MB, -29 52 MB, -30 27 MB) are kept as their SHA-256 (`rules.digest`, the Q-TAPEOUT-300 method); the raw files are in the runs' `golden-expected` artifacts. Non-zero exits and Magic errors:
- LEG-PL-08: exit 139 (segmentation fault) in all three runs, plowing a split (`splitpaint`) metal1 triangle: a Magic crash, so Q-LEGACY-50 takes its fix branch (`PLOW-SPLIT-001` in both modes, always-fixed class) and LEG-PL-08 is a decided deviation.
- LEG-PL-33: no crash in this capture (it plows tut3e's metal1); the earlier crash of Magic on tut3e's polysilicon is recorded by run 52323660818 (bisection) and run 52326255041 (the passing capture), PR #244.
- LEG-PL-35 prints `Magic error: writing out-of-date timestamp for a.` (and `b.`) on `save` after `undo`: Magic's own message on its normal path (exit 0), compared as console text.
- Every other case exits 0 without a Magic error line.

Verified lines (LEGACY.md): Q-LEGACY-50 fix branch (LEG-PL-08 crash); Q-LEGACY-97 compat confirmed (LEG-PL-20); Q-LEGACY-99 consistent with the ON formula but not separating the modes (LEG-PL-19); Q-LEGACY-55 inconclusive (LEG-PL-26 left the edit cell unchanged; re-authored with task 10.1); Q-LEGACY-105 pending the engine's replays (task 8.2).

## Method and sources

Magic 8.3.694 at fc5daa9e (read-only reference checkout) was read for `plow/` (every file), `commands/` (`CmdPlow`, `CmdStraighten`, `cmdParseCoord`), `database/DBlabel.c` (`DBAdjustLabels`), `database/DBcellcopy.c`, `database/database.h.in` (`CU_LOCKED`), `select/selOps.c`, `tcltk/wrapper.tcl`, `doc/html/plow.html`, `doc/latexfiles/tut3.tex` and `doc/tutcells/tut3*.mag`. The pinned sky130A, gf180mcuD and ihp-sg13g2 technology files were read for their `plowing` sections (all three are empty). Nothing was run; rows that depend on running Magic are verify rows.

Evidence tags: **[E]** the entry in `docs/decisions/open-questions/LEGACY.md`; **[S]** a Hefesto capability spec; **[code]** Hefesto at origin/main 0619ebb52; **[magic]** Magic 8.3.694 at fc5daa9e; **[pdk]** the pinned PDK trees.

## Recommendation kinds

The **Kind** column is the kind of the recommendation, as X-2 (`docs/decisions/cross-cutting.md`) defines it:
- **replicate**: do what Magic does, in both modes.
- **compat**: replicate with `magic-compat` ON, and use the intended behaviour with it OFF.
- **fix**: corrected behaviour in both modes (crashes, undefined behaviour, data loss and crafted-input limits).
- **platform**: a Hefesto platform decision.
- **verify**: settled by a capture in the golden image.
- **other**: a scope or product decision.

**Standing rule applied (J1).** Where an existing entry recommends "replicate" (or "fix in both modes") for a Magic bug or quirk that changes plowed geometry or saved output and has a clear intended behaviour (Q-LEGACY-98, -100, -101, -102, -103, -104), this table recommends **compat**: `magic-compat` ON copies Magic, OFF does the intended thing. Each such entry carries a `Plan recommendation (m12-plowing, 2026-12-25)` line above its `Status:` line, so the change of recommendation is visible in the entry.

## Judgement items

- **J1, Magic bugs and quirks that change plowed geometry.** (a) *Recommended:* compat for Q-LEGACY-97, -98, -99, -100, -101, -102, -103, -104, -55, -57 and -60 (one branch point each, design D6). (b) Replicate in both modes, as several entries first recommended: one code path, but OFF would copy known defects.
  **Decision (approved 2026-12-25):** (a).
- **J2, the working-plane representation.** (a) *Recommended:* the engine works on scratch corner-stitched planes through `db::StitchEditor`, which already has `split_x`, `join_y` and one integer of client data per tile (`set_client`, used for the trail), extended with `split_y` and `join_x`, the same mechanism extraction and extresist use (m7 design D6); plow joins the header's allow-list. (b) A private tile structure inside `plow/`. (c) Rectangle lists recomputed per edge. (a) keeps one tile implementation and gives the exact tile splits and merges the spec's results depend on; (c) cannot reproduce them.
  **Decision (approved 2026-12-25):** (a).
- **J3, where the plow rule tables live.** (a) *Recommended:* the DRC style compiler, which already reads the four plow statements to repeat Magic's messages (`StyleCompiler::plow_line`), builds the tables into the technology (`tech::PlowRules`, one per DRC style as Magic rebuilds them on `drc style`), and the `plowing` section reader fills the fixed, covered and drag sets. (b) A second pass over the DRC lines inside `plow/`. (a) reads each line once and keeps the tables with the style they come from.
  **Decision (approved 2026-12-25):** (a).

## Decision table: entries cited by the spec

| Row | Topic | Kind | Recommended option | Status | Golden | Spec requirement |
|---|---|---|---|---|---|---|
| Q-LEGACY-50 | Plowing split (non-Manhattan) tiles | verify | Conditional on LEG-PL-08: triangles kept intact by Magic → replicate; otherwise refuse with `PLOW-SPLIT-001` in both modes. Refusal implemented until the capture is read. | approved 2026-12-25 | LEG-PL-08 | Plowing limitations; Straightening |
| Q-LEGACY-97 | Unset cell move truncated to 4; paint never pushes unmoved cells | compat (J1), verify | ON: Magic's 64-bit behaviour; OFF: unset = 0. Replicate in both modes if LEG-PL-20 does not show it. | approved 2026-12-25 | LEG-PL-20 | Edge processing; Cell rules |
| Q-LEGACY-98 | Box plow distance = width + 1 | compat (J1) | ON width + 1; OFF width | approved 2026-12-25 | LEG-PL-02 (ON) | Box plow initial edges |
| Q-LEGACY-99 | Boundary overshoot left of the boundary | compat (J1), verify | ON `max(newx, xbot) - x`; OFF `newx - x` | approved 2026-12-25 | LEG-PL-19 | Plow boundary |
| Q-LEGACY-100 | Penumbra-only rules applied in the umbra | compat (J1) | ON as Magic; OFF umbra rules 2 and 3 skip them | approved 2026-12-25 | LEG-PL-13, -23, -25 (ON) | Plow search rules |
| Q-LEGACY-101 | `touching_illegal` forward outline set | compat (J1) | ON `T(q) ∩ B`; OFF `T(q) ∩ A` | approved 2026-12-25 | LEG-PL-10, -25 (ON) | Plowing rules derived from DRC |
| Q-LEGACY-102 | Inside-sliver search in original coordinates | compat (J1) | ON original; OFF final (trail/lead) | approved 2026-12-25 | LEG-PL-22 (ON) | Inside sliver rule |
| Q-LEGACY-103 | Jog horizon extended to a tile boundary at the horizon | compat (J1) | ON as Magic; OFF only to real jogs | approved 2026-12-25 | LEG-PL-14 (ON) | Jog horizon extension |
| Q-LEGACY-104 | Labels not moved by straightening | compat (J1; was "fix") | ON labels stay; OFF moved by the plow label rule, then re-attached | approved 2026-12-25 | LEG-PL-07, -17, -34 (ON) | Straightening |
| Q-LEGACY-105 | Incremental loading | platform, verify | Whole cell in both modes; ON emulates Magic's loading only if a capture shows a divergence | approved 2026-12-25 | LEG-PL-21 and all | Incremental loading of the working planes |

## Decision table: entries raised by this plan

| Row | Topic | Kind | Recommended option | Status | Golden | Spec requirement |
|---|---|---|---|---|---|---|
| Q-LEGACY-55 | `plow selection` direction not mapped to the edit cell | compat (J1), verify | ON unmapped; OFF mapped as the box plow | approved 2026-12-25 | LEG-PL-26 | Selection plow |
| Q-LEGACY-56 | Plow input limits | fix (input limit, pre-approved) | Horizon above `2^30 - 4` = infinity; area leaving the plane → `PLOW-LIMIT-001`, both modes | approved 2026-12-25 | LEG-PL-31 (decided deviation for the huge horizon) | Plow input limits (ADDED) |
| Q-LEGACY-57 | Locked uses moved by plowing | compat (J1) | ON moved; OFF `PLOW-LOCK-001`, nothing changed | approved 2026-12-25 | LEG-PL-27 | Locked cell uses in plowing (ADDED) |
| Q-LEGACY-58 | Interrupt and undo | platform | Interrupt polled per edge and per jog attempt; interrupted command changes nothing; one undo step | approved 2026-12-25 | LEG-PL-35 (undo) | Plow interruption and undo (ADDED) |
| Q-LEGACY-59 | `*plow` wizard command | other | `*plow techshow [file]` exact; other subcommands unavailable | approved 2026-12-25 | LEG-PL-10, -28, -29, -30 | Plow diagnostics |
| Q-LEGACY-60 | `Type ":plow help" for help.` | compat (J1) | ON Magic's line; OFF without the colon | approved 2026-12-25 | LEG-PL-09, -31 | plow command |
| Q-LEGACY-61 | Rule reduction compares origin flags | replicate | Origin flags in the equality test, both modes | approved 2026-12-25 | LEG-PL-10, -28..30 | Plowing rules derived from DRC |
| Q-LEGACY-62 | Empty `plowing` sections (all three PDKs) | other | Technology as is; OFF prints one `PLOW-TECH-002` note per session | approved 2026-12-25 | LEG-PL-36 (ON) | Technologies without plowing types (ADDED) |
| Q-LEGACY-63 | Desktop entry points | other | No new menus; commands, user macros, boundary highlight, MCP tool | approved 2026-12-25 | — | (none; `ui-feedback-and-highlights` unchanged) |
| Q-LEGACY-64 | MCP tool | other | One edit-class `plow` tool (`rect`, `direction`, `layers`, `mode`) | approved 2026-12-25 | MCP-TOOL-38, -39 | agent-mcp-server "Plow tool" (ADDED) |
| Q-LEGACY-65 | Performance targets | other | `plow-bench`: ≤ Magic's callgrind count by subtraction, then baseline + 2 % | approved 2026-12-25 | — | hefesto-performance "Plow throughput" (ADDED) |

## Decision table: entries raised in round 1 (2026-12-27)

Porting the rule tables (tasks.md 4.2, 4.3) showed two Magic quirks that change plowed geometry and that no row decided. Both follow J1 and are approved with the recommended option under the standing rule.

| Row | Topic | Kind | Recommended option | Status | Golden | Spec requirement |
|---|---|---|---|---|---|---|
| Q-LEGACY-154 | Plow distances ignore the style `scalefactor`; maxDist drifts on a rescale | compat (J1) | ON as Magic; OFF scaled like the DRC distances, maxDist recomputed | approved 2026-12-27 | LEG-PL-28..30 (ON) | Plowing rules derived from DRC |
| Q-LEGACY-155 | Plow tables take every DRC style's lines | compat (J1) | ON every line; OFF the compiled style's rule lines only | approved 2026-12-27 | LEG-PL-28 (ON) | Plowing rules derived from DRC |

## Decision table: entries raised in round 2 (2026-12-29)

Porting the search primitives and rules 1-23 (tasks.md 6, 7.1-7.3) found a Magic limit no row decided and an error in a spec scenario. Both are approved with the recommended option under the standing rule (the limit is also pre-approved as a crafted-input limit).

| Row | Topic | Kind | Recommended option | Status | Golden | Spec requirement |
|---|---|---|---|---|---|---|
| Q-LEGACY-156 | Real-width rule list capped at 100 rules (MAXRULES) | limit (pre-approved) | Cap kept in both modes | approved 2026-12-29 | — (unreachable by the captured technologies) | Real width |
| Q-LEGACY-157 | "Contact couples planes" names rule 23 where rule 22 applies | spec erratum | Spec owner amends the scenario; tests run rules 19 and 22 | approved 2026-12-29; open for the spec owner | — | Covered, fixed, drag and contact rules |

## Spec changes

The change's deltas (synced by task 1.2):
- `plow` MODIFIED: "plow command" (help text, argument-count and window rules, error lines, Q-LEGACY-60), "Plowing rules derived from DRC" (flags and origin flags, Q-LEGACY-61, -101), "Box plow initial edges" (-98), "Edge processing" (-97, interrupt), "Cell rules" (-97), "Plow search rules" (-100), "Inside sliver rule" (-102), "Jog horizon extension" (-103), "Result write-back" (label adjustment, a step Magic runs and the spec missed; locked uses), "Selection plow" (-55, the point error), "Plow boundary" (-99), "Straightening" (-104, the full error list, interrupt), "Incremental loading of the working planes" (-105), "Plowing limitations" (-50, rules plowing ignores), "Plow diagnostics" (-59).
- `plow` ADDED: "Plow input limits" (-56), "Locked cell uses in plowing" (-57), "Plow interruption and undo" (-58), "Technologies without plowing types" (-62).
- `agent-mcp-server` ADDED "Plow tool" (-64); `hefesto-performance` ADDED "Plow throughput" (-65).

## Magic reference traces checked (task 1.3, 2026-12-27)

Every `(Magic ref: …)` trace of the living `plow` spec (30 requirements) was read against Magic at fc5daa9e (read-only, `git show fc5daa9e:<path>`). 27 traces were right as written. Corrected in `openspec/specs/plow/spec.md`:

| Requirement | Was | Now | Why |
|---|---|---|---|
| Shadow search and atomize primitives | PlowSearch.c:150-645 | PlowSearch.c:166-734 | started in the outline macros and stopped before `plowAtomize` (677) |
| Box plow initial edges | PlowSearch.c:293-422 | PlowSearch.c:360-513 | pointed into `plowShadowRHS`; `plowSrShadowInitial` and `plowShadowInitialRHS` are 360-513 |
| Incremental loading of the working planes | PlowMain.c:2170-2200 | PlowMain.c:1663-1667, 2203-2204 | pointed at rule-table entries; the halo is set at 2203-2204 (`plowYankHalo = DRCTechHalo`), `plowYankMore` is called at 1663-1667 |
| Edge processing | PlowMain.c:1521-1650, 558-660 | adds PlowMain.c:753-771 | the pop loop with the boundary and interrupt checks (`plowPropagateRect`) was missing |
| Working representation and final geometry | PlowYank.c:537-570 | PlowYank.c:537-565 | the file has 565 lines |
| Result write-back | PlowYank.c:353-570 | PlowYank.c:353-565 | the file has 565 lines |
| Covered, fixed, drag and contact rules | PlowRules2.c:60-190, 270-545 | adds PlowRules2.c:645-714 | `plowCoverTopProc`/`plowCoverBotProc` |
| Outline tracing primitive | PlowSearch.c:660-1317 | PlowSearch.c:60-164, 785-1317 | the outline macros; `plowSrOutline` starts at 785 (660-784 is the shadow/atomize code) |

Checked and kept: plowing technology section (PlowTech.c:769-895; `scmos/scmos.tech.in` plowing section at line 2654), Plowing rules derived from DRC (PlowTech.c:180-640, 643-766, 898-998; plowInt.h:197-202), plow command (PlowCmd.c:84-330, PlowMain.c:55-62), Working representation (PlowMain.c:1832-2042, plowInt.h:160-170), Box plow initial edges (PlowMain.c:491-556, 660-800, 1425-1520), Edge queue ordering and merging (PlowQueue.c:75-120, 154-445, 458-588), Plow search rules (PlowMain.c:2045-2200, 1652-1743, PlowRules1.c:1005-1028), Real width (PlowMain.c:1745-1830, PlowWidth.c:65-558), Umbra rules (PlowRules1.c:74-150), Penumbra rules (PlowRules1.c:150-470), Fixed-RHS penumbra rules (PlowRules2.c:190-270), Sliver rules (PlowRules1.c:470-1000), Inside sliver rule (PlowRules3.c:70-401), Illegal edge rules (PlowRules2.c:545-850), Cell rules (PlowRules2.c:856-1104, PlowMain.c:1540-1580), Jog horizon extension (PlowMain.c:1140-1320), Result write-back (PlowMain.c:558-660, DBlabel.c:648-830), Selection plow (PlowCmd.c:210-300, PlowMain.c:438-470, 828-1140), Plow boundary (PlowMain.c:189-330, 1364-1420, 760-800, 960-975), Straightening (PlowCmd.c:330-385, PlowMain.c:332-436, PlowJogs.c:100-618), Incremental loading (PlowYank.c:107-350), Plowing limitations (PlowRules1.c:1005-1028, PlowQueue.c:170-180, `plow/TODO`), Plow diagnostics (PlowTest.c:100-130, 246-261, PlowTech.c:983-1045, `plow/PlowRandom.c`, PlowCmd.c:385-403), Locked cell uses (database.h.in:496-499, PlowMain.c:558-600), Plow interruption and undo (PlowMain.c:567-568, 628, 769, 941), Technologies without plowing types (PlowTech.c:769-895). "Plow input limits" has no Magic trace (a Hefesto decision).
