# Proposal: M12 plowing (plow)

> **Status: plan drafted 2026-12-25; decisions approved 2026-12-25; gate G0 passed 2026-12-25.** Every row the capability cites (Q-LEGACY-50, -97..105) and every row this plan raised (Q-LEGACY-55 to -65) is approved with its recommended option under the user's standing rule of 2026-12-02, with a `Resolution:` line in `docs/decisions/open-questions/LEGACY.md` (decision table `docs/decisions/m12-plowing-decision-table.md`). Sections 2–16 of `tasks.md` may start.

## Why

M12 is "Plowing" since the scope cut of 2026-12-03 (Q-LEGACY-149): the routers, netlist window and IRSIM interface were removed, and `plow` was kept. Plowing is Magic's stretching and compaction tool: a plow swept across a layout pushes every edge in its path and everything those edges must keep their design-rule distances from, inserting jogs instead of moving whole wires when it can; `straighten` removes jogs again; `plow selection` moves selected material as a plow. Layouts drawn in Magic are opened up and compacted this way, and Magic's tutorial (`tut3`) teaches it. Hefesto registers neither command today: `straighten` answers "plowing is not available", `plow` is not registered, and golden case UI-G-005 carries an M12 deferral because Magic's `help` lists `plow`.

What exists today (main at 0619ebb52):
- **Spec.** `plow` (27 requirements: 22 exact, 3 behavioral, 2 informative) describes the algorithm completely, from the rule tables to the write-back, against Magic fc5daa9e. Ten rows it cites (Q-LEGACY-50, -97..105) were unresolved, so `check_milestone_readiness.py --milestone M12` listed them.
- **Code this builds on.** The `plowing` section is read as raw lines (`tech/tech_file.cpp`); the DRC style compiler already parses the four plow statements to repeat Magic's type-name messages (`drc/rules/compiler.cpp` `plow_line`); scratch corner-stitched planes with `split_x`, `join_y` and per-tile client data (`db/plane_stitch.hpp`, used by extraction); paint, erase and label adjustment (`db/labels.hpp` `adjust_labels`); undo grouping; the DRC re-check queue; the session interrupt flag; `straighten`'s argument checks (`db/commands_misc.cpp`); the `*plow` wizard entry (unavailable); the plow boundary's place in the highlight registration order (`ui-feedback-and-highlights`); the MCP tool registry (M11); the plugin command-class table (`straighten` listed, `plow` not).
- **Golden.** `tests/golden/LEGACY/CASES.md` plans LEG-PL-01..25; none is authored or captured. The capture image has Magic at fc5daa9e and scmos; the comparators `bytes` with the `mag-timestamp` mask and `magic-console` exist.

## What Changes

