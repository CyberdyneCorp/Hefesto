#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Writes the hand-made block fixtures of the digital unit tests.

Run from anywhere: `python3 tests/unit/digital/data/make_fixtures.py`. The
output is deterministic (fixed GDS dates) and committed; the tests copy the
folders into scratch projects and never read tests/golden/DIGITAL.

spm_final/   a LibreLane-style run `final/` folder of block `spm`:
             gds/spm.gds (top `spm` with a subcell `cell_a`, labels `a`,
             `data<3>` and a stray label), klayout_gds/ (a secondary GDS),
             lef/spm.lef (pins a, b, y, data[3], VPWR, VGND; SIZE 100 BY 80),
             def/spm.def, pnl/spm.pnl.v, spef/nom_*/spm.nom.spef, metrics.json
ctrl_final/  block `ctrl` sharing `cell_a` byte for byte with spm
ctrl_clash/  block `ctrl` whose `cell_a` differs from spm's
pth_final/   block `pth` whose top also has a PATH of negative width (read
             only with magic-compat OFF, Q-MASK-115) reaching past the LEF box
macros/      config.json / config.yaml with MACROS entries over spm_final

Units: GDS database unit 1e-9 m (1 nm, required by read-only reads), so 100 µm = 100000 database units.
"""

import json
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
DATE = [124, 1, 15, 10, 30, 0] * 2


def rec(rtype, dtype, payload=b""):
    return struct.pack(">HBB", len(payload) + 4, rtype, dtype) + payload


def i2(rtype, values):
    return rec(rtype, 2, b"".join(struct.pack(">h", v) for v in values))


def i4(rtype, values):
    return rec(rtype, 3, b"".join(struct.pack(">i", v) for v in values))


def string(rtype, text):
    data = text.encode()
    if len(data) % 2:
        data += b"\0"
    return rec(rtype, 6, data)


def real8(value):
    if value == 0:
        return b"\0" * 8
    exponent = 64
    mantissa = value
    while mantissa >= 1:
        mantissa /= 16
        exponent += 1
    while mantissa < 1 / 16:
        mantissa *= 16
        exponent -= 1
    return struct.pack(">B", exponent) + int(mantissa * (1 << 56)).to_bytes(7, "big")


def library(structures):
    out = i2(0x00, [600]) + i2(0x01, DATE) + string(0x02, "lib")
    out += rec(0x03, 5, real8(0.001) + real8(1e-9))
    for s in structures:
        out += s
    return out + rec(0x04, 0)


def structure(name, elements):
    return i2(0x05, DATE) + string(0x06, name) + b"".join(elements) + rec(0x07, 0)


def boundary(layer, datatype, x0, y0, x1, y1):
    xy = [x0, y0, x1, y0, x1, y1, x0, y1, x0, y0]
    return rec(0x08, 0) + i2(0x0D, [layer]) + i2(0x0E, [datatype]) + i4(0x10, xy) + rec(0x11, 0)


def text(layer, texttype, x, y, label):
    return rec(0x0C, 0) + i2(0x0D, [layer]) + i2(0x16, [texttype]) + i4(0x10, [x, y]) + string(0x19, label) + rec(
        0x11, 0)


def path(layer, datatype, width, points):
    xy = [c for point in points for c in point]
    return rec(0x09, 0) + i2(0x0D, [layer]) + i2(0x0E, [datatype]) + i4(0x0F, [width]) + i4(0x10, xy) + rec(
        0x11, 0)


def sref(name, x, y):
    return rec(0x0A, 0) + string(0x12, name) + i4(0x10, [x, y]) + rec(0x11, 0)


def block_gds(name, cell_a_size=100, extra_width=0, extra=()):
    cell_a = structure("cell_a", [boundary(68, 20, 0, 0, cell_a_size * 10, cell_a_size * 10)])
    top = structure(name, [
        boundary(69, 20, 0, 0, 100000 + extra_width, 80000),
        sref("cell_a", 5000, 5000),
        text(68, 5, 1000, 11000, "a"),
        text(68, 5, 1000, 31000, "data<3>"),
        text(68, 5, 50000, 50000, "stray"),
    ] + list(extra))
    return library([cell_a, top])


LEF = """VERSION 5.7 ;
BUSBITCHARS "[]" ;
MACRO {name}
  CLASS BLOCK ;
  ORIGIN 0 0 ;
  SIZE 100 BY 80 ;
  PIN a
    DIRECTION INPUT ;
    USE SIGNAL ;
    PORT
      LAYER metal1 ;
        RECT 0 10 2 12 ;
    END
  END a
  PIN b
    DIRECTION INPUT ;
    PORT
      LAYER metal1 ;
        RECT 0 20 2 22 ;
    END
  END b
  PIN y
    DIRECTION OUTPUT ;
    PORT
      LAYER metal1 ;
        RECT 98 10 100 12 ;
    END
  END y
  PIN data[3]
    DIRECTION INPUT ;
    PORT
      LAYER metal1 ;
        RECT 0 30 2 32 ;
    END
  END data[3]
  PIN VPWR
    DIRECTION INOUT ;
    USE POWER ;
    PORT
      LAYER metal2 ;
        RECT 0 78 100 80 ;
    END
  END VPWR
  PIN VGND
    DIRECTION INOUT ;
    USE GROUND ;
    PORT
      LAYER metal2 ;
        RECT 0 0 100 2 ;
    END
  END VGND
  OBS
    LAYER metal2 ;
      RECT 10 10 90 70 ;
  END
