#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""sim-bench: simulation overhead, Monte Carlo scaling and `measured` storage (m9-lvs-simulation task 19.2,
design D21, Q-SIM-28; hefesto-performance "LVS and simulation throughput").

Overhead: three Hefesto-generated decks (built-in models, no PDK set needed) run as raw decks through
`sim` in hefesto-cli (hefesto-simd and the ngspice adapter) and, for the reference, in the pinned ngspice
executable of the same build (third_party/ngspice, HEFESTO_NGSPICE_EXECUTABLE=ON). Since Q-SIM-32
(approved 2026-12-07 by the user) the reference is that executable's wall time running the same deck in
batch mode, `ngspice -b -r <deck>.raw <deck>` (the result written as a binary raw file, as Hefesto
writes result.raw), the median of --repeat runs; ngspice's `rusage all` Total analysis time is still
reported, for information only:
  inv       a CMOS inverter, `.tran 1p 20n`
  rc1000    a 1 000-element RC ladder (500 R, 500 C), `.tran 1n 10u`
  sweep     the RC ladder's input resistor swept over 1 000 points: in Hefesto a 1 000-point run set
            (`sim sweep`, one worker, so worker reuse between points is inside the time); in ngspice
            a `.control` loop of 1 000 `alter` + `run`
The overhead is (Hefesto job time - ngspice wall time) / ngspice wall time, gated at 10 %
(hefesto-performance "LVS and simulation throughput"). The inverter uses built-in level-1 models and
the decks need no PDK set (row R10-PERF-2).

