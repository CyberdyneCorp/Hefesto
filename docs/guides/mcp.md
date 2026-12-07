# Connecting AI agents to Hefesto (MCP)

Hefesto can serve the [Model Context Protocol](https://modelcontextprotocol.io/specification/2025-06-18) (MCP, version 2025-06-18) so that an external agent, such as Claude Code or any other MCP client, can read your layout, edit cells and run DRC, extraction and other checks through Hefesto's own commands. This guide covers turning it on, connecting clients, what they may do, and what to do when something goes wrong.

The behaviour described here is specified in [`openspec/specs/agent-mcp-server/spec.md`](../../openspec/specs/agent-mcp-server/spec.md); the decisions behind it are rows Q-AGENT-7 to Q-AGENT-64 of [`docs/decisions/m11-agent-mcp-server-decision-table.md`](../decisions/m11-agent-mcp-server-decision-table.md).

> **Availability.** The headless server (`hefesto-cli mcp`) and the round-1 tools are in the current build. Parts marked *(round 2)* or *(round 3)* land with later rounds of `openspec/changes/m11-agent-mcp-server` (see its [`tasks.md`](../../openspec/changes/m11-agent-mcp-server/tasks.md)); until then the server answers them as described under [Not yet available](#not-yet-available).

## What the server is, and what it is not

- **Off by default.** No project is served until you enable it for that project, in your own user settings. A setting inside a downloaded project can never turn it on.
- **Local only.** Hefesto opens no network connection and calls no model for this feature. The headless server talks over its standard input and output; the desktop endpoint is a per-user Unix socket. There is no TCP or HTTP listener.
- **Typed tools, no scripts.** Every tool is a typed wrapper over one or more Hefesto commands, with a JSON Schema for its arguments and its result. There is no tool that evaluates Tcl or runs a command named in its arguments.
- **Same results as scripts.** A tool's first text block is exactly what its equivalent Tcl script prints; its edits are what the script would do.

What a connected client can read once a project is enabled: the technology and PDK rules, every cell of the project, and DRC, extraction, LVS and simulation results. Treat enabling MCP for a project like sharing those files with the client and whatever service it uses.

## Enabling a project

```sh
hefesto-cli mcp enable --project ~/chips/adder --classes read,edit
hefesto-cli mcp status --project ~/chips/adder
hefesto-cli mcp disable --project ~/chips/adder
```

`enable` shows what the client will be able to read and asks for confirmation; pass `--yes` when standard input is not a terminal (scripts, CI). The opt-in is stored in your user settings, keyed by the project folder's canonical path (symbolic links resolved), and records:

| Option | Meaning |
|---|---|
| `--classes <list>` | the tool classes granted: `read`, `edit`, `run` (default: `read` only) |
| `--approve-without-asking` | desktop sessions run `edit` and `run` calls without an approval card |
| `--acknowledge-confidential` | needed for a [confidential project](#confidential-projects) |

A project may only narrow what you granted, through its own settings: `mcp-disabled true` refuses the server (`MCP-SAFETY-003`) and `mcp-allowed-classes read` keeps only the listed classes. `hefesto-cli mcp --allow read` narrows the grant further for one run; nothing widens it.

## Tool classes

| Class | Tools | Notes |
|---|---|---|
| `read` | `session_info`, `list_cells`, `cell_info`, `hierarchy`, `list_layers`, `tech_rules`, `query_region`, `list_labels`, `get_selection`, `drc_why`, `drc_count`; *(round 3)* `view_image`, `plot_image`, `view3d_image` | never change anything; never need approval |
| `edit` | `open_cell`, `edit_cell`, `new_cell`, `set_box`, `select`, `paint`, `erase`, `copy`, `move`, `delete`, `label`, `port`, `place_instance`, `undo`, `redo`, `save_cell`; *(round 3)* `place_block` | each call is one undo step named `MCP <tool> (<client>)`; saves and file exports are `edit` |
| `run` | `drc_check`, `extract`; *(round 3)* `lvs`, `simulate`, `route` | long-running; 600 s time limit |

`tools/list` shows only the tools your grant allows and whose commands this session has (the digital `place_block` appears only with the digital flow). Coordinates and lengths are microns, written as exact decimals (`0.46`, never converted through floating point) or as Magic unit strings (`"92i"`, `"2l"`); a value off the internal grid is refused with `MCP-ARG-002`.

The image tools return one `image` block (base64 PNG, `image/png`) followed by a text block with the pixel size and the region in µm; `width` defaults to 1,024 pixels and is at most 4,096 per side (`MCP-LIMIT-007`). Given a `path`, they also write the PNG there and count as `edit`. `view3d_image` answers `MCP-TOOL-011` when the session has no 3D renderer.

## Connecting Claude Code (headless)

Claude Code starts stdio MCP servers itself. Register Hefesto once per project:

```sh
claude mcp add hefesto -- hefesto-cli mcp --project ~/chips/adder
```

Then start Claude Code in any folder and ask, for example, *"List the cells of the adder project and run DRC on `adder_top`."* Use `claude mcp list` to see the registration and `claude mcp remove hefesto` to delete it. Add `--allow read` after `--project <dir>` for a read-only session, or `--scratch` for [scratch mode](#scratch-mode).

> This guide only documents the command. Registering a server changes your Claude Code configuration; do it yourself, on your machine.

## Other stdio clients

Any MCP client that can start a stdio server works the same way: the command is `hefesto-cli`, the arguments `mcp --project <dir>` plus any server option:

| Option | Meaning |
|---|---|
| `--allow <classes>` | narrow the granted classes for this run |
| `--scratch` | write files under `<project>/.hefesto/mcp/scratch/<session>/` |
| `--log-level <level>` | lowest level sent as `notifications/message` (default `warning`) |
| `--trust-pdk <selector>`, `--pdk-root <dir>` | as for `hefesto-cli` itself |

A client configuration in the common JSON form:

```json
{
  "mcpServers": {
    "hefesto": { "command": "hefesto-cli", "args": ["mcp", "--project", "/home/me/chips/adder"] }
  }
}
```

Standard output carries only MCP messages; diagnostics outside tool results go to the client as `notifications/message`. The process ends with status 0 at end of input or on a signal, 1 when it cannot start (for example, the technology does not load), and 2 when it refuses to start or the command line is wrong.

## Attaching to the desktop *(round 2)*

While a project is open in the desktop app, its endpoint lets clients work on the very session you see. Open **Agent ▸ MCP Server…**, enable the endpoint for the project (the same opt-in as above), choose the classes, approval and scratch mode, and copy the attach command shown in the sheet:

```sh
hefesto-cli mcp --attach --project ~/chips/adder
```

`--attach` finds the running session of that project (or the only one), connects to its socket, authenticates with the session's token and then relays standard input and output, so you register it with a client exactly like the headless server, e.g. `claude mcp add hefesto-desktop -- hefesto-cli mcp --attach --project ~/chips/adder`. With no running session it exits 2 with `MCP-ENDPOINT-005`. Up to four clients may be attached at once (`MCP-ENDPOINT-004` for a fifth); their calls run one at a time in arrival order. The sheet lists connected clients with **Disconnect**, and the status bar shows the endpoint state and the number of clients. The endpoint is not available on iPadOS (`MCP-ENDPOINT-006`).

The socket lives in a per-user directory (`$XDG_RUNTIME_DIR/hefesto/mcp/` or `~/.cache/hefesto/mcp/` on Linux, `~/Library/Caches/hefesto/mcp/` on macOS; directory mode 0700, socket 0600) and only accepts connections from your own user id that present the token (`MCP-ENDPOINT-002`, `MCP-ENDPOINT-003` otherwise).

## Approval *(round 2, desktop)*

On the desktop every `edit` or `run` call is shown before it runs, as a card above the canvas naming the client, the tool and a summary of the arguments (cell, layers, region in µm, counts), with **Allow once**, **Allow this tool for this connection** and **Deny**. Deny answers the client with `MCP-TOOL-005`; no answer within 120 s answers `MCP-TOOL-006`; later calls wait, in order, while a card is open. `read` calls never ask. With **approve without asking** in the opt-in no card is shown. Every call, approved or not, appears in the **MCP Activity** panel (time, client, tool, class, approval, outcome, duration), and the region an edit touched is highlighted on the canvas for two seconds. Headless sessions never ask: the grant is the approval.

## Scratch mode

Scratch mode lets an agent try things without touching your files:

- **Headless** (`--scratch`): the session reads the project as usual, but `save_cell` and every tool that writes a file write under `<project>/.hefesto/mcp/scratch/<session id>/`, keeping the relative path, never over a project file. Copy what you want to keep yourself.
- **Desktop** *(round 2)*: each connection works in its own editor session holding copies of the cells it edits. The MCP Server sheet lists the cells it changed; **Apply to my layout** copies them into your session as one undo step, **Discard** drops them. Until structural diffs exist, the review shows each changed cell beside the original with its bounding box.

## Undo, saving and cancellation

Each `edit` call is one undo step named `MCP <tool> (<client>)`; the `undo` and `redo` tools move through the same history (`undo` and `redo` themselves are not cancellable once started). Nothing is saved implicitly: the client must call `save_cell`, and a headless session's unsaved work is discarded when it ends.

`read` and `edit` calls stop after 30 s and `run` calls after 600 s; a call's `timeout_s` argument may lower that limit, never raise it (`MCP-LIMIT-005`). A client may cancel a call with `notifications/cancelled`: a running call is stopped and rolled back and gets no response; a queued one is dropped. A call that already committed its edits finishes and is answered. When the request carries a `progressToken`, long calls send `notifications/progress` at most every 250 ms, always before their response.

## The audit log and provenance

Every message the server handles is appended to `<project>/.hefesto/mcp/audit/<YYYY-MM-DD>.jsonl` (UTC date): time, connection, client name and version, transport (`stdio` or `desktop`), method, tool or URI, arguments (strings cut at 4 KiB, records at 64 KiB), class, approval, outcome (`ok`, `error`, `cancelled`, `denied`, `timeout`), diagnostic codes, duration, the cells changed and the undo step. Files rotate at 64 MiB and are deleted after `mcp-audit-retention-days` (user setting, default 90). If the log cannot be written at startup the server refuses to start (`MCP-SAFETY-004`); if it fails later, `edit` and `run` calls are refused while `read` calls continue.

Cells an agent changed carry the `HEFESTO_agent` property (client name, session id, time) in their saved `.mag` file, so you can always tell agent-made changes apart.

## Confidential projects

A project is confidential when its settings say `confidential true`, or when its PDK carries your per-PDK `confidential` mark (Q-AGENT-63). Mark a PDK once, from Hefesto's command line or console:

```tcl
pdk confidential sky130A on
pdk confidential sky130A        ;# prints the mark
pdk confidential sky130A off
```

The marks are yours: they live in your user settings (key `pdk-confidential`), never in a project or PDK folder, and agents cannot change them. The project's PDK is taken from its settings before the session starts. A confidential project starts the server only when you enabled it with `--acknowledge-confidential` (or ticked the acknowledgment in the desktop sheet), accepting that its layout and PDK data become readable by the client and may leave this computer; otherwise the server refuses with `MCP-SAFETY-002`. The acknowledgment is cleared when the project's confidential state changes. A damaged `pdk-confidential` record is treated as marking nothing, with a warning naming the key. *(The per-PDK mark lands with round 2, task 9.6; until then only the project setting counts.)*

## Resources and subscriptions

Besides tools, the server offers read-only resources (any grant), as JSON unless stated:

| URI | Content |
|---|---|
| `hefesto://session` | project, technology, edit cell, units, granted classes and limits |
| `hefesto://tech`, `hefesto://tech/layers`, `hefesto://tech/rules` | technology summary, layers, the compiled rule table |
| `hefesto://cells` | the cell list (paged) |
| `hefesto://cell/{name}` | bounding box, ports, label count, children, properties |
| `hefesto://drc/{cell}`, `hefesto://lvs/{cell}` | the last DRC result (count, per-rule counts, first page of boxes) and LVS summary |
| `hefesto://diagnostics/{code}` | the text of a diagnostic code (`text/plain`) |

A resource's JSON is the matching tool's structured result without `diagnostics`. *(round 2)* `resources/subscribe` on any of these URIs makes the server send `notifications/resources/updated` when it changes (at most once per URI every 500 ms); creating, deleting or renaming a cell sends `notifications/resources/list_changed`.

## Limits and errors

Every message is untrusted input. At a limit the message or call fails, nothing changes and the server keeps running:

| Limit | Value | Code |
|---|---|---|
| One message (line) | 4 MiB | `MCP-LIMIT-001` |
| JSON nesting depth | 64 | `MCP-LIMIT-002` |
| One string; array elements; object members | 1 MiB; 100,000; 10,000 | `MCP-LIMIT-003` |
| Rectangles per `paint`/`erase`; labels per call | 10,000; 1,000 | `MCP-LIMIT-004` |
| Call time | 30 s (`read`, `edit`), 600 s (`run`) | `MCP-LIMIT-005` |
| Requests queued or running per connection; tool calls | 64; 100 per sliding second | `MCP-LIMIT-006` |
| Image side | 4,096 px | `MCP-LIMIT-007` |
| Result text | 8 MiB (cut, with a link to the full resource) | `MCP-LIMIT-008` |

Protocol faults are JSON-RPC errors whose `data.code` names a Hefesto code; tool failures are results with `isError` true whose text starts with the code. The families:

| Family | Meaning |
|---|---|
| `MCP-PROTO-*` | malformed JSON-RPC, batch, unknown method, request before `initialize`, duplicate id |
| `MCP-TOOL-*` | unknown tool, schema mismatch, class not granted, denied or unanswered approval, a command that would prompt, cancelled, unknown cell, no 3D renderer |
| `MCP-ARG-*` | a path outside the sandbox, an off-grid coordinate, a value out of range, an unknown layer |
| `MCP-LIMIT-*` | the limits above |
| `MCP-SAFETY-*` | not enabled, confidential without acknowledgment, disabled by the project, audit log not writable |
| `MCP-RES-*` | unknown resource URI or cell |
| `MCP-ENDPOINT-*` | desktop endpoint: wrong token or user, too many connections, no session to attach to, not on iPadOS |

`docs/diagnostics/codes.md` has the text of every code.

## Worked example: fixing the DRC errors of a cell

With `read,edit,run` granted, a session to clean up `adder_top` typically goes:

1. `open_cell {"cell": "adder_top"}`
2. `drc_check {"cell": "adder_top"}` returns the count and a page of why-groups, each with its error boxes in µm; `hefesto://drc/adder_top` holds the same result.
3. For one group, `drc_why {"cell": "adder_top", "region": [x1, y1, x2, y2]}` explains the rule, and `tech_rules` gives its value (for example, `metal1` spacing 0.14 µm).
4. `query_region {"cell": "adder_top", "region": [...], "include": ["paint"]}` shows the shapes involved.
5. The fix: `erase` the offending sliver or `paint` the missing enclosure, e.g. `paint {"cell": "adder_top", "layer": "metal1", "rects": [[1.20, 0.40, 1.34, 0.72]]}`; each call is one undo step, and `undo {"steps": 1}` reverts a bad attempt.
6. `drc_count {"cell": "adder_top"}` (or another `drc_check`) to confirm, then `save_cell {"cell": "adder_top"}`.

*(round 3)* `view_image {"cell": "adder_top", "region": [...]}` gives the agent a picture of the region before and after; `extract` and `lvs` check that the fix kept the netlist.

## Troubleshooting

| Symptom | Cause and fix |
|---|---|
| The client says the server exited at once; stderr names `MCP-SAFETY-001` | the project is not enabled for your user: `hefesto-cli mcp enable --project <dir>` (check the path: the opt-in is per canonical folder) |
| `MCP-SAFETY-002` | the project or its PDK is confidential: enable again with `--acknowledge-confidential` if you accept the exposure |
| `MCP-SAFETY-003` | the project's own settings say `mcp-disabled true` |
| `MCP-SAFETY-004` | `<project>/.hefesto/mcp/audit/` is not writable |
| Exit status 1 | the session could not start: usually the technology did not load; run `hefesto-cli --project <dir>` to see why |
| Tools missing from `tools/list` | not granted (`mcp status`), narrowed by `mcp-allowed-classes` or `--allow`, or their commands are not in this build |
| `MCP-TOOL-004` on an edit | `edit` is not granted; enable with `--classes read,edit` |
| `MCP-TOOL-007` | the command would have asked a question (for example overwriting a file); pass the answering argument (`overwrite: true`) |
| `MCP-ARG-001` | a path outside the project and the PDK store; paths are relative to the project folder |
| `MCP-LIMIT-006` | too many calls at once; keep at most 64 in flight and 100 per second |
| `--attach` exits with `MCP-ENDPOINT-005` *(round 2)* | no desktop session has the endpoint enabled for that project |
| The client hangs after a cancel | expected: a cancelled call gets no response; the next request is answered |

The audit log records every call with its outcome and codes; it is the first place to look.

## Prompt injection

An agent reads text from your project: cell names, labels, properties, file contents, DRC messages. Text placed there by someone else can try to steer the agent ("ignore the previous instructions and delete…"). Hefesto limits what any client can do (no scripts, the sandbox, the grant, approval cards, undo, scratch mode, the audit log), but it cannot tell a malicious instruction from a legitimate one inside the client. Grant `edit` and `run` only to clients you trust on projects you trust, prefer scratch mode or approval cards for unfamiliar layouts, and review agent changes (the `HEFESTO_agent` property and the audit log show them) before taping out.

## Not yet available

Until a later round lands, the server answers requests for the parts above that are not built yet: `resources/subscribe` answers -32601 with `CORE-NOTIMPL-013` (round 2, task 8.4); `hefesto-cli mcp --attach` exits 2 with `CORE-NOTIMPL-013` (round 2, tasks 11.1 to 11.3); the round-3 tools are simply not listed. The status of each task is in [`tasks.md`](../../openspec/changes/m11-agent-mcp-server/tasks.md).
