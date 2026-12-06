#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Replay the hand-oracle DIGITAL cases through hefesto-cli (openspec/changes/m10-digital-flow design D16, task 6.1).

Runs the ``cli`` steps of every ``tests/golden/DIGITAL/cases/<ID>/expected/hand/oracle.json`` whose ``digital.toml``
says ``replay = "cli"`` (schema in ``authoring/digital_cases.py``). Each case runs in a scratch copy of its
``input/`` (``TZ=UTC``, ``LC_ALL=C``); the ``generated`` inputs are written first; then each step runs
``hefesto-cli --pdk-root=<root> <args>`` there and its ``expect`` is checked: ``exit``, ``diagnostics`` (a line of
stdout or stderr holding the code and every ``contains`` text), ``absent``, ``files`` (SHA-256 and size), ``json``
(``digital-json`` after removing the ``ignore`` members from both sides) and ``json_subset``.

A case is SKIPPED, not failed, while hefesto-cli lacks the digital area: a step whose output holds
``CMD-DISPATCH-001`` (unknown command), ``CORE-NOTIMPL-012`` (the change's not-implemented code) or an unknown
``--block-import`` option. ``unit`` steps are left to the unit tests of tests/unit/digital/.

The DF-RUN cases (round 2) drive the scripted fake ``librelane`` (``fake_librelane/fake_librelane.py``): in step
arguments and in ``json_subset`` values, ``{work}`` is the scratch copy (symbolic links resolved), ``{fake}`` the
fake's path and ``{repo}`` the repository. Every step runs with ``HOME`` and ``XDG_STATE_HOME`` inside the
scratch copy, so the user settings it writes (installations, consent) stay there, and ``SHELL=/bin/sh``.
``expect.output`` lists texts stdout or stderr must contain; ``expect.wait`` lists paths to wait for (up to 120 s) before the checks, for runs that outlive the command that
started them. A case is also skipped while hefesto-cli lacks ``--flow-run``.

Usage (from tools/golden):

    python3 digital_replay.py --hefesto-cli <path> [--pdk-root <dir>] [CASE_DIR ...]

Exit status: 0 when nothing failed (77 when every selected case was skipped, for CTest), 1 on a failure.
"""
from __future__ import annotations

import argparse
import copy
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
import tomllib
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

from compare import compare_bytes  # noqa: E402

REPO = HERE.parents[1]
CASES = REPO / "tests" / "golden" / "DIGITAL" / "cases"
SKIP_MARKERS = ("CMD-DISPATCH-001", "CORE-NOTIMPL-012", "unknown option '--block-import'",
                "unknown option \"--block-import\"", "unknown option '--flow-run'")
FAKE_LIBRELANE = HERE / "fake_librelane" / "fake_librelane.py"
WAIT_SECONDS = 120
# The oracle's pinned PDK version is not installed under the PDK root (APP-PIN-001): the case cannot run here.
PDK_MISSING = "APP-PIN-001"
SKIP = 77


class Skip(Exception):
    """hefesto-cli lacks the commands the case needs."""


def cli_cases(root: Path = CASES) -> list[Path]:
    return sorted(p.parent for p in root.glob("*/digital.toml")
                  if tomllib.loads(p.read_text(encoding="utf-8")).get("replay") == "cli")


def write_generated(work: Path, entries: list[dict]) -> None:
    """The large inputs of ``generated``: ``from`` without its final ``}\\n``, spaces, then ``}\\n`` (``pad_to``)."""
    for entry in entries:
        source = (work / entry["from"]).read_bytes()
        body = source[:-2] if source.endswith(b"}\n") else source
        data = body + b" " * (entry["pad_to"] - len(body) - 2) + b"}\n"
        if hashlib.sha256(data).hexdigest() != entry["sha256"]:
            raise ValueError(f"generated {entry['path']}: SHA-256 differs from the oracle")
        target = work / entry["path"]
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)


def _without(value, path: list[str]):
    if not path or not isinstance(value, dict):
        return
    if len(path) == 1:
        value.pop(path[0], None)
    else:
        _without(value.get(path[0]), path[1:])


def _subset_difference(expected, actual, where: str) -> str | None:
    if isinstance(expected, dict):
        if not isinstance(actual, dict):
            return f"{where}: expected an object"
        for key, value in expected.items():
            if key not in actual:
                return f"{where}.{key}: missing"
            found = _subset_difference(value, actual[key], f"{where}.{key}")
            if found:
                return found
        return None
    if isinstance(expected, list):
        if not isinstance(actual, list) or len(actual) != len(expected):
            return f"{where}: expected {len(expected)} elements"
        for index, (exp, act) in enumerate(zip(expected, actual)):
            found = _subset_difference(exp, act, f"{where}[{index}]")
            if found:
                return found
        return None
    return None if expected == actual and type(expected) is type(actual) else f"{where}: expected {expected!r}, got {actual!r}"


def expand(value, work: Path):
    """``{work}``, ``{fake}`` and ``{repo}`` in strings, recursively."""
    if isinstance(value, str):
        return (value.replace("{work}", str(work)).replace("{fake}", str(FAKE_LIBRELANE))
                .replace("{repo}", str(REPO)))
    if isinstance(value, list):
        return [expand(v, work) for v in value]
    if isinstance(value, dict):
        return {k: expand(v, work) for k, v in value.items()}
    return value


def wait_for(work: Path, paths: list[str]) -> None:
    deadline = time.monotonic() + WAIT_SECONDS
    while time.monotonic() < deadline and not all((work / p).exists() for p in paths):
        time.sleep(0.2)


def _check_diagnostics(output: str, wanted: list[dict]) -> list[str]:
    lines = output.splitlines()
    problems = []
    for item in wanted:
        if not any(item["code"] in line and all(t in line for t in item.get("contains", [])) for line in lines):
            problems.append(f"no diagnostic {item['code']} containing {item.get('contains', [])}")
    return problems


def _check_files(work: Path, expect: dict) -> list[str]:
    problems = [f"{p} exists" for p in expect.get("absent", []) if (work / p).exists()]
    for rel, want in expect.get("files", {}).items():
        path = work / rel
        if not path.is_file():
            problems.append(f"{rel} missing")
            continue
        data = path.read_bytes()
        if hashlib.sha256(data).hexdigest() != want["sha256"] or len(data) != want["bytes"]:
            problems.append(f"{rel}: content differs from the source")
    return problems


def _check_json(case_dir: Path, work: Path, expect: dict) -> list[str]:
    problems = []
    for rel, want in expect.get("json", {}).items():
        path = work / rel
        if not path.is_file():
            problems.append(f"{rel} missing")
            continue
        sides = [json.loads((case_dir / want["expected"]).read_text(encoding="utf-8")),
                 json.loads(path.read_text(encoding="utf-8"))]
        for member in want.get("ignore", []):
            for side in sides:
                _without(side, member.split("."))
        result = compare_bytes(*(json.dumps(s).encode() for s in sides), want.get("comparator", "digital-json"))
        if not result.equal:
            problems.append(f"{rel}: {result.detail}")
    for rel, want in expect.get("json_subset", {}).items():
        path = work / rel
        found = f"{rel} missing" if not path.is_file() else _subset_difference(
            expand(want, work), json.loads(path.read_text(encoding="utf-8")), rel)
        if found:
            problems.append(found)
    return problems


def run_step(cli: Path, pdk_root: Path | None, work: Path, step: dict, timeout: int,
             trust: str | None = None) -> tuple[int, str]:
    """``trust``: the oracle's PDK variant, passed as ``--trust-pdk`` so a batch run sources its startup file."""
    args = [str(cli), *([f"--pdk-root={pdk_root}"] if pdk_root else []),
            *(["--trust-pdk", trust] if trust else []), *expand(step["args"], work)]
    env = {**os.environ, "TZ": "UTC", "LC_ALL": "C", "HOME": str(work / ".home"),
           "XDG_STATE_HOME": str(work / ".state"), "SHELL": "/bin/sh"}
    done = subprocess.run(args, cwd=work, env=env, capture_output=True, timeout=timeout, check=False)
    output = done.stdout.decode("utf-8", "replace") + "\n" + done.stderr.decode("utf-8", "replace")
    if any(marker in output for marker in SKIP_MARKERS):
        raise Skip(f"step '{step['name']}': hefesto-cli lacks the digital commands")
    if PDK_MISSING in output:
        raise Skip(f"step '{step['name']}': the oracle's PDK is not installed under the PDK root")
    return done.returncode, output


