# Agent MCP Server

## Purpose
Defines the Model Context Protocol (MCP) server through which external agents, such as Claude Code and other MCP clients, help design a chip with Hefesto (decision P-25). Hefesto serves MCP version 2025-06-18 over JSON-RPC 2.0: headless with `hefesto-cli mcp` over standard input and output, one project per process, and, on Linux and macOS desktop sessions, through an opt-in per-user Unix socket attached to the open layout. The tools are typed wrappers over the command API from the one registry the in-app layout agent also uses (capability `agent-architecture`); each tool's result equals the result of the same commands run as a Tcl script, every edit is one named undo step, and every call is checked against the user's per-project opt-in and granted classes, sandboxed, limited and audited. Hefesto opens no network connection and calls no model for this capability: the MCP client brings the model.

## Requirements

### Requirement: Headless stdio server
`hefesto-cli mcp --project <dir>` SHALL run a Model Context Protocol server (MCP specification version 2025-06-18) over standard input and standard output for one project and one editor session per process. The technology is the project's. Options:
- `--allow <classes>`: a comma-separated subset of `read`, `edit`, `run`; it may only narrow the user's grant (requirement "Tool classes and allowlist").
- `--scratch`: the scratch mode of requirement "Scratch-session isolation".
- `--log-level <level>`: the initial logging level (requirement "Protocol version and capabilities").

Framing: each message is one JSON-RPC 2.0 object encoded as UTF-8 on one line, ended by `\n` (a `\r` before it is ignored); messages SHALL NOT contain embedded newlines. Standard output SHALL carry only MCP messages; nothing else SHALL be written to it, including by commands that print (their output is part of the tool result). Standard error MAY carry the lines named in this capability.

Lifecycle: the server exits with status 0 when standard input reaches end of file, or on SIGTERM or SIGINT, after cancelling the call in progress as requirement "Cancellation, time limits and progress" describes. It exits with status 2 without reading any message when it refuses to start (not enabled, `MCP-SAFETY-001`; confidential without acknowledgment, `MCP-SAFETY-002`; restricted by the project, `MCP-SAFETY-003`; audit log not writable, `MCP-SAFETY-004`), after writing one line to standard error that names the code, the reason and the command that fixes it. Other startup failures (no project, technology not loadable) exit with status 1 and one line on standard error. Unsaved cells are discarded at exit, and the audit log records them. See Q-AGENT-7.

`hefesto-cli mcp enable|disable|status --project <dir>` manage the user's opt-in (requirement "Disabled by default, per-project opt-in"); `hefesto-cli mcp --attach [--project <dir>]` is the bridge of requirement "Desktop endpoint".

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-25; docs/decisions/open-questions/AGENT.md#Q-AGENT-7)

#### Scenario: Clean end of input
- **GIVEN** `hefesto-cli mcp --project p` enabled for project `p`, initialized by a client
- **WHEN** the client closes the server's standard input
- **THEN** the server SHALL exit with status 0 and SHALL have written only MCP messages to standard output

#### Scenario: Not enabled
- **GIVEN** a project `q` for which the user has not enabled the MCP server
- **WHEN** a client starts `hefesto-cli mcp --project q`
- **THEN** the process SHALL exit with status 2, SHALL write nothing to standard output, and its standard error SHALL name `MCP-SAFETY-001` and the command `hefesto-cli mcp enable --project q`

#### Scenario: Startup failure
- **WHEN** a client starts `hefesto-cli mcp --project /nonexistent` for a folder that does not exist
- **THEN** the process SHALL exit with status 1, SHALL write nothing to standard output, and SHALL write one line to standard error

#### Scenario: Enable from the command line
- **GIVEN** a project `p` and standard input that is not a terminal
- **WHEN** the user runs `hefesto-cli mcp enable --project p --yes` and then `hefesto-cli mcp status --project p`
- **THEN** the status SHALL report the server enabled for the canonical path of `p` with the class `read` only, and `hefesto-cli mcp disable --project p` SHALL remove the record

### Requirement: Protocol version and capabilities
The server SHALL implement JSON-RPC 2.0 and the MCP 2025-06-18 lifecycle:
- The first request SHALL be `initialize`. Before the `initialize` response, every request other than `initialize` and `ping` SHALL be answered with error -32600 (`MCP-PROTO-005`); a second `initialize` SHALL be answered the same way.
- The `initialize` result SHALL carry `protocolVersion` `2025-06-18` whatever version the client requested (the requested version is recorded in the audit log), `serverInfo` with `name` `hefesto`, `title` `Hefesto` and the Hefesto version, an `instructions` text (units in microns, the tool classes granted, how to list cells), and the capabilities `tools` (`listChanged: true`), `resources` (`subscribe: true`, `listChanged: true`) and `logging`. It SHALL NOT declare `prompts` or `completions`.
- The server SHALL NOT send any request to the client (no `sampling/createMessage`, `elicitation/create` or `roots/list`); it sends only responses and the notifications `notifications/progress`, `notifications/message`, `notifications/tools/list_changed`, `notifications/resources/updated` and `notifications/resources/list_changed`. Before `notifications/initialized` arrives it sends no notification other than `notifications/message`.
- A JSON array at the top level (a batch) SHALL be answered with one error -32600 (`MCP-PROTO-002`) with `id` null, and none of its elements SHALL be processed.
- `ping` SHALL be answered with an empty result at any time, also while a tool call runs.
- `logging/setLevel` sets the lowest level sent as `notifications/message` (default `warning`, or `--log-level`); diagnostics that are not part of a tool result (startup, technology load, background checks) are sent at their severity: error → `error`, warning → `warning`, info → `info`.
- Unknown methods SHALL be answered with -32601 (`MCP-PROTO-003`); unknown notifications SHALL be ignored.

See Q-AGENT-8 and Q-AGENT-29.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/AGENT.md#Q-AGENT-8)

#### Scenario: Older protocol requested
- **WHEN** a client sends `{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-03-26","capabilities":{},"clientInfo":{"name":"c","version":"1"}}}`
- **THEN** the result SHALL have `"protocolVersion":"2025-06-18"` and the capabilities `tools`, `resources` and `logging`, and no `prompts`

#### Scenario: Batch refused
- **GIVEN** an initialized session
- **WHEN** the client sends `[{"jsonrpc":"2.0","id":2,"method":"ping"}]`
- **THEN** the server SHALL answer one message with `"id":null` and error code -32600, and SHALL NOT answer request 2

#### Scenario: Request before initialize
- **WHEN** the first message is `{"jsonrpc":"2.0","id":1,"method":"tools/list"}`
- **THEN** the server SHALL answer error -32600 with `data.code` `MCP-PROTO-005`

#### Scenario: Unknown method
- **GIVEN** an initialized session
- **WHEN** the client sends `{"jsonrpc":"2.0","id":5,"method":"prompts/list"}`
- **THEN** the server SHALL answer error -32601 with `data.code` `MCP-PROTO-003` and `id` 5

#### Scenario: Log messages at the set level
- **GIVEN** an initialized session at the default level `warning`
- **WHEN** a background diagnostic of severity info is emitted, then the client sends `logging/setLevel` with `{"level":"info"}` and another info diagnostic is emitted
- **THEN** only the second SHALL be sent, as `notifications/message` with `level` `info`, and nothing SHALL be written to standard error

