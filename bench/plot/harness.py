#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Shared harness of the plot and maze-route benches (m10-plot-route design D21, tasks 14.1 and 14.2).

A workload is a set-up and a measured operation. Each tool gets two scripts in
the workload's directory: ``<workload>-<tool>-base.tcl`` (the set-up) and
``<workload>-<tool>-op.tcl`` (the set-up followed by the operation). perf.yml
runs both under callgrind and the gate subtracts base from op (the DRC
benchmark's method, bench/drc/drc_bench.py); this module times them and
measures their peak resident set (``os.wait4``), so that op minus base is the
operation's wall time and its memory high-water mark above the set-up.

Both tools run with ``-dnull -noconsole -norc``, as the golden cases do;
hefesto-cli also with ``--no-log --magic`` and the workload's extra arguments
(``--setting magic-compat=off`` for the agent route). Magic runs natively
(--magic) or in a container image (--magic-image). Owner: PERF
(openspec/changes/m10-plot-route/design.md D3).
"""

from __future__ import annotations

import argparse
import importlib.util
import os
import platform
import subprocess
import sys
import tempfile
import threading
import time
from dataclasses import dataclass, field
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
TOOLS = ("hefesto", "magic")
TIMEOUT_S = 3600
QUIT = "quit -noprompt\n"


def load_module(name: str, path: Path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    sys.modules.setdefault(name, module)
    spec.loader.exec_module(module)
    return module


@dataclass
class Workload:
    name: str
    setup: str               # commands of both scripts
    operation: str           # the measured commands, in the op script only
    output: str = ""         # a file the operation writes (relative to the directory); "" = none
    directory: str = ""      # subdirectory of the work directory the scripts run in ("" = the work directory)
    tools: tuple[str, ...] = TOOLS          # the tools that run it (agent-route: Hefesto only)
    hefesto_args: tuple[str, ...] = ()      # extra hefesto-cli arguments
    op_script: str = ""      # the op script's whole text when it is not setup + operation (a golden case's script)
    # Pad the base script after its quit to the op script's size. The script is read whole into the heap
    # before it runs, so scripts of different sizes shift every later allocation; for a workload of a few
    # 10^5 instructions (the maze-route cases) the address-dependent cost of glibc's memcmp in the shared
    # set-up then moves op minus base by several per cent with no change in the work done.
    pad_base: bool = False

    def texts(self) -> tuple[str, str]:
        """The base and op scripts."""
        base, op = self.setup + QUIT, (self.op_script or self.setup + self.operation) + QUIT
        if self.pad_base:
            base += padding(len(op.encode()) - len(base.encode()))
        return base, op


def padding(size: int) -> str:
    """A comment line of exactly `size` bytes ("" when size < 1), never run (it follows the quit)."""
    if size < 1:
        return ""
    return "\n" if size == 1 else "#" + " " * (size - 2) + "\n"


@dataclass
class Run:
    elapsed_s: float
    stdout: str
    peak_rss: int     # bytes
    stderr: str = ""  # hefesto-cli prints its diagnostics (e.g. `Done Routing.`) here

    @property
    def text(self) -> str:
        return self.stdout + self.stderr


@dataclass
class Timing:
    base: list[Run] = field(default_factory=list)
    op: list[Run] = field(default_factory=list)
    output_size: int = 0

    @property
    def op_cost_s(self) -> float:
        return max(0.0, min(r.elapsed_s for r in self.op) - min(r.elapsed_s for r in self.base))

    @property
    def peak_rss_delta(self) -> int:
        """The operation's memory above the set-up's: max peak RSS of op minus max peak RSS of base."""
        return max(0, max(r.peak_rss for r in self.op) - max(r.peak_rss for r in self.base))


def script_names(workload: Workload, tool: str) -> tuple[str, str]:
    return f"{workload.name}-{tool}-base.tcl", f"{workload.name}-{tool}-op.tcl"


def write_scripts(workload: Workload, tool: str, work: Path) -> tuple[str, str]:
    """The base and op scripts of `tool` in the workload's directory (the two tools run the same text)."""
    base, op = script_names(workload, tool)
    directory = work / workload.directory
    directory.mkdir(parents=True, exist_ok=True)
    base_text, op_text = workload.texts()
    (directory / base).write_text(base_text)
    (directory / op).write_text(op_text)
    return base, op


def rss_bytes(ru_maxrss: int) -> int:
    """ru_maxrss in bytes: kilobytes on Linux, bytes on macOS."""
    return ru_maxrss if platform.system() == "Darwin" else ru_maxrss * 1024


def run_measured(argv: list[str], cwd: Path) -> Run:
    """Runs argv to completion; its wall time, standard output and peak resident set (the child's own rusage).

    The output goes to temporary files and the child is reaped with os.wait4, whose rusage is that child's
    alone. A container run's resident set is the container client's, not Magic's (tool_argv); --magic gives
    Magic's.
    """
    env = {**os.environ, "TZ": "UTC", "LC_ALL": "C"}
    with tempfile.TemporaryFile("w+") as out, tempfile.TemporaryFile("w+") as err:
        start = time.perf_counter()
        proc = subprocess.Popen(argv, cwd=cwd, stdout=out, stderr=err, text=True, env=env)
        timer = threading.Timer(TIMEOUT_S, proc.kill)
        timer.start()
        try:
            _pid, status, usage = os.wait4(proc.pid, 0)
        finally:
            timer.cancel()
        elapsed = time.perf_counter() - start
        proc.returncode = os.waitstatus_to_exitcode(status)
        out.seek(0)
        err.seek(0)
        stdout, stderr = out.read(), err.read()
    if proc.returncode != 0:
        raise RuntimeError(f"{argv[0]} exited {proc.returncode}:\n{stderr[-2000:]}")
    return Run(elapsed, stdout, rss_bytes(usage.ru_maxrss), stderr)


def tool_argv(tool: str, workload: Workload, args: argparse.Namespace, work: Path, script: str) -> list[str]:
    """The command line of one script (run in work / workload.directory)."""
    if tool == "hefesto":
        return [str(Path(args.hefesto_cli).resolve()), "--no-log", *workload.hefesto_args, "--magic", "-dnull",
                "-noconsole", "-norc", script]
    if args.magic_image:
        user = ["--user", f"{os.getuid()}:{os.getgid()}"] if hasattr(os, "getuid") else []
        inner = f"/work/{workload.directory}" if workload.directory else "/work"
        return [args.engine, "run", "--rm", "--network=none", *user, "-e", "TZ=UTC", "-e", "LC_ALL=C",
                "-v", f"{work}:/work", "-w", inner, args.magic_image, "magic", "-dnull", "-noconsole", "-norc", script]
    return [args.magic, "-dnull", "-noconsole", "-norc", script]


def find_output(directory: Path, name: str) -> Path | None:
    candidate = directory / name
    return candidate if name and candidate.is_file() else None


def take_output(timing: Timing, workload: Workload, work: Path) -> None:
    """Records the size of the operation's output and removes it (the next base run must not see it)."""
    out = find_output(work / workload.directory, workload.output)
    timing.output_size = out.stat().st_size if out else 0
    if out:
        out.unlink()


def measure(tool: str, workload: Workload, args: argparse.Namespace, work: Path) -> Timing:
    base, op = write_scripts(workload, tool, work)
    cwd = work / workload.directory
    timing = Timing()
    for _ in range(args.repeat):
        timing.base.append(run_measured(tool_argv(tool, workload, args, work, base), cwd))
        timing.op.append(run_measured(tool_argv(tool, workload, args, work, op), cwd))
        take_output(timing, workload, work)
    return timing


def add_common_arguments(parser: argparse.ArgumentParser, workload_names: tuple[str, ...]) -> None:
    parser.add_argument("--hefesto-cli", help="the hefesto-cli executable (required unless --emit)")
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--magic", help="a native magic executable")
    group.add_argument("--magic-image", help="a container image with magic on its PATH (e.g. hefesto-golden:ci)")
    parser.add_argument("--engine", default="docker")
    parser.add_argument("--pdk-root", default=str(REPO / ".cache" / "pdks"))
    parser.add_argument("--workload", action="append", choices=workload_names,
                        help="run only these workloads (repeatable; default all)")
    parser.add_argument("--repeat", type=int, default=3)
    parser.add_argument("--json", help="write the results here")
    parser.add_argument("--emit", metavar="DIR",
                        help="only write the inputs and the scripts of every tool into DIR (for the callgrind "
                             "runs of .github/workflows/perf.yml) and exit")


def check_common_arguments(parser: argparse.ArgumentParser, args: argparse.Namespace) -> None:
    if args.repeat < 1:
        parser.error("--repeat must be at least 1")
    if not args.hefesto_cli and not args.emit:
        parser.error("--hefesto-cli is required")


def emit(workloads: list[Workload], work: Path) -> list[str]:
    """Writes every tool's scripts; returns '<directory> <workload> <tool>' lines for the profiling job."""
    lines = []
    for workload in workloads:
        for tool in workload.tools:
            write_scripts(workload, tool, work)
            lines.append(f"{workload.directory or '.'} {workload.name} {tool}")
    return lines


def requested_tools(workload: Workload, args: argparse.Namespace) -> list[str]:
    with_magic = bool(args.magic or args.magic_image)
    return [tool for tool in workload.tools if tool == "hefesto" or with_magic]


def machine() -> dict:
    return {"machine": platform.platform(), "processor": platform.machine()}
