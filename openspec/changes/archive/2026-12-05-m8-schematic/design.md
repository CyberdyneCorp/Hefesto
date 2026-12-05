# Design: M8 Schematic capture

> Drafted 2026-11-13 against the decisions the user approved that day (`docs/decisions/m8-decision-table.md`: the 24 open SCHEM entries, D-21 and judgement items J-1 to J-5, all as recommended). Open Questions 1–3 at the end are not yet decided. The table "Decisions this design depends on" lists, for each decision, the D-numbers it shapes.

## Context

See proposal.md for motivation and what exists today. The conventions of M0–M5 hold:
- SPDX headers;
- Catch2 tags `[cap:<capability>][req:<exact requirement heading>]`;
- per-area diagnostic code tables `AREA-TOPIC-NNN` in `docs/diagnostics/codes/<area>.md`;
- cognitive complexity at most 15 per function in the core and 8–12 in the shell view models, 25–35 for the parsers and evaluators (`schem/file`, `schem/net/expr`), with irreducible functions flagged;
- no UI, GPU, Raven or process headers in the core (`scripts/check_core_includes.py`);
- golden expected outputs captured only in CI;
- golden cases run with the compatibility settings ON, and OFF behaviours are unit-tested, one test per mode.

What is new in M8 is the reference tool. xschem is GPL-2.0-or-later, and the specs were written by reading its source. Every decision below is shaped by the two-team clean-room process (J-1, `hefesto-licensing` "Two-team clean-room process for specs written from GPL source").

## Goals / Non-Goals

**Goals:**
- Every requirement of the six `schematic-*` capabilities (101), except the parts of `schematic-simulation-integration` that need M9 (D13).
- Byte-identical `.sch`/`.sym` round trips of every PDK file, and netlists identical to xschem's for the PDK example schematics after path normalisation (the roadmap's M8 exit criteria), with `xschem-compat` ON.
- One branch point per compat entry (Q-SCHEM-3, -12, -14, -19, -21, -22), each tested in both modes.
- A process that keeps xschem's source out of the implementation, with checks that make violations visible.

**Non-Goals:** as in proposal.md "Non-goals".

## Decisions

### D1. Gates and order

| Gate | Passes when | Unlocks |
|---|---|---|
| G0 decisions | the M8 decision table approved, specs aligned, `check_milestone_readiness.py --milestone M8` ready | done 2026-11-13 |
| G1 clean room | CLEANROOM tasks 1.1–1.4 done: roles recorded, implementation-session rules in place, paraphrase review of the six specs and `SCHEM.md` done, `check_cleanroom.py` in CI | every implementation task |
| G2 golden | the 41 SCHEM cases authored and captured from xschem 3.4.8RC with gawk (roadmap principle 2); the spec team has recorded the capture-fixed texts (Q-SCHEM-14, -21, -22, -27, -28) | FORMAT, SYMLIB, NETLIST, CMD, SIMINT |
| G3 interface | the spec's system-library interface table and Tcl procedure semantics written from the inventory (SPEC) | DEVLIB, the Tcl part of SYMLIB |
| Exit | D21 | M8 done |

Order: CLEANROOM and PDK first (they need nothing), then GOLDEN and SPEC in parallel, then the implementation workstreams in dependency order FORMAT → SYMLIB → NETLIST, with COMPAT and SCAFFOLD before them, EDIT and CMD after FORMAT, SIMINT after NETLIST, SHELL after EDIT. SECURITY reviews once SYMLIB's script paths exist. Nothing in M8 needs M5–M7 code; whether M8 implementation starts before M7 is finished is Open Question 3.

### D2. The two-team process in practice (CLEANROOM; J-1)

