#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Writes the PLUGIN golden cases of tests/golden/PLUGIN/CASES.md (m13-plugins design D22; tasks 11.1, 11.4).

The four plugin capabilities are native: Magic has no plugin API. Two kinds of case are written under
``tests/golden/PLUGIN/cases/<id>/``:

Magic-referenced cases (design D22, first row)
    PLUGIN-CMD-01, -CMD-02, -IO-01, -DB-02, -CLI-01 and -ARG-01 (R1), PLUGIN-OVL-01 (R2). Magic 8.3.694 runs ``input/commands.tcl``,
    the built-in command sequence the plugin issues through ``run_command`` (gate G1 captures it three times
    in CI, golden-capture.yml step ``plugin``); hefesto-cli runs ``input/plugin.tcl`` (or ``-c`` lines) with
    the fixture plugin loaded from ``input/plugins/`` and must write the same ``.mag`` files. The plugins are
    staged there by ``--stage <dir>`` (the CMake staging tree of ``hefesto_add_plugin``); ``input/plugins``
    is never committed. Without it the plugin command is unknown and replay.py skips the case
    (``requires_commands``).
Hand-oracle cases (every other R1 and R2 case)
    ``capture_blocked`` with the reference kind (toolchain facts, Hefesto's built-in writer golden, or the
    spec text); ``README.md`` holds the oracle, ``input/oracle.json`` the same as data, and ``[hefesto]
    replayed_by`` names the CTest or unit test that checks it once the round's branches are merged.

Usage:
    python3 tools/golden/authoring/plugin_cases.py            # write every case
    python3 tools/golden/authoring/plugin_cases.py --check    # fail when the committed files differ
    python3 tools/golden/authoring/plugin_cases.py --dispatch # print the golden-capture.yml dispatch
    python3 tools/golden/authoring/plugin_cases.py --stage build/plugins   # copy built plugins into input/
    python3 tools/golden/authoring/plugin_cases.py --ci-capture cases.txt --image hefesto-golden:ci
"""
from __future__ import annotations

import argparse
import filecmp
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
import tomllib
from dataclasses import dataclass, field
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from casegen import GOLDEN, HEADER, REPO, _output_block, _toml_list, _toml_str  # noqa: E402

DRIVER = "plugin_cases.py"
AREA = "PLUGIN"
CASES = GOLDEN / AREA / "cases"
DRCTEST = Path(__file__).resolve().parent / "drctest.tech"

VIAFIX = "org.example.viafix"
RECTCSV = "org.hefesto.samples.rect-csv-io"
VIAFIX_PERMS = "layout.read,layout.write"
TECH_HEAD = ["tech load input/drctest -noprompt", "snap internal", "drc off"]


# ---- the fixture algorithms (tests/unit/plugin/fixtures/viafix/viafix.cpp) -------------------------

def stitch_step(pitch: float) -> int:
    """viafix's pitch in internal units: llround(pitch * 100) (min tech: 1 unit = 0.01 um)."""
    return int(round(pitch * 100))


def stitch_lines(layer: str, count: int, pitch: float = 0.34) -> list[str]:
    """The built-in lines ``viafix::stitch`` issues through run_command: square ``i`` is 4x4 units at
    x = i * step, y = 0, painted with a box in internal units (``i`` suffix, independent of ``snap``)."""
    step, lines = stitch_step(pitch), []
    for i in range(count):
        x = i * step
        lines += [f"box {x}i 0i {x + 4}i 4i", f"paint {layer}"]
    return lines


def undo_lines(count: int) -> list[str]:
    """Magic's undo of ``count`` stitch squares: each ``box`` and each ``paint`` is its own undo unit
    (DBWUndoBox, DBundo.c), so one plugin undo group is ``undo 2*count`` in Magic."""
    return [f"undo {2 * count}"]


def base_lines(cell: str) -> list[str]:
    """The cell every viafix case starts from: a metal2 bar under the stitch row."""
    return [f"load {cell}", "box 0i -10i 1400i 14i", "paint metal2"]


CSV_ROWS = [("polysilicon", 0, 0, 10, 10), ("metal1", 20, 0, 30, 10), ("metal2", 40, 0, 50, 10)]
CSV_TEXT = "layer,x1,y1,x2,y2\n" + "".join(f"{l},{a},{b},{c},{d}\n" for l, a, b, c, d in CSV_ROWS)


def csv_lines() -> list[str]:
    """What rect-csv-io's importer issues for CSV_TEXT: one box and one paint per row."""
    return [line for l, a, b, c, d in CSV_ROWS for line in (f"box {a}i {b}i {c}i {d}i", f"paint {l}")]


# ---- Magic-referenced cases ------------------------------------------------------------------------

@dataclass
class MagicCase:
    id: str
    capability: str
    requirements: list[str]
    description: str
    reference: list[str]                 # Magic: the built-in sequence (after TECH_HEAD)
    plugin: list[str]                    # hefesto-cli: the plugin sequence (after TECH_HEAD)
    outputs: list[str]
    plugins: list[str]                   # plugin ids staged into input/plugins
    perms: str = VIAFIX_PERMS
    requires: list[str] = field(default_factory=list)
    files: dict[str, str] = field(default_factory=dict)
    cli_lines: str | None = None         # CLI-01: hefesto-cli -c instead of a script
    exitcode: bool = False
    oracle: list[str] = field(default_factory=list)  # hand-checked parts beyond the .mag (README)

    def hefesto_args(self) -> list[str]:
        head = ["--no-log", "--diagnostics=magic", "--developer-mode", "--plugin-path", "{input}/plugins",
                *[a for p in self.plugins for a in ("--plugin", p)], "--yes-permissions", self.perms]
        if self.cli_lines is not None:
            return [*head, "-T", "input/drctest.tech", "-c", self.cli_lines]
        return [*head, "--magic", "-dnull", "-noconsole", "-norc", "input/plugin.tcl"]


