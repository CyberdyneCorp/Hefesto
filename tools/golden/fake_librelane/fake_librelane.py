#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""A scripted stand-in for the ``librelane`` command (openspec/changes/m10-digital-flow task 6.4, design D16).

Hefesto never bundles or runs LibreLane on a developer machine; its launch, progress, status and cancellation are
tested against this fake. It accepts LibreLane 3.0.17's command line (``--bare-version``, ``--manual-pdk``,
``--pdk-root``, ``--pdk``, ``--scl``, ``--run-tag``, ``--flow``, ``--from``, ``--to``, ``--skip``, ``--only``,
``-j``, ``--containerized``, ``--container-mount``, then the configuration file) and grows
``<config dir>/runs/<tag>/`` step by step with the real step-directory naming: ``<NN>-<slug>``, ``NN`` padded to
the digits of the step count, the slug made from the step id as LibreLane makes it. Steps come from the bundled
step list (``assets/digital/librelane-3.0.17-steps.json``) or are replayed from a committed fixture run
(``tests/golden/DIGITAL/fixtures/librelane-3.0.17/sky130A/spm/runs/fixture``), whose step directories, logs,
``resolved.json`` and ``final/`` are copied in order.

The behaviour is read from the JSON scenario named by ``FAKE_LIBRELANE_SCENARIO`` (an installation environment
override in Hefesto); every member is optional:

``version`` (``"3.0.17"``), ``version_exit`` (0), ``version_stderr`` (""), ``version_sleep`` (0 s: a hang when
large), ``flow`` (``"Classic"``), ``steps`` (a count of the flow's first steps, or a list of step ids; default
every step of the flow), ``fixture`` (a fixture run directory to replay instead), ``step_delay`` (seconds per
step, 0.02), ``final`` (true: write ``final/metrics.json``), ``exit`` (0), ``deferred_error`` (false: write
``error.log`` after ``final/``, the "completed with errors" shape), ``fail_at`` (a step ordinal after whose start
the run stops with exit 1 and no ``final/``), ``hang_at`` (a step ordinal at which the fake stops progressing and
waits for signals), ``signals`` (``{"SIGINT": "ignore"|"exit", "SIGTERM": ...}``; default exit with 128 + the
signal), ``metrics`` (the ``metrics`` object of each ``state_out.json``).

Every run writes ``fake-argv.json`` (argv, working directory, PDK_ROOT, PDK and the scenario path) and
``fake-events.jsonl`` (one JSON object per event, with a monotonic timestamp in seconds: start, each step,
each signal received, exit) into the run directory.
"""
from __future__ import annotations

import json
import os
import re
import shutil
import signal
import sys
import time
from datetime import datetime
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
STEPS_ASSET = REPO / "assets" / "digital" / "librelane-3.0.17-steps.json"
VALUE_OPTIONS = {"--pdk-root", "--pdk", "--scl", "--run-tag", "--flow", "--from", "--to", "--skip", "--only", "-j",
                 "--container-mount"}
FLAG_OPTIONS = {"--manual-pdk", "--containerized"}


def step_slug(step_id: str) -> str:
    """LibreLane's step-directory slug: lower case, other than [A-Za-z0-9_-. ] removed, spaces/dots runs -> '-'."""
    kept = re.sub(r"[^A-Za-z0-9_\-. ]", "", step_id).lower()
    return re.sub(r"[ .]+", "-", kept)


def parse_args(argv: list[str]) -> tuple[dict, list[str]]:
    options: dict = {"--skip": []}
    rest = []
    i = 0
    while i < len(argv):
        word = argv[i]
        if word in VALUE_OPTIONS and i + 1 < len(argv):
            if word == "--skip":
                options["--skip"].append(argv[i + 1])
            else:
                options[word] = argv[i + 1]
            i += 2
            continue
        if word in FLAG_OPTIONS or word == "--bare-version":
            options[word] = True
        else:
            rest.append(word)
        i += 1
    return options, rest


def load_scenario() -> tuple[dict, str]:
    path = os.environ.get("FAKE_LIBRELANE_SCENARIO", "")
    if not path:
        return {}, ""
    return json.loads(Path(path).read_text(encoding="utf-8")), path


def flow_steps(flow: str, spec) -> list[str]:
    data = json.loads(STEPS_ASSET.read_text(encoding="utf-8"))
    ids = [s["id"] for s in data["flows"][flow]["steps"]]
    if isinstance(spec, list):
        return [str(s) for s in spec]
    if isinstance(spec, int):
        return ids[:spec]
    return ids


class Events:
    def __init__(self, path: Path):
        self.path = path
        self.t0 = time.monotonic()

    def log(self, kind: str, **fields) -> None:
        record = {"t": round(time.monotonic() - self.t0, 3), "event": kind, **fields}
        with self.path.open("a", encoding="utf-8") as out:
            out.write(json.dumps(record, sort_keys=True) + "\n")


def install_signals(scenario: dict, events: Events) -> None:
    actions = scenario.get("signals", {})

    def handler(signum, _frame):
        name = signal.Signals(signum).name
        action = actions.get(name, "exit")
        events.log("signal", signal=name, action=action)
        if action != "ignore":
            events.log("exit", status=128 + signum)
            os._exit(128 + signum)

    for sig in (signal.SIGINT, signal.SIGTERM):
        signal.signal(sig, handler)


def append(path: Path, text: str) -> None:
    with path.open("a", encoding="utf-8") as out:
        out.write(text)


def write_json(path: Path, value) -> None:
    path.write_text(json.dumps(value, indent=4, sort_keys=True) + "\n", encoding="utf-8")


