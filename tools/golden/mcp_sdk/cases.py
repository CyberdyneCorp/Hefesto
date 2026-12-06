# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""MCP-SDK-01..08 through the reference MCP Python SDK (catalogue.py lists them; task 14.5).

Imports the SDK (``mcp``): run only in the CI ``mcp-sdk`` job, never on a developer machine
(design D2: the SDK is a CI-only client and is not shipped). Each coroutine takes a ``Ctx`` and
raises ``CaseFailed`` or ``CaseSkipped``; returning means the case passed.
"""
from __future__ import annotations

import json
from dataclasses import dataclass, field
from pathlib import Path

import anyio
import jsonschema
from mcp import ClientSession, McpError, types
from pydantic import AnyUrl

PROTOCOL = "2025-06-18"
NOT_IMPLEMENTED = -32601


class CaseFailed(AssertionError):
    pass


class CaseSkipped(Exception):
    pass


@dataclass
class Ctx:
    session: ClientSession
    init: types.InitializeResult
    project: Path
    notifications: list = field(default_factory=list)
    notes: list[str] = field(default_factory=list)


def check(condition: bool, message: str) -> None:
    if not condition:
        raise CaseFailed(message)


async def call_ok(ctx: Ctx, name: str, arguments: dict | None = None, **kwargs) -> types.CallToolResult:
    result = await ctx.session.call_tool(name, arguments or {}, **kwargs)
    text = result.content[0].text if result.content and isinstance(result.content[0], types.TextContent) else ""
    check(not result.isError, f"{name}: isError: {text[:200]}")
    return result


async def all_tools(session: ClientSession) -> list[types.Tool]:
    tools, cursor = [], None
    for _ in range(100):
        page = await session.list_tools(params=types.PaginatedRequestParams(cursor=cursor))
        tools.extend(page.tools)
        cursor = page.nextCursor
        if cursor is None:
            return tools
    raise CaseFailed("tools/list: more than 100 pages")


async def wait_for(ctx: Ctx, predicate, timeout_s: float = 10.0) -> bool:
    with anyio.move_on_after(timeout_s):
        while not any(predicate(n) for n in ctx.notifications):
            await anyio.sleep(0.05)
        return True
    return False


# ---- the cases ----------------------------------------------------------------------------------

async def sdk_01(ctx: Ctx) -> None:
    """initialize: the SDK accepts the server's answer; the fixed result members (Q-AGENT-8)."""
    init = ctx.init
    check(init.protocolVersion == PROTOCOL, f"protocolVersion {init.protocolVersion}")
    check(init.serverInfo.name == "hefesto" and init.serverInfo.title == "Hefesto", f"serverInfo {init.serverInfo}")
    caps = init.capabilities
    check(caps.tools is not None and caps.tools.listChanged is True, "capabilities.tools.listChanged")
    check(caps.resources is not None and caps.resources.listChanged is True, "capabilities.resources")
    check(caps.logging is not None, "capabilities.logging")
    check(caps.prompts is None and caps.completions is None, "prompts or completions declared")
    check(bool(init.instructions), "instructions missing")
    await ctx.session.send_ping()


def _check_tool(tool: types.Tool) -> None:
    check(tool.inputSchema.get("type") == "object", f"{tool.name}: inputSchema type")
    check(tool.inputSchema.get("additionalProperties") is False, f"{tool.name}: additionalProperties")
    check(isinstance(tool.outputSchema, dict) and tool.outputSchema.get("type") == "object",
          f"{tool.name}: outputSchema")
    check(tool.annotations is not None and tool.annotations.openWorldHint is False, f"{tool.name}: openWorldHint")
    check(bool(tool.title) and bool(tool.description), f"{tool.name}: title or description")


async def sdk_02(ctx: Ctx) -> None:
    """tools/list page by page until no nextCursor; names unique; the D8 schema shape."""
    tools = await all_tools(ctx.session)
    names = [t.name for t in tools]
    check(len(names) == len(set(names)), "duplicate tool names")
    for required in ("session_info", "paint", "drc_check", "save_cell"):
        check(required in names, f"{required} not listed")
    for tool in tools:
        _check_tool(tool)
    ctx.notes.append(f"{len(tools)} tools")


async def sdk_03(ctx: Ctx) -> None:
    """session_info: the first block is text, structured content present; the SDK validates it
    against the output schema of tools/list (ClientSession.call_tool)."""
    result = await call_ok(ctx, "session_info")
    check(isinstance(result.content[0], types.TextContent), "first block is not text")
    check(isinstance(result.structuredContent, dict), "no structuredContent")
    check("diagnostics" in result.structuredContent, "structuredContent without diagnostics")


async def sdk_04(ctx: Ctx) -> None:
    """open_cell, paint, undo one step, paint, save_cell over c.mag; the saved cell carries HEFESTO_agent."""
    rects = [[0.02, 0.02, 0.03, 0.03]]
    await call_ok(ctx, "open_cell", {"cell": "c"})
    await call_ok(ctx, "paint", {"cell": "c", "layer": "metal1", "rects": rects})
    await call_ok(ctx, "undo", {"steps": 1})
    await call_ok(ctx, "paint", {"cell": "c", "layer": "metal1", "rects": rects})
    await call_ok(ctx, "save_cell", {"cell": "c", "path": "c.mag", "overwrite": True})
    check("HEFESTO_agent" in (ctx.project / "c.mag").read_text(encoding="utf-8"), "c.mag saved without HEFESTO_agent")


