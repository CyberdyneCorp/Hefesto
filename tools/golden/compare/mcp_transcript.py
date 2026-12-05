# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""MCP transcript comparator ``mcp-transcript`` (m11-agent-mcp-server design D16, task 14.1).

A *transcript* (``tests/golden/AGENT/mcp/**/*.jsonl``, format ``hefesto.mcp-transcript/1``,
written by ``tools/golden/authoring/mcp_cases.py``) is JSON Lines: a header object, then one
step per line. The steps that send input are driven by ``tools/golden/mcp_client``; this module
reads the *expectation* steps and checks a server's standard output against them. It is pairwise:
``compare(transcript, stdout)`` returns ``None`` when the output satisfies the transcript, else
the first difference.

Rules (the order the MCP 2025-06-18 and JSON-RPC 2.0 texts fix, and the masks of D16):

* Every line of standard output must be one JSON object (the stdio framing: one message per
  line, nothing else on standard output). An empty last line is the final newline.
* Masks, applied to both sides before matching: ``result.serverInfo.version`` and every member
  named in ``MASKED_KEYS`` (durations and times) at any depth become ``"<masked>"``.
* ``notifications/message`` (logging) is ignored unless the header's ``ignore`` list omits it.
* ``notifications/progress`` messages are checked by the ``expect_progress`` steps: for each
  token, the number of notifications is within ``[min, max]``, ``progress`` strictly increases,
  and every one comes before the response whose id is ``for``; none may follow that response.
  A progress notification whose token no step names is a difference.
* Every other message is matched, in order, against the ``expect`` steps, one to one: a missing
  or an extra message is a difference.
* ``expect_none`` steps: no message anywhere matches the pattern (a response for a cancelled id,
  a notification that must not be sent).

Patterns (expected values) are JSON values compared exactly (objects by key set, arrays by
length and order, numbers by value), except for these placeholder forms:

``"$any"``                       any value
``{"$type": T}``                 a JSON value of type T (string, number, integer, boolean, null,
                                 object, array)
``{"$subset": {k: p}}``          an object whose members ``k`` match ``p``; other members allowed;
                                 ``{"$absent": true}`` as ``p`` requires ``k`` to be missing and
                                 ``{"$optional": p}`` allows it to be missing
``{"$in": [p, ...]}``            matches one of the patterns
``{"$regex": R}``                a string that ``re.fullmatch`` es R
``{"$prefix": [p, ...]}``        an array whose first elements match the patterns
``{"$contains": [p, ...], "$excludes": [p, ...]}``
                                 an array with an element matching each ``$contains`` pattern and
                                 none matching an ``$excludes`` pattern (either key may be omitted)
``{"$parity": NAME}``            the result of the equivalent script; ``mcp_client`` replaces it
                                 with the text the script printed before comparing. An unresolved
                                 ``$parity`` is a difference.

