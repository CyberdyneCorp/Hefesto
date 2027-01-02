# Open Questions — SIM (embedded ngspice simulation)

Capabilities: `simulation-engine-embedding`, `simulation-netlist-preparation`, `simulation-analyses-and-results`, `simulation-ui-and-crossprobe`, `simulation-command`. Product decision: `docs/decisions/product.md#P-7`.

These capabilities are `native` and have no Magic counterpart. "Evidence" therefore points at the ngspice source. The research used SourceForge `ngspice` master @ `7aa47164`, development after ngspice-47 (2026-08-11); that tree was cloned read-only, and was not built or run. On 2026-11-22 (task 1.4 of `openspec/changes/m9-lvs-simulation`) every ngspice line reference below was re-checked against the pinned release ngspice-47, tag commit `a80f6e3e` (Q-SIM-7), read through the SourceForge raw file view and not cloned, and now refers to that tree, except where an entry says otherwise. The list of traces checked is in `docs/decisions/m9-decision-table.md`.

### Q-SIM-1: [platform] LGPL components statically linked into the iPadOS app
- Kind: platform
- ngspice behavior: ngspice is Modified BSD, but `src/maths/KLU` is LGPLv2, `src/frontend/numparam` is LGPLv2 or newer, `src/osdi` is MPL 2.0, and `src/xspice/icm/table` is GPLv2 or newer. numparam is part of the core (`.param` expressions), so it cannot be switched off. iPadOS forbids loading dynamic libraries that are not embedded and signed, and App Store distribution complicates the LGPL relinking requirement.
- Evidence: COPYING:1-45
- Options: (a) ship static, with object files and relink instructions offered on request (the usual LGPL static-linking compliance); (b) embed KLU and numparam as a signed dynamic framework inside the app bundle (allowed on iOS); (c) build without KLU (Sparse 1.3 solver only) and ask upstream to relicense numparam; (d) legal review before deciding.
- Recommendation: (b) for KLU and numparam as one embedded framework, if legal review agrees. Otherwise (a). Exclude the `table` code models (GPL) in any case, as the spec already requires.
- Status: approved 2026-11-22 (the 2026-11-07 draft confirmed through Q-SIM-26 (a); recommendation in `docs/decisions/m9-decision-table.md`, approved by the user 2026-11-22)
- Resolution: platform — D-28's recommendation, with the timing of Q-SIM-26 (a): legal review first, then on iPadOS KLU and numparam as one embedded, signed dynamic framework, or static linking with object files and relink instructions on request if the review says so; that iPadOS choice is settled by D-28 before M14. The desktop build follows Q-SIM-20 (a), reviewed before the Desktop Beta. The GPL `table` code models are excluded in every case (D-28, D-5 draft 2026-11-07). Approved by the user 2026-11-22.

### Q-SIM-2: [platform] OSDI / Verilog-A models on iPadOS
- Kind: platform
- Status: approved 2026-11-07 (P-7, P-13, D-5); symbol-prefix amendment approved 2026-11-27 (user decision, recommended option; `docs/decisions/m9-decision-table.md` R3-3)
- ngspice behavior: OSDI models are shared objects compiled by OpenVAF. ngspice loads them with `dlopen(path, RTLD_NOW|RTLD_LOCAL)` and looks up the generic symbols `OSDI_DESCRIPTORS`, `OSDI_NUM_DESCRIPTORS`, `OSDI_VERSION_MAJOR/MINOR` and `OSDI_DESCRIPTOR_SIZE`. It accepts OSDI 0.3 (original OpenVAF) and 0.4 (OpenVAF-reloaded; 0.5 is experimental). iPadOS App Store builds cannot load code the user supplies, OpenVAF (Rust + LLVM) cannot run on device, and every module exports the same symbol names, so several modules cannot be linked statically as they are.
- Evidence: src/osdi/osdiregistry.c:31, src/osdi/osdiregistry.c:339-451, src/osdi/osdi.h:20-21
- Options: (a) a Hefesto patch adding a static OSDI registry: compile each module at build time with symbol prefixing (for example `objcopy --prefix-symbols`, or an OpenVAF option if one exists) and register the descriptors through a table; (b) upstream such a static-registration API to ngspice; (c) no OSDI on iPad, which drops IHP sg13g2 support there.
- Recommendation: (a) now, (b) in parallel. Decide the built-in module list (PSP 103.x, `r3_cmc`, `mosvar`, HICUM L2, and possibly BSIM-CMG and EKV) and check each model's license for redistribution in binary form.
- Resolution: platform — a Hefesto patch adds a static OSDI registry: each module is compiled at build time with prefixed symbols and registered through a table; the same API is proposed upstream; the built-in module list is the one of `simulation-engine-embedding`, each model's license checked for binary redistribution (P-7, P-13, D-5, approved 2026-11-07, 2026-11-07).
- Resolution (amendment, approved 2026-11-27): the prefixed symbols are generated per module at build time: each OpenVAF module's `OSDI_DESCRIPTORS`, `OSDI_NUM_DESCRIPTORS`, `OSDI_VERSION_MAJOR`, `OSDI_VERSION_MINOR` and `OSDI_DESCRIPTOR_SIZE` get a prefix derived from the module name, and the module is registered under its basename in the static table of patch `0001-static-osdi-registry.patch`, on every platform; a built-in module is never loaded from a `.osdi` file. `simulation-engine-embedding` "OSDI compact models", scenario "Statically registered modules with per-module symbol prefixes"; NGBUILD task 5.2. Approved by the user 2026-11-27.

### Q-SIM-3: [platform] XSPICE code models without dlopen
- Kind: platform
- Status: approved 2026-11-22 (recommendation in `docs/decisions/m9-decision-table.md`, approved by the user 2026-11-22)
- ngspice behavior: XSPICE code-model libraries (`analog.cm`, `digital.cm`, `spice2poly.cm`, `xtradev.cm`, `xtraevt.cm`, `table.cm`) are shared objects loaded with `dlopen` by the `codemodel` command, which is normally issued from `spinit`. Upstream has no option to link them statically.
- Evidence: src/spicelib/devices/dev.c:290-420, configure.ac:141-143, src/xspice/icm/GNUmakefile.in:9-10
- Options: (a) a Hefesto patch that links the `.cm` sources statically and registers them at `ngSpice_Init`; (b) leave XSPICE out on iPad (no `spice2poly`, which breaks `E`/`G` POLY sources used by some PDK models); (c) upstream.
- Recommendation: (a). Verify that no supported PDK model needs `table.cm` (GPL).
- Resolution: platform — option (a): a Hefesto patch links the XSPICE code-model sources statically and registers them at `ngSpice_Init`, on every platform; the GPL `table` code models are never built; task 3.3's PDK runs confirm that no supported PDK model needs `table.cm`. Approved by the user 2026-11-22.

### Q-SIM-4: [platform] Crash containment on iPadOS
- Kind: platform
- Status: approved 2026-11-22 (recommendation in `docs/decisions/m9-decision-table.md`, approved by the user 2026-11-22)
- ngspice behavior: unrecoverable errors are handled by `longjmp` and `ControlledExit`. A real crash (SIGSEGV or an abort inside a model) ends the host process. On iPadOS the host process is the editor, because no helper process can be spawned.
- Evidence: src/sharedspice.c:2132-2188, src/sharedspice.c:914
- Options: (a) in-process with a mandatory autosave before each run (current spec); (b) run ngspice in an app extension, if a suitable extension point exists (probably not for general compute); (c) an optional remote engine (a desktop or server `hefesto-simd` over the network); (d) a WebAssembly build of ngspice in a sandboxed runtime. That is in-process but memory-isolated, roughly 2–5× slower, and has no OSDI unless the models are compiled to wasm.
- Recommendation: (a) as baseline, with (c) as an option later. Evaluate (d) if crash reports show ngspice crashes are common.
- Resolution: platform — option (a): on iPadOS the engine runs in-process, with a mandatory autosave before each run (M14); a remote engine (option (c)) may be added later. Approved by the user 2026-11-22.

### Q-SIM-5: Single instance per process; parallelism
- Kind: platform
- Status: approved 2026-11-22 (recommendation in `docs/decisions/m9-decision-table.md`, approved by the user 2026-11-22)
- ngspice behavior: all simulator state is global (`ft_curckt`, the `fl_running` and `fl_exited` thread flags, status statics). Upstream's way to run in parallel is to load separately named copies of the shared library, using the `ident` argument of `ngSpice_Init_Sync`.
- Evidence: src/sharedspice.c:390-470, src/include/ngspice/sharedspice.h:383-398
- Options: (a) worker processes on desktop and serial execution on iPad (current spec); (b) `dlmopen` namespaces on Linux and renamed dylib copies on macOS; (c) refactor ngspice to an instance struct (large upstream work).
- Recommendation: (a). Review the default worker count (`min(4, cores − 1)`) against memory use with large RC netlists.
- Resolution: platform — option (a): worker processes on desktop and serial runs on iPadOS; the pool size is the formula of Q-SIMADV-13. Approved by the user 2026-11-22.

### Q-SIM-6: ngspice lowercases names; layout names are case-sensitive
- Kind: ambiguity
- Status: approved 2026-11-22 (recommendation in `docs/decisions/m9-decision-table.md`, approved by the user 2026-11-22)
- ngspice behavior: the netlist parser lowercases node, instance and model names. Vector names come back lowercase. Magic node and label names are case-sensitive, so `A` and `a` are different nets in layout and the same net in ngspice. Device-current vector names (`@m.xdut.xm1[id]`) depend on how the PDK wraps devices in subcircuits. For sky130, devices are `X` instances of subcircuit wrappers, and the primitive path inside the wrapper must be confirmed.
- Evidence: src/frontend/inpcom.c (case folding during input preparation), src/frontend/rawfile.c:160-200
- Options: replicate (lowercase everywhere and let nets merge silently, which is wrong) | rename on collision (current spec: `<name>__c<k>`) | refuse to simulate.
- Recommendation: rename on collision, as specified. Capture golden cases SIM-NET-03 and SIM-UI-04 to confirm vector naming of nested subcircuit nodes and of device currents.
- Resolution: fix — as specified: a name that collides with another after ngspice's lowercasing is renamed `<name>__c<k>`; golden cases SIM-NET-03 and SIM-UI-04 confirm the vector naming of nested subcircuit nodes and device currents. Approved by the user 2026-11-22.

