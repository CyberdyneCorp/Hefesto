# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Writes the template golden cases OPS-TPL-01..06 (openspec/changes/m13-operations task 17.1, design D19)
and ``tests/golden/OPS/CASES.md``.

Each case instantiates one round-1 built-in template (``assets/templates/<pdk>/<kind>/``, Q-TAPEOUT-149) as
``project new -template <kind> -pdk <pdk>@<pin> demo`` writes it, with the project name ``demo`` and the
pinned PDK version of ``scripts/fetch_pdk.py``, into the case's ``input/``. The C++ unit test
``tests/unit/ops/project/golden_inputs_test.cpp`` checks that ``project new`` writes exactly these bytes, so
the files the references read are the files the command produces. ``hefesto.project`` is not staged: no
reference reads it (its bytes are covered by the digest test of task 10.3).

The oracles run only in the capture image (golden-capture.yml, P-18):

* Magic 8.3.694 loads every ``.mag`` of the project with the PDK's tech file (staged from the pinned data set
  as ``input/tech``) and runs ``drc check; drc catchup``; ``input/layout.tcl`` writes the load status, the
  DRC total (``drc list count total``, which must be 0) and, for the analog block, the highest port index
  (4) to ``out/layout.txt``. ``input/run.sh`` exits 3 when Magic printed an error after the script started
  (``exitcode.txt`` is 0 for a clean load).
* xschem 3.4.8RC netlists every ``.sch`` (analog-block cases) with the PDK's ``xschemrc`` (``xschem_sets``)
  and the harness rc file of the SCHEM cases.

``[hefesto]`` runs ``input/replay.hef``: the same ``layout.tcl`` after ``tech load``, then ``schematic netlist``
of the same files, so the replay compares Hefesto's DRC and netlists with the references'.

Run ``python3 tools/golden/authoring/ops_cases.py`` to (re)write the cases and the inventory; ``--check``
lists the files that differ and exits 1 when there are any. Captured ``expected/`` directories are never
touched.
"""
from __future__ import annotations

import argparse
import json
import sys
from dataclasses import dataclass
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
GOLDEN = REPO / "tests" / "golden"
CASES = GOLDEN / "OPS" / "cases"
INVENTORY = GOLDEN / "OPS" / "CASES.md"
TEMPLATES = REPO / "assets" / "templates"
HARNESS_RC = REPO / "tools" / "golden" / "harness" / "schem" / "xschemrc"
HEADER = "# SPDX-License-Identifier: Apache-2.0\n# Copyright 2026 The Hefesto Authors\n"
DRIVER = "tools/golden/authoring/ops_cases.py"
CAPABILITY = "hefesto-onboarding-and-help"
REQUIREMENTS = ["Templates and example designs", "New-project command and atomic creation"]
PROJECT = "demo"

# The pinned PDK versions (scripts/fetch_pdk.py OPEN_PDKS_PIN and IHP_PIN; tests/unit/common/reference_data.hpp).
OPEN_PDKS_PIN = "5740c4a81c42f9fe4af5ef2ee258a99151053d28"
IHP_PIN = "5e6d592e4002946a4616f798c357f0f3c06cf3b6"


@dataclass(frozen=True)
class Pdk:
    variant: str
    data_set: str      # goldenlib/external.py PDK_SETS: the Magic tech files
    xschem_set: str    # the xschem data set of the analog-block cases
    pin: str


PDKS = (
    Pdk("sky130A", "sky130", "sky130-xschem", OPEN_PDKS_PIN),
    Pdk("gf180mcuD", "gf180mcu", "gf180mcu-xschem", OPEN_PDKS_PIN),
    Pdk("ihp-sg13g2", "ihp", "ihp-xschem", IHP_PIN),
)
KINDS = ("empty-layout", "analog-block")


@dataclass(frozen=True)
class TplCase:
    number: int
    pdk: Pdk
    kind: str

    @property
    def id(self) -> str:
        return f"OPS-TPL-{self.number:02d}"


def all_cases() -> list[TplCase]:
    cases = []
    for pdk in PDKS:
        for kind in KINDS:
            cases.append(TplCase(len(cases) + 1, pdk, kind))
    return cases


def substitute(text: str, pdk: Pdk) -> str:
    """The placeholders of Q-TAPEOUT-148, replaced as ``ops::templates::instantiate`` does (one pass)."""
    values = {"{name}": PROJECT, "{pdk}": pdk.variant, "{pdk_version}": pdk.pin}
    out, i = [], 0
    while i < len(text):
        for key, value in values.items():
            if text.startswith(key, i):
                out.append(value)
                i += len(key)
                break
        else:
            out.append(text[i])
            i += 1
    return "".join(out)


def project_files(case: TplCase) -> dict[str, bytes]:
    """The template's files as ``project new`` writes them (dest name -> bytes)."""
    root = TEMPLATES / case.pdk.variant / case.kind
    doc = json.loads((root / "template.json").read_text(encoding="utf-8"))
    files = {}
    for entry in doc["files"]:
        data = (root / entry["source"]).read_bytes()
        if entry.get("substitute", False):
            data = substitute(data.decode("utf-8"), case.pdk).encode("utf-8")
        files[substitute(entry["dest"], case.pdk)] = data
    return files


