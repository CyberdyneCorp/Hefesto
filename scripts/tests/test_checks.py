# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Unit tests for the CI check scripts in scripts/.

Run with: python3 -m unittest discover -s scripts/tests
"""
from __future__ import annotations

import importlib.util
import io
import json
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest import mock
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path

SCRIPTS = Path(__file__).resolve().parent.parent
HEADER = "// SPDX-License-Identifier: Apache-2.0\n// Copyright 2026 The Hefesto Authors\n"


def load(name: str):
    spec = importlib.util.spec_from_file_location(name, SCRIPTS / f"{name}.py")
    module = importlib.util.module_from_spec(spec)
    sys.modules[name] = module  # dataclasses resolve annotations through sys.modules
    spec.loader.exec_module(module)
    return module


coverage = load("check_requirement_coverage")
headers = load("check_license_headers")
includes = load("check_core_includes")
golden = load("compare_golden_outputs")
notices = load("check_third_party_notices")
readiness = load("check_milestone_readiness")


def write(root: Path, relative: str, text: str) -> Path:
    path = root / relative
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")
    return path


def run_quiet(main, argv: list[str]) -> tuple[int, str]:
    out, err = io.StringIO(), io.StringIO()
    with redirect_stdout(out), redirect_stderr(err):
        code = main(argv)
    return code, out.getvalue() + err.getvalue()


SPEC = """# Cap

## Requirements

### Requirement: Alpha order
Text.

Compatibility: exact

#### Scenario: s

### Requirement: Beta merge
Text.

Compatibility: exact (content); behavioral (order)

### Requirement: Gamma native
Compatibility: native
"""

ROADMAP = """# Roadmap

## M0 — First

**Capabilities:** `cap-a`

## M1 — Second