### Q-SIM-7: ngspice version pin and the new CMake build
- Kind: ambiguity
- Status: approved 2026-11-22 (recommendation in `docs/decisions/m9-decision-table.md`, approved by the user 2026-11-22)
- ngspice behavior: the master tree contains a CMake build (`CMakeLists.txt`, `cmake/Ngspice*.cmake`, with `NGSPICE_BUILD_SHARED`). The latest release (ngspice-47, August 2026) may still be autotools-only. There is no iOS toolchain support, and there is no option to build a static `libngspice`; the CMake option builds a shared one.
- Evidence: configure.ac:178-180, src/Makefile.am:19-32, src/Makefile.am:498-616, NEWS:1 (ngspice-47 builds with autotools only; `CMakeLists.txt:150-260` and `cmake/NgspiceOptions.cmake:86-91`, cited before the re-check, exist only in master `7aa47164`)
- Options: pin ngspice-47 and write Hefesto's own CMake wrapper | pin a master commit that has the CMake build | wait for ngspice-48.
- Recommendation: pin the first release that has the CMake build, and carry Hefesto patches for the static archive, the static code-model and OSDI registries, and iOS. Offer these upstream.
- Checked 2026-11-22 (M9 plan): the ngspice-47 tag (`a80f6e3e95d51534905b1f23410a951802666656`) has no `cmake/` directory and no top-level `CMakeLists.txt`; it builds with autotools only. No released ngspice has the CMake build yet, so the first option (ngspice-47 with Hefesto's own CMake wrapper) is the one the recommendation leads to (`docs/decisions/m9-decision-table.md`).
- Resolution: other — pin the release ngspice-47 (tag commit `a80f6e3e95d51534905b1f23410a951802666656`) with a Hefesto-written CMake build (`third_party/ngspice/CMakeLists.txt`), since that tag has no `cmake/` tree and no released ngspice ships the upstream CMake build; carry the Hefesto patches (static archive or shared library per Q-SIM-20, static code-model and OSDI registries, portable seeding, iOS) and offer them upstream; moving to the first release with the upstream CMake build is a later, separate decision. The golden capture pin and roadmap principle 2 move to the same release (Q-SIM-23). Approved by the user 2026-11-22.

### Q-SIM-8: PDK simulation model descriptors need verification
- Kind: doc-mismatch
- Status: approved 2026-11-22 as a conditional verify rule (design D1 of `openspec/changes/m9-lvs-simulation`; `docs/decisions/m9-decision-table.md`); `Verified` 2026-11-26 by task 3.3 (M9 R2)
- ngspice behavior: not applicable. The descriptor contents come from open_pdks and the IHP repository. The values in the spec are from memory:
  - sky130: `sky130.lib.spice` sections `tt ff ss sf fs`, plus `.spiceinit` with `set ngbehavior=hsa` and `set ng_nomodcheck`
  - gf180mcu: `design.ngspice`, plus `sm141064.ngspice` sections `typical ff ss fs sf`
  - sg13g2: `cornerMOSlv.lib` (`mos_tt` …), `cornerMOShv.lib`, `cornerHBT.lib`, `cornerRES.lib` and `cornerCAP.lib`, plus `.spiceinit` loading `psp103_nqs.osdi`, `r3_cmc.osdi` and `mosvar.osdi`
- Evidence: none checked locally; no PDK is installed on the research machine.
- Options: verify against open_pdks and IHP-Open-PDK at the pinned versions; generate descriptors automatically from `libs.tech/ngspice/.spiceinit` and the corner files.
- Recommendation: verify (cross-cutting X-6 already requires the open_pdks sources). Also confirm the section names for HBT, RES and CAP in sg13g2, and whether sky130 still needs `ng_nomodcheck`.
- Resolution: verify — the descriptors are those this entry lists, with the sky130 model root `libs.tech/combined` (Q-SIMADV-2), each checked by the D-26 reference run against the pinned PDK sets: (a) if the run confirms a value (file name, section name, `.spiceinit` command, OSDI module, including the sg13g2 HBT, RES and CAP sections), it stays; otherwise (b) it is corrected to what the pinned PDK files define, in `simulation-netlist-preparation`. sky130 `ng_nomodcheck`: (a) if the run without it fails on `combined`, the descriptor sets it; otherwise (b) the descriptor does not set it. A result that neither branch covers goes back to the user before gate G2-SIM. Approved by the user 2026-11-22.
- Verified 2026-11-26: descriptors (a), sky130 `ng_nomodcheck` (b). golden-capture run 45859754101 (mode `sim-refruns`, image `ngspice-47-hefesto2`, harness `tools/golden/refruns/run_refruns.py`): every listed model line and section loads cleanly against the pinned sets: sky130 `combined` `tt ff ss sf fs`; gf180mcu `design.ngspice` and `sm141064.ngspice` `typical ff ss fs sf`; sg13g2 `cornerMOSlv.lib` and `cornerMOShv.lib` `mos_tt mos_ff mos_ss mos_sf mos_fs`, `cornerHBT.lib` `hbt_typ hbt_bcs hbt_wcs`, `cornerRES.lib` `res_typ res_bcs res_wcs`, `cornerCAP.lib` `cap_typ cap_bcs cap_wcs`. The pinned sg13g2 `.spiceinit` loads six OSDI modules (`psp103`, `psp103_nqs`, `r3_cmc`, `mosvar`, `cap_cmomi`, `cap_cmomf`), which is the set `simulation-netlist-preparation` already lists since Q-SIMADV-5; the three-module list in this entry is superseded. sky130 on `combined` without `ng_nomodcheck` loads and runs with no warning (run `sky130-d26-without`), so the descriptor does not set it (`simulation-netlist-preparation` table amended).

### Q-SIM-9: `.control` sections and the `shell` command
- Kind: platform
- Status: approved 2026-11-22 (recommendation in `docs/decisions/m9-decision-table.md`, approved by the user 2026-11-22)
- ngspice behavior: the `.control` language is a full interpreter. It includes `shell` (runs a host command through `system()`), `cd`, `load`, `source`, `write` and `codemodel`/`osdi` (load code). In shared mode, `.control` commands run on the caller's thread right after the circuit is parsed.
- Evidence: src/frontend/commands.c:187-459, src/sharedspice.c:24-40
- Options: strip `.control` by default and block dangerous commands (current spec) | run `.control` fully on desktop only | add a Hefesto-side `.meas`/script replacement.
- Recommendation: as specified. Review App Store guideline 2.5.2 (interpreted code) for the remaining `.control` subset on iPad, and consider allowing only `let`, `meas`, `print` and `alter`.
- Resolution: platform — as specified: `.control` sections are stripped by default and dangerous commands are blocked on every platform; the iPadOS subset (`let`, `meas`, `print`, `alter`) is reviewed against App Store guideline 2.5.2 in M14. Approved by the user 2026-11-22.

### Q-SIM-10: Cross-platform numeric reproducibility
- Kind: ambiguity
- Status: approved 2026-11-22 (recommendation in `docs/decisions/m9-decision-table.md`, approved by the user 2026-11-22)
- ngspice behavior: results depend on floating-point evaluation (FMA contraction on arm64 compared with x86_64, libm differences between glibc and Apple libm) and on the time-step control path. Small differences can change accepted time steps and, through them, waveforms near sharp edges.
- Evidence: not applicable (numerical behavior)
- Options: tolerance-based comparison (current spec: 1e-3 relative plus an absolute floor) | build with `-ffp-contract=off` and a bundled libm for bitwise equality.
- Recommendation: build with `-ffp-contract=off` on all platforms and keep tolerance-based golden comparison. Re-tune the tolerances from the golden cases SIM-XP-*.
- Resolution: platform — ngspice and Hefesto are built with `-ffp-contract=off` on every platform, and golden comparison stays tolerance-based; the tolerances are re-tuned from the SIM-XP golden cases. Approved by the user 2026-11-22.

### Q-SIM-11: Recovery after an ngspice error
- Kind: quirk
- Status: approved 2026-11-22 (recommendation in `docs/decisions/m9-decision-table.md`, approved by the user 2026-11-22)
- ngspice behavior: after an error, `shared_exit` does a `longjmp` back into `ngSpice_Command` or `ngSpice_Circ`, or calls `pthread_exit` on the background thread, and tells the caller to "reset or detach" the library. A statically linked library cannot be detached, and it is unclear whether `ngSpice_Reset` (`totalreset`) restores every global after an arbitrary error.
- Evidence: src/sharedspice.c:2132-2188, src/sharedspice.c:1471-1477, src/sharedspice.c:2529-2540
- Options: trust `ngSpice_Reset` (current spec, with a second fault making the engine `unavailable`) | always restart the worker after any fault on desktop.
- Recommendation: on desktop, always replace the worker after a fault (cheap and safe). On iPad, use `ngSpice_Reset` as specified, and fuzz-test reset after error decks (SIM-ENG-07).
- Resolution: platform — on desktop the worker is always replaced after any fault and `ngSpice_Reset` is never used; on iPadOS the engine recovers with `ngSpice_Reset`, covered by fuzz tests of reset after error decks (D-25). Approved by the user 2026-11-22.

### Q-SIM-12: [platform] OpenMP and performance on Apple platforms
- Kind: platform
- Status: approved 2026-11-22 (recommendation in `docs/decisions/m9-decision-table.md`, approved by the user 2026-11-22)
- ngspice behavior: OpenMP parallelises device loading (`USE_OMP`). Apple clang ships no OpenMP runtime, and none is available on iPadOS.
- Evidence: configure.ac:1320-1330 (OpenMP on by default in the autotools build)
- Options: OpenMP off on Apple (current spec allows it only on Linux, and optionally on macOS through a bundled libomp) | bundle LLVM libomp on macOS.
- Recommendation: off on iPadOS. Measure on macOS before bundling libomp.
- Resolution: platform — OpenMP is off on every platform in M9 and always off on iPadOS; bundling libomp on macOS is considered only after a measurement. Approved by the user 2026-11-22.

### Q-SIM-13: [platform] `$VAR` and host paths inside PDK model files
- Kind: platform
- ngspice behavior: `.include`/`.lib` names that start with `$VAR` (one or two variables) are expanded with `getenv`. Relative paths are tried against the including file's directory, then against the `sourcepath` list. On iPadOS there are no meaningful environment variables, and PDK files live in the sandbox.
- Evidence: src/frontend/inpcom.c:2016-2106, src/frontend/inpcom.c:2136-2290
- Options: Hefesto resolves and rewrites all paths before ngspice sees them (current spec) | set environment variables in-process with `setenv` before loading.
- Recommendation: rewrite, as specified. It is deterministic and does not depend on process-global environment state.
- Resolution: platform — Hefesto resolves and rewrites `.include`/`.lib` paths against the PDK store before ngspice reads the deck; no environment variables are consulted (X-4, hefesto-files-and-pdks, 2026-11-07).

### Q-SIM-14: Progress reporting tracks only two thread identities
- Kind: quirk
- Status: approved 2026-11-22 (recommendation in `docs/decisions/m9-decision-table.md`, approved by the user 2026-11-22)
- ngspice behavior: progress tracking remembers at most two thread ids. A third thread (a new `bg_run` thread after earlier runs) takes over slot 2. Status strings are throttled to 150 ms, and are suppressed when unchanged. The `tran` status reports `--ready--` once `time > tstop − tmax`.
- Evidence: src/sharedspice.c:1953-2108
- Options: rely on status strings only | combine them with the streamed time point (current spec does this for `tran`).
- Recommendation: as specified. Check in golden case SIM-RUN-03 that progress keeps working on the third and later runs in one engine.
- Resolution: other — as specified: progress combines ngspice's status strings with the streamed time point; golden case SIM-RUN-03 checks that progress keeps working on the third and later runs in one engine. Approved by the user 2026-11-22.

### Q-SIM-15: Callback threads and print thread latency
- Kind: quirk
- Status: approved 2026-11-22 (recommendation in `docs/decisions/m9-decision-table.md`, approved by the user 2026-11-22)
- ngspice behavior: with `low_latency` defined (the default), output text is sent synchronously from the calling thread. Otherwise a separate print thread batches output. Callbacks can therefore arrive on the caller's thread, the background thread, or the print thread.
- Evidence: src/sharedspice.c:18-22, src/sharedspice.c:1099-1109
- Options: none needed. The spec requires thread-agnostic, non-blocking handlers that copy their data.
- Recommendation: keep the default `low_latency` build.
- Resolution: other — keep ngspice's default `low_latency` build; callback handlers copy their data and never block, whatever thread calls them. Approved by the user 2026-11-22.

### Q-SIM-16: Default result memory budgets
- Kind: ambiguity
- Status: approved 2026-11-22 (recommendation in `docs/decisions/m9-decision-table.md`, approved by the user 2026-11-22); interim-value amendment approved 2026-11-27 (user decision, R3-6)
- ngspice behavior: ngspice grows vectors without limit, and memory is reported only for information.
- Evidence: src/sharedspice.c (usage reporting)
- Options: 512 MiB on iPad and 4 GiB on desktop (current spec) | a fraction of physical memory.
- Recommendation: define the budget relative to the iPad memory bound of capability `hefesto-performance` (3 GB in total, shared with layout and GPU). Revisit after profiling.
- Resolution: platform — the default result budgets stay 512 MiB on iPadOS and 4 GiB on desktop; they are revisited after the `sim-bench` profiles. Approved by the user 2026-11-22.
- Resolution (amendment, approved 2026-11-27): the desktop default stays 4 GiB until Q-SIM-25 decides it (see there); iPadOS stays 512 MiB. Approved by the user 2026-11-27.

### Q-SIM-17: Raw file header fields are not reproducible
- Kind: quirk
- Status: approved 2026-11-22 (recommendation in `docs/decisions/m9-decision-table.md`, approved by the user 2026-11-22)
- ngspice behavior: raw files contain `Date:` (wall clock) and `Command: ngspice-<ver>, Build <date>`, and the binary data is host byte order (`fwrite` of `double`).
- Evidence: src/frontend/rawfile.c:114-130, src/frontend/rawfile.c:224-258
- Options: golden comparisons ignore `Date:` and `Command:` lines (recommended) | Hefesto writes a fixed date in test mode.
- Recommendation: ignore those lines when comparing. Hefesto always writes little-endian data, which is native on all supported targets.
- Resolution: fix — golden comparisons of raw files ignore the `Date:` and `Command:` header lines; Hefesto always writes little-endian binary data. Approved by the user 2026-11-22.

### Q-SIM-18: [platform] IRSIM replacement on iPadOS
- Kind: platform
- ngspice behavior: XSPICE digital code models and event-driven nodes (`ngGet_Evt_NodeInfo`, `ngSpice_Init_Evt`) could provide switch- or logic-level simulation in-process. IRSIM has no in-process path on iPad (Q-LEGACY-71).
- Evidence: src/include/ngspice/sharedspice.h:185-210, src/include/ngspice/sharedspice.h:370-405
- Options: no switch-level simulation on iPad | embed IRSIM as a library (it is not designed for that) | map `.sim` to an XSPICE digital netlist.
- Recommendation: defer. Decide together with Q-LEGACY-71.
- Resolution: platform — no switch-level simulation on iPadOS; IRSIM is desktop-only and embedded ngspice provides simulation on every platform (same answer as Q-LEGACY-71) (X-4, P-13, 2026-11-07).
- Moot: capability removed 2026-12-03 (Q-LEGACY-149).

### Q-SIM-19: [platform] Background execution on iPadOS
- Kind: platform
- Status: approved 2026-11-22 (recommendation in `docs/decisions/m9-decision-table.md`, approved by the user 2026-11-22)
- ngspice behavior: not applicable (an iPadOS lifecycle question). iPadOS suspends apps in the background, so a long simulation cannot keep running when the user switches apps.
- Evidence: not applicable
- Options: pause on background (current spec) | request a background-processing task (time-limited and not guaranteed) | a remote engine.
- Recommendation: pause and resume, as specified. Show an in-app notice when a run is paused.
- Resolution: platform — as specified: on iPadOS a running simulation is paused when the app goes to the background and resumed when it returns, with an in-app notice (M14). Approved by the user 2026-11-22.

### Q-SIM-20: [platform] How `hefesto-simd` links ngspice on desktop
- Kind: platform
- Status: approved 2026-11-22 (proposed 2026-11-22 by the M9 plan, `openspec/changes/m9-lvs-simulation` design D2; approved by the user 2026-11-22, `docs/decisions/m9-decision-table.md`)
- ngspice behavior: ngspice's core is under the Modified BSD licence. KLU is LGPLv2, numparam is LGPLv2 or newer, and `src/osdi` is MPL-2.0. On desktop, `simulation-engine-embedding` runs ngspice in the separate worker executable `hefesto-simd`, which talks to the core over IPC. The requirement "ngspice embedded as a library" also asks for a static archive "on every platform". Under the M9 rule, an external tool keeps its licence boundary as a subprocess or an optional plugin.
- Evidence: COPYING:1-45; `openspec/specs/simulation-engine-embedding/spec.md` (Requirements "ngspice embedded as a library" and "Crash containment on desktop"); `docs/decisions/audit/DECISIONS.md` D-28
- Options:
  - (a) On desktop, build ngspice as one shared library, `libngspice-hefesto`, from the pinned source and the Hefesto patches. The engine adapter is a separate plugin, `hefesto-ngspice-adapter`, which links the library; in release builds only `hefesto-simd` loads it, through the install-relative runpath. The editor, the CLI and the core never link ngspice or the plugin. A user can replace the library: on macOS `hefesto-simd` carries the disable-library-validation entitlement (and is sandboxed), and the build documentation describes how to sign a rebuilt library. The linking goes through D-28's legal review before the Desktop Beta. iPadOS stays with D-28.
  - (b) Link ngspice statically into `hefesto-simd`, and offer its object files and relink instructions on request.
  - (c) Link it statically into the editor process (rejected by the licence rule).
- Recommendation: (a). The process boundary and a library the user can actually replace are intended to meet the LGPL obligations without a relink kit; D-28 recommends a legal review before linking is settled, so that position is confirmed by the review before the Desktop Beta, not assumed. Without the entitlement, a notarized hardened-runtime worker would refuse a user-signed library, and the library would not be replaceable in practice. The option also keeps the code-model and OSDI registries the same as in the static build. The spec's "static archive on every platform" becomes "as D-28 settles on iPadOS, a shared library behind the adapter plugin on desktop". MPL-2.0 requires the source of every covered file in the executable (the whole OSDI tree as built), not only the modified files.
- Resolution: platform — option (a): on Linux and macOS ngspice is built as one shared library, `libngspice-hefesto`, linked only by the separate engine adapter plugin `hefesto-ngspice-adapter`; in release builds only the sandboxed worker `hefesto-simd` loads that plugin, through an install-relative run path; the editor, the CLI and the core never link ngspice or the plugin, and a CI check enforces this. The user can replace the library: on macOS `hefesto-simd` alone disables library validation, and the build documentation describes how to sign a rebuilt library. The desktop linking goes through D-28's legal review before the Desktop Beta; the review can change the link type without touching the editor. iPadOS follows D-28. Approved by the user 2026-11-22.

### Q-SIM-21: [platform] Worker IPC transport and the platform contract
- Kind: platform
- Status: approved 2026-11-22 (proposed 2026-11-22 by the M9 plan; approved by the user 2026-11-22, `docs/decisions/m9-decision-table.md`)
- ngspice behavior: n/a. This is a Hefesto host question.
  - `platform::ProcessRunner` offers only a blocking `run(request) -> {exit_code, stdout, stderr}` (`src/core/include/hefesto/platform/process_runner.hpp`).
  - `hefesto-simd` needs a long-lived, bidirectional and streaming channel that carries deck lines, commands, events and float64 vectors. It must also be restarted after a crash.
- Evidence: `src/core/include/hefesto/platform/process_runner.hpp`; `openspec/specs/simulation-engine-embedding/spec.md` (Requirement "Crash containment on desktop"); `openspec/specs/hefesto-architecture/spec.md` (Requirement "Platform services abstraction")
- Options:
  - (a) A new platform service `platform::WorkerHost`:
    - it starts a worker and returns a `WorkerChannel` with `send(frame)`, a receive callback, `terminate()` and an exit callback;
    - frames are length-prefixed, little-endian binary messages over the worker's stdin and stdout pipes;
    - a version handshake comes first, and heartbeats follow;
    - hosts implement it in `src/cli` and the desktop shell, and the iPadOS host reports it unsupported.
  - (b) A Unix-domain socket per worker.
  - (c) Shared memory for vectors, plus a pipe for control.
- Recommendation: (a). Pipes exist on both desktop hosts, need no file-system names or permissions, and close by themselves when the worker dies. Shared memory (c) can be added later behind the same frames if profiling shows that vector transfer dominates.
- Resolution: platform — option (a): a new platform service `platform::WorkerHost` starts a worker and returns a `WorkerChannel` (`send(frame)`, receive callback, `terminate()`, exit callback); frames are length-prefixed little-endian binary messages over the worker's stdin and stdout pipes, with a version handshake first and heartbeats after; `src/cli` and the desktop shell implement it, and the iPadOS host reports it unsupported. Approved by the user 2026-11-22.

### Q-SIM-22: In-process simulation on desktop
- Kind: platform
- Status: approved 2026-11-22 (proposed 2026-11-22 by the M9 plan; approved by the user 2026-11-22, `docs/decisions/m9-decision-table.md`); enforcement-gap amendment approved 2026-11-25 (user decision of 2026-11-25)
- ngspice behavior: n/a. The `simulation-engine-embedding` requirement "Crash containment on desktop" says "A setting MAY select in-process execution on desktop, for debugging". Under Q-SIM-20 (a), the editor never links ngspice.
- Evidence: `openspec/specs/simulation-engine-embedding/spec.md` (Requirement "Crash containment on desktop")
- Options: (a) developer builds only: the developer desktop host loads the same `hefesto-ngspice-adapter` plugin that `hefesto-simd` loads (Q-SIM-20 (a)), so no adapter code and no `sharedspice.h` include is compiled into the editor, and release builds neither offer the setting nor load the plugin; (b) keep it as a user setting in release builds; (c) drop it on desktop.
- Recommendation: (a). Developers keep a debuggable path that matches the iPadOS in-process engine, the licence boundary check stays "only the worker, or the developer host, loads the adapter plugin", and users cannot lose unsaved layout work to an engine crash.
- Resolution: platform — option (a): in-process simulation on desktop exists only in developer builds, which load the same `hefesto-ngspice-adapter` plugin that `hefesto-simd` loads; release builds neither offer the setting nor load the plugin into the editor. Approved by the user 2026-11-22.
- Resolution (amendment, approved 2026-11-25): the enforcement gap of `scripts/check_engine_boundary.py` recorded under m9 task 4.3 (no tool checks yet that release builds do not offer the setting; the plugin rule finds only the literal plugin name) is accepted until SIMD task 5.4's release-configuration CI leg (`HEFESTO_DEVELOPER_BUILD` OFF, `HEFESTO_BUILD_NGSPICE=ON`, `hefesto-simd` built) runs the check without `--developer-build`. Approved by the user 2026-11-25.

### Q-SIM-23: Reference ngspice build for the SIM and SIMADV captures
- Kind: doc-mismatch
- Status: approved 2026-11-22 (proposed 2026-11-22 by the M9 plan; approved by the user 2026-11-22, `docs/decisions/m9-decision-table.md`)
- ngspice behavior: n/a. The question is about Hefesto's capture setup.
  - The golden container builds stock ngspice `7aa47164` (`pre-master-48`) with `--enable-cider` and applies no Hefesto patches. It has no OpenVAF.
  - `tests/golden/SIM/CASES.md` requires "same source and patch level" as the engine.
  - `tests/golden/SIMADV/CASES.md` requires "the same portable-seed patch".
  - The IHP OSDI models need OpenVAF to compile.
- Evidence: `tools/golden/container/Containerfile:116-125`; `tools/golden/pins.toml:46-52`; `tests/golden/SIM/CASES.md:4`; `tests/golden/SIMADV/CASES.md:4`; `openspec/specs/simulation-engine-embedding/spec.md` (Requirements "ngspice build configuration and license hygiene" and "OSDI compact models")
- Options:
  - (a) The capture image builds ngspice from the engine's own pin (Q-SIM-7), with the Hefesto patch series and the spec's feature table (CIDER off). It adds a pinned OpenVAF to compile the IHP OSDI modules. The stock build is kept only for the existing `--with-ngshared` smoke test.
  - (b) Capture with stock ngspice, and record deviations for every seeded or OSDI case.
  - (c) Capture with Hefesto's own `hefesto-simd`.
- Recommendation: (a). The reference must be ngspice with the same source and patches as the engine. If Hefesto's engine were used (c), the captures would compare Hefesto with itself.
- Resolution: other — option (a): the capture image builds ngspice from the engine's pin (ngspice-47, `a80f6e3e`, Q-SIM-7) with the Hefesto patch series and the spec's feature table (CIDER off), as both the executable and `--with-ngshared`, and adds a pinned OpenVAF for the IHP OSDI modules; the stock build is kept only for the existing `--with-ngshared` smoke test; `tools/golden/pins.toml` moves from `7aa47164` to `a80f6e3e` (task 3.2), and roadmap principle 2 names ngspice-47 `a80f6e3e`. Approved by the user 2026-11-22.

### Q-SIM-24: Hierarchical node names for layout probes before M12
- Kind: platform
- Status: approved 2026-11-22 (proposed 2026-11-22 by the M9 plan; approved by the user 2026-11-22, `docs/decisions/m9-decision-table.md`); naming and array-element amendment approved 2026-11-27 (user decision, recommended option; R3-1, R3-2)
- ngspice behavior: n/a. Background:
  - The `simulation-ui-and-crossprobe` requirement "Probing a layout net" names nets as `irsim-interface` "Hierarchical node names" does, which is Magic's `getnode` naming. `irsim-interface` is an M12 capability.
  - Magic's `SimGetNodeName` builds names with `strcpy` and `strcat` into the fixed buffers `static nodename[256]` and `buff[256]` (`sim/SimExtract.c:765-767`); a long hierarchical path or label overflows them. `SimTxtorLabel`'s `static name[30]` cannot overflow: it holds `@=%c%d,%d` with two 32-bit integers, at most 26 characters plus the terminator (`sim/SimExtract.c:357-366`).
  - The probe looks the `getnode`-style name up in the net-name map, whose entries come from the netlister. The two names can differ for the same node (`@=` terminal names, case-collision renames, a different preferred label), so the map needs a `layoutName` field computed with the same naming function, and a fallback by connectivity.
- Evidence: `openspec/specs/simulation-ui-and-crossprobe/spec.md` (Requirement "Probing a layout net"); `openspec/specs/simulation-netlist-preparation/spec.md` (Requirement "Net name map"); `openspec/specs/irsim-interface/spec.md`; Magic `sim/SimExtract.c:357-366`, `:734-767`; `sim/SimDBstuff.c:431`
- Options:
  - (a) Bring the naming function forward into M9, tagged to the `irsim-interface` requirement. Names have no length limit in both `magic-compat` modes (X-2 tier 1). The net-name map gets a `layoutName` computed with that function at each entry's layout point, and probes fall back to connectivity when the names differ (`simulation-ui-and-crossprobe` "Probing a layout net" and `simulation-netlist-preparation` "Net name map", deltas). The `getnode`, `rsim`, `startrsim` and `simcmd` commands stay in M12.
  - (b) Option (a), and also bring the `getnode` command forward.
  - (c) A Hefesto-only naming rule for probes.
- Recommendation: (a). Probing needs only the names. The command belongs with the rest of the IRSIM interface, which stays M12 (UI-CLIENT-002 is not retired).
- Resolution: platform — option (a): the hierarchical node-naming function is brought forward into M9, tagged to `irsim-interface` "Hierarchical node names", with no length limit in both `magic-compat` modes (X-2 tier 1); the net name map gets a `layoutName` field computed with that function at each entry's layout point, and a layout probe looks up `layoutName` first and falls back to connectivity when the names differ; `getnode`, `rsim`, `startrsim` and `simcmd` stay in M12. Approved by the user 2026-11-22.
- Resolution (amendment, approved 2026-11-27): the probe uses `getnode`'s normal naming (preferred label, else the extractor's generated name), never the positional `@=` names of `getnode fast`; a use-path array element outside the array's range fails with `SIM-PROBE-003` `no instance <element> in cell <cell>`; both in both `magic-compat` modes. `simulation-ui-and-crossprobe` "Probing a layout net", scenarios "Probe uses the normal node name" and "Array element outside the array". Approved by the user 2026-11-27.
- Note (2026-12-03): `irsim-interface` was removed from scope (Q-LEGACY-149); the naming requirements this entry brought forward now live in `simulation-ui-and-crossprobe` ("Hierarchical node names", "Node name preference order"), and `getnode` fails with UI-SCOPE-001 (Q-LEGACY-152). The resolution still governs the probe naming.

