# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Sign-off results comparators (m13-tapeout-signoff design D12, task 6.2).

``signoff-results``
    Two sign-off results documents (``results.json`` of capability ``tapeout-signoff-checklist``, or a
    reference step's result JSON) compared as JSON values, not as bytes:

    * every object member named ``timing`` is removed, at any depth (timestamps, durations and host names
      live there, Requirement "Run folders and report details");
    * the arrays named in ``SET_KEYS`` (``offenders``, ``markers``) are offender sets: compared as sets of
      their canonical JSON elements, so their order and repeats do not matter;
    * everything else is compared exactly, objects by key regardless of key order.

    The canonical form is the JSON text with sorted keys, so a difference is reported at its line.

``signoff-results-subset``
    A hand oracle (a run of ``oracle.json``, written by ``authoring/signoff_cases.py``) against a run's
    ``results.json``; pairwise, the first unmet expectation is the difference. After the ``timing`` members
    are removed from both sides:

    * an expected object matches when each of its members matches the actual member of the same key;
    * ``items`` (and ``attach``) arrays are matched element by element through the ``id`` (``report``) key;
      ``rest`` gives the members every actual item that the expected ``items`` do not name must match;
    * ``messages``: each expected string must be contained in the text of one actual message (a string,
      or an object's ``text``);
    * ``SET_KEYS`` arrays: equal sizes, and each expected element matches a distinct actual element;
    * other arrays and scalars must be equal.

    Members of the oracle that describe the run rather than its results (``name``, ``same_items_as``,
    ``staleness``, ``junit``, ``reports``, ``match``, ``waive``) are left to the replay harness that
    interprets them and are not compared here.
"""
from __future__ import annotations

import json

NAME = "signoff-results"
SUBSET = "signoff-results-subset"
SET_KEYS = ("offenders", "markers")
KEYED_ARRAYS = {"items": "id", "attach": "report"}
HARNESS_KEYS = ("name", "same_items_as", "staleness", "junit", "reports", "match", "waive", "rest")


def without_timing(value):
    if isinstance(value, dict):
        return {k: without_timing(v) for k, v in value.items() if k != "timing"}
    if isinstance(value, list):
        return [without_timing(v) for v in value]
    return value


def _canonical_sets(value, key: str | None = None):
    if isinstance(value, dict):
        return {k: _canonical_sets(v, k) for k, v in value.items()}
    if isinstance(value, list):
        items = [_canonical_sets(v) for v in value]
        if key in SET_KEYS:
            return sorted({json.dumps(v, sort_keys=True) for v in items})
        return items
    return value


def _load(data: bytes):
    try:
        return json.loads(data.decode("utf-8"))
    except (UnicodeDecodeError, json.JSONDecodeError) as error:
        raise ValueError(f"not JSON: {error}") from None


def canonicalize(data: bytes) -> bytes:
    """``data`` without ``timing`` members, offender sets sorted and deduplicated, keys sorted."""
    try:
        value = _load(data)
    except ValueError:
        return b"<not json>\n" + data
    return (json.dumps(_canonical_sets(without_timing(value)), indent=1, sort_keys=True) + "\n").encode("utf-8")


def compare(expected: bytes, actual: bytes) -> str | None:
    """Pairwise form of ``signoff-results``: the first differing line, or None."""
    exp, act = canonicalize(expected), canonicalize(actual)
    if exp == act:
        return None
    for number, (e, a) in enumerate(zip(exp.split(b"\n"), act.split(b"\n")), start=1):
        if e != a:
            return f"line {number}: expected {e[:120]!r}, got {a[:120]!r}"
    return "length differs"


# --- subset ------------------------------------------------------------------------------------------------

def _message_text(message) -> str:
    return message.get("text", "") if isinstance(message, dict) else str(message)


def _match_messages(expected: list, actual, path: str) -> str | None:
    if not isinstance(actual, list):
        return f"{path}: expected a message list"
    texts = [_message_text(m) for m in actual]
    for wanted in expected:
        if not any(str(wanted) in text for text in texts):
            return f"{path}: no message contains {wanted!r}"
    return None


def _match_set(expected: list, actual, path: str) -> str | None:
    if not isinstance(actual, list) or len(actual) != len(expected):
        size = len(actual) if isinstance(actual, list) else "no"
        return f"{path}: expected {len(expected)} element(s), got {size}"
    remaining = list(actual)
    for wanted in expected:
        found = next((i for i, got in enumerate(remaining) if match(wanted, got) is None), None)
        if found is None:
            return f"{path}: no element matches {json.dumps(wanted, sort_keys=True)}"
        remaining.pop(found)
    return None


def _match_keyed(expected: list, actual, key: str, path: str, rest: dict | None) -> str | None:
    if not isinstance(actual, list):
        return f"{path}: expected an array"
    by_key = {a.get(key): a for a in actual if isinstance(a, dict)}
    named = set()
    for wanted in expected:
        named.add(wanted.get(key))
        got = by_key.get(wanted.get(key))
        if got is None:
            return f"{path}: no element with {key} {wanted.get(key)!r}"
        difference = match(wanted, got, f"{path}[{wanted.get(key)}]")
        if difference:
            return difference
    for other_key, got in by_key.items():
        if rest is not None and other_key not in named:
            difference = match(rest, got, f"{path}[{other_key}] (rest)")
            if difference:
                return difference
    return None


def _match_member(key: str, wanted, got, path: str, parent: dict) -> str | None:
    if key == "messages" and isinstance(wanted, list):
        return _match_messages(wanted, got, path)
    if key in SET_KEYS and isinstance(wanted, list):
        return _match_set(wanted, got, path)
    if key in KEYED_ARRAYS and isinstance(wanted, list):
        return _match_keyed(wanted, got, KEYED_ARRAYS[key], path, parent.get("rest") if key == "items" else None)
    return match(wanted, got, path)


def match(expected, actual, path: str = "$") -> str | None:
    """None when ``actual`` meets every expectation of ``expected`` (rules in the module docstring)."""
    if isinstance(expected, dict):
        if not isinstance(actual, dict):
            return f"{path}: expected an object"
        for key, wanted in expected.items():
            if key in HARNESS_KEYS and path == "$":
                continue
            if key not in actual:
                return f"{path}.{key}: missing"
            difference = _match_member(key, wanted, actual[key], f"{path}.{key}", expected)
            if difference:
                return difference
        return None
    if expected != actual:
        return f"{path}: expected {json.dumps(expected)}, got {json.dumps(actual)}"
    return None


def compare_subset(expected: bytes, actual: bytes) -> str | None:
    """Pairwise ``signoff-results-subset``: the first unmet expectation of the oracle, or None."""
    try:
        exp, act = without_timing(_load(expected)), without_timing(_load(actual))
    except ValueError as error:
        return str(error)
    return match(exp, act)


def canonicalize_subset(data: bytes) -> bytes:
    """The canonical text shown for a subset comparison (the verdict is ``compare_subset``'s)."""
    return canonicalize(data)


# Self-test pairs (comparator, label, expected, actual, should match), run by `python3 -m compare --self-test`.
_RUN = {"schema": 1, "input_sha256": "ab", "timing": {"started": "2026-12-02T10:00:00Z", "seconds": 3.5},
        "items": [{"id": "top-cell", "result": "pass", "timing": {"seconds": 0.1}},
                  {"id": "zero-area", "result": "fail", "messages": [{"code": "TAPEOUT-SIGNOFF-101",
                                                                      "text": "zero-area BOUNDARY in vendor_cell"}],
                   "offenders": [{"cell": "c", "layer": [68, 20]}, {"cell": "d", "layer": [68, 20]}]},
                  {"id": "lvs", "result": "not-run"}]}


def _with(**changes) -> bytes:
    run = json.loads(json.dumps(_RUN))
    for key, value in changes.items():
        run[key] = value
    return json.dumps(run).encode()


def _reordered() -> bytes:
    run = json.loads(json.dumps(_RUN))
    run["items"][1]["offenders"].reverse()
    run["timing"] = {"started": "2026-12-03T00:00:00Z", "seconds": 9.0}
    return json.dumps(run, indent=4).encode()


def _offender_moved() -> bytes:
    run = json.loads(json.dumps(_RUN))
    run["items"][1]["offenders"][0]["layer"] = [68, 16]
    return json.dumps(run).encode()


_ORACLE = json.dumps({"name": "vendor", "items": [
    {"id": "zero-area", "result": "fail", "messages": ["vendor_cell"],
     "offenders": [{"cell": "d"}, {"cell": "c"}]}], "rest": {"result": "pass"}}).encode()

SELF_TEST_PAIRS = (
    (NAME, "timing and offender order ignored", json.dumps(_RUN).encode(), _reordered(), True),
    (NAME, "offender changed", json.dumps(_RUN).encode(), _offender_moved(), False),
    (NAME, "input hash changed", json.dumps(_RUN).encode(), _with(input_sha256="cd"), False),
    (SUBSET, "oracle met except rest", _ORACLE, json.dumps(_RUN).encode(), False),
    (SUBSET, "oracle met", _ORACLE.replace(b'"rest": {"result": "pass"}', b'"rest": {}'), json.dumps(_RUN).encode(),
     True),
    (SUBSET, "oracle offender missing", _ORACLE, _offender_moved().replace(b'"d"', b'"e"'), False),
)


def self_test(stream) -> int:
    """Run SELF_TEST_PAIRS through the registered comparators; 0 when every verdict is the expected one."""
    from . import compare_bytes  # the package imports this module first

    failures = 0
    for comparator, label, expected, actual, should_match in SELF_TEST_PAIRS:
        result = compare_bytes(expected, actual, comparator)
        ok = result.equal == should_match
        failures += not ok
        verdict = "equivalent" if result.equal else f"different: {result.detail}"
        print(f"{'ok  ' if ok else 'FAIL'} {comparator} {label}: {verdict}", file=stream)
    print(f"signoff self-test: {len(SELF_TEST_PAIRS) - failures}/{len(SELF_TEST_PAIRS)} passed", file=stream)
    return 1 if failures else 0