def tcl(case_id: str, title: str, lines: list[str]) -> str:
    body = [f"# {case_id}: {title}", "# Generated by tools/golden/authoring/plugin_cases.py."]
    body += [f"catch {{{line}}}" for line in [*TECH_HEAD, *lines]] + ["quit -noprompt"]
    return "\n".join(body) + "\n"


def magic_cases() -> list[MagicCase]:
    api = "plugin-api"
    cmd_req = ["Plugin commands in the command API"]
    return [
        MagicCase("PLUGIN-CMD-01", api, cmd_req,
                  "viafix::stitch issues 40 paints; one undo restores the cell (inv.mag); stitched.mag keeps them",
                  [*base_lines("stitched"), *stitch_lines("metal1", 40), "save stitched",
                   *base_lines("inv"), *stitch_lines("metal1", 40), *undo_lines(40), "save inv"],
                  [*base_lines("stitched"), "viafix::stitch -layer metal1", "save stitched",
                   *base_lines("inv"), "viafix::stitch -layer metal1", "undo", "save inv"],
                  ["inv.mag", "stitched.mag"], [VIAFIX], requires=["viafix::stitch"],
                  oracle=["inv.mag after one undo equals Magic undoing the 40 box/paint pairs: no metal1, and the "
                          "undone areas left in `checkpaint` (DBundo.c calls DRCCheckThis on every undone paint)",
                          "stitched.mag equals Magic's 40 built-in box/paint pairs"]),
        MagicCase("PLUGIN-CMD-02", api, cmd_req,
                  "viafix::stitch_fail paints 3 squares and returns HF_E_INTERNAL; the cell is unchanged",
                  [*base_lines("inv"), *stitch_lines("metal1", 3), *undo_lines(3), "save inv"],
                  [*base_lines("inv"), "viafix::stitch_fail -after 3 -layer metal1", "save inv"],
                  ["inv.mag"], [VIAFIX], requires=["viafix::stitch_fail"],
                  oracle=["inv.mag equals Magic undoing the 3 box/paint pairs (rolled back as one group; "
                          "`checkpaint` keeps the undone areas as in Magic)",
                          "the call fails with the plugin's diagnostic VIAFIX-STITCH-001 (unit test of CMD 8.4)"]),
        MagicCase("PLUGIN-IO-01", api, ["Importers and exporters", "Import and export commands"],
                  "rect-csv-io imports a 3-row CSV into top and exports it back",
                  ["load top", *csv_lines(), "save top", "file copy -force input/three.csv out.csv"],
                  ["load top", "import -format example.rect-csv input/three.csv", "save top",
                   "export -format example.rect-csv -cell top out.csv"],
                  ["top.mag", "out.csv"], [RECTCSV], requires=["import"], files={"three.csv": CSV_TEXT},
                  oracle=["top.mag equals Magic's result for the same three box/paint pairs",
                          "out.csv equals the input (Magic's script copies it: the reference of the export)"]),
        MagicCase("PLUGIN-DB-02", api, ["Layout access"],
                  "viafix::mark sets property viafix:pitch 0.34 on inv; inv.mag carries it (layout part)",
                  [*base_lines("inv"), "property viafix:pitch 0.34", "save inv"],
                  [*base_lines("inv"), "viafix::mark -pitch 0.34", "save inv"],
                  ["inv.mag"], [VIAFIX], requires=["viafix::mark"],
                  oracle=["inv.mag contains `string viafix:pitch 0.34`; the project part is R3 (PROJECT 22.2)"]),
        MagicCase("PLUGIN-CLI-01", api, ["Plugins in headless runs"],
                  "hefesto-cli --plugin org.example.viafix -c 'load top; viafix::stitch -layer metal1; save top; quit'",
                  [*base_lines("top"), *stitch_lines("metal1", 40), "save top"],
                  [], ["top.mag", "exitcode"], [VIAFIX], requires=["viafix::stitch"], exitcode=True,
                  cli_lines="snap internal; drc off; load top; box 0i -10i 1400i 14i; paint metal2; "
                            "viafix::stitch -layer metal1; save top; quit",
                  oracle=["exit status 0 and top.mag (the spec's `viafix::stitch` with the fixture's required -layer)"]),
        MagicCase("PLUGIN-ARG-01", api, ["Plugin command arguments and results"],
                  "viafix::stitch -layer metal1 runs with the defaulted -pitch 0.34 (the .mag after the call)",
                  [*base_lines("inv"), *stitch_lines("metal1", 40, 0.34), "save inv"],
                  [*base_lines("inv"), "viafix::stitch -layer metal1", "save inv"],
                  ["inv.mag"], [VIAFIX], requires=["viafix::stitch"],
                  oracle=["inv.mag equals Magic's 40 pairs at the default pitch",
                          "the command log line is `viafix::stitch -pitch 0.34 -layer metal1` (unit test of CMD 8.3)"]),
    ]


def magic_toml(case: MagicCase) -> str:
    lines = [HEADER, "#", f"# {case.id} ({AREA}/CASES.md). Inputs only: expected/ is written by capture.py in CI",
             f"# (golden-capture.yml, step plugin; gate G1). Generated by tools/golden/authoring/{DRIVER}.",
             "# Magic runs the built-in sequence the plugin issues (input/commands.tcl); hefesto-cli runs the plugin",
             "# from input/plugins (staged by plugin_cases.py --stage; skipped while the command is unknown).", "",
             "schema = 1", f"id = {_toml_str(case.id)}", f"area = {_toml_str(AREA)}",
             f"capability = {_toml_str(case.capability)}", f"requirements = {_toml_list(case.requirements)}",
             'tool = "magic"', f"description = {_toml_str(case.description)}", "",
             "[reference]", 'script = "input/commands.tcl"', "",
             "[hefesto]", f"args = {_toml_list(case.hefesto_args())}",
             f"requires_commands = {_toml_list(case.requires)}",
             f"plugins = {_toml_list(case.plugins)}"]
    text = "\n".join(lines) + "\n"
    for source in case.outputs:
        if source == "exitcode":
            text += _output_block("exitcode.txt", "exitcode", "bytes", [])
        elif source.endswith(".mag"):
            text += _output_block(source, source, "bytes", ["mag-timestamp"])
        else:
            text += _output_block(source, source, "bytes", [])
    return text


