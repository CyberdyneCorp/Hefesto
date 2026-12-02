# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Pairwise comparator ``density-text``: the sky130 density report text of ``check_density.py``.

openspec/changes/m13-tapeout-fill design D16 (TAPEOUT-FILL-DEN-02..05) and spec tapeout-fill-and-density,
requirement "Density report": for an exact rule set, ``<top>.check_density.log`` equals the output of open_pdks
``check_density.py`` (c6df28c1) byte for byte. The text is compared byte for byte after one mask: the
three wall-clock stamps the script prints (check_density.py writes them through Magic's ``orig_clock``) are
documented as time-dependent (decision X-1), so the value after the prefix becomes ``<time>`` on both sides:

=============================  ==============================
line prefix                    printed
=============================  ==============================
``Started reading GDS: ``      before the layout is read
``Starting density checks: ``  before the tile loop
``Ended: ``                    after the tile loop
=============================  ==============================

Nothing else is masked or reordered. On a difference the report names the first differing line, its
number and the part of the report it is in, so a reviewer sees at once whether the run, a tile's
coverage values, a layer's stepped windows or the global values differ:

========================  ===============================================================================
section                   starts at the line
========================  ===============================================================================
``run``                   the first line (the script's own lines, Magic's start-up and read messages), and
                          again at ``Ended: <time>`` (the end of Magic's run and the script's status line)
``tile x=<x> y=<y>``      ``Density results for tile x=<x> y=<y>`` (the per-tile coverage lines)
``stepped``               ``Stepped area density results (total tiles = <n>):``
``<LAYER> windows``       ``<LAYER> Density:`` alone on its line (``Tile (x, y):   v`` and error lines)
``global``                ``Whole-chip (global) density results:``
``global <LAYER>``        ``<LAYER> Density: <v>`` after the global header
========================  ===============================================================================

A text whose lines are equal but whose lengths differ is reported as a length difference with the section
of the first missing line.
"""
from __future__ import annotations

import re

NAME = "density-text"

_STAMP = re.compile(rb"^(Started reading GDS: |Starting density checks: |Ended: ).*$", re.MULTILINE)
_TILE = re.compile(rb"^Density results for tile x=(-?\d+) y=(-?\d+)\r?$")
_WINDOWS = re.compile(rb"^(\w+) Density:\r?$")
_GLOBAL_VALUE = re.compile(rb"^(\w+) Density: \S")
_STEPPED = b"Stepped area density results"
_GLOBAL = b"Whole-chip (global) density results:"
_ENDED = b"Ended: "


def canonicalize(data: bytes) -> bytes:
    """``data`` with the three time stamps' values replaced by ``<time>``."""
    return _STAMP.sub(rb"\1<time>", data)


def _next_section(line: bytes, section: str) -> str:
    """The section after ``line`` when ``section`` is the current one."""
    tile = _TILE.match(line)
    if tile:
        return f"tile x={tile.group(1).decode()} y={tile.group(2).decode()}"
    if line.startswith(_ENDED):
        return "run"
    if line.startswith(_STEPPED):
        return "stepped"
    if line.rstrip(b"\r") == _GLOBAL:
        return "global"
    windows = _WINDOWS.match(line)
    if windows:
        return f"{windows.group(1).decode()} windows"
    value = _GLOBAL_VALUE.match(line)
    if value and section.startswith("global"):
        return f"global {value.group(1).decode()}"
    return section


def section_of(lines: list[bytes], index: int) -> str:
    """The section of line ``index`` (0-based) of a report split into ``lines``."""
    section = "run"
    for line in lines[: index + 1]:
        section = _next_section(line, section)
    return section


def compare(expected: bytes, actual: bytes) -> str | None:
    """None when the masked texts are equal, else the first differing line with its section."""
    exp, act = canonicalize(expected), canonicalize(actual)
    if exp == act:
        return None
    exp_lines, act_lines = exp.split(b"\n"), act.split(b"\n")
    for index, (left, right) in enumerate(zip(exp_lines, act_lines)):
        if left != right:
            return (f"line {index + 1} ({section_of(exp_lines, index)}): expected {left[:120]!r}, "
                    f"got {right[:120]!r}")
    shorter = min(len(exp_lines), len(act_lines))
    longer = exp_lines if len(exp_lines) > len(act_lines) else act_lines
    return (f"length differs: expected {len(exp_lines)} lines, got {len(act_lines)} lines "
            f"(first missing line {shorter + 1}, {section_of(longer, shorter)})")
