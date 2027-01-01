# Sign-off checklist (M13)

This page is for users and contributors of the tapeout sign-off checklist: the `signoff` command, `hefesto-cli --signoff` and the desktop Sign-off panel. Behaviour is defined by the capability `tapeout-signoff-checklist` (`openspec/specs/tapeout-signoff-checklist/spec.md`); the plan is `openspec/changes/m13-tapeout-signoff` (design D3 for ownership, D6 for providers, D8 for KLayout, D14 for performance, D15 for the panel). Decisions are in `docs/decisions/m13-tapeout-signoff-decision-table.md` and `docs/decisions/open-questions/TAPEOUT.md`.

## Running a sign-off

Sign-off checks the exact file you submit (GDS, `.gds.gz` or OASIS), identified by its SHA-256, with a profile:

```sh
# headless, for CI: exit 0 ready, 1 not ready, 2 usage or input error, 3 could not complete
hefesto-cli --pdk-root=$PDK_ROOT --signoff tt_um_example.gds --profile tinytapeout-sky130A --out signoff

# in the console or a script
signoff run -profile generic-sky130 -out signoff top.gds
signoff status                 ;# ready / not-ready and the blocking items
signoff list                   ;# run ids
signoff report <run-id>
signoff profiles               ;# the generic profiles, then the program profiles
signoff panel                  ;# the desktop's Sign-off panel (PLATFORM-UNSUPPORTED-001 in hefesto-cli)
```

A run without `--pdk <variant>` (`-pdk` in the command) uses the first variant of the profile that is installed, else the first one listed, and prints and reports it (Q-TAPEOUT-345). Name the variant when several are installed: `generic-gf180mcu` lists `gf180mcuA` first.

Each run writes `signoff/<run-id>/` with `results.json`, `results.md`, `results.xml` (JUnit, for CI) and each item's evidence (the Magic DRC text report, imported `.lyrdb` files, the density reports, the LVS files); `signoff/latest.json` names the newest complete run.

### Profiles

- `generic-sky130`, `generic-gf180mcu`, `generic-ihp-sg13g2`: used when no program is selected (Q-TAPEOUT-65).
- The program profiles of `tapeout-shuttle-packages` (`tinytapeout-sky130A`, `waferspace-gf180mcu`, `ihp-openmpw`, ...): read with the shuttle change's program profile reader and mapped to checklist items (Q-TAPEOUT-320). Program check ids map to the checklist's stable ids (`boundary-check` → `boundary`, `layer-check` → `layers`, ...); a check with a KLayout deck becomes `klayout:<id>`; the program's `waivable` flags decide which waivers are accepted.
- A JSON file given to `-profile`, in the program profile format or the checklist's own format (the generic profiles' format).

### Settings

| Setting | Default | Meaning |
|---|---|---|
| `signoff.klayout_path` | `klayout` on `PATH` | the KLayout executable the deck items start (P-18: an external process, never linked) |
| `signoff.klayout_timeout_s` | 14400 (4 hours) | a deck that runs longer is stopped and its item is `not-run` |
| LVS reference netlist | none | `signoff run -netlist <file>`; without it the LVS item is `not-applicable`, or `not-run` naming the setting when the profile requires LVS (Q-TAPEOUT-92) |

`hefesto-cli` takes them as `--setting signoff.klayout_path=/opt/klayout/bin/klayout` (`klayout_settings` in `src/cli/signoff_mode.cpp`); the desktop uses the defaults until its settings window carries them.

## Attaching a report produced elsewhere

On a machine without KLayout (or on iPadOS) the deck items are `not-run` with "needs a desktop with KLayout". Run the deck where KLayout is installed and attach its `.lyrdb`:

```sh
signoff attach klayout:sky130-feol feol.lyrdb -out signoff
```

The report is accepted when its sidecar (`feol.lyrdb.meta.json`, written by Hefesto's own deck runs) names the input's SHA-256, or when its top cell and the input file size match (marked as such); otherwise it is refused with the reason (Q-TAPEOUT-62, -197).

## Waivers

```sh
signoff waive magic-drc -marker 3 -reason "accepted by the foundry" -out signoff
signoff waive density -reason "density run by the shuttle" -out signoff
signoff unwaive <waiver-id> -out signoff
```

Waivers live in `signoff/waivers.json`. A marker waiver matches exactly one geometry; an item waiver records the SHA-256 of the item's messages. A waiver that no longer matches is kept and shown as lapsed in every report (`results.json` lists each item's waivers with their state; Q-TAPEOUT-321). Items the program's precheck enforces cannot be waived.

