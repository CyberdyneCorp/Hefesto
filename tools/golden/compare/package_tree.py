#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Comparators ``package-tree`` and ``program-verdicts`` of the shuttle packages (m13-tapeout-shuttle design D13,
task 5.3).

``package-tree``
    A package folder compared as its listing: one ``<sha256>  <path>`` line per regular file, sorted by the
    path's bytes, the format of ``MANIFEST.sha256`` and of coreutils ``sha256sum``. ``listing(folder)`` writes
    it; the canonical form of a listing is its lines with surrounding blanks removed, sorted by path, one per
    path. Two listings are compared pairwise and every difference is named: ``missing <path>`` (expected, not
    in the actual tree), ``extra <path>`` (in the actual tree only) and ``changed <path>`` (both, different
    SHA-256), in path order. A line that is not ``<64 hex>  <path>`` is reported as ``malformed line N``.
    ``compare_trees(expected_dir, actual_dir, delegates)`` compares two folders: paths matching a pattern of
    ``delegates`` (``{"lef/*.lef": "lef-text"}``, fnmatch) are compared with that comparator of
    tools/golden/compare instead of by SHA-256, so a text file differing only where its comparator allows
    is not ``changed``.
``program-verdicts``
    The normalised verdicts of a program's precheck (tools/golden/shuttle_validate.py ``validate``): a JSON
    object with a ``verdicts`` list, or the list itself. The canonical form keeps, in the program's order,
    one ``<check>\\t<verdict>`` line per entry; reasons, durations and log text are dropped. A text that is
    not such JSON canonicalizes to ``not verdict JSON`` followed by its bytes.

Self-test on hand-made pairs (missing, extra and changed path, a delegated text file, verdict noise):

    python3 -I tools/golden/compare/package_tree.py --self-test
