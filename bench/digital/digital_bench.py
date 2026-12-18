#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Workloads of the digital flow (openspec/changes/m10-digital-flow design D18, task 15.1).

Generates the inputs (bench/digital/generate.py; never committed) in a work folder, then runs every D18 workload
and writes one JSON record per workload (``status`` ok or failed, the measured fields):

  spm-import          ``block import`` of the committed spm fixture's ``final/`` (full representation), timed
                      inside hefesto-cli (Tcl ``clock microseconds``)
  large-import        ``block import`` of the synthetic block (``--instances``, ``--target-mib``; D18: 1 M
                      instances, 200 MiB), timed; ``peak_rss_bytes`` of that process, ``read_peak_rss_bytes`` of a
                      process doing only ``gds readonly true; gds read`` of the same GDS, and their ratio
  rep-to-abstract     ``block representation big abstract`` after the import, timed
  rep-to-full         ``block representation big full`` after that, timed (gate: at most the import's time)
  project-open        index-only open of a project with 20 stored blocks (hefesto-bench-digital, in-process)
  supply-check        ``block check`` of a top with 50 spm instances and a 10 um halo, timed
  metrics-1m          read_metrics_json of a 1,000,000-metric ``metrics.json`` (hefesto-bench-digital)
  magic-drc-1m        read_magic_drc of a 1,000,000-box ``drc.magic.rpt``
  antenna-100k        read_antenna of a 100,000-violation ``antenna.rpt``
  log-300m            LogView::open plus the first page of a 300 MiB ``flow.log``; peak above the baseline
  mapping-100k        map_violations of a 100,000-box ``drc.magic.rpt``
  runs-1000           list_runs of a design with 1,000 runs (disk usage is computed in the background: not here)
  watcher             RunWatcher::poll every 250 ms while the fake librelane replays the spm fixture run

``gds write`` of a top with the large block is the instruction gate of perf.yml's digital-bench job: ``--emit-gds-write
DIR`` writes the base and op scripts (the same text for both tools) and the inputs there; the job runs them under
callgrind with hefesto-cli and Magic and digital_gate.py --callgrind compares op minus base.

    python3 bench/digital/digital_bench.py --hefesto-cli build/linux-release/src/cli/hefesto-cli \\
        --bench build/linux-release/bench/digital/hefesto-bench-digital --pdk-root .cache/pdks \\
        --machine runner --json digital-bench.json

``--scale`` divides every count and size (a smoke run; never recorded). Exit status: 0 when every workload ran, 1
when one failed, 2 on a setup error.

Owner: PERF.
"""
from __future__ import annotations

import argparse
import json
import os
import platform
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
sys.path.insert(0, str(HERE))

import generate  # noqa: E402

SPM_FINAL = REPO / "tests/golden/DIGITAL/fixtures/librelane-3.0.17/sky130A/spm/runs/fixture/final"
SPM_RUN = SPM_FINAL.parent
FAKE = REPO / "tools/golden/fake_librelane/fake_librelane.py"
PDK_VERSION = "5740c4a81c42f9fe4af5ef2ee258a99151053d28"  # the sky130 data set of scripts/fetch_pdk.py
PROJECT = {"format": "hefesto.project", "version": 1,
           "pdk": {"family": "sky130", "variant": "sky130A", "version": PDK_VERSION,
                   "libraries": ["sky130_fd_sc_hd"]}}
TIMEOUT_S = 3600
# Tcl's `time` (hefesto-cli's interpreter has no `clock`): the microseconds of one run of the script.
TCL_TIMER = """proc bench_time {key script} {
    set failed 0
    set usec [lindex [time {set failed [catch {uplevel #0 $script} message]} 1] 0]
    if {$failed} {
        puts "BENCH-ERROR $key [string map {"\\n" " "} $message]"
        return
    }
    puts "BENCH $key [expr {$usec / 1e6}]"
}
"""


class WorkloadError(RuntimeError):
    """A workload could not run."""


# --- processes ---------------------------------------------------------------------------------------------------

def run_measured(argv: list[str], cwd: Path, env: dict | None = None) -> tuple[str, int, float]:
    """stdout, peak resident set in bytes (this child alone, os.wait4) and wall seconds."""
    start = time.perf_counter()
    with tempfile.TemporaryFile() as out:
        proc = subprocess.Popen(argv, cwd=cwd, stdout=out, stderr=subprocess.STDOUT,
                                env={**os.environ, "TZ": "UTC", "LC_ALL": "C", **(env or {})})
        _, status, usage = os.wait4(proc.pid, 0)
        proc.returncode = os.waitstatus_to_exitcode(status)
        out.seek(0)
        text = out.read().decode("utf-8", "replace")
    elapsed = time.perf_counter() - start
    peak = usage.ru_maxrss * (1 if sys.platform == "darwin" else 1024)
    if proc.returncode != 0:
        raise WorkloadError(f"{Path(argv[0]).name} exited {proc.returncode}: {text[-1500:]}")
    return text, peak, elapsed


def bench_times(text: str) -> dict[str, float]:
    """The ``BENCH <key> <seconds>`` lines of a script run; a ``BENCH-ERROR`` line raises."""
    times = {}
    for line in text.splitlines():
        if line.startswith("BENCH-ERROR "):
            raise WorkloadError(line)
        parts = line.split()
        if len(parts) == 3 and parts[0] == "BENCH":
            times[parts[1]] = float(parts[2])
    return times


class Runner:
    """hefesto-cli and hefesto-bench-digital in one work folder."""

    def __init__(self, args: argparse.Namespace, work: Path):
        self.cli = str(Path(args.hefesto_cli).resolve())
        self.bench = str(Path(args.bench).resolve())
        self.pdk_root = str(Path(args.pdk_root).resolve())
        self.work = work

    def script_argv(self, project: Path, body: str) -> list[str]:
        """hefesto-cli with the project open and the PDK's startup script trusted: without consent the layout
        opens with the minimum technology and no block of the sky130A project can be imported (DIGITAL-BLOCK-017)."""
        return [self.cli, "--no-log", f"--pdk-root={self.pdk_root}", "--trust-pdk", PROJECT["pdk"]["variant"],
                f"--project={project}", "-c", TCL_TIMER + body]

    def script(self, project: Path, body: str) -> tuple[dict[str, float], int]:
        """Runs a Tcl script with the project open; its BENCH times and the process's peak resident set."""
        text, peak, _ = run_measured(self.script_argv(project, body), self.work)
        return bench_times(text), peak

    def core(self, workload: str, path: Path, *extra: str) -> dict:
        out = self.work / f"{workload}.json"
        run_measured([self.bench, "--workload", workload, "--input", str(path), "--json", str(out), *extra],
                     self.work)
        return json.loads(out.read_text(encoding="utf-8"))


def new_project(path: Path) -> Path:
    path.mkdir(parents=True, exist_ok=True)
    (path / "hefesto.project").write_text(json.dumps(PROJECT, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    return path


def tcl_path(path: Path) -> str:
    return "{" + str(path) + "}"


# --- workloads ---------------------------------------------------------------------------------------------------

def spm_import(r: Runner, _inputs: dict) -> dict:
    times, peak = r.script(new_project(r.work / "p-spm"),
                           f"bench_time spm-import {{block import {tcl_path(SPM_FINAL)} -name spm}}\n")
    return {"seconds": times["spm-import"], "peak_rss_bytes": peak}


def large_import(r: Runner, inputs: dict) -> dict:
    final = inputs["block"]
    body = (f"bench_time import {{block import {tcl_path(final)} -name big}}\n"
            "bench_time to-abstract {block representation big abstract}\n"
            "bench_time to-full {block representation big full}\n")
    times, peak = r.script(new_project(r.work / "p-big"), body)
    gds = final / "gds" / "big.gds"
    read_times, read_peak = r.script(new_project(r.work / "p-read"),
                                     f"gds readonly true\nbench_time read {{gds read {tcl_path(gds)}}}\n")
    inputs["switch"] = {"to-abstract": times["to-abstract"], "to-full": times["to-full"]}
    return {"seconds": times["import"], "peak_rss_bytes": peak, "read_seconds": read_times["read"],
            "read_peak_rss_bytes": read_peak, "memory_ratio": peak / read_peak if read_peak else None,
            "gds_bytes": gds.stat().st_size, "instances": inputs["block_info"]["instances"]}


def rep_to_abstract(_r: Runner, inputs: dict) -> dict:
    if "switch" not in inputs:
        raise WorkloadError("large-import did not run")
    return {"seconds": inputs["switch"]["to-abstract"]}


def rep_to_full(_r: Runner, inputs: dict) -> dict:
    if "switch" not in inputs:
        raise WorkloadError("large-import did not run")
    return {"seconds": inputs["switch"]["to-full"]}


def project_open(r: Runner, _inputs: dict) -> dict:
    """20 stored blocks (small synthetic ones: a block's name is its LEF macro's), then the index-only open."""
    project = new_project(r.work / "p-20")
    imports = []
    for i in range(1, 21):
        name = f"b{i:02d}"
        final = r.work / "gen" / "blocks20" / name / "final"
        generate.write_block(final, generate.BlockPlan(name, 200, 64 * 1024))
        imports.append(f"block import {tcl_path(final)} -name {name}\n")
    r.script(project, "".join(imports))
    report = r.core("project-open", project, "--repeat", "5")
    if report.get("items") != 20:
        raise WorkloadError(f"project open indexed {report.get('items')} blocks, expected 20")
    return core_fields(report)


def placements(count: int = 50, pitch: int = 200) -> str:
    """`count` spm instances on a 10-wide grid, `pitch` um apart (the 10 um halo leaves them clear)."""
    return "".join(f"block place spm {(i % 10) * pitch} {(i // 10) * pitch} N -name u{i:02d}\n" for i in range(count))


def supply_check(r: Runner, _inputs: dict) -> dict:
    body = (f"block import {tcl_path(SPM_FINAL)} -name spm\nblock halo spm 10\nload top\n{placements()}"
            "bench_time check {block check top}\n")
    times, _ = r.script(new_project(r.work / "p-check"), body)
    return {"seconds": times["check"], "instances": 50}


def core_fields(report: dict) -> dict:
    """A hefesto-bench-digital report as a workload record (median as ``seconds``)."""
    fields = {k: v for k, v in report.items() if k not in ("seconds", "workload", "input")}
    return {"seconds": report["seconds"]["median"], "runs": report["seconds"]["runs"], **fields}


def core_workload(name: str, key: str, *extra: str):
    def run(r: Runner, inputs: dict) -> dict:
        return core_fields(r.core(name, inputs[key], *extra))
    return run


def watcher(r: Runner, _inputs: dict) -> dict:
    """The fake librelane replays the spm fixture run (one step every 0.4 s) while the watcher polls."""
    design = r.work / "watch"
    design.mkdir(parents=True, exist_ok=True)
    (design / "config.json").write_text('{"DESIGN_NAME": "spm"}\n', encoding="utf-8")
    scenario = design / "scenario.json"
    scenario.write_text(json.dumps({"fixture": str(SPM_RUN), "step_delay": 0.4}), encoding="utf-8")
    done = design / "fake-done"
    env = {**os.environ, "FAKE_LIBRELANE_SCENARIO": str(scenario)}
    fake = subprocess.Popen([sys.executable, str(FAKE), "--run-tag", "WATCH", "config.json"], cwd=design, env=env,
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        bench = subprocess.Popen([r.bench, "--workload", "watch", "--input", str(design / "runs" / "WATCH"),
                                  "--until", str(done), "--json", str(r.work / "watch.json")], cwd=r.work,
                                 stdout=subprocess.DEVNULL)
        fake.wait(timeout=TIMEOUT_S)
        done.write_text("done\n", encoding="utf-8")
        bench.wait(timeout=120)
    finally:
        fake.kill()
    report = json.loads((r.work / "watch.json").read_text(encoding="utf-8"))
    return {**core_fields(report), "latency_max_ms": report["latency_ms"]["max"]}


WORKLOADS = {
    "spm-import": spm_import,
    "large-import": large_import,
    "rep-to-abstract": rep_to_abstract,
    "rep-to-full": rep_to_full,
    "project-open": project_open,
    "supply-check": supply_check,
    "metrics-1m": core_workload("metrics", "metrics"),
    "magic-drc-1m": core_workload("magic-drc", "magic-drc"),
    "antenna-100k": core_workload("antenna", "antenna"),
    "log-300m": core_workload("log", "log"),
    "mapping-100k": core_workload("mapping", "mapping"),
    "runs-1000": core_workload("runs", "runs"),
    "watcher": watcher,
}


# --- inputs ------------------------------------------------------------------------------------------------------

def scaled(value: int, scale: int) -> int:
    return max(1, value // scale)


def generate_inputs(gen: Path, args: argparse.Namespace) -> dict:
    """Every generated input under `gen`; the paths by key."""
    s = args.scale
    plan = generate.BlockPlan("big", scaled(args.instances, s), int(args.target_mib * generate.MIB) // s)
    inputs = {"block": gen / "big" / "final", "metrics": gen / "metrics.json", "magic-drc": gen / "drc.magic.rpt",
              "mapping": gen / "mapping.drc.magic.rpt", "antenna": gen / "antenna.rpt", "log": gen / "flow.log",
              "runs": gen / "runs-design"}
    inputs["block_info"] = generate.write_block(inputs["block"], plan)
    texts = {"metrics": generate.metrics_json(scaled(1_000_000, s)),
             "magic-drc": generate.magic_drc_rpt(scaled(1_000_000, s)),
             "mapping": generate.magic_drc_rpt(scaled(100_000, s)),
             "antenna": generate.antenna_rpt(scaled(100_000, s))}
    for key, text in texts.items():
        inputs[key].write_text(text, encoding="ascii")
    generate.write_flow_log(inputs["log"], 300 * generate.MIB // s)
    generate.write_runs(inputs["runs"], scaled(1_000, s))
    return inputs


def emit_gds_write(out: Path, block_final: Path, pdk_root: Path) -> None:
    """The gds write workload for callgrind: the technology, the block's GDS and LEF, base and op scripts."""
    out.mkdir(parents=True, exist_ok=True)
    tech_dir = pdk_root / "ciel" / "sky130" / "versions" / PDK_VERSION / "sky130A" / "libs.tech" / "magic"
    tech_files = list(tech_dir.glob("*.tech"))
    if not tech_files:
        raise FileNotFoundError(f"sky130A not found under {pdk_root} (run scripts/fetch_pdk.py sky130)")
    for tech in tech_files:
        shutil.copy(tech, out / tech.name)
    for view in ("gds/big.gds", "lef/big.lef"):
        shutil.copy(block_final / view, out / Path(view).name)
    setup = ("tech load sky130A.tech -noprompt\ndrc off\ngds readonly true\ngds read big.gds\n"
             "lef read big.lef -annotate\nload top\nbox 0 0 0 0\ngetcell big\n")
    tail = "puts \"cells [llength [cellname list allcells]]\"\nquit -noprompt\n"
    for tool in ("hefesto", "magic"):
        (out / f"gdswrite-{tool}-base.tcl").write_text(setup + tail, encoding="ascii")
        (out / f"gdswrite-{tool}-op.tcl").write_text(setup + "gds write top_out.gds\n" + tail, encoding="ascii")


# --- command line ------------------------------------------------------------------------------------------------

def parse_args(argv: list[str]) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("--hefesto-cli", default=str(REPO / "build/linux-release/src/cli/hefesto-cli"))
    parser.add_argument("--bench", default=str(REPO / "build/linux-release/bench/digital/hefesto-bench-digital"))
    parser.add_argument("--pdk-root", default=str(REPO / ".cache/pdks"))
    parser.add_argument("--machine", default="runner", help="label of the machine (runner, m3pro)")
    parser.add_argument("--json", type=Path, default=Path("digital-bench.json"))
    parser.add_argument("--work", type=Path, help="work folder (default: a temporary one, removed)")
    parser.add_argument("--instances", type=int, default=1_000_000)
    parser.add_argument("--target-mib", type=float, default=200.0)
    parser.add_argument("--scale", type=int, default=1, help="divide every count and size (smoke runs)")
    parser.add_argument("--only", nargs="*", default=[], help="workload names to run (default: all)")
    parser.add_argument("--emit-gds-write", type=Path, help="also write the callgrind gds write workload here")
    return parser.parse_args(argv)


def run_all(args: argparse.Namespace, work: Path) -> dict[str, dict]:
    inputs = generate_inputs(work / "gen", args)
    if args.emit_gds_write:
        emit_gds_write(args.emit_gds_write, inputs["block"], Path(args.pdk_root))
    runner = Runner(args, work)
    results = {}
    for name, workload in WORKLOADS.items():
        if args.only and name not in args.only:
            continue
        try:
            results[name] = {"status": "ok", **workload(runner, inputs)}
        except (WorkloadError, OSError, KeyError, ValueError, subprocess.TimeoutExpired) as error:
            results[name] = {"status": "failed", "error": str(error)[-2000:]}
        print(f"{name}: {json.dumps(results[name])[:400]}", flush=True)
    return results


def main(argv: list[str]) -> int:
    args = parse_args(argv)
    for tool in (args.hefesto_cli, args.bench):
        if not Path(tool).is_file():
            print(f"digital_bench: {tool} not found", file=sys.stderr)
            return 2
    work = args.work or Path(tempfile.mkdtemp(prefix="digital-bench-"))
    work.mkdir(parents=True, exist_ok=True)
    try:
        results = run_all(args, work.resolve())
    finally:
        if args.work is None:
            shutil.rmtree(work, ignore_errors=True)
    record = {"machine": args.machine, "scale": args.scale, "platform": platform.platform(),
              "processor": platform.processor(), "cpus": os.cpu_count(), "workloads": results}
    args.json.write_text(json.dumps(record, indent=2) + "\n", encoding="utf-8")
    return 0 if all(r["status"] == "ok" for r in results.values()) else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
