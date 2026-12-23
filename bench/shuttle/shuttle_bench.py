#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Shuttle export throughput (m13-tapeout-shuttle design D15, task 12.1).

`hefesto-performance` "Shuttle export throughput". Each workload runs hefesto-cli on a
script pair in sky130A: a base script (technology and layout) and op scripts that add
one operation; the cost of an operation is op minus base (wall time, peak resident set
and, with --callgrind, callgrind instructions). Workloads:

  tt-export    a Tiny Tapeout 1x1 tile `tt_um_bench` with about 20 000 rectangles:
               `shuttle export tinytapeout-sky130A` (the build's default ports) against
               `gds write` + `lef write` of the same top (the views alone); the callgrind count
               leaves out the sign-off checklist run (SIGNOFF_TOGGLE, D15 "stub sign-off port") and
               the manifest hash (HASH_TOGGLE, Q-TAPEOUT-340: gated by the `hash` throughput instead);
  cf-export    a ChipFoundry `user_project_wrapper` holding 500 000 rectangles (an array of
               5 000 instances of a 100-rectangle cell): `shuttle export chipfoundry-caravel`
               against `gds write` + `lef write` + `def write`; peak RSS against those writes (Q-TAPEOUT-338);
  hash         the tt-export package with a 200 MB `docs/info.md` copied in: the extra cost of
               copying and hashing it (MANIFEST.sha256);
  zip          the same with `-zip`: the extra cost of the archive;
  validate     `shuttle validate` of the tt-export package;
  profiles     `shuttle profiles` (every built-in profile read and validated).

Gates (shuttle_gate.py): tt-export instructions <= 1.10 x the views; cf-export instructions
<= 1.10 x its views and peak RSS <= 1.2 x the views' (Q-TAPEOUT-338), both without the manifest hash;
hash >= 300 MB/s on the M3 Pro and >= 250 MB/s on the CI runner (Q-TAPEOUT-340); zip >= 50 MB/s;
validate <= 200 ms; profiles <= 20 ms. The other wall-time targets are set for the M3 Pro; on the CI
runner they are recorded, and the gate applies the recorded baseline + 2 % once one is recorded
(baseline.json), the D15 targets until then (instruction ratios always).

  python3 bench/shuttle/shuttle_bench.py --hefesto-cli build/linux-release/src/cli/hefesto-cli \\
      --pdk-root .cache/pdks [--callgrind] --json shuttle-bench.json

Exit status: 0 when every script ran, 1 when one failed, 2 on a setup error.
Owner: PERF (openspec/changes/m13-tapeout-shuttle/design.md D3).
"""

from __future__ import annotations

import argparse
import importlib.util
import json
import os
import platform
import re
import shutil
import subprocess
import sys
import tempfile
import time
from dataclasses import dataclass
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
PDK_VERSION_FILE = REPO / "bench" / "drc" / "drc_bench.py"
TIMEOUT_S = 3600
QUIT = "quit -noprompt\n"
BIG_FILE_BYTES = 200 * 1000 * 1000
WORKLOADS = ("tt-export", "cf-export", "hash", "zip", "validate", "profiles")


@dataclass
class Script:
    name: str
    text: str
    expect: str = ""  # a path relative to the work directory the script must write, or ""


def pdk_version() -> str:
    """The sky130 version the other benches pin (bench/drc/drc_bench.py PDK_VERSION, read only)."""
    spec = importlib.util.spec_from_file_location("hefesto_drc_bench", PDK_VERSION_FILE)
    module = importlib.util.module_from_spec(spec)
    sys.modules.setdefault("hefesto_drc_bench", module)
    spec.loader.exec_module(module)
    return str(module.PDK_VERSION)


def tech_dir(pdk_root: Path) -> Path:
    tech = pdk_root / "ciel" / "sky130" / "versions" / pdk_version() / "sky130A" / "libs.tech" / "magic"
    if not (tech / "sky130A.tech").is_file():
        raise FileNotFoundError(f"sky130A.tech not found under {tech} (run scripts/fetch_pdk.py sky130)")
    return tech


def stage_tech(tech: Path, work: Path) -> None:
    """Copies every *.tech file into `work`: sky130A.tech `include`s its part files (-cifout, -cifin, -drc,
    -extract) by name, so it is loaded by name from the script's directory, as the DRC bench does. Loaded by
    its absolute path, the includes are not found and every later command runs without a CIF/GDS style."""
    for path in tech.glob("*.tech"):
        shutil.copy(path, work / path.name)


def preamble() -> str:
    return "tech load sky130A.tech -noprompt\ndrc off\n"


def tt_layout() -> str:
    """`tt_um_bench`: 20 000 met1/met2 rectangles inside the 1x1 tile (161 x 111.52 um), in microns."""
    return ("load tt_um_bench\n"
            "for {set i 0} {$i < 100} {incr i} {\n"
            "  for {set j 0} {$j < 100} {incr j} {\n"
            "    set x [expr {2.0 + $i * 1.5}]\n    set y [expr {2.0 + $j * 1.0}]\n"
            "    box ${x}um ${y}um [expr {$x + 0.5}]um [expr {$y + 0.3}]um\n    paint metal1\n"
            "    box ${x}um [expr {$y + 0.5}]um [expr {$x + 0.3}]um [expr {$y + 0.8}]um\n    paint metal2\n"
            "  }\n}\n"
            "box 0um 0um 161um 111.52um\nproperty FIXED_BBOX [box values]\nselect clear\n")


def cf_layout() -> str:
    """`user_project_wrapper`: 5 000 instances of `unit` (100 rectangles) = 500 000 rectangles."""
    return ("load unit\n"
            "for {set i 0} {$i < 10} {incr i} {\n"
            "  for {set j 0} {$j < 10} {incr j} {\n"
            "    box [expr {$i * 2.0}]um [expr {$j * 2.0}]um [expr {$i * 2.0 + 1.0}]um [expr {$j * 2.0 + 1.0}]um\n"
            "    paint metal1\n"
            "  }\n}\n"
            "load user_project_wrapper\n"
            "box 0um 0um 20um 20um\ngetcell unit\n"
            "array 50 100\n"
            "box 0um 0um 2920um 3520um\nproperty FIXED_BBOX [box values]\nselect clear\n")


def info_yaml() -> str:
    pins = "".join(f"  {g}[{i}]: \"\"\n" for g in ("ui", "uo", "uio") for i in range(8))
    return ("project:\n  title: \"Bench\"\n  author: \"Hefesto\"\n  discord: \"\"\n  description: \"d\"\n"
            "  language: \"Verilog\"\n  clock_hz: 0\n  tiles: \"1x1\"\n  top_module: \"tt_um_bench\"\n"
            "  source_files:\n    - \"project.v\"\npinout:\n" + pins + "yaml_version: 6\n")


def write_project(project: Path, big: bool) -> None:
    (project / "docs").mkdir(parents=True, exist_ok=True)
    (project / "info.yaml").write_text(info_yaml(), encoding="utf-8")
    info = project / "docs" / "info.md"
    if not big:
        info.write_text("# bench\n", encoding="utf-8")
        return
    block = bytes(range(256)) * 4096  # 1 MiB, deterministic
    with info.open("wb") as out:
        written = 0
        while written < BIG_FILE_BYTES:
            chunk = block[: min(len(block), BIG_FILE_BYTES - written)]
            out.write(chunk)
            written += len(chunk)


def write_cf_project(project: Path) -> None:
    """The files the ChipFoundry profile copies, and a gate-level netlist with the two required supplies."""
    files = {"verilog/gl/user_project_wrapper.v": "module user_project_wrapper (inout vccd1, inout vssd1);\nendmodule\n",
             "verilog/rtl/user_defines.v": "`define USER_CONFIG_GPIO_5_INIT 10'h1803\n",
             "README.md": "# bench\n", "LICENSE": "Apache-2.0\n"}
    for rel, text in files.items():
        (project / rel).parent.mkdir(parents=True, exist_ok=True)
        (project / rel).write_text(text, encoding="utf-8")


def tt_export(out: str, project: str, extra: str = "") -> str:
    return f"shuttle export tinytapeout-sky130A {out} -top tt_um_bench -slot 1x1 -project {project}{extra}\n"


def scripts(work: Path) -> dict[str, list[Script]]:
    """Per workload: the base script first, then its op scripts (each with the file it must write)."""
    pre = preamble()
    tt, cf = pre + tt_layout(), pre + cf_layout()
    small, big = work / "proj-small", work / "proj-big"
    return {
        "tt-export": [Script("base", tt), Script("views", tt + "gds write tt_views.gds\nlef write tt_um_bench\n", "tt_views.gds"),
                      Script("export", tt + tt_export(str(work / "tt-out"), str(small)), "tt-out/MANIFEST.sha256")],
        "cf-export": [Script("base", cf),
                      Script("views", cf + "gds write cf_views.gds\nlef write user_project_wrapper\ndef write\n",
                             "cf_views.gds"),
                      Script("gds", cf + "gds write cf_gds.gds\n", "cf_gds.gds"),
                      Script("export", cf + f"shuttle export chipfoundry-caravel {work / 'cf-out'} "
                                            f"-top user_project_wrapper -project {work / 'proj-cf'}\n",
                             "cf-out/MANIFEST.sha256")],
        "hash": [Script("base", tt + tt_export(str(work / "hash-small"), str(small)), "hash-small/MANIFEST.sha256"),
                 Script("big", tt + tt_export(str(work / "hash-big"), str(big)), "hash-big/MANIFEST.sha256")],
        "zip": [Script("base", tt + tt_export(str(work / "zip-plain"), str(big)), "zip-plain/MANIFEST.sha256"),
                Script("zip", tt + tt_export(str(work / "zip-zip"), str(big), f" -zip {work / 'big.zip'}"),
                       "big.zip")],
        "validate": [Script("base", pre),
                     Script("validate", pre + f"shuttle validate tinytapeout-sky130A {work / 'tt-out'}\n")],
        "profiles": [Script("base", pre), Script("profiles", pre + "shuttle profiles\n")],
    }


@dataclass
class Run:
    seconds: float
    peak_rss: int
    instructions: int | None
    status: int


def rss_bytes(ru_maxrss: int) -> int:
    return ru_maxrss if platform.system() == "Darwin" else ru_maxrss * 1024


# D15 measures the export "with the stub sign-off port": the checklist run the build's default port starts
# (m13-tapeout-signoff's cost, gated by that change) is left out of the count. Collection is on from the start
# and toggled off on entry to the adapter's virtual `run` (never inlined) and on again on its return.
# --toggle-collect implies --collect-atstart=no, so collection is switched on again after it (perf run
# 50266987797 counted only the sign-off run otherwise).
SIGNOFF_TOGGLE = "--toggle-collect=*ChecklistSignoffPort::run*"
# Q-TAPEOUT-340 (Option 1 of the D15 gate decision, 2026-12-23): the manifest hash is left out of the export
# counts and gated by the `hash` workload's throughput instead. Callgrind's CPU model has no SHA extensions, so
# there the hash costs a fixed ~34 instructions per byte whatever the export does. Every package file and the
# manifest are hashed through the shuttle writer's `sha256_hex` (kept out of line, package/fs/atomic_writer.cpp);
# `pdk::sha256_hex` and the sign-off code are not matched. Should the toggle ever miss, the hash is counted
# again and the ratio gets stricter, never looser.
HASH_TOGGLE = "--toggle-collect=hefesto::tapeout::shuttle::sha256_hex*"
CALLGRIND_OPTIONS = (SIGNOFF_TOGGLE, HASH_TOGGLE, "--collect-atstart=yes")

CALLGRIND_TOTAL = re.compile(r"^(?:summary|totals):\s+(\d+)", re.MULTILINE)


def callgrind_instructions(path: Path) -> int | None:
    match = CALLGRIND_TOTAL.search(path.read_text(encoding="utf-8", errors="replace"))
    return int(match.group(1)) if match else None


def run_script(cli: str, script: Path, cwd: Path, callgrind: bool) -> Run:
    out_file = cwd / (script.stem + ".callgrind")
    argv = [str(Path(cli).resolve()), "--no-log", "--magic", "-dnull", "-noconsole", "-norc", str(script)]
    if callgrind:
        argv = ["valgrind", "--tool=callgrind", f"--callgrind-out-file={out_file}", *CALLGRIND_OPTIONS, *argv]
    env = dict(os.environ, HEFESTO_STATE_DIR=str(cwd / (script.stem + ".state")))
    start = time.perf_counter()
    with open(cwd / (script.stem + ".log"), "w", encoding="utf-8") as log:
        proc = subprocess.Popen(argv, cwd=cwd, stdout=log, stderr=subprocess.STDOUT, env=env)
        _pid, status, usage = os.wait4(proc.pid, 0)
    elapsed = time.perf_counter() - start
    instructions = callgrind_instructions(out_file) if callgrind and out_file.is_file() else None
    return Run(elapsed, rss_bytes(usage.ru_maxrss), instructions, os.waitstatus_to_exitcode(status))


def best_of(cli: str, script: Path, cwd: Path, repeat: int, callgrind: bool) -> dict:
    runs = [run_script(cli, script, cwd, False) for _ in range(repeat)]
    row = {"s": round(min(r.seconds for r in runs), 4), "peak_rss": min(r.peak_rss for r in runs),
           "status": max(r.status for r in runs)}
    if callgrind:
        row["instructions"] = run_script(cli, script, cwd, True).instructions
    return row


MISSING_OUTPUT = 3  # the status recorded when a script exited cleanly without writing its file


def run_workload(name: str, items: list[Script], args: argparse.Namespace, work: Path) -> dict:
    results = {}
    for item in items:
        path = work / f"{name}.{item.name}.tcl"
        path.write_text(item.text + QUIT, encoding="utf-8")
        results[item.name] = best_of(args.hefesto_cli, path, work, args.repeat, args.callgrind)
        if item.expect and not (work / item.expect).exists():
            results[item.name]["status"] = MISSING_OUTPUT
            results[item.name]["missing"] = item.expect
        print(f"{name}.{item.name}: {results[item.name]}", flush=True)
    return results


def machine() -> dict:
    return {"machine": platform.machine(), "system": platform.system(), "processor": platform.processor(),
            "cpus": os.cpu_count(), "python": platform.python_version()}


def parse_args(argv: list[str]) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--hefesto-cli", required=True)
    parser.add_argument("--pdk-root", default=str(REPO / ".cache" / "pdks"))
    parser.add_argument("--workload", action="append", choices=WORKLOADS)
    parser.add_argument("--repeat", type=int, default=3)
    parser.add_argument("--callgrind", action="store_true", help="also count instructions (valgrind on the PATH)")
    parser.add_argument("--machine-name", default="runner")
    parser.add_argument("--json")
    parser.add_argument("--work", help="keep the scripts, logs and packages in this directory")
    args = parser.parse_args(argv)
    if args.repeat < 1:
        parser.error("--repeat must be at least 1")
    return args


def main(argv: list[str]) -> int:
    args = parse_args(argv)
    try:
        tech = tech_dir(Path(args.pdk_root))
    except FileNotFoundError as error:
        print(f"shuttle_bench: {error}", file=sys.stderr)
        return 2
    with tempfile.TemporaryDirectory(prefix="hefesto-shuttle-bench-") as tmp:
        work = Path(args.work).resolve() if args.work else Path(tmp)
        work.mkdir(parents=True, exist_ok=True)
        write_project(work / "proj-small", big=False)
        write_project(work / "proj-big", big=True)
        write_cf_project(work / "proj-cf")
        stage_tech(tech, work)
        every = scripts(work)
        results = {name: run_workload(name, every[name], args, work) for name in (args.workload or WORKLOADS)}
    failed = [f"{w}.{s}" for w, rows in results.items() for s, r in rows.items() if r["status"] not in (0, 1)]
    report = {**machine(), "machine_name": args.machine_name, "repeat": args.repeat, "big_file_bytes": BIG_FILE_BYTES,
              "results": results, "failed": failed}
    if args.json:
        Path(args.json).write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    for name in failed:
        print(f"shuttle_bench: {name} exited with an error status", file=sys.stderr)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
