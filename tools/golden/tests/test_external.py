# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""External inputs (goldenlib/external.py) and the M1 authoring helpers.

cap:hefesto-testing-strategy req:Golden compatibility suite
"""
from __future__ import annotations

import os
import shutil
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

import capture
import replay
from goldenlib import external
from goldenlib.case import CaseError, load_case
from goldenlib.refrunners import RunnerError

GOLDEN = Path(__file__).resolve().parents[1]
REPO = GOLDEN.parents[1]
CASE = REPO / "tests" / "golden" / "CORE" / "cases" / "CORE-HASH-01"
sys.path.insert(0, str(GOLDEN / "authoring"))

import casegen  # noqa: E402
import paint_dump  # noqa: E402

EXTERNAL_TOML = '\n[[external]]\nsource = "pdk"\npath = "sky130A/x.tech"\nto = "x.tech"\n'


def case_with(tmp: Path, extra: str) -> Path:
    root = tmp / "CORE" / "cases" / "CORE-HASH-01"
    shutil.copytree(CASE, root)
    shutil.rmtree(root / "expected", ignore_errors=True)
    (root / "case.toml").write_text((root / "case.toml").read_text(encoding="utf-8") + extra, encoding="utf-8")
    return root


class ExternalTest(unittest.TestCase):
    def test_parse_rejects_unknown_source_and_paths(self):
        with self.assertRaises(ValueError):
            external.parse_external({"source": "web", "to": "a"}, 0)
        for bad_to in ("../a", "/abs/a", "", "."):
            with self.assertRaises(ValueError):
                external.parse_external({"source": "pdk", "to": bad_to, "path": "x"}, 0)
        self.assertEqual(external.parse_external({"source": "pdk", "to": "pdk/a/b", "path": "x"}, 0).to, "pdk/a/b")
        with self.assertRaises(ValueError):
            external.parse_external({"source": "pdk", "to": "a", "path": "../x"}, 0)
        self.assertEqual(external.parse_external({"source": "scmos", "to": "s.tech"}, 0).source, "scmos")
        with self.assertRaises(ValueError):
            external.parse_external({"source": "magic-sys", "to": "F.pt3"}, 0)
        with self.assertRaises(ValueError):
            external.parse_external({"source": "magic-sys", "to": "F.pt3", "path": "/etc/F.pt3"}, 0)

    def test_magic_sys_input_staged_under_the_replay_cad_root(self):
        # Regression: replay read fonts only through the caller's $CAD_ROOT, so flabel cases
        # failed wherever it was unset (CI). magic-sys inputs land in <work>/cadroot/magic/sys.
        with tempfile.TemporaryDirectory() as tmp:
            magic = Path(tmp) / "magic"
            (magic / "graphics").mkdir(parents=True)
            (magic / "graphics" / "F.pt3").write_text("font\n", encoding="utf-8")
            work = Path(tmp) / "work"
            (work / "input").mkdir(parents=True)
            with mock.patch.dict(os.environ, {"HEFESTO_MAGIC_SRC": str(magic)}):
                external.stage([external.External("magic-sys", "F.pt3", "graphics/F.pt3")], work / "input")
            staged = external.cad_root(work) / "magic" / "sys" / "F.pt3"
            self.assertEqual(staged.read_text(encoding="utf-8"), "font\n")
            self.assertFalse((work / "input" / "F.pt3").exists())

    def test_magic_tcl_input_staged_under_the_replay_cad_root_tcl(self):
        # The auxiliary scripts a case sources from $CAD_ROOT/magic/tcl (SCRIPT-AUX-01, -04).
        with tempfile.TemporaryDirectory() as tmp:
            magic = Path(tmp) / "magic"
            (magic / "tcltk").mkdir(parents=True)
            (magic / "tcltk" / "s.tcl").write_text("puts hi\n", encoding="utf-8")
            work = Path(tmp) / "work"
            (work / "input").mkdir(parents=True)
            with mock.patch.dict(os.environ, {"HEFESTO_MAGIC_SRC": str(magic)}):
                ext = external.parse_external({"source": "magic-tcl", "to": "s.tcl", "path": "tcltk/s.tcl"}, 0)
                external.stage([ext], work / "input")
            staged = external.cad_root(work) / "magic" / "tcl" / "s.tcl"
            self.assertEqual(staged.read_text(encoding="utf-8"), "puts hi\n")
            self.assertFalse((work / "input" / "s.tcl").exists())

    def test_magic_doc_input_staged_into_input(self):
        """m12-plowing task 2.1: <magic>/doc/<path> of the pinned checkout, copied into input/."""
        with tempfile.TemporaryDirectory() as tmp:
            magic = Path(tmp) / "magic"
            (magic / "doc" / "tutcells").mkdir(parents=True)
            (magic / "doc" / "tutcells" / "tut3d.mag").write_text("magic\ntech scmos\n", encoding="utf-8")
            work = Path(tmp) / "work"
            (work / "input").mkdir(parents=True)
            with mock.patch.dict(os.environ, {"HEFESTO_MAGIC_SRC": str(magic)}):
                ext = external.parse_external({"source": "magic-doc", "to": "tut3d.mag",
                                               "path": "tutcells/tut3d.mag"}, 0)
                external.stage([ext], work / "input")
                missing = external.parse_external({"source": "magic-doc", "to": "x.mag", "path": "tutcells/x.mag"}, 1)
                with self.assertRaises(external.ExternalUnavailable):
                    external.resolve(missing)
            self.assertEqual((work / "input" / "tut3d.mag").read_text(encoding="utf-8"), "magic\ntech scmos\n")
            self.assertFalse(external.cad_root(work).exists())
            for bad in ({"source": "magic-doc", "to": "x.mag"}, {"source": "magic-doc", "to": "x", "path": "../x"},
                        {"source": "magic-doc", "to": "x", "path": "a", "set": "ihp"}):
                with self.assertRaises(ValueError):
                    external.parse_external(bad, 0)

    def test_replay_sets_its_own_cad_root(self):
        with tempfile.TemporaryDirectory() as tmp, mock.patch.dict(os.environ, {"CAD_ROOT": "/dev/elsewhere"}):
            case = load_case(case_with(Path(tmp), ""))
            work = Path(tmp) / "work"
            work.mkdir()
            with mock.patch.object(replay.subprocess, "run") as run:
                run.return_value = mock.Mock(stdout=b"", stderr=b"", returncode=0)
                replay.execute(Path("/bin/true"), case, work)
            self.assertEqual(run.call_args.kwargs["env"]["CAD_ROOT"], str(external.cad_root(work)))

    def test_case_loads_external_entries(self):
        with tempfile.TemporaryDirectory() as tmp:
            case = load_case(case_with(Path(tmp), EXTERNAL_TOML))
            self.assertEqual(case.externals, (external.External("pdk", "x.tech", "sky130A/x.tech"),))
            with self.assertRaises(CaseError):
                load_case(case_with(Path(tmp) / "b", '\n[[external]]\nsource = "pdk"\nto = "x"\n'))

    def test_pdk_input_staged_from_pinned_version(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp) / "pdks"
            src = root / "ciel" / "sky130" / "versions" / external.pdk_version() / "sky130A" / "x.tech"
            src.parent.mkdir(parents=True)
            src.write_text("tech\n", encoding="utf-8")
            dest = Path(tmp) / "input"
            dest.mkdir()
            with mock.patch.dict(os.environ, {"HEFESTO_PDK_ROOT": str(root)}):
                external.stage([external.External("pdk", "x.tech", "sky130A/x.tech")], dest)
            self.assertEqual((dest / "x.tech").read_text(encoding="utf-8"), "tech\n")

    def test_gds_set_resolves_under_its_own_pdk_root(self):
        # Regression: pdk_set_root() ignored the set's pdk_dir, so the M5 GDS sets (installed under
        # <pdk-root>/gds, m5-mask-gds-cif D19) resolved to the M4 tech set's directory.
        with tempfile.TemporaryDirectory() as tmp, mock.patch.dict(os.environ, {"HEFESTO_PDK_ROOT": tmp}):
            tech = external.pdk_set_root("sky130")
            for name in ("sky130-gds", "sky130-gds-sc"):
                with self.subTest(name=name):
                    self.assertIn(name, external.PDK_SETS)
                    gds = external.pdk_set_root(name)
                    self.assertEqual(gds.relative_to(Path(tmp)).parts[0], "gds")
                    self.assertEqual(gds.relative_to(Path(tmp) / "gds"), tech.relative_to(Path(tmp)))

    def test_lef_set_resolves_under_its_own_pdk_root(self):
        # The M6 LEF sets (m6-lef-def-oasis task 1.4) are installed under <pdk-root>/lef.
        with tempfile.TemporaryDirectory() as tmp, mock.patch.dict(os.environ, {"HEFESTO_PDK_ROOT": tmp}):
            for name, tech_set in (("sky130-lef", "sky130"), ("gf180mcu-lef", "gf180mcu"), ("ihp-lef", "ihp")):
                with self.subTest(name=name):
                    self.assertIn(name, external.PDK_SETS)
                    lef = external.pdk_set_root(name)
                    self.assertEqual(lef.relative_to(Path(tmp)).parts[0], "lef")
                    tech = external.pdk_set_root(tech_set)
                    self.assertEqual(lef.relative_to(Path(tmp) / "lef"), tech.relative_to(Path(tmp)))

    def test_missing_input_is_a_capture_error_and_a_replay_skip(self):
        with tempfile.TemporaryDirectory() as tmp, mock.patch.dict(os.environ, {"HEFESTO_PDK_ROOT": tmp}):
            case = load_case(case_with(Path(tmp), EXTERNAL_TOML))
            with self.assertRaises(RunnerError):
                capture.run_reference(case, runner=None)
            (case.expected_dir).mkdir()
            (case.expected_dir / "provenance.json").write_text('{"reference_captured": true}', encoding="utf-8")
            report = replay.replay_case(Path("/nonexistent/hefesto-cli"), case, None)
            self.assertEqual(report.status, "skip")
            self.assertIn("external input unavailable", report.detail)


class ScmosGenerationTest(unittest.TestCase):
    """Regression: on a cold .cache/golden every scmos case of a parallel ctest run generated
    scmos.tech in place, and a concurrent case copied the half-written file (CI: CELL-PR-01's
    tech load stopped at "section plot:", CELL-PR-03 read its cells with no technology)."""

    TECH = "tech\n" + "x" * 4096 + "\nend\n"

    def test_generation_never_exposes_a_partial_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            repo = Path(tmp)
            (repo / "build" / "ref" / "magic" / "scmos").mkdir(parents=True)
            (repo / "build" / "ref" / "magic" / "scmos" / "scmos.tech.in").write_text("in", encoding="utf-8")
            target = repo / ".cache" / "golden" / "scmos.tech"
            outs = []

            def generate(argv, **_kwargs):  # generate_scmos.cmake: truncate, then write in pieces
                out = Path(next(arg for arg in argv if arg.startswith("-DOUT="))[len("-DOUT="):])
                outs.append(out)
                (out / "scmos.tech").write_text(self.TECH[:100], encoding="utf-8")
                if target.exists():  # what a concurrent case would copy now
                    self.assertEqual(target.read_text(encoding="utf-8"), self.TECH, "a partial scmos.tech is visible")
                (out / "scmos.tech").write_text(self.TECH, encoding="utf-8")
                return mock.Mock(returncode=0)

            with mock.patch.object(external, "REPO", repo), mock.patch.object(external.subprocess, "run", generate):
                staged = repo / "input"
                staged.mkdir()
                external.stage([external.External("scmos", "scmos.tech")], staged)
                external._generate_scmos(target)  # a second, concurrent generator of the same cache
            self.assertEqual(len(outs), 2)
            self.assertNotEqual(outs[0], outs[1])
            self.assertNotIn(target.parent, outs)
            self.assertEqual((staged / "scmos.tech").read_text(encoding="utf-8"), self.TECH)
            self.assertEqual(target.read_text(encoding="utf-8"), self.TECH)
            self.assertEqual(sorted(target.parent.iterdir()), [target])  # scratch directories removed


class ContainerRunnerTest(unittest.TestCase):
    def test_tool_runs_as_the_owner_of_the_work_directory(self):
        # Regression: as root, Magic reported every input cell "is not writeable" (owner is
        # the CI user, mode 0644), so captured consoles carried a warning replay never prints.
        from goldenlib.refrunners import ContainerRunner
        with tempfile.TemporaryDirectory() as tmp:
            argv = ContainerRunner("img").argv(load_case(case_with(Path(tmp), "")), Path("/w"))
        self.assertIn(f"{os.getuid()}:{os.getgid()}", argv[argv.index("--user") + 1])
        self.assertLess(argv.index("--user"), argv.index("img"))


class AuthoringTest(unittest.TestCase):
    def test_tcl_line_prints_one_result_and_never_aborts(self):
        self.assertEqual(casegen.tcl_line("paint m1", True), "catch {paint m1} result; puts $result")
        self.assertEqual(casegen.tcl_line("paint m1", False), "catch {paint m1}")

    def test_case_toml_masks_mag_timestamps_and_validates(self):
        spec = casegen.Spec("CORE-X-1", "c", ["r"], "d", ["box 0 0 1 1"], outputs=["a.mag", "s.tcl"], streams=False)
        with tempfile.TemporaryDirectory() as tmp:
            root = casegen.write(spec, Path(tmp))
            case = load_case(root)
            # m3-drc design D17: the mag-checkpaint mask is retired (casegen.CHECKPAINT_MASK_RETIRED).
            self.assertEqual([o.masks for o in case.outputs], [("mag-timestamp",), ()])
            self.assertEqual((root / "input" / "commands.tcl").read_text().splitlines()[-1], "quit -noprompt")

    def test_case_toml_streams_mask_magic_tech_sections(self):
        spec = casegen.Spec("CORE-X-2", "c", ["r"], "d", ["box 0 0 1 1"], outputs=["a.mag"],
                            output_masks={"a.mag": []}, stream_masks=["magic-tech-sections"])
        with tempfile.TemporaryDirectory() as tmp:
            case = load_case(casegen.write(spec, Path(tmp)))
            self.assertEqual([o.masks for o in case.outputs],
                             [("magic-stamp-note", "magic-tech-sections"), ("magic-stamp-note", "magic-tech-sections"),
                              ()])

    def test_checkpaint_kept_when_an_input_has_a_checkpaint_section(self):
        # Regression: the blanket mag-checkpaint mask hid the section CELL-RD-10 checks is persisted.
        spec = casegen.Spec("CORE-X-3", "c", ["r"], "d", ["load a", "save b"], outputs=["b.mag"],
                            files={"a.mag": "magic\n<< checkpaint >>\nrect 0 0 1 1\n<< end >>\n"}, streams=False)
        with tempfile.TemporaryDirectory() as tmp:
            case = load_case(casegen.write(spec, Path(tmp)))
            self.assertEqual([o.masks for o in case.outputs], [("mag-timestamp",)])
        rd10 = load_case(REPO / "tests" / "golden" / "CELL" / "cases" / "CELL-RD-10")
        self.assertTrue(all("mag-checkpaint" not in o.masks for o in rd10.outputs))

    def test_named_default_fonts_become_magic_sys_inputs(self):
        spec = casegen.Spec("CORE-X-4", "c", ["r"], "d", ["load a"], files={"a.mag": "flabel m1 0 0 0 0 0 FreeSans 8"},
                            fonts=["FreeMono"])
        self.assertEqual([e["to"] for e in casegen.font_externals(spec)], ["FreeSans.pt3", "FreeMono.pt3"])
        wr10 = load_case(REPO / "tests" / "golden" / "CELL" / "cases" / "CELL-WR-10")
        self.assertIn(external.External("magic-sys", "FreeSans.pt3", "graphics/FreeSans.pt3"), wr10.externals)

    def test_dump_pairs_follow_shared_planes(self):
        text = ("tech\nt\nend\ntypes\n a poly,p\n m1 metal1\n -w pwell\n a pc\nend\n"
                "contact\n pc poly metal1\nend\n")
        types = paint_dump.tech_types(text)
        self.assertEqual([t.name for t in types], ["poly", "metal1", "pwell", "pc"])
        self.assertEqual(types[3].planes, {"a", "m1"})
        selected = paint_dump.pairs(types, all_pairs=False)
        self.assertNotIn((0, 1), selected)   # poly and metal1 share no plane
        self.assertIn((1, 3), selected)      # metal1 and the contact do
        cmds = paint_dump.dump_cmds(["poly", "pc"], [(0, 1)], "erase", "d")
        self.assertEqual(cmds, ["load d", "box 3 0 4 1", "paint poly", "erase pc", "save d"])


if __name__ == "__main__":
    unittest.main()
