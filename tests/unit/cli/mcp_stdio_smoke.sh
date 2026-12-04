#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# [cap:agent-mcp-server][req:Headless stdio server] "Clean end of input"
# through real pipes: `hefesto-cli mcp` with a project whose startup file
# prints to stdout writes only MCP lines to its standard output, exits 0 at
# the end of input, and exits 2 with one stderr line when not enabled.
#   mcp_stdio_smoke.sh <hefesto-cli> <scratch folder>
set -u
cli="$1"
work="$2"
rm -rf "$work"
mkdir -p "$work/home" "$work/p"
HOME="$work/home"
XDG_STATE_HOME="$work/home/state"
export HOME XDG_STATE_HOME
fail() { echo "FAIL: $*" >&2; exit 1; }

# Not enabled: status 2, nothing on stdout, one stderr line naming the fix.
"$cli" mcp --project "$work/p" </dev/null >"$work/out0" 2>"$work/err0"
status=$?
[ "$status" -eq 2 ] || fail "not enabled: status $status"
[ -s "$work/out0" ] && fail "not enabled: stdout is not empty"
[ "$(wc -l <"$work/err0" | tr -d ' ')" -eq 1 ] || fail "not enabled: stderr is not one line: $(cat "$work/err0")"
grep -q "MCP-SAFETY-001" "$work/err0" || fail "not enabled: no MCP-SAFETY-001"

"$cli" mcp enable --project "$work/p" --yes </dev/null >/dev/null 2>"$work/err1" || fail "enable: $(cat "$work/err1")"

printf 'puts "noise from the startup file"\nputs stderr "more noise"\n' >"$work/p/.magicrc"
printf '%s\n' \
  '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18","capabilities":{},"clientInfo":{"name":"smoke","version":"1"}}}' \
  '{"jsonrpc":"2.0","method":"notifications/initialized"}' \
  '{"jsonrpc":"2.0","id":2,"method":"tools/list"}' \
  '{"jsonrpc":"2.0","id":3,"method":"ping"}' |
  "$cli" mcp --project "$work/p" >"$work/out" 2>"$work/err"
status=$?
[ "$status" -eq 0 ] || fail "serve: status $status; stderr: $(cat "$work/err")"
lines=$(wc -l <"$work/out" | tr -d ' ')
[ "$lines" -ge 3 ] || fail "serve: $lines lines on stdout"
if grep -v '^{"jsonrpc":"2.0",' "$work/out" >/dev/null; then
  fail "serve: a line on stdout is not an MCP message: $(grep -v '^{"jsonrpc":"2.0",' "$work/out" | head -1)"
fi
grep -q noise "$work/out" && fail "serve: startup output reached stdout"
grep -q '"id":3,"result":{}' "$work/out" || grep -q '"result":{},"id":3' "$work/out" || fail "serve: no ping response"
exit 0
