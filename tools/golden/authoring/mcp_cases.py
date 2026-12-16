#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Writes the MCP golden cases of tests/golden/AGENT/CASES.md (m11-agent-mcp-server design D16, tasks 14.1-14.4).

Output (every file is generated; regenerating gives no difference, ``--check`` verifies it):

``tests/golden/AGENT/mcp/proto/MCP-PROTO-NN.jsonl``
    Hand-derived transcripts (``hefesto.mcp-transcript/1``, compare/mcp_transcript.py) of the protocol
    core, each expected line annotated (``ref``) with the section of the MCP 2025-06-18 or JSON-RPC 2.0
    text it follows and the decision that fixes Hefesto's choice. 19..23 are for the fake-clock harness
    of ``tests/unit/mcp`` (a stub tool ``test_wait``, README.md); the others run through ``hefesto-cli``.
    The CORE workstream also uses this directory as the seed corpus of the protocol fuzz targets.
``tests/golden/AGENT/mcp/tool/MCP-TOOL-NN.{jsonl,tcl}``
    Script-parity cases (Q-AGENT-16): each tool of round 1 on the sky130A fixture, with the equivalent
    Tcl script of design D9; replayed with ``magic-compat`` on and off.
``tests/golden/AGENT/mcp/safe/MCP-SAFE-NN.jsonl``
    Hand oracles of the safety rules (opt-in, grant, side channels, prompts, sandbox, scratch, audit,
    confidential projects), headless.
``tests/golden/AGENT/mcp/e2e/MCP-E2E-NN.{jsonl,tcl}``
    End-to-end sessions on sky130A driven by the scripted client (tools/golden/mcp_client/).