### Q-SIM-25: Simulation input and transport limits
- Kind: bug
- Status: approved 2026-11-22 (proposed 2026-11-22 by the M9 plan; approved by the user 2026-11-22, `docs/decisions/m9-decision-table.md`); job-log cap and interim result budget amendment approved 2026-11-27 (user decision, recommended option; R3-5, R3-6)
- ngspice behavior: ngspice bounds decks and results only by memory. The result budget of `simulation-analyses-and-results` (Q-SIM-16) covers vectors, but nothing bounds:
  - deck size;
  - include depth;
  - the IPC frames of Q-SIM-21;
  - the size of a run set;
  - the size of an imported raw file.
- Evidence: `openspec/specs/simulation-analyses-and-results/spec.md` (Requirement "Saved vectors and memory budget"); `openspec/specs/simulation-netlist-preparation/spec.md` (Requirement "Deck validation and sanitisation"); `openspec/specs/simulation-sweeps/spec.md`, `simulation-monte-carlo/spec.md`
- Options:
  - (a) Configurable limits, each with its own diagnostic:
    - prepared deck 256 MiB;
    - include depth 32;
    - IPC frame 64 MiB (vectors are sent in chunks);
    - worker start-up 10 s, then a heartbeat every 2 s, with a timeout of 10 s;
    - 100 000 points per run set and 100 000 Monte Carlo samples;
    - raw import 4 GiB, and never more than the result budget once loaded.
  - (b) Memory-only limits.
  - (c) The values of (a) as fixed limits.
