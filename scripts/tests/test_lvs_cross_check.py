# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""scripts/lvs_cross_check.py and build_ohmic.py (capability lvs-cross-check; openspec/changes/ohmic-engines group 2)."""

import importlib.util
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]


def load(name):
    spec = importlib.util.spec_from_file_location(name, REPO / "scripts" / f"{name}.py")
    module = importlib.util.module_from_spec(spec)
    sys.modules[name] = module  # dataclasses look their module up
    spec.loader.exec_module(module)
    return module


x = load("lvs_cross_check")
build_ohmic = load("build_ohmic")

CLEAN = "Final result: Circuits match uniquely.\n.\n"
INVERTER = """* inverter
.subckt inv A Y VDD VSS
X0 Y A VDD VDD pfet ad=0.6 w=1 l=0.15
X1 Y A VSS VSS nfet ad=0.39 w=0.65u l=0.15
.ends
"""


class Verdicts(unittest.TestCase):
    def test_hefesto(self):
        self.assertEqual(x.hefesto_verdict(0, CLEAN), x.MATCH)
        self.assertEqual(x.hefesto_verdict(1, "Final result: Netlists do not match.\n"), x.MISMATCH)
        self.assertEqual(x.hefesto_verdict(1, CLEAN + "Property errors were found.\n"), x.MISMATCH)
        # A match with port errors: the report says "match", the exit code says "not clean".
        self.assertEqual(x.hefesto_verdict(1, CLEAN), x.MISMATCH)

    def test_hefesto_without_a_verdict(self):
        for code, report in ((2, CLEAN), (None, CLEAN), (0, ""), (1, ""), (-11, CLEAN),
                             (0, "Final result: Netlists do not match.\n"),
                             (0, CLEAN + "Property errors were found.\n")):
            self.assertEqual(x.hefesto_verdict(code, report), x.NO_VERDICT, (code, report))

    def test_only_the_last_final_result_counts(self):
        self.assertEqual(x.hefesto_verdict(1, CLEAN + "Final result: Netlists do not match.\n"), x.MISMATCH)

    def test_ohmic(self):
        self.assertEqual(x.ohmic_verdict(0, '{"status":"match"}'), x.MATCH)
        self.assertEqual(x.ohmic_verdict(3, '{"status":"mismatch"}'), x.MISMATCH)

    def test_ohmic_without_a_verdict(self):
        for code, output in ((2, ""), (None, ""), (0, '{"status":"mismatch"}'), (3, '{"status":"match"}'),
                             (3, '{"status":"undecided"}'), (0, "[]"), (-6, '{"status":"match"}')):
            self.assertEqual(x.ohmic_verdict(code, output), x.NO_VERDICT, (code, output))

    def test_two_missing_verdicts_are_no_agreement(self):
        self.assertFalse(result("a", x.NO_VERDICT, x.NO_VERDICT).agrees)


class Cases(unittest.TestCase):
    def case(self, command, files=(), before=""):
        folder = Path(self.enterContext(tempfile.TemporaryDirectory())) / "NG-X-01"
        (folder / "input").mkdir(parents=True)
        for name, text in {"a.spice": "* a\n", "b.spice": "* b\n", **dict(files)}.items():
            (folder / "input" / name).write_text(text)
        (folder / "input" / "run.tcl").write_text(f"{before}set code [catch {{{command}}} result]\n")
        return x.golden_comparison(folder)

    LVS = "lvs {input/a.spice top} {input/b.spice top} "

    def test_plain_call(self):
        for tail in ("{} comp.out", "{} comp.out -json", "nosetup comp.out -list"):
            found = self.case(self.LVS + tail)
            self.assertIsInstance(found, x.Comparison, tail)
            self.assertEqual(found.layout, x.Side("input/a.spice", "top"))

    def test_comments_alone_in_a_setup_file_change_nothing(self):
        found = self.case(self.LVS + "input/s.tcl comp.out", {"s.tcl": "# nothing\n\n"})
        self.assertEqual(found.setup, "{input/s.tcl}")

    def test_a_setup_statement_is_never_skipped(self):
        found = self.case(self.LVS + "input/s.tcl comp.out", {"s.tcl": "# pins\npermute blk 1 2\n"})
        self.assertIn("permute blk 1 2", found)

    def test_not_comparable(self):
        self.assertIn("-blackbox", self.case(self.LVS + "{} comp.out -blackbox"))
        self.assertIn("does not exist", self.case(self.LVS + "input/none.tcl comp.out"))
        self.assertIn("readnet", self.case(self.LVS + "{} comp.out", before="set code [catch {readnet input/a.spice} result]\n"))
        self.assertIn("a.v", self.case("lvs {input/a.v top} {input/b.spice top} {} comp.out", {"a.v": ""}))

    def test_every_case_of_the_repository_has_a_place(self):
        comparable, excluded = x.golden_comparisons(x.CASES)
        cases = [p for p in x.CASES.iterdir() if (p / "input" / "run.tcl").is_file()]
        self.assertEqual(len(comparable) + len(excluded), len(cases))
        self.assertTrue(all(excluded.values()))


