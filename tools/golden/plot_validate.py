#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Render the plot files with Ghostscript and resvg (m10-plot-route design D2, task 2.8).

golden-capture.yml mode ``plot-validate`` replays the MISC-PLOT cases through hefesto-cli
(``replay.py --output-dir``) and then runs this script on the captured and the replayed files:

- every ``.ps`` file (Magic's captures in ``tests/golden/MISC/cases/MISC-PLOT-*/expected/`` and
  Hefesto's replayed files) goes through
  ``gs -q -dSAFER -dNOPAUSE -dBATCH -sDEVICE=ppmraw -sOutputFile=<tmp>/page-%d.ppm FILE``;
  a non-zero exit status or a PostScript error report (``Error: /<name> in ...``) fails it;
- every Hefesto ``.svg`` file goes through ``resvg FILE <tmp>/out.png``; a non-zero exit status
  (a parse or render error) fails it.

Ghostscript and resvg are CI-only reference tools pinned in ``tools/golden/pins.toml``
(``[ci_tools.*]``); Hefesto never links, ships or runs them (design D2). The verdicts go to
DIR/verdicts.json and DIR/summary.md (the job summary).

Usage:
    plot_validate.py --ps PATH [--ps PATH ...] [--svg PATH ...] [--out DIR] [--gs GS] [--resvg RESVG]
    plot_validate.py --ci-tool NAME   # the pin of NAME as `key=value` lines (the workflow's GITHUB_OUTPUT)
A PATH is a file or a directory searched recursively for ``*.ps`` (``--ps``) or ``*.svg`` (``--svg``).
Exit status: 1 when a file failed or no file was found, else 0.
"""
from __future__ import annotations

import argparse
import json
import re
import subprocess
import sys
import tempfile
from dataclasses import asdict, dataclass
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from goldenlib.pins import load_pins  # noqa: E402

# Ghostscript reports a PostScript error as "Error: /undefined in foo" (after "%%[ " in some builds).
PS_ERROR = re.compile(r"^(?:%%\[ )?Error: /\w+", re.MULTILINE)
TIMEOUT_S = 300
# Magic captures that are invalid PostScript under an approved decision. Ghostscript must still report
# an error for them; a clean render fails, so a stale entry is noticed. Keys are path suffixes, so
# Hefesto's replayed files (plot-validate/replayed/...) never match.
EXPECTED_PS_ERRORS = {
    "MISC-PLOT-03/expected/c.ps": "Q-MISC-42: Magic writes the label text `lab(1` unescaped",
}


@dataclass
class Verdict:
    path: str
    tool: str
    ok: bool
    detail: str = ""


def find_files(paths: list[Path], suffix: str) -> list[Path]:
    """The files named, plus every ``*<suffix>`` under the directories named, sorted and unique."""
    found: set[Path] = set()
    for path in paths:
        if path.is_dir():
            found.update(p for p in path.rglob(f"*{suffix}") if p.is_file())
        elif path.is_file():
            found.add(path)
    return sorted(found)


def run_tool(argv: list[str]) -> tuple[int, str]:
    try:
        done = subprocess.run(argv, capture_output=True, text=True, errors="replace", timeout=TIMEOUT_S,
                              check=False)
    except FileNotFoundError:
        return 127, f"{argv[0]}: not found"
    except subprocess.TimeoutExpired:
        return 124, f"timed out after {TIMEOUT_S} s"
    return done.returncode, (done.stdout + done.stderr).strip()


def expected_error(path: Path) -> str | None:
    text = path.as_posix()
    return next((reason for suffix, reason in EXPECTED_PS_ERRORS.items() if text.endswith(suffix)), None)


def check_postscript(path: Path, gs: str) -> Verdict:
    verdict = render_postscript(path, gs)
    reason = expected_error(path)
    if reason is None:
        return verdict
    if verdict.ok:
        return Verdict(str(path), "ghostscript", False, f"expected a PostScript error ({reason}); it rendered")
    return Verdict(str(path), "ghostscript", True, f"expected PostScript error ({reason})")


def render_postscript(path: Path, gs: str) -> Verdict:
    if path.stat().st_size == 0:  # MISC-PLOT-11: Magic crashed after creating the file (Q-MISC-103)
        return Verdict(str(path), "ghostscript", True, "empty file, skipped")
    with tempfile.TemporaryDirectory() as tmp:
        status, text = run_tool([gs, "-q", "-dSAFER", "-dNOPAUSE", "-dBATCH", "-sDEVICE=ppmraw",
                                 f"-sOutputFile={tmp}/page-%d.ppm", str(path)])
        pages = len(list(Path(tmp).glob("page-*.ppm")))
    error = PS_ERROR.search(text)
    if status != 0 or error:
        return Verdict(str(path), "ghostscript", False, f"exit {status}: {text[-800:]}")
    if pages == 0:
        return Verdict(str(path), "ghostscript", False, "no page rendered")
    return Verdict(str(path), "ghostscript", True, f"{pages} page(s)")


def check_svg(path: Path, resvg: str) -> Verdict:
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp) / "out.png"
        status, text = run_tool([resvg, str(path), str(out)])
        rendered = out.is_file() and out.stat().st_size > 0
    if status != 0 or not rendered:
        return Verdict(str(path), "resvg", False, f"exit {status}: {text[-800:]}")
    return Verdict(str(path), "resvg", True, "rendered")


def summary(verdicts: list[Verdict]) -> str:
    failed = [v for v in verdicts if not v.ok]
    lines = ["## plot-validate (Ghostscript, resvg)", "",
             f"{len(verdicts) - len(failed)} of {len(verdicts)} files passed.", "",
             "| file | tool | verdict | detail |", "| --- | --- | --- | --- |"]
    for v in verdicts:
        detail = v.detail.replace("|", "\\|").replace("\n", " ")[:300]
        lines.append(f"| `{v.path}` | {v.tool} | {'pass' if v.ok else 'FAIL'} | {detail} |")
    return "\n".join(lines) + "\n"


def validate(ps_paths: list[Path], svg_paths: list[Path], gs: str, resvg: str) -> list[Verdict]:
    verdicts = [check_postscript(p, gs) for p in find_files(ps_paths, ".ps")]
    verdicts += [check_svg(p, resvg) for p in find_files(svg_paths, ".svg")]
    return verdicts


def parse_args(argv: list[str]) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("--ps", type=Path, action="append", default=[], help="a .ps file or a directory")
    parser.add_argument("--svg", type=Path, action="append", default=[], help="a Hefesto .svg file or a directory")
    parser.add_argument("--out", type=Path, help="write verdicts.json and summary.md here")
    parser.add_argument("--gs", default="gs", help="the Ghostscript executable")
    parser.add_argument("--resvg", default="resvg", help="the resvg executable")
    parser.add_argument("--ci-tool", help="print the pins.toml [ci_tools.NAME] entry as key=value lines")
    return parser.parse_args(argv)


def ci_tool_lines(name: str) -> str:
    pin = load_pins()["ci_tools"][name]
    return "".join(f"{key}={pin[key]}\n" for key in ("version", "url", "sha256"))


def main(argv: list[str]) -> int:
    args = parse_args(argv)
    if args.ci_tool:
        print(ci_tool_lines(args.ci_tool), end="")
        return 0
    verdicts = validate(args.ps, args.svg, args.gs, args.resvg)
    text = summary(verdicts)
    print(text, end="")
    if args.out is not None:
        args.out.mkdir(parents=True, exist_ok=True)
        (args.out / "verdicts.json").write_text(json.dumps([asdict(v) for v in verdicts], indent=2) + "\n",
                                                encoding="utf-8")
        (args.out / "summary.md").write_text(text, encoding="utf-8")
    if not verdicts:
        print("plot-validate: no .ps or .svg file found", file=sys.stderr)
        return 1
    return 0 if all(v.ok for v in verdicts) else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