class Run:
    def __init__(self, run_dir: Path, scenario: dict, events: Events):
        self.dir = run_dir
        self.scenario = scenario
        self.events = events
        self.delay = float(scenario.get("step_delay", 0.02))

    def finished_count(self) -> int:
        return sum(1 for d in self.dir.iterdir() if d.is_dir() and re.match(r"^\d+-", d.name)
                   and (d / "state_out.json").exists())

    def wait_forever(self) -> None:
        self.events.log("hang")
        while True:
            time.sleep(0.05)

    def synth_step(self, ordinal: int, width: int, step_id: str) -> None:
        name = f"{ordinal:0{width}d}-{step_slug(step_id)}"
        step = self.dir / name
        step.mkdir(exist_ok=True)
        write_json(step / "config.json", {"meta": {"step": step_id}})
        write_json(step / "state_in.json", {})
        append(self.dir / "flow.log", f"Running '{step_id}' at '{step}'…\n")
        self.events.log("step", ordinal=ordinal, id=step_id, dir=name)
        self.pause(ordinal)
        (step / f"{step_slug(step_id)}.log").write_text(f"{step_id} done\n", encoding="utf-8")
        (step / "runtime.txt").write_text("0:00:00.020\n", encoding="utf-8")
        metrics = dict(self.scenario.get("metrics", {"design__instance__count": ordinal}))
        write_json(step / "state_out.json", {"metrics": metrics})

    def replay_step(self, source: Path) -> None:
        ordinal = int(source.name.split("-", 1)[0])
        target = self.dir / source.name
        target.mkdir(exist_ok=True)
        for name in ("config.json", "state_in.json"):
            if (source / name).exists():
                shutil.copy2(source / name, target / name)
        append(self.dir / "flow.log", f"Running step at '{target}'…\n")
        self.events.log("step", ordinal=ordinal, dir=source.name)
        self.pause(ordinal)
        for item in source.iterdir():
            if item.is_file() and item.name not in ("config.json", "state_in.json", "state_out.json"):
                shutil.copy2(item, target / item.name)
        if (source / "state_out.json").exists():
            shutil.copy2(source / "state_out.json", target / "state_out.json")

    def pause(self, ordinal: int) -> None:
        if self.scenario.get("hang_at") == ordinal:
            self.wait_forever()
        if self.scenario.get("fail_at") == ordinal:
            append(self.dir / "error.log", f"[ERROR] step {ordinal} failed\n")
            self.events.log("exit", status=1)
            sys.exit(1)
        time.sleep(self.delay)

    def finish(self, fixture: Path | None) -> int:
        if self.scenario.get("final", True):
            final = self.dir / "final"
            if fixture is not None and (fixture / "final").is_dir():
                shutil.copytree(fixture / "final", final, dirs_exist_ok=True)
            else:
                final.mkdir(exist_ok=True)
                write_json(final / "metrics.json", self.scenario.get("metrics", {"design__instance__count": 1}))
                (final / "metrics.csv").write_text("Metric,Value\n", encoding="utf-8")
        if self.scenario.get("deferred_error", False):
            append(self.dir / "error.log", "[ERROR] LVS checker: 1 net mismatch\n")
        status = int(self.scenario.get("exit", 0))
        self.events.log("exit", status=status)
        return status


def run_flow(options: dict, rest: list[str], scenario: dict, scenario_path: str) -> int:
    if not rest:
        print("fake_librelane: no configuration file", file=sys.stderr)
        return 2
    config = Path(rest[-1]).resolve()
    tag = options.get("--run-tag") or datetime.now().strftime("RUN_%Y-%m-%d_%H-%M-%S")
    run_dir = config.parent / "runs" / tag
    run_dir.mkdir(parents=True, exist_ok=True)
    events = Events(run_dir / "fake-events.jsonl")
    install_signals(scenario, events)
    write_json(run_dir / "fake-argv.json", {"argv": sys.argv[1:], "cwd": os.getcwd(),
                                            "PDK_ROOT": os.environ.get("PDK_ROOT"), "PDK": os.environ.get("PDK"),
                                            "scenario": scenario_path})
    events.log("start", tag=tag)
    run = Run(run_dir, scenario, events)
    fixture = Path(scenario["fixture"]) if scenario.get("fixture") else None
    done = run.finished_count()
    if fixture is not None:
        if (fixture / "resolved.json").exists():
            shutil.copy2(fixture / "resolved.json", run_dir / "resolved.json")
        sources = sorted((d for d in fixture.iterdir() if d.is_dir() and re.match(r"^\d+-", d.name)),
                         key=lambda d: int(d.name.split("-", 1)[0]))
        for source in sources[done:]:
            run.replay_step(source)
    else:
        write_json(run_dir / "resolved.json", {"DESIGN_NAME": "fake", **scenario.get("resolved", {})})
        steps = flow_steps(options.get("--flow") or scenario.get("flow", "Classic"), scenario.get("steps"))
        width = len(str(len(steps)))
        for ordinal, step_id in enumerate(steps, start=1):
            if ordinal > done and step_id not in options["--skip"]:
                run.synth_step(ordinal, width, step_id)
    return run.finish(fixture)


def main(argv: list[str]) -> int:
    scenario, scenario_path = load_scenario()
    options, rest = parse_args(argv)
    if options.get("--bare-version"):
        time.sleep(float(scenario.get("version_sleep", 0)))
        if scenario.get("version_stderr"):
            print(scenario["version_stderr"], file=sys.stderr)
        print(scenario.get("version", "3.0.17"))
        return int(scenario.get("version_exit", 0))
    return run_flow(options, rest, scenario, scenario_path)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
