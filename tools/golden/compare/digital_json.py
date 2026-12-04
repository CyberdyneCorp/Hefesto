# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Canonical JSON comparator of the DIGITAL golden cases (openspec/changes/m10-digital-flow design D16, task 6.2).

``digital-json``
    Two JSON documents (block manifests, ``hefesto-run.json``, ``macro.json``, LibreLane's ``metrics.json`` and
    ``state_out.json``, the hand oracles of ``tests/golden/DIGITAL/cases/*/expected/hand/``) compared as JSON
    values, not as bytes, with the rules a format that fixes its own layout needs:

    * object members are compared **in their order**: the manifest grammar and the run records fix the key
      order, so a reordered member is a difference (duplicate keys are kept, in order, and compared too);
    * numbers are compared **as their source text**: ``1.0`` and ``1`` differ, ``1e3`` and ``1000`` differ, and
      a number never equals a string with the same text. LibreLane writes ``Infinity``, ``-Infinity`` and ``NaN``
      in metrics; they are numbers with that text;
    * strings, ``true``, ``false``, ``null`` and array order are compared exactly; whitespace and indentation
      between tokens never matter.

    Arguments, comma-separated after a colon:

    * ``keys``: object members are compared by key, whatever their order (formats that do not fix the order);
    * ``tol=<rel>/<abs>``: numbers are compared by value within ``|a - b| <= rel * max(|a|, |b|) + abs``, an
      infinity only with the same infinity and NaN with NaN. **Only for the live cases** (DF-RUN-15, DF-MS-09),
      whose metrics come from a fresh LibreLane run and follow the ``hefesto-output-determinism`` tolerances;
      every captured or hand-derived case compares numbers as text.

    For example ``digital-json``, ``digital-json:keys``, ``digital-json:tol=1e-6/0`` or
    ``digital-json:keys,tol=1e-3/1e-9``. The comparison is pairwise: the difference names the first JSON path
    (``$.views.lib["*_tt_025C_1v80"][0].sha256``) where the documents disagree. The canonical form (what a
    replay saves and a reviewer reads) is the document re-indented one space per level with each number's
    source text and, with ``keys``, the members sorted by key. Data that is not JSON canonicalizes to
    ``<not json>`` followed by its bytes and never matches a JSON document.
"""
from __future__ import annotations

import json
import math
from dataclasses import dataclass

NAME = "digital-json"
CONSTANTS = ("Infinity", "-Infinity", "NaN")


class Number(str):
    """A JSON number kept as its source text."""


@dataclass(frozen=True)
class Options:
    keys: bool = False
    tolerance: tuple[float, float] | None = None


class _Object(list):
    """A JSON object as its ``(key, value)`` pairs in document order."""


def parse_options(name: str) -> Options | None:
    """The options of ``digital-json[:<arg>,...]``; None when ``name`` is not one of this comparator."""
    base, _, argument = name.partition(":")
    if base != NAME:
        return None
    if not argument:
        return Options() if name == NAME else None
    keys, tolerance = False, None
    for item in argument.split(","):
        item = item.strip()
        if item == "keys" and not keys:
            keys = True
        elif item.startswith("tol=") and tolerance is None:
            tolerance = _parse_tolerance(item[4:])
            if tolerance is None:
                return None
        else:
            return None
    return Options(keys=keys, tolerance=tolerance)


def _parse_tolerance(spec: str) -> tuple[float, float] | None:
    rel, _, absolute = spec.partition("/")
    try:
        values = (float(rel), float(absolute or 0.0))
    except ValueError:
        return None
    if any(math.isnan(v) or math.isinf(v) or v < 0 for v in values):
        return None
    return values


def load(data: bytes):
    """``data`` as a JSON value with objects as ``_Object`` pairs and numbers as ``Number`` text."""
    text = data.decode("utf-8")
    decoder = json.JSONDecoder(object_pairs_hook=_Object, parse_float=Number, parse_int=Number,
                               parse_constant=Number)
    value, end = decoder.raw_decode(text, _skip_space(text, 0))
    if _skip_space(text, end) != len(text):
        raise ValueError(f"extra data at offset {end}")
    return value


def _skip_space(text: str, index: int) -> int:
    while index < len(text) and text[index] in " \t\r\n":
        index += 1
    return index


def _parse(data: bytes):
    try:
        return load(data), None
    except (UnicodeDecodeError, ValueError) as error:  # json.JSONDecodeError is a ValueError
        return None, f"not JSON: {error}"


def _ordered(value, options: Options):
    if isinstance(value, _Object):
        pairs = [(k, _ordered(v, options)) for k, v in value]
        return _Object(sorted(pairs, key=lambda kv: kv[0])) if options.keys else _Object(pairs)
    if isinstance(value, list):
        return [_ordered(v, options) for v in value]
    return value


def render(value, indent: int = 0) -> str:
    """The canonical text of a loaded value: one space per level, numbers as their source text."""
    pad = " " * (indent + 1)
    if isinstance(value, _Object):
        if not value:
            return "{}"
        members = [f"{pad}{json.dumps(k, ensure_ascii=False)}: {render(v, indent + 1)}" for k, v in value]
        return "{\n" + ",\n".join(members) + "\n" + " " * indent + "}"
    if isinstance(value, list):
        if not value:
            return "[]"
        return "[\n" + ",\n".join(pad + render(v, indent + 1) for v in value) + "\n" + " " * indent + "]"
    if isinstance(value, Number):
        return str(value)
    return json.dumps(value, ensure_ascii=False)


def canonical(data: bytes, options: Options = Options()) -> bytes:
    value, error = _parse(data)
    if error is not None:
        return b"<not json>\n" + data
    return (render(_ordered(value, options)) + "\n").encode("utf-8")


def _kind(value) -> str:
    if isinstance(value, _Object):
        return "object"
    if isinstance(value, list):
        return "array"
    if isinstance(value, Number):
        return "number"
    if isinstance(value, str):
        return "string"
    return "literal"


def _key_path(path: str, key: str) -> str:
    plain = key.isidentifier()
    return f"{path}.{key}" if plain else f"{path}[{json.dumps(key, ensure_ascii=False)}]"


def _numbers_match(a: Number, b: Number, tolerance: tuple[float, float] | None) -> bool:
    if a == b:
        return True
    if tolerance is None:
        return False
    x, y = float(a), float(b)
    if math.isnan(x) or math.isnan(y):
        return math.isnan(x) and math.isnan(y)
    if math.isinf(x) or math.isinf(y):
        return x == y
    rel, absolute = tolerance
    return abs(x - y) <= rel * max(abs(x), abs(y)) + absolute


def _short(value) -> str:
    text = render(value).replace("\n", " ")
    return text if len(text) <= 80 else text[:77] + "..."


def difference(expected, actual, options: Options, path: str = "$") -> str | None:
    """The first difference between two loaded (and ordered) values, as ``<path>: <what>``; None when equal."""
    kind = _kind(expected)
    if kind != _kind(actual):
        return f"{path}: expected {kind} {_short(expected)}, got {_kind(actual)} {_short(actual)}"
    if kind == "object":
        return _object_difference(expected, actual, options, path)
    if kind == "array":
        return _array_difference(expected, actual, options, path)
    if kind == "number":
        same = _numbers_match(expected, actual, options.tolerance)
    else:
        same = expected == actual and type(expected) is type(actual)
    return None if same else f"{path}: expected {_short(expected)}, got {_short(actual)}"


def _object_difference(expected: _Object, actual: _Object, options: Options, path: str) -> str | None:
    exp_keys, act_keys = [k for k, _ in expected], [k for k, _ in actual]
    if exp_keys != act_keys:
        missing = [k for k in exp_keys if k not in act_keys]
        extra = [k for k in act_keys if k not in exp_keys]
        if missing or extra:
            return f"{path}: missing members {missing}, extra members {extra}"
        return f"{path}: members (order or repeats): expected {exp_keys}, got {act_keys}"
    for (key, exp), (_, act) in zip(expected, actual):
        found = difference(exp, act, options, _key_path(path, key))
        if found:
            return found
    return None


def _array_difference(expected: list, actual: list, options: Options, path: str) -> str | None:
    for index, (exp, act) in enumerate(zip(expected, actual)):
        found = difference(exp, act, options, f"{path}[{index}]")
        if found:
            return found
    if len(expected) != len(actual):
        return f"{path}: expected {len(expected)} elements, got {len(actual)}"
    return None


def compare_documents(expected: bytes, actual: bytes, options: Options = Options()) -> str | None:
    """None when the documents match under ``options`` (module docstring), else the first difference."""
    exp, exp_error = _parse(expected)
    act, act_error = _parse(actual)
    if exp_error or act_error:
        if exp_error and act_error and expected == actual:
            return None
        return f"expected: {exp_error or 'JSON'}; actual: {act_error or 'JSON'}"
    return difference(_ordered(exp, options), _ordered(act, options), options)


def canonicalize(data: bytes) -> bytes:
    return canonical(data)


def parametrized(name: str):
    """The canonicalizer for ``digital-json:<args>``, or None when the name is malformed."""
    options = parse_options(name)
    return None if options is None else (lambda data: canonical(data, options))


def pairwise(name: str):
    """The pairwise comparison for ``digital-json[:<args>]``, or None when the name is malformed."""
    options = parse_options(name)
    return None if options is None else (lambda expected, actual: compare_documents(expected, actual, options))


_MANIFEST = (b'{\n  "hefesto_block": 1,\n  "name": "spm",\n  "representation": "full",\n'
             b'  "pdk": {"name": "sky130A", "version": "5740c4a8"},\n  "halo": "2.5"\n}\n')

# (comparator, label, expected, actual, should match)
SELF_TEST_PAIRS = (
    (NAME, "identical", _MANIFEST, _MANIFEST, True),
    (NAME, "whitespace only", _MANIFEST, _MANIFEST.replace(b"\n  ", b"").replace(b": ", b":"), True),
    (NAME, "member order", b'{"a": 1, "b": 2}', b'{"b": 2, "a": 1}', False),
    (NAME + ":keys", "member order, keys", b'{"a": 1, "b": 2}', b'{"b": 2, "a": 1}', True),
    (NAME, "number text 1.0 vs 1", b'{"x": 1.0}', b'{"x": 1}', False),
    (NAME, "number vs string", b'{"halo": 2.5}', b'{"halo": "2.5"}', False),
    (NAME, "extra member", b'{"a": 1}', b'{"a": 1, "checks": []}', False),
    (NAME, "duplicate key", b'{"a": 1, "a": 1}', b'{"a": 1}', False),
    (NAME, "array order", b'[1, 2]', b'[2, 1]', False),
    (NAME, "Infinity as text", b'{"m": Infinity}', b'{"m": Infinity}', True),
    (NAME + ":tol=1e-3/0", "within tolerance", b'{"m": 100.0}', b'{"m": 100.05}', True),
    (NAME + ":tol=1e-3/0", "outside tolerance", b'{"m": 100.0}', b'{"m": 100.2}', False),
    (NAME, "not JSON", b'{"a": 1}', b'{"a": 1', False),
)


def self_test(stream) -> int:
    """Run SELF_TEST_PAIRS through the registered comparator; 0 when every verdict is the expected one."""
    from . import compare_bytes  # the package imports this module first

    failures = 0
    for comparator, label, expected, actual, should_match in SELF_TEST_PAIRS:
        result = compare_bytes(expected, actual, comparator)
        ok = result.equal == should_match
        failures += not ok
        verdict = "equivalent" if result.equal else f"different: {result.detail}"
        print(f"{'ok  ' if ok else 'FAIL'} {comparator} {label}: {verdict}", file=stream)
    print(f"digital self-test: {len(SELF_TEST_PAIRS) - failures}/{len(SELF_TEST_PAIRS)} passed", file=stream)
    return 1 if failures else 0
