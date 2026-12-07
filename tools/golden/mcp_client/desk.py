# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The desktop MCP golden cases: MCP-DESK-01..10 and MCP-SAFE-11..14 (m11-agent-mcp-server task 14.6, design D16).

Usage (from the repository root):
    python3 tools/golden/mcp_client/desk.py --write    # (re)write the case files
    python3 tools/golden/mcp_client/desk.py --check    # fail when a committed file differs or a step lacks its ref

The cases are hand oracles written here and replayed by the C++ test ``hefesto_mcp_endpoint_tests`` (test case
"desktop golden transcripts replay", ``tests/unit/mcp/endpoint/desk_golden_test.cpp``) on the headless desktop
test host: a session without a window, ``McpEndpoint`` on a real per-user Unix socket, a fake UI loop that
drains agent calls between user commands, a fake approver (the approval card) whose 120 s timeout follows a
fake clock, and the audit log on the session's in-memory file system. Nothing needs Magic or the MCP SDK.
``tools/golden/mcp_client/replay.py`` reports these files as another harness (``"harness": "desk"``), and
``tools/golden/authoring/mcp_cases.py`` writes and checks them too (``desk_files``), byte for byte.

Format: ``hefesto.mcp-transcript/1`` (tests/golden/AGENT/mcp/README.md). The header's ``setup`` holds
``user`` (commands typed before the endpoint starts), ``classes`` (the opt-in), ``approve_without_asking``,
``scratch`` and ``audit_max_file``. Each step has one action plus optional ``client`` (default ``a``),
``ref``, ``decision`` and ``note``; ``send``, ``expect``, ``close`` and ``clock`` are the README's steps, every
other action is written inside the README's harness-specific ``stub`` step (``{"stub": {"connect": ...}}``):

  connect {name, token: right|none|<text>, initialize}   expect <pattern>        expect_closed true
  send <message>          close true                       await_card {count, card}  cards <pattern>
  answer allow|deny       clock {advance_ms}               state <pattern of {enabled, clients, client_names,
  waiting_for_approval}>  event <pattern of {kind, client, code}>                  user <command line>
  layout <pattern of the user's cells as text>            undo {added, label}       apply_scratch <names>
  audit_fail true         audit {files, record}            property {cell, name, value}
  file {path|under+name, exists}                           modes {socket, dir, descriptor}
  no_network_listener true                                 disable true
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
MCP_DIR = ROOT / "tests" / "golden" / "AGENT" / "mcp"
CAP = "agent-mcp-server"
ENDPOINT, APPROVAL, SCRATCH, AUDIT, NETWORK = ("Desktop endpoint", "Desktop approval and activity",
                                              "Scratch-session isolation", "Audit log and provenance",
                                              "No network access and no model calls")
USER_TOP = ["cellname create top", "load top"]
EMPTY_TOP = "cell top\n"
PAINT = {"layer": "metal1", "rects": [[0, 0, 1, 1]]}
R_ENDPOINT = f"{CAP} \"{ENDPOINT}\""
R_APPROVAL = f"{CAP} \"{APPROVAL}\""
R_SCRATCH = f"{CAP} \"{SCRATCH}\""
R_AUDIT = f"{CAP} \"{AUDIT}\""
R_UNDO = f"{CAP} \"Edits are named undo steps\""


def call(rid: int, tool: str, arguments: dict) -> dict:
    return {"send": {"jsonrpc": "2.0", "id": rid, "method": "tools/call",
                     "params": {"name": tool, "arguments": arguments}}}


def ok(rid: int, ref: str = R_ENDPOINT) -> dict:
    return {"expect": {"$subset": {"id": rid, "result": {"$subset": {"isError": False}}}}, "ref": ref}


def refused(rid: int, code: str, ref: str) -> dict:
    return {"expect": {"$subset": {"id": rid, "result": {"$subset": {
        "isError": True, "structuredContent": {"$subset": {"diagnostics": {"$has": {"$subset": {"code": code}}}}}}}}},
        "ref": ref}


def connect(client: str = "a", name: str = "claude-code", **extra) -> dict:
    return {"connect": {"name": name, "initialize": True, **extra}, "client": client,
            "ref": R_ENDPOINT, "decision": "Q-AGENT-9"}


def header(cid: str, title: str, requirements: list[str], decisions: list[str], setup: dict) -> dict:
    return {"format": "hefesto.mcp-transcript/1", "id": cid, "title": title, "capability": CAP,
            "requirements": requirements, "decisions": decisions, "harness": "desk", "setup": setup}