- **Decisions (DECIDE, done in this plan).** Q-LEGACY-50 and -97..105 resolved; eleven new rows, Q-LEGACY-55 to -65: the selection plow's direction, input limits, locked uses, interruption and undo, `*plow techshow`, the help hint text, origin flags in rule reduction, technologies with empty `plowing` sections, desktop entry points, an MCP tool and performance gates. Judgement items J1 (compat for Magic bugs and quirks that change plowed geometry), J2 (working planes on the existing stitch editor) and J3 (rule tables built by the DRC style compiler).
- **Golden capture first (GOLDEN).** LEG-PL-01..36 authored (LEG-PL-10 re-authored around `*plow techshow`; LEG-PL-26..36 new: selection plow in a rotated edit cell, locked uses, the rule dumps of sky130A, gf180mcuD and ihp-sg13g2, command messages, Magic's tutorial cells `tut3d`..`tut3h`, undo, a sky130 standard-cell row) and captured in CI from Magic 8.3.694 at fc5daa9e; a `magic-doc` external source stages the tutorial cells from the pinned checkout.
- **Technology (PTECH).** The `plowing` section (fixed, covered, drag; contacts fixed), the width and spacing rule tables with reduction and rescaling, `*plow techshow`.
- **Working planes and queue (PLANE).** Scratch planes with trails, `split_y`/`join_x` in the stitch editor, whole-cell loading, the edge queue.
- **Engine (ENGINE).** Shadow, outline and atomize primitives, real width, the 24 search rules, jog horizon extension, edge processing, the boundary check and the reduction loop, cell moves.
- **Write-back (WRITE).** Uses, labels, paint, label adjustment, DRC re-check, one undo step.
- **Commands (CMD).** `plow` with every option and message, `plow selection`, `straighten`, session settings, the boundary highlight, the iPadOS refusal.
- **Straightening (JOG).** The jog-elimination search of `straighten` and the pass after a plow.
- **Compatibility (in each workstream).** The branch points of design D6, each with an ON and an OFF test.
- **Limits, interruption, MCP, plugin class (CMD, MCP).** Q-LEGACY-56, -58, -64.
- **Tests (FUZZ, PROP).** Magic's own random-plow invariant (a DRC-clean layout stays clean and keeps its connectivity) as a property test; fuzz targets for the section, the engine and the command.
- **Performance (PERF), docs and exit (INTEGRATION).** `plow-bench`, `docs/guides/plowing.md`, `docs/diagnostics/codes/plow.md`, UI-G-005's deferral removed.

### Non-goals

- New desktop menus, panels or dialogs for plowing (Q-LEGACY-63): the commands, the boundary highlight and the MCP tool are the surface.
- Plowing on iPadOS (P-13; `hefesto-ipad-feature-scope` keeps `plow` desktop-only).
- `*plow` subcommands other than `techshow` and Magic's random plow tester (`*plow random`); the tester's invariant is reused as a property test instead.
- Changing PDK technology files or shipping `plowing` overlays for them (Q-LEGACY-62).
- Improving plowing beyond Magic where no row decides it (Magic's TODO items: trailing tabs, sliver avoidance near subcells).

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `plow`: implemented in full. MODIFIED "plow command", "Plowing rules derived from DRC", "Box plow initial edges", "Edge processing", "Cell rules", "Plow search rules", "Inside sliver rule", "Jog horizon extension", "Result write-back", "Selection plow", "Plow boundary", "Straightening", "Incremental loading of the working planes", "Plowing limitations", "Plow diagnostics"; ADDED "Plow input limits", "Locked cell uses in plowing", "Plow interruption and undo", "Technologies without plowing types".
- `agent-mcp-server`: ADDED "Plow tool".
- `hefesto-performance`: ADDED "Plow throughput".
- `cmd-misc-edit` "Straighten command surface" is satisfied as written (its stub is replaced, no text change); `hefesto-ipad-feature-scope` is unchanged.

## Impact

- **New code (core):** `src/core/{include/hefesto,src}/plow/{tech,plane,queue,rules,engine,jogs,cmd}/` (area `plow`, prefix `PLOW-`), `tests/unit/plow/`, `tests/fuzz/fuzz_plow_{tech,engine,command}.cpp`, `tests/unit/plow/random_plow_property_test.cpp`.
- **Changed code:** `db/plane_stitch.{hpp,cpp}` (`split_y`, `join_x`; the allow-list of `scripts/check_core_includes.py` gains `plow`), `drc/rules/compiler.{hpp,cpp}` (rule tables), `tech/` (the `plowing` section and `tech::PlowRules` in `Technology`), `db/commands_misc.cpp` (the `straighten` stub and the `*plow` entry), `cmd/all_commands.cpp` (`plow`), `plugin/perm/command_class_table.inc` (`plow`), `mcp/tools/catalogue/edit.cpp` and a run adapter (the `plow` tool), the desktop highlight client for the boundary.
- **Golden and tools:** `tools/golden/authoring/legacy_cases.py` (LEG-PL), `tools/golden/goldenlib/external.py` (`magic-doc` source), `tests/golden/LEGACY/CASES.md`, `tests/golden/deviations.toml` (LEG-PL block; UI-G-005's deferral removed), `tests/golden/AGENT/CASES.md` (MCP-TOOL-38, -39), `bench/plow/`, `perf.yml` (`plow-bench`).
- **Docs:** `docs/guides/plowing.md`, `docs/diagnostics/codes/plow.md`, `docs/diagnostics/codes.md` (`CORE-NOTIMPL-015`), `THIRD_PARTY_NOTICES.md` (the ported `plow/` files), `docs/specs-index.md`, `docs/roadmap.md`, `CHANGELOG.md`, `README.md`.

## Dependencies

| Needs | From |
|---|---|
| Decisions approved, spec deltas written | DECIDE (section 1), gate G0 — passed |
| Captures of LEG-PL-01..36 and the `Verified` lines of Q-LEGACY-50, -55, -97, -99, -105 | GOLDEN (section 2), gate G1 |
| Technology loader, DRC style compiler, scalegrid | M1, M3 (exist) |
| Scratch stitch planes, paint/erase, label adjustment, undo, DRC re-check | M1, M2, M3, M7 (exist) |
| Command dispatch, coordinates and units, box, selection, `setpoint`, interrupt | M2, M4 (exist) |
| MCP tool registry and edit approval | M11 (exists) |
| Plugin command classes | m13-plugins (exists on main) |
| Consumers | users and scripts; external agents through the MCP `plow` tool |
