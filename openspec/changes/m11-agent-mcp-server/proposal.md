# Proposal: M11 MCP server for external agents (agent-mcp-server)

> **Status: plan drafted 2026-12-04; decisions approved 2026-12-04; gate G0 passed 2026-12-04.** The rows this capability cites (Q-AGENT-2 and -5) and the 25 rows this plan raised (Q-AGENT-7..31) were approved with the recommended option under the user's standing rule of 2026-12-02 ("follow the recommendation"). Each has a `Resolution:` line in `docs/decisions/open-questions/AGENT.md`. The user's request is recorded as product decision P-25.

## Why

On 2026-12-04 the user asked to start the MCP server so that other agents can help design a chip. Roadmap M11 plans an in-app AI layout agent (decision P-10) whose tools map to the command API (`agent-architecture` "Tools map to the command API"). Agents such as Claude Code already exist and speak the Model Context Protocol (MCP). Serving MCP lets them drive Hefesto now, with Hefesto's own checks (DRC, extraction, LVS, simulation) as their ground truth, before the in-app agent and its provider layer are built. Hefesto makes no model calls itself: the client brings the model. The server is pulled forward from M11 as its own capability, `agent-mcp-server`, and its tool layer is the one the in-app agent will use.

What exists today (main at 79f40f40):
- **Specs.** `agent-architecture` (5 requirements), `agent-safety-and-approval` (5), `agent-model-providers` (4), `agent-natural-language-commands` (2), `agent-evaluation` (3); no MCP capability. `hefesto-security` "No remote command server by default" (localhost only, a token, explicit enabling, nothing on iPadOS). Golden inventory `tests/golden/AGENT/CASES.md` (benchmark tasks only).
- **Command API.** `cmd::Dispatcher` is the single entry point for every front end (`cmd/dispatcher.hpp`), with origins, observers, live diagnostic sinks for progress, a per-origin sandboxed file system for scripts (`set_script_files`), and the interrupt flag `ui::state(editor).interrupt_pending` that DRC, extraction, routing and Tcl evaluation check. `cmd::CommandRegistry` holds every command (`cmd/all_commands.cpp`), including `drc`, `extract`, `ext2spice`, `lvs`, `sim`, `iroute`, `plot`, `export3d`, `getcell`, `paint`, `erase`, `label`, `port`, `save`, `undo`.
- **Script sandbox.** `script::SandboxPolicy`, `SandboxFilesystem` and `SandboxedFileSystem` (`script/tcl/sandbox.hpp`): granted roots, read-only roots, link resolution, SCRIPT-SANDBOX diagnostics; evaluation limits (`SandboxLimits`).
- **Undo.** `undo::UndoLog` with named steps, `mark()` and `merge_since(label)` (`undo/undo_log.hpp`), native undo events for compound operations.
- **Headless CLI.** `hefesto-cli` (`src/cli/`): project, technology, PDK consent (`--trust-pdk`), script time limit, diagnostics formats, exit statuses 0/1/2/10.
- **Results as Tcl.** `script/tcl/value_conversion.hpp` turns a command's `Value` into the Tcl result text scripts see.
- **Exports.** The GPU-free view export to PNG and SVG (`display/export/`), `plot pnm` and `plot svg` (`plot/`), the 3D export (`view3d/export/`).
- **Desktop.** Off-UI-thread job hosts (`plot_route_job_host.cpp`, `lvs_job_host.cpp`), panel host, menu bar model, script-consent model, the `Agent-Review.dc.html` board for the in-app agent's proposals.
- **JSON.** nlohmann/json is a core dependency.
- **Nothing under `mcp/`.** No protocol code, socket listener, tool registry or codes.

## What Changes

