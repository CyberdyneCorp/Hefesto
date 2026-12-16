# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# hefesto-plugin.tcl: the `hefesto::plugin` namespace of Hefesto script
# plugins, as documentation-only procedure stubs for editors and linters
# (Hefesto plugin SDK; capability plugin-api, Requirement "Script plugins";
# openspec/changes/m13-plugins design D19).
#
# Do not source this file in a plugin: Hefesto defines the namespace in each
# script plugin's interpreter before the plugin's entry script runs. Every
# procedure below only returns an error. The real commands call the same
# host functions as the C API (hefesto/plugin.h), so the same permissions,
# argument rules and limits apply; a host status other than HF_OK is a Tcl
# error whose message starts with `hefesto::plugin::<command>: <status>`
# followed by the host's diagnostic code and text, for example
#   hefesto::plugin::run_command: HF_E_PERMISSION: PLUGIN-SEC-001 ...
#
# A script plugin runs in its own sandboxed interpreter: no `exec`, no
# `open |`, no sockets, no `load`, file access only as its permissions
# allow, no `magic::` commands (reach them with run_command). Each callback
# (the entry script, a command, an importer, an exporter, the shutdown
# hook) has a time limit (10 s by default, setting
# plugins.script.timeLimitSeconds.<id>, 1-600) and the plugin's Tcl memory
# a limit (512 MiB by default, setting plugins.script.memoryLimitMiB.<id>,
# 16-16384): past it the call fails with `plugin memory limit exceeded`
# and the interpreter is recreated, with the entry script run again.
#
# Handles (snapshots, streams) are opaque words such as `snapshot1`; a cell
# is the integer handle the snapshot queries return (0: none).

namespace eval ::hefesto::plugin {}

proc ::hefesto::plugin::_stub {name} {
    return -code error "hefesto::plugin::$name is defined by Hefesto in a script plugin's interpreter"
}

# ---- registrations (only while the entry script runs) ------------------------

# register_command name argspec body ?-help text? ?-mutates 0|1?
#   Registers the command `<prefix>::<name>` (C: register_command). The
#   manifest must provide "command". `name` and every argument name match
#   [a-z][a-z0-9_]{0,47}. `argspec` is a list of argument descriptions
#     {argname type ?required|optional? ?-default value? ?-help text? ?-values list?}
#   with type one of int, double, string, bool, coord, layer, cell, enum
#   (-values lists an enum's values). When the command runs, `body` runs as
#   a procedure with each argument in a local variable of its name (defaults
#   applied); its result is the command's result. A Tcl error fails the
#   command (PLUGIN-SCR-001) and undoes its edits. -mutates 1 marks a
#   command that changes the design.
#   Example:
#     hefesto::plugin::register_command greet {{name string required}} {
#         return "hi $name"
#     }
proc ::hefesto::plugin::register_command {name argspec body args} { _stub register_command }

# register_importer id extensions body ?-name display? ?-kind layout|schematic|netlist?
#   Registers an importer `<prefix>.<name>` for `import -format <id>` (C:
#   register_importer); the manifest must provide "importer". `body` runs
#   with the variable `in`, an input stream handle (istream_read,
#   istream_seek, istream_size).
proc ::hefesto::plugin::register_importer {id extensions body args} { _stub register_importer }

# register_exporter id extensions body ?-name display? ?-kind layout|schematic|netlist?
#   Registers an exporter for `export -format <id>` (C: register_exporter);
#   the manifest must provide "exporter". `body` runs with the variables
#   `snapshot` (a snapshot handle), `cell` (the cell to write) and `out` (an
#   output stream handle for ostream_write). It may run read-only commands
#   only.
proc ::hefesto::plugin::register_exporter {id extensions body args} { _stub register_exporter }

# on_shutdown body
#   `body` runs at global level when the plugin is disabled or unloaded (C:
#   hf_plugin_api.shutdown).
proc ::hefesto::plugin::on_shutdown {body} { _stub on_shutdown }

# register_check, register_panel, register_overlay, register_pdk_item
#   Not available yet in this build (CORE-NOTIMPL-014).
proc ::hefesto::plugin::register_check {args} { _stub register_check }
proc ::hefesto::plugin::register_panel {args} { _stub register_panel }
proc ::hefesto::plugin::register_overlay {args} { _stub register_overlay }
proc ::hefesto::plugin::register_pdk_item {args} { _stub register_pdk_item }