def magic_files(case: MagicCase) -> dict[str, str]:
    files = {"case.toml": magic_toml(case),
             "input/commands.tcl": tcl(case.id, case.description + " (Magic reference)", case.reference),
             "input/drctest.tech": DRCTEST.read_text(encoding="utf-8"),
             "README.md": readme(case.id, case.description, "Magic 8.3.694 @ fc5daa9e, headless (design D22)",
                                 case.oracle, "golden replay (replay.py) after `plugin_cases.py --stage`")}
    if case.cli_lines is None:
        files["input/plugin.tcl"] = tcl(case.id, case.description + " (hefesto-cli with the plugin)", case.plugin)
    for name, text in case.files.items():
        files[f"input/{name}"] = text
    return files


# ---- hand-oracle cases -----------------------------------------------------------------------------

TOOLCHAIN = "CI toolchain facts (nm, compiler warnings; design D22)"
BUILTIN = "Hefesto's built-in writer golden (design D22)"
SPEC = "hand oracle from the spec text (design D22)"


@dataclass
class HandCase:
    id: str
    capability: str
    requirements: list[str]
    description: str
    reference: str
    expected: list[str]
    replayed_by: str
    steps: list[str] = field(default_factory=list)
    files: dict[str, str] = field(default_factory=dict)


def _manifest(**over) -> str:
    base = {"schema": 1, "id": "org.example.bad", "name": "Bad", "version": "1.0.0", "prefix": "bad",
            "kind": "native", "api": {"major": 1, "minorMin": 0}, "platforms": ["linux-x86_64", "macos-arm64"],
            "entry": {"linux-x86_64": "bin/linux-x86_64/libbad.so", "macos-arm64": "bin/macos-arm64/libbad.dylib"},
            "provides": ["command"], "permissions": [], "license": "Apache-2.0"}
    base.update(over)
    return json.dumps({k: v for k, v in base.items() if v is not None}, indent=2) + "\n"


def _dup_prefix_manifest() -> str:
    text = _manifest()
    return text.replace('"prefix": "bad",', '"prefix": "bad",\n  "prefix": "bad2",', 1)


