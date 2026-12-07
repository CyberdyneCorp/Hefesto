# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The MCP-SDK cases (m11-agent-mcp-server design D16, task 14.5; gate G1-SDK), without the SDK.

Each case starts ``hefesto-cli mcp --project <fixture copy>`` through the reference MCP Python SDK
(``[tools.mcp-python-sdk]`` in ``tools/golden/pins.toml``, a CI-only client: Q-AGENT-30, design D2) and
checks one area of the protocol from a real client's side. The implementations are in ``cases.py``,
which imports the SDK; this module does not, so the catalogue can be checked anywhere.
"""
from __future__ import annotations

from dataclasses import dataclass, field


@dataclass(frozen=True)
class Case:
    id: str
    title: str
    requirements: tuple[str, ...]
    fixture: str = "minimal"
    classes: str = "read,edit,run"
    generate: tuple[dict, ...] = field(default_factory=tuple)
    timeout_s: float = 120.0

    @property
    def function(self) -> str:
        """The coroutine in ``cases.py`` that runs the case (``sdk_01`` for MCP-SDK-01)."""
        return "sdk_" + self.id.rsplit("-", 1)[1]

    def header(self) -> dict:
        """The part of a transcript header that ``mcp_client.workspace`` and ``checks`` read."""
        return {"id": self.id, "fixture": self.fixture, "generate": list(self.generate),
                "setup": [{"enable": {"classes": self.classes}}]}


GRID = {"kind": "m1_grid", "cell": "grid", "tech": "sky130A", "count": 300}

CASES: tuple[Case, ...] = (
    Case("MCP-SDK-01", "initialize: protocol 2025-06-18 negotiated, server info, capabilities, ping",
         ("Protocol version and capabilities", "Headless stdio server")),
    Case("MCP-SDK-02", "tools/list followed page by page; every tool has object schemas and annotations",
         ("Tool catalogue", "Tool registry shared with the layout agent")),
    Case("MCP-SDK-03", "a read call: text block first, structured content checked by the SDK",
         ("Tool results equal script results", "Tool catalogue")),
    Case("MCP-SDK-04", "edit calls: open, paint, undo, paint, save; the saved cell carries HEFESTO_agent",
         ("Edits are named undo steps", "Tool results equal script results", "Audit log and provenance")),
    Case("MCP-SDK-05", "structured content of every argument-free read tool against its output schema",
         ("Tool registry shared with the layout agent", "Tool results equal script results")),
    Case("MCP-SDK-06", "resources/list, resources/templates/list and reads of a resource and a template instance",
         ("Resources",)),
    Case("MCP-SDK-07", "resources/subscribe: updated after an edit, list_changed after a new cell",
         ("Resources",)),
    Case("MCP-SDK-08", "progress before the response; cancellation of a running DRC: no response, next call answered",
         ("Cancellation, time limits and progress", "Call ordering and concurrency"),
         fixture="sky130A", generate=(GRID,), timeout_s=300.0),
)


def by_id(case_id: str) -> Case:
    for case in CASES:
        if case.id == case_id:
            return case
    raise KeyError(case_id)
