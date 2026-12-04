# M13 shuttle export UI conformance

How the Export for Shuttle wizard (File > "Export for Shuttle…") matches the forge design system (`openspec/specs/hefesto-design-system/spec.md`), the requirement "Export for Shuttle wizard" of `tapeout-shuttle-packages`, and its reference board `docs/design/mockups/ShuttleExport.dc.html` (`openspec/changes/m13-tapeout-shuttle/design.md` D11, task 10.1). Same format and rules as [m10-plot-route-ui-conformance.md](m10-plot-route-ui-conformance.md).

Every row names one element of the board, the spec scenario or rule it serves, and the view model and headless test SHELL is expected to add for it in round 3 (tasks 10.2 and 10.3). The view-model and test names are proposals for SHELL; SHELL records the names it actually uses. Status values: **board only** (drawn, not built), then as in the M10 record **todo**, **partial** (built, gap recorded) and **done** (seen in a capture of the product app and matching the board). Nothing is claimed from code reading alone.

Owner: DESIGN (task 10.1: the board, this table and the board review). SHELL fills in the view model, test and status columns in 10.2 and 10.3.

## Board (DESIGN, task 10.1)

Drawn on 2026-12-02 (M13 shuttle round 1, branch `m13-shuttle-round1-meta`) in the M2–M4/M10 board format: the forge token `<style>` block and the 1.6 px stroke icon set copied from `PlotExport.dc.html` (dark and light themes through `data-theme` on the root), numbered annotation pins and "Notes for SHELL", every control naming the `shuttle` command it issues. The file has two roots: the full board in the dark theme (1440 × 4240) and the five steps again in the light theme (1440 × 1980). No shell code is part of 10.1.

| Board | File | States drawn |
|---|---|---|
| Export for Shuttle wizard | `ShuttleExport.dc.html` | the five steps (Program, Design, Metadata, Checks, Export) in both themes; error states VAPWR without analog pins, top cell mismatch, refused target folder, symbolic link on the path; export progress with Cancel; the not-ready summary (stub sign-off, unverified IHP die-area fact) and the ready summary; the File menu entry; the iPadOS note (`.zip` to the share sheet); the console echo |

Renders in `docs/images/ui/` (`m13-shuttle-export.png`, `-light`) are not made yet: they are made with the board review (see "Sign-off").

## Export for Shuttle wizard (D11; tasks 10.2 and 10.3)

