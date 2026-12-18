# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Hefesto-authored layouts of the TAPEOUT-SHUTTLE cases (openspec/changes/m13-tapeout-shuttle design D13).

Two kinds of layout:

* ``.mag`` cells on ``shuttle130.tech``, a small Magic technology whose GDS layer numbers are sky130's
  (met1 68/20 ... met5 72/20, prBoundary 235/4; met4 labels as sky130A writes them, text on 71/5 and port
  geometry on 71/16, for the Tiny Tapeout precheck) and whose LEF section names the layers ``met1`` ... ``met5``
  (the canonical LEF names, written by `lef write`) as the Tiny Tapeout template DEFs do. Magic reads the template
  DEFs with it (TAPEOUT-SHUTTLE-02) and writes GDS and LEF of the assembled tiles (TAPEOUT-SHUTTLE-06).
  One internal unit is 10 nm, so every template coordinate is on the grid.
* GDS streams written with ``gdsgen.py`` for the cases whose program reads GDS only (Caravel macro,
  wafer.space chip, IHP OPA cell, the hand-assembled package of TAPEOUT-SHUTTLE-14).

The Tiny Tapeout pin positions come from the template DEFs of tt-support-tools @ 9d13ff3e (Apache-2.0):
every digital pin is a 0.3 x 1.0 um ``met4`` rectangle centred 0.5 um below the top edge, at
``x = ena_x - pitch * k`` in the order ``ena, clk, rst_n, ui_in[0..7], uio_in[0..7], uo_out[0..7],
uio_out[0..7], uio_oe[0..7]`` (sky130A: ena at 146.74 um in the 1x1 block, pitch 2.76 um); analog pins
``ua[n]`` are 0.9 x 1.0 um rectangles at the bottom edge (``precheck/tech_data.py`` ``analog_pin_rects``).
Only the numbers are used; no file of the program is copied here.
"""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import gdsgen  # noqa: E402

TECH_NAME = "shuttle130"
TIMESTAMP = 100

TECH = """\
tech
    format 35
    shuttle130
end

planes
    well,w
    active,a
    metal1,m1
    metal2,m2
    metal3,m3
    metal4,m4
    metal5,m5
    bnd,bd
end

types
    well      nwell,nw
    active    ndiffusion,ndiff
    active    pdiffusion,pdiff
    active    polysilicon,poly
    metal1    metal1,m1
    metal1    via1,v1
    metal2    metal2,m2
    metal2    via2,v2
    metal3    metal3,m3
    metal3    via3,v3
    metal4    metal4,m4
    metal4    via4,v4
    metal5    metal5,m5
    bnd       prboundary,prb
end

contact
    via1  metal1 metal2
    via2  metal2 metal3
    via3  metal3 metal4
    via4  metal4 metal5
end

styles
    styletype mos
end

compose
end

connect
    metal1 via1
    metal2 via1,via2
    metal3 via2,via3
    metal4 via3,via4
    metal5 via4
end

cifoutput
style gdsii
    scalefactor 10 nanometers
    layer NWELL nwell
        calma 64 20
    layer DIFF ndiff,pdiff
        calma 65 20
    layer POLY poly
        labels poly
        calma 66 20
    layer M1 metal1,via1
        labels metal1
        calma 68 20
    layer VIA1 via1
        squares 5 20 20
        calma 68 44
    layer M2 metal2,via1,via2
        labels metal2
        calma 69 20
    layer VIA2 via2
        squares 5 20 20
        calma 69 44
    layer M3 metal3,via2,via3
        labels metal3
        calma 70 20
    layer VIA3 via3
        squares 5 20 20
        calma 70 44
    layer M4 metal4,via3,via4
        calma 71 20
    layer M4TXT
        labels metal4
        calma 71 5
    layer M4PIN
        labels metal4 port
        calma 71 16
    layer VIA4 via4
        squares 5 20 20
        calma 71 44
    layer M5 metal5,via4
        labels metal5
        calma 72 20
    layer BOUND prboundary
        calma 235 4
end

cifinput
end

drc
end

lef
    masterslice poly poly
    routing metal1 met1 metal1
    routing metal2 met2 metal2
    routing metal3 met3 metal3
    routing metal4 met4 metal4
    routing metal5 met5 metal5
    cut via1 via1 via
    cut via2 via2
    cut via3 via3
    cut via4 via4
end

extract
    style shuttle130
    lambda 1
    step 100
    sidehalo 0
    planeorder well 0
    planeorder active 1
    planeorder metal1 2
    planeorder metal2 3
    planeorder metal3 4
    planeorder metal4 5
    planeorder metal5 6
    planeorder bnd 7
    resist ndiff,pdiff 1000
    resist poly 500
    resist metal1,via1/m1 100
    resist metal2,via1/m2,via2/m2 50
    resist metal3,via2/m3,via3/m3 30
    resist metal4,via3/m4,via4/m4 20
    resist metal5,via4/m5 10
