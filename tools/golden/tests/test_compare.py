# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Comparator tests.

cap:hefesto-output-determinism req:Canonical comparison against Magic
"""
from __future__ import annotations

import struct
import tomllib
import unittest
from pathlib import Path

from compare import compare_bytes
from compare.ext_cap import canonicalize
from compare.magic_console import canonicalize as magic_console
from compare.masks import apply_masks, get_mask, mask_gds_dates


def gds_record(rtype: int, dtype: int, payload: bytes) -> bytes:
    return struct.pack(">HBB", 4 + len(payload), rtype, dtype) + payload


def gds_library(date: tuple[int, ...]) -> bytes:
    dates = struct.pack(">12h", *(date * 2))
    return b"".join([
        gds_record(0x00, 0x02, struct.pack(">h", 600)),        # HEADER
        gds_record(0x01, 0x02, dates),                         # BGNLIB
        gds_record(0x02, 0x06, b"LIB\0"),                      # LIBNAME
        gds_record(0x05, 0x02, dates),                         # BGNSTR
        gds_record(0x06, 0x06, b"TOP\0"),                      # STRNAME
        gds_record(0x07, 0x00, b""),                           # ENDSTR
        gds_record(0x04, 0x00, b""),                           # ENDLIB
        bytes(16),                                             # block padding
    ])


class ExtCapTest(unittest.TestCase):
    def test_spec_scenario_equivalent_ext_despite_order(self):
        magic = b'cap "a" "b" 3\ncap "c" "a" 2\n'
        hefesto = b'cap "a" "b" 3\ncap "a" "c" 2\n'
        self.assertTrue(compare_bytes(magic, hefesto, "ext-cap").equal)

    def test_bytes_comparator_rejects_reordered_caps(self):
        magic = b'cap "a" "b" 3\ncap "c" "a" 2\n'
        hefesto = b'cap "a" "b" 3\ncap "a" "c" 2\n'
        self.assertFalse(compare_bytes(magic, hefesto, "bytes").equal)

    def test_smaller_terminal_first_and_sorted(self):
        data = b'tech x\ncap "z" "m" 1\nnode "q" 0\ncap "b" "a" 5\n'
        self.assertEqual(canonicalize(data), b'tech x\ncap "a" "b" 5\nnode "q" 0\ncap "m" "z" 1\n')

    def test_values_are_compared(self):
        self.assertFalse(compare_bytes(b'cap "a" "b" 3\n', b'cap "b" "a" 4\n', "ext-cap").equal)

    def test_spec_scenario_merge_lines_compared_byte_for_byte(self):
        magic = b'merge "x/a" "y/b" -1\nmerge "x/c" "y/d" -1\ncap "a" "b" 1\n'
        swapped = b'merge "x/c" "y/d" -1\nmerge "x/a" "y/b" -1\ncap "a" "b" 1\n'
        self.assertTrue(compare_bytes(magic, magic, "ext-cap").equal)
        result = compare_bytes(magic, swapped, "ext-cap")
        self.assertFalse(result.equal)
        self.assertIn("line 1", result.detail)

    def test_cap_moved_to_other_slot_still_fails_on_other_lines(self):
        magic = b'cap "a" "b" 1\nnode "n" 0\n'
        hefesto = b'node "n" 0\ncap "a" "b" 1\n'
        self.assertFalse(compare_bytes(magic, hefesto, "ext-cap").equal)

    def test_malformed_cap_line_left_untouched(self):
        data = b'cap "b" "a"\n'
        self.assertEqual(canonicalize(data), data)


class MaskTest(unittest.TestCase):
    def test_gds_dates_masked_only_in_date_records(self):
        old, new = gds_library((2020, 1, 2, 3, 4, 5)), gds_library((2026, 11, 7, 8, 9, 10))
        self.assertNotEqual(old, new)
        self.assertEqual(mask_gds_dates(old), mask_gds_dates(new))
        self.assertEqual(len(mask_gds_dates(old)), len(old))
        self.assertTrue(compare_bytes(old, new, "bytes", ["gds-dates"]).equal)
        self.assertFalse(compare_bytes(old, new, "bytes").equal)

    def test_gds_mask_keeps_geometry_differences(self):
        a = gds_library((2020, 1, 2, 3, 4, 5)).replace(b"TOP\0", b"TOQ\0")
        b = gds_library((2026, 1, 2, 3, 4, 5))
        self.assertFalse(compare_bytes(a, b, "bytes", ["gds-dates"]).equal)

    def test_timestamp_line(self):
        a = b"magic\ntech min\ntimestamp 1700000000\n<< m1 >>\n"
        b = b"magic\ntech min\ntimestamp 1762500000\n<< m1 >>\n"
        self.assertTrue(compare_bytes(a, b, "bytes", ["mag-timestamp"]).equal)
        self.assertEqual(apply_masks(b"xtimestamp 5\n", ["ext-timestamp"]), b"xtimestamp 5\n")

    def test_ext_devres_uninit_width(self):
        # Two Magic captures of sky130_fd_sc_hd__probec_p_8 (Q-EXTRACT-36 (h)): the uninitialised width differs.
        line = b'device devres sky130_fd_pr__res_generic_m5 872 -91 873 -90 240 %s "m5_872_n91#" 0 0 "VGND" 140\n'
        a, b = line % b"-1123705434", line % b"-1406616154"
        self.assertFalse(compare_bytes(a, b, "ext-cap", ["ext-timestamp"]).equal)
        self.assertTrue(compare_bytes(a, b, "ext-cap", ["ext-timestamp", "ext-devres-uninit-width"]).equal)
        # Hefesto's 0 and an ordinary width stay compared.
        self.assertFalse(compare_bytes(a, line % b"0", "ext-cap", ["ext-devres-uninit-width"]).equal)
        self.assertEqual(apply_masks(line % b"12", ["ext-devres-uninit-width"]), line % b"12")
        self.assertEqual(apply_masks(line % b"999999", ["ext-devres-uninit-width"]), line % b"999999")
        # Regression (review of PR #141): a short negative or a 7-digit garbage width is masked too.
        for garbage in (b"-5", b"-1", b"1234567", b"2147483647"):
            self.assertTrue(compare_bytes(a, line % garbage, "ext-cap", ["ext-devres-uninit-width"]).equal, garbage)

    def test_probec_zero_width_warnings(self):
        # Q-EXTRACT-36 (h): Hefesto's two probec_p_8 warnings and the total they raise are masked, nothing else.
        magic_out = b"Processing sky130_fd_sc_hd__probec_p_8\nsky130_fd_sc_hd__decap_3: 2 warnings\n"
        hefesto_out = (b"Processing sky130_fd_sc_hd__probec_p_8\nsky130_fd_sc_hd__probec_p_8: 2 warnings\n"
                       b"sky130_fd_sc_hd__decap_3: 2 warnings\n")
        masks = ["probec-zero-width-warnings"]
        self.assertFalse(compare_bytes(magic_out, hefesto_out, "magic-console", []).equal)
        self.assertTrue(compare_bytes(magic_out, hefesto_out, "magic-console", masks).equal)
        self.assertTrue(compare_bytes(b"Total of 31 warnings.\n", b"Total of 33 warnings.\n", "magic-console", masks).equal)
        # Another cell's count or another total stays compared.
        other = hefesto_out.replace(b"decap_3: 2", b"decap_3: 3")
        self.assertFalse(compare_bytes(magic_out, other, "magic-console", masks).equal)
        self.assertFalse(compare_bytes(b"Total of 31 warnings.\n", b"Total of 35 warnings.\n", "magic-console", masks).equal)
        self.assertEqual(apply_masks(b"sky130_fd_sc_hd__probec_p_8: 3 warnings\n", masks),
                         b"sky130_fd_sc_hd__probec_p_8: 3 warnings\n")

    def test_ngspice_progress_keeps_the_text_after_the_carriage_return(self):
        # Regression (verify run 47812300397, SCHEM-SIM-10): a progress fragment lands before a different
        # stderr Note from run to run; the old mask ran to the end of the line and hid that Note.
        note = b"Note: v1: dc value used for op instead of transient time=0 value.\n"
        tdiff = b"tdiff = 4.31388e-08\n"
        first = b"Solver\n Reference value :  0.00000e+00\r" + note + b"\nRows : 1\n" + note + note + tdiff
        second = b"Solver\n" + note + b"\nRows : 1\n Reference value :  1.20000e-08\r" + note + note + tdiff
        none = b"Solver\n" + note + b"Rows : 1\n" + note + note + tdiff
        masked = apply_masks(first, ["ngspice-progress"])
        self.assertEqual(masked, b"Solver\n" + note + b"Rows : 1\n" + note + note + tdiff)
        self.assertEqual(apply_masks(second, ["ngspice-progress"]), masked)
        self.assertEqual(apply_masks(none, ["ngspice-progress"]), masked)
        # A Note fewer still differs.
        self.assertFalse(compare_bytes(first, b"Solver\nRows : 1\n" + note + note + tdiff, "bytes",
                                       ["ngspice-progress"]).equal)
        # A progress fragment the console ends with a newline leaves no blank line either.
        self.assertEqual(apply_masks(b"a\n Reference value :  1e-9\n\nb\n", ["ngspice-progress"]), b"a\nb\n")

    def test_regex_mask(self):
        a, b = b"* Created 2020-01-01\nR1 a b 1k\n", b"* Created 2026-11-07\nR1 a b 1k\n"
        self.assertTrue(compare_bytes(a, b, "bytes", [r"regex:\d{4}-\d{2}-\d{2}"]).equal)

    def test_magic_tech_sections_removes_only_listed_messages(self):
        magic = (b"Contact size value ignored (using GDS generation rules).\n"
                 b"\n"
                 b"Warning: Extraction Style default\n"
                 b"  Missing planeorder for plane(s):\n"
                 b"    well, active, metal1, metal2,\n"
                 b"  Magic will use the default planeorder for this style:\n"
                 b"    well=0, active=1, metal1=2, metal2=3,\n"
                 b"The following types are not handled by extraction and will be treated as "
                 b"non-electrical types:\n"
                 b"    nwell ntransistor pwell \n"
                 b"Cell a couldn't be read\n"
                 b"No such file or directory\n")
        hefesto = b"Cell a couldn't be read\nNo such file or directory\n"
        self.assertEqual(apply_masks(magic, ["magic-tech-sections"]), hefesto)
        self.assertTrue(compare_bytes(magic, hefesto, "bytes", ["magic-tech-sections"]).equal)

    def test_magic_tech_sections_keeps_the_cifinput_line(self):
        # M5 prints the cifinput section's line at tech load (tasks.md 13.5),
        # so a missing or different line is a difference.
        line = b"Input style lambda=1.0(gen): scaleFactor=100, multiplier=1\n"
        self.assertEqual(apply_masks(line, ["magic-tech-sections"]), line)
        self.assertFalse(compare_bytes(line + b"x\n", b"x\n", "bytes", ["magic-tech-sections"]).equal)

    def test_magic_tech_sections_keeps_other_differences(self):
        # Lines that only resemble the masked messages stay, so a real
        # difference in the M1 sections is still reported.
        a = b"Input style lambda: scaleFactor=100\nWarning: snap setting\n  Missing planeorder\n"
        self.assertEqual(apply_masks(a, ["magic-tech-sections"]), a)
        self.assertFalse(compare_bytes(a + b"x\n", a, "bytes", ["magic-tech-sections"]).equal)

    def test_magic_stamp_note(self):
        # Whether Magic prints the note depends on the save landing in the
        # same second as the previous stamp (CMDEDIT-MISC-01 flaked on it).
        magic = b"Writing 'b'\nMagic error: writing out-of-date timestamp for b.\nWriting 'c'\n"
        hefesto = b"Writing 'b'\nWriting 'c'\n"
        self.assertFalse(compare_bytes(magic, hefesto, "bytes", []).equal)
        self.assertTrue(compare_bytes(magic, hefesto, "bytes", ["magic-stamp-note"]).equal)
        # Other "Magic error:" lines stay.
        other = b"Magic error: something else for b.\n"
        self.assertEqual(apply_masks(other, ["magic-stamp-note"]), other)

    def test_magic_crash_file(self):
        # Regression (SCRIPT-GUI-12): Magic's crash backup file name carries the
        # process id and a mkstemp suffix, so a fresh capture never matched.
        first = b"0 2\nCreated database crash recovery file /tmp/MAG1.J4DCBc\n0 1\n"
        second = b"0 2\nCreated database crash recovery file /tmp/MAG1.POEaZB\n0 1\n"
        self.assertFalse(compare_bytes(first, second, "bytes", []).equal)
        self.assertTrue(compare_bytes(first, second, "bytes", ["magic-crash-file"]).equal)
        self.assertEqual(apply_masks(first, ["magic-crash-file"]),
                         b"0 2\nCreated database crash recovery file /tmp/MAG<masked>\n0 1\n")

    def test_magic_undo_note(self):
        # Q-LEFDEF-22: Magic prints the note at every lef/def read; Hefesto never does.
        magic = b"Reading DEF data from file a.def.\nThis action cannot be undone.\nDEF read: done\n"
        hefesto = b"Reading DEF data from file a.def.\nDEF read: done\n"
        self.assertFalse(compare_bytes(magic, hefesto, "bytes", []).equal)
        self.assertTrue(compare_bytes(magic, hefesto, "bytes", ["magic-undo-note"]).equal)
        self.assertEqual(apply_masks(b"x This action cannot be undone.\n", ["magic-undo-note"]),
                         b"x This action cannot be undone.\n")

    def test_magic_crash_line(self):
        # Regression (golden-capture run 43764851411, MASK-RT-gf180mcu_ocd_io): Magic's
        # timed crash backup printed its line between different messages in each capture.
        first = b"a\nCreated database crash recovery file /tmp/MAG1.J4DCBc\nb\nc\n"
        second = b"a\nb\nCreated database crash recovery file /tmp/MAG7.POEaZB\nc\n"
        self.assertFalse(compare_bytes(first, second, "bytes", ["magic-crash-file"]).equal)
        self.assertTrue(compare_bytes(first, second, "bytes", ["magic-crash-line"]).equal)
        self.assertEqual(apply_masks(first, ["magic-crash-line"]), b"a\nb\nc\n")

    def test_magic_tech_menu_order(self):
        # Regression (SCRIPT-GUI-05): the golden-capture verify differed only in
        # the order of Magic's example technologies (directory order of the
        # reference image's file system).
        tail = b"7 x {source /w/x.magicrc ;  magic::techmanager update}\n"
        first = (b"0 {}\n0 nmos {magic::tech load nmos ;  magic::techmanager update}\n"
                 b"1 gdsquery {magic::tech load gdsquery ;  magic::techmanager update}\n" + tail)
        second = (b"0 {}\n0 gdsquery {magic::tech load gdsquery ;  magic::techmanager update}\n"
                  b"1 nmos {magic::tech load nmos ;  magic::techmanager update}\n" + tail)
        self.assertFalse(compare_bytes(first, second, "bytes", []).equal)
        self.assertTrue(compare_bytes(first, second, "bytes", ["magic-tech-menu-order"]).equal)
        self.assertEqual(apply_masks(first, ["magic-tech-menu-order"]),
                         b"0 {}\n<i> gdsquery {magic::tech load gdsquery ;  magic::techmanager update}\n"
                         b"<i> nmos {magic::tech load nmos ;  magic::techmanager update}\n" + tail)
        other = b"0 {}\n1 nmos {magic::tech load scmos ;  magic::techmanager update}\n"
        self.assertEqual(apply_masks(other, ["magic-tech-menu-order"]), other)

    def test_every_console_output_masks_the_stamp_note(self):
        # TECH-G36 flaked in CI on the note after CMDEDIT-MISC-01 had opted
        # in alone: any case that saves a cell can hit it, so every
        # magic-console output carries the mask.
        root = Path(__file__).resolve().parents[3] / "tests" / "golden"
        missing = []
        for case in sorted(root.glob("*/cases/*/case.toml")):
            for out in tomllib.loads(case.read_text(encoding="utf-8")).get("outputs", []):
                if out.get("comparator") == "magic-console" and "magic-stamp-note" not in out.get("masks", []):
                    missing.append(f"{case.parent.name}/{out['name']}")
        self.assertEqual(missing, [])

    def test_mag_checkpaint(self):
        magic = b"magic\ntech tiny\n<< checkpaint >>\nrect -14 -14 20 20\nrect 0 0 1 1\nuse c  c_0 input/lib\n"
        hefesto = b"magic\ntech tiny\nuse c  c_0 input/lib\n"
        self.assertTrue(compare_bytes(magic, hefesto, "bytes", ["mag-checkpaint"]).equal)
        # Paint sections are untouched.
        paint = b"<< metal1 >>\nrect 0 0 4 4\n"
        self.assertEqual(apply_masks(paint, ["mag-checkpaint"]), paint)

    def test_unknown_mask_and_comparator(self):
        with self.assertRaises(ValueError):
            get_mask("nope")
        with self.assertRaises(ValueError):
            compare_bytes(b"", b"", "nope")


if __name__ == "__main__":
    unittest.main()


class MagicConsoleTest(unittest.TestCase):
    PREAMBLE = (b"\nMagic 8.3 revision 694 - Compiled on Mon Oct 20 00:00:00 UTC 2026.\n"
                b"Starting magic under Tcl interpreter\nUsing the terminal as the console.\n"
                b"Using NULL graphics device.\nProcessing system .magicrc file\n"
                b'Using technology "minimum", version 0.0.\n'
                b'Loading "input/commands.tcl" from command line.\n')

    def test_leading_preamble_is_removed(self):
        magic = self.PREAMBLE + b"Error in loading technology file\n\nminimum\n"
        hefesto = b"Error in loading technology file\n\nminimum\n"
        self.assertTrue(compare_bytes(magic, hefesto, "magic-console").equal)

    def test_later_lines_and_blank_results_are_compared(self):
        # A blank result line after the first script output is significant.
        self.assertFalse(compare_bytes(self.PREAMBLE + b"a\n\nb\n", b"a\nb\n", "magic-console").equal)
        # A preamble-looking line after script output is not removed.
        late = b"minimum\nUsing NULL graphics device.\n"
        self.assertEqual(magic_console(late), late)

    def test_preamble_of_the_first_container_capture_is_removed(self):
        # Regression: the first CI capture (Magic in the pinned image) also printed the
        # host fd-limit warning and the system .magicrc tool switches before the script.
        magic = (b"\nMagic 8.3 revision 694 - Compiled on Mon Nov  9 02:03:20 UTC 2026.\n"
                 b"Starting magic under Tcl interpreter\nUsing the terminal as the console.\n"
                 b"WARNING: RLIMIT_NOFILE is above 1024 and Tcl_Version<9 this may cause runtime issues"
                 b" [rlim_cur=65536]\nUsing NULL graphics device.\nProcessing system .magicrc file\n"
                 b"Switching to WIRING tool.\nSwitching to NETLIST tool.\nSwitching to PICK tool.\n"
                 b"Switching to BOX tool.\nLoading \"input/commands.tcl\" from command line.\n\ntiny\n")
        self.assertTrue(compare_bytes(magic, b"\ntiny\n", "magic-console").equal)
        late = b"tiny\nSwitching to BOX tool.\n"
        self.assertEqual(magic_console(late), late)

    def test_preamble_of_the_tk_wrapper_under_xvfb_is_removed(self):
        # GUI cases (m4-scripting design D16): `magic -d X11 -noconsole` under Xvfb, captured
        # with the hefesto-magic-gui:local image; the file-entry line is compared.
        magic = (b"Use closewrapper to remove a new GUI-based layout window\n\n"
                 b"Magic 8.3 revision 694 - Compiled on Tue Nov 10 04:39:14 UTC 2026.\n"
                 b"Starting magic under Tcl interpreter\nUsing the terminal as the console.\n"
                 b"Using TrueColor, VisualID 0x21 depth 24\nProcessing system .magicrc file\n"
                 b"Switching to BOX tool.\nNew windows will not have a title caption.\n"
                 b"New windows will not have scroll bars.\nNew windows will not have a border.\n"
                 b"Handling file entry input/commands.tcl extension .tcl\nx\n")
        self.assertEqual(magic_console(magic), b"Handling file entry input/commands.tcl extension .tcl\nx\n")

    def test_differences_in_script_output_are_reported(self):
        result = compare_bytes(self.PREAMBLE + b"minimum\n", b"tiny\n", "magic-console")
        self.assertFalse(result.equal)
        self.assertIn("minimum", result.detail)


class MagBackupTest(unittest.TestCase):
    """cap:cell-io-safety req:Crash backup file format (record order, Q-CELL-28)."""

    MAGIC = (b"file a\nmagic\ntech t\n<< end >>\nfile top\nmagic\n<< end >>\n"
             b"file (UNNAMED)\nmagic\n<< end >>\nend top\n")
    HEFESTO = (b"file (UNNAMED)\nmagic\n<< end >>\nfile a\nmagic\ntech t\n<< end >>\n"
               b"file top\nmagic\n<< end >>\nend top\n")

    def test_record_order_is_canonical(self):
        self.assertTrue(compare_bytes(self.MAGIC, self.HEFESTO, "mag-backup").equal)
        self.assertFalse(compare_bytes(self.MAGIC, self.HEFESTO, "bytes").equal)

    def test_record_content_still_compared(self):
        changed = self.HEFESTO.replace(b"tech t", b"tech u")
        self.assertFalse(compare_bytes(self.MAGIC, changed, "mag-backup").equal)

    def test_end_line_compared(self):
        changed = self.HEFESTO.replace(b"end top", b"end a")
        self.assertFalse(compare_bytes(self.MAGIC, changed, "mag-backup").equal)

    def test_file_without_end_unchanged(self):
        from compare.mag_backup import canonicalize as backup
        self.assertEqual(backup(b"file b\nfile a\n"), b"file b\nfile a\n")
