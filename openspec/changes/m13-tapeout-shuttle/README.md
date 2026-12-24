# m13-tapeout-shuttle

Shuttle export packages (`tapeout-shuttle-packages`), pulled forward from M13 so that a design can go to a fab sooner. For each program (Tiny Tapeout, ChipFoundry Caravel, wafer.space and IHP Open-Silicon-MPW) it builds: the program profile (data), the files the program requires under its names and folder layout, the metadata file (`info.yaml`, `doc/info.json`), final layout assembly, validation of the package against the program's rules, `MANIFEST.sha256` and an optional deterministic `.zip`, the `shuttle` command and `hefesto-cli --shuttle`, and the desktop File > "Export for Shuttle…" wizard. It reads the sign-off result, the seal ring and the fill through ports with stub adapters, because `m13-tapeout-signoff`, `m13-tapeout-sealring` and `m13-tapeout-fill` run in parallel.

**Status: plan drafted 2026-12-02; every decision approved 2026-12-02 under the user's standing rule (follow the recommendation); gate G0 passed 2026-12-02.**
- Program requirements were re-read from the programs' public sources on 2026-12-02 (proposal "Sources"). Two programs changed since the spec was written: IHP now takes designs as submodules of IHP-GmbH/Open-Silicon-MPW (Q-TAPEOUT-18), and ChipFoundry runs Caravel shuttles with its own cf-precheck (Q-TAPEOUT-19).
- Q-TAPEOUT-15 is resolved; Q-TAPEOUT-18 to -31 are new and approved. `check_milestone_readiness.py --milestone M13` lists no `tapeout-shuttle-packages` entry.
- The spec amendments are applied directly to `openspec/specs/tapeout-shuttle-packages/spec.md` (`skip_specs: true`): five requirements modified, five added (proposal "Spec changes").

Rounds 1–4 of `tasks.md` may start (design D1). Round 1 is in `tasks.md` sections 2–5.

**Round 2 (2026-12-06):** package writing, assembly, views, IHP metadata, validation, readiness, the `shuttle` command and `hefesto-cli --shuttle` landed (tasks 6.1–9.2); Q-TAPEOUT-156 to -164 approved under the standing rule. Open: golden captures (8.6), fuzz runs (9.3), wizard (10.2, 10.3).

**Round 3 (2026-12-17):** the sign-off checklist and seal-ring port adapters (11.1; fill stays the stub), the wizard view model and the disabled File menu entry (10.2), the SHUTTLE-03 and SHUTTLE-06 LEF replays (3.7, 7.3), the precheck Python environments of the capture image (part of 8.6), `shuttle-bench` (12.1) and `shuttle-drift` (11.3); `shuttle130.tech` with sky130's met4 label layers and `met1`..`met5` LEF names and the 06 re-capture (part of 8.6); Q-TAPEOUT-330 to -339 approved under the standing rule. Open: the Hefesto-package captures (8.6), the 10-minute fuzz runs (9.3), the wizard views and GUI check (10.3), the catalog source (11.2), the D15 instruction gates (12.1: 1.41 × and 1.18 × against 1.10 ×, pending a faster `pdk::Sha256`), R4 (13.1, 13.3, 13.4).
