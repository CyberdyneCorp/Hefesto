# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Pairwise comparator ``density-json``: Hefesto's density report JSON (schema ``hefesto.density/1``).

openspec/changes/m13-tapeout-fill design D11 and D16; spec tapeout-fill-and-density, requirement "Density
report" (windows in row-major order, y then x; fixed key order). Both sides must be JSON objects whose
``schema`` is ``hefesto.density/1``. The name selects the mode:

``density-json``
    Exact, for Hefesto-referenced cases (TAPEOUT-FILL-DEN-08, TAPEOUT-FILL-DEN-09): every object has the same
    keys in the same order, every array the same length and order, every string, boolean, null and number
    the same value (numbers compared as parsed JSON values, so ``0.5`` equals ``0.50``).
``density-json:tol=<abs>``
    For KLayout-referenced cases (TAPEOUT-FILL-DEN-06, -07, -10, TAPEOUT-FILL-07, -10): the expected side is
    a *projection* written from the deck's report (tools/golden/authoring/tapeout_fill_klayout.py), holding
    only what the deck states. Every key of an expected object must be in the actual object and match;
    other actual keys and the key order are not compared; the expected keys ``reference`` (the deck and tool
    the projection came from) and ``deck`` (a rule's deck-side notes) are not compared. Numbers match within
    ``abs``. Arrays of objects carrying ``id`` are matched by ``id`` and arrays of objects carrying ``origin``
    by ``origin`` (each expected
    element must have its partner; actual may have more); other arrays element by element, same length.
    An expected rule's ``failing_windows`` (the windows a deck reports, which are only the violating ones)
    is matched against the actual rule's ``windows`` whose ``pass`` is false: the same origins, each
    ``value`` within ``abs``. When the actual rule carries ``failing_windows`` itself (a fresh capture of the
    deck compared with the committed one, ``capture.py --verify``), the two lists are matched directly.

The fields this relies on in ``hefesto.density/1`` are ``schema``, ``rules`` (objects with ``id``),
a rule's ``pass``, ``value`` and ``unmerged`` (global rules; Q-TAPEOUT-10), ``scope``,
``min`` and ``max`` (the rule set of TAPEOUT-FILL-DEN-10) and ``windows`` (objects with ``origin``
``[x, y]`` in µm, ``value`` and ``pass``). The difference names the JSON path of the first mismatch,
e.g. ``$.rules[id=AFil.g2].windows[origin=0,400].value``.
"""
from __future__ import annotations

import json
import math

NAME = "density-json"
SCHEMA = "hefesto.density/1"
UNCOMPARED = frozenset({"reference", "deck"})


def canonicalize(data: bytes) -> bytes:
    """Identity: the verdict comes from :func:`compare` (pairwise)."""
    return data


def _load(data: bytes, side: str) -> tuple[dict | None, str | None]:
    try:
        value = json.loads(data.decode("utf-8"))
    except (UnicodeDecodeError, ValueError) as error:
        return None, f"{side} is not JSON: {error}"
    if not isinstance(value, dict) or value.get("schema") != SCHEMA:
        return None, f"{side} is not a {SCHEMA} report"
    return value, None


def _scalar_equal(expected, actual, tol: float | None) -> bool:
    numbers = (int, float)
    if isinstance(expected, bool) or isinstance(actual, bool):
        return expected is actual
    if isinstance(expected, numbers) and isinstance(actual, numbers):
        if tol is None:
            return expected == actual
        return math.isfinite(expected) and math.isfinite(actual) and abs(expected - actual) <= tol
    return type(expected) is type(actual) and expected == actual


def _exact(expected, actual, path: str) -> str | None:
    if isinstance(expected, dict) and isinstance(actual, dict):
        if list(expected) != list(actual):
            return f"{path}: keys {list(expected)} expected, got {list(actual)}"
        return _first(_exact(expected[k], actual[k], f"{path}.{k}") for k in expected)
    if isinstance(expected, list) and isinstance(actual, list):
        if len(expected) != len(actual):
            return f"{path}: {len(expected)} elements expected, got {len(actual)}"
        return _first(_exact(e, a, f"{path}[{i}]") for i, (e, a) in enumerate(zip(expected, actual)))
    if _scalar_equal(expected, actual, None):
        return None
    return f"{path}: expected {expected!r}, got {actual!r}"


def _first(differences) -> str | None:
    return next((d for d in differences if d is not None), None)


def _key_of(element) -> str | None:
    """The matching key of an array element: its ``id`` or its ``origin``, else None."""
    if not isinstance(element, dict):
        return None
    if "id" in element:
        return f"id={element['id']}"
    if "origin" in element:
        return "origin=" + ",".join(f"{c:g}" if isinstance(c, (int, float)) else str(c) for c in element["origin"])
    return None


def _origin_close(left, right, tol: float) -> bool:
    if not (isinstance(left, list) and isinstance(right, list) and len(left) == len(right)):
        return False
    return all(_scalar_equal(a, b, tol) for a, b in zip(left, right))


def _partner(element: dict, candidates: list, tol: float):
    if "id" in element:
        return next((c for c in candidates if isinstance(c, dict) and c.get("id") == element["id"]), None)
    origin = element["origin"]
    return next((c for c in candidates if isinstance(c, dict) and _origin_close(origin, c.get("origin"), tol)), None)


def _projected_list(expected: list, actual: list, path: str, tol: float) -> str | None:
    if expected and all(_key_of(e) is not None for e in expected):
        for element in expected:
            partner = _partner(element, actual, tol)
            where = f"{path}[{_key_of(element)}]"
            if partner is None:
                return f"{where}: missing"
            difference = _projected(element, partner, where, tol)
            if difference:
                return difference
        return None
    if len(expected) != len(actual):
        return f"{path}: {len(expected)} elements expected, got {len(actual)}"
    return _first(_projected(e, a, f"{path}[{i}]", tol) for i, (e, a) in enumerate(zip(expected, actual)))


def _failing_windows(expected: list, rule: dict, path: str, tol: float) -> str | None:
    windows = rule.get("windows")
    if isinstance(rule.get("failing_windows"), list):  # the actual side is a projection too (capture --verify)
        failing = rule["failing_windows"]
    elif isinstance(windows, list):
        failing = [w for w in windows if isinstance(w, dict) and w.get("pass") is False]
    else:
        return f"{path}: the actual rule has no windows"
    if len(failing) != len(expected):
        return f"{path}: {len(expected)} failing windows expected, got {len(failing)}"
    return _projected_list(expected, failing, path, tol)


def _projected_dict(expected: dict, actual: dict, path: str, tol: float) -> str | None:
    for key, value in expected.items():
        if key in UNCOMPARED:
            continue
        where = f"{path}.{key}"
        if key == "failing_windows" and isinstance(value, list):
            difference = _failing_windows(value, actual, where, tol)
        elif key not in actual:
            difference = f"{where}: missing"
        else:
            difference = _projected(value, actual[key], where, tol)
        if difference:
            return difference
    return None


def _projected(expected, actual, path: str, tol: float) -> str | None:
    if isinstance(expected, dict) and isinstance(actual, dict):
        return _projected_dict(expected, actual, path, tol)
    if isinstance(expected, list) and isinstance(actual, list):
        return _projected_list(expected, actual, path, tol)
    if _scalar_equal(expected, actual, tol):
        return None
    return f"{path}: expected {expected!r}, got {actual!r}" + (f" (tolerance {tol:g})" if tol else "")


def parse_tolerance(name: str) -> float | None:
    """The ``abs`` of ``density-json:tol=<abs>``; None for the exact mode; raises ValueError when malformed."""
    if name == NAME:
        return None
    base, _, argument = name.partition(":")
    key, _, value = argument.partition("=")
    tol = float(value) if base == NAME and key == "tol" else math.nan
    if not math.isfinite(tol) or tol < 0:
        raise ValueError(f"malformed comparator '{name}' (expected {NAME}:tol=<abs>)")
    return tol


def compare_with(expected: bytes, actual: bytes, tol: float | None) -> str | None:
    """None when the reports match in the mode ``tol`` selects (None: exact), else the first difference."""
    exp, error = _load(expected, "expected")
    if error:
        return error
    act, error = _load(actual, "actual")
    if error:
        return error
    return _exact(exp, act, "$") if tol is None else _projected(exp, act, "$", tol)


def compare(expected: bytes, actual: bytes) -> str | None:
    return compare_with(expected, actual, None)


def pairwise(name: str):
    """The pairwise function of ``density-json[:tol=<abs>]``; None when the name is malformed."""
    try:
        tol = parse_tolerance(name)
    except ValueError:
        return None
    return lambda expected, actual: compare_with(expected, actual, tol)


def parametrized(name: str):
    """The canonicalizer of a parametrized name (identity), None when malformed."""
    return canonicalize if pairwise(name) is not None else None