- **Roles.** The spec team writes and changes `schematic-*` specs, `SCHEM.md` and the system-library interface table; it may read xschem's source and run xschem. The implementation team writes code, tests and golden inputs; it never reads xschem's source. Each workstream of D3 belongs to one team; the D3 table says which. A person or agent session is assigned to one team for M8 and does not switch. `docs/contributing/cleanroom.md` records the roster (roles, not names, for agents) and the rules.
- **Implementation sessions.** Agent sessions for implementation start from a worktree of this repository, whose only xschem material is the specs. Their instructions forbid fetching or opening xschem's repository, the `xschem` directory of the capture image (`/opt/src/xschem`) and the `Evidence:` and `(xschem ref: ...)` paths. Questions the spec does not answer are raised as spec issues for the spec team, never filled by looking.
- **Allowed observation.** Running the xschem binary in the capture runner is black-box observation and is allowed for both teams. The xschem manual pages (`xschem_man/*.html`) are public documentation and may be read by both teams.
- **Paraphrase review.** Before G1 the spec team reviews the six specs and `SCHEM.md` for code paraphrase (source identifiers that are not file-format or user-visible names, the structure of xschem's awk or Tcl programs, pseudo-code mirroring C) and rewrites such text as behaviour. The two netlisting post-processing requirements ("Element line post-processing", "Line breaking"), whose current text follows xschem's awk scripts step by step, are the first to review; the rewrite keeps the observable rules and drops any step order that is not observable.
- **Checks.** `scripts/check_cleanroom.py` (run in CI's docs job) fails when a committed file carries xschem's GPL header, when a golden case under `tests/golden/SCHEM/` declares no `provenance` or declares xschem as its source, or when a file under `src/` or `tests/` contains an `xschem ref:` trace (captured `expected/` output and Markdown documents excepted). The pull-request template gains a checkbox for schematic code: "I have not read xschem's source; I worked from the specs only." The review checklist of `hefesto-licensing` rejects a pull request whose author is on the spec team.
- **Counsel.** One counsel review of the process and of the interface table before Desktop 1.0, tracked in the M13 exit (not blocking M8).

### D3. Layout of the code, workstreams and ownership

The core area is `schem`, diagnostic prefix `SCHEM-`, code document `docs/diagnostics/codes/schem.md`:

| Module | Path | Owner | Team |
|---|---|---|---|
| File grammar, reader, writer | `schem/file/` | FORMAT | impl |
| Symbol model, pins, tokens | `schem/sym/` | SYMLIB | impl |
| References, search path, `xschemrc`, cache, generators | `schem/lib/` | SYMLIB | impl |
| `tcleval`, xschem Tcl procedures, permission model | `schem/tcl/` | SYMLIB | impl |
| Connectivity, naming, substitution, `expr`, post-processing, writer | `schem/net/` | NETLIST | impl |
| Document model, editing operations, highlight | `schem/edit/` | EDIT | impl |
| `schematic` and `xschem` commands | `schem/cmd/` | CMD | impl |
| Schematic circuit source and deck building | `schem/sim/` | SIMINT | impl |
| System symbol library | `assets/schematic/xschem_library/devices/` (under `${XSCHEM_SHAREDIR}` = `<CAD_ROOT>/assets/schematic`, where the PDK `xschemrc` files look) | DEVLIB | impl |
| Desktop screen | `src/shell/desktop/src/schematic_*.cpp` | SHELL | impl |
| `schematic` client of the core `macro` command (the schematic editor's key table, Q-SCHEM-67) | `src/core/src/ui/macro_commands.cpp`, its test `tests/unit/ui/macro_test.cpp` (the schematic-client cases; the layout clients stay with their M1/M4 owners) | SHELL | impl |
| Schematic-tab frame state and the `tab` window command (round 7: layout docks hidden while the Schematic tab is shown) | `src/shell/desktop/src/panels_host.cpp` (`MainWindow::frame_state`, the schematic-tab branch), `src/shell/desktop/src/main_window.cpp`/`.hpp` (`show_schematic_tab`, `register_tab_command`, `tab_command`); the rest of these files stay with their owners | SHELL | impl |
| Key-binding sheet opened from the Schematic tab (round 9: the sheet lies over the window, opens on the `schematic` macro table, keeps its list on the 1024 px macOS screen) | `src/shell/desktop/src/key_bindings_view.cpp`/`.hpp` (minimal edits: the host, the initial table and the list's minimum height; the rest stays with its M2 owner) and its test; in `src/shell/desktop/src/main_window.cpp`/`.hpp` only the `key sheet` capture line of `MainWindow::play_pending_input` and the `key_card_hosted_` member the sheet's host uses (added by the round-9 SHELL workstream, recorded at the round-9 fix pass; the rest of these files stays with its owners) | SHELL | impl |
| Quit status kept after a failed `xschem netlist` (Q-SCHEM-71: `QuitRequest::status_given`), the editor-attached flag (Q-SCHEM-72) and the raw stderr channel of the net driver report (round 8) | `src/core/include/hefesto/cmd/context.hpp`, `src/core/include/hefesto/cmd/quit_policy.hpp`, `src/core/src/cmd/quit_policy.cpp`, `src/core/src/cmd/builtins.cpp` (only those parts; the rest of these files stays with its M4 owners) | CMD | impl |
| Desktop wiring of the editor-attached flag (Q-SCHEM-72) | `src/shell/desktop/src/core_command_sink.cpp` (the flag only; the rest stays with its owner) | CMD | impl |
| Net queries of the `xschem` command (`resolved_net`, per-pin nets of `@@P`; round 8, if created) | `src/core/src/schem/cmd/net_queries.cpp` | CMD | impl |
| Specs, `SCHEM.md`, interface table, capture-fixed texts | `openspec/specs/schematic-*`, `docs/decisions/` | SPEC | spec |
| Inventory script, PDK data sets | `scripts/schem_inventory.py`, `scripts/fetch_pdk.py` | PDK | either (reads only Apache-2.0 PDK trees) |
| Golden inputs and capture | `tests/golden/SCHEM/`, `tools/golden/` | GOLDEN | impl (inputs) |
| Process, checks | `docs/contributing/cleanroom.md`, `scripts/check_cleanroom.py`, PR template | CLEANROOM | spec |
| Compatibility settings | `compat/`, `settings/` | COMPAT | impl |
| Security review | review record | SECURITY | reviewer outside both teams |

Each core subdirectory has its `sources.cmake` and `codes.inc`. Workstreams edit only what this table assigns them; shared-file needs are raised as open items to INTEGRATION.

### D4. Document and session state

A schematic document (`schem::Document`) holds the records in file order (instances, wires, graphics, texts, global properties, embedded symbols), the header text, the file version read and the modified flag. It is independent of the layout database: schematics and layouts are separate documents. `EditorState` gains a `schem::Session` with the open schematic documents, the symbol cache (keyed by resolved absolute path), the search path and the active PDK's `xschemrc` result. Netlisting reads a document and the cache and writes only the computed `lab` values (Q-SCHEM-29), without touching the undo log or the modified flag.

### D5. The compatibility settings (COMPAT; D-21, Q-SCHEM-13)

- `compat::CompatSettings` gains `bool xschem_compat = true`, and `settings::ProjectSettings` gains the names `xschem-compat` and `portable-netlist-paths` (default off), stored in `hefesto.project` in that fixed order after `netgen-compat`. The test in `tests/unit/core/settings_test.cpp` that uses `xschem-compat` as an unknown name switches to another unknown name.
- `compat::xschem_compat_netlist_line(settings)` returns `** xschem-compat=off` or nothing; the netlist writer inserts it after the first `** sch_path:` line. `magic_compat_header_tag` is not used by schematic netlists.
- Branch points, one function each, all in the impl team's modules: Q-SCHEM-3 `schem/file` (first-record version), Q-SCHEM-12 `schem/net/expr` (number lexing), Q-SCHEM-14 `schem/net` (subcircuit naming), Q-SCHEM-19 and Q-SCHEM-21 `schem/net` (header template filter), Q-SCHEM-22 `schem/net` (post-processing step 2). Each takes the setting explicitly; none reads global state. Warnings that the entries give in both modes are emitted outside the branch.

### D6. File format (FORMAT; `schematic-file-format`)

A hand-written lexer and reader over the shared record grammar, producing `schem::Document`; embedded blocks nested in blocks are kept on an explicit stack, at most 64 levels (Q-SCHEM-32, approved 2026-11-21), never by recursion. Brace strings keep their escapes until a property is read. Numeric fields are binary64 values with no source text kept: every value, edited or not, is printed by the spec's `%.16g` rule with `std::to_chars` (no locale, no `printf`), which is what xschem writes ("Numeric fields"; SCHEM-RT-02 confirms it on 1373 of 1375 PDK files). (Corrected 2026-11-21 by the spec team, round-1 spec issue S1: this paragraph used to say that numeric source text is kept.) Writing follows "Canonical write order" from the model, not from the source text, so the round-trip guarantee is tested as a property: read → write → read → write is a fixpoint, and for every PDK file read → write equals the input after Q-SCHEM-1 normalisation. Embedded blocks are written by the xschem rules in both modes (Q-SCHEM-2). The first-record version rule is the Q-SCHEM-3 branch point. Safe saving reuses the platform file service (write to a temporary file, then rename). The reader is fuzzed (D19).

### D7. Symbols, libraries and Tcl (SYMLIB; `schematic-symbols-and-libraries`)

- **References and search path** exactly as specified; `http` references are never fetched and resolve to the missing-symbol placeholder with a warning (Q-SCHEM-9).
- **`xschemrc` as data** runs in a fresh sandboxed interpreter with synthetic `env()` mapped to the PDK store and the document folder (Q-SCHEM-23); the result is the search path and the variables the inventory lists. `xschem_execute_scripts` is read, ignored and logged (Q-SCHEM-25).
- **`tcleval`** runs in the X-3 sandbox (`script/tcl/sandbox.hpp`) with the procedures the inventory lists (`ev`, `ev7`, `ev0`, `to_eng`, `from_eng`, `ngspice::*`, the `xschem` subset), implemented from the semantics the spec team writes into "tcleval values" from the public manual and computed PDK values (Q-SCHEM-8, G3). Their numeric output is checked against values computed for every PDK symbol that uses them (SCHEM-NL-07/08 and unit tables).
- **Pin order** uses `std::stable_sort` and warns on duplicates (Q-SCHEM-5).
- **Symbol drc procedures** run in the sandbox (Q-SCHEM-6); generators are Tcl only (Q-SCHEM-11).
- **Generator limits** (approved 2026-11-23, Q-SCHEM-43 and -44, M8-D5 to M8-D7; both modes): the generator runs of one `SymbolCache` share 60 s (`kGeneratorTotalTimeLimit`) until `clear()` or a symbol reload, each run at most 10 s; once spent no generator runs and one `SCHEM-LIB-012` is reported. A generator file over 256 MiB (`kMaxGeneratorScriptBytes`) is not read for its first line and not run. An absolute-path `.tcl` generator outside the search path runs, in the same sandbox (read-only script and document folders, no writes, no processes).

### D8. The system symbol library (DEVLIB; Q-SCHEM-10, J-3)

1. PDK runs the inventory (D18) and commits the list of referenced `devices/` symbols.
2. The spec team extracts each listed symbol's interface into `schematic-symbols-and-libraries` "System library": file name, pin names, order and positions, pin directions, and the netlisting properties (`type`, `format`, `lvs_format`, `template`, `global`, `spice_ignore` and the like), as one table. Graphics are not described beyond a bounding box.
3. DEVLIB writes each `.sym` from that table with independently drawn graphics, under `assets/schematic/xschem_library/devices/` (the PDK `xschemrc` files append `${XSCHEM_SHAREDIR}/xschem_library/devices`), with Apache-2.0 headers in the `v` record. A test parses every library file and checks its interface against a machine-readable copy of the table (`tests/data/schem/devices_interface.json`, generated from the spec by a script), and that the library holds exactly the inventoried symbols.
4. The library is reachable as `devices/<name>` and `<name>`. Its shipping in a release waits for the counsel review (D2), which is an M13 item.
5. **Location and `CAD_ROOT`** (recorded 2026-11-23, M8-D9 and M8-D10). The library lives at `assets/schematic/xschem_library/devices/` (D3) in the source tree and the install; `XSCHEM_SHAREDIR` is `<CAD_ROOT>/assets/schematic`. When `CAD_ROOT` is not set, `hefesto-cli` and the desktop app use the install root (Q-SCHEM-45), so the library is found without setting it; SHELL implements this in round 4.

### D9. Netlisting (NETLIST; `schematic-netlisting`)

A pipeline of pure stages over one hierarchy run: connectivity (exact binary64 geometry, spatial index per schematic) → net naming → element text (format substitution, hierarchical parameters, `expr`, `tcleval`) → file structure and subcircuit definitions → post-processing → line breaking. Post-processing and line breaking are written natively from the spec's rules (no awk, no external program; gawk's case-insensitive semantics on every platform, Q-SCHEM-18). Netlisting runs in memory; writing a file is a separate step. All shorts are reported (Q-SCHEM-16). Tokens end as in xschem, with the prefix warning (Q-SCHEM-26). `expr` uses `std::from_chars` for the `%lf` scan and a `%.15g`-equivalent formatter built on `std::to_chars`, so results are identical on every platform (D20). Flat mode substitutes subcircuit bodies on the parsed hierarchical result and is compared behaviourally (D10).

### D10. Flat netlists and the canonical SPICE comparator (Q-SCHEM-15)

`tools/golden/compare/spice_canonical.py` parses a SPICE netlist into devices (name, ordered nodes, model, parameters), with subcircuit expansion where definitions exist, names compared case-insensitively, node names canonicalised by connectivity (two netlists match when a node bijection maps one device set onto the other with equal models and parameter values), and reports the first difference. SCHEM-NL-21 uses it; byte comparison is never used for flat output. The comparator is Hefesto code written from SPICE semantics, not from xschem. Parameter values compare as numbers when they are numbers, else as lower-case text in which a blank inside a `'...'` or `{...}` expression is dropped when it is next to an operator or bracket (`+-*/%^()<>=!&|?:,`), since SPICE reads `'int((1 + 1)/2) * wn'` and `'int((1+1)/2)*wn'` the same; a blank between two other characters stays, so a quoted path `'my file.lib'` never equals `'myfile.lib'`, and a `"..."` string keeps every blank (recorded at the M8 round-6 review fix, 2026-11-27; `tools/golden/tests/test_spice_canonical.py`). **Round 7 DECIDE (2026-11-27): kept as is.** xschem's flat netlister removes every space inside each `'...'` or `{...}` span (not tabs, not in `"..."`); the comparator does not copy that, because the only blanks it would add to the rule are those between two operands, which SPICE does not read as one token, and dropping them would equate different file names. Every blank of the SCHEM-NL-21 captures is next to an operator or bracket, so the narrower rule compares them equal. The remaining SCHEM-NL-21 differences are netlister rules, now specified in `schematic-netlisting` "Flat netlist" (paragraph "Fields of a substituted device line": no path prefix on model names or on tokens inside parameter values). **Round 9 DECIDE (2026-11-28): comparator kept as is.** The `vd1_x1` difference of the round-8 replay is a netlister rule, now in `schematic-netlisting` "Flat netlist" (paragraph "Root of the flat netlist", reported under the standing rule as SR9-1): with `xschem-compat` ON a subcircuit definition named like the top becomes the root, so xschem's flat `top.sch` of SCHEM-NL-21 holds only the `mips_cpu` hierarchy and no device; and the ON flat text has no `.GLOBAL` line, as xschem's, so both sides give the comparator the same fixed names.

### D11. Editing core (EDIT; `schematic-editing`)

Editing operations are commands on `schem::Document` through the `schematic` command (so they are logged and replayable), each one undo step, recorded by a schematic undo recorder on the existing undo log. Snap, stretch and wire routing work in document coordinates with exact arithmetic. Net highlighting reuses NETLIST's connectivity for one schematic and the hierarchy path for descend/ascend. Per-document undo history survives descend and ascend. Read-only libraries are enforced at the command level.

### D12. Commands (CMD; `schematic-command`)

`schematic <option>` follows Magic-style matching (unique prefixes, the error table) and every option of "Subcommand table"; it works headless and in hefesto-cli. The `xschem` Tcl command maps the inventoried subcommands onto `schematic` and returns xschem's result formats; any other subcommand raises `xschem command '<cmd>' is not supported`. The inventory test fails when a PDK bump adds a subcommand (Q-SCHEM-10).

### D13. Simulation integration: M8 part and M9 part (SIMINT)

| Requirement | M8 | M9 |
|---|---|---|
| Schematic circuit source | the deck text and its validation hand-off | running it |
| Testbench code blocks | yes | |
| Control block translation | yes | |
| Simulator vector names | yes (name mapping) | used by plots |
| Simulation launchers | confirmation and sandboxed run; `sim` calls return CORE-NOTIMPL until M9 | full |
| Operating-point annotation, Embedded graphs, Waveform cross-probing | data model and drawing hooks only | yes |
| Schematic to layout cross-probing, Schematic-driven LVS command | | yes (needs `lvs-*`) |
| Results interchange with xschem | | yes (raw files) |

The M9-dependent requirements are listed as deferred with this reason in the requirement coverage report (`check_requirement_coverage.py`), and M9's plan takes them over.

### D14. Script permission model and its review (SECURITY; Q-SCHEM-25)

`tcleval`, `@tcleval` and symbol `drc` procedures run in the sandbox without prompting; launcher `tclcommand` scripts are confirmed once per document per session through the existing consent UI (`script/pdk/consent.hpp`) and run in the same sandbox; denials give the sandbox diagnostic and the value `?`. A reviewer outside both teams checks the model against `hefesto-security` ("Script sandbox enforcement", "Schematic script permission model") with the PDK testbenches and hostile test schematics (exec, socket, file access outside granted folders, `load`, `interp` escapes), and records the sign-off in the M8 exit table. M8 cannot exit without it.

### D15. Desktop (DESIGN, SHELL)

The Schematic tab opens the schematic editor per `Schematic.dc.html` (canvas, symbol library browser, properties panel, hierarchy breadcrumb, netlist action, messages) with xschem-style default bindings, rebindable through the existing key-binding sheet. The "Waveforms" tab is relabelled "arrive in M9". The floating tool palette (Q-SCHEM-24) is a view model in the shell library, tested headless and shown on desktop as an optional toolbar; its iPad presentation, the gesture set and the finger-vs-Pencil usability test are M14 items recorded in the roadmap's de-risking schedule. Progress and cancellation reuse the M4/M5 patterns. `docs/design/m8-ui-conformance.md` records the conformance checks.

### D16. Golden cases and capture (GOLDEN; J-1)

- **Image.** The capture image installs `gawk` and makes it `/usr/bin/awk` (update-alternatives), with a build-time check that `awk --version` reports GNU Awk; mawk stays installed but is not `awk`. xschem is already built at the pinned commit. Captures run with `xschem_execute_scripts` set to `yes`, `--network=none`, and the xschem PDK data sets (D17) mounted read-only.
- **Inputs.** PDK example files (Apache-2.0) and Hefesto-authored files only; every `case.toml` gains `provenance = "pdk:<set>:<path>"` or `"hefesto"`. SCHEM-RT-05, NL-01 and NL-19 have new Hefesto-authored inputs. No file from xschem's distribution is committed (D2 check).
- **Comparison.** Exact after normalising `** sch_path:` and `** sym_path:` lines (Q-SCHEM-13) and the version of inputs written by another xschem (Q-SCHEM-1); flat netlists by D10; Hefesto runs with `xschem-compat` ON and portable paths off.
- **Capture-fixed texts.** After capture the spec team records, in the specs and the entries, the exact texts of Q-SCHEM-14 (SCHEM-NL-16), Q-SCHEM-21 (a case added for a multi-line template, unless the inventory shows a PDK case), Q-SCHEM-22 (SCHEM-NL-01 and a user-code case), Q-SCHEM-27 (SCHEM-NL-14) and Q-SCHEM-28 (SCHEM-NL-15), and confirms that SCHEM-NL-21 passes the D10 comparator against itself. None of them changes a decision; if a capture contradicts a spec rule, the spec team corrects the rule and records it.
- **Round trips.** SCHEM-RT-02 covers every `.sch` and `.sym` of the three PDK xschem trees; files whose second xschem save differs from the first are listed, not failed.

### D17. PDK xschem data sets (PDK)

`fetch_pdk.py` gains `sky130-xschem` (`sky130A/libs.tech/xschem`, from `xschem_sky130` @ `2bfd7d65` as installed by open_pdks @ `c6df28c1`), `gf180mcu-xschem` (`gf180mcuD/libs.tech/xschem`, from `gf180mcu_fd_pr/cells/xschem` @ `5e4be872`, re-pinned from `aacc04cc`, see below) and `ihp-xschem` (`ihp-sg13g2/libs.tech/xschem` @ `5e6d592e`, plus `libs.ref/sg13g2_stdcell/sym/xschem`), with tree digests and cache keys like the M5 sets, and `tests/unit/common/reference_data.hpp` paths with clean skips. The sets install from the same ciel releases as M5 (Open Question 1, option (a)) under their own PDK root `.cache/pdks/xschem/`, like the GDS sets.

**Open Question 1 settled (task 2.1, 2026-11-17).** The ciel releases of M5 carry the xschem trees in their `common` archive, except IHP's standard-cell symbols, which are in the `sg13g2_stdcell` archive. No other `libs.ref/*/sym/xschem` directory exists in these releases (sky130's standard-cell symbols are `libs.tech/xschem/sky130_stdcells`; gf180's I/O libraries keep theirs in `libs.ref/<lib>/xschem`, which no SCHEM case uses; IHP's `libs.ref/sg13g2_stdcell/sch/xschem` is not on the `xschemrc` search path). Digests use the `fetch_pdk.py` record format; "tree" digests are taken with the tree directory as base (paths relative to it), so that an installed tree and an upstream checkout compare directly.

| Set | ciel archives (download) | Kept (files, bytes) | Set digest (`--print-digest`) | Tree digest of the ciel content | Pinned tree | Tree digest of the pinned tree |
|---|---|---|---|---|---|---|
| `sky130-xschem` | `common` 6.6 MB, `sky130_fd_pr` 13.9 MB (`-lib` only) | 955, 6 278 199 (953 in `libs.tech/xschem`; `libs.tech/netgen`, 2 files, added for SCHEM-LVS-01) | `8a3b28a791383eb5c6f546acb3a6fd42e91ebb954fa986257e7851d2447a78d8` | `b7846b6ee589419359480d6411eefe2eab8b67d9866b85ed7e4595b1ae5299c5` | `xschem_sky130` @ `2bfd7d65` (975 files) | `a18c67d3cdb60e7f631f6ff860a8eadd7ddcfd765e12e3ca7a131c8cbc508cf0` |
| `gf180mcu-xschem` | `common` 170.4 MB, `gf180mcu_fd_pr` 0.05 MB (`-lib` only) | 269, 452 450 | `e70989764fe362e8dc1d59824768c7dbc988eeab11c7ac714a3e6f118e69bad6` | `d4232cb82b56c929e29fed22e088d6c622a3b252e5202a5b561b8cf5dc368c10` | `gf180mcu_fd_pr` @ `aacc04cc` `cells/xschem` (177 files); @ `5e4be872` (195 files) | `64bb12b326848592e12aced63d164db56264002dc9d1d0ce9468b7be1e761148`; `2657432bdcc6b8d9f33366003a7bb17c44a90c1463d7e1b91eed1f07ac18020d` |
| `ihp-xschem` | `common` 434.4 MB, `sg13g2_stdcell` 6.4 MB | 362, 3 175 481 | `a38b0850a131fbe4f169b7332541da0012281765419523d7fad255af6a36498b` | `libs.tech/xschem` `e44975987e852c38b95a8f4e154f868afefd07c47fae4b114adb20cc2f0f76c1` (278 files); `sym/xschem` `eadce115fb4de57cac1ad0761fe662e5dd277e27accd7bde6e25f29deac15e6e` (84 files) | IHP-Open-PDK @ `5e6d592e`, the same two directories | equal to the ciel content |

What differs, file by file (`diff -rq`):
- **sky130: the pin, as installed.** The ciel tree is `xschem_sky130` @ `2bfd7d65` (open_pdks 5740c4a8's `sky130.json` reference block names this commit) with the installer's edits only: `decred_hash_macro/` is not installed; the sky130B-only ReRAM files (`sky130_fd_pr/reram.sym`, `sky130_tests/tb_reram.sch`, `tb_reram.sym`) and their two instances in `sky130_tests/top.sch` are removed for sky130A; an "open_pdks specific" block (start window under `${PDK_ROOT}`, `XSCHEM_USER_LIBRARY_PATH`) is appended to `xschemrc`. The specs already cite this tree "as installed by open_pdks"; no re-pin.
- **gf180mcu: a different commit.** The ciel tree comes from `gf180mcu_fd_pr` @ `5e4be8726e2ae8be099c4131f697a353d6457874` (the commit open_pdks' `gf180mcu.json` names), 145 commits after `aacc04cc`. Against `aacc04cc`: the symbol directory is `gf180mcu_fd_pr/` (installed twice, as `gf180mcu_fd_pr/` and as its copy `symbols/`), 16 symbols are new (`nfet3_*`, `pfet3_*`, `pfet_05v0`, `annotate_fet_params`, `annotate_op`), 18 differ (MOS and bipolar `format` strings gain `par=@m` after `m=@m`, the MOS operating-point texts use `to_eng` and `.m0`, the `npolyf_*` templates correct their `model`), every test schematic differs, and `xschem-menu` is new. Against `5e4be872` the only differences are the installer's: `symbols/` added, `user_xschemrc` not installed, and `xschemrc` gets open_pdks' `PDK_ROOT` search, `180MCU_MODELS` path and an appended block. Decision, per option (a): **re-pin the gf180 data to `5e4be872` as installed in `gf180mcuD/libs.tech/xschem`** (spec `schematic-symbols-and-libraries` "PDK reference data", `SCHEM.md` header, `tests/golden/SCHEM/CASES.md` inputs). The conventions the specs cite for gf180 (`+` continuation lines, `ad='int((nf+1)/2) * W/nf * 0.18u'`, `lvs_format` without `@spiceprefix`) and the files SCHEM-NL-09/NL-10 use hold in the re-pinned tree; no `Resolution:` changes.
- **IHP: identical.** Both directories equal IHP-Open-PDK @ `5e6d592e` byte for byte.

Reproduce: `scripts/fetch_pdk.py sky130-xschem gf180mcu-xschem ihp-xschem` (with a `hefesto-cli` that has `pdk install`) and `--print-digest <set>` give the set digests and sizes. The upstream trees come from `curl -L https://codeload.github.com/<owner>/<repo>/tar.gz/<commit> | tar -xzf - --include '<prefix>/*'` (`StefanSchippers/xschem_sky130`, `fossi-foundation/globalfoundries-pdk-libs-gf180mcu_fd_pr` `*/cells/xschem/*`, `IHP-GmbH/IHP-Open-PDK` `*/ihp-sg13g2/libs.tech/xschem/*` and `*/ihp-sg13g2/libs.ref/sg13g2_stdcell/sym/xschem/*`); a tree digest is `fetch_pdk.tree_digest(Path(<tree>), (".",))`, and `diff -rq <upstream tree> <installed tree>` lists the differences above. The reference commits are in `sky130/sky130.json` and `gf180mcu/gf180mcu.json` of open_pdks @ `5740c4a8` (block `reference`).

### D18. The inventory script (PDK; Q-SCHEM-8, -10, -21)

`scripts/schem_inventory.py` reads only the three PDK data sets and writes `tests/data/schem/inventory.json` with sorted lists: referenced `devices/` symbols (both `devices/<name>` and bare forms that resolve there), every `tcleval(` body's Tcl commands and `$::` variables, every `xschem` subcommand in launchers, attributes and `xschemrc` files, and every `subcircuit` symbol whose `template` contains an LF. `scripts/tests/test_schem_inventory.py` runs it on fixture trees; a CI step re-runs it against the cached data sets and fails on any difference from the committed file. SYMLIB, DEVLIB and CMD tests read the committed file.

### D19. Fuzz targets

`fuzz_sch_reader` (whole `.sch`/`.sym` files), `fuzz_schem_props` (property strings and brace strings), `fuzz_schem_expr` (the `expr` evaluator, both modes) and `fuzz_schem_bus` (bus expansion), with corpora seeded from the Hefesto-authored golden inputs only (not from PDK files, to keep the corpus small and license-clean).

### D20. Determinism

Same output on Linux x86_64, Linux aarch64 and macOS arm64: number parsing and printing through `from_chars`/`to_chars`; map iteration only over ordered containers or explicit sorts; the device-model hash order exactly as specified; Tcl evaluation in the C locale with a fixed `tcl_precision`. A cross-platform digest test netlists every PDK example and compares digests across CI legs.

### D21. Exit criteria

- The SCHEM golden cases pass (D16), including every PDK round trip and the PDK example netlists. Two kinds of listed case do not block the exit (decisions of 2026-11-18 and 2026-11-22): SCHEM-SIM-01 and SIM-02, whose simulation results move to M9, and SCHEM-LVS-01, whose LVS result needs the `lvs-*` capabilities of M9 (Q-SCHEM-39) (all `deferred = "M9"`, captures kept; SCHEM-LVS-01's `inv_1.spice` is `deferred_outputs` M8, so the M8 netlister must reproduce it: `replay.py --milestone M8`), and SCHEM-PR-05, which may differ only in `stdout.txt` and `stderr.txt` by the approved deviation Q-SCHEM-30.
- `check_requirement_coverage.py` covers every requirement of the six capabilities, or lists it as deferred to M9 with D13's reason.
- Unit, property and fuzz tests green; output byte-identical across the three platforms (D20).
- Each compat branch point tested in both modes; `xschem-compat` OFF changes no layout, extraction or LVS output (`hefesto-magic-compat-mode` scenarios).
- The `hefesto-security` sign-off of D14 recorded. Exit table row (round 5, 2026-11-25): Security review of the schematic script paths (task 12.1, `hefesto-security` "Schematic script permission model"): **signed off 2026-11-25** after S8-04 was fixed (m8 round 5, PR #105) and `hefesto_schem_security_tests`, including the PDK testbench tests of the three PDKs, passed on the `linux-x64-gcc-11` leg of CI run 45549311734 (job 139004291978); S8-06 open (not blocking), S8-07/S8-08 accepted; see `docs/contributing/security.md` "Script review (task 12.1, 2026-11-24)". Re-recorded 2026-11-25 after the review of PR #120 fixed the remaining `stdin` hang: `hefesto_schem_security_tests` passed again on the `linux-x64-gcc-11` leg of CI run 45613328729 (job 139202701028). Owner: SECURITY.
- `check_cleanroom.py` passes and every schematic pull request carries the clean-room checkbox.
- `openspec validate --all --strict` passes.
- Not M8 exit items (Q-SCHEM-68 option (a), approved by the user on 2026-11-28): the whole-string property text view with the symbol's `template` beside it and the desktop dialogs for the global properties and the header text; they come with the desktop editing work of a later milestone (with M14's iPad editing). Task 9.2 is complete without them once the field view, "apply to all selected" and the round-7 specified items are implemented.
- SR9-9: `schematic export pdf|png` deferred past M8 (user decision 2026-11-29); `svg` stays M8. Until a renderer owner is chosen both formats fail with `CORE-NOTIMPL-007` `not implemented yet: schematic export <pdf|png> (after M8)`. Once `CORE-NOTIMPL-007` retires at the M8 exit they report `CORE-NOTIMPL-009` with the same message, together with the Q-SCHEM-77 move of the simulator options (user decision 2026-11-30; the renderer owner is chosen later); `docs/diagnostics/codes.md` is generated from the code table, so its rows change then.
- Symbol-file change detection without a request (and the automatic reload) and the netlist Interrupt polled between cells are post-M8 (Q-SCHEM-78, approved 2026-11-29); reload on request and the Interrupt before and after a run and inside `tcleval` stay M8.

M8 exit table (round 6, GOLDEN, 2026-11-26; branch `m8-round6-golden` on origin/main 6e48a02f, before the round's DECIDE and CORE branches merge; task 14.3):

| Item | Result | Evidence | Holds | Owner of what is open |
|---|---|---|---|---|
| Golden suite as CI runs it (`replay.py`, deviations honoured) | SCHEM: 15 pass, 0 fail, 1 skip, 25 deviation | local replay of the 41 SCHEM cases; ci.yml run 45865084980 (99c1d1c1): `golden: 1030 pass, 0 fail, 0 skip, 147 deviation` on `linux-x64-gcc-11` (job 140065890228), `linux-arm64-gcc` (140065890326) and `macos-arm64-xcode-oldest` (140065890487) | yes | — |
| Golden suite at the exit (`replay.py --milestone M8`) | SCHEM: 15 pass, 23 fail, 1 skip (SCHEM-LVS-01: `sky130A.tech` not fetched locally), 2 deviation (SCHEM-PR-05 by Q-SCHEM-30, SCHEM-SIM-02 deferred to M9) | local replay; the failing outputs are the `deferred = "M8"` entries of the SCHEM block of `tests/golden/deviations.toml` | no | see the blocker rows |
| Blocker: diagnostics text in `stderr.txt` (NL-02, 03, 06, 09, 10, 11, 12, 13, 14, 16, 18, 20, 22, RT-02, RT-06) | Hefesto's coded `SCHEM-*` warnings against xschem's ERC and loader lines | Q-SCHEM-60 (approved 2026-11-27, option (a); see the round-7 tables) | no | the user (decision), then GOLDEN or CORE |
| Blocker: `xschem netlist` result after a failed run (NL-22 stdout, SIM-03) | xschem returns `1` and goes on, Hefesto raises | Q-SCHEM-61 (approved 2026-11-27, option (a); see the round-7 tables) | no | the user, then DECIDE and CMD |
| Blocker: `xschem get_tok` third argument (PR-01) | Hefesto raises `wrong number of arguments` | Q-SCHEM-62 (approved 2026-11-27, option (a); see the round-7 tables) | no | the user, then DECIDE and CMD |
| Blocker: `xschem get wires/instances`, `clear`, `instance`, `copy`, `paste` (PR-02, PR-04, RT-06 stdout) and the undriven-node check (NL-09, NL-10 exit status) | not in the specs on main | DECIDE rows of round 6 | no | DECIDE (round 6), CORE (round 7) |
| Blocker: symbol generators (NL-05, NL-21, NL-23) | R3 of `test_generators.sch` gets R2's generated symbol; generator stderr dropped | `schem_cases.PENDING` | no | CORE |
| Blocker: netlister (NL-05, NL-21) | NL-05: one empty line in a subcircuit's `user architecture code` block where xschem writes two, none before the closing marker after the last `device_model`; NL-21: flat mode prefixes the tokens of quoted expressions and the model name with the instance path, and `top-flat.spice` differs from xschem's | `schem_cases.PENDING` | no | CORE (NETLIST) |
| Blocker: SCHEM-RT-05 embedded block of an `embed=true` instance | (updated 2026-11-27) with CORE merged the block is written, but its content differs from xschem's: `%<name>` pin texts and layer-7 arrows, no `@lab` texts or pin polygons of the placed `ipin`/`opin`, two blanks before `}` in the pin boxes | `schem_cases.PENDING`, task 14.3 round-6 integration note | no | DECIDE (round 7, spec), then CORE |
| Blocker: SCHEM-PR-05 replay (`XSCHEM_LIBRARY_PATH` in the project interpreter) | `can't read "XSCHEM_LIBRARY_PATH"` | CORE item e of round 6; then Q-SCHEM-30 covers its streams | no | CORE |
| Blocker: SCHEM-SIM-03 | `xschem descend` returns `.x1.` where xschem returns `1`; `xschem resolved_net` is not in the spec; `xschem netlist` raises (Q-SCHEM-61) | `schem_cases.PENDING` | no | SIMINT and DECIDE |
| Coverage of the six capabilities | file-format 20/20, symbols-and-libraries 17/17, netlisting 23/23, editing 16/16, command 1/1, simulation-integration 3/3 | `check_requirement_coverage.py --capability <c>` | yes | — |
| Three-platform identity (D20, task 8.6) | `PDK example netlists have the committed digests` passed (not skipped, xschem sets restored) on `linux-x64-gcc-11`, `linux-arm64-gcc`, `macos-arm64-xcode-oldest`; `cross-platform determinism` passed | ci.yml run 45818476042 (jobs 139904376782, 139904376556, 139904376621, 139964123901); again in run 45865084980 (jobs 140065890228, 140065890326, 140065890487), whose SCHEM golden outputs are byte-identical on the three legs; its `cross-platform determinism` job (140108250406) fails only because the reference leg `linux-x64-gcc-latest` does not restore the xschem sets, so the 6 PDK-input SCHEM cases that now pass are "unexpected" there (ci.yml fix: `xschem: true` on that leg) | yes (updated 2026-11-27: the ci.yml fix is applied, `xschem: true` on the reference leg; the determinism job lets only the legs without the xschem sets skip the PDK-input cases, and fails when the reference or an `xschem` leg lacks them) | — |
| Both-mode tests | the compat branch points of `schem/file/reader.cpp`, `schem/net/expr.cpp` and `schem/net/definitions.cpp` are tested with `xschem-compat` ON and OFF (`tests/unit/schem/net/expr_test.cpp`, `postprocess_test.cpp`, `netlist_test.cpp`, `file/version_test.cpp`); `compat_isolation_test.cpp` for layout output | unit tests in the CI legs above | yes | — |
| Security sign-off (D14) | signed off 2026-11-25 (row above) | CI runs 45549311734, 45613328729 | yes | — |
| `check_cleanroom.py` | `check_cleanroom: clean` | local, 2026-11-26 | yes | — |
| `openspec validate --all --strict` | 179 passed, 0 failed | local, 2026-11-26 | yes | — |
| `check_milestone_readiness.py --milestone M8` | (updated 2026-11-27) 5 blocking: proposed Q-SCHEM-52, 53, 54, 66, 67; Q-SCHEM-34..37 are resolved (round-7 integration: all five approved 2026-11-27; 1 blocking, proposed Q-SCHEM-68) | local, branch `m8-round6` after the review fix (66 and 67 are now cited by `schematic-editing`) | no | the user |
| Gate G1 (outside reviewer of `cleanroom.md`, second spec signature) | signatures of 2026-11-20 recorded in tasks 1.1 and 1.2 | `tasks.md` | recorded | the user |

M8 exit table (round 7, CMD/GOLDEN, 2026-11-27; branch `m8-round7-cmd-golden` on origin/main a46823b8, before the round's DECIDE and CORE branches merge; task 14.3). Rows not listed keep their round-6 result (coverage, three-platform identity, both-mode tests, security sign-off):

| Item | Result | Evidence | Holds | Owner of what is open |
|---|---|---|---|---|
| Golden suite as CI runs it (`replay.py`, deviations honoured) | SCHEM locally: 11 pass, 0 fail, 17 skip (xschem PDK sets not fetched locally), 14 deviation; in CI SCHEM-SIM-02 also replays (`xschem get instances`) and joins `REPLAYED` | local replay of the 42 SCHEM cases (macOS, -Werror macos-debug `hefesto-cli`); ci.yml run 46050376444 on the branch: `golden: 1051 pass, 0 fail, 0 skip, 189 deviation` on `linux-x64-gcc-11` (job 140680151232), unit and golden tests 100 % on the legs | yes | — |
| Golden suite at the exit (`replay.py --milestone M8`) | SCHEM: 11 pass, 6 fail (NL-14, PR-02, PR-04, PR-05, RT-05, SIM-03), 17 skip, 8 deviation; in CI also NL-09/10 (`exitcode.txt`) until CORE's driver check merges | local replay | no | see the blocker rows |
| Q-SCHEM-60 (`stderr.txt` diagnostics) | approved 2026-11-27 (a): `stderr.txt` of NL-02, 03, 06, 09, 10, 11, 12, 13, 14, 16, 18, 20, 22, RT-02, RT-06 is a decided deviation (`schem_cases.DECIDED`); `deviations.py` now keeps outputs named in `deferred_outputs` due at the exit even in a decided entry | `tests/golden/deviations.toml` SCHEM block (regenerated by `--deviations`), `tools/golden/tests/test_deviations.py` | yes | — |
| Q-SCHEM-61 (`xschem netlist` after a failed run) | implemented: ON returns 1, writes the file, exit status 10; OFF raises; SCHEM-NL-22 replays (stdout `netlist 1`, exit 10); success value pinned by new case SCHEM-CMD-02 (`netlist 0`), which replays | capture run 46041027748; `xschem_command_test.cpp` (one case per mode) | yes | — |
| Q-SCHEM-62 (`get_tok` third argument) | implemented, both modes; SCHEM-PR-01 replays | `xschem_command_test.cpp` | yes | — |
| `xschem get instances/wires`, `clear`, `instance`, `copy`, `paste`, `saveas`, `getprop` errors (PR-02, PR-04, RT-06) | implemented; SCHEM-RT-06 replays (stdout `wires 1`/`instances 1`, `bad.sch`) | `xschem_command_test.cpp` scenarios "Place, copy and paste from Tcl", "Instance addressed by index", "Counts and saveas after a malformed file", "clear without force in a headless run" | yes | — |
| Blocker: SCHEM-PR-02 | the empty `untitled.sch` of `xschem clear` has no library search path; with the system devices folder on the path the output equals the capture (local check) | `schem_cases.PENDING` | no | whoever implements Q-SCHEM-52 (a) (default search path without an `xschemrc`), then GOLDEN moves PR-02 to `REPLAYED` |
| Blocker: SCHEM-PR-04 | `xschem translate` of `@@P` is empty (xschem: `net1`): no per-pin net source in the `xschem` command (`schematic net` is CORE-NOTIMPL) | `schem_cases.PENDING` | no | EDIT/CMD (a connectivity entry point reachable from CMD) |
| Blocker: SCHEM-NL-09, NL-10 (`exitcode.txt`) | the CMD exit path is in place (`schematic netlist`/`check` raise SCHEM-CMD-005, `hefesto-cli --netlist` exits 10 when the run fails); the driver check itself is CORE's | CORE branch `m8-round7-core` | no | CORE, then GOLDEN drops the `REPLAYED_OPEN` rows |
| Blocker: SCHEM-NL-14 (`stdout.txt`) | xschem prints `has_included_subcircuit: error opening file ...` on stdout, Hefesto a coded diagnostic on stderr; not covered by Q-SCHEM-60 (stderr only) | `schem_cases.REPLAYED_OPEN` | no | DECIDE (which stream), then CORE or GOLDEN |
| Blockers kept from round 6 | NL-05, NL-21, NL-23 (CORE generators, netlister), RT-05 (embedded block, DECIDE round 7 then CORE), PR-05 (`XSCHEM_LIBRARY_PATH`, round 8), SIM-03 (`descend` value, `resolved_net`, round 8) | `schem_cases.PENDING` | no | CORE, DECIDE, SIMINT |
| `check_cleanroom.py` | `check_cleanroom: clean` | local, 2026-11-27 | yes | — |
| `openspec validate --all --strict` | 179 passed, 0 failed | local, 2026-11-27 | yes | — |
| `check_requirement_coverage.py --capability schematic-command` | 1/1 covered | local, 2026-11-27 | yes | — |
| `check_milestone_readiness.py --milestone M8` | 5 blocking (Q-SCHEM-52, 53, 54, 66, 67 unresolved in `SCHEM.md` until DECIDE's round-7 branch records the approvals of 2026-11-27) | local, 2026-11-27 | no | DECIDE |
| Gate G1 (outside reviewer of `cleanroom.md`, second spec signature) | signatures of 2026-11-20 recorded in tasks 1.1 and 1.2 | `tasks.md` | recorded | the user |

M8 exit table (round 7, INTEGRATION, 2026-11-27; branch `m8-round7` = DECIDE + CORE + CMD-GOLDEN + SHELL on origin/main a46823b8, plus the Q-SCHEM-52 no-`xschemrc` path in `schem/cmd/document_options.cpp`). Rows not listed keep their round-7 CMD/GOLDEN result:

| Item | Result | Evidence | Holds | Owner of what is open |
|---|---|---|---|---|
| Golden suite as CI runs it | SCHEM locally: 12 pass, 0 fail, 17 skip (xschem PDK sets not fetched locally), 13 deviation | local replay (macOS, -Werror macos-debug `hefesto-cli`); CI on PR #139: run 46077454603 passed every test leg after the "CI netlist check" fixture fix (8a1d866d); its `cross-platform determinism` job found SCHEM-PR-05 `stdout.txt` differing between Linux and macOS (`abs_sym_path` of `//lib//./x.sym`), fixed in 7ba4b807 | yes | — |
| Golden suite at the exit (`replay.py --milestone M8`) | SCHEM locally: 12 pass, 4 fail (NL-14 stdout, PR-04, RT-05, SIM-03), 17 skip, 9 deviation; NL-05, NL-21, NL-23 need the PDK sets (CI) and stay `PENDING` | local replay | no | rows below |
| SCHEM-NL-09, NL-10 | CORE's net driver check fails the run (exit 10, Q-SCHEM-53 (a)); only `stderr.txt` differs, covered by Q-SCHEM-60; the `REPLAYED_OPEN` rows are dropped | `driver_check_test.cpp`, `pdk_conventions_test.cpp` (gf180 scenario) | yes (CI PDK legs confirm) | — |
| SCHEM-PR-02 | replays: `schematic new` of an untitled document in a session with no search path takes the working folder's, and a folder with no `xschemrc` gives the system devices library (Q-SCHEM-52 (a)) | `session_environment_test.cpp` "Default search path without an xschemrc" (both modes), "Default search path of an untitled document" | yes | — |
| SCHEM-PR-05 | replays: `XSCHEM_LIBRARY_PATH` is defined in the project interpreter (the Q-SCHEM-52 default, then the case's `xschemrc`); `stdout.txt`/`stderr.txt` stay the Q-SCHEM-30 decided deviation. The spec's "Script sets the search path" (a script that sets the variable changes the session path) is not implemented | `schem_cases.REPLAYED`, `DECIDED` | yes (replay); spec scenario open (round 8) | CMD |
| SCHEM-PR-04 | `@@P` empty (no per-pin net source in the `xschem` command) | `schem_cases.PENDING` | no | EDIT/CMD (round 8) |
| SCHEM-NL-14 | `has_included_subcircuit` message stream (stdout in xschem) | `REPLAYED_OPEN` | no | DECIDE (stream ruling), round 8 |
| SCHEM-RT-05, SIM-03 | specified by DECIDE in round 7; implementation round 8 | `schem_cases.PENDING` | no | CORE, CMD/SIMINT |
| SCHEM-NL-05, NL-21, NL-23 | NL-21: quoted expressions are one field, model names unprefixed, exit status matches; the remaining gain_stage-flat.spice blank and top-flat.spice structure are round 8. NL-05: two LF rules the spec does not state. NL-23: the capture shows xschem substituting `@` tokens into generator arguments, against Q-SCHEM-54's premise | `schem_cases.PENDING`; CORE notes on tasks 7.1, 8.4, 8.5 | no | DECIDE (spec issues), then CORE |
| `check_milestone_readiness.py --milestone M8` | 1 blocking: proposed Q-SCHEM-68 | local, 2026-11-27 | no | the user |
| `openspec validate --all --strict`, `check_cleanroom.py` | 179 passed; clean | local, 2026-11-27 | yes | — |
| Coverage (`schematic-command`, `schematic-symbols-and-libraries`) | 1/1, 17/17 | `check_requirement_coverage.py` | yes | — |
| Gate G1 | open as far as the round knows | tasks 1.1, 1.2 | no | the user |

M8 exit table (round 8, CMD/GOLDEN, 2026-11-28; branch `m8-round8-cmd` on origin/main 8afa07cc, before the round's DECIDE, CORE and SHELL branches merge; task 14.3). Rows not listed keep their round-7 integration result. Q-SCHEM-68 (approved 2026-11-28) moves the property text view and the global-property dialogs past M8; no row of these tables names them, so none is dropped:

| Item | Result | Evidence | Holds | Owner of what is open |
|---|---|---|---|---|
| Golden suite as CI runs it (`replay.py`, deviations honoured) | all areas locally: 882 pass, 0 fail, 282 skip (PDK, Magic and xschem-set inputs not fetched locally), 162 deviation; SCHEM: 13 pass, 0 fail, 17 skip, 12 deviation | local replay (macOS, -Werror macos-debug `hefesto-cli`) | yes (CI on the integration PR confirms the PDK legs) | — |
| Golden suite at the exit (`replay.py --milestone M8`) | SCHEM locally: 13 pass, 2 fail (NL-14 `stdout.txt`, RT-05), 17 skip, 10 deviation; PR-04 now passes, SIM-03 replays with only the Q-SCHEM-60 `stderr.txt` deviation | local replay | no | rows below |
| SCHEM-PR-04 | replays: `xschem translate` of `@@<pin>` gives the net on the pin (`net1`), through `schem::pin_net` (SIMINT, `schem/sim/vector_name.cpp`) on the level's connectivity | `xschem_hierarchy_test.cpp` "xschem translate gives the net of a pin" (both modes); `schem_cases.REPLAYED` | yes | — |
| SCHEM-SIM-03 | replays: `xschem descend` returns `1`/`0` without raising, `xschem resolved_net [<net>]` gives the topmost name (`x1.MID`, `IN`, `OUT`); `stderr.txt` holds Hefesto's coded diagnostics and is added to the Q-SCHEM-60 decided cases | `xschem_hierarchy_test.cpp` "Descend result and resolved nets", "Descend with nothing selected", "xschem descend gives 0 without raising when it cannot descend", "resolved_net of the selection"; `schem_cases.REPLAYED`, `DIAG_CASES` | yes | — |
| SCHEM-PR-05 scenario "Script sets the search path" | implemented: a script's `XSCHEM_LIBRARY_PATH` rebuilds the session's search path before the next lookup (`schematic`, `abs_sym_path`, `rel_sym_path`, `xschem translate`); `schematic path set`/`prepend` publish the variable | `library_path_script_test.cpp` (3 cases) | yes | — |
| Q-SCHEM-71 (plain `quit` after a failed `xschem netlist`) | implemented, both modes: `QuitRequest::status_given`, `ScriptSession::exit_status_given`; OFF's caught `xschem netlist` error also leaves status 10; `quit <n>` (0 included) is used as given by `hefesto-cli` | `quit_policy_test.cpp` (3 cases), `cli_test.cpp` "plain quit after a failed xschem netlist keeps exit status 10" (one section per mode), `xschem_command_test.cpp` "xschem netlist after a run that reports an error" | yes | — |
| Q-SCHEM-72 (editor attached) | core side implemented: `ScriptSession::editor_attached` and `editor_hooks` (`ask`, `save_file`, `paste_at_pointer`), `CommandContext::editor_attached()`; the desktop's `CoreSession` sets the flag and installs `ask` and `save_file` (`core_command_sink.cpp`); `pdk_job`'s session stays without an editor. The desktop's interactive Paste hook is not installed yet, so `xschem paste` with no point in the editor raises `SCHEM-CMD-010` "the editor cannot start a paste" | `xschem_editor_test.cpp` (6 cases, fake hooks, both modes where they differ) | partly | SHELL (install `paste_at_pointer` from `SchematicView`) |
| Q-SCHEM-69 (`saveas` kind word) | test on a symbol document, both modes | `xschem_command_test.cpp` "saveas kind word changes nothing", "saveas with the symbol word" | yes | — |
| Driver report on stderr (task 8.5 open item) | `schematic netlist`/`xschem netlist` print `driver_report_text` on the process's stderr after a failed headless run with `xschem-compat` ON (`ScriptSession::write_stderr`, set by `hefesto-cli`); OFF only the coded diagnostics | `cli_test.cpp` "a failed headless netlist run prints the driver report on stderr with xschem-compat ON" | yes | — |
| SCHEM-NL-14 (`stdout.txt`) | the stream ruling (stdout with `xschem-compat` ON) is written by DECIDE, but the netlister does not open a `spice_sym_def` `.include` file, so there is no diagnostic for CMD to map; Hefesto would name `/work/input/x.spice` where xschem names `/work/x.spice` (proposed Q-SCHEM-74) | `schem_cases.REPLAYED_OPEN` | no | CORE (step 4 of "Subcircuit definitions" with a coded warning carrying the path and the reason), then CMD; the user (Q-SCHEM-74) |
| SCHEM-RT-05, NL-05, NL-21 | not moved: fixed on branch `m8-round8-core` | `schem_cases.PENDING` | no | CORE, then integration moves them |
| SCHEM-NL-23 | waits on proposed Q-SCHEM-73 | `schem_cases.PENDING` | no | the user |
| `check_cleanroom.py` | `check_cleanroom: clean` | local, 2026-11-28 | yes | — |
| `openspec validate --all --strict` | 179 passed, 0 failed | local, 2026-11-28 | yes | — |
| `check_milestone_readiness.py --milestone M8` | 1 blocking: Q-SCHEM-68 unresolved in `SCHEM.md` on this branch (DECIDE's `m8-round8-decide` records it approved) | local, 2026-11-28 | no (until DECIDE merges) | integration |
| `check_requirement_coverage.py` | `schematic-command` 1/1, `schematic-simulation-integration` 4/4 (3 deferred to M9) | local, 2026-11-28 | yes | — |
| Gate G1 (outside reviewer of `cleanroom.md`, second spec signature) | not reachable by the round | tasks 1.1, 1.2 | no | the user |

M8 exit table (round 8 integration, 2026-11-28; branch `m8-round8`: DECIDE, CMD, CORE and SHELL merged on origin/main 8afa07cc; local results on macOS with a -Werror macos-debug build; CI on PR #142 head 0b0162ce: ci.yml run 46190335089 green on every leg, including the golden and PDK legs, cross-platform determinism and the Schematic-tab captures (tab, selection, field, pan, netlist and keys ok on Linux and macOS); perf.yml 46190335053 and openspec 46190335100 green). It replaces the round-8 CMD table above where they differ:

| Item | Result | Evidence | Holds | Owner of what is open |
|---|---|---|---|---|
| Golden suite as CI runs it (`replay.py`, deviations honoured) | SCHEM locally: 14 pass, 0 fail, 17 skip (xschem PDK sets not fetched locally), 11 deviation; the full local run before RT-05 moved: 882 pass, 1 fail (RT-05 matched while still listed as deferred), 282 skip, 161 deviation | local replay | yes (the CI golden and PDK legs confirm the 17 skipped SCHEM cases) | — |
| Golden suite at the exit (`replay.py --milestone M8`) | SCHEM locally: 14 pass, 1 fail (SCHEM-NL-14 `stdout.txt`), 17 skip, 10 deviation | local replay | no | rows below |
| SCHEM-RT-05 | replays in both modes; moved to `schem_cases.REPLAYED`, its deviation entry removed | `schematic_symbol_test.cpp` "Embedded schematic used as symbol"; local replay | yes | — |
| SCHEM-NL-05 | the LF rules are in (unit tests pass); replayed locally with the sky130 set, `top.spice` first differs at the generators (line 5023); four sky130 netlist digests changed with the LF rules and were updated from CI (identical on three platforms) | `netlist_test.cpp` LF tests; `schem_cases.PENDING` | no | the user (proposed Q-SCHEM-73), then CORE |
| SCHEM-NL-21 | flat-mode fields, controlling sources, V(...) nodes and the ON blank removal are in (unit tests pass); replayed locally with the sky130 set, `top-flat.spice` still differs (first: an unexpected device `vd1_x1`), so the case stays pending | `netlist_test.cpp` flat tests; `schem_cases.PENDING` | no | CORE (round 9) |
| SCHEM-NL-14 (`stdout.txt`) | the netlister does not open the `spice_sym_def` `.include` file ("Included subcircuit pin order", round-8 spec) | `schem_cases.REPLAYED_OPEN` | no | CORE (round 9) and the user (proposed Q-SCHEM-74) |
| SCHEM-NL-23 | waits on proposed Q-SCHEM-73 | `schem_cases.PENDING` | no | the user |
| Q-SCHEM-68 | recorded approved; the text view and the global-property dialogs are not exit items | `SCHEM.md`, decision table | yes | — |
| Q-SCHEM-69, -70, -71 | tested as in the CMD table; Q-SCHEM-70's tests cite it | `xschem_command_test.cpp`, `driver_check_test.cpp`, `quit_policy_test.cpp`, `cli_test.cpp` | yes | — |
| Q-SCHEM-72 (editor attached) | complete: the desktop also installs `paste_at_pointer` (`SchematicView::install_paste_hook`, queued after the running command) | `xschem_editor_test.cpp` (6 cases), `schematic_input_test.cpp` (`paste_point`); desktop code compiled by the CI desktop legs | yes (once the CI desktop legs compile it) | — |
| `schematic snap/layer/cut/break/trim/attach` | the option rows reach EDIT's handlers | `schematic_command_test.cpp` "schematic snap, layer, cut, break, trim and attach reach their handlers" | yes | — |
| Generator standard error (round-8 spec, "Symbol generators") | not implemented | — | no | CORE (round 9) |
| Schematic-tab conformance rows | pan/zoom, net highlighting, properties rows, value edit and the netlist card pass on Linux and macOS (CI runs 46157889301, 46173062888); the DESIGN-redraw rows and the key-binding sheet row are open | `docs/design/m8-ui-conformance.md` | no | the user (move the redraw rows past M8), SHELL (key sheet) |
| Tasks | ticked this round: 7.1, 7.2, 9.2; open: 7.4, 8.4, 8.5, 10.1, 10.2, 13.2, 14.3 | `tasks.md` | no | per task |
| `check_milestone_readiness.py --milestone M8` | `M8: ready` (0 blocking); Q-SCHEM-73 and -74 are proposed and cited by no SHALL | local | yes | — |
| `openspec validate --all --strict` | 179 passed, 0 failed | local | yes | — |
| `check_cleanroom.py` | clean | local | yes | — |
| `check_requirement_coverage.py` (schematic-command, -editing, -file-format, -netlisting, -simulation-integration, -symbols-and-libraries, app-startup) | 92/92 (3 deferred to M9) | local | yes | — |
| Gate G1 (outside reviewer of `cleanroom.md`, second spec signature; also the round-8 paraphrase review's second signature) | open | tasks 1.1, 1.2 | no | the user |

The exit does not pass this round, so `m8-schematic` is not archived.

M8 exit table (round 9 CMD, 2026-11-28; branch `m8-round9-cmd` on origin/main 070c3c8c, before the round's CORE, SHELL and DECIDE branches merge; local results on macOS with a -Werror macos-debug build; CI: ci.yml run 46223399395 on the branch head fe3b1a3e, green on all 18 jobs). Rows not listed keep their round-8 integration result; integration re-runs the check after merging:

| Item | Result | Evidence | Holds | Owner of what is open |
|---|---|---|---|---|
| Golden suite as CI runs it (`replay.py`, deviations honoured) | SCHEM locally: 14 pass, 0 fail, 17 skip (xschem PDK sets not fetched locally), 11 deviation | local replay | yes (the CI golden and PDK legs confirm the 17 skipped SCHEM cases) | — |
| Golden suite at the exit (`replay.py --milestone M8`) | SCHEM locally: 14 pass, 1 fail (SCHEM-NL-14 `stdout.txt`), 17 skip, 10 deviation | local replay | no | rows below |
| SCHEM-NL-14 (`stdout.txt`) | no line printed yet (the included-file lookup is CORE's, branch `m8-round9-core`); the Q-SCHEM-74 (a) deviation entry and the `schem_cases` change that moves the case out of `REPLAYED_OPEN` are prepared, not committed | `schem_cases.REPLAYED_OPEN` | no | CORE (round 9) and the user (proposed Q-SCHEM-74) |
| SCHEM-NL-05, SCHEM-NL-23 | unchanged by CMD; wait on proposed Q-SCHEM-73 | `schem_cases.PENDING` | no | the user, then CORE |
| SCHEM-NL-21 | unchanged by CMD | `schem_cases.PENDING` | no | CORE (round 9) |
| `xschem search`, `selected_set rect\|text`, `set header_text`, `setprop rect` (task 10.2) | implemented; the EDIT steps `setprop box` and `setprop schematic <text>` record one undo step, none when nothing changes | `xschem_command_test.cpp`, `box_header_nets_test.cpp` | yes | — |
| `schematic nets`, `net`, `export svg` (task 10.1) | implemented; `export pdf\|png` answer CORE-NOTIMPL-007 (no headless renderer in the CMD/EDIT area); `simulate`, `annotate`, `probe` answer CORE-NOTIMPL-007 | `box_header_nets_test.cpp`, `export_test.cpp`, `schematic_command_test.cpp` | no | the user (pdf/png past M8 or a renderer owner; the M9 rows of the subcommand table), DECIDE (spec rows) |
| Q-SCHEM-75 (proposed) | implemented as (a), exit 10; its CLI test passes | `cli_test.cpp` "an uncaught failed xschem netlist with xschem-compat OFF exits 10" | yes | the user (approval) |
| Generator standard error, Schematic-tab DESIGN-redraw and key-sheet rows | not in CMD's area | — | no | CORE (7.4), SHELL (13.2) |
| Tasks | ticked this round (CMD): 10.2; open: 7.4, 8.4, 8.5, 10.1, 13.2, 14.3 | `tasks.md` | no | per task |
| `check_milestone_readiness.py --milestone M8` | `M8: ready` | local | yes | — |
| `openspec validate --all --strict` | 179 passed, 0 failed | local | yes | — |
| `check_cleanroom.py` | clean | local | yes | — |
| `check_requirement_coverage.py` (schematic-command, -editing, -file-format, -netlisting, -simulation-integration, -symbols-and-libraries, app-startup) | 92/92 (3 deferred to M9) | local | yes | — |
| Gate G1 (outside reviewer of `cleanroom.md`, second spec signature) | open | tasks 1.1, 1.2 | no | the user |

The exit does not pass at the round-9 CMD check, so `m8-schematic` is not archived; Gate G1 stays the user's.

M8 exit table (round 9 integration, 2026-11-29; branch `m8-round9`: CORE, CMD, SHELL and DECIDE merged on origin/main 45d958a7, plus the integration fixes (headless netlister stdout, generator stderr raw channel, M9 option message, SCHEM-NL-21 replayed); PR #146; local results on macOS with a -Werror macos-debug build of the cmd and cli tests; CI: ci.yml run 46246012995 on head aa36502b (green on every job, including the xschem golden legs, fuzz, ASan, TSan and the Schematic-tab captures on Linux and macOS), perf.yml 46246012968 and openspec-validate 46246012975 green; the branch runs: CORE ci.yml 46224108422, CMD ci.yml 46223399395, SHELL ci.yml 46238234081 (green but for the fuzz_sim_raw crash in the M9 area), DECIDE openspec-validate 46219360089, all green). It replaces the round-9 CMD table above where they differ:

| Item | Result | Evidence | Holds | Owner of what is open |
|---|---|---|---|---|
| Golden suite as CI runs it (`replay.py`, deviations honoured) | SCHEM locally: 14 pass, 0 fail, 17 skip (xschem PDK sets not fetched locally), 11 deviation; CI xschem legs (linux-x64-gcc-11): 1059 pass, 0 fail, 2 skip, 265 deviation over every area; the PDK cases NL-05, NL-14, NL-21 and NL-23 replay there as documented deviations | local replay; CI golden and PDK legs | yes | — |
| Golden suite at the exit (`replay.py --milestone M8`) | SCHEM locally: 14 pass, 1 fail (SCHEM-NL-14 `stdout.txt`, only the folder `/work/input/x.spice` against `/work/x.spice`), 17 skip, 10 deviation | local replay | no | rows below |
| SCHEM-NL-21 | replayed: netlist files, stdout and exit status compared; `stderr.txt` open (`schem_cases.REPLAYED_OPEN`, round-9 fix pass): besides the coded diagnostics of approved Q-SCHEM-60 it holds the raw generator line `tier node=@lab\` of proposed Q-SCHEM-73, so NL-21 left `DIAG_CASES`; flat root per SR9-1 (proposed; since the fix pass ON writes only the first comment line, the root body and `.end`) | `schem_cases.REPLAYED`; `netlist_test.cpp` "flat netlist: a subcircuit named like the top cell", "Subcircuit named like the top becomes the root", "... with xschem-compat OFF", "Flat netlist keeps only the root body"; CI PDK leg | no (CI run 46246012995: only `stderr.txt` differs) | the user (Q-SCHEM-73, SR9-1) |
| SCHEM-NL-14 (`stdout.txt`) | the line is printed (headless `schematic netlist`/`xschem netlist`); it differs only by the folder, proposed Q-SCHEM-74; the deviation change is prepared in the decision table ("Prepared amendments", Q-SCHEM-74 item 3, in-repo since the round-9 fix pass), not applied | `cli_test.cpp` "a headless netlist run prints the included-subcircuit line on stdout with xschem-compat ON"; `schem_cases.REPLAYED_OPEN` | no | the user (Q-SCHEM-74) |
| SCHEM-NL-05, SCHEM-NL-23 | ready behind `schem::kSubstituteGeneratorTokens` (lib/generator.hpp); with it set a local sky130 replay matches both netlists. Round-9 fix pass: until then only the netlister substituted, so the flip was not one line; now every per-instance resolve site (canvas, worker cache, SVG export, `xschem translate`/`search`, editing) goes through `schem::instance_lookup_reference`, and `@symname`, `@symref` and the definition entry come from the looked-up reference. The flip is the constant, the prepared spec text, the test updates listed in the decision table and 2 sky130 digest rows from CI | `schem_cases.PENDING`; `generator_test.cpp` "instance lookup reference follows the Q-SCHEM-73 switch" | no | the user (Q-SCHEM-73), then CORE |
| Generator standard error (task 7.4, SR9-2) | implemented; a headless ON run copies the text as written, OFF and editor runs give SCHEM-LIB-013; round-9 fix pass: empty lines are no longer reported (OFF) and the warnings stop at 1,000 lines per run (`kMaxGeneratorStderrLines`, standing-rule limit) | `generator_test.cpp` (6 cases: "Generator writes on stderr", "Generator stderr without a final line feed", "Failing generator keeps its stderr", "Generator stderr warnings are limited per run", the output bound, no raw channel), `cli_test.cpp` "a headless run copies a generator's stderr as written with xschem-compat ON" | yes | the user (SR9-2, SR9-3 confirmation) |
| `schematic simulate`, `annotate`, `probe` | fail with `not implemented yet: schematic <option> (M9)` in both modes | `schematic_command_test.cpp` "Simulator options before M9" | yes | the user (Q-SCHEM-77 for the code after the exit) |
| `schematic export pdf\|png` | CORE-NOTIMPL-007 (no renderer in the M8 areas); svg done | `export_test.cpp` | no | the user (SR9-9: past M8 or a renderer owner) |
| Schematic-tab conformance rows (13.2) | DESIGN redraw done (board `Schematic.dc.html`, renders `schematic-m8.png`, `-light`); key sheet, selection mark, breadcrumb and messages rows pass on Linux and macOS (CI runs 46219518648, 46224672494, 46235084181, 46238234081); open: rotated canvas text, drag-to-place, wire picking, captures of ascend and most keys | `docs/design/m8-ui-conformance.md` "Round 9" | no | SHELL |
| Tasks | ticked this round: 10.2 (CMD), 8.5 (integration); open: 7.4, 8.4, 10.1, 13.2, 14.3 | `tasks.md` | no | per task |
| `check_milestone_readiness.py --milestone M8` | `M8: ready` | local | yes | — |
| `openspec validate --all --strict` | 179 passed, 0 failed | local; openspec-validate on the PR | yes | — |
| `check_cleanroom.py` | clean | local | yes | — |
| `check_requirement_coverage.py` (schematic-command, -editing, -file-format, -netlisting, -simulation-integration, -symbols-and-libraries, app-startup) | 92/92 | local | yes | — |
| Gate G1 (outside reviewer of `cleanroom.md`, second spec signature; also the round-8 and round-9 paraphrase reviews' second signature) | open | tasks 1.1, 1.2 | no | the user |

The exit does not pass this round, so `m8-schematic` is not archived; Gate G1 stays the user's.

Round-9 fix pass (2026-11-29, review of PR #146): with `xschem-compat` ON the flat netlist now writes only the first comment line, the root body and `.end` (it kept the header code, the commented top line, `**.ends`, `.GLOBAL` and the closing user code: SR9-1 had been built as its alternative); generator stderr with OFF skips empty lines and stops at 1,000 warnings per run (new standing-rule limit); SCHEM-NL-21's `stderr.txt` is open in `REPLAYED_OPEN` on proposed Q-SCHEM-73 instead of being covered by Q-SCHEM-60; the Q-SCHEM-73 lookup goes through `instance_lookup_reference` at every per-instance resolve site; `xschem search` changes the selection and the highlights only through `schematic select` (new form `select box`) and `schematic hilight` (new form `hilight wire`), proposed SR9-11; `xschem selected_set` quotes a name braces cannot hold; the two Q-SCHEM-73 tests carry `[req:]` tags; ownership row 69 records the SHELL edits of `main_window.cpp`.


M8 exit table (round 10 integration, 2026-11-29; branch `m8-round10`: DECIDE, CORE-GOLDEN, CMD-EDIT and SHELL merged on origin/main 49727a3f, plus the integration items (Q-SCHEM-79 heading for SCHEM-NL-23 `stderr.txt`, the `xschem select` index note in the spec, the export pdf|png test named after its scenario); PR #150; local results on macOS with a -Werror macos-debug build of the cli, core, schem and shell-schematic tests; CI: ci.yml run 46335092964 on head 02d8f2bf (success on every job), perf.yml 46335092973 (success) and openspec-validate 46335092963 (success); the branch runs: CORE-GOLDEN ci.yml 46295709066 (digests from 46286845508, identical on linux-arm64-gcc, linux-x64-gcc-11 and macos-arm64-xcode-oldest), CMD-EDIT ci.yml 46287340223, SHELL ci.yml 46295209953 and 46325962819 (Schematic-tab captures), DECIDE openspec-validate 46287044650 (failed only on the stale specs index, regenerated here)). It replaces the round-9 integration table above where they differ:

| Item | Result | Evidence | Holds | Owner of what is open |
|---|---|---|---|---|
| Golden suite as CI runs it (`replay.py`, deviations honoured) | locally all areas: 883 pass, 0 fail, 282 skip (PDK and Magic inputs not fetched locally), 161 deviation; SCHEM: 14 pass, 0 fail, 17 skip, 11 deviation; CI xschem legs replay the PDK cases (NL-05, NL-14, NL-21, NL-23 as documented deviations) | local replay; CI golden and PDK legs | yes | — |
| Golden suite at the exit (`replay.py --milestone M8`) | locally 883 pass, 0 fail; SCHEM 14 pass, 0 fail, 17 skip, 11 deviation; no SCHEM output is deferred to M8 any more (`schem_cases.PENDING` empty, `REPLAYED_OPEN` keeps only SCHEM-LVS-01's M9 outputs) | local replay; `tests/golden/deviations.toml` | yes | — |
| SCHEM-NL-05, NL-21, NL-23 | replayed since Q-SCHEM-73 (a) (approved 2026-11-29, `kSubstituteGeneratorTokens = true`); NL-05 and NL-21 differ only in the Q-SCHEM-60 diagnostics; NL-23 `stderr.txt` only in xschem's per-load repetition of the generator lines, approved deviation Q-SCHEM-79 (records SR9-2) | `schem_cases.REPLAYED`, `DECIDED`; `generator_test.cpp` "Generator arguments are substituted per instance"; `pdk_netlist_digests.txt` | yes | — |
| SCHEM-NL-14 (`stdout.txt`) | approved deviation Q-SCHEM-74 (folder of the `has_included_subcircuit` line) | `schem_cases.DECIDED` | yes | — |
| `schematic export pdf\|png` | deferred past M8 (SR9-9, user decision 2026-11-29), out of the exit; `CORE-NOTIMPL-007` "(after M8)" in both modes; svg done | `export_test.cpp` "PDF and PNG export deferred past M8" | yes (not an exit item) | later milestone (renderer owner) |
| `xschem select instance <id>` | index as for `getprop` (all digits), otherwise a name; `clear`, `fast`; result 1/0 in both modes | `xschem_command_test.cpp` "Instance selected by index" | yes | — |
| Q-SCHEM-75, -76, -77, -78 | implemented or recorded as decided (exit 10; Auto-trim after wire placement only; `CORE-NOTIMPL-007` naming M9 until the exit; change detection and the between-cells interrupt post-M8) | `cli_test.cpp`, `wire_ops_test.cpp`, `schematic_command_test.cpp`; spec notes | yes | — |
| Schematic-tab conformance rows (13.2) | done: rotated texts, wire picking, drag-to-place, ascend and crumb clicks, default keys, Copy/Paste; open only the M9 rows and the palette (Q-SCHEM-24) | `docs/design/m8-ui-conformance.md` "Round 10"; CI runs 46295209953, 46325962819 | yes | — |
| Tasks | all implementation tasks ticked (7.4, 8.4, 8.5 CORE-GOLDEN; 10.1 CMD-EDIT; 13.2 SHELL; 10.2 earlier); 14.3 open only for Gate G1 | `tasks.md` | yes | — |
| Coverage of the six capabilities and `app-startup` (`check_requirement_coverage.py`) | 92/92 (3 deferred to M9); `--milestone M8` 81/81 | local | yes | — |
| Unit, property and fuzz tests; three-platform identity; both-mode tests | ctest of cli, core, schem and shell-schematic locally green (fuzz seed targets are built in CI); CI build, ASan, TSan, fuzz and determinism legs | local; ci.yml 46335092964 | yes | — |
| Security sign-off (D14) | signed off 2026-11-25, unchanged; no new input limits this round | D21 security row | yes | — |
| `check_milestone_readiness.py --milestone M8` | `M8: ready` | local | yes | — |
| `openspec validate --all --strict` | 179 passed, 0 failed | local; openspec-validate 46335092963 (success) | yes | — |
| `check_cleanroom.py` | clean | local | yes | — |
| Gate G1 (outside reviewer of `cleanroom.md`, second spec signature; also the round-8 and round-9 paraphrase reviews' second signature) | open | tasks 1.1, 1.2 | no | the user |

Exit met except Gate G1. `m8-schematic` is not archived; Gate G1 stays the user's. At the exit, after G1: the Q-SCHEM-77 options move to `CORE-NOTIMPL-009`, and the code of `export pdf|png` after `CORE-NOTIMPL-007` retires is chosen.

M8 exit (2026-12-05). It replaces the Gate G1 row of the round-10 table:

| Item | Result | Evidence | Holds | Owner of what is open |
|---|---|---|---|---|
| Gate G1 (outside reviewer of `cleanroom.md`, second spec signature; also the round-8 and round-9 paraphrase reviews' second signature) | accepted by user decision 2026-12-05: the user confirms they are the outside process reviewer who signed the mapping table on 2026-11-20, and accepts an agent spec-team session as the second spec reviewer of the paraphrase review, including the round-8 and round-9 reviews | tasks 1.1, 1.2, 14.3; `docs/contributing/cleanroom.md` roster; `docs/decisions/m8-paraphrase-review.md` "Sign-off" | yes | — |
| Legal counsel review of the process and of the interface table | not an M8 exit item | `docs/roadmap.md` M13 | open | M13 (Desktop 1.0) |

Every M8 exit item holds; `m8-schematic` is archived. The follow-ups named above (the Q-SCHEM-77 options moving to `CORE-NOTIMPL-009`, and the code of `export pdf|png`) are code changes left for a later change.

## Area contracts

### FORMAT: `hefesto/schem/file/`
`read_document(std::string_view bytes, const ReadOptions&) -> diag::Outcome<Document>` (ReadOptions carries the file kind and `xschem_compat`); `write_document(const Document&) -> std::string`; `parse_properties(std::string_view) -> PropertyList`; `get_token`/`set_token` with xschem's update rules.

### SYMLIB: `hefesto/schem/sym/`, `hefesto/schem/lib/`, `hefesto/schem/tcl/`
`SymbolCache::resolve(Reference, const Document&) -> const Symbol&` (placeholder on failure); `SearchPath::from_xschemrc(...)`; `TclBridge::evaluate(std::string_view, const TclContext&) -> std::string` (returns `?` LF on failure); `pin_order(const Symbol&) -> std::vector<PinIndex>`.

### NETLIST: `hefesto/schem/net/`
`netlist(const Session&, const Document& top, const NetlistOptions&, const compat::CompatSettings&) -> NetlistResult` (text, diagnostics, failure flag, computed labels); `evaluate_expr(std::string_view, bool xschem_compat) -> std::string`; `expand_bus(std::string_view) -> std::vector<std::string>`.

### EDIT and CMD: `hefesto/schem/edit/`, `hefesto/schem/cmd/`
Editing operations as `cmd::Command` implementations behind `schematic`; `register_xschem_command(script::TclInterpreter&, Session&)`.

### SIMINT: `hefesto/schem/sim/`
`build_deck(const Session&, const Document& testbench) -> diag::Outcome<Deck>` for `simulation-netlist-preparation`'s `schematic` source; `vector_name(const HierPath&, std::string_view net) -> std::string`.

## Risks / Trade-offs

- **R1. Spec gaps under the clean room.** Implementers cannot look up what a spec leaves open. → The golden cases come first (G2), and spec issues go to the spec team with a turnaround target of one working day; a gap that blocks a workstream is an INTEGRATION open item.
- **R2. Paraphrase in the netlisting specs.** The post-processing requirements follow xschem's awk scripts closely. → They are reviewed first and rewritten as behaviour before NETLIST starts (D2); the goldens (SCHEM-NL-01..23) pin the behaviour independently of the wording.
- **R3. Capture surprises.** The specs were written without running xschem. → G2 comes before implementation; contradictions are spec corrections made by the spec team, not code workarounds.
- **R4. Counsel rejects the interface table.** → The library is built in M8 but ships only after the review; the fallback is the decision table's option (b) for Q-SCHEM-10 (a user-installed xschem library on desktop), which needs no code change beyond the search path.
- **R5. Tcl numeric formatting.** `ev7` and `to_eng` outputs depend on Tcl's formatting. → Fixed `tcl_precision`, C locale and computed-value tables for every PDK use.
- **R6. PDK trees differ from the pinned commits.** → Open Question 1 and digest checks.
- **R7. Security review late.** → SECURITY starts as soon as SYMLIB's sandbox paths land, not at the end.

## Migration Plan

No user data changes. The project file gains `xschem-compat` and `portable-netlist-paths`; files without them read the defaults. The Schematic tab becomes enabled.

## Open Questions

All three were decided by the user on 2026-11-13, each as option (a), the recommended one.

1. **Source of the xschem PDK data.** (Settled by task 2.1 on 2026-11-17, see D17: gf180 re-pinned to `5e4be872`.) (a) *Recommended:* install `libs.tech/xschem` from the same ciel releases as M5 and check their tree digests against the pinned PDK commits of `SCHEM.md`; if they differ, re-pin the specs and golden plan to the ciel content (one consistent PDK set); (b) fetch the pinned PDK repositories directly (exact commits, a second source to cache); (c) both, with the pinned repositories only for capture.
2. **Who draws the system-library graphics.** (a) *Recommended:* DEVLIB draws them from the interface table's pin positions and bounding boxes, with the design system's symbol style; (b) the design workstream draws them in the board first; (c) generate minimal graphics (box and pin stubs) automatically.
3. **When M8 implementation starts relative to M6 and M7.** (a) *Recommended:* follow the roadmap order: CLEANROOM, PDK, GOLDEN and SPEC (no product code) may run now; implementation starts after M7 exits; (b) start implementation as soon as G1 and G2 pass, in parallel with M6/M7, since no code depends on them; (c) start after M9 planning, so the simulation part is planned once.

## Decisions this design depends on

| Decision (approved 2026-11-13) | Option | Design sections it shapes |
|---|---|---|
| J-1 clean-room provenance | (a) two-team process, Hefesto-authored golden inputs, counsel before Desktop 1.0 | D1, D2, D3, D8, D16, D19 |
| D-21 `xschem-compat` | (a) setting, default ON, netlist line only when OFF | D5, D6, D9, D16 |
| Q-SCHEM-10 / J-3 system library | (a) redraw only PDK-used symbols, interface table with counsel sign-off | D8, D18 |
| Q-SCHEM-4 / J-4 netlisters | (a) SPICE only, records preserved | D6, D9 |
| Q-SCHEM-25 / J-5 permissions | (a) sandbox always, launchers once per document, security sign-off | D7, D14, D21 |
| Q-SCHEM-3, -12, -14, -19, -21, -22 | compat | D5, D6, D9 |
| Q-SCHEM-1, -2, -18, -20, -26, -27, -28, -29 | replicate | D6, D9, D16 |
| Q-SCHEM-15 | replicate (behavioural) | D9, D10 |
| Q-SCHEM-5, -16 | fix | D7, D9 |
| Q-SCHEM-8 | other (inventory, public-doc semantics) | D7, D18 |
| Q-SCHEM-9, -13, -24 | platform | D5, D7, D15 |
| Q-SCHEM-38 (approved 2026-11-22) | platform, option (a): `env(HOME)`/`env(PWD)` the document's folder, relative library elements against it (`SCHEM-LIB-001`), unknown `xschemrc` commands are Tcl errors except the PDK GUI-only ones; both modes | D7, D14 |
| Q-SCHEM-42 / M8-D1 (approved 2026-11-22) | platform: flat netlist stops at 64 levels or past 256 MiB, `SCHEM-NET-017`, run not failed; both modes | D9, D10, D19 |
| Q-SCHEM-40 / M8-D2 (approved 2026-11-22) | platform: schematic used as a symbol capped at about 256 MiB besides 1,000,000 records, `SCHEM-LIB-009`; both modes | D7, D19 |
| Q-SCHEM-41 / M8-D3 (approved 2026-11-22) | platform: total bus expansion 4 GiB (64 × `kMaxBusBytes`) per netlist run or editing session, `SCHEM-NET-006`; both modes | D9, D19 |
| Q-SCHEM-30 / M8-D4 (confirmed 2026-11-23) | fix confirmed: an unsaved document resolves no `./`, `../` or `.`; both modes | D7 |
| Q-SCHEM-43 / M8-D5, M8-D6 (approved 2026-11-23) | platform: generator runs of one symbol cache share 60 s until `clear()`/reload, then `SCHEM-LIB-012` once; generator files over 256 MiB not read or run; both modes | D7, D14, D19 |
| Q-SCHEM-44 / M8-D7 (approved 2026-11-23) | platform: absolute-path `.tcl` generators outside the search path run in the sandbox (read-only script and document folders, no writes); both modes | D7, D14 |
| Q-SCHEM-42 / M8-D8 (approved 2026-11-23) | clarification: flat byte count = text + LF + `kFlatLineOverhead` (40) per kept line | D9, D10 |
| Q-SCHEM-10 / M8-D9 (recorded 2026-11-23) | system library at `assets/schematic/xschem_library/devices/` | D3, D8 |
| Q-SCHEM-45 / M8-D10 (approved 2026-11-23) | platform: `CAD_ROOT` defaults to the install root in `hefesto-cli` and the desktop app | D8, D15 |
| Q-SCHEM-52 (approved 2026-11-27) | platform (a): without an `xschemrc` that sets it, `XSCHEM_LIBRARY_PATH` is `${XSCHEM_SHAREDIR}/xschem_library/devices` only; both modes | D7, D8 |
| Q-SCHEM-53 (approved 2026-11-27) | other (a): driver-check-only errors still build the simulation deck (findings as warnings); `schematic netlist`/`check`/`hefesto-cli --netlist` still exit 10; both modes | D9, D13 |
| Q-SCHEM-54 (approved 2026-11-27) | platform (a): generator arguments split at `(`, `)`, `,`, spaces and tabs, no shell processing; only Tcl generators in the sandbox; both modes | D7, D14 |
| Q-SCHEM-60 (approved 2026-11-27) | other (a): SCHEM golden `stderr.txt` is an approved deviation (Hefesto's coded diagnostics); files, exit status and `puts` results compared | D16, D21 |
| Q-SCHEM-61 (approved 2026-11-27) | other (a): `xschem netlist` returns xschem's value (`1` after an error) without raising with `xschem-compat` ON; OFF raises; exit status stays 10 | D12, D16 |
| Q-SCHEM-62 (approved 2026-11-27) | other (a): `xschem get_tok` third argument (`1` keeps quotes, `2` strips them); both modes | D12 |
| Q-SCHEM-66 (approved 2026-11-27) | platform (a): Command-C/V on macOS, Ctrl-C/V elsewhere with Ctrl-C interrupting a running netlist; rebindable; both modes | D15 |
| Q-SCHEM-67 (approved 2026-11-27) | platform (a): core `macro` accepts the client `schematic` (the schematic key table) in both modes; a recorded Magic difference with `magic-compat` ON | D3, D15 |
| Q-SCHEM-68 (approved 2026-11-28) | other (a): property text view, template view and global-property/header dialogs move past M8 and out of the exit table; the field view and "apply to all selected" stay M8 | D11, D15, D21 |
| Q-SCHEM-69 (approved 2026-11-28) | other (a): the kind word of `xschem saveas` changes nothing; the document is written as the kind it is; both modes | D12 |
| Q-SCHEM-70 (approved 2026-11-28) | limit (a), standing rule: the net driver check has its own 4 GiB bus-expansion budget (`NetlistEnvironment::bus_budget`), separate from Q-SCHEM-41's; both modes | D9, D19 |
| Q-SCHEM-71 (approved 2026-11-28) | other (a): a plain `quit` keeps exit status 10 after a failed `xschem netlist`; `quit <n>` uses n; both modes (`QuitRequest::status_given`) | D3, D12 |
| Q-SCHEM-72 (approved 2026-11-28) | platform (a): `cmd::CommandContext` editor-attached flag set by the desktop shell; with it `xschem clear` asks as `schematic close`, `paste`/`saveas` without arguments go interactive; both modes | D3, D12, D15 |
| Q-SCHEM-73 (approved 2026-11-29) | other (a): the instance's own `@` tokens are substituted into a generator reference before lookup (an undefined token gives nothing); one run per distinct substituted reference; the reference is saved as written; both modes | D7, D9 |
| Q-SCHEM-74 (approved 2026-11-29) | other (a): an included subcircuit name resolves against the schematic's own folder; the folder in the SCHEM-NL-14 `has_included_subcircuit` stdout line is an approved deviation (as Q-SCHEM-30) | D9, D16, D21 |
| Q-SCHEM-75 (approved 2026-11-29) | other (a): with `xschem-compat` OFF an uncaught failing `xschem netlist` exits 10 | D12 |
| Q-SCHEM-76 (approved 2026-11-29) | other (a): Auto-trim runs after wire placement only, not after break, cut, stretch, copy, paste or merge | D11 |
| Q-SCHEM-77 (approved 2026-11-29) | other (a): the M9 simulator options keep `CORE-NOTIMPL-007` naming M9 until the M8 exit, then `CORE-NOTIMPL-009` | D13, D21 |
| Q-SCHEM-78 (approved 2026-11-29) | other (a): symbol-file change detection without a request and the netlister interrupt between cells move past M8; reload on request and the interrupt before/after a run and inside `tcleval` stay M8 | D7, D9, D21 |
| Q-SCHEM-79 (recorded 2026-11-29 from accepted SR9-2; heading approved 2026-11-30) | other (a): generator stderr copied (ON) or reported (OFF) once per generator run; SCHEM-NL-23 `stderr.txt` is an approved deviation limited to xschem's per-load repetition; no new choice | D7, D16, D21 |
| SR9-1 to SR9-8, SR9-10, SR9-11 (accepted 2026-11-29) | standing-rule items accepted as implemented: SR9-1 the flat netlist with ON writes only the root (a definition named like the top), SR9-2 generator stderr, and the rest as recorded in `docs/decisions/m8-decision-table.md` | D9, D10, D11, D12, D21 |
| SR9-9 (deferred past M8 2026-11-29; code after the exit decided 2026-11-30) | `schematic export pdf\|png` deferred past M8 and out of the exit table: both modes fail with `CORE-NOTIMPL-007` naming "after M8" whatever the other arguments, then `CORE-NOTIMPL-009` with the same message from the M8 exit (with Q-SCHEM-77; renderer owner chosen later); `svg` stays M8 | D12, D21 |
| M8 decisions of 2026-11-30 | Q-SCHEM-79 heading confirmed; SR9-8 and SR9-10 accepted; `xschem select instance <index>` returns 0 for an instance with no name or a repeated name; `schematic vector -path` takes only the `hierarchy path` format; `schematic deck` resolves relative `.include` files in the output file's folder first; Schematic tab display choices (vertical text as upright letter columns, `tcleval` values unevaluated, properties panel follows the sole selection after any command); the task 13.2 capture runs stay warnings (they do not fail CI). Gate G1 stays open | D12, D21 |

## As-landed scaffold contracts

The scaffold (tasks.md 5.1–5.3, branch `m8-r1-scaffold`) landed the area, headers and stubs below. The headers are the contract; this section records where they are, who fills them in, and where they differ from "Area contracts", D4 and D5. Include paths are under `src/core/include/hefesto/`, sources under `src/core/src/`. Everything is in namespace `hefesto::schem` (one namespace for the area; the names do not collide).

### Files and owners

| Path | Contents | Owner (fills in) |
|---|---|---|
| `schem/{sources.cmake,codes.cpp}` | area sources; the code table assembled from `schem/<sub>/codes.inc` (topics `SCHEM-FILE`, `-SYM`, `-LIB`, `-TCL`, `-NET`, `-EDIT`, `-CMD`, `-SIM`) | SCAFFOLD |
| `schem/<sub>/{sources.cmake,codes.inc}` for `file sym lib tcl net edit cmd sim` | one source list and code fragment per subdirectory (no codes yet) | the D3 owner |
| `schem/not_implemented.hpp`, `src/schem/not_implemented.cpp` | `not_implemented(what) -> diag::Diagnostic` (`CORE-NOTIMPL-007`, constant `diag::codes::kSchemNotImplemented`) | SCAFFOLD (removed at M8 exit) |
| `schem/session.hpp` | `DocumentId`, `OpenDocument {id, document}`, `Session {documents, next_id, symbols, search_path, xschemrc}`; `EditorState::schem` | SCAFFOLD (members: EDIT `documents`/`next_id`, CMD `script` (round 7, Q-SCHEM-61: the script session whose exit status a failed `xschem netlist` sets); round 8: CMD `last_netlist` (the outcome of the last netlist run, read by `xschem netlist`) and `library_path_text` (the published XSCHEM_LIBRARY_PATH text, SCHEM-PR-05), SYMLIB the rest) |
| `schem/file/document.hpp` | `FileKind`, `kLayerCount`, `Point`, `LineRecord` (= `BoxRecord`), `ArcRecord`, `PolygonRecord`, `TextRecord`, `WireRecord`, `InstanceRecord`, `GlobalProperties {k,g,v,s,f,e}`, `Document`, `EmbeddedSymbol {reference, symbol}` | FORMAT |
| `schem/file/read_write.hpp`, `src/schem/file/read_write.cpp` | `kWriterVersion` (`3.4.8RC`), `ReadOptions {kind, xschem_compat, warnings}`, `read_document`, `write_document` | FORMAT |
| `schem/file/properties.hpp`, `src/schem/file/properties.cpp` | `Property {key, raw_value, has_value}`, `PropertyList`, `ValueForm {decoded, raw}`, `parse_properties`, `get_token`, `set_token` | FORMAT |
| `schem/sym/symbol.hpp`, `src/schem/sym/symbol.cpp` | `PinIndex`, `Pin {name, direction, box}`, `Symbol {reference, file, document, pins, embedded, placeholder}`, `pin_order` | SYMLIB |
| `schem/lib/search_path.hpp`, `src/schem/lib/search_path.cpp` | `SearchPath` (`directories`, static `from_xschemrc`), `XschemrcInput {rc_file, env, document_folder}`, `XschemrcResult {search_path, variables, diagnostics}` | SYMLIB |
| `schem/lib/symbol_cache.hpp`, `src/schem/lib/symbol_cache.cpp` | `Reference {text}`, `ResolveContext {search_path, fs, warnings}`, `SymbolCache` (`resolve`, `placeholder`, `clear`, `size`) | SYMLIB |
| `schem/tcl/tcl_bridge.hpp`, `src/schem/tcl/tcl_bridge.cpp` | `kTclFailure` (`?` LF), `TclContext {path, sch_basename, instname, symname}`, `TclBridge(script::Interpreter*)::evaluate` | SYMLIB |
| `schem/net/{netlist,expr,bus}.hpp`, `src/schem/net/{netlist,expr,bus}.cpp` | `Hierarchy`, `NetlistOptions` (the eight options of "Netlist options" with their defaults, plus `portable_paths`), `ComputedLabel {schematic, instance, lab}`, `NetlistResult {text, diagnostics, failed, labels}`, `netlist`; `evaluate_expr`; `expand_bus` | NETLIST |
| `schem/edit/{hier_path,operations}.hpp`, `src/schem/edit/operations.cpp` | `HierPath {elements}`; `EditOperation {option, handler}`, `edit_operations` | EDIT |
| `schem/cmd/commands.hpp`, `src/schem/cmd/commands.cpp` | `register_schematic_command(cmd::CommandRegistry&)`, `register_xschem_command(script::Interpreter&, Session&)` | CMD |
| `schem/sim/deck.hpp`, `src/schem/sim/deck.cpp` | `Deck {text, diagnostics}`, `build_deck`, `vector_name` | SIMINT |
| `compat/compat_settings.hpp` | `CompatSettings::xschem_compat` (default true), `xschem_compat_netlist_line` | COMPAT |
| `settings/project_settings.hpp` | `kXschemCompat`, `kPortableNetlistPaths`, `ProjectSettings::portable_netlist_paths` (default false); `setting_names()` is magic-compat, netgen-compat, xschem-compat, portable-netlist-paths, script-strict | COMPAT |
| `tests/unit/schem/` and `tests/unit/schem/<sub>/` | `hefesto_schem_tests` (shared) and one executable per subdirectory once it has a `*_test.cpp` (data: `tests/data/schem/<sub>`) | SCAFFOLD; the D3 owners |
| `tests/unit/schem/scaffold_test.cpp` | the `[m8-scaffold]` tests of the stubs' documented values | SCAFFOLD; owners replace them with `[cap:][req:]` tests |
| `tests/unit/schem/compat_isolation_test.cpp` | "xschem-compat off leaves layout output unchanged" (GDS before and after `setting set xschem-compat off`) | COMPAT |
| `docs/diagnostics/codes/schem.md` | one section per workstream with codes (FORMAT, SYMLIB, NETLIST, EDIT, CMD, SIMINT) and the generated table | SCAFFOLD (sections: their workstreams) |

### Stub values

`read_document` and `build_deck` fail with `CORE-NOTIMPL-007`; `netlist` returns `failed` with that diagnostic and an empty text; `SearchPath::from_xschemrc` returns an empty result with that diagnostic; `write_document` returns an empty text; `parse_properties` finds nothing, `get_token` returns nullopt and `set_token` returns its input; `pin_order` returns file order; `SymbolCache::resolve` always returns the placeholder; `TclBridge::evaluate` returns `kTclFailure`; `evaluate_expr` returns the expression unchanged; `expand_bus` returns the name itself; `edit_operations` is empty; `vector_name` returns the net unchanged; the `schematic` and `xschem` commands answer `CORE-NOTIMPL-007`. Neither command is registered: CMD wires `schematic` into `cmd::register_all_commands` and `xschem` into the project interpreter when it implements them.

### Differences from "Area contracts", D4 and D5

- **Document.** D4's "records in file order" is one list per record kind, each in read/creation order (the writer regroups by layer, "Canonical write order"); embedded `[` ... `]` blocks are `Document::embedded`. `Document` gains `path` (empty when unsaved), because relative references resolve against the containing schematic's folder (Q-SCHEM-30) and `SymbolCache::resolve` receives only the document. Coordinates are plain `double`: D6's "numeric fields keep their source text" is not in the model, since "Numeric fields" writes every value with `%.16g` (scenario "Re-formatting a hand-edited coordinate"); FORMAT may add source text if a golden case needs it.
- **read_document** reports the warnings of "Malformed input" through `ReadOptions::warnings` (a `diag::DiagnosticSink*`), since `diag::Outcome<Document>` carries only the failure.
- **SymbolCache::resolve** takes a third argument, `ResolveContext` (search path, file system, warning sink), since the cache holds no reference to them. `SearchPath::from_xschemrc(platform::FileSystem&, const XschemrcInput&)` returns `XschemrcResult`; how it obtains its fresh sandboxed interpreter (D7) is SYMLIB's choice.
- **TclBridge** is constructed over a `script::Interpreter*` (not owned; nullptr fails every evaluation).
- **vector_name** takes the `Session` as well (`vector_name(const Session&, const HierPath&, net)`): step 2 of "Simulator vector names" resolves port nets through the parent schematics. `HierPath` is in `schem/edit/hier_path.hpp` (EDIT owns "Hierarchy path").
- **EDIT and CMD.** There is no `cmd::Command` class in the core; commands are `cmd::CommandSpec` handlers. EDIT's operations are therefore `EditOperation {option, cmd::Handler}` entries that CMD's `schematic` dispatcher looks up; a handler reaches the session through `CommandContext::editor()->schem`. The Tcl interpreter type is `script::Interpreter` (from `script::create_project_interpreter`), not `script::TclInterpreter`.
- **NetlistOptions** carries the project setting `portable-netlist-paths` as `portable_paths`, so `netlist` needs no `ProjectSettings`.
- **D5.** `xschem_compat_netlist_line` returns the empty string when `xschem-compat` is ON (no line). The settings' JSON keeps `setting_names()` order in the settings store; `hefesto.project` writes its settings object with sorted keys, as before.
- **Edits outside the area.** `src/core/CMakeLists.txt` (`HEFESTO_CORE_AREAS`), `tests/unit/CMakeLists.txt` (area list), `diag/codes.cpp`, `diag/codes.hpp` and `src/diag/area_codes.hpp` (the `schem` area, `CORE-NOTIMPL-007`), `docs/diagnostics/codes.md`, `editor/editor_state.hpp` (`schem`), `compat/` and `settings/` (D5), and, because the setting list grew: `app/settings_layers.cpp` and `app/project_file.cpp` (now loop over `setting_names()` instead of naming three settings), the `setting` help text in `cmd/builtins.cpp`, and the expected texts of `tests/unit/core/cmd_test.cpp`, `tests/unit/core/settings_test.cpp` and `tests/unit/app/project_file_test.cpp`.

### Round 1 contract additions (FORMAT, SYMLIB, NETLIST)

Recorded by INTEGRATION when the round-1 branches were merged (`m8-round1`). The headers are the contract; this list says what each workstream added to the scaffold's headers.

- **FORMAT.** `schem/file/save.hpp` (new): `file_kind_of`, `load_document`, `SaveOptions`, `save_document` (through `FileSystem::write_atomic`, refusing with `SCHEM-FILE-006` when the file changed on disk). `schem/file/transform.hpp` (new): `Placement`, `transform_point`, `transform_text`, `transform_arc_start`, `box_centre`. `properties.hpp`: `decode_value`, `is_true`, `is_false`. `read_write.hpp`: `brace_string`, `ReadOptions::source_name`. `document.hpp`: `Document::disk_digest`. `read_document` never fails; the embedded write rule is documented on `EmbeddedSymbol`. Numeric fields are plain `double`s printed as `%.16g`; D6's "source text kept" is not implemented (spec issue on D6 vs "Numeric fields", raised by the scaffold).
- **SYMLIB.** `Pin::sim_pinnumber`; `Symbol::property()`; a `pin_order` overload with a `diag::DiagnosticSink*`; `ResolveContext::xschem_compat` (last member, default `true`); `SearchPath::aliases()`, `parse()`, `prepended()` and `LibraryAlias`, with the `.` element stored literally; `XschemrcInput::variables`; `kMaxSymbolDepth` = 40; `SymbolCache::forget(path)`. New headers `schem/sym/types.hpp`, `schem/sym/instance.hpp`, `schem/lib/reference.hpp`, `schem/lib/schematic_symbol.hpp`. SYMLIB uses FORMAT's `is_true` and FORMAT's `transform.hpp` for placed graphics. Embedded symbols are cached per document path and block content (unsaved documents share the empty path), and `forget(path)` also drops the embedded symbols of the document saved there.
- **NETLIST.** New headers `schem/net/connectivity.hpp` (`SchematicNets`, `name_nets` -> `NetNaming`, `pin_point`, `touches`; pin positions use FORMAT's `transform_point`, the one orientation transform, which mirrors only for flip 1 as "Orientation transform" states), `schem/net/substitute.hpp` (`PropertySource`, `PropertyString`, `PropertyMap`, `select_format`, `resolve_parameter`, `substitute_from_parents`, `build_element` -> `ElementText`; `boolean_value` is FORMAT's `is_true`/`is_false`), `schem/net/codes.hpp`; `bus.hpp` (`parse_bus`, `expand_bus`, `replace_bus_chars`, `join_bits`, `kMaxBusBits`); `expr.hpp` (`evaluate_expr`, `evaluate_expr_value`, `substitute_expr`, `format_g`, `format_engineering`, `lex_number`, `kMaxExprDepth`). D9's `%lf` scan uses `std::strtod` in the "C" locale, not `std::from_chars`: `from_chars` for `double` is unavailable on the macOS 14.0 deployment target (FORMAT does the same). `ComputedLabel` (netlist.hpp) will gain a kind field (instance or wire) with 8.4, so EDIT/CMD can apply Q-SCHEM-29 wire `lab` values too.