## The desktop panel

Window > Sign-off, or the Sign-off row of the DRC panel, runs `signoff panel`. The panel picks the profile and the file, runs sign-off on a worker with per-item progress and Cancel, shows the checklist, the selected item's messages, evidence and markers (selecting a marker zooms the canvas to it and highlights it; the overlay is drawn only on a window whose root is the checked top cell), and offers the waive and attach dialogs, the run history and "Open report folder". Every action it takes on disk runs as a `signoff` command in the console. Its logic is `SignoffPanelSession` (`hefesto/tapeout/signoff/view/panel_session.hpp`), which has no toolkit dependency.

## How providers register

Density, fill freshness, seal ring, LVS and EM/IR results come through the provider interfaces of `hefesto/tapeout/signoff/providers/provider.hpp` (design D6). A run's `RunContext::providers` holds at most one provider per kind; a registered provider replaces the fallback.

| Item | Provider in this build | Fallback without a provider |
|---|---|---|
| `seal-ring` | `SealRingQueryProvider`: `tapeout::sealring::place::find_seal_ring` on the read-back (Q-TAPEOUT-322) | the record rule: a recipe or profile cell placed by the top, or the gf180mcu 167/5 marker anywhere below it |
| `density` | `DensityCheckProvider`: `tapeout::fill::check` with the PDK's default rule set, reports as evidence (Q-TAPEOUT-323) | `not-run`, "not available in this build" (TAPEOUT-SIGNOFF-401) |
| `fill` (freshness) | `FillStateProvider` in a shuttle export: the `tapeout::fill::status` of the layout the export wrote (the digest is a cell property and is not in the GDS file). `WrittenFillProvider` in `signoff run` and the desktop panel: the status `gds write` recorded in this session for a file with the input's SHA-256 (Q-TAPEOUT-344) | fill presence on the records, freshness a `warning` (any other file, and every `hefesto-cli --signoff`) |
| `lvs` | `LvsCommandProvider`: `lvs ... -json` in the sign-off session | — |
| `em-ir` | `ReliabilityItemProvider` (`reliability/signoff/signoff.hpp`): the stored EM and IR runs, compared with the session (`signoff run`, the Sign-off panel) or with the saved layout (`hefesto-cli --signoff`) | `not-run`, as in a shuttle export |

`signoff run`, `hefesto-cli --signoff` and the shuttle export register the seal ring and density providers (`register_tapeout_providers`) and the LVS provider (`register_builtin_providers`). A capability that adds a provider adds its registration next to them:

```cpp
#include "hefesto/tapeout/signoff/providers/provider.hpp"

class MyFillStatusProvider final : public hefesto::tapeout::signoff::FillStatusProvider {
 public:
  hefesto::tapeout::signoff::ProviderOutcome run(const hefesto::tapeout::signoff::ProviderInput& input) override;
};
// ...
context.providers.set_fill_status(std::make_shared<MyFillStatusProvider>());
```

A provider sees the request (profile, input, PDK), the structure table of the record pass, the read-back session when the item needs one, the cancel flag and its evidence folder; it returns the item's result, messages, markers, evidence and fingerprint.

## Tests, goldens and benchmarks

- Unit tests: `tests/unit/tapeout/signoff/<area>/` (`[cap:tapeout-signoff-checklist][req:<requirement>]`), the desktop parts in `tests/unit/shell/signoff_shell_test.cpp`.
- Golden cases: `tests/golden/TAPEOUT/TAPEOUT-SIGNOFF-01..22`, generated by `tools/golden/authoring/signoff_cases.py`; reference outputs are captured only in CI (`golden-capture.yml`, job `signoff-ref`). KLayout, Magic and the program prechecks never run on a developer machine (P-18).
- Benchmarks: `bench/signoff/signoff_bench.py` (design D14 workloads, gates in `bench/signoff/gates.json`), run by the `signoff-bench` job of `perf.yml`.
- Fuzz targets: `tests/fuzz/fuzz_signoff_*`.