``canonicalize`` gives the masked output as canonical JSON per line (sorted keys, no spaces), the
form ``replay`` saves and the cross-platform determinism check compares (design D17).
"""
from __future__ import annotations

import json
import re
import sys
from dataclasses import dataclass, field

NAME = "mcp-transcript"
FORMAT = "hefesto.mcp-transcript/1"
MASK = "<masked>"
MASKED_KEYS = ("duration_ms", "durationMs", "elapsed_ms", "time", "timestamp", "started")
DEFAULT_IGNORE = ("notifications/message",)
SEND_KEYS = ("send", "send_text", "send_b64", "send_repeat")
STEP_KEYS = (*SEND_KEYS, "expect", "expect_progress", "expect_none", "await", "clock", "stub", "close", "exit")
_TYPES = {
    "string": lambda v: isinstance(v, str),
    "number": lambda v: isinstance(v, (int, float)) and not isinstance(v, bool),
    "integer": lambda v: isinstance(v, int) and not isinstance(v, bool),
    "boolean": lambda v: isinstance(v, bool),
    "null": lambda v: v is None,
    "object": lambda v: isinstance(v, dict),
    "array": lambda v: isinstance(v, list),
}


class TranscriptError(ValueError):
    """A malformed transcript file."""


@dataclass
class Transcript:
    header: dict
    steps: list[dict] = field(default_factory=list)

    @property
    def ignore(self) -> tuple[str, ...]:
        return tuple(self.header.get("ignore", DEFAULT_IGNORE))


def step_kind(step: dict) -> str:
    kinds = [k for k in STEP_KEYS if k in step]
    if len(kinds) != 1:
        raise TranscriptError(f"a step needs exactly one of {', '.join(STEP_KEYS)}: {json.dumps(step)[:120]}")
    return kinds[0]


def parse_transcript(text: str) -> Transcript:
    lines = [line for line in text.splitlines() if line.strip()]
    if not lines:
        raise TranscriptError("empty transcript")
    try:
        objects = [json.loads(line) for line in lines]
    except json.JSONDecodeError as error:
        raise TranscriptError(f"not JSON Lines: {error}") from None
    header = objects[0]
    if not isinstance(header, dict) or header.get("format") != FORMAT:
        raise TranscriptError(f"the first line must be a header with \"format\": \"{FORMAT}\"")
    for step in objects[1:]:
        if not isinstance(step, dict):
            raise TranscriptError("every step must be a JSON object")
        step_kind(step)
    return Transcript(header, objects[1:])


def mask(value):
    """``value`` with the D16 masks applied (a new value; the input is not changed)."""
    if isinstance(value, dict):
        out = {k: (MASK if k in MASKED_KEYS else mask(v)) for k, v in value.items()}
        info = out.get("result", {}).get("serverInfo") if isinstance(out.get("result"), dict) else None
        if isinstance(info, dict) and "version" in info:
            info["version"] = MASK
        return out
    if isinstance(value, list):
        return [mask(v) for v in value]
    return value


def canonical(value) -> str:
    return json.dumps(value, sort_keys=True, separators=(",", ":"), ensure_ascii=False)


# ---- pattern matching ------------------------------------------------------------------------

def _is_form(pattern, key: str) -> bool:
    return isinstance(pattern, dict) and key in pattern


def _match_subset(pattern: dict, value, path: str) -> str | None:
    if not isinstance(value, dict):
        return f"{path}: expected an object, got {canonical(value)[:80]}"
    for key, sub in pattern.items():
        if _is_form(sub, "$absent"):
            if key in value:
                return f"{path}.{key}: must be absent"
            continue
        if _is_form(sub, "$optional"):
            if key in value:
                problem = match(sub["$optional"], value[key], f"{path}.{key}")
                if problem:
                    return problem
            continue
        if key not in value:
            return f"{path}.{key}: missing"
        problem = match(sub, value[key], f"{path}.{key}")
        if problem:
            return problem
    return None


def _match_array_forms(pattern: dict, value, path: str) -> str | None:
    if not isinstance(value, list):
        return f"{path}: expected an array, got {canonical(value)[:80]}"
    prefix = pattern.get("$prefix", [])
    if len(value) < len(prefix):
        return f"{path}: expected at least {len(prefix)} elements, got {len(value)}"
    for index, sub in enumerate(prefix):
        problem = match(sub, value[index], f"{path}[{index}]")
        if problem:
            return problem
    for sub in pattern.get("$contains", []):
        if all(match(sub, item, path) for item in value):
            return f"{path}: no element matches {canonical(sub)[:100]}"
    for sub in pattern.get("$excludes", []):
        hit = next((i for i, item in enumerate(value) if match(sub, item, path) is None), None)
        if hit is not None:
            return f"{path}[{hit}]: must not match {canonical(sub)[:100]}"
    return None


def _match_form(pattern: dict, value, path: str) -> str | None:
    if "$type" in pattern:
        check = _TYPES.get(pattern["$type"])
        if check is None:
            raise TranscriptError(f"unknown $type {pattern['$type']!r}")
        return None if check(value) else f"{path}: expected {pattern['$type']}, got {canonical(value)[:80]}"
    if "$subset" in pattern:
        return _match_subset(pattern["$subset"], value, path)
    if "$in" in pattern:
        ok = any(match(p, value, path) is None for p in pattern["$in"])
        return None if ok else f"{path}: {canonical(value)[:80]} is none of {canonical(pattern['$in'])[:100]}"
    if "$regex" in pattern:
        ok = isinstance(value, str) and re.fullmatch(pattern["$regex"], value) is not None
        return None if ok else f"{path}: {canonical(value)[:80]} does not match /{pattern['$regex']}/"
    if "$parity" in pattern:
        return f"{path}: unresolved $parity {pattern['$parity']!r} (run through mcp_client)"
    return _match_array_forms(pattern, value, path)


_FORMS = ("$type", "$subset", "$in", "$regex", "$parity", "$prefix", "$contains", "$excludes")


def match(pattern, value, path: str = "$") -> str | None:
    """``None`` when ``value`` matches ``pattern``, else where and why it does not."""
    if pattern == "$any":
        return None
    if isinstance(pattern, dict) and any(k in pattern for k in _FORMS):
        return _match_form(pattern, value, path)
    if isinstance(pattern, dict):
        if not isinstance(value, dict):
            return f"{path}: expected an object, got {canonical(value)[:80]}"
        if set(pattern) != set(value):
            return f"{path}: members {sorted(value)} differ from {sorted(pattern)}"
        return _match_subset(pattern, value, path)
    if isinstance(pattern, list):
        if not isinstance(value, list) or len(value) != len(pattern):
            return f"{path}: expected {canonical(pattern)[:100]}, got {canonical(value)[:100]}"
        for index, (sub, item) in enumerate(zip(pattern, value)):
            problem = match(sub, item, f"{path}[{index}]")
            if problem:
                return problem
        return None
    same = type(pattern) is type(value) or (_TYPES["number"](pattern) and _TYPES["number"](value))
    return None if same and pattern == value else f"{path}: expected {canonical(pattern)[:80]}, got {canonical(value)[:80]}"


# ---- output parsing and ordering -------------------------------------------------------------

def parse_output(data: bytes) -> tuple[list[dict], str | None]:
    """The messages of a server's standard output, or the first framing difference."""
    text = data.decode("utf-8", errors="replace")
    lines = text.split("\n")
    if lines and lines[-1] == "":
        lines.pop()
    messages = []
    for number, line in enumerate(lines, start=1):
        try:
            message = json.loads(line)
        except json.JSONDecodeError:
            return messages, f"stdout line {number} is not one JSON message: {line[:120]!r}"
        if not isinstance(message, dict):
            return messages, f"stdout line {number} is not a JSON object: {line[:120]!r}"
        messages.append(mask(message))
    return messages, None