def hand_cases() -> list[HandCase]:  # noqa: PLR0915 (a table)
    api, sec, pkg, sdk = "plugin-api", "plugin-security-and-platforms", "plugin-packaging-and-distribution", "plugin-sdk"
    unit = "tests/unit/plugin"
    return [
        HandCase("PLUGIN-ABI-01", api, ["Stable C ABI", "Plugin commands in the command API"],
                 "hello-c (C11) loaded by hefesto-cli: export list and the result of hello::greet -name ada", TOOLCHAIN,
                 ["`nm -D --defined-only` (Linux) / `nm -gU` (macOS) lists exactly `hf_plugin_entry`",
                  "`hello::greet -name ada` returns `hi ada`"],
                 "CTest hello-c_check_exports and plugin.sample.hello-c (plugins/samples/hello-c)",
                 ["hefesto-cli --developer-mode --plugin-path <staging> -c 'puts [hello::greet -name ada]'"]),
        HandCase("PLUGIN-ABI-02", api, ["Stable C ABI"],
                 "A descriptor with a short struct_size is read up to struct_size; later fields take defaults", SPEC,
                 ["the host reads only the first struct_size bytes", "fields beyond take their documented default (0)"],
                 f"{unit} ABI read_struct test (task 3.2; the R1 struct is hf_command_desc, hf_check_desc is R3)"),
        HandCase("PLUGIN-ABI-03", api, ["Header-only C++20 wrapper"],
                 "Two plugins built with GCC/libstdc++ and Clang/libc++ in one Linux host", TOOLCHAIN,
                 ["both load, register and run", "`nm -D` shows no shared C++ symbol between them"],
                 "CI job of LOADER task 6.5 (Linux only)"),
        HandCase("PLUGIN-ABI-04", api, ["Stable C ABI", "Header-only C++20 wrapper"],
                 "A plugin.hpp command handler throws std::runtime_error(\"boom\")", SPEC,
                 ["status HF_E_INTERNAL", "one error diagnostic whose text is `boom`", "the host keeps running"],
                 f"{unit}/sdk_wrapper_test.cpp 'Exception at the boundary' (fixture plugin_fixture_throwing)"),
        HandCase("PLUGIN-PROV-01", api, ["Provisional API before Desktop 1.0"],
                 "A plugin built against another provisional header build id", SPEC,
                 ["refused with PLUGIN-LOAD-001", "the text names both build ids and the word `provisional`",
                  "no plugin callback runs after hf_plugin_entry"],
                 f"{unit} negotiation test (task 3.3; fixture plugin_fixture_foreign_build_id)"),
        HandCase("PLUGIN-THRD-01", api, ["Command thread identity"],
                 "viafix::spawn calls run_command from a thread it creates, in hefesto-cli", SPEC,
                 ["run_command returns HF_E_WRONG_THREAD (-6)", "no command runs; the layout is unchanged",
                  "viafix::spawn returns the status as an int: `-6`"],
                 f"{unit} bridge thread test (task 8.1; fixture plugin_fixture_viafix)",
                 ["viafix::spawn -command {paint m1}"]),
        HandCase("PLUGIN-CMD-03", api, ["Plugin commands in the command API"],
                 "viafix::stitch -pitch abc (pitch declared double)", SPEC,
                 ["fails with PLUGIN-CMD-002 naming `pitch`", "viafix::calls returns 0 (handler not called)"],
                 f"{unit} argument parsing test (task 8.2)", ["catch {viafix::stitch -pitch abc -layer metal1}", "viafix::calls"]),
        HandCase("PLUGIN-CMD-04", api, ["Plugin commands in the command API"],
                 "Manifests with prefix `magic` and `box`", SPEC,
                 ["each refused with PLUGIN-MAN-002 naming `prefix` (built-in command or Tcl namespace)"],
                 f"{unit} manifest test (task 5.1)",
                 files={"magic.json": _manifest(prefix="magic"), "box.json": _manifest(prefix="box")}),
        HandCase("PLUGIN-ARG-02", api, ["Plugin command arguments and results"],
                 "viafix::stitch -layer metal1 -layer metal2", SPEC,
                 ["fails with PLUGIN-CMD-002 naming `layer`", "the handler is not called"],
                 f"{unit} argument parsing test (task 8.2)"),
        HandCase("PLUGIN-ARG-03", api, ["Plugin command arguments and results"],
                 "viafix::double -value 2 returns the double 2.0", SPEC,
                 ["the Tcl result is `2.0`"], f"{unit} result formatting test (task 8.3)", ["viafix::double -value 2"]),
        HandCase("PLUGIN-IO-02", api, ["Importers and exporters"],
                 "A plugin exporter claiming .gds; `save top.gds` with no format chosen", BUILTIN,
                 ["the built-in GDS writer is used: output equals the built-in golden",
                  "FormatRegistry::for_extension(\"gds\") lists the built-in format first"],
                 f"{unit} format registry test (task 9.2)"),
        HandCase("PLUGIN-IO-04", api, ["Import and export commands"],
                 "An existing top.csv and an exporter that writes 10 bytes and returns HF_E_INTERNAL", SPEC,
                 ["top.csv byte-identical to before", "no top.csv.hf-tmp remains"],
                 f"{unit} export command test (task 9.3)", ["catch {export -format example.rect-csv top.csv}"],
                 files={"top.csv": CSV_TEXT}),
        HandCase("PLUGIN-IO-05", api, ["Import and export commands"],
                 "import -format gds top.gds with no plugin format gds", SPEC,
                 ["fails with PLUGIN-IO-001 naming the unknown format `gds`", "the text points to `gds read`"],
                 f"{unit} import command test (task 9.3)"),
        HandCase("PLUGIN-LIM-01", api, ["Plugin input limits"],
                 "plugin_fixture_many_commands registers 1025 commands in init", SPEC,
                 ["the first 1024 are registered", "the 1025th returns HF_E_LIMIT with PLUGIN-REG-004",
                  "the plugin becomes active"], f"{unit} registration cap test (task 8.4/9.5)"),
        HandCase("PLUGIN-LIM-02", api, ["Plugin input limits"],
                 "A manifest with the key `prefix` twice", SPEC,
                 ["refused with PLUGIN-MAN-002 naming `prefix`"], f"{unit} manifest caps test (task 5.3)",
                 files={"plugin.json": _dup_prefix_manifest()}),
        HandCase("PLUGIN-DIAG-01", api, ["Diagnostics from plugins"],
                 "viafix emits a warning with code DRC-RULE-001", SPEC,
                 ["code PLUGIN-DIAG-001", "severity warning", "text contains DRC-RULE-001",
                  "origin names org.example.viafix"], f"{unit} diagnostics emitter test (task 3.4)",
                 ["viafix::diag -code DRC-RULE-001 -severity warning"]),
        HandCase("PLUGIN-SNAP-01", api, ["Snapshot paint enumeration"],
                 "Cell inv with 1000 metal1 tiles, plugin buffer of 64 rectangles", SPEC,
                 ["16 batches: 15 of 64 and one of 40, then a batch of 0",
                  "the rectangles equal the metal1 plane tiles in enumeration order"], f"{unit} snapshot test (task 9.4)"),
        HandCase("PLUGIN-LIFE-01", api, ["Plugin lifecycle"],
                 "Plugins A and B, B depends on A, A's init returns HF_E_INTERNAL", SPEC,
                 ["A is `failed`", "B is skipped with PLUGIN-LOAD-004 naming A", "startup continues"],
                 f"{unit} lifecycle test (task 6.3)"),
        HandCase("PLUGIN-LIFE-03", api, ["Plugin lifecycle"],
                 "hefesto-cli --safe-mode with viafix in an extra root", SPEC,
                 ["no third-party plugin is loaded: viafix::stitch is an unknown command"],
                 f"{unit} lifecycle test (task 6.3) and the CLI flag test (task 6.6)"),
        HandCase("PLUGIN-PKG-02", pkg, ["Manifest format"],
                 "Manifests with a bad prefix, a missing license, schema 2 and an unknown key", SPEC,
                 ["bad-prefix.json: PLUGIN-MAN-002 naming `prefix`", "no-license.json: PLUGIN-MAN-002 naming `license`",
                  "schema2.json: PLUGIN-MAN-001 `plugin manifest schema 2 requires a newer Hefesto`",
                  "unknown-key.json: accepted with a warning naming `colour`"], f"{unit} manifest test (task 5.1)",
                 files={"bad-prefix.json": _manifest(prefix="Via-Fix"), "no-license.json": _manifest(license=None),
                        "schema2.json": _manifest(schema=2), "unknown-key.json": _manifest(colour="red")}),
        HandCase("PLUGIN-DEP-01", pkg, ["Dependency and version compatibility"],
                 "geomkit 2.0.0, 2.3.1, 3.0.0 installed; A ^2.0.0, B >=2.1.0 <3.0.0", SPEC,
                 ["geomkit 2.3.1 is active", "load order geomkit, A, B (ties by id)"], f"{unit} resolution test (task 6.2)"),
        HandCase("PLUGIN-DEP-02", pkg, ["Dependency and version compatibility"],
                 "A ^2.0.0 and B ^3.0.0 on geomkit; a cycle A->B->A", SPEC,
                 ["PLUGIN-DEP-001 naming both requirements; A stays enabled",
                  "PLUGIN-DEP-003 listing the cycle from the smallest id"], f"{unit} resolution test (task 6.2)"),
        HandCase("PLUGIN-DISC-01", pkg, ["Discovery locations"],
                 "A project folder containing plugins/org.evil.x/1.0.0/plugin.json", SPEC,
                 ["the plugin is not discovered or loaded"], f"{unit} discovery test (task 6.1)",
                 files={"project/plugins/org.evil.x/1.0.0/plugin.json": _manifest(id="org.evil.x", prefix="evil")}),
        HandCase("PLUGIN-SEC-06", sec, ["Native plugin hardening on desktop"],
                 "LD_LIBRARY_PATH / DYLD_LIBRARY_PATH pointing at a planted libgeom", SPEC,
                 ["the planted library is not loaded"], "CTest of LOADER task 6.5 (fixture plugin_fixture_foreign_dep)"),
        HandCase("PLUGIN-SEC-07", sec, ["Built-in command classes for plugins"],
                 "A plugin granted every permission runs `quit`", SPEC,
                 ["run_command returns HF_E_PERMISSION", "PLUGIN-SEC-001 is emitted", "the session continues"],
                 f"{unit} command class test (task 7.3)", ["viafix::run -line quit"]),
        HandCase("PLUGIN-SEC-08", sec, ["Built-in command classes for plugins"],
                 "A plugin granted project.write in /work/chip runs `gds write /tmp/out.gds`", SPEC,
                 ["HF_E_PERMISSION", "no file is written"], f"{unit} command class test (task 7.3)"),
        HandCase("PLUGIN-SEC-09", sec, ["Grant and state store"],
                 "hefesto-cli --developer-mode --plugin-path <dir> without --yes-permissions, viafix declaring layout.read",
                 SPEC, ["viafix is not loaded", "PLUGIN-SEC-004 names `layout.read`", "viafix::stitch fails as unknown"],
                 "CTest of LOADER task 6.6"),
        HandCase("PLUGIN-LOAD-06", sec, ["Native library dependency resolution"],
                 "A plugin library with DT_NEEDED libgeom.so absent from its bin/<platform>/", SPEC,
                 ["refused with PLUGIN-LOAD-006 naming libgeom.so", "the planted library is not mapped"],
                 f"{unit} dependency reader test (task 6.4; fixture plugin_fixture_foreign_dep)"),
        HandCase("PLUGIN-PLAT-04", sec, ["No runtime code loading on iPadOS", "Built-in plugin table"],
                 "hello-c and hello-cpp statically linked into the built-in table", TOOLCHAIN,
                 ["both registered through the static table", "entry symbols hf_plugin_entry_hello and "
                  "hf_plugin_entry_hellocpp do not clash"], "CTest plugin_builtin_test_host (task 6.8)"),
        HandCase("PLUGIN-PLAT-05", sec, ["Built-in plugin table"],
                 "A test host built with HEFESTO_BUILTIN_PLUGINS=\"hello-c;hello-cpp\"", SPEC,
                 ["both active", "`hello::greet -name ada` returns `hi ada`",
                  "`hellocpp::greet -name ada` returns `hi ada`"], "CTest plugin_builtin_test_host (task 6.8)"),
        HandCase("PLUGIN-SDK-01", sdk, ["SDK contents and license"],
                 "An out-of-tree CMake project using only the installed SDK (hello-cpp)", TOOLCHAIN,
                 ["configures and builds with only the SDK prefix", "`nm` shows only hf_plugin_entry"],
                 "CTest plugin.sdk.out_of_tree (tests/sdk/out_of_tree)"),
        HandCase("PLUGIN-SDK-02", sdk, ["Header guarantees"],
                 "plugin.h as C11 and C++20, plugin.hpp as C++20 (exceptions on/off, -fno-rtti), -Wall -Wextra -pedantic",
                 TOOLCHAIN, ["zero warnings with -Werror on every available compiler"],
                 "CTest plugin.sdk.header_matrix.* (tests/sdk/CMakeLists.txt)"),
    ]


