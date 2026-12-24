# Open questions: AGENT

### Q-AGENT-1: Routing engine for schematic-driven layout
- Kind: ambiguity
- Magic behavior: Magic's routers are a legacy channel router and a maze router, designed for digital nets and simple metal stacks.
- Evidence: capabilities router-channel, router-maze, router-maze-iroute. The agent's routing tools wrap only `router-maze`, `router-maze-iroute` and `wiring-tool` (capability `agent-schematic-driven-layout`), because the channel router is a legacy, desktop-only tool (capability `hefesto-ipad-feature-scope`, roadmap M12) and the agent must also work on iPadOS.
- Options:
  - extend the maze router with analog constraints (width per net, shielding, symmetric routing)
  - specify a new detailed router capability
  - let the agent draw routes with paint commands, checked by DRC
- Recommendation: start with a constraint-aware maze router plus agent-driven paint, and spec a dedicated analog router if the benchmark shows it is needed.
- Note (2026-11-26, M10 plot/route round 0): M10 provides the engine seam this question builds on (`router-maze` "Maze router engine interface", `router-maze-iroute` "Derived irouter style"; `openspec/changes/m10-plot-route/design.md` D23). Those requirements do not cite this entry, so it does not block M10's readiness check; it stays open for M11.
- Note (2026-12-18, M11 round 3): an in-app agent row (`agent-*` capabilities other than `agent-mcp-server`), not raised or cited by `openspec/changes/m11-agent-mcp-server` and never marked proposed; it stays open for the in-app agent change and is left to the user.

### Q-AGENT-2: Representation of PDK rules in the agent context
- Kind: ambiguity
- Options:
  - compile DRC styles into a compact rule table (width, spacing, enclosure, area per layer)
  - add PDK-specific design guidance documents as retrieval context
- Recommendation: compiled rule table always; guidance documents optional, per PDK.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m11-agent-mcp-server`)
- Resolution: compiled rule table always; guidance documents optional, per PDK. The table is generated from the loaded DRC style: one row per layer (and per contact) with minimum width, minimum spacing to itself, enclosure by and of each other layer, and minimum area, in microns as exact decimals, plus the rule's why-text; rules that are not one of those four kinds are listed with their kind, layers, value and why-text. It is the `tech_rules` tool and the `hefesto://tech/rules` resource of `agent-mcp-server`, shared with the in-app agent's grounding context (`agent-architecture` "Grounding context"). PDK guidance documents are an optional per-PDK resource added later; none is required.

### Q-AGENT-3: On-device models on iPad
- Kind: platform
- Question: Is an offline model on iPadOS capable enough for any agent task? Memory and Neural Engine constraints apply.
- Recommendation: support the offline provider for natural-language commands and explanations only, until the evaluation suite shows it is adequate for generation tasks.
- Note (2026-12-18, M11 round 3): an in-app agent row (`agent-*` capabilities other than `agent-mcp-server`), not raised or cited by `openspec/changes/m11-agent-mcp-server` and never marked proposed; it stays open for the in-app agent change and is left to the user.

### Q-AGENT-4: App Store and AI-feature policy
- Kind: platform
- Question: Do the App Store rules on generative AI features, user consent, data disclosure and the privacy nutrition label apply to the agent?
- Recommendation: legal review before the first iPadOS release with the agent.