def _progress_token(message: dict):
    if message.get("method") != "notifications/progress":
        return None
    params = message.get("params")
    return params.get("progressToken") if isinstance(params, dict) else None


def _is_response(message: dict) -> bool:
    return "id" in message and ("result" in message or "error" in message)


def _check_progress(steps: list[dict], messages: list[dict]) -> str | None:
    tokens = {json.dumps(s["expect_progress"]["token"]): s["expect_progress"] for s in steps if "expect_progress" in s}
    for index, message in enumerate(messages):
        token = _progress_token(message)
        if message.get("method") == "notifications/progress" and json.dumps(token) not in tokens:
            return f"message {index + 1}: progress for unexpected token {canonical(token)}"
    for key, spec in tokens.items():
        problem = _check_one_token(json.loads(key), spec, messages)
        if problem:
            return problem
    return None


def _check_one_token(token, spec: dict, messages: list[dict]) -> str | None:
    positions = [i for i, m in enumerate(messages) if _progress_token(m) == token
                 and m.get("method") == "notifications/progress"]
    count = len(positions)
    if count < spec.get("min", 0) or (spec.get("max") is not None and count > spec["max"]):
        return f"progress {canonical(token)}: {count} notifications, expected {spec.get('min', 0)}..{spec.get('max')}"
    values = [messages[i]["params"].get("progress") for i in positions]
    if any(not _TYPES["number"](v) for v in values):
        return f"progress {canonical(token)}: a notification has no numeric progress"
    if any(b <= a for a, b in zip(values, values[1:])):
        return f"progress {canonical(token)}: progress not strictly increasing {values}"
    response = next((i for i, m in enumerate(messages) if _is_response(m) and m.get("id") == spec.get("for")), None)
    if response is not None and positions and positions[-1] > response:
        return f"progress {canonical(token)}: notification after the response to id {canonical(spec.get('for'))}"
    return None