# ---- round 2 (design D22, R2 row; task 11.4) -------------------------------------------------------

DENSITY = "org.hefesto.samples.density-overlay"
DENSITY_ON = "density::overlay -cell top -window 10"


def overlay_lines() -> list[str]:
    """The layout of PLUGIN-OVL-01: the metal2 bar and three metal1 islands in ``top``."""
    lines = base_lines("top")
    for x in (0, 300, 900):
        lines += [f"box {x}i 0i {x + 120}i 120i", "paint metal1"]
    return lines


def magic_cases_r2() -> list[MagicCase]:
    return [
        MagicCase("PLUGIN-OVL-01", "plugin-api", ["Overlays"],
                  "density-overlay shows metal density per 10 um window on top; the saved top.mag equals the save "
                  "with no overlay",
                  [*overlay_lines(), "save top"],
                  [*overlay_lines(), DENSITY_ON, "save top"],
                  ["top.mag"], [DENSITY], perms="layout.read", requires=["density::overlay"],
                  oracle=["top.mag equals Magic's save of the same built-in layout (no overlay exists in Magic)",
                          "the overlay adds no line to top.mag: no property, label or paint (Overlays: never saved)",
                          f"the plugin side runs `{DENSITY_ON}` (sample 10.6, prefix `density`); replay in round 3 "
                          "once SAMPLES 10.6 lands (deferred at R2 integration)"]),
    ]


def all_magic_cases() -> list[MagicCase]:
    return [*magic_cases(), *magic_cases_r2()]


NEXT_ROUND = "pending: replayed in round 3 once {} lands (deferred at R2 integration)"