### Q-AGENT-5: Export control and foundry NDAs
- Kind: ambiguity
- Question: Some PDKs and designs are NDA-restricted or export-controlled. Should Hefesto block cloud providers when a PDK is marked confidential?
- Recommendation: add a per-PDK flag `confidential` that restricts the agent to on-prem or offline providers.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m11-agent-mcp-server`)
- Resolution: a per-PDK flag `confidential` restricts the agent to on-prem or offline providers. A project is confidential when its PDK carries the flag (set by the user in the PDK manager, per user) or when its project setting `confidential` is true (a team can pin it in the project). For a confidential project the in-app agent offers only on-prem and offline providers (`agent-model-providers` "Disabled by default, per-project opt-in"), and the MCP server, which cannot know where its client sends data, starts only with the explicit acknowledgment of Q-AGENT-28.

### Q-AGENT-6: Default limits
- Kind: ambiguity
- Question: What are the default cost, time and iteration limits per task type?
- Recommendation: calibrate them from the benchmark suite.
- Note (2026-12-18, M11 round 3): an in-app agent row (`agent-*` capabilities other than `agent-mcp-server`), not raised or cited by `openspec/changes/m11-agent-mcp-server` and never marked proposed; it stays open for the in-app agent change and is left to the user.

## MCP server (`agent-mcp-server`, planned 2026-12-04)

Rows Q-AGENT-7 to Q-AGENT-31 were raised by `openspec/changes/m11-agent-mcp-server` for behaviour the specs leave undecided. Each was approved on 2026-12-04 with its recommended option under the user's standing rule of 2026-12-02 (follow the recommendation); input-limit rows are also pre-approved with the recommended value.

### Q-AGENT-7: Command form and lifecycle of the headless server
- Kind: ambiguity
- Finding: the user asked for a headless `hefesto mcp` over stdio. The headless tool is `hefesto-cli` (flag-based, `hefesto-architecture` "Headless command-line tool"); `hefesto` is the desktop app. Nothing says how the server is started, which project it serves, or how it ends.
- Options:
  1. A subcommand word: `hefesto-cli mcp --project <dir> [--allow <classes>] [--scratch] [--log-level <level>]`, one project and one editor session per process; the technology comes from the project. `hefesto-cli mcp enable|disable|status --project <dir> [--classes <list>]` manage the opt-in (Q-AGENT-11). `hefesto-cli mcp --attach [--project <dir>]` bridges stdio to a running desktop session (Q-AGENT-9). The server exits 0 when standard input reaches end of file (after the call in progress is cancelled as by `notifications/cancelled`), and on SIGTERM or SIGINT the same way; exit 2 when it refuses to start (not enabled, confidential without acknowledgment, audit log unwritable), with one line on standard error naming the reason and the command that fixes it; exit 1 for other startup errors. Unsaved changes are discarded at exit and the audit log records which cells were modified and not saved.
  2. A flag `hefesto-cli --mcp`.
  3. `hefesto mcp` on the desktop binary, starting without windows.
- Recommendation: (1). The CLI already owns headless sessions; a subcommand groups the server, its opt-in and the desktop bridge; MCP clients launch it with one command line.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Specified in `agent-mcp-server` "Headless stdio server".

### Q-AGENT-8: Protocol version and optional MCP features
- Kind: ambiguity
- Finding: MCP 2025-06-18 lets a server choose its capabilities and the versions it accepts; that version removed JSON-RPC batching.
- Options:
  1. Support exactly `2025-06-18`: answer `initialize` with it whatever version the client asks (the client disconnects if it cannot use it) and log the requested version; reject a JSON array (batch) with -32600; declare `tools` (`listChanged: true`), `resources` (`subscribe: true`, `listChanged: true`) and `logging`; no `prompts` and no `completions`; never send `sampling/createMessage`, `elicitation/create` or `roots/list` requests; give a short `instructions` text (units, tool classes, how to find cells). A later protocol version joins only with its conformance cases.
  2. Also accept `2025-03-26` with batching.
  3. Add prompts and completions now.
- Recommendation: (1). One version keeps the conformance suite exact; Hefesto makes no model calls, so sampling is excluded, and approval stays in Hefesto's own UI rather than elicitation.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Specified in `agent-mcp-server` "Protocol version and capabilities".

### Q-AGENT-9: Transport of the desktop endpoint
- Kind: platform
- Finding: the desktop endpoint attaches an agent to a running session. `hefesto-security` "No remote command server by default" requires explicit enabling, localhost only and an authentication token, and no such feature on iPadOS. Hefesto targets Linux, macOS and iPadOS only, so named pipes (Windows) do not apply.
- Options:
  1. A Unix domain socket in a per-user directory (`$XDG_RUNTIME_DIR/hefesto/mcp/` on Linux, falling back to `~/.cache/hefesto/mcp/`; `~/Library/Caches/hefesto/mcp/` on macOS), directory mode 0700, socket 0600, named `<pid>.sock`, with a 256-bit random token in `<pid>.json` (0600, also naming the project and the socket). The peer's user id is checked (`SO_PEERCRED` / `getpeereid`) and the first frame must carry the token. MCP clients connect through `hefesto-cli mcp --attach`, a stdio bridge that reads the token, so any stdio client works. No TCP and no HTTP. The endpoint exists only while the user has it enabled in the session; it is removed when disabled or at exit, and a stale `<pid>.json` whose process is gone is deleted at the next start.
  2. MCP Streamable HTTP on 127.0.0.1 with a bearer token.
  3. Both.
- Recommendation: (1). No port is opened at all, file permissions and the peer check confine it to the user, and the bridge reuses the stdio transport.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Specified in `agent-mcp-server` "Desktop endpoint".

### Q-AGENT-10: Several agents on one desktop session
- Kind: ambiguity
- Finding: the user's goal is to let other agents help; nothing says whether several clients may attach at once.
- Options:
  1. Up to 4 concurrent connections per session, each with its own client name, grant and audit identity; their tool calls run one at a time in arrival order on the session; a fifth connection is refused with `MCP-ENDPOINT-004`.
  2. One connection at a time.
  3. Unlimited.
- Recommendation: (1). A few agents can cooperate while edits stay serial and attributable.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Specified in `agent-mcp-server` "Desktop endpoint" and "Call ordering and concurrency".

### Q-AGENT-11: Where the per-project opt-in is stored
- Kind: ambiguity
- Finding: the server is disabled by default with a per-project opt-in (`agent-model-providers` "Disabled by default, per-project opt-in"). A project folder comes from others (a repository, an archive); an opt-in read from it would let a downloaded project enable itself.
- Options:
  1. The opt-in (enabled, granted classes, denied tools, "approve without asking", confidential acknowledgment) is stored in the user's settings keyed by the project's canonical path, never read from a project file; the project settings may only narrow it (`mcp-allowed-classes`, `mcp-disabled`), so a team can forbid it.
  2. A project setting.
  3. A global user setting for all projects.
- Recommendation: (1). Consent stays with the user, as Q-DIGITAL-22 does for flow runs, and teams can still restrict.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Specified in `agent-mcp-server` "Disabled by default, per-project opt-in".

### Q-AGENT-12: Tool classes and the default grant
- Kind: ambiguity
- Finding: the allowlist has read-only, edit and run classes; the specs do not say where saves and file exports go or what an opt-in grants by default.
- Options:
  1. `read` (queries and resources; no change to the session other than caches), `edit` (anything that changes the layout in memory, the edit cell, the box or the selection, undo and redo, and every tool that writes a file: save, exports), `run` (DRC, extraction, LVS, simulation, routing; they may write their own output files in the project's output folders). Enabling grants `read` only; `edit` and `run` are granted separately. `--allow` on the command line may only narrow the grant. A per-tool deny list in the opt-in removes single tools.
  2. A fourth `write` class for files.
  3. Grant everything on enable.
- Recommendation: (1). Three classes match the request; file writes are edits the user sees and can review in the audit log.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Specified in `agent-mcp-server` "Tool classes and allowlist".

### Q-AGENT-13: Shape of the tool set and where the registry lives
- Kind: ambiguity
- Finding: `agent-architecture` "Tools map to the command API" requires typed wrappers over commands and forbids other paths; the M11 in-app agent does not exist yet.
- Options:
  1. Typed tools only, each a wrapper over one or more command-API commands with a JSON Schema for its arguments and for its structured result; no tool evaluates Tcl or runs an arbitrary command name. The registry is transport-free (`hefesto/mcp/tools/`, no JSON-RPC types in its interface) so the in-app agent links it unchanged. A tool whose commands are not registered in the session (for example `place_block` before the digital flow lands) is not listed.
  2. Typed tools plus a generic `command` tool.
  3. A sandboxed Tcl `eval` tool.
- Recommendation: (1). A generic command or Tcl tool would bypass the class checks and the argument limits, which `agent-architecture` rules out.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Specified in `agent-mcp-server` "Tool registry shared with the layout agent" and "Tool catalogue"; `agent-architecture` "Tools map to the command API" amended.

### Q-AGENT-14: Origin of the commands a tool runs, and prompts
- Kind: ambiguity
- Finding: every command carries an origin (`cli`, `script`, `gui`, …) used by the command log and the file sandbox. Some commands prompt; Q-SCRIPT-48 makes an unanswerable confirmation count as yes in Magic's Tcl build, which is unsafe for an agent.
- Options:
  1. A new origin `agent`: logged as such in the command and session logs; commands see the sandboxed file system as `script` does; a command that would prompt does not prompt and the tool fails with `MCP-TOOL-007` naming the question, unless the tool has an explicit argument for it (for example `overwrite: true` on `save_cell`).
  2. Reuse origin `script`.
  3. Answer prompts with their defaults.
- Recommendation: (1). The logs show what an agent did, and no hidden confirmation is given on the user's behalf.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Specified in `agent-mcp-server` "Tool registry shared with the layout agent".

### Q-AGENT-15: Units of tool arguments and results
- Kind: ambiguity
- Finding: commands accept coordinates in the current units (`cmd-coordinates-and-units`); JSON numbers are binary doubles in most parsers.
- Options:
  1. Coordinates and lengths in arguments are microns: a JSON number read from its source text as an exact decimal (never through a double), or a string with a Magic unit suffix (`10i`, `2l`, `0.5um`, `3g`) converted by the command layer's rules; values that are not on the internal grid are refused with `MCP-ARG-002` (no silent rounding). Structured results give microns as exact decimal strings and internal units as integers.
  2. Internal units only.
  3. Lambda.
- Recommendation: (1). Agents reason in microns; exact decimals keep results reproducible.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Specified in `agent-mcp-server` "Argument units and coordinates".

### Q-AGENT-16: What "tool results equal script results" means
- Kind: ambiguity
- Finding: tool results must equal the results of the same operations run as Tcl scripts, but a tool returns MCP content while a script gets a Tcl string.
- Options:
  1. The first `text` content block of a tool result is, byte for byte, the Tcl result string of the tool's equivalent script (the result of its last command, or the concatenation the tool's catalogue entry states); `structuredContent` is the typed decoding of the same values per the tool's `outputSchema`, plus the diagnostics the commands emitted; the layout after the call equals the layout after the script (saved `.mag` files byte-equal except `timestamp`).
  2. Structured content only.
  3. Text only.
- Recommendation: (1). The text equality makes parity testable against the command API directly; structured content serves clients.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Specified in `agent-mcp-server` "Tool results equal script results".

### Q-AGENT-17: Error reporting
- Kind: ambiguity
- Finding: MCP separates protocol errors (JSON-RPC `error`) from tool execution errors (`isError: true`); Hefesto has structured diagnostic codes.
- Options:
  1. JSON-RPC errors for protocol faults: -32700 parse error, -32600 invalid request (also a batch array), -32601 unknown method, -32602 unknown tool or arguments that do not match the input schema, -32002 unknown resource, -32603 internal error; `error.data` carries `{"code": "<Hefesto code>"}`. Everything that happens while a tool runs (a command failure, a sandbox denial, an ungranted class, an approval denied or timed out, a limit) is a result with `isError: true`, its text naming the Hefesto code and message, and `structuredContent.diagnostics` listing every diagnostic (code, severity, message, location).
  2. JSON-RPC errors for everything.
- Recommendation: (1). It follows MCP 2025-06-18 and lets the model read and react to tool failures.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Specified in `agent-mcp-server` "Errors and diagnostic codes".

### Q-AGENT-18: Undo steps and saving
- Kind: ambiguity
- Finding: on the desktop every mutating call is one named undo step; the headless server has an undo log too, and the specs do not say when files are written.
- Options:
  1. In both transports each `edit`-class call is one undo step named `MCP <tool> (<client name>)`, made by merging the steps its commands closed; `undo` and `redo` tools (edit class) act on the session's log; no tool writes a file implicitly: cells are written only by `save_cell` (and exports by their tools); at exit the headless server discards unsaved changes (Q-AGENT-7).
  2. Autosave after every edit.
  3. No undo for agent edits.
- Recommendation: (1). An agent's work stays reversible and nothing reaches disk without an explicit call.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Specified in `agent-mcp-server` "Edits are named undo steps".

### Q-AGENT-19: Approval of edits on the desktop
- Kind: ambiguity
- Finding: on the desktop an edit-class call needs the user's approval unless the project grants it; the form is not specified.
- Options:
  1. A non-modal approval card above the canvas for each `edit` or `run` call: client name, tool, a one-line summary of the arguments (cell, layers, region in µm, counts), Allow once, Allow this tool for this connection, Deny; no answer within 120 s denies (`MCP-TOOL-006`); while a card is open further calls of that session wait in order. With "approve without asking" granted for the project, no card is shown; every call still appears in the MCP activity panel and the region it touched is highlighted briefly on the canvas. `read` calls never ask.
  2. A modal dialog per call.
  3. No approval; activity only.
- Recommendation: (1). It keeps a human in the loop, as MCP advises, without blocking the user's own work.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Specified in `agent-mcp-server` "Desktop approval and activity".

### Q-AGENT-20: The scratch-session option
- Kind: ambiguity
- Finding: `agent-architecture` "Scratch session isolation" puts agent work in a scratch session; for MCP it is an option. A structural diff needs `hefesto-collaboration-and-diff`, not built yet.
- Options:
  1. Headless `--scratch`: the session reads the project normally, but `save_cell` and exports write under `<project>/.hefesto/mcp/scratch/<session id>/`, never over project files. Desktop scratch: the connection gets its own editor session on the same technology with copies of the cells it edits; the user's cells, files and undo history are unchanged until the user chooses "Apply to my layout", which copies the changed cells in as one undo step (`agent-safety-and-approval` "Accept is a single undo step"); until the diff capability lands, the review lists the changed cells with their bounding boxes and opens each beside the original.
  2. Scratch only on the desktop.
  3. No scratch option.
- Recommendation: (1). The user can let an agent experiment freely and bring back only what they want.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Specified in `agent-mcp-server` "Scratch-session isolation".

### Q-AGENT-21: Cancellation and time limits
- Kind: ambiguity
- Finding: MCP cancellation is a notification; the specs do not say what happens to a half-done edit or how long a call may run.
- Options:
  1. `notifications/cancelled` for a running call sets the session's interrupt flag, so the command stops at its next check (the path of the Interrupt of `hefesto-scripting`); the edits the call made are undone (its merged step is reverted and not kept for redo) and no response is sent; a cancellation for an unknown or finished request is ignored; a queued call is removed. Time limits: `read` and `edit` calls 30 s, `run` calls 600 s; a tool's `timeout_s` argument may lower its limit, never raise it; at the limit the call is stopped the same way and answers `isError` with `MCP-LIMIT-005`.
  2. Keep the partial edits.
  3. No time limits.
- Recommendation: (1). A cancelled call leaves no trace, as `agent-architecture` "Cancel leaves no trace" asks of agent tasks.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Specified in `agent-mcp-server` "Cancellation, time limits and progress".

### Q-AGENT-22: Progress notifications
- Kind: ambiguity
- Finding: long jobs report progress; MCP sends `notifications/progress` only for requests that carry `_meta.progressToken`.
- Options:
  1. When the request has a progress token, send `notifications/progress` at most every 250 ms while the call runs, from the command's progress reports (DRC areas done, extraction cells, simulation time, routing passes), with `progress` strictly increasing, `total` when known and a short `message`; none after the response. Without a token, none.
  2. Progress as log messages.
- Recommendation: (1). It follows the MCP rules and reuses the existing progress reports.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Specified in `agent-mcp-server` "Cancellation, time limits and progress".

### Q-AGENT-23: Input limits of the MCP server
- Kind: resource limit
- Finding: every message and argument is untrusted input (`hefesto-security` "Untrusted input handling"); MCP requires servers to validate inputs and rate-limit tool calls. No limits are specified.
- Options:
  1. Fixed limits in both `magic-compat` modes; at a limit the message or call fails with the named code, nothing is changed, and the server keeps running: one message 4 MiB (a longer line is discarded up to its newline and answered with -32700 and `MCP-LIMIT-001`); JSON nesting depth 64; one string 1 MiB; one array 100,000 elements; members of one object 10,000; request ids up to 256 bytes; 64 requests queued or running per connection (`MCP-LIMIT-006`); 100 tool calls per second per connection, over a sliding 1 s window (`MCP-LIMIT-006`); rectangles per `paint` or `erase` call 10,000; labels per call 1,000; coordinates within the database's coordinate range (`MCP-ARG-003`); items per page of a listing or query 1,000 by default and 10,000 at most, continued with a cursor (`MCP-LIMIT-008`, a warning); text of one result 8 MiB (longer text is cut and ends with a resource link to the rest); image results 4,096 pixels per side and 16 MiB of PNG; an extracted netlist returned inline 1 MiB; audit log file 64 MiB before rotation; desktop connections 4 (Q-AGENT-10).
  2. Settings-configurable limits.
  3. No limits beyond the command layer's.
- Recommendation: (1), with the values above.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; input-limit rows are also pre-approved with the recommended value; planned by `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1) with the values above. Specified in `agent-mcp-server` "MCP input limits".