def check_step(case_dir: Path, work: Path, step: dict, returncode: int, output: str) -> list[str]:
    expect = step["expect"]
    wait_for(work, expect.get("wait", []))
    problems = []
    if "exit" in expect and returncode != expect["exit"]:
        problems.append(f"exit {returncode}, expected {expect['exit']}")
    problems += _check_diagnostics(output, expect.get("diagnostics", []))
    problems += [f"output lacks {t!r}" for t in expand(expect.get("output", []), work) if t not in output]
    problems += _check_files(work, expect)
    problems += _check_json(case_dir, work, expect)
    return [f"{step['name']}: {p}" for p in problems]


def replay_case(cli: Path, case_dir: Path, pdk_root: Path | None = None, timeout: int = 300) -> tuple[str, list[str]]:
    oracle = json.loads((case_dir / "expected" / "hand" / "oracle.json").read_text(encoding="utf-8"))
    steps = [s for s in oracle["steps"] if s["mode"] == "cli"]
    with tempfile.TemporaryDirectory(prefix=f"{case_dir.name}-") as tmp:
        work = Path(tmp).resolve() / "work"
        shutil.copytree(case_dir / "input", work)
        write_generated(work, copy.deepcopy(oracle.get("generated", [])))
        problems: list[str] = []
        try:
            for step in steps:
                returncode, output = run_step(cli, pdk_root, work, step, timeout, oracle.get("pdk", {}).get("name"))
                problems += check_step(case_dir, work, step, returncode, output)
        except Skip as skipped:
            return "SKIP", [str(skipped)]
    return ("FAIL" if problems else "PASS"), problems


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("cases", nargs="*", type=Path, help="case directories (default: every cli case)")
    parser.add_argument("--hefesto-cli", type=Path, required=True)
    parser.add_argument("--pdk-root", type=Path, default=None, help="PDK root passed as --pdk-root")
    parser.add_argument("--timeout", type=int, default=300, help="seconds per step")
    args = parser.parse_args(argv)
    cases = args.cases or cli_cases()
    verdicts = []
    for case_dir in cases:
        verdict, problems = replay_case(args.hefesto_cli, case_dir.resolve(), args.pdk_root, args.timeout)
        verdicts.append(verdict)
        print(f"{verdict} {case_dir.name}" + "".join(f"\n  {p}" for p in problems))
    if "FAIL" in verdicts:
        return 1
    return SKIP if verdicts and all(v == "SKIP" for v in verdicts) else 0


if __name__ == "__main__":
    sys.exit(main())