END {name}
END LIBRARY
"""

PNL = """// powered netlist of {name}
module {name} (a, b, y, data, VPWR, VGND);
  input a;
  input b;
  output y;
  input [3:3] data;
  inout VPWR;
  inout VGND;
endmodule
"""


def write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    mode = "wb" if isinstance(data, bytes) else "w"
    with open(path, mode) as fh:
        fh.write(data)


def run_final(folder, name, cell_a_size=100, extra=()):
    write(os.path.join(folder, "gds", name + ".gds"), block_gds(name, cell_a_size, extra=extra))
    write(os.path.join(folder, "lef", name + ".lef"), LEF.format(name=name))
    if name != "spm":
        return
    write(os.path.join(folder, "klayout_gds", name + ".klayout.gds"), block_gds(name, cell_a_size))
    write(os.path.join(folder, "def", name + ".def"), "VERSION 5.8 ;\nDESIGN spm ;\nUNITS DISTANCE MICRONS 1000 ;\n"
                                                         "DIEAREA ( 0 0 ) ( 100000 80000 ) ;\nEND DESIGN\n")
    write(os.path.join(folder, "pnl", name + ".pnl.v"), PNL.format(name=name))
    write(os.path.join(folder, "spef", "nom_*", name + ".nom.spef"), "*SPEF \"IEEE 1481-1998\"\n*DESIGN \"spm\"\n")
    write(os.path.join(folder, "metrics.json"), json.dumps({"design__instance__count": 42}, indent=4) + "\n")


def macros(folder):
    entry = {
        "gds": ["dir::../spm_final/gds/spm.gds"],
        "lef": ["dir::../spm_final/lef/spm.lef"],
        "pnl": ["dir::../spm_final/pnl/spm.pnl.v"],
        "spef": {"nom_*": ["dir::../spm_final/spef/nom_*/spm.nom.spef"]},
        "instances": {"u_spm": {"location": [10, 20], "orientation": "R0"}},
    }
    write(os.path.join(folder, "config.json"),
          json.dumps({"DESIGN_NAME": "top", "MACROS": {"spm": entry}}, indent=4) + "\n")
    write(os.path.join(folder, "config.yaml"), """# MACROS entry of spm
DESIGN_NAME: top
MACROS:
  spm:
    gds:
      - dir::../spm_final/gds/spm.gds
    lef: [dir::../spm_final/lef/spm.lef]
    pnl:
      - "dir::../spm_final/pnl/spm.pnl.v"
    spef:
      "nom_*":
        - dir::../spm_final/spef/nom_*/spm.nom.spef
    instances:
      u_spm:
        location: [10, 20]
        orientation: R0
""")
    write(os.path.join(folder, "no_lef.json"),
          json.dumps({"MACROS": {"sram": {"gds": ["dir::gds/sram.gds"], "lef": []}}}, indent=4) + "\n")
    write(os.path.join(folder, "refg.json"),
          json.dumps({"MACROS": {"spm": {"gds": ["dir::../spm_final/gds/spm.gds"],
                                         "lef": ["refg::$DESIGN_DIR/lef/spm.lef"]}}}, indent=4) + "\n")


def main():
    base = sys.argv[1] if len(sys.argv) > 1 else HERE
    run_final(os.path.join(base, "spm_final"), "spm")
    run_final(os.path.join(base, "ctrl_final"), "ctrl")
    run_final(os.path.join(base, "ctrl_clash"), "ctrl", cell_a_size=200)
    run_final(os.path.join(base, "pth_final"), "pth", extra=[path(68, 20, -2000, [(50000, 1000), (50000, 90000)])])
    macros(os.path.join(base, "macros"))


if __name__ == "__main__":
    main()
