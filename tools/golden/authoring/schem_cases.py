#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Write the SCHEM golden cases (openspec/changes/m8-schematic tasks 3.2, 3.3; design D16).

One case per row of ``tests/golden/SCHEM/CASES.md``, captured from xschem 3.4.8RC (with GNU Awk as
``awk``) in the pinned image by ``golden-capture.yml``. Clean room (J-1, design D2): every input is
either a file of the Apache-2.0 PDK xschem data sets (``scripts/fetch_pdk.py``: ``sky130-xschem``,
``gf180mcu-xschem``, ``ihp-xschem``), read in place from the read-only mount ``/pdk/<variant>``, or
a file written here from the ``schematic-*`` specs. Each ``case.toml`` names its ``provenance``
(``"hefesto"`` or ``"pdk:<set>:<path>"``, checked by ``scripts/check_cleanroom.py``). No file of
xschem's distribution is an input, and none is committed; xschem's system symbols (``res.sym``,
``lab_pin.sym``, ...) are referenced by name only and come from the capture image.

Every case gets ``input/xschemrc``, a copy of ``tools/golden/harness/schem/xschemrc`` (the rc
fragment of task 3.2: the PDK's own ``xschemrc`` when the case has a PDK, the case's input folder on
the library path, ``xschem_execute_scripts`` on). Each case captures its output files, xschem's
stdout and stderr, and the exit status (output source ``exitcode``). Netlists are compared after the
``schem-paths`` mask (Q-SCHEM-13); the flat netlist of SCHEM-NL-21 by ``spice-canonical`` (D10).

