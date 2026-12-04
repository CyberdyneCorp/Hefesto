# Tasks

How this plan runs:
- **Section 1 is done.** Every decision this change cites was approved on 2026-12-04 under the user's standing rule (follow the recommendation). G0 passed at plan time.
- Gates and rounds follow design D1: R1 (scaffold, protocol core, registry, read and edit tools, DRC and extraction, resources, safety, the stdio CLI, transcripts and parity goldens, fuzz targets, the end-to-end test), R2 (desktop endpoint, scratch sessions, subscriptions, boards and screens, the SDK job, guide draft), R3 (LVS, simulation, routing, block placement, images, guide), R4 (perf, fuzz runs, exit). Tasks whose verification replays a Magic golden wait for G1-MAGIC; their unit tests do not.
- Each task ends with how it is verified.
- Workstreams edit only what design D3 assigns them. Shared files and the hooks H1–H4 get additive edits in their own commit (design D3 merge protocol). Nothing under `src/core/**/digital/**`, the digital-flow screens, `window_focus.hpp`, `main_window.*` or `shell.cpp` is touched (PRs #178 and #179).
- Unit tests carry `[cap:<capability>][req:<exact requirement heading>]`; every requirement of `agent-mcp-server` gets at least one.
- Every function stays at cognitive complexity 15 or below in the core (25 for the JSON-RPC method switch and the schema keyword switch) and 8–12 in view models, measured with the cognitive-complexity skill; irreducible functions are flagged in the pull request.
- Unimplemented paths return `CORE-NOTIMPL-013` (design D18) until their workstream lands; none remains at exit.
- Golden expected outputs from Magic and the SDK client run in CI only (`golden-capture.yml`), never locally.
- Every input the server reads (messages, arguments, URIs, cursors, the opt-in record, the endpoint descriptor and token line) gets a limit (Q-AGENT-23) and a fuzz target or a fuzzed path (design D17).

## 1. DECIDE (R0; gate G0)

- [x] 1.1 Resolve Q-AGENT-2 and -5 and raise and resolve Q-AGENT-7..31 with options and recommendations, recorded as approved 2026-12-04 under the user's standing rule; record the user's request as P-25. Verify every row cited by the deltas has a `Resolution:` line (`check_milestone_readiness.py` logic over the change's delta files) and `openspec validate --all --strict`.
- [x] 1.2 Write the spec deltas (`agent-mcp-server` ADDED, `agent-architecture` and `agent-model-providers` MODIFIED) and the MCP rows of `tests/golden/AGENT/CASES.md`. Verify `openspec validate m11-agent-mcp-server --strict`.

## 2. SCAFFOLD (R1)

- [x] 2.1 The `mcp` core area: `src/core/{include/hefesto,src}/mcp/` with the module skeletons and area-contract headers of design D3/D4, `sources.cmake`, `codes.cpp` with the codes of design D18, `mcp` in `HEFESTO_CORE_AREAS` and the test area list, the `CodeArea` row, `docs/diagnostics/codes/mcp.md`, the `CORE-NOTIMPL-013` row (next free code re-checked on origin/main), in its own commit. Verify the build on the three CI platforms, `check_core_includes.py` and the codes docs check.
  - As landed (round 1, branch m11-agent-mcp-server-round1-core): `src/core/{include/hefesto,src}/mcp/` with `mcp/sources.cmake` including each module's `sources.cmake` only when it exists (`json/ rpc/ server/ schema/ tools/` now; `resources/ safety/ scratch/`, `tools/{read,edit,run,image}/` and `tools/builtin.cpp` join without editing it); every D18 code written once in `mcp/codes.inc` with constants in `hefesto/mcp/codes.hpp`; `docs/diagnostics/codes/mcp.md`; `CORE-NOTIMPL-013` (main ends at -011, the digital flow's branches take -012). The area links nlohmann/json PUBLIC (the MCP value type is `ordered_json`). Shared-file lines (core area list, `CodeArea` row and array size, `area_codes.hpp`, `codes.md`, test area list) each in its own commit. `check_core_includes.py` and the code-table test pass on macOS; the three-platform build is CI's.
- [x] 2.2 `tests/unit/mcp/` with a smoke test that links the area. Verify the test runs in CI.
  - As landed (round 1, branch m11-agent-mcp-server-round1-core): `tests/unit/mcp/CMakeLists.txt` globs every `*_test.cpp` below it (except `shell/`) into `hefesto_mcp_tests`; `smoke_test.cpp` links the area and checks the code table and `CORE-NOTIMPL-013`.

## 3. PROTO: JSON, framing, JSON-RPC, lifecycle (R1; after 2)

- [x] 3.1 `parse_json` on nlohmann's SAX interface with the Q-AGENT-23 limits enforced while parsing (depth, string, array, members), numbers kept as source text, duplicate keys refused; `write_json_line` (one line, control characters and U+2028/U+2029 escaped). Verify unit tests per limit ("Deep nesting"), a round-trip test, and that no output contains a raw newline.
  - As landed (round 1, branch m11-agent-mcp-server-round1-core): `parse_json` on nlohmann's SAX interface with every limit enforced while reading; non-integer numbers kept as their source text (a binary value with subtype `N`, read through `number_text`/`is_number`, never a double); duplicate keys -32600 `MCP-PROTO-002`; limits met while reading answer -32700 with `MCP-LIMIT-001/002/003`. `write_json_line` escapes control characters and U+2028/U+2029 and replaces ill-formed UTF-8 with U+FFFD. Tests in `tests/unit/mcp/json/`.
- [x] 3.2 `LineSplitter` (4 MiB cap, discard to newline with one `MCP-LIMIT-001`, `\r` dropped, invalid UTF-8 → -32700) and the `Transport` interface; an in-memory transport for tests. Verify "Oversized line" with an allocation counter.
  - As landed (round 1, branch m11-agent-mcp-server-round1-core): `LineSplitter` (feed/finish/next_line; never holds more than the limit plus one `\r`), `is_valid_utf8`, `Transport` as `read_chunk()`/`write_line()` (the splitter enforces the line limit for every transport) and `MemoryTransport`. "Oversized line" checks the buffered bytes stay within the limit while 5 MiB are fed.
- [x] 3.3 JSON-RPC message model (request, notification, response; id forms; batch → one -32600 with `id` null) and the error builder with `data.code`. Verify "Batch refused" and the id tests.
  - As landed (round 1, branch m11-agent-mcp-server-round1-core): `RequestId`, `decode_message` (batch → one -32600 with `id` null; `jsonrpc` checked; ids as strings ≤ 256 bytes or integers within ±(2^53−1); notifications with invalid members get no answer; responses are ignored), `make_result`, `make_error` (always `data.code`, extra members such as `uri`), `rpc_code_of`.
- [x] 3.4 `Server` lifecycle and method table: `initialize` (fixed reply of Q-AGENT-8, `instructions` text), `notifications/initialized`, `ping`, `logging/setLevel` and `notifications/message`, unknown method and notification, request before or second `initialize`, duplicate ids, pagination cursors. Verify "Older protocol requested", "Request before initialize", MCP-PROTO-01..12.
  - As landed (round 1, branch m11-agent-mcp-server-round1-core): `Server` with the D6 method table; the `initialize` reply is fixed (2025-06-18 whatever was requested, the requested version in the audit record), `instructions` compiled in from `server/instructions.txt`; `tools/list` paged with opaque cursors; `resources/subscribe|unsubscribe` answer -32601 with `CORE-NOTIMPL-013` until task 8.4; `notifications/message` from `Server::log` (default level warning; kept until `initialize`). The transcript cases MCP-PROTO-01..12 are GOLDEN's (14.2); the unit tests cover the same behaviours.
- [x] 3.5 `CallQueue` (FIFO across connections, 64 per connection), the per-connection rate window, `notifications/cancelled` (queued, running, unknown, finished, `initialize`), deadlines with a watchdog, progress throttling (250 ms, strictly increasing, none after the response). Verify "Ping during a long call", "Time limit lowered" and MCP-PROTO-13..24 with a fake clock.
  - As landed (round 1, branch m11-agent-mcp-server-round1-core): `CallQueue` with `worker`, `manual` (desktop) and `immediate` (transcripts, fuzzing) modes, 64 per connection, a watchdog thread on the armed deadline, `close_connection`; the server's sliding rate window, `notifications/cancelled` (queued removed, running signalled, unknown/finished/`initialize` ignored, no response for a cancelled call), `ThrottledProgress` (250 ms, strictly increasing, closed before the response, none before `notifications/initialized`). Deadlines are also checked by `CallContext::stopped()` between commands. Fake-clock tests in `tests/unit/mcp/server/`.

## 4. TOOLS: registry, schemas, arguments, call path (R1; after 3.1)

- [x] 4.1 Hook H1 (own commit): `Origin::agent`, its name, sandboxed files for `agent` in the dispatcher, the prompt layer refusing to ask for `agent` and returning the question, and the refusal list of design D12 (`MCP-TOOL-008`). Verify unit tests in `tests/unit/mcp/` for each, and the existing command suites unchanged.
  - As landed (round 1, branch m11-agent-mcp-server-round1-core): `Origin::agent` and its name; `may_reach_host()` is false for it (one condition in `cmd/host_access.cpp`, which the dispatcher's script-file-system choice already uses, so `cmd/dispatcher.cpp` needed no condition of its own there); while an agent command runs the dispatcher installs `AgentPromptHost` (every question takes its default answer, a confirm declines, the command fails with `MCP-TOOL-007` naming the question); `refuse_for_agent()` in `cmd/host_access` refuses `shell`, `source`, `crash`, `quit`, `exit`, `tech load|revert|locked|unlocked` and every `pdk` subcommand except `root`, `list`, `info` (`MCP-TOOL-008`). The core, ui, undo, cell, script and script-binding suites pass unchanged.
- [x] 4.2 The JSON Schema subset validator (design D8) and the startup self-check of every registered schema. Verify "Schema mismatch" and a test that registers every tool.
  - As landed (round 1, branch m11-agent-mcp-server-round1-core): `schema::validate` and `schema::check_schema` (the D8 keywords plus the annotations `title`, `description`, `default`; fixed patterns for layer names, cell names and unit strings matched by hand); `Registry::add` and `Registry::self_check` check every input and output schema. The test that registers every built-in tool needs TOOLS' `register_builtin_tools` and is theirs.
- [x] 4.3 `Registry` (descriptors, listing by grant and registered commands, annotations), `CallContext`, `ToolResult`, `tcl_result_text` through `script/tcl/value_conversion.hpp`, the call path of design D8 with the audit hook and `run_with_undo_step` (mark, merge into `MCP <tool> (<client>)`, revert on cancel or deadline). Verify "No script path", "Digital tool absent without the digital flow", "One call, one step" (headless form) and "Cancelled edit is rolled back".
  - As landed (round 1, branch m11-agent-mcp-server-round1-core): `Registry` (`add`, `find`, `listed` by grant and registered commands, `describe` adding `timeout_s` to the input schema and `diagnostics` to the output schema, `call`, `self_check`), `call_deadline`, `CallContext::run` (origin `agent`), `ToolResult`/`to_json`, `tcl_result_text` (Tcl's string form through `script::to_tcl`), `run_with_undo_step` in `tools/undo_step.hpp` (merge into `MCP <tool> (<client>)`, provenance inside the step, rollback through the `undo` command on cancel or deadline). The undo log has no public call to drop the undone step, so a rolled-back call stays redoable until the next change (open item for the UNDO owner).
- [x] 4.4 Argument decoding (design D10): exact µm decimals, unit strings through `cmd::parse_distance`, rectangles, points, layers with aliases, cells, cursors and `limit`. Verify "Decimal read exactly", "Off-grid value refused", out-of-range and unknown-layer tests.
  - As landed (round 1, branch m11-agent-mcp-server-round1-core): `decode_length/point/rect/layers/cell/limit/cursor`, `format_microns`, `coordinate_json`; numbers and the `i`, `l`, `nm`, `um`, `mm`, `cm` strings are converted as exact rationals (`v·k·e/(10·s)`), so an off-grid string is refused too instead of rounded; `g` strings go through `cmd::parse_distance`. The functions take `cmd::CoordinateUnits` (from `editor::coordinate_units`) instead of the technology.
- [x] 4.5 `fuzz_mcp_arguments` (every tool's schema; in-memory session and file system). Verify a 10-minute local run with no crash, leak or timeout.
  - As landed (round 1, branch m11-agent-mcp-server-round1-tools): `tests/fuzz/fuzz_mcp_arguments.cpp`: up to 6 `tools/call` lines per input (first byte picks the tool, the rest is the arguments JSON) through `Registry::call` with every class granted, on a fresh in-memory session with a small technology, an edit cell and an in-memory file system; seeds in `tests/fuzz/corpus/fuzz_mcp_arguments/`. Seed replay and 3,000 locally mutated inputs ran without a crash; the 10-minute libFuzzer run is a CI item (no libFuzzer with Apple clang). Registered in `tests/fuzz/CMakeLists.txt` and the nightly job by the TOOLS root.

## 5. READ tools (R1; after 4.3)

- [x] 5.1 `session_info`, `list_cells`, `cell_info`, `hierarchy`, `list_layers` with paging and output schemas. Verify "Tool list of a read grant" and MCP-TOOL-01..05 (script parity, both `magic-compat` settings).
  - As landed (round 1, branch m11-agent-mcp-server-round1-tools): `mcp/tools/read/read_tools.cpp` and `views.cpp`, descriptors in `mcp/tools/catalogue/read.cpp` with fully specified output schemas; paging with `Cursor` keys (1,000 default, 10,000 max). `cell_info` text is the Tcl list `bbox {...} ports {...} children {...}`; `hierarchy` gives parent-child edges. Tests: "Tool list of a read grant", every spec accepted by the registry, script parity of session_info, list_cells, cell_info children and list_layers with magic-compat ON and OFF.
- [x] 5.2 `tech_rules`: the compiled rule table of Q-AGENT-2 from the loaded DRC style (widths, spacings, enclosures, areas in exact µm with why-texts; other rules by kind), shared with `hefesto://tech/rules`. Verify a sky130A test against the DRC style's metal1 width and spacing ("Rule values provided") and MCP-TOOL-06.
  - As landed (round 1, branch m11-agent-mcp-server-round1-tools): `mcp/tools/read/rule_table.cpp`: width, spacing, enclosure and area rows from the compiled style (the selection of DRCGetDefaultLayer*, keeping the why index) and other rules by kind, exact µm from the output scale; `rules_json` serves the tool and `hefesto://tech/rules`. Tests: sky130A metal1 width and spacing 0.14 µm with met1.1/met1.2 why-texts, the test technology's table, exact decimals.
- [x] 5.3 `query_region`, `list_labels`, `get_selection`, `drc_why`, `drc_count`. Verify MCP-TOOL-07..11 (`query_region` against the saved `.mag` records clipped to the region).
  - As landed (round 1, branch m11-agent-mcp-server-round1-tools): query_region (paint per plane clipped to the region, labels, instances; TSV in µm), list_labels, get_selection (`what -list`), drc_why (`box values <r>; drc listall why`, box restored) and drc_count (`drc list count total`; the list forms because `drc why` and `drc count total` print and return an empty Tcl result, proposed Q-AGENT-40). Tests: query_region records, clipping, layers, paging and a foreign cursor; drc_why and drc_count parity.

## 6. EDIT tools (R1; after 4.3)

- [x] 6.1 `open_cell`, `edit_cell`, `new_cell`, `set_box`, `select`. Verify MCP-TOOL-12..16.
  - As landed (round 1, branch m11-agent-mcp-server-round1-tools): open_cell (`load <cell> -fail`), edit_cell (`edit <instance>` or `load <cell> -fail`), new_cell, set_box (`box values <r>; box values`), select (area, cell, clear). Parity tests in both magic-compat settings.
- [x] 6.2 `paint`, `erase` (10,000 rectangles), `label` (1,000), `port`. Verify "Paint parity" and MCP-TOOL-17..20, both `magic-compat` settings.
  - As landed (round 1, branch m11-agent-mcp-server-round1-tools): paint and erase (rectangles decoded before any command runs; 10,000 by the schema), label (short or long form), port (`port <label> make [index] [dirs]`, then class and use). Cell-scoped tools act on the edit cell only (MCP-TOOL-010, proposed Q-AGENT-41). Tests: "Paint parity", "Decimal read exactly", "Off-grid value refused", unknown layer, "One call, one step" (headless), parity of erase, label and port in both settings.
- [x] 6.3 `copy`, `move`, `delete`, `place_instance`, `undo`, `redo`. Verify MCP-TOOL-21..26.
  - As landed (round 1, branch m11-agent-mcp-server-round1-tools): copy, move, delete (selection object: area, cell or current), place_instance (`box values <at> <at>; getcell <child> [orientation]; identify <id>`), undo and redo (`undo <n>`, `redo <n>`; one MCP call is one step). Parity tests in both settings.
- [x] 6.4 `save_cell` with `overwrite` (no prompt; `MCP-TOOL-007` otherwise), atomic writes through the sandboxed file system, `HEFESTO_agent` provenance on changed cells. Verify "Prompting command", "Escape through a link", MCP-TOOL-27 and a provenance test.
  - As landed (round 1, branch m11-agent-mcp-server-round1-tools): save_cell: project-relative paths only (MCP-ARG-001 for absolute or `..`; the sandboxed file system checks links), MCP-TOOL-007 for an existing file without `overwrite`; with it the old file is moved aside before `save` and restored if the save fails, since hook H1 answers no question of an agent command (open item: an explicit-answer API). No cell is reported changed by a save (proposed Q-AGENT-43). Provenance is SAFETY-CLI's hook. Tests: "Prompting command: save_cell without overwrite", overwrite of another file, paths outside the project.

## 7. RUN-A: DRC and extraction (R1; after 4.3)

- [x] 7.1 `drc_check` (check, catchup, count, paged `listall why`), cancellable and with progress. Verify "DRC count parity", "Cancelled DRC leaves no trace" and MCP-TOOL-28..30.
  - As landed (round 1, branch m11-agent-mcp-server-round1-tools): drc_check: `box values <region or bbox>; drc check; drc catchup; drc list count total; drc listall why`, paged by why group, progress (1..3) after each command that succeeded, stops between commands on cancel. Tests: "DRC count parity" (three spacing violations), parity in both settings, paging, "Cancelled DRC leaves no trace: drc_check stops between its commands" (layout and undo position unchanged; the rolled-back step stays as a redo step in the TOOLS root's rollback, open item), progress reports.
- [x] 7.2 `extract` (`extract all`, `ext2spice` options, netlist inline up to 1 MiB, the rest as a resource link), output files under the project's extraction folders. Verify MCP-TOOL-31..33.
  - As landed (round 1, branch m11-agent-mcp-server-round1-tools): extract: `extract all`, then `ext2spice <option> <value>` per option and `ext2spice`; `<cell>.spice` read through the sandboxed file system, inline up to 1 MiB, the rest cut behind a `file:` resource link with an MCP-LIMIT-008 warning. Test: `netlist none` on the test technology; the sky130A extraction is covered by MCP-E2E/MCP-TOOL-31..33 in CI.
- [ ] 7.3 Replay MCP-MAGIC-01..08 after G1-MAGIC. Verify the replay job.

## 8. RES: resources (R1; subscriptions R2)

- [x] 8.1 `Catalogue`: `hefesto://session`, `tech`, `tech/layers`, `tech/rules`, `cells` (paged), reusing the read tools' functions. Verify MCP-TOOL-34..36 and the resource transcripts in MCP-PROTO.
  - As landed (round 1, branch m11-agent-mcp-server-round1-tools): `mcp/resources/catalogue.cpp`: `Catalogue` implements `ResourceProvider`; hefesto://session, tech, tech/layers, tech/rules and cells (paged with `?cursor=&limit=`), reusing the read tools' views. Tests: listing pages, each resource, tech/rules equal to the tool's structured content.
- [x] 8.2 Templates `hefesto://cell/{name}`, `drc/{cell}`, `lvs/{cell}` (empty until R3's LVS tool records results), `diagnostics/{code}`; -32002 for unknown URIs. Verify "Unknown cell resource".
  - As landed (round 1, branch m11-agent-mcp-server-round1-tools): Templates cell/{name}, drc/{cell} (error tiles as last checked, first 1,000 boxes), lvs/{cell} (result null until round 3), diagnostics/{code} (text/plain); unknown URIs, cells, escapes and query parameters answer MCP-RES-001. Test: "Unknown cell resource".
- [x] 8.3 `fuzz_mcp_uri` (URIs, templates, cursors). Verify a 10-minute local run.
  - As landed (round 1, branch m11-agent-mcp-server-round1-tools): `tests/fuzz/fuzz_mcp_uri.cpp`: each input line read as a URI, used as a resources/list key, decoded as a cursor of every kind and passed as the cursor of list_cells and query_region; seeds in `tests/fuzz/corpus/fuzz_mcp_uri/`. Seed replay and 3,000 mutated inputs ran clean; the 10-minute run is a CI item.
- [ ] 8.4 (R2) Subscriptions with the 500 ms coalescing and `list_changed` on cell create, delete and rename, driven by the post-command changed-cell list. Verify "Subscribed cell changes".

## 9. SAFETY: opt-in, grant, limits, audit (R1)

- [x] 9.1 Hook H2 (own commit): project setting names `mcp-disabled`, `mcp-allowed-classes`, `confidential`; user setting names `mcp-optins`, `mcp-audit-retention-days`. Verify the settings tests and `help`/settings listing.
  - As landed (round 1, branch m11-agent-mcp-server-round1-safety-cli): constants `kMcpDisabled`, `kMcpAllowedClasses`, `kConfidential` (project layer, narrowing only) and `kMcpOptins`, `kMcpAuditRetentionDays` (user layer; built-in 90) in `app/settings_layers.hpp`, the default in `install_builtin_defaults`. They are string settings of the layered stack, not typed `settings::setting_names()` booleans, so `setting` (an agent-reachable command) neither lists nor changes them and the project settings JSON is unchanged; the app settings suite passes.
- [x] 9.2 `load_optin`/`save_optin` (user settings only; 64 KiB cap per record, malformed record treated as disabled with a warning), `compute_grant`, `check_start`, `is_confidential` (project setting; the PDK manager mark read when it exists). Verify "Opt-in in a downloaded project is ignored", "Project narrows the grant", "Edit not granted", "Confidential without acknowledgment".
  - As landed (round 1, branch m11-agent-mcp-server-round1-safety-cli): `mcp/safety/optin.{hpp,cpp}`: `load_optin` reads only `SettingLayer::user` (a record in the project or session layer is ignored); `save_optin` rewrites the preferences file keeping every other user setting; `optin_key` is the canonical path. `compute_grant` intersects the opt-in classes, `mcp-allowed-classes` of every layer that sets it (malformed: nothing) and `--allow`; nothing is granted before enabling. `check_start` gives -001, then -003 (`mcp-disabled` on in any layer, or an empty intersection with the project), then -002; `is_confidential` is `confidential` on in any layer or the PDK mark argument (the PDK manager keeps no mark yet). The acknowledgment is stored only for a confidential project and cleared at start when the project is no longer confidential.
- [x] 9.3 Path sandboxing through the project's `SandboxPolicy` and `SandboxedFileSystem`; `file://` URIs; client roots ignored. Verify "Escape through a link", `..` and absolute-path tests.
  - As landed (round 1, branch m11-agent-mcp-server-round1-safety-cli): `mcp/safety/paths.{hpp,cpp}`: `resolve_tool_path` (relative to the project, absolute, `file:///` and `file://localhost/` URIs percent-decoded) checked by `script::SandboxFilesystem` with the project policy, links resolved, writes need a writable root; MCP-ARG-001 otherwise. Client roots are never an input. Agent commands themselves go through the dispatcher's sandboxed script file system (hook H1); `hefesto-cli mcp` runs with the project folder as working directory.
- [x] 9.4 `AuditLog` (JSON Lines, truncation, rotation at 64 MiB, retention pruning at start, refusal at start, edit and run stopped after a later write failure). Verify "Record of a paint" and the rotation and failure tests.
  - As landed (round 1, branch m11-agent-mcp-server-round1-safety-cli): `AuditLog` implements CORE's `AuditSink` (`append(AuditRecord)`, `writable()`): `<project>/.hefesto/mcp/audit/<UTC date>.jsonl`, argument strings cut to 4 KiB and records to 64 KiB (`truncated`), rotation to `<date>.<n>.jsonl` at 64 MiB, files past `mcp-audit-retention-days` deleted at open, a `session-start` record whose failure refuses the start (MCP-SAFETY-004), `writable()` false after a failed write so the registry refuses edit and run. `agent_provenance_hook()` sets `HEFESTO_agent` (`v1:client=…;session=…;time=…;provider=;model=`) through `db::change_property` inside the merged step. The records carry no client version: the core's `AuditRecord` has none (open item).
- [x] 9.5 "Technology reload is not a tool" and the side-channel refusal list. Verify MCP-SAFE-01..10.
  - As landed (round 1, branch m11-agent-mcp-server-round1-safety-cli): tests that the registry refuses tools running `source`, `shell`, `quit`, `exit`, `crash` (MCP-TOOL-008) and that `tech load|revert` and `pdk install|remove|enable` are refused to origin `agent`; "Technology reload is not a tool" at the server is CORE's test. `setting set` is not on the H1 refusal list (open item for CORE). The MCP-SAFE-01..10 replays are GOLDEN's and run in CI.

## 10. CLI: headless stdio (R1; after 3, 4, 9)

- [x] 10.1 Hook H3 (own commit): `mcp` as the first word of `hefesto-cli` dispatches to `run_mcp`; `--help` lists it. Verify the options tests.
  - As landed (round 1, branch m11-agent-mcp-server-round1-safety-cli): `is_mcp_command` in `options.{hpp,cpp}`, one dispatch line in `app.cpp` (`run_mcp(args.subspan(1), err)`), one usage line in `--help`. `mcp` after any option is still a script name.
- [x] 10.2 `hefesto-cli mcp --project <dir> [--allow] [--scratch] [--log-level] [--trust-pdk]`: session setup, `StdioTransport`, signals, exit statuses 0/1/2 with one standard-error line for refusals, unsaved cells recorded at exit. Verify "Clean end of input", "Not enabled", and a test that nothing but MCP lines reaches standard output while a command prints.
  - As landed (round 1, branch m11-agent-mcp-server-round1-safety-cli): `src/cli/mcp_stdio.{hpp,cpp}`: start checks before any session (one stderr line, status 2), audit log open, the headless session (project, technology, PDK scripts with `--trust-pdk`, no network fetcher), `StdioTransport` (64 KiB `read_chunk` with a self-pipe that SIGTERM/SIGINT and `close_input` use; whole writes retried on EINTR; SIGPIPE ignored), fd 1 moved to /dev/null (stderr with `--log-level debug`) while serving and Tcl `puts` of startup files routed to the debug stream, a `CallQueue` worker, `exit` audit record with `cells_discarded`. A folder without `hefesto.project` is served as a plain folder. With the tools branch merged it serves `register_builtin_tools` and `resources::Catalogue` (the connection's grant). Tests: "Not enabled", "Clean end of input", SIGTERM, the transport, and `mcp_stdio_smoke.sh` through pipes.
- [x] 10.3 `hefesto-cli mcp enable|disable|status` (data categories printed; confirmation on a terminal, `--yes` otherwise; `--classes`, `--approve-without-asking`, `--acknowledge-confidential`). Verify CLI tests for each.
  - As landed (round 1, branch m11-agent-mcp-server-round1-safety-cli): `enable` (prints the readable data; `--yes` needed off a terminal, else a y/N question; `--classes` default `read`; `--approve-without-asking`; `--acknowledge-confidential`), `disable`, `status` (record, granted classes, confidential state, whether the server may start). `--attach` (round 2) answers CORE-NOTIMPL-013 with status 2.
- [x] 10.4 Headless `--scratch` (redirecting file system, design D15). Verify "Headless scratch save".
  - As landed (round 1, branch m11-agent-mcp-server-round1-safety-cli): `mcp/scratch/RedirectingFileSystem` (writes under the project to `.hefesto/mcp/scratch/<session>/<rel>`, reads from there when present, project files never changed, moved or removed) wraps the sandboxed script file system with `--scratch` (`Dispatcher::set_script_files`). Session ids `<UTC>Z-<8 hex>`. A project file the session removes or moves away is hidden from it (so `save_cell` with `overwrite`, which moves the old file aside, works in scratch mode; regression test). "Headless scratch save" is a unit test of the file system and an end-to-end CLI test (`new_cell`, `save_cell` into `.hefesto/mcp/scratch/<session>/lib/inv.mag` with `HEFESTO_agent`).

## 11. ENDPOINT: desktop Unix socket and attach (R2)

- [ ] 11.1 `platform_posix::LocalSocketListener` and `connect_local`: directory and socket modes, ownership check, `sun_path` fallback, peer uid, token line with 4 KiB cap and 5 s timeout, backlog and the 4-connection cap. Verify unit tests on Linux and macOS, "Wrong token", and MCP-DESK-01 ("No listening network socket").
- [ ] 11.2 `McpEndpoint` in the desktop shell: enable and disable from the sheet, descriptor `<pid>.json` with the token, stale descriptor cleanup, connections served by `Server` with the desktop `CallQueue` drained on the command thread between user commands. Verify MCP-DESK-02..04 with a fake UI loop.
- [ ] 11.3 `hefesto-cli mcp --attach [--project]` bridge. Verify an end-to-end test that drives a headless test host exposing the endpoint, and `MCP-ENDPOINT-005` with no session.

## 12. SCRATCH: desktop scratch sessions (R2; after 11.2)

- [ ] 12.1 `ScratchSession` (own `EditorState`, copied cells, read-only references), Apply as one native undo event, Discard. Verify "Apply as one undo step" and a test that the user's undo history is unchanged before Apply.

## 13. RUN-B: LVS, simulation, routing, blocks, images (R3)

- [ ] 13.1 `lvs` (results recorded for `hefesto://lvs/{cell}`). Verify MCP-RUN-01..03.
- [ ] 13.2 `simulate` through `sim` (bounded output, cancellation, progress). Verify MCP-RUN-04..06.
- [ ] 13.3 `route` through `iroute route`. Verify MCP-RUN-07..08 against the script and the LEG-MZ captures.
- [ ] 13.4 `place_block` through `block place`, listed only when registered (after PR #178 merges; otherwise deferred with the row kept). Verify MCP-RUN-09.
- [ ] 13.5 `view_image` (view export PNG), `plot_image` (`plot pnm` to PNG), `view3d_image` (offscreen 3D or `MCP-TOOL-011`), `path` argument as an edit, the 4,096-pixel and 16 MiB limits. Verify "Headless view image" and MCP-RUN-10..12.

## 14. GOLDEN: transcripts, parity, captures, SDK

- [ ] 14.1 (R1) `tools/golden/authoring/mcp_cases.py` generating `tests/golden/AGENT/mcp/` cases (transcripts as JSON Lines with expected lines, parity scripts, fixtures on sky130A and a minimal technology), and the `mcp_transcript` comparator with self-tests. Verify `python3 -m tools.golden.compare --self-test` and that the script regenerates the cases with no diff.
- [ ] 14.2 (R1) MCP-PROTO-01..24 hand-derived from the MCP 2025-06-18 and JSON-RPC 2.0 texts, each line annotated with the specification section it follows. Verify the replay on the three platforms.
- [ ] 14.3 (R1) The scripted client `tools/golden/mcp_client/` (plain Python, standard library only) and MCP-E2E-01..04 driving `hefesto-cli mcp` end to end (open, rules, paint, DRC, fix, extract, save, undo, cancel). Verify the replay in CI.
- [ ] 14.4 (R1) The MCP capture step in `golden-capture.yml` running Magic 8.3.694 on the equivalent scripts of MCP-MAGIC-01..08 (gate G1-MAGIC). Verify three identical capture runs.
- [ ] 14.5 (R2) The `mcp-sdk` job: `[tools.mcp-python-sdk]` in `pins.toml` (version and hash, MIT), MCP-SDK-01..08 driving `hefesto-cli mcp` (gate G1-SDK), run on schedule, on demand and on pull requests touching `src/core/**/mcp/**`. Verify `tests/test_pins.py` and a dispatch run.
- [ ] 14.6 (R2) MCP-DESK-01..10 and MCP-SAFE-11..14. Verify the replay.
- [ ] 14.7 (R3) MCP-RUN-01..12. Verify the replay.

## 15. INTEGRATION: spec sync (R1)

- [ ] 15.1 When round 1 merges: sync the deltas into `openspec/specs/` (new `agent-mcp-server/spec.md` with its Purpose; the two amended capabilities), add `agent-mcp-server` to the M11 `**Capabilities:**` line of `docs/roadmap.md`, regenerate `docs/specs-index.md`. Verify `openspec validate --all --strict`, `check_roadmap_coverage.py`, `check_milestone_readiness.py --milestone M11` lists no `agent-mcp-server` entry.

## 16. FUZZ

- [ ] 16.1 (R1) `fuzz_mcp_framing`, `fuzz_mcp_json`, `fuzz_mcp_messages`, `fuzz_mcp_arguments` registered in `tests/fuzz/CMakeLists.txt` and the nightly job, with seeds from the MCP-PROTO transcripts. Verify 10-minute local runs.
  - As landed (round 1, branch m11-agent-mcp-server-round1-core), partly: `fuzz_mcp_framing`, `fuzz_mcp_json`, `fuzz_mcp_messages` with seed corpora; all five MCP targets are listed in `tests/fuzz/CMakeLists.txt` (`fuzz_mcp_arguments` joins when TOOLS adds its source); the nightly job takes the MCP-PROTO transcripts as extra seeds when they exist and now runs on eight shards (four reached the 150-minute timeout). Seeds and 1,500 mutated inputs per target replay cleanly on macOS; the 10-minute libFuzzer runs are CI's.
- [ ] 16.2 (R1) `fuzz_mcp_uri` registered (task 8.3). Verify the nightly job lists it.
  - As landed (round 1, branch m11-agent-mcp-server-round1-core), partly: `fuzz_mcp_uri` is registered conditionally in `tests/fuzz/CMakeLists.txt`; the nightly job runs it once RES adds the source and its corpus.
- [ ] 16.3 (R4) Every D17 target 10 minutes in the nightly job with no finding. Verify the run id in the exit table.

## 17. DESIGN and SHELL (R2)

- [ ] 17.1 (DESIGN) `docs/design/mockups/AgentMCP.dc.html` with the forge components (design D19), rows in `docs/design/mockups/README.md` and `canvas.json`, `docs/design/m11-mcp-ui-conformance.md`. Verify the board renders in the design canvas; sign-off is the user's.
- [ ] 17.2 (SHELL) Hook H4 (own commit): the `Agent` menu with "MCP Server…", the "MCP Activity" panel registration, the status chip. The MCP Server sheet and its view model (enable, classes, approve without asking, scratch, confidential acknowledgment, attach line, clients with Disconnect). Verify view-model tests and a desktop smoke run on the Linux and macOS CI legs.
- [ ] 17.3 (SHELL) Approval card and its view model (summary text, Allow once, Allow for connection, Deny, 120 s countdown, queued calls), the canvas highlight of touched regions. Verify "User denies a paint", "Unattended card", "One call, one step" (desktop) and the frame-time test of design D20.
- [ ] 17.4 (SHELL) MCP Activity panel (from the audit log, filter, call detail, export range) and the scratch review (changed cells, side by side, Apply, Discard). Verify view-model tests and the conformance table rows.

## 18. DOCS (R2, R3)

- [ ] 18.1 (R2) `docs/guides/mcp.md` draft: enabling a project, connecting Claude Code (`claude mcp add hefesto -- hefesto-cli mcp --project <dir>`) and other stdio clients, attaching to the desktop, classes and approval, scratch mode, audit log, confidential projects, limits and errors, troubleshooting. Verify the docs link check.
- [ ] 18.2 (R3) Guide complete with the R3 tools, image results and a worked example (fix the DRC errors of a cell); README link. Verify the docs link check.

## 19. PERF (R4)

- [ ] 19.1 `bench/mcp/` workloads of design D20 (pipelined client, large cell generator, cancel-latency probe) and the `mcp-bench` job in `perf.yml`. Verify the job runs and records baselines.
- [ ] 19.2 Meet the D20 gates on the runner; the M3 Pro rows are run by the user. Verify the `perf.yml` run id and the user's numbers in the exit table.

## 20. INTEGRATION and exit (R4)

- [ ] 20.1 Retire `CORE-NOTIMPL-013` (row reads "Retired in M11, never reused"). Verify grep finds no use.
- [ ] 20.2 Exit table of design D21 in `docs/roadmap.md` (M11 MCP lines), CHANGELOG, README feature line, `docs/specs-index.md` regenerated; requirement coverage of `agent-mcp-server`. Verify every D21 row is met or marked as the user's item.
- [ ] 20.3 Archive the change after the exit table is met and the user's items (design sign-off, manual Claude Code sessions on Linux and macOS, M3 Pro numbers) are done. Verify `openspec validate --all --strict`.

## Parallel workstreams per round

| Round | Parallel workstreams |
|---|---|
| R1 | SCAFFOLD first (2); then PROTO (3) ∥ TOOLS (4) ∥ SAFETY (9); then READ (5) ∥ EDIT (6) ∥ RUN-A (7) ∥ RES (8.1–8.3); CLI (10) after 3, 4 and 9; GOLDEN 14.1–14.4 ∥ FUZZ 16.1–16.2 throughout; INTEGRATION 15.1 at the merge |
| R2 | ENDPOINT (11) ∥ DESIGN (17.1); SCRATCH (12) after 11.2; SHELL (17.2–17.4) after 17.1 and 11.2; RES 8.4; GOLDEN 14.5–14.6; DOCS 18.1 |
| R3 | RUN-B 13.1 ∥ 13.2 ∥ 13.3 ∥ 13.5; 13.4 after PR #178; GOLDEN 14.7; DOCS 18.2 |
| R4 | PERF (19) ∥ FUZZ 16.3; INTEGRATION (20) last |

## Exit check

Design D21 lists every item and its evidence. The user's items are the design review sign-off of `AgentMCP.dc.html`, the manual Claude Code sessions (headless and attached) on Linux and macOS, and the M3 Pro performance numbers.