def hand_cases_r2() -> list[HandCase]:  # noqa: PLR0915 (a table)
    api, sec, sdk = "plugin-api", "plugin-security-and-platforms", "plugin-sdk"
    unit = "tests/unit/plugin"
    return [
        HandCase("PLUGIN-LIFE-02", api, ["Plugin lifecycle"],
                 "viafix active; `plugin disable org.example.viafix` at runtime; run viafix::stitch", SPEC,
                 ["viafix::stitch fails as an unknown command (CMD-DISPATCH-001)", "the plugin's panels are closed",
                  "the library stays mapped until exit (`/proc/self/maps` on Linux, `vmmap` on macOS)"],
                 f"{unit}/cli/fixture_host_tests.cpp 'Plugin command is one undo step through the runtime' "
                 "(disable part); panel part " + NEXT_ROUND.format("the desktop panel host (PANEL 14.2)"),
                 ["viafix::stitch -layer metal1", "plugin disable org.example.viafix",
                  "catch {viafix::stitch -layer metal1}"]),
        HandCase("PLUGIN-DB-01", api, ["Layout access"],
                 "A background check holds a snapshot of inv; metal1 is painted in inv on the command thread", SPEC,
                 ["the check's rectangle list equals the paint before the edit",
                  "the command thread's edit is visible to a snapshot taken after it"],
                 f"{unit}/snapshot/snapshot_test.cpp 'Snapshot isolation'; background part {unit}/thread/threads_test.cpp "
                 "'A worker keeps reading its snapshot while the command thread edits'"),
        HandCase("PLUGIN-UI-01", api, ["Panels and views"],
                 "panel-demo on macOS (desktop part): number-field bound to pitch, a button running "
                 "viafix::stitch -pitch $pitch", SPEC,
                 ["the dock panel shows the number field and the button",
                  "pressing the button logs `viafix::stitch -pitch 0.34 -layer metal1` (pitch 0.34)",
                  "the iPadOS simulator part is R4 (task 11.6)"],
                 NEXT_ROUND.format("PANEL 14.2 and SAMPLES 10.5 (panel-demo)")),
        HandCase("PLUGIN-THR-01", api, ["Threading rules"],
                 "posted-mutation: a worker calls run_command(\"paint m1\"), then post_command(\"paint m1\")", SPEC,
                 ["run_command returns HF_E_WRONG_THREAD (-6) and the layout is unchanged",
                  "the posted paint runs later on the command thread as its own undo group",
                  "the posted paint is logged with origin plugin:org.hefesto.samples.posted-mutation"],
                 f"{unit}/cli/runtime_host_tests.cpp 'Posted command (PLUGIN-THR-01) with posted-mutation'; "
                 "CTest plugin.sample.posted-mutation"),
        HandCase("PLUGIN-THR-02", api, ["Threading rules"],
                 "A command handler sleeping 3 s on the command thread", SPEC,
                 ["one warning PLUGIN-PERF-001 naming the plugin and the command",
                  "the command completes with its own result"],
                 f"{unit}/cli/runtime_host_tests.cpp 'PLUGIN-THR-02: a 3 s command handler warns with PLUGIN-PERF-001'"),
        HandCase("PLUGIN-THR-03", api, ["Threading rules"],
                 "viafix::recurse runs itself through run_command 17 levels deep", SPEC,
                 ["levels 1-16 run", "the 17th run_command returns HF_E_RECURSION",
                  "the outer command fails and its undo group is rolled back"],
                 f"{unit}/bridge/run_command_test.cpp 'Nesting is limited to 16 levels'; end to end {unit}/cli/"
                 "fixture_host_tests.cpp 'Nesting through run_command stops at 16 levels through the runtime "
                 "(PLUGIN-THR-03)'",
                 ["catch {viafix::recurse -depth 17}"]),
        HandCase("PLUGIN-FLT-01", api, ["Fault handling", "Fault counter and breadcrumbs"],
                 "A native plugin dereferences NULL in viafix::stitch in a child hefesto-cli; the next run reports it",
                 SPEC, ["the child ends abnormally with the breadcrumb open",
                        "the next run names org.example.viafix 1.2.0 and offers to start with it disabled",
                        "plugin::last_breadcrumb() gives the id and version for the crash report"],
                 f"{unit}/cli/crash_attribution_tests.cpp 'Crash attribution (PLUGIN-FLT-01)'"),
        HandCase("PLUGIN-FLT-02", api, ["Fault handling"],
                 "A plugin returning HF_E_INTERNAL from 5 consecutive callbacks", SPEC,
                 ["the plugin is disabled for the session", "one warning PLUGIN-FAULT-001 naming the plugin",
                  "its commands become unknown"],
                 f"{unit}/cli/runtime_host_tests.cpp 'PLUGIN-FLT-02: five consecutive HF_E_INTERNAL disable the "
                 "plugin for the session'",
                 ["badstatus::ret -value -1  (five times)"]),
        HandCase("PLUGIN-FLT-03", api, ["Fault counter and breadcrumbs"],
                 "Callbacks returning HF_E_INTERNAL x4, HF_OK, HF_E_INTERNAL x4", SPEC,
                 ["the plugin is still active", "no PLUGIN-FAULT-001 is emitted"],
                 f"{unit}/cli/runtime_host_tests.cpp 'Success resets the counter (PLUGIN-FLT-03)'"),
        HandCase("PLUGIN-FLT-04", api, ["Fault counter and breadcrumbs"],
                 "A plugin disabled by PLUGIN-FAULT-001; `plugin enable <id>` in the same session", SPEC,
                 ["init runs again", "the plugin is active", "its fault counter is 0"],
                 f"{unit}/cli/runtime_host_tests.cpp 'Re-enable after faults (PLUGIN-FLT-04)'"),
        HandCase("PLUGIN-SCR-01", api, ["Script plugins"],
                 "Script plugin hello: `hefesto::plugin::register_command greet {name string required} "
                 "{return \"hi $name\"}`; `hello::greet -name ada` (Linux and macOS; iPadOS is R4)", SPEC,
                 ["the result is the string `hi ada`", "the result equals PLUGIN-ABI-01's native result"],
                 f"{unit}/script/script_plugin_test.cpp 'Script command' and 'A script command gives the native "
                 "command's result through the same bridge'", ["hello::greet -name ada"]),
        HandCase("PLUGIN-SEC-01", sec, ["Permissions"],
                 "A script plugin granted only layout.read runs `hefesto::plugin::run_command \"paint m1\"`", SPEC,
                 ["a Tcl error", "PLUGIN-SEC-001 names `layout.write`", "the layout is unchanged"],
                 f"{unit}/script/script_plugin_test.cpp 'Missing permission (script plugin)'"),
        HandCase("PLUGIN-SEC-04", sec, ["Script plugin sandbox"],
                 "A script plugin command containing `while 1 {}` with the default limit", SPEC,
                 ["the command fails after 10 s with `plugin time limit exceeded`",
                  "the host stays responsive (the next command runs)"],
                 f"{unit}/script/script_limits_test.cpp 'Runaway loop'"),
        HandCase("PLUGIN-SEC-10", sec, ["Script plugin memory accounting"],
                 "A script plugin with a 64 MiB limit appends to a string in a loop", SPEC,
                 ["the command fails with `plugin memory limit exceeded`", "the host stays responsive",
                  "the plugin's next command runs in a fresh interpreter"],
                 f"{unit}/script/script_limits_test.cpp 'Runaway allocation'"),
        HandCase("PLUGIN-VER-03", api, ["Deprecation policy"],
                 "A plugin calls the test-only deprecated function 10 000 times in a session", SPEC,
                 ["exactly one PLUGIN-DEPR-001 for that plugin and function"],
                 f"{unit}/cli/runtime_host_tests.cpp 'PLUGIN-VER-03: a deprecated function is reported once per "
                 "plugin, function and session'"),
        HandCase("PLUGIN-IO-03", sdk, ["Test harness"],
                 "hefesto-plugin-test --fuzz-importer example.rect-csv for 10 minutes", SPEC,
                 ["exit status 0: no crash, no sanitizer report, no hang",
                  "the run prints its statistics (`runs`, `accepted`, `refused`, `corpus`)"],
                 "CTest plugin.harness.fuzz_importer (10 s smoke); the 10-minute run is a CI dispatch",
                 ["hefesto-plugin-test --plugin <rect-csv-io> --fuzz-importer example.rect-csv --seconds 600"]),
    ]


