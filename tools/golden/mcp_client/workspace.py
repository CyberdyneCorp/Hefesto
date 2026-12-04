# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The per-run workspace of an MCP golden case: home, project and outside folders.

Layout (``<work>`` is a fresh temporary folder per run):

``<work>/home``      ``HOME`` of every process of the run (also ``XDG_STATE_HOME``, ``XDG_CONFIG_HOME``
                     and ``XDG_RUNTIME_DIR`` below it), so the user's opt-in written by
                     ``hefesto-cli mcp enable`` lives in the run and never in the developer's settings.
``<work>/project``   a copy of the fixture (``tests/golden/AGENT/mcp/fixtures/<name>/``) with its
                     ``[[external]]`` inputs staged (goldenlib/external.py), ``hefesto.project`` written
                     with the run's ``magic-compat`` setting and the case's project settings, and the
                     generated cells the case asks for.
``<work>/parity``    the same project for the equivalent Tcl script (no MCP).
``<work>/outside``   a folder outside the project, the target of path-escape cases.
"""
from __future__ import annotations

import json
import os
import shutil
from pathlib import Path

HERE = Path(__file__).resolve().parent
GOLDEN_TOOLS = HERE.parent
REPO = GOLDEN_TOOLS.parents[1]
MCP_ROOT = REPO / "tests" / "golden" / "AGENT" / "mcp"
FIXTURES = MCP_ROOT / "fixtures"
FIXTURE_MANIFEST = "fixture.json"


class InputsUnavailable(RuntimeError):
    """An external input of the fixture (a PDK data set) is not present on this machine."""


def run_env(work: Path) -> dict[str, str]:
    home = work / "home"
    for sub in ("", ".local/state", ".config", "run"):
        (home / sub).mkdir(parents=True, exist_ok=True)
    os.chmod(home / "run", 0o700)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("XDG_", "HEFESTO_"))}
    env.update(HOME=str(home), XDG_STATE_HOME=str(home / ".local/state"), XDG_CONFIG_HOME=str(home / ".config"),
               XDG_RUNTIME_DIR=str(home / "run"), LC_ALL="C", TZ="UTC")
    return env


def _stage_externals(externals: list[dict], project: Path) -> None:
    if not externals:
        return
    from goldenlib import external  # tools/golden on sys.path (replay.py)

    for index, raw in enumerate(externals):
        ext = external.parse_external(raw, index)
        try:
            source = external.resolve(ext)
        except external.ExternalUnavailable as error:
            raise InputsUnavailable(str(error)) from None
        target = project / ext.to
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, target)


def m1_grid_cell(name: str, tech: str, count: int) -> str:
    """A flat cell of ``count`` x ``count`` metal1 squares 0.5 µm wide, 0.1 µm apart (every pair a
    spacing error in sky130A): the large cell whose DRC the cancellation cases interrupt."""
    lines = ["magic", f"tech {tech}", "magscale 1 2", "timestamp 0", "<< metal1 >>"]
    pitch = 120  # internal units of 5 nm: 0.5 µm squares, 0.1 µm gaps
    for row in range(count):
        for col in range(count):
            x, y = col * pitch, row * pitch
            lines.append(f"rect {x} {y} {x + 100} {y + 100}")
    lines.append("<< end >>")
    return "\n".join(lines) + "\n"


def _generate(spec: dict, project: Path) -> None:
    if spec["kind"] != "m1_grid":
        raise ValueError(f"unknown generated cell kind {spec['kind']!r}")
    (project / f"{spec['cell']}.mag").write_text(m1_grid_cell(spec["cell"], spec["tech"], spec["count"]),
                                                 encoding="utf-8")


def project_text(magic_compat: bool, settings: dict[str, object]) -> str:
    """``hefesto.project`` (app/project_file.hpp: sorted keys, two-space indent, final newline)."""
    doc = {"format": "hefesto.project", "version": 1, "settings": {"magic-compat": magic_compat, **settings}}
    return json.dumps(doc, indent=2, sort_keys=True) + "\n"


def build_project(fixture: str, target: Path, magic_compat: bool, header: dict) -> Path:
    """Copy fixture ``fixture`` to ``target`` and complete it for one run of the case ``header``."""
    source = FIXTURES / fixture
    manifest = json.loads((source / FIXTURE_MANIFEST).read_text(encoding="utf-8"))
    shutil.copytree(source, target, ignore=shutil.ignore_patterns(FIXTURE_MANIFEST))
    _stage_externals(manifest.get("external", []), target)
    for spec in [*manifest.get("generate", []), *header.get("generate", [])]:
        _generate(spec, target)
    (target / "hefesto.project").write_text(project_text(magic_compat, header.get("project_settings", {})),
                                            encoding="utf-8")
    return target


def expand(text: str, work: Path) -> str:
    """``{project}``, ``{parity}``, ``{outside}`` and ``{work}`` placeholders of a setup or check."""
    return (text.replace("{project}", str(work / "project")).replace("{parity}", str(work / "parity"))
            .replace("{outside}", str(work / "outside")).replace("{work}", str(work)))
