#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The shuttle-drift report (openspec/changes/m13-tapeout-shuttle task 11.3, Q-TAPEOUT-21, -335).

The built-in program profiles hold facts read from the programs' repositories at the commits pinned in
``tools/golden/pins.toml`` ``[program_tools.*]``. This script fetches each repository at its head and
reports what changed since the pin in the facts the profiles hold:

  tt-support-tools    tile tables (tech/<pdk>/tile_sizes.yaml), pin-template names (tech/<pdk>/def/*.def),
                      the precheck check list (precheck/precheck.py), yaml_version (project_info.py)
  cf-precheck         the check list (ALL_CHECKS of src/cf_precheck/check_manager.py)
  gf180mcu-precheck   the precheck script and its slot table (precheck.py)
  Open-Silicon-MPW    the IP categories (ip-categories.json), the info.json keys written by
                      gen_structure.py, the TRL template names

The report is informative: a change is something to re-verify (task 13.1), not a failure. Program files
are read as data; no program code runs. Output: Markdown on stdout (and --summary FILE) and JSON
(--json FILE). Exit status 0, also with changes; 2 when a repository cannot be fetched.

    python3 -I tools/golden/shuttle_drift.py --work DIR [--json drift.json] [--summary FILE]
"""

from __future__ import annotations

import argparse
import json
import re
import subprocess
import sys
import tomllib
from dataclasses import dataclass, field
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
PINS = REPO / "tools" / "golden" / "pins.toml"
TIMEOUT_S = 600


@dataclass
class Fact:
    name: str
    pinned: object
    head: object

    @property
    def changed(self) -> bool:
        return self.pinned != self.head


@dataclass
class ProgramReport:
    program: str
    repo: str
    pinned: str
    head: str
    facts: list[Fact] = field(default_factory=list)
    changed_paths: list[str] = field(default_factory=list)


def git(cwd: Path, *args: str) -> str:
    return subprocess.run(["git", *args], cwd=cwd, check=True, capture_output=True, text=True,
                          timeout=TIMEOUT_S).stdout


def fetch(work: Path, name: str, url: str, pinned: str) -> Path:
    """A blob-less clone of `url` at its default branch head, with the pinned commit fetched too."""
    path = work / name
    if not path.is_dir():
        subprocess.run(["git", "clone", "-q", "--filter=blob:none", url, str(path)], check=True, timeout=TIMEOUT_S)
    subprocess.run(["git", "-C", str(path), "fetch", "-q", "--filter=blob:none", "origin", pinned], check=True,
                   timeout=TIMEOUT_S)
    return path


def show(repo: Path, rev: str, path: str) -> str | None:
    try:
        return git(repo, "show", f"{rev}:{path}")
    except subprocess.CalledProcessError:
        return None


def names(repo: Path, rev: str, pattern: str) -> list[str]:
    """Sorted paths matching a git pathspec glob at `rev`."""
    return sorted(git(repo, "ls-tree", "-r", "--name-only", rev, "--", pattern).split())


def quoted_items(text: str | None, start: str) -> list[str]:
    """The quoted strings of the bracketed list that follows `start` (``ALL_CHECKS = [...]``)."""
    if text is None or start not in text:
        return []
    body = text[text.index(start):]
    body = body[: body.find("]") + 1]
    return re.findall(r"[\"']([^\"']+)[\"']", body)


def yaml_versions(text: str | None) -> list[str]:
    return sorted(set(re.findall(r"yaml_version\D{0,20}(\d+)", text or "")))


def precheck_names(text: str | None) -> list[str]:
    """Check names as tt-support-tools' precheck reports them (``"name": "..."`` entries)."""
    return re.findall(r"[\"']name[\"']\s*:\s*[\"']([^\"']+)[\"']", text or "")


def json_keys(text: str | None) -> list[str]:
    if text is None:
        return []
    try:
        data = json.loads(text)
    except json.JSONDecodeError:
        return ["(not JSON)"]
    return sorted(data) if isinstance(data, dict) else [str(len(data))]


def dict_keys(text: str | None) -> list[str]:
    """Quoted keys of dict literals in a Python file (gen_structure.py's info.json defaults)."""
    return sorted(set(re.findall(r"[\"']([A-Za-z_][A-Za-z0-9_]*)[\"']\s*:", text or "")))


def tt_facts(repo: Path, pin: str) -> list[Fact]:
    tiles = "tech/*/tile_sizes.yaml"
    facts = [Fact("tile tables", {p: show(repo, pin, p) for p in names(repo, pin, tiles)},
                  {p: show(repo, "HEAD", p) for p in names(repo, "HEAD", tiles)})]
    facts.append(Fact("pin-template names", names(repo, pin, "tech/*/def/*.def"), names(repo, "HEAD", "tech/*/def/*.def")))
    facts.append(Fact("precheck check list", precheck_names(show(repo, pin, "precheck/precheck.py")),
                      precheck_names(show(repo, "HEAD", "precheck/precheck.py"))))
    facts.append(Fact("yaml_version", yaml_versions(show(repo, pin, "project_info.py")),
                      yaml_versions(show(repo, "HEAD", "project_info.py"))))
    return facts


def cf_facts(repo: Path, pin: str) -> list[Fact]:
    path = "src/cf_precheck/check_manager.py"
    return [Fact("check list (ALL_CHECKS)", quoted_items(show(repo, pin, path), "ALL_CHECKS"),
                 quoted_items(show(repo, "HEAD", path), "ALL_CHECKS"))]


def gf_facts(repo: Path, pin: str) -> list[Fact]:
    return [Fact("precheck.py", show(repo, pin, "precheck.py"), show(repo, "HEAD", "precheck.py"))]


def ihp_facts(repo: Path, pin: str) -> list[Fact]:
    gen = "gen_structure.py"
    return [Fact("IP categories", json_keys(show(repo, pin, "ip-categories.json")),
                 json_keys(show(repo, "HEAD", "ip-categories.json"))),
            Fact("info.json keys", dict_keys(show(repo, pin, gen)), dict_keys(show(repo, "HEAD", gen))),
            Fact("TRL templates", names(repo, pin, "TRL-templates/*"), names(repo, "HEAD", "TRL-templates/*"))]


# pins.toml key -> (the facts, the paths whose changes are listed)
PROGRAMS = {
    "tt_support_tools": (tt_facts, ["tech", "precheck", "project_info.py"]),
    "cf_precheck": (cf_facts, ["src/cf_precheck"]),
    "gf180mcu_precheck": (gf_facts, ["precheck.py"]),
    "open_silicon_mpw": (ihp_facts, ["ip-categories.json", "gen_structure.py", "TRL-templates"]),
}


def report_program(work: Path, key: str, pin: dict) -> ProgramReport:
    facts_of, paths = PROGRAMS[key]
    repo = fetch(work, key, pin["repo"], pin["commit"])
    head = git(repo, "rev-parse", "HEAD").strip()
    changed = git(repo, "diff", "--name-only", pin["commit"], head, "--", *paths).split()
    return ProgramReport(key, pin["repo"], pin["commit"], head, facts_of(repo, pin["commit"]), changed)


def short(value: object) -> str:
    if isinstance(value, dict):
        return f"{len(value)} files"
    if isinstance(value, list):
        return ", ".join(map(str, value)) if len(value) <= 12 else f"{len(value)} entries"
    if value is None:
        return "(absent)"
    return f"{len(str(value))} bytes"


def markdown(reports: list[ProgramReport]) -> str:
    lines = ["## Shuttle program drift (Q-TAPEOUT-21)", "",
             "Informative: each change below is a fact to re-verify in the built-in profiles (task 13.1).", ""]
    for r in reports:
        state = "unchanged" if r.pinned == r.head else f"head {r.head[:12]}"
        lines.append(f"### {r.program}: pin {r.pinned[:12]}, {state}")
        for fact in r.facts:
            lines.append(f"- {'**changed**' if fact.changed else 'same'}: {fact.name}"
                         + (f" ({short(fact.pinned)} -> {short(fact.head)})" if fact.changed else ""))
        if r.changed_paths:
            lines.append(f"- files changed under the read paths: {len(r.changed_paths)} "
                         f"({', '.join(r.changed_paths[:8])}{', ...' if len(r.changed_paths) > 8 else ''})")
        lines.append("")
    return "\n".join(lines)


def as_json(reports: list[ProgramReport]) -> dict:
    return {"programs": [{"program": r.program, "repo": r.repo, "pinned": r.pinned, "head": r.head,
                          "changed_paths": r.changed_paths,
                          "facts": [{"name": f.name, "changed": f.changed, "pinned": short(f.pinned),
                                     "head": short(f.head)} for f in r.facts]} for r in reports]}


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--work", required=True, help="where the repositories are cloned")
    parser.add_argument("--json")
    parser.add_argument("--summary")
    args = parser.parse_args(argv)
    pins = tomllib.loads(PINS.read_text(encoding="utf-8"))["program_tools"]
    work = Path(args.work)
    work.mkdir(parents=True, exist_ok=True)
    try:
        reports = [report_program(work, key, pins[key]) for key in PROGRAMS]
    except (subprocess.CalledProcessError, subprocess.TimeoutExpired) as error:
        print(f"shuttle_drift: {error}", file=sys.stderr)
        return 2
    text = markdown(reports)
    print(text)
    if args.summary:
        with open(args.summary, "a", encoding="utf-8") as out:
            out.write(text + "\n")
    if args.json:
        Path(args.json).write_text(json.dumps(as_json(reports), indent=2) + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