def readme(case_id: str, title: str, reference: str, expected: list[str], replayed_by: str,
           steps: list[str] | None = None) -> str:
    out = [f"# {case_id}", "", title, "", f"Reference: {reference}.", ""]
    if steps:
        out += ["Steps:", "", *[f"    {s}" for s in steps], ""]
    out += ["Expected (the oracle):", "", *[f"- {e}" for e in expected], "", f"Checked by: {replayed_by}.", "",
            f"Generated by tools/golden/authoring/{DRIVER}; edit the generator, not this file.", ""]
    return "\n".join(out)


def hand_toml(case: HandCase) -> str:
    lines = [HEADER, "#", f"# {case.id} ({AREA}/CASES.md). Hand oracle: README.md and input/oracle.json.",
             f"# Generated by tools/golden/authoring/{DRIVER}.", "",
             "schema = 1", f"id = {_toml_str(case.id)}", f"area = {_toml_str(AREA)}",
             f"capability = {_toml_str(case.capability)}", f"requirements = {_toml_list(case.requirements)}",
             'tool = "magic"', f"description = {_toml_str(case.description)}",
             f"capture_blocked = {_toml_str(case.reference + '; no Magic reference (native capability)')}", "",
             "[reference]", "", "[hefesto]", f"replayed_by = {_toml_str(case.replayed_by)}"]
    return "\n".join(lines) + "\n" + _output_block("oracle.json", "oracle.json", "bytes", [])


def hand_files(case: HandCase) -> dict[str, str]:
    oracle = {"case": case.id, "reference": case.reference, "steps": case.steps, "expected": case.expected,
              "replayed_by": case.replayed_by, "requirements": case.requirements}
    files = {"case.toml": hand_toml(case), "input/oracle.json": json.dumps(oracle, indent=2) + "\n",
             "README.md": readme(case.id, case.description, case.reference, case.expected, case.replayed_by, case.steps)}
    for name, text in case.files.items():
        files[f"input/{name}"] = text
    return files


# ---- writing, checking, staging --------------------------------------------------------------------

R1_IDS = [f"PLUGIN-{s}" for s in (
    "ABI-01", "ABI-02", "ABI-03", "ABI-04", "PROV-01", "THRD-01", "CMD-01", "CMD-02", "CMD-03", "CMD-04",
    "ARG-01", "ARG-02", "ARG-03", "IO-01", "IO-02", "IO-04", "IO-05", "DB-02", "LIM-01", "LIM-02", "DIAG-01",
    "SNAP-01", "LIFE-01", "LIFE-03", "CLI-01", "PKG-02", "DEP-01", "DEP-02", "DISC-01", "SEC-06", "SEC-07",
    "SEC-08", "SEC-09", "LOAD-06", "PLAT-04", "PLAT-05", "SDK-01", "SDK-02")]

R2_IDS = [f"PLUGIN-{s}" for s in (
    "LIFE-02", "DB-01", "UI-01", "OVL-01", "THR-01", "THR-02", "THR-03", "FLT-01", "FLT-02", "FLT-03", "FLT-04",
    "SCR-01", "SEC-01", "SEC-04", "SEC-10", "VER-03", "IO-03")]


def all_files() -> dict[str, dict[str, str]]:
    out = {c.id: magic_files(c) for c in all_magic_cases()}
    out.update({c.id: hand_files(c) for c in [*hand_cases(), *hand_cases_r2()]})
    return out


def write_all(cases_dir: Path = CASES) -> list[Path]:
    """Write every case; expected/ and input/plugins/ are never touched."""
    written = []
    for case_id, files in sorted(all_files().items()):
        for rel, text in files.items():
            target = cases_dir / case_id / rel
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_text(text, encoding="utf-8", newline="")
            written.append(target)
    return written


def _generated(path: Path, root: Path) -> bool:
    parts = path.relative_to(root).parts
    return "expected" not in parts and parts[1:3] != ("input", "plugins")