def _argument_free_read(tool: types.Tool) -> bool:
    read_only = tool.annotations is not None and tool.annotations.readOnlyHint is True
    return read_only and not tool.inputSchema.get("required")


async def sdk_05(ctx: Ctx) -> None:
    """Every read tool without required arguments, called with {}: structured content valid against
    its output schema (jsonschema, Draft 2020-12), when the call succeeds."""
    await call_ok(ctx, "open_cell", {"cell": "c"})
    validated = 0
    for tool in await all_tools(ctx.session):
        if not _argument_free_read(tool):
            continue
        result = await ctx.session.call_tool(tool.name, {})
        if result.isError:
            ctx.notes.append(f"{tool.name}: isError (not validated)")
            continue
        try:
            jsonschema.Draft202012Validator(tool.outputSchema).validate(result.structuredContent)
        except jsonschema.ValidationError as error:
            raise CaseFailed(f"{tool.name}: {error.message}") from None
        validated += 1
    check(validated >= 3, f"only {validated} read tools validated")
    ctx.notes.append(f"{validated} read tools validated")


def _json_text(result: types.ReadResourceResult, uri: str):
    check(bool(result.contents), f"{uri}: no contents")
    first = result.contents[0]
    check(isinstance(first, types.TextResourceContents), f"{uri}: not text")
    try:
        return json.loads(first.text)
    except json.JSONDecodeError:
        raise CaseFailed(f"{uri}: text is not JSON") from None


async def sdk_06(ctx: Ctx) -> None:
    """resources/list and resources/templates/list; reads of hefesto://session and hefesto://cell/c."""
    listed = [str(r.uri) for r in (await ctx.session.list_resources()).resources]
    for uri in ("hefesto://session", "hefesto://cells"):
        check(uri in listed, f"{uri} not listed")
    templates = [t.uriTemplate for t in (await ctx.session.list_resource_templates()).resourceTemplates]
    check(any(t.startswith("hefesto://cell/") for t in templates), f"no hefesto://cell/ template in {templates}")
    await call_ok(ctx, "open_cell", {"cell": "c"})
    for uri in ("hefesto://session", "hefesto://cell/c"):
        _json_text(await ctx.session.read_resource(AnyUrl(uri)), uri)


def _is_updated(uri: str):
    def predicate(n) -> bool:
        return isinstance(n.root, types.ResourceUpdatedNotification) and str(n.root.params.uri) == uri
    return predicate


def _is_list_changed(n) -> bool:
    return isinstance(n.root, types.ResourceListChangedNotification)


async def _subscribe(ctx: Ctx, uri: str) -> None:
    caps = ctx.init.capabilities.resources
    if caps is None or not caps.subscribe:
        raise CaseSkipped("the server does not declare resources.subscribe")
    try:
        await ctx.session.subscribe_resource(AnyUrl(uri))
    except McpError as error:
        if error.error.code == NOT_IMPLEMENTED:
            raise CaseSkipped("resources/subscribe answers -32601: subscriptions (task 8.4) are not in this "
                              "build") from None
        raise


async def sdk_07(ctx: Ctx) -> None:
    """Subscribed to hefesto://cell/c: a paint sends notifications/resources/updated for it; a new cell
    sends notifications/resources/list_changed (requirement "Resources", Q-AGENT-25). Skipped while the
    build answers -32601 (subscriptions land with task 8.4)."""
    uri = "hefesto://cell/c"
    await call_ok(ctx, "open_cell", {"cell": "c"})
    await _subscribe(ctx, uri)
    await call_ok(ctx, "paint", {"cell": "c", "layer": "metal1", "rects": [[0.02, 0.02, 0.03, 0.03]]})
    check(await wait_for(ctx, _is_updated(uri)), f"no notifications/resources/updated for {uri}")
    await call_ok(ctx, "new_cell", {"cell": "sdk7"})
    check(await wait_for(ctx, _is_list_changed), "no notifications/resources/list_changed")
    await ctx.session.unsubscribe_resource(AnyUrl(uri))


async def _cancel_running(ctx: Ctx, request_id: int) -> None:
    params = types.CancelledNotificationParams(requestId=request_id, reason="mcp-sdk")
    await ctx.session.send_notification(types.ClientNotification(types.CancelledNotification(params=params)))


async def sdk_08(ctx: Ctx) -> None:
    """drc_check of the 300 x 300 grid with a progress callback: a progress notification arrives, the
    call is cancelled (notifications/cancelled), no response comes within 5 s, ping and the next call
    are answered (Q-AGENT-21, Q-AGENT-22)."""
    await call_ok(ctx, "open_cell", {"cell": "grid"})
    progressed = anyio.Event()
    answered: list = []

    async def on_progress(progress: float, total: float | None, message: str | None) -> None:
        progressed.set()

    async def run_drc() -> None:
        answered.append(await ctx.session.call_tool("drc_check", {"cell": "grid"}, progress_callback=on_progress))

    async with anyio.create_task_group() as group:
        group.start_soon(run_drc)
        with anyio.fail_after(120):
            await progressed.wait()
        # The SDK numbers requests from 0 in order: the drc_check call is the latest one sent.
        await _cancel_running(ctx, ctx.session._request_id - 1)  # noqa: SLF001 (no public accessor)
        await anyio.sleep(5)
        check(not answered, "the cancelled drc_check was answered")
        await ctx.session.send_ping()
        await call_ok(ctx, "get_selection")
        group.cancel_scope.cancel()
