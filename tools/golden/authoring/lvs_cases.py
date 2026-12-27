# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Writes the LVS golden cases of ``tests/golden/LVS/CASES.md`` (m9-lvs-simulation task 3.5, design D19).

Clean room (Q-LVS-30, ``docs/contributing/cleanroom.md`` "netgen clean room for LVS (M9)"): this driver and
every input it writes were authored by the LVS implementation team from the living ``lvs-*`` specs, the
``Resolution:`` lines of ``docs/decisions/open-questions/LVS.md`` and netgen's public reference manual. The
netlists and setup files are Hefesto-authored (``provenance = "hefesto"``); the NG-PDK cases add one
unmodified PDK setup file each (``provenance = "pdk:<set>:<path>"``, Q-LVS-31), staged as an
``[[external]]`` input and never committed.

Each case is ``tests/golden/LVS/cases/<ID>/`` with ``case.toml`` and ``input/``:

* ``input/run.tcl`` is the netgen script the capture runs as ``netgen -batch source input/run.tcl`` in
  ``/work``. Every command is wrapped as ``catch {cmd} r`` and its return code and value are printed, so the
  returned Tcl values are captured on stdout and a Tcl error never stops the script;
* the outputs are stdout, stderr and the exit status (``bytes``), plus ``comp.out`` and, with ``-json``,
  ``comp.json`` (``lvs-canonical``, lvs-reports "Canonical golden comparison") for cases that run ``lvs``;
* ``[hefesto]`` runs the same script through ``hefesto-cli``. The block between the ``LVS deferrals``
  markers of ``tests/golden/deviations.toml``, rewritten by this driver, lists per case the outputs that do
  not replay yet: stdout, stderr and the exit status of every case until hefesto-cli runs netgen scripts
  as netgen does (LVSCMD, src/cli), and each ``comp.out``/``comp.json`` listed in ``COMP_DEFERRED`` (with
  its reason) or ``COMP_DECIDED`` (a decided difference from netgen). Every other ``comp.out`` and
  ``comp.json`` replays (M9 round 4) and is compared.

