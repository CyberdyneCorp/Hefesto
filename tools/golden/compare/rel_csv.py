# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Pairwise comparator ``rel-csv`` for the reliability run files (openspec/changes/m10-reliability design D15,
task 12.2): ``irdrop-nodes.csv``, ``irdrop-devices.csv``, ``em-items.csv`` and ``geometry.csv`` (capability
reliability-ir-drop "Reliability run storage", reliability-em-check "EM report file" and "Determinism").

Two names::

    rel-csv:exact             byte for byte: the same platform and build (repeated runs, thread counts)
    rel-csv                   across platforms (the rules below)
    rel-csv:warn=<r>          across platforms, with the EM warning ratio r of the run (default 0.8)

Across platforms, identical files match at once. Otherwise the header rows must be equal, and the file kind is
recognised from the header (KINDS). Rows are matched by their key columns, so rows whose order follows a value
(``irdrop-nodes.csv`` by drop, ``em-items.csv`` by ratio) may swap places when those values are within the
tolerance; the two files must hold the same keys, each once. In a matched pair of rows:

* a text cell (net, node, layer, kind, metric, rule id, source) must be equal;
* a numeric cell matches within 1e-9 relative: |a − b| ≤ 1e-9 · scale + ½ ulp(a) + ½ ulp(b), where scale is
  the largest |drop| of the two files for a drop column (``drop_V``) and max(|a|, |b|) for every other column,
  and ulp is one unit in the last printed digit of each text (``%.6e`` and ``%.4f`` fields round the exact
  value, so two values within the tolerance may print one digit apart); an empty cell matches only an
  empty cell;
* a status cell (``status`` of ``em-items.csv``, ``violation`` of ``irdrop-devices.csv``) must be equal, except
  when the value it was decided from lies within the same tolerance of its threshold: the ratio against 1 and
  the warning ratio for ``status`` (never for ``unchecked``), the drop against the budget for ``violation``.

