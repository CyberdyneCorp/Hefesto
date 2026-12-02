# m13-tapeout-signoff

The M13 sign-off checklist (`tapeout-signoff-checklist`), pulled forward from M13 so that a design can go to a fab sooner. It runs the ordered checks of the spec on the exact file to be submitted: the structural and geometry items on the GDS records, Magic DRC in an isolated sign-off session with the precheck's text report, the KLayout decks of P-18 as an external desktop tool with `.lyrdb` import, antenna, LVS, pins and power pins, and the density, fill and seal ring items through provider interfaces. It records each run in `signoff/<run-id>/` (`results.json`, `results.md`, `results.xml` and per-item evidence), detects stale results, handles waivers, and is reachable from the `signoff` command, the `hefesto-cli --signoff` headless mode and a desktop Sign-off panel.

Fill and density (`m13-tapeout-fill`), seal rings (`m13-tapeout-sealring`) and shuttle packages (`m13-tapeout-shuttle`, which consumes this checklist) are parallel changes. LVS itself is M9 round 8. This change defines the small interfaces through which it consumes them (design D6) and works, with stub or record-based fallbacks, before they land.

**Status: plan drafted 2026-12-02; decisions approved 2026-12-02; gate G0 passed 2026-12-02.**
- Every row this plan raised (Q-TAPEOUT-53 to Q-TAPEOUT-69) is approved with its recommended option under the user's standing rule of 2026-12-02 and carries a `Resolution:` line. The rows the spec already cited (Q-TAPEOUT-1 via P-18, Q-TAPEOUT-14) were resolved before.
- The spec amendments the approved rows imply are in the living spec `openspec/specs/tapeout-signoff-checklist/spec.md` (11 ADDED requirements, design D1); `skip_specs: true` is set.
- Sections 2 onward of `tasks.md` may start. Round 1 is SCAFFOLD, MODEL, STRUCT, REPORT, GOLDEN authoring and the DESIGN board.