#### Scenario: Reference client interoperates
- **GIVEN** the official MCP Python SDK client at the version pinned in `tools/golden/pins.toml` (run in CI only)
- **WHEN** it initializes `hefesto-cli mcp`, lists the tools page by page and calls a `read` tool
- **THEN** every exchange SHALL succeed and each `structuredContent` SHALL validate against the tool's `outputSchema`

### Requirement: Disabled by default, per-project opt-in
The MCP server SHALL be disabled for every project until the user enables it, on the desktop in the MCP Server sheet or headless with `hefesto-cli mcp enable --project <dir> [--classes <list>] [--approve-without-asking] [--acknowledge-confidential]`. The opt-in SHALL be stored in the user's settings, keyed by the project folder's canonical path (links resolved), and SHALL NOT be read from any file inside the project. It records: enabled, the granted classes, the denied tools, "approve without asking" (desktop only), and the confidential acknowledgment of requirement "Confidential projects". The project settings MAY only narrow it: `mcp-disabled` (true refuses with `MCP-SAFETY-003`) and `mcp-allowed-classes` (the granted classes are intersected with it). Enabling SHALL show which data the connected client can read: the technology and PDK rules, every cell of the project, DRC, extraction, LVS and simulation results. `hefesto-cli mcp disable` removes the opt-in; `status` prints it. See Q-AGENT-11.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-10; docs/decisions/open-questions/AGENT.md#Q-AGENT-11)

#### Scenario: Opt-in in a downloaded project is ignored
- **GIVEN** a project folder whose settings file contains `mcp-allowed-classes read,edit,run` and a user who has never enabled MCP for it
- **WHEN** a client starts `hefesto-cli mcp --project` on it
- **THEN** the server SHALL refuse with `MCP-SAFETY-001` and exit status 2

#### Scenario: Project narrows the grant
- **GIVEN** the user enabled classes `read,edit,run` for a project whose settings say `mcp-allowed-classes read`
- **WHEN** the client calls `tools/list`
- **THEN** only `read` tools SHALL be listed

### Requirement: Tool registry shared with the layout agent
The tools SHALL come from one registry that the M11 in-app agent (capability `agent-architecture`) also uses. Every tool SHALL be a typed wrapper over one or more command-API commands, with a JSON Schema (draft 2020-12 subset: `type`, `properties`, `required`, `items`, `enum`, `minimum`, `maximum`, `maxItems`, `maxLength`, `pattern`, `additionalProperties: false`) for its arguments (`inputSchema`) and for its structured result (`outputSchema`), a `title`, a `description`, its class, and the annotations `readOnlyHint` (true for `read`), `destructiveHint` (true for tools that delete or overwrite), `idempotentHint` and `openWorldHint` (always false). No tool SHALL evaluate Tcl, run a command named in its arguments, or reach the database, files or scripts by another path. A tool whose commands are not registered in the session SHALL NOT be listed.

Commands run by a tool SHALL have the origin `agent`: they are written to the command log and the session log with that origin, they see the project's sandboxed file system as commands with origin `script` do, and a command that would ask the user a question SHALL NOT ask; the tool fails with `MCP-TOOL-007` naming the question, unless one of its arguments answers it explicitly (for example `overwrite` of `save_cell`). See Q-AGENT-13 and Q-AGENT-14.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-10; docs/decisions/open-questions/AGENT.md#Q-AGENT-13)

#### Scenario: No script path
- **WHEN** a client calls `tools/call` with name `eval` and arguments `{"script":"exec ls"}`
- **THEN** the server SHALL answer error -32602 with `data.code` `MCP-TOOL-001` (unknown tool), and no command SHALL run

#### Scenario: Prompting command
- **GIVEN** cell `inv` exists on disk as `inv.mag` and is modified in the session
- **WHEN** the client calls `save_cell` with `{"cell":"inv","path":"inv.mag"}` and no `overwrite`
- **THEN** the result SHALL have `isError` true with `MCP-TOOL-007`, and `inv.mag` SHALL be unchanged

#### Scenario: Commands logged with origin agent
- **WHEN** the client calls `paint` successfully
- **THEN** the command log and the session log SHALL record the `box values` and `paint` commands with the origin `agent`

### Requirement: Tool classes and allowlist
Every tool SHALL belong to exactly one class:
- `read`: queries and listings; the layout, the edit cell, the box, the selection and the files are unchanged.
- `edit`: changes the layout in memory, the edit cell, the box or the selection, undo and redo, and every tool that writes a file (saves and exports).
- `run`: DRC, extraction, LVS, simulation and routing runs; they may write their output files in the project's output folders and, for routing, change the layout (then they are also undo steps as in requirement "Edits are named undo steps").

Enabling grants `read` only; `edit` and `run` SHALL be granted separately. The granted set is the opt-in's classes, intersected with the project's `mcp-allowed-classes` and with `--allow`, minus the denied tools. `tools/list` SHALL list only granted tools. A call of a tool that exists but is not granted SHALL be a result with `isError` true and `MCP-TOOL-004`, and nothing SHALL run. The tools that change technology, project settings, provider configuration or PDKs SHALL NOT exist in any class (capability `agent-safety-and-approval` "No side channels"). See Q-AGENT-12.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/AGENT.md#Q-AGENT-12)

#### Scenario: Edit not granted
- **GIVEN** a grant of `read` only
- **WHEN** the client calls `paint` with valid arguments
- **THEN** the result SHALL have `isError` true with `MCP-TOOL-004`, and the layout SHALL be unchanged

#### Scenario: Technology reload is not a tool
- **WHEN** the client calls a tool named `tech_load`
- **THEN** the server SHALL answer -32602 with `MCP-TOOL-001`

#### Scenario: Enabling grants read only
- **GIVEN** a project enabled with `hefesto-cli mcp enable --project p --yes` and no `--classes`
- **WHEN** the client calls `tools/list`
- **THEN** only `read` tools SHALL be listed, and a call of `paint` SHALL have `isError` true with `MCP-TOOL-004`

#### Scenario: Allow flag only narrows
- **GIVEN** the user granted `read` only
- **WHEN** a client starts `hefesto-cli mcp --project p --allow read,edit` and calls `tools/list`
- **THEN** no `edit` tool SHALL be listed

### Requirement: Tool catalogue
The registry SHALL provide at least the following tools when their commands are registered. Each row names the commands of its equivalent script (requirement "Tool results equal script results"). Coordinates and lengths follow requirement "Argument units and coordinates"; listings follow the paging of requirement "MCP input limits".