Hefesto replays a netlist case from ``input/replay.hef`` (the ``schematic`` command of capability
``schematic-command``: the scenario ``input/hefesto.hef`` as a driver like run.sh) and a Tcl case from
``input/hefesto.tcl`` (the steps of ``input/case.tcl``, a load/saveas through ``schematic open``/``save``),
both with the capture's ``/work/`` and ``/pdk/`` paths relative to the replay's work folder. The block
``--deviations`` writes keeps a case deferred to M8 until it is in ``REPLAYED``; a replayed case keeps only
what ``REPLAYED_OPEN`` lists (xschem's driver text is dropped at capture, Q-SCHEM-46, approved 2026-11-25).

    python3 tools/golden/authoring/schem_cases.py                # write the cases (never expected/)
    python3 tools/golden/authoring/schem_cases.py --list         # case ids
    python3 tools/golden/authoring/schem_cases.py --deviations   # rewrite the SCHEM deferral block
    python3 tools/golden/authoring/schem_cases.py --dispatch     # the golden-capture.yml command
"""
from __future__ import annotations

import argparse
import shutil
import sys
from dataclasses import dataclass, field
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import common  # noqa: E402  (the PDK technology file and its parts, as the M4 cases copy them)

REPO = Path(__file__).resolve().parents[3]
AREA = "SCHEM"
CASES_DIR = REPO / "tests" / "golden" / AREA / "cases"
HARNESS_RC = REPO / "tools" / "golden" / "harness" / "schem" / "xschemrc"
DEVIATIONS = REPO / "tests" / "golden" / "deviations.toml"
DRIVER = "tools/golden/authoring/schem_cases.py"

VARIANT = {"sky130-xschem": "sky130A", "gf180mcu-xschem": "gf180mcuD", "ihp-xschem": "ihp-sg13g2"}
XSCHEM = ["xschem", "-q", "-x", "-r", "--rcfile", "/work/input/xschemrc"]
VERSION = "v {xschem version=3.4.8RC file_version=1.3}\n"

FILE_FORMAT = "schematic-file-format"
SYMBOLS = "schematic-symbols-and-libraries"
NETLISTING = "schematic-netlisting"
SIMULATION = "schematic-simulation-integration"
COMMAND = "schematic-command"


# --- file builders (record grammar of schematic-file-format) ----------------------------------------

def sch(*records: str, k: str = "", s: str = "") -> str:
    """A schematic: version record, global records in canonical order, then ``records``."""
    return VERSION + f"G {{}}\nK {{{k}}}\nV {{}}\nS {{{s}}}\nF {{}}\nE {{}}\n" + "".join(r + "\n" for r in records)


def wire(x1, y1, x2, y2, props: str = "") -> str:
    return f"N {x1} {y1} {x2} {y2} {{{props}}}"


def inst(symbol: str, x, y, props: str, rot: int = 0, flip: int = 0) -> str:
    return f"C {{{symbol}}} {x} {y} {rot} {flip} {{{props}}}"


def lab(x, y, name: str, label: str, symbol: str = "lab_pin.sym") -> str:
    """A label or port instance; system label and port symbols have their pin at the origin."""
    return inst(symbol, x, y, f"name={name} lab={label}")


def res(x, y, props: str) -> str:
    """``res.sym``: pin P at (x, y-30), pin M at (x, y+30) (capability schematic-command, divider)."""
    return inst("res.sym", x, y, props)


def subckt_symbol(pins: list[str], k_extra: str = "", template: str = "name=x1") -> str:
    """A Hefesto-drawn subcircuit symbol: a box, pins down its left side at x=-40, y=0,20,40,..."""
    height = 20 * max(len(pins) - 1, 0)
    records = [f"L 4 -30 -10 30 -10 {{}}", f"L 4 -30 {height + 10} 30 {height + 10} {{}}",
               f"L 4 -30 -10 -30 {height + 10} {{}}", f"L 4 30 -10 30 {height + 10} {{}}"]
    for i, pin in enumerate(pins):
        y = 20 * i
        name = pin.split()[0]
        records.append(f"L 4 -40 {y} -30 {y} {{}}")
        records.append(f"B 5 -42.5 {y - 2.5} -37.5 {y + 2.5} {{name={name} dir=inout{pin[len(name):]}}}")
    records += ["T {@symname} -25 -30 0 0 0.2 0.2 {}", "T {@name} -25 -45 0 0 0.2 0.2 {}"]
    k = f'type=subcircuit\nformat="@name @pinlist @symname"\ntemplate="{template}"' + k_extra
    return VERSION + f"G {{}}\nK {{{k}}}\nV {{}}\nS {{}}\nF {{}}\nE {{}}\n" + "".join(r + "\n" for r in records)


def chain_schematic(ports: list[str], value: str = "1k") -> str:
    """A subcircuit body: one ``iopin`` per port at (0, 100*i) and a resistor between consecutive ports."""
    records = []
    for i, port in enumerate(ports):
        records.append(lab(0, 100 * i, f"p{i + 1}", port, "iopin.sym"))
    for i in range(len(ports) - 1):
        records.append(wire(0, 100 * i, 0, 100 * i + 20))
        records.append(wire(0, 100 * i + 80, 0, 100 * i + 100))
        records.append(res(0, 100 * i + 50, f"name=R{i + 1} value={value} m=1"))
    return sch(*records)


def instance_rows(placements: list[tuple[str, str, int]], nets: list[str]) -> list[str]:
    """Instances of the left-pinned symbols above, each pin wired to a labelled net.

    ``placements``: (symbol, props, pin count); instance k sits at (300, 200*k); pin i at
    (260, 200*k + 20*i) gets a wire to (200, ...) and a ``lab_pin`` naming ``nets[i]``."""
    records = []
    serial = 0
    for k, (symbol, props, count) in enumerate(placements):
        y0 = 200 * k
        records.append(inst(symbol, 300, y0, props))
        for i in range(count):
            serial += 1
            y = y0 + 20 * i
            records.append(wire(200, y, 260, y))
            records.append(lab(200, y, f"l{serial}", nets[i]))
    return records


# --- the case model ------------------------------------------------------------------------------------

@dataclass
class Run:
    """One fresh xschem netlist run of a case's run.sh."""
    label: str
    file: str                      # path in the container
    cell: str                      # netlist file is out/<cell>.spice
    options: list[str] = field(default_factory=list)
    pdk: str | None = None         # variant exported as PDK for this run (several PDKs in one case)
    out: str | None = None         # rename out/<cell>.spice to out/<out>


@dataclass
class Spec:
    id: str
    capability: str
    requirements: list[str]
    description: str
    provenance: list[str]
    sets: list[str] = field(default_factory=list)
    files: dict[str, str | bytes] = field(default_factory=dict)
    runs: list[Run] = field(default_factory=list)        # netlist cases (input/run.sh)
    script: str | None = None                            # Tcl cases (input/case.tcl, xschem --script)
    shell: str | None = None                             # other drivers (input/run.sh, written as is)
    outputs: list[tuple[str, str, str, list[str]]] = field(default_factory=list)  # name, source, comparator, masks
    hefesto: str = ""                                    # input/hefesto.hef (empty for Tcl cases)
    hefesto_tcl: str = ""                                # Tcl cases: input/hefesto.tcl when it is not case.tcl
    replay: str = ""                                     # netlist cases: input/replay.hef when not the default
    timeout_s: int | None = None
    externals: list[dict] = field(default_factory=list)
    prepare: list[str] = field(default_factory=list)     # netlist cases: run.sh lines before the first run
    requires_engine: bool = False                        # M9 R13: replay.hef runs the embedded engine


# The sky130 symbol generators (Q-SCHEM-11) of sky130_tests/test_generators.sch, placed by SCHEM-NL-05, NL-21
# and NL-23. The read-only PDK mount keeps them non-executable ('Permission denied' in the round-5 captures),
# so run.sh copies them executable to the same relative path under /work/gen (the schem-paths mask reduces
# both spellings to $PDK_ROOT/sky130A/...), gives their '#!/bin/sh ... exec tclsh' header a tclsh on PATH
# (the image has tclsh8.6 only), and input/case.xschemrc puts the copy first on the library path. Capture
# side only: the replay never sets HEFESTO_CAPTURE_GENERATORS and runs the PDK files in its sandbox.
GENERATORS = ("sky130_tests/tier.tcl", "sky130_tests/res.tcl")
GENERATOR_ROOT = "/work/gen/sky130A/libs.tech/xschem"
GENERATOR_PREPARE = [
    "# The PDK's symbol generators, executable, first on the library path (input/case.xschemrc).",
    f"mkdir -p {GENERATOR_ROOT}/sky130_tests /work/gen/bin",
    *(f"cp /pdk/sky130A/libs.tech/xschem/{g} {GENERATOR_ROOT}/{g} && chmod 755 {GENERATOR_ROOT}/{g}"
      for g in GENERATORS),
    'ln -sf "$(command -v tclsh || command -v tclsh8.6)" /work/gen/bin/tclsh',
    'PATH=/work/gen/bin:$PATH; export PATH',
    f"HEFESTO_CAPTURE_GENERATORS={GENERATOR_ROOT}; export HEFESTO_CAPTURE_GENERATORS",
]
GENERATOR_RC = ("# Capture side only (input/run.sh exports HEFESTO_CAPTURE_GENERATORS): the executable copy of the\n"
                "# PDK's symbol generators first on the library path.\n"
                "if {[info exists env(HEFESTO_CAPTURE_GENERATORS)]} {\n"
                "  set XSCHEM_LIBRARY_PATH $env(HEFESTO_CAPTURE_GENERATORS):$XSCHEM_LIBRARY_PATH\n"
                "}\n")


def with_generators(spec: "Spec") -> "Spec":
    """``spec`` with the capture-side generator copy of GENERATOR_PREPARE and GENERATOR_RC."""
    spec.prepare = list(GENERATOR_PREPARE)
    spec.files = {**spec.files, "case.xschemrc": GENERATOR_RC}
    return spec


def with_user_conf_mask(spec: "Spec") -> "Spec":
    """``spec`` with mask ``schem-user-conf`` on its netlists: sky130_tests/top.sch places diff_amp.sym, whose
    ``pre_osdi $USER_CONF_DIR/...`` line names the netlisting user's configuration folder."""
    spec.outputs = [(name, source, comparator, masks + ["schem-user-conf"]) if source.startswith("out/") else
                    (name, source, comparator, masks) for name, source, comparator, masks in spec.outputs]
    return spec


def pdk_path(pdk_set: str, rel: str) -> str:
    return f"/pdk/{VARIANT[pdk_set]}/libs.tech/xschem/{rel}"


def pdk_prov(pdk_set: str, rel: str) -> str:
    return f"pdk:{pdk_set}:{VARIANT[pdk_set]}/libs.tech/xschem/{rel}"


def netlist_out(name: str, comparator: str = "bytes") -> tuple[str, str, str, list[str]]:
    return (name, f"out/{name}", comparator, ["schem-paths"])


def file_out(name: str, masks: list[str] | None = None) -> tuple[str, str, str, list[str]]:
    return (name, f"out/{name}", "bytes", masks or [])


STREAMS = [("stdout.txt", "stdout", "bytes", ["schem-paths", "schem-hefesto-driver"]),
           ("stderr.txt", "stderr", "bytes", ["schem-paths", "schem-hefesto-driver"]),
           ("exitcode.txt", "exitcode", "bytes", [])]


def run_script(spec: Spec) -> str:
    """input/run.sh of a netlist case: one fresh xschem per run, its status printed after it."""
    lines = [
        "#!/bin/sh",
        f"# {spec.id} capture driver, generated by {DRIVER} (m8-schematic design D16).",
        "# Each run is a fresh xschem netlist run; the driver prints its exit status and exits with",
        "# the last non-zero one.",
        "status=0",
        "mkdir -p out",
        "run() {",
        "  label=$1; shift",
        '  echo "== $label"; echo "== $label" >&2',
        '  "$@"; rc=$?',
        '  echo "== $label: exit $rc"',
        '  if [ "$rc" -ne 0 ]; then status=$rc; fi',
        "}",
        *spec.prepare,
    ]
    for run in spec.runs:
        env = ["env", f"PDK={run.pdk}"] if run.pdk else []
        argv = [*env, *XSCHEM, "-n", "-s", "-o", "/work/out", *run.options, run.file]
        lines.append(f"run {run.label} {' '.join(_sh_quote(a) for a in argv)}")
        if run.out:
            lines.append(f'if [ -f out/{run.cell}.spice ]; then mv out/{run.cell}.spice out/{run.out}; '
                         f'else echo "== {run.label}: no out/{run.cell}.spice; out/ has: '
                         f'$(ls out | tr \'\\n\' \' \')" >&2; fi')
    lines.append('exit "$status"')
    return "\n".join(lines) + "\n"


def _sh_quote(arg: str) -> str:
    if arg and all(c.isalnum() or c in "-_./=:" for c in arg):
        return arg
    return "'" + arg.replace("'", "'\\''") + "'"


def netlist_spec(id_: str, capability: str, requirements: list[str], description: str, runs: list[Run],
                 sets: list[str], provenance: list[str], files: dict | None = None,
                 comparator: str = "bytes", hefesto: str = "") -> Spec:
    names = [run.out or f"{run.cell}.spice" for run in runs]
    outputs = [netlist_out(n, comparator) for n in names] + STREAMS
    if not hefesto:
        hefesto = default_hefesto(runs)
    return Spec(id_, capability, requirements, description, provenance, sets, files or {}, runs,
                outputs=outputs, hefesto=hefesto)


def netlist_flags(run: Run) -> list[str]:
    """The ``schematic netlist`` flags equal to a capture run's xschem options."""
    options = " ".join(run.options)
    flags = [flag for setting, flag in (("lvs_netlist 1", "-lvs"), ("lvs_ignore 1", "-lvsignore"),
                                        ("top_is_subckt 1", "-topsubckt"), ("uppercase_subckt 1", "-uppercase"))
             if setting in options]
    return flags + (["-flat"] if "-f" in run.options else [])


def run_lines(run: Run, netlist: str) -> list[str]:
    """The ``schematic pdk``/``open``/``close`` lines of one capture run around ``netlist`` (the line given the
    netlist file and flags)."""
    path = run.file.replace("/pdk/", "pdk/", 1).replace("/work/", "", 1)
    lines = [f"schematic pdk {run.pdk or path.split('/')[1]}"] if run.pdk or path.startswith("pdk/") else []
    out = f"out/{run.out or run.cell + '.spice'}{''.join(' ' + f for f in netlist_flags(run))}"
    return lines + [f"schematic open {path}", netlist.format(out=out), "schematic close -discard"]


def default_hefesto(runs: list[Run]) -> str:
    """The Hefesto command script equal to the capture's runs (capability schematic-command)."""
    return "\n".join(line for run in runs for line in run_lines(run, "schematic netlist {out}")) + "\n"


def default_replay(runs: list[Run]) -> str:
    """The replay driver of a netlist case: like run.sh it writes each netlist also when netlisting reports an
    error (``-force``; xschem writes it and exits 10) and ends with status 10 when one did, else 0."""
    lines = ["set status 0"]
    for run in runs:
        lines += run_lines(run, "if {{[catch {{schematic netlist {out} -force}}]}} {{set status 10}}")
    return "\n".join(lines + ["quit $status"]) + "\n"


def tcl_spec(id_: str, capability: str, requirements: list[str], description: str, script: str,
             outputs: list[tuple[str, str, str, list[str]]], sets: list[str] | None = None,
             provenance: list[str] | None = None, files: dict | None = None, hefesto: str = "") -> Spec:
    return Spec(id_, capability, requirements, description, provenance or ["hefesto"], sets or [], files or {},
                script=script, outputs=outputs + STREAMS, hefesto_tcl=hefesto)


def tcl_roundtrip(pairs: list[tuple[str, str, str]]) -> str:
    """Tcl: load each input and save it as out/<name>; ``kind`` is ``schematic`` or ``symbol``. A second
    load+save of the first save (``<name>`` -> ``2-<name>``) checks the fixpoint."""
    lines = []
    for path, name, kind in pairs:
        lines += [f"xschem load {path}", f"xschem saveas /work/out/{name} {kind}",
                  f"xschem load /work/out/{name}", f"xschem saveas /work/out/2-{name} {kind}"]
    return "\n".join(lines) + "\n"


def rt_spec(id_: str, capability: str, requirements: list[str], description: str,
            pairs: list[tuple[str, str, str]], outputs: list[tuple[str, str, str, list[str]]],
            sets: list[str] | None = None, provenance: list[str] | None = None, files: dict | None = None) -> Spec:
    """A round-trip case: xschem's load/saveas script and the same round trip through ``schematic``."""
    return tcl_spec(id_, capability, requirements, description, tcl_roundtrip(pairs), outputs, sets, provenance,
                    files, hefesto=hefesto_roundtrip(pairs))


def hefesto_roundtrip(pairs: list[tuple[str, str, str]]) -> str:
    """The Hefesto side of ``tcl_roundtrip``: the same loads and saves through the ``schematic`` command
    (capability schematic-command; ``saveas`` is not one of the ``xschem`` subcommands Hefesto provides)."""
    lines = []
    for path, name, _kind in pairs:
        for source, target in ((path, f"out/{name}"), (f"out/{name}", f"out/2-{name}")):
            lines += [f"schematic open {hefesto_paths(source)}", f"schematic save {target}",
                      "schematic close -discard"]
    return "\n".join(lines) + "\n"


# --- inputs written from the specs ---------------------------------------------------------------------

# SCHEM-RT-03: CR-LF line ends; the records of the "Line endpoints normalised", "Box corners normalised"
# and "Re-formatting a hand-edited coordinate" scenarios; a CR-LF inside a brace string.
RT03 = (VERSION.rstrip("\n") + "\r\nG {}\r\nK {}\r\nV {}\r\nS {}\r\nE {}\r\n"
        "L 4 20 0 10 5 {}\r\nL 4 0 10 0 -10 {}\r\nB 5 2.5 2.5 -2.5 -2.5 {name=A dir=in}\r\n"
        "N 10.50 -20.0 30 -20 {}\r\nT {line one\r\nline two} 100 -50 0 0 0.4 0.4 {layer=4}\r\n"
        "N 0 0 1e-5 0.30000000000000004 {}\r\n").encode()

# SCHEM-RT-04: the "Pre-1.2 symbol upgraded" scenario, with one pin.
RT04 = ("v {xschem version=2.9.5 file_version=1.1}\n"
        'G {type=subcircuit format="@name @pinlist @symname"}\n'
        "L 4 -20 -20 20 -20 {}\nB 5 -22.5 -2.5 -17.5 2.5 {name=A dir=inout}\n"
        "T {@symname} -15 -5 0 0 0.2 0.2 {}\n")

# SCHEM-RT-05: embedded symbols (replaces xschem's GPL pcb_test1_embed.sch, J-1). x1 carries an embedded
# definition of shape.sym with lines, boxes, arcs, polygons and texts; x2 uses the same reference without
# embed; x3 is a schematic used as a symbol (block.sch, with wires) marked embed=true; x4 uses it plain.
SHAPE_BODY = ("K {type=subcircuit\nformat=\"@name @pinlist @symname\"\ntemplate=\"name=x1\"}\nG {}\nV {}\nS {}\nE {}\n"
              "L 4 -30 -20 30 -20 {}\nL 4 -30 20 30 20 {}\nL 7 -10 0 10 0 {dash=3}\n"
              "B 5 -42.5 -2.5 -37.5 2.5 {name=A dir=in}\nB 5 37.5 -2.5 42.5 2.5 {name=Y dir=out}\n"
              "B 8 -5 -5 5 5 {fill=full}\n"
              "A 4 0 0 15 90 180 {}\nA 6 0 0 5 0 360 {fill=true}\n"
              "P 4 4 -30 -20 -40 0 -30 20 -30 -20 {}\nP 9 3 30 -20 40 0 30 20 {bezier=true}\n"
              "T {@symname} -20 -35 0 0 0.2 0.2 {}\nT {@name} -20 25 0 0 0.2 0.2 {layer=13}\n")
SHAPE_SYM = VERSION + SHAPE_BODY
# block.sch places Hefesto-drawn pin and resistor symbols of the case (M8 round 6): with xschem's system
# symbols the embedded block held xschem's graphics, which Hefesto's clean-room library draws differently (J-3).
PORT_SYM = ('G {{}}\nK {{type={kind}\nformat="*.{kind} @lab"\ntemplate="name=p1 lab={lab}"}}\nV {{}}\n'
            'S {{}}\nF {{}}\nE {{}}\nB 5 -2.5 -2.5 2.5 2.5 {{name=p dir={dir}}}\nL 4 -20 0 0 0 {{}}\n'
            'P 4 4 -30 -5 -20 0 -30 5 -30 -5 {{}}\nT {{@lab}} -35 -4 0 1 0.2 0.2 {{}}\n')
RES_SYM = (VERSION + 'G {}\nK {type=resistor\nformat="@name @pinlist @value"\ntemplate="name=R1 value=1k"}\n'
           'V {}\nS {}\nF {}\nE {}\nL 4 0 -30 0 -20 {}\nL 4 0 20 0 30 {}\nB 4 -5 -20 5 20 {}\n'
           'B 5 -2.5 -32.5 2.5 -27.5 {name=P dir=inout}\nB 5 -2.5 27.5 2.5 32.5 {name=M dir=inout}\n'
           'T {@name} 10 -10 0 0 0.2 0.2 {}\nT {@value} 10 0 0 0 0.2 0.2 {}\n')
BLOCK_SYMBOLS = {"block_in.sym": VERSION + PORT_SYM.format(kind="ipin", lab="IN", dir="in"),
                 "block_out.sym": VERSION + PORT_SYM.format(kind="opin", lab="OUT", dir="out"),
                 "block_res.sym": RES_SYM}
BLOCK_SCH = sch(lab(0, 0, "p1", "IN", "block_in.sym"), lab(200, 0, "p2", "OUT", "block_out.sym"),
                wire(0, 0, 100, 0, "lab=IN"), wire(100, 0, 100, -30), wire(100, 30, 100, 60, "lab=OUT"),
                wire(100, 60, 200, 60), wire(200, 60, 200, 0, "lab=OUT"),
                inst("block_res.sym", 100, 0, "name=R1 value=1k"),
                k="type=subcircuit\nformat=\"@name @pinlist @symname\"\ntemplate=\"name=x1\"")
RT05 = sch(inst("shape.sym", 0, 0, "name=x1 embed=true") + "\n[\n" + VERSION + SHAPE_BODY + "]",
           inst("shape.sym", 200, 0, "name=x2"),
           inst("block.sch", 0, 200, "name=x3 embed=true"),
           inst("block.sch", 300, 200, "name=x4"))

# SCHEM-RT-06: malformed input (the "Unknown record skipped", "Truncated wire", "Out-of-range layer"
# scenarios), a comment line, and an unterminated brace string at the end of the file.
RT06 = sch("Z 1 2 {a\nb} 3", "# a comment record", "N 0 0 10", "N 0 10 20 10 {}", "L 30 0 0 10 10 {}",
           "L 4 0 0 10 10 {}", res(0, 100, "name=R1 value=1k")) + "N 0 0 10 0 {lab=A\n"

# SCHEM-RT-08: no version record ("Missing version means 1.0", "Leading instance record").
RT08A = "K {}\nC {res} 0 0 0 0 {name=R1}\nC {capa} 100 0 0 0 {name=C1}\n"
RT08B = "C {res} 0 0 0 0 {name=R1}\nC {capa} 100 0 0 0 {name=C1}\n"

# SCHEM-PR-01: property strings ("Property strings" scenarios and the extra strings of CASES.md).
PR01 = r'''# SCHEM-PR-01: xschem get_tok / subst_tok on property strings. One line per call: the call, then the
# result between brackets.
proc show {args} {
  if {[catch {set r [uplevel #0 $args]} err]} { set r "error: $err" }
  puts "[list {*}$args] -> \[$r\]"
}
set strings [list \
  {name=C4 m=1 device="tantalium capacitor"} \
  {a = 1;b=2} \
  {a=1;b=2} \
  {k="x y"} \
  {k=\"q\"} \
  {k} \
  {} \
  {name=p1} \
  {name=x1 value=1} \
  "type=nmos\nformat=\"@name\"" \
  "drc=\"f {@name\\}\""]
foreach s $strings {
  foreach key {name m device a b k type format drc value lab} {
    show xschem get_tok $s $key
    show xschem get_tok $s $key 1
    show xschem get_tok $s $key 2
  }
}
show xschem subst_tok {name=p1} lab VDD
show xschem subst_tok {name=p1 } lab VDD
show xschem subst_tok {} lab VDD
show xschem subst_tok {name=x1 value=1} value {.lib a b}
show xschem subst_tok {name=x1 value=1} name {a b}
show xschem subst_tok {name=x1 value=1 m=2} value {}
show xschem subst_tok {k name=x1} k 5
show xschem subst_tok {a=1;b=2} b 3
show xschem subst_tok "name=x1\nvalue=1" value 2
'''

# SCHEM-PR-02: instance names ("Copy of R1", "Vector instance copy").
PR02 = '''# SCHEM-PR-02: place res.sym twice, copy R1, place x1[3:0] and copy it, in an empty schematic.
proc names {} {
  set out {}
  for {set i 0} {$i < [xschem get instances]} {incr i} { lappend out [xschem getprop instance $i name] }
  return $out
}
xschem clear force schematic
xschem instance res.sym 0 0 0 0
puts "after first place: [names]"
xschem instance res.sym 100 0 0 0
puts "after second place: [names]"
xschem unselect_all
xschem select instance R1
xschem copy
xschem paste 200 0
puts "after copying R1: [names]"
xschem instance res.sym 0 200 0 0 {name=x1[3:0] value=1k}
puts "after placing x1\\[3:0\\]: [names]"
xschem unselect_all
xschem select instance {x1[3:0]}
xschem copy
xschem paste 200 200
puts "after copying x1\\[3:0\\]: [names]"
'''

# SCHEM-PR-03: pin order ("Sorted by sim_pinnumber", "Partial numbering").
PR03_FILES = {
    "pinsort.sym": subckt_symbol(["B sim_pinnumber=3", "A sim_pinnumber=1", "C sim_pinnumber=2"]),
    "pinsort.sch": chain_schematic(["A", "B", "C"]),
    "pinpart.sym": subckt_symbol(["B sim_pinnumber=2", "A"]),
    "pinpart.sch": chain_schematic(["A", "B"]),
    "pr03.sch": sch(*instance_rows([("pinsort.sym", "name=x1", 3), ("pinpart.sym", "name=x2", 2)],
                                   ["N1", "N2", "N3"])),
}

# SCHEM-PR-04: text substitution tokens ("Resistor label", "Escaped at sign", "Token ends at whitespace
# only", Q-SCHEM-26).
PR04_FILES = {"pr04.sch": sch(res(0, 0, "name=R7 value=4.7k"), res(100, 0, "name=X1 value=1"),
                              res(200, 0, "name=M1 W=2 L=1 value=2"))}
PR04 = r'''# SCHEM-PR-04: xschem translate on chosen instances; the instance is addressed by its index.
xschem load /work/input/pr04.sch
proc index_of {name} {
  for {set i 0} {$i < [xschem get instances]} {incr i} {
    if {[xschem getprop instance $i name] eq $name} { return $i }
  }
  return -1
}
proc show {name text} {
  if {[catch {set r [xschem translate [index_of $name] $text]} err]} { set r "error: $err" }
  puts "[list $name $text] -> \[$r\]"
}
foreach {name text} {
  R7 {@name=@value}
  X1 {a\@b @name}
  M1 {@W/@L}
  M1 {@W @L}
  R7 {%undef}
  R7 {@undef}
  R7 {@symname}
  R7 {@symname_ext}
  R7 {@#0:pinnumber}
  R7 {@#1:name}
  R7 {@@P}
} { show $name $text }
puts "no instance: [list [xschem translate -1 {@name %undef}]]"
'''

# SCHEM-PR-05: symbol references and the library search path ("Missing folder dropped").
PR05_FILES = {
    "libA/a.sym": subckt_symbol(["A"]),
    "libB/x.sym": subckt_symbol(["A"]),
    "x.sym": subckt_symbol(["A"]),
    "sub/x.sym": subckt_symbol(["A"]),
    "sub/top.sch": sch(inst("../x.sym", 0, 0, "name=x1"), inst("lib/x.sym", 0, 100, "name=x2")),
    "case.xschemrc": ("# SCHEM-PR-05: a search path with a missing folder, an alias and '.'.\n"
                      "set XSCHEM_LIBRARY_PATH \"/work/input/libA:/work/input/missing:/work/input/libB | lib:"
                      ".:${XSCHEM_SHAREDIR}/xschem_library\"\n"),
}
PR05 = '''# SCHEM-PR-05: abs_sym_path and rel_sym_path of library references, from a schematic in input/sub.
xschem load /work/input/sub/top.sch
puts "XSCHEM_LIBRARY_PATH: $XSCHEM_LIBRARY_PATH"
foreach ref {lib/x.sym ../x.sym devices/res.sym a.sym x.sym ./x.sym lib/missing.sym //lib//./x.sym} {
  if {[catch {set abs [abs_sym_path $ref]} err]} { set abs "error: $err" }
  if {[catch {set rel [rel_sym_path $abs]} err]} { set rel "error: $err" }
  puts "[list $ref] -> abs [list $abs] rel [list $rel]"
}
'''

# SCHEM-NL-01: a flat testbench with no ports (replaces xschem's GPL tests/SC_Test.sch, J-1): a source, a
# resistor, a capacitor and one code_shown.sym instance whose code has a trailing m=1 line (Q-SCHEM-22).
NL01_CODE = 'name=s1 only_toplevel=false value=".param m=1\n.tran 1n 1u\n.save all"'
NL01 = sch(inst("vsource.sym", 0, 0, "name=V1 value=5"), inst("gnd.sym", 0, 30, "name=l1 lab=0"),
           wire(0, -60, 0, -30), wire(0, -60, 100, -60), lab(0, -60, "l2", "VIN"),
           res(100, -30, "name=R1 value=1k m=1"), inst("capa.sym", 100, 30, "name=C1 m=1 value=1n"),
           inst("gnd.sym", 100, 60, "name=l3 lab=0"), lab(100, 0, "l4", "VOUT"),
           inst("code_shown.sym", 300, -100, NL01_CODE))

# SCHEM-NL-11 / NL-22: connectivity and net naming (Q-SCHEM-16, Q-SCHEM-29).
NL11 = sch(
    # two labels on one wire (a short), with a resistor pin on the wire's interior
    wire(0, 0, 100, 0), lab(0, 0, "l1", "A"), lab(100, 0, "l2", "B"), res(50, 30, "name=R1 value=1"),
    # T junction
    wire(200, 0, 300, 0), wire(250, 0, 250, 50), lab(200, 0, "l3", "T"), res(250, 80, "name=R2 value=2"),
    # crossing wires
    wire(400, 0, 500, 0), wire(450, -50, 450, 50), res(400, 30, "name=R3 value=3"), res(450, 80, "name=R4 value=4"),
    # floating resistor pins
    res(600, 0, "name=R5 value=5"),
    # a label named net1 and unlabeled wires
    wire(700, 0, 800, 0), lab(700, 0, "l4", "net1"), wire(700, 100, 800, 100), wire(700, 200, 800, 200),
    res(800, 130, "name=R6 value=6"), res(700, 130, "name=R7 value=7"),
    inst("gnd.sym", 0, 200, "name=l5 lab=0"))

# SCHEM-NL-12: line breaking (Q-SCHEM-20). Each element comes from a res.sym instance whose format is
# overridden; values are fields of ten characters.
TEN = " ".join(f"f{i:08d}" for i in range(1, 19))           # 18 fields, 197 characters
# Braces inside a brace string are escaped (schematic-file-format "Brace strings").
BRACED = " ".join(f"\\{{a{i:02d}*b{i:02d}\\}}" for i in range(1, 19))
NL12 = sch(
    res(0, 0, f'name=R1 value="{TEN}" format="@name @pinlist @value"'),
    res(100, 0, f'name=R2 value="{BRACED}" format="@name @pinlist @value"'),
    res(200, 0, 'name=R3 value="/a/very/long/path/' + "d" * 140 + '/models.lib" format=".include @value"'),
    res(300, 0, f'name=R4 value="{TEN}" format="* comment @value"'),
    res(400, 0, f'name=R5 value="x\'{TEN}" format="@name @pinlist @value"'),
    res(500, 0, f'name=R6 value="{TEN}" format="@name @pinlist @value"'),
    inst("gnd.sym", 0, 100, "name=l1 lab=0"))

# SCHEM-NL-13: expr evaluation (Q-SCHEM-12).
NL13_EXPRS = ["expr(2-1)", "expr(2 - 1)", "expr(1e-3-1)", "expr_eng(1.5e-7)", "expr(W_N*2)",
              "expr('int((1 + 1)/2) * 1 / 1 * 0.29')", "expr_eng4(123456)", "expr(1/0)"]
NL13 = sch(*[res(100 * i, 0, f'name=R{i + 1} value=1 format="@name @pinlist {e}"')
             for i, e in enumerate(NL13_EXPRS)])

# SCHEM-NL-14: subcircuit definitions and schematic resolution (Q-SCHEM-27).
NL14_FILES = {
    "missing.sym": subckt_symbol(["A", "B"]),
    "withdef.sym": subckt_symbol(["A", "B"], k_extra='\nspice_sym_def=".include x.spice"'),
    "stopped.sym": subckt_symbol(["A", "B"], k_extra="\nspice_stop=true"),
    "stopped.sch": chain_schematic(["A", "B"]),
    "ignored.sym": subckt_symbol(["A", "B"], k_extra="\ndefault_schematic=ignore"),
    "ignored.sch": chain_schematic(["A", "B"]),
    "nl14.sch": sch(*instance_rows([("missing.sym", "name=x1", 2), ("withdef.sym", "name=x2", 2),
                                    ("stopped.sym", "name=x3", 2), ("ignored.sym", "name=x4", 2)], ["N1", "N2"])),
}

# SCHEM-NL-15: an instance with its own schematic (Q-SCHEM-28).
NL15_FILES = {
    "amp.sym": subckt_symbol(["IN", "OUT"]),
    "amp.sch": chain_schematic(["IN", "OUT"], "1k"),
    "amp_fast.sch": chain_schematic(["IN", "OUT"], "100"),
    "nl15.sch": sch(*instance_rows([("amp.sym", "name=x1", 2), ("amp.sym", "name=x2 schematic=amp_fast.sch", 2)],
                                   ["A", "B"])),
}

# SCHEM-NL-16: one cell name from two libraries (Q-SCHEM-14).
NL16_FILES = {
    "libA/inv.sym": subckt_symbol(["A", "Y"]),
    "libA/inv.sch": chain_schematic(["A", "Y"], "1k"),
    "libB/inv.sym": subckt_symbol(["A", "Y"]),
    "libB/inv.sch": chain_schematic(["A", "Y"], "2k"),
    "nl16.sch": sch(*instance_rows([("libA/inv.sym", "name=x1", 2), ("libB/inv.sym", "name=x2", 2)], ["A", "B"])),
}

# SCHEM-NL-17: netlist options from a netlist_options.sym instance, and option uppercase_subckt.
NL17 = sch(inst("netlist_options.sym", 300, -100, "name=o1 bus_replacement_char=<> top_is_subckt=true"),
           lab(0, 0, "p1", "IN[1:0]", "ipin.sym"), wire(0, 0, 100, 0), res(100, 30, "name=R1[1:0] value=1k"),
           lab(100, 60, "p2", "OUT[1:0]", "opin.sym"))

# SCHEM-NL-18: device_model collection and order (five keys and one duplicate).
NL18_MODELS = [".model DA D (Is=1n)", ".model QN NPN (bf=100)", ".model NMA NMOS (level=1)",
               ".model PMA PMOS (level=1)", ".subckt zz a b", ".model DA D (Is=7n)"]
NL18 = sch(*[res(100 * i, 0, f'name=R{i + 1} value=1 device_model="{m}"') for i, m in enumerate(NL18_MODELS)])

# SCHEM-NL-19: bus taps (replaces xschem's GPL bus example, J-1). tap.sym is a Hefesto-drawn symbol of
# type bus_tap: pin 0 (the tap) at (0,-20), pin 1 (the bus) at (0,0).
TAP_SYM = (VERSION + 'G {}\nK {type=bus_tap\ntemplate="name=l1 lab=[0]"}\nV {}\nS {}\nF {}\nE {}\n'
           "L 4 0 -20 0 0 {}\nB 5 -2.5 -22.5 2.5 -17.5 {name=tap dir=inout}\n"
           "B 5 -2.5 -2.5 2.5 2.5 {name=bus dir=inout}\n"
           "T {@lab} 5 -15 0 0 0.2 0.2 {}\n")
NL19 = sch(
    lab(0, 0, "b1", "DATA[3:0]"), wire(0, 0, 500, 0, "bus=true"),
    lab(0, 300, "b2", "ADDR[7:0]"), wire(0, 300, 500, 300, "bus=true"),
    inst("tap.sym", 100, 0, "name=t1 lab=[3]"), res(100, -50, "name=R1 value=1"),
    inst("tap.sym", 200, 0, "name=t2 lab=2"), res(200, -50, "name=R2 value=2"),
    inst("tap.sym", 300, 0, "name=t3 lab=SPARE"), res(300, -50, "name=R3 value=3"),
    inst("tap.sym", 100, 300, "name=t4 lab=[5:4]"), res(100, 250, "name=R4[1:0] value=4"),
    inst("tap.sym", 200, 300, "name=t5 lab=[0]"), res(200, 250, "name=R5 value=5"),
    inst("gnd.sym", 0, 500, "name=l1 lab=0"))
NL19_FILES = {"tap.sym": TAP_SYM, "nl19.sch": NL19}

# SCHEM-NL-20: top-level port order ("Port order from symbol").
INV_SCH = sch(lab(0, 0, "p1", "Y", "opin.sym"), lab(0, 100, "p2", "A", "ipin.sym"), wire(0, 0, 0, 20),
              wire(0, 80, 0, 100), res(0, 50, "name=R1 value=1k"))
# xschem reads the case's rc file (--rcfile) for every schematic; Hefesto reads the xschemrc of each schematic's
# folder, so the two subfolders get the library path of input/xschemrc without a PDK (xschem never reads them).
FORWARD_RC = ("# Hefesto side only: the library path of the case's rc file.\n"
              "set XSCHEM_LIBRARY_PATH ${XSCHEM_SHAREDIR}/xschem_library/devices\n")
NL20_FILES = {"with/inv.sch": INV_SCH, "with/inv.sym": subckt_symbol(["A", "Y"]), "without/inv.sch": INV_SCH,
              "with/xschemrc": FORWARD_RC, "without/xschemrc": FORWARD_RC}

# SCHEM-SIM-03: simulator vector names through a hierarchy (xschem resolved_net).
SIM03_FILES = {
    "stage.sym": subckt_symbol(["A", "Y"]),
    "stage.sch": sch(lab(0, 0, "p1", "A", "ipin.sym"), wire(0, 0, 0, 20), res(0, 50, "name=R1 value=1k"),
                     wire(0, 80, 0, 100, "lab=MID"), lab(0, 100, "l1", "MID"), res(0, 130, "name=R2 value=1k"),
                     wire(0, 160, 0, 200), lab(0, 200, "p2", "Y", "opin.sym")),
    "tb.sch": sch(*instance_rows([("stage.sym", "name=x1", 2)], ["IN", "OUT"])),
}
SIM03 = '''# SCHEM-SIM-03: from inside x1, the resolved names of an internal net and of a port net.
xschem load /work/input/tb.sch
xschem netlist
xschem unselect_all
xschem select instance x1
puts "descend: [xschem descend]"
puts "sch_path: [xschem get sch_path]"
foreach net {MID A Y} {
  if {[catch {set r [xschem resolved_net $net]} err]} { set r "error: $err" }
  puts "resolved_net $net -> \\[$r\\]"
}
xschem go_back
'''

# SCHEM-CMD-01: the circuit of the "Script builds a divider" scenario, drawn as a file, netlisted by xschem.
CMD01 = sch(res(0, 0, "name=R1 value=1k"), res(0, 100, "name=R2 value=1k"), wire(0, 30, 0, 70),
            lab(0, -30, "l1", "IN"), lab(0, 130, "l2", "0"))
# SCHEM-CMD-02: the value of `xschem netlist` after a run that reports no error (Q-SCHEM-61, approved
# 2026-11-27: the success-path capture that pins it); netlist_dir is <work>/out (harness xschemrc).
CMD02 = 'xschem load /work/input/div.sch\nputs "netlist [xschem netlist]"\n'
CMD01_HEF = ("schematic new schematic div.sch\nschematic place res.sym 0 0\nschematic place res.sym 0 100\n"
             "schematic wire 0 30 0 70\nschematic label 0 -30 IN\nschematic label 0 130 0\n"
             "schematic netlist out/div.spice\n")

# SCHEM-RT-02: every .sch and .sym of the three PDK trees, loaded and saved twice.
RT02 = '''# SCHEM-RT-02: load and save every .sch and .sym of the three PDK xschem trees; save the saved file
# again and list the files whose second save differs from the first (design D16: listed, not failed),
# and, in changed.txt, the files whose first save differs from the PDK file.
proc walk {dir} {
  set out {}
  foreach f [lsort [glob -nocomplain -directory $dir -types f *.sch *.sym]] { lappend out $f }
  foreach d [lsort [glob -nocomplain -directory $dir -types d *]] { lappend out {*}[walk $d] }
  return $out
}
proc slurp {f} { set h [open $f rb]; set d [read $h]; close $h; return $d }
set roots {
  /pdk/sky130A/libs.tech/xschem
  /pdk/gf180mcuD/libs.tech/xschem
  /pdk/ihp-sg13g2/libs.tech/xschem
  /pdk/ihp-sg13g2/libs.ref/sg13g2_stdcell/sym/xschem
}
set differs [open /work/out/differs.txt w]
set changed [open /work/out/changed.txt w]
set count 0
foreach root $roots {
  set tag [string map {/pdk/ {} / _} $root]
  foreach f [walk $root] {
    set rel [string range $f [expr {[string length $root] + 1}] end]
    set ext [file extension $f]
    set kind [expr {$ext eq ".sym" ? "symbol" : "schematic"}]
    set first /work/out/first/$tag/$rel
    set second /work/out/second/$tag/$rel
    file mkdir [file dirname $first] [file dirname $second]
    incr count
    if {[catch {
      xschem load $f
      xschem saveas $first $kind
      xschem load $first
      xschem saveas $second $kind
    } err]} {
      puts $differs "error $tag/$rel: $err"
      continue
    }
    if {![file exists $first] || ![file exists $second]} {
      puts $differs "missing $tag/$rel"
    } else {
      if {[slurp $first] ne [slurp $second]} { puts $differs "differs $tag/$rel" }
      if {[slurp $f] ne [slurp $first]} { puts $changed "changed $tag/$rel" }
    }
  }
}
puts $differs "files $count"
close $differs
close $changed
'''

RT02_XSCHEM_STEPS = """      xschem load $f
      xschem saveas $first $kind
      xschem load $first
      xschem saveas $second $kind
"""
RT02_HEFESTO_STEPS = """      schematic open $f
      schematic save $first
      schematic close -discard
      schematic open $first
      schematic save $second
      schematic close -discard
"""


def rt02_hefesto() -> str:
    """The Hefesto side of SCHEM-RT-02: the same walk, each load and save through the schematic command."""
    return hefesto_paths(RT02).replace(RT02_XSCHEM_STEPS, RT02_HEFESTO_STEPS)


def specs() -> list[Spec]:
    S, G, I = "sky130-xschem", "gf180mcu-xschem", "ihp-xschem"
    out: list[Spec] = []

    # --- schematic-file-format: round trips -----------------------------------------------------------
    rel = "sky130_tests/not.sch"
    out.append(rt_spec("SCHEM-RT-01", FILE_FORMAT, ["Round-trip guarantee", "Canonical write order"],
                        "sky130 sky130_tests/not.sch loaded and saved, then the saved file loaded and saved again.",
                        [(pdk_path(S, rel), "not.sch", "schematic")],
                        [file_out("not.sch"), file_out("2-not.sch")], [S], [pdk_prov(S, rel)]))
    out.append(Spec("SCHEM-RT-02", FILE_FORMAT, ["Round-trip guarantee", "Brace strings", "Numeric fields"],
                    "Every .sch and .sym of the three PDK xschem trees loaded and saved twice; the files whose "
                    "second save differs are listed.",
                    [f"pdk:{s}:{VARIANT[s]}/libs.tech/xschem" for s in (S, G, I)]
                    + [f"pdk:{I}:ihp-sg13g2/libs.ref/sg13g2_stdcell/sym/xschem"],
                    [S, G, I], script=RT02, timeout_s=3600, hefesto_tcl=rt02_hefesto(),
                    outputs=[("differs.txt", "out/differs.txt", "bytes", []),
                             ("changed.txt", "out/changed.txt", "bytes", []),
                             ("first.digest", "derived:digest:out/first/**/*", "bytes", []),
                             ("second.digest", "derived:digest:out/second/**/*", "bytes", [])] + STREAMS))
    out.append(rt_spec("SCHEM-RT-03", FILE_FORMAT,
                        ["File kinds and character handling", "Line, box, arc and polygon records", "Numeric fields"],
                        "Hand-written file with CR-LF line ends, unordered line endpoints and box corners, and "
                        "re-formatted numbers.", [("/work/input/crlf.sch", "crlf.sch", "schematic")],
                        [file_out("crlf.sch"), file_out("2-crlf.sch")], files={"crlf.sch": RT03}))
    out.append(rt_spec("SCHEM-RT-04", FILE_FORMAT, ["Global property records"],
                        "Pre-1.2 symbol whose only property record is G {type=subcircuit ...}.",
                        [("/work/input/old.sym", "old.sym", "symbol")],
                        [file_out("old.sym"), file_out("2-old.sym")], files={"old.sym": RT04}))
    out.append(rt_spec("SCHEM-RT-05", FILE_FORMAT, ["Embedded symbols"],
                        "Hefesto-authored schematic with an embedded symbol (lines, boxes, arcs, polygons, texts), "
                        "a schematic used as a symbol marked embed=true, and a plain instance of each.",
                        [("/work/input/embed.sch", "embed.sch", "schematic")],
                        [file_out("embed.sch"), file_out("2-embed.sch")],
                        files={"embed.sch": RT05, "shape.sym": SHAPE_SYM, "block.sch": BLOCK_SCH,
                               **BLOCK_SYMBOLS}))
    out.append(tcl_spec("SCHEM-RT-06", FILE_FORMAT, ["Record grammar", "Malformed input", "Layers"],
                        "Hand-written malformed file: unknown record with a two-line brace string, a comment, a "
                        "truncated wire, an out-of-range layer and an unterminated brace string at the end.",
                        "xschem load /work/input/bad.sch\nputs \"wires [xschem get wires]\"\n"
                        "puts \"instances [xschem get instances]\"\nxschem saveas /work/out/bad.sch schematic\n",
                        [file_out("bad.sch")], files={"bad.sch": RT06}))
    rel7 = "sky130_fd_pr/nfet_01v8.sym"
    out.append(rt_spec("SCHEM-RT-07", FILE_FORMAT, ["Version record and header text"],
                        "sky130 sky130_fd_pr/nfet_01v8.sym, whose version record carries a license header.",
                        [(pdk_path(S, rel7), "nfet_01v8.sym", "symbol")],
                        [file_out("nfet_01v8.sym"), file_out("2-nfet_01v8.sym")], [S], [pdk_prov(S, rel7)]))
    out.append(rt_spec("SCHEM-RT-08", FILE_FORMAT, ["Version record and header text"],
                        "Files with no version record: (a) first record K {}, (b) first record an instance "
                        "(Q-SCHEM-3).",
                        [("/work/input/a.sch", "a.sch", "schematic"),
                                       ("/work/input/b.sch", "b.sch", "schematic")],
                        [file_out("a.sch"), file_out("2-a.sch"), file_out("b.sch"), file_out("2-b.sch")],
                        files={"a.sch": RT08A, "b.sch": RT08B}))

    # --- properties, symbols and libraries ------------------------------------------------------------
    out.append(tcl_spec("SCHEM-PR-01", FILE_FORMAT, ["Property strings", "Boolean values"],
                        "xschem get_tok and subst_tok on the strings of the Property strings scenarios and more.",
                        PR01, []))
    out.append(tcl_spec("SCHEM-PR-02", SYMBOLS, ["Instance names"],
                        "Instance names after placing res.sym twice, copying R1, placing x1[3:0] and copying it.",
                        PR02, []))
    out.append(netlist_spec("SCHEM-PR-03", SYMBOLS, ["Pin order"],
                            "Subcircuit symbols with all pins numbered by sim_pinnumber (B=3, A=1, C=2) and with one "
                            "pin unnumbered, netlisted inside a top schematic.",
                            [Run("pr03", "/work/input/pr03.sch", "pr03")], [], ["hefesto"], PR03_FILES))
    out.append(tcl_spec("SCHEM-PR-04", SYMBOLS, ["Text substitution tokens"],
                        "xschem translate of @name=@value, a\\@b @name, @W/@L, %undef, @symname and @#0:pinnumber "
                        "on chosen instances (Q-SCHEM-26).", PR04, [], files=PR04_FILES))
    out.append(tcl_spec("SCHEM-PR-05", SYMBOLS, ["Symbol references", "Library search path"],
                        "A search path with a missing folder, an alias and '.'; abs_sym_path and rel_sym_path of "
                        "lib/x.sym, ../x.sym, devices/res.sym and others.", PR05, [], files=PR05_FILES))

    # --- netlisting -------------------------------------------------------------------------------------
    out.append(netlist_spec("SCHEM-NL-01", NETLISTING,
                            ["Netlist file structure", "Subcircuit body", "Element line post-processing"],
                            "Hefesto-authored flat testbench SC_Test.sch with no ports, a source, a resistor, a "
                            "capacitor and one code_shown.sym instance with a trailing m=1 line (Q-SCHEM-22).",
                            [Run("SC_Test", "/work/input/SC_Test.sch", "SC_Test")], [], ["hefesto"],
                            {"SC_Test.sch": NL01}))

    def pdk_netlist(id_, reqs, desc, pdk_set, rels, capability=NETLISTING):
        runs = [Run(Path(r).stem, pdk_path(pdk_set, r), Path(r).stem) for r in rels]
        return netlist_spec(id_, capability, reqs, desc, runs, [pdk_set], [pdk_prov(pdk_set, r) for r in rels])

    out.append(pdk_netlist("SCHEM-NL-02", ["Format string substitution", "expr evaluation",
                                           "Element line post-processing"],
                           "sky130 sky130_tests/test_inv.sch with the sky130A xschemrc (spiceprefix, corner tcleval).",
                           S, ["sky130_tests/test_inv.sch"]))
    out.append(pdk_netlist("SCHEM-NL-03", ["Hierarchical parameters", "Subcircuit definitions"],
                           "sky130 sky130_tests/passgate.sch, and gain_stage.sch, a testbench using passgate.sym.",
                           S, ["sky130_tests/passgate.sch", "sky130_tests/gain_stage.sch"]))
    out.append(pdk_netlist("SCHEM-NL-04", ["Bus and vector notation", "Element line post-processing", "Unnamed nets"],
                           "sky130 sky130_tests/adder_16bit.sch (buses and vector instances).",
                           S, ["sky130_tests/adder_16bit.sch"]))
    out.append(with_user_conf_mask(with_generators(pdk_netlist("SCHEM-NL-05", ["Subcircuit definitions"],
                           "sky130 sky130_tests/top.sch, hierarchical (order of the expanding symbol blocks).",
                           S, ["sky130_tests/top.sch"]))))
    nl06 = ["sky130_tests/test_lvs_ignore.sch", "sky130_tests/test_short_option.sch",
            "sky130_tests/test_format_override.sch"]
    runs06 = []
    for r in nl06:
        stem = Path(r).stem
        runs06.append(Run(f"{stem}-lvs_ignore0", pdk_path(S, r), stem, ["--tcl", "set lvs_ignore 0"],
                          out=f"{stem}-lvs_ignore0.spice"))
        runs06.append(Run(f"{stem}-lvs_ignore1", pdk_path(S, r), stem, ["--tcl", "set lvs_ignore 1"],
                          out=f"{stem}-lvs_ignore1.spice"))
    out.append(netlist_spec("SCHEM-NL-06", NETLISTING, ["Ignored and shorted objects", "Format string substitution"],
                            "sky130 test_lvs_ignore.sch, test_short_option.sch and test_format_override.sch with "
                            "lvs_ignore 0 and 1.", runs06, [S], [pdk_prov(S, r) for r in nl06]))
    out.append(pdk_netlist("SCHEM-NL-07", ["tcleval values", "PDK attribute conventions"],
                           "IHP sg13g2_tests dc_lv_nmos.sch, dc_res_temp.sch and tran_cap_cmomi.sch with the IHP "
                           "xschemrc (ev, ev7, cap_cmomi_C; Q-SCHEM-7).", I,
                           ["sg13g2_tests/dc_lv_nmos.sch", "sg13g2_tests/dc_res_temp.sch",
                            "sg13g2_tests/tran_cap_cmomi.sch"], SYMBOLS))
    out.append(pdk_netlist("SCHEM-NL-08", ["Device models"],
                           "IHP sg13g2_tests dc_hbt_13g2.sch and ac_mim_cap.sch (tcleval values, device models).", I,
                           ["sg13g2_tests/dc_hbt_13g2.sch", "sg13g2_tests/ac_mim_cap.sch"]))
    out.append(pdk_netlist("SCHEM-NL-09", ["PDK attribute conventions"],
                           "gf180mcu tests/test_nfet_03v3.sch and test_cap_mim_1f0fF.sch (quoted SPICE expressions).",
                           G, ["tests/test_nfet_03v3.sch", "tests/test_cap_mim_1f0fF.sch"], SYMBOLS))
    lvs = ["--tcl", "set lvs_netlist 1; set lvs_ignore 1"]
    nl10 = [(S, "sky130_tests/not.sch"), (I, "sg13g2_tests/dc_logic_not.sch"), (G, "tests/test_nfet_03v3.sch")]
    out.append(netlist_spec("SCHEM-NL-10", NETLISTING, ["LVS netlist mode"],
                            "LVS mode (lvs_netlist 1, lvs_ignore 1) of sky130 not.sch, IHP dc_logic_not.sch and "
                            "gf180mcu test_nfet_03v3.sch (*.PININFO, lvs_format).",
                            [Run(Path(r).stem, pdk_path(s, r), Path(r).stem, lvs, pdk=VARIANT[s],
                                 out=f"{Path(r).stem}-lvs.spice") for s, r in nl10],
                            [S, I, G], [pdk_prov(s, r) for s, r in nl10]))
    out.append(netlist_spec("SCHEM-NL-11", NETLISTING,
                            ["Connection geometry", "Net naming order", "Unnamed nets", "Errors and warnings"],
                            "Hand-written: two labels on one wire, a T junction, crossing wires, a pin on a wire "
                            "interior, floating resistor pins, a label net1 and unlabeled wires (Q-SCHEM-16).",
                            [Run("nl11", "/work/input/nl11.sch", "nl11")], [], ["hefesto"], {"nl11.sch": NL11}))
    out.append(netlist_spec("SCHEM-NL-12", NETLISTING, ["Line breaking"],
                            "Hand-written: a 200-character device line, one with {...} expressions, a long .include, "
                            "a long * comment, an unbalanced ' followed by a long line (Q-SCHEM-20).",
                            [Run("nl12", "/work/input/nl12.sch", "nl12")], [], ["hefesto"], {"nl12.sch": NL12}))
    out.append(netlist_spec("SCHEM-NL-13", NETLISTING, ["expr evaluation"],
                            "Hand-written formats: expr(2-1), expr(2 - 1), expr(1e-3-1), expr_eng(1.5e-7), "
                            "expr(W_N*2), expr('int((1 + 1)/2) * 1 / 1 * 0.29') and more (Q-SCHEM-12).",
                            [Run("nl13", "/work/input/nl13.sch", "nl13")], [], ["hefesto"], {"nl13.sch": NL13}))
    out.append(netlist_spec("SCHEM-NL-14", NETLISTING, ["Subcircuit definitions", "Schematic resolution"],
                            "A subcircuit symbol with no schematic, one with spice_sym_def, one with spice_stop=true "
                            "and one with default_schematic=ignore (Q-SCHEM-27).",
                            [Run("nl14", "/work/input/nl14.sch", "nl14")], [], ["hefesto"], NL14_FILES))
    out.append(netlist_spec("SCHEM-NL-15", NETLISTING, ["Schematic resolution"],
                            "Two instances of amp.sym, one with schematic=amp_fast.sch (Q-SCHEM-28).",
                            [Run("nl15", "/work/input/nl15.sch", "nl15")], [], ["hefesto"], NL15_FILES))
    out.append(netlist_spec("SCHEM-NL-16", NETLISTING, ["Subcircuit definitions"],
                            "libA/inv.sym and libB/inv.sym both used (Q-SCHEM-14).",
                            [Run("nl16", "/work/input/nl16.sch", "nl16")], [], ["hefesto"], NL16_FILES))
    out.append(netlist_spec("SCHEM-NL-17", NETLISTING, ["Netlist options", "Bus and vector notation"],
                            "netlist_options.sym with bus_replacement_char=<> and top_is_subckt=true; then with "
                            "option uppercase_subckt as well.",
                            [Run("nl17", "/work/input/nl17.sch", "nl17", out="nl17-options.spice"),
                             Run("nl17-uppercase", "/work/input/nl17.sch", "nl17", ["--tcl", "set uppercase_subckt 1"],
                                 out="nl17-uppercase.spice")], [], ["hefesto"], {"nl17.sch": NL17}))
    out.append(netlist_spec("SCHEM-NL-18", NETLISTING, ["Device models"],
                            "Instances with five distinct device_model keys and one duplicate key.",
                            [Run("nl18", "/work/input/nl18.sch", "nl18")], [], ["hefesto"], {"nl18.sch": NL18}))
    out.append(netlist_spec("SCHEM-NL-19", NETLISTING, ["Bus taps"],
                            "Hefesto-authored bus schematic with bus_tap instances on a 4-bit and an 8-bit bus: single "
                            "bits, an all-digit lab, a plain name and a sub-range.",
                            [Run("nl19", "/work/input/nl19.sch", "nl19")], [], ["hefesto"], NL19_FILES))
    out.append(netlist_spec("SCHEM-NL-20", NETLISTING, ["Top-level port order"],
                            "inv.sch (ports Y, A) netlisted as top with top_is_subckt, with and without inv.sym "
                            "(pins A, Y) beside it.",
                            [Run("with-symbol", "/work/input/with/inv.sch", "inv", ["--tcl", "set top_is_subckt 1"],
                                 out="inv-with-symbol.spice"),
                             Run("without-symbol", "/work/input/without/inv.sch", "inv",
                                 ["--tcl", "set top_is_subckt 1"], out="inv-without-symbol.spice")],
                            [], ["hefesto"], NL20_FILES))
    out.append(with_user_conf_mask(with_generators(netlist_spec("SCHEM-NL-21", NETLISTING, ["Flat netlist"],
                            "sky130 sky130_tests/top.sch in flat mode (-f), compared electrically (Q-SCHEM-15); also "
                            "gain_stage.sch (passgate.sym inside), whose flat netlist has devices.",
                            [Run("top-flat", pdk_path(S, "sky130_tests/top.sch"), "top", ["-f"], out="top-flat.spice"),
                             Run("gain_stage-flat", pdk_path(S, "sky130_tests/gain_stage.sch"), "gain_stage", ["-f"],
                                 out="gain_stage-flat.spice")],
                            [S], [pdk_prov(S, "sky130_tests/top.sch"), pdk_prov(S, "sky130_tests/gain_stage.sch")],
                            comparator="spice-canonical"))))
    out.append(tcl_spec("SCHEM-NL-22", NETLISTING, ["Net naming order"],
                        "The SCHEM-NL-11 schematic netlisted, then saved: lab= on the wires (Q-SCHEM-29).",
                        "xschem load /work/input/nl11.sch\nputs \"netlist [xschem netlist]\"\n"
                        "xschem saveas /work/out/nl11-saved.sch schematic\n",
                        [file_out("nl11-saved.sch")], files={"nl11.sch": NL11}))
    nl23 = "sky130_tests/test_generators.sch"
    out.append(with_generators(pdk_netlist("SCHEM-NL-23", ["Symbol generators"],
                           "sky130 sky130_tests/test_generators.sch (Q-SCHEM-11).", S, [nl23], SYMBOLS)))

    # --- simulation integration ------------------------------------------------------------------------
    out += sim_specs()[:2]  # SCHEM-SIM-01/02, re-captured with results loaded (m9 task 3.9)
    out.append(tcl_spec("SCHEM-SIM-03", SIMULATION, ["Simulator vector names"],
                        "Hierarchical testbench: from inside x1, xschem resolved_net of an internal net and of a "
                        "port net.", SIM03, [file_out("tb.spice", ["schem-paths"])], files=SIM03_FILES))
    out.append(lvs_spec())
    out += sim_specs()[2:]  # the new SCHEM-SIM cases of m9 task 3.9
    out.append(Spec("SCHEM-CMD-01", COMMAND, ["Subcommand table"],
                    "Hefesto runs the divider script of the Subcommand table scenario; the reference is xschem's "
                    "netlist of the same circuit drawn as div.sch.", ["hefesto"], [], {"div.sch": CMD01},
                    [Run("div", "/work/input/div.sch", "div")],
                    outputs=[netlist_out("div.spice")] + STREAMS, hefesto=CMD01_HEF,
                    # The replay places div.sch in input/, as the capture's div.sch, so that input/xschemrc gives
                    # the library path and the sch_path line matches.
                    replay=CMD01_HEF.replace("schematic new schematic div.sch", "schematic new schematic input/div.sch")))
    out.append(tcl_spec("SCHEM-CMD-02", COMMAND, ["xschem compatibility command"],
                        "The result of xschem netlist after a run that reports no error (the success value of "
                        "Q-SCHEM-61), on the divider of SCHEM-CMD-01.",
                        CMD02, [netlist_out("div.spice")], files={"div.sch": CMD01}))
    return out


LVS01_SH = '''#!/bin/sh
# SCHEM-LVS-01 capture driver, generated by tools/golden/authoring/schem_cases.py (m8-schematic design D16).
# 1. xschem: LVS netlist of the Hefesto-drawn inv_1.sch. 2. Magic: extract sky130_fd_sc_hd__inv_1 for LVS.
# 3. netgen: compare the two with the PDK's setup file. Each step prints its exit status; the driver exits
# with the last non-zero.
status=0
mkdir -p out
step() {
  label=$1; shift
  echo "== $label"; echo "== $label" >&2
  "$@"; rc=$?
  echo "== $label: exit $rc"
  if [ "$rc" -ne 0 ]; then status=$rc; fi
}
step xschem xschem -q -x -r --rcfile /work/input/xschemrc -n -s -o /work/out \\
  --tcl 'set lvs_netlist 1; set lvs_ignore 1' /work/input/inv_1.sch
cd out
step magic magic -dnull -noconsole -T /work/input/sky130A.tech /work/input/extract.tcl
step netgen netgen -batch lvs "sky130_fd_sc_hd__inv_1.spice sky130_fd_sc_hd__inv_1" "inv_1.spice inv_1" \\
  /work/input/sky130A_setup.tcl lvs.out
cd ..
exit "$status"
'''

LVS01_TCL = '''# SCHEM-LVS-01: extract the sky130 inverter cell for LVS (Magic, in out/).
load /work/input/sky130_fd_sc_hd__inv_1.mag
extract do local
extract all
ext2spice lvs
ext2spice -o sky130_fd_sc_hd__inv_1.spice
quit -noprompt
'''


# --- simulation results (m9-lvs-simulation task 3.9, M8 spec team, xschem clean room spec side) --------------
#
# The SCHEM-SIM cases with results loaded. Each runs a shell driver (input/run.sh): xschem netlists the
# schematic, the image's ngspice (47-hefesto2) simulates it in /work/out with a .spiceinit holding the PDK's
# init commands and the model search path of the PDK ngspice data set (staged as an [[external]] input under
# input/pdk/; the IHP OSDI modules compiled by OpenVAF-reloaded), then xschem loads the results and prints
# what the case pins. Inputs are PDK files or Hefesto-authored; xschem's system symbols are referenced by name.
# The Hefesto side (replay.hef) needs task 16.2, so every new output is deferred to M9 (SIM_LATER).

def _ngspice_set(data_set: str, *paths: str) -> list[dict]:
    return [{"source": "pdk", "set": data_set, "path": p, "to": f"pdk/{p}"} for p in paths]


# The subsets of the ngspice data sets (scripts/fetch_pdk.py), staged under input/pdk/ at their own paths.
SIM_NGSPICE_SETS = {
    "sky130-xschem": _ngspice_set("sky130-ngspice", "sky130A/libs.tech/combined", "sky130A/libs.ref/sky130_fd_pr/spice"),
    "gf180mcu-xschem": _ngspice_set("gf180mcu-ngspice", "gf180mcuD/libs.tech/ngspice"),
    "ihp-xschem": _ngspice_set("ihp-ngspice", "ihp-sg13g2/libs.tech/ngspice", "ihp-sg13g2/libs.tech/verilog-a"),
}
IHP_MODULES = {"psp103": "psp103/psp103.va", "psp103_nqs": "psp103/psp103_nqs.va", "r3_cmc": "r3_cmc/r3_cmc.va",
               "mosvar": "mosvar/mosvar.va", "cap_cmomi": "cap_cmomi/cap_cmomi.va",
               "cap_cmomf": "cap_cmomf/cap_cmomf.va"}
# The .spiceinit of each PDK's runs (simulation-netlist-preparation descriptor table: init commands and model
# root), with IHP's sourcepath for its relative '.lib cornerMOSlv.lib' lines.
SIM_INIT = {
    "sky130-xschem": ["set ngbehavior=hsa"],
    "gf180mcu-xschem": ["set ngbehavior=hs"],
    "ihp-xschem": ["set ngbehavior=hsa", "set sourcepath = ( /work/input/pdk/ihp-sg13g2/libs.tech/ngspice/models )",
                   *(f"osdi /work/osdi/{m}.osdi" for m in IHP_MODULES)],
}
SKY130_MODELS_RC = ("# The models of the sky130-ngspice data set (staged under input/pdk), after the PDK's xschemrc.\n"
                    "set SKYWATER_MODELS /work/input/pdk/sky130A/libs.tech/combined\n")
SIM_DRIVER_HEAD = '''#!/bin/sh
# {id} capture driver, generated by {driver} (m9-lvs-simulation task 3.9).
# xschem netlists, the image's ngspice simulates in /work/out (its console in out/ngspice.txt), xschem loads
# the results and prints what the case pins. Exit status: the last non-zero step.
status=0
mkdir -p out /work/runs
: > out/ngspice.txt
run() {{
  label=$1; shift
  echo "== $label"; echo "== $label" >&2
  "$@"; rc=$?
  echo "== $label: exit $rc"
  if [ "$rc" -ne 0 ]; then status=$rc; fi
}}
# spice <label> <deck in /work/out> [<init line>...]: ngspice -b in /work/out with its .spiceinit. Its stdout
# and stderr share one log, so stdout is line-buffered (stdbuf -oL) and the lines keep the order ngspice wrote
# them, and norefvalue drops the 'Reference value' progress lines ngspice prints and flushes on a CPU-time
# timer: with a block-buffered stdout those flushes put stderr notes at a different place on each run.
spice() {{
  label=$1; deck=$2; shift 2
  {{ echo "set noaskquit"; echo "set nomoremode"; echo "set norefvalue"; for l in "$@"; do echo "$l"; done; }} \\
    > /work/out/.spiceinit
  (cd /work/out && HOME=/work/out stdbuf -oL ngspice -b "$deck") > "/work/runs/$label.log" 2>&1
  rc=$?
  echo "== $label: exit $rc"
  {{ echo "== $label: exit $rc"; sed 's|/work/|<work>/|g' "/work/runs/$label.log"; }} >> out/ngspice.txt
  rm -f /work/out/.spiceinit
}}
XS="xschem -q -x -r --rcfile /work/input/xschemrc"
'''
SIM_OSDI = '''# The IHP OSDI modules, compiled from the ihp-ngspice set's Verilog-A sources (Q-SIM-23 (a)).
mkdir -p /work/osdi
''' + "".join(f'openvaf-r -D__NGSPICE__ -o /work/osdi/{m}.osdi /work/input/pdk/ihp-sg13g2/libs.tech/verilog-a/{src} '
              f'> /work/runs/openvaf-{m}.log 2>&1 || echo "openvaf {m} failed"\n' for m, src in IHP_MODULES.items())
NGSPICE_LOG = ("ngspice.txt", "out/ngspice.txt", "bytes",
               [r"regex:(?m)^.*([Ee]lapsed|CPU time|[Tt]otal analysis time|[Dd]ate:).*$",
                # ngspice's transient progress fragments, whose number and place vary from run to run (verify
                # runs 46806285994, 46807781960), up to their carriage return, and blank lines; the text after
                # the carriage return stays (verify run 47812300397)
                "ngspice-progress"])

# Tcl helpers of the xschem passes: the text records of a schematic or symbol file (a 'T {text} ...' record is a
# Tcl list, completed over lines with 'info complete'), and the display value of a text: xschem translate, then,
# for a 'tcleval(...)' result, xschem's own tclpropeval2 of it (what a displayed tcleval text shows).
SIM_TCL_HELPERS = r'''proc file_texts {path} {
  set f [open $path]; set lines [split [read $f] \n]; close $f
  set out {}; set acc {}
  foreach line $lines {
    if {$acc eq {} && ![string match {T *} $line]} continue
    append acc $line \n
    if {[info complete $acc]} { lappend out [lindex $acc 1]; set acc {} }
  }
  return $out
}
proc shown {inst text} {
  if {[catch {xschem translate $inst $text} r]} { return "translate error: $r" }
  if {[string match {tcleval(*} $r]} {
    if {[catch {tclpropeval2 $r} v]} { return "tcleval error: $v" }
    return $v
  }
  return $r
}
proc probe {label script} {
  set code [catch {uplevel #0 $script} r]
  puts "$label -> [list $code $r]"
}
'''


def sim_shell(spec_id: str, steps: list[str], osdi: bool = False) -> str:
    return SIM_DRIVER_HEAD.format(id=spec_id, driver=DRIVER) + (SIM_OSDI if osdi else "") + "\n".join(steps) + \
        '\nexit "$status"\n'


def xs_netlist(label: str, path: str) -> str:
    return f"run {label} $XS -n -s -o /work/out {path}"


def xs_script(label: str, script: str) -> str:
    return f"run {label} $XS --script /work/input/{script}"


def spice_line(label: str, deck: str, pdk_set: str) -> str:
    return f"spice {label} {deck} " + " ".join(f"'{line}'" for line in SIM_INIT[pdk_set])


def raw_queries(path: str, what: str) -> str:
    """Tcl: raw_read of ``path`` (analysis ``what``) and every 'xschem raw' query of schematic-command."""
    return "\n".join([
        f'probe "raw_read {what}" {{xschem raw_read {path} {what}}}',
        *(f'probe "raw {q}" {{xschem raw {q}}}' for q in
          ("loaded", "rawfile", "sim_type", "vars", "datasets", "points", "points 0", "list"))]) + "\n"


SIM01_QUERY = SIM_TCL_HELPERS + """xschem load /pdk/ihp-sg13g2/libs.tech/xschem/sg13g2_tests/dc_lv_nmos.sch
""" + raw_queries("/work/out/dc_lv_nmos.raw", "op") + """probe "op i(vd)" {xschem raw value i(vd) 0}
probe "op v(g)" {xschem raw value g 0}
probe "op values i(vd)" {xschem raw values i(vd)}
""" + raw_queries("/work/out/dc_lv_nmos.raw", "dc") + """probe "dc points 1" {xschem raw points 1}
probe "dc value i(vd) 10 2" {xschem raw value i(vd) 10 2}
probe "dc values i(vd) 3" {xschem raw values i(vd) 3}
probe "raw_clear" {xschem raw_clear}
probe "raw loaded" {xschem raw loaded}
"""

SIM02_QUERY = SIM_TCL_HELPERS + """xschem load /pdk/sky130A/libs.tech/xschem/sky130_tests/test_inv.sch
probe "annotate_op" {xschem annotate_op /work/out/test_inv.raw}
probe "raw loaded" {xschem raw loaded}
probe "raw sim_type" {xschem raw sim_type}
for {set i 0} {$i < [xschem get instances]} {incr i} {
  set name [xschem getprop instance $i name]
  puts "$name: [list [xschem translate $i {@spice_get_voltage}]] [list [xschem translate $i {@spice_get_current}]]"
}
foreach node {z[6] y[6] vcc} {
  probe "get_voltage $node" [list ngspice::get_voltage $node]
}
"""

# Device placement (SCHEM-SIM-04..07): each symbol of the case's globs is placed with an instance name, a
# lab_pin at each of its pins (pin box centres of its B 5 records) naming the net of the pin's first letter, and
# the annotator symbols with ref=<the first device>; the schematic is saved and netlisted. Pass 1 also prints the
# device-parameter vectors the texts name ('SAVE <vector>'), which run.sh turns into .save lines.
PLACE_TCL = r'''proc pins_of {path} {
  set f [open $path]; set t [read $f]; close $f
  set out {}
  foreach {all x1 y1 x2 y2 props} [regexp -all -inline -line {^B 5 (\S+) (\S+) (\S+) (\S+) \{(.*)} $t] {
    if {[regexp {name=([^ \}]+)} $props -> n]} {
      lappend out [list $n [expr {($x1 + $x2) / 2.0}] [expr {($y1 + $y2) / 2.0}]]
    }
  }
  return $out
}
proc net_of {kind pin} {
  set c [string toupper [string index $pin 0]]
  set map [expr {$kind eq "bip" ? {C c B b} : {D d G g}}]
  if {[dict exists $map $c]} { return [dict get $map $c] }
  return 0
}
set placed {}
set k 0
set libroot "/pdk/$env(PDK)/libs.tech/xschem/"
proc place {path kind name} {
  global k placed libroot
  set sym [string range $path [string length $libroot] end]
  set x [expr {$k * 400}]
  xschem instance $sym $x 0 0 0 "name=$name"
  foreach pin [pins_of $path] {
    lassign $pin n px py
    incr k
    xschem instance lab_pin.sym [expr {$x + $px}] $py 0 0 "name=l$k lab=[net_of $kind $n]"
  }
  incr k
  lappend placed [list $name $path]
  puts "placed $name $sym"
}
proc first_match {pattern} {
  global libroot
  set found [lsort [glob -nocomplain $libroot$pattern]]
  if {$found eq {}} { puts "no symbol matches $pattern"; return {} }
  return [lindex $found 0]
}
proc vectors_of {text} {
  set text [string map {\\ {}} $text]
  return [regexp -all -inline {@[A-Za-z0-9_.]+\[[A-Za-z0-9_]+\]} $text]
}
'''


def place_pass1(name: str, devices: list[tuple[str, str, str]], annotators: list[tuple[str, str]]) -> str:
    """Pass 1: place ``devices`` (glob pattern under libs.tech/xschem, kind mos|bip, instance-name prefix; '*'
    in the pattern places every match), the annotators (pattern, ref), save /work/out/<name>.sch, netlist it and
    print the SAVE lines of every text."""
    lines = [SIM_TCL_HELPERS + PLACE_TCL, "xschem clear force schematic"]
    for pattern, kind, prefix in devices:
        lines.append(f'set n 0\nforeach path [lsort [glob -nocomplain ${{libroot}}{pattern}]] {{\n'
                     f'  if {{[string match *10v0_asym* $path]}} {{ puts "skipped [file tail $path]"; continue }}\n'
                     f'  incr n; place $path {kind} {prefix}$n\n}}\n'
                     f'if {{$n == 0}} {{ puts "no symbol matches {pattern}" }}')
    for pattern, ref in annotators:
        lines.append(f'set a [first_match {pattern}]\nif {{$a ne {{}}}} {{ '
                     f'xschem instance [string range $a [string length $libroot] end] 0 -400 0 0 '
                     f'"name=annot_{ref} ref={ref}"; puts "placed annot_{ref} $a"; lappend placed [list annot_{ref} $a] }}')
    lines += [f"xschem saveas /work/out/{name}.sch schematic", f"xschem load /work/out/{name}.sch",
              'puts "netlist [xschem netlist]"',
              "foreach p $placed {\n  lassign $p inst path\n  foreach t [file_texts $path] {\n"
              "    foreach v [vectors_of [xschem translate $inst $t]] { puts \"SAVE $v\" }\n  }\n}"]
    return "\n".join(lines) + "\n"


def place_pass2(name: str) -> str:
    """Pass 2: load the results of /work/out/<name>.raw (annotate_op) and print each placed text as shown."""
    return SIM_TCL_HELPERS + PLACE_TCL + f"""xschem load /work/out/{name}.sch
probe "annotate_op" {{xschem annotate_op /work/out/{name}.raw}}
probe "raw loaded" {{xschem raw loaded}}
for {{set i 0}} {{$i < [xschem get instances]}} {{incr i}} {{
  set inst [xschem getprop instance $i name]
  if {{[string match l* $inst]}} continue
  set sym [xschem getprop instance $i cell::name]
  set path $libroot$sym
  if {{![file exists $path]}} {{ puts "$inst: no symbol file $sym"; continue }}
  set j 0
  foreach t [file_texts $path] {{
    incr j
    puts "$inst text $j: [list [shown $i $t]]"
  }}
}}
"""


# The deck lines run.sh adds to a placed schematic's netlist (sources, PDK models, op and the raw file).
PLACE_DECK = {
    "sky130-xschem": ('.lib /work/input/pdk/sky130A/libs.tech/combined/sky130.lib.spice tt', "1.8", "0.9"),
    "gf180mcu-xschem": ('.include /work/input/pdk/gf180mcuD/libs.tech/ngspice/design.ngspice\n'
                        '.lib /work/input/pdk/gf180mcuD/libs.tech/ngspice/sm141064.ngspice typical\n'
                        '.lib /work/input/pdk/gf180mcuD/libs.tech/ngspice/sm141064.ngspice bjt_typical', "3.3", "1.2"),
    "ihp-xschem": (".lib cornerMOSlv.lib mos_tt\n.lib cornerHBT.lib hbt_typ", "1.2", "0.6"),
}


def place_tail(name: str, pdk_set: str) -> str:
    """The deck lines run.sh appends to a placed schematic's netlist: sources, PDK models, op, the raw file."""
    models, vd, vg = PLACE_DECK[pdk_set]
    return (f"* {name}: sources and models added to the placed schematic's netlist ({DRIVER})\n"
            f"Vd d 0 {vd}\nVg g 0 {vg}\nVc c 0 {vd}\nVb b 0 0.75\n{models}\n")


def place_steps(name: str, pdk_set: str) -> list[str]:
    return [f"run place sh -c '$0 \"$@\" | tee /work/runs/place.out' $XS --script /work/input/{name}-place.tcl",
            f"[ -f out/{name}.spice ] || echo '{name}.spice not written'",
            f"{{ grep -v -i '^\\.end *$' out/{name}.spice; cat /work/input/{name}-tail.cir; "
            f"printf '.control\\nsave all\\n'; sed -n 's/^SAVE /save /p' /work/runs/place.out; "
            f"printf 'op\\nwrite {name}.raw\\n.endc\\n.end\\n'; }} > out/{name}-deck.spice",
            spice_line("op", f"{name}-deck.spice", pdk_set), xs_script("annotate", f"{name}-annotate.tcl"),
            f"rm -f out/{name}.raw"]


def placed_spec(id_: str, description: str, pdk_set: str, devices, annotators, requirements: list[str]) -> Spec:
    name = id_.lower().replace("-", "_")
    libdir = {"sky130-xschem": "sky130_fd_pr", "gf180mcu-xschem": "gf180mcu_fd_pr", "ihp-xschem": "sg13g2_pr"}[pdk_set]
    return Spec(id_, SYMBOLS, requirements, description,
                ["hefesto", f"pdk:{pdk_set}:{VARIANT[pdk_set]}/libs.tech/xschem/{libdir}"], [pdk_set],
                {f"{name}-place.tcl": place_pass1(name, devices, annotators),
                 f"{name}-annotate.tcl": place_pass2(name), f"{name}-tail.cir": place_tail(name, pdk_set)},
                shell=sim_shell(id_, place_steps(name, pdk_set), osdi=pdk_set == "ihp-xschem"),
                outputs=[NGSPICE_LOG] + STREAMS,
                hefesto=f"# {id_}: the Hefesto side waits for m9 task 16.2 (operating-point annotation).\n",
                externals=list(SIM_NGSPICE_SETS[pdk_set]), timeout_s=1800)


# M9 R15 (task 16.1): the Hefesto side of SCHEM-SIM-01 netlists as before, then simulates the schematic through the
# embedded engine (`sim dut schematic`: its control block's two `write dc_lv_nmos.raw` become the job's op and dc
# plots, "Control block translation"), writes them in the reference's order into out/dc_lv_nmos.raw and runs the
# reference's xschem raw queries on that file. The deck's `.lib cornerMOSlv.lib` names the models folder of the PDK
# root, so the staged ihp-ngspice models are first copied into the replay's PDK root (the xschem set's copy).
SIM01_HEFESTO_RUN = """file copy [file join input pdk ihp-sg13g2 libs.tech ngspice] [file join pdk ihp-sg13g2 libs.tech]
sim testbench new sim01
sim pdk sg13g2
sim dut schematic pdk/ihp-sg13g2/libs.tech/xschem/sg13g2_tests/dc_lv_nmos.sch
set ::hv_job [sim run -wait]
sim export $::hv_job out/op.raw -format raw -plot op1
sim export $::hv_job out/dc.raw -format raw -plot dc1
set out [open out/dc_lv_nmos.raw wb]
foreach part {out/op.raw out/dc.raw} { set in [open $part rb]; fcopy $in $out; close $in; file delete $part }
close $out
"""


def sim01_replay(run: Run) -> str:
    lines = ["set status 0", *run_lines(run, "if {{[catch {{schematic netlist {out} -force}}]}} {{set status 10}}")]
    return "\n".join(lines) + "\n" + SIM01_HEFESTO_RUN + hefesto_work_paths(SIM01_QUERY) + "quit $status\n"


def sim_specs() -> list[Spec]:
    S, G, I = "sky130-xschem", "gf180mcu-xschem", "ihp-xschem"
    out = []
    sim01 = "sg13g2_tests/dc_lv_nmos.sch"
    out.append(Spec(
        "SCHEM-SIM-01", SIMULATION, ["Schematic circuit source", "Control block translation", "Results interchange with xschem"],
        "IHP dc_lv_nmos.sch: the deck xschem hands to ngspice, simulated by the image's ngspice with the ihp-ngspice "
        "models (OSDI psp103): the raw file (op and dc plots) and the op and dc values through xschem raw_read and "
        "the xschem raw queries.", [pdk_prov(I, sim01)], [I],
        {"dc_lv_nmos-query.tcl": SIM01_QUERY},
        shell=sim_shell("SCHEM-SIM-01", [
            xs_netlist("dc_lv_nmos", pdk_path(I, sim01)),
            "[ -f out/dc_lv_nmos.save ] || : > out/dc_lv_nmos.save",
            spice_line("simulate", "dc_lv_nmos.spice", I), xs_script("query", "dc_lv_nmos-query.tcl"),
            "rm -f out/dc_lv_nmos.save"], osdi=True),
        outputs=[netlist_out("dc_lv_nmos.spice"), ("dc_lv_nmos.raw", "out/dc_lv_nmos.raw", "raw-tolerance", []),
                 NGSPICE_LOG] + STREAMS,
        hefesto=default_hefesto([Run("dc_lv_nmos", pdk_path(I, sim01), "dc_lv_nmos")]),
        replay=sim01_replay(Run("dc_lv_nmos", pdk_path(I, sim01), "dc_lv_nmos")), requires_engine=True,
        externals=list(SIM_NGSPICE_SETS[I]), timeout_s=1800))
    out.append(Spec(
        "SCHEM-SIM-02", SIMULATION, ["Operating-point annotation", "Simulator vector names"],
        "sky130 test_inv.sch netlisted and simulated by the image's ngspice (sky130-ngspice combined models, the "
        "schematic's own control block); xschem annotate_op of its raw file, then xschem translate of the "
        "@spice_get_voltage and @spice_get_current texts and ngspice::get_voltage.", [pdk_prov(S, "sky130_tests/test_inv.sch")],
        [S], {"test_inv-query.tcl": SIM02_QUERY, "case.xschemrc": SKY130_MODELS_RC},
        shell=sim_shell("SCHEM-SIM-02", [
            xs_netlist("test_inv", pdk_path(S, "sky130_tests/test_inv.sch")),
            spice_line("simulate", "test_inv.spice", S), xs_script("annotate", "test_inv-query.tcl"),
            "rm -f out/test_inv.raw"]),
        outputs=[NGSPICE_LOG] + STREAMS,
        hefesto="# SCHEM-SIM-02: the Hefesto side waits for m9 task 16.2 (operating-point annotation).\n",
        externals=list(SIM_NGSPICE_SETS[S]), timeout_s=1800))
    out.append(placed_spec(
        "SCHEM-SIM-04", "gf180mcu gf180mcu_fd_pr/*fet*.sym placed at d/g/0/0 with labels, simulated (op, "
        "gf180mcu-ngspice typical) and annotated: every displayed text of each symbol (gm=, id= through to_eng and "
        "ngspice::get_node) after a real op run.", G, [("gf180mcu_fd_pr/*fet*.sym", "mos", "M")], [],
        ["tcleval values", "PDK attribute conventions"]))
    for id_, pdk_set, fet, bip in (("SCHEM-SIM-05", G, "gf180mcu_fd_pr/nfet_03v3.sym", "gf180mcu_fd_pr/*npn*.sym"),
                                   ("SCHEM-SIM-06", I, "sg13g2_pr/sg13_lv_nmos.sym", "sg13g2_pr/npn13G2.sym"),
                                   ("SCHEM-SIM-07", S, "sky130_fd_pr/nfet_01v8.sym", "sky130_fd_pr/npn_05v5*.sym")):
        spec = placed_spec(
            id_, f"{VARIANT[pdk_set]}: annotate_fet_params.sym (ref=M1 on {fet}) and annotate_bip_params.sym "
                 f"(ref=Q1 on the first of {bip}) after a real op run: the PDK procedures' texts (xschem raw value, "
                 "to_eng).", pdk_set, [(fet, "mos", "M"), (bip, "bip", "Q")],
            [("*/annotate_fet_params.sym", "M1"), ("*/annotate_bip_params.sym", "Q1")],
            ["tcleval values", "PDK attribute conventions"])
        if pdk_set == S:
            spec.files["case.xschemrc"] = SKY130_MODELS_RC
        out.append(spec)
    out.append(Spec(
        "SCHEM-SIM-08", COMMAND, ["xschem compatibility command"],
        "xschem raw <what> queries, raw_read (with and without a type), raw_clear, on the raw file of a Hefesto-authored "
        "deck (op, and a nested dc sweep giving three datasets), before and after loading.", ["hefesto"], [],
        {"sim08.cir": SIM08_DECK, "sim08-query.tcl": SIM08_QUERY, "sim08-hefesto.cir": SIM08_HEFESTO_DECK},
        shell=sim_shell("SCHEM-SIM-08", ["cp /work/input/sim08.cir /work/out/sim08.cir",
                                         "spice simulate sim08.cir", "rm -f out/sim08.cir",
                                         xs_script("query", "sim08-query.tcl")]),
        outputs=[("sim08.raw", "out/sim08.raw", "raw-tolerance", []), NGSPICE_LOG] + STREAMS,
        hefesto=hefesto_paths(SIM08_QUERY), replay=SIM08_HEFESTO_RUN + hefesto_work_paths(SIM08_QUERY),
        requires_engine=True))
    out.append(Spec(
        "SCHEM-SIM-09", COMMAND, ["xschem compatibility command"],
        "xschem simulate with a callback on a Hefesto-drawn divider (the 'Ngspice batch' simulator entry run in the "
        "foreground): the result of simulate, what the callback sees (raw loaded, raw_read of the run's raw file, "
        "v(out)) and the state after it.", ["hefesto"], [], {"sim09.sch": SIM09_SCH, "sim09-sim.tcl": SIM09_TCL},
        shell=sim_shell("SCHEM-SIM-09", [xs_script("simulate", "sim09-sim.tcl")]),
        outputs=[NGSPICE_LOG] + STREAMS,
        hefesto=hefesto_paths(SIM09_TCL), replay=hefesto_work_paths(SIM09_HEFESTO), requires_engine=True))
    out.append(Spec(
        "SCHEM-SIM-10", SYMBOLS, ["tcleval values"],
        "sky130 test_customplot.sch simulated by the image's ngspice (its control block writes delay.raw); then "
        "every text of the schematic as shown with the results loaded (the tabulate, to_eng and xschem raw text).",
        [pdk_prov(S, "sky130_tests/test_customplot.sch")], [S],
        {"customplot-query.tcl": SIM10_QUERY, "case.xschemrc": SKY130_MODELS_RC},
        shell=sim_shell("SCHEM-SIM-10", [
            xs_netlist("test_customplot", pdk_path(S, "sky130_tests/test_customplot.sch")),
            spice_line("simulate", "test_customplot.spice", S), xs_script("query", "customplot-query.tcl"),
            "rm -f out/*.raw"]),
        outputs=[NGSPICE_LOG] + STREAMS,
        hefesto="# SCHEM-SIM-10: the Hefesto side waits for m9 task 16.2 (results interchange, tabulate).\n",
        externals=list(SIM_NGSPICE_SETS[S]), timeout_s=1800))
    return out


SIM08_DECK = """* SCHEM-SIM-08 (Hefesto-authored): an op plot and a nested dc sweep (three datasets) in one raw file
V1 in 0 1.8
V2 b 0 0
R1 in out 1k
R2 out 0 2k
R3 b out 4k
.control
op
write sim08.raw
set appendwrite
dc V1 0 1 0.5 V2 0 1 0.5
write sim08.raw
.endc
.end
"""

SIM08_QUERY = SIM_TCL_HELPERS + """probe "raw loaded (nothing)" {xschem raw loaded}
probe "raw rawfile (nothing)" {xschem raw rawfile}
probe "raw vars (nothing)" {xschem raw vars}
probe "raw value (nothing)" {xschem raw value v(out) 0}
""" + raw_queries("/work/out/sim08.raw", "dc") + """probe "raw index v(out)" {xschem raw index v(out)}
probe "raw index out" {xschem raw index out}
probe "raw index nosuch" {xschem raw index nosuch}
probe "raw points 1" {xschem raw points 1}
probe "raw points 2" {xschem raw points 2}
probe "raw points 3" {xschem raw points 3}
probe "raw values v(out)" {xschem raw values v(out)}
probe "raw values v(out) 1" {xschem raw values v(out) 1}
probe "raw values v(out) -1" {xschem raw values v(out) -1}
probe "raw value v(out) 2" {xschem raw value v(out) 2}
probe "raw value v(out) 2 1" {xschem raw value v(out) 2 1}
probe "raw value V(OUT) 4" {xschem raw value V(OUT) 4}
probe "raw value v(out) 99" {xschem raw value v(out) 99}
probe "raw value nosuch 0" {xschem raw value nosuch 0}
probe "raw frob" {xschem raw frob}
probe "raw_read (no file)" {xschem raw_read}
probe "raw_read op" {xschem raw_read /work/out/sim08.raw op}
probe "raw sim_type" {xschem raw sim_type}
probe "raw points" {xschem raw points}
probe "raw value v(out) 0" {xschem raw value v(out) 0}
probe "raw_read (no type)" {xschem raw_read /work/out/sim08.raw}
probe "raw sim_type" {xschem raw sim_type}
probe "raw_read missing" {xschem raw_read /work/out/missing.raw}
probe "raw loaded" {xschem raw loaded}
probe "raw_clear" {xschem raw_clear}
probe "raw loaded" {xschem raw loaded}
probe "raw rawfile" {xschem raw rawfile}
"""

# M9 R13 (task 16.2): the Hefesto side of SCHEM-SIM-08 simulates the same circuit through the embedded engine. A
# simulation deck may not `write` (simulation-netlist-preparation, Q-SIM-9) and its `.control` section is removed
# (allowControl off), so the analyses are dot cards and `sim export` writes the two plots in the reference's order
# (op, then the dc sweep; ngspice's `run` does the dc first).
SIM08_HEFESTO_DECK = """* SCHEM-SIM-08 (Hefesto-authored): an op plot and a nested dc sweep (three datasets) in one raw file
V1 in 0 1.8
V2 b 0 0
R1 in out 1k
R2 out 0 2k
R3 b out 4k
.op
.dc V1 0 1 0.5 V2 0 1 0.5
.end
"""
SIM08_HEFESTO_RUN = """sim testbench new sim08
sim dut none input/sim08-hefesto.cir
set ::hv_job [sim run -wait]
sim export $::hv_job out/op.raw -format raw -plot op1
sim export $::hv_job out/dc.raw -format raw -plot dc1
set out [open out/sim08.raw wb]
foreach part {out/op.raw out/dc.raw} { set in [open $part rb]; fcopy $in $out; close $in; file delete $part }
close $out
"""

# SCHEM-SIM-09: a divider drawn with xschem's system symbols referenced by name (res.sym pins at (0,-30) and
# (0,30), as schematic-command's divider; vsource.sym and gnd.sym joined through labels) and a code block.
SIM09_SCH = sch(lab(0, -30, "l1", "in"), res(0, 0, "name=R1 value=1k"), lab(0, 30, "l2", "out"),
                lab(100, -30, "l3", "out"), res(100, 0, "name=R2 value=2k"), lab(100, 30, "l4", "0"),
                inst("vsource.sym", 200, 0, "name=V1 value=1.8"), lab(200, -30, "l5", "in"), lab(200, 30, "l6", "0"),
                inst("code_shown.sym", 300, 0, 'name=s1 only_toplevel=false value=".op"'))
SIM09_TCL = SIM_TCL_HELPERS + """set_sim_defaults
set sim(spice,default) 2
set sim(spice,2,fg) 1
set ::done 0
proc sim09_done {} {
  probe "callback raw loaded" {xschem raw loaded}
  probe "callback raw_read" {xschem raw_read /work/out/sim09.raw op}
  probe "callback v(out)" {xschem raw value v(out) 0}
  set ::done 1
}
xschem load /work/input/sim09.sch
probe "netlist" {xschem netlist}
probe "simulate" {xschem simulate sim09_done}
if {!$::done} { after 60000 {set ::done timeout}; vwait ::done }
puts "callback done: $::done"
probe "after raw loaded" {xschem raw loaded}
probe "after raw sim_type" {xschem raw sim_type}
"""

# M9 R13: the Hefesto side leaves out xschem's simulator settings (set_sim_defaults and the sim array, which
# Hefesto's embedded simulator ignores: schematic-simulation-integration "Simulation launchers").
SIM09_HEFESTO = SIM09_TCL.replace("set_sim_defaults\nset sim(spice,default) 2\nset sim(spice,2,fg) 1\n", "")
assert SIM09_HEFESTO != SIM09_TCL

SIM10_QUERY = SIM_TCL_HELPERS + """set path /pdk/sky130A/libs.tech/xschem/sky130_tests/test_customplot.sch
xschem load $path
foreach f [lsort [glob -nocomplain -tails -directory /work/out *.raw]] { puts "raw file $f" }
probe "raw_read delay.raw" {xschem raw_read /work/out/delay.raw}
probe "raw list" {xschem raw list}
set j 0
foreach t [file_texts $path] {
  incr j
  puts "text $j: [list [shown -1 $t]]"
}
foreach n {131e-6 0 1 -2.5e-12 1e3 1.234567e9 abc {}} { probe "to_eng $n" [list to_eng $n] }
probe "tabulate" {tabulate "W,Del\\n1,2.5e-9\\n10,3e-9" ,}
"""


def lvs_inverter() -> str:
    """inv_1.sch: the circuit of layout cell sky130_fd_sc_hd__inv_1 (ports A, Y, VGND, VNB, VPB, VPWR;
    nfet_01v8 W=0.65 L=0.15, pfet_01v8_hvt W=1 L=0.15), drawn with the PDK's device symbols.

    Device symbol pins: G at (-20, 0), B at (20, 0); nfet D at (20, -30) and S at (20, 30), pfet S at
    (20, -30) and D at (20, 30). M2 (pfet) sits at (200, -100), M1 (nfet) at (200, 100)."""
    fet = "L=0.15 W={w} nf=1 mult=1 model={model} spiceprefix=X"
    return sch(
        inst("sky130_fd_pr/pfet_01v8_hvt.sym", 200, -100, "name=M2 " + fet.format(w=1, model="pfet_01v8_hvt")),
        inst("sky130_fd_pr/nfet_01v8.sym", 200, 100, "name=M1 " + fet.format(w=0.65, model="nfet_01v8")),
        # Gates to A.
        wire(140, -100, 180, -100), wire(140, 100, 180, 100), wire(140, -100, 140, 0), wire(140, 0, 140, 100),
        wire(100, 0, 140, 0), lab(100, 0, "p1", "A", "ipin.sym"),
        # Drains to Y.
        wire(220, -70, 220, 0), wire(220, 0, 220, 70), wire(220, 0, 300, 0), lab(300, 0, "p2", "Y", "opin.sym"),
        # Sources and bodies to the supply and well ports.
        wire(220, -160, 220, -130), lab(220, -160, "p3", "VPWR", "iopin.sym"),
        wire(220, -100, 260, -100), lab(260, -100, "p4", "VPB", "iopin.sym"),
        wire(220, 130, 220, 160), lab(220, 160, "p5", "VGND", "iopin.sym"),
        wire(220, 100, 260, 100), lab(260, 100, "p6", "VNB", "iopin.sym"))


def lvs_spec() -> Spec:
    S = "sky130-xschem"
    mag = "sky130A/libs.ref/sky130_fd_sc_hd/mag/sky130_fd_sc_hd__inv_1.mag"
    setup = "sky130A/libs.tech/netgen/sky130A_setup.tcl"
    spec = Spec("SCHEM-LVS-01", SIMULATION,
                ["Schematic to layout cross-probing", "Schematic-driven LVS command"],
                "sky130 inverter: sky130_fd_sc_hd__inv_1 extracted by Magic against the xschem LVS netlist of the "
                "Hefesto-drawn inv_1.sch (the same circuit), compared by netgen with the PDK's setup file.",
                ["hefesto", pdk_prov(S, "sky130_fd_pr/nfet_01v8.sym"), pdk_prov(S, "sky130_fd_pr/pfet_01v8_hvt.sym"),
                 f"pdk:{S}:{setup}"], [S],
                {"inv_1.sch": lvs_inverter(), "extract.tcl": LVS01_TCL}, shell=LVS01_SH,
                outputs=[netlist_out("inv_1.spice"),
                         ("layout.spice", "out/sky130_fd_sc_hd__inv_1.spice", "bytes", []),
                         ("lvs.out", "out/lvs.out", "lvs-canonical", []),
                         # Magic's and netgen's banners carry the image build time and the host's file limit.
                         ("stdout.txt", "stdout", "bytes", ["schem-paths", r"regex:(?i)compiled on [^\n]*",
                                                            r"regex:rlim_cur=\d+"])] + STREAMS[1:],
                externals=[*common.SKY130_TECH_EXTERNALS,
                           {"source": "pdk", "path": mag, "to": "sky130_fd_sc_hd__inv_1.mag"},
                           {"source": "pdk", "set": S, "path": setup, "to": "sky130A_setup.tcl"}])
    spec.hefesto = ("schematic pdk sky130A\nschematic open input/inv_1.sch\n"
                    "schematic netlist out/inv_1.spice -lvs -lvsignore\nschematic close -discard\n")
    # M9 R9 (task 16.3): the replay also extracts the cell as extract.tcl does and runs schematic-driven LVS
    # (`schematic lvs`, which netlists inv_1.sch in memory) with the PDK's setup file into out/lvs.out.
    spec.replay = ("schematic pdk sky130A\nschematic open input/inv_1.sch\n"
                   "schematic netlist out/inv_1.spice -lvs -lvsignore\n"
                   "tech load input/sky130A.tech -noprompt\nload input/sky130_fd_sc_hd__inv_1.mag\n"
                   "extract path out\nextract do local\nextract all\next2spice lvs\n"
                   "ext2spice -o out/sky130_fd_sc_hd__inv_1.spice\n"
                   "schematic lvs -layout sky130_fd_sc_hd__inv_1 input/sky130A_setup.tcl out/lvs.out\n"
                   "schematic close -discard\n")
    return spec


# --- writing ----------------------------------------------------------------------------------------

def _toml_str(value: str) -> str:
    return '"' + value.replace("\\", "\\\\").replace('"', '\\"') + '"'


def _toml_list(values: list[str]) -> str:
    return "[" + ", ".join(_toml_str(v) for v in values) + "]"


def manifest(spec: Spec) -> str:
    if spec.script is not None:
        argv = [*XSCHEM, "--script", "/work/input/case.tcl"]
        hefesto_args = ["--no-log", "{input}/hefesto.tcl"]
        requires = ["xschem"]
    else:
        argv = ["sh", "/work/input/run.sh"]
        hefesto_args = ["--no-log", "{input}/replay.hef"]
        requires = ["schematic"]
    provenance = spec.provenance[0] if len(spec.provenance) == 1 else spec.provenance
    lines = [
        "# SPDX-License-Identifier: Apache-2.0",
        "# Copyright 2026 The Hefesto Authors",
        "#",
        f"# {spec.id} (SCHEM/CASES.md). Inputs only: expected/ is written by capture.py in CI",
        f"# (golden-capture.yml). Generated by {DRIVER}.",
        "",
        "schema = 1",
        f"id = {_toml_str(spec.id)}",
        f'area = "{AREA}"',
        f"capability = {_toml_str(spec.capability)}",
        f"requirements = {_toml_list(spec.requirements)}",
        'tool = "xschem"',
        f"description = {_toml_str(spec.description)}",
        f"provenance = {_toml_str(provenance) if isinstance(provenance, str) else _toml_list(provenance)}",
        "",
        "[reference]",
        f"argv = {_toml_list(argv)}",
        "allow_nonzero_exit = true",
    ]
    if spec.sets:
        lines.append(f"xschem_sets = {_toml_list(spec.sets)}")
    if spec.timeout_s:
        lines.append(f"timeout_s = {spec.timeout_s}")
    lines += ["", "[hefesto]", f"args = {_toml_list(hefesto_args)}", f"requires_commands = {_toml_list(requires)}"]
    if spec.requires_engine:
        lines.append("requires_engine = true")
    if spec.timeout_s:
        lines.append(f"timeout_s = {spec.timeout_s}")
    for ext in spec.externals:
        lines += ["", "[[external]]"] + [f"{k} = {_toml_str(v)}" for k, v in ext.items()]
    for name, source, comparator, masks in spec.outputs:
        lines += ["", "[[outputs]]", f"name = {_toml_str(name)}", f"source = {_toml_str(source)}",
                  f"comparator = {_toml_str(comparator)}", f"masks = {_toml_list(masks)}"]
    return "\n".join(lines) + "\n"


# The Hefesto side of a case runs in the replay's work folder (replay.py): the capture's container paths
# /work/<x> and /pdk/<variant> are <x> and pdk/<variant> there (the xschem sets are linked as pdk/), and out/,
# which the capture's run.sh and case.tcl create, is made first.
HEFESTO_PROLOGUE = "file mkdir out\n"
# The first line of a Tcl case's input/case.tcl: xschem writes into /work/out (the harness rc does not create
# it, so that the replay's evaluation of the rc stays inside its sandbox).
XSCHEM_PROLOGUE = "file mkdir /work/out\n"


def hefesto_paths(text: str) -> str:
    """``text`` with the container paths of the capture made relative to the replay's work folder."""
    return text.replace("/work/", "").replace("/pdk/", "pdk/")


def hefesto_work_paths(text: str) -> str:
    """``text`` with the capture's /work/<x> written [pwd]/<x>: the replay's work folder, which replay.py writes
    back as /work in the compared streams (xschem prints the absolute names it was given; M9 R13)."""
    return text.replace("/work/", "[pwd]/").replace("/pdk/", "pdk/")


def hefesto_script(body: str) -> str:
    """The Hefesto side of a case: the prologue, then ``body`` as one Tcl command whose result is empty.

    hefesto-cli prints the non-empty result of each top-level command of a script file (its console
    convention), which xschem's ``--script`` and ``run.sh`` never do: wrapped in ``if 1 {...}`` and ended by
    ``list``, the body prints only what it writes itself (``puts``), the Hefesto side of Q-SCHEM-46."""
    if not _braces_balanced(body):
        raise ValueError("a Hefesto-side script must have balanced braces")
    return HEFESTO_PROLOGUE + "if 1 {\n" + body + ("" if body.endswith("\n") else "\n") + "list\n}\n"


def _braces_balanced(text: str) -> bool:
    """Whether ``text`` can be the body of a braced Tcl word: braces nest, a backslash escapes the next character."""
    depth, escaped = 0, False
    for char in text:
        if escaped:
            escaped = False
            continue
        escaped = char == "\\"
        depth += {"{": 1, "}": -1}.get(char, 0)
        if depth < 0:
            return False
    return depth == 0


def input_files(spec: Spec) -> dict[str, str | bytes]:
    files: dict[str, str | bytes] = {"xschemrc": HARNESS_RC.read_text(encoding="utf-8"), **spec.files}
    if spec.script is not None:
        files["case.tcl"] = XSCHEM_PROLOGUE + spec.script
        files["hefesto.tcl"] = hefesto_script(spec.hefesto_tcl or hefesto_paths(spec.script))
    elif spec.shell is not None:
        files["run.sh"] = spec.shell
    else:
        files["run.sh"] = run_script(spec)
    if spec.hefesto:  # the scenario script (other tests read it); replay.hef is what the replay runs
        files["hefesto.hef"] = spec.hefesto
        files["replay.hef"] = hefesto_script(spec.replay or (default_replay(spec.runs) if spec.runs
                                                             else spec.hefesto))
    return files


def write_case(spec: Spec, root: Path = CASES_DIR) -> Path:
    case = root / spec.id
    if (case / "input").exists():
        shutil.rmtree(case / "input")
    (case / "input").mkdir(parents=True)
    (case / "case.toml").write_text(manifest(spec), encoding="utf-8")
    for rel, data in input_files(spec).items():
        target = case / "input" / rel
        target.parent.mkdir(parents=True, exist_ok=True)
        if isinstance(data, bytes):
            target.write_bytes(data)
        else:
            target.write_text(data, encoding="utf-8")
    return case


DEVIATION_BEGIN = "# --- SCHEM (generated by tools/golden/authoring/schem_cases.py --deviations) ---"
DEVIATION_END = "# --- end SCHEM ---"


# Q-SCHEM-60 (approved by the user 2026-11-27, option (a)): the diagnostics of a replayed case differ in text
# from xschem's. Hefesto prints its coded warnings (SCHEM-NET-009/010/011/015, SCHEM-FILE-001..003 with a
# file:line, SCHEM-LIB-006) and not xschem's ERC and loader lines ('Warning: open net:', 'Error: undriven
# node:', the '-----------<schematic>' separators, 'l_s_d(): Symbol not found:'). stderr.txt of these cases is
# an approved deviation; their files, exit status and stdout stay compared.
DIAG_REASON = ("its diagnostics differ in text from xschem's (Hefesto's coded SCHEM-* warnings against xschem's ERC "
               "and loader lines): approved deviation Q-SCHEM-60 for stderr.txt; the files, the exit status and "
               "stdout.txt stay compared, and the message texts are covered by the 'Errors and warnings' and "
               "'Malformed input' unit tests")
DIAG_CASES = ("SCHEM-NL-02", "SCHEM-NL-03", "SCHEM-NL-05", "SCHEM-NL-06", "SCHEM-NL-09", "SCHEM-NL-10",
              "SCHEM-NL-11", "SCHEM-NL-12", "SCHEM-NL-13", "SCHEM-NL-16", "SCHEM-NL-18", "SCHEM-NL-20",
              "SCHEM-NL-21", "SCHEM-NL-22", "SCHEM-RT-02", "SCHEM-RT-06", "SCHEM-SIM-03")

# Approved decisions that keep a case from matching xschem: case id -> (decisions, outputs that differ,
# reason). The entry stays after the case is replayed; it then keeps only the decided outputs and what
# REPLAYED_OPEN lists, and names those deferred outputs (deferred_outputs) so the decision does not cover
# them at the exit.
NGSPICE_CONSOLE_REASON = ("ngspice.txt is the console of the reference's `ngspice -b` run (its batch-mode lines, "
                          "`binary raw file`, `Note: Simulation executed from .control section`); Hefesto runs the "
                          "deck in its embedded engine, whose console is the job's log.txt (the shared library's "
                          "banner and notes): row R13-SIM-5")
DECIDED: dict[str, tuple[list[str], list[str], str]] = {
    "SCHEM-PR-05": (["Q-SCHEM-30"], ["stdout.txt", "stderr.txt"],
                    "./ and ../ references and the search-path element . resolve against the containing "
                    "schematic's folder, with warning SCHEM-LIB-001 (./x.sym -> /work/input/sub/x.sym, ../x.sym -> "
                    "/work/input/x.sym, no 'Symbol not found'); xschem resolves them against its start folder /work"),
    **{case_id: (["Q-SCHEM-60"], ["stderr.txt"], DIAG_REASON) for case_id in DIAG_CASES},
    "SCHEM-NL-14": (["Q-SCHEM-60", "Q-SCHEM-74"], ["stdout.txt", "stderr.txt"],
                    "its diagnostics differ in text from xschem's (Hefesto's coded SCHEM-* warnings against "
                    "xschem's ERC and loader lines): approved deviation Q-SCHEM-60 for stderr.txt; stdout.txt: "
                    "the has_included_subcircuit line names the included file resolved against the schematic's "
                    "folder (/work/input/x.spice) where xschem, started in /work, names /work/x.spice "
                    "(Q-SCHEM-74), so replay leaves stdout.txt uncompared; the files and the exit status stay "
                    "compared, and the rest of that line is checked by the unit test 'Included subcircuit file "
                    "missing' (tests/unit/schem/net/netlist_test.cpp)"),
    # Q-SCHEM-79 (recorded 2026-11-29 from accepted SR9-2); ci.yml run 46286845508: test_generators.spice,
    # stdout.txt and the exit status match.
    "SCHEM-NL-23": (["Q-SCHEM-79"], ["stderr.txt"],
                    "generator stderr ('tier node=VDD', 'tier node=VSS', 'res value=|100|') copied once per "
                    "generator run, a cached reference does not repeat it, where xschem repeats the three lines "
                    "for each of its three loads of the symbols (SR9-2)"),
    # Q-SCHEM-82 (records R9-SCHEM-3, approved 2026-12-02): the capture's consoles are Magic's, xschem's and
    # netgen's; layout.spice, inv_1.spice and the exit status replay (M9 R9, task 16.3).
    # M9 R13 (task 16.2): the Hefesto side runs the deck through the embedded engine (replay on the engine leg,
    # requires_engine); the raw file, stdout, stderr and the exit status replay.
    **{case_id: (["R13-SIM-5"], ["ngspice.txt"], NGSPICE_CONSOLE_REASON) for case_id in ("SCHEM-SIM-08", "SCHEM-SIM-09")},
    "SCHEM-LVS-01": (["Q-SCHEM-82"], ["stdout.txt", "stderr.txt"],
                     "schematic-driven LVS replays (layout.spice and inv_1.spice match); stdout.txt and stderr.txt "
                     "are the consoles of Magic, xschem and netgen (banners, extraction and netgen texts), which "
                     "hefesto-cli does not print"),
}

# Cases whose reference needs a later milestone: case id -> (milestone, reason). User decision of
# 2026-11-18: the simulation results of SCHEM-SIM-01/02 are M9's (the embedded simulator); m9 task 3.9 re-captured
# both with results loaded.
SIM_RESULTS_REASON = ("captured with simulation results loaded (m9-lvs-simulation task 3.9); the Hefesto side needs "
                      "m9 task 16.2 (operating-point annotation, embedded graphs, results interchange with xschem, "
                      "tabulate/to_eng pinned from these captures)")
SIM_GOLDEN_REASON = ("captured with simulation results loaded (m9-lvs-simulation task 3.9); xschem-compat ON copies the "
                     "xschem raw, raw_read and simulate results of the capture (R7-GOLDEN-1..3, M9 R10; unit tests on "
                     "the captured raw file), but replay.hef reads out/<case>.raw, which the Hefesto side does not "
                     "simulate yet (the deck through the embedded engine), and stderr adds xschem's exit-time "
                     "free_rawfile line")
LATER: dict[str, tuple[str, str]] = {
    # m9-lvs-simulation task 3.9: SCHEM-SIM-02 and the new SCHEM-SIM cases are captured with simulation results
    # loaded; the Hefesto side (operating-point annotation, embedded graphs, results interchange) is task 16.2.
    "SCHEM-SIM-02": ("M9", "re-captured with results loaded (m9 task 3.9): xschem annotate_op of test_inv.raw from a real "
                           "ngspice run with the sky130-ngspice models, then the @spice_get_voltage/@spice_get_current "
                           "texts and ngspice::get_voltage; operating-point annotation is m9 task 16.2"),
    **{case_id: ("M9", SIM_RESULTS_REASON) for case_id in (
        "SCHEM-SIM-04", "SCHEM-SIM-05", "SCHEM-SIM-06", "SCHEM-SIM-07", "SCHEM-SIM-10")},
    # Q-SCHEM-39, approved 2026-11-22.
    "SCHEM-LVS-01": ("M9", "schematic-driven LVS (lvs.out, the match result and the cross-probe map) needs the lvs-* "
                           "capabilities, which m8-schematic design D13 places in M9 (Q-SCHEM-39, approved 2026-11-22); "
                           "the captures are kept; M8 checks inv_1.spice (deferred_outputs)"),
}

# Outputs of a LATER case that an earlier milestone already checks: case id -> {output: milestone}.
# Q-SCHEM-39 (approved 2026-11-22): M8 keeps checking SCHEM-LVS-01's inv_1.spice netlist output.
LATER_OUTPUTS: dict[str, dict[str, str]] = {
    "SCHEM-LVS-01": {"inv_1.spice": "M8"},
}

M8_REASON = "hefesto-cli has no schematic reader, netlister or schematic/xschem command yet (m8-schematic sections 6-11)"

# Q-SCHEM-46 (approved 2026-11-25, option (b)): the capture drops xschem's driver text from stdout.txt and
# stderr.txt (goldenlib/schem_driver.py), so a replayed case compares its streams like any other output.

# Replayed cases whose other outputs still differ: case id -> (milestone, outputs, reason).
REPLAYED_OPEN: dict[str, tuple[str, list[str], str]] = {
    # m9 task 3.9: the deck still replays (SCHEM-NL-07 checks it too); the results do not until task 16.2.
    "SCHEM-SIM-01": ("M9", ["dc_lv_nmos.raw", "ngspice.txt", "stdout.txt", "stderr.txt", "exitcode.txt"],
                     "re-captured with results loaded (m9 task 3.9): the image's ngspice run with the ihp-ngspice "
                     "models and OSDI psp103 (dc_lv_nmos.raw, ngspice.txt) and the xschem raw_read/raw queries on "
                     "it (stdout.txt); since M9 R15 the Hefesto side simulates the schematic (sim dut schematic, "
                     "the sg13g2 OSDI modules of the engine leg) and runs the same queries; dc_lv_nmos.spice stays "
                     "compared"),
    # M9 R10 (task 16.3): SCHEM-LVS-01's lvs.out is compared with lvs-canonical (Q-LVS-2: pin rows compare as a
    # set), so the order of the top pair's final pin table no longer differs; stdout.txt and stderr.txt stay
    # decided (Q-SCHEM-82, DECIDED).
}

# Why a case not yet replayed still differs; the others keep M8_REASON. Empty since M8 round 10: SCHEM-NL-05
# and NL-23 replay once Q-SCHEM-73 (a) (approved 2026-11-29) substitutes the instance tokens into the sky130
# generator references.
PENDING: dict[str, str] = {}


def deviation_entry(spec: Spec) -> list[str]:
    """The deviations.toml lines of one case; none for a replayed case that matches the capture."""
    all_outputs = [o[0] for o in spec.outputs]
    decisions, decided, reason = DECIDED.get(spec.id, ([], [], ""))
    if spec.id in REPLAYED:  # only what REPLAYED_OPEN lists still differs, besides the decided outputs
        deferred, open_outputs, open_reason = REPLAYED_OPEN.get(spec.id, ("", [], ""))
        per_output: dict[str, str] = {}
    else:  # not replayed yet: every output differs, for the decision and for the missing feature
        deferred, open_reason = LATER.get(spec.id, ("M8", PENDING.get(spec.id, M8_REASON)))
        open_outputs = [name for name in all_outputs if name not in decided]
        per_output = LATER_OUTPUTS.get(spec.id, {})
    outputs = [name for name in all_outputs if name in decided or name in open_outputs]
    if not outputs:
        return []
    if not open_outputs:
        deferred = ""
    elif decisions:  # name the deferred outputs, so that the decision does not cover them at the exit
        per_output = {name: per_output.get(name, deferred) for name in open_outputs}
    reason = "; ".join(r for r in (reason, open_reason) if r)
    lines = [f"[{spec.id}]"]
    if decisions:
        lines.append(f"decisions = {_toml_list(decisions)}")
    if deferred:
        lines.append(f'deferred = "{deferred}"')
        lines += _deferred_outputs_line(per_output)
    return lines + [f"outputs = {_toml_list(outputs)}", f"reason = {_toml_str(reason)}", ""]


def _deferred_outputs_line(per_output: dict[str, str]) -> list[str]:
    if not per_output:
        return []
    pairs = ", ".join(f"{_toml_str(name)} = {_toml_str(milestone)}" for name, milestone in per_output.items())
    return [f"deferred_outputs = {{ {pairs} }}"]


def deviation_block(all_specs: list[Spec]) -> str:
    lines = [DEVIATION_BEGIN,
             "# A SCHEM case waits for the schematic workstreams of M8 (openspec/changes/m8-schematic,",
             "# sections 6-11) until it replays (schem_cases.REPLAYED); a replayed case has an entry only for",
             "# what schem_cases.REPLAYED_OPEN lists (the capture drops xschem's driver text from stdout.txt",
             "# and stderr.txt, Q-SCHEM-46). SCHEM-PR-05 keeps its approved decision",
             "# (schem_cases.DECIDED); the SCHEM-SIM results and SCHEM-LVS-01 are deferred to M9 (schem_cases.LATER);",
             "# M8 checks SCHEM-LVS-01's inv_1.spice (Q-SCHEM-39).", ""]
    for spec in all_specs:
        lines += deviation_entry(spec)
    lines.append(DEVIATION_END)
    return "\n".join(lines) + "\n"


# Cases whose file outputs and exit status match the capture (M8 round 5, tasks 8.4-8.6 and 10.1;
# SCHEM-SIM-01's deck in round 6; SCHEM-PR-01 and the xschem sides of NL-22 and RT-06 in round 7;
# SCHEM-PR-02 and SCHEM-PR-05 at the round-7 integration, with the Q-SCHEM-52 default search path;
# PR-05 keeps its Q-SCHEM-30 decision for stdout.txt and stderr.txt; SCHEM-PR-04 (`@@P` pin net) and
# SCHEM-SIM-03 (`xschem descend` 1/0, `xschem resolved_net`) in round 8; SCHEM-RT-05 (pin drawings of a
# schematic used as a symbol) at the round-8 integration; SCHEM-NL-21 (flat netlist rooted at the subcircuit
# named like the top, schematic-netlisting "Flat netlist" paragraph "Root of the flat netlist") at the round-9
# integration: top-flat.spice, gain_stage-flat.spice, stdout.txt and the exit status match; SCHEM-NL-05 and
# NL-23 in M8 round 10, with Q-SCHEM-73 (a) approved 2026-11-29 (generator references substituted per
# instance), which also makes NL-21's generator stderr lines match: NL-05 and NL-21 keep only approved
# Q-SCHEM-60 for stderr.txt, NL-14 approved Q-SCHEM-74 for its stdout.txt folder); SCHEM-SIM-08 and -09 in
# M9 R13 (task 16.2) on the engine leg: the raw file, stdout, stderr and the exit status match, ngspice.txt is
# decided (R13-SIM-5).
REPLAYED: frozenset[str] = frozenset({
    "SCHEM-CMD-01", "SCHEM-CMD-02", "SCHEM-LVS-01",
    "SCHEM-NL-01", "SCHEM-NL-02", "SCHEM-NL-03", "SCHEM-NL-04", "SCHEM-NL-05", "SCHEM-NL-06", "SCHEM-NL-07",
    "SCHEM-NL-08", "SCHEM-NL-09", "SCHEM-NL-10", "SCHEM-NL-11", "SCHEM-NL-12", "SCHEM-NL-13", "SCHEM-NL-14",
    "SCHEM-NL-15", "SCHEM-NL-16", "SCHEM-NL-17", "SCHEM-NL-18", "SCHEM-NL-19", "SCHEM-NL-20", "SCHEM-NL-21",
    "SCHEM-NL-22", "SCHEM-NL-23",
    "SCHEM-PR-01", "SCHEM-PR-02", "SCHEM-PR-03", "SCHEM-PR-04", "SCHEM-PR-05",
    "SCHEM-RT-01", "SCHEM-RT-02", "SCHEM-RT-03", "SCHEM-RT-04", "SCHEM-RT-05", "SCHEM-RT-06", "SCHEM-RT-07", "SCHEM-RT-08",
    "SCHEM-SIM-01", "SCHEM-SIM-03", "SCHEM-SIM-08", "SCHEM-SIM-09",
})


def write_deviations(all_specs: list[Spec], path: Path = DEVIATIONS) -> None:
    text = path.read_text(encoding="utf-8")
    block = deviation_block(all_specs)
    if DEVIATION_BEGIN in text:
        head, rest = text.split(DEVIATION_BEGIN, 1)
        tail = rest.split(DEVIATION_END, 1)[1].lstrip("\n")
        text = head + block + ("\n" + tail if tail else "")
    else:
        text = text.rstrip("\n") + "\n\n" + block
    path.write_text(text, encoding="utf-8")


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("--list", action="store_true", help="print the case ids")
    parser.add_argument("--deviations", action="store_true", help="rewrite the SCHEM block of deviations.toml")
    parser.add_argument("--dispatch", action="store_true", help="print the golden-capture.yml dispatch command")
    args = parser.parse_args(argv)
    all_specs = specs()
    if args.list:
        print("\n".join(s.id for s in all_specs))
        return 0
    if args.dispatch:
        cases = " ".join(f"tests/golden/{AREA}/cases/{s.id}" for s in all_specs)
        print(f'gh workflow run golden-capture.yml --ref <branch> -f mode=capture -f cases="{cases}"')
        return 0
    if args.deviations:
        write_deviations(all_specs)
        return 0
    for spec in all_specs:
        write_case(spec)
    print(f"wrote {len(all_specs)} SCHEM cases under {CASES_DIR.relative_to(REPO)}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
