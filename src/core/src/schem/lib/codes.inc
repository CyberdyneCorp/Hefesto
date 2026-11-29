// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes SCHEM-LIB-* of the schem area (schematic-symbols-and-libraries), included by
// src/core/src/schem/codes.cpp (rows are sorted there). One line per code:
//   HEFESTO_SCHEM_CODE("SCHEM-LIB-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; regenerate the table of
// docs/diagnostics/codes/schem.md with `hefesto-cli --diagnostic-codes=schem`
// and describe the codes in its SYMLIB section.
//
// Owner: SYMLIB (openspec/changes/m8-schematic/design.md D3).
HEFESTO_SCHEM_CODE("SCHEM-LIB-001", warning, "A `./` or `../` reference, or one found through the `.` search-path element, was resolved against the schematic folder, where xschem uses its start folder (Q-SCHEM-30).")
HEFESTO_SCHEM_CODE("SCHEM-LIB-002", warning, "An `http://` or `https://` symbol reference is not fetched; the instance is shown as a missing symbol (Q-SCHEM-9).")
HEFESTO_SCHEM_CODE("SCHEM-LIB-003", warning, "Symbol not found: the reference resolves to no file; the instance is shown as a missing symbol.")
HEFESTO_SCHEM_CODE("SCHEM-LIB-004", warning, "A symbol file exists but could not be read or parsed; the instance is shown as a missing symbol.")
HEFESTO_SCHEM_CODE("SCHEM-LIB-005", warning, "Symbol recursively instantiating symbol: an instance inside a schematic used as a symbol would open level 40; the rest of the symbol is not read.")
HEFESTO_SCHEM_CODE("SCHEM-LIB-006", warning, "An `xschemrc` file raised a Tcl error; the settings it would have made after the error are lost.")
HEFESTO_SCHEM_CODE("SCHEM-LIB-007", info, "`xschem_execute_scripts` in an `xschemrc` is ignored: `tcleval` values always run in the sandbox and launchers are confirmed (Q-SCHEM-25).")
HEFESTO_SCHEM_CODE("SCHEM-LIB-008", info, "A line an `xschemrc` file printed with `puts`.")
HEFESTO_SCHEM_CODE("SCHEM-LIB-009", warning, "A schematic used as a symbol holds more than 1,000,000 records or 256 MiB when flattened; the rest is not loaded (Q-SCHEM-32, Q-SCHEM-40).")
HEFESTO_SCHEM_CODE("SCHEM-LIB-010", warning, "Evaluating the `xschemrc` files of a document stopped at the 10 s limit; later settings are lost (Q-SCHEM-32).")
HEFESTO_SCHEM_CODE("SCHEM-LIB-011", warning, "A symbol generator that is not a Tcl script is not run (symbol generators that run external programs are not supported); the instance is shown as a missing symbol (Q-SCHEM-11).")
HEFESTO_SCHEM_CODE("SCHEM-LIB-012", warning, "A Tcl symbol generator failed, ran past its 10 s limit, printed more than 256 MiB, its script is larger than 256 MiB, or the generators of the symbol cache spent their shared 60 s; the instance is shown as a missing symbol.")
HEFESTO_SCHEM_CODE("SCHEM-LIB-013", warning, "A line a Tcl symbol generator wrote on its standard error (`Symbol <reference>: generator stderr: <line>`); with xschem-compat ON the text goes to stderr as written instead, when the front end gives a raw channel.")
