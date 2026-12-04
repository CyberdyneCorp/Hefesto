#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""A stand-in for ``hefesto-cli`` in the unit tests of the MCP client (test_mcp_cases.py).

It answers ``--help`` (naming ``mcp``), ``mcp enable --project P --yes [--classes C]`` (an opt-in file
in ``$HOME``) and ``mcp --project P`` (a protocol-only MCP 2025-06-18 server over stdio: lifecycle,
ping, errors, limits, logging, a one-tool list and the resources of the hand-derived MCP-PROTO
transcripts). It runs no layout command; it exists so the transcripts, the driver and the comparator
are checked against each other without a Hefesto build.
"""
from __future__ import annotations

import json
import os
import sys
from pathlib import Path

LIMIT = 4 * 1024 * 1024
LEVELS = ("debug", "info", "notice", "warning", "error", "critical", "alert", "emergency")
RESOURCES = ["hefesto://session", "hefesto://tech", "hefesto://tech/layers", "hefesto://tech/rules", "hefesto://cells"]
TEMPLATES = ["hefesto://cell/{name}", "hefesto://drc/{cell}", "hefesto://lvs/{cell}", "hefesto://diagnostics/{code}"]
TOOLS = [{"name": "session_info", "title": "Session", "description": "Session summary", "inputSchema":
          {"type": "object", "properties": {}, "additionalProperties": False}, "annotations": {"readOnlyHint": True}},
         {"name": "tech_rules", "title": "Rules", "description": "Rule table", "inputSchema":
          {"type": "object", "properties": {}, "additionalProperties": False}, "annotations": {"readOnlyHint": True}}]
EDIT_TOOLS = {"paint", "erase", "open_cell", "save_cell"}


def optin_file() -> Path:
    return Path(os.environ["HOME"]) / "fake-mcp-optins.json"


def write(message) -> None:
    sys.stdout.write(json.dumps(message, separators=(",", ":")) + "\n")
    sys.stdout.flush()


def error(rid, code: int, data_code: str, **data) -> dict:
    return {"jsonrpc": "2.0", "id": rid, "error": {"code": code, "message": data_code, "data": {"code": data_code,
                                                                                                  **data}}}


def depth(value, level: int = 0) -> int:
    if isinstance(value, dict):
        return max([depth(v, level + 1) for v in value.values()] or [level + 1])
    if isinstance(value, list):
        return max([depth(v, level + 1) for v in value] or [level + 1])
    return level


def too_large(value) -> bool:
    if isinstance(value, str):
        return len(value.encode("utf-8")) > 1024 * 1024
    if isinstance(value, list):
        return len(value) > 100000 or any(too_large(v) for v in value)
    if isinstance(value, dict):
        return len(value) > 10000 or any(too_large(v) for v in value.values())
    return False


def no_duplicates(pairs):
    keys = [k for k, _ in pairs]
    if len(keys) != len(set(keys)):
        raise ValueError("duplicate key")
    return dict(pairs)


def valid_id(rid) -> bool:
    if isinstance(rid, bool) or rid is None:
        return False
    if isinstance(rid, int):
        return abs(rid) <= 2 ** 53 - 1
    return isinstance(rid, str) and len(rid.encode("utf-8")) <= 256


class Server:
    def __init__(self, classes: set[str]):
        self.classes = classes
        self.state = "new"

    def handle_line(self, raw: bytes) -> None:
        if len(raw) > LIMIT:
            write(error(None, -32700, "MCP-LIMIT-001"))
            return
        try:
            text = raw.decode("utf-8")
        except UnicodeDecodeError:
            write(error(None, -32700, "MCP-PROTO-001"))
            return
        try:
            message = json.loads(text, object_pairs_hook=no_duplicates)
        except ValueError as failure:
            code = "MCP-PROTO-002" if "duplicate" in str(failure) else "MCP-PROTO-001"
            write(error(None, -32600 if code == "MCP-PROTO-002" else -32700, code))
            return
        self.handle(message)

    def handle(self, message) -> None:
        if not isinstance(message, dict):
            write(error(None, -32600, "MCP-PROTO-002"))
            return
        if depth(message) > 64:
            write(error(message.get("id"), -32602, "MCP-LIMIT-002"))
            return
        if too_large(message):
            write(error(message.get("id"), -32602, "MCP-LIMIT-003"))
            return
        if "id" not in message:
            return  # notifications: initialized, cancelled, unknown ones
        rid = message["id"]
        if not valid_id(rid) or message.get("jsonrpc") != "2.0":
            write(error(None, -32600, "MCP-PROTO-002"))
            return
        reply = self.dispatch(rid, message.get("method"), message.get("params") or {})
        write(reply)

    def dispatch(self, rid, method, params) -> dict:
        if method == "ping":
            return {"jsonrpc": "2.0", "id": rid, "result": {}}
        if method == "initialize":
            if self.state != "new":
                return error(rid, -32600, "MCP-PROTO-005")
            self.state = "ready"
            return {"jsonrpc": "2.0", "id": rid, "result": {
                "protocolVersion": "2025-06-18", "capabilities": {"tools": {"listChanged": True}, "resources": {
                    "subscribe": True, "listChanged": True}, "logging": {}},
                "serverInfo": {"name": "hefesto", "title": "Hefesto", "version": "0.0.0-fake"},
                "instructions": "Units are microns."}}
        if self.state == "new":
            return error(rid, -32600, "MCP-PROTO-005")
        handler = getattr(self, "m_" + str(method).replace("/", "_"), None)
        return handler(rid, params) if handler else error(rid, -32601, "MCP-PROTO-003")

    def m_tools_list(self, rid, params) -> dict:
        if "cursor" in params:
            return error(rid, -32602, "MCP-PROTO-004")
        return {"jsonrpc": "2.0", "id": rid, "result": {"tools": TOOLS}}

    def m_tools_call(self, rid, params) -> dict:
        name = params.get("name")
        if name is None:
            return error(rid, -32602, "MCP-PROTO-004")
        if name not in {t["name"] for t in TOOLS} | EDIT_TOOLS:
            return error(rid, -32602, "MCP-TOOL-001")
        arguments = params.get("arguments", {})
        if name == "paint" and not isinstance(arguments.get("layer"), str):
            return error(rid, -32602, "MCP-TOOL-002")
        if name in {t["name"] for t in TOOLS} and arguments:
            return error(rid, -32602, "MCP-TOOL-002")
        text = "fake" if name in {t["name"] for t in TOOLS} else "MCP-TOOL-004 not granted"
        return {"jsonrpc": "2.0", "id": rid, "result": {"content": [{"type": "text", "text": text}],
                                                        "isError": name in EDIT_TOOLS}}

    def m_resources_list(self, rid, params) -> dict:
        return {"jsonrpc": "2.0", "id": rid, "result": {"resources": [{"uri": u, "name": u} for u in RESOURCES]}}

    def m_resources_templates_list(self, rid, params) -> dict:
        templates = [{"uriTemplate": t, "name": t} for t in TEMPLATES]
        return {"jsonrpc": "2.0", "id": rid, "result": {"resourceTemplates": templates}}

    def m_resources_read(self, rid, params) -> dict:
        uri = params.get("uri")
        if uri != "hefesto://session":
            return error(rid, -32002, "MCP-RES-001", uri=uri)
        return {"jsonrpc": "2.0", "id": rid, "result": {"contents": [
            {"uri": uri, "mimeType": "application/json", "text": "{}"}]}}

    def m_logging_setLevel(self, rid, params) -> dict:
        if params.get("level") not in LEVELS:
            return error(rid, -32602, "MCP-PROTO-004")
        return {"jsonrpc": "2.0", "id": rid, "result": {}}


def serve(argv: list[str]) -> int:
    if not optin_file().is_file():
        sys.stderr.write("MCP-SAFETY-001: MCP is not enabled; run hefesto-cli mcp enable --project <dir>\n")
        return 2
    classes = set(json.loads(optin_file().read_text())["classes"])
    server = Server(classes)
    for raw in sys.stdin.buffer:
        server.handle_line(raw.rstrip(b"\n").rstrip(b"\r"))
    return 0


def main(argv: list[str]) -> int:
    if argv[:1] == ["--help"]:
        print("usage: hefesto-cli [options] | hefesto-cli mcp --project <dir>")
        return 0
    if argv[:2] == ["mcp", "enable"]:
        classes = argv[argv.index("--classes") + 1].split(",") if "--classes" in argv else ["read"]
        optin_file().write_text(json.dumps({"classes": classes}))
        return 0
    if argv[:1] == ["mcp"]:
        return serve(argv[1:])
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