- **Decisions (done).** Q-AGENT-2 and -5 resolved; Q-AGENT-7..31 raised and resolved (command form, protocol version, desktop transport, connections, opt-in storage, classes, tool shape and registry, origin and prompts, units, script parity, errors, undo, approval, scratch, cancellation and time limits, progress, input limits, paths, resources, images, audit, confidential projects, logging, reference client, desktop placement). P-25 records the user's request.
- **Spec deltas.** New capability `agent-mcp-server` (23 requirements); `agent-architecture` "Tools map to the command API" and "Grounding context" amended (one registry; the compiled rule table of Q-AGENT-2); `agent-model-providers` "Disabled by default, per-project opt-in" amended (confidential projects, Q-AGENT-5).
- **SCAFFOLD (R1).** The `mcp` core area, codes `MCP-*`, `CORE-NOTIMPL-013` for unlanded paths.
- **PROTO (R1).** Limited JSON reading with exact number text, line framing, JSON-RPC 2.0 messages, the MCP 2025-06-18 lifecycle, the method table, errors with Hefesto codes, cancellation, progress, ping, logging, pagination.
- **TOOLS, READ, EDIT, RUN-A (R1).** The transport-free tool registry with JSON Schemas, argument decoding in microns, the origin `agent`, named undo steps; the read and edit tools; `drc_check` and `extract`.
- **RES (R1, R2).** Resources and templates (R1); subscriptions (R2).
- **SAFETY (R1).** Opt-in, grant, confidential check, side-channel refusal, path sandboxing, input limits, the audit log and `HEFESTO_agent` provenance.
- **CLI (R1).** `hefesto-cli mcp` over stdio; `enable`, `disable`, `status`.
- **ENDPOINT, SCRATCH (R2).** The per-user Unix socket with token, the `--attach` bridge, scratch sessions headless and on the desktop.
- **RUN-B (R3).** `lvs`, `simulate`, `route`, `place_block` (when the digital flow's `block` command is registered), image tools.
- **DESIGN, SHELL (R2).** Boards first, then the MCP Server sheet, approval card, MCP Activity panel, status chip, scratch review.
- **GOLDEN, FUZZ, PERF, DOCS, INTEGRATION.** Hand-derived protocol transcripts, script-parity cases, Magic captures of tool sequences, the official Python SDK as a CI-only client, five fuzz targets, the `mcp-bench` gates, `docs/guides/mcp.md`, the exit check.

### Non-goals

- Model calls, provider configuration or credentials in Hefesto (`agent-model-providers` is the in-app agent's work).
- The in-app agent, its proposals, verification gates and benchmark suite (M11 proper); this change only builds the tool registry it will share.
- MCP Streamable HTTP, TCP listeners, remote access, OAuth (Q-AGENT-9).
- MCP prompts, completions, sampling, elicitation and roots (Q-AGENT-8).
- A generic command or Tcl evaluation tool (Q-AGENT-13).
- The structural layout diff of scratch reviews (waits for `hefesto-collaboration-and-diff`).
- iPadOS: no server and no endpoint (`hefesto-security`); the registry is portable for the in-app agent later.

## Capabilities

### New Capabilities

- `agent-mcp-server`: the MCP server (headless stdio and desktop endpoint), its tool registry shared with the in-app agent, resources, safety (opt-in, classes, approval, scratch, sandbox, limits, audit, confidential projects) and image results.

### Modified Capabilities

- `agent-architecture`: MODIFIED "Tools map to the command API" (one registry with `agent-mcp-server`, no Tcl or generic command tool; Q-AGENT-13) and "Grounding context" (the compiled rule table; Q-AGENT-2).
- `agent-model-providers`: MODIFIED "Disabled by default, per-project opt-in" (confidential projects; Q-AGENT-5).

## Impact

- **New code (core):** `src/core/{include/hefesto,src}/mcp/{json,rpc,server,schema,tools,tools/args,tools/read,tools/edit,tools/run,tools/image,resources,safety,scratch}/`, `mcp/codes.cpp`; `tests/unit/mcp/`; `tests/fuzz/fuzz_mcp_{framing,json,messages,arguments,uri}.cpp`.
- **New code (CLI):** `src/cli/mcp_command.*`, `mcp_stdio.*`, `mcp_attach.*`.
- **New code (platform):** `src/platform_posix/{include/hefesto/platform_posix,src}/local_socket.*`.
- **New code (desktop):** `src/shell/desktop/src/mcp_*.cpp`, `src/shell/desktop/include/hefesto/shell/mcp_*.hpp`; view-model tests in `tests/unit/mcp/shell/`.
- **Golden:** `tests/golden/AGENT/mcp/`, MCP rows in `tests/golden/AGENT/CASES.md`; `tools/golden/authoring/mcp_cases.py`; `tools/golden/compare/mcp_transcript.py`; `tools/golden/mcp_client/`; the `mcp-sdk` job; `[tools.mcp-python-sdk]` in `pins.toml`.
- **Shared files (append-only):** `src/core/CMakeLists.txt`, `tests/unit/CMakeLists.txt`, `tests/fuzz/CMakeLists.txt`, `diag/codes.cpp`, the hooks of design D3 (`cmd/command.hpp` origin, `cmd/dispatcher.cpp`, the settings name tables, `src/cli/options.{hpp,cpp}` and `app.cpp`, `menu_bar_model.cpp`, `panels_host.cpp`), `golden-capture.yml`, `perf.yml`, `docs/roadmap.md`, `CHANGELOG.md`, `README.md`, `docs/specs-index.md` (regenerated), `docs/design/mockups/canvas.json` and `README.md`.
- **Docs:** `docs/diagnostics/codes/mcp.md`, `docs/design/mockups/AgentMCP.dc.html`, `docs/design/m11-mcp-ui-conformance.md`, `docs/guides/mcp.md`.

## Dependencies

| Needs | From |
|---|---|
| Decisions resolved | done 2026-12-04 (G0) |
| Command API, registry, dispatcher, interrupt flag | M0–M2 (exist) |
| Script sandbox, Tcl value conversion | M4 (exist) |
| Undo log with named and merged steps | M2 (exists) |
| DRC, extraction, SPICE output | M3, M7 (exist) |
| LVS, `sim` | M9 (exist) |
| `iroute`, `plot`, view export, 3D export | M10 (exist) |
| `block place` | M10 digital flow (PR #178, in flight); `place_block` is listed only when it is registered |
| `hefesto-collaboration-and-diff` | a later M10 change (scratch review without structural diff until then) |
| Consumers | the M11 in-app agent (same registry), Claude Code and other MCP clients |
