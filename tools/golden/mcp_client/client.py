# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""A scripted MCP client over stdio (standard library only; m11-agent-mcp-server task 14.3).

``McpClient`` starts a server process (``hefesto-cli mcp --project <dir> ...``), writes one JSON-RPC
message per line to its standard input and reads one message per line from its standard output,
keeping every line it read (``stdout_lines``) so a run can be compared afterwards with the
``mcp-transcript`` comparator. Standard error is collected separately. Nothing here opens a network
connection; it is not the MCP Python SDK (that client runs only in CI, Q-AGENT-30).
"""
from __future__ import annotations

import json
import queue
import subprocess
import threading
import time
from dataclasses import dataclass

PROTOCOL_VERSION = "2025-06-18"
CLIENT_INFO = {"name": "hefesto-golden", "version": "1"}


class ClientError(RuntimeError):
    """The server did not answer in time, ended early or wrote something that is not a message."""


@dataclass
class Exit:
    status: int | None
    stderr: str


def encode(message) -> bytes:
    """One message as one line: compact JSON, UTF-8, ``\\n`` at the end (the stdio framing)."""
    return (json.dumps(message, separators=(",", ":"), ensure_ascii=False) + "\n").encode("utf-8")


class McpClient:
    """One server process driven over its standard streams."""

    def __init__(self, argv: list[str], cwd, env: dict[str, str], timeout_s: float = 60.0):
        self.argv, self.cwd, self.env, self.timeout_s = argv, cwd, env, timeout_s
        self.stdout_lines: list[bytes] = []
        self._lines: queue.Queue[bytes | None] = queue.Queue()
        self._stderr = bytearray()
        self._proc: subprocess.Popen | None = None
        self._threads: list[threading.Thread] = []
        self._next_id = 1000
        self._closed = False

    # ---- process -------------------------------------------------------------------------------
    def start(self) -> "McpClient":
        self._proc = subprocess.Popen(self.argv, cwd=self.cwd, env=self.env, stdin=subprocess.PIPE,
                                      stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        self._threads = [threading.Thread(target=self._read_stdout, daemon=True),
                         threading.Thread(target=self._read_stderr, daemon=True)]
        for thread in self._threads:
            thread.start()
        return self

    def _read_stdout(self) -> None:
        assert self._proc is not None and self._proc.stdout is not None
        for line in self._proc.stdout:
            self._lines.put(line)
        self._lines.put(None)

    def _read_stderr(self) -> None:
        assert self._proc is not None and self._proc.stderr is not None
        for chunk in iter(lambda: self._proc.stderr.read(4096), b""):
            self._stderr.extend(chunk)

    def send_bytes(self, data: bytes) -> None:
        assert self._proc is not None and self._proc.stdin is not None
        try:
            self._proc.stdin.write(data)
            self._proc.stdin.flush()
        except BrokenPipeError:
            raise ClientError("the server closed its standard input") from None

    def send(self, message) -> None:
        self.send_bytes(encode(message))

    def close_input(self) -> None:
        if self._proc is not None and self._proc.stdin is not None and not self._closed:
            self._closed = True
            try:
                self._proc.stdin.close()
            except BrokenPipeError:
                pass

    def finish(self, timeout_s: float = 30.0) -> Exit:
        """Close standard input, read the rest of standard output and wait for the exit status."""
        if self._proc is None:
            return Exit(None, "")
        self.close_input()
        deadline = time.monotonic() + timeout_s
        while self.read_line(max(0.0, deadline - time.monotonic()), eof_ok=True) is not None:
            pass
        assert self._proc is not None
        try:
            status = self._proc.wait(timeout=max(0.1, deadline - time.monotonic()))
        except subprocess.TimeoutExpired:
            self._proc.kill()
            self._proc.wait()
            status = None
        for thread in self._threads:
            thread.join(timeout=5)
        for stream in (self._proc.stdout, self._proc.stderr):
            if stream is not None:
                stream.close()
        return Exit(status, self._stderr.decode("utf-8", errors="replace"))

    def kill(self) -> None:
        if self._proc is not None and self._proc.poll() is None:
            self._proc.kill()

    # ---- reading -------------------------------------------------------------------------------
    def read_line(self, timeout_s: float | None = None, eof_ok: bool = False) -> bytes | None:
        """The next raw line of standard output (kept in ``stdout_lines``); ``None`` at end of output."""
        try:
            line = self._lines.get(timeout=self.timeout_s if timeout_s is None else timeout_s)
        except queue.Empty:
            if eof_ok:
                return None
            raise ClientError(f"no message within {self.timeout_s if timeout_s is None else timeout_s} s") from None
        if line is None:
            self._lines.put(None)
            if eof_ok:
                return None
            raise ClientError("the server ended its output")
        self.stdout_lines.append(line)
        return line

    def read_message(self, timeout_s: float | None = None) -> dict:
        line = self.read_line(timeout_s)
        try:
            message = json.loads(line)
        except json.JSONDecodeError:
            raise ClientError(f"not a JSON message: {line[:120]!r}") from None
        if not isinstance(message, dict):
            raise ClientError(f"not a JSON object: {line[:120]!r}")
        return message

    def read_until(self, predicate, timeout_s: float | None = None) -> dict:
        """Read messages until one satisfies ``predicate``; every line read is kept."""
        deadline = time.monotonic() + (self.timeout_s if timeout_s is None else timeout_s)
        while True:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                raise ClientError("the awaited message did not arrive")
            message = self.read_message(remaining)
            if predicate(message):
                return message

    # ---- requests ------------------------------------------------------------------------------
    def new_id(self) -> int:
        self._next_id += 1
        return self._next_id

    def request(self, method: str, params: dict | None = None, request_id=None) -> dict:
        """Send a request and return its response (notifications read meanwhile are kept)."""
        rid = self.new_id() if request_id is None else request_id
        message = {"jsonrpc": "2.0", "id": rid, "method": method}
        if params is not None:
            message["params"] = params
        self.send(message)
        return self.read_until(lambda m: m.get("id") == rid and ("result" in m or "error" in m))

    def notify(self, method: str, params: dict | None = None) -> None:
        message = {"jsonrpc": "2.0", "method": method}
        if params is not None:
            message["params"] = params
        self.send(message)

    def initialize(self, client_info: dict | None = None) -> dict:
        response = self.request("initialize", {"protocolVersion": PROTOCOL_VERSION, "capabilities": {},
                                               "clientInfo": client_info or CLIENT_INFO}, request_id=1)
        self.notify("notifications/initialized")
        return response

    def call_tool(self, name: str, arguments: dict, progress_token=None) -> dict:
        params: dict = {"name": name, "arguments": arguments}
        if progress_token is not None:
            params["_meta"] = {"progressToken": progress_token}
        return self.request("tools/call", params)