def desk_cases() -> dict[str, list[dict]]:
    read = {"user": USER_TOP, "classes": ["read"]}
    edit = {"user": USER_TOP, "classes": ["read", "edit"]}
    silent = {**edit, "approve_without_asking": True}
    scratch = {**silent, "scratch": True}
    paint_card = {"count": 1, "card": {"$subset": {"client": "claude-code", "tool": "paint", "class": "edit"}}}
    return {
        "MCP-DESK-01": [
            header("MCP-DESK-01", "No listening network socket: a 0600 Unix socket in a 0700 directory",
                   [ENDPOINT, NETWORK], ["Q-AGENT-9", "Q-AGENT-8"], read),
            {"modes": {"socket": "0600", "dir": "0700", "descriptor": "0600"}, "ref": R_ENDPOINT},
            {"no_network_listener": True, "ref": f"{CAP} \"{NETWORK}\"", "note": "lsof, else ss"},
            connect(),
            {"no_network_listener": True, "ref": f"{CAP} \"{NETWORK}\""},
            {"disable": True, "ref": R_ENDPOINT},
            {"state": {"$subset": {"enabled": False}}, "ref": R_ENDPOINT},
        ],
        "MCP-DESK-02": [
            header("MCP-DESK-02", "the right token: the connection carries the stdio framing", [ENDPOINT],
                   ["Q-AGENT-9"], read),
            {"connect": {"token": "right"}, "ref": R_ENDPOINT},
            {"send": {"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {
                "protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "claude-code",
                                                                                  "version": "1"}}}},
            {"expect": {"$subset": {"id": 1, "result": {"$subset": {"protocolVersion": "2025-06-18"}}}},
             "ref": "MCP 2025-06-18 basic/lifecycle, Initialization"},
            {"send": {"jsonrpc": "2.0", "method": "notifications/initialized"}},
            call(2, "session_info", {}),
            ok(2),
            {"state": {"$subset": {"clients": 1, "client_names": ["claude-code"]}}, "ref": R_APPROVAL},
        ],
        "MCP-DESK-03": [
            header("MCP-DESK-03", "Wrong token: closed without any MCP message, refused with MCP-ENDPOINT-002",
                   [ENDPOINT, APPROVAL], ["Q-AGENT-9"], read),
            {"connect": {"token": "0000"}, "ref": R_ENDPOINT},
            {"send": {"jsonrpc": "2.0", "id": 1, "method": "ping"}},
            {"expect_closed": True, "ref": R_ENDPOINT},
            {"event": {"$subset": {"kind": "refused", "code": "MCP-ENDPOINT-002"}}, "ref": R_ENDPOINT},
            {"connect": {"token": "none"}, "client": "b", "ref": R_ENDPOINT, "note": "no token line at all"},
            {"send": {"jsonrpc": "2.0", "id": 1, "method": "ping"}, "client": "b"},
            {"expect_closed": True, "client": "b", "ref": R_ENDPOINT},
            {"state": {"$subset": {"clients": 0}}, "ref": R_ENDPOINT},
        ],
        "MCP-DESK-04": [
            header("MCP-DESK-04", "peer user: a process of the same user is accepted (another user's is refused "
                   "with MCP-ENDPOINT-003, unit test of the listener's peer check)", [ENDPOINT], ["Q-AGENT-9"], read),
            connect(),
            {"event": {"$subset": {"kind": "connected"}}, "ref": R_ENDPOINT},
            {"state": {"$subset": {"clients": 1}}, "ref": R_ENDPOINT},
            {"send": {"jsonrpc": "2.0", "id": 5, "method": "ping"}},
            {"expect": {"jsonrpc": "2.0", "id": 5, "result": {}}, "ref": "MCP 2025-06-18 basic/utilities/ping"},
        ],
        "MCP-DESK-05": [
            header("MCP-DESK-05", "Fifth connection refused: four clients keep working", [ENDPOINT],
                   ["Q-AGENT-10"], read),
            *[connect(c, f"client-{c}") for c in "abcd"],
            {"state": {"$subset": {"clients": 4}}, "ref": R_ENDPOINT, "decision": "Q-AGENT-10"},
            {"connect": {"token": "right"}, "client": "e", "ref": R_ENDPOINT},
            {"expect_closed": True, "client": "e", "ref": R_ENDPOINT},
            {"event": {"$subset": {"kind": "refused", "code": "MCP-ENDPOINT-004"}}, "ref": R_ENDPOINT},
            *[step for c in "ad" for step in (
                {"send": {"jsonrpc": "2.0", "id": 9, "method": "ping"}, "client": c},
                {"expect": {"jsonrpc": "2.0", "id": 9, "result": {}}, "client": c, "ref": R_ENDPOINT})],
            {"close": True, "client": "b"},
            {"state": {"$subset": {"clients": 3}}, "ref": R_ENDPOINT},
            connect("f", "client-f"),
            {"state": {"$subset": {"clients": 4}}, "ref": R_ENDPOINT},
        ],
        "MCP-DESK-06": [
            header("MCP-DESK-06", "approval card: Allow once runs the paint as one named undo step",
                   [APPROVAL, "Edits are named undo steps"], ["Q-AGENT-19", "Q-AGENT-18"], edit),
            connect(),
            call(2, "paint", PAINT),
            {"await_card": paint_card, "ref": R_APPROVAL, "decision": "Q-AGENT-19"},
            {"state": {"$subset": {"waiting_for_approval": 1}}, "ref": R_APPROVAL},
            {"answer": "allow"},
            ok(2, R_APPROVAL),
            {"layout": {"$contains": "metal1"}, "ref": R_APPROVAL},
            {"undo": {"added": 1, "label": "MCP paint (claude-code)"}, "ref": R_UNDO},
        ],
        "MCP-DESK-07": [
            header("MCP-DESK-07", "User denies a paint", [APPROVAL], ["Q-AGENT-19"], edit),
            connect(),
            call(2, "paint", PAINT),
            {"await_card": paint_card, "ref": R_APPROVAL},
            {"answer": "deny"},
            refused(2, "MCP-TOOL-005", R_APPROVAL),
            {"layout": EMPTY_TOP, "ref": R_APPROVAL},
            {"undo": {"added": 0}, "ref": R_APPROVAL},
        ],
        "MCP-DESK-08": [
            header("MCP-DESK-08", "Unattended card: no answer within 120 s answers MCP-TOOL-006", [APPROVAL],
                   ["Q-AGENT-19"], edit),
            connect(),
            call(2, "paint", PAINT),
            {"await_card": paint_card, "ref": R_APPROVAL},
            {"clock": {"advance_ms": 119000}, "note": "the fake UI clock"},
            {"state": {"$subset": {"waiting_for_approval": 1}}, "ref": R_APPROVAL},
            {"clock": {"advance_ms": 2000}},
            refused(2, "MCP-TOOL-006", R_APPROVAL),
            {"state": {"$subset": {"waiting_for_approval": 0}}, "ref": R_APPROVAL, "note": "the card closed"},
            {"layout": EMPTY_TOP, "ref": R_APPROVAL},
        ],
        "MCP-DESK-09": [
            header("MCP-DESK-09", "Approve without asking: no card; the step is named after the tool and client",
                   [APPROVAL, "Edits are named undo steps"], ["Q-AGENT-19", "Q-AGENT-18"], silent),
            connect(),
            call(2, "paint", PAINT),
            ok(2, R_APPROVAL),
            {"cards": 0, "ref": R_APPROVAL},
            {"undo": {"added": 1, "label": "MCP paint (claude-code)"}, "ref": R_UNDO},
            {"user": "undo", "note": "the user's Undo"},
            {"layout": EMPTY_TOP, "ref": R_UNDO},
        ],
        "MCP-DESK-10": [
            header("MCP-DESK-10", "scratch apply: one undo step restores the user's cells", [SCRATCH, APPROVAL],
                   ["Q-AGENT-20"], scratch),
            connect(),
            call(2, "open_cell", {"cell": "top"}),
            ok(2, R_SCRATCH),
            call(3, "paint", PAINT),
            ok(3, R_SCRATCH),
            {"layout": EMPTY_TOP, "ref": R_SCRATCH, "note": "the user's cells are untouched"},
            {"undo": {"added": 0}, "ref": R_SCRATCH},
            {"apply_scratch": ["top"], "ref": R_SCRATCH, "decision": "Q-AGENT-20"},
            {"layout": {"$contains": "metal1"}, "ref": R_SCRATCH},
            {"undo": {"added": 1, "label": "Apply agent changes (claude-code)"}, "ref": R_SCRATCH},
            {"user": "undo"},
            {"layout": EMPTY_TOP, "ref": R_SCRATCH, "note": "spec scenario \"Apply as one undo step\""},
        ],
    }


