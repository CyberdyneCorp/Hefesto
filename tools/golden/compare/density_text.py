# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Pairwise comparator ``density-text``: the sky130 density report text of ``check_density.py``.

openspec/changes/m13-tapeout-fill design D16 (TAPEOUT-FILL-DEN-02..05) and spec tapeout-fill-and-density,
requirement "Density report": for an exact rule set, ``<top>.check_density.log`` equals the output of open_pdks
``check_density.py`` (c6df28c1). The text has two parts:

* the **run**: the script's first line, then Magic's output, up to and including the script's line
  ``Magic exited with status <n>``. check_density.py reads Magic's stdout and stderr through ``select()``
  (check_density.py:300-345), so where Magic's messages (start-up, warnings, the read) fall among the lines
  depends on timing (TAPEOUT-FILL-DEN-02, golden-capture run 46914409174). The run's *data* lines, ``XTILES``,
  ``YTILES``, ``XFRAC``, ``YFRAC``, ``Density results for tile x=<x> y=<y>`` and the per-tile coverage lines
  ``<LAYER>: <v>``, are compared in order; every other line of the run is compared as a multiset (canonical
  form: those lines sorted, ahead of the data lines).
* the **report**: everything after that line, byte for byte.

Masks (decision X-1: documented time- or host-dependent fields; each value becomes ``<time>``, ``<date>`` or
``<n>`` on both sides, nothing else is masked):

===============================================  ======================================================
field                                            printed by
===============================================  ======================================================
``Started reading GDS: <t>``                     check_density.tcl, before the read (``orig_clock``)
``Starting density checks: <t>``                 check_density.tcl, before the tile loop
``Ended: <t>``                                   check_density.tcl, after the tile loop
``Magic 8.3 revision 694 - Compiled on <d>.``    Magic's banner: the image build time
``[rlim_cur=<n>]``                               Magic's RLIMIT_NOFILE warning: the host's open-file limit
===============================================  ======================================================

On a difference the report names the first differing line of the canonical form, its number and its
section, so a reviewer sees at once whether the run, a tile's coverage values, a layer's stepped windows or
the global values differ:

========================  ===============================================================================
section                   starts at the line
========================  ===============================================================================
``run``                   the first line, and again at ``Magic exited with status <n>``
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

_MASKS = (
    (re.compile(rb"^(Started reading GDS: |Starting density checks: |Ended: ).*$", re.MULTILINE), rb"\1<time>"),
    (re.compile(rb"(Compiled on ).*?\.(\r?)$", re.MULTILINE), rb"\1<date>.\2"),
    (re.compile(rb"\[rlim_cur=\d+\]"), rb"[rlim_cur=<n>]"),
)
_DATA = re.compile(rb"^(XTILES|YTILES|XFRAC|YFRAC|FOM|POLY|LI1|MET[1-5]): |^Density results for tile ")
_EXITED = b"Magic exited with status"
_TILE = re.compile(rb"^Density results for tile x=(-?\d+) y=(-?\d+)\r?$")
_WINDOWS = re.compile(rb"^(\w+) Density:\r?$")
_GLOBAL_VALUE = re.compile(rb"^(\w+) Density: \S")
_STEPPED = b"Stepped area density results"
_GLOBAL = b"Whole-chip (global) density results:"


def masked(data: bytes) -> bytes:
    for pattern, replacement in _MASKS:
        data = pattern.sub(replacement, data)
    return data


def canonicalize(data: bytes) -> bytes:
    """The masked text with the run's message lines sorted ahead of its data lines (module docstring)."""
    lines = masked(data).split(b"\n")
    end = next((i for i, line in enumerate(lines) if line.startswith(_EXITED)), None)
    if end is None:
        return b"\n".join(lines)
    run = lines[:end]
    messages = sorted(line for line in run if not _DATA.match(line))
    return b"\n".join([*messages, *(line for line in run if _DATA.match(line)), *lines[end:]])


def _next_section(line: bytes, section: str) -> str:
    """The section after ``line`` when ``section`` is the current one."""
    tile = _TILE.match(line)
    if tile:
        return f"tile x={tile.group(1).decode()} y={tile.group(2).decode()}"
    if line.startswith(_EXITED):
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
    """The section of line ``index`` (0-based) of a canonical text split into ``lines``."""
    section = "run"
    for line in lines[: index + 1]:
        section = _next_section(line, section)
    return section


def compare(expected: bytes, actual: bytes) -> str | None:
    """None when the canonical texts are equal, else the first differing line with its section."""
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
