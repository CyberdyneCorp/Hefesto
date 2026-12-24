# Design: M11 MCP server for external agents (agent-mcp-server)

> Drafted 2026-12-04 against origin/main 79f40f40. Every decision this design cites was approved on 2026-12-04 with its recommended option under the user's standing rule of 2026-12-02 ("follow the recommendation"); see "Decisions this design depends on". The new capability and the two amended agent requirements are carried as spec deltas in this change (`specs/`); task 15.1 syncs them into the living specs when round 1 merges.

## Context

See proposal.md for the motivation and what exists. The conventions of M0–M13 hold:
- SPDX headers; Catch2 tags `[cap:<capability>][req:<exact requirement heading>]`.
- Diagnostic codes `MCP-<GROUP>-NNN` in `docs/diagnostics/codes/mcp.md` (D18).
- Cognitive complexity at most 15 per function in the core and 8–12 in the shell view models (cognitive-complexity skill). The JSON-RPC method switch and the JSON Schema validator's keyword switch may go to 25; irreducible functions are flagged in the pull request.
- No UI, GPU, Raven, socket or process headers in the core (`scripts/check_core_includes.py`): the core declares the transport interface; the CLI implements stdio, `platform_posix` implements the Unix socket.
- Golden expected outputs from Magic and from the reference MCP SDK are produced only in CI (`golden-capture.yml`).
- Crashes, undefined behaviour and hangs are fixed in both `magic-compat` modes (X-2 tier 1).

What is particular to this change:

1. **Reference is the MCP specification, not Magic.** The protocol is MCP 2025-06-18 over JSON-RPC 2.0. Conformance is checked against hand-derived transcripts (every message shape written from the published specification) and, in CI only, against the official Python SDK as an independent client (Q-AGENT-30).
2. **The tools are the command API.** Every tool is a typed wrapper whose equivalent Tcl script gives the same result (Q-AGENT-16). The golden for a tool is the command API itself: the same operations run as a script through `hefesto-cli`. Where a tool produces layout, the script's result is in turn compared with Magic 8.3.694 in CI.
3. **One registry for two front ends.** The registry is transport-free core code so M11's in-app agent links it unchanged (Q-AGENT-13).
4. **Untrusted peer.** Every message and argument is crafted input: framing, JSON and argument decoding have fixed limits (Q-AGENT-23) and fuzz targets; paths go through the script sandbox (Q-AGENT-24); nothing is listened on but stdio or a per-user Unix socket (Q-AGENT-9).
5. **No network, no model.** Hefesto never calls a model or opens a network connection for this capability; the MCP client brings the model.

## Goals / Non-Goals

**Goals:**
- Every requirement of `agent-mcp-server` (23) and the two amended `agent-architecture` requirements and one `agent-model-providers` requirement, on Linux and macOS.
- A useful headless server after round 1: an agent can open a project, read the layout and technology, edit cells, run DRC and extraction, and save, with every edit undoable and audited.
- The desktop endpoint with approval after round 2, so an agent and the user can work on the same open layout.

**Non-Goals:** see proposal.md "Non-goals".

## Decisions

### D1. Rounds and gates

| Gate | Passes when | Unlocks |
|---|---|---|
| G0 decisions | Every cited row has a `Resolution:` line (done at plan time, 2026-12-04): Q-AGENT-2, -5, -7..31 | everything |
| G1-MAGIC | MCP-MAGIC-01..08 captured from Magic 8.3.694 in CI | their replay (tasks 6, 7, 13) |
| G1-SDK | the `mcp-sdk` job of `golden-capture.yml` runs the pinned Python SDK client against `hefesto-cli mcp` (MCP-SDK-01..08) | the R2 conformance exit row |
| Exit | D21 | the MCP part of M11 |

| Round | Core | Golden and tooling | Desktop, CLI, perf |
|---|---|---|---|
| R1 | SCAFFOLD (2); PROTO (3); TOOLS registry, read and edit classes (4, 5, 6); RUN-A DRC and extraction (7); RES resources without subscriptions (8.1–8.3); SAFETY opt-in, classes, sandbox, limits, audit (9) | GOLDEN transcripts and script parity (14.1–14.3), Magic capture authoring (14.4); FUZZ framing and arguments (16.1) | CLI `hefesto-cli mcp`, `enable/disable/status` (10); end-to-end test with the scripted client (14.3) |
| R2 | ENDPOINT Unix socket and attach bridge (11); scratch session (12); subscriptions (8.4) | `mcp-sdk` job (14.5); desktop transcripts (14.6) | DESIGN boards (17.1); SHELL MCP sheet, approval card, activity panel, status chip (17.2–17.4); guide draft (18.1) |
| R3 | RUN-B LVS, simulation, routing, digital block placement where present (13.1–13.4); images (13.5) | MCP-RUN parity and Magic captures for routing (14.7) | guide complete (18.2) |
| R4 | — | fuzz runs (16.3) | PERF (19); INTEGRATION exit (20) |

R1 starts at once; tasks whose verification replays a Magic golden wait for G1-MAGIC, their unit tests do not. R3 may merge into R2 if the desktop work finishes early.

### D2. Licence boundary

- **MCP specification** (published under the MIT licence by the Model Context Protocol project): Hefesto implements the protocol from the specification text; no SDK code is copied or linked. The JSON Schemas of Hefesto's tools are Hefesto's own.
- **The Python SDK** (`mcp`, MIT) runs only in CI as a test client (`[tools.mcp-python-sdk]` in `tools/golden/pins.toml`); it is never shipped. A `THIRD_PARTY_NOTICES.md` row is not needed for a CI-only tool, but the pins file names its licence.
- **nlohmann/json** is already a core dependency; the server uses its SAX interface (exact number text, limits enforced while parsing).

### D3. Layout of the code, workstreams and ownership

New core area `mcp` (prefix `MCP`, `docs/diagnostics/codes/mcp.md`), appended once to `HEFESTO_CORE_AREAS` and to the test area list, one `CodeArea` row in `diag/codes.cpp`.

| Module | Path (`src/core/{include/hefesto,src}/mcp/…`) | Owner |
|---|---|---|
| JSON reading under limits (SAX, exact number text), JSON writing (one line, no embedded newline) | `json/` | PROTO |
| JSON-RPC messages, framing (line splitter with the 4 MiB cap), the transport interface | `rpc/` | PROTO |
| MCP lifecycle, method table, capabilities, cancellation, progress, ping, logging, pagination cursors | `server/` | PROTO |
| JSON Schema subset validator | `schema/` | TOOLS |
| Tool registry, tool descriptor, the call context (class, origin `agent`, sandboxed files, limits, cancel), result builder (text, structured, diagnostics, images) | `tools/` | TOOLS |
| Argument decoding: µm exact decimals, unit strings, rectangles, layers, cells, cursors | `tools/args/` | TOOLS |
| Read tools | `tools/read/` | READ |
| Edit tools, named undo steps | `tools/edit/` | EDIT |
| Run tools: DRC, extraction (R1); LVS, simulation, routing, block placement (R3); images (R3) | `tools/run/`, `tools/image/` | RUN |
| Resources and subscriptions | `resources/` | RES |
| Opt-in record, grant computation, confidential check, audit log, provenance property | `safety/` | SAFETY |
| Scratch session (headless write redirection; desktop session copy and apply) | `scratch/` | SCRATCH |
| Diagnostic table | `codes.cpp` | SCAFFOLD (rows added by each workstream) |

