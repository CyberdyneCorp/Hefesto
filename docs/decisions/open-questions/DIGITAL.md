# Open Questions: DIGITAL area

These entries cover the capabilities `digital-flow-block-import`, `digital-flow-run`, `digital-flow-results` and `digital-flow-mixed-signal`, which implement decision P-17 (digital flow integration, desktop-only).

The reference is LibreLane, not Magic: `librelane/librelane` @ `8494d4fea0ddd9bee12ea5e42a38b59438c2b128` (version 3.0.17). The "Magic behavior" field below therefore describes **LibreLane behavior** (or the behavior of the tools it drives), and "Evidence" cites LibreLane sources.

### Q-DIGITAL-1: Digital flow on iPadOS
- Kind: platform
- Magic behavior: LibreLane is a Python program that runs Yosys, OpenROAD, Magic, KLayout and Netgen as subprocesses, natively, through Nix, or in a container. iPadOS has no `fork`/`exec`, no Python runtime for third-party packages and no container engine.
- Evidence: librelane/steps/step.py:1290-1370, librelane/__main__.py:380-410
- Options: platform alternative (no flow on iPad; blocks and run results usable read-only) | remote execution on a user-provided server | none
- Recommendation: follow P-13 and P-17. On iPadOS, running the flow, importing or updating blocks, and exporting macro packages are unavailable. Blocks stored in a project load, display, place, and take part in DRC, extraction and LVS. Run directories stored in a project are browsable read-only. Revisit remote execution only after the desktop flow ships.
- Resolution: platform — the digital flow is desktop-only; on iPadOS flow runs, block import/update and macro export are unavailable, while stored blocks load, place and take part in DRC, extraction and LVS, and stored run directories are browsable read-only (P-13, P-17, 2026-11-07).

### Q-DIGITAL-2: Who provisions the PDK for a run
- Kind: ambiguity
- Magic behavior: by default LibreLane uses Ciel to download and enable the PDK version pinned in `pdk_hashes.yaml`. With `--manual-pdk` it uses the PDK found under `--pdk-root` as is.
- Evidence: librelane/flows/cli.py:426-470, librelane/pdk_hashes.yaml:1-3
- Options: always `--manual-pdk` with Hefesto's PDK store | let LibreLane/Ciel manage PDKs in its own root | offer both
- Recommendation: always `--manual-pdk`, so the PDK manager (P-14) is the single source of PDKs and runs never download silently. Warn on a commit mismatch and record both commits.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: always `--manual-pdk`. Hefesto launches LibreLane with `--manual-pdk --pdk-root <store root> --pdk <variant>` (plus `--scl`), so the PDK manager is the only source of PDKs and a run never downloads one. A difference between the store's enabled open_pdks commit and the commit in the installation's `pdk_hashes.yaml` is a warning the user confirms, and both commits are recorded in `hefesto-run.json`. How the root, the enabled version and `pdk_hashes.yaml` are found is Q-DIGITAL-25.

### Q-DIGITAL-3: The run directory is not a stable interface
- Kind: ambiguity
- Magic behavior: LibreLane documents `final/` and the metrics, but step directory names, `state_out.json`, report file names and log names are internal and change between versions (for example LibreLane 3.0 renamed and removed several design formats).
- Evidence: librelane/flows/flow.py:720-735, librelane/state/design_format.py:70-110, librelane/steps/step.py:1146-1235
- Options: parse defensively and pin a tested version set | require a machine-readable progress/report interface upstream
- Recommendation: parse defensively, with the tested version set of `digital-flow-run`. Propose upstream a stable, versioned run manifest (step list, status, report paths).
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: parse defensively. Hefesto reads only the paths of `digital-flow-run` "Run directory layout", tolerates their absence, and declares the tested version set of Q-DIGITAL-19. A stable, versioned run manifest upstream is a suggestion a maintainer may file; Hefesto does not depend on it.

### Q-DIGITAL-4: Magic DRC report counts rectangles, not errors
- Kind: quirk
- Magic behavior: LibreLane's `drc.magic.rpt` lists every rectangle returned by `drc listall why`, and its own footer says the count "Should be divided by 3 or 4". The metric `magic__drc_error__count` is the number of rectangles, so one geometric violation can count several times.
- Evidence: librelane/scripts/magic/drc.tcl:55-95, librelane/steps/magic.py:530-560
- Options: replicate (one entry per rectangle) | fix (merge touching rectangles of the same rule into one violation) | show both
- Recommendation: list one entry per distinct rectangle with a multiplicity for exact duplicates (as specified), keep the metric value unchanged for comparison, and consider an optional "merge adjacent" view.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: one entry per distinct rectangle, with a multiplicity for exact duplicates within a rule, as `digital-flow-results` "Magic DRC report" specifies; the metric `magic__drc_error__count` is shown unchanged for comparison. A "merge adjacent" view is not part of `m10-digital-flow`.

### Q-DIGITAL-5: Blocks without a GDS view
- Kind: ambiguity
- Magic behavior: LibreLane requires both a GDS and a LEF for every macro and fails otherwise. Magic itself can write GDS from abstract LEF views, producing a layout with only pins and obstructions.
- Evidence: librelane/config/variable.py:172-181
- Options: refuse import without GDS | import abstract-only and refuse GDS/macro export of any layout containing it | allow export with a warning
- Recommendation: import abstract-only with a warning (useful for floorplanning), and refuse GDS export and macro export while such a block is present, as specified.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: import abstract-only with a warning (`DIGITAL-BLOCK-004`); GDS export and macro export refuse while such a block is present in the written hierarchy, as `digital-flow-block-import` "Import sources" and `digital-flow-mixed-signal` "Export for top-level digital flows" specify.

### Q-DIGITAL-6: Bus-bit notation across views
- Kind: ambiguity
- Magic behavior: LEF, DEF and Verilog use `name[i]` (DEF and Verilog may escape the name), Magic labels and netgen often use `name<i>` or `name[i]`, and Magic's LEF annotation swaps `[]` and `<>` once when looking up a pin.
- Evidence: librelane/steps/magic.py:234-270; capability `lef-read`, Requirement "Annotation of existing cells"
- Options: replicate the single swap | normalize all bus notation to one canonical form internally
- Recommendation: replicate the LEF-annotation rule for compatibility, and compare names across views by canonical `name[i]` form in the consistency checks.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: replicate the single `[]`/`<>` swap of `lef-read` "Annotation of existing cells" when matching LEF pins to GDS labels, and compare names across views in the canonical `name[i]` form (escapes removed) in the consistency checks.

### Q-DIGITAL-7: LibreLane's Magic steps and Hefesto
- Kind: ambiguity
- Magic behavior: LibreLane runs Magic headless for stream-out, LEF writing, DRC, SPICE extraction and antenna checks, using Tcl scripts and environment variables.
- Evidence: librelane/steps/magic.py:175-183, librelane/scripts/magic/
- Options: leave Magic in the flow | offer `hefesto-cli` as a drop-in replacement for those steps (through capability `hefesto-magic-compat-mode`) | contribute a Hefesto step plug-in to LibreLane
- Recommendation: out of scope for the first release. Track it once `hefesto-cli` passes the golden compatibility tests for GDS, LEF, DRC and extraction.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: out of scope for `m10-digital-flow`: LibreLane's Magic steps keep running Magic. Revisit, as its own decision, once `hefesto-cli` passes the golden compatibility tests for GDS, LEF, DRC and extraction.

### Q-DIGITAL-8: Preserving configuration formatting
- Kind: ambiguity
- Magic behavior: LibreLane accepts JSON, YAML and legacy Tcl configuration files with preprocessor expressions and `pdk::`/`scl::` conditional sections; it does not rewrite them.
- Evidence: librelane/config/config.py:113-125, librelane/config/preprocessor.py:223-300
- Options: full-fidelity editing (keep whitespace and comments) | key-order and value preservation with normalized formatting | read-only Tcl
- Recommendation: as specified — preserve key order, untouched values and YAML comments; normalize JSON indentation to four spaces; keep Tcl read-only.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: as specified: preserve key order, the text of every value not edited (preprocessor expressions included) and YAML comments; write JSON with four-space indentation, LF and one trailing LF; legacy Tcl configurations are launchable and read-only. The readers that make this possible are Q-DIGITAL-28.

### Q-DIGITAL-9: Bundling the flow
- Kind: ambiguity
- Magic behavior: LibreLane is Apache-2.0; it depends on tools under other licenses (OpenROAD BSD-3-Clause, Yosys ISC, Magic, Netgen and KLayout GPL) and is distributed mainly through Nix and containers.
- Evidence: License, flake.nix, nix/
- Options: bundle a pinned flow | drive a user-installed flow | offer a guided installer that runs the official Nix or container install
- Recommendation: do not bundle (licensing, size, update cadence). Offer a guided installer later, recorded as its own decision.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: do not bundle. Hefesto drives an installation the user provides (native, Nix or container). A guided installer is a later, separate decision and is not part of `m10-digital-flow`.

### Q-DIGITAL-10: Timing views and static timing analysis
- Kind: ambiguity
- Magic behavior: LibreLane uses LIB, SPEF and SDF views of macros for hierarchical STA in OpenSTA; Magic does no timing analysis.
- Evidence: librelane/config/variable.py:107-160
- Options: keep timing views as attachments only | integrate OpenSTA as an external process | implement STA
- Recommendation: attachments only for now, as specified; revisit with a product decision if mixed-signal timing sign-off is requested.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: attachments only. `lib`, `spef` and `sdf` views are stored and exported byte for byte; Hefesto performs no static timing analysis.

## Rows raised by `m10-digital-flow` (2026-12-03)

These rows record behaviour the four digital-flow specs left undecided. Each was approved on 2026-12-03 with its recommended option under the user's standing rule of 2026-12-02, and the living specs carry the answers.

### Q-DIGITAL-11: Command names for blocks and the flow
- Kind: ambiguity
- Finding: the specs require script and CLI access (the `flow run` scenario of `digital-flow-run`, the agent and headless rules of "Consent and isolation") but name no command set. Magic 8.3.694 has no `block` or `flow` command (`commands/CmdA*.c`..`CmdW*.c`), so both names are free.
- Options:
  1. Two native commands: `block` (`import`, `update`, `detach`, `list`, `info`, `representation`, `place`, `halo`, `supply`, `check`, `symbol`, `export`, `pdn`) and `flow` (`install`, `design`, `config`, `macro`, `run`, `resume`, `cancel`, `status`, `runs`, `keep`, `label`, `delete`, `cleanup`, `results`, `report`, `compare`, `open`). Headless: `hefesto-cli --block-import <source> [--name <n>]`, `--flow-run <design dir> --allow-external-flow`, `--macro-export <cell> <dir>`, `--flow-results <run dir> [--json]`.
  2. One `digital` command with every subcommand.
  3. Script commands only.
- Recommendation: (1). Two roots match the capability split (blocks work on every platform, the flow only on the desktop), and keep the spec's `flow run`. CLI exit status 0 on success, 10 when a run ends `failed` or `completed with errors` or a gate fails, 1 for other errors (the `--netlist` convention).
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: option (1). Specified in the "Block commands" requirement of `digital-flow-block-import` (with the mixed-signal subcommands listed there) and the "Flow commands" requirement of `digital-flow-run`.