- Recommendation: (a). The values are far above every PDK testbench and golden case. Hostile or runaway inputs fail with a message, and a stuck worker is detected and replaced.
- Resolution: fix — option (a): configurable limits, each with its own diagnostic: prepared deck 256 MiB; include depth 32; IPC frame 64 MiB (vectors in chunks); worker start-up 10 s, then a heartbeat every 2 s with a 10 s timeout; 100 000 points per run set and 100 000 Monte Carlo samples; raw import 4 GiB and never more than the result budget once loaded. Approved by the user 2026-11-22.
- Resolution (amendment, approved 2026-11-27): the job log kept in memory is capped at 64 MiB of text, a setting that can be lowered and never raised past twice the default (design D18); lines past the cap are dropped and counted (`simulation-analyses-and-results` "Job lifecycle", scenario "Job log capped in memory"; also under the user's standing rule for crafted-input limits in both modes). Interim value: the result budget is 4 GiB on desktop (512 MiB on iPadOS) until this entry decides it (`simulation-analyses-and-results` "Saved vectors and memory budget", scenario "Default result budget"). Approved by the user 2026-11-27.

### Q-SIM-26: When D-28 must be settled
- Kind: platform
- Status: approved 2026-11-22 (proposed 2026-11-22 by the M9 plan; approved by the user 2026-11-22, `docs/decisions/m9-decision-table.md`)
- ngspice behavior: n/a. D-28 is about how the LGPL and MPL parts are linked into the iPadOS app; its priority is "blocks M9 (must be settled before M14)", which matches the roadmap's M9 "Early de-risking" line ("must be decided before M14"). There is no conflict between the two. What is new is the desktop question that M9 raises (Q-SIM-20), because Desktop Beta ships `hefesto-simd`. The draft resolution of Q-SIM-1 says "confirm in D-28 before M9".
- Evidence: `docs/roadmap.md` (M9 "Early de-risking" and the de-risking schedule); `docs/decisions/audit/DECISIONS.md` D-28; Q-SIM-1
- Options:
  - (a) Decide the desktop linking (Q-SIM-20) in R0 and put it through D-28's legal review before the Desktop Beta. The iPadOS choice (static with a relink offer, or an embedded framework) stays where D-28 puts it, before M14, after the same review. The roadmap and D-28 gain a sentence naming the desktop part.
  - (b) Decide the desktop and iPadOS linking together before M9 implementation starts.
  - (c) Decide everything before M14, and ship the Desktop Beta without a recorded desktop decision.
- Recommendation: (a). The desktop build is the one M9 ships, and its boundary does not depend on how the iPadOS question is answered.
- Resolution: other — option (a): the desktop linking (Q-SIM-20) is decided in R0 and goes through D-28's legal review before the Desktop Beta; the iPadOS choice stays where D-28 puts it, before M14, after the same review; the roadmap and D-28 name the desktop part. Approved by the user 2026-11-22.

### Q-SIM-27: Desktop Beta sign-off
- Kind: platform
- Status: approved 2026-11-22 (proposed 2026-11-22 by the M9 plan; approved by the user 2026-11-22, `docs/decisions/m9-decision-table.md`); layout amendment approved 2026-11-25 (user decision of 2026-11-25)
- ngspice behavior: n/a. The roadmap defines Desktop Beta as "the complete flow (schematic → simulation → layout → DRC → GDS → extraction → LVS → post-layout simulation) on Linux and macOS". No checklist exists, unlike the Desktop Alpha checklist of M4 (`docs/roadmap.md`, M4 status, task 13.6 of m4-scripting).
- Evidence: `docs/roadmap.md` (M4 and M9 sections); `openspec/changes/m4-scripting/tasks.md` 13.6
- Options:
  - (a) A beta flow per PDK, checked by end-to-end tests in CI on Linux x86_64 and macOS arm64 and then signed off by the user on real pointers, like Desktop Alpha. The flows are sky130 `inv_1`, gf180mcu `gf180mcu_fd_sc_mcu7t5v0__inv_1` and IHP `sg13g2_inv_1`. Each flow runs these steps:
    1. an inverter schematic `beta_inv.sch` with the devices and sizes of the library inverter is drawn in Hefesto (by the flow's script in CI, by hand for the sign-off), placed in a shared testbench `beta_tb.sch` with a pulse input and a fixed FO4 load (four copies of the same inverter), and simulated (`tran`, `tpd` as the mean of the 50 %–50 % rise and fall delays);
    2. a layout cell `beta_inv` is drawn in Hefesto: an instance of the library inverter plus Hefesto-drawn metal1 pins and labels; it has no errors under Hefesto's DRC with the PDK's Magic tech file, and is written to GDS (KLayout sign-off DRC, P-18, is not part of the Beta flow);
    3. the layout is extracted;
    4. LVS of `beta_inv` against `beta_inv.sch` matches (for IHP, the PDK's `sg13g2_inv_1.sch` is also compared, as a cross-check);
    5. the post-layout simulation of `beta_inv` with parasitic mode `rc` runs in the same testbench, and its `tpd` is within 30 % of the schematic run's.
  
  The CI scripts and inputs are authored by GOLDEN from the specs; the user redraws both cells for the sign-off.
  - (b) sky130 only.
  - (c) CI only, with no user sign-off.
- Recommendation: (a). All three PDKs are first-class from M1 on, the inverters exist in every library, every roadmap step runs inside Hefesto, and the 30 % band with a fixed FO4 load catches a broken parasitic path without becoming a timing sign-off. An unloaded output would let parasitics alone move the delay by more than 30 %.
- Resolution: other — option (a): Desktop Beta is signed off on one flow per PDK (sky130 `inv_1`, gf180mcu `gf180mcu_fd_sc_mcu7t5v0__inv_1`, IHP `sg13g2_inv_1`) on Linux x86_64 and macOS arm64: an inverter schematic `beta_inv.sch` drawn in Hefesto and simulated in a shared testbench with a fixed FO4 load (`tran`, `tpd` the mean of the 50 %–50 % rise and fall delays); a layout cell `beta_inv` drawn in Hefesto, clean under Hefesto's DRC with the PDK's Magic tech file and written to GDS (KLayout sign-off is not part of Beta); extraction; an LVS match against `beta_inv.sch`; post-layout `rc` simulation in the same testbench with `tpd` within 30 % of the schematic run. Each flow is an end-to-end CI case, followed by the user's sign-off on real input. Approved by the user 2026-11-22.
- Resolution (amendment, approved 2026-11-25): the layout cell `beta_inv` is drawn entirely in Hefesto: its two transistors, with the devices and sizes of the library inverter, and its diffusion, poly, contacts and metal1, plus the metal1 pins and labels `A`, `Y`, power and ground; it holds no instance of the PDK inverter cell. This replaces "an instance of the library inverter" in option (a) step 2. SIMREF draws the cells under `tests/e2e/beta/<pdk>/` (m9 design D19 "Beta flow inputs", task 20.2). Approved by the user 2026-11-25.

### Q-SIM-28: Simulation performance gate
- Kind: platform
- Status: approved 2026-11-22 (proposed 2026-11-22 by the M9 plan; approved by the user 2026-11-22, `docs/decisions/m9-decision-table.md`)
- ngspice behavior: n/a. The solver time is ngspice's own. Hefesto adds deck preparation, IPC transfer and result storage. `hefesto-performance` sets no target for simulation, apart from the waveform rendering requirement of `simulation-ui-and-crossprobe`.
- Evidence: `openspec/specs/hefesto-performance/spec.md`; `openspec/specs/simulation-ui-and-crossprobe/spec.md` (Requirement "Waveform rendering performance")
- Options:
  - (a) Two gates:
    - Hefesto overhead, meaning the whole job time minus ngspice's own analysis time as reported by ngspice's `rusage` command (not the worker process's resource usage, which includes Hefesto's adapter and transfer time), is at most 10 % of ngspice's time on three reference decks: the sky130 inverter `tran`, a 1 000-device post-layout `rc` deck, and a 1 000-point sweep (including the worker reuse steps between points);
    - a 1 000-sample Monte Carlo of the inverter scales by at least 0.6 × the worker count for every `w` up to `min(4, physical_cores − 1)` of the measuring runner: up to 3 on the 4-vCPU Linux runner, 2 on the 3-vCPU macOS runner, and 4 on the M3 Pro bench machine or a larger runner.
  - (b) Wall time only, reported for information.
  - (c) No gate in M9.
- Recommendation: (a). It measures what Hefesto controls, it is stable across runners because it is a ratio, and it catches a slow IPC path.
- Resolution: platform — option (a): Hefesto overhead (job time minus ngspice's own `rusage` analysis time) at most 10 % of ngspice's time on the three reference decks; a 1 000-sample Monte Carlo of the inverter scales by at least 0.6 × `w` for every `w` up to `min(4, physical_cores − 1)` of the measuring runner. Approved by the user 2026-11-22.

### Q-SIM-29: Layout DUT behaviours no Q-row covered (records R5-2)
- Kind: other
- Status: approved 2026-12-01 (user decision, recommended option: all six as implemented) (raised 2026-11-30 by SIMDECK as R5-2 of `docs/decisions/m9-decision-table.md`; heading added by the GOLDEN/DECIDE workstream of M9 round 7 so the row has an open-questions entry, no new choice)
- ngspice behavior: n/a (native deck preparation; Magic's `ext2spice` writes the DUT text these rules act on).
- Evidence: `docs/decisions/m9-decision-table.md` R5-2; design "As landed (SIMDECK layout DUT; M9 R5)"; `src/core/src/sim/deck/` layout DUT preparation; `tests/unit/sim/deck/layout_dut_test.cpp`.
- Options: (a) keep all six as implemented, in both `magic-compat` modes | (b) decide each item separately
- Recommendation: (a).
- Spec effect: `simulation-netlist-preparation` "Case-collision handling", "sg13g2 mismatch flag on extracted devices", "Parasitic modes", "Net name map" (scenarios owned by SIMLAYOUT in round 7).
- Resolution: other: (a): (a) case-collision renames skip a generated name already in use (`N`, `n`, `n__c1` gives `n__c2`); nodes and instances are separate namespaces per subcircuit; an instance rename logs `Renamed instance <old> to <new> (case collision)` (`SIM-DECK-018`); (b) `mm_ok=1` goes on `M`/`X` cards whose model matches `sg13_*_nmos|pmos`, whatever the PDK is called, only in the Monte Carlo modes `mismatch` and `both`; (c) mode `rc` runs `extresist` once on the DUT cell with Magic's default options when a cell's `.res.ext` is missing or older than its `.ext`, keeping the session's `extresist` options; (d) ports of instantiated subcells get no map entry of their own and a `.global` net gets one entry named by the global; (e) a net the naming function cannot name keeps an empty `layout_name` with warning `SIM-DECK-020`; (f) the reuse warning `SIM-DECK-019` is given whenever reuse is set. Both `magic-compat` modes. Approved by the user 2026-12-01 with the recommended option (R5-2).

### Q-SIM-30: 3D feed, probe and op-annotation behaviours no Q-row covered (records R5-3)
- Kind: other
- Status: approved 2026-12-01 (user decision, recommended option: all six as implemented; native choice in both modes, the reference tools have no 3D feed or op overlay) (raised 2026-11-30 by SIMPROBE as R5-3 of `docs/decisions/m9-decision-table.md`; heading added by the GOLDEN/DECIDE workstream of M9 round 7, no new choice)
- ngspice behavior: n/a (native); Magic's IRSIM `RSIM=` labels are the nearest Magic behaviour and are not reproduced.
- Evidence: `docs/decisions/m9-decision-table.md` R5-3; design "As landed (SIMPROBE; M9 R5)"; `tests/unit/sim/probe/{overlay_feed,probe_vectors}_test.cpp`.
- Options: (a) keep all six as implemented | (b) decide each item separately
- Recommendation: (a).
- Spec effect: `simulation-ui-and-crossprobe` "Data feed to 3D overlays", "Probing a layout net", "Probing device currents", "Operating-point annotation" (scenarios owned by SIMLAYOUT in round 7).
- Resolution: other: (a): (a) a time outside the plot's scale is an error (`SIM-PROBE-006`), never clamped; (b) complex plots (`ac`, `noise`) give no overlay or annotation values (`SIM-PROBE-012`); (c) a node's vector is found as `<simName>` or `v(<simName>)`, ignoring case; (d) resistor edges are the `R` cards at the top level of the DUT subcircuit whose two nodes are map entries, naming nodes by rnode; (e) device-current vectors match `@<letter>.xdut.<path>[<param>]`, with a wrapper-subcircuit form and a raw-deck top-level form; (f) op labels have 3 significant digits with an SI prefix (ASCII `u` for micro) and are view-only records, never database labels. Both `magic-compat` modes. Approved by the user 2026-12-01 with the recommended option (R5-3).

### Q-SIM-31: Worker start before the first job
- Kind: platform
- Status: approved 2026-12-07 (user's standing rule of 2026-12-02: follow the recommendation) (raised 2026-12-07 by the M9 round-10 integration after `sim-bench` run 47727977194 failed the Q-SIM-28 single-run overhead gate)
- ngspice behavior: n/a (Hefesto's worker process; ngspice runs inside it unchanged).
- Evidence: Q-SIM-28; `bench/sim/sim_bench.py`; per-phase timing of the `inv` deck on the M3 Pro (macos-release): the worker's start and confinement took 8–10 ms of a job whose analysis takes 27–30 ms; `openspec/changes/m9-lvs-simulation/tasks.md` 19.2.
- Options:
  - (1) start the session's workers in the background when a testbench is created or selected, confined exactly as a job's worker, replaced after a fault, shut down with the session;
  - (2) write `result.raw` after the job's result is available instead of before `sim run -wait` returns.
- Recommendation: (1). The user gains the worker start on the first job of a session. (2) moves the result write out of what `sim-bench` times without making the result any sooner usable, so it changes the measurement rather than the latency.
- Spec effect: `simulation-engine-embedding` "Crash containment on desktop" (paragraph and scenarios "Worker started before the first job", "Pre-started worker killed while idle", "Pre-started workers end with their session").
- Resolution: platform — option (1): `sim testbench new` and `sim testbench select` start, in the background, a worker for every pool slot without one (`JobManager::prestart`); it is started and confined exactly as a job's worker and keeps its confinement notes for the first job's log; a job submitted meanwhile waits for that start; an idle pre-started worker that faults, or the worker of a faulted job, is replaced by a new pre-started one, and after `kMaxWarmFailures` (3) failed starts in a row no more are started until the next testbench command; workers belong to their session's `JobManager` and end with it. Q-SIM-28's target and `sim-bench`'s job time (request to result) are unchanged. Both compat modes (the worker has no compat branch).

### Q-SIM-32: The reference of the simulation overhead gate
- Kind: platform
- Status: approved 2026-12-07 by the user
- ngspice behavior: n/a (the reference run is the pinned ngspice executable of the same build, unchanged).
- Evidence: Q-SIM-28; R10-PERF-2; Q-SIM-31; `openspec/changes/m9-lvs-simulation/tasks.md` 19.2 (after the result-path fixes and the worker start before the first job, the M3 Pro still measured inv 13.4 % and rc1000 11.5 % against ngspice's `rusage` `Total analysis time`; 1.3–2.6 ms of the inverter's gap is ngspice's own setup inside the worker's run, which that timer does not count).
- Options:
  - (1) the overhead's reference is the wall time of the standalone ngspice executable running the same deck in batch mode, its result written as a binary raw file (`ngspice -b -r`), the median of the same number of runs; the 10 % target stays;
  - (2) keep the `rusage` reference and the gate, and waive the single-run decks for Beta;
  - (3) keep the `rusage` reference and raise the target to 15 %;
  - (4) keep the reference and the target and keep optimizing.
- Recommendation: (1).
- Spec effect: `hefesto-performance` "LVS and simulation throughput" (the simulation overhead's definition, the "Simulation overhead" scenario, the new scenario "Overhead reference is standalone ngspice's wall time", the as-implemented note).
- Resolution: platform — option (1): `sim-bench` gates Hefesto's job time (the op script's wall time minus the base script's, unchanged) against the median wall time of `ngspice -b -r <deck>.raw <deck>` over `--repeat` runs (the sweep as its `.control` loop with no raw file, as `-keep none` stores none); a run that fails or leaves no raw file does not count; the 10 % target stays; ngspice's `rusage` `Total analysis time` is still reported, for information. This replaces the reference of Q-SIM-28 and R10-PERF-2. Both compat modes (a benchmark).

### Q-SIM-33: Result vectors while a transient runs
- Kind: platform
- Status: approved 2026-12-19 (user's standing rule of 2026-12-02: follow the recommendation) (raised 2026-12-19 by the M9 round-10 integration after `sim-bench` job 155493221275 measured rc1000 at 10.1 %)
- ngspice behavior: n/a (ngspice runs unchanged; its shared-library API documents reading vectors during a run under `ngSpice_LockRealloc`).
- Evidence: Q-SIM-28; Q-SIM-32; per-phase timing of rc1000 on the Linux runner (AMD EPYC 7763, 2026-12-19): analysis ~903 ms, then the result's transfer ~27 ms, `result.raw` ~14 ms, teardown ~9 ms; `openspec/changes/m9-lvs-simulation/tasks.md` 19.2.
- Options:
  - (1) at each progress report of a running transient, send the points its vectors hold so far (counted on ngspice's thread at that report, read with reallocation locked), and after the run only the rest; a `vectors_reset` event voids what was sent when the run's plot changes;
  - (2) the worker writes `result.raw` into a job directory and the core reads it back;
  - (3) keep sending the whole result after the run.
- Recommendation: (1).
- Spec effect: `simulation-engine-embedding` "Crash containment on desktop" (the paragraph on result vectors while a transient runs and the scenario "Result vectors sent while a transient runs"); `simulation-analyses-and-results` "Final vector retrieval".
- Resolution: platform — option (1): ABI 3 (`hefesto_engine_vector::plot`, `hefesto_engine_api::stored_vectors`), protocol 2 (later chunks continue a vector by name; event `vectors_reset`); the stored result is unchanged bit for bit. Both compat modes.

### Q-SIM-37: Worker reuse over long run sets
- Kind: platform
- Status: approved 2026-12-23 (user's standing rule of 2026-12-02: follow the recommendation) (raised 2026-12-23 by the `sim-bench` sweep work after Performance run 51229865061 measured the 1 000-point sweep at 10.4-12.2 %)
- ngspice behavior: n/a (ngspice runs unchanged; its own sweep keeps one circuit and alters it, Hefesto loads a new deck per point).
- Evidence: Q-SIM-28; Q-SIM-31; probe workflow on a scratch branch (2026-12-23), the 300-point `sim-bench` sweep timed per point inside the worker: Intel Xeon 6975P-C runner, a reused worker 543 ms per point over the first 25 points and 556 ms over the last 25, a worker replaced every 25 jobs a flat 544 ms (every 10: 544 ms), ngspice's `.control` loop 532 ms per point; AMD EPYC 7763 runner, a reused worker 799 ms rising to 885-895 ms after 300 points; `malloc_trim` after each clear and glibc's tcache and fastbins turned off did not change the rise; 10 sweeps of 100 points in fresh workers took 707 s against 721 s for one 1 000-point sweep while ngspice took 684 s both ways; `openspec/changes/m9-lvs-simulation/tasks.md` 19.2.
- Options:
  - (1) replace a healthy worker after 25 jobs (the next job, or a pre-started worker when workers are pre-started, starts a new one);
  - (2) keep one worker per slot for the whole session and accept the slowdown;
  - (3) run sweep points by altering the loaded circuit instead of loading each point's deck.
- Recommendation: (1). One worker start (a few ms) per 25 jobs against a slowdown that reached 10 % within 300 points; (3) changes what a point runs (its own prepared deck, seed and corner) and its isolation.
- Spec effect: `simulation-engine-embedding` "Crash containment on desktop" (the paragraph on reuse between jobs and the scenario "Worker replaced after its job limit").
- Resolution: platform — option (1): `sim::kJobsPerEngine` (25, `JobManagerOptions::jobs_per_engine`; 0 keeps a worker until it faults): after its 25th job a worker is ended and the slot's next job, or a pre-started worker, starts a new one; results do not depend on it (every job already loads its deck into a cleared engine with the per-load initialisation). Both compat modes (the worker has no compat branch).

### Q-SIM-38: ngspice's timed reference-value text in the worker
- Kind: platform
- Status: approved 2026-12-23 (user's standing rule of 2026-12-02: follow the recommendation) (raised 2026-12-23 by the `sim-bench` inverter work after Performance run 51229865061 measured the inverter at 11.5 %)
- ngspice behavior: unless the variable `norefvalue` is set, `OUTpData` (`src/frontend/outitf.c`) calls `clock()` at every stored point and, every 0.25 s of CPU time, prints ` Reference value : <v>` followed by a carriage return; `set norefvalue` sets `ft_norefprint`, which skips both.
- Evidence: Q-SIM-28; Q-SIM-32; probe workflow on a scratch branch (2026-12-23, `sim-bench`'s inverter, op script minus base script as in `sim-bench`): on an AMD EPYC 7763 runner the job took 76.4 ms against `ngspice -b -r` 72.3 ms, of which the analysis (ngspice's background thread) 71.3 ms against the executable's `Total analysis time` of 67.2 ms, and every other phase (load 0.5 ms, result transfer 1.8 ms, `result.raw` and the job files 2.5 ms, teardown 1.1 ms) was no larger than the executable's own start-up, raw-file writing and exit; `strace -f` showed 20 033 `clock_gettime(CLOCK_PROCESS_CPUTIME_ID)` system calls in the worker's analysis thread (glibc's `clock()`, called by `frontend/outitf.c` at every stored point to decide whether the timed `Reference value` text is due) and the same number in the executable; a loop of 20 000 `clock()` calls takes 11.1-11.5 ms on an AMD EPYC 9V74 runner (whatever the number of threads in the process) and ~5 ms on the M3 Pro (`getrusage`); `openspec/changes/m9-lvs-simulation/tasks.md` 19.2.
- Options:
  - (1) add `set norefvalue` to the adapter's fixed initialisation;
  - (2) keep ngspice's default;
  - (3) patch the pinned ngspice to read the clock less often (the reference executable is built from the same sources).
- Recommendation: (1). The text carries no information Hefesto uses (progress comes from the status callback), it lands inside the next job-log line, and the golden reference runs already set `norefvalue`.
- Spec effect: `simulation-engine-embedding` "Deterministic engine initialisation" (command 4 and the scenario "No timed reference-value text").
- Resolution: platform — option (1): `set norefvalue` after `set filetype=binary` in `api_create` (`src/simd/adapter/ngspice_adapter.cpp`). Both compat modes (the worker has no compat branch).

### Q-SIM-39: The core's work after a transient ends (rc1000 overhead)
- Kind: platform
- Status: approved 2026-12-24 (user's standing rule of 2026-12-02: follow the recommendation) (raised 2026-12-24 by the `sim-bench` rc1000 work after Performance jobs 158946296863 and 158946756241 measured rc1000 at 8.9 % and 11.4 %)
- ngspice behavior: `ngspice -b -r <file>` writes each point to the raw file as the analysis stores it (`OUTpD_file`) and fixes up the point count at the end; the shared library keeps every vector in memory (`OUTpD_memory`), and Hefesto writes `result.raw` from the vectors the core receives (Q-SIM-33).
- Evidence: Q-SIM-28; Q-SIM-32; Q-SIM-33; probe workflow on a scratch branch (`probe/sim-rc1000`, since deleted; runs 51487763441, 51492472650, 51496379358, 51499055891, 51506026615, 51509813869, 51512812778), host phases timestamped per job, `perf record` per thread, and the gate's own order (three `ngspice -b -r` runs, then three op/base pairs, median of 3, trials repeated with the variant order rotated). (a) The earlier interleaved probes overwrote ngspice's previous raw file and kept every job folder: ngspice then paid truncation and writeback of 40 MB per run (sys 62-80 ms against 19 ms in the gate) and looked slower than Hefesto; with a fresh raw file per ngspice run and the job folders removed, as `sim-bench` does, main measured rc1000 at +2.5-2.9 % (AMD EPYC 7763), +7.1-7.4 % (Intel Xeon 6975P-C), +9.0-9.2 % (Xeon Platinum 8370C) and +11.3-12.0 % (Xeon 6973P-C). (b) The job's serial tail after the analysis thread ends (perf, Xeon 8370C: analysis thread 7 413 samples against ngspice's 7 411, then 32 ms of core work): the rest of the vectors (3-6 ms), the transposition of the 40 MB `result.raw` (render_block 17-21 ms on the helper, longer than the write itself: memory-bound) and the write (10-12 ms). (c) The per-piece `std::async` thread: ~40 thread starts and 16 MiB stack releases per result; on an AMD EPYC 9V74 runner under writeback pressure the file took 54.5 ms to write against 9.7 ms with one helper (TLB shootdowns: `hyperv_flush_tlb_multi` in the tail). (d) Vector growth: the core appended each round with `std::vector::insert`, so each vector was copied at every doubling (53-61 % of the core's 12 000 page faults in libc `memmove`), the last copy after the run.
- Options:
  - (1) transpose `result.raw` on up to three helper threads started once (one per core besides the writer), and grow a streamed vector once to the length the transient's last progress report projects;
  - (2) write `result.raw` while the run lasts (the header's `No. Points` is known only at the end: data at a guessed offset, rewritten when the guess misses; a new file-system primitive for positioned writes);
  - (3) let ngspice write the raw file itself during the run (`bg_run` with a file: breaks `.meas`, Q-SIM-33 and pause/resume);
  - (4) leave it.
- Recommendation: (1). It removes most of the serial tail with no change to frames, protocol or file bytes; (2) and (3) change where and when the store writes and are left as the next steps if the gate needs them.
- Spec effect: `simulation-engine-embedding` "Crash containment on desktop" (the paragraph on writing `result.raw` and the scenario "Result file written with a few helper threads").
- Resolution: platform — option (1): `PieceRenderer` and `render_helpers` (`kMaxRenderHelpers` = 3) in `src/core/src/sim/result/raw_write.cpp`; `WorkerEngine::reserve_for` (`kMaxProjection` = 8) in `src/core/src/sim/engine/worker_engine.cpp`. Measured (probe run 51512812778, gate order, median of 15 trials, against main's behaviour in the same build): Intel Xeon Platinum 8573C +9.8 % to +8.7 % (`result.raw` written in 29.7 ms to 13.4 ms after the run), Intel Xeon 6975P-C +7.3 % to +5.6 % (23.4 to 12.7 ms), AMD EPYC 7763 +2.5 % to +2.4 % (13.5 to 13.6 ms; its single transposing thread already kept up with the write); M3 Pro (macos-release, 12 trials) -4.5 % to -4.8 %. What remains is ngspice's own: the executable keeping its vectors in memory without writing them takes longer than `-b -r` on the Intel runners (8573C 666.9 ms against 625.9 ms, +6.6 %; 6973P-C 654.9 against 610.8 ms, +7.2 %; 6975P-C +2.9 %; EPYC 7763 +0.3 %), and the job's serial tail is now ~20 ms (the last vectors, the write, teardown). Both compat modes (no compat branch).

### Q-SIM-40: `result.raw` written while the run lasts (rc1000 overhead, Q-SIM-39 option 2)
- Kind: platform
- Status: approved 2026-12-24 (user's standing rule of 2026-12-02: follow the recommendation) (raised 2026-12-24 by the `sim-bench` rc1000 work after PR #219's Performance job 159231260701 measured rc1000 at 10.3 %)
- ngspice behavior: `ngspice -b -r <file>` writes each point to the raw file as the analysis stores it and fixes up the point count at the end (Q-SIM-39); Hefesto keeps the vectors in the core and writes `result.raw` from them.
- Evidence: Q-SIM-39; probe run 51552060814 (gate order, 7 trials, median; branch c51401fa6): on an Intel Xeon 6975P-C and an AMD EPYC 9V45 runner Hefesto was +5.2 % and +5.9 % over `ngspice -b -r` (worker without its malloc tunables +10.3 % and +10.9 %; hefesto-cli with them +5.1 %, 12 308 page faults to 468, and +5.4 %: the core's faults are off the critical path), ngspice itself keeping its vectors in memory +1.0 % and +1.5 %, Hefesto's user time ~0.07 s above ngspice's (0.618 s against 0.547 s); a second Xeon 6975P-C −0.9 %, an EPYC 7763 +1.7 %. What remained was the core's serial tail after the analysis ends: the last vectors (3-6 ms), then the transposed write of the 40 MB `result.raw` (~13 ms).
- Options:
  - (1) write `result.raw` while the run lasts: at each round of vectors the worker sends (Q-SIM-33), append the points every vector holds to `result.raw.part`, its header first sized for the point count the run's progress projects; when the job is stored, append the rest, write the final header over the first one (a narrow positioned write in the file-system port) and rename; rewrite the file whole when the final header has another length or the vectors changed;
  - (2) the same with the header padded to a fixed width (changes the file's bytes: refused, `result.raw` stays byte-identical to ngspice's layout);
  - (3) let ngspice write the raw file (Q-SIM-39 option 3: breaks `.meas`, Q-SIM-33 and pause/resume);
  - (4) leave it.
- Recommendation: (1). It takes the transposition and write of all but the last round off the job's tail with no change to frames, protocol or file bytes, and its fallback is the existing whole write.
- Spec effect: `simulation-engine-embedding` "Crash containment on desktop" (the paragraph on writing `result.raw` while a transient runs, the scenarios "Result file written while the run lasts" and "Result file written whole after a wrong guess").
- Resolution: platform — option (1): `sim::RawStream` (`src/core/src/sim/result/raw_stream.cpp`), `ResultStore::open_raw_stream` and the `write_raw` overload that completes it; `EngineCallbacks::on_points`, reported by `WorkerEngine` after the chunk of the last vector of each round; `JobManager::stream_points`; `keep_for_store` opens the stream of a kept job (run-set points are unchanged); `FileSystem::write_at` and `positioned_writes()` (LocalFileSystem, MemoryFileSystem and the Tcl sandbox; other file systems keep the whole write). The core's per-chunk path was profiled (perf, EPYC 7763: frame decode ~0.2 % and the copy ~0.4 % of the job's samples) and left as it is. Measured (probe run 51576220250, two attempts, gate order: three `ngspice -b -r` runs with a fresh raw file, then three op/base pairs per build with the job folders removed, median of 3, 7 trials rotated; main's behaviour (c51401fa6) against the change, Release, same runner): Intel Xeon 6975P-C +5.9 % to +4.6 % (job 593.0 to 587.5 ms), Intel Xeon Platinum 8573C +8.2 % to +6.5 % (808.9 to 795.6 ms), AMD EPYC 9V45 −0.5 % to −1.2 %, AMD EPYC 9V74 0.0 % to −2.2 %, −1.6 % to −1.3 % and −1.0 % to −3.0 %, AMD EPYC 7763 +1.6 % to +0.8 % and +1.6 % to −2.4 %; inv unchanged on every runner (e.g. 6975P-C −5.8 % to −6.0 %); a 40-point sweep unchanged within noise (run-set points do not stream); M3 Pro (macos-release, 7 trials) rc1000 −4.6 % to −4.8 % (470.6 to 465.2 ms), inv −23.2 % to −23.7 %. MD5 of `result.raw` from `Plotname` on e33b69424db317f617dce4b6c159a8bb in every run, both builds. Not met: rc1000 at or below ~3 % on the Intel runners; there the work moved into the run (the transposition, `fill_block` 1.4-2.0 % of the job's samples) shares the runner's cores with the analysis, and the rest is ngspice's in-memory storage, the worker's sends and the last round after the run. Both compat modes (no compat branch).

### R10-BETA-1: the reference netlist of the Beta `lvs` step
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation). Question, options and test in `docs/decisions/m9-decision-table.md` "Round 10".
- Resolution: (A): `e2e.beta.<pdk>.lvs` compares the extracted `beta_inv` against the LVS-mode netlist of `beta_inv.sch` (`schematic netlist -lvs -topsubckt`), not the simulation netlist `beta_inv.spice` (whose sg13 devices carry `mm_ok=1`); both modes.

### R10-SEC-1 to R10-SEC-4: worker confinement fixes of the M9 security review
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02; task 18.1). Details and tests in `docs/decisions/m9-decision-table.md` "Round 10".
- Resolution: the confined worker creates no socket of any family on Linux (R10-SEC-1), signals only itself on Linux and macOS (R10-SEC-2), Linux confinement fails for a read-only root inside the job directory (R10-SEC-3), and io_uring is refused on Linux (R10-SEC-4). Same in both compat modes (the worker has no compat branch).

### R10-SEC-5: ngspice's other process-starting control commands (Q-SIM-9 hardening)
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A): `edit`, `aspice`, `rspice`, `gnuplot`, `hardcopy` and `set unixcom` join the forbidden control commands (`SIM-DECK-004`), and an output redirection (`>`, `>>`) in a control line is refused; implementation is SIMDECK's (open item of round 10); until then the worker's confinement denies their effects.

### R10-PERF-2: the analysis-time reference of `sim-bench` (Q-SIM-28)
- Status: approved 2026-12-05 (user's standing rule of 2026-12-02: follow the recommendation).
- Resolution: (A): ngspice's analysis time comes from the pinned ngspice executable's `rusage all` (its `Total analysis time`) on the same deck, and Hefesto's job time from the wall time of the job script minus the same script without the job; the adapter does not send `rusage` (it would add a line to every job log).

### R10-PERF-3: the saved vectors of `sim-bench`'s 1 000-run decks (Q-SIM-28)
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation). Question, options and measurements in `docs/decisions/m9-decision-table.md` "Round 10".
- Resolution: (A): the 1 000-point sweep and the Monte Carlo deck of `sim-bench` save only `v(n500)` in Hefesto and in ngspice; `rc1000` keeps every node. The host's in-memory retention of every point (`-keep none` included) is an open item for SIMADV.

### R11-DEC-1: the iPadOS-only `simulation-engine-embedding` requirements deferred to M14
- Status: approved 2026-12-22 (user's standing rule of 2026-12-02: follow the recommendation). Question, options and tests in `docs/decisions/m9-decision-table.md` "Round 11".
- Resolution: (A): "In-process execution on iPadOS" and "No runtime loading of executable code on iPadOS" are deferred to M14 in `scripts/check_requirement_coverage.py`; the four other native requirements are covered by `tests/unit/platform/worker_host_ngspice_native_test.cpp`. No behaviour change; both compat modes.

### R11-DEC-2: `sim opt` answers `SIM-CMD-016` until M11; `CORE-NOTIMPL-009` retired
- Status: approved 2026-12-22 (user's standing rule of 2026-12-02: follow the recommendation). Question and options in `docs/decisions/m9-decision-table.md` "Round 11".
- Resolution: (B): every `sim opt` call fails with `SIM-CMD-016` `sim opt: not available before M11 (simulation-optimization-hooks)` in both compat modes; `CORE-NOTIMPL-009` is retired ("Retired in M9, never reused"), and `lvs::not_implemented`, `sim::not_implemented` and `kM9NotImplemented` are removed. Spec: `simulation-command` "Subcommand table", scenario "Optimisation options before M11".

### R11-SIM-1 to R11-SIM-8: raw export, Monte Carlo, decided golden deviations, PDK descriptor and OSDI loading (round 11)
- Status: approved 2026-12-22 (user's standing rule of 2026-12-02: follow the recommendation; R11-SIM-6's 1 MiB limit under the standing rule for crafted-input limits; recorded at the round-11 integration). Question, options and tests in `docs/decisions/m9-decision-table.md` "Rows of round 11 recorded at integration". R11-SIM-8 was raised as `R11-SIM-V1`.
- Resolution: (A) for each. R11-SIM-1: `sim export` writes `Title:` from the job deck's first line; `magic-compat` ON copies ngspice's form (leading `*`, lower case, `"` as a space, other unprintable bytes as `_`), OFF the line without its `*` and blanks. R11-SIM-2: `Plotname:` is ngspice's analysis name, the vectors follow ngspice's name order and a geometric frequency scale gets ` grid=3`, in both modes. R11-SIM-3: a process statistical parameter replaces the deck's own top-level `.param` in place (two such assignments: `SIM-RUNSET-005`). R11-SIM-4: SIM-ENG-02's stray-`.spiceinit` rows are a decided deviation. R11-SIM-5: decks Hefesto refuses before the engine runs (SIM-CMD-04, SIM-ENG-06, SIM-NET-08, SIM-NET-11) are decided deviations on `messages.txt` and `exit.csv`. R11-SIM-6: the PDK descriptor is `<variant>/libs.tech/hefesto/simulation.json` (`initCommands`), checked by `pdk import` (`SIM-DECK-026`, `SIM-DECK-027`, 1 MiB in both modes; a version installed before a refused re-import is kept); the file is checked only, and jobs send the bundled descriptor's commands (round-11 fix pass). R11-SIM-7: lines that only `ngspice -b` prints are decided deviations (SIM-RES-02, -03, -09). R11-SIM-8: jobs send `set hefesto_osdi_static_only` and `osdi <module>.osdi` per descriptor module after the PDK initialisation commands.

### Withdrawn: Q-SIM-34 to Q-SIM-36 (duplicates of R11-SIM-4, -5 and -7)
- Status: withdrawn 2026-12-22 at the round-11 fix pass. The round-11 integration recorded R11-SIM-4, R11-SIM-5 and R11-SIM-7 a second time as Q-SIM-34, Q-SIM-35 and Q-SIM-36, only because the golden deviation test accepted Q-style headings. The test now accepts the `R<n>-` rows, `tests/golden/deviations.toml` names R11-SIM-4, -5 and -7, and the three numbers are not reused. The decisions are unchanged; their text is in `docs/decisions/m9-decision-table.md` "Rows of round 11 recorded at integration".

### R11-SIM-9: the error-stream lines that fail a job
- Status: approved 2026-12-22 (user's standing rule of 2026-12-02: behaviour no row covers, both modes; recorded at the round-11 fix pass). Question, options and tests in `docs/decisions/m9-decision-table.md` "Rows of the round-11 fix pass".
- Resolution: (A): a job fails on an error-stream line that starts with `Error`, contains `Timestep too small`, or is `run simulation(s) aborted`; the two missing-OSDI preload answers of R11-SIM-8 do not fail it. Both modes.

### R11-SEC-1: indirect ways to a shell in a control section (R10-SEC-5 hardening)
- Status: approved 2026-12-22 (user's standing rule of 2026-12-02: follow the recommendation; recorded at the round-11 fix pass). Details and tests in `docs/decisions/m9-decision-table.md` "Rows of the round-11 fix pass".
- Resolution: (A): `SIM-DECK-004` also refuses `set`/`setcs` lines that assign `unixcom` in any position (or a `$`-made name), control lines with a backquote, `alias`, and `$` command words. Both modes.

### Q-SIM-41: ohmic as a simulation engine
- Kind: platform
- Status: approved 2027-01-01 (proposed 2027-01-01 by the change `ohmic-engines`; approved by the user as recommended, its decisions D1 to D4)
- Evidence: the measurements in `openspec/changes/ohmic-engines/proposal.md`
- Options: for each of D1 to D4 in that change's design.md, the recommendation or its opposite.
- Recommendation: as in the design.
- Resolution: platform. P-7 is amended (D1). An optional part of the build may need Rust, off by default (D2). Hefesto never changes the engine by itself when the chosen one cannot run a deck (D3). Release packages contain ohmic only after the Desktop Beta, marked as experimental until the default changes (D4).