end
"""

# Pin order of the template DEFs, from the right (k = 0) to the left.
DIGITAL_PINS = ("ena", "clk", "rst_n", *(f"ui_in[{i}]" for i in range(8)), *(f"uio_in[{i}]" for i in range(8)),
                *(f"uo_out[{i}]" for i in range(8)), *(f"uio_out[{i}]" for i in range(8)),
                *(f"uio_oe[{i}]" for i in range(8)))


def pin_direction(name: str) -> str:
    if name.startswith(("uo_out", "uio_out", "uio_oe")):
        return "output"
    return "inout" if name.startswith("ua[") else "input"


def tile_pins(ena_x: int, pitch: int, die_h: int) -> list[tuple[str, tuple[int, int, int, int]]]:
    """The 43 digital pins of a template (internal units): 30 x 100 rectangles at the top edge."""
    return [(name, (ena_x - pitch * k - 15, die_h - 100, ena_x - pitch * k + 15, die_h))
            for k, name in enumerate(DIGITAL_PINS)]


def analog_pins(first_x1: int, pitch: int, count: int) -> list[tuple[str, tuple[int, int, int, int]]]:
    """``ua[0..count-1]``: 90 x 100 rectangles on the bottom edge (``analog_pin_rects``)."""
    return [(f"ua[{n}]", (first_x1 - pitch * n, 0, first_x1 - pitch * n + 90, 100)) for n in range(count)]


def _rects(layer: str, boxes) -> str:
    return f"<< {layer} >>\n" + "".join(f"rect {x1} {y1} {x2} {y2}\n" for x1, y1, x2, y2 in boxes)


def mag(body: str) -> str:
    return f"magic\ntech {TECH_NAME}\ntimestamp {TIMESTAMP}\n{body}<< end >>\n"


# An inverter-shaped cell (not a device-level netlist: the fixture checks views and packaging, not LVS).
INV = mag(_rects("nwell", [(0, 60, 120, 140)])
          + _rects("pdiffusion", [(20, 80, 100, 120)])
          + _rects("ndiffusion", [(20, 20, 100, 50)])
          + _rects("polysilicon", [(55, 10, 65, 130)])
          + _rects("metal1", [(0, 140, 120, 160), (0, 0, 120, 10), (75, 20, 95, 120)]))


def _use(cell: str, uid: str, x: int, y: int, size: tuple[int, int]) -> str:
    return f"use {cell}  {uid}\ntimestamp {TIMESTAMP}\ntransform 1 0 {x} 0 1 {y}\nbox 0 0 {size[0]} {size[1]}\n"


def _port_labels(pins, first_index: int, layer: str = "metal4") -> str:
    lines = []
    for index, (name, (x1, y1, x2, y2)) in enumerate(pins, start=first_index):
        use = "power" if name in ("VDPWR", "VAPWR") else "ground" if name == "VGND" else "signal"
        direction = "inout" if use != "signal" else pin_direction(name)
        lines.append(f"rlabel {layer} {x1} {y1} {x2} {y2} 0 {name}\nport {index} nsew {use} {direction}\n")
    return "".join(lines)


def tile_top(die: tuple[int, int], pins, power, chain: int = 4) -> str:
    """A tile top: ``chain`` inverters joined on metal1, the template pins and power stripes on metal4,
    and prBoundary over the die."""
    uses = "".join(_use("inv", f"inv_{i}", 2000 + 140 * i, 2000, (120, 160)) for i in range(chain))
    m4 = [box for _, box in pins] + [box for _, box in power]
    body = (_rects("metal1", [(2000, 2075, 2000 + 140 * chain, 2085)]) + _rects("metal4", m4)
            + _rects("prboundary", [(0, 0, die[0], die[1])]) + uses
            + "<< labels >>\n" + _port_labels(list(pins) + list(power), 1))
    return mag(body)


def power_stripes(names: tuple[str, ...], die_h: int) -> list[tuple[str, tuple[int, int, int, int]]]:
    """Vertical metal4 power stripes, 1.5 um wide (above the 1.2 um minimum of the sky130 power pin check)."""
    return [(name, (100 + 400 * i, 500, 250 + 400 * i, die_h - 500)) for i, name in enumerate(names)]


# --- GDS fixtures (database unit 1 nm) ----------------------------------------------------------------

def gds_cell(name: str, elements) -> bytes:
    return gdsgen.structure(name, list(elements))


def gds_library(name: str, cells) -> bytes:
    return gdsgen.library(name, list(cells))


def gds_rect(layer: int, datatype: int, box: tuple[int, int, int, int]) -> bytes:
    return gdsgen.rect(layer, datatype, *box)


def gds_label(layer: int, texttype: int, at: tuple[int, int], text: str) -> bytes:
    return gdsgen.text(layer, texttype, at, text)


def gds_ring(layer: int, datatype: int, width: int, height: int, ring: int) -> list[bytes]:
    """Four rectangles of a closed ring ``ring`` wide inside (0, 0)-(width, height)."""
    return [gds_rect(layer, datatype, box) for box in (
        (0, 0, width, ring), (0, height - ring, width, height),
        (0, ring, ring, height - ring), (width - ring, ring, width, height - ring))]


def gds_sref(name: str, at: tuple[int, int]) -> bytes:
    return gdsgen.sref(name, at)