def safe_cases() -> dict[str, list[dict]]:
    edit = {"user": USER_TOP, "classes": ["read", "edit"], "approve_without_asking": True}
    scratch = {**edit, "scratch": True}
    return {
        "MCP-SAFE-11": [
            header("MCP-SAFE-11", "desktop audit log: rotation, then a later write failure stops edit calls",
                   [AUDIT], ["Q-AGENT-27"], {**edit, "audit_max_file": 1500}),
            connect(),
            *[step for rid in range(2, 8) for step in (call(rid, "session_info", {}), ok(rid, R_AUDIT))],
            {"audit": {"files": {"$min": 2}, "record": {"$subset": {"tool": "session_info", "outcome": "ok"}}},
             "ref": R_AUDIT, "note": "rotated past audit_max_file"},
            {"audit_fail": True, "note": "the disk fills up"},
            call(8, "session_info", {}),
            ok(8, R_AUDIT),
            call(9, "paint", PAINT),
            refused(9, "MCP-SAFETY-004", R_AUDIT),
            {"layout": EMPTY_TOP, "ref": R_AUDIT},
        ],
        "MCP-SAFE-12": [
            header("MCP-SAFE-12", "HEFESTO_agent on the cells of a desktop scratch apply", [AUDIT, SCRATCH],
                   ["Q-AGENT-27", "Q-AGENT-20"], scratch),
            connect(),
            call(2, "open_cell", {"cell": "top"}),
            ok(2, R_AUDIT),
            call(3, "paint", PAINT),
            ok(3, R_AUDIT),
            {"apply_scratch": ["top"], "ref": R_SCRATCH},
            {"property": {"cell": "top", "name": "HEFESTO_agent",
                          "value": {"$prefix": "v1:client=claude-code;session="}}, "ref": R_AUDIT},
            {"user": "undo"},
            {"property": {"cell": "top", "name": "HEFESTO_agent", "value": None}, "ref": R_AUDIT,
             "note": "the property is part of the undone step"},
        ],
        "MCP-SAFE-13": [
            header("MCP-SAFE-13", "desktop scratch isolation: no user cell, undo step or project file changes",
                   [SCRATCH], ["Q-AGENT-20"], scratch),
            connect(),
            call(2, "open_cell", {"cell": "top"}),
            ok(2, R_SCRATCH),
            call(3, "paint", PAINT),
            ok(3, R_SCRATCH),
            call(4, "save_cell", {"cell": "top", "path": "top.mag", "overwrite": True}),
            ok(4, R_SCRATCH),
            {"file": {"path": "/work/top.mag", "exists": False}, "ref": R_SCRATCH},
            {"file": {"under": "/work/.hefesto/mcp/scratch", "name": "top.mag", "exists": True}, "ref": R_SCRATCH},
            {"layout": EMPTY_TOP, "ref": R_SCRATCH},
            {"undo": {"added": 0}, "ref": R_SCRATCH},
        ],
        "MCP-SAFE-14": [
            header("MCP-SAFE-14", "approval denied: the audit records the refusal and nothing changes",
                   [APPROVAL, AUDIT], ["Q-AGENT-19", "Q-AGENT-27"], {**edit, "approve_without_asking": False}),
            connect(),
            call(2, "paint", PAINT),
            {"await_card": {"count": 1}, "ref": R_APPROVAL},
            {"answer": "deny"},
            refused(2, "MCP-TOOL-005", R_APPROVAL),
            {"audit": {"record": {"$subset": {"tool": "paint", "outcome": "error", "codes": ["MCP-TOOL-005"],
                                              "cells_changed": []}}}, "ref": R_AUDIT},
            {"layout": EMPTY_TOP, "ref": R_APPROVAL},
        ],
    }