"""
from __future__ import annotations

import fnmatch
import hashlib
import json
import re
import sys
import tempfile
from pathlib import Path

NAME = "package-tree"
VERDICTS_NAME = "program-verdicts"
_LINE = re.compile(r"^([0-9a-f]{64})  (.+)$")


def listing(folder: Path) -> bytes:
    """The ``sha256sum`` lines of every regular file under ``folder``, sorted by path bytes."""
    root = Path(folder)
    paths = sorted((p for p in root.rglob("*") if p.is_file()), key=lambda p: p.relative_to(root).as_posix().encode())
    return b"".join(f"{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.relative_to(root).as_posix()}\n".encode()
                    for p in paths)


def parse(data: bytes) -> tuple[dict[str, str], list[str]]:
    """``{path: sha256}`` of a listing, and the problems (malformed lines, duplicate paths)."""
    entries: dict[str, str] = {}
    problems = []
    for number, raw in enumerate(data.decode("utf-8", errors="replace").splitlines(), start=1):
        line = raw.strip()
        if not line:
            continue
        match = _LINE.match(line)
        if match is None:
            problems.append(f"malformed line {number}: {line[:80]!r}")
            continue
        digest, path = match.groups()
        if path in entries:
            problems.append(f"duplicate path {path}")
        entries[path] = digest
    return entries, problems


def canonicalize(data: bytes) -> bytes:
    entries, problems = parse(data)
    lines = [f"{digest}  {path}" for path, digest in sorted(entries.items(), key=lambda e: e[0].encode())]
    return "\n".join(problems + lines).encode() + b"\n"


def differences(expected: dict[str, str], actual: dict[str, str], same=None) -> list[str]:
    """``missing``/``extra``/``changed`` lines in path order; ``same(path)`` overrides the SHA-256 test."""
    out = []
    for path in sorted(set(expected) | set(actual), key=str.encode):
        if path not in actual:
            out.append(f"missing {path}")
        elif path not in expected:
            out.append(f"extra {path}")
        elif expected[path] != actual[path] and not (same is not None and same(path)):
            out.append(f"changed {path}")
    return out


def compare(expected: bytes, actual: bytes) -> str | None:
    """Pairwise verdict of two listings: None when equal, else every difference, one per line."""
    exp, exp_problems = parse(expected)
    act, act_problems = parse(actual)
    found = [f"expected: {p}" for p in exp_problems] + [f"actual: {p}" for p in act_problems]
    found += differences(exp, act)
    return "; ".join(found) if found else None


def compare_trees(expected_dir: Path, actual_dir: Path, delegates: dict[str, str] | None = None) -> list[str]:
    """Differences between two package folders; files matching a ``delegates`` pattern are compared with
    that comparator (tools/golden/compare ``compare_bytes``)."""
    exp, _ = parse(listing(expected_dir))
    act, _ = parse(listing(actual_dir))
    delegates = delegates or {}

    def same(path: str) -> bool:
        comparator = next((c for pattern, c in delegates.items() if fnmatch.fnmatchcase(path, pattern)), None)
        if comparator is None:
            return False
        from compare import compare_bytes  # the package of this module, imported only when delegating
        return compare_bytes((Path(expected_dir) / path).read_bytes(), (Path(actual_dir) / path).read_bytes(),
                             comparator).equal

    return differences(exp, act, same)


def canonicalize_verdicts(data: bytes) -> bytes:
    try:
        value = json.loads(data.decode("utf-8"))
        entries = value["verdicts"] if isinstance(value, dict) else value
        lines = [f"{entry['check']}\t{entry['verdict']}" for entry in entries]
    except (ValueError, KeyError, TypeError):
        return b"not verdict JSON\n" + data
    return ("\n".join(lines) + "\n").encode("utf-8")


# --- self-test ----------------------------------------------------------------------------------------

def _line(path: str, content: bytes) -> bytes:
    return f"{hashlib.sha256(content).hexdigest()}  {path}\n".encode()


_BASE = _line("gds/top.gds", b"G") + _line("info.yaml", b"Y") + _line("src/project.v", b"V")

# (label, expected listing, actual listing, expected verdict: None or the difference text)
LISTING_PAIRS = (
    ("identical", _BASE, _BASE, None),
    ("order and blank lines ignored", _BASE, b"\n" + b"".join(reversed(_BASE.splitlines(keepends=True))), None),
    ("missing path", _BASE, _line("gds/top.gds", b"G") + _line("info.yaml", b"Y"), "missing src/project.v"),
    ("extra path", _BASE, _BASE + _line("zz.txt", b"Z"), "extra zz.txt"),
    ("changed path", _BASE, _line("gds/top.gds", b"G2") + _line("info.yaml", b"Y") + _line("src/project.v", b"V"),
     "changed gds/top.gds"),
    ("malformed line", _BASE, _BASE + b"not a manifest line\n", "actual: malformed line 4: 'not a manifest line'"),
)

VERDICT_PAIRS = (
    ("noise dropped", b'{"verdicts": [{"check": "Pin check", "verdict": "pass", "reason": "x"}]}',
     b'[{"check": "Pin check", "verdict": "pass", "duration_s": 1.5}]', True),
    ("verdict differs", b'[{"check": "Pin check", "verdict": "pass"}]', b'[{"check": "Pin check", "verdict": "fail"}]',
     False),
    ("order differs", b'[{"check": "A", "verdict": "pass"}, {"check": "B", "verdict": "pass"}]',
     b'[{"check": "B", "verdict": "pass"}, {"check": "A", "verdict": "pass"}]', False),
)


def _tree_self_test(report) -> int:
    """Two folders: a LEF differing only in a progress line (delegated to lef-text) is not changed."""
    with tempfile.TemporaryDirectory() as tmp:
        exp, act = Path(tmp, "exp"), Path(tmp, "act")
        for root, lef in ((exp, b"MACRO top\nEND top\n"), (act, b"MACRO top\n(This can take a while!)\nEND top\n")):
            (root / "lef").mkdir(parents=True)
            (root / "lef" / "top.lef").write_bytes(lef)
            (root / "info.yaml").write_bytes(b"yaml_version: 6\n")
        (act / "extra.txt").write_bytes(b"x")
        plain = compare_trees(exp, act)
        delegated = compare_trees(exp, act, {"lef/*.lef": "lef-text"})
    failures = 0
    for label, got, want in (("folders, no delegate", plain, ["extra extra.txt", "changed lef/top.lef"]),
                             ("folders, lef-text delegate", delegated, ["extra extra.txt"])):
        ok = got == want
        failures += not ok
        report(ok, f"{NAME} {label}: {got}")
    return failures


def self_test(stream=sys.stdout) -> int:
    failures = 0

    def report(ok: bool, message: str) -> None:
        print(f"{'ok  ' if ok else 'FAIL'} {message}", file=stream)

    for label, expected, actual, want in LISTING_PAIRS:
        got = compare(expected, actual)
        ok = got == want
        failures += not ok
        report(ok, f"{NAME} {label}: {got or 'equivalent'}")
    for label, expected, actual, should_match in VERDICT_PAIRS:
        ok = (canonicalize_verdicts(expected) == canonicalize_verdicts(actual)) == should_match
        failures += not ok
        report(ok, f"{VERDICTS_NAME} {label}")
    failures += _tree_self_test(report)
    total = len(LISTING_PAIRS) + len(VERDICT_PAIRS) + 2
    print(f"self-test: {total - failures}/{total} passed", file=stream)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))  # tools/golden, for the delegated comparators
    if sys.argv[1:] != ["--self-test"]:
        print("usage: package_tree.py --self-test", file=sys.stderr)
        raise SystemExit(2)
    raise SystemExit(self_test())