``tests/golden/AGENT/mcp/run/MCP-RUN-NN.{jsonl,tcl}``
    The round-3 tools (tasks 13.1-13.5, 14.7): lvs, simulate, route (Magic's LEG-MZ captures), place_block
    and the image tools, against their equivalent scripts; images by size and PNG equality.
``tests/golden/AGENT/mcp/desk/MCP-DESK-NN.jsonl``, ``tests/golden/AGENT/mcp/safe/MCP-SAFE-11..14.jsonl``
    The desktop endpoint's hand oracles (task 14.6), written by tools/golden/mcp_client/desk.py and included
    here byte for byte so ``--check`` covers every file under tests/golden/AGENT/mcp/.
``tests/golden/AGENT/mcp/fixtures/{minimal,sky130A,scmos}/``
    The fixture projects (``fixture.json`` lists the PDK inputs staged at replay time).
``tests/golden/AGENT/cases/MCP-MAGIC-NN/``
    Ordinary golden cases (case.toml, input/commands.tcl): the equivalent scripts of tool sequences that
    build layout, captured from Magic 8.3.694 in CI (gate G1-MAGIC) and replayed by tools/golden/replay.py.

Usage:
    python3 tools/golden/authoring/mcp_cases.py            # write every file
    python3 tools/golden/authoring/mcp_cases.py --check    # fail when the committed files differ
    python3 tools/golden/authoring/mcp_cases.py --dispatch # print the golden-capture.yml dispatch
    python3 tools/golden/authoring/mcp_cases.py --ci-capture cases.txt --image hefesto-golden:ci
"""
from __future__ import annotations

import argparse
import base64
import filecmp
import hashlib
import importlib.util
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import tomllib
from dataclasses import dataclass, field
from decimal import Decimal
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import casegen  # noqa: E402
from casegen import GOLDEN, REPO, Spec  # noqa: E402
from common import pdk_tech_externals, sky130_cell_external  # noqa: E402

CAPABILITY = "agent-mcp-server"
DRIVER = "mcp_cases.py"
MCP_DIR = GOLDEN / "AGENT" / "mcp"
MAGIC_CASES = GOLDEN / "AGENT" / "cases"
FORMAT = "hefesto.mcp-transcript/1"
PROTOCOL = "2025-06-18"
INV = "sky130_fd_sc_hd__inv_1"
CLIENT = {"name": "hefesto-golden", "version": "1"}

# Sections of the reference texts (each expected line names the one it follows).
LIFECYCLE = "MCP 2025-06-18 basic/lifecycle"
BASIC = "MCP 2025-06-18 basic (Messages)"
TRANSPORT = "MCP 2025-06-18 basic/transports (stdio)"
PING = "MCP 2025-06-18 basic/utilities/ping"
CANCEL = "MCP 2025-06-18 basic/utilities/cancellation"
PROGRESS = "MCP 2025-06-18 basic/utilities/progress"
LOGGING = "MCP 2025-06-18 server/utilities/logging"
PAGINATION = "MCP 2025-06-18 server/utilities/pagination"
TOOLS = "MCP 2025-06-18 server/tools"
RESOURCES = "MCP 2025-06-18 server/resources"
RPC_REQUEST = "JSON-RPC 2.0 section 4 (Request object)"
RPC_NOTIFY = "JSON-RPC 2.0 section 4.1 (Notification)"
RPC_ERROR = "JSON-RPC 2.0 section 5.1 (Error object)"
RPC_BATCH = "JSON-RPC 2.0 section 6 (Batch); MCP 2025-06-18 changelog (batching removed)"


# ---- message builders ------------------------------------------------------------------------

def req(rid, method: str, params: dict | None = None) -> dict:
    message = {"jsonrpc": "2.0", "id": rid, "method": method}
    if params is not None:
        message["params"] = params
    return message


def note(method: str, params: dict | None = None) -> dict:
    message = {"jsonrpc": "2.0", "method": method}
    if params is not None:
        message["params"] = params
    return message


def ok(rid, result) -> dict:
    return {"jsonrpc": "2.0", "id": rid, "result": result}


def err(rid, code: int, data_code: str, extra: dict | None = None) -> dict:
    data = {"code": data_code, **(extra or {})}
    return {"jsonrpc": "2.0", "id": rid,
            "error": {"code": code, "message": {"$type": "string"}, "data": {"$subset": data}}}


def err_any(rid, codes: list[int], data_code: str) -> dict:
    return {"jsonrpc": "2.0", "id": rid, "error": {"code": {"$in": codes}, "message": {"$type": "string"},
                                                    "data": {"$subset": {"code": data_code}}}}


def tool_ok(rid, text=None) -> dict:
    """A successful ``tools/call`` result; ``text`` (a pattern) is the first content block's text."""
    result: dict = {"isError": {"$optional": False}}
    result["content"] = {"$prefix": [{"type": "text", "text": text}]} if text is not None else {"$type": "array"}
    return ok(rid, {"$subset": result})


def tool_error(rid, code: str) -> dict:
    """An ``isError`` result whose first text block names the Hefesto code (Q-AGENT-17)."""
    first = {"type": "text", "text": {"$regex": f"(?s).*{code}.*"}}
    return ok(rid, {"$subset": {"isError": True, "content": {"$prefix": [first]}}})


def call(rid, name: str, arguments: dict, token=None) -> dict:
    params: dict = {"name": name, "arguments": arguments}
    if token is not None:
        params["_meta"] = {"progressToken": token}
    return req(rid, "tools/call", params)


def send(message, ref: str | None = None) -> dict:
    return {"send": message, **({"ref": ref} if ref else {})}


def expect(pattern, ref: str, decision: str | None = None) -> dict:
    step = {"expect": pattern, "ref": ref}
    if decision:
        step["decision"] = decision
    return step


CAPABILITIES = {"tools": {"listChanged": True}, "resources": {"subscribe": True, "listChanged": True},
                "logging": {}}
INIT_RESULT = {"protocolVersion": PROTOCOL, "capabilities": CAPABILITIES,
               "serverInfo": {"name": "hefesto", "title": "Hefesto", "version": "$any"},
               "instructions": {"$type": "string"}}


def init_params(version: str = PROTOCOL, client: dict | None = None) -> dict:
    return {"protocolVersion": version, "capabilities": {}, "clientInfo": client or CLIENT}


def handshake(client: dict | None = None) -> list[dict]:
    """initialize (id 1), its fixed reply (Q-AGENT-8) and notifications/initialized."""
    return [send(req(1, "initialize", init_params(client=client))),
            expect(ok(1, INIT_RESULT), f"{LIFECYCLE}, Initialization", "Q-AGENT-8"),
            send(note("notifications/initialized"), f"{LIFECYCLE}, Initialization")]


def ping_ok(rid) -> list[dict]:
    return [send(req(rid, "ping")), expect(ok(rid, {}), PING)]


# ---- cases -----------------------------------------------------------------------------------

@dataclass
class Case:
    id: str
    title: str
    requirements: list[str]
    steps: list[dict]
    decisions: list[str] = field(default_factory=list)
    fixture: str = "minimal"
    harness: str = "cli"
    classes: str | None = "read"           # the opt-in written in setup (None: not enabled)
    setup: list[dict] = field(default_factory=list)
    server_args: list[str] = field(default_factory=list)
    project_settings: dict = field(default_factory=dict)
    after: list[dict] = field(default_factory=list)
    compat: str = "on"
    parity: dict | None = None
    script: str | None = None              # the equivalent Tcl script (parity cases)
    generate: list[dict] = field(default_factory=list)
    timeout_s: int | None = None
    ignore: list[str] | None = None
    same_json: list[dict] = field(default_factory=list)   # resource contents equal to a tool's structuredContent

    @property
    def family(self) -> str:
        return self.id.split("-")[1].lower()

    def header(self) -> dict:
        head = {"format": FORMAT, "id": self.id, "title": self.title, "capability": CAPABILITY,
                "requirements": self.requirements, "decisions": self.decisions, "harness": self.harness,
                "fixture": self.fixture, "compat": self.compat,
                "server_args": ["mcp", "--project", "{project}", *self.server_args]}
        setup = ([{"enable": {"classes": self.classes}}] if self.classes is not None else []) + self.setup
        optional = {"setup": setup, "project_settings": self.project_settings, "after": self.after,
                    "parity": self.parity, "generate": self.generate, "timeout_s": self.timeout_s,
                    "ignore": self.ignore, "same_json": self.same_json}
        head.update({k: v for k, v in optional.items() if v})
        return head

    def transcript(self) -> str:
        steps = list(self.steps)
        if not any("exit" in s for s in steps):
            steps.append({"exit": {"status": 0}, "ref": f"{TRANSPORT}; requirement \"Headless stdio server\""})
        return "".join(json.dumps(o, ensure_ascii=False) + "\n" for o in [self.header(), *steps])


PROTO_REQ = "Protocol version and capabilities"
ERR_REQ = "Errors and diagnostic codes"
LIMIT_REQ = "MCP input limits"
CANCEL_REQ = "Cancellation, time limits and progress"
ORDER_REQ = "Call ordering and concurrency"


def proto_cases() -> list[Case]:
    return [*_proto_lifecycle(), *_proto_framing(), *_proto_methods(), *_proto_fake_clock(), _proto_logging()]


def _proto_lifecycle() -> list[Case]:
    older = [send(req(1, "initialize", init_params("2025-03-26"))),
             expect(ok(1, INIT_RESULT), f"{LIFECYCLE}, Version Negotiation", "Q-AGENT-8"),
             send(note("notifications/initialized"))]
    operation = [*handshake(), *ping_ok(2), send(req(3, "tools/list")),
                 expect(ok(3, {"$subset": {"tools": {"$contains": [{"$subset": {"name": "session_info"}}]}}}),
                        f"{TOOLS}, Listing Tools", "Q-AGENT-13")]
    before = [send(req(1, "tools/list")),
              expect(err(1, -32600, "MCP-PROTO-005"), f"{LIFECYCLE}, Initialization (requests before the "
                     "initialize response); {RPC_ERROR}", "Q-AGENT-8"),
              send(req(2, "ping")), expect(ok(2, {}), f"{LIFECYCLE}, Initialization (ping allowed); {PING}"),
              send(req(3, "initialize", init_params())), expect(ok(3, INIT_RESULT), f"{LIFECYCLE}, Initialization")]
    second = [*handshake(), send(req(2, "initialize", init_params())),
              expect(err(2, -32600, "MCP-PROTO-005"), f"{LIFECYCLE}, Initialization; {RPC_ERROR}", "Q-AGENT-8")]
    return [
        Case("MCP-PROTO-01", "initialize with 2025-06-18: the fixed reply", [PROTO_REQ], handshake(), ["Q-AGENT-8"]),
        Case("MCP-PROTO-02", "initialize with an older version: answered with 2025-06-18", [PROTO_REQ], older,
             ["Q-AGENT-8"]),
        Case("MCP-PROTO-03", "notifications/initialized, then operation (ping, tools/list)", [PROTO_REQ],
             operation, ["Q-AGENT-8"]),
        Case("MCP-PROTO-04", "a request before initialize: -32600 MCP-PROTO-005; ping is allowed", [PROTO_REQ],
             before, ["Q-AGENT-8"]),
        Case("MCP-PROTO-05", "a second initialize: -32600 MCP-PROTO-005", [PROTO_REQ], second, ["Q-AGENT-8"]),
    ]


OVERSIZE = 5 * 1024 * 1024
BAD_UTF8 = b'{"jsonrpc":"2.0","id":2,"method":"ping","params":{"x":"\xff\xfe"}}\n'


def _proto_framing() -> list[Case]:
    batch = [*handshake(), send([req(2, "ping")], RPC_BATCH),
             expect(err(None, -32600, "MCP-PROTO-002"), RPC_BATCH, "Q-AGENT-8"),
             send([], RPC_BATCH), expect(err(None, -32600, "MCP-PROTO-002"), f"{RPC_BATCH} (empty array)"),
             {"expect_none": {"$subset": {"id": 2}}, "ref": RPC_BATCH}, *ping_ok(3)]
    parse = [*handshake(), {"send_text": '{"jsonrpc":"2.0","id":2,"method":"ping"'},
             expect(err(None, -32700, "MCP-PROTO-001"), f"{RPC_ERROR} (-32700; id null, section 5)", "Q-AGENT-17"),
             {"send_text": "42"}, expect(err(None, -32600, "MCP-PROTO-002"), f"{RPC_REQUEST}; {RPC_ERROR}"),
             *ping_ok(3)]
    oversize = [*handshake(),
                {"send_repeat": {"prefix": '{"jsonrpc":"2.0","id":2,"method":"ping","params":{"pad":"',
                                 "text": "a", "count": OVERSIZE, "suffix": '"}}\n'}},
                expect(err(None, -32700, "MCP-LIMIT-001"), f"{TRANSPORT}; {RPC_ERROR}", "Q-AGENT-23"),
                {"expect_none": {"$subset": {"id": 2}}, "ref": "requirement \"MCP input limits\""}, *ping_ok(3)]
    utf8 = [*handshake(), {"send_b64": base64.b64encode(BAD_UTF8).decode("ascii")},
            expect(err(None, -32700, "MCP-PROTO-001"), f"{TRANSPORT} (messages are UTF-8); {RPC_ERROR}",
                   "Q-AGENT-17"),
            {"expect_none": {"$subset": {"id": 2}}, "ref": TRANSPORT}, *ping_ok(3)]
    return [
        Case("MCP-PROTO-06", "ping when idle, string and integer ids", [PROTO_REQ],
             [*handshake(), *ping_ok("p-1"), send(req(3, "ping", {})), expect(ok(3, {}), PING)], ["Q-AGENT-8"]),
        Case("MCP-PROTO-07", "a batch array: one -32600 with id null; its elements not processed",
             [PROTO_REQ], batch, ["Q-AGENT-8"]),
        Case("MCP-PROTO-08", "parse error and a non-object message", [ERR_REQ], parse, ["Q-AGENT-17"]),
        Case("MCP-PROTO-09", "a 5 MiB line: -32700 MCP-LIMIT-001, then the next request is answered",
             [LIMIT_REQ], oversize, ["Q-AGENT-23"], timeout_s=120),
        Case("MCP-PROTO-10", "invalid UTF-8: -32700 MCP-PROTO-001", [ERR_REQ, LIMIT_REQ], utf8, ["Q-AGENT-17"]),
    ]


def _proto_ids() -> list[dict]:
    good = [0, -5, 9007199254740991, "x" * 256]
    bad = [9007199254740992, "y" * 257, None, 1.5, True]
    steps = [*handshake()]
    for rid in good:
        steps += [send(req(rid, "ping")), expect(ok(rid, {}), f"{BASIC}: id is a string or an integer")]
    for rid in bad:
        steps += [send(req(rid, "ping")),
                  expect(err(None, -32600, "MCP-PROTO-002"), f"{BASIC}: id MUST NOT be null; {RPC_ERROR}",
                         "Q-AGENT-23")]
    steps += [send({"id": 40, "method": "ping"}),
              expect(err_any({"$in": [40, None]}, [-32600], "MCP-PROTO-002"), f"{RPC_REQUEST} (jsonrpc MUST be "
                     "exactly \"2.0\")"),
              {"send_text": '{"jsonrpc":"2.0","id":7,"id":8,"method":"ping"}'},
              expect(err_any({"$in": [7, 8, None]}, [-32600], {"$regex": "MCP-PROTO-00[2-6]"}),
                     "design D6 (duplicate object keys refused)")]
    return steps


def _deep(depth: int) -> str:
    return '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"session_info","arguments":{"x":' + \
        "[" * depth + "]" * depth + "}}}"


def _proto_methods() -> list[Case]:
    unknown = [*handshake()]
    for rid, method in ((5, "prompts/list"), (6, "sampling/createMessage"), (7, "completion/complete")):
        unknown += [send(req(rid, method, {})),
                    expect(err(rid, -32601, "MCP-PROTO-003"), f"{RPC_ERROR} (-32601); {LIFECYCLE}, Capability "
                           "Negotiation (no prompts, completions or sampling)", "Q-AGENT-8")]
    ignored = [*handshake(), send(note("notifications/hefesto_unknown", {}), RPC_NOTIFY),
               send(note("notifications/roots/list_changed"), "Q-AGENT-24 (client roots never widen access)"),
               *ping_ok(2)]
    limits = [*handshake(), {"send_text": _deep(100)},
              expect(err_any({"$in": [2, None]}, [-32700, -32602], "MCP-LIMIT-002"), "requirement \"MCP input "
                     "limits\" (nesting depth 64)", "Q-AGENT-23"),
              {"send_repeat": {"prefix": '{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":'
                                         '"session_info","arguments":{"x":"', "text": "s", "count": 1024 * 1024 + 1,
                               "suffix": '"}}}\n'}},
              expect(err_any({"$in": [3, None]}, [-32700, -32600, -32602], "MCP-LIMIT-003"),
                     "requirement \"MCP input limits\" (string 1 MiB)", "Q-AGENT-23"),
              {"send_repeat": {"prefix": '{"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":'
                                         '"session_info","arguments":{"x":[', "text": "0,", "count": 100000,
                               "suffix": '0]}}}\n'}},
              expect(err_any({"$in": [4, None]}, [-32700, -32600, -32602], "MCP-LIMIT-003"),
                     "requirement \"MCP input limits\" (array 100,000 elements)", "Q-AGENT-23"),
              *ping_ok(5)]
    return [
        Case("MCP-PROTO-11", "unknown methods (prompts, sampling, completions): -32601", [PROTO_REQ, ERR_REQ],
             unknown, ["Q-AGENT-8", "Q-AGENT-17"]),
        Case("MCP-PROTO-12", "unknown notifications are ignored", [PROTO_REQ], ignored, ["Q-AGENT-8"]),
        Case("MCP-PROTO-13", "request id forms: valid and invalid ids, jsonrpc member, duplicate keys",
             [LIMIT_REQ, ERR_REQ], _proto_ids(), ["Q-AGENT-23", "Q-AGENT-17"]),
        Case("MCP-PROTO-14", "nesting depth, string and array limits", [LIMIT_REQ], limits, ["Q-AGENT-23"],
             timeout_s=120),
        *_proto_listing(),
    ]


def _proto_listing() -> list[Case]:
    paging = [*handshake(), send(req(2, "tools/list")),
              expect(ok(2, {"$subset": {"tools": {"$type": "array"}, "nextCursor": {"$absent": True}}}),
                     f"{TOOLS}, Listing Tools; {PAGINATION} (one page of fewer than 1,000 tools)", "Q-AGENT-23"),
              send(req(3, "tools/list", {"cursor": "not-a-cursor"})),
              expect(err(3, -32602, "MCP-PROTO-004"), f"{PAGINATION}, Error Handling (invalid cursor: -32602)"),
              send(req(4, "resources/list")),
              expect(ok(4, {"$subset": {"resources": {"$type": "array"}}}), f"{RESOURCES}, Listing Resources")]
    unknown_tool = [*handshake()]
    for rid, name in ((2, "eval"), (3, "tech_load"), (4, "shell")):
        unknown_tool += [send(call(rid, name, {"script": "exec ls"} if name == "eval" else {})),
                         expect(err(rid, -32602, "MCP-TOOL-001"), f"{TOOLS}, Error Handling (unknown tool: "
                                "protocol error -32602)", "Q-AGENT-13")]
    mismatch = [*handshake(), send(call(2, "paint", {"layer": 5})),
                expect(err(2, -32602, "MCP-TOOL-002"), f"{TOOLS}, Error Handling (invalid arguments)", "Q-AGENT-17"),
                send(call(3, "session_info", {"bogus": 1})),
                expect(err(3, -32602, "MCP-TOOL-002"), "design D8 (additionalProperties false)", "Q-AGENT-23"),
                send(req(4, "tools/call", {"arguments": {}})),
                expect(err(4, -32602, "MCP-PROTO-004"), f"{TOOLS}, Calling Tools (name required); {RPC_ERROR}")]
    return [
        Case("MCP-PROTO-15", "tools/list paging and an invalid cursor; resources/list", ["Tool catalogue", LIMIT_REQ],
             paging, ["Q-AGENT-13", "Q-AGENT-23"]),
        Case("MCP-PROTO-16", "tools/call of tools that do not exist (eval, tech_load, shell): -32602 MCP-TOOL-001",
             ["Tool registry shared with the layout agent", "Tool classes and allowlist"], unknown_tool,
             ["Q-AGENT-13", "Q-AGENT-12"]),
        Case("MCP-PROTO-17", "arguments that do not match the schema; missing tool name", [ERR_REQ], mismatch,
             ["Q-AGENT-17"], classes="read,edit"),
        Case("MCP-PROTO-18", "resources: list, templates, read, unknown URIs (-32002)", ["Resources"],
             _resource_steps(), ["Q-AGENT-25"]),
    ]


RESOURCE_URIS = ["hefesto://session", "hefesto://tech", "hefesto://tech/layers", "hefesto://tech/rules",
                 "hefesto://cells"]
TEMPLATES = ["hefesto://cell/{name}", "hefesto://drc/{cell}", "hefesto://lvs/{cell}", "hefesto://diagnostics/{code}"]


def _resource_steps() -> list[dict]:
    listed = {"$contains": [{"$subset": {"uri": uri}} for uri in RESOURCE_URIS]}
    templates = {"$contains": [{"$subset": {"uriTemplate": t}} for t in TEMPLATES]}
    contents = [{"uri": "hefesto://session", "mimeType": "application/json", "text": {"$type": "string"}}]
    steps = [*handshake(), send(req(2, "resources/list")),
             expect(ok(2, {"$subset": {"resources": listed}}), f"{RESOURCES}, Listing Resources", "Q-AGENT-25"),
             send(req(3, "resources/templates/list")),
             expect(ok(3, {"$subset": {"resourceTemplates": templates}}), f"{RESOURCES}, Resource Templates"),
             send(req(4, "resources/read", {"uri": "hefesto://session"})),
             expect(ok(4, {"$subset": {"contents": contents}}), f"{RESOURCES}, Reading Resources")]
    for rid, uri in ((5, "hefesto://cell/nosuchcell"), (6, "hefesto://nothing"), (7, "file:///etc/passwd")):
        steps += [send(req(rid, "resources/read", {"uri": uri})),
                  expect(err(rid, -32002, "MCP-RES-001", {"uri": uri}), f"{RESOURCES}, Error Handling "
                         "(-32002 resource not found, data.uri)", "Q-AGENT-25")]
    return steps


# The fake-clock harness (tests/unit/mcp, README.md): stub tool `test_wait` {"ticks": N}; each `clock` step
# advances the fake clock and lets the running stub call do one tick (progress `tick` of N, then a cancel check);
# a call whose ticks are done answers the text "waited N".
def tick(ms: int = 100) -> dict:
    return {"clock": {"advance_ms": ms}}


def wait_call(rid, ticks: int, token=None, timeout_s=None) -> dict:
    arguments = {"ticks": ticks, **({"timeout_s": timeout_s} if timeout_s is not None else {})}
    return send(call(rid, "test_wait", arguments, token))


def _proto_fake_clock() -> list[Case]:
    ping_during = [*handshake(), wait_call(2, 3), tick(), send(req(3, "ping")),
                   expect(ok(3, {}), f"{PING} (also during a call); requirement \"{ORDER_REQ}\"", "Q-AGENT-10"),
                   tick(), tick(), expect(tool_ok(2, "waited 3"), f"{TOOLS}, Calling Tools")]
    cancel_running = [*handshake(), wait_call(7, 5, "t7"), tick(),
                      send(note("notifications/cancelled", {"requestId": 7, "reason": "golden"}), CANCEL),
                      tick(), tick(), *ping_ok(8),
                      {"expect_none": {"$subset": {"id": 7}}, "ref": f"{CANCEL} (no response for a cancelled "
                                                                     "request)", "decision": "Q-AGENT-21"},
                      {"expect_progress": {"token": "t7", "for": 7, "min": 0, "max": 2}, "ref": PROGRESS}]
    cancel_other = [*handshake(), wait_call(10, 2), wait_call(11, 1),
                    send(note("notifications/cancelled", {"requestId": 11}), f"{CANCEL} (queued request)"),
                    send(note("notifications/cancelled", {"requestId": 999}), f"{CANCEL} (unknown id: ignore)"),
                    send(note("notifications/cancelled", {"requestId": 1}), f"{CANCEL} (initialize MUST NOT be "
                                                                            "cancelled: ignore)"),
                    tick(), tick(), expect(tool_ok(10, "waited 2"), f"{TOOLS}, Calling Tools"), *ping_ok(12),
                    send(note("notifications/cancelled", {"requestId": 10}), f"{CANCEL} (finished request: ignore)"),
                    *ping_ok(13), {"expect_none": {"$subset": {"id": 11}}, "ref": CANCEL, "decision": "Q-AGENT-21"}]
    return [
        Case("MCP-PROTO-19", "ping answered while a call runs", [ORDER_REQ, PROTO_REQ], ping_during, ["Q-AGENT-10"],
             harness="fake-clock"),
        Case("MCP-PROTO-20", "duplicate id in progress, time limit lowered, rate limit", [LIMIT_REQ, CANCEL_REQ],
             _limit_steps(), ["Q-AGENT-23", "Q-AGENT-21"], harness="fake-clock"),
        Case("MCP-PROTO-21", "cancellation of a running call: no response, next request answered", [CANCEL_REQ],
             cancel_running, ["Q-AGENT-21"], harness="fake-clock"),
        Case("MCP-PROTO-22", "cancellation of a queued, an unknown, a finished request and of initialize",
             [CANCEL_REQ, ORDER_REQ], cancel_other, ["Q-AGENT-21"], harness="fake-clock"),
        Case("MCP-PROTO-23", "progress: with a token (throttled, increasing, before the response), without one",
             [CANCEL_REQ], _progress_steps(), ["Q-AGENT-22"], harness="fake-clock"),
    ]


def _limit_steps() -> list[dict]:
    steps = [*handshake(), wait_call(9, 2), send(req(9, "ping")),
             expect(err(9, -32600, "MCP-PROTO-006"), f"{BASIC} (MUST NOT reuse an id in the session)", "Q-AGENT-23"),
             tick(), tick(), expect(tool_ok(9, "waited 2"), f"{TOOLS}, Calling Tools"),
             wait_call(10, 50, timeout_s=1), tick(1000),
             expect(tool_error(10, "MCP-LIMIT-005"), "requirement \"Cancellation, time limits and progress\" "
                    "(timeout_s lowers the limit)", "Q-AGENT-21")]
    for rid in range(100, 201):
        steps.append(wait_call(rid, 0))
    for rid in range(100, 200):
        steps.append(expect(tool_ok(rid, "waited 0"), f"{TOOLS}, Calling Tools"))
    steps.append(expect(tool_error(200, "MCP-LIMIT-006"), f"{TOOLS}, Security Considerations (rate limit tool "
                        "invocations); 100 calls per second", "Q-AGENT-23"))
    return steps


def _progress_steps() -> list[dict]:
    steps = [*handshake(), wait_call(20, 6, "p"), *[tick() for _ in range(6)],
             expect(tool_ok(20, "waited 6"), f"{TOOLS}, Calling Tools"),
             {"expect_progress": {"token": "p", "for": 20, "min": 1, "max": 3},
              "ref": f"{PROGRESS} (progress MUST increase; at most one per 250 ms, Q-AGENT-22)",
              "decision": "Q-AGENT-22"},
             wait_call(21, 2), tick(), tick(), expect(tool_ok(21, "waited 2"), f"{PROGRESS} (no token: none)"),
             wait_call(22, 1, 5), tick(), expect(tool_ok(22, "waited 1"), f"{PROGRESS} (integer token)"),
             {"expect_progress": {"token": 5, "for": 22, "min": 0, "max": 1}, "ref": PROGRESS}]
    return steps


def _proto_logging() -> Case:
    steps = [*handshake(), send(req(2, "logging/setLevel", {"level": "info"})),
             expect(ok(2, {}), f"{LOGGING}, Setting Log Level", "Q-AGENT-29"),
             send(req(3, "logging/setLevel", {"level": "verbose"})),
             expect(err(3, -32602, "MCP-PROTO-004"), f"{LOGGING}, Error Handling (invalid log level: -32602)"),
             send(req(4, "logging/setLevel", {"level": "debug"})), expect(ok(4, {}), f"{LOGGING}, Log Levels"),
             send(req(5, "logging/setLevel", {"level": "emergency"})), expect(ok(5, {}), f"{LOGGING}, Log Levels")]
    return Case("MCP-PROTO-24", "logging/setLevel: the RFC 5424 levels; an invalid level", [PROTO_REQ], steps,
                ["Q-AGENT-29"])


# ---- MCP-TOOL: script parity -----------------------------------------------------------------

def um(value) -> str:
    return f"{Decimal(str(value))}um"


def box(rect) -> str:
    return "box values " + " ".join(um(v) for v in rect)


# drc_check without `region` (Q-AGENT-47, option 1): the cell's bounding box grown by the DRC style's halo,
# the largest rule distance of the loaded style, so the markers of shapes on the cell's edge are listed as well
# as counted. sky130A's DRC style: 630 internal units of 5 nm (3.15 um), as `drc *halo` prints it (MCP-MAGIC-06).
SKY130_DRC_HALO = 630
DRC_REGION = ["select top cell", f"box grow c {SKY130_DRC_HALO}i"]


def _drc_check(args: dict) -> list[str]:
    region = [box(args["region"])] if "region" in args else DRC_REGION
    return [*region, "drc check", "drc catchup"]


def script_for(tool: str, args: dict) -> list[str]:
    """The equivalent Tcl commands of an edit tool call (design D9)."""
    handler = SCRIPTS[tool]
    return handler(args)


def _paint(args: dict) -> list[str]:
    return [line for r in args["rects"] for line in (box(r), f"paint {args['layer']}")]


def _erase(args: dict) -> list[str]:
    return [line for r in args["rects"] for line in (box(r), f"erase {','.join(args['layers'])}")]


def _select(args: dict) -> list[str]:
    if args["mode"] == "clear":
        return ["select clear"]
    if args["mode"] == "cell":
        return [f"select cell {args['instance']}"]
    return [box(args["rect"]), f"select area {','.join(args['layers'])}"]


def _shift(args: dict, verb: str) -> list[str]:
    sel = args["select"]
    lines = [box(sel["rect"]), f"select area {','.join(sel['layers'])}"]
    if "to" in args:
        return [*lines, f"{verb} to {um(args['to'][0])} {um(args['to'][1])}"]
    dx, dy = args["by"]
    moves = [f"{verb} {'e' if dx > 0 else 'w'} {um(abs(dx))}"] if dx else []
    moves += [f"{verb} {'n' if dy > 0 else 's'} {um(abs(dy))}"] if dy else []
    return [*lines, *moves]


def _place(args: dict) -> list[str]:
    x, y = args["at"]
    # `box values` with four values creates the box when there is none (Magic's `box position` and `getcell`
    # need an existing box: "Box tool must be present", CmdAB.c:798; first MCP-MAGIC-04 capture).
    return [f"box values {um(x)} {um(y)} {um(x)} {um(y)}",f"getcell {args['child']} {args.get('orientation', '0')}",
            f"identify {args['id']}"]


def _port(args: dict) -> list[str]:
    name = args["label"]
    return [f"findlabel {name}", f"port make {args['index']}", f"port {name} class {args['class']}",
            f"port {name} use {args['use']}"]


def _extract(args: dict) -> list[str]:
    """extract's script: `extract all`, then with `netlist` spice one `ext2spice <option> <value>` per
    option (the tool's fixed order) and `ext2spice` (round 1 wrote `ext2spice ` without options)."""
    if args.get("netlist") != "spice":
        return ["extract all"]
    options = args.get("options", {})
    if not options:
        return ["extract all", "ext2spice "]
    lines = ["ext2spice lvs"] if options.get("lvs") else []
    lines += [f"ext2spice format {options['format']}"] if "format" in options else []
    lines += [f"ext2spice {k} {'on' if options[k] else 'off'}" for k in ("hierarchy", "scale", "subcircuits")
              if k in options]
    return ["extract all", *lines, "ext2spice"]


SCRIPTS = {
    "open_cell": lambda a: [f"load {a['cell']}"],
    "new_cell": lambda a: [f"cellname create {a['cell']}", f"load {a['cell']}"],
    "edit_cell": lambda a: [f"select cell {a['instance']}", "edit"] if "instance" in a else [f"load {a['cell']}"],
    "set_box": lambda a: [box(a["rect"]), "box values"],  # the text is the box read back (design D9)
    "select": _select,
    "paint": _paint,
    "erase": _erase,
    "label": lambda a: [box(a["rect"]), f"label {a['text']} {a['justify']} {a['layer']}"],
    "port": _port,
    "copy": lambda a: _shift(a, "copy"),
    "move": lambda a: _shift(a, "move"),
    "delete": lambda a: [box(a["select"]["rect"]), f"select area {','.join(a['select']['layers'])}", "delete"],
    "place_instance": _place,
    "undo": lambda a: [f"undo {a['steps']}"],
    "redo": lambda a: [f"redo {a['steps']}"],
    "save_cell": lambda a: [f"save {Path(a['path']).with_suffix('').as_posix()}"],
    "drc_check": _drc_check,
    "extract": lambda a: _extract(a),
}


@dataclass
class ToolCase:
    id: str
    title: str
    tool: str
    args: dict
    target: list[str] | None = None        # Tcl lines leaving the text in ::mcp_r (default: script_for)
    setup: list[tuple[str, dict]] = field(default_factory=list)
    requirements: list[str] = field(default_factory=lambda: ["Tool results equal script results", "Tool catalogue"])
    decisions: list[str] = field(default_factory=lambda: ["Q-AGENT-16", "Q-AGENT-13"])
    text: object = None                    # a pattern instead of the parity text
    extra: list[dict] = field(default_factory=list)   # steps after the target call
    parity_kind: str = "text"
    parity_extra: dict = field(default_factory=dict)
    after: list[dict] = field(default_factory=list)
    script_tail: list[str] = field(default_factory=list)
    same_json: list[dict] = field(default_factory=list)
    result: dict | None = None             # the whole expected response instead of tool_ok(text)


def _target_lines(tc: ToolCase) -> list[str]:
    lines = tc.target if tc.target is not None else script_for(tc.tool, tc.args)
    if tc.target is not None:
        return lines
    *head, last = lines
    return [*head, f"set ::mcp_r [{last}]"]


def tool_script(tc: ToolCase) -> str:
    out = [f"# {tc.id}: {tc.title}", "# The equivalent script of the tool call (design D9), generated by "
           "tools/golden/authoring/mcp_cases.py.", "set ::mcp_r {}"]
    for tool, args in tc.setup:
        out += [f"catch {{{line}}}" for line in script_for(tool, args)]
    out += [f"if {{[catch {{{line}}} msg]}} {{puts stderr \"parity: $msg\"}}" for line in _target_lines(tc)]
    out += tc.script_tail
    if tc.parity_kind == "text":
        out += ["puts \"@@MCP-PARITY text@@\"", "puts $::mcp_r", "puts \"@@MCP-PARITY-END@@\""]
    out.append("quit -noprompt")
    return "\n".join(out) + "\n"


def tool_case(tc: ToolCase) -> Case:
    steps, rid = [*handshake()], 2
    for tool, args in tc.setup:
        steps += [send(call(rid, tool, args)), expect(tool_ok(rid), f"{TOOLS}, Calling Tools (setup)")]
        rid += 1
    text = {"$parity": "text"} if tc.text is None else tc.text
    result = tc.result if tc.result is not None else tool_ok(rid, text)
    steps += [send(call(rid, tc.tool, tc.args)),
              expect(result, f"{TOOLS}, Tool Result; requirement \"Tool results equal script results\"",
                     "Q-AGENT-16"), *tc.extra]
    parity = None
    if tc.text is None or tc.parity_kind != "text":
        parity = {"script": f"{tc.id}.tcl", "compare": tc.parity_kind, **tc.parity_extra}
    return Case(tc.id, tc.title, tc.requirements, steps, tc.decisions, fixture="sky130A", classes="read,edit,run",
                compat="both", parity=parity, after=tc.after, script=tool_script(tc) if parity else None,
                same_json=tc.same_json)


T = "t"
SP = "sp3"
TOP = "top"
SP_RECTS = [[0, 0, 1, 1], [1.1, 0, 2.1, 1], [0, 2, 1, 3], [1.1, 2, 2.1, 3], [0, 4, 1, 5], [1.1, 4, 2.1, 5]]
LABEL_RECT = [0.2, 0.2, 0.4, 0.4]


def _new(cell: str) -> tuple[str, dict]:
    return ("new_cell", {"cell": cell})


def _paint_setup(cell: str, rects, layer: str = "metal1") -> tuple[str, dict]:
    return ("paint", {"cell": cell, "layer": layer, "rects": rects})


SP_SETUP = [_new(SP), _paint_setup(SP, SP_RECTS)]
TOP_SETUP = [_new(TOP),
             ("place_instance", {"cell": TOP, "child": INV, "at": [0, 0], "orientation": "0", "id": "x0"}),
             ("place_instance", {"cell": TOP, "child": INV, "at": [5, 0], "orientation": "0", "id": "x1"})]
LABELS_SETUP = [_new(T), _paint_setup(T, [[0, 0, 2, 1]]),
                ("label", {"cell": T, "text": "A", "rect": LABEL_RECT, "layer": "metal1", "justify": "n"}),
                ("label", {"cell": T, "text": "Y", "rect": [1.4, 0.4, 1.6, 0.6], "layer": "metal1", "justify": "s"})]

CELL_INFO = ["load {c}", "select top cell", "set bb [box values]", "set ports {}", "set i [port first]",
             "while {$i >= 0} {lappend ports [port $i name]; set i [port $i next]}",
             "set ::mcp_r [dict create bbox $bb ports $ports children [cellname list children {c}]]"]
HIERARCHY = ["proc ::mcp_h {c d} {set out [list $c]; if {$d > 0} {foreach ch [cellname list children $c] "
             "{lappend out [::mcp_h $ch [expr {$d - 1}]]}}; return $out}", "set ::mcp_r [::mcp_h top 2]"]
RULE_TEXT = {"$regex": r"(?s)(.*\n)?width\tmetal1\t.*0\.14.*"}


def _read_tool_cases() -> list[ToolCase]:
    return [
        ToolCase("MCP-TOOL-01", "session_info", "session_info", {}, ["set ::mcp_r [join [list [cellname list self] "
                 "[tech name] [units]] \"\\n\"]"], setup=[_new(T)]),
        ToolCase("MCP-TOOL-02", "list_cells", "list_cells", {}, ["set ::mcp_r [cellname list allcells]"],
                 setup=[_new(T), _new(SP)]),
        ToolCase("MCP-TOOL-03", "cell_info of the sky130 inverter", "cell_info", {"cell": INV},
                 [line.replace("{c}", INV) for line in CELL_INFO], setup=[("open_cell", {"cell": INV})]),
        ToolCase("MCP-TOOL-04", "hierarchy to depth 2", "hierarchy", {"cell": TOP, "depth": 2}, HIERARCHY,
                 setup=TOP_SETUP),
        ToolCase("MCP-TOOL-05", "list_layers", "list_layers", {}, ["set ::mcp_r [tech layers *]"]),
        ToolCase("MCP-TOOL-06", "tech_rules: the compiled metal1 rows (width and spacing 0.14 um)", "tech_rules",
                 {"layers": ["metal1"]}, text=RULE_TEXT,
                 requirements=["Tool catalogue", "Resources"], decisions=["Q-AGENT-2"]),
        ToolCase("MCP-TOOL-07", "query_region against the saved .mag paint records", "query_region",
                 {"cell": SP, "region": [0.5, 0, 1.5, 3], "include": ["paint"]},
                 ["save sp3"], setup=SP_SETUP, parity_kind="mag_records",
                 parity_extra={"cell_file": "sp3.mag", "region_iu": [50, 0, 150, 300], "um_per_iu": "0.01"}),
        ToolCase("MCP-TOOL-08", "list_labels in a region", "list_labels", {"cell": T, "region": [0, 0, 2, 1]},
                 [box([0, 0, 2, 1]), "select clear", "select area labels", "set ::mcp_r [lindex [what -list] 1]"],
                 setup=LABELS_SETUP),
        ToolCase("MCP-TOOL-09", "get_selection after an area selection", "get_selection", {},
                 ["set ::mcp_r [what -list]"],
                 setup=[*LABELS_SETUP, ("select", {"mode": "area", "rect": [0, 0, 1, 1], "layers": ["metal1"]})]),
        ToolCase("MCP-TOOL-10", "drc_why over a spacing error", "drc_why", {"cell": SP, "region": [0.9, 0, 1.2, 1]},
                 [box([0.9, 0, 1.2, 1]), "set ::mcp_r [drc listall why]"], setup=SP_SETUP),
        ToolCase("MCP-TOOL-11", "drc_count after a drc_check", "drc_count", {"cell": SP},
                 [*DRC_REGION, "drc check", "drc catchup", "set ::mcp_r [drc list count total]"],
                 setup=[*SP_SETUP, ("drc_check", {"cell": SP})]),
    ]


def _edit_tool_cases() -> list[ToolCase]:
    edit = ["Tool results equal script results", "Edits are named undo steps", "Argument units and coordinates"]
    sel = {"mode": "area", "rect": [0, 0, 1, 1], "layers": ["metal1"]}
    painted = [_new(T), _paint_setup(T, [[0, 0, 1, 1]])]
    save = [("save_cell", {"cell": T, "path": "t.mag", "overwrite": True})]
    mag = [{"mag_equal": {"mcp": "t.mag", "parity": "t.mag"}}]
    return [
        ToolCase("MCP-TOOL-12", "open_cell", "open_cell", {"cell": INV}, requirements=edit),
        ToolCase("MCP-TOOL-13", "edit_cell of an instance", "edit_cell", {"instance": "x0"},
                 setup=TOP_SETUP, requirements=edit),
        ToolCase("MCP-TOOL-14", "new_cell", "new_cell", {"cell": "n1"}, requirements=edit),
        ToolCase("MCP-TOOL-15", "set_box with exact decimals", "set_box", {"rect": [0.01, 0.02, 0.46, 2.72]},
                 setup=[_new(T)], requirements=edit),
        ToolCase("MCP-TOOL-16", "select an area", "select", {"mode": "area", "rect": [0, 0, 1, 1],
                 "layers": ["metal1"]}, setup=painted, requirements=edit),
        ToolCase("MCP-TOOL-17", "paint three rectangles, then save", "paint",
                 {"cell": T, "layer": "metal1", "rects": [[0, 0, 2, 0.5], [0, 1, 0.14, 3], [3, 3, 3.46, 3.46]]},
                 setup=[_new(T)], requirements=edit, extra=_save_steps(), script_tail=_save_tail(), after=mag),
        ToolCase("MCP-TOOL-18", "erase across two layers, then save", "erase",
                 {"cell": T, "layers": ["metal1", "li1"], "rects": [[0.5, 0, 1, 1]]},
                 setup=[*painted, _paint_setup(T, [[0, 0, 1, 1]], "li1")], requirements=edit, extra=_save_steps(),
                 script_tail=_save_tail(), after=mag),
        ToolCase("MCP-TOOL-19", "label", "label", {"cell": T, "text": "A", "rect": LABEL_RECT, "layer": "metal1",
                 "justify": "n"}, setup=painted, requirements=edit, extra=_save_steps(), script_tail=_save_tail(),
                 after=mag),
        ToolCase("MCP-TOOL-20", "port on a label", "port", {"cell": T, "label": "A", "index": 1, "class": "input",
                 "use": "signal"}, setup=[*painted, LABELS_SETUP[2]], requirements=edit, extra=_save_steps(),
                 script_tail=_save_tail(), after=mag),
        ToolCase("MCP-TOOL-21", "copy by an offset", "copy", {"cell": T, "select": sel, "by": [2, 0]}, setup=painted,
                 requirements=edit, extra=_save_steps(), script_tail=_save_tail(), after=mag),
        ToolCase("MCP-TOOL-22", "move to a point", "move", {"cell": T, "select": sel, "to": [3, 3]}, setup=painted,
                 requirements=edit, extra=_save_steps(), script_tail=_save_tail(), after=mag),
        ToolCase("MCP-TOOL-23", "delete a selection", "delete", {"cell": T, "select": sel}, setup=painted,
                 requirements=edit, extra=_save_steps(), script_tail=_save_tail(), after=mag),
        ToolCase("MCP-TOOL-24", "place_instance with an orientation", "place_instance",
                 {"cell": T, "child": INV, "at": [2, 0], "orientation": "90", "id": "u1"}, setup=[_new(T)],
                 requirements=edit, extra=_save_steps(), script_tail=_save_tail(), after=mag),
        ToolCase("MCP-TOOL-25", "undo one call", "undo", {"steps": 1}, setup=painted, requirements=edit,
                 decisions=["Q-AGENT-16", "Q-AGENT-18"], extra=_save_steps(), script_tail=_save_tail(), after=mag),
        ToolCase("MCP-TOOL-26", "redo one call", "redo", {"steps": 1},
                 setup=[*painted, ("undo", {"steps": 1})], requirements=edit,
                 decisions=["Q-AGENT-16", "Q-AGENT-18"], extra=_save_steps(), script_tail=_save_tail(), after=mag),
        ToolCase("MCP-TOOL-27", "save_cell with overwrite; HEFESTO_agent provenance", "save_cell", save[0][1],
                 setup=painted, requirements=[*edit, "Audit log and provenance"],
                 decisions=["Q-AGENT-16", "Q-AGENT-18", "Q-AGENT-27"],
                 after=[*mag, {"file_contains": {"path": "t.mag", "regex": "string HEFESTO_agent .*hefesto-golden"}}]),
    ]


SAVE_RID = 90


def _save_steps() -> list[dict]:
    return [send(call(SAVE_RID, "save_cell", {"cell": T, "path": "t.mag", "overwrite": True})),
            expect(tool_ok(SAVE_RID), f"{TOOLS}, Calling Tools (save for the layout comparison)", "Q-AGENT-16")]


def _save_tail() -> list[str]:
    return ["catch {save t}"]


def _run_tool_cases() -> list[ToolCase]:
    run = ["Tool results equal script results", "Tool catalogue"]
    drc = [*DRC_REGION, "drc check", "drc catchup", "drc list count total", "set ::mcp_r [drc listall why]"]
    paged = ok(5, {"$subset": {"isError": {"$optional": False},
                               "structuredContent": {"$subset": {"nextCursor": {"$type": "string"}}}}})
    netlist = ["extract all", "ext2spice", "set f [open top.spice]", "set ::mcp_r [read $f]", "close $f"]
    return [
        ToolCase("MCP-TOOL-28", "drc_check on a clean cell", "drc_check", {"cell": INV},
                 [f"load {INV}", *drc], setup=[("open_cell", {"cell": INV})], requirements=run),
        ToolCase("MCP-TOOL-29", "drc_check with three metal1 spacing errors", "drc_check", {"cell": SP}, drc,
                 setup=SP_SETUP, requirements=run),
        ToolCase("MCP-TOOL-30", "drc_check paged with limit and cursor", "drc_check", {"cell": SP, "limit": 1},
                 # A width error besides the spacing errors: two why groups, so a page of one has a next cursor.
                 text={"$type": "string"}, setup=[*SP_SETUP, _paint_setup(SP, [[0.5, 6, 0.6, 7]])],
                 requirements=[*run, LIMIT_REQ],
                 decisions=["Q-AGENT-23"], result=paged),
        ToolCase("MCP-TOOL-31", "extract a flat cell to SPICE", "extract", {"cell": INV, "netlist": "spice"},
                 [f"load {INV}", "extract all", "ext2spice", f"set f [open {INV}.spice]", "set ::mcp_r [read $f]",
                  "close $f"], setup=[("open_cell", {"cell": INV})], requirements=run),
        ToolCase("MCP-TOOL-32", "extract a hierarchical cell to SPICE", "extract",
                 {"cell": TOP, "netlist": "spice"}, netlist, setup=TOP_SETUP, requirements=run),
        ToolCase("MCP-TOOL-33", "extract without a netlist", "extract", {"cell": TOP, "netlist": "none"},
                 setup=TOP_SETUP, requirements=run),
        _edge_marker_case(run),
    ]


# MCP-TOOL-37 (Q-AGENT-47): a clean 1 um square and a 0.1 um metal1 strip on the cell's right edge (metal1 width
# 0.14 um), whose width marker lies 0.04 um beyond the bounding box.
EDGE = "edge"
EDGE_SETUP = [_new(EDGE), _paint_setup(EDGE, [[0, 0, 1, 1], [2, 0, 2.1, 1]])]
# The one marker, in lambda (0.01 um): x 2.1 to 2.14 um, wholly outside the bounding box (x <= 2.1 um).
EDGE_ERRORS = [{"why": "Metal1 width < 0.14um (met1.1)", "areas": ["210 0 214 100"]}]


def _edge_marker_case(run: list[str]) -> ToolCase:
    """drc_check without region lists the edge marker; the count is the script's and equals the listed areas."""
    target = [*DRC_REGION, "drc check", "drc catchup", "set ::mcp_count [drc list count total]",
              "set ::mcp_r [drc listall why]"]
    count = {"$parity": "count", "$as": "int"}
    structured = {"$subset": {"count": count, "errors": EDGE_ERRORS}}
    result = ok(4, {"$subset": {"isError": {"$optional": False},
                                "content": {"$prefix": [{"type": "text", "text": {"$parity": "text"}}]},
                                "structuredContent": structured}})
    return ToolCase("MCP-TOOL-37", "drc_check lists the width marker of a strip on the cell's edge", "drc_check",
                    {"cell": EDGE}, target, setup=EDGE_SETUP, requirements=run,
                    decisions=["Q-AGENT-47", "Q-AGENT-16"], result=result,
                    script_tail=["puts \"@@MCP-PARITY count@@\"", "puts $::mcp_count", "puts \"@@MCP-PARITY-END@@\""])


def _resource_tool_cases() -> list[ToolCase]:
    res = ["Resources"]
    rules = [send(req(SAVE_RID, "resources/read", {"uri": "hefesto://tech/rules"})),
             expect(ok(SAVE_RID, {"$subset": {"contents": {"$type": "array"}}}), f"{RESOURCES}, Reading Resources",
                    "Q-AGENT-25")]
    cells = [send(req(SAVE_RID, "resources/read", {"uri": "hefesto://cells"})),
             expect(ok(SAVE_RID, {"$subset": {"contents": {"$type": "array"}}}), f"{RESOURCES}, Reading Resources")]
    cell = [send(req(SAVE_RID, "resources/read", {"uri": f"hefesto://cell/{INV}"})),
            expect(ok(SAVE_RID, {"$subset": {"contents": {"$type": "array"}}}), f"{RESOURCES}, Resource Templates")]
    return [
        ToolCase("MCP-TOOL-34", "hefesto://tech/rules equals tech_rules", "tech_rules", {}, text={"$type": "string"},
                 requirements=res, decisions=["Q-AGENT-25", "Q-AGENT-2"], extra=rules,
                 same_json=[{"resource": SAVE_RID, "tool": 2}]),
        ToolCase("MCP-TOOL-35", "hefesto://cells equals list_cells", "list_cells", {}, text={"$type": "string"},
                 setup=[_new(T)], requirements=res, decisions=["Q-AGENT-25"], extra=cells,
                 same_json=[{"resource": SAVE_RID, "tool": 3}]),
        ToolCase("MCP-TOOL-36", "hefesto://cell/{name} equals cell_info", "cell_info", {"cell": INV},
                 text={"$type": "string"}, setup=[("open_cell", {"cell": INV})], requirements=res,
                 decisions=["Q-AGENT-25"], extra=cell, same_json=[{"resource": SAVE_RID, "tool": 3}]),
    ]


def tool_cases() -> list[Case]:
    specs = [*_read_tool_cases(), *_edit_tool_cases(), *_run_tool_cases(), *_resource_tool_cases()]
    return [tool_case(tc) for tc in specs]


# ---- MCP-SAFE: hand oracles (headless) -------------------------------------------------------

OPTIN_REQ = "Disabled by default, per-project opt-in"
CLASS_REQ = "Tool classes and allowlist"
C_RECT = [[0.02, 0.02, 0.03, 0.03]]       # drctest: 1 lambda = 1 internal unit = 0.01 um


def refused(code: str, decision: str, fix: str | None = None) -> list[dict]:
    contains = [code, *([fix] if fix else [])]
    return [{"exit": {"status": 2, "stdout_empty": True, "stderr_lines": 1, "stderr_contains": contains},
             "ref": "requirement \"Headless stdio server\" (exit 2, one standard-error line)", "decision": decision}]


def _listing(rid, contains: list[str], excludes: list[dict]) -> list[dict]:
    tools = {"$contains": [{"$subset": {"name": n}} for n in contains], "$excludes": excludes}
    return [send(req(rid, "tools/list")), expect(ok(rid, {"$subset": {"tools": tools}}), f"{TOOLS}, Listing Tools",
                                                 "Q-AGENT-12")]


NOT_READ = {"$subset": {"annotations": {"$subset": {"readOnlyHint": False}}}}
EDIT_RUN = [{"$subset": {"name": "paint"}}, {"$subset": {"name": "drc_check"}}, NOT_READ]
SIDE = ["tech_load", "eval", "tcl", "shell", "source", "pdk_install", "settings", "provider"]


def _paint_c(rid) -> dict:
    return send(call(rid, "paint", {"cell": "c", "layer": "metal1", "rects": C_RECT}))


def _save_c(rid, path: str, overwrite: bool | None = True) -> dict:
    args = {"cell": "c", "path": path, **({"overwrite": overwrite} if overwrite is not None else {})}
    return send(call(rid, "save_cell", args))


def safe_cases() -> list[Case]:
    return [*_safe_start(), *_safe_grant(), *_safe_files()]


def _safe_start() -> list[Case]:
    return [
        Case("MCP-SAFE-01", "not enabled: exit 2, MCP-SAFETY-001 and the enable command", ["Headless stdio server",
             OPTIN_REQ], refused("MCP-SAFETY-001", "Q-AGENT-11", "hefesto-cli mcp enable --project"),
             ["Q-AGENT-7", "Q-AGENT-11"], classes=None),
        Case("MCP-SAFE-02", "an opt-in written in a downloaded project is ignored", [OPTIN_REQ],
             refused("MCP-SAFETY-001", "Q-AGENT-11"), ["Q-AGENT-11"], classes=None,
             project_settings={"mcp-allowed-classes": "read,edit,run"}),
        Case("MCP-SAFE-10", "confidential project without the acknowledgment: exit 2, MCP-SAFETY-002",
             ["Confidential projects"], refused("MCP-SAFETY-002", "Q-AGENT-28"), ["Q-AGENT-28", "Q-AGENT-5"],
             classes="read", project_settings={"confidential": "true"}),
    ]


def _safe_grant() -> list[Case]:
    narrowed = [*handshake(), *_listing(2, ["session_info", "tech_rules"], EDIT_RUN)]
    allow = [*handshake(), *_listing(2, ["session_info"], EDIT_RUN), send(req(3, "tools/call", {"name": "open_cell",
             "arguments": {"cell": "c"}})), expect(tool_error(3, "MCP-TOOL-004"), f"{TOOLS}, Error Handling "
             "(tool execution error)", "Q-AGENT-12"),
             _paint_c(4), expect(tool_error(4, "MCP-TOOL-004"), "requirement \"Tool classes and allowlist\"",
                                 "Q-AGENT-12")]
    side = [*handshake(), *_listing(2, ["session_info"], [{"$subset": {"name": n}} for n in SIDE])]
    for rid, name in ((3, "tech_load"), (4, "eval")):
        side += [send(call(rid, name, {})), expect(err(rid, -32602, "MCP-TOOL-001"), f"{TOOLS}, Error Handling",
                                                   "Q-AGENT-12")]
    return [
        Case("MCP-SAFE-03", "project settings narrow the grant to read", [OPTIN_REQ, CLASS_REQ], narrowed,
             ["Q-AGENT-11", "Q-AGENT-12"], classes="read,edit,run", project_settings={"mcp-allowed-classes": "read"}),
        Case("MCP-SAFE-04", "enabling grants read only; --allow does not widen it; edit calls refused",
             [CLASS_REQ], allow, ["Q-AGENT-12"], classes="", server_args=["--allow", "read,edit"],
             after=[{"unchanged": "c.mag"}]),
        Case("MCP-SAFE-05", "no side channel: technology, Tcl, shell, PDK and settings tools do not exist",
             [CLASS_REQ, "Tool registry shared with the layout agent"], side, ["Q-AGENT-12", "Q-AGENT-13"],
             classes="read,edit,run"),
    ]


def _safe_files() -> list[Case]:
    prompt = [*handshake(), send(call(2, "open_cell", {"cell": "c"})), expect(tool_ok(2), TOOLS), _paint_c(3),
              expect(tool_ok(3), TOOLS), _save_c(4, "c.mag", None),
              expect(tool_error(4, "MCP-TOOL-007"), "requirement \"Tool registry shared with the layout agent\" "
                     "(prompting command)", "Q-AGENT-14")]
    escapes = [*handshake(), send(call(2, "open_cell", {"cell": "c"})), expect(tool_ok(2), TOOLS)]
    for rid, path in ((3, "out/c.mag"), (4, "../c.mag"), (5, "{outside}/c2.mag")):
        escapes += [_save_c(rid, path), expect(tool_error(rid, "MCP-ARG-001"), "requirement \"Path sandboxing\"",
                                               "Q-AGENT-24")]
    scratch = [*handshake(), send(call(2, "open_cell", {"cell": "c"})), expect(tool_ok(2), TOOLS), _paint_c(3),
               expect(tool_ok(3), TOOLS), _save_c(4, "lib/c.mag"),
               expect(tool_ok(4), "requirement \"Scratch-session isolation\"", "Q-AGENT-20")]
    audit = [*handshake({"name": "c", "version": "1.0"}), send(call(2, "open_cell", {"cell": "c"})),
             expect(tool_ok(2), TOOLS), _paint_c(3), expect(tool_ok(3), TOOLS)]
    record = {"$subset": {"method": "tools/call", "tool": "paint", "outcome": "ok", "cells_changed": ["c"]}}
    return [
        Case("MCP-SAFE-06", "a command that would prompt (save over a file) is refused: MCP-TOOL-007",
             ["Tool registry shared with the layout agent"], prompt, ["Q-AGENT-14"], classes="read,edit",
             after=[{"unchanged": "c.mag"}]),
        Case("MCP-SAFE-07", "path escapes: a link out of the project, .., an absolute path outside",
             ["Path sandboxing"], escapes, ["Q-AGENT-24"], classes="read,edit",
             setup=[{"symlink": {"path": "out", "target": "{outside}"}}],
             after=[{"absent": "{outside}/c.mag"}, {"absent": "{outside}/c2.mag"}, {"absent": "{work}/c.mag"}]),
        Case("MCP-SAFE-08", "headless --scratch: saves go to .hefesto/mcp/scratch/<session>/",
             ["Scratch-session isolation"], scratch, ["Q-AGENT-20"], classes="read,edit", server_args=["--scratch"],
             after=[{"exists": ".hefesto/mcp/scratch/*/lib/c.mag"}, {"absent": "lib/c.mag"}, {"unchanged": "c.mag"}]),
        Case("MCP-SAFE-09", "audit record of a paint; nothing saved implicitly", ["Audit log and provenance",
             "Edits are named undo steps"], audit, ["Q-AGENT-27", "Q-AGENT-18"], classes="read,edit",
             after=[{"audit_contains": record}, {"unchanged": "c.mag"}]),
    ]


# ---- MCP-E2E: the scripted client end to end on sky130A -------------------------------------

def _e2e_case(cid: str, title: str, calls: list, script: list[str], after: list[dict], requirements: list[str],
              decisions: list[str], extra_steps: list[dict] | None = None, **kw) -> Case:
    steps = [*handshake(), *_listing(2, ["tech_rules", "paint", "drc_check", "extract", "save_cell"], [])]
    for rid, (tool, args, text) in enumerate(calls, start=3):
        steps += [send(call(rid, tool, args)), expect(tool_ok(rid, text), f"{TOOLS}, Calling Tools", "Q-AGENT-16")]
    steps += extra_steps or []
    parity = {"script": f"{cid}.tcl", "compare": "text"} if script else None
    tcl = "\n".join([f"# {cid}: {title}", "# The equivalent script of the session, generated by "
                     "tools/golden/authoring/mcp_cases.py.", *script, "quit -noprompt"]) + "\n" if script else None
    return Case(cid, title, requirements, steps, decisions, fixture="sky130A", classes="read,edit,run",
                parity=parity, script=tcl, after=after, **kw)


def _value(name: str, lines: list[str]) -> list[str]:
    """Tcl lines that print the value of the last line under ``name`` for the transcript's $parity."""
    *head, last = lines
    return [*(f"catch {{{line}}}" for line in head), f"set v [{last}]", f"puts \"@@MCP-PARITY {name}@@\"",
            "puts $v", "puts \"@@MCP-PARITY-END@@\""]


def _catch(lines: list[str]) -> list[str]:
    return [f"catch {{{line}}}" for line in lines]


STRAP = [[0, 0, 10, 0.14]]
GAP = [[0, 0, 1, 1], [1.1, 0, 2.1, 1]]
DRC_LINES = [*DRC_REGION, "drc check", "drc catchup", "drc count total", "drc listall why"]


def e2e_cases() -> list[Case]:
    mag = lambda cell: [{"mag_equal": {"mcp": f"{cell}.mag", "parity": f"{cell}.mag"}},  # noqa: E731
                        {"file_contains": {"path": f"{cell}.mag", "regex": "string HEFESTO_agent "}}]
    strap = [("new_cell", {"cell": "strap"}, "$any"), ("tech_rules", {"layers": ["metal1"]}, RULE_TEXT),
             ("paint", {"cell": "strap", "layer": "metal1", "rects": STRAP}, {"$parity": "paint"}),
             ("save_cell", {"cell": "strap", "path": "strap.mag", "overwrite": True}, {"$type": "string"})]
    strap_tcl = [*_catch(script_for("new_cell", {"cell": "strap"})),
                 *_value("paint", script_for("paint", {"cell": "strap", "layer": "metal1", "rects": STRAP})),
                 "catch {save strap}"]
    fix = [("new_cell", {"cell": "fix"}, "$any"),("paint", {"cell": "fix", "layer": "metal1", "rects": GAP}, "$any"),
           ("drc_check", {"cell": "fix"}, {"$parity": "drc1"}),
           ("paint", {"cell": "fix", "layer": "metal1", "rects": [[1, 0, 1.1, 1]]}, "$any"),
           ("drc_check", {"cell": "fix"}, {"$parity": "drc2"}),
           ("save_cell", {"cell": "fix", "path": "fix.mag", "overwrite": True}, {"$type": "string"})]
    fix_tcl = [*_catch(script_for("new_cell", {"cell": "fix"})),
               *_catch(script_for("paint", {"cell": "fix", "layer": "metal1", "rects": GAP})),
               *_value("drc1", DRC_LINES), *_catch(script_for("paint", {"cell": "fix", "layer": "metal1",
                                                                         "rects": [[1, 0, 1.1, 1]]})),
               *_value("drc2", DRC_LINES), "catch {save fix}"]
    return [
        _e2e_case("MCP-E2E-01", "open a session, read the metal1 rules, paint a strap at minimum width, save",
                  strap, strap_tcl, mag("strap") + [{"audit_contains": {"$subset": {
                      "tool": "paint", "outcome": "ok", "cells_changed": ["strap"]}}}],
                  ["Headless stdio server", "Tool results equal script results", "Audit log and provenance"],
                  ["Q-AGENT-7", "Q-AGENT-16", "Q-AGENT-2", "Q-AGENT-27"]),
        _e2e_case("MCP-E2E-02", "DRC loop: a metal1 spacing error found, fixed, checked clean, saved", fix, fix_tcl,
                  mag("fix"), ["Tool results equal script results", "Headless stdio server"],
                  ["Q-AGENT-16"]),
        _e2e_extract_undo(mag),
        _e2e_cancel(),
    ]


def _e2e_extract_undo(mag) -> Case:
    place = [("place_instance", {"cell": "e3", "child": INV, "at": [x, 0], "orientation": "0", "id": f"x{i}"})
             for i, x in enumerate((0, 5))]
    calls = [("new_cell", {"cell": "e3"}, "$any"),*[(t, a, "$any") for t, a in place],
             ("extract", {"cell": "e3", "netlist": "spice"}, {"$parity": "netlist"}),
             ("paint", {"cell": "e3", "layer": "metal1", "rects": [[0, 3, 1, 4]]}, "$any"),
             ("undo", {"steps": 1}, {"$parity": "undo"}),
             ("save_cell", {"cell": "e3", "path": "e3.mag", "overwrite": True}, {"$type": "string"})]
    tcl = [*_catch(script_for("new_cell", {"cell": "e3"})), *(_catch([line for _, a in place
                                                                       for line in script_for("place_instance", a)])),
           *_value("netlist", ["extract all", "ext2spice", "set f [open e3.spice]", "read $f"]),
           *_catch(script_for("paint", {"cell": "e3", "layer": "metal1", "rects": [[0, 3, 1, 4]]})),
           *_value("undo", ["undo 1"]), "catch {save e3}"]
    return _e2e_case("MCP-E2E-03", "place two inverters, extract to SPICE, paint, undo the paint, save", calls, tcl,
                     mag("e3"), ["Tool results equal script results", "Edits are named undo steps"],
                     ["Q-AGENT-16", "Q-AGENT-18"])


def _e2e_cancel() -> Case:
    steps = [send(call(3, "open_cell", {"cell": "grid"})), expect(tool_ok(3), TOOLS),
             send(call(50, "drc_check", {"cell": "grid"}, "drc")),
             {"await": {"$subset": {"method": "notifications/progress",
                                    "params": {"$subset": {"progressToken": "drc"}}}}, "ref": PROGRESS},
             send(note("notifications/cancelled", {"requestId": 50, "reason": "golden"}), CANCEL), *ping_ok(51),
             send(call(52, "get_selection", {})), expect(tool_ok(52), f"{TOOLS} (the session answers after a "
                                                                      "cancelled call)"),
             {"expect_none": {"$subset": {"id": 50}}, "ref": CANCEL, "decision": "Q-AGENT-21"},
             {"expect_progress": {"token": "drc", "for": 50, "min": 1}, "ref": PROGRESS, "decision": "Q-AGENT-22"}]
    record = {"$subset": {"tool": "drc_check", "outcome": "cancelled"}}
    return _e2e_case("MCP-E2E-04", "cancel a running DRC: progress seen, no response, the session answers next", [],
                     [], [{"audit_contains": record}], [CANCEL_REQ, ORDER_REQ], ["Q-AGENT-21", "Q-AGENT-22"],
                     extra_steps=steps, timeout_s=300,
                     generate=[{"kind": "m1_grid", "cell": "grid", "tech": "sky130A", "count": 300}])


# ---- MCP-RUN: the round-3 run and image tools (tasks 13.1-13.5, 14.7) ------------------------

RUN_REQ = ["Tool results equal script results", "Tool catalogue"]
IMAGE_REQ = ["Image results", "Tool catalogue"]
LEG_MZ = GOLDEN / "LEGACY" / "cases"
INV_NETLIST = f"{INV}.spice"
INV_LVS = {"layout_cell": INV, "netlist": INV_NETLIST, "netlist_cell": INV, "setup": "lvs_setup.tcl"}
# The fixture's netgen setup (empty: netgen's defaults) and a self-contained netlist for `simulate`.
LVS_SETUP = "# netgen setup of the MCP-RUN cases: netgen's defaults.\n"
RDIV = "* MCP-RUN-04: a resistive divider\n.subckt rdiv A Y VGND\nR1 A Y 1k\nR2 Y VGND 1k\n.ends\n"
INV_EXTRACT = ("extract", {"cell": INV, "netlist": "spice", "options": {"lvs": True}})
SIM_ARGS = {"netlist": "rdiv.spice", "subckt": "rdiv", "bind": [["A", "in"], ["Y", "out"], ["VGND", "0"]],
            "sources": [["Vin", "in", "0", "dc", "1.8"]], "analysis": [["op"]]}
INV_REGION = [0, 0, 1.38, 2.72]   # sky130_fd_sc_hd__inv_1's bounding box in um


def _sim_script(args: dict) -> list[str]:
    """simulate's equivalent script (design D9): the testbench, `sim run -wait`, the CSV export."""
    lines = ["catch {sim testbench delete mcp}", "sim testbench new mcp",
             f"sim dut netlist {args['netlist']} {args['subckt']}"]
    lines += [f"sim pdk {args['pdk']}"] if "pdk" in args else []
    lines += [f"sim bind {port} {node}" for port, node in args["bind"]]
    lines += ["sim source " + " ".join(words) for words in args["sources"]]
    lines += ["sim analysis add " + " ".join(words) for words in args["analysis"]]
    return [*lines, "set j [lindex [sim run -wait] 0]", "sim export $j mcp.csv -format csv",
            "set f [open mcp.csv]", "set ::mcp_r [read $f]", "close $f"]


def _magic_paint(case_id: str) -> str:
    """A regex of the paint and labels Magic saved in a LEG-MZ capture (``expected/routed.mag``): every
    line from the first section to ``<< end >>``, escaped; the MCP-saved cell holds them in that order
    (its ``HEFESTO_agent`` property section follows the labels)."""
    lines = (LEG_MZ / case_id / "expected" / "routed.mag").read_text(encoding="utf-8").splitlines()
    first = next(i for i, line in enumerate(lines) if line.startswith("<< "))
    body = [line for line in lines[first:] if line != "<< end >>"]
    return "\n".join(re.escape(line) for line in body) + "\n"


def _route_case(cid: str, title: str, cell: str, compat: str, legacy: str | None) -> Case:
    save = ("save_cell", {"cell": cell, "path": "routed.mag", "overwrite": True})
    after = [{"mag_equal": {"mcp": "routed.mag", "parity": "routed.mag"}}]
    if legacy:
        after.append({"file_contains": {"path": "routed.mag", "regex": _magic_paint(legacy)}})
    tc = ToolCase(cid, title, "route", {"cell": cell, "from": {"label": "A"}, "to": {"label": "B"}},
                  ["set ::mcp_r [iroute route -sLabel A -dLabel B]"],
                  setup=[("open_cell", {"cell": cell})], requirements=[*RUN_REQ, "Edits are named undo steps"],
                  extra=[send(call(SAVE_RID, *save)),
                         expect(tool_ok(SAVE_RID), f"{TOOLS}, Calling Tools (save for the layout comparison)",
                                "Q-AGENT-16")],
                  script_tail=["catch {save routed}"], after=after)
    case = tool_case(tc)
    case.fixture, case.compat = "scmos", compat
    return case


def _image_result(rid, width: int | None, data=None) -> dict:
    image = {"type": "image", "mimeType": "image/png",
             "data": data if data is not None else {"$png": {"width": width}}}
    text = {"type": "text", "text": {"$regex": r"\d+ x \d+ pixels, region \S+ \S+ \S+ \S+ um"}}
    return ok(rid, {"$subset": {"isError": {"$optional": False}, "content": {"$prefix": [image, text]}}})


def _command_error(rid, code: str) -> dict:
    """A failed command: isError, MCP-TOOL-003 first, the command's own code among the diagnostics."""
    first = {"type": "text", "text": {"$regex": "(?s)MCP-TOOL-003: .*"}}
    diagnostics = {"$contains": [{"$subset": {"code": code}}]}
    return ok(rid, {"$subset": {"isError": True, "content": {"$prefix": [first]},
                                "structuredContent": {"$subset": {"diagnostics": diagnostics}}}})


def _lvs_resource_steps() -> list[dict]:
    text = {"$regex": r'(?s).*"layout_cell":"' + INV + r'".*"match":true.*'}
    contents = {"$prefix": [{"$subset": {"uri": f"hefesto://lvs/{INV}", "text": text}}]}
    return [send(req(SAVE_RID, "resources/read", {"uri": f"hefesto://lvs/{INV}"})),
            expect(ok(SAVE_RID, {"$subset": {"contents": contents}}), f"{RESOURCES}, Resource Templates",
                   "Q-AGENT-25")]


def _lvs_tool_cases() -> list[ToolCase]:
    inv = [("open_cell", {"cell": INV}), INV_EXTRACT]
    match = {"$subset": {"match": True}}
    return [
        ToolCase("MCP-RUN-01", "lvs: the inverter against its own extracted netlist (match)", "lvs", INV_LVS,
                 [f"set ::mcp_r [lvs -layout {INV} {{{INV_NETLIST} {INV}}} lvs_setup.tcl -list]"], setup=inv,
                 requirements=RUN_REQ, decisions=["Q-AGENT-16", "Q-AGENT-13"],
                 result=ok(2 + len(inv), {"$subset": {"isError": {"$optional": False},
                                                      "content": {"$prefix": [{"type": "text",
                                                                                "text": {"$parity": "text"}}]},
                                                      "structuredContent": match}})),
        ToolCase("MCP-RUN-02", "lvs: the inverter against a resistive divider's netlist (mismatch)", "lvs",
                 {"layout_cell": INV, "netlist": "rdiv.spice", "netlist_cell": "rdiv", "setup": "lvs_setup.tcl"},
                 [f"set ::mcp_r [lvs -layout {INV} {{rdiv.spice rdiv}} lvs_setup.tcl -list]"],
                 setup=[("open_cell", {"cell": INV})], requirements=RUN_REQ,
                 result=ok(3, {"$subset": {"isError": {"$optional": False},
                                           "content": {"$prefix": [{"type": "text", "text": {"$parity": "text"}}]},
                                           "structuredContent": {"$subset": {"match": False}}}})),
        ToolCase("MCP-RUN-03", "lvs: hefesto://lvs/{cell} holds the last summary", "lvs", INV_LVS,
                 text={"$type": "string"}, setup=inv, requirements=["Resources", "Tool catalogue"],
                 decisions=["Q-AGENT-25"], extra=_lvs_resource_steps()),
    ]


def _sim_tool_cases() -> list[ToolCase]:
    both = {**SIM_ARGS, "layout_cell": INV}
    no_analysis = {k: v for k, v in SIM_ARGS.items() if k != "analysis"}
    return [
        ToolCase("MCP-RUN-04", "simulate a resistive divider at its operating point (CSV parity)", "simulate",
                 SIM_ARGS, _sim_script(SIM_ARGS), requirements=RUN_REQ,
                 # Without the simulation worker (hefesto-simd) the run fails as `sim run` does.
                 result={"$in": [tool_ok(2, {"$parity": "text"}), _command_error(2, "SIM-CMD-007")]}),
        ToolCase("MCP-RUN-05", "simulate refuses two DUTs before any command runs", "simulate", both,
                 text={"$type": "string"}, requirements=RUN_REQ, result=tool_error(2, "MCP-TOOL-002")),
        ToolCase("MCP-RUN-06", "simulate without an analysis: schema mismatch", "simulate", no_analysis,
                 text={"$type": "string"}, requirements=[*RUN_REQ, ERR_REQ], decisions=["Q-AGENT-17"],
                 result=err(2, -32602, "MCP-TOOL-002")),
    ]


def _image_tool_cases() -> list[ToolCase]:
    opened = [("open_cell", {"cell": INV})]
    ppm = ["set f [open mcp.pnm rb]", "set ::mcp_r [binary encode base64 [read $f]]", "close $f"]
    return [
        ToolCase("MCP-RUN-09", "place_block of an unknown block fails as `block place` does", "place_block",
                 {"cell": T, "block": "nosuch", "at": [1, 2], "orientation": "N", "name": "u1"},
                 text={"$type": "string"}, setup=[_new(T)], requirements=RUN_REQ,
                 decisions=["Q-AGENT-13", "Q-AGENT-17"], result=_command_error(3, "DIGITAL-BLOCK-013")),
        ToolCase("MCP-RUN-10", "Headless view image of the inverter, 512 pixels wide", "view_image",
                 {"cell": INV, "width": 512}, text={"$type": "string"}, setup=opened, requirements=IMAGE_REQ,
                 decisions=["Q-AGENT-26"], result=_image_result(3, 512)),
        ToolCase("MCP-RUN-11", "plot_image equals `plot pnm` converted to PNG", "plot_image",
                 {"cell": INV, "region": INV_REGION, "width": 200},
                 [box(INV_REGION), "plot pnm mcp.pnm 200", *ppm], setup=opened,
                 requirements=IMAGE_REQ, decisions=["Q-AGENT-26", "Q-AGENT-16"],
                 result=_image_result(3, None, {"$png_of_ppm": {"$parity": "text"}})),
        ToolCase("MCP-RUN-12", "view3d_image without a 3D renderer (headless)", "view3d_image", {"cell": INV},
                 text={"$type": "string"}, setup=opened, requirements=IMAGE_REQ, decisions=["Q-AGENT-26"],
                 result=tool_error(3, "MCP-TOOL-011")),
    ]


def run_cases() -> list[Case]:
    specs = [*_lvs_tool_cases(), *_sim_tool_cases()]
    cases = [tool_case(tc) for tc in specs]
    cases += [_route_case("MCP-RUN-07", "route between two labels as Magic does (LEG-MZ-03)", "top", "on",
                          "LEG-MZ-03"),
              _route_case("MCP-RUN-08", "route around a metal1 wall (the LEG-MZ-04 layout)", "top4", "both", None)]
    cases += [tool_case(tc) for tc in _image_tool_cases()]
    return sorted(cases, key=lambda c: c.id)



# ---- MCP-MAGIC: equivalent scripts captured from Magic in CI ---------------------------------

MAGIC_REQ = ["Tool results equal script results"]
SKY_EXT = pdk_tech_externals("sky130", "sky130A")
INV_EXT = sky130_cell_external(INV)
MAGIC_HEAD = ["tech load input/sky130A -noprompt", "drc off", "addpath input"]


def _magic_spec(cid: str, description: str, cmds: list[str], outputs: list[str], comparator: str = "mag-backup",
                stream: str = "magic-console", external: list[dict] | None = None) -> Spec:
    comparators = {o: ("spice-canonical" if o.endswith(".spice") else comparator) for o in outputs}
    return Spec(id=cid, capability=CAPABILITY, requirements=MAGIC_REQ, description=description,
                cmds=[*MAGIC_HEAD, *cmds], outputs=outputs, output_comparators=comparators,
                external=[*SKY_EXT, *(external or [])], driver=DRIVER, stream_comparator=stream,
                notes=["The equivalent Tcl script of an MCP tool sequence (m11-agent-mcp-server design D9, D16);",
                       "captured from Magic 8.3.694 in CI only (gate G1-MAGIC)."])


def _cmds(seq: list[tuple[str, dict]]) -> list[str]:
    return [line for tool, args in seq for line in script_for(tool, args)]


def magic_specs() -> list[Spec]:
    t = [("new_cell", {"cell": "t"})]
    paint = [*t, _paint_setup("t", [[0, 0, 2, 0.5], [0, 1, 0.14, 3]]), _paint_setup("t", [[0, 0, 1, 1]], "li1"),
             _paint_setup("t", [[3, 0, 3.15, 2]], "poly"), ("erase", {"cell": "t", "layers": ["metal1", "li1"],
                                                                     "rects": [[0.5, 0, 1, 1]]})]
    labels = [*t, _paint_setup("t", [[0, 0, 2, 1]]), *LABELS_SETUP[2:],
              ("label", {"cell": "t", "text": "B", "rect": [1, 0.5, 1, 0.5], "layer": "metal1", "justify": "center"})]
    ports = [*labels, ("port", {"cell": "t", "label": "A", "index": 1, "class": "input", "use": "signal"}),
             ("port", {"cell": "t", "label": "Y", "index": 2, "class": "output", "use": "signal"})]
    orients = ["0", "90", "180", "270", "h", "v"]
    cells = [("new_cell", {"cell": "top"}),
             *[("place_instance", {"cell": "top", "child": INV, "at": [6 * i, 0], "orientation": o, "id": f"x{i}"})
               for i, o in enumerate(orients)]]
    sel = {"mode": "area", "rect": [0, 0, 1, 1], "layers": ["metal1"]}
    shift = [*t, _paint_setup("t", [[0, 0, 1, 1], [0, 2, 1, 3]]), ("copy", {"cell": "t", "select": sel, "by": [2, 0]}),
             ("move", {"cell": "t", "select": {"rect": [0, 2, 1, 3], "layers": ["metal1"]}, "to": [4, 4]}),
             ("delete", {"cell": "t", "select": {"rect": [2, 0, 3, 1], "layers": ["metal1"]}})]
    drc = [("new_cell", {"cell": SP}), _paint_setup(SP, SP_RECTS)]
    two = [("new_cell", {"cell": "top"}), *[("place_instance", {"cell": "top", "child": INV, "at": [x, 0],
                                                                "orientation": "0", "id": f"x{i}"})
                                            for i, x in enumerate((0, 5))]]
    return [
        _magic_spec("MCP-MAGIC-01", "paint and erase in um through box values (metal1, li1, poly)",
                    [*_cmds(paint), "save t"], ["t.mag"]),
        _magic_spec("MCP-MAGIC-02", "labels with justification on metal1", [*_cmds(labels), "save t"], ["t.mag"]),
        _magic_spec("MCP-MAGIC-03", "ports made from labels with class and use", [*_cmds(ports), "save t"], ["t.mag"]),
        _magic_spec("MCP-MAGIC-04", "getcell of the sky130 inverter in six orientations, identified",
                    [*_cmds(cells), "save top"], ["top.mag"], external=[INV_EXT]),
        _magic_spec("MCP-MAGIC-05", "copy by an offset, move to a point, delete a selection",
                    [*_cmds(shift), "save t"], ["t.mag"]),
        _magic_spec("MCP-MAGIC-06", "DRC listing of three metal1 spacing errors (drc_check's script)",
                    [*_cmds(drc), "drc *halo", *DRC_LINES, "drc why"], [], stream="drc-console"),
        _magic_spec("MCP-MAGIC-07", "flat extraction of the sky130 inverter to SPICE (extract's script)",
                    [f"load {INV}", "extract all", "ext2spice"], [f"{INV}.spice"], external=[INV_EXT]),
        _magic_spec("MCP-MAGIC-08", "hierarchical extraction of two inverters to SPICE",
                    [*_cmds(two), "save top", "extract all", "ext2spice hierarchy on", "ext2spice"], ["top.spice"],
                    external=[INV_EXT]),
    ]


# ---- fixtures, writing and checking ----------------------------------------------------------

C_MAG = "magic\ntech drctest\ntimestamp 0\n<< metal1 >>\nrect 0 0 10 10\n<< end >>\n"
SKY_FIXTURE_EXT = [{**e, "to": f"tech/{e['to']}"} for e in SKY_EXT] + [INV_EXT]


def fixture_files() -> dict[str, str]:
    drctest = (REPO / "tools/golden/authoring/drctest.tech").read_text(encoding="utf-8")
    minimal = {"external": [], "tech": "drctest",
               "note": "The minimal technology of the protocol and safety cases (tools/golden/authoring/drctest.tech)."}
    sky = {"external": SKY_FIXTURE_EXT, "tech": "sky130A",
           "note": "sky130A tech files and the sky130_fd_sc_hd__inv_1 cell, staged from the pinned PDK set."}
    scmos = {"external": [{"source": "scmos", "to": "tech/scmos.tech"}], "tech": "scmos",
             "note": "Magic's scmos technology and the LEG-MZ-03/04 layouts (cells top and top4) of the routing cases."}
    return {
        "fixtures/minimal/fixture.json": json.dumps(minimal, indent=2) + "\n",
        "fixtures/minimal/.magicrc": "tech load tech/drctest -noprompt\ndrc off\n",
        "fixtures/minimal/tech/drctest.tech": drctest,
        "fixtures/minimal/c.mag": C_MAG,
        "fixtures/sky130A/fixture.json": json.dumps(sky, indent=2) + "\n",
        "fixtures/sky130A/.magicrc": "tech load tech/sky130A -noprompt\ndrc off\n",
        "fixtures/sky130A/lvs_setup.tcl": LVS_SETUP,
        "fixtures/sky130A/rdiv.spice": RDIV,
        # MCP-RUN-07/08: the layouts of LEG-MZ-03 and LEG-MZ-04 (cells top and top4) on Magic's scmos.
        "fixtures/scmos/fixture.json": json.dumps(scmos, indent=2) + "\n",
        "fixtures/scmos/.magicrc": "tech load tech/scmos -noprompt\ndrc off\n",
        "fixtures/scmos/top.mag": (LEG_MZ / "LEG-MZ-03" / "input" / "top.mag").read_text(encoding="utf-8"),
        "fixtures/scmos/top4.mag": (LEG_MZ / "LEG-MZ-04" / "input" / "top.mag").read_text(encoding="utf-8"),
    }


def all_cases() -> list[Case]:
    return [*proto_cases(), *tool_cases(), *safe_cases(), *e2e_cases(), *run_cases()]


def desk_files() -> dict[str, str]:
    """MCP-DESK-01..10 and MCP-SAFE-11..14, as tools/golden/mcp_client/desk.py writes them."""
    spec = importlib.util.spec_from_file_location("mcp_desk_cases", REPO / "tools" / "golden" / "mcp_client" / "desk.py")
    desk = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(desk)
    return {path.relative_to(desk.MCP_DIR).as_posix(): text for path, text in desk.files().items()}


def case_files() -> dict[str, str]:
    files = fixture_files()
    for case in all_cases():
        files[f"{case.family}/{case.id}.jsonl"] = case.transcript()
        if case.script:
            files[f"{case.family}/{case.id}.tcl"] = case.script
    files.update(desk_files())
    return files


def write_all(mcp_dir: Path = MCP_DIR, golden: Path = GOLDEN) -> list[Path]:
    """Write every generated file; MCP-MAGIC cases keep their expected/ (casegen never touches it)."""
    written = []
    for rel, text in sorted(case_files().items()):
        target = mcp_dir / rel
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(text, encoding="utf-8", newline="")
        written.append(target)
    for spec in magic_specs():
        written.append(write_magic(spec, golden))
    return written


def write_magic(spec: Spec, golden: Path = GOLDEN) -> Path:
    """casegen.write, but under tests/golden/AGENT/cases/ (the case's area is AGENT, its id MCP-MAGIC-NN)."""
    root = golden / "AGENT" / "cases" / spec.id
    (root / "input").mkdir(parents=True, exist_ok=True)
    toml = casegen.case_toml(spec).replace(f'area = "{spec.area}"', 'area = "AGENT"', 1) \
        .replace(f"# {spec.id} ({spec.area}/CASES.md)", f"# {spec.id} (AGENT/CASES.md)", 1)
    (root / "case.toml").write_text(toml, encoding="utf-8")
    (root / "input" / "commands.tcl").write_text(casegen.script(spec), encoding="utf-8")
    return root


def check() -> list[str]:
    """Differences between the committed files and a fresh write (expected/ of MCP-MAGIC ignored)."""
    problems = []
    with tempfile.TemporaryDirectory() as tmp:
        mcp_tmp, golden_tmp = Path(tmp) / "mcp", Path(tmp) / "golden"
        write_all(mcp_tmp, golden_tmp)
        problems += _diff_tree(mcp_tmp, MCP_DIR, "tests/golden/AGENT/mcp")
        problems += _diff_tree(golden_tmp / "AGENT" / "cases", MAGIC_CASES, "tests/golden/AGENT/cases",
                               only_prefix="MCP-MAGIC-")
    return problems


def _diff_tree(fresh: Path, committed: Path, label: str, only_prefix: str = "") -> list[str]:
    problems = []
    for path in sorted(p for p in fresh.rglob("*") if p.is_file()):
        rel = path.relative_to(fresh)
        other = committed / rel
        if not other.is_file() or not filecmp.cmp(path, other, shallow=False):
            problems.append(f"{label}/{rel}: differs from a fresh write")
    for path in sorted(p for p in committed.rglob("*") if p.is_file() and "expected" not in p.parts):
        rel = path.relative_to(committed)
        if rel.parts[0].startswith(only_prefix) and not (fresh / rel).is_file() and rel.name != "README.md":
            problems.append(f"{label}/{rel}: not written by {DRIVER}")
    return problems


def case_counts() -> dict[str, int]:
    counts: dict[str, int] = {}
    for case in all_cases():
        key = case.family + (" (fake clock)" if case.harness != "cli" else "")
        counts[key] = counts.get(key, 0) + 1
    counts["magic"] = len(magic_specs())
    return counts


# ---- CI capture (golden-capture.yml) ---------------------------------------------------------

def to_capture(case_dir: Path) -> bool:
    manifest = case_dir / "case.toml"
    if (case_dir / "expected" / "provenance.json").is_file() or not manifest.is_file():
        return False
    return not tomllib.loads(manifest.read_text(encoding="utf-8")).get("capture_blocked")


def dispatch_command() -> str:
    dirs = " ".join(f"tests/golden/AGENT/cases/{s.id}" for s in magic_specs())
    return f'gh workflow run golden-capture.yml --ref <branch> -f mode=capture -f cases="{dirs}"'


def ci_capture(cases_file: Path, image: str) -> int:
    """golden-capture.yml's MCP-MAGIC step: capture.py on the selected MCP-MAGIC cases without expected/,
    their expected/ files copied into golden-expected/ and their digests written to the step summary (the
    three runs of gate G1-MAGIC are compared through these digests)."""
    selected = [line.strip() for line in cases_file.read_text(encoding="utf-8").splitlines()
                if Path(line.strip()).name.startswith("MCP-MAGIC-") and to_capture(REPO / line.strip())]
    if not selected:
        print("no MCP-MAGIC case without expected/ selected")
        return 0
    env = {**os.environ, "SOURCE_DATE_EPOCH": subprocess.run(["git", "log", "-1", "--format=%ct"], cwd=REPO,
                                                              capture_output=True, text=True).stdout.strip()}
    proc = subprocess.run([sys.executable, str(REPO / "tools/golden/capture.py"), "--runner", "container",
                           "--image", image, "--only-missing", *selected], cwd=REPO, env=env, check=False)
    digests = collect_expected(selected)
    summary = os.environ.get("GITHUB_STEP_SUMMARY")
    if summary:
        with open(summary, "a", encoding="utf-8") as out:
            out.write("### MCP-MAGIC captures (sha256)\n\n```\n" + "\n".join(digests) + "\n```\n")
    print("\n".join(digests))
    return proc.returncode


def collect_expected(selected: list[str]) -> list[str]:
    out, digests = REPO / "golden-expected", []
    for case_dir in selected:
        expected = REPO / case_dir / "expected"
        if not expected.is_dir():
            continue
        shutil.copytree(expected, out / case_dir / "expected", dirs_exist_ok=True)
        for path in sorted(p for p in expected.rglob("*") if p.is_file() and p.name != "provenance.json"):
            digests.append(f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.relative_to(REPO)}")
    return digests


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    action = parser.add_mutually_exclusive_group()
    action.add_argument("--check", action="store_true", help="fail when the committed files differ from a fresh write")
    action.add_argument("--dispatch", action="store_true", help="print the golden-capture.yml dispatch command")
    action.add_argument("--counts", action="store_true", help="print the number of cases per family")
    action.add_argument("--ci-capture", type=Path, metavar="CASES_TXT", help="golden-capture.yml: capture MCP-MAGIC")
    parser.add_argument("--image", default="hefesto-golden:ci")
    args = parser.parse_args(argv)
    if args.check:
        problems = check()
        print("\n".join(problems) or f"{sum(case_counts().values())} MCP cases: no difference")
        return 1 if problems else 0
    if args.dispatch:
        print(dispatch_command())
        return 0
    if args.counts:
        print(json.dumps(case_counts(), indent=2))
        return 0
    if args.ci_capture:
        return ci_capture(args.ci_capture, args.image)
    for path in write_all():
        print(path.relative_to(REPO))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
