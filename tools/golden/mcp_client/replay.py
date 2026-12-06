# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Replay the MCP golden cases through ``hefesto-cli mcp`` (m11-agent-mcp-server design D16, task 14.3).

Usage (from tools/golden):
    python3 -m mcp_client [--hefesto-cli PATH] [--family proto,tool,safe,e2e] [--output-dir DIR]
                          [--json FILE] [--skip-code N] [--require-mcp] [--require-inputs]
                          [--mcp-unit-tests PATH] [CASE.jsonl...]

Each transcript under ``tests/golden/AGENT/mcp/{proto,tool,safe,e2e}/`` runs in a fresh workspace
(workspace.py): its fixture project, an isolated ``HOME`` holding the user's opt-in, the setup
operations, then ``hefesto-cli mcp --project <project> <args>`` driven by the transcript, compared
with the ``mcp-transcript`` comparator, then the file checks (checks.py). A case whose header says
``"compat": "both"`` runs twice, with ``magic-compat`` on and off in ``hefesto.project``; a case with
an equivalent script (``parity``) runs that script in a copy of the same project first and fills
the transcript's ``$parity`` values from it.

A transcript of the fake-clock harness (``"harness": "fake-clock"``, MCP-PROTO-19..23) is replayed by the
C++ test ``tests/unit/mcp/server/proto_replay_test.cpp`` (CTest, ``hefesto_mcp_tests``; task 14.8): this
replay runs that test case through the ``hefesto_mcp_tests`` executable (--mcp-unit-tests, $HEFESTO_MCP_TESTS,
or ``tests/unit/mcp/hefesto_mcp_tests`` in the build directory of ``hefesto-cli``) and reports its verdict;
when the executable is not found the case is reported as OTHER (covered by CTest) and not run. A case is SKIPPED when an external input of its fixture is missing
(unless --require-inputs), or when this ``hefesto-cli`` has no ``mcp`` subcommand (its ``--help``
does not name it; unless --require-mcp, which makes that an error). --output-dir writes each run's
standard output in the comparator's canonical form as ``<DIR>/<family>/<id>[.compat-off].jsonl``
for the cross-platform determinism check (design D17).