**Capabilities:** `cap-b`
"""


class RequirementCoverageTest(unittest.TestCase):
    def make_repo(self, root: Path) -> None:
        write(root, "openspec/specs/cap-a/spec.md", SPEC)
        write(root, "openspec/specs/cap-b/spec.md", SPEC)
        write(root, "docs/roadmap.md", ROADMAP)

    def test_parse_spec_classes(self):
        reqs = coverage.parse_spec("cap-a", SPEC)
        self.assertEqual([(r.name, r.classes) for r in reqs], [
            ("Alpha order", ("exact",)),
            ("Beta merge", ("exact", "behavioral")),
            ("Gamma native", ("native",)),
        ])

    def test_pair_tags_binds_req_to_preceding_cap(self):
        pairs = coverage.pair_tags("[req:R0][cap:a][req:R1][cap:b][req:R2][fast]")
        self.assertEqual(pairs, [("a", "R0"), ("a", "R1"), ("b", "R2")])

    def test_tags_shared_through_a_string_macro_are_found(self):
        text = ('#define HASH_TAGS "[cap:cap-a]" "[req:Alpha order]"\n'
                'TEST_CASE("one", HASH_TAGS) {}\n'
                'TEST_CASE("two", "[fast]" HASH_TAGS) {}\n'
                'TEST_CASE("HASH_TAGSX", "[cap:cap-b][req:Beta merge]") {}\n')
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            write(root, "a_test.cpp", text)
            refs = coverage.scan_cpp_file(root / "a_test.cpp", root)
        self.assertEqual([(r.capability, r.requirement, r.source) for r in refs], [
            ("cap-a", "Alpha order", "a_test.cpp:2"),
            ("cap-a", "Alpha order", "a_test.cpp:3"),
            ("cap-b", "Beta merge", "a_test.cpp:4"),
        ])

    def test_tags_shared_through_a_constexpr_string_are_found(self):
        text = ('constexpr const char* kAlpha = "[cap:cap-a][req:Alpha order]";\n'
                'constexpr std::string_view kBeta = "[cap:cap-b]" "[req:Beta merge]";\n'
                'TEST_CASE("one", kAlpha) {}\n'
                'TEST_CASE("two", kBeta) {}\n'
                'TEST_CASE("kAlphaX", "[fast]") {}\n')
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            write(root, "a_test.cpp", text)
            refs = coverage.scan_cpp_file(root / "a_test.cpp", root)
        self.assertEqual([(r.capability, r.requirement, r.source) for r in refs], [
            ("cap-a", "Alpha order", "a_test.cpp:3"),
            ("cap-b", "Beta merge", "a_test.cpp:4"),
        ])

    def test_catch2_and_golden_manifests_cover_requirements(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.make_repo(root)
            write(root, "tests/unit/core/a_test.cpp", HEADER +
                  'TEST_CASE("one", "[cap:cap-a]"\n          "[req:Alpha order]") {}\n'
                  'TEST_CASE("typo", "[cap:cap-a][req:Alpha ordr]") {}\n')
            write(root, "tests/golden/MISC/cases/MISC-1/case.json",
                  json.dumps({"capability": "cap-b", "requirements": ["Beta merge"]}))
            code, text = run_quiet(coverage.main, ["--root", str(root), "--format", "json"])
            self.assertEqual(code, 0)
            data = json.loads(text)
            self.assertEqual(data["total"], 4)
            self.assertEqual(data["covered"], 2)
            uncovered = {(u["capability"], u["requirement"]) for u in data["uncovered"]}
            self.assertEqual(uncovered, {("cap-a", "Beta merge"), ("cap-b", "Alpha order")})
            self.assertEqual([u["requirement"] for u in data["unknown_tags"]], ["Alpha ordr"])

    def test_deferred_requirement_is_reported_and_not_counted(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.make_repo(root)
            with mock.patch.dict(coverage.DEFERRED, {("cap-a", "Beta merge"): "M10"}, clear=True):
                code, text = run_quiet(coverage.main, ["--root", str(root), "--format", "json"])
                _, markdown = run_quiet(coverage.main, ["--root", str(root)])
            self.assertEqual(code, 0)
            data = json.loads(text)
            self.assertEqual(data["total"], 3)
            self.assertEqual(data["deferred"], [{"capability": "cap-a", "requirement": "Beta merge", "milestone": "M10"}])
            self.assertNotIn(("cap-a", "Beta merge"),
                             {(u["capability"], u["requirement"]) for u in data["uncovered"]})
            self.assertIn("deferred (M10)", markdown)

    def test_golden_case_deferred_to_a_later_milestone_covers_nothing(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.make_repo(root)
            write(root, "tests/golden/MISC/cases/MISC-1/case.toml",
                  'capability = "cap-b"\nrequirements = ["Beta merge"]\n')
            write(root, "tests/golden/MISC/cases/MISC-2/case.toml",
                  'capability = "cap-b"\nrequirements = ["Alpha order"]\n')
            write(root, "tests/golden/deviations.toml",
                  '[MISC-1]\ndeferred = "M10"\nreason = "needs a later feature"\n'
                  '[MISC-2]\ndecisions = ["Q-1"]\nreason = "a documented deviation"\n')
            code, text = run_quiet(coverage.main, ["--root", str(root), "--format", "json"])
            self.assertEqual(code, 0)
            uncovered = {(u["capability"], u["requirement"]) for u in json.loads(text)["uncovered"]}
            self.assertIn(("cap-b", "Beta merge"), uncovered)
            self.assertNotIn(("cap-b", "Alpha order"), uncovered)

    def test_golden_smoke_case_covers_nothing(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.make_repo(root)
            write(root, "tests/golden/NETLIST/cases/NETLIST-SMOKE-02/case.toml",
                  'capability = "cap-b"\nrequirements = ["Beta merge"]\n')
            code, text = run_quiet(coverage.main, ["--root", str(root), "--format", "json"])
            self.assertEqual(code, 0)
            uncovered = {(u["capability"], u["requirement"]) for u in json.loads(text)["uncovered"]}
            self.assertIn(("cap-b", "Beta merge"), uncovered)

    def test_milestone_filter_and_fail_under(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.make_repo(root)
            code, text = run_quiet(coverage.main, ["--root", str(root), "--milestone", "M0"])
            self.assertEqual(code, 0)
            self.assertIn("Covered 0 of 2 requirements", text)
            code, _ = run_quiet(coverage.main, ["--root", str(root), "--milestone", "M0", "--fail-under", "50"])
            self.assertEqual(code, 1)

    def test_capability_filter_reports_only_the_named_capabilities(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.make_repo(root)
            write(root, "openspec/specs/cap-c/spec.md", SPEC)
            code, text = run_quiet(coverage.main, ["--root", str(root), "--format", "json", "--capability", "cap-b"])
            self.assertEqual(code, 0)
            data = json.loads(text)
            self.assertEqual({u["capability"] for u in data["uncovered"]}, {"cap-b"})
            self.assertEqual(data["total"], 2)
            self.assertIn("capabilities cap-b", data["scope"])
            # Repeatable.
            _, text = run_quiet(coverage.main, ["--root", str(root), "--format", "json",
                                                "--capability", "cap-a", "--capability", "cap-c"])
            self.assertEqual({u["capability"] for u in json.loads(text)["uncovered"]}, {"cap-a", "cap-c"})
            # Within the selected milestones only.
            _, text = run_quiet(coverage.main, ["--root", str(root), "--format", "json", "--milestone", "M0",
                                                "--capability", "cap-a", "--capability", "cap-b"])
            self.assertEqual({u["capability"] for u in json.loads(text)["uncovered"]}, {"cap-a"})
            # An unknown capability is an error.
            with self.assertRaises(SystemExit):
                run_quiet(coverage.main, ["--root", str(root), "--capability", "nope"])


class LicenseHeaderTest(unittest.TestCase):
    def test_header_detection(self):
        self.assertTrue(headers.has_header(HEADER + "int x;\n", "//"))
        self.assertTrue(headers.has_header("#!/usr/bin/env python3\n# SPDX-License-Identifier: Apache-2.0\n"
                                           "# Copyright 2026 The Hefesto Authors\n", "#"))
        self.assertTrue(headers.has_header("/* SPDX-License-Identifier: Apache-2.0\n"
                                           " * Copyright 2026 The Hefesto Authors\n */\n", "//"))
        self.assertFalse(headers.has_header("/* SPDX-License-Identifier: Apache-2.0 */\n", "//"))
        self.assertFalse(headers.has_header("int x;\n", "//"))
        self.assertFalse(headers.has_header("// SPDX-License-Identifier: MIT\n// Copyright 2026 The Hefesto Authors\n",
                                            "//"))
        self.assertFalse(headers.has_header("// SPDX-License-Identifier: Apache-2.0\n", "//"))

    def test_repo_scan_flags_missing_and_honours_excludes(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            write(root, "src/core/good.cpp", HEADER)
            write(root, "src/core/bad.hpp", "#pragma once\n")
            write(root, "src/core/include/v.hpp.in", "#pragma once\n")
            write(root, "cmake/X.cmake", "set(A 1)\n")
            write(root, "tests/golden/DRC/cases/x/input/run.py", "print(1)\n")
            write(root, "src/core/notes.txt", "not source\n")
            code, text = run_quiet(headers.main, ["--root", str(root)])
            self.assertEqual(code, 1)
            for relative in ("src/core/bad.hpp", "src/core/include/v.hpp.in", "cmake/X.cmake"):
                self.assertIn(relative, text)
            self.assertNotIn("good.cpp", text)
            self.assertNotIn("tests/golden", text)
            code, _ = run_quiet(headers.main, ["--root", str(root), "--exclude", "src/core/*", "--exclude", "cmake/*"])
            self.assertEqual(code, 0)


class CoreIncludesTest(unittest.TestCase):
    def test_forbidden_and_allowed(self):
        for header in ("vulkan/vulkan.h", "raven/raven.h", "third/Raven.hpp", "AppKit/AppKit.h",
                       "unistd.h", "spawn.h", "windows.h", "GLFW/glfw3.h", "wayland-client.h"):
            self.assertIsNotNone(includes.forbidden_reason(header), header)
        for header in ("vector", "zlib.h", "nlohmann/json.hpp", "hefesto/cmd/dispatcher.hpp", "glm/glm.hpp"):
            self.assertIsNone(includes.forbidden_reason(header), header)

    def test_planted_include_fails(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            write(root, "src/core/src/ok.cpp", HEADER + "#include <vector>\n")
            code, _ = run_quiet(includes.main, ["--root", str(root)])
            self.assertEqual(code, 0)
            write(root, "src/core/src/bad.cpp", HEADER + "#include <vector>\n  #  include <vulkan/vulkan.h>\n")
            code, text = run_quiet(includes.main, ["--root", str(root)])
            self.assertEqual(code, 1)
            self.assertIn("bad.cpp:4", text)

    def test_plane_stitch_only_from_extract_and_extresist(self):
        include = HEADER + '#include "hefesto/db/plane_stitch.hpp"\n'
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for allowed in ("src/core/src/extract/node/regions.cpp", "src/core/src/extresist/network/fracture.cpp",
                            "src/core/include/hefesto/extresist/network/fracture.hpp",
                            "src/core/src/plow/plane/working_planes.cpp",
                            "src/core/src/db/plane_stitch.cpp"):
                write(root, allowed, include)
            code, _ = run_quiet(includes.main, ["--root", str(root)])
            self.assertEqual(code, 0)
            write(root, "src/core/src/drc/engine/kernel.cpp", include)
            write(root, "src/core/src/extflat/reader.cpp", include)
            # Design D5/D6: of db/, only the implementation file (review of PR #80).
            write(root, "src/core/src/db/plane.cpp", include)
            write(root, "src/core/include/hefesto/db/cell_def.hpp", include)
            code, text = run_quiet(includes.main, ["--root", str(root)])
            self.assertEqual(code, 1)
            self.assertIn("kernel.cpp:3", text)
            self.assertIn("reader.cpp:3", text)
            self.assertIn("plane.cpp:3", text)
            self.assertIn("cell_def.hpp:3", text)
            self.assertNotIn("plane_stitch.cpp:", text)
            self.assertIn("restricted header", text)

    @unittest.skipUnless(shutil.which("cmake"), "cmake not on PATH")
    def test_cmake_copy_of_the_plane_stitch_rule(self):
        """Regression (PR #80 linux-asan): the CTest copy used IN_LIST, which a -P script without
        CMP0057 does not evaluate, so the db/ include was reported."""
        script = SCRIPTS.parent / "tests" / "unit" / "core" / "check_core_includes.cmake"
        include = HEADER + '#include "hefesto/db/plane_stitch.hpp"\n'
        with tempfile.TemporaryDirectory() as tmp:
            core = Path(tmp) / "core"
            for allowed in ("src/db/plane_stitch.cpp", "src/extract/node/regions.cpp",
                            "include/hefesto/extresist/network/fracture.hpp", "src/plow/plane/working_planes.cpp"):
                write(core, allowed, include)
            run = lambda: subprocess.run(["cmake", "-Wno-dev", f"-DCORE_DIR={core}", "-P", str(script)],
                                         capture_output=True, text=True, check=False)
            ok = run()
            self.assertEqual(ok.returncode, 0, ok.stderr)
            write(core, "src/drc/engine/kernel.cpp", include)
            write(core, "src/db/plane.cpp", include)
            bad = run()
            self.assertNotEqual(bad.returncode, 0)
            self.assertIn("kernel.cpp", bad.stderr)
            self.assertIn("db/plane.cpp", bad.stderr)
            self.assertNotIn("plane_stitch.cpp:", bad.stderr)


class CompareGoldenOutputsTest(unittest.TestCase):
    def test_identical_drift_and_missing(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            write(root, "ref/MISC/c1/out.txt", "a\n")
            write(root, "same/MISC/c1/out.txt", "a\n")
            write(root, "drift/MISC/c1/out.txt", "b\n")
            write(root, "drift/MISC/c1/extra.txt", "x\n")
            write(root, "short/other.txt", "a\n")
            code, _ = run_quiet(golden.main, [str(root / "ref"), str(root / "same")])
            self.assertEqual(code, 0)
            code, text = run_quiet(golden.main, [str(root / "ref"), str(root / "drift"), str(root / "short")])
            self.assertEqual(code, 1)
            self.assertIn("differs: MISC/c1/out.txt", text)
            self.assertIn("unexpected: MISC/c1/extra.txt", text)
            self.assertIn("missing: MISC/c1/out.txt", text)

    def test_may_skip_allows_whole_cases_a_leg_did_not_run(self):
        # Regression (M8 round 6): the SCHEM cases with xschem PDK inputs run only on the legs
        # that restore the xschem sets, so the other legs lacked them and the check failed.
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            write(root, "ref/SCHEM/NL-04/out.spice", "a\n")
            write(root, "ref/SCHEM/NL-01/out.spice", "b\n")
            write(root, "ref/MISC/c1/out.txt", "c\n")
            write(root, "plain/SCHEM/NL-01/out.spice", "b\n")
            write(root, "plain/MISC/c1/out.txt", "c\n")
            write(root, "partial/SCHEM/NL-04/stderr.txt", "x\n")
            write(root, "partial/SCHEM/NL-01/out.spice", "b\n")
            write(root, "partial/MISC/c1/out.txt", "c\n")
            code, text = run_quiet(golden.main, [str(root / "ref"), str(root / "plain")])
            self.assertEqual(code, 1)
            self.assertIn("missing: SCHEM/NL-04/out.spice", text)
            code, text = run_quiet(golden.main, ["--may-skip", "SCHEM/*", str(root / "ref"), str(root / "plain")])
            self.assertEqual(code, 0)
            self.assertIn("not run on plain: SCHEM/NL-04", text)
            # A case both trees hold is still compared file by file.
            code, text = run_quiet(golden.main, ["--may-skip", "SCHEM/*", str(root / "ref"), str(root / "partial")])
            self.assertEqual(code, 1)
            self.assertIn("missing: SCHEM/NL-04/out.spice", text)
            # Other areas stay strict.
            write(root, "nomisc/SCHEM/NL-04/out.spice", "a\n")
            write(root, "nomisc/SCHEM/NL-01/out.spice", "b\n")
            code, text = run_quiet(golden.main, ["--may-skip", "SCHEM/*", str(root / "ref"), str(root / "nomisc")])
            self.assertEqual(code, 1)
            self.assertIn("missing: MISC/c1/out.txt", text)
            # The reference must run every case: a case only a leg ran fails.
            code, text = run_quiet(golden.main, ["--may-skip", "SCHEM/*", str(root / "plain"), str(root / "ref")])
            self.assertEqual(code, 1)
            self.assertIn("unexpected: SCHEM/NL-04/out.spice", text)

    def test_must_run_legs_and_reference_hold_the_skippable_cases(self):
        # Regression (M8 round 6 review): a leg that restores the xschem sets, or the reference, silently
        # lacking the PDK cases passed the check as "not run".
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            write(root, "ref/SCHEM/NL-04/out.spice", "a\n")
            write(root, "ref/SCHEM/NL-01/out.spice", "b\n")
            write(root, "plain/SCHEM/NL-01/out.spice", "b\n")
            write(root, "xleg/SCHEM/NL-01/out.spice", "b\n")
            write(root, "bare/SCHEM/NL-01/out.spice", "b\n")
            skip = ["--may-skip", "SCHEM/NL-04", "--must-run", "xleg"]
            code, text = run_quiet(golden.main, [*skip, str(root / "ref"), str(root / "plain"), str(root / "xleg")])
            self.assertEqual(code, 1)
            self.assertIn("missing: SCHEM/NL-04/out.spice", text)
            self.assertIn("not run on plain: SCHEM/NL-04", text)
            self.assertNotIn("not run on xleg", text)
            write(root, "xleg/SCHEM/NL-04/out.spice", "a\n")
            code, _ = run_quiet(golden.main, [*skip, str(root / "ref"), str(root / "plain"), str(root / "xleg")])
            self.assertEqual(code, 0)
            # A reference whose inputs were not restored fails even when no leg ran the cases either.
            code, text = run_quiet(golden.main, [*skip, str(root / "bare"), str(root / "plain")])
            self.assertEqual(code, 1)
            self.assertIn("no case matching --may-skip in the reference outputs", text)

    def test_reports_areas_and_fails_on_a_required_area_without_cases(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            write(root, "ref/MISC/c1/out.txt", "a\n")
            write(root, "ref/MISC/c2/out.txt", "a\n")
            write(root, "leg/MISC/c1/out.txt", "a\n")
            write(root, "leg/MISC/c2/out.txt", "a\n")
            code, text = run_quiet(golden.main, [str(root / "ref"), str(root / "leg")])
            self.assertEqual(code, 0)
            self.assertIn("reference cases: MISC 2", text)
            code, _ = run_quiet(golden.main, ["--require-area", "MISC", str(root / "ref"), str(root / "leg")])
            self.assertEqual(code, 0)
            code, text = run_quiet(golden.main, ["--require-area", "SCRIPT", str(root / "ref"), str(root / "leg")])
            self.assertEqual(code, 1)
            self.assertIn("no SCRIPT case in the reference outputs", text)


DEPENDENCIES = """
FetchContent_Declare(hefesto_zlib
  URL https://github.com/madler/zlib/releases/download/v1.3.1/zlib-1.3.1.tar.gz)
FetchContent_Declare(raven
  GIT_REPOSITORY https://github.com/oscar-soirey/Raven.git
  GIT_TAG 4a05d6f11c79e5a6eae77d7fe26f702f5fea4331 # v0.2.2
  GIT_PROGRESS FALSE)
FetchContent_Declare(hefesto_curl
  URL https://github.com/curl/curl/releases/download/curl-8_23_0/curl-8.23.0.tar.xz
  SYSTEM)
"""

TCL_DECLARATION = """
FetchContent_Declare(hefesto_tcl
  URL https://downloads.sourceforge.net/project/tcl/Tcl/8.6.16/tcl8.6.16-src.tar.gz
      https://prdownloads.sourceforge.net/tcl/tcl8.6.16-src.tar.gz
  URL_HASH SHA256=91cb8fa61771c63c262efb553059b7c7ad6757afa5857af6265e4b0bdc2a14a5
  SOURCE_SUBDIR hefesto-sources-only)
"""
TCL_SHA = "91cb8fa61771c63c262efb553059b7c7ad6757afa5857af6265e4b0bdc2a14a5"


class MilestoneReadinessTest(unittest.TestCase):
    QUESTIONS = """# Area

### Q-AREA-1: decided
- Status: approved 2026-11-13
- Resolution: fix. Approved 2026-11-13.

### Q-AREA-2: recommended, not confirmed
- Status: recommended 2026-11-21, pending user confirmation
- Resolution: compat. Pending user confirmation.

### Q-AREA-3: open
- Status: open

### Q-AREA-4: decided, amendment pending
- Status: approved 2026-11-13; amendment recommended 2026-11-21, pending user confirmation
- Resolution: fix. Approved 2026-11-13.
- Proposed resolution: fix, amended.
"""

    def test_a_pending_status_is_not_resolved(self):
        """Regression (PR #81 review): a pending recommendation with a Resolution line passed the gate."""
        with tempfile.TemporaryDirectory() as tmp:
            write(Path(tmp), "AREA.md", self.QUESTIONS)
            with mock.patch.object(readiness, "QUESTIONS", Path(tmp)):
                entries = readiness.load_entries()
        self.assertEqual({qid: resolved for qid, (_, resolved) in entries.items()},
                         {"Q-AREA-1": True, "Q-AREA-2": False, "Q-AREA-3": False, "Q-AREA-4": False})


class ThirdPartyNoticesTest(unittest.TestCase):
    def test_declarations(self):
        self.assertEqual(notices.declarations(DEPENDENCIES), [
            ("hefesto_zlib", "madler/zlib", "v1.3.1"),
            ("raven", "oscar-soirey/Raven", "4a05d6f11c79e5a6eae77d7fe26f702f5fea4331"),
            ("hefesto_curl", "curl/curl", "curl-8_23_0"),  # a release tag without a leading v
        ])

    def test_missing_entry_and_pin(self):
        complete = ("https://github.com/madler/zlib v1.3.1\n"
                    "https://github.com/oscar-soirey/Raven 4a05d6f11c79e5a6eae77d7fe26f702f5fea4331\n"
                    "https://github.com/curl/curl curl-8_23_0\n")
        self.assertEqual(notices.problems(DEPENDENCIES, complete), [])
        stale = "https://github.com/madler/zlib v1.3.0\n"
        found = notices.problems(DEPENDENCIES, stale)
        self.assertEqual(len(found), 5)
        self.assertTrue(any("pin v1.3.1" in f for f in found))
        self.assertTrue(any("oscar-soirey/Raven not listed" in f for f in found))

    def test_archive_outside_github_is_named_by_file_and_hash(self):
        self.assertEqual(notices.declarations(TCL_DECLARATION),
                         [("hefesto_tcl", "tcl8.6.16-src.tar.gz", TCL_SHA)])
        self.assertEqual(notices.problems(TCL_DECLARATION, f"`tcl8.6.16-src.tar.gz`, SHA-256 `{TCL_SHA}`"), [])
        found = notices.problems(TCL_DECLARATION, "Tcl 8.6.15")
        self.assertEqual(len(found), 2)
        self.assertTrue(any("tcl8.6.16-src.tar.gz not listed" in f for f in found))

    def test_third_party_pin_json_is_named_by_file_and_hash(self):
        sha = "ab" * 32
        pin = ('{"name": "ngspice", "archive": {"urls": '
               '["https://downloads.example/ng/47/ngspice-47.tar.gz"], "sha256": "' + sha + '"}}')
        self.assertEqual(notices.pin_declarations([pin]), [("ngspice", "ngspice-47.tar.gz", sha)])
        self.assertEqual(notices.problems("", f"`ngspice-47.tar.gz` SHA-256 `{sha}`", [pin]), [])
        found = notices.problems("", "ngspice 46", [pin])
        self.assertEqual(len(found), 2)
        self.assertTrue(any("ngspice-47.tar.gz not listed" in f for f in found))

    def test_pin_json_problems_name_the_file_and_the_commit(self):
        # Regression: a bad pin.json was reported as a cmake/ problem or raised a traceback,
        # and the pinned commit was not checked.
        sha, commit = "ab" * 32, "c" * 40
        pin = ('{"name": "ngspice", "commit": "' + commit + '", "archive": {"urls": '
               '["https://downloads.example/ng/47/ngspice-47.tar.gz"], "sha256": "' + sha + '"}}')
        listed = f"`ngspice-47.tar.gz` SHA-256 `{sha}`"
        self.assertEqual(notices.problems("", f"{listed} commit `{commit}`", [pin]), [])
        self.assertEqual(notices.problems("", listed, [pin]),
                         [f"ngspice: commit {commit} not listed in THIRD_PARTY_NOTICES.md"])
        found = notices.problems("", listed, ["{ not json"], ["third_party/ngspice/pin.json"])
        self.assertEqual(len(found), 1)
        self.assertTrue(found[0].startswith("third_party/ngspice/pin.json: not a valid pin"), found)
        found = notices.problems("", listed, ['{"name": "ngspice", "archive": {}}'], ["p.json"])
        self.assertEqual(found, ["p.json: ngspice: no archive URL or SHA-256"])
        self.assertFalse(any("cmake/" in f for f in found))
        self.assertEqual(len(notices.problems("", listed, ["[]"])), 1)

    def test_repository_notices_cover_every_cmake_module(self):
        code, output = run_quiet(notices.main, [])
        self.assertEqual(code, 0, output)
        # 9 since cgltf (M10 task 11.2), 10 since libsodium (m13-operations): a module that goes missing fails here.
        self.assertIn("10 dependencies checked, 0 problems", output)


if __name__ == "__main__":
    unittest.main()