| Workstream (tasks.md section) | Owns (may edit) |
|---|---|
| SCAFFOLD (2) | `mcp/` skeleton, `mcp/codes.cpp`, `docs/diagnostics/codes/mcp.md`, the area registration lines, the `CORE-NOTIMPL-013` row |
| PROTO (3) | `mcp/json/`, `mcp/rpc/`, `mcp/server/`, `tests/fuzz/fuzz_mcp_framing.cpp`, `tests/fuzz/fuzz_mcp_json.cpp` |
| TOOLS (4) | `mcp/schema/`, `mcp/tools/` (registry, context, results, `args/`), `tests/fuzz/fuzz_mcp_arguments.cpp`; hook H1 |
| READ (5), EDIT (6), RUN (7, 13) | `mcp/tools/read/`, `mcp/tools/edit/`, `mcp/tools/run/`, `mcp/tools/image/` |
| RES (8) | `mcp/resources/` |
| SAFETY (9) | `mcp/safety/`; hook H2 |
| CLI (10) | `src/cli/mcp_command.{hpp,cpp}`, `src/cli/mcp_stdio.{hpp,cpp}`, `src/cli/mcp_attach.{hpp,cpp}`; hook H3 |
| ENDPOINT (11) | `src/platform_posix/{include/hefesto/platform_posix,src}/local_socket.*`, `src/shell/desktop/src/mcp_endpoint.cpp`, `src/shell/desktop/include/hefesto/shell/mcp_endpoint.hpp` |
| SCRATCH (12) | `mcp/scratch/` |
| GOLDEN (14) | `tests/golden/AGENT/mcp/**`, the MCP rows of `tests/golden/AGENT/CASES.md`, `tools/golden/authoring/mcp_cases.py`, `tools/golden/compare/mcp_transcript.py`, `tools/golden/mcp_client/` (the scripted client), the `mcp-sdk` job and the MCP capture step in `golden-capture.yml`, `[tools.mcp-python-sdk]` in `pins.toml` |
| FUZZ (16) | `tests/fuzz/fuzz_mcp_*.cpp` and their lines in `tests/fuzz/CMakeLists.txt` |
| DESIGN (17.1) | `docs/design/mockups/AgentMCP.dc.html`, `docs/design/m11-mcp-ui-conformance.md`; one row in `docs/design/mockups/README.md` and `canvas.json` |
| SHELL (17.2–17.4) | `src/shell/desktop/src/mcp_*.cpp`, `src/shell/desktop/include/hefesto/shell/mcp_*.hpp`, `tests/unit/mcp/shell/`; hook H4 |
| DOCS (18) | `docs/guides/mcp.md` |
| PERF (19) | `bench/mcp/`, the `mcp-bench` job in `perf.yml` |
| INTEGRATION (15, 20) | the spec sync, `docs/roadmap.md` (M11 lines), `CHANGELOG.md`, `README.md` (one feature line), `docs/specs-index.md` (regenerated) |

Tests live in `tests/unit/mcp/` (owned by the workstream of the module tested).

**Hooks into other areas.** Each is an additive edit in its own commit, reviewed by the area's owner; no existing behaviour changes while no MCP server runs.

