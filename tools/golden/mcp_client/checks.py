# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Setup operations, the equivalent-script run and the file checks of an MCP golden case.

``setup`` (header list, run before the server starts):
  ``{"enable": {"classes": "read,edit", "extra": [...]}}``  ``hefesto-cli mcp enable --project {project} --yes``
  ``{"cli": [...], "status": 0}``    another ``hefesto-cli`` command line
  ``{"symlink": {"path": P, "target": T}}``, ``{"write": {"path": P, "text": T}}``  (relative to the project)

``parity`` (header object): ``{"script": F, "compare": "text" | "mag_records", ...}``. The equivalent
script ``F`` (next to the transcript) runs through ``hefesto-cli --magic -dnull -noconsole`` in the
parity project; it prints each value between ``@@MCP-PARITY <name>@@`` and ``@@MCP-PARITY-END@@``
lines, and the values replace the transcript's ``{"$parity": <name>}`` placeholders.
``mag_records`` derives the value ``text`` from a cell the script saved instead (the ``query_region``
oracle of design D9: the saved ``.mag`` paint records inside the region, README.md).

``after`` (header list, checked once the server exited):
  ``{"unchanged": P}``            the file's bytes equal those after setup
  ``{"exists": G}``, ``{"absent": G}``   a glob (``{outside}`` allowed) matches something / nothing
  ``{"audit_contains": pattern}``  a record of ``.hefesto/mcp/audit/*.jsonl`` matches the pattern
  ``{"mag_equal": {"mcp": P, "parity": Q}}``  saved cells equal except ``timestamp`` lines and the
                                  ``HEFESTO_agent`` property (requirements "Tool results equal script
                                  results" and "Audit log and provenance")
  ``{"file_contains": {"path": P, "regex": R}}``
"""
from __future__ import annotations

import glob
import hashlib
import json
import re
import subprocess
from decimal import Decimal
from pathlib import Path

from compare import mcp_transcript

from .workspace import expand

PARITY_BEGIN = re.compile(r"^@@MCP-PARITY (\S+)@@$")
PARITY_END = "@@MCP-PARITY-END@@"
SCRIPT_ARGS = ["--no-log", "--project", ".", "--diagnostics=magic", "--magic", "-dnull", "-noconsole"]


class SetupError(RuntimeError):
    pass


def cli_run(cli: str, args: list[str], cwd: Path, env: dict, timeout_s: float = 120) -> subprocess.CompletedProcess:
    return subprocess.run([cli, *args], cwd=cwd, env=env, stdin=subprocess.DEVNULL, capture_output=True,
                          timeout=timeout_s, check=False)


def _setup_one(op: dict, cli: str, work: Path, env: dict) -> None:
    project = work / "project"
    if "enable" in op:
        spec = op["enable"]
        args = ["mcp", "enable", "--project", str(project), "--yes"]
        args += ["--classes", spec["classes"]] if spec.get("classes") else []
        op = {"cli": [*args, *spec.get("extra", [])]}
    if "cli" in op:
        proc = cli_run(cli, [expand(a, work) for a in op["cli"]], project, env)
        if proc.returncode != op.get("status", 0):
            raise SetupError(f"setup {op['cli'][:3]}: exit {proc.returncode}: {proc.stderr[:300]!r}")
    elif "symlink" in op:
        (project / op["symlink"]["path"]).symlink_to(expand(op["symlink"]["target"], work))
    elif "write" in op:
        target = project / op["write"]["path"]
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(op["write"]["text"], encoding="utf-8")


def run_setup(header: dict, cli: str, work: Path, env: dict) -> dict[str, str]:
    for op in header.get("setup", []):
        _setup_one(op, cli, work, env)
    return {c["unchanged"]: _digest(work / "project" / c["unchanged"]) for c in header.get("after", [])
            if "unchanged" in c}


def _digest(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest() if path.is_file() else "<missing>"


# ---- the equivalent script -------------------------------------------------------------------

def parse_parity_output(text: str) -> dict[str, str]:
    values: dict[str, str] = {}
    name, lines = None, []
    for line in text.split("\n"):
        begin = PARITY_BEGIN.match(line)
        if name is None and begin:
            name, lines = begin.group(1), []
        elif name is not None and line == PARITY_END:
            values[name] = "\n".join(lines)
            name = None
        elif name is not None:
            lines.append(line)
    return values


def run_parity(header: dict, case_dir: Path, cli: str, work: Path, env: dict) -> dict[str, str]:
    spec = header["parity"]
    parity = work / "parity"
    (parity / spec["script"]).write_bytes((case_dir / spec["script"]).read_bytes())
    proc = cli_run(cli, [*SCRIPT_ARGS, spec["script"]], parity, env, header.get("timeout_s", 120))
    stdout = proc.stdout.decode("utf-8", errors="replace")
    if spec.get("compare", "text") == "mag_records":
        return {"text": mag_records(parity / spec["cell_file"], spec["region_iu"], Decimal(spec["um_per_iu"]))}
    values = parse_parity_output(stdout)
    if not values:
        raise SetupError(f"the equivalent script printed no parity value (exit {proc.returncode}): "
                         f"{proc.stderr[:300]!r}")
    return values


def _um(value: int, scale: Decimal) -> str:
    text = format((Decimal(value) * scale).normalize(), "f")
    return "0" if text in ("-0", "") else text


def mag_records(path: Path, region: list[int], scale: Decimal) -> str:
    """Paint records of a saved ``.mag`` inside ``region`` (file units, ``scale`` µm each), clipped, in
    file order, as ``paint\\t<type>\\t<x1>\\t<y1>\\t<x2>\\t<y2>`` lines in microns (exact decimals), each
    ending in a newline; the ``checkpaint`` section is not paint."""
    rx1, ry1, rx2, ry2 = region
    layer, out = None, []
    for line in path.read_text(encoding="utf-8").splitlines():
        if line.startswith("<< ") and line.endswith(" >>"):
            layer = None if line == "<< checkpaint >>" else line[3:-3]
        elif line.startswith("rect ") and layer is not None:
            x1, y1, x2, y2 = (int(v) for v in line.split()[1:5])
            cx1, cy1, cx2, cy2 = max(x1, rx1), max(y1, ry1), min(x2, rx2), min(y2, ry2)
            if cx1 < cx2 and cy1 < cy2:
                out.append("\t".join(["paint", layer, *(_um(v, scale) for v in (cx1, cy1, cx2, cy2))]) + "\n")
    return "".join(out)


# ---- checks after the run --------------------------------------------------------------------

def _mag_lines(path: Path) -> list[str]:
    """The cell's lines without ``timestamp`` and the ``HEFESTO_agent`` property; a ``<< properties >>``
    section left empty by that is dropped too (the property is often the cell's only one)."""
    lines = [line for line in path.read_text(encoding="utf-8").splitlines()
             if not line.startswith("timestamp ") and not line.startswith("string HEFESTO_agent ")]
    return [line for i, line in enumerate(lines)
            if not (line == "<< properties >>" and (i + 1 == len(lines) or lines[i + 1].startswith("<< ")))]


def _audit_records(project: Path) -> list[dict]:
    records = []
    for name in sorted(glob.glob(str(project / ".hefesto/mcp/audit/*.jsonl"))):
        for line in Path(name).read_text(encoding="utf-8").splitlines():
            try:
                records.append(json.loads(line))
            except json.JSONDecodeError:
                records.append({"<invalid>": line})
    return records


def _check_one(check: dict, work: Path, before: dict[str, str]) -> str | None:
    project = work / "project"
    if "unchanged" in check:
        changed = _digest(project / check["unchanged"]) != before[check["unchanged"]]
        return f"{check['unchanged']} changed" if changed else None
    if "exists" in check or "absent" in check:
        pattern = check.get("exists", check.get("absent"))
        hits = glob.glob(str(project / expand(pattern, work))) if not pattern.startswith("{") else \
            glob.glob(expand(pattern, work))
        if "exists" in check and not hits:
            return f"nothing matches {pattern}"
        return f"{pattern} must not exist: {hits[:2]}" if "absent" in check and hits else None
    if "audit_contains" in check:
        records = _audit_records(project)
        ok = any(mcp_transcript.match(check["audit_contains"], r) is None for r in records)
        return None if ok else f"no audit record matches {json.dumps(check['audit_contains'])[:160]} " \
                               f"({len(records)} records)"
    if "mag_equal" in check:
        mcp, parity = project / check["mag_equal"]["mcp"], work / "parity" / check["mag_equal"]["parity"]
        if not mcp.is_file() or not parity.is_file():
            return f"missing saved cell: {mcp.name if not mcp.is_file() else parity.name}"
        return None if _mag_lines(mcp) == _mag_lines(parity) else f"{mcp.name} differs from the script's"
    spec = check["file_contains"]
    target = project / spec["path"]
    found = target.is_file() and re.search(spec["regex"], target.read_text(encoding="utf-8", errors="replace"))
    return None if found else f"{spec['path']} lacks /{spec['regex']}/"


def run_after(header: dict, work: Path, before: dict[str, str]) -> str | None:
    for check in header.get("after", []):
        problem = _check_one(check, work, before)
        if problem:
            return problem
    return None
