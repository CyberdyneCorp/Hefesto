# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Drives one transcript (``hefesto.mcp-transcript/1``) through a server process.

The send steps are written as they come; an ``expect`` step reads up to the next message that is
neither a ``notifications/progress`` nor an ignored method, so the server's answer to each request
arrives before the next step is sent (closing standard input early would cancel a call in progress,
requirement "Headless stdio server"); an ``await`` step reads until a message matches its pattern.
``expect_progress`` and ``expect_none`` read nothing: the comparator checks them on the whole
output. At the end standard input is closed and the rest of the output is read. The verdict is the
``mcp-transcript`` comparator's, plus the ``exit`` step's status and standard-error checks.
"""
from __future__ import annotations

import base64
import json
import re
from dataclasses import dataclass

from compare import mcp_transcript

from .client import ClientError, Exit, McpClient


@dataclass
class DriveResult:
    stdout: bytes
    exit: Exit
    error: str | None = None


def _relevant(ignore):
    def check(message: dict) -> bool:
        method = message.get("method")
        return method != "notifications/progress" and method not in ignore
    return check


def _send(client: McpClient, step: dict) -> None:
    if "send" in step:
        client.send(step["send"])
    elif "send_text" in step:
        client.send_bytes(step["send_text"].encode("utf-8") + b"\n")
    elif "send_b64" in step:
        client.send_bytes(base64.b64decode(step["send_b64"]))
    else:
        spec = step["send_repeat"]
        body = spec.get("prefix", "") + spec["text"] * spec["count"] + spec.get("suffix", "\n")
        client.send_bytes(body.encode("utf-8"))


def _run_step(client: McpClient, step: dict, ignore) -> None:
    kind = mcp_transcript.step_kind(step)
    if kind in mcp_transcript.SEND_KEYS:
        _send(client, step)
    elif kind == "expect":
        client.read_until(_relevant(ignore))
    elif kind == "await":
        pattern = mcp_transcript.mask(step["await"])
        client.read_until(lambda m: mcp_transcript.match(pattern, mcp_transcript.mask(m)) is None)
    elif kind == "close":
        client.close_input()
    elif kind in ("clock", "stub"):
        raise ClientError(f"step '{kind}' belongs to the fake-clock harness (tests/unit/mcp)")


def drive(client: McpClient, transcript: mcp_transcript.Transcript) -> DriveResult:
    """Run every step; never raises for a server fault (the fault is the result's ``error``)."""
    error = None
    try:
        client.start()
        for step in transcript.steps:
            _run_step(client, step, transcript.ignore)
    except (ClientError, OSError) as failure:
        error = str(failure)
    result_exit = client.finish(transcript.header.get("exit_timeout_s", 30))
    return DriveResult(b"".join(client.stdout_lines), result_exit, error)


def check_exit(transcript: mcp_transcript.Transcript, result: DriveResult) -> str | None:
    """The ``exit`` step's checks: status, empty standard output, standard-error contents."""
    spec = next((s["exit"] for s in transcript.steps if "exit" in s), {"status": 0})
    if result.exit.status != spec.get("status", 0):
        return f"exit status {result.exit.status}, expected {spec.get('status', 0)}"
    if spec.get("stdout_empty") and result.stdout:
        return f"standard output not empty: {result.stdout[:120]!r}"
    lines = [line for line in result.exit.stderr.splitlines() if line.strip()]
    if "stderr_lines" in spec and len(lines) != spec["stderr_lines"]:
        return f"{len(lines)} standard-error lines, expected {spec['stderr_lines']}: {lines[:3]}"
    missing = [text for text in spec.get("stderr_contains", []) if text not in result.exit.stderr]
    return f"standard error lacks {missing}: {result.exit.stderr[:200]!r}" if missing else None


def expand_steps(transcript: mcp_transcript.Transcript, expand) -> mcp_transcript.Transcript:
    """The transcript with ``expand`` applied to every string of its steps (``{outside}`` and the like)."""
    def walk(value):
        if isinstance(value, str):
            return expand(value)
        if isinstance(value, dict):
            return {k: walk(v) for k, v in value.items()}
        if isinstance(value, list):
            return [walk(v) for v in value]
        return value
    return mcp_transcript.Transcript(transcript.header, walk(transcript.steps))


def resolve_parity(transcript: mcp_transcript.Transcript, values: dict[str, str]) -> mcp_transcript.Transcript:
    """The transcript with every ``{"$parity": NAME}`` replaced by ``values[NAME]`` (an integer for
    ``{"$parity": NAME, "$as": "int"}``, when the text is one)."""
    def walk(value):
        if isinstance(value, dict):
            if set(value) == {"$parity"}:
                return values.get(value["$parity"], value)
            if set(value) == {"$parity", "$as"} and value["$as"] == "int":
                text = values.get(value["$parity"], "").strip()
                return int(text) if re.fullmatch(r"-?[0-9]+", text) else value
            return {k: walk(v) for k, v in value.items()}
        if isinstance(value, list):
            return [walk(v) for v in value]
        return value
    return mcp_transcript.Transcript(transcript.header, walk(json.loads(json.dumps(transcript.steps))))