Run ``python3 tools/golden/authoring/lvs_cases.py`` to (re)write every case; ``--check`` only reports
cases whose files differ. ``expected/`` is never touched.
"""
from __future__ import annotations

import argparse
import sys
from dataclasses import dataclass, field
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
CASES = REPO / "tests" / "golden" / "LVS" / "cases"
HEADER = "# SPDX-License-Identifier: Apache-2.0\n# Copyright 2026 The Hefesto Authors\n"


@dataclass
class Case:
    id: str
    capability: str
    requirements: list[str]
    description: str
    script: list[str]                                   # netgen commands, one per entry
    files: dict[str, str] = field(default_factory=dict)  # input/<name> -> text
    lvs_outputs: bool = False                           # compare comp.out
    json: bool = False                                  # compare comp.json
    extra_outputs: list[str] = field(default_factory=list)  # other files written in /work
    provenance: list[str] = field(default_factory=lambda: ["hefesto"])
    external: list[dict] = field(default_factory=list)
    capture_blocked: str = ""
    raw: bool = False                                   # script lines are written as they are
    # M9 R9 (LVSCMD): a case whose reference run is a driver script (``[reference] argv``) and whose
    # Hefesto replay runs its own script (``input/<hefesto_script>``) with extra hefesto-cli words.
    reference_argv: list[str] = field(default_factory=list)
    hefesto_script: str = ""
    hefesto_args: list[str] = field(default_factory=list)


# --- shared netlists -------------------------------------------------------------------------------------

INV = """* inverter
.subckt inv A Y VDD VSS
M1 Y A VSS VSS nmos W=1u L=0.15u
M2 Y A VDD VDD pmos W=2u L=0.15u
.ends
"""

INV_EXTRA_NMOS = """* inverter with an extra nmos
.subckt inv A Y VDD VSS
M1 Y A VSS VSS nmos W=1u L=0.15u
M2 Y A VDD VDD pmos W=2u L=0.15u
M3 Y A VSS VSS nmos W=1u L=0.15u
.ends
"""

NAND2 = """* two-input NAND
.subckt nand2 A B Y VDD VSS
M1 Y A n1 VSS nmos W=1u L=0.15u
M2 n1 B VSS VSS nmos W=1u L=0.15u
M3 Y A VDD VDD pmos W=1u L=0.15u
M4 Y B VDD VDD pmos W=1u L=0.15u
.ends
"""


def lvs(first: str, second: str, setup: str = "", extra: str = "") -> str:
    """An ``lvs`` command on two input files (paths relative to /work)."""
    setup_word = setup if setup else "{}"
    tail = f" {extra}" if extra else ""
    return f"lvs {{{first}}} {{{second}}} {setup_word} comp.out{tail}"


def inline_setup(*lines: str) -> str:
    return "".join(line + "\n" for line in lines)


# --- NG-SET: lvs-setup-file ------------------------------------------------------------------------------

def set_cases() -> list[Case]:
    cap = "lvs-setup-file"
    pair = {"layout.spice": INV, "schem.spice": INV}
    lvs_inv = lvs("input/layout.spice inv", "input/schem.spice inv", "input/setup.tcl")
    return [
        Case("NG-SET-01", cap, ["Setup file evaluation"],
             "A setup file with a syntax error on line 3, an unknown cell on line 7 and a multi-line foreach: "
             "each error is reported with its line and skipped, and the warning line follows.",
             [lvs_inv], {**pair, "setup.tcl": inline_setup(
                 "# NG-SET-01 setup", "permute default", "set x \"a\"b", "property default",
                 "foreach dev {nmos pmos} {", "  property \"-circuit1 $dev\" tolerance {W 0.02}", "}",
                 "property nosuchcell tolerance {w 0.01}", "puts done")}, lvs_outputs=True),
        Case("NG-SET-02", cap, ["Setup file evaluation"],
             "lvs with the setup names \"\", nosetup and a missing foo.tcl: the console text and whether the "
             "comparison ran.",
             [lvs("input/layout.spice inv", "input/schem.spice inv", "{}"), "reset",
              lvs("input/layout.spice inv", "input/schem.spice inv", "input/nosetup"), "reset",
              lvs("input/layout.spice inv", "input/schem.spice inv", "input/foo.tcl")],
             dict(pair), lvs_outputs=True),
        Case("NG-SET-03", cap, ["Cell reference syntax"],
             "Every cell-reference form with property: -circuit1 x, {x 0}, {0 x}, {file x}, {* x}, -current "
             "and the bad forms; effects through the property query and the error texts.",
             ["readnet spice input/layout.spice", "readnet spice input/schem.spice",
              "property {nmos 0} delete L", "property {1 nmos}", "property {0 nmos}",
              "property {input/layout.spice pmos} delete L", "property {pmos input/layout.spice}",
              "property {* pmos} tolerance {W 0.03}", "property {pmos 1}", "property -current",
              "property nosuch", "property {nosuch 0}", "property {7 nmos}", "property *",
              "property {inv input/schem.spice}"], dict(pair)),
        Case("NG-SET-04", cap, ["permute command"],
             "permute, permute default, permute capacitors, permute x 1 2, permute forget x 1 2 and a missing "
             "pin; the messages, and the match of a netlist with swapped resistor pins.",
             [lvs("input/layout.spice top", "input/schem.spice top", "input/setup.tcl")],
             {"layout.spice": "* swapped pins\n.subckt top a b c\nR1 a b 1k\nX1 a c rpl\n.ends\n"
                              ".subckt rpl 1 2\n.ends\n",
              "schem.spice": "* reference\n.subckt top a b c\nR1 b a 1k\nX1 c a rpl\n.ends\n"
                             ".subckt rpl 1 2\n.ends\n",
              "setup.tcl": inline_setup("permute", "permute default", "permute capacitors",
                                        "permute \"-circuit1 rpl\" 1 2", "permute \"-circuit2 rpl\" 1 2",
                                        "permute forget \"-circuit1 rpl\" 1 2",
                                        "permute \"-circuit1 rpl\" 1 2", "permute \"-circuit1 rpl\" 1 9")},
             lvs_outputs=True),
        Case("NG-SET-05", cap, ["property default"],
             "property default, then the property query of a fet, a resistor and a capacitor class.",
             ["readnet spice input/devs.spice", "property default", "property {nmos 0}", "property {r 0}",
              "property {c 0}", "property {nmos 0} parallel", "property {r 0} series"],
             {"devs.spice": "* devices\n.subckt top a b g\nM1 a g b b nmos W=1u L=0.15u AS=1p AD=1p PS=4u PD=4u\n"
                            "R1 a b 1k\nC1 a b 1p\n.ends\n"}),
        Case("NG-SET-06", cap, ["property add and type declarations"],
             "property c add w, {nf integer}, {w 0.02}, {m integer 1}, {model string 3} and a duplicate add; "
             "the property list.",
             ["readnet spice input/c.spice", "property {cdev 0} add w", "property {cdev 0} {nf integer}",
              "property {cdev 0} {w2 0.02}", "property {cdev 0} add {m integer 1}",
              "property {cdev 0} add {model string 3}", "property {cdev 0} add w", "property {cdev 0}"],
             {"c.spice": "* placeholder device\n.subckt top a b\nX1 a b cdev\n.ends\n.subckt cdev p n\n.ends\n"}),
        Case("NG-SET-07", cap, ["property remove, tolerance and associate"],
             "property c tolerance {w inf} {l 0.05}, delete mult, remove (all) and a bad pair; the property "
             "list and the match effect.",
             ["readnet spice input/c.spice", "property {cdev 0} add {w double} {l double} {mult integer}",
              "property {cdev 0} tolerance {w inf} {l 0.05}", "property {cdev 0}", "property {cdev 0} delete mult",
              "property {cdev 0}", "property {cdev 0} tolerance bad", "property {cdev 0} remove",
              "property {cdev 0}"],
             {"c.spice": "* placeholder device\n.subckt top a b\nX1 a b cdev w=1 l=2 mult=1\n.ends\n"
                         ".subckt cdev p n\n.ends\n"}),
        Case("NG-SET-08", cap, ["property series and parallel controls"],
             "sky130-style series enable, series {w critical}, series {l add}, parallel {value par}, the global "
             "parallel none/all/connected/open and series none/all forms and the deprecated merge; the "
             "combination results on resistor chains.",
             [lvs("input/layout.spice top", "input/schem.spice top", "input/setup.tcl")],
             {"layout.spice": "* chain\n.subckt top a b\nX1 a m r1 w=1 l=2\nX2 m b r1 w=1 l=3\n.ends\n"
                              ".subckt r1 p n\n.ends\n",
              "schem.spice": "* single\n.subckt top a b\nX1 a b r1 w=1 l=5\n.ends\n.subckt r1 p n\n.ends\n",
              "setup.tcl": inline_setup(
                  "foreach c {-circuit1 -circuit2} {",
                  "  property \"$c r1\" add {w double} {l double}",
                  "  property \"$c r1\" series enable", "  property \"$c r1\" series {w critical}",
                  "  property \"$c r1\" series {l add}", "  property \"$c r1\" parallel {w par}",
                  "  property \"$c r1\" merge {l series}", "  puts [property \"$c r1\" series]", "}",
                  "property parallel none", "property parallel all", "property parallel connected",
                  "property parallel open", "property series none", "property series all",
                  "property parallel bogus")},
             lvs_outputs=True),
        Case("NG-SET-09", cap, ["equate classes"],
             "equate classes plain, -unique, and the 6-word pin-list form, valid and with each error.",
             [lvs("input/layout.spice top", "input/schem.spice top", "input/setup.tcl")],
             {"layout.spice": "* layout\n.subckt XY_inv A Y\nR1 A Y 1k\n.ends\n.subckt blk p q\n.ends\n"
                              ".subckt top a y\nX1 a y XY_inv\nX2 a y blk\n.ends\n",
              "schem.spice": "* schematic\n.subckt inv A Y\nR1 A Y 1k\n.ends\n.subckt blk2 x y\n.ends\n"
                             ".subckt top a y\nX1 a y inv\nX2 y a blk2\n.ends\n",
              "setup.tcl": inline_setup(
                  "puts [equate classes \"-circuit1 XY_inv\" \"-circuit2 inv\"]",
                  "puts [equate -unique classes \"-circuit1 XY_inv\" \"-circuit2 inv\"]",
                  "puts [equate classes \"-circuit1 nosuch\" \"-circuit2 inv\"]",
                  "equate classes \"-circuit1 XY_inv\" \"-circuit1 blk\"",
                  "equate classes \"-circuit1 blk\" {p q} \"-circuit2 blk2\" {x}",
                  "equate classes \"-circuit1 blk\" {p q r} \"-circuit2 blk2\" {x y r}",
                  "equate classes \"-circuit1 blk\" {{p 1 2} q} \"-circuit2 blk2\" {x y}",
                  "equate classes \"-circuit1 blk\" {{p 1} q} \"-circuit2 blk2\" {x y}",
                  "equate classes \"-circuit1 blk\" {p q} \"-circuit2 blk2\" {y x}")},
             lvs_outputs=True),
        Case("NG-SET-10", cap, ["ignore command"],
             "ignore class on fill cells, ignore shorted naming circuit 2's decap, and the one-word form; the "
             "device counts.",
             [lvs("input/layout.spice top", "input/schem.spice top", "input/setup.tcl")],
             {"layout.spice": "* layout with fill\n.subckt fill_2 VPWR VGND\n.ends\n.subckt decap a b\nC1 a b 1p\n.ends\n"
                              ".subckt top a y vdd vss\nR1 a y 1k\nX1 vdd vss fill_2\nX2 vdd vss fill_2\n"
                              "X3 vss vss decap\n.ends\n",
              "schem.spice": "* schematic\n.subckt decap a b\nC1 a b 1p\n.ends\n"
                             ".subckt top a y vdd vss\nR1 a y 1k\n.ends\n",
              # `ignore <unknown keyword>` (Q-LVS-22's uninitialised option index) and `ignore shorted {* decap}`
              # are left out: netgen 1.5.327 exited 139 on them (runs 46050777576, 46054592794).
              # M9 R15 (row R15-LVS-6): the probe capture of each line on its own (golden-capture run 51986905993)
              # showed that `ignore shorted "-circuit1 decap"`, which removes circuit 1's shorted X3, is the
              # line netgen crashes on (exit 139, alone and with the others); the case keeps the other three.
              "setup.tcl": inline_setup("ignore class \"-circuit1 fill_2\"", "ignore shorted \"-circuit2 decap\"",
                                        "ignore decap")},
             lvs_outputs=True),
        Case("NG-SET-11", cap, ["model command"],
             "model x resistor on 2- and 3-port cells, a wrong port count, model x copy and the model blackbox "
             "query; the model results and the errors.",
             ["readnet spice input/a.spice", "readnet spice input/b.spice", "compare {input/a.spice top} {input/b.spice top}",
              "model {rp2 0} resistor", "model {rp2 0}", "model {rp3 0} resistor", "model {rp3 0}",
              "model {rp3 0} diode", "model {rp2 1} copy", "model {rp2 1}", "model blackbox",
              "model blackbox on", "model blackbox", "model {blk 0}"],
             {"a.spice": "* a\n.subckt top a b c\nX1 a b rp2\nX2 a b c rp3\nX3 a b blk\n.ends\n"
                         ".subckt rp2 1 2\n.ends\n.subckt rp3 1 2 3\n.ends\n.subckt blk p q\n.ends\n",
              "b.spice": "* b\n.subckt top a b c\nX1 a b rp2\nX2 a b c rp3\n.ends\n"
                         ".subckt rp2 1 2\n.ends\n.subckt rp3 1 2 3\n.ends\n"}),
        Case("NG-SET-12", cap, ["global and convert commands"],
             "global top VDD* and convert inv; the returned count and the ports of inv.",
             ["readnet spice input/g.spice", "global {top 0} VDD*", "ports {inv 0}", "convert {inv 0}",
              "ports {inv 0}", "contents {top 0}"],
             {"g.spice": "* globals\n.subckt inv A Y\nM1 Y A VDD1 VDD1 pmos\nM2 Y A VSS VSS nmos\n.ends\n"
                         ".subckt top a y\nX1 a y inv\nR1 a VDD2 1k\n.ends\n"}),
        Case("NG-SET-13", cap, ["Query and output commands available to setup files"],
             "format 30, format 50 30, format 0 and format; the returned widths and the comp.out line widths.",
             [lvs("input/layout.spice inv", "input/schem.spice inv", "input/setup.tcl")],
             {**pair, "setup.tcl": inline_setup("puts [format]", "format 30", "puts [format]", "format 50 30",
                                                "puts [format]", "puts [format 0]", "puts [format]",
                                                "puts [cells list -all -circuit1]")},
             lvs_outputs=True),
    ]


# --- NG-READ and NG-NAME: lvs-netlist-input --------------------------------------------------------------

def read_cases() -> list[Case]:
    cap = "lvs-netlist-input"
    many_unknown = "".join(f"QQ{i} a b\n" for i in range(102))
    return [
        Case("NG-READ-01", cap, ["Format selection"],
             "readnet on x.spice, x.cir, x.v, x.sim and on extensionless files starting with *, | and #; the "
             "returned file numbers and the error text.",
             ["readnet input/x.spice", "readnet input/x.cir", "readnet input/x.v", "readnet input/x.sim",
              "readnet input/star", "readnet input/bar", "readnet input/hash", "readnet input/missing.spice"],
             {"x.spice": "* x\n.subckt xs a b\nR1 a b 1k\n.ends\n",
              "x.cir": "* x\n.subckt xc a b\nR1 a b 1k\n.ends\n",
              "x.v": "module xv (a, b);\n  input a;\n  output b;\nendmodule\n",
              "x.sim": "| units: 100 tech: scmos\nn a b c 2 4\n",
              "star": "* star\n.subckt st a b\nR1 a b 1k\n.ends\n",
              "bar": "| units: 100\nn a b c 2 4\n",
              "hash": "# neither\n"}),
        Case("NG-READ-02", cap, ["Format selection"],
             "Read a.spice twice, then readnet a.spice 5; the return values and the file-number error.",
             ["readnet input/a.spice", "readnet input/a.spice", "readnet input/a.spice 5", "readnet input/a.spice 0"],
             {"a.spice": "* a\n.subckt a1 p q\nR1 p q 1k\n.ends\n"}),
        Case("NG-READ-03", cap, ["SPICE lexical structure"],
             "SPICE with + continuation, an interleaved * comment, backslash-EOL, a quoted expression with "
             "spaces, .control/.endc and an unknown card repeated 102 times; cells, describe and the warnings "
             "(100 cap).",
             ["readnet spice input/lex.spice", "cells", "describe {top 0}", "property {r 0}"],
             {"lex.spice": "* lexical structure\n.subckt top a b c\nR1 a\n* interleaved comment\n+ b 1k\n"
                           "R2 b \\\nc 2k\nX1 a c res2 w='1 + 2'\n.control\nrun\n.endc\n" + many_unknown +
                           ".ends\n.subckt res2 p n w=1\n.ends\n"}),
        Case("NG-READ-04", cap, ["SPICE subcircuit definitions"],
             "A .subckt with PARAMS: and k=v, a subckt without ports, a nested subckt, a missing .ends and a "
             "stray .ends; ports, property lists and messages.",
             ["readnet spice input/sub.spice", "ports {pa 0}", "property {pa 0}", "ports {noport 0}",
              "ports {inner 0}", "cells"],
             # The stray .ends follows a definition: one before any definition made netgen 1.5.327 exit 139
             # (run 46050777576).
             {"sub.spice": "* subcircuits\n.subckt pa a b PARAMS: w=1 l=2\nR1 a b 1k\n.ends\n.ends\n"
                           ".subckt noport\nR1 x y 1k\n.ends\n.subckt outer a b\n.subckt inner c d\nR1 c d 1\n"
                           ".ends\nX1 a b inner\n.ends\n.subckt last a\nR1 a 0 1k\n"}),
        Case("NG-READ-05", cap, ["SPICE subcircuit definitions"],
             "A CDL file defining buf three times; the cell list (buf[[0]], buf[[1]], buf) and the messages.",
             ["readnet spice input/buf.cdl", "cells"],
             {"buf.cdl": "* buffers\n.SUBCKT buf A Y\nR1 A Y 1k\n.ENDS\n.SUBCKT buf A Y\nR1 A Y 2k\n.ENDS\n"
                         ".SUBCKT buf A Y\nR1 A Y 3k\n.ENDS\n"}),
        Case("NG-READ-06", cap, ["SPICE primitive device cards", "SI value parsing"],
             "One card each of M Q D C R L T V I E, with and without a model, a CDL $[model], and the values 1k, "
             "1meg, 10pF, 2kohms and 3x; instance names, model cells, ports, properties and describe.",
             ["readnet spice input/cards.spice", "cells list -all", "contents {top 0}", "ports {nmos 0}",
              "property {nmos 0}", "property {c 0}", "property {r 0}", "property {rpoly 0}", "describe {top 0}"],
             {"cards.spice": "* every card\n.subckt top a b c d\nM1 a b c d nmos W=1u L=0.15u\nQ1 a b c npn\n"
                             "D1 a b dio\nC1 a b 10pF\nC2 a b cmim 1p\nR1 a b 1k\nR2 a b 1meg\nR3 a b 2kohms\n"
                             "R4 a b 3x\nR5 a b $[rpoly] 1k\nL1 a b 1n\nT1 a b c d z0=50\nV1 a b 1\nI1 a b 1m\n"
                             "E1 a b c d 2\n.ends\n"}),
        Case("NG-READ-07", cap, ["SPICE subcircuit calls and placeholders"],
             "X calls: a CDL / cell call, a prefixed name Xinv_1 ... inv, an undefined subckt, too many and too "
             "few nodes and a self-instance; the placeholder ports 1..k, instance names and messages.",
             ["readnet spice input/calls.cdl", "contents {top 0}", "ports {undef 0}", "cells"],
             {"calls.cdl": "* calls\n.SUBCKT inv A Y\nR1 A Y 1k\n.ENDS\n.SUBCKT top a b c\nX1 a b / inv\n"
                           "Xinv_1 a b inv\nX2 a b c undef\nX3 a b c inv\nX4 a inv\n.ENDS\n"
                           ".SUBCKT self a\nX1 a self\n.ENDS\n"}),
        Case("NG-READ-08", cap, ["Globals, includes and parameters"],
             ".include relative and absolute, .global before and after use, *.GLOBAL and .param used in "
             "W='2*wp'; the resulting nets, globals and resolved property values.",
             # M9 R14: the absolute include is written at run time (input/abs.spice, naming [pwd]), so the
             # capture's /work and the replay's work directory each read their own inc2.spice.
             ["set f [open input/abs.spice w]; puts $f \"* absolute\\n.include [pwd]/input/inc2.spice\"; close $f",
              "readnet spice input/top.spice", "nodes {top 0}", "contents {top 0}", "property {nmos 0}"],
             {"top.spice": "* includes\n.include inc.spice\n.include abs.spice\n.global VDD\n"
                           "*.GLOBAL VSS\n.param wp=1u\n.subckt top a y\nM1 y a VDD VDD nmos W='2*wp' L=0.15u\n"
                           "X1 a y sub\n.ends\n.global GND\n",
              "inc.spice": "* included\n.subckt sub a y\nR1 a y 1k\nR2 a GND 1k\n.ends\n",
              "inc2.spice": "* included absolute\n.subckt sub2 a\nR1 a VSS 1k\n.ends\n"}),
        Case("NG-READ-09", cap, ["SPICE subcircuit definitions", "Structural Verilog input"],
             "A Verilog netlist instancing inv with named pins read first, then a SPICE .subckt inv with another "
             "pin order; the replacement message and the final pin order of the instances.",
             ["readnet verilog input/top.v", "readnet spice input/inv.spice 0", "ports {inv 0}",
              "contents {top 0}"],
             {"top.v": "module top (a, y);\n  input a;\n  output y;\n  inv u1 (.Y(y), .A(a));\nendmodule\n",
              "inv.spice": "* inv\n.subckt inv Y A\nR1 A Y 1k\n.ends\n"}),
        Case("NG-READ-10", cap, ["Structural Verilog input"],
             "Structural Verilog with ANSI and non-ANSI ports, buses, assign, concatenation, `define, generate "
             "for and specify; nets, bus bit names and instance connections.",
             ["readnet verilog input/v.v", "nodes {top 0}", "contents {top 0}", "ports {sub 0}"],
             {"v.v": "`define W 2\nmodule sub (input [1:0] d, output q);\nendmodule\n"
                     "module top (a, b, y);\n  input [`W-1:0] a;\n  input b;\n  output y;\n  wire [1:0] n;\n"
                     "  assign n[0] = b;\n  sub u0 (.d({a[0], n[0]}), .q(y));\n  genvar i;\n"
                     "  generate for (i = 0; i < 2; i = i + 1) begin : g\n    sub u (.d(a), .q(n[1]));\n"
                     "  end endgenerate\n  specify\n    (a => y) = 1;\n  endspecify\nendmodule\n"}),
        Case("NG-READ-11", cap, [".sim input"],
             "A .sim file with | units: 100 and n/p/c/r/e/b records with and without positions; devices and "
             "the length, width and value properties.",
             ["readnet sim input/t.sim", "contents {input/t.sim 0}", "describe 0"],
             {"t.sim": "| units: 100 tech: scmos\nn a b c 2 4 10 20\np a b d 2 8\nc b c 5\nr a c 100\n"
                       "e a b c 2 4\nb a b c\n"}),
        Case("NG-READ-12", cap, ["Library and black-box reads"],
             "readlib spice lib.spice, then a netlist using the library cells; model blackbox on, then an empty "
             "subckt; the classes from model queries.",
             ["readlib spice input/lib.spice", "readnet spice input/use.spice", "model {cellA 0}",
              "model blackbox on", "readnet spice input/empty.spice", "model {emptyc 2}", "model blackbox"],
             {"lib.spice": "* library\n.subckt cellA a b\nR1 a b 1k\n.ends\nR9 x y 1k\n",
              "use.spice": "* user\n.subckt top a b\nX1 a b cellA\n.ends\n",
              "empty.spice": "* empty\n.subckt emptyc a b\n.ends\n"}),
        Case("NG-READ-13", cap, ["Legacy .ext input"],
             "A Magic 8.3 style .ext file with device mosfet records, read with readnet ext; describe shows no "
             "devices (Q-LVS-1).",
             ["readnet ext input/inv.ext", "describe {inv 0}", "contents {inv 0}"],
             {"inv.ext": "timestamp 0\nversion 8.3\ntech hefesto\nstyle default\nscale 1000 1 10\n"
                         "resistclasses 1000\nnode \"Y\" 0 0 0 0 ndiff 0 0\nnode \"A\" 0 0 0 0 poly 0 0\n"
                         "node \"VSS\" 0 0 0 0 ndiff 0 0\n"
                         "device mosfet nmos 0 0 1 1 30 10 \"VSS\" \"A\" 4 0 \"Y\" 4 0 \"VSS\" 4 0\n"}),
    ]


def name_cases() -> list[Case]:
    cap = "lvs-netlist-input"
    req = ["Name matching and case sensitivity"]
    return [
        Case("NG-NAME-01", cap, req, "SPICE against SPICE with nets Vdd/VDD and d[3]/D<3>; the match result.",
             [lvs("input/a.spice top", "input/b.spice top")],
             {"a.spice": "* a\n.subckt top Vdd d[3]\nR1 Vdd d[3] 1k\n.ends\n",
              "b.spice": "* b\n.subckt top VDD D<3>\nR1 VDD D<3> 1k\n.ends\n"}, lvs_outputs=True),
        Case("NG-NAME-02", cap, req,
             "Verilog against SPICE with Vdd/VDD and an escaped \\a[1]  against a[1]; the match result and the "
             "warning text.",
             [lvs("input/a.v top", "input/b.spice top")],
             {"a.v": "module leaf (p, q);\n  input p;\n  output q;\nendmodule\n"
                     "module top (Vdd, \\a[1] );\n  input Vdd;\n  input \\a[1] ;\n"
                     "  leaf u1 (.p(Vdd), .q(\\a[1] ));\nendmodule\n",
              "b.spice": "* b\n.subckt leaf p q\n.ends\n.subckt top VDD a[1]\nXu1 VDD a[1] leaf\n.ends\n"},
             lvs_outputs=True),
        Case("NG-NAME-03", cap, req, "Net names with bytes of 0x80 and above (UTF-8); the match result (Q-LVS-3).",
             [lvs("input/a.spice top", "input/b.spice top")],
             {"a.spice": "* a\n.subckt top nét1 b\nR1 nét1 b 1k\n.ends\n",
              "b.spice": "* b\n.subckt top NÉT1 b\nR1 NÉT1 b 1k\n.ends\n"}, lvs_outputs=True),
    ]


# --- NG-ALG, NG-RED, NG-PROP ---------------------------------------------------------------------------

def alg_cases() -> list[Case]:
    cap = "lvs-comparison-algorithm"
    nand_swapped = NAND2.replace("M1 Y A n1", "M1 Y B n1").replace("M2 n1 B VSS", "M2 n1 A VSS")
    four_inv = ("* four parallel inverters\n.subckt top A Y VDD VSS\n" +
                "".join(f"X{i} A Y VDD VSS inv\n" for i in range(4)) + ".ends\n" + INV)
    return [
        Case("NG-ALG-01", cap, ["Initial partition", "Match verification"],
             "Identical inverters, no setup; comp.out and JSON.",
             [lvs("input/a.spice inv", "input/b.spice inv", "", "-json")],
             {"a.spice": INV, "b.spice": INV}, lvs_outputs=True, json=True),
        Case("NG-ALG-02", cap, ["Partition legality"],
             "A layout inverter with an extra nmos; the device and net fragments and the final result.",
             [lvs("input/a.spice inv", "input/b.spice inv")],
             {"a.spice": INV_EXTRA_NMOS, "b.spice": INV}, lvs_outputs=True),
        Case("NG-ALG-03", cap, ["Iterative refinement"],
             "NAND2 with the gate inputs of the stack swapped; the net mismatch fragments and the mismatch line.",
             [lvs("input/a.spice nand2", "input/b.spice nand2")],
             {"a.spice": nand_swapped, "b.spice": NAND2}, lvs_outputs=True),
        Case("NG-ALG-04", cap, ["Symmetry resolution"],
             "Four identical parallel inverters with property parallel none; the symmetry lines and the result.",
             [lvs("input/a.spice top", "input/b.spice top", "input/setup.tcl")],
             {"a.spice": four_inv, "b.spice": four_inv, "setup.tcl": "property parallel none\n"},
             lvs_outputs=True),
        Case("NG-ALG-05", cap, ["Symmetry resolution"],
             "Symmetric pins A/B of a NAND resolved by name, then with A/B renamed in one netlist; the pairing.",
             [lvs("input/a.spice nand2", "input/b.spice nand2"), "reset",
              lvs("input/a.spice nand2", "input/c.spice nand2")],
             {"a.spice": NAND2, "b.spice": NAND2,
              "c.spice": NAND2.replace(" A ", " P ").replace(" B ", " Q ").replace("A B Y", "P Q Y")},
             lvs_outputs=True),
        Case("NG-ALG-06", cap, ["Match verification"],
             "An extra disconnected port TEST in the layout top cell; the port-error match and the final result.",
             [lvs("input/a.spice inv", "input/b.spice inv")],
             {"a.spice": INV.replace(".subckt inv A Y VDD VSS", ".subckt inv A Y VDD VSS TEST"), "b.spice": INV},
             lvs_outputs=True),
        Case("NG-ALG-07", cap, ["verify command", "Forced equivalences", "Reset and stepping commands"],
             "Manual stepping: compare, iterate three times, verify, equate nodes, equate elements, restart, run "
             "converge and verify equivalent/unique/only; return values and messages.",
             ["readnet spice input/a.spice", "readnet spice input/b.spice",
              "compare {input/a.spice nand2} {input/b.spice nand2}", "iterate", "iterate", "iterate", "verify",
              "equate nodes {input/a.spice Y} {input/b.spice Y}",
              "equate elements {input/a.spice nmos:1} {input/b.spice nmos:1}", "restart", "run converge",
              "verify equivalent", "verify unique", "verify only"],
             {"a.spice": NAND2, "b.spice": NAND2}),
    ]


def red_cases() -> list[Case]:
    cap = "lvs-device-reduction"
    fingers = ("* fingers\n.subckt cell d g s b\n" + "".join(f"M{i} d g s b nmos W=1u L=0.15u\n" for i in range(4)) +
               ".ends\n.subckt top d g s b\nX1 d g s b cell\n.ends\n")
    single = "* single\n.subckt cell d g s b\nM1 d g s b nmos W=1u L=0.15u M=4\n.ends\n.subckt top d g s b\nX1 d g s b cell\n.ends\n"
    swapped = ("* swapped\n.subckt cell d g s b\nM1 d g s b nmos W=1u L=0.15u\nM2 s g d b nmos W=1u L=0.15u\n.ends\n"
               ".subckt top d g s b\nX1 d g s b cell\n.ends\n")
    two = ("* two\n.subckt cell d g s b\nM1 d g s b nmos W=1u L=0.15u M=2\n.ends\n"
           ".subckt top d g s b\nX1 d g s b cell\n.ends\n")
    return [
        Case("NG-RED-01", cap, ["Parallel combination", "Merged-device counts in the summary"],
             "Four parallel fingers against one device with M=4 in a non-top cell; the merge message and the "
             "(4->1) summary.",
             [lvs("input/a.spice top", "input/b.spice top")], {"a.spice": fingers, "b.spice": single},
             lvs_outputs=True),
        Case("NG-RED-02", cap, ["Parallel combination"],
             "Source/drain-swapped parallel devices; the merge count.",
             [lvs("input/a.spice top", "input/b.spice top", "input/setup.tcl")],
             {"a.spice": swapped, "b.spice": two, "setup.tcl": "permute default\nproperty default\n"},
             lvs_outputs=True),
        Case("NG-RED-03", cap, ["Series combination"],
             "A chain of three resistors against one resistor (summed), and a variant with a port on the middle "
             "node; the series message and the property result.",
             [lvs("input/a.spice top", "input/b.spice top", "input/setup.tcl"), "reset",
              lvs("input/c.spice top", "input/b.spice top", "input/setup.tcl")],
             {"a.spice": "* chain\n.subckt top a b\nR1 a m1 1k\nR2 m1 m2 1k\nR3 m2 b 1k\n.ends\n",
              "b.spice": "* single\n.subckt top a b\nR1 a b 3k\n.ends\n",
              "c.spice": "* tapped\n.subckt top a b m1\nR1 a m1 1k\nR2 m1 m2 1k\nR3 m2 b 1k\n.ends\n",
              "setup.tcl": "property default\n"}, lvs_outputs=True),
        Case("NG-RED-04", cap, ["Reduction schedule"],
             "A series-then-parallel network of 2x2 resistors; the merge messages of each pass.",
             [lvs("input/a.spice top", "input/b.spice top", "input/setup.tcl")],
             {"a.spice": "* 2x2\n.subckt top a b\nR1 a m 1k\nR2 m b 1k\nR3 a n 1k\nR4 n b 1k\n.ends\n",
              "b.spice": "* one\n.subckt top a b\nR1 a b 1k\n.ends\n", "setup.tcl": "property default\n"},
             lvs_outputs=True),
        Case("NG-RED-05", cap, ["Parallel combination"],
             "Open (no-connect) drains on parallel fingers in a non-top and a top cell, then with property "
             "parallel connected (Q-LVS-26); the merge counts.",
             [lvs("input/a.spice top", "input/b.spice top"), "reset",
              lvs("input/a.spice top", "input/b.spice top", "input/setup.tcl")],
             {"a.spice": "* open drains\n.subckt cell g s b\nM1 d1 g s b nmos W=1u L=0.15u\n"
                         "M2 d2 g s b nmos W=1u L=0.15u\n.ends\n.subckt top g s b\nX1 g s b cell\n"
                         "M1 e1 g s b nmos W=1u L=0.15u\nM2 e2 g s b nmos W=1u L=0.15u\n.ends\n",
              "b.spice": "* merged\n.subckt cell g s b\nM1 d1 g s b nmos W=1u L=0.15u M=2\n.ends\n"
                         ".subckt top g s b\nX1 g s b cell\nM1 e1 g s b nmos W=1u L=0.15u M=2\n.ends\n",
              "setup.tcl": "property parallel connected\n"}, lvs_outputs=True),
        Case("NG-RED-06", cap, ["Zero-valued device removal"],
             "A schematic R1 a b 0 against a layout with a and b merged; the removal message.",
             [lvs("input/a.spice top", "input/b.spice top")],
             {"a.spice": "* merged\n.subckt top a c\nR2 a c 1k\n.ends\n",
              "b.spice": "* zero\n.subckt top a c\nR1 a b 0\nR2 b c 1k\n.ends\n"}, lvs_outputs=True),
    ]


def prop_cases() -> list[Case]:
    cap = "lvs-property-matching"

    def pair(a: str, b: str, setup: str = "", json: bool = False) -> dict:
        files = {"a.spice": a, "b.spice": b}
        if setup:
            files["setup.tcl"] = setup
        return files

    def dev(w: str, extra: str = "") -> str:
        return f"* dev\n.subckt top d g s b\nM1 d g s b nmos W={w} L=0.15u{extra}\n.ends\n"

    run = lvs("input/a.spice top", "input/b.spice top", "input/setup.tcl")
    run_plain = lvs("input/a.spice top", "input/b.spice top")
    return [
        Case("NG-PROP-01", cap, ["Tolerance rules"], "W differing by 0.4 % and by 5 % with tolerance 0.01.",
             [run_plain, "reset", lvs("input/a.spice top", "input/c.spice top")],
             {"a.spice": dev("1u"), "b.spice": dev("1.004u"), "c.spice": dev("1.05u")}, lvs_outputs=True),
        Case("NG-PROP-02", cap, ["Tolerance rules"],
             "An integer nf mismatch; a string model compared exactly and with {model string 3}.",
             [run],
             pair("* a\n.subckt top a b\nX1 a b cdev nf=2 model=abcde\n.ends\n.subckt cdev p n\n.ends\n",
                  "* b\n.subckt top a b\nX1 a b cdev nf=3 model=ABCxx\n.ends\n.subckt cdev p n\n.ends\n",
                  "property {* cdev} add {nf integer} {model string 3}\n"), lvs_outputs=True),
        Case("NG-PROP-03", cap, ["Missing properties"],
             "M=1 against a missing M, M=2 against a missing M, and a property present in one netlist only.",
             [run_plain, "reset", lvs("input/c.spice top", "input/b.spice top")],
             {"a.spice": dev("1u", " M=1 AS=1p"), "b.spice": dev("1u"), "c.spice": dev("1u", " M=2")},
             lvs_outputs=True),
        Case("NG-PROP-04", cap, ["Value types and promotion"], "W given as 1u, 1e-6 and 1 (type promotion).",
             [run_plain, "reset", lvs("input/a.spice top", "input/c.spice top")],
             {"a.spice": dev("1u"), "b.spice": dev("1e-6"), "c.spice": dev("1")}, lvs_outputs=True),
        Case("NG-PROP-05", cap, ["Series/parallel network reconciliation"],
             "Fingers {W=1}x2 against {W=2} with {w add}{l critical}, and with property default.",
             [run, "reset", lvs("input/a.spice top", "input/b.spice top", "input/default.tcl")],
             {"a.spice": "* fingers\n.subckt top d g s b\nM1 d g s b nmos W=1u L=0.15u\nM2 d g s b nmos W=1u L=0.15u\n.ends\n",
              "b.spice": dev("2u"),
              "setup.tcl": "property {* nmos} parallel {W add} {L critical}\n",
              "default.tcl": "property default\n"}, lvs_outputs=True),
        Case("NG-PROP-06", cap, ["Pin-associated properties"],
             "as/ad associated to source/drain on a flipped device; the match result.",
             [run],
             pair("* a\n.subckt top d g s b\nM1 d g s b nmos W=1u L=0.15u AS=1p AD=2p\n.ends\n",
                  "* b\n.subckt top d g s b\nM1 s g d b nmos W=1u L=0.15u AS=2p AD=1p\n.ends\n",
                  "permute default\nproperty {* nmos} add {AS double} {AD double}\n"
                  "property {* nmos} associate {AS source} {AD drain}\n"), lvs_outputs=True),
        Case("NG-PROP-07", cap, ["Tolerance rules"], "Values 0 vs 0, 1 vs -1 and -1 vs -2 (Q-LVS-7).",
             [run, "reset", lvs("input/c.spice top", "input/d.spice top", "input/setup.tcl")],
             {"a.spice": "* a\n.subckt top a b\nX1 a b cdev v=0\nX2 b a cdev v=1\n.ends\n.subckt cdev p n\n.ends\n",
              "b.spice": "* b\n.subckt top a b\nX1 a b cdev v=0\nX2 b a cdev v=-1\n.ends\n.subckt cdev p n\n.ends\n",
              "c.spice": "* c\n.subckt top a b\nX1 a b cdev v=-1\n.ends\n.subckt cdev p n\n.ends\n",
              "d.spice": "* d\n.subckt top a b\nX1 a b cdev v=-2\n.ends\n.subckt cdev p n\n.ends\n",
              "setup.tcl": "property {* cdev} add {v double}\n"}, lvs_outputs=True),
        Case("NG-PROP-08", cap, ["Tolerance rules"], "An unresolved expression property.",
             [run],
             pair("* a\n.subckt top a b\nX1 a b cdev v='nosuch*2'\n.ends\n.subckt cdev p n\n.ends\n",
                  "* b\n.subckt top a b\nX1 a b cdev v=2\n.ends\n.subckt cdev p n\n.ends\n",
                  "property {* cdev} add {v double}\n"), lvs_outputs=True),
        Case("NG-PROP-09", cap, ["Strict and relaxed topology"],
             "property topology strict with S>1 and M>1 records; the result.",
             [run],
             pair("* a\n.subckt top a b\nX1 a b r1 w=1 l=2 M=2 S=2\n.ends\n.subckt r1 p n\n.ends\n",
                  "* b\n.subckt top a b\nX1 a b r1 w=1 l=2 M=2 S=2\n.ends\n.subckt r1 p n\n.ends\n",
                  "property topology strict\nproperty {* r1} add {w double} {l double}\n"
                  "property {* r1} series enable\n"), lvs_outputs=True),
        Case("NG-PROP-10", cap, ["Series/parallel network reconciliation"],
             "Parallel records where one lacks a double property that has a default (Q-LVS-18).",
             [run],
             pair("* a\n.subckt top a b\nX1 a b r1 w=1\nX2 a b r1\n.ends\n.subckt r1 p n w=1\n.ends\n",
                  "* b\n.subckt top a b\nX1 a b r1 w=2\n.ends\n.subckt r1 p n w=1\n.ends\n",
                  "property {* r1} add {w double}\nproperty {* r1} parallel {w add}\n"), lvs_outputs=True),
        Case("NG-PROP-11", "lvs-setup-file", ["property topology and derive"],
             "property x derive area w l; the property list and the match on area.",
             [run, "property {cap_mim 0}"],
             pair("* a\n.subckt top a b\nX1 a b cap_mim w=2 l=3\n.ends\n.subckt cap_mim p n\n.ends\n",
                  "* b\n.subckt top a b\nX1 a b cap_mim area=6\n.ends\n.subckt cap_mim p n\n.ends\n",
                  "property {* cap_mim} derive area w l\n"), lvs_outputs=True),
        # NG-PROP-12 (M9 R6, LVSFLOW): the (<flag>) values of OI-4 / R3-7 d.
        Case("NG-PROP-12", cap, ["When properties are checked"],
             "Two parallel nmos whose drains are no-connects in circuit 1 and tied together on an internal net "
             "in circuit 2: 'Parallelized instances disagree on pin connections' with both flags.",
             [run],
             pair("* a\n.subckt top g s b\nM1 n1 g s b nmos W=1u L=0.15u\nM2 n2 g s b nmos W=1u L=0.15u\n.ends\n",
                  "* b\n.subckt top g s b\nM1 x g s b nmos W=1u L=0.15u\nM2 x g s b nmos W=1u L=0.15u\n.ends\n",
                  "property {* nmos} parallel {W add}\n"), lvs_outputs=True),
    ]


# --- NG-HIER, NG-PIN: lvs-hierarchy ---------------------------------------------------------------------

def hier_cases() -> list[Case]:
    cap = "lvs-hierarchy"
    three = INV + ".subckt mid A Y VDD VSS\nX1 A Y VDD VSS inv\n.ends\n.subckt top A Y VDD VSS\nX1 A Y VDD VSS mid\n.ends\n"
    run = lvs("input/a.spice top", "input/b.spice top")
    pair_cell = INV + ".subckt pair A Y VDD VSS\nX1 A m VDD VSS inv\nX2 m Y VDD VSS inv\n.ends\n"
    nand_bad = NAND2.replace("M4 Y B VDD VDD", "M4 Y A VDD VDD")
    return [
        Case("NG-HIER-01", cap, ["Compare queue construction", "lvs per-pair flow"],
             "top -> mid -> inv in both netlists; the queue order and the per-pair blocks.",
             [run], {"a.spice": three, "b.spice": three}, lvs_outputs=True),
        Case("NG-HIER-02", cap, ["Preparing a cell pair"], "A layout-only wrapper cell filler_x; the flatten line.",
             [run],
             {"a.spice": INV + ".subckt filler_x A Y VDD VSS\nX1 A Y VDD VSS inv\n.ends\n"
                               ".subckt top A Y VDD VSS\nX1 A Y VDD VSS filler_x\n.ends\n",
              "b.spice": INV + ".subckt top A Y VDD VSS\nX1 A Y VDD VSS inv\n.ends\n"}, lvs_outputs=True),
        Case("NG-HIER-03", cap, ["Pre-match flattening"],
             "A layout top with two pair cells (two inverters each) against a schematic top with four inverters.",
             [run],
             {"a.spice": pair_cell + ".subckt top A Y VDD VSS\nX1 A m VDD VSS pair\nX2 m Y VDD VSS pair\n.ends\n",
              "b.spice": INV + ".subckt top A Y VDD VSS\nX1 A m1 VDD VSS inv\nX2 m1 m VDD VSS inv\n"
                               "X3 m m2 VDD VSS inv\nX4 m2 Y VDD VSS inv\n.ends\n"}, lvs_outputs=True),
        Case("NG-HIER-04", cap, ["lvs per-pair flow", "Black boxes and flattening prohibitions"],
             "A mismatched nand2 subcell, then the same with -noflatten={nand2}; the flatten lines and the final "
             "result lists.",
             [run, "reset", lvs("input/a.spice top", "input/b.spice top", "", "-noflatten={nand2}")],
             {"a.spice": nand_bad + ".subckt top A B Y VDD VSS\nX1 A B Y VDD VSS nand2\n.ends\n",
              "b.spice": NAND2 + ".subckt top A B Y VDD VSS\nX1 A B Y VDD VSS nand2\n.ends\n"},
             lvs_outputs=True),
        Case("NG-HIER-05", cap, ["Compare queue construction"],
             "equate classes for a prefixed layout cell (XY_inv against inv); the queue and the result.",
             [lvs("input/a.spice top", "input/b.spice top", "input/setup.tcl")],
             {"a.spice": INV.replace("inv", "XY_inv") + ".subckt top A Y VDD VSS\nX1 A Y VDD VSS XY_inv\n.ends\n",
              "b.spice": INV + ".subckt top A Y VDD VSS\nX1 A Y VDD VSS inv\n.ends\n",
              "setup.tcl": "equate classes \"-circuit1 XY_inv\" \"-circuit2 inv\"\n"}, lvs_outputs=True),
        Case("NG-HIER-06", cap, ["Black boxes and flattening prohibitions"],
             "-blackbox with an empty adc subckt in both netlists, then empty on one side only; messages and the "
             "pin table.",
             [lvs("input/a.spice top", "input/b.spice top", "", "-blackbox"), "reset",
              lvs("input/a.spice top", "input/c.spice top", "", "-blackbox")],
             {"a.spice": ".subckt adc in out\n.ends\n.subckt top a b\nX1 a b adc\n.ends\n",
              "b.spice": ".subckt adc in out\n.ends\n.subckt top a b\nX1 a b adc\n.ends\n",
              "c.spice": ".subckt adc in out\nR1 in out 1k\n.ends\n.subckt top a b\nX1 a b adc\n.ends\n"},
             lvs_outputs=True),
        Case("NG-HIER-07", cap, ["Duplicate and shorted pins"],
             "Duplicate pins with one name and shorted ports Y1 and Y2; console messages and the matching.",
             [run],
             {"a.spice": ".subckt buf A Y1 Y2\nR1 A Y1 1k\nR2 Y1 Y2 0\n.ends\n.subckt top a y\nX1 a y y buf\n.ends\n",
              "b.spice": ".subckt buf A Y1 Y2\nR1 A Y1 1k\n.ends\n.subckt top a y\nX1 a y y buf\n.ends\n"},
             lvs_outputs=True),
        Case("NG-HIER-08", cap, ["Flattening semantics"],
             "Flattened net names /x1/n1 visible in a mismatch report.",
             [run],
             {"a.spice": ".subckt sub a b\nR1 a n1 1k\nR2 n1 b 1k\n.ends\n.subckt top a b\nX1 a b sub\n.ends\n",
              "b.spice": ".subckt top a b\nR1 a n1 1k\nR2 n1 b 2k\nR3 n1 b 1k\n.ends\n"}, lvs_outputs=True),
        Case("NG-HIER-09", cap, ["Preparing a cell pair"], "A global VDD in subcells, ports elsewhere; conversion and match.",
             [run],
             {"a.spice": ".global VDD\n.subckt inv A Y\nM1 Y A VDD VDD pmos W=2u L=0.15u\n.ends\n"
                         ".subckt top A Y VDD\nX1 A Y inv\n.ends\n",
              "b.spice": ".subckt inv A Y VDD\nM1 Y A VDD VDD pmos W=2u L=0.15u\n.ends\n"
                         ".subckt top A Y VDD\nX1 A Y VDD inv\n.ends\n"}, lvs_outputs=True),
        # NG-HIER-10..13 (M9 R6, LVSFLOW): behaviours the spec team could not establish from netgen's text.
        Case("NG-HIER-10", cap, ["Black boxes and flattening prohibitions"],
             "-noflatten={nand.*} with a mismatched nand2 subcell: whether the list takes a pattern (capture "
             "run 46467964752: lvs fails with 'No such cell or bad file number!' and writes no comp.out).",
             [lvs("input/a.spice top", "input/b.spice top", "", "-noflatten={nand.*}")],
             {"a.spice": nand_bad + ".subckt top A B Y VDD VSS\nX1 A B Y VDD VSS nand2\n.ends\n",
              "b.spice": NAND2 + ".subckt top A B Y VDD VSS\nX1 A B Y VDD VSS nand2\n.ends\n"}),
        Case("NG-HIER-11", cap, ["Black boxes and flattening prohibitions"],
             "-noflatten=<file> naming nand2 after a # comment line: the file form of the no-flatten list.",
             [lvs("input/a.spice top", "input/b.spice top", "", "-noflatten=input/noflat.txt")],
             {"a.spice": nand_bad + ".subckt top A B Y VDD VSS\nX1 A B Y VDD VSS nand2\n.ends\n",
              "b.spice": NAND2 + ".subckt top A B Y VDD VSS\nX1 A B Y VDD VSS nand2\n.ends\n",
              "noflat.txt": "# cells kept whole\nnand2\n"}, lvs_outputs=True),
        Case("NG-HIER-12", cap, ["Black boxes and flattening prohibitions"],
             "-noflatten={and2} with a mismatched nand2 subcell: whether the pattern is anchored.",
             [lvs("input/a.spice top", "input/b.spice top", "", "-noflatten={and2}")],
             {"a.spice": nand_bad + ".subckt top A B Y VDD VSS\nX1 A B Y VDD VSS nand2\n.ends\n",
              "b.spice": NAND2 + ".subckt top A B Y VDD VSS\nX1 A B Y VDD VSS nand2\n.ends\n"},
             lvs_outputs=True),
        Case("NG-HIER-13", cap, ["Flattening semantics"],
             "A layout-only cell sub with parameter w=1 holding X1 a b cdev v='w*2', called with w=3, against "
             "a flat cdev v=6: whether flattening evaluates the expression with the instance's parameters.",
             [lvs("input/a.spice top", "input/b.spice top", "input/setup.tcl")],
             {"a.spice": ".subckt cdev p n\n.ends\n.subckt sub a b w=1\nX1 a b cdev v='w*2'\n.ends\n"
                         ".subckt top a b\nX1 a b sub w=3\n.ends\n",
              "b.spice": ".subckt cdev p n\n.ends\n.subckt top a b\nX1 a b cdev v=6\n.ends\n",
              "setup.tcl": "property {* cdev} add {v double}\n"}, lvs_outputs=True),
    ]


def pin_cases() -> list[Case]:
    cap = "lvs-hierarchy"
    run = lvs("input/a.spice top", "input/b.spice top")
    return [
        Case("NG-PIN-01", cap, ["Pin matching"], "Port order Y A VDD VSS against A Y VSS VDD; the pin table.",
             [run],
             {"a.spice": INV + ".subckt top Y A VDD VSS\nX1 A Y VDD VSS inv\n.ends\n",
              "b.spice": INV + ".subckt top A Y VSS VDD\nX1 A Y VDD VSS inv\n.ends\n"}, lvs_outputs=True),
        Case("NG-PIN-02", cap, ["Pin matching", "Final result"],
             "A connected EN in the schematic top missing in the layout; the pin table and the top-level line.",
             [run],
             {"a.spice": ".subckt top A Y\nR1 A Y 1k\nR2 A Y 2k\n.ends\n",
              "b.spice": ".subckt top A Y EN\nR1 A Y 1k\nR2 A EN 2k\n.ends\n"}, lvs_outputs=True),
        Case("NG-PIN-03", cap, ["Pin matching"],
             "A subcell pin missing in the layout (proxy pin); the altered line and the parent result.",
             [run],
             {"a.spice": ".subckt sub A Y\nR1 A Y 1k\n.ends\n.subckt top a y b\nX1 a y sub\n.ends\n",
              "b.spice": ".subckt sub A Y B\nR1 A Y 1k\n.ends\n.subckt top a y b\nX1 a y b sub\n.ends\n"},
             lvs_outputs=True),
        Case("NG-PIN-04", cap, ["Pin matching"], "Pins named VDD! and \\A  against A; the pin table.",
             [lvs("input/a.v top", "input/b.spice top")],
             {"a.v": "module top (\\A , VDD);\n  input \\A ;\n  input VDD;\nendmodule\n",
              "b.spice": ".subckt top A VDD!\n.ends\n"}, lvs_outputs=True),
        Case("NG-PIN-05", cap, ["Pin matching"],
             "A port net class with unequal port counts; the port connection errors block.",
             [run],
             {"a.spice": ".subckt sub A B Y\nR1 A Y 1k\nR2 B Y 1k\n.ends\n.subckt top a y\nX1 a a y sub\n.ends\n",
              "b.spice": ".subckt sub A B Y\nR1 A Y 1k\nR2 B Y 1k\n.ends\n.subckt top a b y\nX1 a b y sub\n.ends\n"},
             lvs_outputs=True),
        Case("NG-PIN-06", cap, ["Pin matching"],
             "A non-placeholder cell with array pin a[0] against a (Q-LVS-24); the pin table.",
             [run],
             {"a.spice": ".subckt sub a[0] y\nR1 a[0] y 1k\n.ends\n.subckt top a y\nX1 a y sub\n.ends\n",
              "b.spice": ".subckt sub a y\nR1 a y 1k\n.ends\n.subckt top a y\nX1 a y sub\n.ends\n"},
             lvs_outputs=True),
        # NG-PIN-07..09 (M9 R6, LVSFLOW): forced pairing by name and proxy<name> ports.
        Case("NG-PIN-07", cap, ["Pin matching", "Black boxes and flattening prohibitions"],
             "A mismatched subcell sub kept whole by -noflatten={sub}, its ports in another order in each "
             "netlist: forced pin matching pairs them by name.",
             [lvs("input/a.spice top", "input/b.spice top", "", "-noflatten={sub}")],
             {"a.spice": ".subckt sub A B Y\nR1 A Y 1k\nR2 B Y 2k\n.ends\n.subckt top a b y\nX1 a b y sub\n.ends\n",
              "b.spice": ".subckt sub Y B A\nR1 A Y 1k\nR2 B Y 2k\nR3 A B 3k\n.ends\n"
                         ".subckt top a b y\nX1 y b a sub\n.ends\n"}, lvs_outputs=True),
        Case("NG-PIN-08", cap, ["Pin matching"],
             "Subcell sub with a connected port C in the layout only (an internal net in the schematic): the "
             "proxyC port added to circuit 2 and the parent result.",
             [lvs("input/a.spice top", "input/b.spice top")],
             {"a.spice": ".subckt sub A Y C\nR1 A Y 1k\nR2 Y C 1k\n.ends\n.subckt top a y c\nX1 a y c sub\n.ends\n",
              "b.spice": ".subckt sub A Y\nR1 A Y 1k\nR2 Y n 1k\n.ends\n.subckt top a y c\nX1 a y sub\n.ends\n"},
             lvs_outputs=True),
        Case("NG-PIN-09", cap, ["Pin matching"],
             "Subcell sub with a connected port C in the schematic only (an internal net in the layout): the "
             "port appended and the proxyC port added to circuit 1 and its instances.",
             [lvs("input/a.spice top", "input/b.spice top")],
             {"a.spice": ".subckt sub A Y\nR1 A Y 1k\nR2 Y n 1k\n.ends\n.subckt top a y c\nX1 a y sub\n.ends\n",
              "b.spice": ".subckt sub A Y C\nR1 A Y 1k\nR2 Y C 1k\n.ends\n.subckt top a y c\nX1 a y c sub\n.ends\n"},
             lvs_outputs=True),
    ]


# --- NG-REP: lvs-reports --------------------------------------------------------------------------------

def rep_cases() -> list[Case]:
    cap = "lvs-reports"
    prop = "* dev\n.subckt top d g s b\nM1 d g s b nmos W={w} L=0.15u\n.ends\n"
    return [
        Case("NG-REP-01", cap, ["JSON file", "Structured list result"],
             "The NG-ALG-01 inputs with -json and log comp.out, then log comp; the JSON bytes and file name.",
             [lvs("input/a.spice inv", "input/b.spice inv", "", "-json"), "reset",
              "lvs {input/a.spice inv} {input/b.spice inv} {} comp -json", "lvs {input/a.spice inv} {input/b.spice inv} {} comp.out -list"],
             {"a.spice": INV, "b.spice": INV}, lvs_outputs=True, json=True, extra_outputs=["comp.json"]),
        Case("NG-REP-02", cap, ["JSON file"], "The NG-ALG-02 inputs with -json; badnets and badelements in JSON.",
             [lvs("input/a.spice inv", "input/b.spice inv", "", "-json")],
             {"a.spice": INV_EXTRA_NMOS, "b.spice": INV}, lvs_outputs=True, json=True),
        Case("NG-REP-03", cap, ["JSON file"], "The NG-PROP-01 inputs with -json; properties in JSON.",
             [lvs("input/a.spice top", "input/b.spice top", "", "-json")],
             {"a.spice": prop.format(w="1u"), "b.spice": prop.format(w="1.05u")}, lvs_outputs=True, json=True),
        # Only `%%` reaches netgen's report: it writes names through printf (Q-LVS-12), so `%x` printed an
        # address that changed between captures (runs 46054592794, 46056909523). Hefesto writes `%%` as it is.
        Case("NG-REP-04", cap, ["Two-column layout", "JSON file"],
             "Net names containing %% and \" (Q-LVS-12, Q-LVS-13); comp.out and JSON validity.",
             [lvs("input/a.spice top", "input/b.spice top", "", "-json")],
             {"a.spice": ".subckt top a%%d b\"q\nR1 a%%d b\"q 1k\nR2 a%%d n%%s 1k\n.ends\n",
              "b.spice": ".subckt top a%%d b\"q\nR1 a%%d b\"q 1k\n.ends\n"}, lvs_outputs=True, json=True),
        Case("NG-REP-05", cap, ["Log and console routing"],
             "log file x.log; log start; log put hello; log echo off; log end; and the error cases; the file "
             "contents and messages.",
             ["log file x.log", "log start", "log put hello", "log echo off", "log put quiet", "log end",
              "log put after", "log bogus", "log file"],
             {}),
    ]


# --- NG-PDK, NG-CMD ---------------------------------------------------------------------------------------

PDK_SETUPS = {
    # case id -> (data set, path in the pinned version, staged name)
    "NG-PDK-01": ("sky130-xschem", "sky130A/libs.tech/netgen/sky130A_setup.tcl", "sky130A_setup.tcl"),
    "NG-PDK-02": ("gf180mcu-netgen", "gf180mcuD/libs.tech/netgen/gf180mcuD_setup.tcl", "gf180mcuD_setup.tcl"),
    "NG-PDK-03": ("ihp-netgen", "ihp-sg13g2/libs.tech/netgen/ihp-sg13g2_setup.tcl", "ihp-sg13g2_setup.tcl"),
}

# The data sets goldenlib/external.py PDK_SETS lists; a case on another set is capture-blocked.
EXTERNAL_SETS = ("sky130-xschem", "gf180mcu-netgen", "ihp-netgen")


def pdk_cases() -> list[Case]:
    cap = "lvs-hierarchy"
    sky_layout = (
        "* inv, hand-written in the shape of an ext2spice lvs netlist\n.subckt inv A Y VPWR VGND VPB VNB\n"
        "X0 Y A VGND VNB sky130_fd_pr__nfet_01v8 ad=0.169 pd=1.82 as=0.169 ps=1.82 w=0.65 l=0.15\n"
        "X1 Y A VPWR VPB sky130_fd_pr__pfet_01v8_hvt ad=0.26 pd=2.52 as=0.26 ps=2.52 w=1 l=0.15\n.ends\n")
    sky_schem = (
        "* inv schematic netlist\n.subckt inv A Y VPWR VGND VPB VNB\n"
        "XM1 Y A VGND VNB sky130_fd_pr__nfet_01v8 L=0.15 W=0.65 nf=1 mult=1 m=1\n"
        "XM2 Y A VPWR VPB sky130_fd_pr__pfet_01v8_hvt L=0.15 W=1 nf=1 mult=1 m=1\n.ends\n")
    gf_block = (
        "* standard-cell block with fill and decap\n.subckt inv A ZN VDD VSS VNW VPW\n"
        "XM1 ZN A VSS VPW nfet_03v3 L=0.28u W=0.82u\nXM2 ZN A VDD VNW pfet_03v3 L=0.28u W=1.22u\n.ends\n"
        ".subckt fill_2 VDD VSS VNW VPW\n.ends\n.subckt decap A VDD VSS VNW VPW\n"
        "XC1 VDD VSS cap_nmos_03v3 c_width=2u c_length=2u\n.ends\n"
        ".subckt block A ZN VDD VSS\nX1 A m VDD VSS VDD VSS inv\nX2 m ZN VDD VSS VDD VSS inv\n"
        "X3 VDD VSS VDD VSS fill_2\nX4 VDD VSS VDD VSS fill_2\n.ends\n")
    gf_schem = (
        "* block schematic\n.subckt inv A ZN VDD VSS VNW VPW\n"
        "XM1 ZN A VSS VPW nfet_03v3 L=0.28u W=0.82u\nXM2 ZN A VDD VNW pfet_03v3 L=0.28u W=1.22u\n.ends\n"
        ".subckt block A ZN VDD VSS\nX1 A m VDD VSS VDD VSS inv\nX2 m ZN VDD VSS VDD VSS inv\n.ends\n")
    ihp_layout = (
        "* resistor and capacitor segments\n.subckt rc a b c\nXR1 a m rppd w=0.5e-6 l=1e-6\nXR2 m b rppd w=0.5e-6 l=1e-6\n"
        "XC1 b c cap_cmim w=2e-6 l=2e-6\nXC2 b c cap_cmim w=2e-6 l=2e-6\n.ends\n")
    ihp_schem = (
        "* resistor and capacitor\n.subckt rc a b c\nXR1 a b rppd w=0.5e-6 l=2e-6\nXC1 b c cap_cmim w=2e-6 l=2e-6 m=2\n.ends\n")
    cases = []
    inputs = {
        "NG-PDK-01": ("inv", sky_layout, sky_schem, "sky130A Magic-style inv netlist against the schematic netlist."),
        "NG-PDK-02": ("block", gf_block, gf_schem, "gf180mcuD standard-cell block with fill and decap cells."),
        "NG-PDK-03": ("rc", ihp_layout, ihp_schem, "IHP sg13g2 resistor and capacitor segments in series and parallel."),
    }
    reqs = {
        "NG-PDK-01": ["Compare queue construction", "lvs per-pair flow", "Final result"],
        "NG-PDK-02": ["Compare queue construction", "Black boxes and flattening prohibitions"],
        "NG-PDK-03": ["lvs per-pair flow", "Final result"],
    }
    for case_id, (data_set, path, staged) in PDK_SETUPS.items():
        cell, layout, schem, what = inputs[case_id]
        blocked = "" if data_set in EXTERNAL_SETS else (
            f"tools/golden/goldenlib/external.py PDK_SETS lacks the {data_set} data set (open item for GOLDEN)")
        cases.append(Case(
            case_id, cap, reqs[case_id],
            f"{what} Setup file {staged}, unmodified from the pinned PDK data set {data_set} (Q-LVS-31); "
            "full comp.out and JSON.",
            [lvs(f"input/layout.spice {cell}", f"input/schem.spice {cell}", f"input/{staged}", "-json")],
            {"layout.spice": layout, "schem.spice": schem}, lvs_outputs=True, json=True,
            provenance=["hefesto", f"pdk:{data_set}:{path}"],
            external=[] if blocked else [{"source": "pdk", "set": data_set, "path": path, "to": staged}],
            capture_blocked=blocked))
    return cases


INV1 = "sky130_fd_sc_hd__inv_1"
# M9 R9 (LVSCMD): NG-CMD-01's schematic netlist of the sky130 inverter cell, Hefesto-authored from the
# cell's function (one nfet_01v8 and one pfet_01v8_hvt; the widths of the cell's layout).
INV1_SCHEMATIC = (f"* {INV1} schematic netlist (Hefesto-authored)\n.subckt {INV1} A Y VPWR VPB VGND VNB\n"
                  "XM1 Y A VGND VNB sky130_fd_pr__nfet_01v8 L=0.15 W=0.65 nf=1\n"
                  "XM2 Y A VPWR VPB sky130_fd_pr__pfet_01v8_hvt L=0.15 W=1 nf=1\n.ends\n")
# The capture image runs Magic first: it extracts the cell and writes its ext2spice lvs netlist
# (inv_ext.spice; Magic's console goes to magic.log), then netgen runs input/run.tcl, so the case's
# console streams are netgen's alone.
INV1_EXTRACT = (f"# NG-CMD-01: extract {INV1} for LVS (Magic, in /work).\nload /work/input/{INV1}.mag\n"
                "extract do local\nextract all\next2spice lvs\next2spice -o inv_ext.spice\nquit -noprompt\n")
INV1_DRIVER = ("#!/bin/sh\n# NG-CMD-01 capture driver, generated by tools/golden/authoring/lvs_cases.py (M9 R9).\n"
               "# 1. Magic: inv_ext.spice, the ext2spice lvs netlist of the cell. 2. netgen: input/run.tcl.\n"
               "cd /work || exit 3\n"
               "magic -dnull -noconsole -T /work/input/sky130A.tech /work/input/extract.tcl > magic.log 2>&1 "
               "|| exit 3\n"
               "exec netgen -batch source input/run.tcl\n")
# Hefesto's side: lvs -layout extracts and netlists the same cell in process (Q-LVS-32).
INV1_REPLAY = ("# NG-CMD-01 Hefesto replay (lvs-command \"Layout netlist from extraction\"), generated by\n"
               "# tools/golden/authoring/lvs_cases.py (M9 R9).\n"
               "tech load input/sky130A.tech -noprompt\naddpath input\n"
               f"load {INV1}\nextract path .\n"
               f"set code [catch {{lvs -layout {INV1} {{input/inv.spice {INV1}}} input/sky130A_setup.tcl comp.out}} "
               "result]\nputs \"(1) code $code: $result\"\nexit 0\n")
INV1_TECH = ("sky130A.tech", "sky130A-cifout.tech", "sky130A-cifin.tech", "sky130A-drc.tech",
             "sky130A-extract.tech")


def cmd_cases() -> list[Case]:
    external = [{"source": "pdk", "path": f"sky130A/libs.tech/magic/{name}", "to": name} for name in INV1_TECH]
    external.append({"source": "pdk", "path": f"sky130A/libs.ref/sky130_fd_sc_hd/mag/{INV1}.mag",
                     "to": f"{INV1}.mag"})
    external.append({"source": "pdk", "set": "sky130-xschem", "path": "sky130A/libs.tech/netgen/sky130A_setup.tcl",
                     "to": "sky130A_setup.tcl"})
    return [
        Case("NG-CMD-01", "lvs-command", ["Layout netlist from extraction"],
             f"lvs -layout {INV1} against netgen comparing Magic's ext2spice lvs netlist of the same sky130 "
             "layout (inv_ext.spice, written by the capture image before netgen runs) with a schematic netlist, "
             "setup sky130A_setup.tcl; the result and the canonical comp.out are equal.",
             [lvs(f"inv_ext.spice {INV1}", f"input/inv.spice {INV1}", "input/sky130A_setup.tcl")],
             {"inv.spice": INV1_SCHEMATIC, "extract.tcl": INV1_EXTRACT, "run.sh": INV1_DRIVER,
              "replay.tcl": INV1_REPLAY},
             lvs_outputs=True,
             provenance=["hefesto", "pdk:sky130-xschem:sky130A/libs.tech/netgen/sky130A_setup.tcl"],
             external=external, reference_argv=["sh", "/work/input/run.sh"], hefesto_script="replay.tcl"),
    ]


# --- M9 R8 (LVSCORE): capture cases for decision-table rows that need netgen's observable result -----------
# Written from the specs only (Q-LVS-30) for the round-7 proposals P7-1..P7-12 of docs/decisions/
# m9-decision-table.md, R6-28 and the round-4/6 items "not established". Each case runs lvs at most once.

R8_TOP_R = "* single\n.subckt top a b\nR1 a b 1k\n.ends\n"


def _r8_top(*cards: str) -> str:
    return "* network\n.subckt top a b\n" + "".join(c + "\n" for c in cards) + ".ends\n"


def _r8_pinlist_case(cid: str, lists: str, blk2: str, top2: str, what: str) -> Case:
    """P7-4 (R6-7): the pin-list form of equate classes on two non-empty cells with distinct pin names."""
    return Case(cid, "lvs-setup-file", ["equate classes"],
                f"equate classes \"-circuit1 blk\" ... \"-circuit2 blk2\" ... with {what} on two non-empty cells "
                "blk (p q) and blk2 (x y); the pin table of the pair and ports of both cells after the run "
                "(decision table R6-7, P7-4).",
                [lvs("input/a.spice top", "input/b.spice top", "input/setup.tcl"),
                 "ports \"-circuit1 blk\"", "ports \"-circuit2 blk2\""],
                {"a.spice": "* a\n.subckt blk p q\nM1 p q p p nmos W=1u L=0.15u\n.ends\n"
                            ".subckt top a y\nX1 a y blk\n.ends\n",
                 "b.spice": "* b\n" + blk2 + top2,
                 "setup.tcl": f"equate classes \"-circuit1 blk\" {lists}\n"}, lvs_outputs=True)


def r8_red_prop_cases() -> list[Case]:
    run = lvs("input/a.spice top", "input/b.spice top")
    run_setup = lvs("input/a.spice top", "input/b.spice top", "input/setup.tcl")
    nmos_assoc = ("permute default\nproperty {* nmos} add {AS double} {AD double}\n"
                  "property {* nmos} associate {AS source} {AD drain}\n")
    prop = "lvs-property-matching"
    return [
        Case("NG-PROP-13", prop, ["Series/parallel network reconciliation"],
             "R1 1k in series with the parallel pair 2k, 3k (series device first) against one 1k resistor: the "
             "circuit2 value netgen compares (decision table R6-3, P7-1).",
             [run], {"a.spice": R8_TOP_R,
                     "b.spice": _r8_top("R1 a n1 1k", "R2 n1 b 2k", "R3 n1 b 3k")}, lvs_outputs=True),
        Case("NG-PROP-14", prop, ["Series/parallel network reconciliation"],
             "The parallel pair 2k, 3k before the series device R3 1k, against one 1k resistor (R6-3, P7-1).",
             [run], {"a.spice": R8_TOP_R,
                     "b.spice": _r8_top("R1 a n1 2k", "R2 a n1 3k", "R3 n1 b 1k")}, lvs_outputs=True),
        Case("NG-PROP-15", prop, ["Series/parallel network reconciliation"],
             "Two parallel pairs in series (1k, 2k then 3k, 6k) against one 1k resistor (R6-3, P7-1).",
             [run], {"a.spice": R8_TOP_R,
                     "b.spice": _r8_top("R1 a n1 1k", "R2 a n1 2k", "R3 n1 b 3k", "R4 n1 b 6k")},
             lvs_outputs=True),
        Case("NG-RED-07", "lvs-device-reduction", ["Reduction schedule"],
             "NG-RED-04's 2x2 network with one branch 1k, 2k against one 1k resistor and property default: the "
             "failing check and its network dump (decision table R6-5, P7-2).",
             [run_setup], {"a.spice": _r8_top("R1 a m 1k", "R2 m b 1k", "R3 a n 1k", "R4 n b 2k"),
                           "b.spice": R8_TOP_R, "setup.tcl": "property default\n"}, lvs_outputs=True),
        Case("NG-PROP-16", prop, ["Pin-associated properties"],
             "NG-PROP-06's setup with only AS differing and no flip: whether detail lines appear (R6-4, P7-3).",
             [run_setup],
             {"a.spice": "* a\n.subckt top d g s b\nM1 d g s b nmos W=1u L=0.15u AS=1p AD=2p\n.ends\n",
              "b.spice": "* b\n.subckt top d g s b\nM1 d g s b nmos W=1u L=0.15u AS=3p AD=2p\n.ends\n",
              "setup.tcl": nmos_assoc}, lvs_outputs=True),
        Case("NG-PROP-17", prop, ["Pin-associated properties"],
             "NG-PROP-06's flipped device with the AS/AD values swapped and no associate: whether detail lines "
             "appear (R6-4, P7-3).",
             [run_setup],
             {"a.spice": "* a\n.subckt top d g s b\nM1 d g s b nmos W=1u L=0.15u AS=1p AD=2p\n.ends\n",
              "b.spice": "* b\n.subckt top d g s b\nM1 s g d b nmos W=1u L=0.15u AS=2p AD=1p\n.ends\n",
              "setup.tcl": "permute default\nproperty {* nmos} add {AS double} {AD double}\n"},
             lvs_outputs=True),
        Case("NG-PROP-18", prop, ["When properties are checked"],
             "NG-PROP-12 with the circuits swapped (tied drains in circuit 1, no-connect drains in circuit 2): the "
             "(<flag>) value printed for each circuit (R3-7 d, OI-4).",
             [run_setup],
             {"a.spice": "* a\n.subckt top g s b\nM1 x g s b nmos W=1u L=0.15u\nM2 x g s b nmos W=1u L=0.15u\n.ends\n",
              "b.spice": "* b\n.subckt top g s b\nM1 n1 g s b nmos W=1u L=0.15u\nM2 n2 g s b nmos W=1u L=0.15u\n.ends\n",
              "setup.tcl": "property {* nmos} parallel {W add}\n"}, lvs_outputs=True),
    ]


def r8_setup_cases() -> list[Case]:
    cap = "lvs-setup-file"
    run_setup = lvs("input/a.spice top", "input/b.spice top", "input/setup.tcl")
    par = {"a.spice": _r8_top("R1 a b 1k", "R2 a b 3k"), "b.spice": R8_TOP_R}
    same = (".subckt blk2 x y\nM1 x y x x nmos W=1u L=0.15u\n.ends\n", ".subckt top a y\nX1 a y blk2\n.ends\n")
    swap = (".subckt blk2 x y\nM1 y x y y nmos W=1u L=0.15u\n.ends\n", ".subckt top a y\nX1 y a blk2\n.ends\n")
    return [
        _r8_pinlist_case("NG-SET-14", "{p q} \"-circuit2 blk2\" {x y}", *same, "one-entry lists in the same order"),
        _r8_pinlist_case("NG-SET-15", "{p q} \"-circuit2 blk2\" {y x}", *swap, "one-entry lists in swapped order"),
        _r8_pinlist_case("NG-SET-16", "{{p 2} {q 1}} \"-circuit2 blk2\" {{x 2} {y 1}}", *same,
                         "two-entry {name index} lists"),
        Case("NG-SET-17", cap, ["property series and parallel controls"],
             "property {* r} parallel {value add} then {value par} on 1k parallel 3k against one 1k resistor: the "
             "compared value (4000 or 750) (P7-5).",
             [run_setup], {**par, "setup.tcl": "property {* r} parallel {value add}\n"
                                               "property {* r} parallel {value par}\n"}, lvs_outputs=True),
        Case("NG-SET-18", cap, ["property series and parallel controls"],
             "The reverse order of NG-SET-17: {value par} then {value add} (P7-5).",
             [run_setup], {**par, "setup.tcl": "property {* r} parallel {value par}\n"
                                               "property {* r} parallel {value add}\n"}, lvs_outputs=True),
        Case("NG-SET-19", cap, ["permute command"],
             "permute default with a resistor-class cell rmod defined as a subcircuit with pins end_a and x (no "
             "end_b): the messages and whether its swapped instances match (P7-6).",
             [run_setup],
             {"a.spice": "* a\n.subckt rmod end_a x\nR1 end_a x 1k\n.ends\n.subckt top a b\nX1 a b rmod\n.ends\n",
              "b.spice": "* b\n.subckt rmod end_a x\nR1 end_a x 1k\n.ends\n.subckt top a b\nX1 b a rmod\n.ends\n",
              "setup.tcl": "model \"-circuit1 rmod\" resistor\nmodel \"-circuit2 rmod\" resistor\npermute default\n"},
             lvs_outputs=True),
    ]


def r8_alg_read_cases() -> list[Case]:
    bin_name = "ééx"
    return [
        Case("NG-ALG-08", "lvs-comparison-algorithm", ["Forced equivalences"],
             "equate nodes and equate elements lines (four-name and two-name forms) in a setup file: stdout, "
             "stderr and the Error <file>:<line> lines (P7-7).",
             [lvs("input/a.spice top", "input/b.spice top", "input/setup.tcl")],
             {"a.spice": "* a\n.subckt top a b\nR1 a b 1k\n.ends\n",
              "b.spice": "* b\n.subckt top a b\nR1 a b 1k\n.ends\n",
              "setup.tcl": inline_setup("equate nodes {top 0} a {top 1} a", "equate nodes a a",
                                        "equate elements {top 0} R1 {top 1} R1", "equate elements R1 R1",
                                        "puts done")}, lvs_outputs=True),
        Case("NG-NAME-04", "lvs-netlist-input", ["SPICE lexical structure"],
             "An unknown card whose first token is mostly non-ASCII bytes, then a net name of the same bytes in "
             "another file: whether 'appears to be binary' appears and where reading stops (decision table R6-1, "
             "P7-8).",
             ["readnet spice input/card.spice", "contents {top 0}", "readnet spice input/net.spice",
              "contents {top 1}"],
             {"card.spice": f"* unknown card\n.subckt top a b\nR1 a b 1k\n{bin_name} a b\nR2 a b 2k\n.ends\n",
              "net.spice": f"* net name\n.subckt top a b\nR1 a {bin_name} 1k\nR2 {bin_name} b 2k\n.ends\n"}),
        Case("NG-READ-14", "lvs-netlist-input", ["SPICE lexical structure"],
             "X1 a b sub p=x\"1 + 2\" and a single quote after a letter with a partner (q=y'1 + 2'): the parameter "
             "token, through string properties compared against plain values (P7-9).",
             [lvs("input/a.spice top", "input/b.spice top", "input/setup.tcl")],
             {"a.spice": "* a\n.subckt sub p n\n.ends\n.subckt sub2 p n\n.ends\n.subckt top a b\n"
                         "X1 a b sub p=x\"1 + 2\"\nX2 b a sub2 q=y'1 + 2'\n.ends\n",
              "b.spice": "* b\n.subckt sub p n\n.ends\n.subckt sub2 p n\n.ends\n.subckt top a b\n"
                         "X1 a b sub p=z\nX2 b a sub2 q=z\n.ends\n",
              "setup.tcl": "property {* sub} add {p string}\nproperty {* sub2} add {q string}\n"},
             lvs_outputs=True),
    ]


def r8_hier_rep_cases() -> list[Case]:
    cap = "lvs-hierarchy"
    p10 = {"a.spice": "* a\n.subckt top a b\nX1 a b r1 w=1\nX2 a b r1\n.ends\n.subckt r1 p n w=1\n.ends\n",
           "b.spice": "* b\n.subckt top a b\nX1 a b r1 w=2\n.ends\n.subckt r1 p n w=1\n.ends\n",
           "setup.tcl": "property {* r1} add {w double}\nproperty {* r1} parallel {w add}\n"}
    buf = ".subckt buf A Y2 Y1\nR1 A Y1 1k\n{zero}.ends\n.subckt top a y\nX1 a y y buf\n.ends\n"
    return [
        Case("NG-HIER-14", cap, ["Final result"],
             "NG-PROP-10 with the two files swapped: the file named by 'Verify:  cell <c> has no elements' "
             "(P7-10).",
             [lvs("input/b.spice top", "input/a.spice top", "input/setup.tcl")], dict(p10), lvs_outputs=True),
        Case("NG-HIER-15", cap, ["Final result"],
             "NG-PROP-10 after readnet of a third file: the file named by 'Verify:  cell <c> has no elements' "
             "(P7-10).",
             ["readnet spice input/c.spice", lvs("input/a.spice top", "input/b.spice top", "input/setup.tcl")],
             {**p10, "c.spice": "* third\n.subckt other a b\nR1 a b 1k\n.ends\n"}, lvs_outputs=True),
        Case("NG-HIER-16", cap, ["lvs per-pair flow"],
             "A subcell pair sub where only circuit 2's sub has no devices: the summary and the Netlists line of "
             "the pair (P7-11).",
             [lvs("input/a.spice top", "input/b.spice top")],
             {"a.spice": "* a\n.subckt sub a b\nR1 a b 1k\nR2 a b 2k\n.ends\n"
                         ".subckt top a b\nX1 a b sub\nR1 a b 5k\n.ends\n",
              "b.spice": "* b\n.subckt sub a b\n.ends\n.subckt top a b\nX1 a b sub\nR1 a b 5k\n.ends\n"},
             lvs_outputs=True),
        Case("NG-HIER-17", cap, ["Duplicate and shorted pins"],
             "NG-HIER-07 with the ports in the order Y2 Y1: the order of the names in 'Pins ... are shorted' "
             "and the dropped port (P7-12).",
             [lvs("input/a.spice top", "input/b.spice top")],
             {"a.spice": buf.format(zero="R2 Y1 Y2 0\n"), "b.spice": buf.format(zero="")}, lvs_outputs=True),
        Case("NG-HIER-18", cap, ["Flattening semantics"],
             "The setup command flatten class on a cell whose device takes v='w*2' from the call's w=3 (default "
             "w=1), against a flat cdev v=6: whether the setup flatten re-evaluates the expression.",
             [lvs("input/a.spice top", "input/b.spice top", "input/setup.tcl")],
             {"a.spice": ".subckt cdev p n\n.ends\n.subckt sub a b w=1\nX1 a b cdev v='w*2'\n.ends\n"
                         ".subckt top a b\nX1 a b sub w=3\n.ends\n",
              "b.spice": ".subckt cdev p n\n.ends\n.subckt top a b\nX1 a b cdev v=6\n.ends\n",
              "setup.tcl": "property {* cdev} add {v double}\nflatten class \"-circuit1 sub\"\n"},
             lvs_outputs=True),
        Case("NG-PIN-10", cap, ["Pin matching", "Black boxes and flattening prohibitions"],
             "A mismatched subcell sub kept whole by -noflatten={sub} whose port B is named C in circuit 2: "
             "forced pin pairing by name when one name has no partner.",
             [lvs("input/a.spice top", "input/b.spice top", "", "-noflatten={sub}")],
             {"a.spice": ".subckt sub A B Y\nR1 A Y 1k\nR2 B Y 2k\n.ends\n.subckt top a b y\nX1 a b y sub\n.ends\n",
              "b.spice": ".subckt sub Y C A\nR1 A Y 1k\nR2 C Y 2k\nR3 A C 3k\n.ends\n"
                         ".subckt top a b y\nX1 y b a sub\n.ends\n"}, lvs_outputs=True),
        Case("NG-REP-06", "lvs-reports", ["JSON file"],
             "Two series-merged 1k resistors against one 2k resistor with -json: the M of the merged device in "
             "comp.json (decision table R6-28).",
             [lvs("input/a.spice top", "input/b.spice top", "", "-json")],
             {"a.spice": _r8_top("R1 a m 1k", "R2 m b 1k"), "b.spice": _r8_top("R1 a b 2k")},
             lvs_outputs=True, json=True),
        Case("NG-REP-08", "lvs-reports", ["JSON file"],
             "Two series-merged 1k resistors against one 3k resistor with -json: the M and the value of the "
             "merged device in the properties of comp.json (decision table R6-28; NG-REP-06 matched and lists "
             "no properties).",
             [lvs("input/a.spice top", "input/b.spice top", "", "-json")],
             {"a.spice": _r8_top("R1 a m 1k", "R2 m b 1k"), "b.spice": _r8_top("R1 a b 3k")},
             lvs_outputs=True, json=True),
        Case("NG-REP-07", "lvs-reports", ["Device mismatch report", "JSON file"],
             "NG-REP-04 without % in the names (a_d, b\"q, n_s): the pin table and the pins of the JSON file.",
             [lvs("input/a.spice top", "input/b.spice top", "", "-json")],
             {"a.spice": ".subckt top a_d b\"q\nR1 a_d b\"q 1k\nR2 a_d n_s 1k\n.ends\n",
              "b.spice": ".subckt top a_d b\"q\nR1 a_d b\"q 1k\n.ends\n"}, lvs_outputs=True, json=True),
    ]


def r8_cases() -> list[Case]:
    return r8_red_prop_cases() + r8_setup_cases() + r8_alg_read_cases() + r8_hier_rep_cases()


def r9_cases() -> list[Case]:
    """P8-4 (decision table R8-3): a series chain against a parallel pair and the NG-HIER-08 shape variants,
    written from the specs only (M9 R9, LVS implementation team)."""
    run = lvs("input/a.spice top", "input/b.spice top")
    prop = "lvs-property-matching"
    req = ["Series/parallel network reconciliation"]
    chain = _r8_top("R1 a m 1k", "R2 m b 1k")
    return [
        Case("NG-PROP-19", prop, req,
             "A series chain 1k + 1k (circuit 1) against a parallel pair 3k, 6k (circuit 2): the values netgen "
             "compares for each side (decision table R8-3, P8-4).",
             [run], {"a.spice": chain, "b.spice": _r8_top("R1 a b 3k", "R2 a b 6k")}, lvs_outputs=True),
        Case("NG-PROP-20", prop, req,
             "NG-PROP-19 with the circuits swapped: a parallel pair 3k, 6k (circuit 1) against a series chain "
             "1k + 1k (circuit 2) (R8-3, P8-4).",
             [run], {"a.spice": _r8_top("R1 a b 3k", "R2 a b 6k"), "b.spice": chain}, lvs_outputs=True),
        Case("NG-PROP-21", prop, req,
             "NG-HIER-08 without the hierarchy: the chain 1k + 1k against 1k in series with the parallel pair "
             "2k, 1k, both flat (R8-3, P8-4).",
             [run], {"a.spice": chain, "b.spice": _r8_top("R1 a n1 1k", "R2 n1 b 2k", "R3 n1 b 1k")},
             lvs_outputs=True),
        Case("NG-PROP-22", prop, req,
             "NG-PROP-21 with the parallel pair 2k, 1k before the series 1k (R8-3, P8-4).",
             [run], {"a.spice": chain, "b.spice": _r8_top("R1 a n1 2k", "R2 a n1 1k", "R3 n1 b 1k")},
             lvs_outputs=True),
        Case("NG-PROP-23", prop, req,
             "Two series chains of two records with different values, 1k + 1k against 1k + 3k (R8-3, P8-4).",
             [run], {"a.spice": chain, "b.spice": _r8_top("R1 a m 1k", "R2 m b 3k")}, lvs_outputs=True),
    ]


def r10_cases() -> list[Case]:
    """NG-RED-04 variants for the reconciliation order of R6-5 with netgen-compat ON (decision table R6-5, NG-RED-04
    "capture with tolerance 100 %"), written from the specs only (M9 R10, LVS implementation team)."""
    run_setup = lvs("input/a.spice top", "input/b.spice top", "input/setup.tcl")
    two_by_two = _r8_top("R1 a m 1k", "R2 m b 1k", "R3 a n 1k", "R4 n b 1k")
    return [
        Case("NG-RED-08", "lvs-device-reduction", ["Reduction schedule"],
             "NG-RED-04's 2x2 network against one 1k resistor with property default and a value tolerance of 100 %: "
             "whether the property error of NG-RED-04 remains, and the values compared (decision table R6-5).",
             [run_setup], {"a.spice": two_by_two, "b.spice": R8_TOP_R,
                           "setup.tcl": "property default\nproperty {* r} tolerance {value 1.0}\n"},
             lvs_outputs=True),
        Case("NG-RED-09", "lvs-device-reduction", ["Reduction schedule"],
             "NG-RED-04's 2x2 network against one 1k resistor with property default and property parallel none: "
             "the series merges alone, then the compared values (decision table R6-5).",
             [run_setup], {"a.spice": two_by_two, "b.spice": R8_TOP_R,
                           "setup.tcl": "property default\nproperty parallel none\n"},
             lvs_outputs=True),
    ]


SYM = ("* symmetric\n.subckt sym a g b s\nM1 a g m s nmos W=1u L=0.15u\nM2 m g b s nmos W=1u L=0.15u\n"
       "M3 a g n s nmos W=1u L=0.15u\nM4 n g b s nmos W=1u L=0.15u\n.ends\n")


def r14_cases() -> list[Case]:
    """The console commands of lvs-command "netgen command namespace" that no capture covered (M9 R14, task 12.1;
    syntax from netgen's public reference manual), written from the specs only (LVS implementation team)."""
    return [
        Case("NG-ALG-09", "lvs-comparison-algorithm", ["Reset and stepping commands"],
             "print, exhaustive, symmetries, automorphisms, matching and reinitialize at the console, before and "
             "after compare on a cell whose nets m and n stay symmetric: messages, return values, the reset.",
             ["print", "matching node a", "readnet spice input/a.spice", "readnet spice input/b.spice",
              "compare {input/a.spice sym} {input/b.spice sym}", "exhaustive", "exhaustive off", "exhaustive",
              "exhaustive on", "iterate", "print nodes", "print -list nodes", "print elements legal",
              "print illegal", "print queue", "run converge", "symmetries", "automorphisms", "matching node a",
              "matching a", "matching element nmos:1", "matching node m", "verify", "reinitialize", "iterate",
              "cells"],
             {"a.spice": SYM,
              "b.spice": SYM.replace("M1 a g m", "M9 a g p").replace("M2 m g b", "M8 p g b")
                            .replace("M3 a g n", "M7 a g q").replace("M4 n g b", "M6 q g b")}),
    ]


def _r16_sub(ports: str, first: str, second: str, values: tuple[str, str] = ("1k", "1k")) -> str:
    """NG-PIN-08's sub with two resistors (and its top, which passes `c` only when sub has a port C)."""
    call = "X1 a y c sub" if ports.endswith(" C") else "X1 a y sub"
    return (f".subckt sub {ports}\nR1 {first} {values[0]}\nR2 {second} {values[1]}\n.ends\n"
            f".subckt top a y c\n{call}\n.ends\n")


def _r16_fingers(*widths: str) -> str:
    body = "".join(f"M{i + 1} d g s b nmos W={w} L=0.15u\n" for i, w in enumerate(widths))
    return f"* fingers\n.subckt top d g s b\n{body}.ends\n"


def r16_cases() -> list[Case]:
    """Variants of NG-PIN-08, -09 and NG-PROP-05 kept from the round-16 probe capture (golden-capture.yml run
    52021737409; decision table R16-LVS-1 to -3), written from the specs only (M9 R16, LVS implementation team)."""
    pin, prop = "lvs-hierarchy", "lvs-property-matching"
    run = lvs("input/a.spice top", "input/b.spice top")
    port_c = _r16_sub("A Y C", "A Y", "Y C")
    dangling = _r16_sub("A Y", "A Y", "Y n")
    add = "property {* nmos} parallel {W add} {L critical}\n"
    two_runs = [lvs("input/a.spice top", "input/b.spice top", "input/setup.tcl"),
                lvs("input/a.spice top", "input/b.spice top", "input/default.tcl")]
    return [
        Case("NG-PIN-11", pin, ["Pin matching"],
             "NG-PIN-08 with circuit 2's dangling resistor first: the property stage of symmetry resolution "
             "(R16-LVS-2) and the pin table.",
             [run], {"a.spice": port_c, "b.spice": _r16_sub("A Y", "Y n", "A Y")}, lvs_outputs=True),
        Case("NG-PIN-12", pin, ["Pin matching"],
             "NG-PIN-09 with circuit 1's dangling net on the resistor's first pin: the pin-connection lines "
             "(R16-LVS-1).",
             [run], {"a.spice": _r16_sub("A Y", "A Y", "n Y"), "b.spice": port_c}, lvs_outputs=True),
        Case("NG-PIN-13", pin, ["Pin matching"],
             "A dangling resistor in both circuits, second in circuit 1 and first in circuit 2: the property "
             "stage (R16-LVS-2) and no pin-connection error.",
             [run], {"a.spice": dangling, "b.spice": _r16_sub("A Y", "Y n", "A Y")}, lvs_outputs=True),
        Case("NG-PIN-14", pin, ["Pin matching"],
             "NG-PIN-09's files compared at sub, a top cell: the pin-connection flags of an unmerged device in "
             "a top cell (R16-LVS-1).",
             [lvs("input/a.spice sub", "input/b.spice sub")], {"a.spice": dangling, "b.spice": port_c},
             lvs_outputs=True),
        Case("NG-PROP-24", prop, ["Series/parallel network reconciliation"],
             "Fingers {W=1}x2 against {W=3} with {W add}{L critical}, then property default on the kept "
             "databases: the combined record after a failed check (R16-LVS-3).",
             two_runs, {"a.spice": _r16_fingers("1u", "1u"), "b.spice": _r16_fingers("3u"), "setup.tcl": add,
                        "default.tcl": "property default\n"}, lvs_outputs=True),
        Case("NG-PROP-25", prop, ["Series/parallel network reconciliation"],
             "NG-PROP-05 with the circuits swapped: circuit 2's combined record in the second run (R16-LVS-3).",
             two_runs, {"a.spice": _r16_fingers("2u"), "b.spice": _r16_fingers("1u", "1u"), "setup.tcl": add,
                        "default.tcl": "property default\n"}, lvs_outputs=True),
    ]


def all_cases() -> list[Case]:
    return (set_cases() + pdk_cases() + read_cases() + name_cases() + hier_cases() + pin_cases() + rep_cases() +
            cmd_cases() + alg_cases() + red_cases() + prop_cases() + r8_cases() + r9_cases() + r10_cases() +
            r14_cases() + r16_cases())


# --- writing ----------------------------------------------------------------------------------------------

def _q(text: str) -> str:
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'


def _qlist(items) -> str:
    return "[" + ", ".join(_q(i) for i in items) + "]"


def run_script(case: Case) -> str:
    lines = [f"# {case.id} (tests/golden/LVS/CASES.md); Hefesto-authored, generated by",
             "# tools/golden/authoring/lvs_cases.py. Each command prints its Tcl return code and value."]
    for index, command in enumerate(case.script, start=1):
        lines.append(f"set code [catch {{{command}}} result]")
        lines.append(f"puts \"({index}) code $code: $result\"")
    lines.append("exit 0")
    return "\n".join(lines) + "\n"


# hefesto-cli's words before the script: the LVS console of lvs-command "netgen command namespace" (M9 R9:
# netgen's banner, bare console text on stdout and stderr, no result echo, `exit <n>`) and no session log.
HEFESTO_ARGS: tuple[str, ...] = ("--netgen", "--no-log")

# netgen's first stdout line names the image build time ("Netgen 1.5.327 compiled on <date>").
BANNER_MASK = r"regex:compiled on [^\n]*"


# M9 R10 (decision table R10-BETA-2): NG-RED-07's comp.out compares with a 100 % tolerance on the property value
# of the 2x2 network (netgen 285.714, Hefesto 800) until the R6-5 (A) ON reconciliation order is settled; every
# other line stays exact.
COMP_COMPARATOR = {"NG-RED-07": "lvs-canonical:value-tolerance=1.0"}


def _output(name: str, source: str, comparator: str, masks: tuple[str, ...] = ()) -> str:
    mask_list = "[" + ", ".join(f"'{m}'" for m in masks) + "]"
    return (f'\n[[outputs]]\nname = "{name}"\nsource = "{source}"\ncomparator = "{comparator}"\n'
            f"masks = {mask_list}\n")


def case_toml(case: Case) -> str:
    provenance = case.provenance[0] if len(case.provenance) == 1 else None
    text = [HEADER, "#\n", f"# {case.id} (LVS/CASES.md). Inputs only: expected/ is written by capture.py in CI\n",
            "# (golden-capture.yml). Generated by tools/golden/authoring/lvs_cases.py.\n\n",
            "schema = 1\n", f'id = "{case.id}"\n', 'area = "LVS"\n', f'capability = "{case.capability}"\n',
            f"requirements = {_qlist(case.requirements)}\n", 'tool = "netgen"\n',
            f"description = {_q(case.description)}\n",
            f"provenance = {_q(provenance) if provenance else _qlist(case.provenance)}\n"]
    if case.capture_blocked:
        text.append(f"capture_blocked = {_q(case.capture_blocked)}\n")
    if case.reference_argv:
        text.append(f"\n[reference]\nargv = {_qlist(case.reference_argv)}\n")
    else:
        text.append('\n[reference]\nscript = "input/run.tcl"\n')
    args = [*HEFESTO_ARGS, *case.hefesto_args, "{input}/" + (case.hefesto_script or "run.tcl")]
    text.append(f'\n[hefesto]\nargs = {_qlist(args)}\nrequires_commands = ["lvs"]\n')
    for ext in case.external:
        text.append("\n[[external]]\n" + "".join(f"{k} = {_q(v)}\n" for k, v in ext.items()))
    # M9 R10: the console's `Contents of circuit N:` class lists and the setup's `No property` lines are in
    # netgen's hash order, which Q-LVS-2 does not copy, so stdout compares through lvs-canonical (those runs as
    # sets, everything else byte for byte).
    text.append(_output("stdout.txt", "stdout", "lvs-canonical", (BANNER_MASK,)))
    text.append(_output("stderr.txt", "stderr", "bytes"))
    text.append(_output("exitcode.txt", "exitcode", "bytes"))
    if case.lvs_outputs:
        text.append(_output("comp.out", "comp.out", COMP_COMPARATOR.get(case.id, "lvs-canonical")))
    if case.json:
        text.append(_output("comp.json", "comp.json", "lvs-canonical"))
    for name in case.extra_outputs:
        if name == "comp.json" and case.json:
            continue
        text.append(_output(name, name, "bytes"))
    return "".join(text)


def files_of(case: Case) -> dict[str, str]:
    out = {"case.toml": case_toml(case), "input/run.tcl": run_script(case)}
    for name, body in case.files.items():
        out[f"input/{name}"] = body
    return out


def write(cases: list[Case], check: bool = False, root: Path = CASES) -> list[str]:
    """Writes the cases (or, with ``check``, lists those whose files differ)."""
    stale = []
    for case in cases:
        directory = root / case.id
        for rel, body in files_of(case).items():
            path = directory / rel
            if path.is_file() and path.read_text(encoding="utf-8") == body:
                continue
            stale.append(str(path.relative_to(root.parent.parent.parent.parent) if root == CASES else path))
            if not check:
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(body, encoding="utf-8")
    return stale


DEVIATIONS = REPO / "tests" / "golden" / "deviations.toml"
DEFERRAL_BEGIN = "# --- LVS deferrals (m9-lvs-simulation task 3.5; tools/golden/authoring/lvs_cases.py) ---\n"
DEFERRAL_END = "# --- END LVS deferrals ---\n"
STD_OUTPUTS = ("stdout.txt", "stderr.txt", "exitcode.txt")
DEFERRAL_REASON = ("captured from netgen 1.5.327 (m9-lvs-simulation design D19); replayed through hefesto-cli --netgen "
                   "(M9 R10: the console texts of lvs/hier, lvs/report, lvs/setup and lvs/read replay; stdout "
                   "compares through lvs-canonical, Q-LVS-2)")
# M9 R11: the cases whose stdout does not replay yet (local replay of the committed captures), with the reason;
# every other captured case's stdout replays (lvs-canonical). The netgen commands other than lvs run at the
# --netgen console's top level since M9 R11 (lvs/cmd console, lvs/setup run_setup_console_command).
NESTING = ("netgen does not resume the enclosing definition after the .ENDS of a .SUBCKT nested in it: the "
           "second .ENDS (line 14) is reported outside of a subcircuit, where lvs-netlist-input 'Nesting' resumes "
           "the enclosing definition (spec gap raised in M9 R13)")
# M9 R13: the interactive comparison commands (R13-LVS-2; NG-ALG-07, NG-SET-11), the reader texts of
# R11-LVS-7 (NG-READ-03, -04, -07, -08's stdout), the pin tables of pairs that are not equivalent (R13-LVS-3,
# R13-LVS-4; NG-PIN-02, -05, NG-RED-03, -09, NG-REP-04, -07) and `(no pins)` (R13-LVS-1) replay.
# M9 R14: the console's Latin-1 channels (R14-LVS-6; NG-NAME-04), the Verilog placeholder lines (R14-LVS-7;
# NG-READ-09), the .sim names (R14-LVS-5; NG-READ-11), the global-net line (R14-LVS-8; NG-HIER-09) and the
# quote rule (R14-LVS-9; NG-READ-14) replay; NG-READ-06, -10 and NG-SET-06 are decided (COMP_DECIDED).
STDOUT_DEFERRED: dict[str, str] = {
    # M9 R15: NG-PIN-04 (R15-LVS-4) and NG-SET-09 (R15-LVS-5) replay; NG-HIER-04 and -12 are decided (R15-LVS-2).
    # M9 R16: NG-PIN-09 (R16-LVS-1, R16-LVS-2) and NG-PROP-05 (R16-LVS-3) replay.
    # M9 R11 integration: NG-READ-05 and NG-READ-07's 'Cell:' lines (netgen's hash order) compare as a set in
    # lvs-canonical, as lvs-setup-file states, so their stdout replays.
}
# M9 R11: cases whose stderr does not replay yet through hefesto-cli --netgen (local replay of the committed
# captures), with the reason; every other captured case's stderr replays.
STDERR_DEFERRED: dict[str, str] = {
    "NG-READ-04": NESTING,
}
# Captured cases never replayed (no capture yet, or a PDK set not staged): every console stream stays deferred.
# M9 exit: NG-PDK-02 and -03 replay (their gf180mcu-netgen and ihp-netgen sets are staged on the xschem golden legs).
STD_UNVERIFIED: tuple[str, ...] = ()
# comp.out/comp.json outputs that do not replay yet (M9 round 4 replay, LVSCORE), with the reason.
COMP_DEFERRED: dict[str, tuple[tuple[str, ...], str]] = {
    # M9 R15: NG-HIER-06 (R15-LVS-3), NG-HIER-11 (R15-LVS-1), NG-PIN-04 (R15-LVS-4) and NG-SET-09 (R15-LVS-5)
    # replay; NG-HIER-04 and -12 are decided (R15-LVS-2).
    # M9 R16: NG-PIN-08, -09 (R16-LVS-1, R16-LVS-2) and NG-PROP-05 (R16-LVS-3) replay.
    # M9 R10: NG-RED-04 and -08 replay (R6-5 (A) ON, the verification-time parallel fold; capture run
    # 47605805010), NG-RED-07 through lvs-canonical:value-tolerance=1.0 (R10-BETA-2).
    # M9 R8 (LVSCORE) captures, run 46793954631: outputs that do not replay yet.
}
# Outputs that differ from netgen by decision: (decisions, outputs, reason).
COMP_DECIDED: dict[str, tuple[tuple[str, ...], tuple[str, ...], str]] = {
    "NG-REP-04": (("Q-LVS-12", "Q-LVS-13"), ("comp.out", "comp.json"),
                  "names are written literally, not as printf formats (Q-LVS-12 fix), and the JSON file is valid "
                  "JSON (Q-LVS-13 fix)"),
    "NG-NAME-03": (("Q-LVS-3",), ("stdout.txt", "comp.out"),
                   "bytes >= 0x80 are not case-folded (Q-LVS-3 fix, both modes; decision table R6-2): netgen's "
                   "out-of-range fold matched the lower- and upper-case UTF-8 spellings of net1 with an e-acute; "
                   "stdout.txt shows the same difference in its final result (M9 R10)"),
    "NG-HIER-07": (("Q-LVS-28",), ("stdout.txt", "comp.out"),
                   "netgen's zero-valued removal leaves circuit 1's buf with no devices ('Circuit buf contains no "
                   "devices.'), so no summary is logged and the pins pair by name; Hefesto removes only the "
                   "zero-valued R2 in both modes (decision table R6-25 (B), approved 2026-12-01); stdout.txt shows "
                   "the same difference in its contents block and final result (M9 R10)"),
    "NG-HIER-17": (("Q-LVS-28",), ("stdout.txt", "comp.out"),
                   "as NG-HIER-07 with the ports in the order Y2 Y1: netgen leaves circuit 1's buf with no devices, "
                   "Hefesto removes only the zero-valued R2 (decision table R6-25 (B), approved 2026-12-01); "
                   "stdout.txt shows the same difference in its contents block and final result (M9 R10)"),
    "NG-REP-07": (("Q-LVS-13",), ("comp.json",),
                  "netgen writes the net b\"q unescaped, so its comp.json is not valid JSON (Q-LVS-13 fix)"),
    # M9 R10 integration: Q-LVS-37 (records R10-LVS-7, approved 2026-12-05 under the standing rule).
    "NG-CMD-01": (("Q-LVS-37",), ("stdout.txt",),
                  "Hefesto's replay extracts the layout in the same session (lvs -layout): Magic's extraction lines "
                  "and 'Reading layout cell' take the place of netgen's 'Reading netlist file inv_ext.spice' "
                  "(by design, Q-LVS-37: decision row R10-LVS-7, approved 2026-12-05)"),
    # M9 R14 (rows R14-LVS-1, R14-LVS-2 and R14-LVS-10, approved 2026-12-26 under the standing rule).
    "NG-ALG-09": (("R14-LVS-1",), ("stdout.txt",),
                  "'print nodes|elements' writes netgen's class magic numbers and vertex hashes, and 'print' and "
                  "'print -list' list the classes in netgen's partition order (g s a b {m n}); Hefesto writes the same "
                  "lines with its own labels and keys, in its class order (Q-LVS-4, Q-LVS-2; decision row R14-LVS-1, "
                  "both modes). Every other line of the case, its stderr and exit status replay"),
    "NG-READ-10": (("R14-LVS-2",), ("stdout.txt", "stderr.txt"),
                   "Hefesto's Verilog reader elaborates the generate loop and skips the specify section as "
                   "lvs-netlist-input 'Structural Verilog input' states; netgen 1.5.327 misreads the generate block "
                   "('Expected to find instance pin block', a placeholder for module ':', 'line number' and 'Cell : "
                   "has no pins' lines) and black-boxes the module for its specify keyword (decision row R14-LVS-2, "
                   "both modes)"),
    "NG-READ-06": (("R14-LVS-10",), ("stdout.txt",),
                   "'cells list -all' returns the cells in netgen's hash order inside one Tcl result line (Q-LVS-2: "
                   "Hefesto lists them in read order), and netgen's contents dump names the pins of the voltage, "
                   "current and controlled sources after the transmission line t:1 and lists no properties for "
                   "them (decision row R14-LVS-10, both modes)"),
    "NG-SET-06": (("R14-LVS-10",), ("stdout.txt",),
                  "the 'property <c>' list is in netgen's hash order inside one Tcl result line; Hefesto lists the "
                  "properties in definition order (Q-LVS-2; decision row R14-LVS-10, both modes)"),
    # M9 R15 (row R15-LVS-2, approved 2026-12-26 under the standing rule).
    "NG-HIER-04": (("R15-LVS-2",), ("stdout.txt", "comp.out"),
                   "the second run's top pair is not equivalent and its pin table pairs the nets B, Y and VDD of the "
                   "one mismatch class in netgen's order inside the class (Y-B, VDD-Y, B-VDD: 'Cell pin lists ... "
                   "altered to match.', 'Top level cell failed pin matching.'); Hefesto pairs a class's nets in "
                   "vertex order (R13-LVS-3), so B-B, Y-Y, VDD-VDD and 'Netlists do not match.' (decision row "
                   "R15-LVS-2, both modes; netgen's order follows its hash values, Q-LVS-4)"),
    "NG-HIER-12": (("R15-LVS-2",), ("stdout.txt", "comp.out"),
                   "as NG-HIER-04: the pin table pairs the nets B, Y and VDD of the mismatch class in netgen's order "
                   "inside the class, Hefesto in vertex order (decision row R15-LVS-2, both modes)"),
    "NG-SET-13": (("Q-LVS-16",), ("stdout.txt", "comp.out"),
                  "format 0 is rejected (Q-LVS-16 Resolution: widths at or below zero are not applied, both "
                  "modes); netgen applies 0 0 (R3-10 e, approved 2026-11-28)"),
}


def output_names(case: Case) -> list[str]:
    names = list(STD_OUTPUTS)
    names += ["comp.out"] if case.lvs_outputs else []
    names += ["comp.json"] if case.json else []
    names += [n for n in case.extra_outputs if n not in names]
    return names


def deferred_outputs(case: Case) -> list[str]:
    """The outputs of ``case`` that do not replay: stdout (and stderr when STDERR_DEFERRED lists the case;
    every console stream of a case in STD_UNVERIFIED), plus its COMP_DEFERRED entry, plus any extra output
    (log files are not replayed yet)."""
    comp = COMP_DEFERRED.get(case.id, ((), ""))[0]
    std = STD_OUTPUTS if case.id in STD_UNVERIFIED else (
        (("stdout.txt",) if case.id in STDOUT_DEFERRED else ()) +
        (("stderr.txt",) if case.id in STDERR_DEFERRED else ()))
    compared = ("comp.out", "comp.json", *STD_OUTPUTS)
    return [n for n in output_names(case) if n in std or n in comp or n not in compared]


def _deferral_entry(case: Case) -> str:
    outputs = deferred_outputs(case)
    reason = DEFERRAL_REASON
    if case.id in STDOUT_DEFERRED:
        reason += "; stdout.txt: " + STDOUT_DEFERRED[case.id]
    if case.id in STDERR_DEFERRED:
        reason += "; stderr.txt: " + STDERR_DEFERRED[case.id]
    if case.id in COMP_DEFERRED:
        reason += "; " + ", ".join(COMP_DEFERRED[case.id][0]) + ": " + COMP_DEFERRED[case.id][1]
    if case.id not in COMP_DECIDED:
        return f"\n[{case.id}]\ndeferred = \"M9\"\noutputs = {_qlist(outputs)}\nreason = {_q(reason)}\n"
    decisions, decided, why = COMP_DECIDED[case.id]
    names = [n for n in output_names(case) if n in outputs or n in decided]
    later = ", ".join(f'"{n}" = "M9"' for n in names if n not in decided)
    return (f"\n[{case.id}]\ndecisions = {_qlist(list(decisions))}\ndeferred = \"M9\"\n"
            f"deferred_outputs = {{ {later} }}\noutputs = {_qlist(names)}\n"
            f"reason = {_q(', '.join(decided) + ': ' + why + '; ' + reason)}\n")


def deferral_block(cases: list[Case]) -> str:
    """The deviations.toml entries of the LVS outputs that do not replay yet."""
    lines = [DEFERRAL_BEGIN]
    for case in cases:
        # M9 R10: a case whose every output replays has no entry.
        if deferred_outputs(case) or case.id in COMP_DECIDED:
            lines.append(_deferral_entry(case))
    lines.append("\n" + DEFERRAL_END)
    return "".join(lines)


def write_deferrals(cases: list[Case], check: bool = False, path: Path = DEVIATIONS) -> bool:
    """Replaces (or appends) the LVS block of deviations.toml; True when it changed (or would)."""
    text = path.read_text(encoding="utf-8")
    block = deferral_block(sorted(cases, key=lambda c: c.id))
    if DEFERRAL_BEGIN in text:
        start = text.index(DEFERRAL_BEGIN)
        end = text.index(DEFERRAL_END, start) + len(DEFERRAL_END)
        new = text[:start] + block + text[end:]
    else:
        new = text.rstrip("\n") + "\n\n" + block
    if new != text and not check:
        path.write_text(new, encoding="utf-8")
    return new != text


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true", help="report stale cases, write nothing")
    args = parser.parse_args(argv)
    if write_deferrals(all_cases(), check=args.check):
        print(DEVIATIONS)
    stale = write(all_cases(), check=args.check)
    for path in stale:
        print(path)
    return 1 if (args.check and stale) else 0


if __name__ == "__main__":
    sys.exit(main())
