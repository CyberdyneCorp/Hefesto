# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Comparator of the COLLAB golden cases (openspec/changes/m10-diff-collab design D6 and D12, task 10.2).

Two modes, both pairwise (expected first, actual second):

``exact``
    A Hefesto JSON diff report (schema 1, design D6) or a merge sidecar ``<file>.conflicts.json`` (schema 1,
    design D7) against a reference: byte for byte. Both formats fix their own layout (key order, two-space
    indentation, LF, no trailing spaces) and must be byte-identical on every platform, so nothing is
    canonicalized. The difference names the first differing line (``line 7: expected b'...', got b'...'``),
    or the line where one side ends.
``area``
    The ``xor`` cross-check of COLLAB-XOR-01..04: the ``.mag`` that Magic writes for the XOR cell (version A
    flattened into a fresh cell, ``xor`` of version B into it) against Hefesto's JSON report of the same two
    versions. For each paint type, the area of the union of the report's ``added`` and ``removed`` entries
    must equal the area of that type in Magic's file. Everything is computed in exact rationals and compared
    in lambda squared:

    * report: one unit of the common grid is ``scale[0] / scale[1]`` lambda; an entry is a rectangle
      ``[l, b, r, t]`` or a right triangle ``[l, b, r, t, "nw"|"sw"|"se"|"ne"]`` (right angle at that corner,
      area ``w * h / 2``). Entries of every cell are used (the XOR cases are one-cell ``cell`` or ``flat``
      reports), unless one cell is selected;
    * Magic's file: ``magscale n d`` makes one unit ``n / d`` lambda (default 1); ``rect l b r t`` and
      ``tri l b r t <corner>`` records of each ``<< type >>`` section (the corner decoded as cell-file-format
      "Rectangle and triangle records" does: ``s`` and ``e`` present or not). The ``labels``, ``properties``,
      ``elements``, ``checkpaint`` and ``error_*`` sections and use blocks hold no paint and are skipped;
    * the area of a set of shapes is the area of their union (slabs between every vertex abscissa and every
      crossing of a sloped edge, the union length at each slab's middle times its width), so overlapping
      entries are counted once. Magic writes disjoint tiles per type, and ``added`` and ``removed`` of one type
      are disjoint, so for one type this is also their sum.

    A contact type can be mapped onto its residues (``via1=metal1+metal2``): both sides then count the
    contact's shapes under each residue instead. Magic's ``xor`` works per plane with a paint table where a
    differing type wins (commands/CmdTZ.c ``CmdXor``), so a via removed from a strap leaves the residues
    ``metal1`` and ``metal2`` in the XOR cell, while Hefesto's tech-free diff reports the written type ``via1``
    (design D6; COLLAB-XOR-02). Types are compared by name; the difference names the first type in sorted
    order whose areas differ.

    The report is also checked against schema 1 before any area is computed: top-level keys in the order
    ``schema`` (1), ``scope``, ``scale`` (``[num, den]``, positive integers), ``a``, ``b``, ``truncated``,
    ``cells``; each cell with ``name``, ``status``, ``paint``, ``instances``, ``labels``, ``properties``,
    ``elements`` and then optionally ``metadata`` and ``regions``, in that order; each paint entry with
    ``type``, ``added``, ``removed``, ``addedArea``, ``removedArea``. A truncated report cannot be area-checked
    (it lists only part of the change). ``addedArea`` and ``removedArea`` must equal the exact area of the
    listed shapes in common-grid units squared.

Usage (stdlib only; from the repository root):
    python3 tools/golden/compare/collab_json.py exact EXPECTED ACTUAL
    python3 tools/golden/compare/collab_json.py area XOR_MAG REPORT [--residue via1=metal1+metal2]... [--cell NAME]

Exit status: 0 equal, 1 different, 2 usage error or unreadable input.
"""
from __future__ import annotations

import argparse
import json
import sys
from fractions import Fraction
from pathlib import Path

NAME = "collab-json"
AREA_NAME = "collab-xor-area"

TOP_KEYS = ("schema", "scope", "scale", "a", "b", "truncated", "cells")
CELL_KEYS = ("name", "status", "paint", "instances", "labels", "properties", "elements")
CELL_OPTIONAL = ("metadata", "regions")
PAINT_KEYS = ("type", "added", "removed", "addedArea", "removedArea")
CORNERS = ("nw", "sw", "se", "ne")
NON_PAINT_SECTIONS = ("labels", "properties", "elements", "checkpaint", "end")


class ReportError(ValueError):
    """A report, a ``.mag`` file or a residue map that cannot be read."""


# ---- exact mode -----------------------------------------------------------------------------------

def compare_exact(expected: bytes, actual: bytes) -> str | None:
    """None when the two files are byte-identical, else the first differing line."""
    if expected == actual:
        return None
    exp_lines, act_lines = expected.split(b"\n"), actual.split(b"\n")
    for number, (exp, act) in enumerate(zip(exp_lines, act_lines), start=1):
        if exp != act:
            return f"line {number}: expected {exp[:160]!r}, got {act[:160]!r}"
    number = min(len(exp_lines), len(act_lines)) + 1
    if len(exp_lines) > len(act_lines):
        return f"line {number}: expected {exp_lines[number - 1][:160]!r}, got end of file"
    return f"line {number}: expected end of file, got {act_lines[number - 1][:160]!r}"


# ---- shapes and union area ------------------------------------------------------------------------

def decode_corner(text: str) -> str:
    """The corner of a ``tri`` record's remainder: lowercase ``s`` and ``e`` present or not."""
    south, east = "s" in text, "e" in text
    return {(False, False): "nw", (True, False): "sw", (True, True): "se", (False, True): "ne"}[(south, east)]


def polygon(shape: tuple, unit: Fraction) -> list[tuple[Fraction, Fraction]]:
    """The vertices of a rectangle ``(l, b, r, t, None)`` or a right triangle ``(l, b, r, t, corner)`` in lambda."""
    left, bottom, right, top, corner = shape
    l, b, r, t = (unit * v for v in (left, bottom, right, top))
    if corner is None:
        return [(l, b), (r, b), (r, t), (l, t)]
    return {"nw": [(l, t), (l, b), (r, t)], "sw": [(l, b), (r, b), (l, t)],
            "se": [(r, b), (r, t), (l, b)], "ne": [(r, t), (l, t), (r, b)]}[corner]


def _edges(vertices: list) -> list[tuple]:
    """The non-vertical edges of a polygon, each as ``(x0, y0, x1, y1)`` with ``x0 < x1``."""
    out = []
    for (x0, y0), (x1, y1) in zip(vertices, vertices[1:] + vertices[:1]):
        if x0 != x1:
            out.append((x0, y0, x1, y1) if x0 < x1 else (x1, y1, x0, y0))
    return out


def _y_at(edge: tuple, x: Fraction) -> Fraction:
    x0, y0, x1, y1 = edge
    return y0 + (y1 - y0) * (x - x0) / (x1 - x0)


def _crossing(e: tuple, f: tuple) -> Fraction | None:
    """The abscissa strictly inside both edges' x-ranges where they cross, if any."""
    lo, hi = max(e[0], f[0]), min(e[2], f[2])
    if lo >= hi:
        return None
    se, sf = (e[3] - e[1]) / (e[2] - e[0]), (f[3] - f[1]) / (f[2] - f[0])
    if se == sf:
        return None
    x = (f[1] - sf * f[0] - e[1] + se * e[0]) / (se - sf)
    return x if lo < x < hi else None


def _slab_xs(polys: list[list[tuple]], edges: list[list[tuple]]) -> list[Fraction]:
    xs = {x for vertices in polys for x, _ in vertices}
    flat = [edge for group in edges for edge in group]
    for edge in flat:
        if edge[1] == edge[3]:
            continue  # a horizontal edge crosses only sloped ones, found from their side
        for other in flat:
            if other is not edge:
                x = _crossing(edge, other)
                if x is not None:
                    xs.add(x)
    return sorted(xs)


def _union_length(intervals: list[tuple[Fraction, Fraction]]) -> Fraction:
    total, end = Fraction(0), None
    for low, high in sorted(intervals):
        if end is None or low > end:
            total += high - low
            end = high
        elif high > end:
            total += high - end
            end = high
    return total


def union_area(shapes: list[tuple], unit: Fraction = Fraction(1)) -> Fraction:
    """The exact area (lambda squared) of the union of the shapes, each ``(l, b, r, t, corner|None)``."""
    polys = [polygon(s, unit) for s in shapes if s[0] < s[2] and s[1] < s[3]]
    edges = [_edges(p) for p in polys]
    xs = _slab_xs(polys, edges)
    area = Fraction(0)
    for xa, xb in zip(xs, xs[1:]):
        middle = (xa + xb) / 2
        intervals = []
        for group in edges:
            ys = [_y_at(e, middle) for e in group if e[0] < middle < e[2]]
            if ys:
                intervals.append((min(ys), max(ys)))
        area += _union_length(intervals) * (xb - xa)
    return area


def shape_area(shape: tuple) -> Fraction:
    """The area of one entry in its own units squared."""
    width, height = shape[2] - shape[0], shape[3] - shape[1]
    return Fraction(width * height, 1 if shape[4] is None else 2)


# ---- Magic's .mag file ------------------------------------------------------------------------------

def _ints(fields: list[str], line: str) -> tuple[int, int, int, int]:
    try:
        return tuple(int(f) for f in fields[1:5])  # type: ignore[return-value]
    except (ValueError, IndexError):
        raise ReportError(f"bad paint record: {line!r}") from None


def _section(line: str) -> str:
    return line[2:-2].strip() if line.startswith("<<") and line.endswith(">>") else ""


def parse_mag(data: bytes) -> tuple[Fraction, dict[str, list[tuple]]]:
    """The unit (lambda per file unit) and the paint per type of a ``.mag`` file."""
    unit, paint, current = Fraction(1), {}, None
    for raw in data.decode("utf-8", errors="replace").replace("\r", "").split("\n"):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        if line.startswith("<<"):
            name = _section(line)
            if name == "end":
                break
            current = None if name in NON_PAINT_SECTIONS or name.startswith("error_") else name
            continue
        fields = line.split()
        if fields[0] == "magscale" and len(fields) >= 3:
            unit = Fraction(int(fields[1]), int(fields[2]))
        elif fields[0] == "use":
            current = None
        elif current is not None and fields[0] in ("rect", "tri"):
            corner = decode_corner(" ".join(fields[5:])) if fields[0] == "tri" else None
            paint.setdefault(current, []).append((*_ints(fields, line), corner))
    return unit, paint


# ---- Hefesto's report --------------------------------------------------------------------------------

def _check_keys(obj, expected: tuple, optional: tuple, where: str) -> None:
    if not isinstance(obj, dict):
        raise ReportError(f"{where}: not an object")
    keys = tuple(obj)
    if keys[:len(expected)] != expected:
        raise ReportError(f"{where}: keys {list(keys)} do not start with {list(expected)}")
    rest = keys[len(expected):]
    if rest != tuple(k for k in optional if k in rest):
        raise ReportError(f"{where}: unexpected or misplaced keys {list(rest)} (optional: {list(optional)})")


def _shape(entry, where: str) -> tuple:
    if (not isinstance(entry, list) or len(entry) not in (4, 5)
            or not all(isinstance(v, int) and not isinstance(v, bool) for v in entry[:4])):
        raise ReportError(f"{where}: {entry!r} is neither [l,b,r,t] nor [l,b,r,t,corner]")
    corner = entry[4] if len(entry) == 5 else None
    if corner is not None and corner not in CORNERS:
        raise ReportError(f"{where}: corner {corner!r} is not one of {', '.join(CORNERS)}")
    return (*entry[:4], corner)


def _exact_number(value, where: str) -> Fraction:
    if isinstance(value, bool) or not isinstance(value, (int, float, str)):
        raise ReportError(f"{where}: {value!r} is not a number")
    return Fraction(str(value))


def _paint_entry(entry, where: str) -> tuple[str, list[tuple]]:
    _check_keys(entry, PAINT_KEYS, (), where)
    shapes = []
    for key, area_key in (("added", "addedArea"), ("removed", "removedArea")):
        if not isinstance(entry[key], list):
            raise ReportError(f"{where}.{key}: not an array")
        listed = [_shape(e, f"{where}.{key}[{i}]") for i, e in enumerate(entry[key])]
        stated = _exact_number(entry[area_key], f"{where}.{area_key}")
        computed = sum((shape_area(s) for s in listed), Fraction(0))
        if stated != computed:
            raise ReportError(f"{where}.{area_key}: {entry[area_key]} but the listed shapes cover {computed}")
        shapes += listed
    return entry["type"], shapes


def parse_report(data: bytes, cell: str | None = None) -> tuple[Fraction, dict[str, list[tuple]]]:
    """The unit (lambda per common-grid unit) and the added and removed shapes per type of a schema-1 report."""
    try:
        report = json.loads(data.decode("utf-8"))
    except (UnicodeDecodeError, json.JSONDecodeError) as error:
        raise ReportError(f"report: not JSON ({error})") from None
    _check_keys(report, TOP_KEYS, (), "report")
    if report["schema"] != 1:
        raise ReportError(f"report: schema {report['schema']!r}, expected 1")
    scale = report["scale"]
    if (not isinstance(scale, list) or len(scale) != 2
            or not all(isinstance(v, int) and not isinstance(v, bool) and v > 0 for v in scale)):
        raise ReportError(f"report.scale: {scale!r} is not [num, den] of positive integers")
    if report["truncated"] is not False:
        raise ReportError("report: truncated (or not a boolean); a truncated report cannot be area-checked")
    if not isinstance(report["cells"], list):
        raise ReportError("report.cells: not an array")
    paint: dict[str, list[tuple]] = {}
    for index, entry in enumerate(report["cells"]):
        where = f"report.cells[{index}]"
        _check_keys(entry, CELL_KEYS, CELL_OPTIONAL, where)
        if cell is not None and entry["name"] != cell:
            continue
        for p_index, item in enumerate(entry["paint"]):
            name, shapes = _paint_entry(item, f"{where}.paint[{p_index}]")
            paint.setdefault(name, []).extend(shapes)
    return Fraction(scale[0], scale[1]), paint


# ---- area mode -----------------------------------------------------------------------------------------

def parse_residues(specs: list[str] | str | None) -> dict[str, tuple[str, ...]]:
    """``["via1=metal1+metal2", ...]`` (or one comma-separated string) as ``{"via1": ("metal1", "metal2")}``."""
    if not specs:
        return {}
    items = specs.split(",") if isinstance(specs, str) else list(specs)
    out: dict[str, tuple[str, ...]] = {}
    for item in items:
        contact, sep, residues = item.partition("=")
        names = tuple(r for r in residues.split("+") if r)
        if not sep or not contact or not names or contact in out:
            raise ReportError(f"residue map: {item!r} is not <contact>=<residue>+<residue>, once per contact")
        out[contact] = names
    return out


def _by_residue(paint: dict[str, list[tuple]], residues: dict[str, tuple[str, ...]]) -> dict[str, list[tuple]]:
    out: dict[str, list[tuple]] = {}
    for name, shapes in paint.items():
        for target in residues.get(name, (name,)):
            out.setdefault(target, []).extend(shapes)
    return out


def areas(paint: dict[str, list[tuple]], unit: Fraction, residues: dict[str, tuple[str, ...]]) -> dict[str, Fraction]:
    """The union area (lambda squared) per type, residues applied; types with no area left out."""
    out = {}
    for name, shapes in sorted(_by_residue(paint, residues).items()):
        area = union_area(shapes, unit)
        if area:
            out[name] = area
    return out


def area_tables(xor_mag: bytes, report: bytes, residues: dict[str, tuple[str, ...]] | None = None,
                cell: str | None = None) -> tuple[dict[str, Fraction], dict[str, Fraction]]:
    """The area per type (lambda squared) of Magic's XOR cell and of Hefesto's added and removed shapes."""
    residues = residues or {}
    mag_unit, mag_paint = parse_mag(xor_mag)
    rep_unit, rep_paint = parse_report(report, cell)
    return areas(mag_paint, mag_unit, residues), areas(rep_paint, rep_unit, residues)


def first_area_difference(magic: dict[str, Fraction], hefesto: dict[str, Fraction]) -> str | None:
    for name in sorted(set(magic) | set(hefesto)):
        expected, actual = magic.get(name, Fraction(0)), hefesto.get(name, Fraction(0))
        if expected != actual:
            return f"{name}: Magic xor {expected} lambda^2, Hefesto added+removed {actual} lambda^2"
    return None


def compare_area(xor_mag: bytes, report: bytes, residues: dict[str, tuple[str, ...]] | None = None,
                 cell: str | None = None) -> str | None:
    """None when every type's area in Magic's XOR cell equals the union of Hefesto's added and removed."""
    try:
        magic, hefesto = area_tables(xor_mag, report, residues, cell)
    except ReportError as error:
        return str(error)
    return first_area_difference(magic, hefesto)


def pairwise(name: str):
    """``collab-json`` (exact) or ``collab-xor-area[:<contact>=<r>+<r>,...]``; None when malformed."""
    if name == NAME:
        return compare_exact
    base, _, argument = name.partition(":")
    if base != AREA_NAME or (":" in name and not argument):
        return None
    try:
        residues = parse_residues(argument)
    except ReportError:
        return None
    return lambda expected, actual: compare_area(expected, actual, residues)


# ---- command line -------------------------------------------------------------------------------------

def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    sub = parser.add_subparsers(dest="mode", required=True)
    exact = sub.add_parser("exact", help="byte-identical report or sidecar")
    exact.add_argument("expected", type=Path)
    exact.add_argument("actual", type=Path)
    area = sub.add_parser("area", help="xor cross-check: Magic's XOR .mag against Hefesto's report")
    area.add_argument("xor_mag", type=Path)
    area.add_argument("report", type=Path)
    area.add_argument("--residue", action="append", default=[], metavar="CONTACT=R1+R2")
    area.add_argument("--cell", help="only this cell of the report")
    args = parser.parse_args(argv)
    try:
        if args.mode == "exact":
            difference = compare_exact(args.expected.read_bytes(), args.actual.read_bytes())
        else:
            magic, hefesto = area_tables(args.xor_mag.read_bytes(), args.report.read_bytes(),
                                         parse_residues(args.residue), args.cell)
            difference = first_area_difference(magic, hefesto)
            for name in sorted(set(magic) | set(hefesto)):
                print(f"{name}: magic {magic.get(name, 0)} hefesto {hefesto.get(name, 0)} lambda^2")
    except (OSError, ReportError) as error:
        print(f"collab_json: {error}", file=sys.stderr)
        return 2
    if difference is None:
        print("equal")
        return 0
    print(f"different: {difference}")
    return 1


if __name__ == "__main__":
    sys.exit(main())