The difference names the file kind, the row key, the column and both cells. Example: a node drop of
1.234567e-02 against 1.234568e-02 matches (a last-digit rounding); against 1.234600e-02 it does not.
"""
from __future__ import annotations

import csv
import io
import math
from dataclasses import dataclass

NAME = "rel-csv"
EXACT = "rel-csv:exact"
REL = 1e-9
DEFAULT_WARN = 0.8


@dataclass(frozen=True)
class Kind:
    name: str
    key: tuple[str, ...]          # the columns that identify a row
    drop: tuple[str, ...] = ()    # numeric columns scaled by the largest drop
    status: str = ""              # the status column, if any
    text: tuple[str, ...] = ()    # columns compared as text


NODES = "net,node,x_um,y_um,layer,drop_V,time_s"
DEVICES = "net,device,node,drop_V,budget_V,violation"
EM_ITEMS = ("net,item,kind,layer,x1_um,y1_um,x2_um,y2_um,width_um,cuts,direction,metric,value_mA,limit_mA,ratio,"
            "status,rule_id,temperature_C,source")
GEOMETRY = "net,item,kind,layer,x1_um,y1_um,x2_um,y2_um,node_a,node_b"

KINDS = {
    NODES: Kind("irdrop-nodes.csv", ("net", "node"), drop=("drop_V",), text=("net", "node", "layer")),
    DEVICES: Kind("irdrop-devices.csv", ("net", "device", "node"), drop=("drop_V",), status="violation",
                  text=("net", "device", "node")),
    EM_ITEMS: Kind("em-items.csv", ("net", "item", "metric"), status="status",
                   text=("net", "item", "kind", "layer", "direction", "metric", "rule_id", "source")),
    GEOMETRY: Kind("geometry.csv", ("net", "item"), text=("net", "item", "kind", "layer", "node_a", "node_b")),
}


# ---- numbers as printed ---------------------------------------------------------------------------------

def number(text: str) -> float | None:
    try:
        value = float(text)
    except ValueError:
        return None
    return value if math.isfinite(value) else None


def half_ulp(text: str) -> float:
    """Half a unit in the last printed digit of a decimal text (``1.250000e-03`` -> 5e-10, ``0.7500`` -> 5e-5)."""
    mantissa, _, exponent = text.lower().partition("e")
    digits = len(mantissa.partition(".")[2])
    try:
        scale = int(exponent) if exponent else 0
    except ValueError:
        scale = 0
    return 0.5 * 10.0 ** (scale - digits)


def within(a: str, b: str, scale: float) -> bool:
    """Whether the printed values ``a`` and ``b`` agree within REL of ``scale`` (module docstring)."""
    x, y = number(a), number(b)
    if x is None or y is None:
        return False
    return abs(x - y) <= REL * scale + half_ulp(a) + half_ulp(b)


def near(value: str, threshold: float) -> bool:
    """Whether a printed value lies within the tolerance of ``threshold``."""
    x = number(value)
    return x is not None and abs(x - threshold) <= REL * max(abs(x), abs(threshold)) + half_ulp(value)


# ---- one table ------------------------------------------------------------------------------------------

@dataclass
class Table:
    header: list[str]
    rows: dict[tuple[str, ...], dict[str, str]]
    problem: str = ""


def parse(data: bytes, kind: Kind) -> Table:
    records = list(csv.reader(io.StringIO(data.decode("utf-8", errors="replace"))))
    header, rows = records[0], {}
    for number_, cells in enumerate(records[1:], 2):
        if len(cells) != len(header):
            return Table(header, rows, f"line {number_}: {len(cells)} cells, header has {len(header)}")
        row = dict(zip(header, cells))
        key = tuple(row[c] for c in kind.key)
        if key in rows:
            return Table(header, rows, f"line {number_}: key {','.join(key)} repeated")
        rows[key] = row
    return Table(header, rows)


def largest_drop(*tables: Table) -> float:
    drops = [abs(number(r["drop_V"]) or 0.0) for t in tables for r in t.rows.values() if "drop_V" in r]
    return max(drops, default=0.0)


@dataclass(frozen=True)
class Context:
    kind: Kind
    drop_scale: float
    warn: float


def numeric_matches(column: str, a: str, b: str, ctx: Context) -> bool:
    if a == b:
        return True
    if not a or not b:
        return False
    if column in ctx.kind.drop:
        return within(a, b, ctx.drop_scale)
    x, y = number(a), number(b)
    return x is not None and y is not None and within(a, b, max(abs(x), abs(y)))


def status_excused(exp: dict[str, str], act: dict[str, str], ctx: Context) -> bool:
    """Whether differing statuses are allowed: the deciding value is at a threshold on either side."""
    if ctx.kind.status == "violation":
        return any(near(row["drop_V"], number(row["budget_V"]) or 0.0) for row in (exp, act))
    if "unchecked" in (exp["status"], act["status"]):
        return False
    return any(near(row["ratio"], t) for row in (exp, act) for t in (1.0, ctx.warn))


def row_difference(exp: dict[str, str], act: dict[str, str], ctx: Context) -> str | None:
    for column, a in exp.items():
        b = act[column]
        if column == ctx.kind.status:
            ok = a == b or status_excused(exp, act, ctx)
        elif column in ctx.kind.text:
            ok = a == b
        else:
            ok = numeric_matches(column, a, b, ctx)
        if not ok:
            return f"column {column}: expected {a!r}, got {b!r}"
    return None


def compare_tables(expected: bytes, actual: bytes, warn: float = DEFAULT_WARN) -> str | None:
    """None when the files match across platforms (module docstring), else the first difference."""
    if expected == actual:
        return None
    exp_header = expected.split(b"\n", 1)[0].decode("utf-8", errors="replace").rstrip("\r")
    act_header = actual.split(b"\n", 1)[0].decode("utf-8", errors="replace").rstrip("\r")
    if exp_header != act_header:
        return f"header: expected {exp_header!r}, got {act_header!r}"
    kind = KINDS.get(exp_header)
    if kind is None:
        return f"header {exp_header!r} is not a reliability run file"
    exp, act = parse(expected, kind), parse(actual, kind)
    if exp.problem or act.problem:
        return f"{kind.name}: " + (f"expected {exp.problem}" if exp.problem else f"actual {act.problem}")
    return keyed_difference(exp, act, Context(kind, largest_drop(exp, act), warn))


def keyed_difference(exp: Table, act: Table, ctx: Context) -> str | None:
    missing = [k for k in exp.rows if k not in act.rows]
    extra = [k for k in act.rows if k not in exp.rows]
    if missing or extra:
        which = f"row {','.join(missing[0])} missing" if missing else f"row {','.join(extra[0])} unexpected"
        return f"{ctx.kind.name}: {which} ({len(exp.rows)} rows expected, {len(act.rows)} got)"
    for key, row in exp.rows.items():
        difference = row_difference(row, act.rows[key], ctx)
        if difference:
            return f"{ctx.kind.name} row {','.join(key)}: {difference}"
    return None


# ---- the comparator names -------------------------------------------------------------------------------

def exact(expected: bytes, actual: bytes) -> str | None:
    """None when the files are byte-identical, else the first differing line."""
    if expected == actual:
        return None
    exp_lines, act_lines = expected.split(b"\n"), actual.split(b"\n")
    for index, (a, b) in enumerate(zip(exp_lines, act_lines), 1):
        if a != b:
            return f"line {index}: expected {a[:160]!r}, got {b[:160]!r}"
    return f"length differs: expected {len(exp_lines)} lines, got {len(act_lines)}"


def parse_warn(name: str) -> float | None:
    """The warning ratio of ``rel-csv:warn=<r>`` (0 < r <= 1), or None when ``name`` is not such a name."""
    base, _, argument = name.partition(":")
    key, _, value = argument.partition("=")
    if base != NAME or key != "warn":
        return None
    r = number(value)
    return r if r is not None and 0 < r <= 1 else None


def pairwise(name: str):
    """The pairwise comparison of comparator ``name``, or None when ``name`` is not a rel-csv name."""
    if name == EXACT:
        return exact
    if name == NAME:
        return compare
    warn = parse_warn(name)
    if warn is None:
        return None
    return lambda expected, actual: compare_tables(expected, actual, warn)


def compare(expected: bytes, actual: bytes) -> str | None:
    return compare_tables(expected, actual)


def canonicalize(data: bytes) -> bytes:
    """Identity: the verdict comes from the pairwise comparison."""
    return data


def parametrized(name: str):
    """The (identity) canonicalizer of a ``rel-csv:<argument>`` name, or None when it is malformed."""
    return canonicalize if pairwise(name) is not None else None


# ---- self-test pairs (python3 -m compare --self-test) --------------------------------------------------

_NODES = (NODES + "\nVDD,n2,1.0000,2.0000,metal1,3.000000e-02,\nVDD,n1,0.5000,2.0000,metal1,2.000000e-02,\n").encode()
_ITEMS = (EM_ITEMS + "\nVDD,R17,cut,via1,1.0000,2.0000,1.5000,2.2000,,2,uni,avg,5.000000e-01,4.000000e-01,1.2500,"
          "fail,JMAXVIA1,1.050000e+02,cosim\n").encode()
SELF_TEST_PAIRS = (
    (EXACT, "identical", _NODES, _NODES, True),
    (EXACT, "last digit off", _NODES, _NODES.replace(b"3.000000e-02", b"3.000001e-02"), False),
    (NAME, "last digit off across platforms", _NODES, _NODES.replace(b"3.000000e-02", b"3.000001e-02"), True),
    (NAME, "drop off", _NODES, _NODES.replace(b"3.000000e-02", b"3.000100e-02"), False),
    (NAME, "rows swapped", _NODES, (NODES + "\nVDD,n1,0.5000,2.0000,metal1,2.000000e-02,\n"
                                    "VDD,n2,1.0000,2.0000,metal1,3.000000e-02,\n").encode(), True),
    (NAME, "status off", _ITEMS, _ITEMS.replace(b"fail", b"warn"), False),
    (NAME, "status at threshold", _ITEMS.replace(b"1.2500,fail", b"1.0000,fail"),
     _ITEMS.replace(b"1.2500,fail", b"1.0000,warn"), True),
)


def self_test(stream) -> int:
    """Run SELF_TEST_PAIRS; 0 when every verdict is the expected one, else 1."""
    failures = 0
    for name, label, expected, actual, should_match in SELF_TEST_PAIRS:
        difference = pairwise(name)(expected, actual)
        ok = (difference is None) == should_match
        failures += not ok
        verdict = "equivalent" if difference is None else f"different: {difference}"
        print(f"{'ok  ' if ok else 'FAIL'} {name} {label}: {verdict}", file=stream)
    print(f"rel-csv self-test: {len(SELF_TEST_PAIRS) - failures}/{len(SELF_TEST_PAIRS)} passed", file=stream)
    return 1 if failures else 0
