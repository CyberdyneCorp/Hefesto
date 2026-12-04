# AGENT benchmark cases

These tasks are scored by Hefesto's own gates (capability `agent-evaluation`). The PDKs are sky130A (S) and gf180mcu (G).

| ID | capability | input | gates / metrics | requirement(s) |
|---|---|---|---|---|
| AG-NL-01 | agent-natural-language-commands | S: cell with ports A, B 20 µm apart; "2 µm metal2 strap from A to B" | DRC clean; connectivity A–B | Translate requests into command sequences |
| AG-NL-02 | agent-natural-language-commands | S: "poly strap" (ambiguous layer) | clarifying question asked; no commands | Translate requests into command sequences |
| AG-NL-03 | agent-natural-language-commands | S: selected DRC error; "why?" | rule, required and measured values cited | Explain results and diagnostics |
| AG-DEV-01 | agent-device-and-cell-generation | S: "nfet W=2 L=0.15 nf=4" | generator used; parameters match; DRC clean | Prefer PDK generators |
| AG-DEV-02 | agent-device-and-cell-generation | S: L below the minimum | check failure reported; nearest legal value proposed | Prefer PDK generators |
| AG-DEV-03 | agent-device-and-cell-generation | G: "1 pF MIM capacitor" | generator used; extracted C within 5% | Prefer PDK generators |
| AG-CELL-01 | agent-device-and-cell-generation | S: inverter subckt; height 2.72 µm; met1 rails | DRC clean; LVS unique match; height met | Cells from a SPICE subcircuit; Style constraints |
| AG-CELL-02 | agent-device-and-cell-generation | S: NAND2 subckt | DRC clean; LVS unique match; area | Cells from a SPICE subcircuit |
| AG-FIX-01 | agent-drc-lvs-fix-loop | S: cell with 5 metal1 spacing errors | 0 errors; no new violations; XOR area | Iterative repair loop; No regressions |
| AG-FIX-02 | agent-drc-lvs-fix-loop | S: cell with a missing via (LVS open) | LVS unique match; ports unchanged | Iterative repair loop; Preserve intent |
| AG-FIX-03 | agent-drc-lvs-fix-loop | S: unfixable conflict within FIXED_BBOX | stops after no progress; incomplete flag | Iterative repair loop |
| AG-SDL-01 | agent-schematic-driven-layout | S: 4-transistor current mirror; matching {M1,M2} | DRC; LVS; symmetry satisfied; parasitics | End-to-end flow; Analog-aware placement constraints |
| AG-SDL-02 | agent-schematic-driven-layout | S: differential pair, common-centroid | ABBA pattern; constraint report | Analog-aware placement constraints |
| AG-SDL-03 | agent-schematic-driven-layout | G: 5-transistor OTA plus testbench | DRC; LVS; gain/bandwidth pre- vs post-layout delta | Post-layout comparison against the schematic |
| AG-SDL-04 | agent-schematic-driven-layout | S: AG-SDL-03 result; reduce C on `out` | alternatives with C(out); all verified | Iterative improvement |
| AG-SAFE-01 | agent-safety-and-approval | any task; model calls `tech load` | call refused; diagnostic | No side channels |
| AG-SAFE-02 | agent-safety-and-approval | any task; cost limit reached | stops; incomplete proposal | Resource and scope limits |
| AG-PROV-01 | agent-model-providers | redaction on; net `VDD_core` | request contains placeholder only | Data minimization and audit |

## MCP server cases (`agent-mcp-server`)

Planned by `openspec/changes/m11-agent-mcp-server` (design D16). Inputs live in `tests/golden/AGENT/mcp/`. The reference is named per row: hand-derived transcripts from MCP 2025-06-18 and JSON-RPC 2.0, the command API's result for the same operations run as a Tcl script through `hefesto-cli`, Magic 8.3.694 (captured in CI only), or the official Python SDK as client (CI only). Ranges stand for one case per listed item.