| Board element (pin) | Spec scenario or rule | View model and headless test (proposed for SHELL) | Status |
|---|---|---|---|
| Wizard frame: title, stepper (done ✓, current, error !), Back / Next, Cancel (pins 1–5) | "Export for Shuttle wizard" steps 1–5; `hefesto-design-system` popover elevation, 28–32 px controls | `ShuttleWizardModel` (step index, per-step error, `can_next()`); `tests/unit/shell/shuttle_wizard_model_test.cpp` "stepper marks done, current and error steps" | board only |
| Program: profile list with id and version (mono), PDK, source badge (built-in, project, catalog), verification badge, notes; profiles of another PDK disabled with the reason; This PDK / All filter (pin 1) | step 1 "Each profile shows its version, PDK, deadlines from `notes`, and verification state"; "Program sources and verification"; Q-TAPEOUT-22 (highest version wins) | `ShuttleProgramStepModel` over `shuttle profiles`; test "a project profile with a higher version replaces the built-in row" and "another PDK's profile is disabled with its reason" | board only |
| Design: top-cell picker with the `top` rule, tiles segmented control, die area, origin, forbidden and pin layers, pin template, outline preview (pin 2) | step 2 "The die area, origin, forbidden layers and pin layers of the choice are shown"; "Built-in program profiles" scenario "Tiny Tapeout tile size" (0 0 161.000 111.520 µm, met5 forbidden); "Tiny Tapeout pin template selection" | `ShuttleDesignStepModel`; test "1x1 on sky130A shows 0 0 161.000 111.520 and met5 forbidden" | board only |
| Metadata: generated form (project fields, analog pins, VAPWR toggle, pinout table), in-place edit note (pin 3) | step 3 "a form for the program's metadata file, validated as the user types"; "Tiny Tapeout metadata" (unknown keys preserved); Q-TAPEOUT-23 | `ShuttleMetadataStepModel` over `tt::InfoYaml` and `yaml::Document::set`; test "editing a field rewrites only its line of info.yaml" | board only |
| Checks: sign-off table in the program's names and order, `not-run` chips, external items with links, stub-port ▲ note, Run sign-off disabled with the stub (pin 4) | step 4; "Reproduced program prechecks" scenario "Same names as the program"; Q-TAPEOUT-25 (stub never ready) | `ShuttleChecksStepModel` over `SignoffPort`; test "with the stub port every row is not-run and the note is shown" | board only |
| Export: folder picker with detected kind (empty, template clone, previous export, refused), `.zip` toggle, files to be written (manifest last), Export (pin 5) | step 5 "the target folder, whether it is a template clone, the `.zip` option"; Q-TAPEOUT-30 | `ShuttleExportStepModel` over `inspect_target`; test "a template clone is detected and labelled" | board only |
| Error: VAPWR without analog pins, ■ TAPEOUT-SHUTTLE-232 with tt-support-tools' text, Next and Export disabled, Metadata step marked ! (pin 6) | scenario "Metadata error blocks the last step"; "Tiny Tapeout metadata" scenario "VAPWR without analog pins" | `ShuttleWizardModel::can_next()` and `export_enabled()`; test "uses_vapwr with analog_pins 0 disables Export and shows the message" | board only |
| Error: top cell mismatch, ■ TAPEOUT-SHUTTLE-235 naming both names, Next disabled (pin 7) | "Tiny Tapeout metadata" (GDS stem equals `top_module`) | `ShuttleDesignStepModel`; test "a top cell other than top_module blocks Next" | board only |
| Error: refused target folder, nothing written or deleted (pin 8) | Q-TAPEOUT-30; "Package input limits" | `ShuttleExportStepModel`; test "a non-empty foreign folder is refused and Export disabled" | board only |
| Error: symbolic link on the path, export stops before writing (pin 9) | "Package input limits" ("SHALL NOT write through a symbolic link") | `ShuttleExportStepModel`; test "a symbolic-link component refuses the target" | board only |
| Progress card: stages, Cancel (pin 10) | design D10 (cancellable job; no manifest and no temporary file after Cancel) | `ShuttleExportJobModel`; test "Cancel leaves no MANIFEST.sha256" | board only |
| Not-ready summary: exit 1, blocking items, unverified fact with its source, external steps, Reveal in folder, Copy summary (pin 11) | "Submission readiness summary" scenario "Not ready summary"; "Program sources and verification" scenario "Unverified IHP area" | `ShuttleSummaryModel` over `Readiness`; test "stub port summary is not ready and lists the unverified die-area fact" | board only |
| Ready summary: exit 0, manifest hash, external steps (pin 12) | "Submission readiness summary" | `ShuttleSummaryModel`; test "scripted ready port gives the ready summary" | board only |
| File > "Export for Shuttle…" and the iPadOS note (pin 13) | "Export for Shuttle wizard" (desktop menu; iPadOS `.zip` through the share sheet); Q-TAPEOUT-28 | `menu_bar_model.cpp` entry; test "File menu lists Export for Shuttle… after Export Image…" | board only |
| Console echo of every action (pin 14) | "Every step SHALL issue the same `shuttle` commands that a script would, and the console SHALL echo them" | each step model issues `shuttle …` through the command queue; test "each step echoes its command line" | board only |

The folder-refused and symbolic-link codes on the board are placeholders (`TAPEOUT-SHUTTLE-…`) until PACKAGE assigns them in round 2. The `shuttle metadata … set project.tiles` key spelling follows META's `yaml::Path` (dotted keys); CMD fixes the command's key syntax in round 2.

## Design-system follow-up

`hefesto-design-system` "Screen patterns follow the reference mockups" lists the main screens; a bullet for the shuttle wizard belongs to a file outside this workstream and is reported as an open item for the round integration.

## Sign-off

- Board drawn: 2026-12-02 (DESIGN, round 1).
- Design review sign-off: signed off 2026-12-04 by the user (delegated; checked on the user's M3 Pro: `ShuttleExport.dc.html` rendered in a 1440 px WKWebView, 6220 px tall with the dark root and the light second root, nothing clipped; drawn: the five steps (Program with profiles and badges, Design, Metadata, Checks with the stub-port note, Export), the VAPWR, top-mismatch, refused-folder and symbolic-link error states, export progress with Cancel, the not-ready and ready summaries, the File menu entry, the iPadOS note and the console echo). No board changes asked for. The wizard itself is not built yet (10.2, 10.3), so no screen was compared; SHELL may start 10.2 and 10.3.