Exit status: 1 if a case failed; else N (--skip-code, default 0) if a case was skipped (OTHER does not
count); else 0; 2 on usage errors.
"""
from __future__ import annotations

import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
from dataclasses import asdict, dataclass
from pathlib import Path

HERE = Path(__file__).resolve().parent
if str(HERE.parent) not in sys.path:
    sys.path.insert(0, str(HERE.parent))

from compare import mcp_transcript  # noqa: E402

from . import checks, driver, workspace  # noqa: E402
from .client import McpClient  # noqa: E402

FAMILIES = ("proto", "tool", "safe", "e2e", "run", "desk")


@dataclass
class Report:
    case: str
    run: str
    status: str          # pass, fail, skip, other (another harness, not run here)
    detail: str = ""


def discover(families) -> list[Path]:
    return sorted(p for f in families for p in (workspace.MCP_ROOT / f).glob("*.jsonl"))


def has_mcp(cli: str) -> bool:
    try:
        proc = subprocess.run([cli, "--help"], capture_output=True, timeout=60, check=False)
    except (OSError, subprocess.TimeoutExpired):
        return False
    return b"mcp" in proc.stdout + proc.stderr


def _server_argv(cli: str, header: dict, work: Path) -> list[str]:
    args = header.get("server_args", ["mcp", "--project", "{project}"])
    return [cli, *(workspace.expand(a, work) for a in args)]


def _prepare(header: dict, work: Path, magic_compat: bool) -> None:
    workspace.build_project(header["fixture"], work / "project", magic_compat, header)
    if "parity" in header:
        workspace.build_project(header["fixture"], work / "parity", magic_compat, header)
    (work / "outside").mkdir()


def run_once(path: Path, transcript: mcp_transcript.Transcript, cli: str, magic_compat: bool,
             output_dir: Path | None) -> Report:
    header = transcript.header
    label = "compat-on" if magic_compat else "compat-off"
    with tempfile.TemporaryDirectory(prefix=f"{header['id']}-") as tmp:
        work = Path(tmp)
        env = workspace.run_env(work)
        try:
            _prepare(header, work, magic_compat)
        except workspace.InputsUnavailable as missing:
            return Report(header["id"], label, "skip", f"input unavailable: {missing}")
        try:
            before = checks.run_setup(header, cli, work, env)
            if "parity" in header:
                transcript = driver.resolve_parity(transcript, checks.run_parity(header, path.parent, cli, work, env))
        except (checks.SetupError, OSError, subprocess.TimeoutExpired) as error:
            return Report(header["id"], label, "fail", f"setup: {error}")
        transcript = driver.expand_steps(transcript, lambda text: workspace.expand(text, work))
        client = McpClient(_server_argv(cli, header, work), work / "project", env, header.get("timeout_s", 60))
        result = driver.drive(client, transcript)
        _write_output(output_dir, path, label, magic_compat, result.stdout)
        problem = verdict(transcript, result) or checks.run_after(header, work, before)
        return Report(header["id"], label, "fail" if problem else "pass", problem or "")


def verdict(transcript: mcp_transcript.Transcript, result: driver.DriveResult) -> str | None:
    """The driver's fault, the stdout framing, the transcript comparison, the resource and tool equalities,
    then the exit checks."""
    if result.error:
        return f"driver: {result.error}"
    messages, framing = mcp_transcript.parse_output(result.stdout)
    return framing or mcp_transcript.compare_messages(transcript, messages) or \
        same_json(transcript.header.get("same_json", []), messages) or driver.check_exit(transcript, result)


def _response(messages: list[dict], rid) -> dict:
    return next((m.get("result", {}) for m in messages if m.get("id") == rid and "result" in m), {})


def same_json(pairs: list[dict], messages: list[dict]) -> str | None:
    """Each resource read (its first contents' text as JSON) equals the tool's ``structuredContent`` without
    ``diagnostics``: the resources reuse the read tools' functions (design D11)."""
    for pair in pairs:
        contents = _response(messages, pair["resource"]).get("contents") or [{}]
        try:
            resource = json.loads(contents[0].get("text", "null"))
        except json.JSONDecodeError:
            return f"resource response {pair['resource']}: text is not JSON"
        tool = {k: v for k, v in (_response(messages, pair["tool"]).get("structuredContent") or {}).items()
                if k != "diagnostics"}
        if resource != tool:
            return f"resource {pair['resource']} differs from the structuredContent of call {pair['tool']}"
    return None


def _write_output(output_dir: Path | None, path: Path, label: str, magic_compat: bool, stdout: bytes) -> None:
    if output_dir is None:
        return
    suffix = "" if magic_compat else ".compat-off"
    target = output_dir / path.parent.name / f"{path.stem}{suffix}.jsonl"
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(mcp_transcript.canonicalize(stdout))


def find_unit_tests(cli: str, explicit: str | None) -> Path | None:
    """The ``hefesto_mcp_tests`` executable that holds the fake-clock replay, or None."""
    if explicit:
        return Path(explicit) if Path(explicit).is_file() else None
    build = Path(shutil.which(cli) or cli).resolve().parent.parent.parent
    for name in ("hefesto_mcp_tests", "hefesto_mcp_tests.exe"):
        candidate = build / "tests" / "unit" / "mcp" / name
        if candidate.is_file():
            return candidate
    return None


def run_fake_clock(case_id: str, unit_tests: Path | None) -> Report:
    """Runs the Catch2 test case ``<id> fake-clock replay*`` of ``proto_replay_test.cpp``."""
    if unit_tests is None:
        return Report(case_id, "-", "other", "fake-clock harness: covered by CTest hefesto_mcp_tests")
    try:
        proc = subprocess.run([str(unit_tests), f"{case_id} fake-clock replay*"], capture_output=True,
                              timeout=300, check=False)
    except (OSError, subprocess.TimeoutExpired) as error:
        return Report(case_id, "fake-clock", "fail", f"hefesto_mcp_tests: {error}")
    output = proc.stdout.decode("utf-8", errors="replace")
    if proc.returncode != 0 or "No test cases matched" in output:
        tail = " | ".join(output.strip().splitlines()[-6:])
        return Report(case_id, "fake-clock", "fail", f"hefesto_mcp_tests exit {proc.returncode}: {tail}")
    return Report(case_id, "fake-clock", "pass", "proto_replay_test.cpp")


def run_case(path: Path, cli: str, output_dir: Path | None, require_inputs: bool,
             unit_tests: Path | None = None) -> list[Report]:
    transcript = mcp_transcript.parse_transcript(path.read_text(encoding="utf-8"))
    header = transcript.header
    if header.get("harness", "cli") == "fake-clock":
        return [run_fake_clock(header["id"], unit_tests)]
    if header.get("harness", "cli") != "cli":
        return [Report(header["id"], "-", "other", f"{header['harness']} harness (tests/unit/mcp)")]
    settings = (True, False) if header.get("compat") == "both" else (True,)
    reports = [run_once(path, transcript, cli, setting, output_dir) for setting in settings]
    if require_inputs:
        reports = [Report(r.case, r.run, "fail", r.detail) if r.status == "skip" else r for r in reports]
    return reports


def parse_args(argv: list[str]) -> argparse.Namespace:
    parser = argparse.ArgumentParser(prog="python3 -m mcp_client", description=__doc__.split("\n", 1)[0])
    parser.add_argument("cases", nargs="*", type=Path)
    parser.add_argument("--hefesto-cli", default=os.environ.get("HEFESTO_CLI"))
    parser.add_argument("--family", default=",".join(FAMILIES))
    parser.add_argument("--output-dir", type=Path)
    parser.add_argument("--json", type=Path)
    parser.add_argument("--skip-code", type=int, default=0)
    parser.add_argument("--require-mcp", action="store_true")
    parser.add_argument("--require-inputs", action="store_true")
    parser.add_argument("--mcp-unit-tests", default=os.environ.get("HEFESTO_MCP_TESTS"),
                        help="hefesto_mcp_tests executable for the fake-clock cases (default: next to hefesto-cli)")
    return parser.parse_args(argv)


def usage_problem(args: argparse.Namespace) -> str | None:
    if not args.hefesto_cli or not shutil.which(args.hefesto_cli):
        return "--hefesto-cli (or $HEFESTO_CLI) must name an executable"
    if any(f not in FAMILIES for f in args.family.split(",") if f):
        return f"--family takes {','.join(FAMILIES)}"
    return None


def summarize(reports: list[Report], json_path: Path | None, skip_code: int) -> int:
    """Prints the reports and the counts, writes --json; returns the exit status."""
    for report in reports:
        print(f"{report.status.upper():5} {report.case} {report.run} {report.detail}".rstrip())
    counts = {s: sum(r.status == s for r in reports) for s in ("pass", "fail", "skip", "other")}
    print(f"MCP cases: {counts['pass']} passed, {counts['fail']} failed, {counts['skip']} skipped, "
          f"{counts['other']} for another harness")
    if json_path:
        json_path.write_text(json.dumps([asdict(r) for r in reports], indent=2) + "\n", encoding="utf-8")
    if counts["fail"]:
        return 1
    return skip_code if counts["skip"] else 0


def main(argv: list[str]) -> int:
    args = parse_args(argv)
    problem = usage_problem(args)
    if problem:
        print(f"mcp_client: {problem}", file=sys.stderr)
        return 2
    families = [f for f in args.family.split(",") if f]
    cases = [p.resolve() for p in args.cases] or discover(families)
    if not has_mcp(args.hefesto_cli):
        print(f"{'ERROR' if args.require_mcp else 'SKIPPED'}: this hefesto-cli has no 'mcp' subcommand "
              f"({len(cases)} MCP case(s) not run)")
        return 1 if args.require_mcp else args.skip_code
    unit_tests = find_unit_tests(args.hefesto_cli, args.mcp_unit_tests)
    reports = [r for path in cases
               for r in run_case(path, args.hefesto_cli, args.output_dir, args.require_inputs, unit_tests)]
    return summarize(reports, args.json, args.skip_code)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