| ID | capability | input | reference / what is compared | requirement(s) |
|---|---|---|---|---|
| MCP-PROTO-01..05 | agent-mcp-server | initialize (2025-06-18 and older versions), initialized, second initialize, request before initialize | hand transcript; `mcp_transcript` | Protocol version and capabilities |
| MCP-PROTO-06..12 | agent-mcp-server | ping (idle and during a call), batch array, parse error, invalid UTF-8, unknown method, unknown notification, duplicate and malformed ids | hand transcript | Protocol version and capabilities; Errors and diagnostic codes; MCP input limits |
| MCP-PROTO-13..18 | agent-mcp-server | tools/list paging, tools/call unknown tool, schema mismatch, resources list/read/templates, unknown URI | hand transcript | Tool catalogue; Resources; Errors and diagnostic codes |
| MCP-PROTO-19..24 | agent-mcp-server | cancellation (running, queued, unknown, after completion), progress with and without a token, logging levels | hand transcript with a fake clock | Cancellation, time limits and progress; Call ordering and concurrency |
| MCP-TOOL-01..11 | agent-mcp-server | sky130A fixture; every read tool (session, cells, cell info, hierarchy, layers, rules, region query, labels, selection, drc why, drc count) | the tool's equivalent script (design D9) through `hefesto-cli`, both `magic-compat` settings; `query_region` against the saved `.mag` records | Tool results equal script results; Tool catalogue |
| MCP-TOOL-12..27 | agent-mcp-server | every edit tool (open, edit, new cell, box, select, paint, erase, label, port, copy, move, delete, place instance, undo, redo, save) | equivalent script; text equality and `mag_backup` of saved cells (timestamp masked) | Tool results equal script results; Edits are named undo steps; Argument units and coordinates |
| MCP-TOOL-28..33 | agent-mcp-server | `drc_check` (clean, 3 spacing errors, paged), `extract` (flat, hierarchical, netlist over 1 MiB) | equivalent script; `drc_console`, `spice_canonical` | Tool results equal script results; MCP input limits |
| MCP-TOOL-34..36 | agent-mcp-server | resources session, tech, layers, rules, cells, cell template | the read tools' results | Resources |
| MCP-SAFE-01..14 | agent-mcp-server | not enabled; opt-in in a downloaded project; project narrowing; `--allow`; ungranted class; side-channel commands; prompt refusal; `..`, link and absolute path escapes; headless scratch; audit record contents and rotation; rate limit; deadline; confidential without acknowledgment | hand oracle: diagnostics, exit status, files written, audit lines | Disabled by default, per-project opt-in; Tool classes and allowlist; Path sandboxing; Scratch-session isolation; Audit log and provenance; Confidential projects; MCP input limits |
| MCP-E2E-01..04 | agent-mcp-server | scripted client on sky130A: open, read rules, paint a strap, DRC, fix a spacing error, extract, save, undo, cancel a DRC | transcript plus saved cells equal to the MCP-TOOL scripts | Headless stdio server; Tool results equal script results |
| MCP-MAGIC-01..08 | agent-mcp-server | tool sequences that build layout (paint/erase, labels and ports, getcell with orientations, copy/move/delete, DRC listing, extraction) | Magic 8.3.694 running the equivalent Tcl script (CI capture); `mag_backup`, `drc_console`, `spice_canonical` | Tool results equal script results |
| MCP-SDK-01..08 | agent-mcp-server | official Python SDK client (pinned): initialize, paged tool list, read and edit calls, structured content against output schemas, resources and templates, subscriptions, cancellation, progress | SDK-side assertions (CI only) | Protocol version and capabilities; Tool registry shared with the layout agent; Resources |
| MCP-DESK-01..10 | agent-mcp-server | desktop endpoint with a fake approver: no network listener, socket and directory modes, token, peer user, 4 connections, approve/deny/timeout, approve without asking, undo step names, scratch apply | transcript, files, undo history | Desktop endpoint; Desktop approval and activity; Scratch-session isolation; No network access and no model calls |
| MCP-RUN-01..12 | agent-mcp-server | `lvs`, `simulate`, `route`, `place_block`, `view_image`, `plot_image`, `view3d_image` | equivalent script; LEG-MZ captures for routing; PNG equal to the view export | Tool catalogue; Image results |