| Tool | Class | Commands of the equivalent script |
|---|---|---|
| `session_info` | read | `cellname list self`, `tech name`, `units`, `box values` |
| `list_cells` | read | `cellname list allcells` |
| `cell_info` | read | `cellname list children`, `property`, `port` queries, bounding box of the cell |
| `hierarchy` | read | `cellname list children` recursively, to a depth |
| `list_layers` | read | `tech layers`, the layer aliases, planes and contacts |
| `tech_rules` | read | the compiled rule table of the loaded DRC style (Q-AGENT-2) |
| `query_region` | read | the cell's paint as tile rectangles per type, labels and instances intersecting a region |
| `list_labels` | read | `select area`/`what -list` over the cell's labels |
| `get_selection` | read | `what -list` |
| `drc_why` | read | `drc why` on a region |
| `drc_count` | read | `drc count` |
| `open_cell` | edit | `load` |
| `edit_cell` | edit | `edit` of an instance or `load` of a cell for editing |
| `new_cell` | edit | `cellname create` and `load` |
| `set_box` | edit | `box values` |
| `select` | edit | `select area`, `select cell`, `select clear` |
| `paint` | edit | `box values`, `paint` per rectangle |
| `erase` | edit | `box values`, `erase` per rectangle |
| `copy` | edit | `select`, `copy` |
| `move` | edit | `select`, `move` |
| `delete` | edit | `select`, `delete` |
| `label` | edit | `box values`, `label` |
| `port` | edit | `port make` and its options |
| `place_instance` | edit | `getcell` with position and orientation, `identify` |
| `undo`, `redo` | edit | `undo`, `redo` |
| `save_cell` | edit | `save` |
| `drc_check` | run | `drc check`, `drc catchup`, `drc count`, `drc listall why`; without `region`, over the cell's bounding box grown by the DRC style's halo (Q-AGENT-47) |
| `extract` | run | `extract all`, `ext2spice` |
| `lvs` | run | `lvs` (capability `lvs-command`) |
| `simulate` | run | `sim` (capability `simulation-command`) |
| `route` | run | `iroute route` (capability `router-maze-iroute`) |
| `place_block` | edit | `block place` (capability `digital-flow-mixed-signal`), when registered |
| `view_image` | read | the view export of `hefesto-rendering` "View export to SVG and PNG" |
| `plot_image` | read | `plot pnm` |
| `view3d_image` | read | the 3D view's offscreen render |

`view_image`, `plot_image` and `view3d_image` are `edit` when called with a `path` (they then also write the file). See Q-AGENT-13.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-10; docs/decisions/open-questions/AGENT.md#Q-AGENT-13; docs/decisions/open-questions/AGENT.md#Q-AGENT-47)

#### Scenario: Tool list of a read grant
- **GIVEN** a grant of `read`
- **WHEN** the client calls `tools/list`
- **THEN** the list SHALL contain `session_info`, `list_cells`, `cell_info`, `query_region` and `tech_rules`, each with `annotations.readOnlyHint` true, and SHALL NOT contain `paint` or `drc_check`

#### Scenario: Digital tool absent without the digital flow
- **GIVEN** a build in which the `block` command is not registered
- **WHEN** the client calls `tools/list` with every class granted
- **THEN** the list SHALL NOT contain `place_block`

#### Scenario: Compiled rule table
- **GIVEN** sky130A is the project's technology
- **WHEN** the client calls `tech_rules` with `{"layers":["metal1"]}` and reads `hefesto://tech/rules`
- **THEN** the result SHALL hold a metal1 row with minimum width `"0.14"` and minimum spacing `"0.14"` as exact decimal strings in microns, each with the why-text of the loaded DRC style, and the resource SHALL give the same table

#### Scenario: Default region lists edge markers
- **WHEN** `drc_check` runs without `region` on a cell whose metal1 strip at the right edge is narrower than the width rule
- **THEN** the listed errors SHALL include the marker outside the cell's bounding box
- **AND** their number SHALL equal the reported count

### Requirement: Tool results equal script results
For every tool, the result of a call SHALL equal the result of its equivalent script, the commands of its catalogue row with the same arguments, run as a Tcl script through `hefesto-cli` on the same session state:
- The first content block SHALL be a `text` block whose text is, byte for byte, the Tcl result string of the script's last command, or the concatenation the tool's description states for tools of several commands.
- `structuredContent` SHALL conform to the tool's `outputSchema`: the typed decoding of the same values (lists as arrays, coordinates as in requirement "Argument units and coordinates") and a `diagnostics` array of every diagnostic the commands emitted (code, severity, message, location).
- After an `edit` or `run` call, the session's layout SHALL equal the layout after the script: the `.mag` files that `save` writes for every cell SHALL be byte-identical except for the `timestamp` lines and the `HEFESTO_agent` property that requirement "Audit log and provenance" adds to the cells a call changed.

See Q-AGENT-16.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/AGENT.md#Q-AGENT-16)

#### Scenario: Paint parity
- **GIVEN** sky130A and an empty cell `t` loaded for editing
- **WHEN** the client calls `paint` with `{"cell":"t","layer":"metal1","rects":[[0,0,2,0.5]]}` and, in a second session, the script `box values 0um 0um 2um 0.5um; paint metal1` runs on the same cell
- **THEN** the text of the tool result SHALL equal the script's Tcl result, and the saved `t.mag` files of both sessions SHALL be byte-identical except for `timestamp` and the `HEFESTO_agent` property

#### Scenario: DRC count parity
- **GIVEN** a cell with 3 metal1 spacing violations
- **WHEN** the client calls `drc_check` on it
- **THEN** `structuredContent.count` SHALL equal the number `drc count total` returns after `drc check; drc catchup` in a script, and the text SHALL be that script's result

### Requirement: Argument units and coordinates
Coordinates and lengths in tool arguments SHALL be microns. A JSON number SHALL be read from its source text as an exact decimal and SHALL NOT pass through a binary floating-point value; a JSON string SHALL be a number with a unit suffix accepted by capability `cmd-coordinates-and-units` (`i`, `l`, `g`, `um`, `nm`, `mm`, `cm`), converted by that capability's rules. A value that does not fall on the internal grid SHALL be refused with `MCP-ARG-002`, without rounding. A value outside the database's coordinate range SHALL be refused with `MCP-ARG-003`. A rectangle is `[x1, y1, x2, y2]` with any corner order, normalized to lower-left and upper-right; an empty rectangle is refused with `MCP-ARG-002`. Layer names SHALL be resolved as the command layer resolves them (aliases included); an unknown layer is `MCP-ARG-004`. Structured results SHALL give each coordinate as an object `{"um": "<exact decimal>", "iu": <integer>}`, or, in arrays of rectangles, as exact decimal strings in microns. See Q-AGENT-15.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/AGENT.md#Q-AGENT-15)

#### Scenario: Decimal read exactly
- **GIVEN** a technology whose internal grid is 5 nm and a cell loaded for editing
- **WHEN** the client calls `paint` with a rectangle `[0, 0, 0.1, 0.46]`
- **THEN** the painted rectangle SHALL span exactly 0.1 µm by 0.46 µm, as `box values 0um 0um 0.1um 0.46um` gives

#### Scenario: Off-grid value refused
- **GIVEN** an internal grid of 5 nm
- **WHEN** the client calls `paint` with a rectangle whose x2 is `0.0012`
- **THEN** the result SHALL have `isError` true with `MCP-ARG-002`, and the layout SHALL be unchanged

#### Scenario: Unit string argument
- **GIVEN** an internal grid of 5 nm
- **WHEN** the client calls `paint` with a rectangle `["0um", "0um", "2um", "500nm"]`
- **THEN** the painted rectangle SHALL equal the one painted by `[0, 0, 2, 0.5]`