class Faults(unittest.TestCase):
    def devices(self, fault):
        return [line for line in x.plant(INVERTER, fault).splitlines() if line.startswith("X")]

    def test_each_fault(self):
        self.assertTrue(self.devices("open")[0].startswith("X0 Y_open A VDD VDD pfet"))
        self.assertEqual([d.split()[1:3] for d in self.devices("short")], [["Y", "Y"], ["Y", "Y"]])
        self.assertEqual([d.split()[1:3] for d in self.devices("pins")], [["A", "Y"], ["A", "Y"]])
        self.assertEqual(self.devices("size")[0], "X0 Y A VDD VDD pfet ad=0.6 w=2 l=0.15")
        self.assertEqual(len(self.devices("missing")), 1)

    def test_the_unit_of_a_width_stays(self):
        self.assertIn("w=1.3u", x.plant(INVERTER.replace("X0 Y A VDD VDD pfet ad=0.6 w=1 l=0.15\n", "X0 Y A VDD VDD pfet w=0.65u\n"), "size"))

    def test_the_ports_stay(self):
        for fault in x.FAULTS:
            self.assertIn(".subckt inv A Y VDD VSS", x.plant(INVERTER, fault))

    def test_a_fault_that_cannot_be_planted_is_an_error(self):
        with self.assertRaises(ValueError):
            x.plant(INVERTER.replace(" w=1", ""), "size")
        with self.assertRaises(ValueError):
            x.plant(".subckt r a b\nX0 a b r\n.ends\n", "open")


def result(name, hefesto, ohmic, group="golden"):
    side = x.Side("a.spice", "top")
    return x.Result(x.Comparison(name, group, side, side), hefesto, ohmic)


def entry(hefesto, ohmic):
    return {"hefesto": hefesto, "ohmic": ohmic, "right": "open", "reason": "r"}


class Review(unittest.TestCase):
    def test_agreement_and_a_reviewed_difference_pass(self):
        rows = [result("a", x.MATCH, x.MATCH), result("b", x.MATCH, x.MISMATCH),
                result("c", x.MISMATCH, x.MISMATCH, "fault")]
        self.assertEqual(x.problems(rows, 3, {"b": entry(x.MATCH, x.MISMATCH)}), [])

    def one(self, rows, entries, recorded=0):
        found = x.problems(rows, recorded, entries)
        self.assertEqual(len(found), 1, found)
        return found[0]

    def test_new_difference(self):
        self.assertIn("without an entry", self.one([result("a", x.MISMATCH, x.MATCH)], {}))
        self.assertIn("without an entry", self.one([result("a", x.MATCH, x.NO_VERDICT)], {}))

    def test_changed_difference(self):
        self.assertIn("answers changed", self.one([result("a", x.MISMATCH, x.MATCH)], {"a": entry(x.MATCH, x.MISMATCH)}))

    def test_stale_entry(self):
        self.assertIn("remove its entry", self.one([result("a", x.MATCH, x.MATCH)], {"a": entry(x.MATCH, x.MISMATCH)}))
        self.assertIn("entry without a comparison", self.one([], {"a": entry(x.MATCH, x.MISMATCH)}))

    def test_a_missed_fault_has_no_excuse(self):
        rows = [result("f", x.MATCH, x.MISMATCH, "fault")]
        self.assertIn("planted fault", self.one(rows, {"f": entry(x.MATCH, x.MISMATCH)}))
        self.assertIn("planted fault", self.one([result("f", x.MATCH, x.MATCH, "fault")], {}))

    def test_lost_comparisons(self):
        self.assertIn("only 1 comparisons ran, 2 are recorded", self.one([result("a", x.MATCH, x.MATCH)], {}, 2))

    def test_the_reviewed_list_of_the_repository(self):
        recorded, entries = x.load_reviewed(x.REVIEWED)
        comparable, _ = x.golden_comparisons(x.CASES)
        names = {c.name for c in comparable}
        self.assertEqual(recorded, len(comparable) + len(x.PDKS) * (1 + len(x.FAULTS)))
        self.assertLessEqual(set(entries), names)

    def test_an_entry_needs_a_reason(self):
        path = Path(self.enterContext(tempfile.TemporaryDirectory())) / "r.toml"
        path.write_text('comparisons = 1\n[difference.a]\nhefesto = "match"\nohmic = "mismatch"\nright = "open"\nreason = " "\n')
        with self.assertRaises(ValueError):
            x.load_reviewed(path)