### Q-DIGITAL-12: How blocks are found when a project opens
- Kind: ambiguity
- Finding: "Block storage and manifest" says blocks live in `blocks/<name>/` of the project and reload from their views, but not when they are loaded, nor how a `.mag` `use spm u_spm` line finds the block rather than a cell of the same name on the search path.
- Options:
  1. Index `blocks/*/block.json` when the project opens (manifest only); load a block's views the first time a cell lookup asks for its name; block names are looked up before the cell search path.
  2. Load every block eagerly when the project opens.
  3. Add `blocks/<name>/` to the search path and let normal lookup find a `.mag` written there.
- Recommendation: (1). Lazy loading keeps project open fast with large blocks, and looking blocks up first makes a project behave the same on every machine. A project cell file with a block's name is ignored with warning `DIGITAL-BLOCK-012` naming both.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: option (1). Specified in `digital-flow-block-import` "Block discovery and loading".

### Q-DIGITAL-13: Block names and stored folder names
- Kind: ambiguity
- Finding: the block name becomes a folder name, a cell name, a Verilog module name (`vh`, LibreLane `MACROS` key) and a LEF macro name, but the spec gives no character rules. Two corner keys can also map to one folder (`*_tt` and `__tt` both become `__tt`).
- Options:
  1. Require a Verilog simple identifier (`[A-Za-z_][A-Za-z0-9_$]*`, at most 128 bytes, not a Verilog keyword); refuse import otherwise (`DIGITAL-BLOCK-013`); refuse a source whose corner keys collide after the `*` → `_` mapping; corner keys limited to `[A-Za-z0-9_.*-]`.
  2. Accept any LEF macro name and escape it for the folder.
  3. Let the user rename the block at import.
- Recommendation: (1). LibreLane already needs the name as a Verilog module and a `MACROS` key; renaming would break the LEF/GDS/netlist name checks.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: option (1). Specified in `digital-flow-block-import` "Block storage and manifest".

### Q-DIGITAL-14: Block settings that the manifest grammar does not hold
- Kind: ambiguity
- Finding: `digital-flow-mixed-signal` stores the placement halo "in the block manifest" and lets the user enable transistor-level extraction per block, and "Name and geometry consistency checks" stores the check results "with the block", but the manifest grammar has none of these fields.
- Options:
  1. Add three optional members to manifest version 1, after `views`: `"halo": "<decimal µm>"` (default `"0"`), `"extraction": "abstract" | "transistor"` (default `abstract`), and `"checks": [{"check": <1..5>, "severity": "warning"|"error", "message": <string>}, ...]`. Other unknown members are refused.
  2. A second file `blocks/<name>/settings.json`.
  3. Store them as cell properties of the block cell.
- Recommendation: (1). One file keeps the block self-describing; version 1 has no readers yet, so adding optional members needs no version bump. The halo is a decimal string so it round-trips exactly on the manufacturing grid.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: option (1). The grammar and writing rules of `digital-flow-block-import` "Block storage and manifest" are amended.

### Q-DIGITAL-15: Where per-instance block state is stored
- Kind: ambiguity
- Finding: each block instance has a supply map (`digital-flow-mixed-signal` "Supply hookup") and may carry an update warning "until the user acknowledges it" (`digital-flow-block-import` "Block update"). Magic's `.mag` has no per-use properties.
- Options:
  1. Two properties of the parent cell: `HEFESTO_BLOCK_SUPPLY` (a Tcl list of `{instance {pin net ...}}`) and `HEFESTO_BLOCK_STALE` (a Tcl list of instance names). Renaming or deleting an instance updates them in the same undo group; entries for missing instances are dropped on load with an information note.
  2. A sidecar JSON per parent cell.
  3. Session-only state.
- Recommendation: (1). Properties travel with the `.mag` file, are undoable and need no new file. Each value is capped at 1 MiB (Q-DIGITAL-18).
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: option (1). Specified in `digital-flow-mixed-signal` "Supply hookup" and `digital-flow-block-import` "Block update".

### Q-DIGITAL-16: Subcell name clashes between blocks
- Kind: ambiguity
- Finding: blocks hardened with the same standard-cell library contain GDS structures with the same names (for example `sky130_fd_sc_hd__inv_1`). Read-only full representations of two blocks in one layout put both sets in one cell namespace, and GDS output copies each block's structure bytes. The spec does not say what happens when two same-named subcells differ, or when a block subcell has the name of a user cell.
- Options:
  1. Share subcells whose GDS structure bytes have the same SHA-256; when they differ, refuse to load the second block's full representation (`DIGITAL-BLOCK-016`, naming the block, the cells and both files) and keep it abstract; import warns when the new block clashes with blocks already in the project or with project cells.
  2. Rename the second block's differing subcells to `<block>__<cell>` in memory and on output.
  3. Last read wins, as Magic's `gds read` does.
- Recommendation: (1). Renaming would break the byte copy of "Read-only block cells" and the LVS names; last-read-wins silently changes a block's contents.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: option (1). Specified in `digital-flow-block-import` "Block cell names and shared subcells".

### Q-DIGITAL-17: Block built for another PDK
- Kind: ambiguity
- Finding: the manifest records the block's PDK name and version, but the spec does not say what happens when the project's technology is a different PDK or another version of the same one.
- Options:
  1. Different PDK name (or no PDK in the project): placement and loading refused with `DIGITAL-BLOCK-017`; same name, different version: warning on load and placement, recorded in the inspector.
  2. Warning in both cases.
  3. No check.
- Recommendation: (1). A block from another process cannot be manufactured in this one; a version difference is common and usually harmless.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: option (1). Specified in `digital-flow-block-import` "Block cell names and shared subcells".

### Q-DIGITAL-18: Input limits for block views, configurations and run files
- Kind: resource limit
- Finding: every view, configuration file and run file is untrusted input (`hefesto-security`), but the specs give no size or count limits except the 64 MiB paged-log threshold.
- Options:
  1. Fixed limits in both `magic-compat` modes (table below); at a limit the operation stops with a diagnostic naming the limit and the value and writes nothing.
  2. Settings-configurable limits.
  3. No limits beyond the existing readers'.
- Recommendation: (1), with these values: block manifest 1 MiB; 32 views, 64 files per view and 64 corner keys per view; one copied view file 8 GiB and one block 32 GiB; 200,000 LEF pins per block; LibreLane configuration file 16 MiB, nesting depth 64, 100,000 keys; `MACROS` entries 4,096; `dir::` input files hashed per run 100,000 (globs expanded within the design directory only); `resolved.json`, `state_out.json`, `hefesto-run.json` and `digital.json` 64 MiB each; login-environment output 1 MiB; `metrics.json` 64 MiB and 1,000,000 metrics; step directories per run 10,000; runs listed per design 10,000; `drc.magic.rpt` 1 GiB and 20,000,000 boxes; OpenROAD `.drc` 1 GiB and 10,000,000 records; `antenna.rpt` 256 MiB and 1,000,000 violations; KLayout report databases as the `tapeout-signoff-checklist` reader (512 MiB, 2,000,000 items); `HEFESTO_BLOCK_SUPPLY` and `HEFESTO_BLOCK_STALE` 1 MiB each; exported `.vh` 100,000 ports. The existing GDS, LEF, DEF, SPICE and netgen JSON readers keep their own limits.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; input-limit rows are also pre-approved with the recommended value; planned by `openspec/changes/m10-digital-flow`)
- Resolution: option (1) with the values above. Specified in the "input limits" requirements of `digital-flow-block-import`, `digital-flow-run` and `digital-flow-results`. Added 2026-12-04 by the round 1 review fix pass (input-limit rows are pre-approved with the recommended value): the LEF view text after gzip inflation, read for the checks, the pin map and update, 1 GiB (the 8 GiB view-file limit counts compressed bytes); SREF/AREF records kept by the block GDS scan, 20,000,000; the JSON `MACROS` configuration is held to the 100,000-key limit as the YAML one is.

### Q-DIGITAL-19: The tested LibreLane version set
- Kind: ambiguity
- Finding: "Flow installation" requires a declared set of tested versions without saying what it contains or how versions compare.
- Options:
  1. An exact list of version strings compiled into Hefesto, initially `3.0.17`, compared with the trimmed `--bare-version` output byte for byte; a version joins the list only when the live CI case DF-RUN-15 passes with it.
  2. A range (`>=3.0,<3.1`).
  3. No list; always warn.
- Recommendation: (1). The run directory is not a stable interface (Q-DIGITAL-3), so only versions that were actually run are tested.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: option (1). Specified in `digital-flow-run` "Flow installation".

### Q-DIGITAL-20: Where the configuration editor gets variable types and documentation
- Kind: ambiguity
- Finding: the spec suggests running the installation's help (`python3 -m librelane.help Classic`). That needs the installation's Python interpreter, which is not known for Nix and container installations, executes the flow's code just to open an editor, and its output format is not a stable interface.
- Options:
  1. A bundled variable catalogue per tested version and flow (name, type, default, documentation, deprecated names), generated in CI from the pinned LibreLane by the golden-capture job and committed as `assets/digital/librelane-3.0.17-variables.json`; for an untested version the editor shows no types and does not warn on unknown keys.
  2. Run the installation's help on demand.
  3. No variable information.
- Recommendation: (1). Deterministic, offline, works on iPadOS for read-only viewing, and starts no process when a file is opened.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: option (1). `digital-flow-run` "Configuration editor" amended.

### Q-DIGITAL-21: Total step count for progress
- Kind: ambiguity
- Finding: "Progress reporting" shows a fraction over "the total step count of the flow when it is known", but the run directory does not list the flow's steps.
- Options:
  1. Bundled step lists per tested version and flow (from the same CI generation as Q-DIGITAL-20); with `--from`, `--to`, `--skip` or `--only` the list is restricted accordingly; with an untested version or an unknown flow the progress is indeterminate (step count and elapsed time only).
  2. Parse the progress bar LibreLane prints on standard output.
  3. Use the zero-padding width of `NN` as a bound.
- Recommendation: (1). The progress bar text is not an interface; the padding only gives the number of digits.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: option (1). `digital-flow-run` "Progress reporting" amended.

### Q-DIGITAL-22: Where Hefesto keeps design data, run data and consent
- Kind: ambiguity
- Finding: the specs keep Hefesto's per-run standard output, display labels, the "kept" mark and the gate set out of the run directory, and record consent "per installation version and design directory", but name no location. Consent stored in a project could be forged by whoever wrote the project.
- Options:
  1. `<design dir>/.hefesto/digital.json` for the gate set, labels and kept marks; `<design dir>/.hefesto/runs/<tag>/` for `hefesto-stdout.log` and `process.json`; consent and registered installations in the user's application settings only, never in a project or design directory.
  2. Everything in the application data directory.
  3. Everything in the design directory.
- Recommendation: (1). Design data travels with the design (and is browsable on iPadOS), while consent stays with the user.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: option (1). Specified in `digital-flow-run` "Hefesto data of a design" and "Consent and isolation".

