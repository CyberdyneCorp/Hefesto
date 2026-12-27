# Design: M9 LVS, simulation and advanced analog simulation

> Drafted 2026-11-22 against origin/main 072f50c8. **Approved 2026-11-22.** The user approved every decision this design cites with the recommended option of `docs/decisions/m9-decision-table.md` (G0, task 1.1); the four verify rows are approved as conditional rules (D1). The spec deltas were synced into `openspec/specs/` at G0 (task 1.2, Open Question 1 (a)), so the change no longer carries a `specs/` folder.

## Context

See proposal.md for the motivation and the current state of the code. The conventions of M0–M8 still hold:
- SPDX headers.
- Catch2 tags `[cap:<capability>][req:<exact requirement heading>]`.
- Per-area diagnostic tables `AREA-TOPIC-NNN` in `docs/diagnostics/codes/<area>.md`.
- Cognitive complexity of at most 15 per function in the core and 8–12 in the shell view models. The readers (`lvs/read`, `sim/result/raw`) may go to 25–35. Irreducible functions are flagged.
- No UI, GPU, Raven or process headers in the core (`scripts/check_core_includes.py`).
- Golden expected outputs are captured only in CI.
- Golden cases run with the compatibility settings ON, and the OFF behaviours are unit-tested with one test per mode.

What is new in M9:

1. **Two reference tools, neither of them Magic.**
   - netgen is GPL. Its `Copying` file is GNU GPL version 1 text. The `lvs-*` specs and `LVS.md` were written from its source, as the schematic specs were written from xschem's.
   - ngspice is Modified BSD, with LGPL parts (KLU, numparam) and an MPL part (OSDI). Hefesto runs it rather than reimplementing it.
   - Both have a licence boundary that the code layout has to make visible (D2).
2. **A long-lived worker process.** No earlier milestone ran one. The platform layer can only run a process to completion (`platform::ProcessRunner`).
3. **The first milestone that consumes two other milestones' outputs.**
   - M7: extraction and netlisting, through the entry points of m7 design D18.
   - M8: schematic netlists and decks, through m8 design D13.
   
   Both are still being implemented. M9 therefore orders its rounds so that most LVS and simulation work needs neither of them (D1).

Magic's own code in this area matters only at the edges:
- **The `ext2spice lvs` preset (M7).** M9 takes it from M7 as it is.
- **The `getnode` hierarchical naming that probes use (Q-SIM-24).** M9 brings the naming function forward from M12 without the fixed buffers of `SimGetNodeName`: `strcpy`/`strcat` into `static nodename[256]` and `buff[256]` overflow on long paths or labels (`sim/SimExtract.c:734-767`). `SimTxtorLabel`'s `name[30]` (`:357-366`) cannot overflow: `@=%c%d,%d` with two 32-bit integers is at most 26 characters plus the terminator.
- **Magic's Tcl glue (`magic.tcl.in:94-151`).** It loads netgen and IRSIM into Magic's own interpreter. Hefesto deliberately does not do this (D2).

The netlist window and the IRSIM bridge (`rsim`, `startrsim`, `simcmd`) stay in M12, and UI-CLIENT-002 is not retired. The crashes and undefined behaviour visible in that Magic code are recorded for M12 and do not need M9 code:
- NULL `EditCellUse` dereferences in netmenu;
- the uninitialised `indx` in `NMWriteAll`;
- the dropped argument and buffer overflow in `simcmd`, and its `cleanName[-1]` read.

## Goals / Non-Goals

**Goals:**
- Every requirement of the 17 M9 capabilities (184).
- The M9 part of `schematic-simulation-integration` (m8 D13).
- The LVS goldens match netgen 1.5.327 under the canonical comparison of `lvs-reports` with `netgen-compat` ON.
- The SIM and SIMADV goldens match the patched reference ngspice within the tolerances of `simulation-engine-embedding` "Cross-platform result consistency".
- Simulation results are bit-identical between runs on one machine.
- `comp.out`, JSON and every non-numeric output are byte-identical across the three CI platforms.
- One branch point per `netgen-compat` entry, each tested in both modes.
- Every crash or undefined behaviour fixed in both modes.
- A licence boundary that is enforced by the build: no ngspice symbol in the editor, the CLI or the core, and no netgen anywhere in the product.
- The Desktop Beta flow on sky130, gf180mcu and IHP on Linux and macOS (Q-SIM-27).

**Non-Goals:** the items listed under "Non-goals" in proposal.md.

## Decisions

### D1. Rounds and gates

| Gate | Passes when | Unlocks |
|---|---|---|
| G0 decisions | The M9 decision table is approved and the approved answers are recorded as `Resolution:` lines and in `audit/DECISIONS.md`. The four **verify** rows (Q-SIM-8, Q-SIMADV-3, -4, -9) get conditional `Resolution:` lines that name the option for each outcome of their reference run ("verify: (a) if the D-22 run shows the later `.param` taking effect, otherwise (b)"); their `Verified` lines are added at G2-SIM. This change's spec deltas are applied to the living specs. `check_milestone_readiness.py --milestone M9` reports "ready". | every other task |
| G1 LVS clean room | CLEANROOM tasks 2.1–2.4 are done: roles recorded, paraphrase review of the eight `lvs-*` specs and `LVS.md`, `check_cleanroom.py` covering netgen. | LVS golden inputs (task 3.5) and every LVS implementation task |
| G2-LVS golden | The LVS cases are captured (roadmap principle 2), and the spec team has recorded the LVS texts that depend on captures. | the LVS implementation workstreams |
| G2-SIM golden | The SIM and SIMADV cases are captured. The reference runs of D-22, D-26 and D-27 have added the `Verified` lines of the four verify rows (task 3.3), and the spec team has recorded the simulation texts that depend on captures. | the simulation implementation workstreams |
| G3 M7 | M7 has exited, and `render_with_map` (Q-LVS-33) has landed. | LVSCMD layout source, SIMDECK layout source and parasitic modes, SIMPROBE layout probes |
| G4 M8 | M8 has exited, and `schem::NetlistResult::names` has landed. | SCHEMSIM, LVSCMD schematic source, SIMDECK schematic source |
| Exit | D25 | M9 done, Desktop Beta |

A verify row is approved at G0 as a rule ("option X if the run shows Y"), not as a guess. If a reference run shows an outcome that no branch of the approved rule covers, the result goes back to the user before G2-SIM passes.

Rounds. Workstreams edit only what D3 assigns them. The LVS and simulation streams are gated separately, so neither waits for the other's capture or clean room.

| Round | LVS stream | Simulation stream | Shared |
|---|---|---|---|
| R0 | — | — | the decisions (tasks section 1); needs nothing |
| R1 | CLEANROOM (G0); then LVS golden inputs and capture (after G1) | NGBUILD → GOLDEN capture image → reference runs → SIM/SIMADV inputs and capture (the G2-SIM critical path, below) | PDK data sets, GOLDEN comparators, SCAFFOLD, PLATFORM `WorkerHost` (G0) |
| R2 | LVSREAD, LVSSETUP, LVSALG (G1, G2-LVS) | SIMD and SIMENG; SIMDECK for raw and SPICE-file sources; SIMRES (G2-SIM) | — |
| R3 | LVSRED, LVSPROP, LVSHIER, LVSREP (LVS R2) | SIMCMD; SIMADV and SIMMEAS on raw and SPICE-file testbenches (simulation R2) | DESIGN boards |
| R4a | MAPS → LVSCMD (G3, G4) | MAPS → SIMDECK layout and schematic sources (G3, G4) | SECURITY |
| R4b | — | SIMPROBE (after SIMDECK 13.4); SCHEMSIM 16.1–16.2 (after SIMDECK 13.4) | SCHEMSIM 16.3 (after LVSCMD 12); SHELL (after LVSCMD 12.3 and SIMPROBE 14.2) |
| R5 | | | GOLDEN SCHEM-SIM/LVS and the Beta end-to-end cases, PERF (R4b) |
| R6 | | | INTEGRATION exit (R5) |

**R1 order.**
- Simulation, the G2-SIM critical path: NGBUILD 5.1 (pin and patch series) → GOLDEN 3.2 (capture image built from that series) → 3.3 (reference runs) and 3.6 (SIM and SIMADV inputs) → 3.7 (SIM and SIMADV capture) → 3.8.
- LVS: CLEANROOM 2.1–2.2 → GOLDEN 3.5 (LVS inputs, by the LVS implementation team) → 3.7 (LVS capture) → 3.8. 2.3–2.4 finish before G1 but do not hold up 3.5.
- SCAFFOLD 4.2 writes the area-contract headers except the PLATFORM-owned `platform/worker_host.hpp` and the SIMD-owned frame codec `sim/engine/frames.hpp`, which PLATFORM 5.3 and SIMD 5.4 write.

R1–R3 need neither M7 nor M8, because the LVS readers take SPICE files and the simulation engine takes decks. This is why design Open Question 2 recommends starting them as soon as G0 passes, without waiting for M7 or M8 to exit.

### D2. Licence boundary (Q-LVS-30, Q-SIM-20, -22, -26, D-28)

**netgen (GPL).**
- netgen is never linked, vendored, shipped or started by the product.
- Its only use is as the golden reference and the performance baseline. The capture and benchmark jobs run it as a subprocess in the pinned container (`tools/golden/goldenlib/refrunners.py`: `netgen -batch source <script>`).
- The `lvs-command` requirement "Execution model" (no fork or exec, no external netgen) stays as it is.
- The approved `hefesto-licensing` requirement "Two-team clean-room process for specs written from GPL source" already applies: it covers every Hefesto spec "written by reading GPL source", and the `lvs-*` specs were. Q-LVS-30 decides only how it is applied to netgen. A MODIFIED delta adds the eight `lvs-*` capabilities, `LVS.md` and the `(netgen ref: ...)` traces to the requirement's list:
  - **Spec team.** It owns the `lvs-*` specs, `LVS.md` and the texts that depend on captures. It may read netgen source and run netgen.
  - **Implementation team.** It writes `src/core/*/lvs/`, the tests and the golden inputs from the specs only. It never opens netgen's repository or the capture image's `/opt/src/netgen`, and it never follows `Evidence:` lines or `(netgen ref: ...)` traces.
  - **Roster rule.** A session that read netgen source is on the LVS spec team for the whole milestone. It does not work on LVSCMD or on SCHEMSIM 16.3 (schematic-driven LVS), which implement LVS behaviour.
  - **Allowed observation.** Running the netgen binary in the capture runner, and reading the public reference manual, are allowed for both teams.
  - **Paraphrase review.** The spec team reviews the eight specs and `LVS.md` for paraphrase before G1. The algorithm specs (`lvs-comparison-algorithm`, `lvs-device-reduction`) come first, because they describe internal procedures.
  - **`check_cleanroom.py`.** It gains netgen's GPL header, `netgen ref:` traces under `src/` and `tests/`, and the `provenance` rule for `tests/golden/LVS/`.
  - **Counsel.** Counsel review of the LVS process joins the counsel review the requirement already demands before Desktop 1.0 (the M13 item that exists for J-1).
- `THIRD_PARTY_NOTICES.md` does not list netgen, because nothing of it is distributed. `hefesto-licensing` gains the requirement "Process boundary for external engines", which says so explicitly.

**ngspice on desktop (Q-SIM-20 (a)).**
- NGBUILD builds the pinned ngspice (Q-SIM-7) with the Hefesto patch series as one shared library, `libngspice-hefesto`, with the feature table of `simulation-engine-embedding`:
  - KLU, OSDI and XSPICE on, with the code models registered statically;
  - `table`, FFTW3, CIDER, `d_cosim` and readline off.
- The engine adapter is its own plugin, `hefesto-ngspice-adapter`: a shared module built from `src/simd/adapter/`, the only code that includes `sharedspice.h`. It links `libngspice-hefesto` and exports only Hefesto's engine interface as a C ABI with no ngspice types. Both libraries are found through an install-relative runpath (`$ORIGIN` on Linux, `@loader_path` on macOS).
- `hefesto-simd` is a small executable: the IPC server and the heartbeat thread. It loads the adapter plugin at start-up and has no ngspice symbol itself.
- The in-process engine (Q-SIM-22 (a)) exists only in developer builds. The developer desktop host loads the same adapter plugin behind the same engine interface, so no adapter code is compiled into the editor. Release builds compile the in-process host out and never load the plugin into the editor.
- The editor, `hefesto-cli` and the core library never link ngspice or the adapter plugin. A CI step (`scripts/check_engine_boundary.py`) fails if `nm` finds an `ngSpice_` symbol in any binary other than `hefesto-ngspice-adapter` and `libngspice-hefesto`, if a release binary other than `hefesto-simd` references the adapter plugin, or if a file outside `src/simd/adapter/` includes `sharedspice.h`.
- **Replaceability.** The build manifest records the source, the patches and the configure line, so a user can rebuild `libngspice-hefesto`. On macOS a notarized, hardened-runtime `hefesto-simd` with library validation would refuse a library the user signed, so `hefesto-simd` (and only it) carries the `com.apple.security.cs.disable-library-validation` entitlement, and `docs/building.md` documents ad-hoc signing of a rebuilt library. The worker's sandbox (D9) bounds what that entitlement exposes.
- **Legal review.** D-28 recommends a legal review before the linking is settled. The desktop linking goes through that review before the Desktop Beta (task 20.1). The plan states the intended LGPL position (a replaceable shared library loaded by a separate process); the review confirms it or changes the link type (risk R5).
- **MPL-2.0.** The source archive of each release carries the source of every MPL-covered file that is built, the whole `src/osdi` tree as built and not only modified files, as MPL-2.0 section 3.2 requires for the executable form. The MPL-covered files are those of OSDI and cppduals (`src/include/cppduals`, MPL-2.0, the dual-number header that ngspice's HICUM model uses); both are in the manifest's licences and in the source archive.

**ngspice on iPadOS.**
- There is no process creation on iPadOS, so the engine must be in-process. Whether it is statically linked with a relink offer or loaded as an embedded signed framework is D-28's iPad part.
- Q-SIM-26 (a) records when each part of D-28 is settled. The desktop part (Q-SIM-20) is decided in R0 and reviewed before the Desktop Beta. The iPad part is decided before M14, as D-28 already requires, after the same legal review.
- M9 builds no iPad engine. The engine interface and the adapter are the same, so M14 adds only an `InProcessEngine` host and the iPadOS link type.

**Third-party notices.** INTEGRATION adds rows to `THIRD_PARTY_NOTICES.md`, and `check_third_party_notices.py` verifies them:
- under ngspice: KLU and the SuiteSparse parts it brings (AMD, COLAMD, BTF, SuiteSparse_config), each with the licence its files carry in the pinned tree; numparam; OSDI; sparse (which already has a row); the XSPICE code-model libraries compiled in;
- the compiled-in OSDI compact models (PSP103, the `cap_cmom*` modules; Q-SIM-2);
- OpenVAF, which is a build-time tool only and is not distributed.

### D3. Layout of the code, workstreams and ownership

There are two new core areas:
- `lvs`, with the diagnostic prefix `LVS-` and the code document `docs/diagnostics/codes/lvs.md`;
- `sim`, with the prefix `SIM-` and `docs/diagnostics/codes/sim.md`.

| Module | Path | Owner | Team |
|---|---|---|---|
| Netlist database, device classes | `lvs/net/` | LVSREAD | LVS impl |
| SPICE, CDL, Verilog, `.sim`, `.ext` readers | `lvs/read/` | LVSREAD | LVS impl |
| Setup-file commands in the sandbox | `lvs/setup/` | LVSSETUP | LVS impl |
| Graph, partition, refinement, symmetry, `verify` | `lvs/cmp/` | LVSALG | LVS impl |
| Series/parallel reduction, zero-valued removal | `lvs/reduce/` | LVSRED | LVS impl |
| Properties, tolerance, topology | `lvs/prop/` | LVSPROP | LVS impl |
| Compare queue, flattening, pin matching | `lvs/hier/` | LVSHIER | LVS impl |
| `comp.out`, list, JSON, classification | `lvs/report/` | LVSREP | LVS impl |
| `lvs`, `netgen` namespace, sources, result model, cross-probe | `lvs/cmd/` | LVSCMD | LVS impl |
| ngspice CMake wrapper, patches, manifest | `third_party/ngspice/` | NGBUILD | either |
| `hefesto-simd`, the `hefesto-ngspice-adapter` plugin, IPC server, heartbeat, worker sandbox profiles, frame codec | `src/simd/`, `sim/engine/frames.hpp` | SIMD | either |
| `WorkerHost` contract and hosts | `platform/worker_host.hpp`, `src/cli/`, desktop shell | PLATFORM | either |
| Area directories, `sources.cmake`, `codes.inc`, the stub headers of "Area contracts" except `platform/worker_host.hpp` and `sim/engine/frames.hpp`, `check_engine_boundary.py` | `lvs/`, `sim/` skeletons, `scripts/check_engine_boundary.py` | SCAFFOLD (R1 only; each header then passes to the owner named in this table) | either |
| Engine interface, worker client, job manager | `sim/engine/` | SIMENG | either |
| Circuit sources, testbench, stimuli, descriptors, sanitisation | `sim/deck/` | SIMDECK | either |
| Result storage, raw, CSV, waveform measurements | `sim/result/` | SIMRES | either |
| Net name map, probes, op annotation, 3D feed, node naming | `sim/probe/` | SIMPROBE | either |
| `sim` command | `sim/cmd/` | SIMCMD | either |
| Run sets, sweeps, DOE, corners, Monte Carlo, seeds | `sim/runset/` | SIMADV | either |
| Measurements, specs, statistics | `sim/meas/` | SIMMEAS | either |
| Schematic M9 part | `schem/sim/`, `schem/cmd/xschem_command.cpp` (the simulation subcommands) | SCHEMSIM | M8 impl team (xschem clean room) |
| `render_with_map`, `NameMap` | `netlist/spice/`, `schem/net/` | MAPS | the M7 and M8 owners, after their exits |
| PDK data sets, model descriptors | `scripts/fetch_pdk.py`, `pdk/` | PDK | either |
| Golden inputs, capture, comparators | `tests/golden/{LVS,SIM,SIMADV}/`, `tools/golden/` | GOLDEN | LVS impl for LVS inputs |
| Specs, `LVS.md`, capture-fixed texts | `openspec/specs/lvs-*`, `docs/decisions/` | SPEC | LVS spec |
| Process, checks | `docs/contributing/cleanroom.md`, `scripts/check_cleanroom.py` | CLEANROOM | LVS spec |
| Boards | `docs/design/mockups/{LVS-Browser,Waveforms}.dc.html` | DESIGN | either |
| Desktop screens | `src/shell/desktop/src/{lvs_*,waveform_*,runset_*}.cpp` | SHELL | either |
| Security review | review record | SECURITY | reviewer outside both LVS teams |
| Benches | `bench/{lvs,sim}/`, `perf.yml` | PERF | either |
| Shared files, codes, exit | `diag/`, CMake lists, `editor_state.hpp`, docs | INTEGRATION | either |

"Either" means a session that is on neither LVS team; the simulation specs were written from ngspice, which is not GPL. Each core subdirectory has its own `sources.cmake` and `codes.inc`. Shared-file needs go to INTEGRATION as open items.

### D4. Session state and shared interfaces

- `EditorState` gains `lvs::Session` and `sim::Session`.
  - `lvs::Session` holds the last result per document, the run in progress and the name maps of its two circuits.
  - `sim::Session` holds the testbenches, the jobs, the run sets, the result store index and the engine status.
- `NameMap` (Q-LVS-33 (a)) is one value type in `netlist/name_map.hpp`, shared by M7's `render_with_map` and M8's `NetlistResult::names`. It has two parts:
  - `nets`: netlist name → `{layout_name, hier_path, layout point | schematic wire}`;
  - `devices`: netlist name → `{use_path, location | schematic instance}`.
  
  It is ordered (a sorted vector) for deterministic iteration, with a second sorted index over `layout_name`. LVS and simulation both read it, and neither recomputes netlist names.
- **Two namings, one node.** The netlister chooses the netlist name (`ext2spice`'s choice, after `global` merges, case-collision renames and generated `<cell>_<x>_<y>#` names). Probes compute the `getnode`-style hierarchical name of the selected node (Q-SIM-24), which can differ: `@=` transistor-terminal names, a different preferred label, a different case. The two are reconciled by connectivity, never by comparing strings:
  - when SIMDECK builds the simulation net-name map, it fills `layout_name` by calling SIMPROBE's `node_name` at the entry's layout point, so both names describe the same node by construction;
  - a probe computes `node_name` of the selection and looks it up in the `layout_name` index;
  - if that fails (for example a node whose map entry was taken at a point the naming function names differently), the probe traces the selected node's connectivity in the extracted hierarchy and takes the map entry whose layout point lies in that node. Only when no entry's point lies in the node does the probe report the net as not netlisted.
- LVS and simulation read the layout through the M7 entry points only:
  - `ensure_extracted`, then `render_with_map` with the `lvs` preset, or with the simulation settings passed by value;
  - `extresist::run` for mode `rc`.
  
  They never call `extract all` (Q-LVS-32) and never change the user's `ext2spice` settings.
- The layout database is read-only while extraction for LVS or simulation is in progress (`lvs-command` "Execution model"). Edits are queued, as the M5 jobs do.

### D5. Compatibility settings

- **`netgen-compat`** (D-2, default ON) governs every `Resolution: compat` entry of `LVS.md`. There are four: Q-LVS-7 (relative tolerance), Q-LVS-9 (parallel signature), Q-LVS-20 (symmetry verdict in `comp.out`) and Q-LVS-24 (placeholder test). The bugs that netgen crashes on or behaves undefined for (Q-LVS-3, -5, -12, -16, -18, -22, -23, -25) are fixed in both modes. Each compat entry has one branch point, implemented as one function in its owning module, and the setting is passed explicitly. Warnings that apply in both modes are emitted outside the branch. Golden cases run with the setting ON. `comp.out` carries no marker of the setting, because `hefesto-magic-compat-mode` specifies none. Hefesto's structured result records the setting's value.
- **`magic-compat`** touches M9 only through the node naming that M9 brings forward (Q-SIM-24). That naming has no length limit in both modes, so there is no branch point.
- **`xschem-compat`** governs only SCHEMSIM's netlist-related paths, through M8's existing branch points.
- **Simulation** has no compat setting: its capabilities are `native`.

### D6. LVS netlist input (LVSREAD; `lvs-netlist-input`)

- One netlist database (`lvs::NetlistDb`) holds cells, devices, nets, pins and properties. Classes are interned. Hand-written lexers read SPICE and CDL, structural Verilog, `.sim` and legacy `.ext`. `readnet ext` is kept for scripts and follows Q-LVS-1, with no GUI entry.
- Readers take a `Source {name, bytes | path}`, so in-memory layout and schematic netlists go through the same code as files ("In-memory netlist sources", delta).
- Includes resolve through the platform file service (Q-LVS-14), with the limits of Q-LVS-36.
- Name folding uses the unsigned-byte table of Q-LVS-3. Numbers are parsed with `std::from_chars` in SI form.

### D7. Setup files (LVSSETUP; `lvs-setup-file`)

- Setup files are Tcl, evaluated in the X-3 sandbox (`script/tcl/sandbox.hpp`) inside a fresh interpreter per run. The interpreter has the `netgen::` command set and the setup commands, and a read-only root over the PDK store and the document folder.
- Evaluation honours run cancellation, and the sandbox's step budget prevents a hang.
- The three PDK setup files are resolved by their installed names (Q-LVS-31): `sky130A_setup.tcl`, `gf180mcuD_setup.tcl` and `ihp-sg13g2_setup.tcl`. Each must evaluate with no error, which is checked by NG-PDK-01..03.
- `property add` follows Q-LVS-6: the single-word rule is copied, and a tolerance that is not a number raises an error.

### D8. Comparison, reduction, properties and hierarchy (LVSALG, LVSRED, LVSPROP, LVSHIER)

- **Comparison** follows the specified iterative refinement over the bipartite device/net graph. It is single-threaded per pair (Q-LVS-34 (a)), and the comparison state holds no globals.
- **Pseudo-random labels and unique class identities** (Q-LVS-4, Q-LVS-29 fix) come from a seeded SplitMix64 generator whose seed is fixed per pair. When labels collide, a structural-signature check splits the class, so no result depends on a hash collision.
- **Arbitrary pairing** is deterministic ("Deterministic arbitrary pairing").
- **Cancellation** is checked between refinement rounds ("Long-running comparisons"). Long reductions also poll it every 65 536 devices.
- **Reduction** is O(n log n) per class: devices are sorted by a terminal-net key before they are combined. Pin order and names are preserved.
- **Properties** are binary64 values parsed with `from_chars`. Tolerance arithmetic follows the spec, and values are printed in netgen's format through `to_chars`. A failed property comparison follows Q-LVS-10: netgen's code is copied, and the structured result carries the detail `property-check-failed`.
- **Hierarchy** is traversed iteratively with an explicit stack, depth at most 256 (Q-LVS-36). Pre-match flattening follows Q-LVS-11: it must behave as netgen does, and the NG-HIER cases validate it. Any divergence becomes a new entry.

### D9. Simulation engine, worker and platform service (NGBUILD, SIMD, PLATFORM, SIMENG; Q-SIM-7, -11, -20, -21, -22, D-25)

**Build.**
- `third_party/ngspice/` holds the pin (Q-SIM-7) and the patch series. The ngspice-47 tag (`a80f6e3e`, checked 2026-11-22) has no `cmake/` directory and no top-level `CMakeLists.txt`; the CMake build exists only on master after 47. The pin is therefore ngspice-47 built by a Hefesto-written CMake wrapper, moving to the first release that ships the upstream CMake build once one exists. The `(ngspice ref: ...)` traces taken from `7aa47164` are re-checked against the pin by the SIM spec team (task 1.4). The patch series:
  - the static OSDI registry;
  - static code-model registration;
  - portable seeding (`simulation-monte-carlo` "Portable random numbers");
  - the deterministic initialisation hooks.
- It also holds a CMake wrapper with the spec's feature table, `-ffp-contract=off` on every platform (Q-SIM-10), OpenMP off (Q-SIM-12; it is measured on macOS before any change), and a generated manifest (`ngspice-manifest.json`: version `<release>-hefesto<n>`, patches, licences).
- IHP OSDI modules are compiled from the PDK's Verilog-A sources with a pinned OpenVAF at build time and registered statically (`simulation-engine-embedding` "OSDI compact models").

**Worker.**
- `hefesto-simd` runs one engine instance and serves one job at a time.
- **Reuse between jobs.** A healthy worker is reused for the next job, including the points of a run set. After a job's results are copied out, the adapter sends `remcirc` and `destroy all` (`simulation-engine-embedding` "Single engine instance per address space"). Before the next load it sends the PDK initialisation commands and `setseed <s>` again ("Deterministic engine initialisation"). The worker is replaced only after a fault. This is the single mechanism behind run-set determinism (D10, D14), and the 1-against-4-worker tests prove that no state leaks from one job to the next. Starting a process per point is not used: it would cost more than the 10 % overhead gate allows on a 1 000-point sweep (D21).
- **Heartbeat thread.** A dedicated thread in `hefesto-simd` writes the `beat` frame every 2 s. It does not touch the engine and is not blocked by it, so `ngSpice_Circ` loading a large deck (which runs on the calling thread and can take longer than 10 s) or a long analysis never trips the timeout. The beat proves that the process is alive and its frame writer works; a stuck analysis is handled by cancellation (2 s for `bg_halt`, then a fault).
- **Confinement.** The worker parses untrusted decks with ngspice's C parser, so it runs with less than the user's rights:
  - macOS: a sandbox profile applied at start (`sandbox_init` with a Hefesto profile, or the App Sandbox entitlement for the bundled worker) with no network, read-only access to the PDK store and the installed libraries, and write access only to the job directory;
  - Linux: `prctl(PR_SET_NO_NEW_PRIVS)`, a seccomp filter that denies network sockets and process creation, and a Landlock ruleset with the same file rules where the kernel supports it (otherwise the seccomp filter alone, recorded in the job log);
  - the core passes the job directory and the PDK store path in the `WorkerSpec`; the worker applies the confinement before it loads the adapter plugin.
- Its IPC protocol uses length-prefixed little-endian frames over stdin and stdout (Q-SIM-21 (a)). It starts with a handshake that carries the protocol and engine versions, then uses frames of these kinds:

| Frame | Direction | Meaning |
|---|---|---|
| `hello` | worker → core | engine version, protocol version |
| `load` | core → worker | deck lines |
| `cmd` | core → worker | `run`, `pause`, `resume`, `cancel`, `reset`, `quit` |
| `event` | worker → core | output line, progress, state |
| `vec` | worker → core | vector name, type, chunk of float64 values |
| `beat` | worker → core | heartbeat every 2 s |

Malformed frames, oversize frames (64 MiB; Q-SIM-25), unknown kinds and missed heartbeats (10 s) make the core terminate the worker. When that happens, the job fails with `simulation engine terminated`.

**Platform service.**
- `platform::WorkerHost` is a new contract in `hefesto-architecture` ("Long-lived worker processes", delta). `start(WorkerSpec) -> Outcome<std::unique_ptr<WorkerChannel>>`, and the channel offers `send`, an `on_frame` callback, `terminate` and an `on_exit` callback.
- The desktop shell and `hefesto-cli` implement it with `posix_spawn` and pipes. The core default reports it unsupported.
- `ProcessRunner` is unchanged.

**Fault policy (Q-SIM-11, D-25 (a)).**
- On desktop, every fault replaces the worker: a crash, a controlled exit, a timeout or a second error. No `ngSpice_Reset` is attempted.
- On iPadOS (M14) the engine is reset, as the spec says, and the reset is fuzz-tested in SIM-ENG-07.
- The job manager keeps the queue, and the next job starts in the new worker.

### D10. Threading

| Work | Thread | Rule |
|---|---|---|
| LVS run | one background worker (`hefesto-architecture` "Concurrency model") | pairs in queue order, single-threaded (Q-LVS-34) |
| Extraction for LVS or simulation | the M7 driver on the same background worker | the database is read-only meanwhile |
| Job manager | one core thread per session | owns the queue and the worker channels; never blocks the UI thread |
| Worker IO | one reader thread per worker channel | parses frames and posts copies to the job manager |
| ngspice | inside `hefesto-simd` (its own background thread) | callbacks copy data and write frames, never block (Q-SIM-15) |
| Run sets | pool of workers per Q-SIMADV-13 | results stored by point index |
| UI | UI thread | receives decimated streams and finished results by message |

- Results never depend on thread count. The LVS reports do not, and the stored simulation results do not either: each point has its own seed, and each point starts from the reuse sequence of D9 (`remcirc`, `destroy all`, the initialisation commands, `setseed`) in a reused worker. No `ngSpice_Reset` is used on desktop.
- The determinism tests run every run-set case with 1 worker and with 4 workers and compare the stored results bit for bit. With one worker, every point follows a different earlier history than with four, so the test catches state that leaks between jobs.

### D11. Deck preparation (SIMDECK; `simulation-netlist-preparation`)

**Circuit sources.**
- `layout <cell>`: D4's path, with parasitic modes `none`, `c` and `rc`. Mode `rc` calls `extresist::run` for cells whose `.res.ext` is missing or older than the `.ext` file.
- `schematic <file>`: `schem::build_deck` plus `NameMap`.
- `spice <file>`.
- `raw`: the deck is passed as written, after sanitisation.

**Model descriptors.**
- Model descriptors live in the PDK store, are bundled for the three PDKs and are verified against the pinned PDK sets (Q-SIM-8, D-26, D-27):
  - sky130 scans `libs.tech/combined`, and `ng_nomodcheck` is decided by a reference run;
  - gf180mcu follows the PDK's `ngbehavior=hs` unless a reference run shows a difference;
  - sg13g2 gets the OSDI set including `cap_cmomi` and `cap_cmomf`.
- Includes and `.lib` lines are rewritten against the PDK store (Q-SIM-13).

**sg13g2 mismatch flag.** D-23 (a): when a Monte Carlo mode includes mismatch, preparation adds `mm_ok=1` to the sg13g2 MOS instances of a layout DUT, inside the deck only. `ext2spice` output does not change ("sg13g2 mismatch flag on extracted devices", delta).

**Case collisions.** They are renamed `<name>__c<k>` (Q-SIM-6). The name map records each renamed name.

**`.control` sections.** They are stripped and blocked as specified (Q-SIM-9). The allowed subset on iPadOS is reviewed in M14.

**Limits.** Deck size and include depth are limited as in D18.

### D12. Analyses and results (SIMRES; `simulation-analyses-and-results`)

**Jobs.** A job follows the specified lifecycle. Progress combines the status strings with the streamed time point (Q-SIM-14).

**Vectors.**
- Vectors arrive from the worker in `vec` chunks and are stored in Hefesto-owned arrays. The final vectors are identical to what an in-process engine returns ("Chunked result transfer", delta).
- The memory budget is 512 MiB on iPadOS and 4 GiB on desktop (Q-SIM-16: kept as specified and revisited after the PERF profiles).

**Storage.** Results are stored per job under the project's `sim/` folder:
- raw files are always little-endian (Q-SIM-17);
- CSV export is supported;
- raw import is capped (D18).

**Waveform measurements.** They are computed in Hefesto with binary64 arithmetic.

### D13. Probing, operating point and 3D feed (SIMPROBE; `simulation-ui-and-crossprobe`)

**Layout node names.** Q-SIM-24 (a): SIMPROBE implements the `irsim-interface` requirement "Hierarchical node names", including preferred names and globals. Its tests are tagged to that requirement. The names have no length limit. The `getnode` command is not implemented.

**Probes.**
- A layout probe resolves a net through the name map's `layout_name` index, then by connectivity to the map's layout points (D4 "Two namings, one node"; `simulation-ui-and-crossprobe` "Probing a layout net", delta). A test probes a node whose netlist name and `getnode` name differ (a case-collision rename and an unlabelled node named by a transistor terminal).
- A schematic probe resolves a net through `NameMap` and `schem::vector_name`.
- Device-current probes use `@dev[i]` vectors when `savecurrents` is on.

**Operating point.** Annotation writes view-only overlays, never database labels. Magic's IRSIM path painted `RSIM=` labels into the root cell; Hefesto does not.

**3D feed.** It provides the voltage and resistor-edge current datasets of the requirement "Data feed to 3D overlays" as a read-only interface (`sim/probe/overlay_feed.hpp`), which M10 P3 consumes.

### D14. Run sets: sweeps, corners, Monte Carlo (SIMADV)

**Run sets.** A run set is a list of points over the dimensions sweep × corner × sample, generated in a fixed order:
- the corner is the outer loop;
- the sweep is lexicographic in declaration order;
- the sample comes last.

Each point is one job on the worker pool (Q-SIMADV-13 (a)), and results are stored by point index.

**Parameter overrides.** They follow D-22's reference run:
- if the last top-level `.param` wins in the pinned ngspice, overrides are appended after the last model line (Q-SIMADV-9 (b));
- otherwise only top-level text is changed, and definitions in included files are reported as "cannot sweep".

**Corners.**
- Corners come from the descriptor and the bundled tables. User corners and corner sets are supported.
- The corner matrix has pass and fail per spec, with "run all" and "re-run failed".

**Monte Carlo.**
- The modes are `process`, `mismatch` and `both`:
  - sky130 `both` per Q-SIMADV-3, verified by D-22;
  - gf180mcu explicit switches per Q-SIMADV-4;
  - no `both` mode for sg13g2, per Q-SIMADV-5.
- Process Monte Carlo at a non-typical corner is rejected unless the descriptor names a statistical counterpart (Q-SIMADV-8 (a)).
- Sample `k` uses seed `H(base_seed, k)` with the portable generator patch. Its result is identical whatever worker runs it and however many workers run ("Sample independence from worker assignment", delta).

**Waveform retention.** The modes `all`, `failing` and `measured` are available. `measured` is added by D-24, and it becomes the default above 100 points only after PERF has measured its storage cost (Q-SIMADV-11).

### D15. Measurements and statistics (SIMMEAS)

- Measurements, `.meas` import, expressions, specs, descriptive statistics, yield, Cpk, histograms, correlation and export, all as specified.
- All arithmetic is binary64, and summations use a fixed order (point index) with Neumaier compensation. The statistics are therefore identical across platforms and worker counts.
- Q-SIMADV-10 (a)+(b): the Hefesto value is authoritative. Debug builds also capture ngspice's `.meas` value and warn when the two differ by more than the tolerance (SIMADV-MEAS-04).

### D16. LVS reports, command and cross-probing (LVSREP, LVSCMD)

**Reports.**
- `comp.out` uses netgen's two-column layout.
- The structured list result and `comp.json` are written as specified, with Q-LVS-13's escaping and naming fixes and Q-LVS-19's values.
- The order of sections that netgen takes from hash order is deterministic, and the comparator treats those sections as sets (Q-LVS-2 fix).
- The extra `.` line is copied (Q-LVS-21).

**Layout references.** When circuit 1 is a layout, every net and device in the structured result carries the layout reference from the name map ("Layout object references in structured results", delta). Adding the references changes nothing in `comp.out`, the `-list` result or `comp.json`; those otherwise follow Q-LVS-2, -13 and -19.

**The `lvs` command.**
- The netgen form and `lvs -layout`.
- A `.sch` file on either side is netlisted in memory in LVS mode through `schem::netlist` (G4).
- Setup and inputs are resolved per Q-LVS-31.
- Results go to the result browser and cross-probing, and the command works headless.
- The `netgen` helper only names `lvs` in its diagnostic (D-34).

**Incremental layout side.** `ensure_extracted` treats a `.ext` file as stale when its timestamp differs from the cell's (Magic's check, `extTimestampMisMatch`, `extract/ExtMain.c:968-990`) and also when its `tech` or `style` header line differs from the current technology and extract style, which Magic does not check. The extra rule is raised as an open item against M7's `ensure_extracted` (D24) and covered by the `lvs-command` scenario "Extract style changed".

**Status chip.** The top-bar chip shows `LVS not run`, `LVS match`, `LVS mismatch (<n>)`, `LVS error`, `LVS cancelled` or `LVS stale`. It becomes `LVS stale` when the layout or the schematic changed after the run ("LVS status chip", delta).

### D17. Schematic simulation integration, M9 part (SCHEMSIM)

This work is taken over from m8 D13. Implementation sessions follow the M8 clean room: no xschem source, and the spec only.

| Requirement of `schematic-simulation-integration` | M9 work |
|---|---|
| Schematic circuit source | run the deck from `schem::build_deck` through SIMDECK's `schematic` source |
| Simulation launchers | `sim` calls run, and CORE-NOTIMPL is retired |
| Operating-point annotation | `@spice_get_*` values and `annotate_op` from the op result (SCHEM-SIM-02) |
| Embedded graphs | graph objects drawn from stored vectors |
| Waveform cross-probing | net ↔ trace through `vector_name` |
| Schematic to layout cross-probing | through the two `NameMap`s and an LVS match |
| Schematic-driven LVS command | `lvs` with a `.sch` side (D16) |
| Results interchange with xschem | raw read and write (`xschem raw ...`, `xschem simulate`) |

**Captures with results loaded.** M8 captured SCHEM-SIM-01's deck only, and SCHEM-SIM-02's texts "with no simulation loaded", because no data set then carried the PDK ngspice models (`tests/golden/SCHEM/CASES.md`, "As authored"; `deviations.toml` `[SCHEM-SIM-01]`, `[SCHEM-SIM-02]`). There is therefore nothing yet to pin the result-dependent outputs from. The M8 spec team (xschem clean room, spec side) re-captures them in R1, once the capture image has the patched ngspice and the `*-ngspice` data sets (task 3.9):
- SCHEM-SIM-01 and -02 again, now with xschem running the PDK models through ngspice, so that the raw vectors, the op values and the annotated texts are captured;
- new SCHEM-SIM cases for what `schematic-symbols-and-libraries` defers to "M9 (SCHEM-SIM-02)" but SCHEM-SIM-02 (sky130 `test_inv` only) does not exercise: the gf180mcu `*fet*.sym` gm/id texts; the `annotate_fet_params.sym` and `annotate_bip_params.sym` texts on the three PDKs; the `xschem raw <what>` queries and `xschem raw_clear` as `schematic-command` lists them (`value`, `values`, `index`, `points`, `datasets`, `loaded`, `rawfile`, `sim_type`, `vars`, `list`), plus `xschem raw_read`, and the sky130 `test_customplot.sch` text that combines `tabulate`, `to_eng` and `xschem raw`.

The exact outputs of `to_eng`, `tabulate` and the three `ngspice::` procedures are then pinned from those captures by the M8 spec team (`schematic-symbols-and-libraries`).

### D18. Resource caps

Each cap has its own diagnostic and ends the run as `error` (LVS) or `failed` (simulation). Every cap is a setting that can be lowered, never raised past twice the default. The caps apply in both compat modes. The values are proposed in Q-LVS-36 and Q-SIM-25.

| Cap | Default | Where |
|---|---|---|
| LVS include depth | 64 | `lvs/read` |
| LVS logical line | 16 MiB | `lvs/read` |
| LVS name length | 4 KiB | `lvs/read` |
| LVS hierarchy depth (iterative) | 256 | `lvs/hier` |
| LVS devices per run | 50 million | `lvs/net` |
| Setup evaluation | sandbox step budget, cancellable | `lvs/setup` |
| Prepared deck | 256 MiB | `sim/deck` |
| Deck include depth | 32 | `sim/deck` |
| IPC frame | 64 MiB (vectors chunked) | `sim/engine`, `src/simd` |
| Worker start-up / heartbeat / timeout | 10 s / 2 s / 10 s | `sim/engine` |
| Result memory per job | 4 GiB desktop, 512 MiB iPad (Q-SIM-16; desktop value kept until Q-SIM-25 decides it, approved 2026-11-27) | `sim/result` |
| Job log kept in memory | 64 MiB of text; later lines dropped and counted (Q-SIM-25 amendment, approved 2026-11-27) | `sim/engine` |
| Points per run set | 100 000 | `sim/runset` |
| Monte Carlo samples | 100 000 | `sim/runset` |
| Raw import | 4 GiB and within the result budget | `sim/result` |
| Workers | `max(1, min(4, physical_cores − 1, ⌊B_total / B_job⌋))`; a user setting can only lower it | `sim/runset` (Q-SIMADV-13; `simulation-engine-embedding` "Multiple simulations and corner parallelism", delta) |

### D19. Golden-case plan (PDK, GOLDEN)

**Data sets.** `fetch_pdk.py` gains these sets, each with tree digests and cache keys like the M5 and M8 sets:
- `gf180mcu-netgen` and `ihp-netgen` (the setup files);
- `sky130-ngspice` (`libs.tech/combined` and `libs.tech/ngspice`; Q-SIMADV-2);
- `gf180mcu-ngspice`;
- `ihp-ngspice` (`libs.tech/ngspice`, plus the Verilog-A sources for OSDI).

**Capture image.** Under Q-SIM-23 (a):
- ngspice is built from the engine's pin with the Hefesto patch series and the spec's feature table, as both the executable and `--with-ngshared`;
- a pinned OpenVAF compiles the IHP OSDI modules;
- netgen stays at 1.5.327 @ `93dcda14`;
- `pins.toml` and its test are updated.

**Inputs.** Golden inputs are authored by Hefesto (LVS inputs by the LVS implementation team), or they are PDK files. Every `case.toml` carries `provenance`.

**Comparators** (new, Hefesto-written):

| Comparator | Compares |
|---|---|
| `tools/golden/compare/lvs_canonical.py` | `comp.out` (the hash-order sections of Q-LVS-2 as sets; everything else exact) and `comp.json` (parsed, the same set rule) |
| `tools/golden/compare/raw_tolerance.py` | raw files, ignoring `Date:` and `Command:` (Q-SIM-17), values within the cross-platform tolerances (Q-SIM-10) |
| `tools/golden/compare/meas_table.py` | measurement and statistics tables with per-column tolerances |

**Cases.**

| Area | Cases | Reference | Notes |
|---|---|---|---|
| LVS | 77 (ALG 7, CMD 1, HIER 9, NAME 3, PDK 3, PIN 6, PROP 11, READ 13, RED 6, REP 5, SET 13) | netgen | NG-PDK cases use the three setup files |
| SIM | 53 inventoried; 48 whole cases plus the desktop legs of SIM-ENG-01 and -13 in M9 | patched ngspice, Magic for the DUT netlists | SIM-XP compares the three platforms; iPadOS cases below |
| SIMADV | 40 in M9 (CO 8, MC 13, MEAS 9, SW 10); 38 whole cases plus the desktop legs of MC-04 | patched ngspice | SIMADV-OPT (5) is M11; iPadOS cases below |
| SCHEM | SCHEM-SIM-01, -02 re-captured with results loaded; new SCHEM-SIM cases for the gf180mcu `*fet*` texts, the `annotate_fet_params`/`annotate_bip_params` texts on three PDKs and the `xschem raw` queries (D17); SCHEM-LVS-01 under Q-SCHEM-39 (a) | xschem, ngspice, netgen | re-captured by the M8 spec team (task 3.9) |
| Beta | BETA-E2E-SKY130, -GF180, -IHP | Hefesto run (end-to-end), checked against the step goldens | Q-SIM-27 |

**Beta flow inputs (Q-SIM-27).** One flow per PDK, the same steps on each, so that every step of the roadmap's "schematic → simulation → layout → DRC → GDS → extraction → LVS → post-layout simulation" runs in Hefesto:

| | sky130 | gf180mcu | IHP sg13g2 |
|---|---|---|---|
| Schematic | `beta_inv.sch`, drawn in Hefesto by the flow's script (`tests/e2e/beta/sky130/`), one `nfet_01v8` and one `pfet_01v8_hvt` with the sizes of `sky130_fd_sc_hd__inv_1` | `beta_inv.sch`, drawn the same way, with the devices and sizes of `gf180mcu_fd_sc_mcu7t5v0__inv_1` | `beta_inv.sch`, drawn the same way, with the devices and sizes of `sg13g2_inv_1`; the PDK's own `sg13g2_inv_1.sch` is used only as a cross-check netlist |
| Layout | cell `beta_inv`, drawn in Hefesto by the script (`tests/e2e/beta/sky130/`): the two transistors with the devices and sizes of `sky130_fd_sc_hd__inv_1`, their diffusion, poly, contacts and metal1, and metal1 pin shapes and labels `A`, `Y`, power and ground; no instance of the PDK inverter cell (Q-SIM-27 amendment, approved 2026-11-25) | as sky130, with the devices and sizes of `gf180mcu_fd_sc_mcu7t5v0__inv_1` | as sky130, with the devices and sizes of `sg13g2_inv_1` |
| DRC | Hefesto's DRC with the PDK's Magic tech file (M3); zero errors | the same | the same |
| Authors | GOLDEN, from the specs (no xschem or netgen source); the user redraws both by hand for the sign-off | the same | the same |

- **Shared testbench** `beta_tb.sch` (one per PDK, same topology): an ideal supply at the PDK's nominal core voltage, a pulse input with 20 ps rise and fall, and a fixed load of four copies of the same inverter (FO4). It measures `tpd` as the mean of the 50 %–50 % rise and fall delays from the input to the DUT output.
- **The 30 % band** compares `tpd` of the schematic run with `tpd` of the `rc` post-layout run of `beta_inv` in the same testbench. Both runs drive the same FO4 load, so the band measures the cell's own parasitics, not an unloaded output.
- KLayout sign-off DRC (P-18) is not part of the Beta flow; it belongs to tape-out.

**iPadOS cases.** M9 builds no iPad engine, so these cases (or their iPad legs) get `deferred = "M14"` in `tests/golden/deviations.toml` when they are authored (task 3.6), each with the reason "needs the iPadOS in-process engine (M14)":
- SIM: SIM-ENG-01 (iPad leg), SIM-ENG-07 (reset fuzz; D9 resets only on iPadOS), SIM-ENG-09, SIM-ENG-10, SIM-ENG-12, SIM-ENG-13 (iPad leg), SIM-RES-07;
- SIMADV: SIMADV-SW-07, SIMADV-MC-04 (iPad leg), SIMADV-MC-13.

Two desktop cases are re-authored to match D9:
- SIM-ENG-06 expects the next DIV job to succeed in a replaced worker (a different process id), not after a reset (D-25);
- SIM-ENG-04 submits A and B to a pool of one worker, whose single engine instance gives the same `queued` timeline; the in-process variant is covered on iPadOS in M14.

**Reference runs before G2-SIM** (verification decisions, X-6):
- D-22: `.param` precedence, with one deck per PDK;
- D-26: sky130 `ng_nomodcheck`;
- D-27: gf180mcu `hs` against `hsa`.

Their results are recorded in `SIMADV.md` and `SIM.md` as `Verified` lines under the conditional `Resolution:` lines approved at G0 (D1).

**Capture runs.** Capture is split into three runs (LVS, SIM, SIMADV) of `golden-capture.yml`, each verified by a second run on a fresh image build.

### D20. Fuzz targets and determinism

**Fuzz targets.** Corpora are seeded from Hefesto-authored inputs only.
- `fuzz_lvs_spice` (SPICE and CDL), `fuzz_lvs_verilog`, `fuzz_lvs_setup` (the setup commands through the sandbox);
- `fuzz_sim_raw` (raw import);
- `fuzz_sim_frames` (IPC frames as the core parses them, i.e. a hostile worker);
- `fuzz_sim_meas` (measurement expressions).

They join the nightly fuzz workflow.

**Determinism.**
- Numbers are parsed and printed with `from_chars` and `to_chars`.
- Iteration uses ordered containers only.
- The LVS generator is seeded per pair.
- The statistics use fixed-order compensated sums.
- ngspice is built with `-ffp-contract=off`.

A cross-platform digest test runs the LVS goldens and a set of decks on the three CI legs: LVS digests must be equal, and simulation results must be equal within tolerance.

### D21. Performance (PERF; Q-LVS-35, Q-SIM-28)

- **`lvs-bench`.** Callgrind instruction counts on the x86_64 runner for three workloads: the `sky130_fd_sc_hd` library cell by cell, a 50k-device flat block and a hierarchical 1M-device block. Each must be at most netgen's count, and after that at most the baseline + 2 %. Wall time is reported only.
  - **Isolating the comparison** uses the method of the DRC, GDS and extraction gates: the count of a script that reads both netlists, evaluates the setup file and compares, minus the count of the same script without the comparison command. This holds for Hefesto and for netgen, so no `--toggle-collect` on netgen's internal function names is used, and PERF needs no knowledge of netgen's source.
  - **Time budget.** Before the gate is enabled, PERF measures the 1M-device netgen run under callgrind (roughly 20–50 × native time) and checks that the three workloads fit `perf.yml`'s job limit. If they do not, the 1M-device workload runs in the nightly benchmark job instead of on every pull request.
- **`sim-bench`.** Hefesto's overhead (the whole job time minus ngspice's analysis time) must be at most 10 % on the inverter `tran` deck, a 1 000-device `rc` deck and a 1 000-point sweep. The 1 000-point sweep includes the reuse sequence of D9 between points.
  - **Analysis time** is taken from ngspice's own `rusage` command (its total analysis time), which the adapter sends after each analysis and reports in the job's events. The worker's process `rusage` is not used, because it includes the adapter and IPC time that the gate measures.
  - **Monte Carlo scaling.** A 1 000-sample run must be at least 0.6 × `w` times faster with `w` workers than with one, for `w` up to `min(4, physical_cores − 1)` of the runner. The GitHub-hosted runners have 4 vCPUs (Linux) and 3 (macOS arm64), so they check `w` up to 3 and 2; the `w = 4` point is checked on the M3 Pro bench machine and on a larger runner named in `perf.yml` when one is available.
- **Waveform viewer.** The rendering requirement of `simulation-ui-and-crossprobe`, measured on the M3 Pro and the Linux runner.
- Baselines are recorded in `bench/lvs/` and `bench/sim/`. `hefesto-performance` gains the requirement "LVS and simulation throughput" (delta).

### D22. Security review (SECURITY; `docs/contributing/security.md`)

A reviewer outside both LVS teams checks five areas:
- **Setup files.** Tcl in the sandbox against `hefesto-security` "Script sandbox enforcement", using hostile setup files that try `exec`, `socket`, `open` outside the roots, `load`, `interp` and infinite loops.
- **Deck sanitisation.** `.control`, `shell`, `system`, includes outside the granted folders, and `.lib` path tricks.
- **The core's frame parser.** It is fed by `fuzz_sim_frames` and must handle a worker that sends malformed, oversize or slow frames.
- **Raw import.**
- **Worker confinement (D9).** A test deck that tries to open a network socket, write outside the job directory, write into the PDK store and spawn a process is run in the worker on macOS and Linux; each attempt must be denied by the OS. The review also checks that only `hefesto-simd` carries the library-validation entitlement (D2).

Each denial gives the sandbox diagnostic or the deck diagnostic. The sign-off is recorded in the M9 exit table, and M9 cannot exit without it.

### D23. Desktop (DESIGN, SHELL; design Open Question 3)

**Boards.** DESIGN draws two boards in the design system before SHELL starts:
- `LVS-Browser.dc.html`: pair list, mismatch groups, pin table, property errors, cross-probe actions;
- `Waveforms.dc.html`: viewer, cursors and readouts, trace list, run-set table, corner matrix, Monte Carlo histogram, spec and yield panel.

`docs/design/m9-ui-conformance.md` records the conformance checks.

**Shell changes.**
- The "LVS not run" chip becomes the status chip.
- The Simulate button opens the testbench panel. It is disabled with the tooltip `simulation engine unavailable: <reason>` when no worker can start.
- The Waveforms tab is enabled.
- Cross-probe highlights reuse the M2 highlight layer.
- Progress and cancel reuse the M5 panel.
- The stale "Waveforms ... M8" labels are corrected (`main_window.cpp:264-265`, `view_models.cpp:411`).

### D24. Changes to M1–M8 code

All of these go through INTEGRATION.
- **`netlist/spice/`:** `render_with_map` and `netlist/name_map.hpp` (MAPS, after M7 exit; additive; `render` unchanged).
- **`schem/net/`:** `NetlistResult::names` (MAPS, after M8 exit).
- **`schem/sim/`, `schem/cmd/`:** SCHEMSIM (D17).
- **`diag/`:** the `lvs` and `sim` areas and `CORE-NOTIMPL-009`. The code is retired at M9 exit and never reused.
- **`editor/editor_state.hpp`:** the two sessions.
- **`pdk/`:** the descriptor store.
- **`platform/`:** `worker_host.hpp`.
- **The desktop shell and `src/cli/`:** the `WorkerHost` hosts.
- **`src/core/src/script/pdk/commands.cpp:55-60`:** the stale UI-CLIENT-002 comment is corrected.
- **`docs/design/m1-ui-conformance.md`:** the LVS and Simulate rows.

### D25. Items deferred to M9 and the exit list

Taken over:
- **From M8 (m8 D13):** the six requirements and two partial requirements of `schematic-simulation-integration`; SCHEM-SIM-01/02 and, under Q-SCHEM-39 (a), SCHEM-LVS-01; `xschem simulate` and `xschem raw`; the exact outputs of `to_eng`, `tabulate` and `ngspice::`; the Waveforms tab.
- **From M7 (m7 D18):** the entry points, plus any change to them as an open item. Two changes are planned now: Q-LVS-33 (`render_with_map`) and the stale-header rule of `ensure_extracted` (D16, Q-LVS-32).
- **From M1:** the LVS chip and the Simulate button.
- **From the audit:** D-22 to D-28.

Exit criteria:
- The LVS, SIM and SIMADV (M9 part) goldens pass under D19's comparators, except the iPadOS cases and legs that D19 defers to M14. SCHEM-SIM-01/02, the new SCHEM-SIM cases of D17 and SCHEM-LVS-01 pass.
- `check_requirement_coverage.py` covers every requirement of the 17 capabilities after the task 1.2 sync and the M9 part of `schematic-simulation-integration`; the iPadOS-only requirements of `simulation-engine-embedding` are listed as deferred to M14.
- Unit, property and fuzz tests are green. LVS and non-numeric output are byte-identical on the three platforms, and simulation results agree within tolerance (D20).
- Each `netgen-compat` branch point is tested in both modes.
- `check_engine_boundary.py`, `check_cleanroom.py` and `check_third_party_notices.py` pass, and the legal review of the desktop ngspice linking (D2) is recorded.
- The security sign-off of D22 is recorded.
- The PERF gates of D21 are met.
- The Desktop Beta end-to-end cases pass on Linux x86_64 and macOS arm64, and the user signs off the Beta checklist (Q-SIM-27).
- `openspec validate --all --strict` passes.

## Area contracts

### LVSREAD: `hefesto/lvs/net/`, `hefesto/lvs/read/`
`read_netlist(const Source&, Format, const ReadOptions&) -> diag::Outcome<CellId>` into a `NetlistDb&`. `ReadOptions` carries `netgen_compat`, the limits and the file service. `detect_format(const Source&) -> Format`.

### LVSSETUP: `hefesto/lvs/setup/`
`evaluate_setup(const Source&, SetupContext&) -> diag::Outcome<SetupState>`. `SetupContext` holds the two circuits, the sandbox factory and the cancel token. `SetupState` holds the permutes, properties, equates, ignores, models, globals and flatten lists.

### LVSALG, LVSRED, LVSPROP: `hefesto/lvs/cmp/`, `hefesto/lvs/reduce/`, `hefesto/lvs/prop/`
- `reduce(Cell&, const SetupState&) -> ReductionSummary`.
- `compare_pair(const Cell&, const Cell&, const SetupState&, CompareOptions) -> PairResult`. `CompareOptions` holds the seed, `netgen_compat` and the cancel token.
- `check_properties(const Matching&, const SetupState&) -> PropertyResult`.

### LVSHIER: `hefesto/lvs/hier/`
`run_lvs(Circuit, Circuit, const SetupState&, const RunOptions&, ProgressSink&) -> LvsResult`. The result holds the queue, the per-pair results and the final classification.

### LVSREP: `hefesto/lvs/report/`
`write_comp_out(const LvsResult&) -> std::string`, `write_json(const LvsResult&) -> std::string` and `to_list(const LvsResult&) -> script::Value`.

### LVSCMD: `hefesto/lvs/cmd/`
`register_lvs_commands(cmd::CommandRegistry&)` and `layout_circuit(EditorState&, CellId, Settings) -> diag::Outcome<Circuit>`. `layout_circuit` produces text plus `NameMap`. `cross_probe(const LvsResult&, ObjectRef) -> std::vector<LayoutRef>`.

### SIMENG: `hefesto/sim/engine/`
`class Engine` is the specified interface: `load`, `run`, `pause`, `resume`, `cancel`, `vectors` and callbacks. `WorkerEngine` implements it over `platform::WorkerHost`. `JobManager` is `submit(Deck, JobOptions) -> JobId`, with states, events and the queue.

### SIMD: `src/simd/`
- `adapter/ngspice_adapter.{hpp,cpp}` is the only file that includes `sharedspice.h`. It builds the `hefesto-ngspice-adapter` plugin, whose exported C ABI (`hefesto_engine_v1`) mirrors `sim::Engine` with no ngspice types.
- `ipc/frames.{hpp,cpp}` defines the frames. It is shared with `sim/engine` as a header-only codec in `hefesto/sim/engine/frames.hpp`, which SIMD owns (SCAFFOLD does not write it).
- `sandbox/` holds the macOS profile and the Linux seccomp and Landlock set-up (D9).

### PLATFORM: `hefesto/platform/worker_host.hpp`
`WorkerSpec {program, args, env, job_dir, readonly_roots}`, `WorkerHost::supported()`, `WorkerHost::start(const WorkerSpec&) -> diag::Outcome<std::unique_ptr<WorkerChannel>>` and `WorkerChannel::{send, on_frame, on_exit, terminate}`.

### SIMDECK: `hefesto/sim/deck/`
`prepare(const Testbench&, const DeckContext&) -> diag::Outcome<PreparedDeck>`, where `PreparedDeck` holds the lines, the `NameMap`, the descriptor and the diagnostics. `ModelDescriptor::load(pdk)`.

### SIMRES, SIMPROBE: `hefesto/sim/result/`, `hefesto/sim/probe/`
- `ResultStore` with `write_raw`, `read_raw`, `export_csv` and `measure_waveform`.
- `node_name(const LayoutSelection&) -> std::string`, which implements irsim-interface "Hierarchical node names".
- `resolve_probe(const NameMap&, const LayoutSelection&) -> std::optional<NetEntry>`: the `layout_name` index, then connectivity to the map's points (D4).
- `probe(const Job&, const ProbeTarget&) -> diag::Outcome<TraceId>`.
- `OverlayFeed`.

### SIMADV, SIMMEAS: `hefesto/sim/runset/`, `hefesto/sim/meas/`
- `RunSet::generate(const RunSetSpec&) -> std::vector<Point>` and `execute(RunSet&, JobManager&)`.
- `sample_seed(base, k)`.
- `evaluate_measurements(const ResultStore&, const MeasSet&) -> MeasTable` and `statistics(const MeasTable&, const Specs&) -> StatsReport`.

### MAPS: `hefesto/netlist/name_map.hpp`
`NameMap {nets, devices}` (sorted), with `NetEntry {netlist_name, layout_name, hier_path, point | wire}` and a `layout_name` index. `netlist::spice::render_with_map(..., Settings) -> diag::Outcome<RenderedNetlist {text, names}>`. `schem::NetlistResult::names`.

### As landed (SCAFFOLD, tasks 4.1–4.3)

The scaffold (branch `m9-round0-scaffold`) landed the two areas, the headers and the stubs below. The headers are the contract; this subsection records where they are, who fills them in, and where they differ from the contracts above. Include paths are under `src/core/include/hefesto/`, sources under `src/core/src/`. The areas use one namespace each, `hefesto::lvs` and `hefesto::sim`. `platform/worker_host.hpp` (PLATFORM, task 5.3) and `sim/engine/frames.hpp` (SIMD, task 5.4) are not written.

| Path | Contents | Owner (fills in) |
|---|---|---|
| `lvs/{sources.cmake,codes.cpp}`, `sim/{sources.cmake,codes.cpp}` | area sources; the code tables assembled from `<area>/<sub>/codes.inc` (topics `LVS-NET`, `-READ`, `-SETUP`, `-CMP`, `-REDUCE`, `-PROP`, `-HIER`, `-REPORT`, `-CMD`; `SIM-ENGINE`, `-DECK`, `-RESULT`, `-PROBE`, `-CMD`, `-RUNSET`, `-MEAS`); no code yet | SCAFFOLD |
| `<area>/<sub>/{sources.cmake,codes.inc}` | one source list and code fragment per D3 subdirectory | the D3 owner |
| `lvs/not_implemented.hpp`, `sim/not_implemented.hpp` | `not_implemented(what) -> diag::Diagnostic` (`CORE-NOTIMPL-009`, constant `diag::codes::kM9NotImplemented`) | SCAFFOLD (removed at M9 exit) |
| `lvs/cancel.hpp` | `CancelToken {flag}::requested()`, shared by every LVS stage | SCAFFOLD |
| `lvs/read/source.hpp` | `Format {spice, cdl, verilog, sim, ext}`, `Source {name, bytes}` (`bytes` set: in memory) | LVSREAD |
| `lvs/net/netlist_db.hpp` | `CellId`, `kMaxDevicesPerRun` (50 million), `Cell {name}`, `NetlistDb {cells}` | LVSREAD |
| `lvs/net/circuit.hpp` | `Circuit {source, format, cell, names, db, top}`; `names` is a `shared_ptr<const netlist::NameMap>`, forward-declared until MAPS writes `netlist/name_map.hpp` | LVSREAD |
| `lvs/read/reader.hpp` | `ReadLimits {include_depth 64, logical_line 16 MiB, name_length 4 KiB}`, `ReadOptions {netgen_compat, limits, files}`, `read_netlist(NetlistDb&, const Source&, Format, const ReadOptions&) -> Outcome<CellId>`, `detect_format(const Source&) -> Outcome<Format>` | LVSREAD |
| `lvs/setup/setup.hpp` | `SetupState` (the words of each recorded `permute`, `property`, `equate`, `ignore`, `model`, `global`, `flatten` command), `SetupContext {first, second, sandbox, cancel}` (`sandbox` is a `script::SandboxPolicy`), `evaluate_setup` | LVSSETUP |
| `lvs/reduce/reduce.hpp` | `ReductionSummary {parallel_merged, series_merged, zero_valued_removed, diagnostics}`, `reduce(Cell&, const SetupState&)` | LVSRED |
| `lvs/cmp/compare.hpp` | `CompareOptions {seed, netgen_compat, cancel}`, `PairStatus` (the seven statuses of lvs-reports "Result classification"), `Matching {devices, nets}`, `PairResult {cell1, cell2, status, matching, cancelled, diagnostics}`, `compare_pair` | LVSALG |
| `lvs/prop/properties.hpp` | `PropertyError {device1, device2, property, detail}`, `PropertyResult {errors, diagnostics}`, `check_properties(const Matching&, const SetupState&)` | LVSPROP |
| `lvs/hier/run.hpp` | `RunOptions {netgen_compat, seed, hierarchy_depth 256, cancel}`, `ProgressSink::pair_started`, `LvsResult {queue, pairs, property_errors, failed_subcells, top_pin_mismatch, clean, cancelled, netgen_compat, diagnostics}`, `run_lvs(Circuit, Circuit, const SetupState&, const RunOptions&, ProgressSink&)` | LVSHIER |
| `lvs/report/report.hpp` | `write_comp_out`, `write_json -> Outcome<std::string>`, `to_list -> Outcome<cmd::Value>` | LVSREP |
| `lvs/cmd/commands.hpp` | `ObjectRef {kind, pair, circuit, name}`, `LayoutRef {use_path, point}`, `register_lvs_commands(cmd::CommandRegistry&) -> bool`, `layout_circuit(EditorState&, std::string_view cell, const netlist::spice::SpiceSettings&) -> Outcome<Circuit>`, `cross_probe(const LvsResult&, const ObjectRef&) -> Outcome<std::vector<LayoutRef>>` | LVSCMD |
| `lvs/session.hpp` | `Session {last_results, running, cancel, names1, names2}`; `EditorState::lvs` | SCAFFOLD (members: LVSCMD) |
| `sim/engine/engine.hpp` | `EngineState`, `Vector {name, type, complex, real, imag}`, `EngineCallbacks {on_output, on_progress, on_state}`, `Engine` (`set_callbacks`, `load`, `run`, `pause`, `resume`, `cancel`, `vectors`), `WorkerEngineOptions {program "hefesto-simd", job_dir, readonly_roots}`, `make_worker_engine(platform::WorkerHost*, const WorkerEngineOptions&) -> Outcome<std::unique_ptr<Engine>>` | SIMENG |
| `sim/engine/job.hpp` | `JobId` (the string id of "Job lifecycle"), `JobState` (queued, preparing, loading, running, paused, completed, failed, cancelled), `Job {id, state, dut, names}` | SIMENG |
| `sim/engine/job_manager.hpp` | `JobOptions {testbench, corner, run_set_point}`, `JobManager::submit(PreparedDeck, JobOptions) -> Outcome<JobId>` | SIMENG |
| `sim/engine/pool.hpp` | `PoolInputs {physical_cores, physical_memory, job_budget, user_limit}`, `worker_pool_size(const PoolInputs&) -> Outcome<std::uint32_t>`: the Q-SIMADV-13 formula, documented and stubbed (task 5.5 implements it) | SIMENG |
| `sim/deck/deck.hpp` | `kMaxPreparedDeckBytes` (256 MiB), `kMaxDeckIncludeDepth` (32), `ParasiticMode`, `CircuitSource {kind, name, parasitics}`, `Testbench {name, dut, pdk, corner, lines}`, `ModelDescriptor {pdk, init_commands, model_libraries, corners}::load(pdk)`, `DeckContext {files, pdk_store, editor}`, `PreparedDeck {lines, names, descriptor, diagnostics}`, `prepare` | SIMDECK |
| `sim/result/result_store.hpp` | `kDesktopResultBudget` (4 GiB), `Plot {name, vectors}`, `WaveformMeasure {function, vector, arguments, part}`, `ResultStore {files, root}` with `write_raw`, `read_raw`, `export_csv`, `measure_waveform` | SIMRES |
| `sim/probe/net_name_map.hpp`, `src/sim/probe/net_name_map.cpp` | `LayoutPoint {use_path, point}`, `NetNameEntry {layout_name, spice_name, sim_name, point, rnode}`, `NetNameMap` (built once from its entries, sorted by `spice_name`, with a sorted `layout_name` index; `find_layout_name`, `find_spice_name`). Data structure implemented, not stubbed (Q-SIM-24); the naming and the fallback are task 14.2's | SIMPROBE (SIMDECK builds it) |
| `sim/probe/probe.hpp` | `LayoutSelection {root, point}`, `OnSelectedNode`, `node_name -> Outcome<std::string>`, `resolve_probe(const NetNameMap&, const LayoutSelection&, const OnSelectedNode&) -> Outcome<NetNameEntry>`, `TraceId`, `ProbeTarget {kind, layout, name}`, `probe(const Job&, const ProbeTarget&) -> Outcome<TraceId>` | SIMPROBE |
| `sim/probe/overlay_feed.hpp` | `NetVoltage`, `EdgeCurrent {net, node1, node2, amps, linear_density, volumetric_density}`, `OverlayFeed::{voltages, currents}(const Job&, double time)` | SIMPROBE |
| `sim/runset/runset.hpp` | `kMaxRunSetPoints`, `kMaxMonteCarloSamples` (100 000 each), `SweepVariable`, `RunSetSpec {id, corners, sweeps, samples, base_seed}`, `RunPoint {index, corner, values, sample}`, `RunSet {spec, points, jobs}::generate`, `execute(RunSet&, JobManager&) -> Status`, `sample_seed(base, k) -> Outcome<std::uint32_t>` | SIMADV |
| `sim/meas/meas.hpp` | `MeasDefinition`, `MeasSet {definitions, jobs}`, `MeasTable {columns, rows}`, `SpecLimit`, `Specs`, `ColumnStatistics`, `StatsReport`, `evaluate_measurements`, `statistics` | SIMMEAS |
| `sim/session.hpp` | `EngineStatus`, `Session {testbenches, jobs, run_sets, results, stored_jobs, engine, engine_reason}`; `EditorState::sim` | SCAFFOLD (members: the named workstreams) |
| `tests/unit/{lvs,sim}/` and `tests/unit/{lvs,sim}/<sub>/` | `hefesto_lvs_tests`, `hefesto_sim_tests` (shared) and one executable per subdirectory once it has a `*_test.cpp` (data: `tests/data/<area>/<sub>`) | SCAFFOLD; the D3 owners |
| `scripts/check_engine_boundary.py`, `scripts/tests/test_check_engine_boundary.py` | the three D2 rules, below | SCAFFOLD, then SIMD |

**Stub values.** Every function above fails with `CORE-NOTIMPL-009` (an `Outcome`'s error, or the one diagnostic of a result struct: `reduce`, `compare_pair`, `check_properties`, `run_lvs`), with one exception: the `NetNameMap` container is implemented (its two lookups; the naming that fills `layout_name`, `node_name`, and the connectivity fallback, `resolve_probe`, are stubs until task 14.2). `sample_seed` failed with no diagnostic in the first scaffold (it answered 1 for every sample); the R0 fix pass made it an `Outcome` that fails with `CORE-NOTIMPL-009` like the others. The `lvs` command is registered by `register_lvs_commands` with its final name and synopsis and fails with `CORE-NOTIMPL-009`; `cmd::register_all_commands` does not call it yet (an INTEGRATION open item). Tests: `tests/unit/lvs/scaffold_test.cpp`, `tests/unit/sim/scaffold_test.cpp` (one `[cap:][req:]` test per stub) and `tests/unit/sim/probe/net_name_map_test.cpp`.

**Differences from the contracts above.**
- Functions that the contracts give a plain return type but that can fail return an `Outcome`, so that the stub and the later errors carry a diagnostic: `detect_format`, `write_comp_out`, `write_json`, `to_list`, `cross_probe`, `node_name`, `resolve_probe` (it was `std::optional<NetEntry>`; the error is "Net <name> is not in the netlist of this run"), `RunSet::generate`, `worker_pool_size`.
- `to_list` returns `cmd::Value`, the command and Tcl result type (the contract's `script::Value`).
- `layout_circuit` takes the cell by name, as `extract::ensure_extracted` does, and `netlist::spice::SpiceSettings` (the contract's `Settings`).
- The probe's map is `sim::NetNameMap`, the simulation net-name map of simulation-netlist-preparation "Net name map" with the `layoutName` field of Q-SIM-24, not MAPS's `netlist::NameMap`, which SIMDECK reads to build it. The connectivity fallback of D4 is a predicate the caller supplies (`OnSelectedNode`), so that `resolve_probe` does not depend on the extracted hierarchy.
- `make_worker_engine` takes `platform::WorkerHost*` (nullptr: no host, the engine is unavailable), and `WorkerHost` is forward-declared until PLATFORM writes `platform/worker_host.hpp`.
- The run-set point is `RunPoint` (the contract's `Point`, renamed to keep it apart from `db::Point`); `Specs` holds `SpecLimit` entries.
- The worker pool size is declared in `sim/engine/pool.hpp` (D18 lists it under `sim/runset`), because SIMENG owns the pool (task 5.5).

**`check_engine_boundary.py`** (D2; Q-SIM-20, Q-SIM-22, Q-SIM-26):
- *symbols*: a binary (ELF, Mach-O or `ar` magic) other than `hefesto-ngspice-adapter` and `libngspice-hefesto` whose bytes contain `ngSpice_` is passed to `nm` (and `nm -D` for ELF); any `ngSpice_` symbol, defined or undefined, fails. Object files and the `CMakeFiles` and `_deps` trees of a build directory are skipped; test binaries are checked.
- *plugin*: a binary other than `hefesto-simd` and the plugin itself whose bytes contain `hefesto-ngspice-adapter` fails, except under `tests/` and `bench/` of the build tree. `--developer-build` turns the rule off (Q-SIM-22).
- *header*: a C, C++ or Objective-C file outside `src/simd/adapter/` that includes `sharedspice.h` fails; `third_party/ngspice/` (ngspice's own tree), top-level build trees and `.git`, `.cache`, `.claude` are not scanned.
- CI runs it after the build of every leg of `ci.yml`'s `build` job (`--build-dir build/<preset>`), as release builds.

### As landed (SIMD, PLATFORM; tasks 5.3, 5.4)

Branch `m9-round1-simworker` (round 1). Team: neither LVS team (the simulation specs come from ngspice; no netgen or xschem source was read).

| Path | Contents | Owner |
|---|---|---|
| `platform/worker_host.hpp`, `src/platform/worker_host.cpp` | `kDefaultMaxFrameBytes` (64 MiB); `WorkerSpec {program, args, env, job_dir, readonly_roots, max_frame_bytes}`; `WorkerExit {status, signal, frame_error, detail}`; `WorkerChannel::{send, on_frame, on_exit, terminate, process_id}`; `WorkerHost::{supported, start}`; `UnsupportedWorkerHost` (the core default: `PLATFORM-UNSUPPORTED-001`) | PLATFORM |
| `src/cli/worker_host_posix.{hpp,cpp}` | `cli::PosixWorkerHost`: `posix_spawn` and two pipes, one reader thread per channel, SIGPIPE ignored; in `hefesto_cli_lib` | PLATFORM |
| `sim/engine/frames.hpp` | the header-only codec: `kProtocolVersion` 1, `kMaxFrameBytes`, the kinds `hello`, `load`, `cmd`, `event` (output, progress, state, reply, vectors_done), `vec`, `beat`; `encode`, `decode` (errors `malformed`, `unknown_kind`, `oversize`), `load_chunks`, `append_length`, `parse_length` | SIMD |
| `src/sim/engine/worker_engine.{hpp,cpp}` (private), `engine.cpp` | `worker::Limits {max_frame_bytes, handshake, heartbeat_timeout, watchdog_period}` (lowered, never raised: `worker::clamped`), `worker::make(host, options, limits, args)`; `make_worker_engine` uses the defaults. Codes `SIM-ENGINE-001`..`012` | SIMD (body), SIMENG (interface) |
| `src/simd/abi/hefesto_engine_v1.h` | the plugin's C ABI: `hefesto_engine_api {abi_version, engine_version, create, destroy, command, load, run, pause, resume, cancel, clear, vectors, last_error}`, entry point `hefesto_engine_v1` | SIMD |
| `src/simd/adapter/ngspice_adapter.cpp` | `hefesto-ngspice-adapter` (MODULE, `HEFESTO_BUILD_NGSPICE=ON`): the only includer of `sharedspice.h` | SIMD |
| `src/simd/{main.cpp,ipc/,server/,sandbox/}`, `hefesto-simd.entitlements` | `hefesto-simd`: options `--job-dir`, `--readonly-root`, `--adapter`, `--heartbeat-ms`; confinement, then the plugin, then the server (reader, engine thread, heartbeat thread); exit 0 quit, 3 engine fault, 4 start-up, 5 protocol | SIMD |
| `src/simd/devhost/` | `simd::make_in_process_engine(plugin)`: `HEFESTO_DEVELOPER_BUILD=ON` only (Q-SIM-22 (a)) | SIMD |
| `tests/unit/platform/`, `tests/unit/sim/engine/{frames,worker_engine}_test.cpp`, `tests/fuzz/fuzz_sim_frames.cpp` | `hefesto_test_worker` (echo, exit, crash, hang, oversize, empty, describe), `hefesto_fake_adapter` (a stand-in plugin driven by `* fake:` deck lines), `hefesto_platform_tests`; the ngspice tests only with `HEFESTO_BUILD_NGSPICE=ON` | PLATFORM, SIMD |

**Behaviour.**
- The channel frames are a 4-byte little-endian length and the body. A received length of 0 or above `max_frame_bytes` ends the worker (`WorkerExit::frame_error`, detail `empty frame` or `oversize frame ...`). Frames that arrive before `on_frame` is set wait for it; the exit waits for `on_exit`. A send after the exit fails with `PLATFORM-WORKER-002` and never blocks; an empty or oversize send fails with `PLATFORM-WORKER-001`.
- The POSIX host resolves a bare program name next to its own executable (never on `PATH`), appends `--job-dir=<dir>` and one `--readonly-root=<dir>` per root, runs the worker in the job directory with exactly `WorkerSpec::env` as its environment (empty by default), and closes every other descriptor in the child (`POSIX_SPAWN_CLOEXEC_DEFAULT` on macOS, `addclosefrom_np` on glibc 2.34+).
- `make_worker_engine` waits for the hello (10 s) and checks the protocol version. Requests are serialised and wait for their reply; sends never hold the engine lock. Every fault (exit or crash, a `failed` state, a malformed, unknown or oversize frame, a missed heartbeat, a failed send) terminates the worker once, reports `EngineState::failed` through `on_state` and makes every later call fail with the fault's diagnostic, whose text starts with `simulation engine terminated` and carries the last 50 error-stream lines. Output that arrives before the first `on_output` (the confinement notes after the hello) is delivered to it.
- The worker sends a run's vectors (in chunks of 2^20 values), then `vectors_done`, then the new state, so the vectors are complete when `on_state(loaded|paused)` arrives. A load after a loaded job sends `reset` first; the worker then clears (`remcirc`, `destroy all`), sends the load's init commands and `setseed <seed>`, and loads the deck (load frames of at most 32 MiB of text each).
- The adapter: `ngSpice_nospinit`, `ngSpice_nospiceinit`, `ngSpice_Init` with all six callbacks, then `set noaskquit`, `set nomoremode`, `set filetype=binary` (and since Q-SIM-38 `set norefvalue`); one instance per process; `stderr ` prefixes removed and the last 50 error lines kept; `bg_run`, `bg_halt` (2 s, else faulted), `bg_resume`; commands refused with `engine busy` while the background thread runs; vectors copied under `ngSpice_LockRealloc`.
- Confinement: macOS `sandbox_init` profile (allow by default, then deny `network*`, `system-socket`, `process-fork`, `process-exec*`, `file-write*` except the job directory, `/dev/null` and `/dev/dtracehelper`, and the read-only roots last); Linux `PR_SET_NO_NEW_PRIVS`, Landlock (writes beneath the job directory and `/dev/null` only) when the kernel has it, and a seccomp filter (kill on a foreign architecture or the x32 ABI; `EPERM` for `fork`, `vfork`, `execve`, `execveat` and `clone` without `CLONE_THREAD`; `ENOSYS` for `clone3`; `EACCES` for `socket` other than `AF_UNIX`). The applied mechanisms, and a missing Landlock, are job-log lines starting with `confinement:`.
- `scripts/check_engine_boundary.py` closes two round-0 gaps: a build tree's `CMakeCache.txt` decides developer or release (`HEFESTO_DEVELOPER_BUILD`; `--developer-build` only for a tree without a cache, and refused on a release cache), and rule 2 also fails a release binary that names the entry point `hefesto_engine_v1`. `ci.yml` job `engine-boundary-release` configures `linux-release` with `HEFESTO_BUILD_NGSPICE=ON`, builds the worker, the plugin, the library and the worker tests, runs the check without `--developer-build` and runs the worker tests.

**Differences from the contracts above.**
- `ipc/frames.{hpp,cpp}` is `hefesto/sim/engine/frames.hpp` alone (header-only, shared by the core and the worker); `src/simd/ipc/frame_io.{hpp,cpp}` holds the worker's descriptor I/O.
- `WorkerSpec` also has `max_frame_bytes`, `WorkerChannel` also `process_id()`, and `WorkerExit` reports frame errors.
- `EngineCallbacks` has no streamed-data callback and `Engine::load` takes no init commands or seed, so the worker client sends `setseed 1` and no init commands, and the live `SendData` stream is not forwarded (open items for SIMENG, which owns `engine.hpp`).
- "Large deck load" is verified scaled down (a 3 s load, a 200 ms heartbeat, a 1.5 s timeout); "Stuck worker" uses a worker that stops itself with `SIGSTOP`.
- The desktop shell does not install a worker host yet, and `PlatformServices` has no worker slot: `PosixWorkerHost` is in `hefesto_cli_lib` but nothing creates one until SIMENG's job manager needs it (open items).

### As landed (SIMENG, SIMPROBE naming, NGBUILD follow-ups; M9 R1, branch `m9-round1-simcore`)

**SIMENG (task 5.5, core side).** The headers stay source-compatible; every change is additive:
- `pool.hpp`: `worker_pool_size` implements the Q-SIMADV-13 formula with the degenerate-input rules (cores 0 counts as 1, `B_job` 0 drops the memory term, a setting of 0 counts as 1). A user setting above the formula's N is refused with `SIM-ENGINE-033`, whose text gives the maximum ("Setting cannot raise the pool"); the round-0 comment "a larger value has no effect" is gone. New `max_worker_pool_size` gives N alone.
- `job_manager.hpp`: `EngineFactory` (`std::function<Outcome<std::unique_ptr<Engine>>()>`), `JobManagerOptions {make_engine, pool, now}`, `JobRecord {job, options, log, errors, diagnostics, vectors, engine}` (the fix pass added `log_bytes`, `log_dropped`, `first_error` and made `log` a list of `LogLine`), and on `JobManager` a constructor taking the options, move operations, `poll`, `cancel`, `pause`, `resume`, `record`, `state`, `workers`, `pool_diagnostic`, `active`, `peak_active`, `engines_started`. The default constructor keeps working (no factory: jobs fail with `SIM-ENGINE-031`).
- Threading: engine callbacks only copy their data into an event queue (`src/sim/engine/job_manager_events.hpp`); `poll()` on the owning core thread applies them and starts queued jobs, so the manager never blocks the UI thread. Each engine gets a generation; events of a discarded engine are dropped.
- Job states: `queued` → `preparing` → `loading` (the deck is passed to `Engine::load`, then `run`) → `running` on `on_state(running)` → a final state on `on_state(idle|loaded)` after running: `completed`, `failed` when an error-stream line starts with `Error` (lines with `stderr ` from `on_output`), or `cancelled` after `cancel`. The final vectors are copied with `vectors()` (a partial result for failed and cancelled runs).
- Fault policy D-25 (a): `on_state(failed)` (crash, controlled exit, missed heartbeat, bad frame, as WorkerEngine reports them) or an error from any `Engine` call fails the job with `SIM-ENGINE-030` `simulation engine terminated`, the cause, and the last 50 error-stream lines (`SIM-ENGINE-032`); the engine is destroyed and the worker's next job starts in a new engine from the factory. A healthy engine is reused. No reset call exists on desktop.
- Job ids: `<YYYYMMDD>-<HHMMSS>-<testbench>-<corner>` in local time with `-2`, `-3` on collision, or the run-set point id (`SIM-ENGINE-036` when it is taken).
- Codes `SIM-ENGINE-030`..`036` (SIMD uses 001..029). Tests: `tests/unit/sim/engine/{pool,job_manager}_test.cpp` with a fake `Engine`.
- Open: the worker-level scenarios (a real crash, controlled exit, missed heartbeat and oversize frame through `WorkerEngine`, SIMD's `make_worker_engine`) and `fuzz_sim_frames` belong to the simworker branch; the in-process developer host (Q-SIM-22) is not written.

**SIMPROBE naming (task 14.2, naming portion).** `node_name` follows the selected node with `connect::search_hierarchical`, names its regions in each cell it reaches with the extractor's regions and labels (`extract::RegionFinder`, `attach_labels`, `extract::node_name`), prefixes the instance path, keeps the best candidate by `prefer_node_name` (irsim-interface "Node name preference order") and strips a global name's path and `!` when globals are on. Names are `std::string` in both magic-compat modes (Magic's 256-byte buffers in `SimGetNodeName` overflow). `LayoutSelection` gained `naming {technology, style, globals, magic_compat}`; `selected_node_predicate(selection)` builds the `OnSelectedNode` of `resolve_probe` from the same search. `resolve_probe` takes the `layout_name` entry, else the first entry (nets before `extresist` rnodes) whose point lies on the node, else `SIM-PROBE-001` "Net <name> is not in the netlist of this run". Codes `SIM-PROBE-001`..`004`. The positional `@=` names of `getnode fast` are not produced (an `@=` candidate still wins by rule 1); probes through SIMDECK maps, highlighting, the operating-point overlays and the 3D feed remain for R4b.

**NGBUILD follow-ups.** The `d_process` code model (it starts external processes) is excluded in `pin.json`, the manifest's feature table, the spec's feature table and `THIRD_PARTY_NOTICES.md`; `ngspice_manifest.py check` refuses a manifest that compiles `d_cosim`, `d_process` or `table`, and the library test checks that `devhelp` does not list it. KLU, AMD, COLAMD, BTF and SuiteSparse_config carry a licence per file (`file_licenses`: the file's own notice, else `COPYING`'s statement for `src/maths/KLU`; the component's `license` is the set of them), checked by `check`. cppduals is named in D2. Task 5.2: `ngspice.yml` job `openvaf` builds OpenVAF-reloaded from source (LLVM 18) on macOS arm64 and Linux arm64, cached, compiles PSP103, `psp103_nqs`, `cap_cmomi` and `cap_cmomf` from IHP-Open-PDK at the `ihp-ngspice` pin and checks OSDI 0.4; static registration is not done (tasks.md 5.2).

### As landed (INTEGRATION, M9 R1; branch `m9-round1`)

The four round-1 branches (`m9-round1-lvsspec`, `-lvsread`, `-simworker`, `-simcore`) were merged into `m9-round1`. Changes made at integration:
- **Error-stream contract.** SIMD's worker client removed ngspice's `stderr ` prefix and passed every line to `on_output`, while SIMENG's `JobManager` recognised error-stream lines by that prefix, so an `Error` line from a real worker never failed a job. `EngineCallbacks` gained `on_error` (additive): error-stream lines go there when it is set, else to `on_output` as before. `WorkerEngine` keeps the stream of the lines it holds back before `set_callbacks`, the developer host routes `is_error` the same way, and `JobManager` uses `on_error` and no longer checks a prefix. Regression tests: `worker_engine_test.cpp` "error-stream frames reach on_error, also from the backlog" and `worker_host_simd_test.cpp` "an Error line of a worker run fails the job in the job manager".
- **Worker host slot.** `PlatformServices` gained `WorkerHost& workers`. `PortableServices` starts with `UnsupportedWorkerHost`, `set_worker_host()` replaces it (nullptr restores the default), and `hefesto-cli` installs `cli::PosixWorkerHost` next to its process runner. The desktop shell does not install one yet; that waits until the shell is not in use by M8 and M10 (task 5.3).
- **simworker CI fixes.** The `worker_engine_test.cpp` handshake test read the fake channel after the failed `make()` had destroyed it (UBSan: invalid vptr; GCC: false). The flag now outlives the channel. The `engine-boundary-release` job configures without warnings as errors, because GCC 13 at `-O2` reports a false `-Warray-bounds` in `drc/rules/cif_catalog.cpp`; the debug legs keep `-Werror`.
- **SIMENG as-landed correction.** The "Open" line of the SIMENG subsection above was written before the branches met: `WorkerEngine`, `fuzz_sim_frames` and the developer in-process host (`src/simd/devhost/`, `HEFESTO_DEVELOPER_BUILD=ON` only) have landed through SIMD.
- **D6/D20 deviation (LVSREAD).** SI values and other decimal numbers are converted with `strtod` on an exact decimal string in the C locale, not `std::from_chars`, because `from_chars` for `double` is missing before macOS 26 and the core targets macOS 14. Results are correctly rounded either way.
- **Node naming and concurrency (SIMPROBE).** `sim::node_name` writes into the per-cell extraction client slots (it keeps the clients, then resets them), so it must run while the database is read-only (D4) or on a private copy if extraction for LVS or simulation could run on another thread. SHELL and SIMPROBE integration in R4b must respect this.
- **Still open for SIMENG (`engine.hpp`).** `Engine::load` takes no PDK init commands or seed (the worker client sends `setseed 1`), and `EngineCallbacks` has no streamed-data callback. Proposed edits: `struct LoadOptions { std::vector<std::string> init_commands; std::uint32_t seed = 1; }` as a second parameter of `load`; `on_data(std::string_view vector, double value)` with an event frame kind. Both are needed only by SIMDECK descriptors (13.2) and live plotting (14.x), so they wait for round 2.

### As landed (LVSALG, LVSRED, LVSPROP; M9 R2)

Branch `m9-round2-lvs`, LVS implementation team (Q-LVS-30 clean room: written from the living `lvs-*` specs, the `Resolution:` lines of `docs/decisions/open-questions/LVS.md` and the public netgen manual; no netgen source). Contract changes against the R0 headers above:
- **`compare_pair(const NetlistDb&, CellId, const NetlistDb&, CellId, const CompareOptions&)`.** Instances name their class by `CellId`, so the comparison takes the databases. `CompareOptions` gained `strict_topology`, `equated_classes` (the `equate classes` pairs) and `key_mask` (a test hook that forces key collisions). `PairResult` gained `verify` (−1, −2, k, 0), `property_state`, `property_errors` and `log` (`LogLine {text, console_only}`). `lvs::Comparison` holds the state of one pair for the stepping commands: `converge`, `resolve`, `result`, `iterate`, `restart`, `exhaustive`, `symmetries`, `symmetry_command`, `summary`, `verify(VerifyOption, list)`, `equate_nodes`, `equate_elements`, `matching`. `parse_verify_option` does the unique-prefix match. The Q-LVS-20 branch point is `symmetry_verdict_in_log(netgen_compat)`.
- **`reduce(NetlistDb&, CellId, const ReduceOptions&)`** replaces `reduce(Cell&, const SetupState&)`. `ReduceOptions {netgen_compat, parallel_open, cancel}`. `ReductionSummary` gained `cancelled` and `log`. Also new: `parallel_pass`, `series_pass`, `remove_zero_valued(db1, cell1, db2, cell2, queue_top)`, `declare_shorted_ports`, `class_counts` and `format_class_count`.
- **`check_device_pair(DeviceSide, DeviceSide, PropertySettings) -> PairCheck`** replaces `check_properties(const Matching&, const SetupState&)`. `properties.hpp` no longer includes `cmp/compare.hpp`; `cmp` calls `prop`. Also new: `PropertyState`, `kPropertyCheckFailed`, `relative_delta` and `within_relative_tolerance` (the Q-LVS-7 branch point), and `format_g`.
- **Setup inputs (for LVSSETUP, task 7).** The setup runtime writes into the database, and the engine reads the result. Per class: `PropertyDef::merge` (`merge_rule::k*` bits) and `PropertyDef::pin` (`associate`), `Cell::permutes`, and `CellFlags::no_parallel` and `series_combinable`. Global settings: `ReduceOptions::parallel_open`, `CompareOptions::strict_topology` and `equated_classes`. `Instance` gained `merged` (the names of the combined instances) and `open_pins` (per pin: `none`, `no_connects` or `tied_together`). `lvs/net/permute.hpp` resolves the pin pairs, and `permute_groups` makes the chains.
- **Algorithm.**
  - Labels come from SplitMix64, seeded with `CompareOptions::seed`.
  - A class identity is FNV-1a of the canonical class name (folded when matching is case-insensitive, with `equated_classes` mapped to one name), finished by the SplitMix64 mixer. A pin label mixes the identity with the root of the pin's permutation group.
  - Initial device classes group by the interned canonical name, so two identities can never collide.
  - A split sorts the class by (new key, vertex). Each run of equal keys has its signatures compared: the sorted pairs of (pin label, neighbour class). A run whose signatures differ is split by signature (the Q-LVS-4 fix, in both modes).
  - New classes go to the end of class order. The first group keeps the class's slot.
  - Illegal classes are combined first in class order on every round.
  - The round guard is 2 × vertices + 16 rounds (`LVS-CMP-003`). Cancellation is polled between rounds (`LVS-CMP-002`).
- **Choices where the spec is silent** (raised to the LVS spec team):
  - `Circuit <c> contains no ...` names the cell.
  - `verify` prints `Netlists do not match.` only for `only` and `properties`.
  - A pair is property-checked once per partner, and a failed pair is not checked again, so errors are not duplicated.
  - `restart` clears the remembered property results.
  - In parallel reduction, a port's net is never a no-connect. Parallel merges append records without changing `_tag` markers. A device without records contributes `{M=1}` to a series merge as well.
  - Zero-valued removal keeps the port net when only one terminal net is a port, else pin 0's net.
  - A fold (comb) keeps M (or S) on a record that has no additive numeric value to absorb it.
  - Two records collapse when every value that is not folded matches.
  - The open-pin flag prints as `1` (no connects) or `2` (tied together).
  - The network dump lists `key=value` per record.
  - A type mismatch prints ` <key> (property type mismatch)`.
  - Records are ordered by exact values (a proper three-way order, Q-LVS-8). Values equal within tolerance but not exactly are ordered by the primary value.
- **Decision LVS-READ-025.** The round-1 reader already did what the decision says:
  - a read stops at the 65537th include read and at more than 64 × `logical_line` bytes of includes;
  - the depth limit counts the top file;
  - the device count starts from `NetlistDb::instance_count()`.

  Tests now pin each boundary in both modes. The only change is the device-limit text, which now names the netlist database.
- **Cognitive complexity.** As first landed, eight new functions were above 15 (clang-tidy `readability-function-cognitive-complexity`, measured by the R2 review): `link_swap_partners` 26, `resolve_by_name` 21, `symmetries` 20, `port_errors` 19, `check_missing_records` 19, `declare_shorted_ports` 19, `check_properties` 18 and `fold` 18. The R2 fix pass split each into helpers with the same behaviour; every function in `src/core/src/lvs/` and `src/core/src/sim/` changed by the round is now at most 15, and none is flagged as irreducible.

### As landed (SIMENG, SIMDECK, SIMRES; M9 R2)

Branch `m9-round2-simcore`. Team: neither LVS team (the simulation specs come from ngspice; no netgen or xschem source was read).

**SIMENG (task 5.5 follow-ups).**
- State events are bounded by count (security follow-up of R1): `EventQueue` (`src/sim/engine/job_manager_events.hpp`) queues at most `kMaxQueuedStateEvents` (4096, `job_manager.hpp`) state events between two `poll()` calls. Past that, a connection's later states are coalesced: `running` when one of them was `running`, then the last state, or `failed` when any was `failed`, posted at `take()`. A flood therefore cannot grow the queue, and the job's outcome is the one the full sequence gives (the run's end and a fault are never lost). Progress and streamed-scale events are superseded (the latest per connection). No new code: coalescing loses nothing the manager uses. `JobManager::peak_queued_events()` reports the largest queue seen. Regression tests: "A worker flooding state frames cannot grow the event queue and the job completes" (200 000 state events; the peak stays at most 4096 + 8) and "A fault inside a flood of state frames still replaces the worker".
- Loads off the `poll()` thread: see the Threading bullet under "Decisions this design depends on". Tests: "A slow worker handshake does not block poll()", "A slow deck load does not hold back a job on another worker", "Cancel during a load returns at once and the job ends cancelled without running", "Cancel after the run started but before the loader returned cancels the run". The tests use a `settle()` helper (poll until nothing loads and nothing is left) instead of one `poll()`.
- `Engine::load(deck, LoadOptions)` (`LoadOptions {init_commands, seed = 1}`); the one-argument `load(deck)` stays as a non-virtual overload with the default options. `JobManager` passes the deck descriptor's `init_commands` and the new `JobOptions::seed` (default 1). `EngineCallbacks::on_data(vector, value)` streams points; `JobManager` uses the `time` values and `on_progress` for `JobRecord::progress` and `status` ("Progress reporting", Q-SIM-14, through SIMRES's `ProgressTracker`).
- SIMD side of the same items: `frames.hpp` event kind `data` (6: u32 count, then name and f64 value per entry; at most `kMaxDataValues` = 65536 values per frame; a count the body cannot hold is malformed before allocation); `WorkerEngine::load` sends the options in the first load frame and delivers `data` events to `on_data`; ABI `hefesto_engine_v1` version 2 adds `hefesto_engine_callbacks::on_data` (one point per call, scale first) and the adapter forwards ngspice's `SendData`; `hefesto-simd` decimates the stream to one point per 10 ms (`kDataInterval`); the developer host runs the init commands and `setseed <seed>` and forwards `on_data`. `fuzz_sim_frames` has two new seeds (`data`, `stream_data`).
- Not changed: the result budget stays 4 GiB (`worker::Limits::max_result_bytes`, `kDesktopResultBudget`) and the job log 64 MiB (`kMaxJobLogBytes`), both pending the user (Q-SIM-25, round-1 items). A worker setting above the pool limit stays refused with `SIM-ENGINE-033` (tests tagged `[req:Multiple simulations and corner parallelism]`).

**SIMDECK (task 13.1, spice and raw sources).**
- `prepare` for `CircuitSource::Kind::spice` (the spec's `netlist <file>`) and `raw` (the spec's `none`); `layout` and `schematic` and `ModelDescriptor::load` still fail with `CORE-NOTIMPL-009` (tasks 13.4, 13.2). Additive API: `DeckLimits {max_deck_bytes, max_include_depth}` with `clamped` (lowered, never raised), `PortBinding`, `Stimulus` and `stimulus_line`, `Testbench::{subckt, bindings, options, temperature, params, stimuli, extra_lines, saves, allow_control}`, `DeckContext::{base_dir, limits}`, `PreparedDeck::sha256`; `spice_text.hpp` (`parse_spice_number`, `spice_tokens`, `ascii_lower`, `format_g12`).
- `spice`: the DUT file is read and composed in the order of "Testbench composition" (title, `.option`s, `.temp`, sorted `.param`s, model lines, DUT text, `Xdut` with ports bound by name and `nc_<port>` plus `Rnc_<port> nc_<port> 0 1e+12` and the warning `SIM-DECK-012` for unbound ports, stimuli, extra lines, `.save`, the analyses of `Testbench::lines`, `.end`). Model lines come from the descriptor, so they are empty until task 13.2.
- Includes (`.include`, `.inc`) are inlined, between `* hefesto include <path>` and `* hefesto end include` comments, so that sanitisation sees every line the engine parses (a forbidden command in an included file is rejected) and a stored deck re-runs identically. Relative paths resolve against the including file (the deck's against `DeckContext::base_dir`). `.lib` lines are left to the descriptors (task 13.2, Q-SIM-13). This inlining is a design choice no Q-row covers; it is reported to the user.
- Validation and sanitisation (Q-SIM-9): forbidden `.control` commands rejected (`SIM-DECK-004`) also with `allow_control`; other `.control` sections removed with the warning `SIM-DECK-005` unless `allow_control`; `.subckt`/`.ends` balance (`-006`); calls of undefined subcircuits (`-007`, skipped when the deck has `.lib` lines); raw decks need an analysis card (`-008`) and a final `.end` (`-009`). The schematic-source translation of `write`/`wrdata`/`quit` waits for task 13.4/16.
- Limits (Q-SIM-25, approved values): prepared deck 256 MiB (`SIM-DECK-003`, naming the file), include depth 32 (`SIM-DECK-002`; the DUT file of a `spice` source is the first level, an include loop ends here); both settings can be lowered.
- Delivery: lines above 65 535 bytes split with `+` continuation lines at a space boundary; `PreparedDeck::sha256` is the SHA-256 of the lines joined with `\n` and a final `\n`. Writing `deck.spice` and `job.json` with the hash is the job store's (SIMRES/SIMCMD, later).
- `fuzz_sim_deck`: a raw deck and one include file from the input, lowered limits; a prepared deck never holds a `.control` section unless allowed, nor a line above the delivery limit.

**SIMRES (task 13.3, partial).**
- `analysis.hpp`: `Analysis` and `analysis_card` ("Supported analyses": the six cards in `%.12g`, optional fields omitted from the end, and the validation errors naming the analysis and the parameter, `SIM-RESULT-010`; dc, noise and tf sources checked case-insensitively against the names the caller passes).
- `raw.hpp`: `display_name` (`v(<node>)`, `i(<src>)` for `<src>#branch`); `render_raw` (binary little-endian or ASCII `%.15e`, `Title:`, `Date:` in the `asctime` layout, one `Command:` line, `Flags: real|complex`, real vectors of a complex plot with imaginary part 0); `parse_raw` (header lines in any order, unknown ones ignored, `Binary:` and `Values:`, padded and unpadded, several plots, `<file>:<line>: expected "<token>"`, `<file>: binary data ends after point K of N`, and a plot whose declared size passes the budget refused before allocation); `render_csv` (`%.17g`, RFC 4180 quoting, re/im or db/ph columns, empty cells for short vectors); `measure` (value_at, min, max, avg, rms, cross, delay, risetime; magnitude of complex vectors unless a part is given). `progress.hpp`: `analyses_of`, `parse_progress`, `ProgressTracker` ("Progress reporting").
- `ResultStore`: `write_raw` writes `<root>/<job id>/result.raw`; `read_raw` refuses files above 4 GiB (`kMaxRawImportBytes`) and imports within `kDesktopResultBudget`; `export_csv`; `measure_waveform`. Codes `SIM-RESULT-001`..`010`. `WaveformMeasure::target` added for `delay`.
- `fuzz_sim_raw`: parse with a 1 MiB budget, then every plot written as binary must read back bit for bit; ASCII, CSV and two measurements run on it.
- Open (13.3): `deck.spice`, `log.txt` and `job.json` of "Result storage" (the job store), saved-vector modes and the streaming budget cancel of "Saved vectors and memory budget" (needs the `.save` composition and the Q-SIM-25 budget decision), the `partial` marking of cancelled results, the 10 Hz UI throttle, and the SIM-RES and SIM-RUN golden cases.

**Review fixes (M9 R2 fix pass, branch `m9-round2`).** These amend the SIMENG, SIMDECK, SIMRES and LVS notes above. Every fix has a regression test named in the round report.
- SIMENG: `poll()` takes at most `kMaxPollPasses` (4) batches of events, so a worker that keeps sending frames can no longer hold the owning thread inside `poll()` (the R2 state-event bound limited the queue, not the time). In practice the owning thread drained the queue faster than a sender filled it, so the regression test uses a test seam, `JobManagerOptions::on_events_taken`, to send a line after every taken batch (1001 batches in one `poll()` before the fix, 4 after). Job ids must be one safe path component (1 to 255 bytes, not `.` or `..`, no `/`, backslash, `:` or control character; `is_safe_job_id` in `job.hpp`), because an id names the job's folder in the result store: `SIM-ENGINE-038` from `submit`, and `SIM-RESULT-009` from `ResultStore::write_raw`.
- SIMD: the adapter no longer copies every vector name of every `SendData` point; the point refers to ngspice's own names for the call and reuses one buffer per thread, and `hefesto-simd` copies only the points it keeps.
- SIMDECK:
  - A deck line holding a newline, carriage return or NUL is refused (`SIM-DECK-015`) before sanitisation, so a testbench string cannot carry a `.control` section past Q-SIM-9 and the deck hash covers the lines the engine parses.
  - A raw deck's first line is its title: it is neither inlined nor sanitised, and it is cut, not continued, when it is too long.
  - Includes are counted (`SIM-DECK-014`, 65 536 reads per deck, `DeckLimits::max_includes`), as `LVS-READ-025` counts them (standing rule on crafted-input limits): files that each include the next twice no longer make the work grow exponentially below the depth limit.
  - Limits: a setting of zero or above twice its default is refused (`SIM-DECK-017`, the D18 rule; `check_limits` replaces `clamped`, which silently clamped any raise). The include depth counts the top file (the raw deck, or the DUT file of a `spice` source) as level 1 for both sources, as LVS does.
  - `.lib`: a relative `.lib <file> <section>` is made absolute (quoted) against the directory of the file that holds it, so a library line of an inlined file still resolves where it did. Until task 13.2 inlines and sanitises library files, a `.lib` file outside `DeckContext::pdk_store` is refused (`SIM-DECK-016`): its `.control` sections would otherwise reach the engine unchecked. **Deviation** from "Deck validation and sanitisation": a deck with a `.lib` line skips the undefined-subcircuit check for every call, not only for names defined in PDK libraries, because the names a PDK library defines are not known before task 13.2 reads it.
  - A comment line longer than the delivery limit is cut, not continued with `+` (ngspice would join the continuation to the previous card).
- SIMRES: raw import charges each variable's `Vector` object and its name and type against the result budget, not only its values (a header of many variables and 0 points passed the check before). Measurements accept a descending scale (`value_at`, `avg`, `rms` work on the range between the first and the last x; `cross` keeps the sweep order), and `measure_extreme` returns `min` and `max` with the first x where they occur.
- LVSALG: the symmetry-resolution stages poll the cancel token per class and per reference vertex, and stage (b)/(c) sizes its `used` marks by the class, not by the number of nets. Stage (a) stays quadratic in the size of a class whose properties differ, because property matching with a tolerance is not an equivalence relation and cannot be grouped by a key; the device-count limit and the cancel token bound it.

### As landed (DECIDE, M9 R3)

Branch `m9-round3-decide`, LVS spec team (Q-LVS-30; it read netgen behaviour through pinned raw web fetches at `93dcda14`, nothing saved; no xschem source). Records only; no code under `src/` changed.
- **Decisions of 2026-11-27** (`docs/decisions/m9-decision-table.md` "Round 3 decisions"): R3-1 probes use plain `getnode` naming; R3-2 an out-of-range array element fails with `SIM-PROBE-003`; R3-3 static OSDI registration through generated per-module symbol prefixes (NGBUILD task 5.2); R3-4 the OI-3 rewordings of Q-LVS-3, -5, -23, -24; R3-5 the 64 MiB job log cap (row added to D18; making it a lowerable setting is left to SIMENG); R3-6 the 4 GiB desktop result budget until Q-SIM-25. Each has scenarios under existing requirement headings ("Round 3 spec changes" in the table).
- **Spec-silent choices of the LVS implementation team.** Those that agree with netgen (or where netgen's behaviour could not be established) are now spec text with scenarios in `lvs-comparison-algorithm`, `lvs-device-reduction`, `lvs-property-matching` and `lvs-netlist-input`. Eleven differ from netgen and are item R3-7 for the user (not approved): re-checking a failed property pair, the `_tag` markers of a parallel merge (OI-2), the record a recordless device brings to a series merge, the `(<flag>)` value (OI-4), the network dump, the type-mismatch line, the within-tolerance sort order, the zero-valued removal with two port nets and for current sources, the `V`/`I`/`E` default models, the `<kind>` word and the missing-include message. Until the user decides, the specs say "not yet specified" there and the code stays as landed.
- **Beta flow, schematic step (task 20.2).** `tests/e2e/beta/<pdk>/beta_inv_sch.tcl` and `beta_tb_sch.tcl` draw `beta_inv.sch` and `beta_tb.sch` with the `schematic` command and the PDK's xschem symbols, save them and netlist them; `run_beta.py --step schematic` checks the devices and nets of both netlists; CTest `e2e.beta.<pdk>.schematic` skips (77) without the PDK's xschem set.

### As landed (LVSSETUP, GOLDEN LVS inputs; M9 R3)

Branch `m9-round3-lvsinput`, LVS implementation team (Q-LVS-30 clean room: written from the living `lvs-*` specs, the `Resolution:` lines of `docs/decisions/open-questions/LVS.md` and netgen's public manual; no netgen source). Contract changes against the R0 header, all additive:
- **`SetupContext`** gained `files` (the file service for a setup file named by path), `netgen_compat`, `seed` (Q-LVS-29), `step_budget` (default `kSetupStepBudget`, 50 million Tcl commands) and `time_budget` (default `kSetupTimeBudget`, 60 s). Both budgets may be lowered and never raised past twice the default (`LVS-SETUP-008`).
- **`SetupState`** keeps the R0 word lists (each successful command's words) and gains what LVSHIER passes on: `parallel_open` (`ReduceOptions`), `strict_topology` and `equated_classes` (`CompareOptions`), `parallel_none`, `auto_blackbox`, `column_left`/`column_right`, `no_flatten`, `ignored` (per circuit, for later reads), `equated` (with the `-unique` identity), and the evaluation record: `log` (stdout and stderr lines), `errors`, `steps`, `evaluated` and `diagnostics`. `apply_default_setup` is the trivial default setup.
- **Runtime.** A fresh interpreter per evaluation (`script::create_project_interpreter` with the context's sandbox, stdin refused). Commands are evaluated in `::netgen` under `catch`; `puts` to stdout or stderr there goes to the setup log. Cancellation is polled before each command, inside every setup command and from the interpreter's progress hook, which also enforces the time budget: Tcl counts only the commands it invokes, so a compiled loop with no command in its body never reaches the step budget.
- **Netlist numbers.** Each circuit has its own database. Circuit 1's files keep their numbers; circuit 2's keep theirs unless one collides, and then all of circuit 2's are numbered after circuit 1's highest.
- **Choices where the spec is silent** (raised to the LVS spec team): `-current` is circuit 2's top when it exists; a two-element reference takes the element that names a loaded file, then the one that names a top cell, as the file; `property <c> <word>` options are exact words, so a key such as `m` is never `merge`; a `{key tol}` that is not a number fails with `Property <k>: tolerance "<t>" is not a number` (Q-LVS-6 gives no text); `{key expression x}` stores `x` as the default; tolerance, associate and combine pairs naming a missing key print `No property <k> found for device <c>`; `add`/`par` exclude each other within one direction and `par` in series replaces the other series bits; `permute default` declares a pair only when both pins exist; `model <c>` reports diode, inductor, transmission-line and source classes as `undefined`; `model blackbox` returns 1 or 0; `equate nodes|elements` fail during setup; the pin-list form's `{name index}` renumbers B to A's indices, and a missing pin or bad index reports `No pin order information  for the cell.`; `flatten` copies property records without re-evaluating expressions with the instance's parameters (lvs-hierarchy "Flattening semantics" item 4 is LVSHIER's); `readnet`, `readlib` and `writenet` fail during setup; `format` widths are capped at 4096; `cells` prints one name per line and `describe`, `nodes`, `elements`, `contents` and `leaves` print informative text.
- **Deviation (Q-LVS-16).** The spec says a width of zero or less is still applied; the `Resolution:` line (fix: reject) wins, so it is not applied, in both modes.
- **Golden inputs (task 3.5).** `tools/golden/authoring/lvs_cases.py` writes the 77 cases; see tasks.md 3.5 and `tests/golden/LVS/CASES.md` "As authored".
- **Cognitive complexity.** Every function in `src/core/src/lvs/setup/` and `tests/fuzz/fuzz_lvs_setup.cpp` is at most 15 (clang-tidy `readability-function-cognitive-complexity`); none is flagged as irreducible. (Corrected in the fix pass: `derive_in` and `apply_property_default` (23), `convert_cell` (19), `flatten_instance` and `cell_lines` (17) were above 15 when this was first written; they are now split into helpers with the same behaviour.)

### As landed (LVSHIER, LVSREP, LVSCMD; M9 R3)

Branch `m9-round3-lvsflow`, LVS implementation team, never a netgen reader (Q-LVS-30 roster rule for LVSCMD): written from the living `lvs-*` specs, the `Resolution:` lines of `docs/decisions/open-questions/LVS.md` and netgen's public manual. Contract changes, all additive:
- **`run_lvs`** keeps its signature. `RunOptions` gained the hierarchy inputs of the setup file and the `lvs` options: `equated_classes`, `noflatten` (anchored patterns), `prohibited1`/`prohibited2` (`flatten prohibit`), `blackbox`, `strict_topology`, `parallel_open`, `widths` (`format`), `log_name` and `references` (a `ReferenceResolver` that attaches layout or schematic places). `LvsResult` gained `output` (`OutputText {text, console_only}` pieces in order; `final_output` marks where the final result starts, where `lvs` turns echo on), `reports` (one `PairReport` per pair), `property_error_cells`, `top_pin_result` and `input_error`. `status_of_unique` maps the `verify unique` code onto `PairStatus` (the comparison's own status says `mismatch` for an uninitialized pair; the flow reports `black-box`). `NullProgress` is a do-nothing `ProgressSink`. `SetupState` reaches the run through `apply_setup` (lvs/cmd) and through the databases; `run_lvs` does not read its untyped lists.
- **`lvs/hier/hierarchy.hpp`** (new) exposes the steps: `hierarchy_depth`, `build_compare_queue`, `flatten_instances`, `flatten_class`, `remove_duplicate_ports`, `convert_globals`, `remove_ports`, `match_pins`, `pin_names_equal`, `pattern_matches`, `is_black_box`, `base_name`, `ClassIdentity`.
- **`lvs/report/`**: `model.hpp` (new) holds the report data (`PairReport`, fragments, `PropertyPair`, `ObjectReference`, `ColumnWidths`); `format.hpp` (new) writes the two-column sections; `report.hpp` gained `console_text`, `json_file_name`, `overall_status` and the status names.
- **`lvs/cmd/`**: `lvs_command.hpp` (new: `parse_lvs_arguments`, `parse_netlist_name`, `setup_candidates`, `resolve_setup`, `parse_noflatten`, `apply_setup`, `progress_text`, `headless_status`, `LvsJob`, `run_job`, `cancel_run`, `stamp_input`) and `view_model.hpp` (new: `BrowserModel`, `StatusChip`). `lvs::Session` gained `inputs` (input stamps per document), `changed` (documents whose layout changed) and `headless_status`.

Behaviour where the specs leave room (raised to the LVS spec team):
- The two circuits have one database each; circuit 2 is read as file 1, so every `(<f>)` prints netgen's numbers.
- A pair that is not equivalent logs the net and device mismatch reports and `Netlists do not match.` (the flow names no `verify` for it).
- `lvs/cmp` exposes no class partition, so the illegal nets and devices that `verify -list` names (and that are not matched) form one mismatch class per report; the canonical comparison sorts fragments within a class, so only the grouping into classes can differ from netgen until LVSALG exposes the classes.
- `Contents of circuit N:` blocks print `Circuit: '<c>'`, the device-instance count, one `Class: <c> instances: <n>` line per class and the net count; `Circuit 1 contains <n> devices, Circuit 2 contains <m> devices.` follows. All console only.
- Pre-match flattening (Q-LVS-11) flattens one class per round, circuit 1's classes first: heuristic 1 needs every shared child class to move no further apart and one to move closer; heuristics 2 and 3 need the summed disagreement over the class and its children to drop. Rounds repeat while flattening or zero-valued removal changes anything.
- Pin matching pairs by name when forced, with no partition, when both ports are disconnected or when both cells are placeholders; a disconnected unpaired circuit-1 port is removed without changing the result; ports added for missing partners are named `proxy<name>`.
- `flatten` names copied instances `<i>/<name>` with both names as stored (`/x1//x2` for two SPICE subcircuit calls) and evaluates a property value that is an expression or names an instance parameter.
- A missing setup file ends the run with LVS-SETUP-002 (LVS-CMD-009 retired, R3-9); a setup file that cannot be read or evaluated ends it with its LVS-SETUP-* code (LVS-CMD-006 retired); both are input errors.
- Fix pass (review of PR #140): every `lvs` clears the session's cancel flag (when no run is in progress) and its headless status before it starts, and a usage or input error sets status 2; `run_job` clears `Session::running` with a scope guard, the task owns its promise, and a dropped task or any exception becomes a failed run (input error). Flattening during the run stops at the device limit (LVS-HIER-006, `RunOptions::device_limit`, R3-8) and polls the cancel flag once per round.
- `-noflatten` patterns support literals, `.`, bracket classes, `\` escapes and postfix `*`, `+`, `?`, matched by a linear position-set simulation (no backtracking); other syntax is literal. Crafted-input limits (standing rule of 2026-11-25, both modes): 65536 entries of at most 4096 bytes (LVS-CMD-010).

Deferred: the layout source (`lvs -layout`, `layout_circuit`; M7 G3 and MAPS), the `.sch` source (M8 G4) and schematic cross-probing return CORE-NOTIMPL-009. Integration items: `hefesto-cli` maps `lvs::Session::headless_status` to its exit code (the command itself succeeds on a completed comparison, as netgen's `lvs` does); the GUI needs a non-blocking entry beside `run_job`; the layout edit hook adds the document to `Session::changed`; `apply_setup` reads LVSSETUP's typed `SetupState` once it lands. Cognitive complexity: every function of `lvs/hier`, `lvs/report` and `lvs/cmd` is at most 15 (clang-tidy `readability-function-cognitive-complexity` with the macOS SDK), none flagged irreducible. (Corrected in the fix pass: the round's report claimed this while `PinMatcher::reorder` (19), `PairRun::fill_references` (18), `Flattener::expand`, `convert_globals` and `find_partner` (16 each) were above 15; they are now split into helpers with the same behaviour.)

### As landed (SIM R3)

Branch `m9-round3-sim`. Team: neither LVS team (the simulation specs come from ngspice; no netgen or xschem source was read).

**Round-1 decisions approved 2026-11-27 (recommended options).**
- Layout probes use getnode's normal naming (Magic's `SimUseCoords` off): the positional `@=<g|s|d><x>,<y>` names of `getnode fast` are not produced; an `@=` label still wins by rule 1 of "Node name preference order".
- An array element outside its array's range gives `SIM-PROBE-003`; `element_of` checks the subscripts against the range before any element transform, in both magic-compat modes.
- OSDI static registration via a generated per-module symbol prefix (NGBUILD 5.2): `third_party/ngspice/tools/osdi_static.py` (README "Built-in OSDI modules"); `HEFESTO_NGSPICE_OSDI_DIR` links the relocated module objects as one archive whose `hefesto_osdi_*` symbols the library does not export. OpenVAF has no object output, so the objects are taken from its link step with a linker shim on `PATH`; this depends on OpenVAF starting the linker by name, which the pinned commit does (`linker` crate: `clang` on macOS, `ld` elsewhere).
- Job log cap 64 MiB and result budget 4 GiB (until Q-SIM-25 decides it) are `JobManagerOptions` settings (`max_log_bytes`, `result_budget`): lowerable, refused at zero or above twice the default (`SIM-ENGINE-039`, D18). The streaming budget estimate counts the values `on_data` delivers (8 bytes each); since `hefesto-simd` decimates the stream it is a lower bound, so the cancel never fires early, and the final vectors are checked exactly. A job over the budget ends `failed` (`SIM-RESULT-011`) with its vectors and `partial` set (the spec says `cancelled`: raised to the spec team).
- Round-2 open item: the stand-in adapter (`tests/unit/platform/fake_adapter.cpp`) streams every point through the ABI-2 `on_data`, so `hefesto-simd`'s forwarding and decimation are tested without ngspice.

**SIMADV (tasks 15.1-15.3; `sim/runset/`).**
- Dimensions: `Dimension {sweep | doe | corner | monte_carlo}` in `RunSetSpec::dimensions`, outermost first, at most one corner and one Monte Carlo dimension, Monte Carlo innermost; the scaffold fields (`corners`, `sweeps`, `samples`) still build D14's order. Points are the mixed-radix product, refused above the point limit (100 000, `RunSetLimits`, lowerable) before anything is allocated; a sweep's or a DOE block's own level count is checked the same way (a `lin` step of 1e-300 is refused, not allocated).
- Point decks follow "Point decks" in order. Only top-level cards change (not `.subckt` bodies or `.control` blocks); lines are rewritten from their whitespace words. A `param:` level replaces the one top-level definition's expression or inserts `.param` after the title (Q-SIMADV-9 (b) for the corner and Monte Carlo `.param` lines, which go after the last model line). Corner and Monte Carlo section words replace the word of each top-level `.lib <file> <word>` line whose word belongs to a section variable.
- Corner tables: the bundled sky130A/B, gf180mcuC/D and sg13g2 tables of "Bundled corner tables" are data in `corners.cpp`, because `ModelDescriptor::corners` (SIMDECK, task 13.2) holds names only. Each process corner may name a statistical counterpart (sky130 `tt` -> `mc`, gf180 `typical` -> `statistical`, sg13g2 `tt` -> `stat`), which "Monte Carlo modes" requires for `process` and `both` (Q-SIMADV-8 (a)). Hefesto choices where the spec is silent: the gf180 `statistical` corner leaves `<moscap>` and `<dio>` at the default corner's words; the sg13g2 `dio` variable keeps its process word in mismatch corners; a user corner that fixes a temperature or supply overrides the set's tuple value.
- Verdicts and the matrix: the limit kinds and margins of simulation-measurements-and-statistics "Specifications" are implemented here on given measurement values (SIMMEAS, task 15.4, will supply them). A column's worst value is the one with the smallest margin under the corner's limit, else the largest value.
- Execution: `RunSetRunner` submits points in index order with at most the pool's worker count outstanding (so a pause stops new points), refuses a run set whose point 0 deck fails before any job, and resumes exactly the points without a completed result; the JobManager accepts a run-set point id again when its job ended `failed` or `cancelled`. Monte Carlo early stop runs only when the Monte Carlo dimension is the only one, at checkpoints of 50 with the Wilson half-width.
- Determinism: tests run 1 against `min(4, physical_cores − 1)` (at least 2) workers with a fake engine whose results depend only on the deck and the load's seed; the real-engine leg (the worker reuse sequence) is SIMD's 50-job test and `ngspice.yml`.
- Not in this round: the `sim sweep|doe|runset|corners|mc` options (task 14.1; the library API is tested), SIMMEAS (15.4), the SIMADV golden cases, iPadOS (M14).

### As landed (DECIDE, M9 R4)

Branch `m9-round4-decide`, LVS spec team (Q-LVS-30; it read netgen behaviour through pinned raw web fetches at `93dcda14`, nothing saved; no xschem source). Records and spec text only; no file under `src/`, `tests/unit/lvs/`, `tests/golden/LVS/` or `tools/golden/` changed.
- **Spec text of the 2026-11-28 decisions** (`docs/decisions/m9-decision-table.md` "Round 4 spec changes (2026-11-28)"; 34 scenarios under existing headings, so `[req:]` tags stay valid): R3-7 rows a–k, R3-10 a–g (e as the NG-SET-13 decision deviation under Q-LVS-16), R3-11 and the R3-9 confirmations.
- **Row a outcome.** No capture shows duplicated report lines: netgen's property checks during verification print nothing, and NG-PROP-01 prints its property error once after several verifications. The specs therefore state netgen's behaviour: a pair that failed its property check is checked again at each verification (`lvs-comparison-algorithm` "Match verification", `lvs-property-matching` "When properties are checked"). LVSCORE drops Hefesto's "failed pair not re-checked" choice.
- **Row d value.** `(<flag>)` is `0` with `tied together` and `1` with `no connects` (netgen's no-connect flag value at the spec pin). No committed capture prints the line; a later NG-PROP case should confirm it.
- **Code changes these texts imply** (for the LVS implementation team, from the specs): the parallel-merge group markers and the series-merge marking (only the second device's first record; a recordless device brings `{_tag=+}`; the balancing `)`); zero-valued removal with two port nets and for current sources; the type-mismatch line and the network dump; the within-tolerance sort key; `vsrc`/`isrc`/`vcvs`, the `<kind>` words (`an inductor`) on stderr, the include message; the `M` model order `W L M` and the single `value` property of `r` and `c`; placeholder properties from call keys and the `subcircuit` class report; the setup-file texts of R3-10 a–d and f (several already follow the captures); `LVS-CMD-008` stays the headless and core answer to a second `lvs`, and the GUI replace-with-confirmation and the `LVS stale` hook belong to LVSFLOW/SHELL.
- **New for the user (not approved):** R4-1 `-current`, R4-2 `readnet`/`readlib`/`writenet` during setup, R4-3 the printed form of `cells`, R4-4 the circuit-2 asymmetry of zero-valued removal between two ports.

### As landed (SIM R4)

Branch `m9-round4-sim`. Team: neither LVS team (the simulation specs come from ngspice; no netgen or xschem source was read).

**SIMCMD (task 14.1; `sim/cmd/`, `hefesto/sim/cmd/`).**
- `sim::register_sim_command` (one line in `cmd/all_commands.cpp`). Options in the order of "Subcommand table"; option and keyword words go through `cmd::match_name` (exact name first, then a unique case-insensitive prefix), so `corner`, `run`, `meas`, `opt` and `vector` win over their longer neighbours and `stat` is ambiguous. `sim` alone is `sim help`. Every failure is a raised script error (`CommandResult::raised`) and leaves the testbench unchanged.
- Numbers: `parse_sim_number` (decimal or exponent float, `t g meg k m u µ n p f` in any case with `meg` first, then only unit letters; NaN and infinities refused); lists are comma lists or script lists (`parse_sim_list`).
- State is `editor::EditorState::sim`. What only the command reads (analyses as typed, save mode, supplies, layout DUT options, sweeps, DOE, corner set, user corners, Monte Carlo, statistical parameters, the current-testbench mark) is `TestbenchExtras` (`hefesto/sim/cmd/testbench_state.hpp`), held by `Testbench::extras` as a shared immutable pointer (additive field of `deck.hpp`; deck forward-declares the type), so an undo snapshot of the testbench list costs a copy of the list only. `sim::Session` is unchanged.
- Persistence: each edit writes `simulations/<tb>/testbench.json` (nlohmann JSON: DUT, bindings, stimuli with the supply mark, extra lines, options, PDK, corner, sweeps, DOE, corner set, user corners, Monte Carlo, analyses as cards, save mode) and records one native undo event (`TestbenchUndo`) that swaps the whole testbench list and saves the restored files (layout-undo "Native undo events for Hefesto compound operations"; the dispatcher's post-command step makes it one step per command). `testbench delete` asks through `cmd::try_confirm` only when a prompt host is installed and deletes the testbench's file and its stored job ids.
- Jobs: the job manager is set up on the first `run` over `platform::WorkerHost` (`make_worker_engine`, the PDK roots as read-only roots); a host that cannot start workers makes `run` fail with `simulation engine unavailable: <reason>` (`SIM-CMD-009`). Pool: `physical_cores` from `std::thread::hardware_concurrency`; no platform service reports the physical memory, so the memory term is left out (open item). Each `sim` call polls the manager first. `run -wait` stores `result.raw`, `log.txt` (`O `/`E ` lines) and `deck.spice` under `sim/<job>/` (a write failure is the warning `SIM-CMD-015`). Plot names come from the scale vector (`tran1`, `ac1`, `noise1`, `op1`, `dc1`). Stored and imported jobs are read back from `sim/<job>/result.raw`; `import` names the job `<date>-<time>-import[-n]`.
- Engine: `sim engine` pairs; `version`, `features` and `osdi` are the pin's constants (`47-hefesto2`, `xspice,osdi,klu`, `psp103_nqs,r3_cmc,mosvar`) until the worker reports them. Additive `JobManager::set_user_limit`, `reset_engines` and `ids` (`SIM-ENGINE-040` while a job loads, runs or is paused).
- Run sets: `runset run` takes the selected corner set (if any), the sweeps in order of `add`, the DOE block and Monte Carlo (D14 order); without `-wait` every point is queued (`sim::execute`), with `-wait` a `RunSetRunner` runs it (windowed, Monte Carlo early stop). `run -all` and `corners run` run the selected corner set (default: the PDK's default set) as the only dimension; `corner sweep` defines the unnamed user set `sweep`. A run set without a selected corner uses the PDK's default corner (Monte Carlo needs a process corner). `corners matrix` reports `pass` for completed points until SIMMEAS supplies measurements and specs. Run sets live in `Session::run_sets`; `runset.json` storage is not written by the command yet.
- Model lines: until task 13.2, `sim/cmd/models.cpp` writes the bundled descriptor's model lines (sky130A/B `.lib .../libs.tech/combined/sky130.lib.spice <proc>`, gf180mcuC/D `.include .../design.ngspice` and `.lib .../sm141064.ngspice <mos>`, sg13g2 `.lib .../models/cornerMOSlv.lib <mos>`) when the file exists under a PDK root, which becomes `DeckContext::pdk_store`. Additive `Testbench::model_lines`: a spice source writes them after the `.param` lines, a raw deck right after its title.
- Viewer options: headless, `probe -selection`, `probe -device`, `view`, `cursor` and `annotate` fail with `sim <option>: requires a layout or waveform window` (`SIM-CMD-008`); `probe <net>` returns `v(<net>)`. With a display the same error stands until the waveform viewer (SHELL, task 17.2) attaches. `meas`, `spec`, `stats` (SIMMEAS, 15.4) and `opt` (M11) still answer `CORE-NOTIMPL-009`.
- Crafted-input limits (standing rule of 2026-11-25, both compat modes): a numeric word above 256 bytes is a bad number (`SIM-CMD-004`); a list above 100 000 items is refused before parsing (`SIM-CMD-010`); a testbench name must be one safe path component of at most 128 bytes (`SIM-CMD-005`; it names `simulations/<name>/`).
- Codes `SIM-CMD-001`..`015`. Tests: `tests/unit/sim/cmd/{sim_command,runset_cmd}_test.cpp` with an in-process fake engine; `check_requirement_coverage.py --capability simulation-command`: 8 of 8.
- Not done: the headless end of a script (wait for queued jobs, exit non-zero on a failed job) needs `sim::wait_for_jobs` called from `src/cli/app.cpp` (open item, M8 round 8 owns the file); the SIM-CMD golden cases; the layout and schematic circuit sources (task 13.4).

**Fuzzing.** `fuzz_sim_runset`: `point_deck()` over base decks with `.param`, `.lib`, `.option`, `.temp`, source and `.control` lines, with changes chosen by the input (parameter, temperature, supply, source, sky130 corner, Monte Carlo mode, statistical parameter); checks determinism, bounded growth and that only the title names the job. Eight seeds; 5000 local mutations replayed clean (no libFuzzer on the macOS host).

**Beta flow (task 20.2).** `run_beta.py --step simulate|extract|lvs` and CTests `e2e.beta.<pdk>.{simulate,extract,lvs}`. `simulate` runs `beta_tb.spice` as a raw deck through `sim` with the descriptor's model include and checks `tpd_hl`, `tpd_lh` and `tpd` in `sim/<job>/log.txt`; hefesto-cli starts `hefesto-simd` next to its own executable, so the step hard-links hefesto-cli, hefesto-simd and the adapter into `<work>/bin`, and skips (77) without them or without the `<pdk>-ngspice` set. `extract` runs `extract all` and `ext2spice lvs`; `lvs` compares the extracted netlist with `beta_inv.spice` through `lvs` and the PDK setup file. On macOS arm64, `extract` and `lvs` passed for the three PDKs (`Circuits match uniquely.`; the gf180mcu layout's widths, 1.2 µm and 0.8 µm, match the schematic's 1.22 µm and 0.82 µm within the setup file's tolerance); `simulate` skipped there (no local engine build).

## Risks / Trade-offs

- **R1. M7 and M8 slip.** Mitigation: R1–R3 need neither (D1), and their sources are SPICE files and decks. The layout and schematic sources come last.
- **R2. Spec gaps under the LVS clean room.** Mitigation: goldens first (G2-LVS). Spec issues go to the LVS spec team, with a turnaround target of one working day.
- **R3. Paraphrase in the algorithm specs.** Mitigation: they are reviewed first (D2). The NG-ALG and NG-RED goldens pin the behaviour independently of the wording.
- **R4. Simulation tolerance tuning.** Mitigation: `-ffp-contract=off`, then the SIM-XP cases re-tune the tolerances (Q-SIM-10). A case that needs a looser tolerance gets an approved deviation, never a silent change.
- **R5. Legal review changes Q-SIM-20.** The review runs before the Desktop Beta (task 20.1). Mitigation: the worker boundary stays. Only the link type of the adapter plugin and the library would change, and the editor is unaffected.
- **R6. IPC bandwidth for large results.** Mitigation: chunked frames now. Shared memory behind the same frames if `sim-bench` shows transfer dominating.
- **R7. Reference-run surprises (D-22).** If ngspice keeps the first `.param`, the sky130 `both` mode and the sweep overrides move to Q-SIMADV-3 (b) and the Q-SIMADV-9 fallback. Both are drafted.
- **R8. Desktop Beta scope.** Mitigation: the Beta checklist is fixed in R0 (Q-SIM-27), so the exit has no open-ended items.

## Migration Plan

No existing user data changes. Projects gain a `sim/` result folder and testbench files (`simulation-command` "Testbench persistence"). Projects without them open as before. Desktop installs gain `hefesto-simd` and `libngspice-hefesto`. If either is missing, simulation is unavailable and every other feature works.

## Open Questions

All four were answered (a) by the user on 2026-11-22 (G0, task 1.1):
- **OQ1: (a).** The spec changes were recorded as this change's `specs/` deltas and synced into the living specs at G0 (task 1.2). `openspec` 1.13 rejects `skip_specs: true` while delta files exist, so the synced delta files were removed from the change when `skip_specs: true` was set; the archive at exit (task 20.6) then applies nothing a second time.
- **OQ2: (a).** R0 and R1 start now; R2–R3 start once G0, G1 and each stream's G2 pass, in parallel with M7 and M8 implementation; R4 starts after their exits (G3, G4).
- **OQ3: (a).** DESIGN draws the LVS browser and waveform boards, including the run-set, corner and Monte Carlo views, before SHELL builds the screens.
- **OQ4: (a).** A MAPS workstream of the M7 and M8 owners adds `render_with_map` and `NetlistResult::names` after each exit, reviewed by LVSCMD and SIMDECK.

The options as drafted:

1. **How spec changes are recorded.**
   - (a) *Recommended:* as this change's `specs/` deltas, applied to the living specs when G0 passes and validated with `openspec validate --all --strict`.
   - (b) Follow the M7 and M8 precedent: edit the living specs directly after approval and set `skip_specs: true`.
   - (c) Both: deltas for review, then a direct edit.
2. **When M9 implementation starts relative to M7 and M8.**
   - (a) *Recommended:* R0 and R1 as soon as the plan is approved. R2–R3 once G0, G1 and each stream's G2 pass, in parallel with M7 and M8 implementation. R4 after their exits (G3, G4).
   - (b) Start everything after M8 exits.
   - (c) Start R1 only, and plan the rest again after M7 exits.
3. **Desktop scope.**
   - (a) *Recommended:* DESIGN draws the LVS browser and waveform boards before SHELL, covering the run-set, corner and Monte Carlo views.
   - (b) Minimal panels with no boards.
   - (c) LVS browser and viewer only, with the run-set views in M10.
4. **Who owns the M7 and M8 additive APIs (`render_with_map`, `NetlistResult::names`).**
   - (a) *Recommended:* a MAPS workstream staffed by the M7 and M8 owners after each exit, reviewed by LVSCMD and SIMDECK.
   - (b) M9's LVSCMD and SIMDECK edit `netlist/spice` and `schem/net` directly.
   - (c) Add them to M7 and M8 before their exits.

## Decisions this design depends on

| Decision (all approved 2026-11-22) | Approved option | Design sections it shapes |
|---|---|---|
| Q-LVS-30 LVS clean room (how the approved two-team requirement applies to netgen) | (a) M8 two-team process | D1, D2, D3, D19 |
| Q-SIM-20, D-28 (desktop) | (a) shared `libngspice-hefesto` behind the `hefesto-ngspice-adapter` plugin, loaded only by `hefesto-simd` in release builds; legal review before Beta | D2, D9 |
| Q-SIM-21 worker IPC | (a) `WorkerHost`, framed pipes | D9, D10, D18 |
| Q-SIM-22 in-process desktop | (a) developer builds only, through the same adapter plugin | D2, D9 |
| Q-SIM-26 D-28 timing | (a) desktop decided in R0 and reviewed before Beta, iPad before M14 | D2 |
| Q-SIM-11, D-25 fault recovery | replace the worker on desktop | D9 |
| Q-SIM-7, Q-SIM-23 ngspice pin, reference build | ngspice-47 (no CMake build in that tag) with a Hefesto-written CMake wrapper plus patches; patched reference with OpenVAF | D9, D19 |
| Q-LVS-31, -32, -33 | (a) | D4, D7, D16, D24 |
| Q-LVS-34, Q-SIMADV-13 threading, pool | (a) | D8, D10, D14 |
| Q-LVS-35, Q-SIM-28 performance | (a) | D21 |
| Q-LVS-36, Q-SIM-25 limits | configurable, the proposed defaults | D18 |
| Q-SIM-24 node naming | (a) naming forward, no `getnode` | D13 |
| Q-SIM-27 Beta sign-off | (a) three PDK flows, CI plus user; amended 2026-11-25: the `beta_inv` layout is drawn in Hefesto down to transistors, diffusion, poly, contacts and metal1, with no instance of the PDK cell | D19, D25 |
| Q-SCHEM-39 SCHEM-LVS-01 | (a) defer to M9 | D17, D19 |
| D-22, D-26, D-27 | reference runs | D11, D14, D19 |
| D-23 `mm_ok` | (a) simulation preparation adds it | D11 |
| D-24 `measured` retention | add it, default once measured | D14 |
| The 34 blocking Q-LVS, Q-SIM and Q-SIMADV entries | as `m9-decision-table.md` | D6–D16 |
| F1 statistical `.param` (approved 2026-11-25) | (a) upstream fix carried as patch `0005-stat-param-once-per-load.patch` in the engine and the capture image; engine version `47-hefesto2`; task 3.3 unblocked | D9, D14, D19 |
| F2 `setseed` and the `trnoise` pool (approved 2026-11-25) | patch 0004 kept (pool refilled by `setseed`, no `getpid` seed) | D9, D14 |
| Q-SIM-22 enforcement gap (approved 2026-11-25) | accepted until SIMD 5.4's release-configuration leg | D2, D9 |
| Worker count above the pool limit (approved 2026-11-25) | refused with `SIM-ENGINE-033` | D10, D14 |
| NGBUILD licence items (approved 2026-11-25) | `d_process` excluded; KLU, AMD, COLAMD, BTF, SuiteSparse_config licensed per file (`file_licenses`); cppduals (MPL-2.0) named in D2; OpenVAF built from source in CI for macOS arm64 (`ngspice.yml` job `openvaf`); the synced capture-image copy kept with its CI check | D2, D9, D19 |
| Q-LVS-36 addition (approved 2026-11-26, standing rule) | `LVS-READ-025` (65,536 include reads, 64 × the logical-line limit of included bytes); include depth counts the top file; device limit per netlist database | D18 |


**Review fixes (M9 R1 fix pass, branch `m9-round1`).** These amend the SIMENG, SIMD and LVSREAD notes above:
- Cancel: the adapter halts a cancelled run as it pauses one and reports `paused`, so `on_state(paused)` after `cancel` ends the job as `cancelled` with the partial vectors the server sent before the state; cancelling a job that is already `paused` (the adapter reports nothing) ends it at once with the vectors of the pause. A worker job no longer sits in `paused` with its worker held.
- Outcome: a job fails on any error-stream line that started with `Error` (`JobRecord::first_error`, kept even when the window of the last 50 error lines lost it, and also when the bounded event queue dropped it), and on a run that left no vectors (`SIM-ENGINE-037` "the run produced no plot"; the stricter "every analysis produced a plot" needs the plot count of the deck, which SIMDECK does not pass yet).
- Faults versus refusals: only errors other than `SIM-ENGINE-009` to `-011` are faults. A rejected deck (`-009`) fails the job with the refusal's first line and its error lines and keeps the engine; a rejected pause or resume (`-010`, `-011`, e.g. the run ended just before the pause) is returned to the caller and leaves the job alone. The cause of a fault is the engine's own diagnostic (first line; `WorkerEngine` keeps it), and the error lines are listed once, from the job record.
- Events carry the job's connection (a generation per job, not per engine), so a late line of an ended job never reaches the next job on that worker; a failed load or run applies the queued events before the job ends.
- Memory: `WorkerEngine` faults with `SIM-ENGINE-013` when the vectors of one run exceed `Limits::max_result_bytes` (default 4 GiB, the Q-SIM-25 default budget; each vector counts its values and 64 bytes); `JobRecord::log` keeps at most `kMaxJobLogBytes` (64 MiB) of text and counts later lines in `log_dropped`; the event queue holds at most 65536 line events between two `poll()` calls and posts a `dropped` count (with the first dropped `Error` line) instead of the rest. State events are not bounded by count (each comes from a worker frame and is applied in order); see the round report.
- `JobRecord::log` holds `LogLine {error, text}`, so `log.txt` can write `E ` and `O ` prefixes.
- Ordering: `WorkerEngine::set_callbacks` delivers the backlog under a delivery mutex the reader takes for every output line and state change, so no later line overtakes the backlog.
- Threading (as landed in R1; changed in M9 R2, branch `m9-round2-simcore`): R1's `poll()` ran the factory (the worker handshake, up to 10 s) and `Engine::load` (a large deck can take tens of seconds) on the owning thread. Since R2 each job starts on a loader thread of its worker slot: the factory when the slot has no engine, `set_callbacks`, `Engine::load` with the job's `LoadOptions` and `Engine::run`; the loader then posts a `started` event. `poll()` never waits for it: it keeps applying events and starting jobs on other workers, and joins the loader when `started` arrives. The engine's state events of the load are held back (at most 64, coalesced beyond that) and applied after `started`, so the D-25 fault policy is unchanged (a `failed` among them replaces the engine). While a job loads, pause and resume are refused (`SIM-ENGINE-035`) and `cancel()` returns at once: the loader skips `run` when it has not called it, else the run is cancelled when the loader ends; the job ends `cancelled` either way and a healthy engine is kept. The factory may run on several loader threads at once; the destructor waits for loads in progress. `poll_for(timeout)` waits for an event before polling, `loading()` counts the loads in flight. The state events of a worker are bounded by count (`kMaxQueuedStateEvents` = 4096 between two polls, then coalesced per connection; see "As landed (SIMENG, SIMDECK, SIMRES; M9 R2)").
- LVSREAD: `LVS-READ-025` also stops a read whose includes hold more than 64 times the logical-line limit in bytes (1 GiB by default), so a large file included many times below 65536 reads no longer lexes for hours. A failed `read_netlist` rolls the database back (its new cells, the cells of its file number as they were, the `.PARAM` table of that number, `next_file`), so a later read of the same file reads it again instead of returning a partial cell.
- CI: `engine-boundary-release` builds with warnings as errors; only `-Warray-bounds` stays a warning (the GCC 13 `-O3` report in `drc/rules/cif_catalog.cpp`, unchanged from main).

## As landed (LVSCORE, M9 R4)

Branch `m9-round4-lvscore`, LVS implementation team, never a netgen reader (Q-LVS-30 clean room: written from the living `lvs-*` specs, the `Resolution:` lines of `docs/decisions/open-questions/LVS.md`, the behavioural rows R3-7, R3-9 and R3-10 of `docs/decisions/m9-decision-table.md`, netgen's public manual and the black-box captures under `tests/golden/LVS/cases/*/expected/`). No contract change; all changes are inside `lvs/{read,setup,cmp,reduce,prop,hier,report}`.
- **R3-7 (approved 2026-11-28, option A).**
  - a: the NG-* captures show one property block per pair, so the row's condition (duplicated lines) did not hold and netgen's rule is implemented. `Comparison::State::checked` keeps the last `PairCheck` of each pair; a pair that passed is skipped, a failed one is checked again at each verification and its entry replaced, and the report is rebuilt from the entries in first-check order. Console lines are printed on a pair's first check only.
  - b: a parallel merge with series markers present encloses each device whose records hold one: `(` is prepended to its first record's `_tag`, `)` to the record after it, and a group at the end of the records stays open. In reconciliation a record joins in series only when its marker has no `(` or `)`, a leading marker keeps only `(`, and step 1 drops the `(` and the matching `)` of a group that no longer encloses a record joined in series. The exact marker text is not in the spec yet (asked of the LVS spec team).
  - c: in a series merge a device without records brings `{}` as the first device and `{_tag=+}` as the appended one; a parallel merge still brings `{M=1}`.
  - d: `(<flag>)` is 0 for tied together and 1 for no connects. No NG-PROP capture shows the no-connect value, so OI-4 stays open on that half.
  - e: `Circuit <n> instance <i> network:`, then per record its marker alone on a line and `  <key> = <value>` for each present value (M and S included).
  - f: ` <key> circuit1: <a>   <b>  (property type mismatch)`, an unresolved expression printed as `(unresolved expression)` (NG-PROP-08 pins the bytes); two expressions keep ` <key> (unresolved expressions.)`.
  - g: a group is sorted by the primary key, then each run of primary keys equal within tolerance of the run's first (|a−b| ≤ t for integers, |a−b|/|a+b| ≤ t for reals) is sorted by the secondary key. Both sorts are stable over exact three-way orders (Q-LVS-8).
  - h: of two port nets the one whose port comes first in the cell's port order survives, and the warning names the other port (NG-HIER-07); a zero-valued current source is removed without merging its nets.
  - i, j, k: `vsrc`/`isrc`/`vcvs`, model tokens ignored on those cards; the per-card `<kind>` words; `Error in SPICE file include: No file <f>` with the resolved path.
- **R3-10 g (approved 2026-11-28).** `M` models list `W L M`; the built-in `r` and `c` hold only `{value double 0.01}` (NG-READ-06 shows `c` too); a placeholder keeps `M` (integer, default 1) and every call to it adds the parameters it does not define yet as string properties without a default (round 4 fix pass: the first cut used the first call's values as defaults, dropped `M` and added keys only on the creating call); `model <c>` answers `subcircuit` for a placeholder whether or not automatic black-boxing is on (round 4 fix pass; the first cut answered `blackbox` with it on). Items a–d and f already followed the captures. Item e: `format` widths at or below zero stay rejected (Q-LVS-16 `Resolution:`); the NG-SET-13 entry of the LVS block of `tests/golden/deviations.toml` carries `decisions = ["Q-LVS-16"]` for `stdout.txt` and `comp.out`.
- **R3-9.** Kept as implemented; `lvs/cmp` does not expose its class partition yet, so NG-PIN-02 and NG-REP-04 still differ in fragment grouping.
- **Replay (task 3.7 LVS part, 12.1 NG-* replay).** Each compare attempt opens the pair's log with an empty line and `Cell <c> (<f>) disconnected node: <port>` per port of either cell that reaches no device pin (black-box pairs: the empty line, then the black-box message); the summary section lost its leading empty line; two cells without devices log no summary and `Circuit <c> contains no devices.` is console-only. A double quote directly after a letter or digit opens no quoted string (NG-REP-04). With these, 30 `comp.out`/`comp.json` outputs of 28 cases replay and are compared; `tools/golden/authoring/lvs_cases.py` (`COMP_DEFERRED`, `COMP_DECIDED`) keeps the other 26 deferred with reasons. The console streams and exit status of every case stay deferred (LVSCMD 12.1 and src/cli).
- **Behaviour no Q-row covers (standing rule, reported to the user):** the quote rule above and the dropped-port name in the zero-valued warning, both taken from captures.
- **Crafted-input limits.** None added.
- **Cognitive complexity.** Every function changed in `lvs/{read,setup,cmp,reduce,prop,hier,report}` is at most 15 (25 for the reader's card parser), measured with clang-tidy `readability-function-cognitive-complexity`; none is flagged irreducible.

## As landed (LVSFLOW, M9 R4)

Branch `m9-round4-lvsflow`, LVS implementation team, never a netgen reader (Q-LVS-30 roster rule for LVSCMD): written from the living `lvs-command` spec, decision R3-11 (approved 2026-11-28) and the round-3 open item O2. Contract changes, all additive:
- **`lvs::Session`** gained `layout_cells` (the layout cells each document's last run read; empty for a netlist-file run), `last_document` (the most recent completed run) and `host` (a non-owning `RunHost*`, nullptr headless). `LvsJob` gained `layout_cells`.
- **`lvs/cmd/run_host.hpp`** (new): `RunHost` (`run_started`, `run_progress` on the worker, `run_waiting` about every `wait_interval()` on the command thread, `run_ended`); the second-run rule `second_run(Session, FrontEnd)` → `start`, `refuse` (headless and core) or `confirm` (GUI), `busy_error` (LVS-CMD-008), `replace_question`, `answer_replace`; the layout edit hook `note_layout_edit(Session, cell)`; `chip_document(Session, cell)`. `view_model.hpp` gained `layout_chip(Session, cell, files)`.
- **`run_job`** keeps its signature. With a host it reports the start, each pair's progress (after the job's own callback) and the end, and while it waits it calls `run_waiting()` instead of blocking in `future.get()`; a host that throws is ignored, so the wait never ends before the task that refers to the job. It records `layout_cells` and `last_document` and clears the document from `changed`.

Behaviour:
- **R3-11, headless and core.** The `lvs` command refuses a second run while one is in progress with LVS-CMD-008 before it reads anything or resets the session, so the running run keeps its cancel flag and its headless status (regression test: the earlier code cleared the headless status and only `run_job` refused). Same in both netgen-compat modes (one test runs both).
- **R3-11, GUI.** `shell::LvsReplaceFlow` takes an `lvs` line entered while a run is in progress (the main window's `run_line`, before the command bar submits it): the dialog "Replace the running LVS run?" with "Replace" and the default "Keep running". Replace: the session's cancel flag is set, the line waits and the main window runs it on the first frame after the stopped run ended (`take_ready_line`); Keep running: nothing changes and the line is dropped, with a status message. A second confirmed line replaces the waiting one without a new question.
- **O2 (a), non-blocking entry.** `shell::LvsJobHost` is the window's `RunHost`: the run stays on the session's background executor; the command thread waits and pumps frames (`pump_script_frame`, a `ScriptInputBlock` while it draws) as `MaskJobHost` does, so the canvas, the Interrupt card and Ctrl-C stay live and no command runs meanwhile; the worker only reads the two circuits the command built, so the layout database is not touched (no DRC hold is needed, unlike the M5 emit worker). The canvas card shows `LVS <document> · <s> s` with `<k>/<n> <cell1> vs <cell2>` after `kLongRunning`, and `Stopping after the current pair` after Interrupt (which sets the session's cancel flag). Console lines typed meanwhile wait as behind a script (`set_external_busy`). So an `lvs` typed in the Console panel during a run waits and then runs instead of asking to replace the running run; the `lvs-command` spec carries this as an interim note under "Execution model" until the Console panel (SHELL/M8, `tcl_console.cpp`) routes `lvs` lines through `LvsShellLink::intercept`.
- **O2 (b), `LVS stale`.** `shell::LvsEditWatch`, called from the editor's post-command update handlers, treats a moved undo log mark (a new step, an undo, a redo, a cleared log) as an edit of the edit cell and calls `note_layout_edit`, which adds every document whose last run read that cell (its key or `layout_cells`) to `Session::changed`; a new run of the document clears it. A netlist-file run reads no layout cell, so only its input stamps make it stale. `editor_state.hpp` is untouched. Fix pass: the moved mark is coarser than "a layout edit": a step that changes no cell (a `sim` testbench edit, a box or selection change) also counts. This is latent while no run reads layout cells (`layout_cells` is never filled and only `lvs -layout` documents match a cell name); the exact signal needs the cells a step changed from the undo log (open item for the `layout-undo` owner: `UndoLog::changes_cell_since(const StepMark&, const db::CellDef&) const`, true when a step done or replayed since the mark holds an event that `references()` the cell), and LvsEditWatch switches to it when it exists. Approved 2026-12-04 (user delegated the pending sign-offs; decision table SO-1, option (A)); not implemented yet (task 12.4).
- **O2 (c), chip.** The top bar's M1 chip is the status chip of the layout in the current window (`layout_chip`): the run that read the cell, else the most recent run when it read no layout (a netlist-file run, until `lvs -layout` lands), else `LVS not run`; shapes: ● match, ■ mismatch and error, ▲ cancelled and stale, ◆ not run. Activating it to open the result browser waits for the browser (task 17.1 board).

Edits outside the LVS files, minimal: `main_window.cpp` (the chip, the `run_line` guard, the replacement line in `poll_background`, the edit hook in the update handler, the link's construction), `main_window.hpp` (one member and its include), `m4_managers_window.cpp` (console busy and the Interrupt card also cover the LVS job). Deferred: the result browser and cross-probe highlights (17.1 board), a typed console-panel `lvs` while a run is in progress still waits behind the run instead of asking (the console's held-line path has no hook; open item), the layout source and its `layout_cells` (task 11, M7 G3). Cognitive complexity (clang-tidy `readability-function-cognitive-complexity`): every new function in `lvs/cmd` and the shell's `lvs_*` files is at most 15; of the touched main-window functions, `build_top_bar` goes from 18 to 17 and `on_frame` stays at 23 (both above 15 on main already, not split here: that file belongs to other SHELL work).

## As landed (MAPS, LVS sources; M9 R5)

Branch `m9-round5-maps`. MAPS is the successor of the M7 and M8 owners for this round. The session is on the LVS implementation team (it never read netgen source, on disk or on the web) and on the M8 implementation team (it never read xschem source); `scripts/check_cleanroom.py` is clean.

Interfaces (additive after the milestone-1 push 08e5a954b):
- **`netlist/name_map.hpp`.** `NameMap {nets, devices, by_layout_name}`; `NetEntry {netlist_name, layout_name, hier_path, origin}` and `DeviceEntry {netlist_name, use_path, hier_path, origin}`, where `origin` is `std::monostate`, a `LayoutPoint {use_path, point, type}` or a `SchematicRef {schematic, schem::ObjectRef}`. Both vectors are sorted by (hier_path, netlist_name), the index by layout name. `hier_path` is the subcircuit whose section writes the name (empty for the top level and for every entry of a flat netlist); a `LayoutPoint` is in the coordinates of that cell (the rendered cell when empty), so a flat netlist's nets carry root coordinates with an empty use path, and its devices their instance path and a point in their own cell. `DeviceEntry::hier_path` and `LayoutPoint::type` are additions to the D4 contract. `make()`, `sort()`, `find_net(name, hier_path)`, `find_layout_name(s)`, `find_device(name, hier_path)`.
- **`netlist::spice::render_with_map`** (two overloads, as `render`) returns `RenderedNetlist {text, names}`. The writers fill a private `MapCollector` when one is passed (`write_flat_mapped`, `write_hier_mapped`, `write_run`'s new optional argument); `render()` and the command pass none. Net entries: every node the run named (nodeSpiceName), with the node's canonical name and its `efnode_loc` point and layer (`SpiceInput` now carries them from `extflat::FlatNode`). Device entries: the first word of every element line a device wrote (a resistor tee's `B` half included) and every subcircuit call of hierarchical output (no location). Parasitic `C`/`R` lines have no entry. `SpiceInput`/`InputNode`/`InputDevice` gained `location`, `layer`, `local_rect` (default-initialised).
- **`extract::RunRequest::check_tech_style`** (D16 open item): set by `ensure_extracted` only; a `.ext` whose `tech` or `style` header line differs from the current technology and extract style, or has none, is stale. `extract` (bare, incremental) keeps Magic's timestamp-only check in both magic-compat modes (test).
- **`schem::NetlistResult::names`**: see tasks.md 11.2. The map is built after the text (`finish_names`), from the levels' net naming (recorded in `connect`) and the element chunks (post-processed one by one, so a vector instance gives one entry per bit); its bus expansion takes from `names_budget_` (the environment's `bus_budget`, as the driver check's own budget), so the text and the run's Q-SCHEM-41 budget are untouched. With `hierarchy flat` the expanded bodies (`_<path>` names) are not mapped.
- **`lvs/cmd`** (`sources.cpp`, commands.hpp additions): `layout_circuit(editor, files, cell, settings, base)`, `schematic_circuit`, `layout_tree_cells`, `layout_references`. The 3-argument `layout_circuit` of the area contract now works (local disk).

Behaviour:
- **LVS layout side.** As tasks.md 12.2. Extraction (`ensure_extracted`) and netlisting run on the command thread: `prepare/extract/finish_run` take the database lock re-entrantly for the command thread, so running them on the LVS worker while the command thread waits would deadlock; the command thread is busy and edits wait, which keeps the database read-only during extraction. On the desktop this blocks frames during extraction (the comparison is non-blocking as before); a non-blocking extraction needs the M7 host split (`mask::ProgressHost`) and is an open item for SHELL.
- **References.** `layout_references` resolves a name in the map's top-level entries (exact, then case-insensitive), nets and pins as nets, devices by `location()`. `lvs::ReferenceResolver` passes no cell, so names inside subcircuit pairs are not scoped (open item for LVSHIER).
- **Name map points vs. probes.** `sim::LayoutPoint` has no layer, so `sim::node_name` at a map point on a non-well layer can name the well under it (seen on every sky130 cell: `VPB`/`VNB` for points on `li`/`m1`); the map carries the layer (`LayoutPoint::type`) for SIMDECK/SIMPROBE to use (open item for SIMPROBE).
- **Crafted-input limits.** None new: the map's bus expansion reuses the existing per-run size (Q-SCHEM-41) in a budget of its own; `layout_tree_cells` walks the hierarchy iteratively.
- **Reference-tool behaviour with no Q-row.** None (the staleness rule is design D16's, already in `lvs-command`).
- **Cognitive complexity** (clang-tidy `readability-function-cognitive-complexity`, threshold 15): no function of the changed files is above 15; the largest new ones are `NetlistRun::finish_names` (14) and `net_origins` (10).

## As landed (SIMDECK layout DUT; M9 R5)

Branch `m9-round5-simdeck` (task 13.4, layout half). Team: implementation team on neither LVS team; no netgen or xschem source was read.

- **Seam.** `sim/deck/layout_source.cpp` is the only file of sim/deck that reads the layout: `extract::ensure_extracted` (unless the testbench reuses its extraction; never `extract all`), `extresist::run_cell` in mode `rc`, `netlist::spice::render_with_map` and `sim::node_name`. It hands `sim/deck/layout_dut.cpp` a `DutNetlist` (text and the map's nets, one per subcircuit section). Everything else (settings, renames, the mismatch flag, the map, composition) is tested with a hand-built netlist.
- **Settings.** `simulation_settings` copies the user's `ext2spice` settings and overrides the ones "Layout DUT netlist generation" lists and the parasitic mode's `cthresh`/`extresist`; the session's settings never change.
- **Mode rc.** A cell of the DUT tree needs resistance extraction when its `.ext` is found (netlister search path, `extract path`, cell directory, current directory) and its `.res.ext` is missing or older. `extresist::run_cell` (additive entry in `extresist/command`; the command entry targets the box cell with magic-compat ON) runs on the DUT cell with Magic's default options for that run only.
- **Text.** The netlister's top-level `.end` is dropped. Case collisions (Q-SIM-6) are renamed per subcircuit, nodes and instances in separate namespaces, skipping generated names already in use; a renamed card loses its `+` continuations. D-23 (a): `mm_ok=1` is appended to `M`/`X` cards whose model is `sg13_*_nmos|pmos` without `mm_ok`, only in the Monte Carlo modes `mismatch` and `both`; the netlister's text is unchanged.
- **Map (D4).** Built instance by instance from the DUT (a depth-first walk of the `X` calls): `sim_name` is `xdut.` plus the lowercased renamed instance names and node name; DUT ports map to their bound testbench node (`nc_<port>` when unbound); `.global` names map to themselves once; ports of instantiated subcircuits get no entry. The point is the instance's use path (the call name without `X`, `|` read as `,`) plus the map entry's point; `layout_name` is `sim::node_name` there, never a netlist string; a missing point or a naming failure leaves it empty with `SIM-DECK-020`. In mode `rc`, section nodes `<net>.<suffix>` not in the map become rnode entries with the parent's layout name and point. Entries and visited instances are bounded by `DeckLimits::max_map_entries` (4 194 304, `SIM-DECK-022`; standing rule on crafted-input limits).
- **Additive API.** `DeckContext::magic_compat`, `PreparedDeck::dut` (for `Job::dut`), `DeckLimits::max_map_entries`, codes `SIM-DECK-018`..`022`. The shared hunk of `prepare()` calls `prepare_layout`; the schematic source still answers `CORE-NOTIMPL-009` (SCHEMSIM, task 16.1).
- **Assumption.** A map entry's `LayoutPoint::use_path` is read as relative to its section's cell; MAPS confirms when it fills the map.
- **Open.** The SIM-NET golden cases (GOLDEN 3.6); the MAPS fill of `render_with_map`; `JobManager::submit` copying `deck.dut` into `Job::dut`; `sim/cmd` passing the session's magic-compat into `DeckContext`.

## As landed (SIMPROBE; M9 R5)

Branch `m9-round5-simprobe`. Team: implementation team on neither LVS team (no netgen or xschem source read; `scripts/check_cleanroom.py` clean). Core view-model form only; the waveform viewer and the 2D/3D highlight are SHELL's (task 17.2).

**Job::dut (M10 3D round 8 open item, PR #152).** `JobOptions::dut` (additive, default empty) becomes `Job::dut` at submit. Every submit site of `sim/cmd` passes `sim::layout_dut(tb)` (the cell of a layout source, empty for schematic, spice and raw sources): `run` (`job_cmds.cpp`) and `runset rerun` (`runset_cmds.cpp`). The run-set library (`sim/runset`, SIMADV) builds its own `JobOptions` for points, so `launch` registers the run set's DUT with the additive `JobManager::set_run_set_dut(run_set_id, dut)`, and a point submitted without a DUT takes its run set's (`<run set id>-p<index>`). M10's `latest_finished_run` now binds only runs of the rendered cell once layout sources prepare (task 13.4).

**Job data for the probes and the feed (additive to `job.hpp`).**
- `Job::resistors`: `ResistorEdge {name, node1, node2, ohms, width_um, thickness_um}` read at submit by `sim::read_resistor_edges` when the deck has a net-name map: the `R` cards at the top level of the subcircuit the `Xdut` card instantiates (its last word that is not a parameter or `params:`), both nodes spice names of the map (net or rnode entries), the value a plain SPICE number (or `r=`), not zero; `w=` (metres) gives the width in µm. Continuations join, comments and `.control` blocks are skipped, nested definitions and testbench-level cards are not the DUT's. The thickness is never set yet (open item for SIMDECK: from the technology, or a `.res.ext`/map field).
- `Job::vectors`: a shared immutable copy of a completed job's vectors, so a `Job` copy (M10's `FinishedRun`) can be read on the overlay loader's thread. This doubles a completed result in memory (at most twice the result budget); sharing one buffer with `JobRecord::vectors` needs a type change of that public field (open item for SIMENG).

**3D feed (`OverlayFeed`).** Both datasets need a completed job (`SIM-PROBE-005`) with a net-name map (`SIM-PROBE-007`); values come from `Job::vectors` at `time`: an `op` plot (one point) ignores the time, otherwise linear interpolation on the first vector (the scale; either direction), a time outside it `SIM-PROBE-006` (never clamped), a complex plot `SIM-PROBE-012`. A node's vector is `simName` or `v(<simName>)`, case-insensitively. `voltages`: one value per net entry with a saved vector, in map order. `currents`: per `Job::resistors` edge whose two node vectors were saved, `I = (V1 − V2)/R` positive from node1 to node2, `net` the first node's layout name, `node1`/`node2` the entries' rnode names (a net entry: its layout name), `linear_density = |I|·1e3 / w` (mA/µm) only with a width and `volumetric_density = |I|·1e3/(w·t)` (mA/µm²) only with a width and a thickness. The two `CORE-NOTIMPL-009` stubs are gone.

**Probes, highlighting, operating point.** `probe_vectors(Job, ProbeTarget)` and `probe()` (the TraceId is the vector's index in the plot until the viewer keeps traces): layout nets per "Probing a layout net" (`SIM-PROBE-008` for a window rooted at another cell than the job's DUT, `resolve_probe` with `selected_node_predicate`, `SIM-PROBE-009` not saved, step 5 without a map); device currents list the `@<letter>.xdut.<path>[<param>]` vectors (a wrapper subcircuit `x...`: `@<c>.xdut.<path>.<primitive>[...]`; a raw deck's top-level `@<device>[...]`), else `SIM-PROBE-010`. Schematic-net probes still answer `CORE-NOTIMPL-009` (task 16, SCHEMSIM). `trace_highlight(Job, vector)` gives the DUT cell, the net's layout name and the points of its entries (net, then rnodes), or the warning `SIM-PROBE-011`. `op_annotations(Job, time)` gives view-only labels (`format_op_voltage`: 3 significant digits and an SI prefix, `1.20V`, `650mV`); nothing is written to a cell or file (Magic's IRSIM `RSIM=` labels are not reproduced).

**Codes.** `SIM-PROBE-005`..`012` (`docs/diagnostics/codes/sim.md`).

**Spec.** `simulation-ui-and-crossprobe`: the feed's read rules in "Data feed to 3D overlays" and scenarios "Time outside the plot", "Segment without a width", "Window rooted at another cell", "Probe of a raw deck's net", "Device current not saved", "Current trace has no layout net" (no heading renamed). Behaviours no Q-row covers, implemented with the native choice and proposed to the user: a time outside the scale is an error, not clamped; complex plots have no overlay values; vector names match `simName` or `v(<simName>)` case-insensitively; resistor edges are the DUT subcircuit's `R` cards between map nodes and name their nodes by rnode; device-current matching for wrappers and raw decks; `format_op_voltage` prefixes (ASCII `u` for micro).

**Limits.** No new crafted-input limit: the deck read at submit is bounded by the prepared-deck cap (256 MiB) and runs in linear time; the vector index is built per call in linear time.

**Not done.** The SIM-UI golden cases (not authored), probes of a real layout DUT (SIMDECK 13.4's map), the viewer, cross-probe highlight and "offer to save and run again" (17.2). Task 14.2 stays unticked.

## As landed (SCHEMSIM; M9 R5)

Branch `m9-round5-schemsim`, M8 implementation team, xschem clean room (no xschem or netgen source read, on disk or on the web; specs and committed captures only; `scripts/check_cleanroom.py` clean). Task 16.1 and the schematic-source part of 13.4.

- **`schematic <file>` source.** `sim::prepare` (SIMDECK's `deck.cpp`, one hunk: the combined not-implemented check becomes a layout branch that keeps `CORE-NOTIMPL-009` and a schematic branch) calls `prepare_schematic` (`src/core/src/sim/deck/schematic_source.{hpp,cpp}`, internal). The file (relative to `DeckContext::base_dir`) is the open document of that path in `editor->schem`, with its unsaved edits, else it is read through `DeckContext::files` (SIM-DECK-001 when it cannot be; SIM-DECK-013 without an editor or file system). `schem::build_deck` netlists it with the session's search path over `DeckContext::files` (`hier` mode, control blocks translated, paths resolved, the Q-SCHEM-53 driver-check rule: SCHEM-SIM-004 for any other netlist error). The deck then becomes a `Kind::raw` testbench (name, pdk, corner, model lines and extras kept; `allow_control` on, since "Control block translation" allows `.control` for this source) and goes through `sim::prepare` again, so validation, sanitisation, limits and delivery are the raw path's; the deck's own diagnostics come first in `PreparedDeck::diagnostics`. `PreparedDeck::names` stays empty (schematic probes use `schem::vector_name`); the deck's capture points (`DeckCapture`) are not carried into the job (no field for them in `PreparedDeck`; open item for SIMDECK/SIMENG with task 16.2).
- **`schematic simulate [-wait] [-corner <name>]`** (`schem/cmd/commands.cpp`; `schem/sim/simulate.{hpp,cpp}`): the deck is built as `schematic deck` builds it (session netlist environment, Tcl bridge, PDK root; its warnings emitted), prepared with `prepare_schematic_deck` (PDK store: the root under which every absolute `.lib` file lies, else the first), and submitted to `editor.sim.jobs` (job `<date>-<time>-<file stem>-<corner|default>`, added to `stored_jobs`). With `-wait`: the call polls until the job ends, stores `sim/<id>/{log.txt,deck.spice,result.raw}` as `sim run -wait` does, and raises SCHEM-SIM-005 when the job did not complete. The job manager is set up on first use exactly as `sim`'s `Call::jobs()` does (duplicated; open item for SIMCMD).
- **Launchers.** `simulate` (mapped to `schematic simulate`) and `xschem simulate` now run, so they are no longer skipped with SCHEM-SIM-003 (reworded: unsupported commands and `xschem annotate_op` until 16.2). `schem/tcl/permission.cpp` is unchanged: its mapping already forwards both. Errors of `xschem raw_read` stop a launcher like any Tcl error.
- **`xschem simulate`, `raw`, `raw_read`, `raw_clear`** (`schem/cmd/xschem_command.cpp`; `schem/sim/raw_data.{hpp,cpp}`): the loaded results are one plot kept per interpreter (`XschemState::raw`). `xschem simulate [<callback>]` runs `schematic simulate -wait`, loads `sim/<id>/result.raw` and evaluates the callback at the global level; result: the job id. `raw_read <file> [<type>]` reads the file (absolute; else netlist folder, then document folder) through `sim::parse_raw` with the 4 GiB raw import limit, the first plot of the analysis `<type>` when given. Query formats as `schematic-command` now states (datasets split where the scale reverses direction). SCHEM-SIM-006 for read and query failures.
- **Behaviours no Q-row covers (standing rule; proposed rows, reported to the user):** the spec names the `xschem raw` queries and `xschem simulate`/`raw_read` but not their results, and the xschem captures with results loaded (task 3.9) do not exist, so Hefesto's formats above apply in both modes of `xschem-compat` until the M8 spec team pins xschem's: `xschem simulate` waits and returns the job id and loads the results; `raw_read` returns empty and raises on a missing file; `raw loaded` is 0 when loaded; the dataset rule; real parts for complex vectors; a vector query with nothing loaded raises.
- **Crafted-input limits.** None new: `raw_read` uses the existing raw import limit (`sim::kMaxRawImportBytes`, 4 GiB) and the result budget of `parse_raw`; the deck uses the existing deck limits.
- **Not done (16.1 stays unticked).** SCHEM-SIM-01 as re-captured in task 3.9 does not exist. "Simulate an IHP testbench" skips while the raw path refuses IHP `dc_lv_nmos`'s deck: its analyses are only inside `.control` (SIM-DECK-008) and its `.include dc_lv_nmos.save` and relative `.lib cornerMOSlv.lib mos_tt` name no file (SIM-DECK-001, SIM-DECK-016); open items for SIMDECK. `sim dut schematic <file>` netlists without the Tcl bridge (`tcleval` values give `?`): `DeckContext` has no way to reach the session's Tcl environment (open item). Operating-point annotation, graphs and cross-probing stay with 16.2, schematic-driven LVS with 16.3.
- **Cognitive complexity.** Every new or changed function is at most 15 (clang-tidy `readability-function-cognitive-complexity`); none is flagged irreducible.

## As landed (fix pass of M9 R5; review of PR #155)

Branch `m9-round5`. Team: implementation team on neither LVS team; no netgen or xschem source read (`scripts/check_cleanroom.py` clean). Decision rows: `docs/decisions/m9-decision-table.md` R5-7.

- **Rnode map in linear time.** `layout_dut.cpp` indexes the `<net>.<suffix>` words of each subcircuit by parent net while reading them (a set for duplicates); `add_rnodes` looks the net up directly. 4000 nets of 20 rnodes took 94 s in a debug build, 2.8 s now (test "Mode rc maps many rnodes without a quadratic search").
- **Extraction request.** `DeckContext::extraction` (additive, `std::shared_ptr<const extract::RunRequest>`) carries the `extract` command's subtree loader, session clock and `$NAME` variable lookup; `Call::prepare_deck` fills it, `layout_source.cpp` passes it to `ensure_extracted`. The LVS layout side now also sets the variable lookup.
- **Mode rc freshness.** Only the DUT cell and subcells with ports (the cells `extresist` writes a `.res.ext` for with its default options) are checked, so a portless subcell no longer makes every preparation re-run `extresist`. A cell whose `extresist` input cannot be read still never gets a file, so it is re-run each time (rare; open item for SIMDECK if it shows up on PDK cells).
- **Session netlist environment.** `hefesto/schem/cmd/session_environment.hpp` (new, additive): `schem::session_environment(ctx, session)` gives the environment `schematic netlist`/`deck` use; `query_options.cpp`'s `in_session_environment` now goes through it (same behaviour). `DeckContext::schematic_environment` and `lvs::schematic_circuit(..., environment)` take it, so `sim dut schematic` and the LVS `.sch` side evaluate `tcleval` values, resolve `$PDK_ROOT` and honour the Interrupt. The IHP testbench's SIM-DECK-001/-016 refusals are not caused by the missing PDK root: `schematic simulate` already netlisted in the session's environment and is refused the same way (its `.include dc_lv_nmos.save` names no file, its `.lib` is relative).
- **`xschem simulate`.** `stored_result_path(session, id)` uses the result store root; `schem::Session::last_simulation_result` (additive) is the file `schematic simulate -wait` stored, empty when none was; see R5-7 (a).
- **`Job::dut`.** `submit` takes `JobOptions::dut`, else `PreparedDeck::dut`; `JobManager::set_run_set_dut` and the session lookup by testbench name are removed (a re-run point is tagged with its deck's cell, never the testbench's current one).
- **Overlay node lookup.** `NetNameMap::find_dut_node` (additive) returns the DUT subcircuit's own entry of a spice name (`xdut.<name>`, or a port/global/ground); `read_resistor_edges` and `OverlayFeed` use it, so an edge never takes a node of an instance below the DUT.
- **Spec.** `lvs-command` "Layout netlist from extraction" (tech/style staleness re-extracts the cell alone; scenario "One cell written under another technology"); `simulation-netlist-preparation` "Layout DUT netlist generation" (scenario "Unread subcell of the DUT") and "Parasitic modes" (scenario "Subcell without ports in mode rc"); `simulation-ui-and-crossprobe` "Data feed to 3D overlays" (scenarios "Node name repeated in an instance", "Re-run point after the DUT changed"); `schematic-simulation-integration` "Schematic circuit source" (scenario "tcleval value in a schematic source") and "Schematic-driven LVS command"; `schematic-command` `xschem simulate` row.
- **Finding 4 (magic-compat in deck preparation).** The integration change stands. The review's example does not differ by mode: `sim::node_name` keeps the preferred of all of a node's name labels (SimGetNodeName's loop, equal shapes broken by the greater string), so label order never changes `layout_name`; the test "The map's layout name does not depend on the label order" runs both modes. The mode reaches extraction-side behaviour only through `extresist` in mode `rc` (rnode numbering, Q-NETLIST-72), which the exttest technology (no resistance classes) cannot exercise; no in-repo fixture shows a difference.
- **Open items for other owners (additive edits outside this round's areas, reviewed).** M7 (EXTRACT/EXTRESIST): `extresist::run_cell` in `extresist/command/{command.hpp,run.cpp}` (SIMDECK, R5) and the `run.hpp` comment of `ensure_extracted`. M8 (CMD): `schem/cmd/session_environment.hpp` and its definition in `query_options.cpp`, `schem::Session::last_simulation_result`. M10 (SHELL/3D): integration's edits of `tests/unit/shell/view3d_models_test.cpp` and `view3d_field_fixture_main.cpp` (they expect `SIM-PROBE-007` for a run without a net-name map, as `OverlayFeed` now answers).
- **Cognitive complexity.** Every new or changed function is at most 15 (clang-tidy `readability-function-cognitive-complexity`).

## As landed (DECIDE, M9 R6)

Branch `m9-round6-decide`, LVS spec team (Q-LVS-30; read netgen only through pinned raw web fetches at `93dcda14`, nothing saved; never edits `src/core/**/lvs/**`, `tests/unit/lvs/**`, `tests/golden/LVS/**` inputs or `tools/golden/authoring/lvs_cases.py`). Docs only; no code, test or golden input changed.

- **Task 3.8, LVS part.** The capture-fixed `comp.out` and JSON texts (Q-LVS-2 set sections, Q-LVS-13 naming and escaping) are scenarios under existing headings of `lvs-reports` and `lvs-comparison-algorithm`, from the 75 committed NG-* captures. The SIM parts stay open, so 3.8 is not ticked.
- **Round-4 items for the spec team** (decision table R4-6, tasks 3.7/3.8 notes): written as spec text where the spec was silent; where it said otherwise, raised as R6-1 to R6-8 (decision table "Round 6 (2026-11-30)"), with the spec text kept and "not yet specified" where it would have to choose.
- **Contract notes for the LVS implementation team** (implement from the specs and captures, ON copies netgen, OFF the intended thing; not from this note):
  - `lvs-netlist-input` "Quotes": a double quote after a letter or digit opens a quoted string when a partner quote follows on the line; only an unpartnered quote changes nothing. The round-4 rule (no string after a letter or digit) gives the same result for NG-REP-04 but differs for `p=x"1 + 2"`.
  - `lvs-reports` "JSON file": `.json` is appended to a log name without `.`, and strings get full JSON escaping, in both modes (Q-LVS-13 `Resolution:`); NG-REP-04's `comp.json` is a decision deviation. Property values in JSON use `%g` with no leading exponent zeros (`1e-6`).
  - `lvs-reports` "Subcircuit summary section": a compare attempt where either circuit holds no devices writes no summary and no `Netlists …` line; `Cell <c> (<f>) disconnected node: <port>` lines come between the empty line and the heading.
  - `lvs-property-matching` "When properties are checked": the property-error result is the one remembered during verification; the report check prints only its own failures, so a pair can fail with no line printed.
  - `lvs-hierarchy`: the placeholder warning once per placeholder cell (NG-PDK-01's `comp.out` deferral can be lifted once the code follows); proxy-pin names; the `-noflatten` syntax; `Verify:  cell <file> …` for a top pair without devices names circuit 2's file.
  - `lvs-setup-file` "property topology and derive": only keys that are properties of interest of the class are used.
  - `lvs-command` "LVS status chip": the interim rule until `lvs -layout` is now spec text (it matches the LVSFLOW round-4 `layout_chip`).
- **Still with the user personally:** the roster attestation, the outside reviewer of the licensing mapping table, the Desktop Beta sign-off (20.5), R4-1 to R4-4, the `UndoLog::changes_cell_since` addition (approved 2026-12-04, SO-1), and the new R6-1 to R6-8.

## As landed (LVSREAD/LVSSETUP, M9 R6)

LVS implementation team (Q-LVS-30 clean room: written from the `lvs-*` specs, the `Resolution:` lines of
`open-questions/LVS.md`, the decision table, netgen's public manual and the black-box captures under
`tests/golden/LVS/cases/*/expected/`; no netgen or xschem source was read).

- **Readers (task 6.3).** `read_netlist` dispatches by format to `lvs/read/verilog_reader` (Verilog),
  `sim_reader` (`.sim`) and `ext_reader` (`.ext`; `ext` and `extflat` read alike) through the private
  `lvs/read/readers.hpp`; `CORE-NOTIMPL-009` is gone from `lvs/read`. A failed read rolls back as before.
- **Verilog.** The preprocessor of `verilog_lexer` turns the file into one token vector; the parser reads
  module by module (ANSI and non-ANSI ports with ranges, net and variable declarations, `assign` and
  net-declaration assignments as aliases, `parameter` (cell property, string type, default as written) and
  `localparam`, instances with named, positional, `.name` and `.*` connections, generate `for` (named blocks
  prefix `label[i].`, unnamed ones `genblk<n>[i].`) and generate `if`). Instances are bound after the whole
  file is read, so a forward reference binds to its definition; a class no read defines becomes a
  placeholder (class module) with ports from the connection names (`name[w-1]` ... `name[0]` for a wider
  connection) or numbered `1` ... `k` for positional ones. Connections are LSB aligned per port; literals
  connect to nets `1'b0`, `1'b1`, `1'bx`, `1'bz`. Aliases are merged at the end (`read::merge_nets`: a port's
  net survives, else the first-created net). Procedural blocks, `primitive`, `specify`, `function`, `task`
  and `case` are skipped; anything else unsupported is skipped with `LVS-READ-027`. Every cell the reader
  defines is flagged `verilog`. A Verilog placeholder later defined in SPICE is replaced by pin name with
  `LVS-READ-026`. Spec-silent choices (for the LVS spec team): instance names are the Verilog names (no
  `<class>:` prefix); literal net names; placeholder port naming; positional `#()` overrides map to the
  class's non-`M` properties in order; a module instanced inside itself is skipped with a warning (SPICE
  stops the read); instance arrays are skipped.
- **Limits (standing rule of 2026-11-25, both modes, `LVS-READ-028`).** `ReadLimits::bus_width` 1048576
  bits per range, replication or literal; `elaborated_bits` 16777216 nets and connection bits per read;
  `generate_iterations` 16777216 per read; `nesting` 64 (expressions, blocks, generate constructs, macro
  expansions). Includes and macro expansions share the `LVS-READ-025` caps. Each is lowerable and capped at
  twice its default (`LVS-READ-022`).
- **`.sim`.** The record table of the spec; `| units: s` scales length and width by s x 1e-8; `c` in fF;
  instance names `<type>@<x>,<y>` with a position, else `<type>:<k>` (spec-silent). Unknown records:
  `LVS-READ-029`.
- **`.ext` (Q-LVS-1, both modes).** `device` records create nothing; `fet` records of nfet, pfet, ecap, bnpn,
  zpolyResistor make the `.sim` primitives; `cap` makes `c` (attofarads); `equiv`/`merge` join nets; `use`
  reads `<def>.ext` next to the file and flattens it with names prefixed `<id>/` (arrayed uses skipped),
  counted against the include depth and the `LVS-READ-025` caps.
- **Compat rows proposed to the user (standing rule; ON copies the capture, OFF the intended thing).**
  R6-10 (NG-READ-01): ON, a Verilog read after a case-insensitive SPICE read is case-insensitive and prints
  netgen's warning; OFF, Verilog is always case-sensitive. R6-11 (NG-NAME-03): ON, the binary-input test does
  not count bytes of well-formed UTF-8 sequences; OFF, the spec rule. R6-12 (NG-SET-09): ON, the name-only
  pin-list form of `equate classes` keeps B's pin names; OFF renames them to A's. R6-13 (NG-PROP-11): ON,
  `property derive` applies only to a cell that declares both keys; OFF derives from any instance carrying
  them.
- **Fixes.** The missing-include warning names the file as the line writes it (R3-7 k), not the resolved
  path. Setup `flatten` evaluates copied expressions with the flattened instance's parameters
  (lvs-hierarchy "Flattening semantics" item 4).
- **Goldens.** NG-PROP-11 `comp.out` replays (its `COMP_DEFERRED` entry removed). NG-NAME-02 differs only in
  the `disconnected node` lines netgen omits for Verilog cells (lvs/hier); NG-NAME-03 only in the high-byte
  case fold that Q-LVS-3 decided to fix; NG-PIN-04 and NG-SET-09 in lvs/hier pin matching and the Q-LVS-11
  pre-match flatten. Fuzz target `fuzz_lvs_verilog` (10 seeds; its 10-minute run is CI's).

## As landed (LVSCORE, M9 R6)

Branch `m9-round6-lvscore`, LVS implementation team, never a netgen reader (Q-LVS-30 clean room: written from the living `lvs-*` specs, the `Resolution:` lines of `docs/decisions/open-questions/LVS.md`, the behavioural rows of `docs/decisions/m9-decision-table.md` and the black-box captures under `tests/golden/LVS/cases/*/expected/`).

Contract changes, all additive:
- **`Comparison::illegal_net_classes()` / `illegal_device_classes()`** (R3-9): the classes the mismatch reports list, in class order, as `PartitionClass {first, second}` (NetId or instance index per circuit, in vertex order): every class with unequal counts or marked illegal, every class holding more than one vertex of a circuit, and every net class with a net on a device of an illegal class (NG-HIER-07 lists the matched nets of a mismatched device; NG-PIN-05 lists no matched device next to an illegal net class). Empty unless the pair is a mismatch. `verify` with `-list` also fills `VerifyOutput::bad_net_classes` / `bad_element_classes`, so `lvs/hier/fragments.cpp` writes one mismatch class per class without a change to `run.cpp` (its `matching` argument is no longer read).
- **`CompareOptions::equated`** (`std::vector<EquatedClass>`, Q-LVS-29): side-aware `equate classes` declarations. The second class takes the first's identity (the first-named may be circuit 2's); both take `identity` when `-unique` set one; an entry naming one circuit twice, or with a wildcard, is ignored. It is applied after `equated_classes`, which is now side-aware too (only the circuit-2 class is renamed; regression test, both modes). Not yet wired: `RunOptions` has no field for it, so the setup's `SetupState::equated` reaches the comparison only once LVSFLOW adds `RunOptions::equated` and copies it into `CompareOptions` (open item; `apply_setup` then maps `setup.equated`).

Behaviour (no Q-row covers these; netgen-compat ON copies the captures, OFF does the intended thing; one test per mode; proposed rows for the user):
- **Refinement next to illegal classes.** ON: a pin whose neighbour is in an illegal class adds nothing to a key or to the Q-LVS-4 signature, so a class reached only through illegal classes is not split (NG-PIN-02, NG-REP-04 and NG-RED-03 keep their 2:2 net class; NG-PIN-05 still refines through its legal devices). OFF: the spec's coarsest equitable refinement.
- **Verdict before arbitrary pairing.** ON: the verdict line is the value after the name stages, so `Netlists match with 1 symmetry.` is printed when only arbitrary pairing resolves the rest (NG-ALG-04); the pair is still resolved and its result is a unique match. OFF: the verdict after arbitrary pairing.

Spec conformance (both modes): the topology markers follow the round-4 spec text of lvs-device-reduction. In a series merge only the second device's first record is marked and one separate `_tag` = `)` is inserted per unclosed `(` of the first device (the as-landed code marked every record); in a parallel merge the group markers of "Parallel combination" step 4 replace the R3-7 b markers as first landed. Markers are separate `_tag` properties; `prop` builds a record's topology string from every `_tag`, front first. Cost: the survivor's front markers of a parallel group are buffered and inserted once, and the series pass keeps each instance's `(`/`)` balance, so both stay linear (200 000 marked fingers: 1.1 s; the 1M-finger test: 2.2 s).

Golden replay: NG-ALG-04's `comp.out` replays (its `COMP_DEFERRED` entry is removed); NG-PIN-02's mismatch classes compare equal, its remaining differences are LVSFLOW's (a trailing blank row in the device report, `Port matching may fail to disambiguate symmetries.`, the pin table of a failed top cell); NG-HIER-08 moved from 1333.33 to 400 against netgen's 4000, and NG-RED-04 and NG-PROP-06 still differ (spec text pending). Crafted-input limits: none added. Cognitive complexity (clang-tidy): every changed function is at most 15 (`refine` 13); none flagged.

## As landed (LVSFLOW, M9 R6)

Branch `m9-round6-lvsflow`, LVS implementation team (Q-LVS-30 clean room; netgen source never read). Sources: the living `lvs-*` specs, the `Resolution:` lines of `open-questions/LVS.md`, and the NG-* captures, including eight Hefesto-authored cases captured in this round (NG-HIER-10..13, NG-PIN-07..09, NG-PROP-12; golden-capture runs 46467964752 and 46475473633, fresh-image verify run 46536547955). Contract changes, additive: `flatten_instances` takes `instance_parameters` (default true); new code `LVS-HIER-007`.

Behaviour (no Q-row covers these: netgen-compat ON copies the capture, OFF does the intended thing; each one is a proposed decision row):
- **Pre-match heuristic 1 (Q-LVS-11)** holds vacuously when the class has no child classes, so a class pair of empty subcircuits is flattened in both cells (NG-PROP-10, NG-SET-08). Both modes.
- **Top pair with no elements.** With netgen-compat ON the verdict is `Verify:  cell <file> has no elements and/or nodes.  Not checked.`, naming circuit 2's netlist file, which netgen's current cell is after the reads (NG-PROP-10, NG-SET-08). OFF keeps lvs/cmp's text, which names the cell.
- **Pair that is not equivalent.** `Netlists do not match.` is followed by `Port matching may fail to disambiguate symmetries.`, and a mismatch report with no fragments is not written (NG-PIN-05, NG-HIER-11, NG-HIER-12, NG-PIN-07). Both modes: this is the spec's exact text, which the captures complete.
- **Black-boxed pair.** It is pin-matched as two placeholders (no partition), so it gets the placeholder warning (NG-HIER-11, NG-PIN-07). The warning is written once per circuit with netgen-compat ON (NG-PDK-01, NG-HIER-11, NG-PIN-07), once per pair with it OFF.
- **Failed-subcell list.** netgen-compat ON writes `<name>\"(<f>)\"`, backslashes and quotes included (NG-HIER-11, NG-PIN-07); OFF writes `<name>(<f>)` as the spec says. `LvsResult::failed_subcells` keeps `<name>(<f>)` in both modes.
- **`-noflatten` entries.** With netgen-compat ON an entry that matches a cell only as a pattern ends the run with `LVS-HIER-007` `No such cell or bad file number!` before any pair is compared (NG-HIER-10: `{nand.*}`); an entry that matches nothing is ignored (NG-HIER-12: `{and2}`, so the match is anchored). OFF: the anchored pattern applies, as the spec says.
- **Flattening and instance parameters.** With netgen-compat ON the expressions of a flattened subcircuit are evaluated with its own defaults (NG-HIER-13: `v='w*2'` of `sub w=1` called with `w=3` gives 2); OFF with the instance's parameters, as the spec's "Flattening semantics" step 4 says.
- **Pin matching.** An unpaired circuit-2 port whose net has a circuit-1 partner shows `(no pin, node is <net1>)`, and its circuit-1 proxy goes on that net (NG-PIN-09); an unpaired disconnected circuit-2 port is always listed as `(no matching pin)` and alters the pins only on the top pair (NG-PIN-03); the pin a proxy adds to each instance sits on a new parent net `dummy_<n>`, n being the parent's net count before it (NG-PIN-08, NG-PIN-09). Both modes.

Not done here (other areas; reasons in `lvs_cases.py` `COMP_DEFERRED`): the pin table of a pair that is not equivalent needs lvs/cmp's class partition (NG-HIER-12, NG-PIN-02, -05); NG-HIER-07 (lvs/reduce removes only the zero-valued device, netgen leaves the cell empty), NG-HIER-13's `cutoff=0%` (lvs/setup `property add`), NG-PIN-08 (lvs/cmp symmetry message), NG-PIN-09 and NG-PROP-12 (lvs/prop pin-connection check text), NG-REP-02/-03 `comp.json` property values (lvs/hier/fragments.cpp). Cognitive complexity (clang-tidy): every function of `lvs/hier` is at most 15.

## As landed (INTEGRATION, M9 R6)

Branch `m9-round6` merges `m9-round6-decide`, `-lvsread`, `-lvscore` and `-lvsflow` (INTEGRATION reads no netgen or xschem source). Additions, each with a regression test that fails without it:

- `RunOptions::equated` (typed `EquatedClass` entries) is passed to `CompareOptions::equated` in the per-pair flow, and `apply_setup` copies `SetupState::equated` (one additive line in `lvs/cmd/lvs_command.cpp`), so the Q-LVS-29 `-unique` identity reaches the comparison.
- `log_disconnected_ports` skips cells flagged `verilog` with netgen-compat ON (NG-NAME-02, NG-PIN-04; proposed row R6-26).
- `fragments.cpp` `value_of` (structured outputs: `comp.json` and the list result): numeric properties include `real` and `integer`; doubles are written `%g` without leading exponent zeros; `M` is the sum of the device's records' `M` (default per record), so a merged pair gives `2` (lvs-reports "JSON file"; NG-REP-02, -03).
- Proposed rows of the code workstreams are recorded as R6-10 to R6-26 and the Verilog limits as R6-9 (decision table "Round 6 integration records"); the LVSREAD comments and test names follow the new numbers.

## As landed (SIMLAYOUT; M9 R7)

Branch `m9-round7-simlayout`; team: either (neither LVS team; no netgen or xschem source read). Tasks 13.4 (layout half) and 14.2; the three gaps M10 3D PR #160's end-to-end test `tests/unit/view3d/overlay/sim_run_field_test.cpp` recorded.

- **Overlay resistors in the netlister's map (MAPS interface, additive).** `netlist::NameMap::resistors` (`ResistorEntry {netlist_name, hier_path, node1, node2}`, write order, never sorted) lists each explicit `.res.ext` resistor the flat writer writes (`write_resists`, `FlatWriter::collect_resistor`); `render_with_map` returns them. Collecting never changes the text: `render()` output is byte-identical, with or without `extresist`, in both `magic-compat` modes, and the resistor lines stay Magic's (no `w=`).
- **Segment geometry (`sim::segment_sizes`, `sim/probe/segment.cpp`).** The `.res.ext` overlay keeps no `rr_width` or layer, so the width is measured on the layout at preparation: east-west when the two rnode points differ at least as much in x as in y, else north-south; the conductor is the net's tile of a non-contact type with a resistance class that overlaps the points' span along the direction the most (ties: nearest across, then search order); the width is its extent across, the thickness the style's `heights[type].thickness` (none when zero), both times µm per internal unit (`grid.lambda × cif scale / (grid.internal × expander) / 100`, as `measure`). The net is found once per parent net (one connectivity search, with the first resistor's other end as an `also_on` point). The result goes into `sim::NetNameMap` as `ResistorSegment {name, width_um, thickness_um}` by the card name the deck writes (case-collision renames applied); `read_resistor_edges` takes a card's width from it when the card has no `w=`, and its thickness always. On NL-RES-01's `wire` every resistor is 0.2 µm wide (2 units of metal1) and 0.05 µm thick.
- **Rnodes the netlister lists as nets.** `DutNetlist::resistors` (from the map) mark the rnodes: in mode `rc` a net `<parent>.<suffix>` of a section that ends a resistor of that section is an rnode of `<parent>`. With a `<parent>` entry its rnodes take the parent's layout name and point (as before); when `extresist` killed `<parent>`, the group is named once at the first rnode's point and each rnode keeps its own point. The text-only path (dotted words the map does not list) is unchanged.
- **Naming on the right paint.** `sim::LayoutSelection` gained `type` (a tile type name; the `.ext` layer from `netlist::LayoutPoint::type`, now carried in `DutNet::type`) and `also_on` (points the node must reach; the next two rnodes of a killed net). `find_selected_net` takes the first paint at the point of that type whose node reaches every `also_on` point; otherwise the first plane's paint, as before (so `node_name` callers without a hint are unchanged). `LayoutBackend::layout_name` takes a `NodeHint`; `LayoutBackend::segments` is new (unset: no geometry).
- **Values of a killed net.** `OverlayFeed::voltages` and `op_annotations` give one value per layout net: its net entry's, or for a net with only rnode entries its first rnode's (`probe_detail::net_value_entry`).
- **Tests.** `tests/unit/sim/deck/layout_rc_test.cpp` (real layout, both modes: widths and thickness, rnode entries, names off the well, probes, device current, highlighting, op labels, feed), `layout_dut_test.cpp` (fake backend: rnode classification, layer hint, segment plumbing, `.global` one entry), `tests/unit/sim/probe/segment_test.cpp`, `overlay_feed_test.cpp` (segment from the map, killed-net voltage, vector-name forms), `tests/unit/netlist/spice/extresist_map_test.cpp` (map resistors, text identical); `sim_run_field_test.cpp` expectations now `out.t0`..`out.t3` as rnodes of `out`, net names `out`/`VDD`, densities present and colored prisms. "Mode rc maps many rnodes without a quadratic search" skips under TSan (`HEFESTO_SKIP_UNDER_TSAN`) and bounds with `hefesto::test::kLinearTimeBound`.
- **Spec.** `simulation-netlist-preparation` "Net name map" (as implemented M9 R7; scenarios "Rnodes of a net extresist killed", "Node inside a well", "Global net", "Net the naming rule cannot name"), "Layout DUT netlist generation" ("Reuse warning without a staleness check"), "Parasitic modes" ("Resistance extraction runs on the DUT cell"), "Case-collision handling" ("Instance names that differ only in case"), "sg13g2 mismatch flag" ("Mismatch flag by model name and mode"): R5-2 (a)-(f). `simulation-ui-and-crossprobe` "Data feed to 3D overlays" (as implemented M9 R7; "Segment width measured on the layout", "AC plot has no overlay values", "Vector named in either form"), "Probing a layout net" (selected paint's type), "Probing device currents" ("Device current inside a PDK wrapper", "Device current of a raw deck"), "Operating-point annotation" ("Microvolt label", "Label of a net extresist killed"): R5-3 (a)-(f).
- **Proposed rows (no Q-row covers them; native choice in both modes, the reference tools have no such feed):** R7-SIMLAYOUT-1 the segment width measured on the layout (alternative: `extresist` keeps `rr_width` and the layer for the netlister, an EXTRESIST change); R7-SIMLAYOUT-2 rnodes recognised as ends of `.res.ext` resistors, a killed net's rnodes named at the first rnode with the next two as `also_on`, each keeping its own point; R7-SIMLAYOUT-3 names taken on the netlister's layer (`.ext` node type), else the first plane; R7-SIMLAYOUT-4 a killed net's voltage, op label and probe from its first rnode by name; R7-SIMLAYOUT-5 the thickness is the style's even when defaulted (no `height` line), none when zero. No new crafted-input limits.
- **Open.** The testbench's `extresist` options field (`sim/cmd/testbench_state.hpp`, SIMCORE); exact `extresist` widths would need `extresist` to keep the geometry (EXTRESIST); SIM-NET and SIM-UI golden cases (GOLDEN, task 3.6); 13.4 and 14.2 stay unticked.

## As landed (SIMCORE; M9 R7)

Branch `m9-round7-simcore`. Team: neither LVS team ("either"; the simulation specs come from ngspice; no netgen or xschem source was read, on disk or on the web; `scripts/check_cleanroom.py` clean). Tasks 13.1–13.3 and 14.1; none ticked, because the SIM-NET, SIM-RES, SIM-RUN and SIM-CMD golden cases are not authored yet (GOLDEN, tasks 3.6/3.7).

**Model descriptors (task 13.2).** `ModelDescriptor::load` (`src/core/src/sim/deck/descriptor.cpp`) gives the bundled descriptors of sky130A/B, gf180mcuC/D and sg13g2 (also `ihp-sg13g2`): variant folder, model root (`libs.tech/combined`, `libs.tech/ngspice`, `libs.tech/ngspice/models`), model-line templates (`ModelLine`: the `.include` files, then one `.lib` per section variable of the corner table), model files, corner names and default corner, init commands (`set ngbehavior=hsa`, `hs`, `hsa`; no `ng_nomodcheck`, Q-SIM-8 Verified (b)), OSDI modules (sg13g2: the six of Q-SIMADV-5), version `hefesto-bundled-1`, and the corner table itself (`std::optional<CornerTable> corner_table`, filled from `bundled_corner_table()`). The table types moved unchanged from `hefesto/sim/runset/corners.hpp` to `hefesto/sim/corner_table.hpp` (the runset header includes it; nothing else in `sim/runset` changed). `model_lines_at(descriptor, files, root, corner)` writes the lines of the always-used variables with quoted paths below `<root>/<variant>/<model root>`, empty when a file is missing; `sim/cmd/models.cpp` is now a loop over the PDK roots around it (same deck text as R4). `engine_init_commands` is what the job manager sends: the descriptor's commands without `set ngbehavior=` lines, then `set ngbehavior=<descriptor value or hsa>` exactly once, so a raw deck with no PDK now gets `hsa` ("PDK initialisation commands"; it got nothing before). `check_descriptor_commands` refuses a command other than `set`, `unset`, `option` (`SIM-DECK-026`). `sim::prepare` puts the descriptor of the testbench's PDK in `PreparedDeck::descriptor` for every source (an unknown name: the name only, no error).

**Model library resolution and the R5 open items (task 13.1).**
- `.include` and `.lib <file> <section>` files resolve as "Model library resolution" orders: `$PDK_ROOT` is the PDK store and `$PDKPATH` the PDK's folder in it; any other leading `$VAR` is `SIM-DECK-023` `Unresolved variable $VAR in <file>` (the environment is never read); a relative file is taken next to its including file when it exists there, else from the descriptor's model folder (without a PDK: the model folder of each bundled descriptor present in the store, R7-SIMCORE-3), else from `DeckContext::project_dir` (additive). A reference found nowhere keeps the old behaviour (`SIM-DECK-001` `File not found: …`, or `SIM-DECK-016` for a `.lib` outside the store): the spec's rule-7 text `Cannot find included file <f> (from <file>)` is not used for those (R7-SIMCORE-8).
- A schematic source's deck (`DeckContext::schematic_source`, additive; `prepare` sets it for `Kind::schematic`) comments out a reference found nowhere as `* hefesto unresolved: <line>` with the warning `SIM-DECK-024` (R7-SIMCORE-2, the recommended option of the R5 integration item). `schematic simulate` calls `prepare_schematic_deck` directly and gets it once SCHEMSIM sets the flag there.
- An analysis command (`op`, `dc`, `ac`, `tran`, `noise`, `tf`, `pz`, `sp`, `pss`, `disto`) inside a `.control` section the deck keeps counts as the deck's analysis (R7-SIMCORE-1). It applies to every deck whose sections are kept (schematic sources, and raw or spice decks with `allowControl`), because ngspice runs those commands for any of them.
- The `sim` command sets `DeckContext::project_dir` to the project folder (the process's working folder, as the `schematic` commands make paths absolute) and uses it as `base_dir` for a schematic source, so a relative `sim dut schematic w/tb.sch` has absolute document and symbol folders, which the schematic netlister needs (R7-SIMCORE-4). Spice and raw sources keep `base_dir` empty (project-relative), so in-memory file systems keep working.
- The interim `.lib` rule stays: library files are not inlined, a `.lib` file must lie below the PDK store, and a deck with a `.lib` line skips the undefined-subcircuit check. Descriptor `.include` lines of a spice source are composed after inlining and are not inlined (absolute paths in the store).

**Results and job store (task 13.3).** `hefesto/sim/result/job_json.hpp`: `render_job_json` writes the keys of "Result storage" in order (`pdk` `{name, version}` or null; `started`/`finished` by `iso8601_local`, local time with `+hh:mm`; `plots` with `type` = the plot name's analysis, `title` = the deck title, `scale`, and each vector's name, display name, type and complex flag; `netMap` the map entries or null; `platform` from the build target). `JobRecord::started`/`finished` (additive) are stamped when a job enters `preparing` and a final state. `sim::store_job` (`src/core/src/sim/cmd/job_store.cpp`) writes `deck.spice`, `log.txt`, `result.raw` and `job.json` under `<result root>/<id>/`; a failed write is `SIM-CMD-015`. The folder stays `sim/<job>/` (design D12, SIMCMD R4, `schematic simulate`, the Beta flow); "Result storage" says `simulations/<testbench>/<job-id>/` (R7-SIMCORE-6, for the user). `ProgressThrottle` (`progress.hpp`, `kProgressInterval` 100 ms): the first update, then one per 100 ms, and always the final one; for the views of task 17.2. Checked and unchanged: saved-vector modes, streaming budget and `partial` (R3), raw read/write, CSV, import cap, `fuzz_sim_raw`. `Job::vectors` still copies `JobRecord::vectors` (sharing needs a public type change).

**Command (task 14.1).** `src/cli/app.cpp`: `sim::wait_for_jobs(editor_.sim)` after the script; the fallback exit status is `kExitFailure` when a job failed. Public in `hefesto/sim/cmd/commands.hpp`: `job_manager(ctx, session)` (the R4 `Call::jobs` set-up), `result_store(ctx, session)`, `store_job(ctx, session, id, deck)`; `Call::jobs`/`results` delegate. `kEngineVersion` and `plot_name` are shared inside `sim/cmd`.

**PLATFORM/SIMD open item.** Already done in R3: `tests/unit/platform/fake_adapter.cpp` streams every point through the ABI-2 `on_data`, and `worker_host_simd_test.cpp` "Streamed points reach on_data through the worker, scale first and decimated" checks it; it passes on this branch. The round-2 open item at the top of `tasks.md` is stale.

**Tests.** `tests/unit/sim/deck/deck_test.cpp` (12 new cases), `tests/unit/sim/engine/job_manager_test.cpp` (2), `worker_engine_test.cpp` ("Vector chunks are assembled bit for bit in point order"), `tests/unit/sim/result/{job_json_test.cpp (new), result_test.cpp}`, `tests/unit/sim/cmd/job_store_test.cpp` (new); `tests/unit/sim/scaffold_test.cpp` no longer pins the `ModelDescriptor::load` stub. `fuzz_sim_deck` also prepares each deck as a schematic source with the PDK store and project folder set. Coverage (`--classes exact,behavioral,native`): `simulation-analyses-and-results` 13/13, `simulation-command` 8/8, `simulation-netlist-preparation` 16/16. No new crafted-input limit. Codes `SIM-DECK-023`..`026`. Every new or changed function is at cognitive complexity 15 or below (clang-tidy).

## As landed (SCHEMSIM; M9 R7)

Branch `m9-round7-schemsim`. Team: M8 implementation team under the xschem clean room, never a netgen reader: no xschem or netgen source read, on disk or on the web; the specs, the committed captures and the public headers only (`scripts/check_cleanroom.py` clean). Tasks 16.2 and 16.3 as far as their prerequisites allow; neither is ticked (tasks.md).

- **Captures (R5 open item).** `PreparedDeck::captures` (additive, `std::vector<schem::DeckCapture>`; `deck.hpp` now includes `hefesto/schem/sim/deck.hpp` for the type) holds the schematic deck's capture points in deck order; `prepare_schematic_deck` fills it. `schematic simulate` (moved to `schem/cmd/sim_options.cpp`) builds its deck with `build_deck` in the session environment instead of taking `schematic deck`'s text, which had lost the captures. The job runner acting on `echo hefesto-capture <n>` is SIMENG's (open item).
- **Operating-point annotation** (`schem/sim/annotate.hpp`): `op_values` picks point 0 of an `op` plot or the point nearest to cursor B; `spice_get_text` resolves `spice_get_voltage`, `(<net>)`, `diff_voltage`, `current`, `current(<dev>)`, `current_<param>[(<dev>)]`, `node <expr> [<unit>]` and `#<n>:spice_get_voltage` with `format_engineering` (`ev_precision` digits), `0.0` on `0`/`GND`, `-` for an unsaved vector, nothing before results; `spice_get_scope` gives an instance's device name (path, `spiceprefix`, name), its inside prefix and its pin nets through `vector_name`. State: `schem::Session::annotation` (additive, `shared_ptr<const OpValues>`; the struct's members belong to their workstreams). `schematic annotate on [<job>]|off` reads the job's stored result (default: the last `simulate -wait` result, else the newest stored job); `xschem annotate_op` uses the loaded results when they are an `op` plot, else `schematic annotate on`; no results raise SCHEM-SIM-006 (a launcher stops, as for `raw_read`).
- **Waveform cross-probing** (`schem/sim/crossprobe.hpp`, `schematic probe`): trace names `v(<vector name>)` for nets, `i(<device>)` for other instances; `schematic_net_vectors` (for the schematic branch of `sim::probe_vectors`), `device_current_vectors`, and `vector_net` (trace to level and net through `LevelNamesAt`, `level_names` of a document).
- **Embedded graphs** (`schem/sim/graph.hpp`): `is_graph_box`, `graph_nodes`, `graph_model` over the loaded results (sim_type and rawfile filters, labels, colours, datasets); drawing is the desktop's.
- **Results interchange:** `write_raw_results` (binary or ASCII ngspice raw through `sim::render_raw`, deterministic date); import is `xschem raw_read`.
- **Schematic to layout cross-probing** (16.3): `schematic_to_layout` / `layout_to_schematic` through the schematic side's `NameMap` (wire, label or instance of a level's file), an `LvsPartnerLookup`, and the layout side's `NameMap`; `pin_partners(LvsResult)` uses `PairReport::pins` (circuit 2's pins in circuit 1's order). SCHEM-SIM-007 (warning) for no counterpart.
- **Per-mode switch.** `raw_formats(bool xschem_compat)` is the one place where the task 3.9 captures may make `xschem raw` differ for ON (R5-4 (c), approved 2026-12-01 as interim); both modes give Hefesto's formats now. Annotation, probes and graphs have no mode difference yet; their outputs are re-checked against the 3.9 captures.
- **Decisions approved 2026-12-01 (scenarios and tests):** R5-4 (a) `schematic-command` "xschem simulate loads the stored result"; (b) "raw_read keeps the loaded results on failure"; (c) "Raw query formats in both modes" (interim); (d) "Simulate with a corner label"; (e) `schematic-simulation-integration` "Unreadable raw file stops the launcher"; R5-7 (a) "xschem simulate without a stored result".
- **Behaviours no Q-row covers (standing rule; proposed rows R7-SCHEMSIM-1 to -6, reported to the user; the same in both modes until the 3.9 captures):** (1) the `spice_get_*` vector lookup and texts above; (2) probe trace names and trace-to-net matching; (3) graph filters and defaults; (4) `schematic annotate` sources and refusals (a non-`op` plot without cursor B raises); (5) `xschem annotate_op` takes no argument, prefers loaded `op` results and raises with none; (6) cross-probing pairs only pins until the LVS result records name pairs, SCHEM-SIM-007 a warning.
- **Limits.** No new crafted-input limit: raw files keep the 4 GiB import limit and the result budget of `parse_raw`; graph, annotation and cross-probe work is linear in the loaded vectors and the name maps.
- **Open items for other owners.** SIMPROBE: the schematic branch of `sim::probe_vectors` (`src/core/src/sim/probe/probe.cpp`). SYMLIB: route `spice_get_*` tokens through `spice_get_text` (`TextTokenContext`) and make the `ngspice::` procedures read the loaded results. LVSCMD: name pairs of matched nets and devices in `PairReport`; `lvs_ignore` on the `.sch` side. SIMENG: act on `PreparedDeck::captures`. CMD (M8): review of the additive `schem::Session::annotation` and of `sim_options.cpp` in `schem/cmd/sources.cmake`.
- **Cognitive complexity.** Every new or changed function is at most 15 (clang-tidy `readability-function-cognitive-complexity`); `pin_partners` was split to get there; none is flagged irreducible.

## As landed (GOLDEN/DECIDE; M9 R7)

Branch `m9-round7-golden`; SIM golden authoring ("either" team) and the M8 spec team's xschem spec side for task 3.9 (xschem consulted only by pinned raw web fetches; no netgen source read; no `src/**` edits).

- **SIM cases (task 3.6).** `tools/golden/authoring/sim_cases.py` writes the 53 cases of `tests/golden/SIM/CASES.md` with tool `ngspice`: a shell driver runs the image's reference ngspice (47-hefesto2) in batch mode, one process per deck, with a `.spiceinit` holding the engine's fixed commands, the descriptor's init commands and `setseed 1`; reference decks are the Hefesto decks plus a control block that writes each plot and echoes the compared values. Outputs are files only (raw files under `raw-tolerance`, `values.csv` under `meas-table:value=1e-3/1e-12`, ngspice messages and exit statuses, Magic DUT netlists and console), so the replay compares what `sim export`/`sim vector` write rather than two different consoles. Layout DUTs use the restest inverter of `rescmd_cases.py` (and `buf`, two instances) netlisted by Magic with the forced settings. The PDK model trees are the `*-ngspice` sets, now `[[external]]` sources (`goldenlib/external.py` `PDK_SETS`). Deferrals: the D19 iPadOS cases and legs to M14 (whole cases, or the `ipados-*` output of SIM-ENG-01 and -13 through `deferred_outputs`), every other case to M9 with its reason (block "SIM deferrals" of `deviations.toml`).
- **SCHEM-SIM (task 3.9).** `schem_cases.py` `sim_specs()` re-authors SCHEM-SIM-01/02 with results loaded and adds SCHEM-SIM-04..10: xschem netlists (or places PDK symbols with `xschem instance` and labels), the image's ngspice simulates with the PDK init and models, and a second xschem pass loads the results and prints the texts as shown (`xschem translate`, then xschem's `tclpropeval2`). The new outputs are deferred to M9 until task 16.2; SCHEM-SIM-01's deck stays compared.
- **Decisions.** R5-2, R5-3, R5-4, R5-7 (a), (b) recorded in the open-questions files (Q-SIM-29, -30, Q-SCHEM-80, -81, Q-LVS-32 amendment). The captures differ from R5-4 (c) and R5-7 (a) as implemented; the differences are R7-GOLDEN-1 to -3 of the decision table, for SCHEMSIM's next round.
- **Not done here.** The 40 SIMADV cases (15.x round); the SIM spec texts of task 3.8 (owned by the SIM spec workstreams this round; written as open items); SCHEM-SIM-05..07 testbenches that save the annotators' vectors.

## Round 7 decisions of 2026-12-02

The user approved every round-7 recommendation (decision table "User decisions of 2026-12-02"). R7-SIMLAYOUT-1 to -5, R7-SIMCORE-1 to -5 and -7, and R7-SCHEMSIM-1 to -6 stand as implemented. R7-SIMCORE-6 and -8 amend the spec to the implementation: jobs are stored in `sim/<job-id>/` (`simulation-analyses-and-results` "Result storage", design D12), and a file no rule finds in a deck that is not a schematic source fails with `SIM-DECK-001` `File not found: <path> (<file>:<line>)` (`simulation-netlist-preparation` rule 7, scenario "Raw deck with a file found nowhere"). R7-GOLDEN-1 to -3 make `xschem-compat` ON copy the task 3.9 captures of `xschem raw_read`, `xschem simulate` and `xschem raw` through `raw_formats(bool)` and the launcher paths; that work is the next SCHEMSIM round's, and both modes keep the OFF behaviour until it lands.

## As landed (round 7 fix pass, 2026-12-02)

Branch `m9-round7` (PR #163), from the round's review. Team: neither LVS team; no netgen or xschem source read (Magic's `resis/` read for the rnode suffixes).

- **Approved 2026-12-02.** R7-SCHEMSIM-1 to -6 are approved (the "proposed rows R7-SCHEMSIM-1 to -6, reported to the user" note of "As landed (SCHEMSIM; M9 R7)" is superseded), as are R7-SIMCORE-6 and R7-GOLDEN-1 to -3. R7-GOLDEN-1 to -3 are not implemented: both `xschem-compat` modes still give the OFF behaviour (open item, next SCHEMSIM round).
- **Result storage.** A job is stored when it reaches a final state, with or without `-wait`: `sim::keep_for_store` keeps the prepared deck in `Session::unstored`, and `sim::store_finished_jobs` stores the jobs that ended, from every `sim` call (after its poll), `schematic simulate` and `sim::wait_for_jobs` (which cannot report a failed write). Run-set points are not kept here (run-set storage, 15.1). `job.json` is dumped with invalid UTF-8 replaced (U+FFFD), as `diag/format.cpp` does.
- **Ownership.** The `src/cli/app.cpp` change of SIMCORE is reverted; calling `sim::wait_for_jobs` at the end of a headless script stays M8's open item (exact lines in tasks.md 14.1).
- **Rnodes.** Only `extresist`'s suffixes (`.t<n>`, `.n<n>`, `.r<n>`) make a node `<net>.<suffix>` an rnode (proposed row R7-SIMLAYOUT-6), in the DUT text scan, in the netlister's net list and in the segment grouping.
- **Segment widths.** `segment_sizes` indexes the net's conducting tiles in a uniform grid (about one cell per tile, at most 4 cells and 8 listings per tile on average) and searches the conductor among the tiles that meet the segment's closed bounding box widened across it by a margin of 0, 1, 2, 4, ... units up to the segment's length, stopping at the first margin whose best tile overlaps the whole span (proposed row R7-SIMLAYOUT-8; before, a tile at any distance across could be picked, a scan of every tile per segment; NL-RES-01's rnodes sit on device terminals 2 to 3 units beside the wire, so the box must reach across). The net search lists a tile once per visit; the index keeps each tile once (first in search order). The search stops after `kSegmentSearchLimit` = 10 000 000 steps (a cell or a listing) per net; the segments left have no width (R7-SIMLAYOUT-7, standing rule of 2026-11-25).
- **Graphs.** A `dataset` that is not finite or is outside the `int` range takes the default -1.
- **Deck resolution.** `$PDK_ROOT`/`$PDKPATH` without a PDK store fail with `SIM-DECK-023` `Unresolved variable $<VAR> in <file>: no PDK store`.
- **Golden reasons.** `tools/golden/authoring/sim_cases.py` reads "the reference vectors replay once there is a Hefesto-side writer of the compared files: ..." (14 cases regenerated in `tests/golden/deviations.toml`).
- **Open items.** `check_descriptor_commands` is not called by any production path (the PDK import must call it); the 14.1 replay driver (`sim export`, a `values.csv`/`exit.csv` writer, `hefesto-simd` beside `hefesto-cli`) that every SIM case waits for; commands or callers for `graph_model`, `write_raw_results`, `schematic_to_layout` and `vector_net`; R7-GOLDEN-1 to -3.
## As landed (DECIDE, M9 R8)

Branch `m9-round8-decide`, LVS spec team (Q-LVS-30; read netgen only through pinned raw web fetches at `93dcda14`, nothing saved; never edits `src/core/**/lvs/**`, `tests/unit/lvs/**`, `tests/golden/LVS/**` inputs or `tools/golden/authoring/lvs_cases.py`). Docs only; no code, test or golden input changed.

- **Decisions recorded.** The user's decisions of 2026-12-01 carry `- Resolution:` lines in the decision table (R4-1 to R4-4, R6-1 to R6-8, the R6-10 to R6-26 block, R6-28) and amendment lines in `LVS.md` (Q-LVS-2, -3, -11, -13). New proposed rows: R8-1 (a failed read takes no file number), R8-2 (the `cells` bins-used count), R8-3 (merged-network value for uncaptured shapes, ON), R8-4 (unpaired circuit-2 pins of a placeholder pair listed twice, ON).
- **Task 3.8, LVS part.** Approved rows are spec text under existing headings (decision table "Round 8 spec changes"). The LVSCORE round-8 cases were captured (run 46793954631) and their texts are scenarios (decision table "Round 8 capture texts"); R6-3, R6-5 and R6-7 are settled, R6-28's ON value is not (NG-REP-06 had no property error).
- **Contract notes for the LVS implementation team** (implement from the specs and captures, one regression test per mode where the modes differ; not from this note):
  - `lvs-netlist-input` "SPICE lexical structure": the binary check reads only the first token of an unknown card, both modes, before the `Ignoring line` warning, and never in a `readlib` read; every byte above 0x7F counts (the R6-11 UTF-8 exemption goes).
  - `lvs-netlist-input` "Format selection": with ON a read detected by its first character leaves one file number unused before its own (NG-READ-01: 5, then 7); OFF takes the next free number; a failed read takes none (R8-1, proposed).
  - `lvs-netlist-input` "SPICE primitive device cards": `$[name]` is the model name `$[name]` with ON, `name` with OFF.
  - `lvs-setup-file` "Cell reference syntax": `-current` is the top cell of the netlist read last (a setup-file `readnet`/`readlib` included), both modes.
  - `lvs-setup-file` "Query and output commands available to setup files": `readnet`/`readlib` run during setup through the run's sandboxed file service with their top-level messages and results; `writenet` keeps its current refusal text; `cells` printed form: header with `<n>` over the whole database (primitives included), `<u>` = min(`<n>`, 1000), `<r>` with `%.2f` (`0.00` when empty), then `Cell: <name> (instanced <k> times)` for subcircuit and module cells of the selected netlists in read order. `<k>` does not count instances made of a placeholder before its definition (NG-READ-03 `res2`: 0).
  - `lvs-setup-file` "equate classes": OFF keeps the implemented renaming/renumbering; ON keeps B's names, pairs the lists element by element and reorders B's ports to A's positions, so pin rows read `<A pin> | <B pin> **Mismatch**` with `altered to match` (NG-SET-14 to -16); black boxes keep NG-SET-09's table.
  - `lvs-setup-file`: `permute default` prints `No such pin <p> in model <c>` (stdout) for a class lacking a pin; in the parallel direction the later of `add`/`par` for a key wins across calls (NG-SET-17, -18).
  - `lvs-comparison-algorithm` "Forced equivalences": in a setup file `equate nodes` prints `Cell has no nodes.` and `equate elements` `Equate elements:  cell <e1> and/or <e2> has no elements.` on stderr, with no Tcl error (NG-ALG-08).
  - `lvs-reports`: disconnected-node lines come before merge lines (NG-HIER-16).
  - `lvs-hierarchy`: `Pins <a> and <b> are shorted` names the later port first (NG-HIER-17); with ON an unpaired circuit-2 pin of a placeholder pair is listed twice (R8-4, proposed).
  - `lvs-property-matching` "Value types and promotion": a string in the type-mismatch line is printed in double quotes (NG-READ-14).
  - `lvs-device-reduction` "Zero-valued device removal": ON skips the port-to-port removal in circuit 2 only (no warning, no removal); OFF applies the circuit-1 rule to both circuits. Only the zero-valued device is removed in both modes; NG-HIER-07 `comp.out` stays a deviation (R6-25).
  - `lvs-property-matching` "Pin-associated properties": ON, the verification-time check does not apply the associated-pin swap (the report check still does); OFF applies it in both checks.
  - `lvs-property-matching` "Series/parallel network reconciliation": ON compares a merged network that cannot be paired record by record as one value: the par rule over every record against a single-record partner (NG-PROP-13 to -15, NG-RED-07), the sum over every record against a series chain (NG-HIER-08); other shapes per R8-3 (proposed). OFF reduces electrically, innermost group first. NG-RED-04 shape: ON property errors without detail lines, OFF a clean match.
  - `lvs-hierarchy` "Black boxes and flattening prohibitions": ON keeps R6-21's `LVS-HIER-007` for a pattern-only entry and otherwise prohibits the first match in read order, checking pairs by plain string; OFF prohibits every anchored match and checks pairs with the same pattern.
  - `lvs-reports` "JSON file": OFF sums `M` over parallel-group records only (a series chain counts once); ON keeps the sum over all records until NG-REP-06 is captured.
- **Still with the user personally:** the clean-room roster attestation, the outside reviewer of the licensing mapping table, the Desktop Beta sign-off (20.5), the `UndoLog::changes_cell_since` addition (approved 2026-12-04, SO-1); plus the proposed R8-1 to R8-4.

## As landed (LVSREAD/LVSSETUP, M9 R8)

Branch `m9-round8-lvsread`, LVS implementation team (Q-LVS-30 clean room: written from the living `lvs-*` specs, the `Resolution:` lines of `open-questions/LVS.md`, the rows of the decision table approved by the user on 2026-12-01, netgen's public manual and the black-box captures under `tests/golden/LVS/cases/*/expected/`; no netgen or xschem source was read).

Rows implemented (one test per mode where the modes differ, both modes otherwise):
- **R4-1 (A), both modes.** `-current` names the top cell (`LoadedFile::top`) of the netlist read last: circuit 2's last file before any setup read (circuit 2 is read after circuit 1), then each setup `readnet`/`readlib`, whatever the compared circuits are. `Runtime::current_` replaces the circuit-2 rule.
- **R4-2 (B), both modes.** `readnet [<format>] <file> [<filenum>]` and `readlib ...` (`lvs/setup/read.cpp`) read through `script::SandboxedFileSystem` over `SetupContext::files` and `SetupContext::sandbox`, with the reader limits of every other read (`ReadLimits`). A number that names a compared netlist reads into that circuit's database under its own number (a library can define a placeholder there); any other read goes into a database of the evaluation (`Runtime::loaded_`, side 0) that no comparison sees, numbered after the highest number in use. Commands that record per-circuit state (`equate classes`, `ignore`, `flatten prohibit`, `model copy`) record nothing for side 0. A file already loaded returns its number (another number: `File is already loaded as a different file number.`). `writenet` is refused with its earlier text (`writenet: not available while a setup file is evaluated`, as `lvs-setup-file` says; decision deviation). New crafted-input limit (standing rule of 2026-11-25, both modes): 256 reads per evaluation (`kSetupReadLimit`, `SetupContext::read_limit`, lowerable, at most 512; `LVS-SETUP-008` outside that range; a read past it is an `LVS-SETUP-006` line error). Reader messages go to the setup log (warnings on stderr).
- **R4-3 (A), both modes.** `cells` without `list` prints `Hash table: <u> of 1000 bins used; <n> cells total (<r> per bin)` and one `Cell: <name> (instanced <k> times)` line per selected cell (primitives only with `-all`; all counted in `n`). Order (Q-LVS-2): per netlist, the cell named after the file first, then the cells in read order; the `list` form uses the same order. `u` = min(n, 1000) and `r` = n/u with two decimals (proposed row R8-2: netgen counts the bins its hash fills; NG-READ-03 and NG-READ-07 have no collision). NG-READ-03's lines match byte for byte, NG-READ-07's as a set.
- **R6-1 (A), both modes (replaces R6-11).** The binary-input test (`read::looks_binary`) reads only the first token of a card no rule recognises (`SpiceReader::unknown_card`: an unknown letter or dot card); names and values are never tested. The UTF-8 sequence counting of R6-11 is removed.
- **R6-6 (A).** A CDL `$[name]` model token is the whole token with netgen-compat ON (NG-READ-06: class `$[rpoly]`) and `name` OFF. Fix (both modes, regression test): the token no longer stops a value token after it (`R5 a b $[rpoly] 1k` keeps `value = 1k`, as NG-READ-06's `properties` row shows).
- **R6-14 (ON only).** `DetectedSource::from_content` marks a format taken from the file's first character; `automatic_file_number(next, detected, netgen_compat)` gives `next + 1` for it with netgen-compat ON (NG-READ-01: `star` 5, `bar` 7). Setup `readnet` uses it; the `lvs` command always passes explicit numbers 0 and 1.
- **R6-7 (A).** The six-word `equate classes` form, after the P7-4 captures (NG-SET-14, -15, -16, golden-capture run 46793954631 of `m9-round8-lvscore`, read from its `golden-expected` artifact): with netgen-compat ON the lists are checked and B keeps its pin names and order (netgen accepts all three forms, `ports` of blk2 after the run is `x y`, or `y x` where pin matching reordered it, and the pin table marks the names `**Mismatch**`); R6-12 is subsumed. NG-SET-14..16 `comp.out` replay with this branch. OFF the listed pins correspond: B's listed pin i takes A's pin i name (`{p q}` against `{y x}`: y becomes p, x becomes q, result 1) and, with `{name index}` elements, moves to the given position with every instance of B. Under OFF the pin table shows A's names on both sides; printing B's own names (`p | y`) needs lvs/hier to keep them (open item for LVSFLOW). NG-SET-09 `comp.out` still differs in lvs/hier (unmatched-pin rows, Q-LVS-11 pre-match flatten).
- **R6-2 (A).** NG-NAME-03 stays in `COMP_DECIDED` under Q-LVS-3; `names_r8_test.cpp` pins bytes above 0x7F compared as bytes in both modes.

Proposed rows (no row covers these; netgen-compat ON copies the capture, OFF the intended thing):
- **R8-5 (NG-READ-03).** `Cell::calls_before_definition` records the calls made while a cell was a placeholder; with netgen-compat ON `cells` leaves them out of `instanced <k> times` (`res2 (instanced 0 times)`), OFF counts every instance.
- **R8-6 (NG-READ-07).** A class instanced inside itself: with netgen-compat ON the message is written, reading stops, what was read is kept and the read succeeds (no `Missing .ENDS` or summary line); OFF the read fails and is rolled back (the earlier behaviour in both modes).
- **R8-2.** The hash-table header numbers above.
- **R8-8 (NG-SET-16).** The index of a `{name index}` pin-list element counts from 1 in both modes (netgen accepts `{p 2} {q 1}` on a two-pin cell); 0 or a repeated index gives `No pin order information  for the cell.` (the round-3 code counted from 0). A pin listed twice is refused the same way (it was renamed twice and left another pin unplaced).
- **R8-7 (NG-HIER-13).** `property <c> add {key double}` has tolerance 0 with netgen-compat ON (`cutoff=0%`), 0.01 OFF as the spec table says. NG-HIER-13 `comp.out` replays; its `COMP_DEFERRED` entry is removed.

Goldens (Hefesto's replay, `tools/golden/replay.py`, no reference tool run): 0 fail, 82 documented deviations, 3 skips (NG-PDK-01..03: the netgen PDK sets are not fetched locally). Fuzz seeds `fuzz_lvs_spice/r8_cards.sp` and `fuzz_lvs_setup/r8_reads.tcl`. Cognitive complexity (clang-tidy, threshold 15): no function of the changed files is above it (`Runtime::read` 11).

## As landed (LVSCORE, M9 R8)

LVS implementation team (Q-LVS-30 clean room; netgen source never read), branch `m9-round8-lvscore`. Rows approved by the user on 2026-12-01, each with one regression test per mode where the modes differ.

- **R4-4 (B), `lvs/reduce/zero_valued.cpp`.** `remove_zero_valued(db1, cell1, db2, cell2, queue_top, netgen_compat = false)`: with `netgen_compat` circuit 2 keeps, without a line, a zero-valued device (not a current source) that joins two of its ports in a cell that is not the queue top; circuit 1 removes it with the warning in both modes. The default keeps the rule of both circuits until `lvs/hier/prepare.cpp` passes `state.options.netgen_compat` (LVSFLOW open item; one argument).
- **R6-25 (B).** Only the zero-valued device is removed, in both modes; NG-HIER-07 and NG-HIER-17 are `COMP_DECIDED` under Q-LVS-28 citing the row.
- **R6-4 (A), `lvs/cmp/verify.cpp`, `lvs/prop/properties.cpp`.** `PropertySettings::swap_associated`. With netgen-compat ON a pair is checked first without the exchange of pin-associated keys (the check made during verification); when that fails, the check is run again with the exchange and its lines and errors are the pair's report, while the pair keeps the mismatch outcome. A flipped device whose values agree after the exchange is therefore a property-error result without detail lines (NG-PROP-06). OFF exchanges in both checks.
- **R6-3 (A), `lvs/prop/network.cpp`.** `prop::fold_topology`: with netgen-compat OFF, before any record merge, each network folds M and S into its records and is read as a circuit: a record without a marker is in parallel with the record before it, a series marker starts a new term of the branch, a group-open marker starts a new branch in parallel with the branches before it. Values join by the direction's add or par rule, or are kept when equal; when neither applies (or a multiplier has nothing to absorb it) the pair falls back to the reconciliation. ON keeps the reconciliation unchanged: NG-PROP-13..15 (P7-1) replay, NG-HIER-08's 4000 does not (deferred).
- **R6-5 (A).** OFF matches the 2x2 network (`fold_topology`); ON is deferred: NG-RED-07 (P7-2) shows netgen folding all four records in parallel (285.714) with no network dump, which does not explain why NG-RED-04's verification-time check fails.
- **Proposed R8-9 (`lvs/prop/properties.cpp`).** With netgen-compat ON the `Parallelized instances disagree on pin connections.` block has no `<i1> vs. <i2>:` header and names each pin by its net (`DeviceSide::parent`, filled by `lvs/cmp`); OFF keeps the header and the class pin name. NG-PROP-12 and NG-PROP-18 replay.
- **Golden.** 25 capture cases (`r8_cases()`), runs 46793954631 and 46797821327, verified by 46797836174 and 46799331551; table changes in `lvs_cases.py`: `COMP_DEFERRED` gained NG-PROP-16, -17, NG-HIER-15, -16, -18, NG-PIN-10, NG-READ-14, NG-RED-07, NG-REP-07 (`comp.out`), NG-REP-08 (`comp.json`), NG-SET-16 and lost NG-HIER-07, NG-PROP-06, -12; `COMP_DECIDED` gained NG-HIER-07, NG-HIER-17 (Q-LVS-28, R6-25) and NG-REP-07 `comp.json` (Q-LVS-13).
- **Complexity.** clang-tidy `readability-function-cognitive-complexity` (threshold 15) reports nothing in `zero_valued.cpp`, `verify.cpp`, `properties.cpp` and `network.cpp`.

## As landed (LVSFLOW, M9 R8)

Branch `m9-round8-lvsflow`, LVS implementation team (Q-LVS-30 clean room: no netgen or xschem source read, on disk or on the web; sources were the `lvs-*` specs, the decision table rows and the committed captures under `tests/golden/LVS/cases/*/expected/`).

- R6-8 (A), read with R6-21 (`lvs/hier/run.cpp`): `prohibit_noflatten` matches each `-noflatten` entry as `^<entry>$` against the cells in id order (the Q-LVS-2 read order); with `netgen-compat` ON only the first match is prohibited, with OFF every match. The per-pair check of a mismatched pair reads `RunState::listed1/2`: with OFF the prohibited cells (the same anchored pattern), with ON the `flatten prohibit` cells and the cells whose name equals an entry as a plain string; a black-boxed pair sets both. Composition with R6-21: `noflatten_lookup_error` runs first, so with ON an entry that matches cells only as a pattern ends the run (LVS-HIER-007) and R6-8's first-match rule applies only to an entry that names a cell of either netlist literally and also matches other cells as a pattern (`a.b` against `axb` and `a.b`): the first match in read order is prohibited up front, the literal cell is black-boxed at the per-pair check, and a mismatched first match that is not the literal name logs `Flattening non-matched subcircuits` while staying unflattened (`may_flatten`). An entry matching nothing is ignored (NG-HIER-12).
- R6-28 (C), OFF half (`lvs/hier/fragments.cpp`): `merged_multiplier` skips records whose `_tag` holds a series marker (`+`, or the `S` a series merge prepends), so a series chain counts once; ON keeps the sum over every record until NG-REP-06 (authored on `m9-round8-lvscore`) is captured. `property_pairs` takes the mode.
- Proposed row R8-11 (both modes, no capture): the structured `M` is the merged count also for a class that declares no `M` property (default 1), as the text report prints it; it was `(no matching parameter)`.
- Pin matching hardening (`lvs/hier/pins.cpp`): rule 2 (`by_name`) builds three `PortNameIndex`es over the circuit-2 ports it may pair (normalized names; a disconnected port's raw name for a circuit-1 `proxy<name>`; `<name>` of a circuit-2 `proxy<name>`), bucketed by an exact `names_equal` key (case-sensitive: the bytes; case-insensitive: `name_key` plus the escape form plain / `\x` / `\x `, since `\x` and `\x ` compare raw and differ). Each bucket keeps a cursor past used ports, so the pass is O(ports1 + ports2); it was ports1 x ports2. Rule 1's `port_on` scans only the circuit-2 ports on the partner net. Results unchanged: a randomized test compares the rows with the former scan.
- `PairRun::not_equivalent_reports` split out of `compare` (cognitive complexity 16 to under 15).

## As landed (INTEGRATION, M9 R8)

Branch `m9-round8` merges `m9-round8-decide`, `m9-round8-lvsread`, `m9-round8-lvscore` and `m9-round8-lvsflow` (conflicts only in the appended notes of this file and `tasks.md`; both sides kept). INTEGRATION never reads netgen or xschem source.

- **R4-4 wiring.** `lvs/hier/prepare.cpp` passes `state.options.netgen_compat` to `remove_zero_valued`; until now the default applied the circuit-1 rule to both circuits in both modes.
- **R4-2 sandbox roots.** `lvs/cmd/commands.cpp` grants the setup sandbox the absolute folders of the `lvs` document and of the resolved setup file (`add_read_root`); the sandbox drops relative roots, so a setup read beside `input/a.spice` was refused. Additive edit.
- **`writenet` text.** The refusal keeps the text the spec states, `writenet: not available while a setup file is evaluated` (LVSREAD had changed it).
- **R8-11 test.** R6-3 OFF (LVSCORE's `fold_topology`) compares two parallel resistors against one by value, so no `M` error is left for them; the OFF half of the R8-11 test uses the series run of R6-28.
- **Row numbers.** R8-DECIDE-1..4 are R8-1..R8-4 (R8-READ-3 is R8-2), R8-READ-1, -2, -4, -5 are R8-5 to R8-8, R8-CORE-1 is R8-9, LVSCORE's fold rule is R8-10, R8-FLOW-1 is R8-11 and the setup read limit is R8-12 (approved under the standing rule). Comments, tests and specs follow.
- **Golden tables.** NG-PROP-16, NG-PROP-17, NG-HIER-18 and NG-SET-16 `comp.out` replay on the merged branch and left `COMP_DEFERRED`; `tests/golden/deviations.toml` regenerated.
- **Open after this round.** R6-3 ON for NG-HIER-08 and R8-3; R6-5 ON (NG-RED-04/-07); R6-28 ON and the compared values in `comp.json` (NG-REP-08); R8-4 (NG-PIN-10); NG-REP-04/-07's empty pin table; the next captures P8-1 to P8-4; `fuzz_lvs_setup` with a memory file system so `readnet` reaches the reader.

### As landed (round-8 fix pass, M9 R8, 2026-12-02)

LVS implementation team (Q-LVS-30 clean room; no netgen or xschem source read). From the review of PR #162:

- R6-28 (C), ON half (`lvs/hier/fragments.cpp`): `merged_multiplier` skips series-joined records in both modes; `property_pairs` no longer takes the mode. NG-REP-08 lists no `M` for two series 1k against one 3k, where NG-REP-02 lists a parallel pair's `M`, so the chain counts once. P8-1 is withdrawn.
- Proposed row R8-13 (`lvs/hier/pins.cpp`, unchanged code): the ON doubling of unpaired circuit-2 pins applies on every matching path when each cell is a placeholder or holds no device (NG-SET-09); `lvs-hierarchy` "Pin matching" states it outside "Forced mode".
- R8-14 (standing rule): `ReadLimits::generate_iterations` defaults to 65536 (was 16777216); `fuzz_lvs_verilog` no longer lowers it. `VerilogReader::take()` returns a reference into the token list (complete before parsing), and the token-walking loops no longer copy each token; `timeout_elaborated_bits.v` takes 4.9 s of CPU in a Debug build of the harness.
- LVS-F1 (standing rule, 2026-12-16, PR #199 fuzz timeout): `ReadLimits::generate_work` (65536 per read, lowerable, capped at 131072). `VerilogReader::take()` counts each token taken while `generate_depth_` > 0 (the generate loops being expanded), so nested loops and a generate `if` inside a loop count every token once; `loop_enters` checks the count before each iteration of every loop, so a read overshoots the limit by at most one iteration's tokens outside nested loops. No credit for elaborated items (unlike R6-9's `generate_tokens`).
- Comments and tests cite approved rows by plain ID; `LVS.md` amendment lines for R8-1 to R8-14; R8-1 test for a read that fails after content detection.

## As landed (LVSCMD, M9 R9)

Branch `m9-round9-lvs-cmd`, LVS implementation team (Q-LVS-30 clean room: no netgen or xschem source read, on disk or on the web; sources were the living `lvs-*` specs, the decision table and the committed captures under `tests/golden/LVS/cases/*/expected/`). `scripts/check_cleanroom.py` is clean.

Interfaces, additive (the M13 tapeout-signoff adapter sees no change to an existing member):
- **`lvs/report/model.hpp`**: `PairReport::net_pairs`, `device_pairs` (matched circuit-1/circuit-2 names after matching; devices without the reader's leading `/`) and `device_members` (per device pair, each side's original devices: the device, then those reduction merged into it). Filled by `lvs/hier/partners.cpp` (`fill_partners`, listed in `lvs/cmd/sources.cmake`) with one call in `PairRun::run` after the comparison, before the pair is flattened into its parents. Never written to `comp.out`, `-list` or `comp.json` (byte-identity test).
- **`lvs/cmd/probe.hpp`** (new): `ObjectRef` and `LayoutRef` moved here from `commands.hpp` (which includes it); `LayoutRef` gained `cell` (the pair's layout cell for a subcell pair, empty for the top) and `type`. `find_pair`, `find_partner(result, circuit, kind, cell, name) -> optional<Partner{cell, name}>` (SCHEM's `LvsPartnerLookup` adapts it; lvs includes no schem header), `ProbeRequest`, `ProbeResult` (partner, members, layout places, schematic places, `no schematic counterpart` note), `ProbeMaps`, `probe()`, `kMaxProbeLevels` (512 hierarchy levels per probed name, crafted-input limit in both modes under the standing rule).
- **`lvs/session.hpp`**: `name_maps` (per document), `probe` and `probe_generation` (the highlights SHELL draws). **`run_host.hpp`**: `note_input_edit(Session&, path)`. **`view_model.hpp`**: `BrowserPair::net_pairs`, `device_pairs`, `device_members`. **`lvs/cmd/console.hpp`** (new): `console_banner`, `console_stream`, `console_line`, `qualified_only_commands`.
- **`src/cli`** (minimal, additive): `--netgen` (`Options::netgen_mode`, magic-format diagnostics, banner after startup, startup lines silenced, `::exit` as `quit <n> -noprompt`, script files without result echo, `MagicConsole::netgen_stdout`).

Behaviour:
- **Probe names.** A database device `<model>:<n>` or `/<n>` matches the map's netlist word whose part after the first letter is `<n>` (an exact word first); flattening prefixes are peeled one instance at a time through the call entry (its use path appended) into the called section (the class before `:`, else the longest section name starting the instance name). A device merged by reduction probes every original; a schematic object without a matched partner is `no layout counterpart` (LVS-CMD-011). Devices give the map's device point (gate tile) only: terminal geometry is drawn by the shell around it.
- **Both modes (spec text).** `Reading netlist file <file> for <name>` prints the name argument as written; `-json` and `-list` print their messages when options are processed; setup error lines are warnings (stderr).
- **Proposed decision rows (no Q- or R-row covers them; ON copies the capture, OFF the intended):** R9-CMD-1 the console banner (ON netgen's banner and two qualified-name warnings; OFF one Hefesto line); R9-CMD-2 `Will not flatten these subcells: <entries>` for `-noflatten` (ON printed; OFF not, the spec names no message); R9-CMD-3 undefined-cell warnings (LVS-READ-016) on stdout (ON) or stderr (OFF); R9-CMD-4 the log open and close texts `Logging to file "<log>" enabled|disabled` (ON printed; OFF not).
- **Golden.** NG-CMD-01 runs Magic then netgen in the capture image (run 46934124974, verify 46935549693); every NG case replays with `--netgen`: exit status all, stderr 87 of 106, stdout none (lvs/hier, lvs/report, lvs/setup, lvs/read console texts; top-level netgen commands). `lvs_cases.py` gained `reference_argv`, `hefesto_script`, `hefesto_args`, `HEFESTO_ARGS`, `STDERR_DEFERRED`, `STD_UNVERIFIED`.
- **Complexity.** clang-tidy `readability-function-cognitive-complexity` (threshold 15) reports nothing in `lvs/cmd/*.cpp`, `lvs/hier/partners.cpp`, `src/cli/app.cpp`, `options.cpp`; the largest new function is `probe` (13).

## As landed (LVSCORE/E2E, M9 R9)

Branch `m9-round9-lvs-core` (CORE workstream, also the round's DECIDE; LVS implementation team, no netgen reader, Q-LVS-30).

- **R8-3 (A) with `netgen-compat` ON.** `Checker::run` (`lvs/prop/properties.cpp`) notes, before any record merge, whether each side's partner carries a series marker (`prop::carries_series_marker`, `lvs/prop/network.cpp`). On the retry after a count mismatch such a side is folded by `fold_counts(network, sum = true)`: each record's `M` moves into `S` (the record counts `M` x `S` times in series), then `S` is folded and the add rule joins every record, then `M`. Other sides keep the M-then-S fold (the par rule over every record against a single record, NG-PROP-13 to -15). OFF is unchanged (`fold_topology`, R8-10). No public header changed; `records.hpp` (internal) gained `carries_series_marker`. Capture P8-4 (NG-PROP-19 to -23, run 46933453545; verify run 46935431578) agrees in every shape. A record whose `M` was read from the netlist counts the same way (proposed row R9-CORE-1).
- **Not changed: R6-5 ON (NG-RED-04, -07).** Counting `S` as parallel repeats in the par fold reproduces NG-RED-07's 285.714 but breaks NG-REP-06 and -08 (netgen sums a series pair against one resistor), so the difference lies in the reconciliation order (netgen does not merge the equal series branch first); left deferred.
- **Golden.** `lvs_cases.py` `r9_cases()` writes NG-PROP-19 to -23; NG-HIER-08 left `COMP_DEFERRED`; NG-PDK-02 and -03 left it too (their `comp.out` and `comp.json` replay locally with the gf180mcu-netgen and ihp-netgen sets; a CI replay without the sets skips them), and the unused `PDK_UNREPLAYED` reason is gone.
- **Beta end to end (task 20.2).** `run_beta.py` steps `lvs-sch` and `lvs-broken` (CTests `e2e.beta.<pdk>.lvs-sch|lvs-broken`, labels `BETA-E2E-<PDK>`): one Magic-mode session per run on `<work>/pdk/ciel/<family>/versions/<pin>`, whose `libs.tech` holds copies of the Magic, xschem and netgen folders (the session's file service does not follow symbolic links out of the PDK root), runs `schematic pdk <variant>` (without it the `.sch` side is netlisted with no PDK symbols), loads the layout and runs `lvs -layout <cell> beta_inv.sch <variant> comp.out -json`. `layout_step` became `draw_layout` (cell name, cleanup of the layout's own files only) plus the per-PDK `beta_inv_broken.tcl` cut. The cross-probe check (`lvs probe net 1 Y`, points converted with `box values` to microns and tested against `BROKEN_Y_BOXES`) runs in a second session (on origin/main `lvs probe ...` was read as an `lvs` run of a file `probe` and replaced the exit status); with LVSCMD's interface commit `aa0f091ea` merged, the layout half is checked (the probe gives the Y pad on all three PDKs) and the schematic half (`lvs probe net 2 Y`: a wire or a `lab=Y` label of `beta_inv.sch`) prints a NOTE while the probe returns no schematic place for an in-memory netlisted `.sch`.

## As landed (SCHEMLVS, M9 R9)

Branch `m9-round9-lvs-schem`. Team: M8 implementation team under the xschem clean room, never a netgen reader (Q-LVS-30): no xschem or netgen source read; the specs, the committed captures and the public `hefesto/lvs/cmd` headers only (`scripts/check_cleanroom.py` clean). Task 16.3; not ticked (tasks.md).

- **`schematic lvs`** (`src/core/src/schem/lvs/lvs_option.cpp`, option row of `schematic-command` "Subcommand table"): the run form builds `lvs -layout <cell> <document file> [<setup> [<log>]] [options]` (`schematic_lvs_words`) and calls the registered `lvs` handler, so a script, the CLI and the desktop's schematic tab run exactly what `lvs` runs; there is no comparison code in the schematic area. Defaults: the cell named like the schematic's top level, and the active schematic PDK's netgen setup file when `lvs::resolve_setup` finds it. A document with unsaved changes (or never saved) is refused with SCHEM-CMD-004, because `lvs` reads the file.
- **Cross-probe view** (`hefesto/schem/lvs/schematic_lvs.hpp`): `schematic_lvs_view(lvs::Session, top schematic)` finds the run whose schematic-side map was made from that file and whose other side is a layout (the last run, then `Session::name_maps` per document), with the cells of its top pair; `lvs_partners(result, LvsNameMaps)` adapts LVSCMD's `lvs::find_partner` (matched nets, devices, pins) to R7's `LvsPartnerLookup`, falling back to the pin tables, and translates device names between the maps' netlist names and the result's `<class>:<n>` names. `show_in_layout` / `show_in_schematic` wrap R7's `schematic_to_layout` / `layout_to_schematic`; `schematic lvs -tolayout` and `-toschematic` are their script forms (selection and highlight through EDIT's `hilight selection`).
- **Golden.** SCHEM-LVS-01's `replay.hef` (generated by `schem_cases.py`, `spec.replay`) extracts `sky130_fd_sc_hd__inv_1` as the capture's `extract.tcl` does and runs `schematic lvs` with the PDK setup file into `out/lvs.out`; `inv_1.spice` and `layout.spice` match the capture, and a plain `lvs` of the two netlist files gives the same `lvs.out` as `schematic lvs`. `deviations.toml` keeps `lvs.out`, `stdout.txt` and `stderr.txt` deferred to M9 (reasons there).
- **Shared-file edits (additive).** `schem/sources.cmake` and `tests/unit/schem/CMakeLists.txt` list `lvs`; `schem/cmd/commands.cpp` (handler), `options.cpp` (table row), `internal.hpp` (declaration); `schematic_command_test.cpp`'s option list; the `schematic-command` table row.
- **Behaviours no Q-row covers (proposed rows R9-SCHEM-1 to -4, reported to the user; no compat mode differs: `schematic lvs` is native and passes netgen-compat through to `lvs`):** (1) the run form's defaults (layout cell from the file name, the PDK's netgen setup file); (2) unsaved changes refused rather than saved or compared stale; (3) SCHEM-LVS-01's `stdout.txt`/`stderr.txt` are the reference tools' consoles; (4) `-toschematic` selects only in the active document, the shell opens other files.
- **Limits.** No new crafted-input limit: argument parsing is linear in the words; the view and the partner lookups are linear in the name maps and the result's pairs.
- **Cognitive complexity.** Every new function is at most 12 (clang-tidy `readability-function-cognitive-complexity`, threshold 15); none is flagged irreducible.
- **Open items for other owners.** LVSCMD: the order of the top pair's final "Subcircuit pins" table in netgen-compat ON (SCHEM-LVS-01's `lvs.out` line 45: the capture lists circuit 2's port order reversed, Hefesto sorts); `lvs_ignore` on the `.sch` side (R7 item); expose the device-name rule of `probe.cpp` (`device_matches`) or record netlist names in `device_pairs`, so SCHEM does not keep a copy. SHELL: the schematic tab's LVS button calls `schematic lvs` (the status chip and browser follow `lvs`), "Show in layout" calls `schem::show_in_layout`, the browser's way back `schem::show_in_schematic`, and the highlights are drawn from their results.

## As landed (SHELL LVS, M9 R9)

Branch `m9-round9-lvs-shell`, SHELL, on neither LVS team ("either" in D3): no netgen or xschem source read, no `Evidence:` or `(netgen ref:)` trace followed; sources were the `lvs-command`, `ui-feedback-and-highlights` and `schematic-simulation-integration` specs, D16, D23, the round-4 LVSFLOW notes and LVSCMD's round-9 interface commit (`lvs/cmd: interface for round-9 cross-probing`, merged as is). Tasks 17.1 and 17.2, LVS halves only; the Waveforms halves are left for a later round.

- **Board.** `docs/design/mockups/LVS-Browser.dc.html` with its README and `canvas.json` entries; `docs/design/m9-ui-conformance.md` (LVS rows, board review note). The sign-off is the user's and pending.
- **Browser** (`hefesto/shell/lvs_browser.hpp`, toolkit-free). Rows over `lvs::browser_model`: pairs in queue order (`<cell1> vs <cell2>`, status with its shape, `<d1>/<d2> devices · <n1>/<n2> nets`, `flattened` / `black-boxed`), then per open pair its non-empty sections: Nets and Devices (one row per fragment and circuit, by mismatch group; open by default), Pins and Property errors (closed by default). A new result keeps the open pairs; with none, the first failing pair opens ("Navigate to failing cell"). An object row's command is `lvs probe net|device|pin <circuit> <name>`, with the pair's cell in that circuit for any pair but the top (last) one, as `lvs::find_pair` reads it. Summary and body states (not run, running, stale, populated).
- **Card** (`lvs_panel.cpp`, Raven wrappers only): over the canvas, top right under the DRC stepper; title `LVS · <document>`, Clear highlights, ✕; Pairs and `comp.out` tabs (two virtual Tables). Selecting an object row probes; activating a pair or section toggles it. The chip (`MainWindow::build_lvs_chip`, moved from `build_top_bar` to `lvs_window.cpp`) is now a button that opens and closes the card; the rows are rebuilt when a run ends (`LvsJobHost::set_on_end`) or the chip's document changes.
- **Cross-probing.** The browser runs LVSCMD's `lvs probe` through `run_line` (echoed, logged, replayable). After every command, `LvsShellLink::after_update` calls `sync_probe`: when `lvs::Session::probe_generation` moved, the probe's layout places under the current window's root become the highlights of the client `lvs-probe` on the M2 highlight layer (`LvsLayoutHighlight`: outline items, style 6), with a redraw request for the old and new areas. A place resolves through its use path (array elements `x1[2,0]` / `x1[3]` included) to a root point; a net highlights its connected paint (`connect::search_hierarchical` from that point, on the place's tile type when the name map gives one, else on any non-space type), a device its own tile region (its type connected only to itself); a place that starts in another cell than the shown root (a subcell pair) is counted as not shown. Duplicate tiles are drawn once. The browser then zooms to the bounding box (`box values <x0>i <y0>i <x1>i <y1>i; findbox zoom`, as the DRC browser) and, when the Schematic tab shows the document of a schematic place, issues `schematic hilight clear` and `schematic hilight wire <index>` / `instance <name>`. A script's `lvs probe` is drawn the same way, without the zoom.
- **Stale.** `LvsSchematicWatch` compares each open schematic document's undo mark (history position and the record before it) after every command; a moved mark calls `lvs::note_input_edit` with the document's path, so the chip shows `LVS stale` for an unsaved edit of an input `.sch`; the layout `LvsEditWatch` is unchanged.
- **Run LVS.** A top bar button beside Netlist (in the group that gives way first): `lvs -layout <cell> <schematic>` as a typed line, the cell named like the open schematic when loaded, else the shown layout's root; disabled without an open, saved schematic; it opens the browser.
- **Console `lvs` during a run** (round-4 open item): `TclConsole::hold_filter` is asked first in `TclConsole::hold()`; the main window sets it to `LvsShellLink::intercept(line).has_value()` and writes the replace flow's message to the transcript, so a typed `lvs` asks to replace the running run as the command bar does instead of being held and run later. The `lvs-command` "Execution model" interim note is replaced by the rule and the scenario "Console lvs during a run asks to replace it"; regression test of the same name (fails without the edit: the declined line was held and ran after the run).
- **Proposed rows** (behaviour no row covers; reported to the user): R9-SHELL-1, the browser card floats over the canvas instead of a docked panel; R9-SHELL-2, a probe highlights at most 65 536 tiles (`kMaxProbeAreas`); R9-SHELL-3, a probe place of a subcell pair is not drawn while another root is shown.
- **Edits outside the SHELL LVS files**, minimal: `main_window.cpp` (the chip block replaced by `build_lvs_chip`, the Run LVS button, `build_lvs_browser` after `build_m4b`, `refresh_lvs_browser` in `refresh_all`), `main_window.hpp` (declarations, four members, one include), `tcl_console.{hpp,cpp}` (`hold_filter`), the two CMake lists (append-only).
- **Cognitive complexity** (clang-tidy `readability-function-cognitive-complexity`): every new function is at most 10 (`LvsPanel::build_header` 10; the rest at most 8). `build_top_bar` stays at 17 and `on_frame` at 25, both above 15 on main already and not split here.
- **Not verified here**: this Mac has no Vulkan SDK, so the desktop app and `hefesto_shell_tests` were not built locally; the toolkit-free files and their tests were built and run against the Vulkan-free schematic models library, and the Raven files (`lvs_panel.cpp`, `lvs_window.cpp`, `main_window.cpp`) were compiled with `-fsyntax-only -Werror`. The desktop CI legs build and run them; screenshots need a CI capture step (open item).

## As landed (INTEGRATION, M9 R9)

Branch `m9-round9-lvs` merges `m9-round9-lvs-cmd`, `-core`, `-schem` and `-shell` (neither LVS team; no netgen or xschem source read; `scripts/check_cleanroom.py` clean). Conflicts were in shared notes only (this file, `tests/golden/LVS/CASES.md`: both sides kept; `tests/golden/deviations.toml`: regenerated by `lvs_cases.py` and `schem_cases.py --deviations`). The round-9 row IDs carry their workstream (R9-CORE-, R9-CMD-, R9-SCHEM-, R9-SHELL-) and did not collide.

- **Decisions.** R9-CORE-1, R9-CMD-1 to -4, R9-SCHEM-1 to -4 and R9-SHELL-1 to -3 recorded in `docs/decisions/m9-decision-table.md` "Rows of round 9" and the LVS, SCHEM and UI open-questions files, approved 2026-12-02 with the recommended option under the user's standing rule; R9-CMD-5 (512 probe levels) under the crafted-input-limit rule. R9-SCHEM-3 is implemented as Q-SCHEM-82 (SCHEM-LVS-01 consoles an approved deviation; `lvs.out` stays deferred).
- **Open items applied.** The `.sch` side of `lvs` is netlisted with `lvs_ignore` on (round-7 LVSCMD item; regression test "an LVS .sch side leaves out lvs_ignore instances", fails without the fix); Run LVS issues SCHEM's `schematic lvs -layout <cell>`; `ci.yml` job `beta-e2e` runs the Beta layout, schematic, extract, lvs-sch and lvs-broken steps on Linux with the netgen sets.
- **Left open** (notes under tasks 12.1, 16.3, 17.2 and 20.2): `lvs probe` against the browser's shown document; the shared device-name rule in `probe.hpp`; missing-symbol warning for a Magic-mode `.sch` side; schematic places of an in-memory `.sch`; descending to another schematic file from the browser; the LVS browser capture step; `e2e.beta.ihp.lvs` (`mm_ok`).
- **Fix pass (review of PR #169).** The desktop's R3-11 interception (`shell::is_lvs_line`) no longer matches `lvs probe` (a browser row or Clear highlights during a run neither asks nor cancels) and now matches `schematic lvs` other than `-tolayout`/`-toschematic` (Run LVS during a run asks to replace it). `lvs/prop`: the `M` x `S` fold of R8-3 ON and the parallel `M` sum saturate at the int64 range (`prop::count_product`, `count_sum`; a crafted `M=2^32 S=2^32` overflowed). `lvs probe` remembers failed (section, suffix) lookups per probed name and builds the section list once (a name whose instances match two prefix sections was exponential). `ProbeResult::layout_top` (additive) names the run's top layout cell and the desktop draws top-pair places only on it (R9-SHELL-3 amended). `schem::schematic_lvs_view` pairs a result only with the maps recorded with it (`Session::name_maps`), not `names1/names2`. The desktop matches a probed schematic by its normalised path (`shell::same_schematic`), not its file name. `run_beta.py` no longer passes a failing `lvs probe`; the schematic-place NOTE sits behind `SCHEMATIC_PROBE_KNOWN_GAP`. R8-13's "holds no device" is worded "holds no instance" as the code does (proposed row R9-CORE-2). Each bug fix has a regression test.

## As landed (SIMADV/SIMMEAS, M9 R10)

Branch `m9-round10-simadv` (team: either).

- **SIMMEAS (task 15.4).** `sim/meas/` replaces the 22-line scaffold: `meas.hpp` (`Measurement`, `parse_measurement`, `measure`, `evaluate_point`, `check_measurements`, the debug-build `.meas` cross-check `kMeasCrossCheck`/`cross_check`/`ngspice_measure_values`, `plots_of`; the scaffold's `evaluate_measurements`/`statistics` now work), `expr.hpp` (recursive-descent parser of the spec grammar, binary64 evaluator with no-value reasons), `import.hpp` (`.meas`/`.control meas` mapping table, `+` continuations, unsupported forms `SIM-MEAS-005`), `stats.hpp` (`CompensatedSum` (Neumaier, point-index order), spec outcomes and margins over `verdict.hpp`'s limits, `describe`, percentiles, `wilson_yield`, `capability` with the normality note, Sturges histograms with shared edges, Pearson/Spearman, `format_g17`), `export.hpp` (points.csv, statistics.csv, JSON), `runset_eval.hpp` (a run set's values, specification outcomes at each point's corner, counted points, groups per corner then `all`, yield, the corner matrix). Codes `SIM-MEAS-001`..`010`. The waveform viewer (17.2) reads `runset_eval.hpp`; the headers are additive.
- **Commands.** `sim meas add|expr|delete|list|eval`, `sim spec add|override|delete|list` and `sim stats <rs> [<m>] [-group]|yield|corr|export` (`sim/cmd/meas_cmds.cpp`); definitions live in `TestbenchExtras::measurements`/`specs`, are saved in testbench.json (`measurements` with each `meas add` text, `specs`) and undo as one step per command; values come from stored vectors (job record, else `sim/<job>/result.raw`), so no command re-runs a simulation and a point without waveforms is `stale`. `sim corners matrix` and `sim corners rerun` use the specifications (the interim completion verdict of 15.2 is gone).
- **Run-set storage (task 15.1).** `runset run -wait`, and `runset status` once every point is final, write `simulations/<tb>/<id>/` (runset.json with `keep`, base.spice, points.csv with the measurements, `p<index>/` with log.txt, deck.spice, job.json and result.raw as `keep` allows); `-keep` accepts `measured` (`retained_vectors` now matches `v(<node>)` and case). Test "Run-set points reuse the pool's workers".
- **Worker program (task 14.1 open item (2)).** `cli::resolve_worker_program` tries `<exe dir>/../simd/<program>` when `<exe dir>/<program>` does not exist (test in `tests/unit/platform/worker_host_test.cpp`).
- **Golden (task 3.6/3.7 SIMADV half).** `tools/golden/authoring/simadv_cases.py` writes the 40 M9 cases (tests `tools/golden/tests/test_simadv_cases.py`); SW-07, MC-13 and the MC-04 iPadOS leg are deferred to M14; MC-01, MC-09, MEAS-01..03, SW-09 and CO-06 need no engine and are not deferred; the rest wait for an engine-enabled replay leg. `sim_cases.py`'s deferral reasons now name that leg as the blocker.
- **Captures.** SIMADV `expected/` from golden-capture runs 47604209992 (36 cases) and 47606659226 (CO-04, CO-06, MEAS-03, MEAS-04); all 40 verified on a fresh image build by run 47614114795. Seven cases replay on the golden leg (CO-06, MC-01, MC-09, MEAS-01..03, SW-09).
- **Crafted-input limits (R10-SIM-1).** Expression 4 096 bytes and 64 nesting levels, 10 000 measurements per testbench, 10 000 imported `.meas` statements per deck, 1 000 histogram bins; `fuzz_sim_meas` covers expressions, import and the kinds.
- **Decisions raised** (standing rules; for the DECIDE workstream): R10-SIM-1 to R10-SIM-9 (in the PR body and the workstream report).

## As landed (SHELL/SCHEMSIM, M9 R10)

Branch `m9-round10-waveforms` (2026-12-05; DESIGN, SHELL and SCHEMSIM, on neither LVS team, no netgen reader; schem/** in the
M8 xschem clean room, from the specs and the captured `expected/` files only).

- **`db/undo` (task 12.4, SO-1 (A), approved 2026-12-04).** `UndoLog::changes_cell_since(const StepMark&, const db::CellDef&)`:
  every closed step gets an id; a journal keeps the ids of the last `kStepJournalLimit` (1024) steps closed, undone or redone,
  and `StepMark::journal` (additive field) is the journal count at the mark. The query is true when a journaled step since the
  mark holds an event whose `references()` names the cell; a mark of an earlier generation, one whose position the history
  limit dropped, one older than the journal, or a journaled step no longer in the log (discarded after an undo) counts as a
  change. `merge_since` keeps the first step's id and renames the merged steps' journal entries. New requirement
  `layout-undo` "Per-cell change query". `shell::LvsEditWatch::note_update(const UndoLog&, const db::CellDef*)` uses it, so a
  box change, a testbench edit or a browser probe (`lvs probe` and its `box values …; findbox zoom`) leaves the run current
  (the round-9 sign-off gap).
- **SCHEMSIM (task 16.2, R7-GOLDEN-1..3, approved 2026-12-02).** `RawFormats::xschem_texts` (`raw_formats(true)`): one dataset
  per plot, `No raw file loaded`, `Wrong command`, empty or `0` out of range, `%.8g` for `raw value`, `%.16g ` per value for
  `raw values`; `raw_load_lines` and `kRawUnloadLine` give the stderr lines, printed by the `xschem` command with
  `xschem-compat` ON and no editor (`ScriptSession::write_stderr`). `xschem raw_read` ON unloads first and returns `1`/`0`
  without an error; `xschem simulate` ON prints `Simulation started: execution ID: <n>` (`write_stdout`), loads nothing and
  returns empty (R10-SCHEM-1: also without a callback). OFF unchanged. Spec amendments in `schematic-simulation-integration`
  (Q-SCHEM-80, -81). Unit tests run the SCHEM-SIM-08 captured raw file in both modes. SCHEM-SIM-08/09 stay deferred:
  `replay.hef` reads `out/<case>.raw`, which the Hefesto side does not simulate yet.
- **DESIGN (task 17.1).** `docs/design/mockups/Waveforms.dc.html`; README and `canvas.json` entries; board review and the
  delegated sign-off in `docs/design/m9-ui-conformance.md`.
- **SHELL (task 17.2, Waveforms half).** Toolkit-free models: `waveform_model.hpp` (`WaveformViewer`, `decimate`, `si_label`,
  `ComplexMode`, `LiveTraces`), `sim_simulate.hpp` (`simulate_button_view`, `testbench_panel_view`, `latest_job`),
  `waveform_probe.hpp` (`trace_layout_highlight` over `sim::trace_highlight` and `lvs_probe_areas`, `trace_schematic_lines`,
  `selected_paint_type`, `layout_probe_target`). Raven cards `WaveformPanel` and `TestbenchPanel` (`waveform_panel.cpp`);
  main-window glue in `waveform_window.cpp` (Waveforms tab, `tab waveforms`, Simulate button, highlight client `sim-probe`).
  Stale "arrives in M9" labels corrected. `show_lvs_schematic` opens a probed place's other schematic first
  (`schematic_open_line`).
- **Left open.** Live points of a running job (the job manager keeps none; SIMENG); the viewer commands `sim view`, `sim
  cursor`, `sim probe -selection` (SIMCMD attach hook); stacked panels and pan/zoom input; run-set, corner, Monte Carlo and
  yield views (SIMMEAS); a trace's schematic net below the top level; the CI capture step (ci.yml); `lvs probe` against the
  browser's document and the shared device-name rule in `probe.hpp` (LVS workstream).

## As landed (LVS, M9 R10)

Branch `m9-round10-lvs`, LVS implementation team (Q-LVS-30 clean room: no netgen source read; sources were the living `lvs-*` specs, the decision table and the committed captures under `tests/golden/LVS/cases/*/expected/`). `scripts/check_cleanroom.py` is clean.

Interfaces, additive:
- **`lvs/prop/properties.hpp`**: `PropertySettings::fold_series_parallel` (R6-5 (A) ON, set only by the verification-time check in `lvs/cmp/verify.cpp`).
- **`lvs/session.hpp`**: `Session::console`, `loaded` (the `--netgen` console's session database) and `next_file` (its file numbering).
- **`lvs/cmd/probe.hpp`**: `device_name_matches` (the probe's device-name rule, `nfet:1000` and `/1000` against `M1000`); the `lvs probe` command takes `-document <doc>` and probes that document's run instead of `Session::last_document`. **`lvs/hier/run.hpp`**: `noflatten_lookup_error`, `noflatten_hits`, `run_lvs_in_place`. **`lvs/net/circuit.hpp`**: `Circuit::warnings`. Code `LVS-CMD-012`.

Behaviour:
- **Console texts (12.1).** lvs/hier and lvs/report write the console-only texts of the NG-* captures: a Contents block per compare attempt (class columns, disconnected pins), the device and net count lines with `*** MISMATCH ***`, the no-devices line of an empty pair, the echoed flatten and black-box notes, and `Final result: ` written with log-put semantics. stdout of the NG-* cases compares through `lvs-canonical` (class lists and `No property` lines as sets, Q-LVS-2).
- **Session database.** With netgen-compat ON the `--netgen` console keeps each netlist file a run read (`Session::loaded`; a second `lvs` reuses it without reading or announcing it), numbers its files across the session, and has no Magic `reset` (`invalid command name "reset"`); OFF reads every file again and keeps Magic's `reset` (proposed row R10-LVS-5).
- **R6-5 (A) ON.** The verification-time check folds a series/parallel network against one record by the parallel rule; the report check is unchanged, so a pair that fails only there keeps the property-error result with no detail line (NG-RED-04, NG-RED-08 with a 100 % tolerance). NG-RED-07's value line compares with `lvs-canonical:value-tolerance=1.0` (R10-BETA-2).
- **Pin-row order (16.3 LVS half).** No change: Q-LVS-2 compares pin rows as a set; SCHEM-LVS-01's `lvs.out` equals its capture under `lvs-canonical`.
- **Probe.** A schematic object without a layout partner shows its own place with the note `no layout counterpart` (R10-LVS-6); a top net of an in-memory `.sch` resolves in its cell's section. A `.sch` side whose symbols are not found warns with LVS-CMD-012 and the run goes on.
- **Reader and setup.** With netgen-compat ON the undefined-cell and case-sensitivity notes go to stdout and are not counted as warnings (R10-LVS-2); `equate nodes|elements` in a setup file print netgen's messages; `-noflatten` is checked before the setup file and each prohibited cell is announced.
- **Proposed decision rows** (no Q- or R-row covers them; ON copies the captures, OFF the intended behaviour): R10-LVS-2 reader notes on stdout and uncounted; R10-LVS-4 the reconciliation completion line only when both networks hold several records and one a series marker; R10-LVS-5 the console's session database, numbering and no `reset`; R10-LVS-6 schematic places of an unpartnered schematic object; R10-LVS-7 NG-CMD-01's stdout as a decided deviation (Hefesto extracts in the same session).
- **Left open.** The D-34 `netgen` namespace commands other than `lvs` at the console's top level (27 NG cases' stdout, 13 stderr); the setup of a second run listing `No property` lines for every loaded file; pin tables of pairs that are not equivalent; `Device <c> already has property named` lines.
- **Golden.** NG-RED-08/-09 captured by golden-capture run 47605805010. LVS replay through `hefesto-cli --netgen`: 51 pass, 0 fail, 64 deviation, 2 skip (NG-PDK-02/-03 locally).
- **Complexity.** clang-tidy `readability-function-cognitive-complexity` (threshold 15) reports nothing in the changed `lvs/**` files and `src/cli/app.cpp`.

## As landed (INTEGRATION/BETA, M9 R10)

BETA-EXIT workstream of round 10 (branch `m9-round10-beta-exit`; INTEGRATION, DECIDE, SECURITY, PERF), on neither LVS team; no netgen or xschem source read (netgen runs only as a black box in `lvs-bench`).

- **Beta chain (20.2).** `run_beta.py --step postlayout` and CTests `e2e.beta.<pdk>.postlayout`: the schematic run of `beta_tb` (the simulate step), the `beta_inv` layout, then one Magic-mode session on a PDK root that joins the Magic set's `magic` folder and the whole ngspice set: `sim dut layout beta_inv -parasitics rc`, the DUT call of `beta_tb.spice` turned into port bindings (by port name), the four FO4 loads kept as the schematic inverter (`beta_inv_sch`, its block copied from `beta_tb.spice`), `.tran` as the analysis and the sources and measurements as extra lines; `tpd` within 30 % of the schematic run. Locally on macOS arm64 (debug build, engine on): sky130 ratio 1.021, gf180mcu 1.114. IHP `simulate` and `postlayout` skip (77) when the library has no compiled-in sg13g2 OSDI models (`Unknown model type psp103va`): the local and the CI builds have none (OpenVAF is built only by `ngspice.yml` job `openvaf`). `e2e.beta.<pdk>.lvs` compares against the LVS-mode netlist (R10-BETA-1) and passes on IHP. Fix: the simulate step's measurement pattern never matched a real job log (`O stdout tpd = ...`). `ci.yml` `beta-e2e` is a two-leg matrix (Linux x86_64, macOS arm64) on `HEFESTO_BUILD_NGSPICE=ON` running every step, with a check that no step skipped other than the IHP OSDI one. Still open: the IHP OSDI build in that job, the PDK `sg13g2_inv_1.sch` cross-check (no pinned set holds it; NOTE kept) and the schematic half of the broken-variant cross-probe (LVS workstream; NOTE kept while `SCHEMATIC_PROBE_KNOWN_GAP` is true).
- **Security review (18.1, D22).** `docs/contributing/security.md` "M9 review"; `tests/unit/security/` (`hefesto_security_tests`, `hefesto_security_confinement_tests`). Confinement fixes in `src/simd/sandbox/` (R10-SEC-1 to -4): no socket of any family on Linux, signals only to the worker itself (Linux and macOS), Linux confinement fails for a read-only root inside the job directory, io_uring refused. R10-SEC-5 (more forbidden control commands) is SIMDECK's.
- **Benches (19.1, 19.2, D21).** `bench/lvs/lvs_bench.py` (workloads `cells`, `flat50k`, `hier1m`; R10-PERF-1) and `bench/sim/sim_bench.py` (R10-PERF-2), `perf.yml` jobs `lvs-bench` and `sim-bench`.
- **Licensing (20.1).** The ngspice row names `47-hefesto2` and patches 0001 to 0005; `check_third_party_notices.py` now requires a patched pin's built version.

### As landed (INTEGRATION, M9 R10, result vectors while a transient runs; PR #190)

- **Q-SIM-33.** ABI 3 of `hefesto_engine_v1.h`: `hefesto_engine_vector::plot` and `hefesto_engine_api::stored_vectors`. The adapter's progress callback, on ngspice's background thread at each `tran` report (dctran.c reports after `CKTdump` wrote the point), notes the running plot's vectors and their lengths with reallocation locked; `stored_vectors` sends at most those points of each vector, also with reallocation locked, and nothing once the run has ended. hefesto-simd posts one send per report to its engine thread and keeps, per run, the plot and the values sent of each vector (`SentVectors`); after the run `vectors` sends only the rest, then `vectors_done`. Protocol 2 (`frames::kProtocolVersion`): a chunk at offset 0 starts a vector, a later chunk continues the vector of its name (`WorkerEngine` keeps an index by name), and the new event `vectors_reset` (7) voids the vectors received since the last `vectors_done` (sent when the run's plot is not the one streamed). A vector's growth is counted against the result budget as its chunks arrive.
- **Scale first (PR #190 regression).** `ngSpice_AllVecs` lists a plot's vectors newest first; the adapter reverses the list, so the scale is the first vector, as in ngspice's raw files (`simulation-analyses-and-results` "Final vector retrieval"). Before, a `tran` was stored as plot `dc1` with the last source's branch current as its scale, and `sim measure` and the probes read that vector as the scale.
- **Teardown.** `Engine::begin_close` (default: nothing; `WorkerEngine`: marks it closing and kills the worker): the job manager's destructor tells every worker to end first, frees the job records, then waits for each worker, so the workers' exits overlap the freeing of the results.
- **Raw block.** `fill_block` writes the binary block a tile of 8 vectors at a time (each point's 64 bytes of a tile written whole), bytes unchanged.
- **Batched vector frames (PR #190).** hefesto-simd gathers the vector chunks of one send (a progress round, or the rest after the run) as whole frames in one reused 1 MiB buffer (`FrameBatch`, `src/simd/ipc/frame_io.hpp`) and writes it when full and at the end of the send; a frame larger than the buffer goes on its own, and `vectors_reset` goes through the same buffer so the order is kept. The values are copied into the buffer while the adapter holds ngspice's reallocation lock, as before. The worker host reads the worker's frames through one reused buffer of the pipe's size (`cli::FrameReader`, `src/cli/worker_host_posix.hpp`) and hands frames on in place; a larger frame is read into its own storage. The frames on the channel and the protocol are unchanged.
- **Worker malloc tunables (PR #190).** The worker's only environment variable is `GLIBC_TUNABLES=glibc.malloc.hugetlb=1:glibc.malloc.arena_max=1:glibc.malloc.top_pad=67108864` (`sim::kWorkerMallocTunables`): ngspice's background thread allocates its vectors from the main heap, which grows in 64 MiB steps marked MADV_HUGEPAGE, so a 1 000-node transient's ~40 MB of vectors sit on transparent huge pages where the kernel offers them (Linux `madvise` mode) instead of ~10 000 4 KiB pages. Other C libraries ignore the variable; results do not depend on it.
- **Held job-log lines (sim-bench sweep, 2026-12-23).** hefesto-simd holds the adapter's output lines in the `FrameWriter` (`hold`) and writes them ahead of the next frame of any kind, on `flush`, or once 64 KiB are held; the heartbeat thread flushes every `kHeldOutputDelay` (50 ms). The ~500 lines of ngspice's initial transient solution per point are a few writes instead of one `writev` and one host wake-up each; the frames and their order are unchanged.
- **Worker replaced after 25 jobs (Q-SIM-37).** `JobManager` ends a healthy worker after `sim::kJobsPerEngine` (25) jobs (`JobManagerOptions::jobs_per_engine`, 0 = never); the slot's next job, or a pre-started worker (Q-SIM-31), starts the new one. On the Linux runner a reused worker's analyses slowed down job after job (300-point sweep: 799 ms to ~890 ms per point on an EPYC 7763), which put the 1 000-point sweep over the 10 % gate; with the limit the per-point time stays flat (tasks.md 19.2).
- **No timed reference-value text (Q-SIM-38).** The adapter's fixed initialisation ends with `set norefvalue`: ngspice no longer calls `clock()` (a `CLOCK_PROCESS_CPUTIME_ID` system call on Linux, `getrusage` on macOS) at every stored point to decide whether its `Reference value` progress text is due, and the text no longer lands in job logs. On `sim-bench`'s inverter that is ~20 000 system calls per job, ~11 ms on an AMD EPYC 9V74 runner and ~5 ms on the M3 Pro (tasks.md 19.2).
- **The core's tail after a transient (Q-SIM-39).** `result.raw`'s binary block is transposed by helper threads started once per file (one per core besides the writer, 1 to 3, `kMaxRenderHelpers`), 1 MiB pieces in a ring of one buffer per helper plus one, written in order on the core's thread (before: one `std::async` thread per piece, ~40 per rc1000 result, and a single transposing thread slower than the write on the Intel runners); a vector streamed while a transient runs is grown once to the length the last `tran` progress report projects (a sixteenth to spare, at most 8 times what it needs, `kMaxProjection`) instead of doubling. Bytes, frames and protocol unchanged.
- **`result.raw` written while the run lasts (Q-SIM-40).** A kept job's `RawStream` gets `EngineCallbacks::on_points` from the worker engine's reader thread after the chunk of the last vector of each round (Q-SIM-33): the first report with a fraction done writes `result.raw.part` with the header for the projected point count and the points so far, later ones append theirs (transposed one 1 MiB piece at a time on that thread: no helper threads while the analysis runs). `store_job` completes it (the rest, the final header with `FileSystem::write_at`, the rename) when the final header has the first one's length and shape, else removes it and writes the file whole as before. A new set of vectors (the first chunk after `vectors_reset` or `vectors_done`) gives the stream up.

### M9 exit table (design D25), as of the exit review (2026-12-27, origin/main 6bdc22943)

Task 20.4, not ticked. Supersedes the table of 2026-12-22 below. Evidence: `ci.yml` run 52080616082 on 4141709f5 (PR #235's head; its tree is identical to main's merge commit 6bdc22943, `git diff 4141709f5 6bdc22943` is empty; every job green), `ci.yml` run 52076676698 on main 80153afd1 (every job green), Performance runs 52076676648 (main 80153afd1) and 52080616044 (PR #235), Fuzz (nightly) runs 52043769485 and 51883183044, OpenSpec Validate run 52100082805 (6bdc22943, success); the scripts were run locally on 6bdc22943. `ci.yml` run 52100082803 and Performance run 52100082806 on 6bdc22943 were still running at the time of the review. Status: PASS (met, with the evidence named), OPEN (not met; owner named), USER (the user's or an outside person's; never recorded by an agent).

| Exit item | Status | Evidence |
|---|---|---|
| LVS goldens under D19's comparators | OPEN | linux-x64-gcc-latest job 161036795463: LVS 108 pass, 14 deviation, 2 skip, 0 fail (macos-arm64-latest job 161036795484: 107, 13, 4). 13 of the 14 deviations are decided rows (NG-ALG-09 R14-LVS-1, NG-CMD-01 Q-LVS-37, NG-HIER-04/-12 R15-LVS-2, NG-HIER-07/-17 Q-LVS-28, NG-NAME-03 Q-LVS-3, NG-READ-06 and NG-SET-06 R14-LVS-10, NG-READ-10 R14-LVS-2, NG-REP-04 Q-LVS-12/-13, NG-REP-07 Q-LVS-13, NG-SET-13 Q-LVS-16). Open: **NG-READ-04** (`stderr.txt`, a nested `.SUBCKT` against lvs-netlist-input "Nesting"; spec gap, owner LVS spec team; blocks 6.2); **NG-PDK-02/-03** (entries `deferred = "M9"` without a decision; skipped on every golden leg because no golden leg stages the gf180mcu-netgen and ihp-netgen sets, so their console streams have never replayed in CI; owner INTEGRATION/GOLDEN to stage the sets on a golden leg, then the LVS implementation team for any difference) |
| SIM and SIMADV (M9 part) goldens | OPEN | `engine-boundary-release` job 161036205530 (sg13g2 OSDI built in): `golden: 66 pass, 0 fail, 0 skip, 30 deviation`. SIM 29 pass, 24 deviation: 19 decided (R11-SIM-4/-5/-7, R13-SIM-4, R14-SIM-4, R15-SIM-1/-3), 4 deferred to M14 (SIM-ENG-01, -07, -12, -13: iPadOS legs), 1 open: **SIM-UI-03** (`values.csv`, the column maximum of a 1 000 000-point trace needs the waveform viewer's rendering; owner views workstream, task 17.2). SIMADV 37 pass, 3 deviation, all deferred to M14 (MC-04, MC-13, SW-07: iPadOS legs) |
| SCHEM-SIM-01/02, the D17 SCHEM-SIM cases, SCHEM-LVS-01 | OPEN | SCHEM-SIM-01, -08, -09 replay on the engine leg with `ngspice.txt` decided (R13-SIM-5, R15-SIM-5); SCHEM-SIM-03 decided (Q-SCHEM-60); SCHEM-LVS-01 replays under Q-SCHEM-82 (job 161036795463). Open: **SCHEM-SIM-02, -04, -05, -06, -07, -10** (`deferred = "M9"`, skipped on every leg: the `to_eng`, `tabulate` and `ngspice::` texts and operating-point annotation, task 16.2; owner M8 spec team (xschem clean room) for the texts, then SCHEMSIM) |
| Requirement coverage of the 17 capabilities and the M9 part of `schematic-simulation-integration` | PASS | `check_requirement_coverage.py --milestone M9`: 76 of 76 exact/behavioral; over all classes 209 of 211 covered in the 17 capabilities, 1 deferred to M14 ("No runtime loading of executable code on iPadOS"), 2 informative uncovered ("ngspice host mechanics", "Statistical functions in ngspice"). `--capability schematic-simulation-integration` (all classes): 11 of 11. Note: "In-process execution on iPadOS" is in the script's M14 deferral list but counts as covered through the tags of SIM-ENG-09/-10; two tags name requirements that do not exist (`simulation-engine-embedding` "Reading vectors during a run", `plugin-api` "Script plugin memory accounting"; housekeeping, not an exit blocker) |
| `check_milestone_readiness.py --milestone M9` | PASS | `M9: ready` |
| Unit and property tests green | PASS | run 52080616082: every job green; linux-x64-gcc-latest `100% tests passed, 0 tests failed out of 11716`, macos-arm64-latest 11712 of 11712, `linux-asan` job 161036205449, `linux-tsan` job 161036205323; main run 52076676698 (80153afd1): 20 of 20 jobs green |
| Fuzz tests green | PASS for the M9 targets; OPEN outside M9 | 60 s per target on every PR (job 161036205314). Nightly 52043769485 (8d8072d54, 16 shards; the scheduled nightly now finishes): all eight M9 targets (`fuzz_lvs_setup`, `fuzz_lvs_spice`, `fuzz_lvs_verilog`, `fuzz_sim_deck`, `fuzz_sim_frames`, `fuzz_sim_meas`, `fuzz_sim_raw`, `fuzz_sim_runset`) ran 600 s clean in shards 10 to 14. The nightly is not green: **`fuzz_maze_route`** timeout (shard 1, job 160918391440; owner router-maze, M10) and, the night before, **`fuzz_oasis_reader`** UBSan at `drc/engine/context.cpp:137` (run 51883183044, shard 8, job 160407119155; owner DRC/OASIS) |
| LVS and non-numeric output byte-identical on the three platforms | PASS | `cross-platform determinism` job 161083193898: linux-arm64-clang, linux-arm64-gcc, linux-x64-clang-14, linux-x64-clang-latest, linux-x64-gcc-11, macos-arm64-latest and macos-arm64-xcode-oldest `identical vs golden-linux-x64-gcc-latest` (reference: LVS 108 cases, SIMADV 10) |
| Simulation results within tolerance on the three platforms (D20) | OPEN | The SIM/SIMADV engine replay runs only on Linux x86_64 (`engine-boundary-release`); `beta-e2e` runs the engine on Linux x86_64 and macOS arm64 (28 of 28 each) but checks `tpd` against the schematic run, not against another platform; "Result consistency" (`worker_host_ngspice_native_test.cpp`) checks two workers on one machine against 1.2 V. No job compares a deck set's results across the three CI platforms within tolerance, as D20 "Determinism" asks. Owner INTEGRATION (an engine-enabled SIM deck-set replay on macOS arm64 and Linux arm64, compared within `raw_tolerance`) |
| Each `netgen-compat` branch point tested in both modes | PASS | the decision-table rows name their per-mode tests (141 test cases in `tests/unit/{lvs,sim,schem}` name both modes or ON/OFF); green in run 52080616082 |
| `check_engine_boundary.py` | PASS | job 161036205530 `engine boundary OK (1 build tree(s) and the sources)`; local `engine boundary OK (the sources)` |
| `check_cleanroom.py` | PASS | local on 6bdc22943: `check_cleanroom: clean` |
| `check_third_party_notices.py` | PASS | local on 6bdc22943: `10 dependencies checked, 0 problems` |
| Legal review of the desktop ngspice linking (D-28, Q-SIM-20; PSP103 and `mosvar` terms; task 20.1) | USER | pending: the user's (counsel); never recorded by an agent |
| Security sign-off (D22, task 18.1) | PASS | agent review outside both LVS teams (2026-12-05), as D22 names; R10-SEC-5 implemented in M9 R11 (`deck_text.cpp`); `hefesto_security_tests` and `hefesto_security_confinement_tests` green in `linux-asan` job 161036205449. A human reviewer, if the user wants one, is the user's |
| PERF gates (D21) | PASS | `lvs-bench` (instructions against netgen): `cells` 3.440e9 (0.54 x, gate 3.843e9) and `hier1m` 0.565e9 (0.19 x, gate 2.543e9) in PR #235's Performance run 52080616044 (jobs 161036206013, 161036205972); `flat50k` 266.7e9 against 360.5e9 (0.74 x, gate 269.4e9) in run 52076676648, job 161023576279. `sim-bench` (run 52076676648, job 161023576242, Linux runner, w up to 3): overhead inv −22.9 %, rc1000 −0.3 %, sweep −0.5 % (gate 10 %), Monte Carlo speed-up 1.99 / 2.55 at w = 2 / 3 (required 1.2 / 1.8), `measured` storage 126 078 156 bytes against 206 460 453 for `all` (0.61). That run's failure is the maze-route job (outside M9) |
| PERF baselines recorded (tasks 19.1, 19.2) | OPEN | `bench/lvs` baselines and `bench/sim/baselines/linux-runner.json` are committed; **`bench/sim/baselines/m3-pro.json`** is from 2026-12-06 (713fd975a), before Q-SIM-32 to -40, and task 19.2 asks for a re-record at current main. Owner PERF, on the user's M3 Pro (macos-release engine build, about an hour of bench) |
| Retirement of `CORE-NOTIMPL-009` | PASS | `git grep -n CORE-NOTIMPL-009 -- src docs` on 6bdc22943: in `src/` only the retired row in `diag/codes.cpp` ("Retired in M9, never reused") and four comments recording the removal; in `docs/` the retired row of `codes.md`, history in `codes/{lvs,sim}.md` and the decision tables. `sim opt` answers `SIM-CMD-016` (R11-DEC-2) |
| `openspec validate --all --strict` | PASS | local on 6bdc22943: `Totals: 182 passed, 0 failed (182 items)`; OpenSpec Validate run 52100082805 success |
| Desktop Beta end-to-end cases on Linux x86_64 and macOS arm64 (task 20.2) | PASS | run 52080616082 `beta-e2e` jobs 161036205437 (Linux) and 161036205549 (macOS): `100% tests passed, 0 tests failed out of 28` each, no step skipped; also main run 52076676698, jobs 161023576092 and 161023576163 (28 of 28) |
| Clean-room roster attestation and outside licensing reviewer (task 2.1) | USER | pending: the user's personally and an outside person |
| The user's Desktop Beta sign-off (task 20.5), incl. live Linux X11/Wayland input and Orca | USER | pending: the user's (Linux input and Orca need Linux hardware) |

Unticked M9 tasks besides 2.1, 20.1 and 20.4 to 20.6, with what the latest notes leave: 3.8 (capture-fixed LVS texts, LVS spec team); 6.2 (NG-READ-04); 7.2 and 9.2 (their last named blockers, NG-SET-06/-09/-10 and NG-PROP-05, now replay or are decided: owner LVS implementation team, to re-check and tick); 13.1 to 13.4 and 14.1 (to be re-checked by the SIM workstream against the decided deviations); 14.2 and 17.2 (SIM-UI-03, viewer rendering); 15.3 (the `engine kill` text of R15-SIM-2 awaits the simulation spec team's review); 16.1 and 16.2 (the SCHEM-SIM cases above); 19.2 (M3 Pro baseline).

### M9 exit table (design D25), as of the exit review (2026-12-22, origin/main 506556ca7)

Earlier state: round 10 (2026-12-05/06, `ci.yml` run 47616515717 on the round's branch). Evidence below is from main after PR #190: `ci.yml` run 50971773249 (506556ca7), Performance run 50971058179 (abd98aa4d).

| Exit item | Status | Evidence |
|---|---|---|
| LVS, SIM and SIMADV (M9 part) goldens pass under D19's comparators | not met | LVS (linux-x64-gcc-latest job 157364927056): 51 pass, 63 deviations, 2 skip (NG-PDK-02/-03 without the gf180mcu/ihp netgen sets on that leg); most deviations wait for the netgen top-level console commands (D-34 import) and pin tables of pairs that are not equivalent (tasks 6.x, 7.x, 9.x, 10.x, 12.1). SIM/SIMADV with the engine (`engine-boundary-release` job 157358829942): 9 pass, 84 deviations (48 SIM and 29 SIMADV deferred to M9, 7 to M14) |
| SCHEM-SIM-01/02, the D17 SCHEM-SIM cases, SCHEM-LVS-01 | partly met | SCHEM-LVS-01 replays under the approved deviation Q-SCHEM-82 (`layout.spice` and `inv_1.spice` match; consoles not printed). SCHEM-SIM-01/02/04..07/10 skip (no ngspice PDK sets and no engine on the golden legs), SCHEM-SIM-08/09 deferred to M9 (16.1, 16.2) |
| Requirement coverage of the 17 capabilities and the M9 part of `schematic-simulation-integration` | partly met | `check_requirement_coverage.py --milestone M9`: 76 of 76 exact/behavioral; all classes 207 of 210 after round 11 (HOUSEKEEPING, branch `m9-round11-housekeeping`): the 2 iPadOS-only `simulation-engine-embedding` requirements deferred to M14 (R11-DEC-1), the other 4 native ones covered by `tests/unit/platform/worker_host_ngspice_native_test.cpp`. Uncovered: `simulation-ui-and-crossprobe` "Viewer state persistence" (views workstream, round 11) and 2 informative. `schematic-simulation-integration` 11 of 11 |
| Unit, property and fuzz tests green; three-platform identity and tolerance (D20) | met on main (PR legs); 10-minute fuzz met on `m9-round11-housekeeping` by dispatch | `ci.yml` run 50971773249: every job green, `cross-platform determinism` (job 157413776342), ASan/UBSan, TSan, 60 s fuzz. The scheduled nightlies on main were cancelled 2026-12-18 to -22 (150-minute job timeout). Round 11: all 98 targets ran 600 s each in five dispatches of `fuzz-nightly.yml` (runs 51047839725, 51047844726, 51047850593, 51047858339, 51047864387; at most 3 targets per shard, longest job 128 min); two findings fixed with regression tests (`fuzz_tcl_sandbox` working directory, `fuzz_def_reader` use-index bin overflow) and their 600 s re-run on the branch: run 51078255392 (fuzz_tcl_sandbox 600 s clean, shard 5 job; the run was cancelled after its other shards had nothing to run) and 51105227785 (fuzz_def_reader 600 s clean, 149 100 runs). The scheduled nightly needs PR #204's sharding (and see the round-11 findings on the build time) |
| Each `netgen-compat` branch point tested in both modes | met for the rows recorded so far | per-row tests named in the decision table |
| `check_engine_boundary.py` | met | `engine boundary OK`, job 157358829942 |
| `check_cleanroom.py` | met | `check_cleanroom: clean` (local, 506556ca7) |
| `check_third_party_notices.py` | met | `10 dependencies checked, 0 problems` (local, 506556ca7) |
| Legal review of the desktop ngspice linking (D-28, Q-SIM-20; PSP103 and `mosvar` terms) | not met | the user's (counsel); never signed by an agent |
| Security sign-off (D22) | met (agent review) | reviewed 2026-12-05 (task 18.1); `linux-asan` green in run 50971773249 |
| PERF gates (D21) | not met | `lvs-bench`: `cells` and `hier1m` met; `flat50k` 5.09 x netgen (1 834.5e9 against 360.5e9 instructions, job 157358702054, NOT MET; round 12: 264.1e9, 0.73 x, met in Performance run 51812324094 with identical outputs, baseline recorded; design "As landed (LVS PERF, M9 R12)"). `sim-bench` on the Linux runner (job 157358702331): inv 5.9 %, rc1000 9.0 %, sweep 9.2 % (gate 10 %, met), Monte Carlo 2.05 / 2.81 at w = 2 / 3 (met), `measured` storage 126 319 314 bytes against 206 560 092 for `all` (0.61); round 11 committed that report as `bench/sim/baselines/linux-runner.json` (revision abd98aa4d); the M3 Pro baseline (`m3-pro.json`, c6a656d9f) still predates Q-SIM-32 and its re-record is deferred (19.2) |
| Retirement of `CORE-NOTIMPL-009` | met on `m9-round11-housekeeping` | `sim opt` answers `SIM-CMD-016` until M11 (R11-DEC-2; test "sim opt answers SIM-CMD-016 before M11, never CORE-NOTIMPL-009, in both compat modes"); `lvs/not_implemented.*`, `sim/not_implemented.*` and `kM9NotImplemented` removed; the row reads "Retired in M9, never reused"; `git grep -n CORE-NOTIMPL-009 -- src` finds only the retired row and four comments recording the removal |
| `openspec validate --all --strict` | met | 179 passed, 0 failed |
| Desktop Beta e2e on Linux x86_64 and macOS arm64 | partly met | `beta-e2e` jobs 157358829807 (Linux) and 157358829960 (macOS): 22 of 24 each; `e2e.beta.ihp.simulate` and `.postlayout` skip (no compiled-in sg13g2 OSDI models); the `sg13g2_inv_1.sch` cross-check and the schematic half of the broken-variant cross-probe open |
| Clean-room roster attestation and outside licensing reviewer (2.1) | not met | the user's personally / an outside person |
| The user's Desktop Beta sign-off (20.5), incl. live Linux X11/Wayland input and Orca | not met | macOS half delegable once 20.2 is green; Linux X11/Wayland input and Orca need Linux hardware |

## As landed (HOUSEKEEPING, M9 R11)

Branch `m9-round11-housekeeping` (2026-12-22), from origin/main ad8b30895. On neither LVS team; no netgen or xschem source read.

- **sim-bench baselines (19.2).** `bench/sim/baselines/linux-runner.json`: the `sim-bench` report of Performance run 50971058179, job 157358702331 (revision abd98aa4d, w up to 3), in `m3-pro.json`'s schema. No gate, workload or existing baseline changed. The M3 Pro re-record at current main is deferred (macos-release engine build plus about an hour of bench on a shared Mac).
- **Requirement coverage (R11-DEC-1).** `scripts/check_requirement_coverage.py` lists "In-process execution on iPadOS" and "No runtime loading of executable code on iPadOS" as deferred to M14. `tests/unit/platform/worker_host_ngspice_native_test.cpp` (built and run with `HEFESTO_BUILD_NGSPICE=ON`, as `worker_host_ngspice_test.cpp`) covers "ngspice embedded as a library" (adapter, `sim engine` and `pin.json` agree on `47-hefesto<level>`; the versioned library name; a divider runs in the worker), "ngspice build configuration and license hygiene" (the manifest's components and licenses, no GPL-only part, per-file SPDX of the SuiteSparse parts, patches 0001 to 0005, OpenMP off, `table`/`d_process`/`d_cosim` excluded), "OSDI compact models" (with `hefesto_osdi_static_only`, `osdi` of a module that is not built in fails with the spec's message and opens no file) and "Cross-platform result consistency" (the divider is bit-identical in two fresh workers and 1.2 V within the voltage tolerance). `--milestone M9`: 76 of 76 exact/behavioral; all classes 207 of 210 (2 deferred to M14); uncovered "Viewer state persistence" (views workstream) and 2 informative. The test target gains the compile definitions `HEFESTO_NGSPICE_LIBRARY` (`$<TARGET_SONAME_FILE:ngspice-hefesto>`), `HEFESTO_NGSPICE_MANIFEST`, `HEFESTO_NGSPICE_PIN` and links nlohmann_json.
- **`CORE-NOTIMPL-009` retired (R11-DEC-2).** `sim opt` answers `SIM-CMD-016` `sim opt: not available before M11 (simulation-optimization-hooks)` in both modes (`viewer_cmds.cpp` `delegated_cmd`, `cmd_codes::kOptBeforeM11`); `lvs/not_implemented.*`, `sim/not_implemented.*`, their `sources.cmake` lines and `diag::codes::kM9NotImplemented` are removed; the row reads "Retired in M9, never reused. Was: ..." (`diag/codes.cpp`, `docs/diagnostics/codes.md`; array size unchanged). Tests: `tests/unit/sim/cmd/opt_m11_test.cpp`; the lvs and sim scaffold tests and `lvs/cmd/cmd_test.cpp` now name the code as a string (minimal edits outside this workstream's area, needed because the constant is gone). `schematic export pdf|png` keeps `CORE-NOTIMPL-007` (R11-DEC-3; spec row corrected).
- **Nightly fuzz.** Cause of the cancelled nightlies: the `linux-fuzz` build takes 55 to 100 minutes, then 12 or 13 targets at 10 minutes per shard exceed the 150-minute job timeout (run 50953203752). Without editing the workflow (PR #204 owns it), all 98 targets ran 600 s in five dispatches on copies of main (rounds of the sorted target list modulo 5, at most 3 targets per shard). Findings: `fuzz_tcl_sandbox` left the sandbox root as the working directory, so libFuzzer could not write the relative corpus path (fixed in the target; CTest `fuzz-seeds.fuzz_tcl_sandbox.relative-corpus`); `fuzz_def_reader` found signed int overflows in the use-index bins (`db/use_index_bins.cpp`, the bpBins.c port: the bin count of roundUp in run 51047844726, then a bin corner past INT_MAX in bin_area in re-run 51078255392); extents, bin counts, offsets, bin corners and the doubled box of a second rebuild are now computed in 64 bits and held to the int range, equal to Magic's wherever Magic's numbers fit an int (tests "Use index: a bounding box about 2e9 units wide bins without overflow, in both magic-compat settings" and "Use index: a cell spanning more than INT_MAX bins and rebuilds without overflow, in both magic-compat settings", both failing without the fix; the input is a `fuzz_def_reader` seed, replayed under UBSan by `linux-asan`). No new crafted-input cap was needed.

## As landed (VIEWS, M9 R11)

Branch `m9-round11-views` (2026-12-22; DESIGN, SHELL, SIMENG and NGBUILD, on neither LVS team; no netgen or xschem source read).

- **Live points (17.2, SIMENG).** Additive `sim::JobRecord::live` (`LivePoints`: vectors in first-streamed order, `dropped`, `resets`, `serial`) and `kMaxLivePoints` (4 000 000 per vector, R10-SHELL-2; later points dropped and counted). The engine thread appends each `on_data` point to a per-job buffer; `poll()` moves the buffer into the record before it applies the engine's events. Additive `EngineCallbacks::on_vectors_reset`, called by `WorkerEngine` on protocol 2's `vectors_reset`: the job's live points are voided. A job's live points are freed when it reaches a final state (its final vectors replace them). Tests `tests/unit/sim/engine/live_points_test.cpp` (points before the end, the cap, reset) and `worker_engine_test.cpp` "vectors_reset reaches on_vectors_reset".
- **Shell live traces.** `MainWindow::poll_sim_jobs` (each frame while a job loads or runs): `JobManager::poll`, `store_finished_jobs`, and a redraw of the shown job from `JobRecord::live` gated by `LiveTraces::due` (at most 10 per second, only on a change). The viewer subscribes to the engine's per-point data while it is shown (`subscribe_live_data`). A trace still live after the final vectors (a name the result does not carry) reloads the job's traces. Test `tests/unit/shell/waveform_live_test.cpp`.
- **Viewer hook (17.2).** Additive `sim::ViewerHook` and `Session::viewer`; `viewer_cmds.cpp` routes `sim view`, `sim cursor` and `sim probe -selection` to it when set (the `sim opt` branch untouched); headless, `probe -device` and `annotate` keep `sim <option>: requires a layout or waveform window`. The shell's `waveform_commands.hpp` implements `view panel add|remove`, `view trace add|remove`, `view axis`, `view fit` and `cursor a|b [<x>]` over `WaveformViewer`, which gained stacked panels (`panel` per trace, bands of the plot), a y axis mode and placeholders. Tests `tests/unit/shell/waveform_commands_test.cpp` (both paths through the real `sim` command).
- **Run-set, corner, Monte Carlo and yield views (17.2).** `runset_view.hpp` (toolkit-free, over `sim::evaluate_run_set`, `run_set_matrix`, `histogram`, `wilson_yield`) and the Run set card (`runset_panel.cpp`, the Waveforms header's Run set button). Tests `tests/unit/shell/runset_view_test.cpp` (a temperature sweep, a corner set, a Monte Carlo run through the `sim` command with the fake engine).
- **Viewer state persistence.** `waveform_views.hpp`: `simulations/<testbench>/views.json` restored when a testbench becomes current and written when the viewer changes; placeholders `missing: <vector> [<job>]`; limits (row R11-SHELL-1): 1 MiB, 64 panels, 1 024 traces, a malformed file refused whole (SIM-CMD-014). Test `tests/unit/shell/waveform_views_test.cpp` ("Deleted job", "Oversized views file"). `check_requirement_coverage.py --capability simulation-ui-and-crossprobe --classes native`: 14 of 14.
- **CI captures.** `ci.yml` desktop legs, step "Capture the LVS browser, a layout cross-probe, the Simulate panel and the viewer commands" (not gating; artifact `lvs-browser-captures-<leg>`): EX-026's `ex` against Hefesto's own `ext2spice lvs` netlist, `lvs probe net 1 d`, a click on the LVS chip (`lvs-browser-<leg>.ppm`); the Simulate button (`simulate-<leg>.ppm`); the viewer commands (`views-<leg>.ppm`). The app prints `hefesto: lvs chip at …` and `hefesto: simulate button at …` after an `--input` script. Local GUI check of the same runs recorded in `docs/design/m9-ui-conformance.md` (delegated sign-off).
- **sg13g2 OSDI in `beta-e2e` (20.2, NGBUILD).** Both legs build OpenVAF-reloaded and the six sg13g2 modules as `ngspice.yml` job `openvaf` does (cached per runner, keyed on the OpenVAF and IHP pins and `osdi_static.py`), configure `HEFESTO_NGSPICE_OSDI_DIR`, check that `ngspice-manifest.json` lists six modules, and allow no skipped step. `docs/building.md` "OpenVAF and the compiled-in OSDI models".
- **Built-in OSDI modules reach the engine (20.2, SIMENG).** `sim::job_load_options`: after the PDK initialisation commands, a descriptor that names OSDI modules adds `set hefesto_osdi_static_only` and `osdi <module>.osdi` per module (names of letters, digits and `_` only), which patch 0001 resolves by basename to the built-in module. Before, nothing asked for them, so the first `beta-e2e` run with the modules built in (run 51055064989, macOS job 157636673880) still skipped the IHP steps with `Unknown model type psp103va`. Regression test `tests/unit/sim/engine/osdi_load_test.cpp`. Row R11-SIM-8 (raised as R11-SIM-V1).
- **CI.** `ci.yml` run 51069746960 (branch `m9-round11-views`): `beta-e2e` Linux x86_64 (job 157687262272) and macOS arm64 (job 157687262432) 24 of 24 steps each, `e2e.beta.ihp.simulate` and `e2e.beta.ihp.postlayout` included, no step skipped; `ngspice-manifest.json` lists the six modules on both. Every other job of the run is green (20 jobs); the desktop legs uploaded `lvs-browser-captures-<leg>` (linux-x64-gcc-latest job 157722100180: the LVS browser after the probe, the Simulate panel with the testbench row, the viewer commands).
- **Complexity.** clang-tidy `readability-function-cognitive-complexity` at threshold 12 reports nothing in the changed files.
- **Left open.** Pan/zoom input and iPad gestures of the viewer; a capture of a running job's live traces and of the run-set card (no engine on the desktop legs); the `sg13g2_inv_1.sch` cross-check (no pinned set holds it; NOTE kept) and the schematic half of the broken-variant cross-probe (LVS workstream).

## As landed (SIMGOLDEN, M9 R11)

Branch `m9-round11-simgolden` (team: either; schem/** untouched). Golden captures only in CI (golden-capture.yml).

- **Hefesto sides of the SIM and SIMADV cases.** `hefesto.tcl` of every case now writes what `run.sh` writes, from a shared prologue (`sim_cases.HV_PROLOGUE`): `values.csv` rows of the echoed ngspice expressions (`v(out)[length(time)-1]`, `mag(v(out)[10])`, ... evaluated over `sim vector`), `exit.csv` (0 when the run's job or run-set point completed, else 1), `messages.txt` (the lines of each job's `log.txt` that `run.sh`'s grep keeps, the work folder written `<work>/`) and the raw files through `sim export`. A case's reference runs are replayed as raw-deck jobs in their order (`sim_cases.compared_runs`, one engine per PDK). The Hefesto decks keep the reference decks' titles and line numbers (ngspice's messages name lines), name their inputs relative to the project folder, and leave the PDK model lines to the descriptor (`sim pdk`, `sim corner`); PDK cases set `PDK_ROOT={work}/input/pdk` and every SIM case `requires_engine`. The SIMADV run-set cases write one `exit.csv` row per point, and the level texts come from the run set's `points.csv`.
- **Raw export (R11-SIM-1, R11-SIM-2).** `sim export` writes `Title:` from the job's stored deck (ngspice's case folding with magic-compat ON, the spec's form OFF), ngspice's analysis names as `Plotname:`, the vectors after the scale in ngspice's `namecmp` order and `grid=3` on a geometric frequency scale. Before, the title was the job id and the plot name `tran1`, so no exported file equalled ngspice's. `result.raw` is unchanged.
- **Monte Carlo (R11-SIM-3).** A process statistical parameter the deck assigns itself replaces that assignment in place (SIMADV-MC-12 ran the nominal value in every sample).
- **Re-authored references.** SIMADV-MC-04..-08 and -12 used sample index 1 for the first sample; the spec's index is level − 1 (0-based), as MC-01 and the implementation. INV130's supply factor scaled the input pulse and the measurement levels too; a supply factor scales only the stimulus marked supply ("Corners"). SW-03, -06, -10, MEAS-08, -09, MC-04..-08, -12 and SIM-NET-11 (whose `deck_sha256` is the Hefesto deck's) need a new capture: golden-capture run 51058123655 failed building the reference image (OpenVAF download 404 in `tools/golden/container/Containerfile`, pre-existing: run 51042638867), so they stay deferred ("capture pending").
- **R10-SEC-5.** Implemented in `deck_text.cpp` (`forbidden_set`, `outside_redirection`); spec scenario "Process-starting commands and redirection outside the job folder".
- **pdk import.** `<variant>/libs.tech/hefesto/simulation.json` (`initCommands`) is checked at import (`sim::check_descriptor_file`, SIM-DECK-026/-027, 1 MiB limit, R11-SIM-6); the pinned-set test is required on `engine-boundary-release`, whose replay passes `--require-inputs` for the 26 PDK cases.
- **Left (deviations.toml, with reasons).** Layout DUT cases (SIM-NET-01..04, -12, SIM-RES-06, SIM-UI-04..06); one plot per job (SIM-RES-01 noise/tf, -11, SIM-RUN-03); Hefesto's refusals before the engine (R11-SIM-5: SIM-CMD-04, SIM-ENG-06, SIM-NET-08, -11); the stray-.spiceinit run of SIM-ENG-02 (R11-SIM-4); ngspice batch-mode lines (R11-SIM-7: SIM-RES-02, -03, -09); sg13g2 OSDI (SIM-ENG-13, SIM-NET-07); SIM-UI-03 (viewer); SIMADV-CO-04, MC-10, MC-11, MEAS-04..07 (SW-08 fixed: its script inverted the wrong resistor). SCHEM-SIM (16.1, 16.2) not done this round.
- **Open items for other owners.** The job manager ends a run with `doAnalyses: TRAN: Timestep too small` / `run simulation(s) aborted` `completed`, and fails a job on a failed `.meas` (`Error: measure ... failed`); a deck's `.option scale` stays in the engine for the next deck (sky130 then gf180 in one engine: no model bin); R10-PERF-3 needs a JobManager call that frees a final job's vectors.

## As landed (LVS, M9 R11)

Branch `m9-round11-lvs`, LVS implementation team (Q-LVS-30 clean room: the lvs-* specs, the decision table, `LVS.md` and the committed NG-* captures only; no netgen reader).

- **Top-level netgen commands (D-34, task 12.1).** `hefesto-cli --netgen` defines each setup and query command (`readnet`, `readlib`, `cells`, `ports`, `property`, `permute`, `equate`, `ignore`, `model`, `global`, `convert`, `flatten`, `format`, `log`, `nodes`, `elements`, `instances`, `contents`, `describe`, `leaves`, `writenet`, `canonical`, `help`) as `::netgen::<c>` and, except `format` and `global`, unqualified in place of Magic's (src/cli `import_netgen_commands`). They run through `lvs::run_console_command` (lvs/cmd/console.cpp) and `lvs::run_setup_console_command` (lvs/setup/setup.cpp) on the session database: `SetupContext::session_files` is `Session::loaded`, a top-level read adds a file there numbered from `Session::next_file`, reads go through the file service directly (`console_command`; the X-3 sandbox still bounds setup files), and the reader's messages go to the console's sink. The global setup state of the top-level commands is `Session::console_setup`. The interactive comparison commands (`compare`, `iterate`, `run`, `verify`, `restart`, `print`, `exhaustive`, `symmetries`, `matching`, `reinitialize`) are not imported yet.
- **The setup of an `lvs` run in the console** (netgen-compat ON) sees every file of the session besides the two circuits (`Netlist::session`), so `property default` and `permute default` reach them (NG-ALG-05, NG-PROP-01/-03/-04); a wildcard cell reference still names the compared files only (NG-PROP-07). After the run, the pair's files stay `-circuit1`/`-circuit2` for later commands (`Session::console_circuits`; NG-SET-14/-15/-16).
- **`log`** (lvs/cmd/console_log.cpp, `Session::console_log`): `file`, `start`, `resume`, `end`, `suspend`, `reset`, `echo`, `put` with the lvs-reports texts; netgen-compat ON adds `Logging to file "<f>" enabled|disabled` (NG-REP-05; proposed R11-LVS-2).
- **Reader.** `Cell::call_keys` keeps the keys that calls and cards pass to a defined class that are not properties of interest; with netgen-compat ON `property add` of one prints `Device <c> already has property named "<k>"` and `property default`'s delete of one prints nothing (NG-PROP-06/-16/-17, NG-HIER-13/-18, NG-SET-05; R11-LVS-6). A call passing a parameter its defined subcircuit does not declare warns `Warning:  Property <k> passed to cell <c> which does not define a default.` (LVS-READ-030, uncounted, both modes). Duplicate-cell lines are uncounted notes on stdout with netgen-compat ON (NG-READ-05; R11-LVS-1). Bug fix: a read that stops at binary input keeps what it read and returns its file number in both modes (lvs-netlist-input "Unknown card of mostly non-ASCII bytes"; it failed and kept nothing).
- **Console texts.** A failed top-level read prints its message (unknown type on stdout, missing file on stderr; netgen-compat ON names a missing SPICE file `Error in SPICE file read: No file <f>`) and returns -1 (R11-LVS-4); with netgen-compat ON a failed cell lookup's result ends in a line end (R11-LVS-5) and a missing setup file's error is printed between empty lines (NG-SET-02; R11-LVS-3). `describe` prints the contents-block text (`lvs::describe_cell`) and `contents` netgen's object dump (lvs/setup/contents.cpp), both informative and the same in both modes; netgen's top-level `nodes` takes `?element? ?cell file?`. `permute default` prints `No such pin <p> in model <c>` for a class lacking a pin (NG-SET-19).
- **Pin order.** With netgen-compat ON the pin pairs of the `-list` result and `comp.json` follow the order in which circuit 1's instances first reach each pin's net (NG-REP-01; R11-LVS-8); `comp.out` pin rows are unchanged (compared as a set, Q-LVS-2).
- **Not landed** (deviations kept, reasons in `tools/golden/authoring/lvs_cases.py`): pin tables of pairs that are not equivalent and the netgen line `Port matching may fail to disambiguate symmetries.` (NG-HIER-04/-12, NG-PIN-02/-05, NG-RED-03/-09, NG-REP-04/-07), refinement next to illegal classes (NG-HIER-11), proxy net numbering (NG-PIN-10), NG-SET-09's pre-match flatten, the reader summary and warning cap that the captures do not show (NG-READ-03/-04/-08; R11-LVS-7, approved, spec text pending), `Cell:` lines and Tcl lists in netgen's hash order (NG-READ-05/-06/-07, NG-SET-06), Verilog and `.sim` naming (NG-READ-09/-10/-11), the quote rule (NG-READ-14), Tcl's Latin-1 output encoding (NG-NAME-04) and the interactive comparison commands (NG-ALG-07, NG-SET-11).

## As landed (INTEGRATION, M9 R11)

Branch `m9-round11` (PR #215, 2026-12-22): the lvs, simgolden, views and housekeeping branches merged on origin/main ad8b30895, then origin/main 217a760e8 (PR #213, the capture image builds OpenVAF from source). On neither LVS team; no netgen or xschem source read.

- **Decision rows.** R11-LVS-1..8, R11-SIM-1..8 (R11-SIM-V1 renumbered R11-SIM-8) and R11-SHELL-1..2 recorded as approved 2026-12-22 under the standing rules (`docs/decisions/m9-decision-table.md` "Rows of round 11 recorded at integration"; open-questions LVS, SIM, UI). R11-SIM-4, -5 and -7 are also recorded as Q-SIM-34, -35 and -36, the headings the decided golden deviations name (`sim_cases.DECIDED`). R11-LVS-7 is approved, but its lvs-netlist-input text is left to the LVS spec team.
- **Job manager.** ngspice's `doAnalyses: TRAN:  Timestep too small ...` and `run simulation(s) aborted` fail the job ("Convergence failure"; SIM-RES-03's `exit.csv` replays). The answers to R11-SIM-8's OSDI preload on an engine built without the modules (`Error: OSDI model '<m>' is not built into this app`, `Error: Library <m>.osdi couldn't be loaded!`) are logged without failing the job. Before this fix, every sg13g2 job failed on the default engine build, resistor decks included (SIMADV-CO-02). Both fixes have regression tests in `job_manager_test.cpp`.
- **Golden.** `lvs-canonical` compares runs of `Cell: <c> (instanced <k> times)` lines as a set (NG-READ-05 replays; NG-READ-07's stdout replays). The Hefesto-side `hv_log` skips the OSDI preload answers. Local replays: all suites 1042 pass, 159 deviation, with the 7 failures all from environment (6 PLUGIN cases whose samples were not staged, and NG-READ-05, which this integration fixed); SIM and SIMADV with the engine 47 pass, 46 deviation, 0 fail, and 55 pass, 38 deviation, 0 fail after the 12 re-authored cases were captured (golden-capture run 51168898394; SIMADV-MC-04 and MC-05 differ on the sky130 mismatch seeding, an open item, and MC-07 needs the sg13g2 OSDI modules on the engine leg). On CI the engine leg (ci.yml run 51143156351, job 157944385296) gave SIM and SIMADV 47 pass, 46 deviation, 0 fail, and `beta-e2e` passed 24 of 24 on Linux and macOS (IHP simulate and postlayout included).
- **Test fix.** `huge_extent_test.cpp` computed its positions with an int overflow (UBSan on `linux-asan`); they are now computed in 64 bits.
- **Security and spec.** `m9_deck_hostile_test.cpp` lists the R10-SEC-5 escapes. `simulation-engine-embedding` "OSDI compact models" has an as-implemented paragraph on the preload.

## As landed (LVS PERF, M9 R12)

Branch `m9-round12` (2026-12-25), from origin/main 0619ebb52. Implementation inside the LVSALG module; no netgen source read. Task 19.1, `flat50k` (5.09 x netgen in Performance run 50971058179).

- **Cause.** The 25 000-inverter chain refines from both ends, one stage per round: 12 501 rounds. Each round sorted the large unresolved class by key, built and sorted a heap-allocated signature for every vertex of it, summed net keys over the supply nets (50 000 pins each), and scanned every class several times with linear-time legality counts. Each round was linear in the circuit, so the run was quadratic with a large constant.
- **Change (results unchanged).**
  - *Incremental signature check.* `Partition::stale`/`moved`: the fresh members of a class share one signature. A split records every group except the largest as moved, and the other partition marks those vertices' neighbours stale (Hopcroft's rule: a vertex next to none of the smaller groups still sees the class in one group). Merged classes (`rebuild_class_of`) or a left-out neighbour class, now or at the previous split, make every vertex stale.
  - *Lazy net keys.* Net keys are summed only for the classes that split this round. Device keys are still computed for every device, because they carry over.
  - *Grouping.* A majority vote finds the most frequent key, and only the vertices with other keys are sorted. Signatures are written into reused buffers.
  - *Constant-time checks.* `legal`/`matched_pair` work in constant time, because members are kept in vertex order. `combine_illegal` returns early when every class is legal.
  - *Order kept.* Class order, the labels drawn from the generator, and therefore every output are unchanged.
- **Evidence (M3 Pro, Release).** Instructions retired by the op script: `flat50k` 1 574.6e9 → 206.1e9, `cells` 3.84e9 → 3.47e9, `hier1m` 2.24e9 → 0.55e9. The `comp.out` of the three workloads is identical. The LVS golden replay outputs (`replay.py --output-dir`) are byte-identical between the old and new binary: 77 pass, 36 deviation, 4 skip. `ctest -R lvs`: 596 of 599 pass (the three `fuzz_lvs_*` seed runs are not built without fuzzing). New test: "A long chain refines one stage per round". It fails when the stale marking is removed.
- **x86_64 (Performance dispatch run 51812324094, commit 27ec26ea7).** `flat50k` 264.1e9 against netgen's 360.5e9 (0.73 x, met), `cells` 3.418e9 (0.54 x), `hier1m` 0.505e9 (0.17 x). The `flat50k` baseline is recorded in `bench/lvs/baseline.json` (`lvs_bench.py --record`); the gate, workloads and the other baselines are unchanged. Task 19.1 ticked.

## As landed (round-11 fix pass, PR #215 review)

Fixes of the adversarial review of PR #215, each with a regression test that fails without it; both compat modes unless said.

- **Viewer.** A `views.json` axis scale that is not a string is refused with `SIM-CMD-014` (nlohmann's `value()` threw and aborted the desktop app). `sim view panel add` beyond 64 panels and `trace add` of a 1 025th trace are refused with `SIM-CMD-001`, so a saved view always loads again (R11-SHELL-1).
- **Live points.** A point dropped at `kMaxLivePoints` marks the buffer fresh, so `LivePoints::dropped` keeps counting once every vector is at its limit.
- **Control sections.** `set`/`setcs` lines are checked for `unixcom` among all their variables; backquotes, `alias` and `$` command words are refused (new row R11-SEC-1).
- **Job outcome.** "Job lifecycle" now names the failure lines the job manager uses (new row R11-SIM-9) and the R11-SIM-8 exception; scenario "Convergence failure" quotes ngspice's lines.
- **PDK descriptor.** The shipped `simulation.json` is checked at import only (spec and R11-SIM-6 text corrected; reading it at job time is an open item for SIMDECK); a refused re-import keeps a version installed before it.
- **Raw export.** `noise3`, `noise4`, ... get ngspice's plot names by parity.
- **LVS console.** `log file` while logging prints `Closed old log file` with `netgen-compat` ON only (R11-LVS-2; the `lvs-reports` table and `open-questions/LVS.md` wording are an open item for the LVS spec team). `LVS-READ-030` moved after `-029` in `lvs/read/codes.hpp`.
- **Decision IDs.** Q-SIM-34..36 withdrawn as duplicates of R11-SIM-4, -5, -7; `tools/golden/tests/test_deviations.py` accepts `R<n>-` headings and `deviations.toml` names the R11 rows.

## As landed (LVS, M9 R13)

Branch `m9-round13-lvs`, LVS implementation team, no netgen reader; written from the specs, the approved rows and the committed captures. Rows R13-LVS-1 to -4 and R11-LVS-7's implementation are in `docs/decisions/m9-decision-table.md` "Round 13".

- **Reader (R11-LVS-7).** `lvs/read/spice_reader.cpp`: `FileState::text` keeps the current logical line; with `netgen-compat` ON `warn` reports every warning (no cap), `with_line` appends `line number <n> = '<line>'` to the `.ENDS`, missing-`.ENDS`, parameter-list and self-instance messages (one diagnostic, two lines), and `summary` prints nothing. OFF is unchanged.
- **Console comparison (R13-LVS-2).** `lvs/hier/console_compare.{hpp,cpp}` (`ConsoleComparison`): `start` runs the per-pair flow up to the comparison through `hier_detail::prepare_compared_pair` (`PairRun::prepare_console`: preparation, reduction, summary) and keeps the `Comparison`; `iterate`, `run`, `verify` (with the mismatch reports), `restart` (counts-only summary) and `equate`. `lvs/cmd/console_compare.cpp` adds the console commands and resolves the two cells with `setup::resolve_console_cell`; `Session::console_comparison` holds the pair, and every other console command and `lvs` drop it. A compare attempt now writes its empty line and `disconnected node` lines before the contents blocks (`prepare.cpp`; the `lvs` log and console replays are unchanged).
- **Pin matching (R13-LVS-3, -4).** `PinMatchInput::classes` carries `Comparison::illegal_net_classes()` of a pair that is not equivalent; `partner_nets` pairs the k-th circuit-1 net of a class with its k-th circuit-2 net and `partners_of_second` names the class's circuit-1 net for an extra circuit-2 net. `PinMatchInput::empty_table` (ON, circuit 1 with more nets) writes the table without rows and returns 1.
- **`ports` (R13-LVS-1).** An unnamed port prints `(no pins)`.
- **Replay.** LVS golden replay 85 pass, 0 fail, 28 deviation, 4 skip (main 77, 36, 4). Not landed: the refinement next to illegal classes (NG-HIER-04, -11, -12; R6-15), NG-READ-04's nesting (spec gap), the Verilog and `.sim` naming (NG-READ-09..11), quotes (NG-READ-14), Tcl hash order (NG-READ-06, NG-SET-06), NG-PIN-04, -08, -09, -10, NG-PROP-05, NG-REP-08, NG-SET-09 and NG-NAME-04; `print`, `exhaustive`, `symmetries`, `matching` and `reinitialize` at the console.

## As landed (LVS, M9 R14)

Branch `m9-round14-lvs`, LVS implementation team, no netgen reader; written from the specs, the approved rows, the committed captures and netgen's public reference manual. Rows R14-LVS-1 to -10 are in `docs/decisions/m9-decision-table.md` "Round 14".

- **Console channels (R14-LVS-6).** `lvs::latin1_channel_text` (`lvs/cmd/console.cpp`); `hefesto-cli --netgen` with `netgen-compat` ON passes its console text (diagnostics, `puts`, raw command text) through it (`src/cli/app.cpp`, `MagicConsole::channel_encoding`). Files keep their bytes.
- **Reader.** `.sim` names `<type><k>` per type and nets created in field order, `e` without length and width when ON (`sim_reader.cpp`; R14-LVS-5); `contents` lists an instance's first-reached nets in creation order (`setup/contents.cpp`). Verilog placeholders: one uncounted `Creating placeholder cell definition for module <m>.` line and, on a SPICE replacement, the `_PLACEHOLDER_` pin table when ON (`verilog_reader.cpp`, `spice_reader.cpp`; R14-LVS-7). `No node '<inst>/<net>' found in current cell '<parent>'` (`LVS-READ-031`) for a called cell's global without a port, ON (`spice_cards.cpp` `note_global_nets`; R14-LVS-8). The lexer follows the spec's quote rule (a closed quote opens a string after any character but a digit before `'`; `Tokenizer` in `spice_lexer.cpp`), a value with a quoted section is an expression (`is_expression_text`), and a type-mismatch line quotes its strings (R14-LVS-9).
- **Hierarchy and reports.** A proxy pin's parent net is `dummy_<pin position>` (`pins.cpp`; R14-LVS-3). `PropertyError` carries the compared numbers and `comp.json` writes them (`fragments.cpp` `error_values`; R14-LVS-4). The compare queue pairs per run (`queue.cpp`): a pair whose two cells an earlier run on the kept databases matched is skipped, a kept matched cell pairs with a newly read one (fix; NG-HIER-06's stdout).
- **Setup.** The implied `property add` result follows lvs-setup-file "Option words" (fix; NG-SET-06).
- **Console commands (R14-LVS-1).** `lvs/cmd/console_compare.cpp` routes `exhaustive`, `symmetries`, `matching`, `print` and `reinitialize` (`matching_command`, `print_command`, `inspect_command`); `ConsoleComparison::exhaustive`, `symmetries`, `matching`, `print_classes` (`lvs/hier/console_compare.cpp`) read the new `Comparison::classes(bool nets)` (`ListedClass`, `ListedVertex`: names, circuit, label, key, legal, symmetric). `reinitialize` moves `Session::loaded` into the new `Session::retired`, since the kept comparison still refers to it; `cells` with a kept comparison lists twice with netgen-compat ON (`run_console_command`). Texts from NG-ALG-09; its stdout is decided (labels, keys and class order).
- **Golden.** NG-READ-08 re-authored (the absolute include written at run time) and NG-ALG-09 added; both captured by `golden-capture.yml` run 51923841034. Decided: NG-ALG-09's stdout (R14-LVS-1), NG-READ-10 (R14-LVS-2), NG-READ-06 and NG-SET-06's list order (R14-LVS-10). LVS golden replay 93 pass, 0 fail, 21 deviation, 4 skip (main: 85 pass, 28 deviation, 4 skip; NG-ALG-09 is new).
- **Not landed (open LVS deviations).** The refinement next to illegal classes (NG-HIER-04, -11, -12; R6-15); NG-HIER-06's `comp.out` (netgen logs no black-box line for the reused empty `adc`) and NG-PROP-05 (netgen keeps the first run's merged property records); NG-PIN-04 (a top pair without devices), NG-PIN-08 and -09 (symmetry resolution, the pin-connection check on an unmerged device); NG-SET-09 (R6-7); NG-READ-04's nesting (spec gap, LVS spec team).

## As landed (LVS, M9 R15)

Branch `m9-round15-lvs`, LVS implementation team, no netgen reader; written from the specs, the approved rows, the committed captures, the probe captures of `golden-capture.yml` run 51986905993 and netgen's public reference manual. Rows R15-LVS-1 to -6 are in `docs/decisions/m9-decision-table.md` "Round 15".

- **Refinement next to illegal classes (R15-LVS-1).** With `netgen-compat` ON a net's key carries over between rounds as a device's does (`net_keys(..., carry)` in `lvs/cmp/refine.cpp`; the R6-15 exclusion stays), so NG-HIER-11's B, Y and VDD stay one mismatch class. A rule that gave illegal devices their pin label only was tried and rejected (NG-RED-03 split). NG-HIER-04 and -12 now list netgen's classes; their pin tables pair the class's nets in netgen's hash order, a decided deviation (R15-LVS-2).
- **Kept databases (R15-LVS-3).** `RunState::kept1/kept2` hold the cells an earlier run matched (`matched_cells`, taken before the queue is built); the black-box line of a pair with exactly one kept cell is not logged with ON (`prepare.cpp` `black_boxes`). NG-HIER-06 replays.
- **Pin matching (R15-LVS-4, -5).** ON: a name-paired circuit-2 pin is shown without its trailing `!` (`PinMatcher::shown_second`), an unpaired disconnected circuit-2 pin of a top pair of cells without instances keeps the result at 1, and a circuit-1 cell whose every port was removed loses its instances (`drop_pinless_instances`). Flattening copies only the nets that are ports, globals or used by a pin (`flatten.cpp`, both modes). NG-PIN-04 and NG-SET-09 replay.
- **NG-SET-10 (R15-LVS-6).** Probe capture of each `ignore` line: netgen exits 139 on `ignore shorted "-circuit1 decap"` (the line that removes a shorted instance of circuit 1); the case keeps the three other lines and is captured by `golden-capture.yml` run 51994601620 (exit 0) and replays. Pre-match heuristics 2 and 3 count only the child classes present in both circuits (both modes); `ignore`'s usage text is netgen's with ON.
- **Golden.** LVS golden replay through `hefesto-cli --netgen` 98 pass, 0 fail, 16 deviation, 4 skip after removing the entries of NG-HIER-06, -11, NG-PIN-04 and NG-SET-09 (main: 93 pass, 21 deviation, 4 skip); NG-HIER-04 and -12 move from deferred to decided. NG-SET-10 (captured by run 51994601620) replays and its entry is removed.
- **Not landed (open LVS deviations).** NG-PIN-08 and -09 (the mirror captures do not settle netgen's pin-connection flags of unmerged devices and its property-value stage; new probe cases needed), NG-PROP-05 (netgen keeps the first run's parallel merge as one combined record), NG-READ-04's nesting (spec gap, LVS spec team).

## As landed (LVS, M9 R16)

Branch `m9-round16-lvs`, LVS implementation team, no netgen reader; written from the specs, the approved rows, the committed captures, the probe captures of `golden-capture.yml` run 52021737409 (ten variants of NG-PIN-08/-09, four of NG-PROP-05; temporary branch deleted) and netgen's public reference manual. Rows R16-LVS-1 to -3 are in `docs/decisions/m9-decision-table.md` "Round 16".

- **Pin-connection flags of unmerged devices (R16-LVS-1).** With `netgen-compat` ON the parallel pass flags the pins of an unmerged primitive device on a no-connect net (`ParallelPass::mark_unmerged_open_pins`, `lvs/reduce/parallel.cpp`); the check of a matched pair reads circuit 1's flags only (`PropertySettings::OpenPinRule::first`), a pin without a flag counts 0 and prints `tied together (0)`, and circuit 2's line names the partner pin of the first permutable pair when circuit 2's device has no flag (`Checker::second_pin`, `lvs/prop/properties.cpp`). OFF is unchanged (`OpenPinRule::both`, merged devices only). NG-PIN-09 replays.
- **Property stage (R16-LVS-2).** With ON, stage (a) compares two circuit-1 devices by value only (`OpenPinRule::none`), a circuit-1 reference with a circuit-2 candidate by the candidate's flags (`OpenPinRule::second`; `Comparison::State::properties_match`), and takes circuit 2's candidates in class order up to the first that does not match (`take_matching(..., prefix)`, `lvs/cmp/resolve.cpp`). NG-PIN-08 replays.
- **Records kept for a later run (R16-LVS-3).** `PairCheck::folded1/2` hold the records a check combined (instance's first record, compared keys set to the combined values, full-precision doubles); `Comparison::folded_records()` lists them per matched pair; `PairRun::keep_folded_records` collects them for equivalent pairs with ON and `write_folded_records` writes them into the instances after the final result, so the run's own re-checks are unchanged (writing them at once changed NG-RED-04 and -08). NG-PROP-05 replays.
- **Golden.** LVS golden replay through `hefesto-cli --netgen` 107 pass, 0 fail, 13 deviation, 4 skip with the six new cases (main: 98 pass, 16 deviation, 4 skip); the entries of NG-PIN-08, -09 and NG-PROP-05 are removed. NG-PIN-11..14 and NG-PROP-24, -25 (six probe variants kept as goldens, `lvs_cases.py` `r16_cases()`) are captured by `golden-capture.yml` run 52029305238 and replay. The fourteen probes replayed locally against run 52021737409's captures: 13 of 14 match; NG-PROP-P1 (`property default` first) is not settled (finding in R16-LVS-3) and is not kept.
- **Not landed (open LVS deviations).** NG-READ-04's nesting (spec gap, LVS spec team). Every other LVS entry is decided (NG-ALG-09, NG-CMD-01, NG-HIER-04, -07, -12, -17, NG-NAME-03, NG-READ-06, -10, NG-REP-04, -07, NG-SET-06, -13) or is NG-PDK-02/-03's console streams, which are not replayed without the gf180mcu and ihp netgen sets in the worktree.

## As landed (SIM, M9 R13)

Branch `m9-round13-sim` (2026-12-25), from origin/main f5ca152bd. The simulation half of the remaining Beta blockers; on neither LVS team, no netgen or xschem source read (xschem behaviour from the committed SCHEM-SIM captures only). The LVS half is PR #227. Rows R13-SIM-1..7 and R13-SCHEM-1..2 (`docs/decisions/m9-decision-table.md` "Round 13, simulation half"), approved 2026-12-25 under the standing rule of 2026-12-02.

- **Every plot of a run (R13-SIM-6; "Final vector retrieval").** The adapter records `ngSpice_AllPlots` at load and sends every newer plot but `const`, oldest first (engine ABI 4); a vec frame names its plot (worker protocol 3), the core keys chunks by plot and name, and a final send of several plots voids a streamed plot only when it is not the first one sent, so a single-plot run (every sim-bench workload) sends exactly as before. `JobRecord::earlier_plots` holds the plots before the last; `result_vectors()` stays the last plot (measurements, probes, annotation, viewer unchanged) and `result_plots()` gives them all. Plots are named per job as a fresh ngspice names them (`op1`, `tran1`; `noise1`, `noise2`). `sim plots` lists them, `sim export` without `-plot` writes all of them to a raw file and the last to CSV, `result.raw`/`job.json` hold all (a multi-plot `result.raw` is written whole; a one-plot run still completes the file it streamed, Q-SIM-40).
- **Raw export (R13-SIM-2, R13-SIM-3).** `sim export -unpadded`; exported variable names as ngspice's `write` gives them (`ngspice_write_name`).
- **`.meas` (R13-SIM-1).** `Error: measure ...` lines are not failure lines; `sim run` imports the deck's statements into the testbench's measurements (`import_deck_measurements`, no undo step when unchanged).
- **R10-PERF-3 (R13-SIM-7).** `JobManager::retain_vectors`; a `-wait` run set with `keep` `none`/`measured` cuts each ended point to its scale and measured vectors (`trim_finished_points`, `point_vectors_to_keep`), except points that keep their whole `result.raw`.
- **SCHEM-SIM (16.1, 16.2).** The launcher's `simulate` no longer answers M8's `not implemented yet: simulate (M9)`; without the `schematic` command it is "not supported" (SCHEM-SIM-003). `hefesto-cli` gives the `xschem` command its script channel from the start (the console lines were missing unless a `schematic` command ran first). With `xschem-compat` ON: `xschem raw list` one name per line (R7-GOLDEN-3), `xschem simulate` leaves `<netlist folder>/<schematic>.raw` (R13-SCHEM-1), the session's end unloads loaded results with `free_rawfile(): clearing data` (R13-SCHEM-2). SCHEM-SIM-08 and -09 replay on the engine leg (`requires_engine`, added to `ci.yml`'s engine replay step): raw file, stdout, stderr and exit status; `ngspice.txt` decided (R13-SIM-5). The spec text of R13-SCHEM-1/-2 and of the `raw list` format is left to the M8 spec team (flagged in task 16.2).
- **Golden.** `hv_plot` reads a job's last plot (the plot an echoed ngspice expression is evaluated in); SIM-RES-11's Hefesto side exports `acnopad.raw` with `-unpadded` and cuts its own `trunc.raw`. SIM-RES-01 and SIMADV-MEAS-04 replay; SIM-RES-11 and SIM-RUN-03 keep only decided outputs (R11-SIM-7 amended; R13-SIM-4). SIM and SIMADV deviations 38 → 36 (+2 pass), of which 2 more are now decided rather than deferred; SCHEM-SIM-08/-09 deferred → decided (`ngspice.txt` only).
- **Not done (open for the SIM side of 20.4).** Layout DUT cases (SIM-NET-01..04, -12, SIM-RES-06, SIM-UI-04..06: Magic's ext2spice netlists and consoles compared byte for byte); sg13g2 OSDI on the engine leg (SIM-ENG-13, SIM-NET-07, SIMADV-MC-07, and SCHEM-SIM-01); SIM-UI-03 (viewer rendering); SIMADV-CO-04 (cornerRES.lib for rppd); SIMADV-MC-04/-05 (sky130 mismatch seeding); SIMADV-MC-10 (worker-kill hook); SIMADV-MC-11, MEAS-05..07 (no `sim` entry point for given values or margins: needs a `simulation-command` addition); SCHEM-SIM-02, -04..-07, -10 (the `to_eng`, `tabulate` and `ngspice::` texts the M8 spec team pins from the captures, and their PDK sets on the engine leg).

## As landed (SIM, M9 R14)

Branch `m9-round14-sim` (2026-12-26), from origin/main 883866a49. The simulation half of the remaining Beta blockers; on neither LVS team, no netgen, xschem or Magic source read. Rows R14-SIM-1..3 (`docs/decisions/m9-decision-table.md` "Round 14, simulation half"), approved 2026-12-26 under the standing rule of 2026-12-02.

- **sg13g2 OSDI on the engine golden leg (20.2).** The OpenVAF-reloaded build and the six sg13g2 module compiles of `beta-e2e` moved into the composite action `.github/actions/ihp-osdi` (same pins, caches and steps), which `engine-boundary-release` now uses too: its release build passes `HEFESTO_NGSPICE_OSDI_DIR`, checks that the manifest lists six modules and that `sim engine` lists the same ones (R14-SIM-1), and replays the sg13g2 golden cases with them.
- **`sim engine`'s `osdi` (R14-SIM-1).** The sorted `<module>.symbols` names of `HEFESTO_NGSPICE_OSDI_DIR` as a compile definition of `job_cmds.cpp` (`sim/cmd/sources.cmake`, `HEFESTO_ENGINE_OSDI_MODULES`), empty without it; was the constant `psp103_nqs,r3_cmc,mosvar`.
- **`sim stats given` (R14-SIM-2; 15.4).** `sim/cmd/stats_given.cpp`: `values`, `spec`, `yield`, `corr` and `stop` over the existing `sim/meas/stats.hpp` and `sim/runset/montecarlo.hpp` functions; `read_limit` is shared with `sim spec`. SIMADV-MEAS-05 (run-set value against the range, the other limits on given values), MEAS-06, MEAS-07 and MC-11 write their rows through it; MEAS-06, -07 and MC-11 need no engine and replay on the golden legs. MC-11's computed reference counted a failure at index m in checkpoint m (`f <= m`); "Failed samples and early stopping" uses samples 0 .. m−1, so its `ref.py` was corrected and the case re-captured.
- **Optional section variables (R14-SIM-3; 15.2).** `sim/deck/optional_models.cpp`: a variable that is not always used gets its `.lib` line when an element card of the prepared deck names a `.subckt` or `.model` its section defines (read from the PDK store with its includes; 8 levels, 64 files, 16 MiB per file); `Call::prepare_deck` prepares the deck again with the used lines after the always-used ones. SIMADV-CO-04's Hefesto side selects the reference's corner `ss`.
- **SIMADV-MC-04/-05 references (15.3).** Their mismatch decks loaded section `mc` (MC-05 with the switches swapped), while "Monte Carlo modes" composes mode mismatch at corner tt as section `tt_mm`; re-authored to `tt_mm` (MC-05's process and both decks as the spec composes them: `mc`, and `mc` with a later `.param MC_MM_SWITCH=1`) and re-captured.
- **Layout DUT texts (13.4; R14-SIM-4).** The Hefesto sides of SIM-NET-01, -02, -03, SIM-RES-06 and SIM-UI-04..06 now read the min tech and the cell from `input/` and write the DUT text of each deck `sim` composes (`hv_dut`: the lines between the title and `Xdut`), which equals Magic's `ext2spice` output under the forced settings byte for byte (modes `none`, `c`, `rc`; before and after an edit). `magic.txt` is a decided deviation (R14-SIM-4); their testbench runs stay deferred: the reference decks are not Hefesto's composition (title, device models). SIM-NET-04 (case-collision renames) and -12 (`sim run -regenerate`) are unchanged.
- **Golden (engine leg).** `ci.yml` run 51926412456, engine-boundary-release job 160545306186 (with the sg13g2 OSDI modules): SIM-NET-07 and SIMADV-CO-04 matched while still listed, SIM-ENG-13 differed only in its iPadOS leg and SIMADV-MC-07 only in its exit row label (fixed in its script); their entries were removed. With the MC-04/-05/-11 re-captures, SIM and SIMADV: 65 pass, 28 deviations (was 57 and 36); SCHEM-SIM-08/-09 decided as before. No deviation entry was deleted without its case matching.
- **Not done (open for the SIM side of 20.4).** The layout DUT testbench runs (SIM-NET-01, -03, SIM-RES-06, SIM-UI-04..06: reference decks re-authored from Hefesto's composed decks and re-captured with Magic), SIM-NET-04 and -12, SIMADV-MC-10 (a worker-kill hook needs a command decision), SIM-UI-03 (viewer rendering), SCHEM-SIM-01 with the engine (its PDK deck's title and control section), SCHEM-SIM-02, -04..-07, -10 (the M8 spec team's pins), and the iPadOS legs (M14).

## As landed (SIM, M9 R15)

Branch `m9-round15-sim` (2026-12-26), from origin/main 79b2dfb0f. The simulation half of the remaining Beta blockers; on neither LVS team, no netgen, xschem or Magic source read. Rows R15-SIM-1..3 (`docs/decisions/m9-decision-table.md` "Round 15, simulation half"), approved 2026-12-26 under the standing rule of 2026-12-02.

- **`sim engine kill` (R15-SIM-2; 15.3).** `sim engine kill <point>` arms a one-shot kill (`JobManager::arm_worker_kill`): the job started for run-set point `<point>` (its id `<run set>-p<6-digit index>`) has its worker killed by `Engine::kill_worker` after its deck loads and before `run`, so it fails with `simulation engine terminated` through the ordinary fault path and its slot gets a new engine. `WorkerEngine::kill_worker` terminates the worker (SIGKILL) and waits for the exit its reader reports; the default (in-process engine) refuses with `SIM-ENGINE-041`, which is not a fault. SIMADV-MC-10 arms point 234 (sample 233) on 4 workers and replays (local engine replay). Spec text in `simulation-command` "Engine subcommand" is transcribed from the row and flagged for the spec team.
- **SIM-NET-12 (R15-SIM-1).** No command re-runs a stored job, so `-regenerate` is not added (flagged for the spec team, 13.4); the Hefesto side runs the testbench before and after the edit and writes both DUT texts with `hv_dut`, which equal Magic's.
- **SIM-NET-04 (R15-SIM-3).** The Hefesto side composes the testbench and writes its DUT text; `inv.spice` and `op.raw` differ from Magic's text and the merged-node reference run by the specified rename (`a__c1`), a decided deviation; `messages.txt` and `exit.csv` replay.
- **Layout testbench references (13.4).** The reference decks of SIM-NET-01, -03, SIM-RES-06 and SIM-UI-04..06 are the decks `sim` composes, transcribed in `sim_cases.composed_deck` (title `* hefesto testbench <tb> corner `, `.option savecurrents` for `all+currents`, `@DUT@`, the Xdut card, the stimuli, the min tech's two `.model` lines as extra lines, saves, analysis), with Magic's DUT text put in place of `@DUT@` by run.sh's `tbdut`; the Hefesto sides bind the DUT's real ports (`GND`, `VDD`: the old `GND!`/`VDD!` bindings were refused), add the models with `sim extra add` and write `exit.csv`, `values.csv` and the raw files through `hv_run`. Each job's sent deck was checked against its template with Hefesto's DUT text (equal). Their `expected/` was removed and re-captured (`golden-capture.yml` run 51965832702). On the local engine replay SIM-NET-01, -03, SIM-RES-06, SIM-UI-05 and -06 match with only `magic.txt` decided; the capture showed two Hefesto-side differences, fixed: `sim export` wrote a `savecurrents` device current bare where ngspice writes `i(@m...[ib])` (row R15-SIM-4), and SIM-NET-03's `vectors.txt` listed `sim vectors`' display names where ngspice's `display` lists the stored names (the script maps `v(x)` to `x` and `i(x)` to `x#branch`). Left: SIM-UI-04's `names.txt`, whose sky130 run gets the BSIM4 device currents `[is]`, `[ig]` and `[ib]` from the embedded engine with no points (`ngGet_Vec_Info`), so `sim export` refuses that plot (`SIM-RESULT-004`); ngspice's own `write` lists them with data (open item of the engine adapter, 13.3).
- **SCHEM-SIM-01 (16.1).** The Hefesto side simulates `dc_lv_nmos.sch` as a `schematic` source on the engine leg (`requires_engine`; the leg also fetches `ihp-xschem`), after copying the staged ihp-ngspice models into the replay's PDK root, where the deck's `.lib cornerMOSlv.lib` resolves; the op and dc plots of its control block are written to `dc_lv_nmos.raw` in the reference's order and the reference's `xschem raw` queries run on it. On the engine leg (`ci.yml` run 51971466240) its queries, stderr and exit status matched; the raw file's title kept the replay folder because ngspice's `write` lower-cases the title and the folder is `replay-SCHEM-SIM-01-...`, so `replay.with_container_work` now also rewrites each root's lower-case spelling. `ngspice.txt` is decided (R15-SIM-5).
- **SIM-UI-04 `names.txt` (13.3, after R15).** Not an adapter defect: BSIM4 has no `is`, `ig` or `ib` instance parameter (only `id`), so for each point ngspice's `OUTpD_memory` fails `getSpecial` on the `savecurrents` vectors `@m...[is]`, `[ig]` and `[ib]` and skips them; they keep no points in ngspice's own plot too (ngspice 47 `frontend/outitf.c`). ngspice's `write` lists them anyway: it takes the longest vector's length as `No. Points`, pads a shorter vector with zeros (`raw_padding`, on unless `set nopadding`) and adds ` dims=<its length>` to its variable line (`frontend/rawfile.c`). Hefesto's raw writer refused such a plot with `SIM-RESULT-004`; it now writes it as ngspice does, in both modes (`Padded` in `raw_write.cpp`; a plot whose vectors share one length is borrowed unchanged, so the hot path and the sim-bench workloads are untouched). `result.raw` streamed while the run lasts is completed only for a plot whose vectors share one length, otherwise written whole. `SIM-RESULT-004` now means a plot without vectors or a complex vector whose parts differ in length. The stored vector keeps its own length (`sim vector` returns no values, as ngspice's `print` has none). SIM-UI-04's `names.txt` is no longer a deviation (engine golden leg).

## As landed (SIM-UI-03, M9, task 17.2)

Branch `m9-sim-ui-03` (2026-12-27), from origin/main 4ea35c21a. Views workstream; on neither LVS team, no netgen, xschem or Magic source read. Closes the open SIM-UI-03 row of the exit table of 2026-12-27 ("SIM and SIMADV (M9 part) goldens").

- **Shared decimation.** `decimate`, `ColumnSpan` and `TraceDrawing` move from the desktop shell's `waveform_model.hpp` to the core (`hefesto/sim/result/decimate.hpp`, with `pixel_column`, the column decimate assigns to an x); the shell re-exports them, so `WaveformPanel::paint_trace` draws exactly what the headless query below returns. Behaviour unchanged ("Glitch remains visible", "Few samples are drawn as they are").
- **`sim vector -columns <n>` (additive).** `sim vector <job> <plot> <name> [-mode m] -columns <n>` returns the vector, in its mode, as the viewer draws it over the plot's whole scale range (the range `sim view fit` gives) in an `n`-pixel-wide panel: one `{column lo hi}` triple per pixel column that holds samples when the trace is decimated, else one triple per sample (`lo` = `hi` = the sample). `n` is a whole number from 1 to `kMaxVectorColumns` (100 000), else `sim vector: -columns must be a whole number from 1 to 100000` (`SIM-CMD-004`). It is a data query, not a viewer option, so it works headless ("Headless and batch use" is unchanged: `sim view` still needs a window). The `vector` row of simulation-command's "Subcommand table" does not list the option yet: that text is the simulation spec team's (flagged in the pull request).
- **SIM-UI-03 replays.** The Hefesto side (`sim_cases.UI03_TRACE`) writes the reference deck's trace (1 000 000 points, 0 V but sample 400 000 at 1.8 V) as an ASCII raw file (hefesto-cli's console `puts` re-quotes its words, which would alter binary bytes), imports it, and puts the highest span of `sim vector ... -columns 800` as `column_max`; the reference echoes `vecmax(v)` through the deck's `extra` lines, so `input/ref/big.cir` and the captured `expected/` are unchanged. The `[SIM-UI-03]` entry of `deviations.toml` is removed. Tests: `tests/unit/sim/cmd/sim_command_test.cpp` "Glitch remains visible in sim vector -columns" (the 1 000 000-point trace through `sim import`, 800 columns, 1.8 only in column 320), "sim vector -columns with few samples gives each sample", "sim vector -columns refuses a width that is not a whole number in range".