def mag_cells(case: TplCase) -> list[str]:
    return sorted(name[:-4] for name in project_files(case) if name.endswith(".mag"))


def schematics(case: TplCase) -> list[str]:
    return sorted(name[:-4] for name in project_files(case) if name.endswith(".sch"))


def layout_tcl(case: TplCase) -> str:
    ports = case.kind == "analog-block"
    lines = [f"# {case.id}: load every layout cell of the project, run DRC and record the result.",
             f"# Generated by {DRIVER}. Magic (input/magic.tcl) and hefesto-cli (input/replay.hef) source it",
             "# from the work directory after loading the PDK's tech file.",
             "puts \"== layout\"",
             "flush stdout",
             "set f [open out/layout.txt w]",
             f"foreach cell {{{' '.join(mag_cells(case))}}} {{",
             "    puts $f [list load $cell [catch {load input/$cell} msg]]",
             "    select top cell",
             "    drc check",
             "    drc catchup",
             "    puts $f [list drc $cell [drc list count total]]"]
    if ports:
        lines.append("    puts $f [list ports $cell [port last]]")
    lines += ["}", "close $f", ""]
    return "\n".join(lines)


def magic_tcl(case: TplCase) -> str:
    return (f"# {case.id}: Magic's driver (generated by {DRIVER}).\n"
            "source /work/input/layout.tcl\nquit -noprompt\n")


def run_sh(case: TplCase) -> str:
    v = case.pdk.variant
    lines = ["#!/bin/sh",
             f"# {case.id} capture driver, generated by {DRIVER} (m13-operations design D19).",
             "# 1. Magic loads every .mag of the project and runs DRC (input/layout.tcl writes out/layout.txt);",
             "#    an error Magic prints after the script started makes the driver exit 3.",
             "# 2. xschem netlists every .sch of the project with the PDK's xschemrc (analog-block cases).",
             "# Each step prints its exit status; the driver exits with the last non-zero.",
             "status=0",
             "mkdir -p out",
             "step() {",
             "  label=$1; shift",
             "  echo \"== $label\"; echo \"== $label\" >&2",
             "  \"$@\"; rc=$?",
             "  echo \"== $label: exit $rc\"",
             "  if [ \"$rc\" -ne 0 ]; then status=$rc; fi",
             "}",
             f"step magic sh -c 'magic -dnull -noconsole -T /work/input/tech/{v}.tech /work/input/magic.tcl "
             "</dev/null >/work/out/magic.log 2>&1'",
             "cat out/magic.log",
             "if sed -n '/^== layout$/,$p' out/magic.log | grep -i -q 'error'; then",
             "  echo '== magic printed an error after the script started' >&2",
             "  status=3",
             "fi",
             "rm -f out/magic.log"]
    for name in schematics(case):
        lines.append(f"step {name} env PDK={v} xschem -q -x -r --rcfile /work/input/xschemrc -n -s -o /work/out "
                     f"/work/input/{name}.sch")
    lines += ["exit \"$status\"", ""]
    return "\n".join(lines)