# ---- commands ---------------------------------------------------------------

# run_command line -> result text
#   Runs exactly one command (built-in or another plugin's) as part of the
#   calling command's undo group (C: run_command). Needs layout.read,
#   layout.write or project.write by the command's class.
proc ::hefesto::plugin::run_command {line} { _stub run_command }

# post_command line
#   Queues a command to run on the command thread between two commands, as
#   its own undo step (C: post_command). Its class is checked against the
#   plugin's grants when it runs (PLUGIN-THR-001 if refused); at most 10 000
#   lines wait per plugin (PLUGIN-THR-002).
proc ::hefesto::plugin::post_command {line} { _stub post_command }

# emit_diagnostic severity code text ?-cell name -x x -y y?
#   Records a diagnostic with origin plugin:<id>@<version> (C:
#   emit_diagnostic). severity: info, warning or error; code
#   <PREFIX>-<WORD>-<nnn> with the plugin's prefix upper-cased (another code
#   is recorded as PLUGIN-DIAG-001). At most 10 000 per callback.
proc ::hefesto::plugin::emit_diagnostic {severity code text args} { _stub emit_diagnostic }

# ---- snapshots (layout.read) ----------------------------------------------------

# snapshot_open -> snapshot handle (release it with `release`)
proc ::hefesto::plugin::snapshot_open {} { _stub snapshot_open }
# snapshot_tech snapshot -> {{name plane type contact} ...}
proc ::hefesto::plugin::snapshot_tech {snapshot} { _stub snapshot_tech }
# snapshot_cell_find snapshot name -> cell
proc ::hefesto::plugin::snapshot_cell_find {snapshot name} { _stub snapshot_cell_find }
# snapshot_cell_info snapshot cell -> {name x0 y0 x1 y1 is_edit_cell}
proc ::hefesto::plugin::snapshot_cell_info {snapshot cell} { _stub snapshot_cell_info }
# snapshot_children snapshot cell -> {{id cell a b c d e f xlo xhi ylo yhi xsep ysep} ...}
proc ::hefesto::plugin::snapshot_children {snapshot cell} { _stub snapshot_children }
# snapshot_labels snapshot cell -> {{text layer x0 y0 x1 y1 is_port port_index} ...}
proc ::hefesto::plugin::snapshot_labels {snapshot cell} { _stub snapshot_labels }
# snapshot_properties snapshot cell -> {{key value} ...}
proc ::hefesto::plugin::snapshot_properties {snapshot cell} { _stub snapshot_properties }
# snapshot_selection snapshot -> {selection_cell {x0 y0 x1 y1}|{} box_cell edit_cell}
proc ::hefesto::plugin::snapshot_selection {snapshot} { _stub snapshot_selection }
# snapshot_paint snapshot cell layer ?{x0 y0 x1 y1}? -> {{x0 y0 x1 y1} ...}
#   The cell's own tiles of one layer in canonical order, clipped when a
#   clip is given; at most 1 000 000 rectangles per call.
proc ::hefesto::plugin::snapshot_paint {snapshot cell layer args} { _stub snapshot_paint }

# ---- streams (inside an importer or exporter) ---------------------------------

# istream_read in ?count? -> up to count bytes (65536 by default, at most 16 MiB)
proc ::hefesto::plugin::istream_read {in args} { _stub istream_read }
# istream_seek in offset
proc ::hefesto::plugin::istream_seek {in offset} { _stub istream_seek }
# istream_size in -> bytes
proc ::hefesto::plugin::istream_size {in} { _stub istream_size }
# ostream_write out data
proc ::hefesto::plugin::ostream_write {out data} { _stub ostream_write }

# ---- the rest ---------------------------------------------------------------------

# release handle: releases a snapshot from snapshot_open.
proc ::hefesto::plugin::release {handle} { _stub release }
# host_version -> {major minor product_version}
proc ::hefesto::plugin::host_version {} { _stub host_version }
# has_fn index -> 1 when the host implements the HF_FN_* function `index`
proc ::hefesto::plugin::has_fn {index} { _stub has_fn }
# panel_set, overlay_publish, overlay_clear: not available yet in this build (CORE-NOTIMPL-014).
proc ::hefesto::plugin::panel_set {args} { _stub panel_set }
proc ::hefesto::plugin::overlay_publish {args} { _stub overlay_publish }
proc ::hefesto::plugin::overlay_clear {args} { _stub overlay_clear }
