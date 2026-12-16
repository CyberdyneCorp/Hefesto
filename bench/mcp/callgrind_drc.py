# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The ``drc-check-callgrind`` workload of bench/mcp (m11-agent-mcp-server design D20, Q-AGENT-73).

Two processes of the same ``hefesto-cli`` run under callgrind on the all-cells block of bench/drc
(``drc_bench.py``'s ``block`` placement, as the drc-profile job emits it, saved once as ``drcblock.mag``):

  mcp     ``hefesto-cli mcp``: initialize, ``open_cell drcblock``, one ``drc_check`` without ``region``, exit
  script  ``hefesto-cli`` running the tool's equivalent script (equivalent_script(); the block's
          box, the cell's bounding box grown by the DRC halo, comes from an uncounted BBOX_SCRIPT run)

and the gate is the ratio of their instruction counts (``ratio`` <= 1.01, gates.json). Without valgrind
(macOS) the workload reports ``status: skipped``.
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
CELL = "drcblock"
# The tool's equivalent script of drc_check without `region` (tools/run/run_tools.cpp, default_region()):
# the cell's bounding box grown by the DRC style's halo (Q-AGENT-47; 630 internal units on sky130A, as
# tools/golden/authoring/mcp_cases.py SKY130_DRC_HALO), set with `box values` in internal units, then the
# drc commands.
SKY130_DRC_HALO = 630
BBOX_SCRIPT = f"""load {CELL}
select top cell
box grow c {SKY130_DRC_HALO}i
set f [open bbox.txt w]
puts $f [box values]
close $f
"""


def equivalent_script(bbox: tuple[int, int, int, int]) -> str:
    """The script the MCP drc_check call runs, for the block whose bounding box is ``bbox``."""
    corners = " ".join(f"{v}i" for v in bbox)
    return f"""load {CELL}
box values {corners}
drc check
drc catchup
puts [drc list count total]
drc listall why
"""


def parse_bbox(text: str) -> tuple[int, int, int, int]:
    """The four integers ``box values`` printed (BBOX_SCRIPT's bbox.txt)."""
    values = tuple(int(word) for word in text.split())
    if len(values) != 4:
        raise ValueError(f"bounding box: {text.strip()!r}")
    return values  # type: ignore[return-value]


TOTALS = re.compile(r"^(?:summary|totals):\s+(\d+)", re.MULTILINE)
TIMEOUT_S = 3600.0


def instructions(profile: Path) -> int:
    """The instruction total of a callgrind output file (its ``summary:`` or ``totals:`` line)."""
    match = TOTALS.search(profile.read_text(encoding="utf-8", errors="replace"))
    if match is None:
        raise ValueError(f"{profile.name}: no summary line")
    return int(match.group(1))


def valgrind_argv(valgrind: str, out: Path) -> list[str]:
    return [valgrind, "--tool=callgrind", f"--callgrind-out-file={out}"]


def block_placement(project: Path, pdk_root: Path) -> str:
    """Copies the sky130_fd_sc_hd library to ``project/mag`` and returns the block's placement commands."""
    sys.path.insert(0, str(REPO / "bench" / "drc"))
    import drc_bench  # noqa: E402  (bench/drc, imported late: it reads the PDK pin at import)

    mag_dir = drc_bench.prepare(project, pdk_root)
    for tech in project.glob("*.tech"):  # prepare() copies the technology too; the project has its own
        tech.unlink()
    return drc_bench.block_workload(mag_dir).placement.replace("load top", f"load {CELL}", 1)


def ratio_record(mcp: int, script: int) -> dict:
    return {"ratio": mcp / script, "mcp_instructions": mcp, "script_instructions": script}
