#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The live cases of the ``librelane-fixtures`` job (openspec/changes/m10-digital-flow task 6.5, design D16).

CI only (Linux x86_64), after the fixture runs of ``job.py``. LibreLane runs inside the pinned image with no
network, started by ``hefesto-cli --flow-run --allow-external-flow`` through ``librelane_in_image.sh`` (a native
installation whose target runs ``librelane`` in the image with the design and PDK folders mounted at their own
paths, as the runner user):

DF-RUN-15  the Classic flow on ``spm`` (the image's example), launched by hefesto-cli; the run's ``hefesto-run.json``
           status is ``succeeded`` and its ``final/metrics.json`` equals the committed fixture's within the live
           tolerance (``digital-json:tol=1e-6/1e-9``, Q-DIGITAL-113 as raised by round 3).
DF-MS-09   the ``ldo`` package written by ``hefesto-cli --macro-export`` (a 40 x 40 um sky130A cell with two met2
           pins) consumed by a ``spm-user_project_wrapper`` variant: the SPM_example design with the package in
           ``MACROS`` (one instance, ``u_ldo``) and the instance in its Verilog; the run succeeds and Magic DRC and
           Netgen LVS report 0 (``magic__drc_error__count``, ``design__lvs_error__count``).

Subcommands (run from the repository root):

    live.py hefesto-pdk --root DIR             # job.py's PDK folder in the ciel layout (versions/, current, link)
    live.py copy-design SRC DST [--exclude F]  # a writable copy of an example design without runs/ and .hefesto/
    live.py ldo-cell OUT                       # ldo.mag and the sky130A technology files for --macro-export
    live.py ms09-variant DESIGN PACKAGE        # the SPM_example design with the ldo package and instance
    live.py check-run15 RUN_DIR FIXTURE_FINAL  # status and metrics against the fixture; JSON on stdout
    live.py check-ms09 RUN_DIR                 # status, Magic DRC and Netgen LVS metrics; JSON on stdout

Exit status of the checks: 0 when the case passes, 1 when it fails.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
GOLDEN = HERE.parent
sys.path.insert(0, str(GOLDEN))

from compare import compare_bytes  # noqa: E402
from job import pin  # noqa: E402

LIVE_TOLERANCE = "digital-json:tol=1e-6/1e-9"
MS09_METRICS = ("magic__drc_error__count", "design__lvs_error__count")
LDO_INSTANCE = "u_ldo"
LDO_LOCATION = [400, 400]  # um, inside the 600 x 600 um die of SPM_example
# A 40 x 40 um sky130A cell (magscale 1 2: 5 nm units) with an input and an output pin on met2 at two corners;
# FIXED_BBOX gives the macro its size.
LDO_MAG = """magic
tech sky130A
magscale 1 2
timestamp 0
<< metal2 >>
rect 0 0 200 200
rect 7800 7800 8000 8000
<< labels >>
rlabel metal2 s 0 0 200 200 0 en
port 1 nsew signal input
rlabel metal2 s 7800 7800 8000 8000 0 vout
port 2 nsew signal output
<< properties >>
string FIXED_BBOX 0 0 8000 8000
<< end >>
"""
LDO_INSTANCE_VERILOG = f"\n    // DF-MS-09: the Hefesto-exported ldo package (m10-digital-flow task 6.5)\n" \
                       f"    ldo {LDO_INSTANCE} (.en(wb_rst_i), .vout(ldo_vout));\n"


# --- set-up ------------------------------------------------------------------------------------------------------

def hefesto_pdk(root: Path, p: dict | None = None) -> Path:
    """Move ``root/<variant>`` to ``root/ciel/<family>/versions/<commit>/<variant>``, link it back and mark it
    current, as ciel and Hefesto's PDK manager lay a store out; LibreLane still finds ``root/<variant>``."""
    pdk = (p or pin())["pdk"]
    commit = pdk["release"].rsplit("-", 1)[-1]
    family_dir = root / "ciel" / pdk["family"]
    target = family_dir / "versions" / commit / pdk["variant"]
    link = root / pdk["variant"]
    if not target.is_dir():
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.move(str(link), str(target))
    if not link.is_symlink():
        os.symlink(Path("ciel") / pdk["family"] / "versions" / commit / pdk["variant"], link)
    (family_dir / "current").write_text(commit + "\n", encoding="ascii")
    return target


def copy_design(source: Path, target: Path, exclude: tuple[str, ...] = ()) -> None:
    """``source`` copied to ``target`` without ``runs/``, ``.hefesto/`` and ``exclude``, every copy writable by its
    owner: the examples come out of the image's read-only Nix store, and hefesto-cli (``.hefesto/``, ``runs/``) and
    ``ms09-variant`` write into the design folder."""
    shutil.copytree(source, target, dirs_exist_ok=True,
                    ignore=shutil.ignore_patterns("runs", ".hefesto", *exclude))
    for path in (target, *target.rglob("*")):
        if not path.is_symlink():
            path.chmod(path.stat().st_mode | 0o200)


def ldo_cell(out: Path, variant_dir: Path) -> None:
    """``out/ldo.mag`` and the variant's Magic technology files (``-T sky130A`` reads them from ``out``)."""
    out.mkdir(parents=True, exist_ok=True)
    (out / "ldo.mag").write_text(LDO_MAG, encoding="ascii")
    for tech in (variant_dir / "libs.tech" / "magic").glob("*.tech"):
        shutil.copy(tech, out / tech.name)


def add_port_and_instance(verilog: str) -> str:
    """SPM_example with an ``ldo_vout`` output and the ldo instance after its port list."""
    start = verilog.index("module SPM_example")
    port = verilog.index("input wb_clk_i,", start)
    verilog = verilog[:port] + "output ldo_vout,\n    " + verilog[port:]
    end_of_ports = verilog.index("\n);", port) + len("\n);")
    return verilog[:end_of_ports] + "\n" + LDO_INSTANCE_VERILOG + verilog[end_of_ports:]


def macro_entry(package: Path) -> dict:
    """The package's macro.json entry with its ``dir::`` paths below ``ldo/`` of the design."""
    entry = json.loads((package / "macro.json").read_text(encoding="utf-8"))["ldo"]
    moved = {view: [path.replace("dir::", "dir::ldo/", 1) for path in paths] for view, paths in entry.items()}
    moved["instances"] = {LDO_INSTANCE: {"location": LDO_LOCATION, "orientation": "N"}}
    return moved


def ms09_variant(design: Path, package: Path) -> dict:
    """Copy the package into ``design/ldo``, add it to config.json's MACROS (and ``IGNORE_DISCONNECTED_MODULES``:
    it has no power pins) and to SPM_example.v."""
    shutil.copytree(package, design / "ldo", dirs_exist_ok=True)
    config_path = design / "config.json"
    config = json.loads(config_path.read_text(encoding="utf-8"))
    config.setdefault("MACROS", {})["ldo"] = macro_entry(package)
    # The ldo cell has signal pins only: without this Checker.DisconnectedPins stops the flow ("u_ldo has no
    # power pins", golden-capture run 49732149068).
    ignored = config.setdefault("IGNORE_DISCONNECTED_MODULES", [])
    if "ldo" not in ignored:
        ignored.append("ldo")
    config_path.write_text(json.dumps(config, indent=4) + "\n", encoding="utf-8")
    verilog = design / "SPM_example.v"
    verilog.write_text(add_port_and_instance(verilog.read_text(encoding="utf-8")), encoding="utf-8")
    return config["MACROS"]["ldo"]


# --- checks ------------------------------------------------------------------------------------------------------

def run_status(run_dir: Path) -> str:
    try:
        return json.loads((run_dir / "hefesto-run.json").read_text(encoding="utf-8")).get("status", "")
    except (OSError, json.JSONDecodeError):
        return ""


def check_run15(run_dir: Path, fixture_final: Path) -> dict:
    status = run_status(run_dir)
    metrics = run_dir / "final" / "metrics.json"
    result = {"case": "DF-RUN-15", "status": status, "comparator": LIVE_TOLERANCE}
    if not metrics.is_file():
        return {**result, "pass": False, "difference": "no final/metrics.json"}
    outcome = compare_bytes((fixture_final / "metrics.json").read_bytes(), metrics.read_bytes(), LIVE_TOLERANCE)
    return {**result, "metrics_equal": outcome.equal, "difference": outcome.detail,
            "pass": status == "succeeded" and outcome.equal}


def check_ms09(run_dir: Path) -> dict:
    status = run_status(run_dir)
    try:
        metrics = json.loads((run_dir / "final" / "metrics.json").read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError):
        metrics = {}
    values = {name: metrics.get(name) for name in MS09_METRICS}
    placed = any(re.search(rf"\b{LDO_INSTANCE}\b ldo\b", p.read_text(errors="replace"))
                 for p in (run_dir / "final" / "def").glob("*.def"))
    return {"case": "DF-MS-09", "status": status, "metrics": values, "ldo_placed": placed,
            "pass": status == "succeeded" and placed and all(v == 0 for v in values.values())}


# --- command line ------------------------------------------------------------------------------------------------

def parse_args(argv: list[str]) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    sub = parser.add_subparsers(dest="command", required=True)
    sub.add_parser("hefesto-pdk").add_argument("--root", type=Path, required=True)
    copy = sub.add_parser("copy-design")
    copy.add_argument("source", type=Path)
    copy.add_argument("target", type=Path)
    copy.add_argument("--exclude", action="append", default=[])
    cell = sub.add_parser("ldo-cell")
    cell.add_argument("out", type=Path)
    cell.add_argument("--variant-dir", type=Path, required=True)
    variant = sub.add_parser("ms09-variant")
    variant.add_argument("design", type=Path)
    variant.add_argument("package", type=Path)
    run15 = sub.add_parser("check-run15")
    run15.add_argument("run_dir", type=Path)
    run15.add_argument("fixture_final", type=Path)
    sub.add_parser("check-ms09").add_argument("run_dir", type=Path)
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = parse_args(sys.argv[1:] if argv is None else argv)
    if args.command == "hefesto-pdk":
        print(hefesto_pdk(args.root))
        return 0
    if args.command == "copy-design":
        copy_design(args.source, args.target, tuple(args.exclude))
        return 0
    if args.command == "ldo-cell":
        ldo_cell(args.out, args.variant_dir)
        return 0
    if args.command == "ms09-variant":
        print(json.dumps(ms09_variant(args.design, args.package), indent=2))
        return 0
    result = check_run15(args.run_dir, args.fixture_final) if args.command == "check-run15" else \
        check_ms09(args.run_dir)
    print(json.dumps(result, indent=2))
    return 0 if result["pass"] else 1


if __name__ == "__main__":
    sys.exit(main())