class WholeRun(unittest.TestCase):
    """The command with two small stand-ins for the programs."""

    def setUp(self):
        self.dir = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.program("hefesto", "open('cross_check.out', 'w').write('Final result: Circuits match uniquely.\\n')")
        self.program("ohmic", "print(json.dumps({'status': 'match' if open(sys.argv[2]).readline() == '* title\\n' else 'mismatch'}))")
        case = self.dir / "cases" / "NG-X-01" / "input"
        case.mkdir(parents=True)
        for name in ("a.spice", "b.spice"):
            (case / name).write_text("* x\n")
        (case / "run.tcl").write_text("set code [catch {lvs {input/a.spice top} {input/b.spice top} {} comp.out} result]\n")

    def program(self, name, body):
        path = self.dir / name
        path.write_text(f"#!{sys.executable}\nimport json, sys\n{body}\n")
        path.chmod(0o755)

    def run_check(self, recorded):
        (self.dir / "r.toml").write_text(f"comparisons = {recorded}\n")
        return subprocess.run([sys.executable, str(REPO / "scripts" / "lvs_cross_check.py"), "run", "--cli", str(self.dir / "hefesto"),
                               "--ohmic", str(self.dir / "ohmic"), "--cells", str(self.dir / "none"), "--cases", str(self.dir / "cases"),
                               "--reviewed", str(self.dir / "r.toml"), "--out", str(self.dir / f"out{recorded}")],
                              capture_output=True, text=True, check=False)

    def test_agreement(self):
        done = self.run_check(1)
        self.assertEqual(done.returncode, 0, done.stdout + done.stderr)
        results = json.loads((self.dir / "out1" / "results.json").read_text())["results"]
        self.assertEqual(results, [{"name": "NG-X-01", "group": "golden", "hefesto": "match", "ohmic": "match"}])
        self.assertEqual((self.dir / "cases/NG-X-01/input/a.spice").read_text(), "* x\n")  # the input itself is unchanged

    def test_missing_cells_fail(self):
        self.assertEqual(self.run_check(7).returncode, 1)


class OhmicPin(unittest.TestCase):
    """build_ohmic.py refuses a source that is not the pinned one."""

    def setUp(self):
        self.source = Path(self.enterContext(tempfile.TemporaryDirectory()))
        (self.source / "Cargo.lock").write_text("lock\n")
        (self.source / "a.rs").write_text("fn a() {}\n")
        for args in (["init", "-q"], ["config", "maintenance.auto", "false"], ["add", "-A"],
                     ["-c", "user.name=t", "-c", "user.email=t@example.invalid", "commit", "-q", "-m", "x"]):
            subprocess.run(["git", *args], cwd=self.source, check=True)
        head = subprocess.run(["git", "rev-parse", "HEAD"], cwd=self.source, check=True, capture_output=True, text=True).stdout.strip()
        self.pin = {"commit": head, "cargo_lock_sha256": build_ohmic.hashlib.sha256(b"lock\n").hexdigest()}

    def refuse(self, text):
        with self.assertRaisesRegex(build_ohmic.BuildError, text):
            build_ohmic.check_source(self.pin, self.source)

    def test_the_pinned_source(self):
        build_ohmic.check_source(self.pin, self.source)

    def test_a_changed_file(self):
        (self.source / "a.rs").write_text("fn b() {}\n")
        self.refuse("differs from its commit")

    def test_another_commit_or_lock_file(self):
        self.pin["cargo_lock_sha256"] = "0" * 64
        self.refuse("Cargo.lock")
        self.pin["commit"] = "0" * 40
        self.refuse("the pin names")

    def test_offline_without_a_source(self):
        with self.assertRaisesRegex(build_ohmic.BuildError, "offline"):
            build_ohmic.fetch_source(self.pin, self.source / "none", offline=True)


if __name__ == "__main__":
    unittest.main()
