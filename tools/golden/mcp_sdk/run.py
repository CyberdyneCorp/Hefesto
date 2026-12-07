# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Run MCP-SDK-01..08 against ``hefesto-cli mcp`` (m11-agent-mcp-server task 14.5, gate G1-SDK).

Usage (from tools/golden, with the pinned SDK installed; CI only):
    python3 -m mcp_sdk --hefesto-cli PATH [--json FILE] [--require-inputs] [CASE-ID...]

Each case runs in a fresh workspace (``mcp_client.workspace``): a copy of its fixture project, an isolated
``HOME`` where ``hefesto-cli mcp enable --project <project> --yes --classes <classes>`` writes the opt-in,
then the SDK's stdio client starts ``hefesto-cli mcp --project <project>``. A case is SKIPPED when its
fixture's PDK inputs are missing (FAILED with --require-inputs) or when it raises ``CaseSkipped`` (the
subscription case while the build has no subscriptions).

Exit status: 1 if a case failed, else 0; 2 on usage errors or when the SDK is not installed.
"""
from __future__ import annotations

import argparse
import json
import os
import shutil
import sys
import tempfile
from dataclasses import asdict, dataclass
from pathlib import Path

HERE = Path(__file__).resolve().parent
if str(HERE.parent) not in sys.path:
    sys.path.insert(0, str(HERE.parent))

from mcp_client import checks, workspace  # noqa: E402

from .catalogue import CASES, Case, by_id  # noqa: E402


@dataclass
class Report:
    case: str
    status: str  # pass, fail, skip
    detail: str = ""


def prepare(case: Case, cli: str, work: Path) -> dict[str, str]:
    """The case's project under ``work`` with the user's opt-in; returns the environment."""
    env = workspace.run_env(work)
    workspace.build_project(case.fixture, work / "project", True, case.header())
    (work / "outside").mkdir()
    checks.run_setup(case.header(), cli, work, env)
    return env


async def drive(case: Case, cli: str, project: Path, env: dict[str, str]) -> list[str]:
    """Starts the server through the SDK and runs the case; returns its notes."""
    import anyio
    from mcp import ClientSession, StdioServerParameters, types
    from mcp.client.stdio import stdio_client

    from . import cases

    params = StdioServerParameters(command=cli, args=["mcp", "--project", str(project)], env=env, cwd=str(project))
    notifications: list = []

    async def on_message(message) -> None:
        if isinstance(message, types.ServerNotification):
            notifications.append(message)

    with anyio.fail_after(case.timeout_s):
        async with stdio_client(params) as (read, write):
            async with ClientSession(read, write, message_handler=on_message,
                                     client_info=types.Implementation(name="hefesto-mcp-sdk", version="1")) as s:
                ctx = cases.Ctx(session=s, init=await s.initialize(), project=project, notifications=notifications)
                await getattr(cases, case.function)(ctx)
                return ctx.notes


def run_case(case: Case, cli: str, require_inputs: bool) -> Report:
    import anyio

    from . import cases

    with tempfile.TemporaryDirectory(prefix=f"{case.id}-") as tmp:
        work = Path(tmp)
        try:
            env = prepare(case, cli, work)
        except workspace.InputsUnavailable as missing:
            return Report(case.id, "fail" if require_inputs else "skip", f"input unavailable: {missing}")
        except checks.SetupError as error:
            return Report(case.id, "fail", f"setup: {error}")
        try:
            notes = anyio.run(drive, case, cli, work / "project", env)
        except Exception as error:  # noqa: BLE001 (a case's failure of any kind is reported, not raised)
            leaf = first_leaf(error)
            if isinstance(leaf, cases.CaseSkipped):
                return Report(case.id, "skip", str(leaf))
            return Report(case.id, "fail", f"{type(leaf).__name__}: {leaf}"[:500])
        return Report(case.id, "pass", "; ".join(notes))


def first_leaf(error: BaseException) -> BaseException:
    """The first exception inside nested exception groups (anyio task groups wrap the case's own)."""
    while isinstance(error, BaseExceptionGroup) and error.exceptions:
        error = error.exceptions[0]
    return error


def sdk_version() -> str | None:
    try:
        from importlib.metadata import version

        return version("mcp")
    except Exception:  # noqa: BLE001 (not installed)
        return None


def parse_args(argv: list[str]) -> argparse.Namespace:
    parser = argparse.ArgumentParser(prog="python3 -m mcp_sdk", description=__doc__.split("\n", 1)[0])
    parser.add_argument("cases", nargs="*")
    parser.add_argument("--hefesto-cli", default=os.environ.get("HEFESTO_CLI"))
    parser.add_argument("--json", type=Path)
    parser.add_argument("--require-inputs", action="store_true")
    return parser.parse_args(argv)


def main(argv: list[str]) -> int:
    args = parse_args(argv)
    if not args.hefesto_cli or not shutil.which(args.hefesto_cli):
        print("mcp_sdk: --hefesto-cli (or $HEFESTO_CLI) must name an executable", file=sys.stderr)
        return 2
    version = sdk_version()
    if version is None:
        print("mcp_sdk: the MCP Python SDK is not installed (CI only: see the mcp-sdk job)", file=sys.stderr)
        return 2
    try:
        selected = [by_id(c) for c in args.cases] or list(CASES)
    except KeyError as unknown:
        print(f"mcp_sdk: unknown case {unknown}", file=sys.stderr)
        return 2
    print(f"MCP Python SDK {version}")
    reports = [run_case(case, args.hefesto_cli, args.require_inputs) for case in selected]
    for report in reports:
        print(f"{report.status.upper():5} {report.case} {report.detail}".rstrip())
    counts = {s: sum(r.status == s for r in reports) for s in ("pass", "fail", "skip")}
    print(f"MCP-SDK cases: {counts['pass']} passed, {counts['fail']} failed, {counts['skip']} skipped")
    if args.json:
        args.json.write_text(json.dumps({"sdk": version, "reports": [asdict(r) for r in reports]}, indent=2) + "\n",
                             encoding="utf-8")
    return 1 if counts["fail"] else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