TRANSCRIPT_KEYS = ("send", "expect", "close", "clock")   # the README's steps these cases use as they are
NOTES = ("client", "ref", "decision", "note")


def as_written(step: dict) -> dict:
    """A desk action goes inside the README's harness-specific ``stub`` step, so the ``mcp-transcript``
    parser (and replay.py, which reports the file as another harness) reads every file."""
    action = [k for k in step if k not in NOTES]
    if len(action) != 1 or action[0] in TRANSCRIPT_KEYS:
        return step
    return {"stub": {action[0]: step[action[0]]}, **{k: step[k] for k in NOTES if k in step}}


def files() -> dict[Path, str]:
    out = {}
    for family, cases in (("desk", desk_cases()), ("safe", safe_cases())):
        for cid, lines in cases.items():
            written = [lines[0], *(as_written(step) for step in lines[1:])]
            out[MCP_DIR / family / f"{cid}.jsonl"] = "".join(json.dumps(line) + "\n" for line in written)
    return out


def problems() -> list[str]:
    found = []
    for path, text in files().items():
        rel = path.relative_to(ROOT)
        if not path.is_file() or path.read_text() != text:
            found.append(f"{rel}: differs from a fresh write")
        for line in text.splitlines()[1:]:
            step = json.loads(line)
            keys = [*step, *step.get("stub", {})]
            if any(key.startswith("expect") or key in ("state", "layout", "undo") for key in keys) and \
                    not step.get("ref"):
                found.append(f"{rel}: a checked step without its ref: {line}")
    return found


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    action = parser.add_mutually_exclusive_group(required=True)
    action.add_argument("--write", action="store_true")
    action.add_argument("--check", action="store_true")
    args = parser.parse_args(argv)
    if args.write:
        for path, text in files().items():
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text)
        return 0
    found = problems()
    for p in found:
        print(p, file=sys.stderr)
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