### Q-DIGITAL-23: Process model of a run, detaching and re-attaching
- Kind: ambiguity
- Finding: a run must survive "keep it running detached" when the app closes and be re-attached later. Pipes to the app break when it exits, and a stored PID can be reused by another process.
- Options:
  1. Start the run in a new process group (session) with standard output and error redirected to `<design dir>/.hefesto/runs/<tag>/hefesto-stdout.log` (not pipes); record the PID, the process-group id and the process start time in `process.json`; re-attach only when a process with that PID and start time exists; progress is always read from files.
  2. Pipes while attached; lose output after detaching.
  3. A helper daemon that owns runs.
- Recommendation: (1). Files make detached and attached runs the same, and the start time guards against PID reuse. The process host is an interface of the core (`digital::FlowProcessHost`) implemented with `posix_spawn` in `platform_posix`; the core never spawns.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: option (1). `digital-flow-run` "Progress reporting" and "Cancellation" amended.

### Q-DIGITAL-24: The user's login environment
- Kind: ambiguity
- Finding: "Launch" passes "the user's login environment", but a macOS app started from the Dock does not inherit the login shell's `PATH`, and Nix or Docker are often found only there.
- Options:
  1. Once per app session, run the user's shell (`$SHELL`, else `/bin/sh`) as `<shell> -l -c 'env -0'` with a 10 s timeout and an empty standard input, and use its environment; on failure use the app's own environment and show warning `DIGITAL-RUN-024`; each installation may add environment overrides.
  2. Use the app's environment.
  3. Ask the user for `PATH`.
- Recommendation: (1). It matches what a terminal user gets; a failure still allows a run.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: option (1). `digital-flow-run` "Launch" amended.

### Q-DIGITAL-25: PDK root, enabled version and `pdk_hashes.yaml`
- Kind: ambiguity
- Finding: with `--manual-pdk`, LibreLane reads `<pdk root>/<variant>`. The PDK manager keeps versions in ciel's layout (`<root>/ciel/<family>/versions/<hash>/<variant>`) and links only the enabled one at `<root>/<variant>`. The spec also says `pdk_hashes.yaml` is read "when that file can be found" without saying how.
- Options:
  1. Pass the store root; require the chosen variant to be the enabled version (offer to enable it otherwise, `DIGITAL-RUN-025`); the store commit is the enabled hash; find `pdk_hashes.yaml` from the installation's setting, else next to the resolved `librelane` executable (`../lib/python3.*/site-packages/librelane/pdk_hashes.yaml`), else record the expected commit as unknown with an information note (no confirmation).
  2. Build a private per-run PDK root with a link to any installed version.
  3. Let LibreLane resolve the version.
- Recommendation: (1). It uses the layout ciel and LibreLane already share and never changes the store behind the user's back.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: option (1). `digital-flow-run` "PDK selection through the PDK manager" amended.

### Q-DIGITAL-26: Cancelling a containerized run
- Kind: ambiguity
- Finding: "Cancellation" says "or stop the container in container mode", but Hefesto does not know the container's name: LibreLane's `--containerized` starts the engine itself.
- Options:
  1. Use the same three-stage signal sequence on the `librelane --containerized` process group and rely on the engine's signal forwarding (`docker run` and `podman run` forward signals by default); Hefesto never calls the container engine.
  2. Find the container by image and stop it with the engine's CLI.
- Recommendation: (1). Guessing a container could stop the wrong one.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: option (1). `digital-flow-run` "Cancellation" amended.

### Q-DIGITAL-27: Telling "completed with errors" from "failed"
- Kind: ambiguity
- Finding: "Run status" uses "flow.log or error.log reports deferred errors", but the wording of LibreLane's messages is not an interface (Q-DIGITAL-3).
- Options:
  1. Structural: nonzero exit, `final/metrics.json` present and a non-empty `error.log` give `completed with errors`; any other nonzero exit is `failed`.
  2. Match the deferred-error message of the tested version.
- Recommendation: (1). It needs no text matching and holds across versions.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: option (1). `digital-flow-run` "Run status" amended.

### Q-DIGITAL-28: Readers for the configuration editor
- Kind: ambiguity
- Finding: editing one value while keeping every other byte needs readers that record source spans. nlohmann/json (already a dependency) does not; the bounded YAML reader of `tapeout-shuttle-packages` (`tapeout/shuttle/meta/yaml`) refuses flow collections, which LibreLane configurations use for lists.
- Options:
  1. A span-keeping JSON reader and a YAML reader in `digital/config/` (block mappings and sequences, one-line plain and quoted scalars, one-line flow sequences and mappings of scalars, comments); a file with other constructs opens read-only with `DIGITAL-CONFIG-028` naming the line and the construct, and stays launchable.
  2. Extend the shuttle reader (another change's area).
  3. Rewrite the whole file on save.
- Recommendation: (1). It keeps the areas independent; the two YAML readers may be merged into a shared utility later by agreement of both owners.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: option (1). `digital-flow-run` "Configuration editor" amended.

### Q-DIGITAL-29: Layout comparison before `hefesto-collaboration-and-diff` exists
- Kind: dependency
- Finding: "Comparing runs" offers a structural or visual diff of two final layouts "through capability `hefesto-collaboration-and-diff`", a later M10 change that is not started.
- Options:
  1. Show the layout comparison action disabled with a notice naming the missing capability until that change lands; the metric, configuration and environment comparisons ship now.
  2. Build a minimal XOR here.
  3. Block the results round on the diff change.
- Recommendation: (1). No duplicate diff engine, no blocked round.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: option (1). `digital-flow-results` "Comparing runs" amended.

### Q-DIGITAL-30: KLayout report database reader
- Kind: ambiguity
- Finding: `digital-flow-results` and `tapeout-signoff-checklist` both read `.lyrdb` files; the sign-off change declares `tapeout::signoff::read_lyrdb` with limits.
- Options:
  1. Reuse `read_lyrdb` through an adapter in `digital/reports/` (category quotes stripped, `text:` values as descriptions, `edge:`/`edge-pair:` kept); if it is not implemented when the results round starts, the adapter carries a minimal reader that is replaced when it lands.
  2. A second reader in `digital/`.
- Recommendation: (1). One reader, one fuzz target.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: option (1). No spec change; design D11 of `m10-digital-flow`.

### Q-DIGITAL-31: `PDN_MACRO_CONNECTIONS` pairing and escaping
- Kind: ambiguity
- Finding: each entry names one power and one ground pin, but a block may have several of each (for example `vccd1`, `vccd2`, `vssd1`, `vssd2`), and "regex metacharacters" is not a defined set.
- Options:
  1. Pair power and ground pins by their order among the block's power pins and ground pins (the i-th power pin with the i-th ground pin); when the counts differ, pair each remaining pin with the last pin of the other kind and warn (`DIGITAL-PLACE-031`); escape each of `\ . ^ $ * + ? ( ) [ ] { } |` with a backslash.
  2. Every power pin with every ground pin.
  3. Ask the user for each pair.
- Recommendation: (1). It matches how hardened blocks name their domains (`vccd1`/`vssd1`), and the escape set covers both Tcl ARE and Python `re`.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: option (1). `digital-flow-mixed-signal` "Supply hookup" amended.

### Q-DIGITAL-32: Capturing LibreLane fixtures
- Kind: ambiguity
- Finding: `tests/golden/DIGITAL/CASES.md` says fixtures come from a LibreLane run "run once on Linux through Nix", which no CI job reproduces. Golden outputs in this project are captured only in CI.
- Options:
  1. A `librelane-fixtures` job in `golden-capture.yml` (Linux x86_64) runs the official LibreLane 3.0.17 container image, pinned by digest in `tools/golden/pins.toml`, on the `spm` and `spm-user_project_wrapper` examples with sky130A from the pinned PDK data set and `--manual-pdk`; it stores each run directory pruned to the files Hefesto reads (no `.odb`, no intermediate step views, logs kept) under 24 MiB per run; the same job generates the variable catalogues and step lists (Q-DIGITAL-20, -21) and runs the live cases.
  2. A Nix job.
  3. A run on a developer machine, committed by hand.
- Recommendation: (1). Reproducible, CI-only, and the container carries the exact tool versions of the release.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: option (1). `tests/golden/DIGITAL/CASES.md` header updated; design D16 of `m10-digital-flow`.

### Q-DIGITAL-33: Where the digital-flow screens live on the desktop
- Kind: ambiguity
- Finding: the specs require a block library and inspector, placement, supply checks, a configuration editor, run progress, results browsing, run comparison and macro export, but not where they appear.
- Options:
  1. A `Digital` menu (Blocks…, Import Block…, Place Block…, Supply Check, Flow Designs…, Runs…, Compare Runs…, Export Macro…), a Blocks side panel with the inspector, and a Runs window with tabs Summary, Metrics, Logs, Violations and Compare; on iPadOS the run, import and export items follow `hefesto-ipad-feature-scope`.
  2. Spread the items over File, Tools and Window.
- Recommendation: (1). One place for one workflow; the Blocks panel sits with the other side panels.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: option (1). Design D14 of `m10-digital-flow`; boards in `docs/design/mockups/DigitalFlow.dc.html`.

### Q-DIGITAL-34: Supply straps
- Kind: ambiguity
- Finding: "Supply hookup" says Hefesto MAY draw a straight strap from a supply pin to a rail.
- Options:
  1. Offer it: `block supply strap <instance> <pin> <layer> <rail point>` and the same action in the supply panel; the strap is the pin's width (at least the layer's minimum width), runs straight from the pin edge to the rail along one axis, is one undoable edit, and is followed by a DRC check of the strap area; a strap that would need a bend is refused (`DIGITAL-PLACE-034`).
  2. Do not offer it.
- Recommendation: (1). It is a small addition on existing paint and DRC, and the most common manual step after placing a block.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: option (1). `digital-flow-mixed-signal` "Supply hookup" amended.

### Q-DIGITAL-35: Which inputs the reproducibility record hashes
- Kind: ambiguity
- Finding: "Reproducibility record" hashes "every file the configuration names through `dir::`", but LibreLane values are often globs (`dir::src/*.v`), and a `dir::` path may name a directory.
- Options:
  1. Expand `*`, `?` and `[...]` within one path component (no `**`) relative to the design directory; hash regular files only; skip paths that leave the design directory, symbolic links and directories (listed as skipped in the record); stop at the input limit of Q-DIGITAL-18.
  2. Hash only literal paths.
  3. Hash the whole design directory.