def check(cases_dir: Path = CASES) -> list[str]:
    """Differences between the committed cases and a fresh write."""
    problems = []
    with tempfile.TemporaryDirectory() as tmp:
        fresh = Path(tmp)
        write_all(fresh)
        for path in sorted(p for p in fresh.rglob("*") if p.is_file()):
            rel = path.relative_to(fresh)
            other = cases_dir / rel
            if not other.is_file() or not filecmp.cmp(path, other, shallow=False):
                problems.append(f"tests/golden/PLUGIN/cases/{rel}: differs from a fresh write")
        if cases_dir.is_dir():
            for path in sorted(p for p in cases_dir.rglob("*") if p.is_file() and _generated(p, cases_dir)):
                rel = path.relative_to(cases_dir)
                if not (fresh / rel).is_file():
                    problems.append(f"tests/golden/PLUGIN/cases/{rel}: not written by {DRIVER}")
    return problems


def stage(staging: Path | list[Path], cases_dir: Path = CASES, if_built: bool = False) -> list[Path]:
    """Copy each Magic-referenced case's plugins (``<staging>/<id>/<version>/``, the installed form that
    hefesto_add_plugin writes) into ``<case>/input/plugins/``; returns the case directories staged.
    ``staging`` may list several roots (the samples' and each fixture's); the first holding a plugin wins.
    A plugin built nowhere raises FileNotFoundError, or with ``if_built`` leaves only that case unstaged
    (its replay then skips on the unknown command), so a later round's sample never blocks the others."""
    roots = [staging] if isinstance(staging, Path) else list(staging)
    staged = []
    for case in all_magic_cases():
        target = cases_dir / case.id / "input" / "plugins"
        shutil.rmtree(target, ignore_errors=True)
        sources = {plugin: next((root / plugin for root in roots if (root / plugin).is_dir()), None)
                   for plugin in case.plugins}
        missing = [plugin for plugin, source in sources.items() if source is None]
        if missing and if_built:
            print(f"{case.id}: not staged, {', '.join(missing)} not built (its replay skips; not an error)")
            continue
        if missing:
            where = ", ".join(str(root / missing[0]) for root in roots)
            raise FileNotFoundError(f"{where}: plugin {missing[0]} is not built (HEFESTO_BUILD_PLUGIN_SAMPLES)")
        for plugin, source in sources.items():
            shutil.copytree(source, target / plugin)
        staged.append(cases_dir / case.id)
    return staged


# ---- CI capture (golden-capture.yml, step plugin) --------------------------------------------------

def to_capture(case_dir: Path) -> bool:
    manifest = case_dir / "case.toml"
    if (case_dir / "expected" / "provenance.json").is_file() or not manifest.is_file():
        return False
    return not tomllib.loads(manifest.read_text(encoding="utf-8")).get("capture_blocked")


def dispatch_command() -> str:
    dirs = " ".join(f"tests/golden/PLUGIN/cases/{c.id}" for c in all_magic_cases() if to_capture(CASES / c.id))
    return f'gh workflow run golden-capture.yml --ref <branch> -f mode=capture -f cases="{dirs}"'


def ci_capture(cases_file: Path, image: str) -> int:
    """The plugin step: capture.py on the selected Magic-referenced PLUGIN cases without expected/, their
    expected/ copied into golden-expected/ and the sha256 of every captured file (provenance.json aside)
    written to the step summary, so the three runs of gate G1 can be compared."""
    selected = [line.strip() for line in cases_file.read_text(encoding="utf-8").splitlines()
                if "/PLUGIN/cases/" in line and to_capture(REPO / line.strip())]
    if not selected:
        print("no PLUGIN case without expected/ selected")
        return 0
    epoch = subprocess.run(["git", "log", "-1", "--format=%ct"], cwd=REPO, capture_output=True, text=True).stdout
    env = {**os.environ, "SOURCE_DATE_EPOCH": epoch.strip()}
    proc = subprocess.run([sys.executable, str(REPO / "tools/golden/capture.py"), "--runner", "container",
                           "--image", image, "--only-missing", *selected], cwd=REPO, env=env, check=False)
    digests = collect_expected(selected)
    summary = os.environ.get("GITHUB_STEP_SUMMARY")
    if summary:
        with open(summary, "a", encoding="utf-8") as out:
            out.write("### PLUGIN captures (sha256)\n\n```\n" + "\n".join(digests) + "\n```\n")
    print("\n".join(digests))
    return proc.returncode


def collect_expected(selected: list[str]) -> list[str]:
    out, digests = REPO / "golden-expected", []
    for case_dir in selected:
        expected = REPO / case_dir / "expected"
        if not expected.is_dir():
            continue
        shutil.copytree(expected, out / case_dir / "expected", dirs_exist_ok=True)
        for path in sorted(p for p in expected.rglob("*") if p.is_file() and p.name != "provenance.json"):
            digests.append(f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.relative_to(REPO)}")
    return digests


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    action = parser.add_mutually_exclusive_group()
    action.add_argument("--check", action="store_true", help="fail when the committed files differ from a fresh write")
    action.add_argument("--dispatch", action="store_true", help="print the golden-capture.yml dispatch command")
    action.add_argument("--stage", type=Path, nargs="+", metavar="DIR",
                        help="copy built plugins (from the first of these roots holding each) into the cases' input/plugins")
    action.add_argument("--ci-capture", type=Path, metavar="CASES_TXT", help="golden-capture.yml: capture PLUGIN")
    parser.add_argument("--if-built", action="store_true",
                        help="with --stage: leave a case unstaged when one of its plugins is not built; its replay then skips")
    parser.add_argument("--image", default="hefesto-golden:ci")
    args = parser.parse_args(argv)
    if args.check:
        problems = check()
        print("\n".join(problems) or f"{len(all_files())} PLUGIN cases: no difference")
        return 1 if problems else 0
    if args.dispatch:
        print(dispatch_command())
        return 0
    if args.stage:
        staged = stage(args.stage, if_built=args.if_built)
        for path in staged:
            print(path.relative_to(REPO))
        return 0
    if args.ci_capture:
        return ci_capture(args.ci_capture, args.image)
    for path in write_all():
        print(path.relative_to(REPO))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
