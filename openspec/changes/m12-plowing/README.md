# m12-plowing

M12 plowing: capability `plow`, Magic's stretching and compaction. The plan covers the `plowing` technology section and the plow rule tables derived from DRC (with `*plow techshow`), the working planes and edge queue, the 24 search rules, the jog horizon, the write-back of paint, labels and cells, the plow boundary, the selection plow, `straighten` and the straightening pass, the `magic-compat` branch points, input limits, interruption and undo, an MCP `plow` tool, the LEG-PL golden cases captured in CI from Magic 8.3.694, property and fuzz tests, the `plow-bench` gates and the exit list.

**Status: plan drafted 2026-12-25; decisions approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation); gate G0 passed 2026-12-25.**

**Round 1 (2026-12-27):** the deltas are synced into the living specs (task 1.2, `skip_specs: true`) and the Magic traces checked (1.3). The `plow` area, the `plowing` section, the rule tables, the working planes and the edge queue landed, and LEG-PL-01..36 are authored for the CI capture (G1 open). Q-LEGACY-154 and -155 raised and approved. See design "As landed (R1)".
**Round 2 (2026-12-29):** the engine's search primitives (shadow, atomize, outline tracing), real width and search rules 1-23 landed with unit tests (tasks 6.1-6.3, 7.1-7.3); the LEG-PL capture ran in CI (tasks 2.3-2.6). Q-LEGACY-156 and -157 raised and approved. See design "As landed (R2)".
- Q-LEGACY-50 and -97..105 (cited by the spec) and the eleven rows this plan raised, Q-LEGACY-55 to -65, carry `Status: approved 2026-12-25` and a `Resolution:` line in `docs/decisions/open-questions/LEGACY.md`. Q-LEGACY-50, -55, -97, -99 and -105 are conditional rules confirmed by the golden capture (task 2.6).
- The decision table is `docs/decisions/m12-plowing-decision-table.md`.
- The spec amendments are this change's deltas (`specs/plow`, `specs/agent-mcp-server`, `specs/hefesto-performance`); task 1.2 syncs them into the living specs.

Sections 2–16 of `tasks.md` may start (design D1). M12 is lower priority than the other milestones (roadmap); its rounds run when the user schedules them.
