#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Run the real-git golden cases COLLAB-GIT-01..03 and check their oracles.

The CI job of m10-diff-collab task 10.4 (Linux and macOS):

    scripts/collab_git_cases.py --cli build/<preset>/src/cli/hefesto-cli \\
        --probe build/<preset>/tests/unit/platform/hefesto_git_log_probe

Each case's input/steps.sh runs with the machine's git in a temporary folder
that is also HOME, so no git configuration outside it is read or written.
What the steps leave behind is compared with input/oracle.json. Exit status:
0 all cases hold, 1 a case fails, 2 usage or no git.
"""

import argparse
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
CASES = ROOT / "tests/golden/COLLAB/cases"
TECH = CASES / "COLLAB-MRG-01/input/drctest.tech"


class Failed(Exception):
    """A case whose result is not its oracle's."""


def check(held, what):
    if not held:
        raise Failed(what)


def run_steps(case, env, scratch):
    """Runs the case's steps; the folder they worked in."""
    result = subprocess.run(
        ["sh", "input/steps.sh"], cwd=CASES / case, env=env, capture_output=True, text=True, timeout=120, check=False
    )
    check(result.returncode == 0, f"steps.sh exits {result.returncode}:\n{result.stdout}{result.stderr}")
    work = re.search(r"^work: (.+)$", result.stdout, re.M)
    check(work is not None, "steps.sh names no work folder")
    path = pathlib.Path(work.group(1))
    check(scratch in path.resolve().parents, f"steps.sh worked outside the scratch folder: {path}")
    return path


def rects(mag, layer):
    """The rectangles of one layer of a cell file."""
    section = re.search(rf"^<< {layer} >>\n((?:rect .*\n)*)", mag, re.M)
    lines = section.group(1).splitlines() if section else []
    return sorted([int(v) for v in line.split()[1:]] for line in lines)


def check_setup(work, oracle):
    data = oracle["data"]
    check((work / ".gitattributes").read_text() == data["gitattributes"] + "\n", ".gitattributes")
    check((work / ".gitignore").read_text() == data["gitignore"] + "\n", ".gitignore")
    config = (work / "config.txt").read_text()
    check("diff.hefesto.command=hefesto-cli diff --git-driver" in config, "the diff driver")
    check(f"merge.hefesto.driver=hefesto-cli merge {data['merge_driver_args']}" in config, "the merge driver")
    first = (work / "first.txt").read_text()
    for item in (".gitattributes", ".gitignore", "diff.hefesto.command", "merge.hefesto.driver"):
        check(item in first, f"the first run does not print its change of {item}")
    check((work / "second.txt").read_text() == "git setup: nothing to change\n", "the second run changes something")


def check_drivers(work, oracle):
    data = oracle["data"]
    diff = (work / "diff.txt").read_text().splitlines()
    check(
        diff == ["diff --hefesto a/top.mag b/top.mag", "top: paint added metal1 0 0 10 10"],
        "git diff prints:\n" + "\n".join(diff),
    )
    check(int((work / "merge-exit.txt").read_text()) == data["merge_exit"], "git merge's exit status")
    merged = (work / "merged.mag").read_text()
    check(rects(merged, "metal1") == sorted(data["metal1"]), f"the merged cell:\n{merged}")
    check(f"timestamp {data['timestamp']}\n" in merged, "the merged timestamp")


def check_fsmonitor(work, _oracle):
    # steps.sh checked the marker: absent after the probe, present after a
    # plain `git status`.
    log = (work / "log.txt").read_text().splitlines()
    check(len(log) == 1 and re.fullmatch(r"[0-9a-f]{40,64} base", log[0]), f"the log: {log}")


CHECKS = {"COLLAB-GIT-01": check_setup, "COLLAB-GIT-02": check_drivers, "COLLAB-GIT-03": check_fsmonitor}


def environment(args, scratch):
    """An environment of its own: HOME, git configuration and PATH."""
    tools = scratch / "bin"
    tools.mkdir()
    # git runs the drivers by the name `git setup` configured. The merge
    # driver has no project or PDK store here, so it is told the technology.
    wrapper = tools / "hefesto-cli"
    wrapper.write_text(
        "#!/bin/sh\n"
        'if [ "$1" = merge ]; then shift; set -- merge --tech "$HEFESTO_TEST_TECH" "$@"; fi\n'
        'exec "$HEFESTO_TEST_CLI" "$@"\n'
    )
    wrapper.chmod(0o755)
    env = {key: value for key, value in os.environ.items() if not key.startswith("GIT_")}
    env.update(
        HOME=str(scratch),
        XDG_CONFIG_HOME=str(scratch / "config"),
        TMPDIR=str(scratch),
        GIT_CONFIG_NOSYSTEM="1",
        PATH=f"{tools}{os.pathsep}{env['PATH']}",
        HEFESTO_CLI="hefesto-cli",
        HEFESTO_TEST_CLI=str(args.cli.resolve()),
        HEFESTO_TEST_TECH=str(TECH),
        HEFESTO_GIT_LOG_PROBE=str(args.probe.resolve()),
    )
    return env


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--cli", type=pathlib.Path, required=True, help="the hefesto-cli executable")
    parser.add_argument("--probe", type=pathlib.Path, required=True, help="the hefesto_git_log_probe executable")
    args = parser.parse_args()
    if shutil.which("git") is None:
        print("git is not installed", file=sys.stderr)
        return 2
    failed = 0
    for case, check_case in CHECKS.items():
        with tempfile.TemporaryDirectory(prefix="hefesto-git-") as folder:
            scratch = pathlib.Path(folder).resolve()
            try:
                work = run_steps(case, environment(args, scratch), scratch)
                check_case(work, json.loads((CASES / case / "input/oracle.json").read_text()))
                print(f"{case}: ok")
            except Failed as error:
                failed += 1
                print(f"{case}: FAILED: {error}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