def compare_messages(transcript: Transcript, messages: list[dict]) -> str | None:
    """The first difference between the expectation steps and parsed, masked output messages."""
    problem = _check_progress(transcript.steps, messages)
    if problem:
        return problem
    for step in transcript.steps:
        if "expect_none" in step:
            hit = next((i for i, m in enumerate(messages) if match(step["expect_none"], m) is None), None)
            if hit is not None:
                return f"message {hit + 1} must not be sent: {canonical(messages[hit])[:160]}"
    ignore = transcript.ignore
    relevant = [m for m in messages if m.get("method") not in ignore and m.get("method") != "notifications/progress"]
    expected = [s for s in transcript.steps if "expect" in s]
    for index, step in enumerate(expected):
        if index >= len(relevant):
            return f"expectation {index + 1} ({step.get('ref', 'no ref')}): no message; expected {canonical(step['expect'])[:160]}"
        problem = match(mask(step["expect"]), relevant[index])
        if problem:
            return f"expectation {index + 1} ({step.get('ref', 'no ref')}): {problem}"
    if len(relevant) > len(expected):
        return f"unexpected message {len(expected) + 1}: {canonical(relevant[len(expected)])[:160]}"
    return None


def compare(expected: bytes, actual: bytes) -> str | None:
    """Pairwise verdict: ``expected`` is a transcript, ``actual`` the server's standard output."""
    try:
        transcript = parse_transcript(expected.decode("utf-8"))
    except (UnicodeDecodeError, TranscriptError) as error:
        return f"transcript: {error}"
    messages, problem = parse_output(actual)
    return problem or compare_messages(transcript, messages)


def canonicalize(data: bytes) -> bytes:
    """Masked output as canonical JSON per line; lines that are not JSON are kept as they are."""
    out = []
    for line in data.decode("utf-8", errors="replace").split("\n"):
        if not line:
            continue
        try:
            out.append(canonical(mask(json.loads(line))))
        except json.JSONDecodeError:
            out.append(line)
    return ("\n".join(out) + "\n").encode("utf-8") if out else b""


# ---- self-test -------------------------------------------------------------------------------

def _lines(*objects) -> bytes:
    return ("\n".join(json.dumps(o) for o in objects) + "\n").encode("utf-8")


_HEADER = {"format": FORMAT, "id": "SELF"}
_INIT = {"jsonrpc": "2.0", "id": 1, "result": {"protocolVersion": "2025-06-18",
                                               "serverInfo": {"name": "hefesto", "version": "1.2.3"}}}
_INIT_PATTERN = {"jsonrpc": "2.0", "id": 1, "result": {"protocolVersion": "2025-06-18",
                                                       "serverInfo": {"name": "hefesto", "version": "9.9.9"}}}
