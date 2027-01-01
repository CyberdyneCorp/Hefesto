# Hefesto

[![OpenSpec Validate](https://github.com/CyberdyneCorp/Hefesto/actions/workflows/openspec-validate.yml/badge.svg)](https://github.com/CyberdyneCorp/Hefesto/actions/workflows/openspec-validate.yml)
[![License: Apache-2.0](https://img.shields.io/badge/license-Apache--2.0-blue.svg)](LICENSE)

**Hefesto is a VLSI chip design tool written in C++20.** You draw schematics, lay out transistors and cells, check design rules, extract parasitics, run LVS, simulate with ngspice, inspect the result in 3D, and package the design for a fabrication shuttle. It runs on Linux and macOS, and later on iPad.

It is **data-compatible with [Magic VLSI](https://github.com/RTimothyEdwards/magic)**. Hefesto reads and writes the same files as Magic, and produces the same DRC results, GDS and netlists. So the open PDKs, sky130, gf180mcu and IHP sg13g2, work unchanged.

> **Status (2026-12-22): M0 to M8 complete (M5 to M8 archived). In progress: M9 (LVS and simulation), M10 (3D view, plotting and routing, digital flow), M11's MCP server for external agents, M13's tapeout tools, M13's plugins and M13's operations, onboarding and packaging (all pulled forward). Not started: the in-app AI agent (M11), plowing (M12) and the iPad app (M14). The Desktop Alpha (M4) is signed off (2026-12-05). What is left per release is under [What's missing](#whats-missing).**
> - **Specs:** 163 capabilities in [`openspec/specs/`](openspec/specs/); every milestone's readiness and requirement coverage are checked in CI ([`docs/roadmap.md`](docs/roadmap.md) has the per-milestone status).
> - **Layout, DRC and scripting (M1 to M4):** Magic technology files, the corner-stitched database, `.mag` read and write (all 441 sky130 standard cells round-trip byte-identical), Magic's editing command set with undo, connectivity and the wiring tool, Magic's DRC with the background checker, an embedded sandboxed Tcl that runs the sky130A, gf180mcuD and ihp-sg13g2 startup and device scripts unchanged, PCells (Tcl and native C++ generators) and the cell, library and technology managers.
> - **Interchange (M5, M6):** mask generation with every cifoutput/cifinput operator, GDS and CIF read and write, LEF/DEF and OASIS; every golden case matches Magic or carries an approved deviation.
> - **Extraction (M7):** `extract` (nodes, capacitance, lumped resistance, devices, substrate, hierarchy), `ext2spice`, `ext2sim`, `extcheck`, `extresist` and antenna checking, with the top bar's Extract button. The PDK standard-cell extractions and netlists of sky130, gf180mcu and sg13g2 match Magic (one approved deviation); `extract` runs under its interim instruction gate (1.33x Magic's count, the target stays at or below Magic).
> - **Schematic capture (M8):** xschem-compatible schematics and symbols, PDK symbol libraries and Tcl generators, SPICE and LVS netlists, the `schematic`/`xschem` commands and the desktop Schematic tab. Complete (2026-12-05): all SCHEM golden cases replay or carry an approved deviation, and the clean-room gate (G1) is accepted. Export to PDF and PNG moves past M8.
> - **LVS and simulation (M9):** embedded ngspice in a worker process, deck preparation, results and measurements, sweeps, corners and Monte Carlo run sets, the `sim` command, and netgen-compatible LVS (`lvs` on SPICE/CDL, structural Verilog and `.sim` netlist files with PDK setup files, which may read further netlists and libraries through the sandbox, headless or non-blocking in the desktop app with its status chip), `lvs -layout` on an extracted layout cell and `.sch` schematics, simulation of a layout cell (parasitics none, C or RC, with a layout-to-SPICE net-name map) or a schematic testbench (`schematic simulate`, `xschem raw`), bundled PDK model descriptors (sky130, gf180mcu, sg13g2) and a `job.json` per stored run, layout/device-current and schematic-net probes, operating-point annotation and embedded graphs on schematics, the current-density feed of a layout run in mode `rc` to the 3D view, and LVS end to end: `lvs probe` cross-probing from a result to the layout and the schematic, `schematic lvs` from the schematic tab with the PDK's netgen setup, the desktop LVS result browser with cross-probe highlights, Beta LVS checks of an inverter (match and a broken variant) on sky130, gf180mcu and IHP, and the Beta post-layout run (the drawn inverter with RC parasitics in its FO4 testbench, delay within 30 % of the schematic run) on sky130 and gf180mcu, with the worker confinement reviewed and the LVS and simulation benchmarks in CI; measurements, specifications and run-set statistics (`sim meas|spec|stats`: `.meas` import, yield, Cpk, histograms, correlation); netgen's console texts and top-level commands (`readnet`, `cells`, `ports`, `property`, `log`, ...) in `hefesto-cli --netgen`; and the desktop Waveforms tab (traces of live, stored and imported runs drawn while a job runs, cursors A/B with deltas, complex modes, stacked panels and log axes driven by `sim view` and `sim cursor`, views saved per testbench, the Run set card with sweep, corner, Monte Carlo and yield views, cross-probe from a trace to the layout or schematic net, the Simulate button and the testbench panel). The IHP sg13g2 compact models are built into the Beta engine, so the IHP simulate and post-layout Beta steps run in CI too.
> - **3D (M10):** the 3D tab with layout-layer and mask-layer modes, picking and net highlighting, cross-sections and glTF/STL export (phases 1 and 2 of 3); phase 3 has started with the overlay dropdown, the capacitance heat map and coupling markers from the `.ext` file, and resistance networks with values from `extresist`; phase 2's exit check passed, and the current-density overlay is bound to a finished simulation run of the rendered layout cell, read through M9's overlay feed (a run without a layout net-name map shows a notice; IR-drop/EM overlays wait for the reliability analyses).
> - **Plotting and routing (M10, in progress):** `plot postscript`, `plot pnm` and `plot svg` (PostScript and PNM byte-identical to Magic), SVG and PNG view export, the maze router with `iroute route`, `*iroute`/`*mzroute` and `mazeroute`; in the desktop, File > Export Image… and the maze helper panel (Options > Maze Router). Round 5 brings the maze engine under Magic's instruction count (0.52-0.97x on the routed LEG-MZ cases and `mazeroute`), makes the 200 um sky130A agent route finish (about 1.2 s on the CI runner), sizes `plot pnm` images as Magic does, and lets Stop and Interrupt take a click while an export or helper route runs; the exit waits on the agent-route time on the M3 Pro and the user's design review and manual desktop runs.
> - **Digital flow (M10, round 3 of 4):** hardened LibreLane macros as read-only blocks: `block import` from a run's `final/` folder, a `MACROS` entry or loose files (and `hefesto-cli --block-import`), with consistency checks, full and abstract representations, `block update` with a pin diff, `block place` on the manufacturing grid with DEF orientations, a halo whose intrusions show in `drc why`, supply maps, checks and straps, and `PDN_MACRO_CONNECTIONS` output. Round 2 adds the LibreLane configuration editor (`flow design new`, `flow config get|set`, `flow macro add`, keeping every untouched byte of JSON and YAML files), running the user's own LibreLane installation as an external process (`flow install|run|resume|cancel|status|runs`, `hefesto-cli --flow-run --allow-external-flow`: consent, live progress, cancellation, reproducibility record), results browsing (`flow results|report|compare|open`, `hefesto-cli --flow-results`: metrics, sign-off gates, DRC, antenna and LVS reports mapped to the layout), LVS with blocks as black boxes and macro export (`block symbol|export`, `hefesto-cli --macro-export`). LibreLane is never bundled. Round 3 adds the desktop run screens (Flow Designs, Installations, Run with consent, live progress with Cancel and re-attach), the Runs window's Logs, Violations and Compare tabs, the Export Macro window, supply maps that follow instance renames and deletes (with undo), `block extraction` for transistor-level extraction of a block, and the live LibreLane cases DF-RUN-15 and DF-MS-09 in CI.
> - **MCP server for external agents (M11, pulled forward, round 3, exit met except the user's items):** `hefesto-cli mcp --project <dir>` speaks the Model Context Protocol (2025-06-18) over stdio, so Claude Code and other MCP clients can help design a chip. Typed tools on the command API (read the layout and technology, edit with one undo step per call, DRC whose default region lists the error markers on the cell's edge, extraction, LVS, simulation, routing, block placement and PNG images of the view, a plot or the 3D view) give the same results as the equivalent Tcl script; `hefesto://` resources expose the session, technology, compiled rule table, cells and DRC/LVS results, and clients can subscribe to them. It is off until enabled per project (`hefesto-cli mcp enable`), the grant is limited to read, edit or run classes, files go through the script sandbox, every call is written to an audit log, `--scratch` works on a copy, and a PDK the user marks confidential (`pdk confidential <name> on`) needs an acknowledgment. The desktop endpoint (a per-user Unix socket, `hefesto-cli mcp --attach` as the client's bridge) is wired into the main window: the Agent menu opens the MCP Server and MCP Activity windows, `edit` and `run` calls show an approval card above the canvas while the layout keeps drawing, the region an edit touched is highlighted, and a scratch connection's cells are reviewed and applied as one undo step. The user guide, with a worked example (fixing the DRC errors of a cell), is [docs/guides/mcp.md](docs/guides/mcp.md). Hefesto makes no network or model calls for it.
> - **Tapeout (M13, pulled forward, in progress, round 3 of 4):** `sealring generate` writes sky130, IHP sg13g2 (the PDK's PCell by default, `-magic` for Magic's assembly) and native gf180mcu seal rings, `sealring wrap` and `sealring find` wrap a chip and recognise an existing ring, and the Seal Ring dialog opens from Tapeout > Seal Ring…. Fill and density: `fillgen run [<layout>]`, `fillgen clear` and `hefesto-cli --fill` generate sky130 fill (the reference's tiled flow in up to 8 private sessions, `<top>_fill_pattern.gds.gz` and its `.mag` form) and paint gf180mcu metal fill, as one undo step, keeping fill away from no-fill instances, the seal ring band and reserved regions; `fillgen status` tells whether the fill is current or stale. The JSON fill recipes and density rule sets cover sky130, gf180mcu and IHP, and the `density` command (`density check`, `density rules`, `density report`, `hefesto-cli --density`) writes JSON, table and `check_density.py`-style reports; the sky130 fill and density cases replay against open_pdks' scripts. Sign-off checklist: the `signoff` command and `hefesto-cli --signoff` run the checklist (structural items, Magic DRC and antenna in a private session, pins and power pins, waivers, the LVS result, seal ring and density through the tapeout tools, and KLayout decks as external processes with `.lyrdb` import), and the desktop Sign-off panel (Window > Sign-off) runs it with progress, markers on the canvas, waivers and run history. Shuttle export: `shuttle export` and `hefesto-cli --shuttle` write Tiny Tapeout, ChipFoundry, wafer.space and IHP packages (layout, LEF, DEF, black-box Verilog, `info.yaml`, IHP `doc/info.json`, MANIFEST.sha256, deterministic zip) with validation and a readiness summary, running the sign-off checklist and placing the seal ring on export; fill on export and the Export for Shuttle window follow in round 4.
> - **Operations, onboarding and packaging (M13, pulled forward, round 1 of 4):** opt-in crash reports (an async-signal-safe handler in `hefesto` and `hefesto-cli`, `hefesto-crash/1` reports with no design data, `crashreport` and `hefesto-cli --crash-reports`); consent settings that only you set (`privacy.crash-reports`, `privacy.telemetry`, `updates.check`, `updates.channel`), an administrator site file that can only restrict them, and a first-launch Privacy and updates sheet before any network request; Ed25519-signed `hefesto-update/1` manifests verified before parsing, with rollback and freeze refusal (`updates check|status|channel`, `hefesto-cli --check-updates`; nothing is downloaded yet); `project new` and `hefesto-cli --new-project` with atomic creation from `hefesto-template/1` templates (empty layout and analog block for sky130A, gf180mcuD and ihp-sg13g2) and the New Project wizard (File > New Project…); unsigned packages built in CI: AppImage and `.deb` from an AlmaLinux 8 build, and a macOS `.app` with pinned MoltenVK. Sending reports, telemetry, update downloads, signing, help and tutorials follow in rounds 2 to 4.
> - **Raven go/no-go:** GO (2026-11-10). See [`docs/decisions/raven-go-no-go.md`](docs/decisions/raven-go-no-go.md). Build instructions: [`docs/building.md`](docs/building.md).
> - **Screenshots:** the running app [at M11](#screenshots-running-app-m11-mcp) (MCP Server and MCP Activity windows), [at M10](#screenshots-running-app-m10-3d) (3D tab, capacitance heat map, current density), [at M9](#screenshots-running-app-m9) (LVS status chip, LVS result browser, Waveforms tab and viewer commands), [at M8](#screenshots-running-app-m8) (Schematic tab), [at M7](#screenshots-running-app-m7) (Extract running and cancelled), [at M4](#screenshots-running-app-m4) (PCells, place device, wiring, managers, Tcl console), [at M3](#screenshots-running-app-m3) (DRC) and [at M2](#screenshots-running-app-m2) (editor), then the [design mockups](#screenshots-design-mockups); the 3D tab is under [3D inspection](#3d-inspection).

## What's missing

What each release still needs (details and task lists in [`docs/roadmap.md`](docs/roadmap.md) and `openspec/changes/`):

- **Desktop Alpha (M4):** signed off 2026-12-05. Left: the App Review inquiry, and the frame-rate runs on the reference M1 Mac and on Linux with a discrete GPU.
- **Desktop Beta (M9):** live Linux X11/Wayland input and Orca (moved from the Desktop Alpha), the legal review of the ngspice linking, the rest of the SIM/SIMADV golden replay with the engine (38 cases still carry a deviation) and the SCHEM-SIM replay, the rest of netgen's console output (pin tables of unequal pairs, the interactive comparison commands), the flat LVS performance gate, a green scheduled nightly fuzz run, and the outside reviewer and clean-room roster attestation.
- **M10:**
  - 3D: the IR-drop and EM overlays, which wait for the reliability desktop screens; the "Detach view" sign-off (the detached window still misses the front on an occasional first press).
  - Plotting and routing: the design sign-off and the Linux manual desktop run, then the archive.
  - Digital flow: round 4 (the remaining performance gates, the nightly fuzz run of every target, the LVS panel's sign-off evidence line, the GUI checks against the boards and the manual runs on Linux and macOS with a real LibreLane installation).
  - Collaboration and layout diff: the commands, the git drivers and the conflict resolver's logic work (see [`docs/user/git.md`](docs/user/git.md)). Left: the desktop screens, Apple file versions and the Magic captures.
  - EM/IR reliability: the analyses, co-simulation and the headless views work. Left: the desktop screens, the CI captures, the performance gates and the exit.
- **M11 (AI layout agent):** the in-app agent is not started (model providers, the propose-and-approve flow, the four abilities, the benchmark suite; Q-AGENT-1, -3, -4, -6 and Q-SIMADV-12 are still open). MCP server exit: the D21 exit table in [`docs/roadmap.md`](docs/roadmap.md) is met on the merged round-3 branch except the user's items, the manual Claude Code sessions (headless and attached, Linux and macOS) and the M3 Pro desktop frame-time row, which needs a Vulkan desktop build; the change is archived after those.
- **M12 (plowing):** in progress: the plowing engine's searches and first rules are in the core; `plow` does not plow yet.
- **Desktop 1.0 (M13):** seal rings for IHP and gf180mcu, chip wrapping and the Seal Ring dialog; the KLayout verdict on the native fill (see [`docs/guides/shuttle.md`](docs/guides/shuttle.md) for the packages), the gf180mcu top-metal fill and the Fill & Density panel; sign-off rounds 2 to 4; shuttle package writing; plugins and the SDK; crash reporting, telemetry and updates; onboarding and tutorials; the Linux packages and the signed macOS app; the performance targets; and the legal counsel review of the clean-room processes.
- **iPad 1.0 (M14):** not started.

## Features

```mermaid
mindmap
  root((Hefesto))
    Magic compatibility
      Tech files and mag cells
      Same DRC results
      Same GDS and netlists
      Existing PDK scripts and PCells
    Layout editing
      Box, paint, select, wire
      Hierarchy and arrays
      Maze router and iroute
      Plot to PostScript, PNM and SVG
      Labels, ports, properties
      Undo and redo
    Schematic capture
      xschem compatible files
      PDK symbol libraries
      SPICE and LVS netlists
    Verification
      Continuous DRC
      Extraction and parasitics
      Built-in LVS, netgen compatible
      Antenna and EM-IR checks
    Simulation
      Embedded ngspice
      Waveforms and cross-probing
      Corners and Monte Carlo
      Yield statistics
    3D visualization
      Layer stack from tech file
      Cross-sections and net isolation
      Current and capacitance overlays
      glTF and STL export
    Interchange
      GDSII and OASIS
      CIF
      LEF and DEF
      LibreLane digital blocks
    Tapeout
      PDK manager
      Fill and density
      Seal ring
      Shuttle packages
    AI layout agent
      MCP server for external agents
      Natural-language commands
      Device and cell generation
      DRC and LVS fix loop
      Schematic-driven layout
      mcp["MCP server for external agents (headless hefesto-cli mcp, desktop endpoint)"]
    Platforms
      Linux and macOS desktop
      iPad with touch and Pencil
      Headless CLI
      Plugins and scripting
```

## Screenshots (running app, M11 MCP)

Captured by CI on Linux (X11) from the desktop app (`scripts/capture_mcp_screens.py`, CI run 49795164490): the Agent menu's MCP Server window with the server off (the opt-in, the classes, Approve without asking, Scratch mode, the attach command with Copy, the connected clients with Disconnect and Review scratch…), and the MCP Activity window (search, class filter, Problems only, the call list, Show region and Export range). Both are utility windows beside the main window in this release (Q-AGENT-76); the approval card and the scratch review are covered by tests but not captured yet.

![MCP Server window](docs/images/app/m11-mcp-server-window.png)

![MCP Activity window](docs/images/app/m11-mcp-activity-window.png)

## Screenshots (running app, M10 3D)

Captured by CI on Linux (X11) from the desktop app (`hefesto --input ... --capture-running FILE`, view3d capture job): `render3d` opens the 3D tab on a small test cell in layout-layer mode, with the layer stack (hide, solo, transparency), the Orthographic/Perspective and Isometric/Top/Front/Side views, net isolation, span connected layers, the substrate slab, cross-section, glTF export and Detach view.

![3D tab](docs/images/app/m10-view3d-tab.png)

The capacitance heat map overlay (phase 3), captured by the CI window test "3D tab with the capacitance heat map overlay" on Linux (X11): sky130A `sky130_fd_sc_hd__inv_1` after `extract all`, in mask-layer mode with magic-compat on, each net coloured by its total capacitance from the `.ext` file and drawn on its layers (retaken 2026-11-29 after the overlay-height fix; the earlier capture had the prisms above the view), with the legend in fF (range 0.291 to 0.466 fF), the Overlay menu, opacity and coupling threshold in the side panel.

![3D tab with the capacitance heat map overlay](docs/images/app/m10-view3d-overlay.png)

The current-density overlay (phase 3), captured by the CI window test "3D tab with the current density overlay" on Linux (X11): the Overlay menu set to Current density, each wire's resistor edge drawn as a heat prism with the value as given (not recomputed), the legend in mA/µm with its range (0.150 to 2.40) and a line naming the run and its qualifier, and the Dataset stepper in the side panel. The values come from a test-only fixture source; in the app the entry is enabled once a simulation run of the cell has finished and reads M9's overlay feed; a run without a layout net-name map shows a notice naming the run instead of a heat map.

![3D tab with the current-density overlay](docs/images/app/m10-view3d-current-density.png)

## Screenshots (running app, M9)

Captured locally on macOS from the desktop app during M9 round 4 (no CI capture job covers LVS yet): after `lvs layout.spice mismatch.spice` in the command bar, the top bar's LVS status chip reads `LVS mismatch (2)` and the Diagnostics tab holds the run's log. The chip has six states (not run, match, mismatch, error, cancelled, stale); a layout edit after a run turns it to `LVS stale`, and a second `lvs` during a run asks whether to replace it.

![LVS status chip after a mismatching run](docs/images/app/m9-lvs-chip-mismatch.png)

The Waveforms tab (M9 round 10), captured by CI's "Capture the Waveforms tab" step on Linux (X11, run 47663231933): after `sim import tran.raw` and `tab waveforms`, the viewer card shows the imported job's `v(out)` trace with its time axis, and a press in the plot placed cursor A (readout `A 423.1p s`, the trace table's A column `761.5m V`). The card's Probe, Mode (complex display), Fit and Clear buttons sit in its header. A trace cross-probes to its layout or schematic net when the run has a net-name map; the Simulate button in the top bar runs the testbench.

![Waveforms tab with an imported transient result and cursor A](docs/images/app/m9-waveforms-tab.png)

The LVS result browser (M9 round 11), captured by CI's LVS-browser capture step on Linux (X11, run 51069746960): EX-026's cell `ex` compared with the netlist Hefesto's own `ext2spice lvs` writes, then `lvs probe net 1 d` and a click on the LVS chip. The chip reads `LVS match`, the browser card lists the pair `ex vs ex` as a match, and the probed net is outlined on the canvas. The test technology has no display styles, so no layers are drawn.

![LVS result browser after a matching run and a net probe](docs/images/app/m9-lvs-browser-ci.png)

The viewer commands (M9 round 11, same CI run): after `sim import`, `sim view panel add 2`, `sim view trace add <job> tran1 v(out) -panel 2` and `sim cursor a 1n`, the Waveforms card shows two stacked panels with the trace in the second, cursor A at 1 ns (`v(out)` 1.8 V in the trace table), and the new Run set button in its header.

![Waveforms card driven by the viewer commands](docs/images/app/m9-waveforms-view-commands.png)

## Screenshots (running app, M8)

Captured by CI on macOS from the desktop app (`hefesto --input ... --capture FILE`, step "Capture the Schematic tab", `scripts/capture_schematic_tab.py`; CI run 46325962819). The tab follows the M8 schematic board ([`Schematic.dc.html`](docs/design/mockups/Schematic.dc.html), render [`schematic-m8.png`](docs/images/ui/schematic-m8.png)).

### Schematic tab

An xschem-compatible testbench (`tests/data/schem/devlib/tb/ihp_style_tb.sch`) open in the Schematic tab: the system symbol library with search, the hierarchy breadcrumb, the canvas in the schematic palette, the netlist bar, the messages panel and the properties panel.

![Schematic tab](docs/images/app/m8-schematic-tab.png)

### Selection and field view

The same testbench after `schematic select instance R1`, `schematic select wire 0` and `schematic hilight net IN`: the selected resistor and wire are drawn in white with a dashed box, the highlighted net twice as thick in its colour; the properties panel shows one row per attribute of R1 (`name`, `value`, `m`), and the field editor under it (Key, Value, "Apply to all selected", Set) runs one `schematic setprop` line per change, or `schematic setprop selection` for every selected object.

![Schematic selection and field view](docs/images/app/m8-schematic-field-view.png)

### Netlist run

The `n` binding on a resistor whose value takes 4 s of Tcl: the netlist bar shows the Interrupt card while the run goes on; the fit holds the whole value text.

![Schematic netlist run](docs/images/app/m8-schematic-netlist.png)

### Hierarchy and messages

Left, the breadcrumb after descending into `x1` (`top.sch › x1`); right, the messages panel with the error of a failed command and the warning of a missing symbol.

<p><img src="docs/images/app/m8-schematic-hierarchy.png" alt="Schematic breadcrumb after a descend" width="49%"> <img src="docs/images/app/m8-schematic-messages.png" alt="Schematic messages panel" width="49%"></p>

The rotated resistor inside `x1` writes its texts ("R1", "1k", "m=1") as columns of upright glyphs beside the symbol. `Ctrl+E` or a click on the "top.sch" crumb goes back to the top.

### Editing on the canvas

Left, a click on a wire selects it alone (`schematic select wire 0`) and the properties panel shows it; right, a library row dragged onto the canvas is placed where it is dropped (`schematic place ammeter.sym <x> <y>`, the new `Vmeas1`).

<p><img src="docs/images/app/m8-schematic-wire-pick.png" alt="A wire picked by a click" width="49%"> <img src="docs/images/app/m8-schematic-drag-place.png" alt="A symbol placed by drag from the library" width="49%"></p>

Left, the default keys on `x1` (R rotate, F flip, u and U undo and redo, k highlight, q properties): its texts follow the rotation; right, Copy and Paste through the system clipboard (Command-C, Command-V at the pointer): the pasted `x2` is selected and shown in the properties panel.

<p><img src="docs/images/app/m8-schematic-default-keys.png" alt="Default keys on an instance" width="49%"> <img src="docs/images/app/m8-schematic-clipboard.png" alt="Copy and Paste through the system clipboard" width="49%"></p>

### Key bindings

The key-binding sheet opened from the Schematic tab shows the editor's `schematic` table (xschem-style defaults, rebindable with `macro schematic KEY "TEXT"`).

![Schematic key bindings](docs/images/app/m8-schematic-keys.png)

## Screenshots (running app, M7)

Captured by CI on Linux from the desktop app (`hefesto --input ... --capture-running FILE`, step "Capture the Extract button", run 46155373928).

### Extract running

The top bar's Extract button runs `extract all` on the window's root (a 900 x 900 grid of the EX cases' `exttest` technology); after two seconds the running card shows the elapsed time, the command and its Interrupt button.

![Extract running](docs/images/app/m7-extract-running.png)

### Extract cancelled

Ctrl-C during the same `extract all` (CI run 46339858670): the job is cancelled before the console interrupt, inside the cell being extracted, so the previous `big.ext` is unchanged and no temporary file is left; the status bar shows the interrupted script.

![Extract: a cancelled run keeps the previous big.ext and leaves no temporary file](docs/images/app/m7-extract-cancelled.png)

## Screenshots (running app, M4)

Captures of the desktop app on sky130A (commands in [`docs/design/m4-ui-conformance.md`](docs/design/m4-ui-conformance.md)).

### PCell dialog

Place device runs the PDK's own Tcl generator for `sky130_fd_pr__nfet_01v8`, with its parameters in the PCell dialog.

![PCell dialog](docs/images/app/m4-pcell-dialog.png)

### Cell and technology managers

`cellmanager create; techmanager create` on `sky130_fd_sc_hd__inv_1`.

![Cell and technology managers](docs/images/app/m4-managers-cells.png)

### Place device search

The Place device popup filters the PDK's toolkit menus as you type (`mos` on sky130A), grouped by the menus the PDK's own Tcl startup script registered.

![Place device search](docs/images/app/m4-place-device-filter.png)

### Wiring tool

The wiring tool on `sky130_fd_sc_hd__dfxtp_1`: the wire follows the pointer with a HUD showing its type, width and direction, and the inspector shows the wire's width controls and the wiring stack of the technology.

![Wiring tool](docs/images/app/m4-carry-wiring-hud.png)

### Tcl console

![Tcl console](docs/images/app/m4-console.png)

## Screenshots (running app, M3)

Captures of the desktop app checking `sky130_fd_sc_hd__dfxtp_1` with two metal1 squares painted too close, taken with `--run 'CMD; …' --capture FILE` (commands in [`docs/design/m3-ui-conformance.md`](docs/design/m3-ui-conformance.md)).

### Privacy, updates and the New Project wizard (M13)
The m13-operations boards (design D16; delegated sign-off 2026-12-06): the first-launch Privacy and updates sheet over the main window, Settings > Privacy with the crash report list and the administrator-locked state, the preview of the exact bytes a crash report would send, and the five-step New Project wizard. Round 1 builds the sheet, the Privacy panes and the wizard; the crash prompt, update screens, help browser and tutorial panel follow.

![Privacy and updates board](docs/images/ui/m13-operations-privacy.png)

![New Project wizard board](docs/images/ui/m13-onboarding-wizard.png)

### DRC results browser

After `drc check; drc catchup`: the DRC chip and status bar show the error count, the DRC panel groups the errors by why-text, and Prev/Next step through them in `drc find` order (`#3 of 11`), with the error area under the box in the inspector.

![DRC results browser](docs/images/app/m3-drc-browser.png)

### `drc why`

![drc why at the box](docs/images/app/m3-drc-why.png)

### Ignored rules, light theme

`drc ignore li.3`: the ignored rule is listed apart and left out of the groups.

![DRC panel with an ignored rule, light theme](docs/images/app/m3-drc-light.png)

### Not run

![DRC not run](docs/images/app/m3-drc-not-run.png)

## Screenshots (running app, M2)

Captures of the current desktop app (macOS, Vulkan through MoltenVK) editing `sky130_fd_sc_hd__dfxtp_1` from the sky130A PDK. They were taken with the app's scripted capture option (`--run 'CMD; …' --capture FILE`), so they show the real program.

### Selection and inspector

`select area metal1` inside the box: the selection is outlined on the canvas and the inspector lists it, with actions that run `select net`, `what` and `delete`.

![Selection and inspector](docs/images/app/m2-selection.png)

### Light theme

![Light theme](docs/images/app/m2-light.png)

### Color window

`specialopen color 47`: Magic's color window as a docked panel, with the RGB/HSV bars and pumps, load and save.

![Color window](docs/images/app/m2-color.png)

### Key bindings

The Keys tab lists every macro table, the current tool's first; choosing a row puts the `macro` command in the command bar to edit it.

![Key bindings](docs/images/app/m2-keys.png)

### Hierarchy

`sky130_fd_sc_hd__macro_sparecell` with its subcells expanded.

![Expanded hierarchy](docs/images/app/m2-spare.png)

## Screenshots (design mockups)

The screens below are the reference designs for the forge design system (capability `hefesto-design-system`). They show the intended product; they are not captures of running software.

### Layout editor (desktop)
Layer palette, hierarchy, canvas with selection and minimap, inspector with nearby design rules, command bar and status bar.

![Layout editor](docs/images/ui/desktop-layout.png)

### Schematic capture and waveforms
xschem-compatible schematic with PDK symbols, a testbench code block, ngspice waveforms with a measurement check, and back-annotated operating points.

![Schematic and waveforms](docs/images/ui/schematic.png)

The Schematic tab as built in M8 (CI capture, macOS, round 10, run 46325962819): the symbol library, the testbench drawn at the fit with rotated texts, the netlist bar and the messages panel; the layout docks are hidden while the tab is shown. M9 adds operating points and the Waveforms tab (under [M9's screenshots](#screenshots-running-app-m9)).

![Schematic tab, M8 round 10 capture](docs/images/app/m8-schematic-tab.png)

### 3D inspection
The 3D tab (M10, macOS capture): `sky130_fd_sc_hd__dfxtp_1` built from the mask layers of the tech file's output style (Magic's `render` heights) and seen isometrically from above, on the app's dark theme, with flat shading in the layers' own colors (top faces lighter than sides) and a substrate slab under the stack; the stack is drawn in proportion with magic-compat on or off. The floating toolbar switches between mask and layout layers (in layout layers, wells, implants and other non-conducting layers are ghosted so the devices show through), steps the level and sets the cut box; the side panel has the layer stack (micron ranges, hide, solo, transparency), the Orthographic/Perspective and Isometric/Top/Front/Side views, net isolation (in mask-layer mode the nets selected in 2D are drawn over the mask geometry), span connected layers, a cross-section A-A' along the box, and Detach view, which moves the 3D view into its own window. Models export to glTF, GLB and STL (per layer or merged). Magic's own 3D commands and their text output are unchanged. The side panel's Overlay menu colours nets by their total capacitance from the `.ext` file (legend in fF, opacity), shows coupling capacitors above a threshold, and draws `extresist` resistance networks as edges labelled in ohms; entries without data are disabled and say which file is missing. The Current density entry is enabled once a simulation run of the cell has finished and shows the run's edge current densities from M9's overlay feed as given (legend in mA/µm with the run named); a run without a layout net-name map shows a notice. IR-drop and EM overlays follow with the reliability analyses.

![3D inspection](docs/images/ui/view3d-mask-dfxtp1-macos.png)

### DRC results browser
The approved M3 board: errors grouped by why-text with counts, `#k of n` stepping on the canvas, the error-area inspector, ignored rules and the style selector, and the DRC status chip. The measured value against the required value, nets, a suggested fix and the sign-off summary arrive in later milestones.

![DRC results browser](docs/images/ui/m3-drc-browser.png)

### AI agent proposal review
The agent works in a scratch copy and shows its steps, a visual diff, verification gates and alternatives. Nothing changes until you accept.

![Agent proposal review](docs/images/ui/agent-review.png)

### iPad
Full-screen canvas, a floating tool palette with 44 pt+ touch targets, a long-press action menu and a floating modifier button.

![iPad editor](docs/images/ui/ipad.png)

### Design system
Forge tokens: graphite UI chrome, one ember accent, Inter and JetBrains Mono. Layer colors always come from the PDK.

![Design system](docs/images/ui/main.png)

## Platforms and technology

| | Desktop (first) | iPad (after desktop 1.0) |
|---|---|---|
| OS | Linux (glibc 2.31+, x86_64, aarch64), macOS 14+ on Apple silicon | iPadOS 17+ |
| UI | C++20 on [Raven](https://github.com/oscar-soirey/Raven) | Swift and SwiftUI |
| Rendering | Vulkan (MoltenVK on macOS) | Metal |
| Core | Shared C++20 core, CMake, headless CLI | Same core |
| Scripting | Sandboxed embedded Tcl (`magic::` API) | Same, sandboxed |

## Roadmap

| Milestone | Theme | Release |
|---|---|---|
| M0 | Foundations, Raven go/no-go, golden capture from Magic (merged; go/no-go final: GO) | |
| M1 | Core model, tech and `.mag` files, PDK manager, 2D viewer (complete) | |
| M2 | Interactive editing and design system (complete) | |
| M3 | Design rule checking (complete) | |
| M4 | Scripting and PDK integration (complete; Desktop Alpha signed off 2026-12-05) | Desktop Alpha |
| M5 | Mask generation, GDS and CIF (complete) | |
| M6 | LEF/DEF and OASIS (complete) | |
| M7 | Extraction and netlisting (complete) | |
| M8 | Schematic capture (complete) | |
| M9 | LVS and simulation, including advanced analog (in progress; `lvs` compares SPICE netlist files, extracted layout cells and `.sch` schematics with netgen setup files, headless or in the desktop app, with a result browser and layout/schematic cross-probing; the `sim` command runs testbenches on netlists, layout cells and schematics, sweeps, corners and Monte Carlo) | Desktop Beta |
| M10 | 3D, plotting and routing, digital flow, EM/IR, collaboration (in progress: 3D phases 1 and 2 done and phase 3 overlays started; plotting and the maze router meet Magic's output and speed; digital flow rounds 1 to 3, block import and placement, configuration editor, external LibreLane runs, results, black-box LVS and macro export, the desktop run and results screens and the live LibreLane cases; EM/IR and collaboration not started) | |
| M11 | AI layout agent (in progress: the MCP server for external agents, round 3, exit met except the user's items: headless `hefesto-cli mcp` with the read, edit, DRC, extraction, LVS, simulation, routing, block and image tools, resource subscriptions, the desktop endpoint and `--attach`, the Agent menu, approval card, MCP Activity and scratch review in the main window; the in-app agent not started) | |
| M12 | Plowing (not started; Magic's channel and gate-array routers, `net2ir`, netlist window, IRSIM, Scheme and OpenAccess were removed from scope on 2026-12-03, see the roadmap) | |
| M13 | Tapeout readiness, plugins, operations (in progress, round 3 of each tapeout tool: sky130, IHP and gf180mcu seal rings with `sealring generate`, `wrap`, `find` and the Seal Ring dialog; `fillgen run|clear` fill generation and the `density` command and reports; the `signoff` command, headless mode and the desktop Sign-off panel; shuttle package writing with `shuttle export` and `hefesto-cli --shuttle` with the sign-off and seal-ring steps joined up; plugins rounds 1 and 2 of 4: the provisional 1.0 C ABI, the C++20 SDK, native plugin loading in `hefesto-cli`, plugin commands, importers and exporters with the `hello-c`, `hello-cpp`, `rect-csv-io` and `posted-mutation` samples, sandboxed Tcl script plugins, `post_command` and background tasks, the fault counter and crash breadcrumbs, the panel and overlay models (desktop hosts next round) and the `hefesto-plugin-test` harness; operations round 1 of 4: crash reports, consent, signed update manifests, `project new` and the wizard, unsigned packages) | Desktop 1.0 |
| M14 | iPad app | iPad 1.0 |

Details, gates and the de-risking schedule are in [`docs/roadmap.md`](docs/roadmap.md).

## How the specification works

- Specs are written with [OpenSpec](https://github.com/Fission-AI/OpenSpec), one folder per capability in [`openspec/specs/`](openspec/specs/). [`docs/specs-index.md`](docs/specs-index.md) is the map.
- Every requirement declares a compatibility class:
  - `exact`: output identical to Magic, netgen or ngspice
  - `behavioral`: same results, the interface may differ
  - `informative`: reference only
  - `native`: Hefesto-only

  Each requirement also traces to the Magic source or to a product decision. See [`docs/spec-conventions.md`](docs/spec-conventions.md).
- Decisions are recorded in [`docs/decisions/`](docs/decisions/):
  - product decisions P-1 to P-25
  - cross-cutting decisions X-1 to X-6
  - audit decisions
  - open questions per area, each with a `Resolution:` line
- [`tests/golden/`](tests/golden/) lists the compatibility cases to capture from the reference tools.
- [`docs/glossary.md`](docs/glossary.md) defines the shared terms.
- [`docs/reference/magic/`](docs/reference/magic/) is a non-normative overview of Magic 8.3.694.

Building, testing and contributing: [`docs/building.md`](docs/building.md) and [`docs/contributing/README.md`](docs/contributing/README.md).

Spec checks that CI runs on every push:

```sh
openspec validate --all --strict                          # specs are well-formed
python3 scripts/check_roadmap_coverage.py                 # every capability is in a milestone
python3 scripts/gen_specs_index.py && git diff --exit-code docs/specs-index.md
python3 scripts/check_milestone_readiness.py --through M1 # open questions resolved for M0 and M1
```

## License

Apache License 2.0. See [LICENSE](LICENSE). Third-party components and the clean-room rules for GPL-licensed reference tools (netgen, KLayout, xschem) are described in capability `hefesto-licensing`.