def replay_hef(case: TplCase) -> str:
    v = case.pdk.variant
    lines = ["file mkdir out", "if 1 {", f"tech load input/tech/{v}.tech -noprompt", "source input/layout.tcl"]
    names = schematics(case)
    if names:
        lines += ["set status 0", f"schematic pdk {v}"]
        for name in names:
            lines += [f"schematic open input/{name}.sch",
                      f"if {{[catch {{schematic netlist out/{name}.spice -force}}]}} {{set status 10}}",
                      "schematic close -discard"]
        lines.append("quit $status")
    lines += ["list", "}", ""]
    return "\n".join(lines)


def description(case: TplCase) -> str:
    what = ("its empty top cell" if case.kind == "empty-layout"
            else "its top cell (Magic load, DRC, four ports) and its schematic and testbench (xschem netlists)")
    return (f"{case.pdk.variant} {case.kind} template instantiated by project new as {PROJECT}: {what}.")


def toml_list(items: list[str]) -> str:
    return "[" + ", ".join(json.dumps(item) for item in items) + "]"


def case_toml(case: TplCase) -> str:
    v = case.pdk.variant
    analog = case.kind == "analog-block"
    provenance = ["hefesto", f"pdk:{case.pdk.data_set}:{v}/libs.tech/magic"]
    if analog:
        provenance.append(f"pdk:{case.pdk.xschem_set}:{v}/libs.tech/xschem")
    out = [HEADER + "#",
           f"# {case.id} (OPS/CASES.md). Inputs only: expected/ is written by capture.py in CI",
           f"# (golden-capture.yml). Generated by {DRIVER}.",
           "",
           "schema = 1",
           f"id = \"{case.id}\"",
           "area = \"OPS\"",
           f"capability = \"{CAPABILITY}\"",
           f"requirements = {toml_list(REQUIREMENTS)}",
           f"tool = \"{'xschem' if analog else 'magic'}\"",
           f"description = {json.dumps(description(case))}",
           f"provenance = {toml_list(provenance)}",
           "",
           "[reference]"]
    if not analog:
        out.append("script = \"input/run.sh\"")
    out += ["argv = [\"sh\", \"/work/input/run.sh\"]", "allow_nonzero_exit = true"]
    if analog:
        out.append(f"xschem_sets = [\"{case.pdk.xschem_set}\"]")
    out += ["", "[hefesto]", "args = [\"--no-log\", \"{input}/replay.hef\"]"]
    out.append("requires_commands = [\"schematic\"]" if analog else "requires_commands = []")
    out += ["", "[[external]]", "source = \"pdk\""]
    if case.pdk.data_set != "sky130":
        out.append(f"set = \"{case.pdk.data_set}\"")
    out += [f"path = \"{v}/libs.tech/magic\"", "to = \"tech\""]
    outputs = [("layout.txt", "out/layout.txt", "[]")]
    outputs += [(f"{name}.spice", f"out/{name}.spice", "[\"schem-paths\"]") for name in schematics(case)]
    outputs.append(("exitcode.txt", "exitcode", "[]"))
    for name, source, masks in outputs:
        out += ["", "[[outputs]]", f"name = \"{name}\"", f"source = \"{source}\"", "comparator = \"bytes\"",
                f"masks = {masks}"]
    return "\n".join(out) + "\n"


def case_xschemrc(case: TplCase) -> str:
    return (f"# {case.id}: no case-specific xschem setting (generated by {DRIVER}).\n")


def case_files(case: TplCase) -> dict[str, bytes]:
    """Every generated file of a case, relative to its directory."""
    files = {"case.toml": case_toml(case).encode()}
    inputs: dict[str, bytes] = {**project_files(case),
                                "layout.tcl": layout_tcl(case).encode(),
                                "magic.tcl": magic_tcl(case).encode(),
                                "run.sh": run_sh(case).encode(),
                                "replay.hef": replay_hef(case).encode()}
    if case.kind == "analog-block":
        inputs["xschemrc"] = HARNESS_RC.read_bytes()
    files.update({f"input/{name}": data for name, data in inputs.items()})
    return files