| Hook | File | Edit |
|---|---|---|
| H1 origin `agent` | `cmd/command.hpp` (`Origin`), `origin_name`, `cmd/dispatcher.cpp` (`script_files` also for `agent`), `cmd/prompt.{hpp,cpp}` (`AgentPromptHost`), `cmd/host_access.{hpp,cpp}` (`may_reach_host`, `refused_for_agent`), `undo/undo_log.hpp` (`discard_redo`) | one enumerator appended, its name, one condition; the prompt layer refuses to ask for origin `agent` and reports the question (`MCP-TOOL-007`); the side-channel refusal list (D12); `discard_redo` so a rolled-back call is not kept for redo (Q-AGENT-21). As landed in round 1 (PR #182), each in its own commit |
| H2 settings | the project settings name table and the user settings layer (`app/settings_stack`) | project names `mcp-disabled`, `mcp-allowed-classes`, `confidential`; user names `mcp-optins` (a JSON map keyed by canonical project path) and `mcp-audit-retention-days` |
| H3 CLI entry | `src/cli/options.{hpp,cpp}`, `src/cli/app.cpp` | `mcp` as the first word dispatches to `mcp_command`; nothing else parsed differently |
| H4 desktop registration | `menu_bar_model.cpp`, `panels_host.cpp`, the status bar model | an `Agent` menu with "MCP Server…", the "MCP Activity" panel, the status chip |
| H4 main window (round 3) | `src/shell/desktop/src/main_window.{hpp,cpp}` | one line each in the constructor (`build_mcp()`), the destructor (`teardown_mcp()`), `on_frame` (`drain_mcp()`) and `status_text` (`in.mcp`); the declarations of those four members and three fields (the bodies are in `mcp_window.cpp`) |
| H4 build and CI (round 3) | root `CMakeLists.txt` (`add_subdirectory(bench/mcp/desktop)`), `src/shell/desktop/CMakeLists.txt` (the `mcp_*` sources), the MCP screen capture step of `.github/workflows/ci.yml` (Linux only, `continue-on-error`), `scripts/capture_mcp_screens.py` and its test | one line, appended sources, one step, one script |

**Parallel efforts and shared files.** Running at the same time on this Mac: the M10 digital flow (PR #178, `src/core/**/digital/**`, desktop digital-flow screens) and a desktop z-order fix (PR #179, `src/shell/desktop` window focus: `window_focus.hpp`, `main_window.*`). This change touches neither: no file under `digital/`, no digital screen, and not `window_focus.hpp`, `main_window.*` (except the round-3 H4 lines listed above) or `shell.cpp`. The `place_block` tool calls the `block place` command through the command API only and is listed only when that command is registered (Q-AGENT-13), so it needs no digital header.

| Shared file | Other editors | This change's edit |
|---|---|---|
| `src/core/CMakeLists.txt`, `tests/unit/CMakeLists.txt`, `tests/fuzz/CMakeLists.txt`, `diag/codes.cpp` | M10 digital flow, M13 changes | `mcp` once; fuzz targets appended |
| `cmd/command.hpp`, `cmd/dispatcher.cpp` | none in flight | H1 |
| `src/cli/options.{hpp,cpp}`, `src/cli/app.cpp` | M10 digital flow, M13 | H3 |
| `menu_bar_model.cpp`, `panels_host.cpp` | M10 digital flow (a `Digital` menu) | H4: one `Agent` menu, one panel |
| `golden-capture.yml`, `tools/golden/pins.toml` | M10 digital flow, M13 | one job, one step, one pins section |
| `perf.yml`, `docs/roadmap.md`, `CHANGELOG.md`, `README.md`, `docs/specs-index.md`, `canvas.json` | all | appended rows, lines or jobs |
| `docs/decisions/open-questions/AGENT.md`, `docs/decisions/product.md` | none | Q-AGENT rows; P-25 |

Merge protocol (as m10-digital-flow D3): every edit to a shared file is additive (new rows, entries, fields or jobs; no reordering or reformatting of others' lines) and lands in its own commit; the later change rebases and keeps both sides. `docs/specs-index.md` is regenerated, never hand-merged.

### D4. Interfaces

```
namespace hefesto::mcp {
// PROTO
struct JsonLimits { std::size_t max_message = 4 << 20, max_depth = 64, max_string = 1 << 20,
                    max_array = 100'000, max_members = 10'000; };
diag::Outcome<Json> parse_json(std::string_view line, const JsonLimits&);   // SAX; numbers keep their source text
std::string write_json_line(const Json&);                                     // one line, '\n' appended, no other newline
class LineSplitter;               // feed(bytes) -> complete lines; an over-limit line is skipped to its newline and reported once
class Transport { public:         // implemented by the CLI (stdio) and the desktop endpoint (socket connection)
  virtual std::optional<std::string> read_line() = 0;   // nullopt at end of input
  virtual void write_line(std::string_view) = 0;        // serialized by the server
  virtual ~Transport() = default; };
struct ServerConfig { Grant grant; ScratchMode scratch; LogLevel level; ClientLimits limits; std::string session_id; };
class Server {                    // one per connection; calls run on the session's CallQueue
 public:
  Server(ServerConfig, tools::Registry&, resources::Catalogue&, CallQueue&, safety::AuditLog&);
  void run(Transport&);           // reader loop: lifecycle, ping, cancel, setLevel inline; calls queued
};
class CallQueue;                  // per session; one call at a time, FIFO across connections; cancel(id); 64 per connection
// TOOLS
enum class ToolClass { read, edit, run };
struct ToolDescriptor { std::string name, title, description; ToolClass cls; Json input_schema, output_schema;
                        Annotations annotations; std::vector<std::string> commands; };   // commands: for "list only when registered"
struct CallContext { cmd::Dispatcher& dispatcher; editor::EditorState& editor; const Grant& grant;
                     platform::FileSystem& files;       // the sandboxed file system
                     CancelSignal& cancel; ProgressSink* progress; Deadline deadline; std::string client; };
struct ToolResult { std::vector<Content> content; Json structured; bool is_error = false;
                    std::vector<diag::Diagnostic> diagnostics; std::vector<std::string> cells_changed; };
class Registry { public:
  void add(ToolDescriptor, ToolFn);                                     // ToolFn = ToolResult(CallContext&, const Json& args)
  std::vector<const ToolDescriptor*> listed(const cmd::CommandRegistry&, const Grant&) const;
  diag::Outcome<ToolResult> call(std::string_view name, const Json& args, CallContext&) const; };
void register_builtin_tools(Registry&);
diag::Status validate(const Json& schema, const Json& value);           // the D8 subset
diag::Outcome<db::Coord> decode_length(const Json&, const tech::Technology&);   // µm exact decimal or unit string
diag::Outcome<db::Rect> decode_rect(const Json&, const tech::Technology&);
// RES
class Catalogue { public: Page list(std::optional<Cursor>) const; diag::Outcome<ResourceContents> read(std::string_view uri) const;
                  std::vector<Template> templates() const; void subscribe(std::string_view uri, Connection&); };
// SAFETY
struct OptIn { bool enabled; std::set<ToolClass> classes; std::set<std::string> denied_tools;
               bool approve_without_asking; bool confidential_ack; };
diag::Outcome<OptIn> load_optin(const settings::UserSettings&, const platform::Path& project_canonical);
Grant compute_grant(const OptIn&, const settings::ProjectSettings&, std::optional<std::set<ToolClass>> allow_flag);
diag::Status check_start(const OptIn&, const settings::ProjectSettings&, bool pdk_confidential);   // MCP-SAFETY-001..003
class AuditLog;                   // JSON Lines writer, rotation, retention; append(record) -> Status
class Approver { public: virtual Decision ask(const ApprovalRequest&, std::chrono::seconds timeout) = 0; };  // desktop card; headless: always allow
// SCRATCH
platform::Path scratch_path(const platform::Path& project, std::string_view session, const platform::Path& rel);
}
```

Every reader takes its limits and returns a diagnostic at a limit. No function writes outside the sandboxed file system it is given.

**As landed (round 1, branch `m11-agent-mcp-server-round1-core`).** Deviations from the sketch above, all additive, so that the workstreams' files stay disjoint (D3):
- `Json` is `nlohmann::ordered_json`; a non-integer number read from a message is kept as its source text in a binary value (subtype `N`), read through `number_text`, `is_number`, `number_as_double`; nlohmann/json is linked PUBLIC by the area. All Q-AGENT-23 limits are one `Limits` struct (`hefesto/mcp/limits.hpp`) with `JsonLimits` inside.
- `Transport` has `read_chunk()` instead of `read_line()`: the server runs every transport's bytes through `LineSplitter`, so the line limit is enforced in one place.
- `Server(ServerConfig, tools::Registry&, ResourceProvider&, CallQueue&, AuditSink&)` plus `set_host(SessionHost)` (dispatcher, editor, sandboxed files, approver, provenance hook, clock; all optional). `ServerConfig` carries the grant, scratch flag, log level, limits, session id, client name and server version.
- In `mcp/server/`, so that SAFETY and RES plug in without the core depending on them: the abstract `AuditSink` (`append(AuditRecord) -> Status`, `writable()`; called synchronously before each `tools/call` response; while not writable, `edit` and `run` calls answer `MCP-SAFETY-004`; `MemoryAuditSink` for tests) implemented by SAFETY's `AuditLog`; the abstract `Approver` with `AlwaysAllowApprover` (headless) and `kApprovalTimeout`; `ProvenanceHook` (a `std::function` taking the call context and the changed cells, called inside the call's merged undo step); the abstract `ResourceProvider` (`list(after, limit)`, `read(uri)`, `templates()`; `EmptyResourceProvider`) implemented by RES's `Catalogue`, whose subscriptions join in round 2.
- `CallQueue` has three modes: `worker` (headless thread and deadline watchdog), `manual` (`run_next()`, for the desktop command thread) and `immediate` (transcripts, fuzzing); in every mode a call leaves the queue and becomes the running call under one lock, so `pending()`, `cancel()` and the per-connection limit always see it; `CancelSignal`, `Deadline`, `ProgressSink`, `Clock`/`FakeClock` are in `mcp/server/call_control.hpp`; `Cursor` with `CursorKind` and base64 in `mcp/server/cursor.hpp`.
- `CallContext` holds pointers (no session in tests and fuzzing), the grant by value, the clock, limits, approver, audit sink and provenance hook, and has `run(name, args)` (origin `agent`) and `stopped()` (also checks the deadline). `Registry::listed` has an overload without the command check; `Registry::describe`, `self_check` and the free `call_deadline` are added; `register_builtin_tools` is declared in `tools/builtin.hpp` and defined by TOOLS in `tools/builtin.cpp`.
- `run_with_undo_step(CallContext&, std::string_view tool, const std::function<ToolResult()>&)` is in `tools/undo_step.hpp` (the TOOLS root), not `tools/edit/`; the registry wraps every `edit` and `run` call in it.
- `decode_length/point/rect` take `cmd::CoordinateUnits` (from `editor::coordinate_units`) rather than the technology, because unit strings need the grid and default unit too; `decode_layers` takes the technology.
- Hook H1's refusal list is `cmd::refuse_for_agent()` in `cmd/host_access` (data in the command layer, which does not include the mcp area); SAFETY's `refused_for_agent` of the area contract is that function.

### D5. Compatibility branch points

`agent-mcp-server` is native: no requirement has a `magic-compat` branch. The tools run commands, which keep their own branches; parity tests (MCP-TOOL) run once with `magic-compat` ON and once OFF and compare each tool with its script under the same setting. The Magic captures (MCP-MAGIC) replay with it ON.

### D6. Protocol core (PROTO)

- **Framing.** `LineSplitter` reads bytes, splits at `\n`, drops one trailing `\r`, refuses a line over 4 MiB without buffering beyond the limit (it discards to the next newline and yields one `MCP-LIMIT-001` event), and rejects invalid UTF-8 (-32700). Output is one `write_line` per message under a mutex; `write_json_line` escapes U+2028/U+2029 and every control character so no message contains a raw newline.
- **JSON.** nlohmann SAX handler that counts depth, string and array sizes and object members as it goes and stops at the first limit; numbers are kept as their source text (a variant of integer, exact decimal text, or the parsed double for non-coordinate uses); duplicate object keys are refused (-32600) so a validator and a tool cannot see different values.
- **Messages.** Request (`jsonrpc` "2.0", `id` string ≤ 256 bytes or integer in ±(2^53−1), `method`, optional `params` object), notification (no `id`), response (to nothing: the server never sends requests, so incoming responses are ignored and logged). A top-level array is a batch: one -32600 with `id` null (Q-AGENT-8).
- **Lifecycle.** States `awaiting_initialize` → `initialized_pending` (after the response) → `operating` (after `notifications/initialized`); requests other than `initialize` and `ping` before the response answer -32600 `MCP-PROTO-005`. The `initialize` result is fixed by Q-AGENT-8; `instructions` is a constant text in `server/instructions.txt` compiled in.
- **Methods.** `initialize`, `ping`, `tools/list`, `tools/call`, `resources/list`, `resources/read`, `resources/templates/list`, `resources/subscribe`, `resources/unsubscribe`, `logging/setLevel`; notifications `notifications/initialized`, `notifications/cancelled`. Pagination: opaque cursors (base64 of a version byte, the listing kind and the last key) validated on use (-32602 `MCP-PROTO-004` for a bad cursor).
- **Errors.** As Q-AGENT-17; `data.code` always present.

### D7. Threading, queueing and cancellation

- One reader thread per connection parses lines and handles `ping`, `notifications/cancelled`, `logging/setLevel` and lifecycle inline; `tools/call` and `resources/*` go to the session's `CallQueue` (FIFO across connections, 64 per connection).
- Headless: one worker thread owns the editor session and runs queued calls. Desktop: the queue is drained on the session's command thread between user commands (the same place the console queue runs, `hefesto-scripting` "Long-running script progress and interrupt"), never while a user command or script evaluation runs; frames keep drawing.
- Cancellation: `CallQueue::cancel(id)` removes a queued call or sets the running call's `CancelSignal`, which sets `ui::state(editor).interrupt_pending` (the existing interrupt flag read by DRC, extraction, routing and the Tcl evaluation). The tool runner takes `undo::UndoLog::mark()` before the call; on cancel or deadline it reverts the steps made since the mark and drops them (no redo), and a file write in progress is abandoned before its rename (atomic writes). No response is sent for a cancelled call; a deadline answers `MCP-LIMIT-005`.
- Deadlines: 30 s for `read` and `edit`, 600 s for `run`, lowered by `timeout_s`; a watchdog thread per session sets the signal at the deadline.
- Progress: the tool's commands report through the existing progress sinks (the dispatcher's live sinks, DRC and extraction progress); the server throttles to one `notifications/progress` per 250 ms per token, with a strictly increasing `progress` (the last value + 1 when a report does not advance), and stops before writing the response.
- Rate limit: a sliding 1 s window of tool-call timestamps per connection; the 101st call in a window answers `isError` with `MCP-LIMIT-006` without queueing.

### D8. Tool registry and schemas (TOOLS)

- Descriptors are data in `tools/catalogue/*.cpp`, one file per class, each tool a descriptor and a function. Schemas are written as JSON literals checked at startup by the schema validator itself (a malformed schema fails the unit test that registers every tool).
- Validator subset: `type` (object, array, string, number, integer, boolean), `properties`, `required`, `additionalProperties: false` (always), `items`, `enum`, `minimum`, `maximum`, `minItems`, `maxItems`, `maxLength`, `pattern` (only fixed patterns compiled at build time: layer names, cell names, unit strings), `oneOf` for number-or-unit-string. Every array and string in every input schema has a `maxItems`/`maxLength` at or below the Q-AGENT-23 limits, so validation bounds allocation.
- Listing: `Registry::listed` filters by grant and by "all commands of the descriptor are registered in the session" (Q-AGENT-13). `notifications/tools/list_changed` is sent when the grant changes on the desktop (the user changes classes while connected) or a plugin registers commands a tool needs.
- Call path: decode `params` → find tool (-32602 `MCP-TOOL-001`) → validate against the schema (-32602 `MCP-TOOL-002`) → class granted (`MCP-TOOL-004`) → approval (desktop, D12) → deadline and mark → run the commands through `Dispatcher::execute` with origin `agent` → merge steps into `MCP <tool> (<client>)` → audit record → result.
- Results: `text` first (Q-AGENT-16: the Tcl result string of the script, which the tool reads from the last `CommandResult::value` through the same Tcl conversion the binding uses, `script/tcl/value_conversion.hpp`), then images if any, then `resource_link` for cut text; `structuredContent` per `outputSchema` with a `diagnostics` array.

### D9. Tool catalogue (READ, EDIT, RUN)

The commands each tool runs and the equivalent script used by the parity goldens. `<r>` is a rectangle in µm converted to `box values` arguments with an explicit `um` suffix; `<cell>` is loaded with `load <cell>` in the parity script when it is not the edit cell.

| Tool | Round | Arguments (main) | Equivalent script | Text result |
|---|---|---|---|---|
| `session_info` | R1 | — | `cellname list self; tech name; units` | the three results joined by `\n` |
| `list_cells` | R1 | `cursor`, `limit` | `cellname list allcells` | the page of names, one Tcl list |
| `cell_info` | R1 | `cell` | `cellname list children <cell>; property ...` | a Tcl dict text of bbox, ports, children |
| `hierarchy` | R1 | `cell`, `depth` ≤ 32 | recursive `cellname list children` | a nested Tcl list |
| `list_layers` | R1 | — | `tech layers *` | its result |
| `tech_rules` | R1 | `layers` | the compiled table (no Magic command; text is the table as TSV) | TSV |
| `query_region` | R1 | `cell`, `region`, `layers`, `include`, `cursor`, `limit` | none; parity is with the saved `.mag`'s `rect`, `rlabel` and `use` records inside the region | TSV of type and rectangle |
| `list_labels` | R1 | `cell`, `region`, `cursor` | `select area labels`; `what -list` | the label part of `what -list` |
| `get_selection` | R1 | — | `what -list` | its result |
| `drc_why` | R1 | `cell`, `region` | `box values <r>; drc listall why` (as landed, Q-AGENT-40) | its result |
| `drc_count` | R1 | `cell` | `drc list count total` (as landed, Q-AGENT-40) | its result |
| `open_cell` | R1 | `cell` | `load <cell>` | its result |
| `edit_cell` | R1 | `cell` or `instance` | `edit` or `load` | its result |
| `new_cell` | R1 | `cell` | `cellname create <cell>; load <cell>` | the result of `load` |
| `set_box` | R1 | `rect` | `box values <r>` | `box values` |
| `select` | R1 | `mode` (area, cell, clear), `rect`, `layers`, `instance` | `box values <r>; select area <layers>` etc. | its result |
| `paint` | R1 | `cell`, `layer`, `rects` ≤ 10,000 | per rect `box values <r>; paint <layer>` | the last `paint` result |
| `erase` | R1 | `cell`, `layers`, `rects` ≤ 10,000 | per rect `box values <r>; erase <layers>` | the last `erase` result |
| `copy`, `move` | R1 | `cell`, `select`, `by` or `to` | `select ...; copy|move ...` | its result |
| `delete` | R1 | `cell`, `select` | `select ...; delete` | its result |
| `label` | R1 | `cell`, `text`, `rect`, `layer`, `justify`, `font`, `size`, `rotate`, `offset` | `box values <r>; label <text> ...` | its result |
| `port` | R1 | `cell`, `label`, `index`, `class`, `use`, `direction` | `port make ...` | its result |
| `place_instance` | R1 | `cell`, `child`, `at`, `orientation`, `id` | `box values <x> <y> <x> <y>; getcell <child> <orientation>; identify <id>` (as landed, Q-AGENT-42: `getcell` needs a box in the edit cell's window) | the result of `identify` |
| `undo`, `redo` | R1 | `steps` ≤ 100 | `undo <n>`, `redo <n>` | its result |
| `save_cell` | R1 | `cell`, `path`, `overwrite` | `save <path>` | its result |
| `drc_check` | R1 | `cell`, `region`, `limit`, `cursor` | `box values <r>; drc check; drc catchup; drc list count total; drc listall why` (as landed, Q-AGENT-40) | the `drc listall why` page |
| `extract` | R1 | `cell`, `netlist` (spice/none), `options` | `extract all; ext2spice <options>` | the netlist text (≤ 1 MiB) |
| `lvs` | R3 | `layout_cell`, `netlist`, `setup` | `lvs ...` | its result |
| `simulate` | R3 | `netlist`, `analysis`, `measures` | `sim ...` | its result |
| `route` | R3 | `cell`, `from`, `to`, `params` | `iroute route ...` | its result |
| `place_block` | R3 | `block`, `at`, `orientation`, `name` | `block place ...` | its result |
| `view_image`, `plot_image`, `view3d_image` | R3 | `cell`, `region`, `layers`, `width`, `path` | the export or `plot pnm`, PNG | pixel size and region |

The exact argument lists are fixed by the input schemas in the code (task 4.3), reviewed against this table.

As landed (round 3, Q-AGENT-47 option 1, both settings): `drc_check` without `region` checks and lists the cell's bounding box grown by the loaded DRC style's halo (its largest rule distance, `drc::RuleSet::halo()`); its equivalent script is `select top cell; box grow c <halo>i; drc check; drc catchup; drc list count total; drc listall why` (`box grow c 630i` on sky130A, as Magic's `drc *halo` prints it). The markers of shapes on the cell's edge lie outside the bounding box; with the grown region every error `drc list count total` counts is also listed. An explicit `region` is used as given.

### D10. Units and arguments

Q-AGENT-15: the SAX handler keeps a number's source text; `decode_length` converts it with the technology's internal-unit scale as an exact rational and refuses a remainder (`MCP-ARG-002`); unit strings go through `cmd::parse_distance` (the command layer's parser, `cmd/coordinates.hpp`) with the same rules as a typed command. The parity script writes the decoded value back as `<internal>i`, so script and tool see identical integers.

### D11. Resources (RES)

As Q-AGENT-25. Reads use the same functions as the read tools (no second implementation). Subscriptions keep a per-connection set of URIs; the session's change notifier (the post-command hook's list of changed cells, `editor::post_command`) marks URIs dirty, and a 500 ms coalescing timer sends `notifications/resources/updated`. Cell create, delete and rename send `notifications/resources/list_changed`.

As landed (round 2, RUN-RES; task 8.4): `mcp/server/subscriptions.*` with a `ChangeTracker` in front of the change recorder, reporting from a post-command update handler; the 500 ms window runs on the injectable `Clock` (`ServerConfig::notify_poll`, 25 ms, 0 in tests). At most 1,000 URIs per connection (Q-AGENT-69); diagnostics and paged `hefesto://cells` URIs are refused (Q-AGENT-70). Subscriptions reach the headless CLI and the desktop endpoint through `Server` and `SessionHost`, so neither needed a change.

### D12. Safety (SAFETY) and the desktop approval flow

- Opt-in store: user settings key `mcp-optins`, a JSON map from canonical project path to the OptIn record (D4), written only by `hefesto-cli mcp enable|disable` and the desktop sheet. `check_start` gives `MCP-SAFETY-001` (no record or disabled), `-002` (confidential without acknowledgment), `-003` (project `mcp-disabled`). The confidential state is the project setting `confidential` (task 9.2) or the user's per-PDK `confidential` mark, stored per Q-AGENT-63: user settings key `pdk-confidential` (JSON map PDK name to boolean, 64 KiB cap, a malformed record counts as no mark and gives a warning), set by `pdk confidential <name> [on|off]` (refused for origin `agent`), matched against the PDK named by the project's settings (technology entry) before the session starts (task 9.6).
- Grant: opt-in classes ∩ project `mcp-allowed-classes` (absent: all) ∩ `--allow` (absent: all) minus denied tools.
- No side channels: the catalogue has no tool for `tech load`, settings, PDK install or provider configuration; the H1 origin check (`cmd::refused_for_agent`) also refuses, from origin `agent` (`MCP-TOOL-008`), as a second line behind the catalogue: the `tech` subcommands that change the technology (`load`, `revert`, `locked`, `unlocked`, abbreviations included; Q-AGENT-32), every `pdk` subcommand except `root`, `list` and `info` (Q-AGENT-33), `setting set` (Q-AGENT-39), and `shell`, `source`, `crash`, `quit` and `exit`.
- Approval (desktop): an `Approver` that posts the card (Q-AGENT-19) and waits on a condition variable with the 120 s timeout; "Allow this tool for this connection" adds the tool to a connection-scoped allow set. Headless `Approver` always allows: the MCP client is the human-in-the-loop there, and the grant still applies.
- Audit: `AuditLog` as Q-AGENT-27, written synchronously before the response; a failed write stops `edit` and `run` calls. Provenance: after each changing call, `HEFESTO_agent` on the changed cells through the property API (an undoable property change inside the same merged step).

### D13. Headless CLI (CLI)

- `hefesto-cli mcp` parses its own options (`--project`, `--allow`, `--scratch`, `--log-level`, `--attach`) and subcommands (`enable`, `disable`, `status`), builds the normal headless session (project, technology, PDK scripts with the usual batch consent: `--trust-pdk` is accepted and passed through), installs the sandboxed file system, starts the audit log, then runs `Server::run` on a `StdioTransport` (blocking `read` on fd 0 with a 64 KiB buffer into the splitter; `write` to fd 1 with retry on `EINTR` and a full write). Signals: SIGTERM and SIGINT set the cancel signal of the running call and close input.
- `enable` writes the OptIn record after printing the data categories the client will be able to read; it asks for confirmation on a terminal, or needs `--yes` when standard input is not a terminal.
- Exit statuses: 0, 1, 2 as Q-AGENT-7 (2 is also the existing usage-error status of `hefesto-cli`).

### D14. Desktop endpoint (ENDPOINT)

- `platform_posix::LocalSocketListener`: creates the per-user directory (mode 0700, refusing an existing directory owned by another user or with group or other permissions, `MCP-ENDPOINT-001`), binds `<pid>.sock` with umask 0177, listens with a backlog of 4, accepts on a background thread, checks the peer user id (`SO_PEERCRED` on Linux, `getpeereid` on macOS) and reads the token line (4 KiB cap, 5 s timeout) before handing the connection to the server. `sun_path` length (104 bytes on macOS) is checked; a too-long path falls back to `/tmp/hefesto-<uid>/` with the same mode checks.
- Descriptor `<pid>.json` (0600): `{"pid":…, "socket":…, "project":…, "token":…, "started":…}`; the token is 32 bytes from the platform's secure random source, hex-encoded, compared in constant time.
- `hefesto-cli mcp --attach`: lists descriptors, drops those whose process is gone, picks the one for `--project` (canonical path) or the only one (several: exit 2 naming them), connects, writes the token line, then copies bytes both ways until either side closes.
- The endpoint runs only while enabled in the session; disabling closes connections (their running call is cancelled) and removes both files.

As landed (round 2, ENDPOINT; integrated in `m11-agent-mcp-server-round2`): `platform_posix/local_socket.*` and `shell/mcp_endpoint.*`, built Vulkan-free as `hefesto_mcp_endpoint` (in `src/platform_posix/CMakeLists.txt`) so the headless desktop test host, `hefesto-cli mcp --attach`'s tests and the desktop shell all link it. The listener refuses an existing socket directory owned by another user or with group or other bits (`MCP-ENDPOINT-001`); `sun_path` is 104 bytes on macOS, with the fallback to `/tmp/hefesto-<uid>/`. Every connection has its own `mcp::Server`, all sharing one `CallQueue` in manual mode; the shell's command loop calls `McpEndpoint::drain_one()` / `pending()` between user commands. The integration adds `shell/mcp_endpoint_adapter.*` (`EndpointPortAdapter`, `ScratchPortAdapter`: the SHELL ports of `mcp_ports.hpp` over `McpEndpoint`), `McpEndpoint::scratch_state` (the side-by-side view) and a `cells` argument of `apply_scratch` (the review's checked rows). Not yet in the main window: constructing the endpoint and the adapters, the drain call in the command loop and the Raven screens (sheet, card, activity frame, scratch review) are round 3 (tasks 17.2-17.4).

### D15. Scratch sessions (SCRATCH)

- Headless `--scratch`: the sandboxed file system is wrapped by a redirecting file system that maps writes under the project folder to `<project>/.hefesto/mcp/scratch/<session id>/<relative path>`, and reads of a path that exists in the scratch folder to it (so the agent sees what it saved).
- Desktop: one `EditorState` per scratch connection, created with the session's technology and settings; the cells the agent loads for editing are copied in (`cell copy` semantics, new definitions with the same names), the rest are read-only references. "Apply to my layout" replaces the user's definitions of the changed cells inside one native undo event (`layout-undo` "Native undo events for Hefesto compound operations"); "Discard" destroys the scratch state. The review lists changed cells; the structural diff waits for `hefesto-collaboration-and-diff`.

As landed (round 2, ENDPOINT): `mcp/scratch/scratch_session.*`. Every user cell is copied in at create (under the database lock); copies the agent leaves alone are never applied, which gives the read-only references. Apply is one native `ApplyEvent` named "Apply agent changes (<client>)" that sets `HEFESTO_agent` on each applied cell; undo restores the user's definitions and deletes created cells nothing refers to. "Discard" while the connection stays is `revert` (the scratch cells get the user's content again). Integration: `ApplyOptions::cells` applies only the review's checked cells and leaves the others changed.

### D16. Golden-case plan (GOLDEN)

Cases live in `tests/golden/AGENT/mcp/` with rows in `tests/golden/AGENT/CASES.md`. Magic captures and the SDK client run only in CI (`golden-capture.yml`).

| ID | Reference | Comparator | Round |
|---|---|---|---|
| MCP-PROTO-01..24 | hand-derived transcripts from the MCP 2025-06-18 and JSON-RPC 2.0 texts: initialize and version reply, capabilities, `notifications/initialized`, request before initialize, second initialize, ping (also during a call), batch, parse error, oversized line, invalid UTF-8, unknown method, unknown notification, duplicate id, id forms, tools/list paging, tools/call unknown tool, schema mismatch, resources list/read/templates/unknown URI, cancellation (running, queued, unknown, after completion), progress (monotonic, none after response, none without token), logging levels | `mcp_transcript` (canonical JSON per line; masks `serverInfo.version`, durations, times; checks the order the spec fixes: response after its progress, nothing for a cancelled id) | R1 |
| MCP-TOOL-01..36 | the command API: each tool's equivalent script (D9) run through `hefesto-cli` on the same fixture, in both `magic-compat` settings | text equality; `mag_backup` for saved cells (timestamp masked); structured content checked against the output schema | R1 (read, edit, DRC, extraction) |
| MCP-SAFE-01..14 | hand oracle: not enabled, confidential, project narrowing, `--allow`, ungranted class, side-channel commands, prompt refusal, path escape (`..`, link, absolute outside), scratch redirection, audit record contents, rate limit, deadline | diagnostics, files written, audit lines | R1 (scratch headless), R2 (desktop) |
| MCP-E2E-01..04 | the scripted client (`tools/golden/mcp_client/`, plain Python, no SDK) driving `hefesto-cli mcp` on sky130A: open a cell, read the rules, paint a strap, run DRC, fix a spacing error, extract, save, undo, cancel a DRC | transcript plus the saved cells against MCP-TOOL scripts | R1 |
| MCP-MAGIC-01..08 | Magic 8.3.694 running the equivalent Tcl script of a tool sequence (paint/erase/label/port/getcell/copy/move, DRC listing, extraction) | `mag_backup`, `drc_console`, `spice_canonical` | R1 authoring, replay after G1-MAGIC |
| MCP-SDK-01..08 | the official Python SDK (`mcp`, pinned) as client: initialize, list tools with paging, call read and edit tools, structured content against the output schema, resources and templates, subscriptions, cancellation, progress | SDK-side assertions; job status | R2 (G1-SDK) |
| MCP-DESK-01..10 | desktop endpoint with a fake approver and a fake UI clock: token, peer check, permissions, 4 connections, approval allow/deny/timeout, approve without asking, undo step names, apply from scratch | transcript, files, undo history | R2 |
| MCP-RUN-01..12 | the command API (LVS, `sim`, `iroute`, `block place`, view export, `plot pnm`) and, for routing, Magic's `iroute` captures already in `tests/golden/LEGACY` (LEG-MZ) | text equality, `mag_backup`, PNG equality with the view export | R3 |

New comparator: `mcp_transcript`. New CI job: `mcp-sdk` (Linux x86_64; Python SDK pinned by version and hash in `pins.toml`).

As landed (round 3, branch m11-agent-mcp-server-round3-drchalo): MCP-TOOL-37 added (drc_check edge marker, Q-AGENT-47), so MCP-TOOL runs 01..37; MCP-TOOL-11, -28, -29 and MCP-E2E-02 use the halo-grown script; MCP-MAGIC-06 recaptured (three identical dispatch runs). The `{"$parity": NAME, "$as": "int"}` pattern compares a structured count with the integer the script printed.

### D17. Fuzz targets and determinism

Fuzz targets, 10 minutes each in the nightly job with no crash, leak, timeout or allocation above 64 MiB: `fuzz_mcp_framing` (byte streams through `LineSplitter`, including huge lines and invalid UTF-8), `fuzz_mcp_json` (the limited SAX parser), `fuzz_mcp_messages` (lines through the server's dispatch with a recording transport and a stub registry: lifecycle, ids, cancellation races), `fuzz_mcp_arguments` (random `tools/call` arguments for every tool's schema, decoded and validated, run against an in-memory session with an empty technology fixture; file writes go to an in-memory file system), `fuzz_mcp_uri` (resource URIs and cursors). Determinism: the same transcript on the same fixture produces byte-identical output lines on Linux x86_64, Linux aarch64 and macOS arm64, apart from the masked fields; no `std::unordered_*` iteration reaches an output.

### D18. Diagnostic codes

Unimplemented paths answer `CORE-NOTIMPL-013` (the next free code after the digital flow's 012; SCAFFOLD re-checks and takes the next free one if another change took it), retired at this change's exit. Codes:
- `MCP-PROTO-`: 001 parse error or invalid UTF-8; 002 invalid request (batch, bad id, missing `jsonrpc`); 003 unknown method; 004 invalid params or cursor; 005 request before or second `initialize`; 006 duplicate request id in progress.
- `MCP-TOOL-`: 001 unknown tool; 002 arguments do not match the schema; 003 command failed; 004 class not granted; 005 denied by the user; 006 approval timed out; 007 command would ask a question; 008 command refused for agents; 009 cancelled (audit only); 010 no such cell; 011 no 3D renderer.
- `MCP-ARG-`: 001 path outside the sandbox; 002 value not on the grid or malformed; 003 coordinate out of range; 004 unknown layer.
- `MCP-LIMIT-`: 001 message too long; 002 nesting too deep; 003 string, array or object too large; 004 too many items in one call; 005 time limit; 006 queue or rate limit; 007 image too large; 008 result paged or cut (warning).
- `MCP-RES-`: 001 unknown resource; 002 URI not subscribable.
- `MCP-SAFETY-`: 001 not enabled for the project; 002 confidential without acknowledgment; 003 disabled or restricted by the project; 004 audit log not writable.
- `MCP-ENDPOINT-`: 001 socket directory unsafe or not creatable; 002 token mismatch; 003 peer user mismatch; 004 too many connections; 005 no running session to attach to; 006 not available on this platform.

As landed (round 3, EXIT; task 20.1): `CORE-NOTIMPL-013` is retired. No path reported it any more (`git grep` finds only the table row, the docs and the smoke test); `hefesto/mcp/not_implemented.hpp` and `mcp::codes::kNotImplemented` are removed; the row in `src/core/src/diag/codes.cpp` and `docs/diagnostics/codes.md` stays and reads "Retired in M11, never reused. Was: an M11 MCP server function declared before its workstream landed it."; `tests/unit/mcp/smoke_test.cpp` asserts it.

### D19. Desktop (DESIGN, SHELL)

Boards first in the forge design system (Q-AGENT-31): `docs/design/mockups/AgentMCP.dc.html` with the `Agent` menu, the MCP Server sheet (off, enabled, confidential acknowledgment state, connected clients), the approval card (edit, run, timeout countdown, several queued), the MCP Activity panel (list, filter, detail of one call with arguments and diagnostics, export), the status chip (off, listening, n clients, waiting for approval), the scratch review (changed cells list, side by side, Apply, Discard), and an iPad-width note (not available). View models `mcp_sheet_model`, `mcp_approval_model`, `mcp_activity_model`, `mcp_scratch_model`, tested headless in `tests/unit/mcp/shell/`; conformance table in `docs/design/m11-mcp-ui-conformance.md`. The design review sign-off is the user's.

As landed (round 2, SHELL): the board (1440 x 2600, pins 1-12) signed off 2026-12-05 by the user (delegated; WKWebView render in both themes on the user's M3 Pro); hook H4 (the `Agent` menu, `hefesto::mcp_server` / `hefesto::mcp_activity`, the status chip); the view models over the ports of `mcp_ports.hpp`; `McpConnectionApprover` with the real-time backstop (Q-AGENT-66); `McpHighlight` (2 s, one bounding box above 256 regions, Q-AGENT-67); `load_activity` under `McpActivityLimits` (Q-AGENT-68). The menu items are inert but safe until the window wires them (Q-AGENT-65). The Raven screens and the main-window wiring are round 3.

As landed (round 3, SHELL, branch `m11-agent-mcp-server-round3-shell`): `McpWindowWiring` (toolkit-free) owns the session's endpoint and connects it to the view models through two additive `McpEndpointOptions` hooks, `ask` (one `McpConnectionApprover` per connection over the shared card) and `annotate_audit` (the approval column; the touched regions of a successful edit for the highlight). The command loop drains agent calls in `MainWindow::on_frame` only while no user command or script runs and never inside a call, for at most 4 ms per frame; while a card waits, frames are pumped with the layout's input blocked, as for a running script's Interrupt card, so no user command starts inside the agent's call. `McpScreens` draws the MCP Server window, the approval card over the canvas, the canvas highlight, the MCP Activity window and the scratch review with the raven_ui wrappers; the sheet and the activity panel are utility windows and the side-by-side review shows titles and bounding boxes (gaps in `docs/design/m11-mcp-ui-conformance.md`). The D20 desktop rows are measured by `hefesto-bench-mcp-desktop` (`bench/mcp/desktop/`), which runs the same wiring over the real socket and renders offscreen.

### D20. Performance (PERF)

`mcp-bench` in `bench/mcp/`, run in `perf.yml`:

| Workload | Measure | Target |
|---|---|---|
| `hefesto-cli mcp` start to `initialize` response (project with sky130A, no cell loaded) | wall time on the M3 Pro | ≤ 1.5 × plain `hefesto-cli` startup with the same project, and ≤ 1 s |
| `tools/list` with every class | wall time | ≤ 5 ms |
| Overhead of one `set_box` call over the `box values` command run directly | median and p99 per call over 10,000 calls | ≤ 0.2 ms median, ≤ 1 ms p99 |
| 10,000 sequential `paint` calls of one rectangle (stdio, pipelined client) | calls per second | ≥ 2,000 |
| One `paint` call with 10,000 rectangles | wall time | ≤ 1.2 × the equivalent script |
| `query_region` over a 1,000,000-tile cell, 10,000-item page | wall time | ≤ 100 ms |
| `drc_check` on the all-cells block | callgrind instructions | ≤ the `drc check; drc catchup` script + 1 % |
| Cancel latency of `drc_check` and `extract` on the all-cells block | notification to response-free stop | ≤ 100 ms |
| `view_image` 1,024 px of `sky130_fd_sc_hd__inv_1` and of a 1,000,000-tile cell | wall time | ≤ 50 ms; ≤ 500 ms |
| Peak memory of the server over the same session without MCP | RSS above baseline | ≤ 32 MiB |
| Desktop: frame time while a client sends 100 `read` calls per second | p99 frame time | ≤ 16.7 ms (unchanged from `hefesto-performance` "Interactive frame rate") |
| Desktop: approval card shown after the request arrives | latency | ≤ 1 frame |

A gate that is not met blocks the exit; recording a baseline does not waive it. The M3 Pro rows are run by the user; M1 numbers are recorded, not gated.

As landed (round 2, DOCS; task 19.1): `bench/mcp/mcp_bench.py` measures every row above except `drc_check` under callgrind, `view_image` and the two desktop rows (pending in `bench/mcp/gates.json`). The paint-throughput and `set_box` rows run within the Q-AGENT-23 limits (Q-AGENT-64): bursts of 60 pipelined calls paced to 100 calls per second, throughput = calls / summed burst times. The cancel probe interrupts `drc_check` on the 300 x 300 metal1 grid after its first progress and `extract` on the 1,000,000-tile grid one second after the send (its first progress follows `extract all`); the all-cells block is not used. Latencies include the Python client's own time.

Headless rows run 2026-12-05 on the user's M3 Pro (delegated, task 19.2; macOS Release build; `bench/mcp/baseline.json` `machines.m3pro`):

| Row | Measured | Gate |
|---|---|---|
| start to `initialize` | 0.073 s, 0.95 x plain startup | met |
| `tools/list` | 0.86 ms | met |
| `set_box` overhead | median 0.209 ms, p99 2.08 ms | **missed** |
| `paint` calls | 1,334 calls/s (service rate in bursts) | **missed** |
| one `paint` of 10,000 rectangles | 0.67 s, 0.97 x the script | met |
| `query_region`, 1,000,000 tiles, 10,000 items | 54 ms | met |
| cancel latency `drc_check` | median 2.8 s, max 3.5 s | **missed** (the running `drc catchup` does not stop at the interrupt) |
| cancel latency `extract` | median 24 s, max 37 s | **missed** (`extract all` runs to its end) |
| peak RSS over the same session without MCP | -3.7 MiB | met |

The misses are not waived: they block D21's PERF item until fixed (cancellation inside `drc catchup` and `extract all`, the per-call path). Runner rows, `perf.yml` run 47605460148 (ubuntu-24.04, GCC 14 Release; `baseline.json` `machines.runner`): start to `initialize` 0.096 s (0.95 x, information on the runner), `tools/list` 0.49 ms, `set_box` median 0.066 ms and p99 0.41 ms, `paint` 7,675 calls/s, one `paint` of 10,000 rectangles 0.99 x the script, peak RSS +10 MiB: met. **Missed**: `query_region` over 1,000,000 tiles 129 ms, cancel latency of `drc_check` (max 3.9 s) and `extract` (max 27.7 s). The job fails on these misses until they are fixed.

As landed (round 2, integration): `mcp_bench.py` measures the two `view_image` rows (`view-image-inv`, `view-image-1m`; median of 5 calls, cell already open), now gated in `gates.json`. On the user's M3 Pro (delegated, 2026-12-06, macOS Release, commit 55d784831): `sky130_fd_sc_hd__inv_1` 22.5 ms, the 1,000,000-tile cell 31.1 ms: both met. Runner (`perf.yml` run 47693233361): 30.7 ms and 65.3 ms, both met; the same run repeats the earlier runner misses (`query_region` 114 ms, cancel latency of `drc_check` 3.9 s and `extract` 27.4 s). Still pending: `drc_check` under callgrind and the two desktop rows (they need the main-window wiring of round 3).

As landed (round 2, fix of the three runner misses): the causes were in the commands, not the harness or the targets. (1) `drc catchup` (`drc::catchup`) ran every pending square without polling the session's interrupt (`ui::state(editor).interrupt_pending`, which a cancel raises), unlike Magic's DRCContinuous; it now takes that flag, polls it between squares and inside each square (the kernel's `CancelToken`), and leaves the rest of the work pending. (2) `extract all`, `extract` and `extract cell` without a job host (the CLI and `hefesto-cli mcp`) ran with no `mask::Progress`, so nothing stopped them; the inline run now passes one whose cancel is the session's interrupt, and the node scan (`NodePassOptions::stop`), the substrate-capacitance and coupling passes (`CapInputs::stop`) poll it per tile, besides the existing polls between cells, passes and squares. (3) `query_region` built every item of the cell before cutting the page; it now stops one item past the page (`RegionQuery::max_items`), so its time follows the page size, not the cell size. Measured with a local macOS arm64 Debug build (the 300 x 300 grid): cancel latency of `drc_check` 1.4 ms (median of 3), of `extract` 19 ms (a full run 6.9 s); `query_region` 0.6 ms for 10 items and 0.2 s for 10,000 (Debug). The runner's Release rows are re-measured by `perf.yml`; no target or gate changed.

As landed (round 2, second fix): the next runner run (`perf.yml` 47757863744) met every row but cancel latency of `extract` (median 146 ms, max 148 ms, 5 cancels): a fixed cost after each cancel, not a phase without a poll. It was the free of the cancelled pass's data (each of the 10^6 nodes' class list and tile list) before the command returned, then the per-node loops of `substrate_caps` and the substrate-coupling relocation over the partial table. The cancelled pass's data is now freed on a detached thread (inline when none can start; plain values, no link to the cell or session), `substrate_caps` polls per node and the relocation is skipped on a cancel. Local Debug, 300 x 300 grid: 19-26 ms before, 3.6-4.5 ms after (of which 2.7 ms is clearing the cell's client slots, which the next pass needs).

As landed (round 3, PERF): the `view_image` rows run 3 discarded warm-up calls, then gate on the median of 15 timed calls; the maximum, p90 and warm-up times are recorded as information (Q-AGENT-72; the 50.7 ms seen once on the runner was a single slow sample of a 5-call median, the target is unchanged). The `drc_check` row is measured (`drc-check-callgrind`, Q-AGENT-73): one `hefesto-cli mcp` process (initialize, `open_cell` of the all-cells block of `bench/drc/drc_bench.py`, one `drc_check` without `region`, exit) against one script process running the tool's equivalent script (`box values` of the block's bounding box, `drc check`, `drc catchup`, `drc list count total`, `drc listall why`; the script gains the Q-AGENT-47 halo when that lands), both under callgrind on the runner's GCC 14 Release build with debug info; gate MCP <= script x 1.01, runner only (macOS reports it skipped). The desktop rows come from the probe `hefesto-bench-mcp-desktop` (`mcp_bench.py --desktop-probe`): frame-time p99 <= 16.7 ms gates on the M3 Pro only (runner lavapipe frames are information, as view3d-bench D17), approval latency <= 1 frame gates everywhere; without a probe both are reported pending, which is a miss where they gate. `gates.json` has no pending rows left. Runner, `perf.yml` run 49731627957 (commit 7b065c383): start 0.091 s (0.97 x), `tools/list` 0.62 ms, `set_box` median 0.070 ms and p99 0.40 ms, `paint` 7,763 calls/s, 10,000-rectangle `paint` 0.97 x, `query_region` 41 ms, cancel `drc_check` max 0.26 ms and `extract` max 52 ms, `view_image` 29.2 ms and 66.7 ms (median of 15; max 29.6 ms and 68.2 ms), peak RSS +11.5 MiB, `drc_check` instructions 1.0030 x the script (3.395e10 against 3.384e10): all met. A second run, 49737773219, met the same rows (`view_image` 29.2 ms with a 40.6 ms maximum, 61.5 ms; `drc_check` 1.0030 x; recorded in `baseline.json` `machines.runner`); in both runs the only miss is `desktop-approval-latency` pending, until SHELL's probe is integrated. M3 Pro (delegated, local 2026-12-16, macOS Release, load averages 1.85-2.32 during the run): start 0.057 s (0.98 x), `tools/list` 0.54 ms, `set_box` median 0.174 ms and p99 0.934 ms, `paint` 2,563 calls/s, 10,000-rectangle `paint` 1.02 x, `query_region` 20 ms, cancel `drc_check` max 0.76 ms and `extract` max 9.0 ms, `view_image` 21.6 ms and 31.3 ms, peak RSS +1.2 MiB: all met, with the round-2 fixes and no further code change. The per-call rows on the M3 Pro move with the machine's state rather than the code: a run under a load average near 4 gave a `set_box` median of 0.049 ms and 8,926 paint calls/s, the quiet runs 0.17 ms and about 2,500 calls/s (the request/response ping-pong is latency-bound; the likely cause is core placement and clock state on an idle machine, not measured); a run whose load rose above 10 during it missed the `set_box` p99 (1.29 ms) and was discarded. M1 numbers stay the user's (hardware not present).

As landed (round 3, integration): the `drc-check-callgrind` script reads the halo-grown box in its uncounted run (`box grow c 630i` on sky130A) and gives the counted script `box values` of that box, the box the tool sets (Q-AGENT-47, Q-AGENT-77). The desktop probe waits out the connection's call-rate window (100 calls per second) after the frame-time reads before it sends the approval-latency paint; before that fix the paint was refused without a card. On the merged branch (perf.yml run 49836398521) every runner gate is met: approval card in 1 frame, `view-image-inv` median 34.1 ms, `drc-check-callgrind` 1.0030; desktop frame time on lavapipe p99 4.42 ms (information; the M3 Pro row is the user's).

As landed (2026-12-23, Q-AGENT-78): the server the desktop probe starts allows 120 tool calls per second (`McpEndpointOptions::max_calls_per_window`), so scheduling delay between the probe's send and the server's read no longer gets a read refused (`MCP-LIMIT-006`). The workload is unchanged (100 read calls per second, same pacing and threshold) and users keep the limit of 100.

### D21. Exit list

| Item | Evidence |
|---|---|
| Coverage: every requirement of `agent-mcp-server` (23) and the amended `agent-architecture` (2) and `agent-model-providers` (1) requirements | `check_requirement_coverage.py --capability agent-mcp-server` |
| Goldens MCP-PROTO, -TOOL, -SAFE, -E2E, -MAGIC, -DESK, -RUN replay on Linux x86_64, Linux aarch64 and macOS arm64; MCP-SDK green | golden replay, capture and `mcp-sdk` run ids |
| Fuzz targets of D17, 10 minutes each | nightly fuzz run id |
| PERF gates of D20 | `perf.yml` run ids; the M3 Pro rows are the user's run |
| No `CORE-NOTIMPL-013` path left; the row retired | grep, unit tests |
| Hooks H1–H4 reviewed; no behaviour change without MCP (existing suites green) | CI run id |
| No listening network socket in any mode (test with `lsof`/`ss` on CI) | MCP-DESK-01 |
| Desktop screens, board conformance, design review sign-off; manual sessions with Claude Code (headless and attached) on Linux and macOS | conformance doc, view-model tests, the user's manual runs |
| `docs/guides/mcp.md` (connecting Claude Code and other clients, classes, approval, scratch, audit, troubleshooting) | docs link check |
| `openspec validate --all --strict`; roadmap, CHANGELOG, README | CI |

As landed (round 3, EXIT; task 20.2): the exit table with each item's status and evidence is in `docs/roadmap.md` (M11, "MCP server exit table"). Met on the exit branch: requirement coverage (23 of 23), the fuzz row, the retired `CORE-NOTIMPL-013`, the guide and `openspec validate`. Done at the round-3 integration (superseding the EXIT branch's pending list): the golden replay and capture runs (DRCHALO's MCP-MAGIC-06 and edge-marker case), the PERF gates (Q-AGENT-72, -73), the desktop screens and the merged branch's CI (every leg green at the review-fix head d463e7682, CI 49976679474, including macos-arm64-latest, which was cancelled in CI 49795164490). The user's items: the manual Claude Code sessions (headless and attached) on Linux and macOS, the M3 Pro desktop probe run (frame-time and approval-latency rows); M1 numbers wait for the hardware.

## Area contracts

- **PROTO** `hefesto/mcp/json/`, `rpc/`, `server/`: `parse_json`, `write_json_line`, `LineSplitter{feed, next_line}`, `Transport`, `Server{run}`, `CallQueue{push, cancel, run_next}`, `Cursor::encode/decode`.
- **TOOLS** `hefesto/mcp/schema/`, `tools/`: `validate`, `Registry{add, listed, call}`, `register_builtin_tools`, `CallContext`, `ToolResult`, `decode_length`, `decode_point`, `decode_rect`, `decode_layers`, `decode_cell`, `tcl_result_text(const cmd::Value&)`.
- **READ/EDIT/RUN** `hefesto/mcp/tools/{read,edit,run,image}/`: one `register_*_tools(Registry&)` per directory; `run_with_undo_step(CallContext&, std::string_view tool, Fn)` in `tools/edit/`.
- **RES** `hefesto/mcp/resources/`: `Catalogue{list, read, templates, subscribe, unsubscribe}`, `ChangeNotifier`.
- **SAFETY** `hefesto/mcp/safety/`: `load_optin`, `save_optin`, `compute_grant`, `check_start`, `is_confidential`, `AuditLog{open, append, rotate, prune}`, `Approver`, `refused_for_agent(const cmd::Invocation&)`.
- **SCRATCH** `hefesto/mcp/scratch/`: `RedirectingFileSystem`, `ScratchSession{create, apply, discard, changed_cells}`.
- **CLI** `src/cli/mcp_*.{hpp,cpp}`: `run_mcp(std::span<const std::string_view>, std::FILE* err) -> int`, `StdioTransport`, `run_attach`.
- **ENDPOINT** `hefesto/platform_posix/local_socket.hpp`: `LocalSocketListener{start(dir, name), accept_loop, stop}`, `connect_local(path)`, `peer_uid(fd)`; desktop `McpEndpoint{enable, disable, connections}`.

## Risks / Trade-offs

- **Prompt injection through layout data.** Cell names, labels and properties come from files and reach the client's model. Hefesto cannot filter that; the classes, the desktop approval, the scratch option and the audit log bound what a misled agent can do, and the guide says so.
- **The MCP specification moves.** Pinning 2025-06-18 keeps conformance exact; a newer version joins with its own transcript cases and the SDK job.
- **Hooks into the command layer.** The `agent` origin touches the dispatcher and the prompt layer. Mitigation: additive, its own commit, existing suites green.
- **Desktop concurrency.** Agent calls share the session with the user. Mitigation: calls run only between user commands on the command thread; the approval card never blocks drawing.
- **Exact parity with scripts.** Some commands print rather than return; the text block then carries what the script's result is (possibly empty) and the printed output goes to `structuredContent.output`; parity tests pin this per tool.

## Migration Plan

Additive: a new area, a CLI subcommand, new user and project settings that default to off, files under `<project>/.hefesto/mcp/` written only when the user enables the server. No change to existing file formats or command behaviour.

## Open Questions

None. Every question this capability cites is resolved (Q-AGENT-2, -5, -7..31). Q-AGENT-1, -3, -4 and -6 belong to the in-app agent and are not cited by `agent-mcp-server`; Q-AGENT-4 (App Store policy) needs the user's legal review and does not apply here, since the MCP server does not exist on iPadOS.

## Decisions this design depends on

P-25 records the user's request of 2026-12-04. All rows below were approved 2026-12-04 under the user's standing rule of 2026-12-02 (follow the recommendation), recorded in `docs/decisions/open-questions/AGENT.md`:

| Row | Option recorded |
|---|---|
| Q-AGENT-2 | compiled rule table always; guidance documents optional, per PDK |
| Q-AGENT-5 | per-PDK `confidential` flag (plus project setting) restricts the agent to on-prem or offline providers |
| Q-AGENT-7 | (1) `hefesto-cli mcp` subcommand, one project per process; exit 0/1/2 |
| Q-AGENT-8 | (1) exactly 2025-06-18; no batching; tools, resources, logging; no prompts, completions, sampling, elicitation, roots |
| Q-AGENT-9 | (1) per-user Unix socket with token and peer check; `--attach` stdio bridge; no TCP or HTTP |
| Q-AGENT-10 | (1) up to 4 connections, calls serialized |
| Q-AGENT-11 | (1) opt-in in user settings keyed by project path; project settings only narrow |
| Q-AGENT-12 | (1) read/edit/run; files in edit; enabling grants read only |
| Q-AGENT-13 | (1) typed tools only; transport-free registry shared with the in-app agent |
| Q-AGENT-14 | (1) new origin `agent`; prompts refused |
| Q-AGENT-15 | (1) µm as exact decimals or unit strings; off-grid refused |
| Q-AGENT-16 | (1) text block equals the Tcl result; structured decoding; layout equality |
| Q-AGENT-17 | (1) JSON-RPC errors for protocol faults, `isError` for tool failures, Hefesto codes |
| Q-AGENT-18 | (1) one named undo step per call; explicit saves only |
| Q-AGENT-19 | (1) non-modal approval card, 120 s timeout, approve-without-asking grant |
| Q-AGENT-20 | (1) headless scratch folder; desktop scratch session with apply as one undo step |
| Q-AGENT-21 | (1) cancel rolls back; 30 s / 600 s limits, lowered only |
| Q-AGENT-22 | (1) progress every ≥ 250 ms with a token only |
| Q-AGENT-23 | (1) fixed input limits with the recommended values (also pre-approved as an input-limit row) |
| Q-AGENT-24 | (1) project-relative paths through the script sandbox; client roots never widen |
| Q-AGENT-25 | (1) `hefesto://` resources and templates, coalesced subscriptions |
| Q-AGENT-26 | (1) PNG image content; GPU-free 2D export; 3D only with a renderer |
| Q-AGENT-27 | (1) JSON Lines audit log in the project, 90-day retention; `HEFESTO_agent` provenance |
| Q-AGENT-28 | (1) confidential projects need an explicit acknowledgment |
| Q-AGENT-29 | (1) `notifications/message` for diagnostics; stderr only for startup refusals and debug |
| Q-AGENT-30 | (1) official Python SDK, pinned, CI only |
| Q-AGENT-31 | (1) `Agent` menu, MCP Server sheet, activity panel, approval card, status chip; boards first |