### Q-AGENT-24: File paths in tool arguments
- Kind: ambiguity
- Finding: tools that load, save or export take paths; MCP clients may announce `roots`.
- Options:
  1. Paths are relative to the project folder (absolute paths allowed when inside a granted root); every path goes through the project's script sandbox policy (`script::SandboxedFileSystem`: project folder writable, PDK store and install assets read-only, the session's temporary area), so the rules of Tcl scripts apply, links resolved; `file://` URIs are accepted only for paths the same check allows; client roots are never used to widen access.
  2. Client roots as the granted roots.
  3. Any path the user can read.
- Recommendation: (1). One sandbox for scripts and agents.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Specified in `agent-mcp-server` "Path sandboxing".

### Q-AGENT-25: Resources and their URIs
- Kind: ambiguity
- Finding: the server exposes the technology, layers, the cell list and DRC/LVS results as resources; no URIs are defined.
- Options:
  1. A `hefesto:` scheme: `hefesto://session` (project, technology, edit cell, units, limits), `hefesto://tech` (technology summary), `hefesto://tech/layers`, `hefesto://tech/rules` (Q-AGENT-2 table), `hefesto://cells` (paged), and the templates `hefesto://cell/{name}` (bounding box, ports, label count, children, properties), `hefesto://drc/{cell}` (last DRC results), `hefesto://lvs/{cell}` (last LVS report summary), `hefesto://diagnostics/{code}` (the code's text); all `application/json` except the code text (`text/plain`). Subscriptions send `notifications/resources/updated` when a subscribed cell or result changes (coalesced to one per URI per 500 ms); `notifications/resources/list_changed` when cells are created, deleted or renamed.
  2. `file://` URIs for cell files.
  3. No resources; tools only.
- Recommendation: (1). The data is the session's, not files; a scheme keeps URIs independent of the disk layout.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Specified in `agent-mcp-server` "Resources".

### Q-AGENT-26: Image results
- Kind: ambiguity
- Finding: plots, view images and 3D views are returned as MCP image content; sizes and renderers are not specified.
- Options:
  1. PNG only, base64 in an `image` content block: 2D views through the GPU-free view export of `hefesto-rendering` "View export to SVG and PNG" (default 1,024 pixels wide, at most 4,096 per side), `plot` through `plot-output`'s PNM path converted to PNG; 3D through the 3D view's offscreen render when a renderer is available in the session, else `isError` with `MCP-TOOL-011`; an optional `path` argument also writes the file (the call is then edit class). The text content gives the pixel size and the region in µm.
  2. SVG too.
  3. Files only, returned as resource links.
- Recommendation: (1). Every MCP client that shows images takes PNG; the 2D export works headless without a GPU.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Specified in `agent-mcp-server` "Image results".

### Q-AGENT-27: The audit log
- Kind: ambiguity
- Finding: `agent-safety-and-approval` "Provenance" keeps the task log with the project; for MCP the format, place and retention are open.
- Options:
  1. JSON Lines in `<project>/.hefesto/mcp/audit/<YYYY-MM-DD>.jsonl`, one record per message handled: UTC time, connection id, client name and version, transport, method, tool, arguments (each string cut at 4 KiB, the record at 64 KiB), class, approval decision, outcome, diagnostic codes, duration, cells changed, undo step name; rotated at 64 MiB; kept 90 days by default (user setting `mcp-audit-retention-days`); the server refuses to start if it cannot write it (`MCP-SAFETY-004`). The desktop activity panel reads it and exports a range. Cells changed by MCP edits get the `HEFESTO_agent` property with the client name, the session id and the time (provider and model left empty: the server cannot know them).
  2. Session log only.
  3. User data folder instead of the project.
- Recommendation: (1). It matches the provenance rules and needs no network.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Specified in `agent-mcp-server` "Audit log and provenance".

### Q-AGENT-28: Confidential projects and the MCP server
- Kind: ambiguity
- Finding: Q-AGENT-5 restricts the in-app agent to on-prem or offline providers for confidential PDKs. An MCP client sends what it reads to whatever model it uses; Hefesto cannot see or restrict that.
- Options:
  1. For a confidential project the server starts only when the user's opt-in carries an explicit acknowledgment ("layout and PDK data will be readable by the connected client and may leave this computer"), given in the desktop MCP sheet or with `hefesto-cli mcp enable --acknowledge-confidential`; without it the server refuses (`MCP-SAFETY-002`, exit 2). The acknowledgment is per user and project and is cleared when the project's confidential state changes.
  2. Never allowed for confidential projects.
  3. No check.
- Recommendation: (1). The user decides with the risk stated, and a team can still forbid MCP with `mcp-disabled`.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Specified in `agent-mcp-server` "Confidential projects".

### Q-AGENT-29: Logging and standard error
- Kind: ambiguity
- Finding: with stdio, standard output carries only MCP messages; MCP offers a `logging` capability.
- Options:
  1. Diagnostics emitted outside a tool result (startup, technology load, background DRC) go to the client as `notifications/message` at or above the level set by `logging/setLevel` (default `warning`; Hefesto error → `error`, warning → `warning`, info → `info`); standard error gets one line per startup refusal and, with `--log-level debug`, the session log; nothing else is written to standard output.
  2. Standard error only.
- Recommendation: (1).
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Specified in `agent-mcp-server` "Protocol version and capabilities".

### Q-AGENT-30: Reference client for the conformance cases
- Kind: ambiguity
- Finding: besides the hand-derived transcripts, an independent MCP implementation should drive the server; the MCP project publishes the Inspector (Node) and official SDKs.
- Options:
  1. The official Python SDK (`mcp` on PyPI, version pinned in `tools/golden/pins.toml` `[tools.mcp-python-sdk]`) as a scripted client in an `mcp-sdk` job of `golden-capture.yml`, run in CI only (scheduled, on demand, and on pull requests that change `src/core/**/mcp/**`); nothing is installed on developer machines and no SDK code enters Hefesto.
  2. The MCP Inspector CLI (Node).
  3. Both.
- Recommendation: (1). Python is already the CI tooling language; one reference implementation is enough to catch interoperability faults.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Specified in `openspec/changes/m11-agent-mcp-server/design.md` D16 (golden plan).

### Q-AGENT-31: Where the MCP controls live in the desktop app
- Kind: ambiguity
- Finding: the desktop needs an enable control, connection information, grants, approvals and activity; no board or menu place exists.
- Options:
  1. An `Agent` menu (created by this change; the M11 in-app agent adds its items later) with "MCP Server…", opening a sheet (enable for this project, granted classes, approve without asking, scratch mode, confidential acknowledgment, the `hefesto-cli mcp --attach` line to copy, connected clients with Disconnect); an "MCP Activity" side panel (calls with time, client, tool, class, outcome, approval; filter; export); the approval card of Q-AGENT-19; a status-bar chip with the endpoint state and the number of connected clients. Boards first in the forge design system (`docs/design/mockups/AgentMCP.dc.html`), reusing the `Agent-Review.dc.html` patterns.
  2. Settings window only.
- Recommendation: (1).
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Specified in `agent-mcp-server` "Desktop approval and activity"; boards in round 2.

## MCP server, rows raised in round 1 (2026-12-04)

Rows Q-AGENT-32 to Q-AGENT-55 were raised by the round-1 workstreams of `openspec/changes/m11-agent-mcp-server` for behaviour no earlier row covers (CORE 32 to 38, TOOLS 40 to 43, SAFETY-CLI 50 to 55, the integration 39 and 44 to 47; 48, 49, 56 and 57 are unused). Each was implemented with its recommended option and approved on 2026-12-04 under the user's standing rule of 2026-12-02 (follow the recommendation). They are listed in `docs/decisions/m11-agent-mcp-server-decision-table.md`. Rows Q-AGENT-58 to Q-AGENT-62 were raised by the round-1 review fixes and approved on 2026-12-05 under the same rule.

### Q-AGENT-32: Scope of the `tech` refusal
- Kind: ambiguity
- Finding: Design D12 refuses `tech` to agents, but `session_info` and `list_layers` run `tech name` and `tech layers`.
- Options:
  1. Refuse only the subcommands that change the technology: `load`, `revert`, `locked`, `unlocked`, including abbreviations.
  2. Refuse every `tech` and give those tools non-command implementations.
- Recommendation: (1).
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by round 1 of `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Implemented in `cmd::refused_for_agent` (`src/core/src/cmd/host_access.cpp`); unit test "commands that change the technology or the PDKs are refused to agents".

### Q-AGENT-33: Scope of the `pdk` refusal
- Kind: ambiguity
- Finding: Design D12 names `pdk install`, `remove` and `enable`; `uninstall`, `remove-library`, `pin`, `import`, `export`, `trust`, `untrust` and `updates` are side channels too.
- Options:
  1. Refuse every `pdk` subcommand except `root`, `list` and `info`.
  2. Refuse only the three named subcommands.
- Recommendation: (1).
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by round 1 of `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Implemented in `cmd::refused_for_agent`; the same unit test.

### Q-AGENT-34: Off-grid unit strings
- Kind: ambiguity
- Finding: Typed commands round a distance; Q-AGENT-15 refuses off-grid values. Unit strings could follow either rule.
- Options:
  1. Convert strings with `i`, `l`, `nm`, `um`, `mm` and `cm` exactly and refuse off-grid values with `MCP-ARG-002`; only `g` goes through `cmd::parse_distance`.
  2. Round unit strings as typed commands do.
- Recommendation: (1).
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by round 1 of `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Implemented in `src/core/src/mcp/tools/args/`; unit tests "Off-grid value refused" and the unit-string cases.

### Q-AGENT-35: Queue-full answer to `resources/*` requests
- Kind: ambiguity
- Finding: `tools/call` gets an `isError` result with `MCP-LIMIT-006` when the queue is full; a resource request has no tool result.
- Options:
  1. A JSON-RPC -32603 error with `data.code` `MCP-LIMIT-006`.
  2. -32600.
- Recommendation: (1).
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by round 1 of `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Implemented in `src/core/src/mcp/server/`; unit test of the queue limit.

### Q-AGENT-36: Framing leniency
- Kind: ambiguity
- Finding: Blank lines and an unterminated last line are not covered by the stdio framing rules.
- Options:
  1. Ignore blank or whitespace-only lines, and process an unterminated last line at end of input as a message.
  2. Answer -32700 to blank lines and drop an unterminated tail.
- Recommendation: (1).
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by round 1 of `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Implemented in `LineSplitter`; unit tests of the framing.

### Q-AGENT-37: Request ids written as non-integer numbers
- Kind: ambiguity
- Finding: MCP request ids are strings or integers; `1.0` or `1e0` are valid JSON numbers.
- Options:
  1. Refuse them with -32600 and `MCP-PROTO-002`.
  2. Accept integral decimals.
- Recommendation: (1).
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by round 1 of `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Implemented in `src/core/src/mcp/rpc/`; unit test of the id forms.

### Q-AGENT-38: Tcl initialization for result text
- Kind: ambiguity
- Finding: `tcl_result_text` converts Tcl objects; a test or tool may use it before any project interpreter exists.
- Options:
  1. `tcl_result_text` calls `Tcl_FindExecutable` once when no interpreter exists yet (idempotent).
  2. Require an interpreter first.
- Recommendation: (1).
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by round 1 of `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Implemented in `src/core/src/mcp/tools/`; the Tcl result text unit tests.

### Q-AGENT-39: `setting set` from an agent command
- Kind: ambiguity
- Finding: `setting set` changes project settings such as `magic-compat`; it was not on the side-channel list, so a future tool could change them for the user.
- Options:
  1. Refuse `setting set` to origin `agent` with `MCP-TOOL-008`; `setting` and `setting get` stay available.
  2. Leave it allowed.
- Recommendation: (1). Settings are the user's; Q-AGENT-11 already keeps the MCP settings out of agents' reach.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by round 1 of `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Implemented in `cmd::refused_for_agent`; unit test "Project settings cannot be changed by an agent command" (added at the round-1 integration).

### Q-AGENT-40: List forms for the DRC read tools
- Kind: ambiguity
- Finding: `drc count total` and `drc why` print their result and return an empty Tcl result, so a first text block equal to the D9 script would be empty.
- Options:
  1. `drc_count`, `drc_why` and `drc_check` use `drc list count total` and `drc listall why` as their equivalent scripts.
  2. Keep the D9 scripts and put the printed text only in `structuredContent.output`.
- Recommendation: (1).
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by round 1 of `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Implemented in `src/core/src/mcp/tools/read/` and `run/`; parity tests of `drc_count`, `drc_why`, `drc_check`; design D9 rows updated.

### Q-AGENT-41: Which cell an edit tool works on
- Kind: ambiguity
- Finding: Edit tools take a `cell` argument; it may differ from the edit cell.
- Options:
  1. The `cell` argument must name the edit cell; otherwise `MCP-TOOL-010` asks the agent to call `edit_cell` first.
  2. The tool loads `cell` itself, changing the edit cell as a side effect.
- Recommendation: (1).
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by round 1 of `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Implemented in `src/core/src/mcp/tools/edit/`; unit test of the edit-cell-only rule.

### Q-AGENT-42: `place_instance` placement
- Kind: ambiguity
- Finding: `box position` keeps the box in its previous root cell, so `getcell` failed with `DB-CMD-002` when the box was in another cell; Magic's `getcell` also places nothing without a box (MCP-MAGIC-04 and -08 captures).
- Options:
  1. Use `box values x y x y` in the edit cell's window as the equivalent script.
  2. Keep `box position` and fail.
- Recommendation: (1).
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by round 1 of `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Implemented in `src/core/src/mcp/tools/edit/`; parity test of `place_instance`; MCP-MAGIC-04 and -08; design D9 row updated.

### Q-AGENT-43: `save_cell` and provenance
- Kind: ambiguity
- Finding: The provenance hook marks changed cells with `HEFESTO_agent`; reporting the saved cell as changed would mark it modified again right after the save.
- Options:
  1. A save reports no changed cell.
  2. Report the saved cell.
- Recommendation: (1).
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by round 1 of `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Implemented in `src/core/src/mcp/tools/edit/`; unit tests of `save_cell`.

### Q-AGENT-50: A folder without `hefesto.project`
- Kind: ambiguity
- Finding: Magic users keep plain cell folders; the specs speak of projects.
- Options:
  1. Accept any existing folder: it is the sandbox's working directory and the opt-in is keyed by its canonical path.
  2. Require `hefesto.project` and exit 1 otherwise.
- Recommendation: (1).
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by round 1 of `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Implemented in `src/cli/mcp_command.cpp`; CLI regression test with a plain folder (no APP-PROJECT-002).

### Q-AGENT-51: Which settings layers may narrow the server
- Kind: ambiguity
- Finding: Settings are layered (built-in, user, project, session); Q-AGENT-11 says project settings may only narrow.
- Options:
  1. Every non-built-in layer narrows: `confidential` or `mcp-disabled` on in any layer wins, and `mcp-allowed-classes` is intersected across layers, so a session `--setting` cannot widen anything.
  2. Only the effective value counts.
- Recommendation: (1).
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by round 1 of `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Implemented in `compute_grant` in `src/core/src/mcp/safety/optin.cpp`; unit tests of the grant.

### Q-AGENT-52: Format of the `HEFESTO_agent` property
- Kind: ambiguity
- Finding: Q-AGENT-27 lists the fields but not their encoding in a `.mag` file.
- Options:
  1. `v1:client=<percent-encoded>;session=<id>;time=<UTC ms>;provider=;model=`, one word in the `.mag` file.
  2. A JSON value.
- Recommendation: (1).
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by round 1 of `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Implemented in `agent_provenance_hook` in `src/core/src/mcp/safety/`; CLI end-to-end scratch save test.

### Q-AGENT-53: A project file removed or moved in a scratch session
- Kind: ambiguity
- Finding: The headless scratch file system redirects writes; removals and moves are not covered.
- Options:
  1. The file stays on disk but is hidden from the session until the session writes that path again.
  2. It stays visible.
- Recommendation: (1). `save_cell` with `overwrite` needs it.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by round 1 of `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Implemented in `src/core/src/mcp/scratch/`; regression test of the redirecting file system.

### Q-AGENT-54: Standard output while serving
- Kind: ambiguity
- Finding: Startup files may print with Tcl `puts`; with stdio, standard output carries only MCP messages.
- Options:
  1. fd 1 goes to `/dev/null` (to standard error with `--log-level debug`) and Tcl `puts` from startup files goes to the debug stream.
  2. Send such output as `notifications/message`.
- Recommendation: (1), per Q-AGENT-29.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by round 1 of `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Implemented in `src/cli/mcp_stdio.cpp`; CTest "hefesto-cli: mcp writes only MCP lines to stdout".

### Q-AGENT-55: Clearing the confidential acknowledgment
- Kind: ambiguity
- Finding: Q-AGENT-28 clears the acknowledgment when the project's confidential state changes; the stored form is open.
- Options:
  1. Store it only while the project is confidential and clear it at start when the project is no longer confidential.
  2. Store a digest of the confidential state with it.
- Recommendation: (1).
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by round 1 of `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Implemented in `check_start` in `src/core/src/mcp/safety/optin.cpp`; unit tests of the start checks.

### Q-AGENT-44: Text of `cell_info` and `list_labels`
- Kind: ambiguity
- Finding: The round-1 tool printed the bbox and label rectangles in µm while the equivalent scripts (`select top cell; box values`, the port enumeration, `what -list`) print internal units, unique ports and `{text layer use}`; Q-AGENT-16 makes the text the script's result.
- Options:
  1. The text is what the equivalent script prints (bbox in internal units, one port name per index in index order, the label part of `what -list`); the µm rectangles stay in `structuredContent`.
  2. Print µm in the text and change the equivalent scripts to print µm.
- Recommendation: (1). It keeps Q-AGENT-16 literal and matches Magic's scripts.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by round 1 of `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Implemented in `src/core/src/mcp/tools/read/` (integration commit); unit test "list_labels and cell_info: script text, structured microns"; MCP-TOOL-03, -08.

### Q-AGENT-45: Kind column in `query_region` text
- Kind: ambiguity
- Finding: `query_region` returns paint, labels and instances; the golden oracle wrote paint records without a kind.
- Options:
  1. Every line starts with its kind (`paint`, `label`, `instance`), then the name and the rectangle in µm.
  2. A kind column only when more than one kind is asked for.
- Recommendation: (1). One line format whatever `include` says.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by round 1 of `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Implemented in `src/core/src/mcp/tools/read/region.cpp`; MCP-TOOL-07 oracle (`tools/golden/mcp_client/checks.py` `mag_records`).

### Q-AGENT-46: `drc_count` runs no check
- Kind: ambiguity
- Finding: `drc_count` is a `read` tool; `drc list count total` counts the errors found by the last check.
- Options:
  1. `drc_count` reports the count of the last check (`drc list count total`) and runs none; `drc_check` (class `run`) checks.
  2. `drc_count` runs `drc check; drc catchup` first.
- Recommendation: (1). Read tools change nothing, and a check can take long.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by round 1 of `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Implemented in `src/core/src/mcp/tools/read/read_tools.cpp`; MCP-TOOL-11 (after a `drc_check`).

### Q-AGENT-47: Default region of `drc_check`
- Kind: ambiguity
- Finding: `drc_check` without `region` checks the cell's bounding box (`select top cell` in its script). The error markers of a shape on the cell's edge can lie outside the bounding box (a 0.1 µm metal1 strip at the right edge gives a width marker 0.04 µm beyond it), so `drc list count total` counts them while `drc listall why` over the box does not list them.
- Options:
  1. Grow the default region by the DRC style's halo (the largest rule distance), in the tool and in its equivalent script, so every counted error is listed.
  2. Keep the bounding box and document that `region` must be given to see edge markers.
- Recommendation: (1). An agent fixing DRC errors needs every counted error listed.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by round 1 of `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1) in both settings; implemented in round 3: `drc_check` default region grown by the DRC style's halo; goldens MCP-TOOL-28..30, a new edge-marker case, MCP-MAGIC-06 recaptured. Scenario "Default region lists edge markers" in "Tool catalogue" (both spec copies). (Round 1 left it unimplemented because the default region changes the equivalent scripts of MCP-TOOL-28..30 and the MCP-MAGIC-06 capture.)

### Q-AGENT-58: Per-PDK `confidential` mark not available yet
- Kind: ambiguity
- Finding: Q-AGENT-5 and the spec make a project confidential when its PDK carries the user's `confidential` flag, but the PDK manager keeps no per-user mark and a headless project names no PDK before its session runs its startup scripts.
- Options:
  1. Defer the per-PDK mark (task 9.6): until the PDK manager keeps it, only the project setting `confidential` makes a project confidential; the spec says so.
  2. Add a user setting listing confidential PDK names now and match it against the technology the startup loads, refusing after the session started.
- Recommendation: (1). The match in (2) happens after project files were already read, and the PDK manager is the place the M11 providers work will add the mark.
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by the round-1 review fixes of `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). Spec "Confidential projects" amended in both copies (deferral sentence); tasks.md 9.2 corrected and 9.6 added. Personal check: the user should confirm that confidential PDK data is acceptable to protect with the project setting only until round 2. Superseded in round 2 by Q-AGENT-63, which fixes where the mark is stored and how the project's PDK is found (task 9.6).

### Q-AGENT-59: `save_cell` to another file name renames the cell
- Kind: ambiguity
- Finding: Magic's `save <name>` renames the cell to the file's name (`CmdSubrs.c:764`). With Q-AGENT-43 (a save reports no changed cell) the rename is invisible to the client and to a later `list_changed`.
- Options:
  1. Keep the rename (the command's own behaviour, Q-AGENT-16 parity) and send `notifications/resources/list_changed` for it with the round-2 subscriptions (task 8.4).
  2. Refuse `save_cell` with a path whose name differs from the cell's.
- Recommendation: (1). Parity with the equivalent script; the notification belongs to the subscription work.
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by the round-1 review fixes of `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). No code change in round 1; round 2 task 8.4 sends `list_changed` on the rename.

### Q-AGENT-60: Results over the 8 MiB text limit
- Kind: ambiguity
- Finding: Q-AGENT-23 limits the text of one result to 8 MiB and says longer text is cut and ends with a resource link to the rest; it does not say what happens to structured content of the same size, or which tools are paged.
- Options:
  1. The registry cuts the text blocks at a UTF-8 boundary, leaves out structured content whose JSON text is longer than the limit (no output schema requires a member), adds an `MCP-LIMIT-008` warning per cut and ends with a link to the resource holding the whole result when the tool names one (`hefesto://drc/<cell>` for the DRC tools); `drc_why` is paged by why-text group as `drc_check` is.
  2. Answer an over-limit result as an error with `MCP-LIMIT-008`.
- Recommendation: (1). The client keeps the part that fits and is told how to get the rest.
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by the round-1 review fixes of `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). `tools::cap_result` in `src/core/src/mcp/tools/tool_result.cpp`, applied in `Registry::call`; `drc_why` paged (`support::why_page`); unit tests "Result text over the limit", "drc_why pages the why groups as drc_check does".

### Q-AGENT-61: Cancelling `undo` and `redo`
- Kind: ambiguity
- Finding: A call is rolled back by merging the steps made since it began and undoing them; `undo` and `redo` move the log position instead, so a stopped `undo` call could not be rolled back.
- Options:
  1. `undo` and `redo` commit before they run: once started they are not cancellable and are answered normally.
  2. Remember the log position and undo or redo back to it on a stop.
- Recommendation: (1). Undo and redo are fast; (2) adds a second rollback path for no practical gain.
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by the round-1 review fixes of `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). `undo_redo` in `src/core/src/mcp/tools/edit/edit_tools.cpp`; unit test "undo and redo are not cancellable once started".

### Q-AGENT-62: A cancellation that arrives after the call committed
- Kind: ambiguity
- Finding: Q-AGENT-21 rolls back a cancelled call and sends no response. A cancel can arrive after the edits were merged into the call's undo step but before the response was written.
- Options:
  1. The call is finished once committed: the cancel is ignored, the result is sent, and the interrupt flag it might have raised is lowered before the next call (MCP 2025-06-18 lets the receiver ignore a cancel for a request already processed).
  2. Roll back committed calls too.
- Recommendation: (1). A committed result is consistent with the layout; rolling back after the commit would race with the response.
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by the round-1 review fixes of `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). `CancelSignal::commit` (`call_control`), `CallContext::commit`, `run_with_undo_step`, `save_cell`; `CallQueue::run_job` lowers the flag; unit tests "Cancellation after the call committed", "A late cancel does not interrupt the next command", "Cancelled save_cell keeps the old file".

### Q-AGENT-63: Where the per-PDK `confidential` mark lives and how a project's PDK is found
- Kind: ambiguity
- Finding: Q-AGENT-5 and the spec "Confidential projects" make a project confidential when its PDK carries the user's `confidential` mark; Q-AGENT-58 deferred the mark because the PDK manager keeps no per-user mark and a headless project names its PDK only once its startup scripts run. Task 9.6 (round 2) needs a store and a way to find the project's PDK before the session starts.
- Options:
  1. A per-user mark in the USER settings layer, key `pdk-confidential` (JSON map PDK name to boolean, 64 KiB cap; a malformed or oversized record is treated as unmarked, with a warning naming the key), set by `pdk confidential <name> [on|off]` (refused for origin `agent` by the existing `pdk` refusal list); the project's PDK read from its settings (technology entry) before the session starts; `is_confidential` true when the project setting or the mark is on.
  2. A flag file inside each installed PDK folder.
  3. Keep deferring (project setting only).
- Recommendation: (1). The mark stays the user's (never read from a downloaded PDK or project, like the opt-in of Q-AGENT-11), the check runs before any project file is read, and the 64 KiB cap follows the standing rule for crafted-input limits.
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by the round-2 plan of `openspec/changes/m11-agent-mcp-server`, task 9.6)
- Resolution: option (1). Spec "Confidential projects" amended in both copies (scenarios "Project whose PDK the user marked confidential", "Malformed confidential mark record"); design D12 updated; implemented by round 2 ENDPOINT, task 9.6. Magic has no MCP server, so no per-mode regression test applies.

### Q-AGENT-64: How the D20 paint-throughput row is measured under the call limits
- Kind: ambiguity
- Finding: Design D20 asks for 10,000 sequential `paint` calls over a pipelined stdio client at 2,000 calls per second or more, but Q-AGENT-23 limits a connection to 64 queued or running requests and to 100 tool calls per sliding 1 s window (`MCP-LIMIT-006`), so no client can reach 2,000 calls per second of wall time, and a client that pipelines all 10,000 calls is refused after the 64th.
- Options:
  1. Measure the service rate within the limits: the bench pipelines bursts of at most 64 calls, paces them to at most 100 calls per window, and gates calls ÷ the summed burst times (first send to last response of each burst) at 2,000 per second; the paced wall time is recorded as information. The same pacing applies to the 10,000 `set_box` calls of the overhead row.
  2. Add a bench-only switch that lifts the limits in `hefesto-cli mcp`.
  3. Lower the D20 target to the rate limit (100 calls per second).
- Recommendation: (1). It measures what the target is about (how fast the server serves calls) without a switch that weakens a crafted-input limit, and keeps the limits of Q-AGENT-23 as they are.
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by the round-2 DOCS workstream of `openspec/changes/m11-agent-mcp-server`, task 19.1)
- Resolution: option (1). `bench/mcp/mcp_bench.py` (`Pacer`, `paint_calls`, `set_box_overhead`), gate in `bench/mcp/gates.json`; design D20 notes the method. No product behaviour changes, so no spec scenario or per-mode test applies.

### Q-AGENT-65: What the `Agent` menu items do while the MCP server is off
- Kind: ambiguity
- Finding: The `Agent` menu (hook H4) registers `hefesto::mcp_server` and `hefesto::mcp_activity` before the main window wires the endpoint; the spec names the items but not what they do while the endpoint is off or not yet wired.
- Options:
  1. The items stay enabled; they open the MCP Server sheet (or the activity panel) and answer the endpoint's state ("MCP server: off"); nothing else happens until the user enables the server in the sheet. Until the window sets its actions, the commands answer the state and open nothing (inert but safe).
  2. Disable the items while the server is off.
- Recommendation: (1). The sheet is where the user enables the server, so it must open while the server is off; a logged command that only reports the state is safe.
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by the round-2 SHELL workstream of `openspec/changes/m11-agent-mcp-server`, task 17.2; recorded at the round-2 integration)
- Resolution: option (1). `mcp_agent_menu.cpp` (`register_agent_commands`, `set_agent_actions`, `endpoint_state_text`); scenario "Agent menu while the server is off" in "Desktop approval and activity"; test `tests/unit/mcp/shell/mcp_agent_menu_test.cpp`. Magic has no MCP server, so no per-mode regression test applies.

### Q-AGENT-66: A real-time backstop for the approval wait
- Kind: ambiguity
- Finding: The approval card's 120 s timeout (Q-AGENT-19) runs on an injectable clock so tests can drive it; if the UI clock stalls (a hung frame loop), a server thread waiting for the card would wait forever.
- Options:
  1. The server-thread wait also ends on a real-time backstop (the timeout plus 5 s of steady-clock time) with `MCP-TOOL-006`, whatever the injectable clock says.
  2. Trust the injectable clock alone.
- Recommendation: (1). A stalled UI must not hold an agent call forever; the backstop only fires after the normal timeout would have.
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by the round-2 SHELL workstream, task 17.3; recorded at the round-2 integration)
- Resolution: option (1). `McpConnectionApprover` (`mcp_desktop_approver.cpp`, `kBackstopSlack`); scenario "Stalled interface clock" in "Desktop approval and activity"; test `tests/unit/mcp/shell/mcp_approval_test.cpp`. Same in both `magic-compat` settings (Magic has no MCP server).

### Q-AGENT-67: Duration and size of the canvas highlight of touched regions
- Kind: ambiguity
- Finding: The spec highlights the region an edit touched for 2 s but does not say what happens when one call touches many regions (a 10,000-rectangle `paint`).
- Options:
  1. 2 s; above 256 regions the highlight collapses to their one bounding box.
  2. Draw every region.
- Recommendation: (1). Bounded drawing cost per frame; the bounding box still shows where the agent worked.
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by the round-2 SHELL workstream, task 17.3; recorded at the round-2 integration)
- Resolution: option (1). `McpHighlight`, `kMaxHighlightRegions` = 256 (`mcp_highlight.hpp`); scenario "Highlight of a large edit" in "Desktop approval and activity"; test `tests/unit/mcp/shell/mcp_highlight_test.cpp`. Same in both settings.

### Q-AGENT-68: Limits on reading the audit files for the MCP Activity panel
- Kind: crafted-input limit
- Finding: The MCP Activity panel reads the project's audit JSONL files, which a downloaded project may carry in any size or shape.
- Options:
  1. Read at most the newest 100 files, 64 MiB per file, lines up to 64 KiB + 1 KiB; malformed, too deep or over-long lines are skipped and counted; only the newest 10,000 records are kept (`McpActivityLimits`).
  2. No limits.
- Recommendation: (1), the recommended values.
- Status: approved 2026-12-05 (user's standing rule for new crafted-input resource limits in both modes, recommended value; raised by the round-2 SHELL workstream, task 17.4; recorded at the round-2 integration)
- Resolution: option (1) in both `magic-compat` settings. `load_activity`, `McpActivityLimits` (`mcp_activity_model.hpp`); rows in the "MCP input limits" table and scenario "Crafted audit file"; test `tests/unit/mcp/shell/mcp_activity_test.cpp`.

### Q-AGENT-69: Subscriptions per connection
- Kind: crafted-input limit
- Finding: `resources/subscribe` (task 8.4) keeps a set of URIs per connection; a client could subscribe without bound.
- Options:
  1. At most 1,000 subscribed URIs per connection; one more answers -32602 with `MCP-RES-002`.
  2. No limit.
- Recommendation: (1), the recommended value.
- Status: approved 2026-12-05 (user's standing rule for new crafted-input resource limits in both modes, recommended value; raised by the round-2 RUN-RES workstream, task 8.4; recorded at the round-2 integration)
- Resolution: option (1) in both settings. `mcp::server::kMaxSubscriptions` (`subscriptions.hpp`); row in the "MCP input limits" table, scenario "Too many subscriptions" in "Resources"; tests `tests/unit/mcp/server/subscriptions_test.cpp`.

### Q-AGENT-70: Which resources cannot be subscribed
- Kind: ambiguity
- Finding: `hefesto://diagnostics/{code}` never changes during a session, and a paged `hefesto://cells` URI (with `cursor` or `limit`) names a page, not a resource whose change can be reported.
- Options:
  1. Both are refused with -32602 `MCP-RES-002`; `hefesto://cells` without paging arguments can be subscribed.
  2. Accept them and never notify.
- Recommendation: (1). A subscription that can never fire misleads the client.
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by the round-2 RUN-RES workstream, task 8.4; recorded at the round-2 integration)
- Resolution: option (1) in both settings. `server_methods.cpp` (subscribe); scenario "Subscription that cannot fire" in "Resources"; tests `tests/unit/mcp/server/subscriptions_test.cpp`.

### Q-AGENT-71: Size of the CSV `simulate` returns inline
- Kind: crafted-input limit
- Finding: `simulate` (task 13.2) exports the vectors as CSV, which can be very large; the spec bounds `extract`'s inline netlist (1 MiB) but not the simulation output.
- Options:
  1. As `extract`: inline up to 1 MiB with an `MCP-LIMIT-008` warning, the rest by resource link.
  2. Always inline up to the 8 MiB text limit.
- Recommendation: (1), the recommended value, consistent with `extract`.
- Status: approved 2026-12-05 (user's standing rule for new crafted-input resource limits in both modes, recommended value; raised by the round-2 RUN-RES workstream, task 13.2; recorded at the round-2 integration)
- Resolution: option (1) in both settings. `mcp/tools/run/sim_tool.cpp`; row in the "MCP input limits" table; golden MCP-RUN-06 and `tests/unit/mcp/tools/run` tests.

### Q-AGENT-72: How the `view_image` D20 rows are measured
- Kind: bench method
- Finding: `view-image-inv` measured 50.7 ms against the 50 ms target of design D20 once on the runner and passed on rerun; the median of 5 calls includes first-call costs, so one slow call moves the gated value.
- Options:
  1. 3 discarded warm-up calls, then gate on the median of 15 timed calls; max and p90 recorded as information; target unchanged.
  2. Keep the median of 5 and rerun the job on failure.
- Recommendation: (1). The row is about the steady per-call cost; a larger sample after warm-up makes the gate stable without loosening the target, and a rerun policy hides real regressions.
- Status: approved 2026-12-15 (user's decision of 2026-12-15: approve every proposed row with its recommended option; raised by the round-3 plan of `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). `bench/mcp/mcp_bench.py` (`view_image` rows `view-image-inv`, `view-image-1m`) and `bench/mcp/tests`; implemented by round 3 PERF (task 19.2). No product behaviour changes, so no spec requirement or per-mode test applies (design D20 method, like Q-AGENT-64).

### Q-AGENT-73: How the `drc_check` callgrind D20 row is measured
- Kind: bench method
- Finding: Design D20 gates `drc_check` on the all-cells block at "callgrind instructions <= the `drc check; drc catchup` script + 1 %" but does not say what is counted: the whole process (including the MCP framing, JSON and registry overhead) or only the DRC functions; the tool's equivalent script is now the Q-AGENT-40/-47 form, not `drc check; drc catchup`.
- Options:
  1. Whole-process callgrind instructions of `hefesto-cli mcp` (initialize, open the all-cells block, `drc_check` without `region`, exit) against `hefesto-cli` running the tool's equivalent script (load; the Q-AGENT-40/-47 script) on the same GCC 14 Release build; gate ratio <= 1.01 on the runner.
  2. Count only the DRC functions with `--toggle-collect`.
- Recommendation: (1). It includes the MCP overhead the row is meant to bound; counting only the DRC functions would measure the same code twice.
- Status: approved 2026-12-15 (user's decision of 2026-12-15: approve every proposed row with its recommended option; raised by the round-3 plan of `openspec/changes/m11-agent-mcp-server`)
- Resolution: option (1). `bench/mcp` (callgrind `drc_check` row, gate in `bench/mcp/gates.json`); implemented by round 3 PERF (task 19.2). No product behaviour changes, so no spec requirement or per-mode test applies (design D20 method).

### Q-AGENT-74: User input while a desktop approval card waits
- Kind: ambiguity
- Finding: Design D7 and the spec run agent calls "between user commands, never while a user command runs". While an approval card waits, the UI thread pumps frames from inside the agent's call so the card can be answered; the spec does not say whether the user's other input (clicks on the layout, the command bar, key macros) is taken in those frames.
- Options:
  1. Block the layout's input while the card waits, as for a running script's Interrupt card (`ScriptInputBlock`): only the card's buttons work, and a command the user starts answers `SCRIPT-TCL-004`; drawing continues.
  2. Take input and queue the user's commands until the agent's call ends.
- Recommendation: (1). It keeps D7 and D14 ("one call, one step", no user command inside an agent call) with the mechanism the Interrupt card already uses; a queue of user commands would run them later against a layout the user did not see.
- Status: approved 2026-12-15 (user's decision of 2026-12-15: approve every proposed row with its recommended option; raised by the round-3 SHELL workstream of `openspec/changes/m11-agent-mcp-server`, task 17.3; recorded at the round-3 integration)
- Resolution: option (1) in both `magic-compat` settings (Magic has no MCP server). `McpWindowWiring::pump_or_wait` (`src/shell/desktop/src/mcp_window_wiring.cpp`) holds a `ScriptInputBlock` around each pumped frame; scenario "User input while a card waits" in "Desktop approval and activity"; test "User input while a card waits starts no command" in `tests/unit/mcp/shell/mcp_window_wiring_test.cpp`.

### Q-AGENT-75: How many queued agent calls the desktop runs per frame
- Kind: ambiguity
- Finding: The desktop command loop drains queued agent calls once per frame between user commands; the spec says calls "SHALL NOT block the drawing of frames" but not how many queued calls one frame may run.
- Options:
  1. Run calls for at most 4 ms per frame (at least one call), then leave the rest for the next frame.
  2. One call per frame.
  3. Every queued call in one frame.
- Recommendation: (1). A 4 ms slice keeps the 60 fps frame time of design D20 under a burst of small calls without slowing a burst down to one call per frame.
- Status: approved 2026-12-15 (user's decision of 2026-12-15: approve every proposed row with its recommended option; raised by the round-3 SHELL workstream of `openspec/changes/m11-agent-mcp-server`, task 17.2; recorded at the round-3 integration)
- Resolution: option (1) in both `magic-compat` settings. `kDrainSlice` and `McpWindowWiring::drain` (`src/shell/desktop/include/hefesto/shell/mcp_window_wiring.hpp`, `mcp_window_wiring.cpp`); scenario "A burst of calls keeps the frame" in "Call ordering and concurrency"; test "A burst of calls keeps the frame: the slice spreads them over frames" in `tests/unit/mcp/shell/mcp_window_wiring_test.cpp`.

### Q-AGENT-76: Window form of the MCP Server sheet, the Activity panel and the scratch side-by-side
- Kind: conformance gap
- Finding: The boards in `docs/design/mockups/AgentMCP.dc.html` show the MCP Server settings as a sheet, the MCP Activity as a docked panel and the scratch review as two canvases side by side. The Raven screens of round 3 open the sheet and the activity as utility windows, and the scratch review lists each changed cell with the titles and bounding boxes of the agent's copy and the original, not two canvases.
- Options:
  1. Accept as a documented gap of this milestone (recorded in `docs/design/m11-mcp-ui-conformance.md`); the docked panel and the two-canvas review follow when the shell has docked panels and a second canvas.
  2. Require the docked and two-canvas versions before the M11 exit.
- Recommendation: (1). Every control of the boards is present and works; only the window form differs, and the scratch requirement already allows the bounding-box review "until structural diffs exist".
- Status: approved 2026-12-15 (user's decision of 2026-12-15: approve every proposed row with its recommended option; raised by the round-3 SHELL workstream of `openspec/changes/m11-agent-mcp-server`, tasks 17.2 and 17.4; recorded at the round-3 integration)
- Resolution: option (1). The gaps are listed in `docs/design/m11-mcp-ui-conformance.md`; no product behaviour depends on the window form, so no scenario or per-mode test applies.

### Q-AGENT-77: How the `drc-check-callgrind` script sets the tool's box
- Kind: bench method
- Finding: Q-AGENT-73 compares `drc_check` with "the tool's equivalent script"; the tool sets its box from the cell's bounding box grown by the halo (Q-AGENT-47), while a script would usually write `select top cell; box grow c <halo>i`, which also builds a selection the tool never makes.
- Options:
  1. Read the grown box once in an uncounted run, then give the counted script `box values <grown box>`, exactly the box the tool sets.
  2. Count `select top cell; box grow c <halo>i` in the script.
- Recommendation: (1). The counted script then does exactly the tool's work, so the 1 % ratio bounds the MCP overhead and not a selection the tool does not make.
- Status: approved 2026-12-15 (user's decision of 2026-12-15: approve every proposed row with its recommended option; raised by the round-3 PERF workstream of `openspec/changes/m11-agent-mcp-server`, task 19.2; recorded at the round-3 integration)
- Resolution: option (1). `bench/mcp/callgrind_drc.py` (`BBOX_SCRIPT` grows the box by `SKY130_DRC_HALO`, `equivalent_script`) and `bench/mcp/tests`. No product behaviour changes, so no spec requirement or per-mode test applies (design D20 method, like Q-AGENT-72 and -73).

### Q-AGENT-78: Call-rate limit of the server the desktop D20 probe starts
- Kind: bench method
- Finding: `hefesto-bench-mcp-desktop` sends 100 read calls per second and keeps at most 100 in any 1,002 ms by its own send times; the server counts tool calls by arrival (`Limits::max_calls_per_window` = 100 per 1,000 ms, `MCP-LIMIT-006`). A delay of more than 2 ms on one call puts 101 calls in a server window, and the `desktop-frame-time` row failed with a refused read (perf.yml runs 51157902124, 51437648139; 2 of 2 local macOS runs).
- Options:
  1. Raise the limit of the server the probe starts to 120 calls per second (a non-user endpoint option); keep the workload and the users' limit of 100.
  2. Widen the probe's pacing margin (changes the workload's pacing).
- Recommendation: (1). The row measures frame time under 100 reads per second, not the rate limiter; the limiter keeps its own tests.
- Status: approved 2026-12-23 by the user (raise the bench server's call-rate limit; workload unchanged)
- Resolution: option (1). `McpEndpointOptions::max_calls_per_window` (0: the default 100; no setting or flag exposes it), set to 120 by `bench/mcp/desktop/main.cpp`; tested in `tests/unit/mcp/endpoint/endpoint_test.cpp` ("The endpoint's call-rate limit"). No product behaviour changes, so no spec requirement applies.