### Requirement: Resources
The server SHALL expose these resources (`application/json` unless stated):
- `hefesto://session`: project, technology, edit cell, units, the granted classes and the limits.
- `hefesto://tech`: the technology summary (name, version, lambda and internal units, planes, contacts).
- `hefesto://tech/layers`: layers with aliases, plane, and whether each is a contact.
- `hefesto://tech/rules`: the compiled rule table of Q-AGENT-2.
- `hefesto://cells`: the cell list, paged with `nextCursor`.
- Templates (`resources/templates/list`): `hefesto://cell/{name}` (bounding box, ports, label count, children, properties), `hefesto://drc/{cell}` (the last DRC results of that cell: count, per-rule counts, the first page of error boxes), `hefesto://lvs/{cell}` (the last LVS result summary), `hefesto://diagnostics/{code}` (`text/plain`, the code's text).

`resources/read` of an unknown URI or an unknown cell SHALL be answered with -32002 (`MCP-RES-001`). `resources/subscribe` SHALL accept the URIs above and the template instances; while subscribed, a change of the resource SHALL send `notifications/resources/updated` with its URI at most once per URI every 500 ms. Creating, deleting or renaming a cell SHALL send `notifications/resources/list_changed`. A connection SHALL hold at most 1,000 subscribed URIs (Q-AGENT-69); `hefesto://diagnostics/{code}` and `hefesto://cells` with paging arguments (`cursor`, `limit`) SHALL NOT be subscribable (Q-AGENT-70); both are answered -32602 with `MCP-RES-002`. Resources are `read` class and are offered under any grant. See Q-AGENT-25.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/AGENT.md#Q-AGENT-25; docs/decisions/open-questions/AGENT.md#Q-AGENT-69; docs/decisions/open-questions/AGENT.md#Q-AGENT-70)

#### Scenario: Unknown cell resource
- **WHEN** the client reads `hefesto://cell/nosuchcell`
- **THEN** the server SHALL answer error -32002 with `data.uri` `hefesto://cell/nosuchcell`

#### Scenario: Subscribed cell changes
- **GIVEN** a subscription to `hefesto://cell/inv` and a grant with `edit`
- **WHEN** the client paints into `inv` twice within 100 ms
- **THEN** the server SHALL send exactly one `notifications/resources/updated` for `hefesto://cell/inv` for those two edits

#### Scenario: Cell list changes
- **GIVEN** an initialized session with `edit` granted
- **WHEN** the client calls `new_cell` with `{"cell":"n1"}`
- **THEN** the server SHALL send `notifications/resources/list_changed`, and `hefesto://cells` SHALL list `n1`

#### Scenario: Too many subscriptions
- **GIVEN** a connection subscribed to 1,000 URIs
- **WHEN** the client subscribes to one more
- **THEN** the server SHALL answer -32602 with `data.code` `MCP-RES-002`, and the 1,000 subscriptions SHALL stay

#### Scenario: Subscription that cannot fire
- **WHEN** the client subscribes to `hefesto://diagnostics/MCP-RES-001` or to `hefesto://cells?limit=10`
- **THEN** the server SHALL answer -32602 with `data.code` `MCP-RES-002`, and no subscription SHALL be added

### Requirement: Edits are named undo steps
Each `edit`-class call, and each `run`-class call that changes the layout, SHALL become exactly one undo step named `MCP <tool> (<client name>)`, made by merging the steps its commands closed (capability `layout-undo`, "Event log and command grouping"); a call that changed nothing makes no step. The `undo` and `redo` tools act on the session's undo log as the commands do. No tool SHALL write a cell file except `save_cell`, and no file except the tools that name a path; nothing is saved implicitly. On the desktop the steps are in the user's undo history (or the scratch session's, requirement "Scratch-session isolation"), so one `undo` by the user reverts one agent call. See Q-AGENT-18.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/AGENT.md#Q-AGENT-18)

#### Scenario: One call, one step
- **GIVEN** a desktop session with MCP attached by client `claude-code`
- **WHEN** the client calls `paint` with three rectangles on metal1 and the user then chooses Undo once
- **THEN** all three rectangles SHALL be removed, and the undo history SHALL have shown the step `MCP paint (claude-code)`

#### Scenario: Undo tool reverts one call
- **GIVEN** a headless session with `edit` granted and cell `t` loaded for editing
- **WHEN** the client calls `paint` with three rectangles and then `undo` with `{"steps":1}`
- **THEN** all three rectangles SHALL be removed, and `redo` with `{"steps":1}` SHALL restore all three

#### Scenario: No implicit save
- **GIVEN** a headless session that painted into cell `t` without calling `save_cell`
- **WHEN** standard input reaches end of file
- **THEN** `t.mag` on disk SHALL be unchanged and the audit log SHALL record `t` as modified and not saved

### Requirement: Cancellation, time limits and progress
- `notifications/cancelled` with the id of a running call SHALL set the session's interrupt flag, so the running command stops at its next interrupt check, as the Interrupt of capability `hefesto-scripting` does. The edits the call made SHALL be undone and not kept for redo, files it was writing SHALL be removed (writes are atomic, so no partial file remains), and no response SHALL be sent for it. A call that already committed (its edits merged into its undo step, or a `save_cell` whose file was written and kept) is finished: a later cancellation SHALL be ignored, its result SHALL be sent, and the interrupt flag SHALL NOT stay raised for the next command (Q-AGENT-62). `undo` and `redo` calls commit before they run, so they are not cancellable once started (Q-AGENT-61). A cancellation of a queued call SHALL remove it. A cancellation with an unknown or finished id, or for `initialize`, SHALL be ignored.
- Time limits: 30 s for `read` and `edit` calls and 600 s for `run` calls; a call's `timeout_s` argument MAY lower its limit and SHALL NOT raise it. At the limit the call is stopped as a cancelled one and answers `isError` true with `MCP-LIMIT-005`.
- When a request carries `params._meta.progressToken`, the server SHALL send `notifications/progress` with that token while the call runs, at most every 250 ms, from the commands' progress reports, with `progress` strictly increasing, `total` when known and a short `message`; it SHALL send none after the response. Without a token it sends none.

See Q-AGENT-21 and Q-AGENT-22.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/AGENT.md#Q-AGENT-21)

#### Scenario: Cancelled DRC leaves no trace
- **GIVEN** a `drc_check` call with id 7 running on a large cell
- **WHEN** the client sends `{"jsonrpc":"2.0","method":"notifications/cancelled","params":{"requestId":7}}`
- **THEN** the check SHALL stop within the latency target of the performance plan, no response with id 7 SHALL be sent, and the session SHALL answer the next request normally

#### Scenario: Cancelled edit is rolled back
- **GIVEN** a `paint` call with 10,000 rectangles in progress
- **WHEN** it is cancelled after some rectangles were painted
- **THEN** the cell SHALL be as before the call, and the undo log SHALL have no step for it

#### Scenario: Cancelled save_cell keeps the old file
- **GIVEN** `inv.mag` on disk and a `save_cell` call with `"overwrite": true` for it
- **WHEN** the call is cancelled, or reaches its time limit, after the save wrote the new file but before the call committed
- **THEN** `inv.mag` SHALL hold its previous content, no `inv.mag.mcp-replaced` SHALL remain, and the call SHALL be answered as stopped (no response when cancelled, `MCP-LIMIT-005` at the time limit)

#### Scenario: Cancellation after the call committed
- **GIVEN** a `paint` call with id 5 whose edits were merged into its undo step
- **WHEN** `notifications/cancelled` for id 5 arrives before the response was written
- **THEN** the server SHALL send the result of id 5, the paint SHALL stay applied, and the next command SHALL NOT be interrupted

#### Scenario: Time limit lowered
- **WHEN** the client calls `drc_check` with `"timeout_s": 1` on a cell whose check takes 5 s
- **THEN** the result SHALL have `isError` true with `MCP-LIMIT-005` after about 1 s

#### Scenario: Time limit not raised
- **WHEN** the client calls a `read` tool with `"timeout_s": 120`
- **THEN** the call's time limit SHALL stay 30 s

#### Scenario: Cancellation of an unknown id
- **WHEN** the client sends `notifications/cancelled` with a `requestId` that no request in progress or queued has, or that of `initialize`
- **THEN** the server SHALL send nothing for it and SHALL answer the next request normally

#### Scenario: Progress with a token
- **WHEN** the client calls `drc_check` with `params._meta.progressToken` `"p1"` on a cell whose check takes 2 s
- **THEN** the server SHALL send `notifications/progress` with `progressToken` `"p1"` at intervals of at least 250 ms, with `progress` strictly increasing, all before the response, and none after it

#### Scenario: No progress without a token
- **WHEN** the client calls `drc_check` without `params._meta.progressToken`
- **THEN** the server SHALL send no `notifications/progress` for that call

### Requirement: MCP input limits
Every message and argument SHALL be treated as untrusted input. The server SHALL apply these limits in both `magic-compat` settings; at a limit the message or call fails with the named code, nothing is changed, and the server keeps running:

| Item | Limit | Code |
|---|---|---|
| One message (line) | 4 MiB; a longer line is discarded up to its newline and answered with -32700, `id` null | `MCP-LIMIT-001` |
| JSON nesting depth | 64 | `MCP-LIMIT-002` |
| One string | 1 MiB | `MCP-LIMIT-003` |
| One array | 100,000 elements | `MCP-LIMIT-003` |
| Members of one object | 10,000 | `MCP-LIMIT-003` |
| Request id | a string of at most 256 bytes or an integer in [-2^53+1, 2^53-1] | `MCP-PROTO-002` |
| Requests queued or running per connection | 64 | `MCP-LIMIT-006` |
| Tool calls per connection | 100 per sliding 1 s window | `MCP-LIMIT-006` |
| Rectangles per `paint` or `erase` call | 10,000 | `MCP-LIMIT-004` |
| Labels per call | 1,000 | `MCP-LIMIT-004` |
| Items per page of a listing or query | 1,000 by default, `limit` up to 10,000, continued with `cursor` | `MCP-LIMIT-008` (warning) |
| Text of one result | 8 MiB; longer text is cut at a UTF-8 boundary and ends with a resource link to the rest when a resource holds it; structured content longer than 8 MiB is left out (Q-AGENT-60); `drc_why` and `drc_check` are paged by why-text group | `MCP-LIMIT-008` (warning) |
| Image result | 4,096 pixels per side, 16 MiB of PNG | `MCP-LIMIT-007` |
| Netlist returned inline by `extract` | 1 MiB; the rest by resource link | `MCP-LIMIT-008` (warning) |
| CSV returned inline by `simulate` | 1 MiB; the rest by resource link (Q-AGENT-71) | `MCP-LIMIT-008` (warning) |
| Subscribed URIs per connection | 1,000 (Q-AGENT-69) | `MCP-RES-002` |
| Audit files read by the MCP Activity panel | the newest 100 files, 64 MiB per file, lines up to 65 KiB, the newest 10,000 records; malformed, too deep or over-long lines skipped and counted (Q-AGENT-68) | none (the panel shows the count) |
| Audit log file | 64 MiB, then rotated | none |
| Desktop connections per session | 4 | `MCP-ENDPOINT-004` |

A duplicate id of a request still in progress SHALL be answered -32600 (`MCP-PROTO-006`). Arguments not in a tool's input schema SHALL be refused with -32602 (`MCP-TOOL-002`). See Q-AGENT-23.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/AGENT.md#Q-AGENT-23; docs/decisions/open-questions/AGENT.md#Q-AGENT-68; docs/decisions/open-questions/AGENT.md#Q-AGENT-71)

#### Scenario: Oversized line
- **WHEN** the client sends a 5 MiB line followed by a valid `ping` request
- **THEN** the server SHALL answer one -32700 error with `data.code` `MCP-LIMIT-001` and `id` null, then answer the `ping`, without allocating more than the limit for the discarded line

#### Scenario: Deep nesting
- **WHEN** a `tools/call` request nests 100 arrays in its arguments
- **THEN** the server SHALL answer -32700 or -32602 with `MCP-LIMIT-002`, and no tool SHALL run

#### Scenario: Too many rectangles
- **WHEN** the client calls `paint` with 10,001 rectangles
- **THEN** the call SHALL fail with `MCP-LIMIT-004`, and nothing SHALL be painted

#### Scenario: Rate limit
- **WHEN** the client sends 101 `tools/call` requests within one second on one connection
- **THEN** the 101st SHALL be answered with `isError` true and `MCP-LIMIT-006` without running, and the server SHALL keep running

#### Scenario: Duplicate request id
- **GIVEN** a `drc_check` call with id 9 in progress
- **WHEN** the client sends another request with id 9
- **THEN** the server SHALL answer error -32600 with `data.code` `MCP-PROTO-006` and SHALL still answer the first request 9

#### Scenario: Duplicate id on a method answered inline
- **GIVEN** a `drc_check` call with id 9 in progress
- **WHEN** the client sends `{"jsonrpc":"2.0","id":9,"method":"ping"}`
- **THEN** the server SHALL answer error -32600 with `data.code` `MCP-PROTO-006`, not the ping's empty result, and SHALL still answer the first request 9

#### Scenario: Result text over the limit
- **WHEN** a tool's result text is longer than 8 MiB
- **THEN** the text SHALL be cut to at most 8 MiB at a UTF-8 boundary, the result SHALL carry an `MCP-LIMIT-008` warning, and it SHALL end with a resource link when a resource holds the whole result (`hefesto://drc/<cell>` for the DRC tools)

#### Scenario: Crafted audit file
- **GIVEN** a project whose audit folder holds a file with a malformed line, a line nested 5,000 deep and a 70 KiB line among valid records
- **WHEN** the MCP Activity panel loads the audit files
- **THEN** the valid records SHALL be listed, the three lines SHALL be skipped and counted, and nothing SHALL be read past the limits

### Requirement: Path sandboxing
Every path in a tool argument SHALL be resolved relative to the project folder (an absolute path is accepted when it lies inside a granted root) and checked by the project's script sandbox policy (capability `hefesto-scripting`, "Embedded sandboxed Tcl on all platforms"; capability `hefesto-security`, "Script sandbox enforcement"): the project folder is readable and writable, the PDK store and the installation's assets are read-only, the session's temporary area is writable, symbolic links are resolved before the check. A path outside them SHALL fail with `MCP-ARG-001` and the sandbox diagnostic. `file://` URIs SHALL be accepted only for paths the same check allows. The `roots` a client announces SHALL NOT widen access. In scratch mode, writes go to the scratch folder of requirement "Scratch-session isolation". See Q-AGENT-24.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/AGENT.md#Q-AGENT-24)

#### Scenario: Escape through a link
- **GIVEN** a link `p/out -> /etc` inside project `p`
- **WHEN** the client calls `save_cell` with `{"cell":"inv","path":"out/inv.mag"}`
- **THEN** the result SHALL have `isError` true with `MCP-ARG-001`, and nothing SHALL be written

#### Scenario: Parent-directory escape
- **WHEN** the client calls `save_cell` with `{"cell":"inv","path":"../inv.mag","overwrite":true}` or with an absolute path outside the project
- **THEN** the result SHALL have `isError` true with `MCP-ARG-001`, and nothing SHALL be written

#### Scenario: Client roots do not widen access
- **GIVEN** a client that announced the root `file:///` in its `initialize` capabilities
- **WHEN** it calls `save_cell` with an absolute path outside the project
- **THEN** the result SHALL have `isError` true with `MCP-ARG-001`

### Requirement: Errors and diagnostic codes
Protocol faults SHALL be JSON-RPC errors: -32700 (parse error), -32600 (invalid request, batch, request before `initialize`, duplicate id), -32601 (unknown method), -32602 (unknown tool, arguments not matching the input schema, invalid `params`), -32002 (unknown resource), -32603 (internal error). Each error SHALL carry `data.code`, the Hefesto diagnostic code (`MCP-*`), and, for -32002, `data.uri`. Every failure while a tool runs SHALL be a result with `isError` true: a command failure (with the command's own diagnostics), a sandbox denial, an ungranted class, a denied or timed-out approval, a limit, or a refused prompt; its first text block SHALL name the Hefesto code and message, and `structuredContent.diagnostics` SHALL list every diagnostic with its code, severity, message and location. Internal errors SHALL NOT end the server: the call answers -32603 and the next message is processed. The codes are listed in `docs/diagnostics/codes/mcp.md`. See Q-AGENT-17.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/AGENT.md#Q-AGENT-17; capability hefesto-diagnostics)

#### Scenario: Command failure is a tool error
- **WHEN** the client calls `open_cell` with a cell name that exists nowhere on the search path
- **THEN** the response SHALL be a result (not a JSON-RPC error) with `isError` true and the cell-loading diagnostic in `structuredContent.diagnostics`

#### Scenario: Schema mismatch
- **WHEN** the client calls `paint` with `{"layer": 5}`
- **THEN** the server SHALL answer -32602 with `data.code` `MCP-TOOL-002`

### Requirement: Call ordering and concurrency
Tool calls and resource reads of one session SHALL run one at a time, in the order their requests arrived, across all connections of that session. `ping`, `notifications/cancelled` and `logging/setLevel` SHALL be handled as they arrive, also while a call runs. Responses MAY be written in any order relative to notifications, but each response SHALL follow every progress notification of its request. On the desktop, calls SHALL run on the session's command thread between user commands, never while a user command or script evaluation runs, and SHALL NOT block the drawing of frames. See Q-AGENT-10.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/AGENT.md#Q-AGENT-10; docs/decisions/open-questions/AGENT.md#Q-AGENT-75)

#### Scenario: Ping during a long call
- **GIVEN** a `drc_check` call running for 10 s
- **WHEN** the client sends `ping`
- **THEN** the `ping` SHALL be answered before the `drc_check` response

#### Scenario: A burst of calls keeps the frame
- **GIVEN** a desktop session with several agent calls queued
- **WHEN** the window draws a frame between user commands
- **THEN** that frame SHALL run queued calls for at most 4 ms (at least one call), and the rest SHALL run in later frames in arrival order

### Requirement: Desktop endpoint
On Linux and macOS desktop sessions the user MAY enable an MCP endpoint for the open project (requirement "Disabled by default, per-project opt-in" applies). It SHALL be a Unix domain socket `<pid>.sock` in a per-user directory (`$XDG_RUNTIME_DIR/hefesto/mcp/`, else `~/.cache/hefesto/mcp/`, on Linux; `~/Library/Caches/hefesto/mcp/` on macOS) created with mode 0700, the socket with mode 0600, and a descriptor `<pid>.json` (mode 0600) naming the socket, the project and a 256-bit random token generated when the endpoint starts. A connection SHALL be accepted only when the peer has the same user id and its first line is `{"hefesto_token":"<token>"}`; otherwise it is closed (`MCP-ENDPOINT-002`, `MCP-ENDPOINT-003`) and the attempt is logged. After that line the connection carries the stdio framing of requirement "Headless stdio server". No TCP or HTTP listener SHALL be opened. `hefesto-cli mcp --attach [--project <dir>]` SHALL find the descriptor of a running session (of that project, or the only one), connect, send the token and then copy standard input and output both ways, so any stdio MCP client can attach; with no running session it exits 2 with `MCP-ENDPOINT-005`. Up to 4 connections may be attached at once (a fifth is refused with `MCP-ENDPOINT-004`). The socket and descriptor SHALL be removed when the user disables the endpoint or the session ends; stale descriptors whose process no longer runs are removed at the next start. The endpoint SHALL NOT exist on iPadOS (`MCP-ENDPOINT-006`). See Q-AGENT-9 and Q-AGENT-10.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/AGENT.md#Q-AGENT-9; capability hefesto-security "No remote command server by default")

#### Scenario: No listening network socket
- **GIVEN** a desktop session with the MCP endpoint enabled
- **WHEN** the open sockets of the process are listed
- **THEN** there SHALL be no TCP or UDP listening socket, and the Unix socket file SHALL have mode 0600 in a directory of mode 0700

#### Scenario: Wrong token
- **WHEN** a process of the same user connects and sends `{"hefesto_token":"0000"}`
- **THEN** the connection SHALL be closed without any MCP message, and the activity panel SHALL show a refused connection with `MCP-ENDPOINT-002`

#### Scenario: Attach without a running session
- **GIVEN** no desktop session with the MCP endpoint enabled
- **WHEN** a client starts `hefesto-cli mcp --attach`
- **THEN** the process SHALL exit with status 2 and standard error SHALL name `MCP-ENDPOINT-005`

#### Scenario: Fifth connection refused
- **GIVEN** four clients attached to one desktop session
- **WHEN** a fifth client connects with the right token
- **THEN** the connection SHALL be refused with `MCP-ENDPOINT-004` and the four others SHALL keep working

### Requirement: Desktop approval and activity
On the desktop, every `edit` or `run` call SHALL be shown to the user before it runs, as a non-modal approval card above the canvas naming the client, the tool and a one-line summary of the arguments (cell, layers, region in µm, counts), with the actions Allow once, Allow this tool for this connection, and Deny. Deny answers `isError` true with `MCP-TOOL-005`; no answer within 120 s answers `MCP-TOOL-006` (also when the interface's clock stalls: a server-thread wait ends at the latest 5 s of real time after the timeout; Q-AGENT-66); further calls of the session wait, in order, while a card is open. When the user's opt-in has "approve without asking", no card is shown. In every case each call SHALL appear in the MCP Activity panel (time, client, tool, class, approval, outcome, duration), and the region an edit touched SHALL be highlighted on the canvas for 2 s (above 256 touched regions, their one bounding box; Q-AGENT-67). `read` calls never show a card. The `Agent` menu SHALL hold "MCP Server…" (enable, classes, approve without asking, scratch mode, confidential acknowledgment, the attach command line, connected clients with Disconnect); the status bar SHALL show the endpoint state and the number of connected clients. While the server is off the menu items still open the sheet and the panel, which show the state ("MCP server: off"); nothing else happens until the user enables the server (Q-AGENT-65). The screens follow the boards in `docs/design/mockups/AgentMCP.dc.html`. See Q-AGENT-19 and Q-AGENT-31.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/AGENT.md#Q-AGENT-19; docs/decisions/product.md#P-23; docs/decisions/open-questions/AGENT.md#Q-AGENT-65; docs/decisions/open-questions/AGENT.md#Q-AGENT-66; docs/decisions/open-questions/AGENT.md#Q-AGENT-67; docs/decisions/open-questions/AGENT.md#Q-AGENT-74)

#### Scenario: User denies a paint
- **GIVEN** an attached client with `edit` granted and "approve without asking" off
- **WHEN** the client calls `paint` and the user chooses Deny on the card
- **THEN** the result SHALL have `isError` true with `MCP-TOOL-005`, the layout SHALL be unchanged, and the activity panel SHALL list the call as denied

#### Scenario: Unattended card
- **WHEN** an approval card gets no answer for 120 s
- **THEN** the call SHALL answer `MCP-TOOL-006` and the card SHALL close

#### Scenario: Approve without asking
- **GIVEN** the user's opt-in has "approve without asking" and `edit` granted
- **WHEN** an attached client calls `paint`
- **THEN** no approval card SHALL be shown, and the call SHALL appear in the MCP Activity panel with the approval `without asking`

#### Scenario: Agent menu and status chip
- **GIVEN** a Linux or macOS desktop session
- **WHEN** the user opens the `Agent` menu with the endpoint enabled and two clients attached
- **THEN** the menu SHALL hold "MCP Server…", and the status bar chip SHALL show the endpoint listening with 2 clients

#### Scenario: Agent menu while the server is off
- **GIVEN** a desktop session whose MCP server is off
- **WHEN** the user chooses "MCP Server…"
- **THEN** the MCP Server sheet SHALL open showing "MCP server: off", the command SHALL answer that state, and no socket SHALL be opened

#### Scenario: Stalled interface clock
- **GIVEN** an approval card waited on by a server thread
- **WHEN** the interface's clock stops advancing
- **THEN** the call SHALL answer `MCP-TOOL-006` at the latest 5 s of real time after its timeout, and the card SHALL close

#### Scenario: Highlight of a large edit
- **WHEN** an attached client's `paint` touches 10,000 rectangles
- **THEN** the canvas SHALL highlight their one bounding box for 2 s

#### Scenario: User input while a card waits
- **GIVEN** an approval card waiting for the user's answer
- **WHEN** the user clicks the layout or enters a command
- **THEN** no command SHALL start inside the agent's call (a command entered answers `SCRIPT-TCL-004`), the card's buttons SHALL still work, and frames SHALL still be drawn

### Requirement: Scratch-session isolation
With the scratch option (headless `--scratch`; desktop "scratch mode" in the MCP Server sheet), agent work SHALL NOT change the user's files or, on the desktop, the user's cells or undo history:
- Headless: the session reads the project as usual; `save_cell` and every tool that writes a file SHALL write under `<project>/.hefesto/mcp/scratch/<session id>/`, keeping the relative path, and never over a project file.
- Desktop: each connection works in its own editor session on the same technology, holding copies of the cells it edits and read-only references to the rest of the hierarchy (capability `agent-architecture`, "Scratch session isolation"). The MCP Server sheet lists the cells it changed; "Apply to my layout" SHALL copy them into the user's session as one undo step (capability `agent-safety-and-approval`, "Accept is a single undo step"); "Discard" drops the scratch session. Until capability `hefesto-collaboration-and-diff` provides the structural diff, the review shows each changed cell beside the original with its bounding box.

See Q-AGENT-20.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/AGENT.md#Q-AGENT-20)

#### Scenario: Headless scratch save
- **GIVEN** `hefesto-cli mcp --project p --scratch` with session id `s1`
- **WHEN** the client edits cell `inv` and calls `save_cell` with `{"cell":"inv","path":"lib/inv.mag","overwrite":true}`
- **THEN** the file `p/.hefesto/mcp/scratch/s1/lib/inv.mag` SHALL be written and `p/lib/inv.mag` SHALL be unchanged

#### Scenario: Apply as one undo step
- **GIVEN** a desktop scratch session in which an agent changed cells `a` and `b`
- **WHEN** the user chooses "Apply to my layout" and then Undo once
- **THEN** `a` and `b` SHALL return to their state before the apply

### Requirement: Audit log and provenance
The server SHALL append one JSON Lines record per message it handles to `<project>/.hefesto/mcp/audit/<YYYY-MM-DD>.jsonl` (UTC date): time (UTC, milliseconds), connection id, client name and version, transport (`stdio` or `desktop`), method, tool or URI, arguments (each string cut to 4 KiB, the record to 64 KiB, with a `truncated` flag), class, approval decision, outcome (`ok`, `error`, `cancelled`, `denied`, `timeout`), diagnostic codes, duration, the cells changed and the undo step name. Files rotate at 64 MiB (`<date>.<n>.jsonl`) and are deleted after the retention period (user setting `mcp-audit-retention-days`, default 90). If the log cannot be written at startup the server SHALL refuse to start (`MCP-SAFETY-004`); a write failure later SHALL stop accepting `edit` and `run` calls (`MCP-SAFETY-004`) while `read` calls continue. Cells changed by MCP calls SHALL get the `HEFESTO_agent` property (capability `hefesto-mag-extensions`) with the client name, the session id and the time; the provider and model fields stay empty. The desktop activity panel reads the log and exports a range of it. See Q-AGENT-27.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/AGENT.md#Q-AGENT-27)

#### Scenario: Record of a paint
- **WHEN** client `c` 1.0 calls `paint` successfully on cell `inv`
- **THEN** the day's audit file SHALL gain one record with `"method":"tools/call"`, `"tool":"paint"`, `"outcome":"ok"`, `"cells_changed":["inv"]` and the client name and version

#### Scenario: Audit log not writable at start
- **GIVEN** a project whose `.hefesto/mcp/audit/` folder cannot be created or written
- **WHEN** a client starts `hefesto-cli mcp --project` on it
- **THEN** the process SHALL exit with status 2 and standard error SHALL name `MCP-SAFETY-004`

#### Scenario: Provenance on a saved cell
- **WHEN** client `c` paints into cell `t` and calls `save_cell` with `{"cell":"t","path":"t.mag","overwrite":true}`
- **THEN** the saved `t.mag` SHALL carry the `HEFESTO_agent` property naming client `c` and the session id, with empty provider and model fields

### Requirement: Confidential projects
A project is confidential when its project setting `confidential` is true, or when its PDK carries the user's `confidential` mark (Q-AGENT-5). The mark is per user, kept in the user settings layer under the key `pdk-confidential`: a JSON object mapping a PDK name to a boolean, at most 64 KiB; a record that is not such an object, or is larger, SHALL be treated as marking no PDK and SHALL give a warning naming the key. It is set by the command `pdk confidential <name> [on|off]` (without `on` or `off` it prints the mark), which is refused for origin `agent` like the other `pdk` subcommands that change state. The project's PDK SHALL be read from its settings (the technology entry) before the session starts, so the check happens before any project file is read by a tool. See Q-AGENT-63. For a confidential project the server SHALL start, headless or on the desktop, only when the user's opt-in for that project carries the acknowledgment that layout and PDK data become readable by the connected client and may leave the computer; without it the server SHALL refuse with `MCP-SAFETY-002`. The acknowledgment is per user and project and SHALL be cleared when the project's confidential state changes. See Q-AGENT-28.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/AGENT.md#Q-AGENT-28; docs/decisions/open-questions/AGENT.md#Q-AGENT-5; docs/decisions/open-questions/AGENT.md#Q-AGENT-63)

#### Scenario: Confidential without acknowledgment
- **GIVEN** a project with `confidential true` in its settings, enabled by the user without the acknowledgment
- **WHEN** a client starts `hefesto-cli mcp --project` on it
- **THEN** the process SHALL exit with status 2 and standard error SHALL name `MCP-SAFETY-002`

#### Scenario: Confidential with acknowledgment
- **GIVEN** a project with `confidential true` in its settings, enabled with `hefesto-cli mcp enable --project p --yes --acknowledge-confidential`
- **WHEN** a client starts `hefesto-cli mcp --project p` and sends `initialize`
- **THEN** the server SHALL answer `initialize` normally

#### Scenario: Project whose PDK the user marked confidential
- **GIVEN** a project without the setting `confidential` whose technology entry names PDK `sky130A`, and a user who ran `pdk confidential sky130A on`
- **WHEN** a client starts `hefesto-cli mcp --project p` on it while the opt-in lacks the acknowledgment
- **THEN** the process SHALL exit with status 2 and standard error SHALL name `MCP-SAFETY-002`
- **AND WHEN** the user enables the project again with `--acknowledge-confidential` and the client starts the server and sends `initialize`
- **THEN** the server SHALL answer `initialize` normally

#### Scenario: Malformed confidential mark record
- **GIVEN** the user settings key `pdk-confidential` holds a value that is not a JSON object of booleans (for example `[1,2]`), and the project's setting `confidential` is not true
- **WHEN** a client starts `hefesto-cli mcp --project p` on a project the user enabled without the acknowledgment
- **THEN** the project SHALL be treated as not confidential, the server SHALL start, and a warning naming `pdk-confidential` SHALL be logged

### Requirement: No network access and no model calls
The MCP server SHALL NOT open network connections, SHALL NOT listen on any network port, and SHALL NOT call any AI model or provider; it serves only its stdio transport or the Unix socket of requirement "Desktop endpoint". Tool results are computed by Hefesto's own commands. See Q-AGENT-8.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-25)

#### Scenario: Offline operation
- **GIVEN** a machine with no network interface other than loopback
- **WHEN** a client initializes the server, lists tools and runs `drc_check`
- **THEN** every call SHALL succeed and the process SHALL have opened no network socket

### Requirement: Image results
`view_image`, `plot_image` and `view3d_image` SHALL return one `image` content block with a base64 PNG and `mimeType` `image/png`, followed by a `text` block giving the pixel size and the region in µm:
- `view_image` renders through the view export of capability `hefesto-rendering` ("View export to SVG and PNG"), without a GPU, headless included: arguments cell, region (default: the cell's bounding box), layers (default: all visible), width in pixels (default 1,024; at most 4,096 per side, `MCP-LIMIT-007`).
- `plot_image` runs `plot pnm` (capability `plot-output`) and converts its PNM to PNG losslessly.
- `view3d_image` renders the 3D view offscreen when the session has a 3D renderer; otherwise it answers `isError` true with `MCP-TOOL-011`.

An optional `path` argument also writes the PNG there (the call is then `edit` class and passes requirement "Path sandboxing"). See Q-AGENT-26.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/AGENT.md#Q-AGENT-26)

#### Scenario: Headless view image
- **GIVEN** a headless server without a GPU and cell `inv`
- **WHEN** the client calls `view_image` with `{"cell":"inv","width":512}`
- **THEN** the result SHALL hold an `image` block whose PNG decodes to 512 pixels wide and equals the PNG the view export writes for the same cell, region and size

#### Scenario: No 3D renderer
- **GIVEN** a headless server whose session has no 3D renderer
- **WHEN** the client calls `view3d_image` with `{"cell":"inv"}`
- **THEN** the result SHALL have `isError` true with `MCP-TOOL-011`

### Requirement: Platform availability
The headless server SHALL be available on Linux and macOS; the desktop endpoint on Linux and macOS desktop sessions. Neither SHALL exist on iPadOS (capability `hefesto-security`, "No remote command server by default"). The tool registry SHALL be platform-independent core code, so the M11 in-app agent can use it on every platform.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-25; docs/decisions/open-questions/AGENT.md#Q-AGENT-9)

#### Scenario: iPadOS build
- **WHEN** the iPadOS build's menus and settings are inspected
- **THEN** there SHALL be no MCP Server item and no MCP endpoint setting

### Requirement: Plow tool
When the `plow` command is registered, the tool registry SHALL provide an `edit`-class tool `plow` with the arguments `rect` (a rectangle, requirement "Argument units and coordinates"), `direction` (`north`, `south`, `east`, `west`, `up`, `down`, `left`, `right`), optional `layers` (a layer list as `plow` accepts it, at most 256 bytes) and optional `mode` (`box`, the default, or `straighten`). Its equivalent script is `box values <rect>; plow <direction> [<layers>]` for `box` and `box values <rect>; straighten <direction>` for `straighten`, and its result follows requirement "Tool results equal script results"; `structuredContent` also gives the final box and `reduced` (true when the plow printed `Reduced plow size to stay within the boundary.`). The call is one undo step (requirement "Edits are named undo steps") and is cancellable like any edit call. `plow selection`, `plow boundary` and the jog and straightening settings are not exposed; the call uses the session's current settings. The tool is not listed on iPadOS, where plowing is not available (capability `hefesto-ipad-feature-scope`). See Q-LEGACY-64.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/LEGACY.md#Q-LEGACY-64)

#### Scenario: Plow parity
- **GIVEN** scmos and a cell with a metal1 wire (10,0)-(13,20) loaded for editing, in internal units of 1 µm per unit for the test technology
- **WHEN** the client calls `plow` with `{"rect":[5,0,20,20],"direction":"right"}` and, in a second session, the script `box values 5um 0um 20um 20um; plow right` runs on the same cell
- **THEN** the saved `.mag` files of both sessions SHALL be byte-identical except for `timestamp` and the `HEFESTO_agent` property

#### Scenario: Straighten mode
- **WHEN** the client calls `plow` with `"mode":"straighten"` and `"direction":"left"` over a jogged wire
- **THEN** the call runs `straighten left` on the box and is one undo step