Diagnostics (information only, no gate; PR #190): for every deck the median CPU user and system time,
minor faults and context switches of Hefesto's job (op run minus base run, hefesto-simd included) and of
the ngspice wall-time reference, and for inv and rc1000 the wall time of ngspice keeping its vectors in
memory and writing the raw file after the run (`run` + `write`, as the shared library holds them), so a
platform-specific overhead shows whether it is kernel time, page faults or the in-memory result.

Long workloads (PR #190, perf job 148396987512): a deck whose first ngspice wall-time run takes longer
than --long-run seconds (default 120; the sweep, ~850 s on the Linux runner) is gated on the minimum of
two runs per side instead of the median of --repeat, and its information-only extra runs (the `rusage`
analysis run and the in-memory run) are skipped and reported as "skipped (long workload)". The gate
(10 %) and its reference (ngspice's batch wall time) are unchanged; the resource-usage table still
covers the gate's own runs.

Monte Carlo scaling: 1 000 samples of the RC deck (`sim mc set -mode process -runs 1000`, a user
`agauss` parameter on the resistor) with w = 1 and w = 2..W workers (`sim engine workers`), W = min(4,
physical cores - 1); each speed-up must be at least 0.6 x w.

`measured` storage: the bytes the run set keeps under `-keep measured` against `-keep all` for the MC run
(D-24 default decision), reported to the user.

  python3 bench/sim/sim_bench.py --cli <hefesto-cli beside hefesto-simd> --ngspice <ngspice> --work <dir>
         [--host <name>] [--workers W] [--repeat N] [--long-run S] [--timeout S] [--json <report>] [--summary <file>]

Every hefesto-cli and ngspice run is bounded by --timeout seconds (default 1800; the 1 000-run jobs take
about 850-880 s on the 4-vCPU Linux runner): a run past it is killed with its whole process group (the
hefesto-simd workers too) and counts as a failed measurement, so a stuck tool ends the bench with
verdict 2 instead of running into the CI job timeout. Each run prints a progress line on stderr.

Exit status: 0 every gate met, 1 a gate not met, 2 a measurement failed.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import resource
import signal
import statistics
import subprocess
import sys
import time
from pathlib import Path

OVERHEAD_LIMIT = 0.10
SCALING_FACTOR = 0.6
POINTS = 1000
SAMPLES = 1000
RUN_TIMEOUT = 1800.0  # seconds per tool run; --timeout overrides it
LONG_RUN = 120.0  # seconds; a deck whose first ngspice wall run is longer is a long workload (--long-run)
LONG_REPEAT = 2  # gate runs per side on a long workload, the minimum taken
SKIPPED = "skipped (long workload)"

INV = """* sim-bench inverter
.model nch nmos level=1 vto=0.5 kp=200u
.model pch pmos level=1 vto=-0.5 kp=100u
Vdd vdd 0 1.8
Vin in 0 pulse(0 1.8 1n 20p 20p 5n 10n)
Mp out in vdd vdd pch w=2u l=0.15u
Mn out in 0 0 nch w=1u l=0.15u
Cl out 0 5f
.tran 1p 20n
"""


def rc_ladder(rin: str = "1k", save: str = "") -> str:
    lines = ["* sim-bench rc ladder", "Vin in 0 pulse(0 1 0 1n 1n 5u 10u)", f"Rin in n0 {rin}"]
    for k in range(500):
        lines.append(f"R{k} n{k} n{k + 1} 10")
        lines.append(f"C{k} n{k + 1} 0 1p")
    lines += [f".save v({save})"] if save else []
    lines.append(".tran 1n 10u")
    return "\n".join(lines) + "\n"


# The 1 000-run decks (sweep, and mc through write_deck) save only the ladder's end node in both tools
# (row R10-PERF-3): with every node saved each run holds ~80 MB of vectors, which the host keeps for
# every point whatever `-keep` says (open item for SIMADV) and ngspice keeps as one plot per run.
DECKS = {"inv": INV, "rc1000": rc_ladder(), "sweep": rc_ladder("{rin}", save="n500")}
# Diagnostics (information only, PR #190): the CPU time, page faults and context switches of every run,
# the tool and every process it waited for (hefesto-simd is reaped by hefesto-cli, so its share is in
# RUSAGE_CHILDREN too), keyed by the run's progress label. They split a Linux-only overhead into user
# time, kernel time and faults without changing what the gate measures.
USAGE_FIELDS = ("ru_utime", "ru_stime", "ru_minflt", "ru_majflt", "ru_nvcsw", "ru_nivcsw")
USAGE: dict[str, list[dict[str, float]]] = {}
ANALYSIS = re.compile(r"Total analysis time \(seconds\)\s*=\s*([0-9.eE+-]+)")


# ------------------------------------------------------------------ runs

def progress(message: str) -> None:
    """One progress line on stderr, flushed so a CI log shows where a long bench is."""
    print(f"sim-bench: {message}", file=sys.stderr, flush=True)


def child_usage() -> dict[str, float]:
    usage = resource.getrusage(resource.RUSAGE_CHILDREN)
    return {field: float(getattr(usage, field)) for field in USAGE_FIELDS}


def record_usage(label: str, before: dict[str, float], wall: float) -> None:
    """Keeps one run's resource usage (the delta of RUSAGE_CHILDREN) and wall time under its label."""
    after = child_usage()
    delta = {field: after[field] - before[field] for field in USAGE_FIELDS}
    delta["wall"] = wall
    USAGE.setdefault(label, []).append(delta)


def run_tool(command: list[str], cwd: Path, label: str) -> tuple[float, subprocess.CompletedProcess] | None:
    """Runs one tool with stdin closed, its output captured and RUN_TIMEOUT as its bound; the wall time
    and the finished process, or None when it ran past the bound (its process group is killed). The run's
    resource usage is kept in USAGE (diagnostics)."""
    progress(f"{label} ...")
    before = child_usage()
    started = time.perf_counter()
    with subprocess.Popen(command, cwd=cwd, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE, text=True, start_new_session=True) as proc:
        try:
            out, err = proc.communicate(timeout=RUN_TIMEOUT)
        except subprocess.TimeoutExpired:
            os.killpg(proc.pid, signal.SIGKILL)  # the tool and every worker it started
            proc.communicate()
            progress(f"{label} timed out after {RUN_TIMEOUT:.0f} s and was killed")
            return None
    elapsed = time.perf_counter() - started
    record_usage(label, before, elapsed)
    progress(f"{label} exit {proc.returncode} in {elapsed:.2f} s")
    return elapsed, subprocess.CompletedProcess(command, proc.returncode, out, err)


# ------------------------------------------------------------------ ngspice

def ngspice_deck(name: str) -> str:
    """The deck with a .control block that runs it (1 000 times for the sweep) and prints rusage."""
    if name == "sweep":
        body = DECKS["sweep"].replace("{rin}", "1k")
        control = (".control\nlet k = 0\nwhile k < {n}\nalter rin = 1k + k\nrun\nlet k = k + 1\nend\n"
                   "rusage all\n.endc\n").format(n=POINTS)
    else:
        body = DECKS[name]
        control = ".control\nrun\nrusage all\n.endc\n"
    return body + control + ".end\n"


def ngspice_wall_deck(name: str) -> str:
    """The deck the wall-time reference runs (Q-SIM-32): the single-run decks as they are, their result
    written by `-b -r`; the sweep as its .control loop (Hefesto's `-keep none` sweep stores no point)."""
    if name == "sweep":
        body = DECKS["sweep"].replace("{rin}", "1k")
        control = (".control\nlet k = 0\nwhile k < {n}\nalter rin = 1k + k\nrun\nlet k = k + 1\nend\n"
                   ".endc\n").format(n=POINTS)
        return body + control + ".end\n"
    return DECKS[name] + ".end\n"


def ngspice_command(ngspice: str, work: Path, name: str) -> tuple[list[str], Path | None]:
    """The batch command of the wall-time reference and the raw file it must leave (None for the sweep)."""
    deck = work / f"wall_{name}.cir"
    if name == "sweep":
        return [ngspice, "-b", str(deck)], None
    raw = work / f"wall_{name}.raw"
    return [ngspice, "-b", "-r", str(raw), str(deck)], raw


def ngspice_wall_time(ngspice: str, work: Path, name: str) -> float | None:
    """One batch run's wall time; None when ngspice failed or wrote no result file."""
    (work / f"wall_{name}.cir").write_text(ngspice_wall_deck(name), encoding="utf-8")
    command, raw = ngspice_command(ngspice, work, name)
    if raw is not None and raw.exists():
        raw.unlink()
    ran = run_tool(command, work, f"ngspice wall {name}")
    if ran is None:
        return None
    elapsed, proc = ran
    if proc.returncode != 0 or (raw is not None and not raw.is_file()):
        print(proc.stdout[-2000:] + proc.stderr[-2000:], file=sys.stderr)
        return None
    return elapsed


def ngspice_memory_deck(name: str) -> str:
    """Diagnostics: the single-run deck run the way the shared library runs it, the vectors kept in
    memory for the whole analysis and written as a binary raw file after it (`run` + `write`), instead
    of `-b -r`, which streams every point to the file and keeps no vector."""
    control = f".control\nset filetype=binary\nrun\nwrite mem_{name}.raw\n.endc\n"
    return DECKS[name] + control + ".end\n"


def ngspice_memory_time(ngspice: str, work: Path, name: str) -> float | None:
    """Diagnostics: one wall time of ngspice_memory_deck; None when it failed or wrote no raw file."""
    deck = work / f"mem_{name}.cir"
    deck.write_text(ngspice_memory_deck(name), encoding="utf-8")
    raw = work / f"mem_{name}.raw"
    if raw.exists():
        raw.unlink()
    ran = run_tool([ngspice, "-b", str(deck)], work, f"ngspice memory {name}")
    if ran is None or ran[1].returncode != 0 or not raw.is_file():
        return None
    return ran[0]


def ngspice_time(ngspice: str, work: Path, name: str) -> float | None:
    deck = work / f"ref_{name}.cir"
    deck.write_text(ngspice_deck(name), encoding="utf-8")
    ran = run_tool([ngspice, "-b", str(deck)], work, f"ngspice analysis {name}")
    if ran is None:
        return None
    proc = ran[1]
    match = ANALYSIS.search(proc.stdout + proc.stderr)
    return float(match.group(1)) if match else None


# ------------------------------------------------------------------ Hefesto

def hefesto_script(name: str, workers: int, keep: str = "", run: bool = True) -> str:
    """The Tcl script of one measurement; without `run` the same setup and no job (the base script whose
    wall time is subtracted: the sandboxed Tcl has no clock)."""
    lines = [f"sim engine workers {workers}", "sim testbench new bench", f"sim dut none {name}.cir"]
    if name == "sweep":
        lines += [f"sim sweep add param:rin lin 1000 {1000 + POINTS - 1} -points {POINTS}"]
        job = "sim runset run -keep none -wait"
    elif name == "mc":
        lines += [f"sim mc set -mode process -runs {SAMPLES}", "sim mc param rin agauss 1k 100 3"]
        job = f"sim runset run -keep {keep or 'none'} -wait"
    else:
        job = "sim run -wait"
    return "\n".join(lines + ([job] if run else []) + ["quit"]) + "\n"


def write_deck(work: Path, name: str) -> None:
    text = DECKS["sweep" if name == "mc" else name]
    if "{rin}" in text:
        text = text.replace("* sim-bench rc ladder", "* sim-bench rc ladder\n.param rin=1k")
    (work / f"{name}.cir").write_text(text + ".end\n", encoding="utf-8")


def wall_time(cli: str, work: Path, script: Path) -> float | None:
    ran = run_tool([cli, "--no-log", str(script)], work, f"hefesto {script.stem}")
    if ran is None:
        return None
    elapsed, proc = ran
    if proc.returncode != 0:
        print(proc.stdout[-2000:] + proc.stderr[-2000:], file=sys.stderr)
        return None
    return elapsed


def hefesto_time(cli: str, work: Path, name: str, workers: int = 1, keep: str = "") -> float | None:
    """The whole job time: the op script's wall time minus the base script's (start-up, setup, quit)."""
    write_deck(work, name)
    times = []
    for run in (False, True):
        script = work / f"run_{name}_{workers}{keep}_{'op' if run else 'base'}.tcl"
        script.write_text(hefesto_script(name, workers, keep, run), encoding="utf-8")
        times.append(wall_time(cli, work, script))
    if None in times:
        return None
    return max(times[1] - times[0], 0.0)


def directory_bytes(path: Path) -> int:
    return sum(f.stat().st_size for f in path.rglob("*") if f.is_file()) if path.is_dir() else 0


# ------------------------------------------------------------------ report

def overhead(job: float | None, reference: float | None) -> float | None:
    """(job - reference) / reference; the reference is ngspice's wall time (Q-SIM-32)."""
    if job is None or reference is None or reference <= 0:
        return None
    return (job - reference) / reference


def median_or_none(times) -> float | None:
    """The median of the runs that finished; None when none did (a failed engine is a verdict-2
    report, not a traceback)."""
    done = [t for t in times if t is not None]
    return statistics.median(done) if done else None


def min_or_none(times) -> float | None:
    """The minimum of the runs that finished; None when none did."""
    done = [t for t in times if t is not None]
    return min(done) if done else None


def is_long(first_wall: float | None, bound: float) -> bool:
    """A long workload: its first ngspice wall-time run took longer than `bound` seconds."""
    return first_wall is not None and first_wall > bound


def gate_plan(repeat: int, long: bool) -> tuple[int, str]:
    """The gate runs per side and their statistic: the median of `repeat` runs, or on a long workload
    the minimum of LONG_REPEAT (fewer when --repeat asks for fewer)."""
    if long:
        return min(repeat, LONG_REPEAT), "min"
    return repeat, "median"


def measure_deck(args: argparse.Namespace, name: str) -> dict:
    """One deck's gate (Q-SIM-32) and its information-only extras, bounded on a long workload."""
    walls = [ngspice_wall_time(args.ngspice, args.work, name)]
    long = is_long(walls[0], args.long_run)
    runs, statistic = gate_plan(args.repeat, long)
    walls += [ngspice_wall_time(args.ngspice, args.work, name) for _ in range(runs - 1)]
    jobs = [hefesto_time(args.cli, args.work, name) for _ in range(runs)]
    pick = min_or_none if long else median_or_none
    job, wall = pick(jobs), pick(walls)
    # Reported only (Q-SIM-32); skipped on a long workload, where one more run costs as much as the gate.
    analysis = SKIPPED if long else ngspice_time(args.ngspice, args.work, name)
    return {"job_s": job, "ngspice_wall_s": wall, "analysis_s": analysis, "overhead": overhead(job, wall),
            "runs": runs, "statistic": statistic, "long_workload": long,
            "diagnostics": diagnostics(args, name, long)}


def measure_overheads(args: argparse.Namespace) -> dict:
    return {name: measure_deck(args, name) for name in DECKS}


def median_usage(label: str) -> dict[str, float] | None:
    runs = USAGE.get(label, [])
    if not runs:
        return None
    return {field: statistics.median(run[field] for run in runs) for field in runs[0]}


def usage_difference(op: dict | None, base: dict | None) -> dict | None:
    if op is None or base is None:
        return None
    return {field: op[field] - base[field] for field in op}


def diagnostics(args: argparse.Namespace, name: str, long: bool = False) -> dict:
    """Information only (PR #190): the median resource usage of Hefesto's job (op run minus base run)
    and of the ngspice wall-time reference, and for the single-run decks the wall time of ngspice keeping
    its vectors in memory (the shared library's way) before writing the raw file (skipped on a long
    workload)."""
    hefesto = usage_difference(median_usage(f"hefesto run_{name}_1_op"), median_usage(f"hefesto run_{name}_1_base"))
    result = {"hefesto_job": hefesto, "ngspice_wall": median_usage(f"ngspice wall {name}")}
    if long:
        result["ngspice_memory_s"] = SKIPPED
    elif name != "sweep":
        result["ngspice_memory_s"] = median_or_none(ngspice_memory_time(args.ngspice, args.work, name)
                                                    for _ in range(args.repeat))
    return result


def measure_scaling(args: argparse.Namespace) -> dict:
    times = {w: hefesto_time(args.cli, args.work, "mc", w) for w in range(1, args.workers + 1)}
    one = times.get(1)
    return {str(w): {"s": t, "speedup": (one / t) if one and t else None, "required": SCALING_FACTOR * w}
            for w, t in times.items()}


def measure_storage(args: argparse.Namespace) -> dict:
    sizes = {}
    for keep in ("all", "measured"):
        sim_dir = args.work / "simulations"  # simulation-sweeps "Run set storage"
        before = directory_bytes(sim_dir)
        ran = hefesto_time(args.cli, args.work, "mc", 1, keep) is not None
        # The run-set folder (runset.json, points.csv, p<index>/) grows by what `-keep` retains.
        sizes[keep] = directory_bytes(sim_dir) - before if ran else None
    ratio = sizes["measured"] / sizes["all"] if sizes["all"] and sizes["measured"] is not None else None
    return {"all_bytes": sizes["all"], "measured_bytes": sizes["measured"], "ratio": ratio}


def verdict(report: dict) -> int:
    values = [r["overhead"] for r in report["overhead"].values()]
    speedups = [(r["speedup"], r["required"]) for w, r in report["scaling"].items() if w != "1"]
    if any(v is None for v in values) or any(s is None for s, _ in speedups):
        return 2
    ok = all(v <= OVERHEAD_LIMIT for v in values) and all(s >= need for s, need in speedups)
    return 0 if ok else 1


def summary(report: dict) -> str:
    lines = [f"## sim-bench ({report['host']}, w up to {report['workers']})", "",
             "| Deck | Hefesto job (s) | ngspice wall (s) | Overhead | Gate | Runs per side | "
             "ngspice analysis (s), information |",
             "|---|---|---|---|---|---|---|"]
    for name, r in report["overhead"].items():
        value = f"{r['overhead']:.1%}" if r["overhead"] is not None else "-"
        runs = f"{r.get('statistic', 'median')} of {r.get('runs', '-')}"
        lines.append(f"| {name} | {r['job_s']} | {r['ngspice_wall_s']} | {value} | <= 10 % | {runs} | "
                     f"{r['analysis_s']} |")
    lines += ["", "| Workers | MC 1 000 samples (s) | Speed-up | Required |", "|---|---|---|---|"]
    for w, r in report["scaling"].items():
        speed = f"{r['speedup']:.2f}" if r["speedup"] else "-"
        lines.append(f"| {w} | {r['s']} | {speed} | {r['required']:.1f} |")
    lines += diagnostics_lines(report)
    s = report["storage"]
    lines += ["", f"`measured` storage: {s['measured_bytes']} bytes against {s['all_bytes']} for `all` "
                  f"(ratio {s['ratio']})"]
    return "\n".join(lines) + "\n"


def usage_cells(usage: dict | None) -> str:
    if usage is None:
        return "- | - | - | - | -"
    return (f"{usage['ru_utime']:.3f} | {usage['ru_stime']:.3f} | {usage['ru_minflt']:.0f} | "
            f"{usage['ru_nvcsw']:.0f} | {usage['ru_nivcsw']:.0f}")


def diagnostics_lines(report: dict) -> list[str]:
    """The diagnostics table (information only, no gate)."""
    lines = ["", "Diagnostics, information only (median of the gate's runs; Hefesto = op script minus base "
             "script):", "",
             "| Deck | Side | user s | sys s | minor faults | voluntary cs | involuntary cs |",
             "|---|---|---|---|---|---|---|"]
    memory = []
    for name, r in report["overhead"].items():
        d = r.get("diagnostics") or {}
        lines.append(f"| {name} | Hefesto job | {usage_cells(d.get('hefesto_job'))} |")
        lines.append(f"| {name} | ngspice wall | {usage_cells(d.get('ngspice_wall'))} |")
        if "ngspice_memory_s" in d:
            memory.append(f"{name} {d['ngspice_memory_s']}")
    if memory:
        lines += ["", "ngspice with its vectors in memory (`run` + `write`, s): " + ", ".join(memory)]
    return lines


ADAPTERS = ("hefesto-ngspice-adapter.so", "hefesto-ngspice-adapter.dylib")


def bin_from_build(build: Path, folder: Path) -> Path:
    """hefesto-cli, hefesto-simd and the adapter of a build tree linked into `folder`/src/simd (the worker
    host starts hefesto-simd next to hefesto-cli), and libngspice-hefesto into `folder`/third_party/ngspice:
    the adapter's Linux build runpath is $ORIGIN/../../third_party/ngspice, so the copy keeps that layout."""
    simd = build / "src" / "simd"
    sources = [build / "src" / "cli" / "hefesto-cli", simd / "hefesto-simd"]
    sources += [simd / name for name in ADAPTERS if (simd / name).is_file()]
    targets = [(src, folder / "src" / "simd") for src in sources]
    targets += [(src, folder / "third_party" / "ngspice")
                for src in sorted((build / "third_party" / "ngspice").glob("libngspice-hefesto.*"))]
    for src, place in targets:
        place.mkdir(parents=True, exist_ok=True)
        target = place / src.name
        if target.exists() or target.is_symlink():
            target.unlink()
        os.link(src, target)
    return folder / "src" / "simd" / "hefesto-cli"


def default_workers() -> int:
    cores = os.cpu_count() or 2
    return max(1, min(4, cores - 1))


def parse_args(argv: list[str]) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--cli", help="hefesto-cli with hefesto-simd and the adapter beside it")
    parser.add_argument("--build-dir", type=Path, help="a build tree: its hefesto-cli, hefesto-simd and adapter "
                        "are linked side by side into <work>/bin")
    parser.add_argument("--ngspice", required=True)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--host", default="local")
    parser.add_argument("--workers", type=int, default=default_workers())
    parser.add_argument("--repeat", type=int, default=3)
    parser.add_argument("--long-run", type=float, default=LONG_RUN,
                        help="seconds; a deck whose first ngspice wall run is longer is gated on the minimum "
                        "of 2 runs per side and skips its information-only extra runs")
    parser.add_argument("--timeout", type=float, default=RUN_TIMEOUT,
                        help="seconds one hefesto-cli or ngspice run may take before it is killed")
    parser.add_argument("--json", type=Path)
    parser.add_argument("--summary", type=Path)
    return parser.parse_args(argv)


def main(argv: list[str]) -> int:
    global RUN_TIMEOUT
    args = parse_args(argv)
    RUN_TIMEOUT = args.timeout
    args.work = args.work.resolve()
    args.ngspice = str(Path(args.ngspice).resolve())  # the runs' working folder is --work
    args.work.mkdir(parents=True, exist_ok=True)
    if args.build_dir:
        args.cli = str(bin_from_build(args.build_dir.resolve(), args.work / "bin"))
    if not args.cli:
        print("sim_bench: --cli or --build-dir is required", file=sys.stderr)
        return 2
    started = time.time()
    report = {"host": args.host, "workers": args.workers}
    for part, measure in (("overhead", measure_overheads), ("scaling", measure_scaling),
                          ("storage", measure_storage)):
        progress(f"== {part} ({time.time() - started:.0f} s elapsed)")
        report[part] = measure(args)
    report["elapsed_s"] = round(time.time() - started, 1)
    text = summary(report)
    print(text)
    if args.json:
        args.json.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    if args.summary:
        with args.summary.open("a", encoding="utf-8") as out:
            out.write(text)
    return verdict(report)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
