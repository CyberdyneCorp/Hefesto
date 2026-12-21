# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""A pipelined stdio MCP client with arrival timestamps, for bench/mcp (m11-agent-mcp-server D20, task 19.1).

Requests can be written back to back without waiting (``send_many``); a reader thread stamps every
line of standard output with ``time.perf_counter()`` as it arrives, so a workload measures from its
own send time to the arrival of the response it waits for. Standard library only. The process is
reaped with ``os.wait4`` so the caller gets its peak resident set (``ru_maxrss``).
"""
from __future__ import annotations

import json
import os
import subprocess
import sys
import threading
import time
from dataclasses import dataclass


class BenchError(RuntimeError):
    pass


@dataclass
class Message:
    at: float
    body: dict


def max_rss_bytes(rusage) -> int:
    """``ru_maxrss`` in bytes (bytes on macOS, KiB on Linux)."""
    return int(rusage.ru_maxrss) if sys.platform == "darwin" else int(rusage.ru_maxrss) * 1024


class Client:
    def __init__(self, argv: list[str], cwd, env: dict[str, str]):
        self.started = time.perf_counter()
        self.proc = subprocess.Popen(argv, cwd=cwd, env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                     stderr=subprocess.DEVNULL)
        self.messages: list[Message] = []
        self.responses: dict = {}  # request id (JSON text) -> Message
        self.eof = False
        self._changed = threading.Condition()
        self._next_id = 1
        self._reader = threading.Thread(target=self._read, daemon=True)
        self._reader.start()

    def _read(self) -> None:
        assert self.proc.stdout is not None
        for line in self.proc.stdout:
            message = Message(time.perf_counter(), json.loads(line))
            body = message.body
            with self._changed:
                self.messages.append(message)
                if "id" in body and ("result" in body or "error" in body):
                    self.responses[json.dumps(body["id"])] = message
                self._changed.notify_all()
        with self._changed:
            self.eof = True
            self._changed.notify_all()

    def next_id(self) -> int:
        self._next_id += 1
        return self._next_id

    @staticmethod
    def request(rid: int, method: str, params: dict | None = None) -> dict:
        message = {"jsonrpc": "2.0", "id": rid, "method": method}
        if params is not None:
            message["params"] = params
        return message

    def call_message(self, name: str, arguments: dict, token=None) -> dict:
        params: dict = {"name": name, "arguments": arguments}
        if token is not None:
            params["_meta"] = {"progressToken": token}
        return self.request(self.next_id(), "tools/call", params)

    def send_many(self, messages: list[dict]) -> float:
        """Writes the messages in one write; returns the time just before the write."""
        assert self.proc.stdin is not None
        data = b"".join(json.dumps(m, separators=(",", ":")).encode() + b"\n" for m in messages)
        sent = time.perf_counter()
        self.proc.stdin.write(data)
        self.proc.stdin.flush()
        return sent

    def send(self, message: dict) -> float:
        return self.send_many([message])

    def _wait_for(self, found, timeout_s: float):
        deadline = time.monotonic() + timeout_s
        with self._changed:
            while True:
                hit = found()
                if hit is not None:
                    return hit
                if self.eof:
                    raise BenchError("the server closed its standard output")
                if not self._changed.wait(max(0.0, deadline - time.monotonic())):
                    raise BenchError(f"timed out after {timeout_s} s")

    def wait(self, predicate, timeout_s: float = 600.0, start: int = 0) -> Message:
        """The first message from index ``start`` on that satisfies ``predicate``."""
        return self._wait_for(lambda: next((m for m in self.messages[start:] if predicate(m.body)), None), timeout_s)

    def response(self, rid, timeout_s: float = 600.0) -> Message:
        key = json.dumps(rid)
        return self._wait_for(lambda: self.responses.get(key), timeout_s)

    def roundtrip(self, message: dict, timeout_s: float = 600.0) -> tuple[float, dict]:
        sent = self.send(message)
        got = self.response(message["id"], timeout_s)
        return got.at - sent, got.body

    def call(self, name: str, arguments: dict, timeout_s: float = 600.0) -> tuple[float, dict]:
        seconds, body = self.roundtrip(self.call_message(name, arguments), timeout_s)
        if "error" in body or body.get("result", {}).get("isError"):
            raise BenchError(f"{name}: {json.dumps(body)[:300]}")
        return seconds, body

    def initialize(self, timeout_s: float = 120.0) -> float:
        """Sends initialize and initialized; returns the seconds from process start to the response."""
        params = {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "mcp-bench", "version": "1"}}
        message = self.request(1, "initialize", params)
        self.send(message)
        got = self.response(1, timeout_s)
        self.send({"jsonrpc": "2.0", "method": "notifications/initialized"})
        return got.at - self.started

    def finish(self, timeout_s: float = 120.0) -> int:
        """Closes standard input and reaps the process; returns its peak resident set in bytes."""
        assert self.proc.stdin is not None
        self.proc.stdin.close()
        self._reader.join(timeout_s)
        _, status, rusage = os.wait4(self.proc.pid, 0)
        self.proc.returncode = os.waitstatus_to_exitcode(status)
        return max_rss_bytes(rusage)


def run_reaped(argv: list[str], cwd, env: dict[str, str]) -> tuple[float, int, int]:
    """Runs a process to its end with its output discarded; returns (seconds, peak RSS in bytes, exit code)."""
    start = time.perf_counter()
    proc = subprocess.Popen(argv, cwd=cwd, env=env, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                            stderr=subprocess.DEVNULL)
    _, status, rusage = os.wait4(proc.pid, 0)
    proc.returncode = os.waitstatus_to_exitcode(status)
    return time.perf_counter() - start, max_rss_bytes(rusage), proc.returncode