- Recommendation: (1). It hashes what LibreLane reads in the common cases without following links out of the design.
- Status: approved 2026-12-03 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m10-digital-flow`)
- Resolution: option (1). `digital-flow-run` "Reproducibility record" amended.

### Q-DIGITAL-36: PDK commit of the LibreLane fixtures and of user runs
- Kind: ambiguity
- Finding: LibreLane 3.0.17's `pdk_hashes.yaml` names sky130 open_pdks commit 8afc8346; Hefesto's pinned PDK data set is 5740c4a8, whose `libs.tech/librelane/config.tcl` already uses `CELL_LIBS`, so LibreLane 3.0.17 stops in `Yosys.Synthesis` with "Missing -liberty" (run 47266042866). Under Q-DIGITAL-2 a user whose store holds 5740c4a8 cannot run LibreLane 3.0.17.
- Options:
  1. The `librelane-fixtures` job uses the ciel release of the `pdk_hashes.yaml` commit (8afc8346), still with `--manual-pdk`; in R2 a `pdk_hashes.yaml` mismatch warns and also offers to install that commit into the Hefesto PDK store (still `--manual-pdk`).
  2. Use Hefesto's 5740c4a8 everywhere and patch the PDK's LibreLane configuration.
  3. Warn only (Q-DIGITAL-2 as written).
- Recommendation: (1). It is the PDK LibreLane was released against, and the offer keeps the PDK store the single source of PDKs.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 1)
- Resolution: option (1). Fixtures: `tools/golden/pins.toml` `[tools.librelane]` (round 1). The install offer extends Q-DIGITAL-2 and lands with RUN task 9.2 in R2, which amends `digital-flow-run` "PDK selection".

### Q-DIGITAL-37: Residual nondeterminism of LibreLane fixture runs
- Kind: ambiguity
- Finding: After normalization two runs still differ in `config.json`/`resolved.json` (the PDK's Tcl `glob` lists `CELL_LEFS` in file-system order) and in the logs of steps that run corners in parallel; every `final/` file, every `state_out.json`, the reports and both catalogue assets are byte-identical.
- Options:
  1. Accept; replays and the determinism check compare `final/`, metrics, reports and `state_out.json` only.
  2. Sort `CELL_LEFS` and the parallel logs in the normalizer.
- Recommendation: (1). The differing files are not Hefesto inputs that a golden checks byte for byte.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 1)
- Resolution: option (1). Task 6.3 as-landed note; replays of the LibreLane fixtures compare `final/`, metrics, reports and `state_out.json` only.

### Q-DIGITAL-38: PDK recorded for an imported block
- Kind: ambiguity
- Finding: Round-1 import sources (a run's `final/`, a `MACROS` entry, loose files) carry no PDK name or version, but the manifest's `pdk` member needs one.
- Options:
  1. Record the project's PDK name and version; in R2 read `resolved.json` next to a run's `final/` when present.
  2. Leave `pdk` empty until R2.
- Recommendation: (1).
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 1)
- Resolution: option (1). `digital/block/import`; R2 adds the `resolved.json` source.

### Q-DIGITAL-39: Corner of a loose corner-view file
- Kind: ambiguity
- Finding: A loose `lib`, `spef` or `sdf` file given without a corner has no corner key.
- Options:
  1. Corner key `*`.
  2. Refuse the file.
- Recommendation: (1). `*` is LibreLane's wildcard corner.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 1)
- Resolution: option (1). `digital/block/import` loose sources.

### Q-DIGITAL-40: Unprefixed `MACROS` paths
- Kind: ambiguity
- Finding: A `MACROS` path with no `dir::`/`pdk_dir::` prefix is relative; LibreLane resolves it from its working directory, which Hefesto does not know at import time.
- Options:
  1. Resolve it relative to the configuration file's folder.
  2. Refuse unprefixed paths.
- Recommendation: (1). LibreLane is normally started from the design directory, which holds the configuration.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 1)
- Resolution: option (1). `digital/block/import/macros.cpp`.

### Q-DIGITAL-41: Consistency check 5 and supply pins of the `nl` view
- Kind: ambiguity
- Finding: The `nl` (unpowered) netlist has no supply ports, so check 5 (LEF pins are netlist ports) would always fail on `USE POWER`/`USE GROUND` pins.
- Options:
  1. Skip supply pins when the checked netlist is `nl`.
  2. Report them as warnings.
- Recommendation: (1).
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 1)
- Resolution: option (1). `digital/block/check`.

### Q-DIGITAL-42: LEF box of consistency check 4
- Kind: ambiguity
- Finding: Check 4 compares the GDS box with the LEF box; the spec does not say how `ORIGIN` enters.
- Options:
  1. The LEF box is (-ORIGIN, SIZE-ORIGIN) in the LEF geometry frame (LibreLane always writes `ORIGIN 0 0`).
  2. Ignore `ORIGIN`.
- Recommendation: (1).
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 1)
- Resolution: option (1). `digital/block/check`.

### Q-DIGITAL-43: magic-compat setting and the block representations
- Kind: ambiguity
- Finding: The LEF and GDS readers have `magic-compat` differences (Q-LEFDEF-11, -12); a block's representation would differ with the session setting.
- Options:
  1. Build block representations with magic-compat ON (Magic's LEF frame) whatever the session setting, so both modes give the same cells (design D5).
  2. Follow the session setting.
- Recommendation: (1). A stored block must look the same in every session.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 1)
- Resolution: option (1). `digital/block/rep/rep.cpp`; a unit test checks ON and OFF give identical results.

### Q-DIGITAL-44: Importing a name that already exists
- Kind: ambiguity
- Finding: The spec covers `block update` but not an import whose block name is already in the project.
- Options:
  1. Refuse the import; `block update` is the path.
  2. Replace silently.
- Recommendation: (1).
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 1)
- Resolution: option (1). `digital/block/import`.

### Q-DIGITAL-45: GDS output of a block shown abstract
- Kind: ambiguity
- Finding: A block that has a GDS view but is in the abstract representation holds only LEF pin and obstruction geometry; `gds write` would write that abstract as the block's layout. Q-DIGITAL-5 covers only blocks without a GDS view.
- Options:
  1. Refuse the write (`DIGITAL-BLOCK-004`, naming the block and `block representation <b> full`) while such a block is in the written hierarchy.
  2. Switch the block to the full representation's GDS bytes for output.
  3. Write the abstract geometry.
- Recommendation: (1). Writing an abstract into tapeout data is never intended; the refusal is one command away from a correct write and needs no second output path.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 1)
- Resolution: option (1). Hook H4 validator `digital::check_gds_write`; `digital-flow-block-import` "Abstract and full representations" gains the scenario "GDS output of a block shown abstract". The same validator refuses the DEF inspection cell `<b>__def` with `DIGITAL-BLOCK-008` ("DEF view inspection").

### Q-DIGITAL-46: Malformed per-instance block properties
- Kind: ambiguity
- Finding: A `HEFESTO_BLOCK_SUPPLY` or `HEFESTO_BLOCK_STALE` value that is not a valid Tcl list of the expected shape has no code.
- Options:
  1. Report it with `DIGITAL-BLOCK-002` and ignore the value.
  2. A new code.
- Recommendation: (1).
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 1)
- Resolution: option (1). `digital/block/properties.hpp` codec.

### Q-DIGITAL-47: Lifetime of the update's undo folder
- Kind: ambiguity
- Finding: `block update` keeps the old block as `blocks/.<name>.undo/` so undo can restore it.
- Options:
  1. Keep it until the next update of that block.
  2. Drop it with its undo record.
- Recommendation: (1). Undo records do not own files.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 1)
- Resolution: option (1). `digital/block/update`.

### Q-DIGITAL-48: Manufacturing grid source
- Kind: ambiguity
- Finding: Placement (`DIGITAL-PLACE-001`) and check 4 need the manufacturing grid; the technology has no single field for it.
- Options:
  1. The current cifoutput style's `gridlimit`, in nanometres (the sky130, gf180 and IHP nanometre styles write it that way), taken as written; 1 nm when absent.
  2. `MANUFACTURINGGRID` of the technology LEF (the LEF reader ignores it today).
- Recommendation: (1).
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 1)
- Resolution: option (1). `digital/place`, `digital/block/check`.

### Q-DIGITAL-49: Supply map default without a same-name net
- Kind: ambiguity
- Finding: "Supply hookup" maps a supply pin by default to the parent net of the same name; the parent may have no such net.
- Options:
  1. Treat the pin as mapped to its own name; the check and the PDN output use it; entries equal to the pin name are not stored.
  2. Leave it unmapped.
- Recommendation: (1).
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 1)
- Resolution: option (1). `digital/supply`.

### Q-DIGITAL-50: Halo region
- Kind: ambiguity
- Finding: The spec does not say where the halo starts or how a non-integral halo rounds.
- Options:
  1. The ring between the placed LEF box (`FIXED_BBOX`) and that box grown by the halo; paint wholly inside the block box is left to DRC with the obstructions; a halo that is not a whole number of internal units rounds up.
  2. The grown box including the block interior.
- Recommendation: (1).
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 1)
- Resolution: option (1). `digital/place` halo check (hook H5).

### Q-DIGITAL-51: Strap end and width
- Kind: ambiguity
- Finding: Q-DIGITAL-34 says a straight strap from the pin to the rail.
- Options:
  1. The strap runs from the pin edge to the user's point and is the larger of the pin width and the LEF route `WIDTH` (left unfilled with magic-compat ON on a 1:1 grid, as Magic leaves it); a point inside the pin is refused with `DIGITAL-PLACE-034`.
  2. Always the route minimum width.
- Recommendation: (1).
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 1)
- Resolution: option (1). `digital/supply` strap.

### Q-DIGITAL-52: DEF inspection cell naming and PDK lookup
- Kind: ambiguity
- Finding: The DEF's `DESIGN` is the block name, so reading it would touch the block cell.
- Options:
  1. Rename the `DESIGN` statement to `<block>__def` while reading; find the PDK store through the PDK manager (`PDK_ROOT`, else `~/.ciel`, enabled variant equal to the manifest's `pdk.name`).
  2. Read into a scratch session.
- Recommendation: (1).
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 1)
- Resolution: option (1). `digital/block/attach`.

### Q-DIGITAL-53: Digital menu position and the halo toggle
- Kind: ambiguity
- Finding: Q-DIGITAL-33 places a Digital menu but not where in the bar, nor how the halo overlay is toggled.
- Options:
  1. After Magic's wrapper menus and before the PDK toolkit divider; Show Halo is a check item backed by `::Hefesto(digital_halo)`.
  2. At the end of the bar.
- Recommendation: (1).
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 1)
- Resolution: option (1). `menu_bar_model.cpp` `add_digital_menu`.

### Q-DIGITAL-54: Cancelling an import plan
- Kind: ambiguity
- Finding: The Import Block sheet re-plans after a view correction; a cancel could leave the corrected request.
- Options:
  1. A cancel restores the sheet exactly, including undoing the view correction that started the plan; nothing is committed.
  2. Keep the corrected request.
- Recommendation: (1).
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 1)
- Resolution: option (1). `digital_import_model.cpp`.

### Q-DIGITAL-55: Updating a block imported from loose files
- Kind: ambiguity
- Finding: `block update` re-plans from the recorded source. A block imported from loose files records only its first file as `origin`, so the update rebuilt every source path from that file's folder; files from other folders were missed or replaced by same-named files there.
- Options:
  1. Refuse the update with `DIGITAL-BLOCK-014` ("imported from loose files, whose source paths are not recorded"); the user imports the new files again.
  2. Record each file's source path in the manifest (an optional `source` member, a manifest grammar change) and update from those paths.
- Recommendation: (1) now; (2) is a data-model change for a later round.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by the m10-digital-flow round 1 review fix pass)
- Resolution: option (1). `digital/block/update` `source_of`; `digital-flow-block-import` "Block update".

### Q-DIGITAL-56: Detaching a block whose full representation has subcells
- Kind: ambiguity
- Finding: Detach copied the uses of the block's subcells. Those are read-only GDS cells that are never saved, so a saved and reopened copy referenced cells that no longer exist.
- Options:
  1. Flatten the subcells' geometry into the one editable copy (top labels and properties as before).
  2. Copy every subcell as an ordinary cell under a new name.
  3. Refuse detach while the block is full.
- Recommendation: (1). One self-contained cell; (2) duplicates every standard cell under new names.
- Status: approved 2026-12-04 (user's standing rule of 2026-12-02: follow the recommendation; raised by the m10-digital-flow round 1 review fix pass)
- Resolution: option (1). `digital/block/rep/detach.cpp`; `digital-flow-block-import` "Read-only block cells".

### Q-DIGITAL-57: Which configuration `flow config` and `flow macro` act on
- Kind: ambiguity
- Finding: `digital-flow-run` "Flow commands" gives `flow config get|set <key> [<value>]` and `flow macro add <block> [<instance> <x> <y> <orientation>]` without naming the design they act on, and does not say what `get` answers for a key the configuration lacks.
- Options:
  1. `-design <dir>` (default: the current folder, as the `block` commands index the current folder when no project is open) or `-config <file>`; a folder with several configuration files needs `-config` (DIGITAL-CONFIG-002 raised as the error, listing them); `get` of a missing key, and an edit under a missing parent key, fail with a new code DIGITAL-CONFIG-057; results are Tcl words and lists (a list as a Tcl list, a dictionary as a key/value list).
  2. A session "current design" set by a new `flow design open`.
  3. The design directory as a required positional argument (changes the Q-DIGITAL-11 synopsis).
- Recommendation: (1). It keeps the Q-DIGITAL-11 synopsis, mirrors the block commands and needs no hidden session state.
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 2)
- Resolution: option (1). `digital/cmd/flow_config_cmds.cpp`, code DIGITAL-CONFIG-057; `digital-flow-run` "Flow commands" (scenario handed to the RUN workstream, owner of that spec this round).

### Q-DIGITAL-58: Defaults of a new flow design, and a folder that already has a configuration
- Kind: ambiguity
- Finding: "Design directory and configuration file" lists the four keys of a new flow design but not their defaults when the user gives none, the file format, or what happens in a folder that already holds a configuration file.
- Options:
  1. `DESIGN_NAME` the folder name; `VERILOG_FILES` `dir::src/<name>.v` when no file is given; `CLOCK_PORT` `clk`; `CLOCK_PERIOD` 10 (ns, the catalogue default); JSON unless YAML is asked for (`-yaml`); the folder is created when missing; refused with a new code DIGITAL-CONFIG-058 when it holds `config.json`, `config.yaml`, `config.yml` or `config.tcl`, and a clock period that is not a number refused with DIGITAL-CONFIG-003, nothing written in either case.
  2. Every value required.
  3. Overwrite an existing configuration.
- Recommendation: (1). The defaults are LibreLane's own (`CLOCK_PERIOD` default 10) or its examples' conventions, and a configuration is never lost.
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 2)
- Resolution: option (1). `digital/config/design.cpp` `new_design`, code DIGITAL-CONFIG-058; `flow design new <dir> [-name <n>] [-verilog <file>]... [-clock-port <port>] [-clock-period <ns>] [-yaml]`.

### Q-DIGITAL-59: How `flow config set` reads its value and which catalogue checks it
- Kind: ambiguity
- Finding: a script passes every value as a Tcl word, while a configuration value is typed (number, boolean, string, list, dictionary). The spec checks values "against the known type" of "the selected installation's version", but no installation selection exists in the core until the RUN workstream's installations land, and the command line names none.
- Options:
  1. The word is read by the key's catalogue type: a number type takes a JSON number (any other word then fails the type check, DIGITAL-CONFIG-003), `bool` takes true/false/yes/no/on/off/1/0, a list or tuple type a Tcl list, every other type a string; a key with no catalogue type takes a JSON number, `true`/`false` or `null` as such and anything else as a string. The catalogue is the one of `-version <v>`, by default the newest tested version (3.0.17) until the design's selected installation gives the version; the flow is the configuration's `meta.flow`, else `Classic`. An untested version has no catalogue: nothing is checked and no unknown-key warning is given.
  2. The word is JSON text.
  3. Every value is a string.
- Recommendation: (1). Natural Tcl words for the common cases, the spec's type check before saving, and no guess beyond the catalogue.
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 2)
- Resolution: option (1). `digital/config/type_check.cpp` `value_from_word`, `digital/config/catalogue.hpp` `kNewestTestedVersion`; the RUN workstream passes the selected installation's version once it exists.

### Q-DIGITAL-60: A `MACROS` entry in a configuration that opens read-only
- Kind: ambiguity
- Finding: round 2 replaces the minimal `MACROS` reader of block import with the editor's readers in read-only mode (tasks.md 8.1). A YAML configuration with a construct outside the Q-DIGITAL-28 subset opens read-only in the editor; the spec does not say whether block import may still read an entry from it.
- Options:
  1. Refuse the import with DIGITAL-CONFIG-001 naming the line and the construct, as the round 1 reader did; nothing is written.
  2. Read what the subset allows and skip the rest.
  3. Accept anchors and aliases for import only.
- Recommendation: (1). One reader and one subset for both uses; resolving anchors and aliases is what the subset leaves out on purpose.
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 2)
- Resolution: option (1). `digital/block/import/macros.cpp`; `digital-flow-block-import` "Import sources" scenario "MACROS entry in YAML outside the supported subset".

### Q-DIGITAL-61: `config.tcl` next to a JSON or YAML configuration
- Kind: ambiguity
- Finding: "Design directory and configuration file" makes the user pick when a folder holds more than one of `config.json`, `config.yaml` and `config.yml`, and keeps a legacy `config.tcl` launchable, but does not say whether a `config.tcl` beside one of them is a second configuration.
- Options:
  1. It counts: the user picks (DIGITAL-CONFIG-002 lists every file, in the order `config.json`, `config.yaml`, `config.yml`, `config.tcl`).
  2. JSON or YAML is preferred silently.
  3. `config.tcl` is ignored when another file exists.
- Recommendation: (1). LibreLane runs the file it is given; guessing could launch another configuration than the one the user edits.
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 2)
- Resolution: option (1). `digital/config/design.cpp` `find_design_config`.

### Q-DIGITAL-62: Resolution of YAML scalars and repeated keys
- Kind: quirk
- Finding: whether `yes`, `on`, `1e3` or `~` is a boolean, a number, null or a string depends on the YAML version, and a key may appear twice in one mapping; the editor's type checks and the values it writes depend on both. LibreLane reads YAML with PyYAML (YAML 1.1) and JSON with Python's `json`, which keep the last of repeated keys.
- Options:
  1. As LibreLane reads them: PyYAML's resolver (`yes`/`no`/`on`/`off`/`true`/`false` in lower, title or upper case are booleans; integers in decimal, `0x`, `0b` or leading-zero octal with `_` allowed; sexagesimal values such as `1:30` are numbers; floats need a dot and an exponent needs a sign, so `1e3` is a string and `1.0e+3` a float, and `.5` is a float while `-.5` is a string; `.inf`, `.nan`; `~`, `null` and an empty value are null); a written string that would read back as another type is double-quoted; reads and edits of a repeated key act on its last occurrence and the other occurrences are kept byte for byte.
  2. The YAML 1.2 core schema; repeated keys refused.
- Recommendation: (1). The editor must show the value LibreLane will use.
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 2)
- Resolution: option (1). `digital/config/yaml_reader.cpp` `yaml_plain_kind`, `ConfigNode::member`.

### Q-DIGITAL-63: Where an edit goes in a YAML file
- Kind: ambiguity
- Finding: "inserts new keys at the end of their dictionary" does not say where the end is when comments follow the last entry, and a collection value needs a style: flow collections nested in flow collections are outside the Q-DIGITAL-28 subset, so writing one would make the file read-only.
- Options:
  1. A new key goes on a new line right after the last line of the mapping's last entry, with the entries' indentation (comments after it stay after it; an empty file gets the key as its last line); scalars and lists of scalars are written inline (a flow list), dictionaries and lists of collections in block style; a value that was a block is replaced from just after its `:`; a flow mapping that receives a collection or a new key is rewritten in block style (only that value changes).
  2. New keys at the end of the file.
  3. Flow style for every value.
- Recommendation: (1). The written file stays inside the subset and editable, and untouched lines keep their bytes.
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 2)
- Resolution: option (1). `digital/config/document.cpp`, `digital/config/render.cpp`.

### Q-DIGITAL-64: `MACROS` entries written by `flow macro add`
- Kind: ambiguity
- Finding: "Macros in the configuration" gives the fields and the path rule but not which orientations are accepted, how a location is checked, what happens to an existing entry of the same block, how "inside the design directory" treats links, or how a timing view stored without corners is written.
- Options:
  1. Orientation one of `N`, `S`, `E`, `W`, `FN`, `FS`, `FE`, `FW` (LibreLane's names; DIGITAL-PLACE-002 otherwise); `x` and `y` JSON numbers of microns written as typed (DIGITAL-CONFIG-003 otherwise); an entry of the same block replaced in place, `MACROS` created at the end of the top level when missing or empty; "inside" judged on the lexically normalized absolute paths, links not followed; a `lib`, `spef` or `sdf` view without corners written under the corner key `*` (Q-DIGITAL-39).
  2. Also accept PLACE's aliases (`R0`, `MX`, ...) and translate them.
  3. Refuse when the entry exists.
- Recommendation: (1). What LibreLane reads, with no alias translation to get wrong; replacing keeps the file's order.
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 2)
- Resolution: option (1). `digital/config/design.cpp` `macros_entry_value`, `add_macro`.

### Q-DIGITAL-65: How scripts, key macros, plug-ins and the agent start a run
- Kind: gap
- Finding: Scripts are sandboxed from processes (X-3), but the spec lets scripts and the agent start runs through `flow run`.
- Options:
  1. The same consent gate plus a per-invocation approval through the prompt host each time; with nobody to ask (headless) refuse with `DIGITAL-RUN-007`; the agent's prompt host always declines, so agent runs need approval in the agent layer.
  2. Refuse every non-interactive origin with `SCRIPT-SANDBOX-001`.
- Recommendation: (1). Scripts stay usable without ever starting a process silently.
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 2)
- Resolution: option (1); implemented for `flow run`, `flow resume` and `flow install add|check` (`digital/run/consent.cpp`). Tests 'Scripts start runs only with the user's approval each time', 'Agent starts a run'.

### Q-DIGITAL-66: Steps gated off by a false flag in the progress fraction
- Kind: gap
- Finding: LibreLane creates no directory for a step whose gating flag is false (the spm fixture has 76 of Classic's 80 steps), so 'finished / total' never reaches 1.
- Options:
  1. Count steps gated off by a false flag in `resolved.json` as skipped.
  2. Keep the bare formula.
- Recommendation: (1). The fraction reaches 1 on a run that succeeded.
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 2)
- Resolution: option (1); `digital/run/progress.cpp`; spec scenario 'Gated-off steps'; test 'Gated-off steps count as skipped'.

### Q-DIGITAL-67: Status of a re-attached run that ended while Hefesto was closed
- Kind: gap
- Finding: Its exit status is unknown because the process is not Hefesto's child.
- Options:
  1. Decide from the run directory: `final/metrics.json` with an empty `error.log` is succeeded, with a non-empty `error.log` completed with errors, without `final/metrics.json` failed; `exit_status` stays null.
  2. Always failed.
  3. A new 'unknown' status.
- Recommendation: (1). The same structural rule as Q-DIGITAL-27, without the exit status.
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 2)
- Resolution: option (1); `digital/run/status.cpp`; spec scenario 'Run that ended while detached'; tests 'A re-attached run's status comes from its directory', 'Detached run re-attached by PID and start time'.

### Q-DIGITAL-68: Warnings in a headless `--flow-run`
- Kind: gap
- Finding: Headless `--flow-run` cannot ask anyone to confirm an untested version, a PDK commit mismatch, rerun differences or consent.
- Options:
  1. `--allow-external-flow` is the operator's consent for this invocation only; warnings are printed as `DIGITAL-RUN-012` and the run goes on; nothing is stored in the user settings.
  2. Refuse headless runs that hit any warning.
- Recommendation: (1). CI and batch use stay possible, and nothing persists from an unattended run.
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 2)
- Resolution: option (1); `digital/run/cli.cpp`; spec scenario 'Headless warnings'; test 'Headless run with the option: exit statuses'; DF-RUN-05 and DF-RUN-12.

### Q-DIGITAL-69: A requested `-tag` that names an existing run
- Kind: gap
- Finding: LibreLane silently resumes a run when `--run-tag` names an existing directory.
- Options:
  1. Apply the `_2`, `_3` suffix rule of generated tags; resume only through `flow resume` or `-resume`.
  2. Refuse.
- Recommendation: (1). No silent resume, and the run still starts.
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 2)
- Resolution: option (1); `digital/run/launch.cpp`; spec scenario 'Requested tag already used'; DF-RUN-06 step 3.

### Q-DIGITAL-70: Input limits of the run files not in the spec table
- Kind: input limit
- Finding: Run files read from a run directory (crafted or corrupted) have no limits in the Q-DIGITAL-18 table.
- Options:
  1. In both modes with `DIGITAL-RUN-018`: JSON nesting depth 64; `process.json` 64 KiB; `--bare-version` output 64 KiB; `pdk_hashes.yaml` 1 MiB; one hashed input file 8 GiB; `flow.log` tail 64 KiB; each `flow-*` user setting 1 MiB; 256 installations; 100,000 live metrics; 10,000 tag suffixes; 1,000,000 entries visited when sizing or deleting a run.
- Recommendation: (1), the values listed (pre-approved under the input-limit rule).
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 2)
- Resolution: approved with the recommended values; `digital/run/limits.hpp`; spec paragraph and scenario 'Deeply nested run file'.

### Q-DIGITAL-71: How scripts confirm `flow delete` and `flow cleanup`
- Kind: gap
- Finding: The spec asks for a confirmation before deleting runs but scripts have no dialog.
- Options:
  1. A `-yes` option is the explicit confirmation; without it the prompt host asks, and with nobody to ask nothing is deleted (cleanup returns the proposal).
  2. Refuse deletion from scripts.
- Recommendation: (1).
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 2)
- Resolution: option (1); `digital/cmd/flow_run_cmds.cpp`; spec scenario 'Delete from a script'; DF-RUN-11; test 'flow run, status, runs, label, keep, delete and cleanup'.

### Q-DIGITAL-72: How `flow config get|set` names a key inside a `pdk::` or `scl::` section
- Kind: gap
- Finding: `flow config get|set <key>` read the key as one top-level name, so a value in a conditional section (`pdk::sky130*` -> `FP_CORE_UTIL`, the DF-RUN-03 edit) could not be read or edited from a script.
- Options:
  1. A dot separates the path: `pdk::sky130*.FP_CORE_UTIL` names `FP_CORE_UTIL` in the `pdk::sky130*` section (LibreLane variable names hold no dot); the value is checked against the last name's catalogue type; a missing element is `DIGITAL-CONFIG-057`.
  2. The key as a Tcl list of names (`{pdk::sky130* FP_CORE_UTIL}`).
  3. Top-level keys only.
- Recommendation: (1). Short to type, and no LibreLane key can be mistaken for a path.
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by the m10-digital-flow round 2 integration)
- Resolution: option (1). `digital/cmd/flow_config_cmds.cpp` `key_path`; test 'flow config get|set a key in a pdk:: section (Q-DIGITAL-72)'; DF-RUN-03.

### Q-DIGITAL-73: Status shown in the run list for a run started outside Hefesto
- Kind: gap
- Finding: the run list reads `hefesto-run.json` only (fast, no report parsing); a run started outside Hefesto has no recorded status ("unknown"), but the Runs window's row needs one of the run states.
- Options:
  1. List it as `lost` (◆, the state of a run without a recorded end) and show the status decided from its folder once its summary is read (Q-DIGITAL-67's structural rule).
  2. Read every run's results while listing.
  3. List it as failed.
- Recommendation: (1). The list stays fast and never claims a result it has not read.
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by the m10-digital-flow round 2 integration)
- Resolution: option (1). `src/shell/desktop/src/digital_flow_core_service.cpp` `row_state` (lost in the list); `digital/results/summary.cpp` `status_from_folder` decides the status of a run without `hefesto-run.json` when its summary is read (round 2 review fix). Tests: 'Status of a run started outside Hefesto', 'Core results service: runs, summary with the sign-off gates, metrics'; scenarios 'Status of a run started outside Hefesto' (digital-flow-run) and 'Status of a summarized outside run' (digital-flow-results).

### Q-DIGITAL-74: Largest age `flow cleanup` takes
- Kind: security
- Finding: `flow cleanup <design dir> <days>` multiplies the days into the file clock's nanoseconds; above about 106,751 days that overflows a signed 64-bit count (undefined behaviour; a wrapped negative age proposes every run), and `5abc` was read as 5.
- Options:
  1. The age is a whole word holding a number from 0 to 36,500 days; a larger one fails with `DIGITAL-RUN-018` naming the limit and deletes nothing; `cleanup_candidates` clamps to that range too. Both magic-compat modes.
  2. Clamp silently.
- Recommendation: (1).
- Status: approved 2026-12-05 (user's pre-approval of new crafted-input limits with the recommended value; raised by the m10-digital-flow round 2 review fix pass)
- Resolution: option (1); `digital/run/runs.hpp` `kMaxCleanupDays`, `digital/cmd/flow_run_cmds.cpp` `cleanup_cmd`; tests 'Runs listed newest first; delete and cleanup', 'flow run, status, runs, label, keep, delete and cleanup'; scenario 'Cleanup age out of range'.

### Q-DIGITAL-77: LibreLane version of a run without `hefesto-run.json`
- Kind: ambiguity
- Finding: The spec scenario says 'unknown', but LibreLane 3.0.17 writes `meta.librelane_version` in `resolved.json`.
- Options:
  1. Read it from `resolved.json` when it is a string, else unknown.
  2. Always unknown.
- Recommendation: (1).
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 2)
- Resolution: option (1); `digital/results/summary.cpp`; scenario amended and 'LibreLane version from resolved.json' added.

### Q-DIGITAL-78: Results limits not in Q-DIGITAL-18
- Kind: input limit
- Finding: Several result files have no limit in the spec table.
- Options:
  1. In both modes: a run's `lvs.netgen.json` 256 MiB and nesting depth 64; run JSON files (`resolved.json`, `state_out.json`, `hefesto-run.json`, `digital.json`) nesting depth 64; `warning.log` and `error.log` 64 MiB each when counting lines.
- Recommendation: (1), the values listed (pre-approved under the input-limit rule).
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 2)
- Resolution: approved with the recommended values; `digital/results/limits.hpp` and the results spec limits table.

### Q-DIGITAL-79: Form of per-design gates in `digital.json`
- Kind: gap
- Finding: The spec allows per-design gates but gives no storage form.
- Options:
  1. Member `gates`, an array of `{metric, fails_when: '>'|'<', threshold: number}` that replaces the default table; a bad entry is skipped and a non-array falls back to the defaults, both with a `DIGITAL-RESULT-001` warning.
  2. A delta list over the defaults.
- Recommendation: (1).
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 2)
- Resolution: option (1); `digital/results/metrics.cpp`; scenario 'Per-design gate'. Round 2 review fix: entries of every JSON kind are walked, so a non-object entry (`"gates": [1]`) is skipped with the warning instead of silently; test 'Per-design gate entries that are not objects'.

### Q-DIGITAL-80: Python's NaN, Infinity and -Infinity in `metrics.json` and `state_out.json`
- Kind: gap
- Finding: Python's json module writes these non-JSON constants.
- Options:
  1. Read them as numbers without a value, keep the text, and make a gate on them 'not available'.
  2. Treat the file as malformed.
- Recommendation: (1).
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 2)
- Resolution: option (1); `digital/results/json_scan.cpp`; scenario 'Non-finite metric value'. Round 2 review fix: the live run watcher (`digital/run/progress.cpp`) reads `state_out.json` through the same scanner (nlohmann refused these values and cleared the live metrics); test 'Watcher: live metrics with Python's Infinity and NaN'; scenario 'Live metric with Infinity'.

### Q-DIGITAL-81: Step status and run duration without `hefesto-run.json`
- Kind: gap
- Finding: A run directory not started by Hefesto has no start or end times.
- Options:
  1. A step is finished when `state_out.json` exists, started with `state_in.json` or `config.json`, otherwise skipped; with start and end times unknown, the duration is the sum of the `runtime.txt` values (at most 6 hour digits).
  2. Unknown status and duration.
- Recommendation: (1).
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 2)
- Resolution: option (1); `digital/results/summary.cpp`; Run summary text amended.

### Q-DIGITAL-82: A KLayout report database with a DOCTYPE
- Kind: security
- Finding: A `.lyrdb` file is XML; a DOCTYPE can declare entities.
- Options:
  1. Refuse it as malformed (`DIGITAL-RESULT-001`) and never expand entities.
  2. Ignore the DOCTYPE.
- Recommendation: (1).
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 2)
- Resolution: option (1); `digital/reports/klayout_report.cpp`; scenario 'KLayout database with a DOCTYPE'.

### Q-DIGITAL-83: Macro export into a folder that already holds `<cell>/`
- Kind: gap
- Finding: The spec does not say what happens when the export target exists.
- Options:
  1. Fail with `DIGITAL-EXPORT-005` and leave it unchanged, writing into a temporary folder that is renamed at the end.
  2. Overwrite.
- Recommendation: (1).
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 2)
- Resolution: option (1); `digital/export/export.cpp`; scenario 'Export folder already exists'. Round 2 review fix: the temporary folder must be new (a leftover fails with `DIGITAL-EXPORT-005`), and the file-by-file fallback claims `<cell>/` with `create_directory_new` and never merges into an existing folder; tests 'Export folder made during the export', 'Export with a temporary folder left by an earlier export'.

### Q-DIGITAL-85: Number of per-design gates read from `digital.json`
- Kind: security
- Finding: `digital.json` may be 64 MiB, about 1.5 million `gates` entries; each gate is evaluated against up to 1,000,000 metrics.
- Options:
  1. Read at most 10,000 entries; past that keep the first 10,000 with a `DIGITAL-RESULT-018` warning (gate evaluation and run comparison look metrics up through an index). Both magic-compat modes.
  2. No limit.
- Recommendation: (1).
- Status: approved 2026-12-05 (user's pre-approval of new crafted-input limits with the recommended value; raised by the m10-digital-flow round 2 review fix pass)
- Resolution: option (1); `digital/results/limits.hpp` `gates`, `digital/results/metrics.cpp` `parse_design_gates`, `MetricIndex`; test 'Per-design gate count limit'; Results input limits table amended.

### Q-DIGITAL-84: Sign-off evidence with some metrics missing
- Kind: gap
- Finding: The evidence line lists several metrics; a block's metrics attachment may lack some.
- Options:
  1. Show each missing or non-numeric metric as 'not available' and the others with their values; 'no sign-off evidence' only without a metrics attachment.
  2. 'No sign-off evidence' when any is missing.
- Recommendation: (1).
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 2)
- Resolution: option (1); `digital/netlist/netlist.cpp`; scenario 'Partial sign-off evidence'.

### Q-DIGITAL-89: Which folder the desktop indexes for blocks at startup
- Kind: gap
- Finding: The Blocks panel needs a project folder before any explicit project open.
- Options:
  1. The startup's project folder (working directory), indexed on the first frame, followed by the attachment hash check on the job host.
  2. Only after an explicit project open.
- Recommendation: (1).
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 2)
- Resolution: option (1); `src/shell/desktop/digital_screens.cpp` `open_project`.

### Q-DIGITAL-90: Order of the untested-version warning and the consent dialog
- Kind: gap
- Finding: Both may appear before the first run.
- Options:
  1. Warning first (once per installation and version), then consent, then start.
  2. One combined dialog.
- Recommendation: (1).
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 2)
- Resolution: option (1); `digital_flow_launch_model.cpp`.

### Q-DIGITAL-91: Answers of the close-with-active-run dialog
- Kind: gap
- Finding: The spec offers detaching or cancelling but not staying open.
- Options:
  1. Keep running (detach), Cancel run (the window closes once the run ended), Don't close.
  2. Only Keep running and Cancel run.
- Recommendation: (1).
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 2)
- Resolution: option (1); `digital_flow_progress_model.cpp`.

### Q-DIGITAL-92: When configuration edits are written
- Kind: gap
- Finding: The editor could write on every edit or on Save.
- Options:
  1. Staged, checked against the type, sent on Save in edit order (one `set_value` per key, then one write; nothing written if any value does not fit or the document refuses).
  2. Write on every edit.
- Recommendation: (1).
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 2)
- Resolution: option (1); `digital_flow_config_model.cpp`.

### Q-DIGITAL-93: Import Block commit and the command log
- Kind: gap
- Finding: Re-running `block import` through the interpreter would re-plan and re-hash on the UI thread.
- Options:
  1. Commit the plan made off the UI thread and echo the equivalent `block import` line in the console (not replayed from the command log).
  2. Run the `block import` line through the interpreter.
- Recommendation: (1).
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 2)
- Resolution: option (1); `digital_core_service.cpp` `commit_import`, `digital_screens.cpp`. The DigitalBlocks board note 12 ('every action replays from the command log') is amended accordingly.

### Q-DIGITAL-94: Unavailable blocks in the Blocks panel
- Kind: gap
- Finding: A block whose manifest cannot be read could be hidden or listed.
- Options:
  1. Listed with a warning count of 1 and their manifest diagnostic in the inspector.
  2. Hidden.
- Recommendation: (1).
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation; raised by m10-digital-flow round 2)
- Resolution: option (1); `digital_core_service.cpp` `list_blocks`, `block_info`.

### Q-DIGITAL-97: How the user enables transistor-level extraction of a block
- Kind: ambiguity
- Finding: `digital-flow-mixed-signal` says the user MAY enable transistor-level extraction per block (manifest `extraction`), but no command or UI set it.
- Options:
  1. A `block extraction <name> [abstract|transistor]` subcommand that answers the mode after setting it and writes the manifest before the record changes, as `block halo` does.
  2. Only by editing `block.json` by hand.
  3. An option of `block representation`.
- Recommendation: (1). It matches `block halo`, can be scripted, and keeps representation and extraction separate.
- Status: approved 2026-12-15 (user's decision of 2026-12-15: follow the recommendation; raised by m10-digital-flow round 3 core)
- Resolution: option (1). `block` has 14 subcommands, and the spec's "Block commands" requirement lists `extraction`.

### Q-DIGITAL-98: Transistor extraction while the abstract representation is shown
- Kind: ambiguity
- Finding: with `extraction: transistor` the block "SHALL be extracted from the full representation", but the user can still switch the block to abstract.
- Options:
  1. Setting `transistor` switches a block shown abstract to full (one undo group); while abstract is shown, the block extracts as an abstract view (`LEFview` TRUE).
  2. Refuse `block representation <b> abstract` while the extraction is transistor.
  3. Switch to full silently at extraction time (needs an extract-area hook).
- Recommendation: (1). The display stays free, extraction always matches what is loaded, and the extract area needs no change.
- Status: approved 2026-12-15 (user's decision of 2026-12-15: follow the recommendation; raised by m10-digital-flow round 3 core)
- Resolution: option (1). Scenario "Transistor-level extraction of a block" in `digital-flow-mixed-signal`.

### Q-DIGITAL-99: Diagnostic when transistor extraction is refused without GDS
- Kind: ambiguity
- Finding: the spec asks for "a diagnostic" when transistor extraction is enabled on a block with no GDS view; no code covered it.
- Options:
  1. Reuse `DIGITAL-BLOCK-004` (no GDS view, abstract only), raised as an error for this refusal.
  2. A new code, `DIGITAL-BLOCK-019`.
- Recommendation: (1). The cause and its text are the same; no new code is needed.
- Status: approved 2026-12-15 (user's decision of 2026-12-15: follow the recommendation; raised by m10-digital-flow round 3 core)
- Resolution: option (1). The manifest stays unchanged and the block keeps `LEFview`. Scenario "Transistor-level extraction without a GDS view".

### Q-DIGITAL-100: Naming the block when a subcell of a full block is edited
- Kind: ambiguity
- Finding: hook H3 named the block only for its top cell; edits to its subcells got the generic read-only text (task 4.6 open item).
- Options:
  1. A `HEFESTO_BLOCK_OF <block>` property on every subcell of a full representation; a subcell shared by identical blocks names the first block.
  2. Look up the parents at refusal time.
  3. Keep the generic text.
- Recommendation: (1). It is cheap, deterministic and needs no hierarchy walk.
- Status: approved 2026-12-15 (user's decision of 2026-12-15: follow the recommendation; raised by m10-digital-flow round 3 core)
- Resolution: option (1). The `DIGITAL-BLOCK-008` text is '<cell> is a read-only cell of imported block <b>; use "block detach <b> <new name>" for an editable copy.' Scenario "Paint into a subcell of a block".

### Q-DIGITAL-101: Piece size of the attachment hash
- Kind: limit (pre-approved hardening)
- Finding: attachment hashing read each file whole.
- Options:
  1. 64 KiB pieces from the local disk, still under the view-file limit.
  2. 1 MiB pieces, as `pdk::sha256_file_hex` uses.
- Recommendation: (1).
- Status: approved 2026-12-15 (input-limit pre-approval and the user's decision of 2026-12-15; raised by m10-digital-flow round 3 core)
- Resolution: option (1), `kAttachmentHashChunk` = 64 KiB. Scenario "Attachment larger than the hash piece".

### Q-DIGITAL-102: Where supply maps follow instance renames and deletes, and when stale entries are pruned
- Kind: ambiguity
- Finding: Q-DIGITAL-15 asks for the update "in the same undo group" and for pruning "when the cell loads", but several commands rename or remove uses, and undo/redo replays them.
- Options:
  1. Hook H6 in `db::rename_use` / `db::remove_use`, plus a `.mag`-read notification. The observer records through the parent's undo recorder, so every command and undo/redo is covered in both modes. A stale entry is one with no use of that name; the read emits an information note and the cell is not marked modified.
  2. Call the supply functions from each command (identify, delete, erase, instance delete).
  3. Prune only when the map is read.
- Recommendation: (1). One place covers every path; option 2 would miss future commands.
- Status: approved 2026-12-15 (user's decision of 2026-12-15: follow the recommendation; raised by m10-digital-flow round 3 core)
- Resolution: option (1). Scenarios "Instance renamed", "Instance deleted" and "Stale supply map entry at load".

### Q-DIGITAL-103: Input limits of fuzz_digital_commands
- Kind: limit (pre-approved)
- Finding: the D17 command fuzz target needs bounds so a run explores commands, not huge numbers or Tcl substitutions.
- Options:
  1. 16 command lines per input, 256 bytes per line, at most 6 consecutive digits, no Tcl substitution characters, only lines starting with `block` or `flow`.
  2. No limits.
- Recommendation: (1).
- Status: approved 2026-12-15 (input-limit pre-approval and the user's decision of 2026-12-15; raised by m10-digital-flow round 3 core)
- Resolution: option (1); `tests/fuzz/fuzz_digital_commands.cpp`.

### Q-DIGITAL-105: Opening the Digital windows from scripts
- Kind: gap
- Finding: the Digital menu items are window actions; scripts and the desktop window smoke test could not open the windows.
- Options:
  1. Register each window action as a desktop-only command of the same name (`hefesto::digital_blocks` … `hefesto::digital_export_macro`) that opens the window and returns "<window> window opened".
  2. Reach the windows only through the menu.
- Recommendation: (1).
- Status: approved 2026-12-15 (user's decision of 2026-12-15: follow the recommendation; raised by m10-digital-flow round 3 shell)
- Resolution: option (1); `digital_window.cpp` `build_m10_digital`, `digital_menu` `digital_window_actions()`; `digital-flow-run` scenario "Digital windows opened by command".

### Q-DIGITAL-106: What Reveal file does in the block inspector
- Kind: gap
- Finding: "SHALL let the user reveal the file" does not say how; opening a file manager starts an external process.
- Options:
  1. Print the stored file's absolute path in the console and copy it to the clipboard; start no process.
  2. Open the folder in the system file manager (`open -R` / `xdg-open`) through the process runner.
- Recommendation: (1).
- Status: approved 2026-12-15 (user's decision of 2026-12-15: follow the recommendation; raised by m10-digital-flow round 3 shell)
- Resolution: option (1); `digital_screens.cpp` `reveal_view_file`, `DigitalBlockInspectorModel::reveal_path`; `digital-flow-block-import` scenario "Reveal an attached file".

### Q-DIGITAL-107: Launch warnings on the desktop
- Kind: gap
- Finding: `prepare_run` asks to confirm warnings (`DIGITAL-RUN-005` PDK commit mismatch, rerun differences); the desktop launch sheet only had the untested-version and consent dialogs.
- Options:
  1. Show the preview's warnings in the sheet; pressing Run confirms the warnings it showed; any other question is declined and the run is refused with its code.
  2. A separate dialog for each warning.
- Recommendation: (1).
- Status: approved 2026-12-15 (user's decision of 2026-12-15: follow the recommendation; raised by m10-digital-flow round 3 shell)
- Resolution: option (1); `CoreFlowRunService::preview`/`start`; `digital-flow-run` "Launch" scenario.

### Q-DIGITAL-108: Paging a filtered log and follow mode
- Kind: gap
- Finding: the log viewer filters and follows, but paging under a filter was not defined.
- Options:
  1. Pages of 200 lines; a filtered page is the next 200 matches after the last one shown, and Previous returns to the earlier page; follow mode reads new lines and keeps the last page shown.
  2. Filter only the current page.
- Recommendation: (1).
- Status: approved 2026-12-15 (user's decision of 2026-12-15: follow the recommendation; raised by m10-digital-flow round 3 shell)
- Resolution: option (1); `DigitalRunLogModel`; `digital-flow-results` "Log viewer" scenario.

### Q-DIGITAL-109: Choosing runs and the baseline in the Compare tab
- Kind: gap
- Finding: the user must be able to choose the baseline; the board shows no control for it.
- Options:
  1. Clicking a run adds or removes it; the first run added is the baseline (★); "Changed only" hides rows whose values all equal the baseline's.
  2. A separate baseline picker.
- Recommendation: (1).
- Status: approved 2026-12-15 (user's decision of 2026-12-15: follow the recommendation; raised by m10-digital-flow round 3 shell)
- Resolution: option (1); `DigitalCompareModel`; `digital-flow-results` "Comparing runs" scenario.

### Q-DIGITAL-110: Canvas pick in the Supply panel
- Kind: gap
- Finding: the board's canvas pick of an instance and a rail point needs a pick mode the canvas does not offer to utility windows.
- Options:
  1. "Use selection" takes the selected block instance (first by name); "Use box centre" takes the box centre as the rail point in exact-decimal µm.
  2. A click-to-pick canvas mode.
- Recommendation: (1).
- Status: approved 2026-12-15 (user's decision of 2026-12-15: follow the recommendation; raised by m10-digital-flow round 3 shell)
- Resolution: option (1); `DigitalSupplyModel::use_selection`/`use_box_point`, `CoreDigitalBlockService::selected_instance`/`box_center_um`; `digital-flow-mixed-signal` scenario "Supply pick from the selection and the box".

### Q-DIGITAL-113: Tolerance of the live-case metrics comparison
- Kind: ambiguity
- Finding: DF-RUN-15 compares a fresh LibreLane run in the pinned image with the committed fixture's `final/metrics.json`; the comparison rule was not stated.
- Options:
  1. Byte or text equality with the fixture's `final/metrics.json`.
  2. `digital-json:tol=1e-6/1e-9` by value.
  3. A looser per-metric tolerance.
- Recommendation: (2). Same image and PDK as the fixture, so the flow is deterministic, but numbers are compared by value. Green in runs 49732149068 and 49739616496.
- Status: approved 2026-12-15 (user's decision of 2026-12-15: follow the recommendation; raised by m10-digital-flow round 3 perflive)
- Resolution: option (2); `tools/golden/librelane_fixtures/live.py` `LIVE_TOLERANCE`, DF-RUN-15 `digital.toml`. Test tooling only; no product behaviour changes, so no spec scenario.

### Q-DIGITAL-114: Power pins of the DF-MS-09 ldo test macro
- Kind: ambiguity
- Finding: LibreLane's `Checker.DisconnectedPins` stopped the DF-MS-09 variant because the `ldo` macro has no power pins (run 49732149068).
- Options:
  1. Give the ldo cell VPWR/VGND pins and `PDN_MACRO_CONNECTIONS`.
  2. Keep signal pins only and list ldo in `IGNORE_DISCONNECTED_MODULES`.
  3. Drop `Checker.DisconnectedPins`.
- Recommendation: (2). It is the smallest change LibreLane itself suggests and keeps the DRC and LVS checks intact.
- Status: approved 2026-12-15 (user's decision of 2026-12-15: follow the recommendation; raised by m10-digital-flow round 3 perflive)
- Resolution: option (2); `live.py ms09-variant` adds `IGNORE_DISCONNECTED_MODULES ["ldo"]`. DF-MS-09 is green in run 49739616496 with Magic DRC 0 and Netgen LVS 0. A test-design configuration only; no product behaviour changes, so no spec scenario.

### Q-DIGITAL-115: Wire content of the synthetic 200 MiB block
- Kind: ambiguity
- Finding: D18's large-import workload needs a generated 200 MiB block; its content decides what the gate measures.
- Options:
  1. Random met1/met2 segments, 2-60 µm, overlapping, seed 20261215.
  2. On-track routing with no overlaps.
  3. Instances only, padded to size.
- Recommendation: (1). It is deterministic, pessimistic and gives Magic the same layout for the instruction comparison. Hefesto's read costs about the same as Magic's (182 G vs 203 G instructions), so the 10 s import target is likely out of reach on this workload; keep the workload and review the target at exit.
- Status: approved 2026-12-15 (user's decision of 2026-12-15: follow the recommendation; raised by m10-digital-flow round 3 perflive)
- Resolution: option (1); `bench/digital/generate.py`; the large-import row stays an M3 Pro gate.

### Q-DIGITAL-116: How the run-watcher latency is measured
- Kind: ambiguity
- Finding: D18's watcher row (≤ 500 ms) does not say where the latency starts and ends.
- Options:
  1. From `state_out.json` appearance (5 ms sampler) to the `RunWatcher` poll that counts the step; a poll counting k steps takes the k oldest after its own scan.
  2. Wall time of `poll()` only.
  3. End to end through the desktop UI.
- Recommendation: (1). The UI update belongs to the shell and is measured there.
- Status: approved 2026-12-15 (user's decision of 2026-12-15: follow the recommendation; raised by m10-digital-flow round 3 perflive)
- Resolution: option (1); `bench/digital/watch.cpp`; 249 ms worst case in run 49732144465.

### Q-DIGITAL-117: gds write instruction gate once a baseline exists
- Kind: ambiguity
- Finding: the `gds_gate.py` pattern lets a recorded baseline replace Magic's count, which would waive D18's gate.
- Options:
  1. The baseline + 2 % replaces Magic's count.
  2. The limit is the smaller of Magic's count and the baseline + 2 %.
- Recommendation: (2). D18 says recording a baseline does not waive a gate.
- Status: approved 2026-12-15 (user's decision of 2026-12-15: follow the recommendation; raised by m10-digital-flow round 3 perflive)
- Resolution: option (2); `digital_gate.py` `callgrind_row` uses min(Magic, baseline × 1.02); regression test in `bench/digital/tests`.

### Q-DIGITAL-118: D18 rows named for the M3 Pro, when run on the CI runner
- Kind: ambiguity
- Finding: two D18 rows (spm import, large import) are targets on the M3 Pro; the CI runner is a different machine.
- Options:
  1. Gate them on the runner too.
  2. Record them on the runner as information and gate them only on an `m3pro` record.
- Recommendation: (2).
- Status: approved 2026-12-15 (user's decision of 2026-12-15: follow the recommendation; raised by m10-digital-flow round 3 perflive)
- Resolution: option (2); `gates.json` `machines: ["m3pro"]` on spm-import and large-import; `digital_gate.py` reports them as information on the runner.

### Q-DIGITAL-119: Switching a block back from abstract to full
- Kind: ambiguity
- Finding: the full representation is built by reading the GDS view (read-only) and annotating it with the LEF view; switching full -> abstract cleared the cell and switching back read the GDS view again. That is the same work as the import's own read, so design D18's row "abstract -> full <= the import time" compared two equal costs (about 10 minutes each for the 200 MiB block on the CI runner) and passed or missed on runner noise (perf.yml 49882193084: 759 s against 712 s; 50294191964: 613 s against 540 s). Block views never change (an update writes a new folder and new hashes), so the cell a second read builds is the cell the first one built.
- Options:
  1. Keep re-reading the GDS view and give the row a tolerance.
  2. Measure both sides with callgrind instruction counts.
  3. Keep the full representation's cell contents for the session while the block is shown abstract (paint planes, labels, elements, properties, flags, uses with their identifiers) and restore them when switching back, as long as the views (GDS path, GDS and LEF hashes) are unchanged and the subcells the uses place are still the loaded cells of that GDS file; otherwise read the GDS view again.
- Recommendation: (3). It makes the switch back a restore (about 5 s for 1,000,000 uses, against about 27 s for the import on the same block on an M-series Mac, and about 0.1 s against 8 s for 100,000 uses), so the row keeps its target and statistic and passes by a wide margin; (1) weakens the gate and (2) would take hours under callgrind for a 10-minute read. The cost is memory: while the block is shown abstract the session keeps the full cell contents it held while full was shown (the switch to abstract no longer frees them); they are freed by the switch back, by an update or by closing the project.
- Status: approved 2026-12-18 (user's standing rule: follow the recommendation; raised by the m10-digital-flow D18 rep-to-full gate fix)
- Resolution: option (3); `src/core/src/digital/block/rep/held.cpp` (`hold_full`, `restore_full`), `BlockRecord::held_full`; spec scenario "Switching back to full restores the held cell" in `digital-flow-block-import`; tests in `tests/unit/digital/block/rep_test.cpp`. No measurement change: `bench/digital/gates.json` keeps `rep-to-full.seconds <= large-import.seconds`.

### Q-DIGITAL-120: Selecting a flow design from a script
- Kind: ambiguity
- Finding: round 3 made each Digital window action a command of the same name (Q-DIGITAL-105), with no argument. The progress view opens only for a started run or when a design with a live run is selected in Flow Designs (re-attach at design open, Q-DIGITAL-23), so no script, and no desktop CI smoke run, could reach it (task 10.4 stayed open).
- Options:
  1. `hefesto::digital_flow_designs ?design?`: with a design name (a folder of the project that Flow Designs lists), the command selects it as a click on its row does; a live run of the design is re-attached and its progress view opens, and the result names the run. An unknown name fails with `CMD-USAGE-001`; the other window commands take no argument and fail with their usage when given one.
  2. A separate command `hefesto::digital_select_design <name>`.
  3. No scriptable selection: the progress view stays the user's manual check.
- Recommendation: (1). It reuses the existing window command and the row-click path (the same re-attach code), adds no command name, and lets the Linux desktop legs render the progress view against the fake `librelane`; (2) duplicates the window command and (3) leaves task 10.4 without CI evidence.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation)
- Resolution: option (1); `select_argument` in `src/shell/desktop/src/digital_window.cpp`, `DigitalFlowScreens::select_design`; window smoke test "hefesto: the flow progress window opens for a running flow (x11|wayland)" in `tests/unit/digital/shell/CMakeLists.txt`.

### Q-DIGITAL-121: User preferences in the desktop app
- Kind: defect
- Finding: the flow screens persist registered installations, consents and untested-version confirmations to the user preferences file (`<storage>/preferences.json`, capability `digital-flow-run` "Flow installation": stored in the user's application settings), and hefesto-cli loads that file into the user settings layer at startup, but the desktop app's startup did not: after a restart the desktop had no installation and asked for consent again.
- Options:
  1. The desktop startup loads the whole preferences file into the user settings layer, as hefesto-cli does (app-startup's built-in, user, project and session layers).
  2. Load only the `flow-*` settings.
- Recommendation: (1). One startup sequence for both front ends; the user layer is the documented place of per-user settings, and (2) would leave the other per-user settings (a chosen PDK root, the compat preferences) different between the CLI and the desktop.
- Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation)
- Resolution: option (1); `desktop_storage_files()` (`src/shell/desktop/src/options.cpp`) and `env.user_preferences` in `src/shell/desktop/src/shell.cpp`; unit test "the desktop loads the preferences file the flow writes" (`tests/unit/shell/options_test.cpp`) and the progress window smoke test, which starts the desktop with an installation and a consent stored only in that file.