_PONG = {"jsonrpc": "2.0", "id": 2, "result": {}}
_ERR = {"jsonrpc": "2.0", "id": None, "error": {"code": -32600, "message": "batch", "data": {"code": "MCP-PROTO-002"}}}
_ERR_PATTERN = {"jsonrpc": "2.0", "id": None, "error": {"code": -32600, "message": {"$type": "string"},
                                                        "data": {"$subset": {"code": "MCP-PROTO-002"}}}}


def _progress(token, value):
    return {"jsonrpc": "2.0", "method": "notifications/progress", "params": {"progressToken": token, "progress": value}}


_CALL = {"jsonrpc": "2.0", "id": 7, "result": {"content": [{"type": "text", "text": "3"}], "isError": False}}
_PROGRESS_STEPS = [{"expect_progress": {"token": "p", "for": 7, "min": 1}}, {"expect": {"$subset": {"id": 7}}}]
_LOG = {"jsonrpc": "2.0", "method": "notifications/message", "params": {"level": "warning", "data": "x"}}

# (label, transcript steps, actual stdout, should match)
SELF_TEST_PAIRS = (
    ("identical up to the masked version", [{"expect": _INIT_PATTERN}], _lines(_INIT), True),
    ("placeholders", [{"expect": _ERR_PATTERN}], _lines(_ERR), True),
    ("wrong error code", [{"expect": _ERR_PATTERN}],
     _lines({**_ERR, "error": {**_ERR["error"], "code": -32700}}), False),
    ("missing message", [{"expect": _INIT_PATTERN}, {"expect": _PONG}], _lines(_INIT), False),
    ("extra message", [{"expect": _INIT_PATTERN}], _lines(_INIT, _PONG), False),
    ("logging ignored", [{"expect": _PONG}], _lines(_LOG, _PONG), True),
    ("non-JSON line on stdout", [{"expect": _PONG}], b"hello\n" + _lines(_PONG), False),
    ("progress before the response", _PROGRESS_STEPS, _lines(_progress("p", 1), _progress("p", 2), _CALL), True),
    ("progress after the response", _PROGRESS_STEPS, _lines(_progress("p", 1), _CALL, _progress("p", 2)), False),
    ("progress not increasing", _PROGRESS_STEPS, _lines(_progress("p", 2), _progress("p", 2), _CALL), False),
    ("progress without a token step", [{"expect": {"$subset": {"id": 7}}}], _lines(_progress("p", 1), _CALL), False),
    ("nothing for a cancelled id", [{"expect_none": {"$subset": {"id": 7}}}, {"expect": _PONG}], _lines(_PONG), True),
    ("response for a cancelled id", [{"expect_none": {"$subset": {"id": 7}}}, {"expect": _PONG}],
     _lines(_CALL, _PONG), False),
    ("unresolved parity", [{"expect": {"$subset": {"result": {"$subset": {"content": {"$prefix": [
        {"type": "text", "text": {"$parity": "text"}}]}}}}}}], _lines(_CALL), False),
    ("content prefix and optional isError", [{"expect": {"$subset": {"result": {"$subset": {
        "content": {"$prefix": [{"type": "text", "text": "3"}]}, "isError": {"$optional": False}}}}}}],
     _lines(_CALL), True),
)


def self_test(stream=sys.stdout) -> int:
    """Run SELF_TEST_PAIRS; 0 when every verdict is the expected one, else 1."""
    failures = 0
    for label, steps, actual, should_match in SELF_TEST_PAIRS:
        expected = _lines(_HEADER, *steps)
        difference = compare(expected, actual)
        ok = (difference is None) == should_match
        failures += not ok
        verdict = "equivalent" if difference is None else f"different: {difference}"
        print(f"{'ok  ' if ok else 'FAIL'} {NAME} {label}: {verdict}", file=stream)
    total = len(SELF_TEST_PAIRS)
    print(f"mcp-transcript self-test: {total - failures}/{total} passed", file=stream)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(self_test())