def inventory(cases: list[TplCase]) -> str:
    rows = "\n".join(
        f"| {c.id} | {c.pdk.variant} | `{c.kind}` | "
        + ("Magic load and DRC count of `demo.mag`" if c.kind == "empty-layout"
           else "Magic load, DRC count and port count of `demo.mag`; xschem netlists of `demo.sch` and `tb_demo.sch`")
        + " | " + ("`layout.txt`, `exitcode.txt`" if c.kind == "empty-layout"
                   else "`layout.txt`, `demo.spice`, `tb_demo.spice`, `exitcode.txt`") + " |"
        for c in cases)
    return f"""# OPS golden test-case inventory

Golden cases of the operations and onboarding change (`openspec/changes/m13-operations`, design D19), written by
`{DRIVER}` and captured only in CI by `.github/workflows/golden-capture.yml` (P-18). Capability
`{CAPABILITY}`, requirements "Templates and example designs" (the template half) and "New-project command and
atomic creation".

**Inputs.** Each OPS-TPL case holds the files `project new -template <kind> -pdk <pdk>@<pin> demo` writes for
one round-1 built-in template (`assets/templates/<pdk>/<kind>/`, Q-TAPEOUT-149): project name `demo`, the
pinned PDK versions of `scripts/fetch_pdk.py` (open_pdks/ciel `{OPEN_PDKS_PIN[:8]}` for sky130A and gf180mcuD,
IHP-Open-PDK `{IHP_PIN[:8]}` for ihp-sg13g2). `tests/unit/ops/project/golden_inputs_test.cpp` checks that the
command writes exactly these bytes. The PDK's Magic tech files are staged from the pinned data set as
`input/tech`; the analog-block cases mount the PDK's xschem data set (`xschem_sets`) and use the harness rc
file of the SCHEM cases (`input/xschemrc`).

**Oracles.** Magic 8.3.694 loads every `.mag` with no error (`input/run.sh` exits 3 when Magic prints an error
after the script started) and `drc check; drc catchup; drc list count total` is 0 (`input/layout.tcl` writes
`out/layout.txt`); for the analog block `port last` is 4 (IN, OUT, VDD, VSS). xschem 3.4.8RC (the M8 capture
image) netlists every `.sch`; the netlists are compared under the `schem-paths` mask. Hefesto replays the same
`layout.tcl` after `tech load` and netlists the same files with `schematic netlist` (`input/replay.hef`).

| ID | PDK | template | oracle | captures |
|---|---|---|---|---|
{rows}

Rounds 2 and 3 add OPS-TPL-07..15 (standard-cell and shuttle templates), OPS-EX-01..15, OPS-HELP-01..06 and
OPS-TUT-01..11 (design D19).
"""


def planned() -> dict[Path, bytes]:
    cases = all_cases()
    files: dict[Path, bytes] = {INVENTORY: inventory(cases).encode()}
    for case in cases:
        for rel, data in case_files(case).items():
            files[CASES / case.id / rel] = data
    return files


def stale_inputs(files: dict[Path, bytes]) -> list[Path]:
    """Files under a case's input/ that the generator no longer writes."""
    stale = []
    for case in all_cases():
        root = CASES / case.id / "input"
        if root.is_dir():
            stale += [p for p in sorted(root.rglob("*")) if p.is_file() and p not in files]
    return stale


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true", help="list the files that differ; write nothing")
    args = parser.parse_args()
    files = planned()
    differ = [p for p, data in files.items() if not p.is_file() or p.read_bytes() != data]
    stale = stale_inputs(files)
    if args.check:
        for path in differ + stale:
            print(path.relative_to(REPO))
        return 1 if differ or stale else 0
    for path in stale:
        path.unlink()
    for path in differ:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(files[path])
        if path.name == "run.sh":
            path.chmod(0o755)
    print(f"{len(differ)} file(s) written, {len(stale)} removed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
